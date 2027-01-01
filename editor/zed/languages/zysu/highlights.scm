(comment) @comment

(integer) @number
(float) @number
(boolean) @boolean
(nil) @constant @constant.builtin
(atom) @string.special.symbol @constant

(string) @string
(escape_sequence) @string.escape
(interpolation
  "#{" @punctuation.special
  "}" @punctuation.special) @embedded

(identifier) @property @variable
(module_name) @type
(type_variable (identifier) @type)

(key) @property

(module name: (identifier) @type)
(module name: (module_name) @type)
(import path: (import_path) @type)
(from_import path: (import_path) @type)
(import as: (_) @type)
(from_import as: (_) @type)
(named_type space: (identifier) @type)
(struct space: (identifier) @type)
(capture space: (identifier) @type)
(remote_call module: (module_name) @type)
(module_member module: (module_name) @type name: (identifier) @constant)
(method_call value: (identifier) @type)

(parameter name: (key) @string.special @variable.parameter)
(implementation_parameter name: (_) @string.special @variable.parameter)
(function_parameter name: (_) @string.special @variable.parameter)

(global_declaration name: (key) @string.special @variable.special)
(constant_declaration name: (key) @string.special @constant)
(typed_match name: (key) @variable)

(function name: (identifier) @function)
(assembly_function
  architecture: (identifier) @constant
  dialect: (identifier) @constant
  name: (identifier) @function)
(assembly_line) @embedded
(extern_function name: (identifier) @function)
(protocol_function name: (identifier) @function)
(implementation_function name: (identifier) @function)
(call function: (identifier) @function)
(remote_call function: (identifier) @function)
(method_call method: (identifier) @function)
(capture module: (_) @type)
(capture function: (identifier) @function)
(unsupported_function name: (identifier) @function)

(process_word) @keyword
((call function: (identifier) @keyword)
  (#any-of? @keyword "raise" "exit"))

(type_name) @type
(type_parameter name: (identifier) @type)

(annotation "@" @attribute)
(annotation name: (identifier) @attribute)
(annotation module: (module_name) @type)
(annotation_option name: (identifier) @property)
(annotation_declaration name: (module_name) @type)

[
  "mod"
  "asm"
  "extern"
  "protocol"
  "impl"
  "struct"
  "annotation"
  "pub"
  "type"
  "import"
  "from"
  "as"
  "receives"
  "when"
  "do"
  "end"
  "fn"
  "let"
  "var"
  "while"
  "for"
  "in"
  "case"
  "if"
  "else"
  "cond"
  "with"
  "receive"
  "after"
  "exception"
  "with_timeout"
  "test"
  "assert"
  "do:"
  "else:"
  "for:"
  "unsupported"
  "compile"
  "annotations"
  "derive"
  "thread"
  "library:"
  "because:"
] @keyword

[
  "sink"
  "inout"
  "shared"
  "const"
  "hidden"
  "@"
] @attribute

[
  "and"
  "or"
  "not"
  "copy"
] @keyword.operator

[
  "="
  "=="
  "!="
  "<"
  "<="
  ">"
  ">="
  "|>"
  "++"
  "<>"
  "+"
  "-"
  "*"
  "+%"
  "-%"
  "*%"
  "**"
  ".."
  "..."
  "/"
  "&&&"
  "|||"
  "^^^"
  "~~~"
  "<<<"
  ">>>"
  "|"
  "->"
  "=>"
  "<-"
  "::"
  "?"
  "&"
  "%"
] @operator

[
  "("
  ")"
  "["
  "]"
  "{"
  "}"
] @punctuation.bracket

[
  ","
  "."
] @punctuation.delimiter

; Before a parameter it is as `sink`, and here as `let`.
(constant_declaration "const" @keyword)
(typed_match "const" @keyword)
