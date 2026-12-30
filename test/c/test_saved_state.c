/* The scanner's saved state holds only what the scanner set.  The runtime
 * compares saved states byte for byte, so a stray byte of padding makes equal
 * states differ.
 *
 *   cc -std=c11 -Wall -Werror -I src test/c/test_saved_state.c -o t && ./t
 */
#include <stdio.h>

#include "../../src/scanner.c"

static int failures = 0;

static void check(const char *what, bool ok) {
  if (ok) return;
  printf("FAILED: %s\n", what);
  failures++;
}

int main(void) {
  /* memory with a byte pattern of its own wherever the scanner sets nothing */
  LexerState *state = tree_sitter_perl_external_scanner_create();
  TSPQuote quote;
  memset(&quote, 0xAA, sizeof quote);
  quote.open = '(', quote.close = ')', quote.count = 2, quote.escaped = true;
  quote.x_flag = X_PRESENT, quote.in_class = false, quote.in_comment = true;
  array_reserve(&state->quotes, 1);
  memcpy(state->quotes.contents, &quote, sizeof quote);
  state->quotes.size = 1;

  HeredocEntry *entry = &state->heredoc_queue[0];
  memset(entry, 0xAA, sizeof *entry);
  entry->interpolates = true, entry->indents = false, entry->started = true;
  tspstring_reset(&entry->delim);
  tspstring_push(&entry->delim, 'E');
  tspstring_push(&entry->delim, 'O');
  state->heredoc_count = 1;
  state->heredoc_state = HEREDOC_START;

  static const unsigned char want[] = {
    1,                                      /* one quote */
    '(', 0, 0, 0, ')', 0, 0, 0, 2, 0, 0, 0, /* open, close, count */
    1 | 1 << 2 | X_PRESENT << 3,           /* escaped, in_comment, x_flag */
    HEREDOC_START, 1,                       /* one heredoc */
    1, 0, 1,                                /* interpolates, indents, started */
    2, 0, 0, 0, 'E', 0, 0, 0, 'O', 0, 0, 0, /* its delimiter, no further than its length */
    SENT_NOTHING, 0, 0,                     /* prev_sent, ended_line, no unclosed delimiter */
  };
  char saved[TREE_SITTER_SERIALIZATION_BUFFER_SIZE];
  unsigned size = tree_sitter_perl_external_scanner_serialize(state, saved);
  check("saved size", size == sizeof want);
  check("saved bytes", size == sizeof want && memcmp(saved, want, size) == 0);

  LexerState *back = tree_sitter_perl_external_scanner_create();
  tree_sitter_perl_external_scanner_deserialize(back, saved, size);
  TSPQuote *q = array_get(&back->quotes, 0);
  check("loaded quote", back->quotes.size == 1 && q->open == '(' && q->close == ')' && q->count == 2 && q->escaped &&
                            q->x_flag == X_PRESENT && !q->in_class && q->in_comment);
  HeredocEntry *e = &back->heredoc_queue[0];
  check("loaded heredoc", back->heredoc_count == 1 && back->heredoc_state == HEREDOC_START && e->interpolates &&
                              !e->indents && e->started && tspstring_eq(&e->delim, &entry->delim));

  /* a parse starts from an empty state, whatever the last one ended on */
  back->prev_sent = SENT_RECOVERY;
  tree_sitter_perl_external_scanner_deserialize(back, NULL, 0);
  check("a new parse", back->prev_sent == SENT_NOTHING && back->quotes.size == 0 && back->heredoc_count == 0);

  tree_sitter_perl_external_scanner_destroy(state);
  tree_sitter_perl_external_scanner_destroy(back);
  if (failures == 0) printf("ok\n");
  return failures != 0;
}
