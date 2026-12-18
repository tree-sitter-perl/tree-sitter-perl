# Changelog

All notable changes to tree-sitter-perl are documented here. Versions are the
published package versions (npm `tree-sitter-perl`, crates.io
`ts-parser-perl`, PyPI). A release's section here is its GitHub release
notes. Releases before 2.0.0 are described on the
[GitHub releases page](https://github.com/tree-sitter-perl/tree-sitter-perl/releases).

## v2.1.4 — 2026-12-18

A patch release: eleven fixes for valid Perl that misparsed, contributed by
pmb0 from [perlier](https://github.com/pmb0/perlier) (#316, #317). No node
type changes.

- A package-name segment after `::` may start with a digit:
  `package Encode::KR::2022_KR;`, `Foo::9x->new`, `$::9`.
- `true(...)` and `false(...)` are calls (`function_call_expression` with a
  `function` named `true`/`false`); alone they stay a `boolean`.
- An attribute value keeps its leading blanks: `sub f :prototype( ) {}`.
- Numbers: `0o17` octals, floats of a radix (`0x1.999ap-4`, `0x1p60`,
  `0b1.1p0`, `01.1p0`), `0x_1234`, and `_` in v-string parts (`v1.2_3`).
- A number with two dots or more is a `version` (v-string) anywhere, not
  only after `use`/`package`/`require`: `1.0.0`, `VERSION => 0.0.3`,
  `$h{111.107.32}`. `use 5.6.1.2` no longer splits after the third part.
- `$^]`, `$^[` and `$^\` are variables.
- `<` after a bareword is the relational operator when its `>` belongs to
  `->` or `=>` and a term follows it (`CONST < 5.009 && $op->name`); a glob
  ending in `-` (`<$dir/*->`) is still a glob.
- `$s x10` is a repetition, as `$s x 10` is.
- After a bareword, `*` followed by a blank multiplies (`MAX_AGE * 86400`);
  `f *STDOUT` and `print STDOUT * 3` still take a glob. perl decides by the
  word's prototype, which a grammar can't see, so `print FH * 3` and a sub
  without a `()` prototype read as a multiplication too.
- `__END__`/`__DATA__` followed by a `=>` on a later line ends the code; and
  heredoc bodies begun on the `__END__` line are read before the data.
- Measured over the 6,832-file benchmark corpus against 2.1.3: 58 trees
  change, 31 of them in files that parsed clean before (all checked: digit
  names, constants before ` * `, bare v-strings), and no file gains an
  error. States go from 2,368 to 2,377 (the `true(...)` rule). The mid-edit
  census goes from 405 to 404 bad edits, and parsing takes 0.2% fewer
  instructions.

## v2.1.3 — 2026-12-10

A patch release: a scanner fix for ranges whose left side is an integer.
No node type changes.

- `1..10` read as `1.` concatenated with `10`, and `0..$#a-1` grouped as
  `(0. . $#a) - 1`: the number token took the first dot of the range.
  perl takes a `.` as the decimal point only when no second `.` follows
  it, and so does the scanner now. A decimal integer (digits and `_`)
  directly before `..` or `...` ends before the dots. Hex, binary, octal,
  exponent, fraction and version forms never end in a dot and are
  unchanged, and `1.` alone is still a number.
- Measured over the 7,014-file benchmark corpus against 2.1.2: 498 trees
  change, all at the 1,342 integer-before-range sites, and no file gains
  an error. State counts are unchanged, the mid-edit census is unchanged
  (436 bad edits), and parsing takes 0.09% more instructions.

## v2.1.2 — 2026-11-20

A patch release: a scanner fix for valid strings that 2.1.0 reported as
`unterminated_quote`. No node type changes.

- The closer of a string that runs over several lines was taken for the
  next string's opener when an operator was glued to it
  (`$c ? "a\nb":"c\nd"`). A quote glued to the end of a word, a closing
  bracket or a `>` that is not `=>` cannot open a string, so it now closes
  one whatever follows it.
- A string on one line followed by an odd number of quotes was refused
  when the last quote starts a string that runs on
  (`($n ? "*":"")."</td>` then a newline). The two readings of the line
  are now compared by whether each closer they meet can be one, before the
  count is consulted.
- Measured over 15,496 files against 2.1.1: three trees change, two of
  them the FHEM files that regressed in 2.1.0 and one that already had
  errors and has fewer. The mid-edit census is unchanged (405 bad edits of
  6,534, none worse). Parsing takes 0.14% more instructions.
- Still refused: a string over several lines that ends in a space or
  punctuation with an operator outside `, ) ; ] } . =` glued to its closer.

## v2.1.1 — 2026-11-19

A patch release with no grammar or parsing change.

- 2.1.0 reached npm, crates.io and PyPI, but its Wasm build failed, so it
  has no GitHub release and no `.wasm`. The scanner called libc `strchr`,
  which a Wasm parser cannot link; it now uses its own. CI builds the Wasm
  parser on every pull request, so this cannot reach a release again. (#307)

## v2.1.0 — 2026-11-15

A minor release: one node type is new and a few children and fields
changed, listed under "Node types" below. Measured over a 12,574-file
corpus against 2.0.6: the parser table is 59% smaller, parsing takes
18% fewer instructions, 51 trees change, and 48 of those files had
parse errors before.

### New: `unterminated_quote`

- A quote whose closer never comes is now an `unterminated_quote` node,
  the operator word and the opening delimiter, and the rest of the line
  parses as code. Before, the parser errored at the quote and recovery
  kept whatever it could, often little of the file. (#290)
- For a bare `'` or `"`, a closer further down the file has to read as a
  closer. A half-typed quote used to pair with the opener of the next
  string and turn every later string in the file inside out. The closer
  is refused when the next token on its line cannot follow a term, when
  it sits on a later line glued to something other than `, ) ; ] } . =`,
  or when the rest of its line only balances if it is an opener.
  Quote-like operators (`q()`, `qq{}`, `m//`, ...) are unchanged. (#291)

Over about 6,850 simulated mid-edit buffers (a quote opened or a closer
or opener deleted in real files), the share of the tree that survives
went from 79% to 97%, and edits that keep less than 90% of it fell from
3,429 to 438.

### Faster

- The scanner asked for the column before every token, which re-walks the
  line, so long lines parsed in quadratic time. It now asks only when the
  next character could start POD. ASCII characters skip the Unicode
  table lookup. (#289)
- A file with many unclosed quote openers of one delimiter rescanned to
  the end of the file for each one. 10,000 lines of unclosed `q(` went
  from 14.2 s to 0.67 s. (#290)
- The parse table went from 5,684 states (3,610 large) to 2,368 (1,142
  large), and the compiled parser from 4.6 MB to 1.6 MB, with no change
  to valid code's trees other than those listed below. (#295 to #302)

### Fixed

- A heredoc introduced inside another heredoc's body (`@{[ <<E2 ]}` in an
  interpolating heredoc) is read first, as perl does, and its
  `heredoc_content` sits inside the outer one. Its body used to be left
  unread, and everything after it was one ERROR. (#304)
- An interpolating heredoc whose last line has an interpolation and no
  newline before the end of the file no longer hangs the parser. (#305)

### Node types

- New: `unterminated_quote`, which may appear wherever an expression can.
- `data_section` and `eof_marker` are no longer possible children of
  `block`, `block_statement`, `indirect_object`, `cstyle_for_statement`
  or `statement_label`. `__END__` and `__DATA__` end the last statement
  and the section sits at the top of the file, as before.
- `cstyle_for_statement`'s `initialiser` and `condition` fields and
  `statement_label`'s `statement` field are no longer marked required.
  The trees for valid code are the same; the schema had to allow them to
  be missing in broken input.

### Changed trees

- `try { ... } or carp(...)` under Try::Tiny now gives a two-character
  ERROR at the `or`, where 2.0.6 parsed it clean. `or` is now a reserved
  word after a term. Two files in the corpus have it.
- A file holding only `-` (perl's own `t/lib/CannotParse.pm`, a file
  meant not to compile) is now an ERROR.

### For contributors

- `benchmark/measure/` builds the parser and diffs every tree in a corpus
  against another build, counts instructions with callgrind and runs the
  mid-edit census. `benchmark/measure/states/` explains why the generator
  kept two states apart. CLAUDE.md says when to use each. (#294, #295)

## v2.0.6 — 2026-11-12

A fixes-only release: no node type, child or field was added or removed
since 2.0.5, so no query needs to change.

### Fixed: strings

- Leading whitespace inside a quote is content. The scanner skipped it as
  an extra before reading the string, so `" a"` gave a `string_content`
  covering only `a`, and a literal holding only whitespace (`' '`,
  `q{ }`, `"\t"`) had no `string_content` at all and looked like `''`.
  Patterns get the same fix: `m/ a/`'s content now starts at the space.
  Parse errors over a 2,265-module CPAN snapshot are unchanged. (#287)

## v2.0.5 — 2026-11-09

A fixes-only release: no node type, child or field was added or removed
since 2.0.4, so no query needs to change. These fixes come from parsing
every `.pl` and `.pm` file in about 30 large open-source repos (Linux,
OpenSSL, PostgreSQL, curl, Emacs, po4a and others). Each one either broke a
whole file or left MISSING nodes.

### Fixed: patterns and strings

- A `$` used as the pattern delimiter closes the pattern. In `m$...$`,
  `qr$...$` and `s$...$...$` the closing `$` was read as the start of a
  variable, so the pattern never ended; Linux's
  `scripts/get_maintainer.pl` parsed as one ERROR node. (#279)
- A sigil before `#` in a string or pattern stays literal. In `"a@#b"` or
  `/[~!@#%&*]/` the `#` was taken as a comment, which ate the rest of the
  line, closing quote and all. `#`-delimited quotes (`qq#a@#`,
  `s#a@#b#`) still close on their `#`. (#283)

### Fixed: statements and subs

- A label may stand right before a closing brace or the end of the file:
  `if ($x) { ...; DONE: }`. perl reads the `}` as an implied `;`, so the
  label marks an empty statement, the same tree as `DONE: ;`. (#280)
- `while () { ... }`, perl's infinite loop, parses as a `loop_statement`
  with no `condition` field, where it used to error with a MISSING
  condition. `until ()` stays an error, as in perl. (#281)
- A prototype may come before a sub's attributes:
  `sub f ($) :lvalue { ... }`, the order perl uses without the signatures
  feature. This works for named, forward-declared and anonymous subs.
  (#282)

### Fixed: highlighting

- An empty prototype, as in `sub test() { ... }`, is highlighted as
  punctuation. (#278)

Thanks to @gx089 for a contribution to this release.

## v2.0.4 — 2026-11-03

A fixes-only release: the node schema (node types and fields) is
byte-identical to 2.0.3, so no query needs to change.

### Fixed: interpolation

- A subscript inside a string quoted with the same bracket now parses as
  a subscript. In `qq{$h{k}}`, `qq[$a[0]]` and `qq{@h{qw(a b)}}` the
  scanner counted the subscript's opener as a nested delimiter of the
  string, so the subscript came out as plain string content. Other
  quotes (`"$o->g->{h}"`) parse as before. (#277)

## v2.0.3 — 2026-10-27

A fixes-only release: the node schema (node types and fields) is
byte-identical to 2.0.2, so no query needs to change.

### Fixed: interpolation

- A `->` that does not start a subscript after an interpolated element
  stays literal text. `"a $x->"` (arrow at the end of the string),
  `"$h{K}->Word"` and `qq($c{E}->new)` (arrow after a subscripted
  element) parsed as ERROR, and the ERROR swallowed the code around
  them. `"$x->\n"` also kept its escape sequence, which it used to lose.
  Found by parsing Znuny and Foswiki. (#276)

## v2.0.2 — 2026-10-26

A fixes-only release: the node schema (node types and fields) is
byte-identical to 2.0.1, so no query needs to change.

### Fixed: POD

- A line-initial `=` inside a string or quote-like is content, not POD.
  When a string's content started at column 0 (`print "\n` followed by a
  `====` or `=head1` line), `=letter` swallowed the rest of the file as
  POD and any other `=` ended in an ERROR. This hit every quote kind:
  `"..."`, `q{}`, `qw()`, backticks, `m{}x`, `s{}{}` and `tr{}{}`. Found
  by parsing Foswiki. (#275)

## v2.0.1 — 2026-10-26

A fixes-only release: the node schema (node types and fields) is
byte-identical to 2.0.0, so no query needs to change. Most of these fixes
stop one bad token from turning the rest of a file into ERROR. Many were
found by parsing OpenSSL's perl sources.

### Fixed: error blowups

- An unterminated quote no longer swallows the rest of the file. A quote
  opener without a closer anywhere before EOF is rejected, and the usual
  recovery limits the damage. (#264)
- A NUL byte is no longer treated as EOF in the scanner. Ending a string
  on a NUL used to dump error recovery into a quadratic slowdown: one
  0.9 ms parse took 622 ms. (#265)

### Fixed: calls

- `foo($h{x}, 1)` is a plain call again, not `foo` with indirect object
  `$h` and a `{x}` hashref. 2.0.0 regressed this common shape. perl
  rejects the indirect-object form for user subs (`myfunc($fh "x")`), so
  that reading never accepted valid code. (#267)

### Fixed: strings and regexes

- `\"` inside code interpolated into a `""` string now opens a nested
  string, as perl reads it: `"@{[ f($i, \"%rsp\") ]}"`. (#270)
- A lone `@` before an escape no longer eats the backslash, which closed
  the quote early: `"\"@\""`, `m/[@\/]/`, and the same in `tr///`.
  (#268)
- Braced regex escapes such as `\g{-1}`, `\k{name}`, `\p{L}` and
  `\N{U+41}` lex as one token, so their `}` no longer ends a `qr{...}`.
  Outside a regex, `\b`, `\B`, `\p`, `\P`, `\g` and `\k` don't take a
  braced argument: `"\b{foo}"` is a backspace followed by `{foo}`.
  (#269, #273)

### Fixed: autoquoting and punctuation variables

- `$h{-field}`, `$h{-my}`, `$h{-q}` and other `{-word}` keys autoquote as
  perl does, even when the word is a keyword, a quote-like, or starts
  with a filetest letter. `$h{-e $f}` is still a filetest, and so is
  `$h{-e<newline>}`, matching toke.c. (#271, #272)
- `${-}` names `$-`. Comments before the closing brace of a punctuation
  variable are skipped: `${- # why\n}`, `@{! #c\n}`. (#271, #272)

### Fixed: POD

- POD starts only on a line-initial `=` followed by a letter. Before this,
  a line starting with `=>`, `==`, `=~` or `= 5` was taken as POD. Some of
  those errored and some lost code without any error
  (`my $x\n= 5;`). (#272)
- A line-initial `=` that is a quote-like delimiter is no longer read as
  POD: `print q\n=head1 x=`, `s=a\n=b=`. (#272)

Thanks to Alexander Egorov (@aegoroff) and @davenonymous for contributions
to this release.

## v2.0.0 — 2026-09-06

Parentheses now have their own node, `parenthesized_expression`. That is a
breaking change to the node schema, hence the major bump -- but the audit
below found no shipped editor query that needs updating, and for most
consumers this release only fixes queries that were silently broken.

### Breaking

- `(EXPR)` in a term position now parses as `(parenthesized_expression
  (EXPR))` instead of splicing EXPR directly into its parent. 57 existing
  node types change their child/field sets as a result.

  A query naming a specific child *without* a field stops matching when
  that child is parenthesized:

      (map_grep_expression (list_expression))        no longer matches
      (map_grep_expression (parenthesized_expression (list_expression)))
      (map_grep_expression (_))                      still matches

  A `(_)` wildcard matches the wrapper itself, so its capture simply
  widens to span the parens.

- Queries matching the paren tokens of an *expression* must move to the
  wrapper:

      (binary_expression "(" @d)                     no longer matches
      (parenthesized_expression "(" @d ")" @d)

  A construct's *own* parens are unaffected: conditional_statement,
  loop_statement, function_call_expression, signature and stub_expression
  all keep their parens as direct children.

### Not affected

- Fielded patterns naming a specific child -- `left: (binary_expression)`,
  `condition: (lowprec_logical_expression)` -- missed on parenthesized
  operands in 1.x as well, so there is nothing to migrate. See Fixed.
- `list_expression` is retained. It still distinguishes `($a, $b)` from
  `($x)`, now one level in.
- Call and method `arguments:`, subscripts, blocks and anonymous
  array/hash brackets are all unchanged.
- Parser ABI is unchanged (15).

### Fixed

- Fields on parenthesized terms now resolve in the query engine at all.
  A field applied to an inlined rule (upstream tree-sitter#1526) survives
  into `tree-sitter parse` output but never reaches `query` -- so `parse`
  would print `left:` on a node that `query` could not match by that
  field. Every fielded term position was affected: binop `left:`/`right:`,
  unary `operand:`, ternary `condition:`, map/grep `list:`, and others.
  45 field positions in total stop yielding a bare `(` or `)`.
- `variable_declaration`: the `variables:` field was declared on a hidden
  rule wrapping `seq('(', body, ')')`, so it landed on the `(`, `,` and
  `)` tokens too. `my ($a, $b)` now yields `$a` and `$b`.
- `for my ($a, $b) (@list)`: the same shape in the for-initializer, fixed
  the same way.

### Downstream audit

Every `.scm` consumer of our node names found by code search was executed
against both a 1.2.1 and a 2.0.0 parser: nvim-treesitter,
nvim-treesitter-textobjects, helix, vim-matchup, rainbow-delimiters.nvim
and rhi-zone/normalize. None is in the breaking class. In particular
rainbow-delimiters' `(conditional_statement "(" ")")` matches identically
before and after, since those are the `if` header's own parens.

Our own textobjects.scm *gains* matches it was silently missing:
`assignment.rhs` on `my $y = ($a)` previously matched nothing at all.

### Packaging

- The npm package declared `peerDependencies: {"tree-sitter": "^0.22.0"}`
  while shipping an ABI 15 parser, which that runtime cannot load:
  node-tree-sitter 0.22.x vendors core ABI 14 (min compatible 13), and
  ABI 15 needs 0.25.0 or newer. Corrected to `>=0.25.0`. This can change
  resolution for npm consumers, and is part of why this release is major.
- `tree-sitter.json` metadata.version had never been bumped and reported
  1.0.0 through every release up to 1.2.1. It now tracks the real version.
