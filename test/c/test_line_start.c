/* The scanner must not ask tree-sitter for the column once per token.
 *
 * get_column goes back to the start of the line and reads up to the lexer
 * again, so a question asked at every `=` made a one-line literal cost its
 * length squared.  A tree can't show that, so this drives the scanner over a
 * lexer that counts the calls.
 *
 *   cc -std=c11 -Wall -Werror -I src test/c/test_line_start.c && ./a.out
 */
#include <stdio.h>

#include "../../src/scanner.c"

typedef struct {
  TSLexer api; /* first: the scanner's lexer is this struct */
  const char *text;
  unsigned pos, end;
  int column_reads;
} FakeLexer;

static void fake_advance(TSLexer *l, bool skip) {
  FakeLexer *f = (FakeLexer *)l;
  (void)skip;
  if (f->text[f->pos]) f->pos++;
  l->lookahead = f->text[f->pos];
}

static void fake_mark_end(TSLexer *l) { ((FakeLexer *)l)->end = ((FakeLexer *)l)->pos; }

static uint32_t fake_get_column(TSLexer *l) {
  FakeLexer *f = (FakeLexer *)l;
  unsigned start = f->pos;
  f->column_reads++;
  while (start && f->text[start - 1] != '\n') start--;
  return f->pos - start;
}

static bool fake_at_range_start(const TSLexer *l) { return ((const FakeLexer *)l)->pos == 0; }

static bool fake_eof(const TSLexer *l) {
  const FakeLexer *f = (const FakeLexer *)l;
  return !f->text[f->pos];
}

static int failures;

/* Scan for POD at `pos` of `text`, as after a term. */
static void check(const char *what, const char *text, unsigned pos, bool want_pod, int max_reads) {
  FakeLexer f = {.text = text, .pos = pos};
  f.api.lookahead = text[pos];
  f.api.advance = fake_advance;
  f.api.mark_end = fake_mark_end;
  f.api.get_column = fake_get_column;
  f.api.is_at_included_range_start = fake_at_range_start;
  f.api.eof = fake_eof;

  bool valid[TOKEN_ERROR + 1] = {false};
  valid[TOKEN_POD] = true;
  valid[TOKEN_HEREDOC_START] = true;

  void *scanner = tree_sitter_perl_external_scanner_create();
  bool pod = tree_sitter_perl_external_scanner_scan(scanner, &f.api, valid) &&
             f.api.result_symbol == TOKEN_POD;
  tree_sitter_perl_external_scanner_destroy(scanner);

  if (pod != want_pod || f.column_reads > max_reads) {
    printf("not ok - %s: pod %d, column read %d times\n", what, pod, f.column_reads);
    failures++;
  }
}

int main(void) {
  check("a spaced =>", "k => 1", 1, false, 0);
  check("a glued =>", "k=>1", 1, false, 0);
  check("a glued = before a word", "$x=foo", 2, false, 0);
  check("an indented = on a new line", "$x\n  =foo", 2, false, 0);
  check("POD on a new line", "$x\n=pod\n\n=cut\n", 2, true, 0);
  check("POD after blank lines", "$x\n \n\n=pod\n\n=cut\n", 2, true, 0);
  check("POD at the start of the file", "=pod\n\n=cut\n", 0, true, 1);

  if (failures) return 1;
  printf("ok\n");
  return 0;
}
