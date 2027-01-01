[
  (module)
  (named_struct_declaration)
  (protocol)
  (implementation)
  (extern)
  (function)
  (assembly_function)
  (implementation_function)
  (anonymous_function)
  (case)
  (if)
  (cond)
  (with)
  (receive)
  (while)
  (for)
] @indent

(_ "do" "end" @end) @indent
(anonymous_function "end" @end)
(if "else" @outdent)
(with "else" @outdent)
(receive (after) @outdent)

(clause "->" @indent)
(cond_clause "->" @indent)

(tuple "}" @end) @indent
(list "]" @end) @indent
(struct "}" @end) @indent
(arguments ")" @end) @indent
(parameters ")" @end) @indent
