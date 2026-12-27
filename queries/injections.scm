; an injections.scm file for nvim-treesitter
((comment) @injection.content
 (#set! injection.language "comment"))
 
((pod) @injection.content
 (#set! injection.language "pod"))

((substitution_regexp
  (replacement) @injection.content
  (substitution_regexp_modifiers) @_modifiers)
    ; match if there's a single `e` in the modifiers list
  (#match? @_modifiers "e")
  (#not-match? @_modifiers "e.*e")
  ; the variables are nodes of their own: without them the code has holes
  (#set! injection.language "perl")
  (#set! injection.include-children))

; inject a language into a heredoc body based on its terminator, so
; `my $q = <<SQL; ... SQL` highlights the body as SQL, `<<HTML` as HTML, etc.
((heredoc_content
  (heredoc_end) @injection.language) @injection.content)
