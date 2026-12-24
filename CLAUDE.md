# CLAUDE.md

Working notes for developing this grammar. Perl is famously context-sensitive
("only `perl` can parse Perl"), so a lot of the real work lives in the external
scanner, and there are several homegrown tricks worth knowing before you touch
things.

## Toolchain / local dev

- **Use `./tree-sitter`** instead of the tree-sitter CLI. it handles scoping your commands
  correctly via TREE_SITTER_LIBDIR so as not to poison the build cache for anyone working
  in a parallel worktree
- Regenerate + test: `./tree-sitter generate && ./tree-sitter test`.
- **Scanner-recompile gotcha:** `./tree-sitter parse`/`test` do **not** reliably
  recompile the external scanner when only `src/scanner.c` changes (they check
  `grammar.js`/`parser.c` freshness, not `scanner.c`). Pass `-r`/`--rebuild` to
  force it, or you'll chase ghosts from a stale cache (check the `./tree-sitter` script
  for the location)
- **Debugging block-vs-hash & other ambiguity with `parse -d`:** when a
  construct errors and you can't tell *why* the parser chose the branch it did,
  dump the GLR trace: `./tree-sitter parse -d normal FILE` (values: `quiet`,
  `normal`, `pretty`; `-D` writes a `log.html` graph). The decisive signal is
  **`process version:N`** lines — a second `version` appearing means GLR
  *forked* into parallel stacks; if you only ever see `version:0`, the parser
  committed to a single reading and there's no competing parse to win. That's
  how the `bless({…})`-vs-hashref bug was cracked: `foo({%$arg})` forked at
  `reduce sym:function` (so a hashref stack survived) while `bless(` never
  forked, leaving only the block-indirob stack to error-recover. Grep the trace
  for `reduce sym:`, `detect_error`, `recover`, `process version` and strip the
  noisy `[row,col]` spans. Pairs well with a `perl -ce '…'` oracle to confirm
  whether the input is even valid Perl before chasing a "bug."
- **Slow parse: attribute it before optimising.** libtree-sitter's error recovery
  is quadratic in the length of the error region (`my $x = ` + `'|' x 40000` +
  `;` takes 5.7 s), so the fix is usually to kill the mis-lex that opened the
  region, not to touch the grammar. Tell them apart by counting scanner entries
  and `ADVANCE_C`s behind an `#ifdef`: linear counts against quadratic wall time
  means the cost is upstream. A `-d` trace says the same when `skip_token` /
  `recover_to_previous` / `condense` grow linearly with a tiny version count —
  repeated recovery, not GLR forking.

## Parser size

- The meaningful size/complexity metric is **`LARGE_STATE_COUNT`** (and
  `STATE_COUNT`) at the top of `src/parser.c` — *not* `parser.c` byte size, which
  is dominated by large embedded unicode tables. Large states each carry a full
  lookahead-table row; small states use a compact representation, so
  `LARGE_STATE_COUNT` is what drives table size.
- Per-rule breakdown: `./tree-sitter generate --report-states-for-rule -`. Caveat:
  those per-rule counts are *overlapping participation* counts (rules sharing the
  same left-recursive machinery all "cost" similar large numbers), not separable
  piles. Only genuinely *duplicated structure* is worth factoring — and you factor
  it via `alias()` over a shared hidden rule so the emitted node names/fields stay
  identical.
- **Measure a change with `benchmark/measure/`** (its README is the manual):
  `build.sh` + `compare.sh` give state counts, a tree diff over the whole
  corpus that marks every changed file that parsed clean before, callgrind
  instruction counts and the mid-edit census. `states/` holds a probed
  generator that says *why* same-item states were not merged — simulate what a
  grammar change would buy before making it.
- **`supertypes:` are schema-only.** They affect `node-types.json` (the public
  node taxonomy) but have **zero** effect on the parse table / state count. Don't
  reach for them as a size lever.

## Scanner overview (`src/scanner.c`)

The external scanner handles the lexing the LR grammar can't do context-free:
quote-likes, heredocs, regex/interpolation, readline/fileglob, and error recovery.
State is serialized/deserialized on every incremental edit — keep `serialize`
and `deserialize` in lockstep and within the buffer size, or incremental parsing
silently corrupts.

`LexerState` holds:

