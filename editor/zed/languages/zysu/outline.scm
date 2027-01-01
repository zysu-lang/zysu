(module
  "mod" @context
  name: (module_name) @name) @item

(test
  "test" @context
  name: (string) @name) @item

(protocol
  "protocol" @context
  name: (module_name) @name) @item

(implementation
  "impl" @context
  protocol: (module_name) @name) @item

(type_declaration
  "pub"? @context
  "type" @context
  name: (module_name) @name) @item

(struct_declaration
  "pub"? @context
  "struct" @name) @item

(named_struct_declaration
  "pub"? @context
  "struct" @context
  name: (module_name) @name) @item

(annotation_declaration
  "pub"? @context
  "annotation" @context
  name: (module_name) @name) @item

(function
  "pub"? @context
  "compile"? @context
  "fn" @context
  name: (identifier) @name
  parameters: (parameters) @context) @item

(protocol_function
  "fn" @context
  name: (identifier) @name
  parameters: (parameters) @context) @item

(implementation_function
  "fn" @context
  name: (identifier) @name) @item

(assembly_function
  "pub"? @context
  "asm" @context
  "fn" @context
  name: (identifier) @name
  parameters: (parameters) @context) @item

(global_declaration
  "var" @context
  name: (key) @name) @item

(constant_declaration
  "pub"? @context
  "const" @context
  name: (key) @name) @item