- **A quote stack** — `Array(TSPQuote)`, each `{open, close, count}`. Handles
  nested/paired quote-likes (`q()`, `qq{}`, `m[]`, `s{}{}`, …). `close_for_open`
  maps the four bracket pairs; `count` tracks nesting depth so balanced inner
  delimiters don't close the quote early. The stack is searched from the top so
  nested same-type quotes escape top-down.
  - Multi-part quotes (`s///`, `tr///`) use `_quotelike_middle` = close-first-part,
    then either `_quotelike_middle_skip` (non-paired delimiter: the one delimiter
    is reused) or `_quotelike_begin` (paired: the replacement opens a *fresh*,
    possibly different delimiter, and the finished first pair is popped off the
    stack so its closer can't leak into the replacement).
- **`unclosed_delims`** — a quote whose closer never comes is emitted as the
  one-character `_unterminated_quote_open` token (node `unterminated_quote`), and
  what follows parses as code. The lookahead that decides it (`quote_terminated`)
  runs to EOF, so a delimiter found unclosed is remembered here: a same-character
  delimiter is never scanned again, a paired one only `UNCLOSED_DELIM_BUDGET` bytes.
  Without it a file of unclosed `q(` is quadratic.
- **Is the closer a closer?** (`src/tsp_quote_closer.h`, pure, unit-tested in
  `test/c/test_quote_closer.c`; the scanner only buffers the rest of the line) — an unclosed `'` or
  `"` pairs with the opener of the next string and turns every later string in
  the file inside out, which is what a half-typed quote does to an editor. For
  a bare `'`/`"` (not a quote-like operator's delimiter: those are followed by
  flags) the closer the lookahead found must read as one: the next token on its
  line has to be something that can follow a term. It is a heuristic and its
  evidence is measured, not proved: before changing it, diff every tree in the
  benchmark corpus (a closer wrongly refused breaks valid code) and rerun the
  mid-edit census. Both are `benchmark/measure/compare.sh`.
- **A FIFO heredoc queue** (cap 4) — multiple heredocs introduced on one line
  (`print <<A, <<B;`) are consumed in order, each entry carrying its own
  delimiter + interpolate + indent flags.
  A heredoc introduced inside a body that has begun (`@{[ <<B ]}` in an
  interpolating body) nests: it is queued ahead of the begun one (`started`),
  its `heredoc_content` lands inside the outer one, and the outer body
  resumes at the line after the inner terminator.

Other scanner responsibilities:

- **Readline vs. fileglob vs. less-than:** `<...>` after a term is intuited as a
  readline (`<FH>`, `<$fh>`, `<>`) or fileglob (`<*.c>`). Before committing to the
  fileglob token the scanner looks ahead for a closing `>` before a statement
  boundary; if there isn't one, it bails so a bare `<` lexes as the less-than
  operator (this is why `CONST < 0` works).
- **Error recovery:** synthetic close tokens (`_RECOVER_PAREN/BRACKET/BRACE_CLOSE`)
  let the scanner inject a missing closer when a statement keyword shows up on the
  next line, and it can insert semicolons — so an unterminated line still yields a
  usable tree instead of one giant ERROR.
- **Never ask `get_column` per token.** It goes back to the start of the line and
  reads up to the lexer again, so a check at every `=` makes a one-line literal
  quadratic. Ask `at_line_start`, which knows from the characters the call moved
  over (`move` / `ADVANCE_C`, `MARK_END`) and, for a token that ended a line,
  from the serialized `ended_line`. Covered by `test/c/test_line_start.c`.
- **A NUL byte is not EOF.** `lexer->lookahead` is `0` at real EOF *and* on a
  literal `0x00`, which perl takes as content everywhere. Never end a scan loop
  on `while (c)` / `if (!c)` / `c != 0` — ask `lexer->eof(lexer)`. `tsp_strchr`
  hides the same trap and returns NULL for `c == 0`; keep it that way. Cover in
  `test/corpus/nul_bytes`. A NUL in a comment or bare between statements stays
  broken: tree-sitter's codegen reserves `0` as its EOF sentinel.

## Homegrown grammar tricks (`grammar.js`)

- **`TERMPREC`** — an integer precedence ladder mirroring perl's `perly.y`. Each
  tier maps to a `prec`/`prec.left`/`prec.right` level. (this is strictly simpler than
  tree-sitter's builtin and supported partial ordering - we tried)
- **Non-associative operators** (`binop.nonassoc`): a zero-width external
  `_NONASSOC` followed by an `_ERROR` token forces tree-sitter down an error branch
  for illegal chains (e.g. `1 <=> 2 <=> 3`). The duplicated operator in the tail is
  load-bearing — don't "simplify" it away.
- **Recover-aware closers** (`recoverParen` / `recoverBracket` / `recoverBrace`):
  helper functions so every subscript/call site shares one grammar node (no extra
  states) and plugs into the scanner's recovery closers above.
- **`_RECOVER_END` hides the recovery tokens** from the after-term states. The
  generator refuses to merge two states with the same items when one accepts
  an external token the other lacks, so every external that can follow an
  expression in *some* contexts splits the expression tower into copies. The
  recovery closers and the fake semicolon used to be exactly that. Now the
  grammar asks for one zero-width `_RECOVER_END` first, valid after every
  term, and for the closer only after it. When adding an external token that
  follows an expression, put it behind the marker too, and check the state
  count (`benchmark/measure/`).
  The marker must be acceptable after *every* expression or the copy comes
  back: `endThen($, ')')` wraps closers nothing recovers, and the list repeats
  and the anonymous hash carry a lower-precedence alternative with it. The
  scanner never sends the marker in those places. `_RECOVER_BLOCK_MARK` does
  the same job at the start of a statement for the body-block closer.
- **What else splits states: lexical conflicts.** A state that accepts one
  identifier-shaped token cannot merge with a state that accepts another one
  it conflicts with. Hence `x` and the regex flags come from the scanner, and
  the words that can follow a term (`and or xor if unless while until for
  foreach`) are in `reserved:` so every state lexes them alike. A place
  where such a word is a plain name (`$or`, `->if`, `sub for`) must use
  `_bareword_name` or `reserved('none', $._identifier)`; `reserved('none', …)`
  does nothing on a nonterminal, and `_bareword_name` must stay in `inline:`.
- **Zero-width lookahead externals** (`_brace_end_zw`, `_dollar_ident_zw`,
  `_no_interp_extra_zw`, `_NONASSOC`): disambiguation markers that consume no
  input — e.g. `$hash{q}` (brace-end vs. a `q//` quote) and interpolation
  boundaries.
- **Autoquote tokens** (`_fat_comma_autoquoted`, `_brace_autoquoted`): barewords
  that auto-stringify before `=>` or inside hash subscripts.
- **List-op gobbling is forced statically, not GLR-arbitrated:** a parenless
  list-op consumes everything to its right (`return bless {}, $class` ≡
  `return bless({}, $class)`), i.e. at a comma the parser must *always*
  continue the innermost open list. This is encoded as `prec.right` on the
  `_term` production of `_listexpr`: in the equal-precedence shift/reduce
  against `_term_rightward`'s comma, a right-associative reduce means "prefer
  the shift", so the close-the-call-and-escape reading is never even forked.
  Which consumer owns the finished flat list is then deterministic — it
  reduces into whatever sits below it on the stack (the innermost list-taker).
  Two dead ends, both tried: (1) a `[$._listexpr, $._term_rightward]` GLR
  conflict + dynamic precedence can't arbitrate this — the competing readings
  have *identical node multisets* (the `list_expression` just lands elsewhere),
  per-position `prec.dynamic` rewards land only when the gobbling stack finally
  reduces at `;`, and under self-nested chains (`print join ",", print join
  ",", …` ≥4 deep) the version cap prunes the late-banking gobble stack before
  payday. (2) raising `_term_rightward` to `prec.right(1)` makes *completing*
  a list beat *continuing* its own repeat1, so lists close after their second
  element (stacked-heredoc tests catch it). The static fix removed that GLR
  conflict entirely: −300 large states, ~2× faster on comma-heavy input, zero
  stack versions spent, correct at any nesting depth.
- **State golfing via `alias()`:** the cheapest real state reductions come from
  factoring a repeated shape (subscript bodies `[..]`/`{..}`/`(..)`, the shared
  sub/method attribute+signature+body tail) into one hidden rule, then `alias()`-ing
  it back to each distinct output node name. This shares parser states while keeping
  every emitted node type/field byte-identical. The expression precedence tower and
  the postfix-deref cluster, by contrast, are already at their behavior-preserving
  floor — their large-state cost is intrinsic to Perl's precedence + the nonassoc
  trick.
