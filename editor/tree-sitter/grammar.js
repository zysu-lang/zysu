/// <reference types="tree-sitter-cli/dsl" />

const PREC = {
  or: 1,
  and: 2,
  equal: 3,
  compare: 4,
  pipe: 5,
  range: 6,
  concat: 7,
  bit_or: 8,
  bit_xor: 9,
  bit_and: 10,
  shift: 11,
  add: 12,
  multiply: 13,
  unary: 14,
  power: 15,
  call: 16,
};

const commaSep1 = (rule) => seq(rule, repeat(seq(',', rule)));
const commaSep = (rule) => optional(commaSep1(rule));

module.exports = grammar({
  name: 'zysu',

  externals: ($) => [$._newline, $.string_content, $.assembly_line, $._error_sentinel, $._copy],

  extras: ($) => [/[ \t\r\n]/, $.comment],

  word: ($) => $.identifier,

  conflicts: ($) => [
    [$.block],
    [$.function_type_parameter, $.parenthesized_type],
    [$._signature],
    [$.type_declaration],
    [$.if],
  ],

  supertypes: ($) => [$._expression, $._type],

  rules: {
    source_file: ($) => repeat($._top_item),

    _top_item: ($) => choice($.import, $.from_import, $.module, $.function, $.protocol, $.implementation, $.named_struct_declaration),

    annotation: ($) =>
      prec.right(
        seq(
          '@',
          optional(seq(field('module', $.module_name), '.')),
          field('name', $.identifier),
          optional(seq('(', optional(seq(commaSep1($.annotation_option), optional(','))), ')')),
        ),
      ),

    annotation_option: ($) =>
      choice(
        seq(field('name', $.key), field('value', $._option_value)),
        prec(1, field('name', $.identifier)),
        field('value', $._option_value),
      ),

    _option_value: ($) => choice($._expression, $._reference),

    // The name of a module, or a list or a tuple that starts with one.
    _reference: ($) => choice($.module_name, $.reference_list, $.reference_tuple),

    reference_list: ($) => seq('[', $._reference, repeat(seq(',', $._option_value)), ']'),

    reference_tuple: ($) => seq('{', $._reference, repeat(seq(',', $._option_value)), '}'),

    annotation_declaration: ($) =>
      seq(
        optional(field('visibility', 'pub')),
        'annotation',
        field('name', $.module_name),
        optional(field('parameters', $.type_parameters)),
        repeat1(seq(',', field('option', $.key), field('value', choice($.atom, $.list, $.identifier, $.module_name, $.boolean)))),
        'do',
        optional(seq($.field_declaration, repeat(seq(choice(',', $._newline), $.field_declaration)), optional(','))),
        'end',
      ),

    comment: (_) => token(seq('#', /[^\n]*/)),

    module: ($) =>
      seq(repeat($.annotation), 'mod', field('name', choice($.module_name, $.identifier)), 'do', repeat($._module_item), 'end'),

    _module_item: ($) =>
      choice(
        $.type_declaration,
        $.struct_declaration,
        $.named_struct_declaration,
        $.annotation_declaration,
        $.global_declaration,
        $.constant_declaration,
        $.assembly_function,
        $.unsupported_function,
        $.function,
        $.extern,
        $.protocol,
        $.implementation,
        $.derive,
        $.test,
      ),

    // `zysu test`: only for the files of tests/.
    test: ($) => seq(repeat($.annotation), 'test', field('name', $.string), 'do', optional($.block), 'end'),

    import_path: (_) => token(/([a-z_][a-z0-9_]*\.)*([a-z_][a-z0-9_]*|[A-Z][A-Za-z0-9]*)/),

    import: ($) =>
      seq('import', field('path', $.import_path), optional(seq('as', field('as', choice($.module_name, $.identifier))))),

    from_import: ($) =>
      seq(
        'from',
        field('path', $.import_path),
        'import',
        '{',
        commaSep1($.import_item),
        '}',
        optional(seq('as', field('as', choice($.module_name, $.identifier)))),
      ),

    import_item: ($) =>
      seq(
        field('name', choice($.module_name, $.identifier)),
        optional(seq('as', field('as', choice($.module_name, $.identifier)))),
      ),

    type_declaration: ($) =>
      seq(
        repeat($.annotation),
        optional(field('visibility', 'pub')),
        'type',
        field('name', $.module_name),
        optional(field('parameters', $.type_parameters)),
        '=',
        optional(seq(repeat($.annotation), '|')),
        field('type', $._type),
        // An annotation here is of the next alternative or of the next item: only what follows it tells.
        repeat(seq(repeat1($.annotation), '|', field('type', $._type))),
      ),

    type_parameters: ($) => seq('(', commaSep1($.identifier), ')'),

    struct_declaration: ($) =>
      seq(repeat($.annotation), optional(field('visibility', 'pub')), 'struct', commaSep1($.field_declaration)),

    named_struct_declaration: ($) =>
      seq(
        repeat($.annotation),
        optional(field('visibility', 'pub')),
        'struct',
        field('name', $.module_name),
        optional(field('parameters', $.type_parameters)),
        'do',
        optional(seq($.field_declaration, repeat(seq(choice(',', $._newline), $.field_declaration)), optional(choice(',', $._newline)))),
        optional($.derive),
        'end',
      ),

    derive: ($) => seq('derive', commaSep1(field('protocol', $.module_name))),

    global_declaration: ($) =>
      seq(
        optional(field('storage', 'thread')),
        field('kind', 'var'),
        field('name', $.key),
        field('type', $._type),
        '=',
        field('value', choice($.process_operation, $._expression)),
      ),

    constant_declaration: ($) =>
      seq(
        optional(field('visibility', 'pub')),
        'const',
        field('name', $.key),
        field('type', $._type),
        '=',
        field('value', $._expression),
      ),

    field_declaration: ($) =>
      seq(
        repeat($.annotation),
        optional('hidden'),
        field('name', $.key),
        field('type', $._type),
        optional(seq('=', field('default', $._expression))),
      ),

    function: ($) =>
      seq(
        repeat($.annotation),
        optional(field('visibility', 'pub')),
        optional(field('compile', 'compile')),
        'fn',
        $._signature,
        optional(seq('as', field('link', $.string))),
        $._body,
      ),

    assembly_function: ($) =>
      seq(
        optional(field('visibility', 'pub')),
        'asm',
        '(',
        '@',
        field('architecture', $.identifier),
        '.',
        field('dialect', $.identifier),
        ')',
        'fn',
        $._signature,
        optional(seq('as', field('link', $.string))),
        'do',
        repeat($.assembly_line),
        'end',
      ),

    _signature: ($) =>
      seq(
        field('name', $.identifier),
        field('parameters', $.parameters),
        '::',
        field('return_type', $._type),
        optional(seq('receives', field('receives', $._type))),
        optional(seq('when', commaSep1($.constraint))),
      ),

    parameters: ($) => seq('(', commaSep($.parameter), ')'),

    parameter: ($) => seq(repeat($.annotation), choice($._value_parameter, $.type_parameter)),

    type_parameter: ($) => seq('type', field('name', $.identifier)),

    _value_parameter: ($) =>
      seq(
        optional(choice('sink', 'inout', 'shared', 'const')),
        field('name', $.key),
        field('type', $._type),
        optional(seq('=', field('default', $._expression))),
      ),

    extern_parameters: ($) => seq('(', commaSep(choice($.parameter, alias('...', $.variadic))), ')'),

    constraint: ($) => seq(field('variable', $.key), field('protocol', $.module_name)),

    _body: ($) =>
      choice(
        seq('do', optional(field('body', $.block)), 'end'),
        seq(',', 'do:', field('body', $._expression)),
      ),

    extern: ($) =>
      seq(
        'extern',
        field('abi', $.string),
        optional(seq(',', 'library:', field('library', $.string))),
        'do',
        repeat($.extern_function),
        'end',
      ),

    extern_function: ($) =>
      seq(
        optional('pub'),
        'fn',
        field('name', $.identifier),
        field('parameters', $.extern_parameters),
        '::',
        field('return_type', $._type),
        optional(seq('as', field('link', $.string))),
      ),

    unsupported_function: ($) =>
      seq(
        optional(field('visibility', 'pub')),
        'unsupported',
        'fn',
        $._signature,
        ',',
        'because:',
        field('reason', $.string),
      ),

    protocol: ($) =>
      seq('protocol', field('name', $.module_name), 'do', repeat(choice($.protocol_function, $.annotation_slots)), 'end'),

    annotation_slots: ($) => seq('annotations', commaSep1(field('slot', $.identifier))),

    annotation_fills: ($) =>
      seq('annotations', commaSep1(seq(field('slot', $.key), field('type', $._type)))),

    protocol_function: ($) => seq(optional(field('compile', 'compile')), 'fn', $._signature),

    implementation: ($) =>
      seq(
        'impl',
        field('protocol', $.module_name),
        ',',
        'for:',
        field('for', $._type),
        optional(seq('when', commaSep1($.constraint))),
        'do',
        repeat(choice($.implementation_function, $.annotation_fills, $.named_struct_declaration)),
        'end',
      ),

    implementation_function: ($) =>
      seq(
        optional(field('visibility', 'pub')),
        optional(field('compile', 'compile')),
        'fn',
        field('name', $.identifier),
        field('parameters', $.implementation_parameters),
        optional(seq('::', field('return_type', $._type))),
        optional(seq('when', commaSep1($.constraint))),
        $._body,
      ),

    implementation_parameters: ($) => seq('(', commaSep(choice($.implementation_parameter, $.type_parameter)), ')'),

    implementation_parameter: ($) =>
      choice(
        seq(optional(choice('sink', 'inout')), field('name', $.identifier)),
        seq(optional(choice('sink', 'inout', 'shared', 'const')), field('name', $.key), field('type', $._type)),
      ),

    _type: ($) =>
      choice(
        $.named_type,
        $.type_variable,
        $.atom,
        $.tuple_type,
        $.list_type,
        $.map_type,
        $.function_type,
        $.parenthesized_type,
        $.optional_type,
        $.union_type,
      ),

    union_type: ($) => prec.left(1, seq($._type, '|', $._type)),

    optional_type: ($) => prec(3, seq($._type, '?')),

    named_type: ($) =>
      prec.right(
        seq(
          optional(seq(field('space', $.identifier), '.')),
          field('name', $.module_name),
          optional(field('arguments', $.type_arguments)),
        ),
      ),

    type_arguments: ($) => seq('(', commaSep1($._type), ')'),

    type_variable: ($) => choice($.identifier, $.slot_type),

    slot_type: ($) => seq(field('owner', $.identifier), '.', field('slot', $.identifier)),

    tuple_type: ($) => seq('{', commaSep($._type), '}'),

    list_type: ($) => seq('[', field('item', $._type), ']'),

    map_type: ($) => seq('%', '{', field('key', $._type), '=>', field('value', $._type), '}'),

    function_type: ($) =>
      prec.right(2, seq('(', commaSep($.function_type_parameter), ')', '->', field('return_type', $._type))),

    function_type_parameter: ($) => seq(optional('sink'), $._type),

    parenthesized_type: ($) => seq('(', $._type, ')'),

    block: ($) => seq($._statement, repeat(seq($._newline, $._statement))),

    _statement: ($) => choice($.typed_match, $.match, $.process_operation, $._expression),

    typed_match: ($) =>
      seq(
        field('kind', choice('let', 'var', 'const')),
        field('name', $.key),
        field('type', $._type),
        '=',
        field('value', choice($.process_operation, $._expression)),
      ),

    match: ($) =>
      seq(
        optional(field('kind', choice('let', 'var'))),
        field('pattern', $._expression),
        optional(seq(':', field('type', $._type))),
        '=',
        field('value', choice($.process_operation, $._expression)),
      ),

    // `call pid, fn r -> {:get, r} end, timeout: 1000`
    process_operation: ($) =>
      prec.right(seq(field('operation', $.process_word), commaSep1(choice($._expression, $.named_argument)))),

    type_name: ($) => prec(-1, $.module_name),

    process_word: (_) =>
      choice('send', 'reply', 'spawn', 'spawn_link', 'spawn_monitor', 'call', 'try_call'),

    _expression: ($) =>
      choice(
        $.integer,
        $.float,
        $.string,
        $.atom,
        $.boolean,
        $.nil,
        $.identifier,
        $.type_name,
        $.binary_expression,
        $.unary_expression,
        $.copy_expression,
        $.assertion,
        $.call,
        $.remote_call,
        $.module_member,
        $.process_call,
        $.field_access,
        $.index,
        $.method_call,
        $.capture,
        $.inout_argument,
        $.tuple,
        $.list,
        $.struct,
        $.short_struct,
        $.map,
        $.parenthesized_expression,
        $.anonymous_function,
        $.case,
        $.if,
        $.cond,
        $.with,
        $.receive,
        $.while,
        $.for,
      ),

    binary_expression: ($) => {
      const table = [
        [prec.left, PREC.or, 'or'],
        [prec.left, PREC.and, 'and'],
        [prec.left, PREC.equal, choice('==', '!=')],
        [prec.left, PREC.compare, choice('<', '<=', '>', '>=')],
        [prec.left, PREC.pipe, '|>'],
        [prec.left, PREC.range, choice('..', '...')],
        [prec.right, PREC.concat, choice('++', '<>')],
        [prec.left, PREC.bit_or, '|||'],
        [prec.left, PREC.bit_xor, '^^^'],
        [prec.left, PREC.bit_and, '&&&'],
        [prec.left, PREC.shift, choice('<<<', '>>>')],
        [prec.left, PREC.add, choice('+', '-', '+%', '-%')],
        [prec.left, PREC.multiply, choice('*', '/', '*%')],
        [prec.right, PREC.power, '**'],
      ];
      return choice(
        ...table.map(([assoc, level, operator]) =>
          assoc(
            level,
            seq(field('left', $._expression), field('operator', operator), field('right', $._expression)),
          ),
        ),
      );
    },

    unary_expression: ($) =>
      prec(PREC.unary, seq(field('operator', choice('-', 'not', '~~~')), field('operand', $._expression))),

    assertion: ($) => prec.right(-1, seq('assert', field('value', $._expression))),

    copy_expression: ($) =>
      prec(PREC.unary, seq(field('operator', alias($._copy, 'copy')), field('operand', $._expression))),

    call: ($) =>
      prec(PREC.call, seq(field('function', $._expression), field('arguments', $.arguments))),

    remote_call: ($) =>
      prec(
        PREC.call + 1,
        seq(field('module', $.module_name), '.', field('function', $.identifier), field('arguments', $.arguments)),
      ),

    // `Shop.limit`: a const of a module, or in an option of an annotation the name of a function.
    module_member: ($) => prec(PREC.call, seq(field('module', $.module_name), '.', field('name', $.identifier))),

    process_call: ($) =>
      prec(PREC.call + 1, seq(field('operation', $.process_word), field('arguments', $.arguments))),

    index: ($) =>
      prec(PREC.call, seq(field('value', $._expression), '[', field('position', $._expression), ']')),

    field_access: ($) =>
      prec(PREC.call, seq(field('value', $._expression), '.', field('field', choice($.identifier, alias(/[A-Z][A-Za-z0-9]*/, $.identifier))))),

    method_call: ($) =>
      prec(
        PREC.call + 1,
        seq(field('value', $._expression), '.', field('method', $.identifier), field('arguments', $.arguments)),
      ),

    optional_argument: ($) => seq(field('type', $.module_name), '?'),

    arguments: ($) => prec(1, seq('(', commaSep(choice($._expression, $.named_argument, $.optional_argument)), ')')),

    named_argument: ($) => seq(field('name', $.key), field('value', $._expression)),

    capture: ($) =>
      seq(
        '&',
        optional(seq(field('space', $.identifier), '.', field('module', $.module_name), '.')),
        optional(seq(field('module', choice($.module_name, $.identifier)), '.')),
        field('function', $.identifier),
        '/',
        field('arity', $.integer),
      ),

    inout_argument: ($) => prec(-1, seq('&', field('name', $.identifier))),

    tuple: ($) => seq('{', commaSep($._expression), '}'),

    // The type of a list given as an argument, `text([Int?])`, is read as a list too.
    list: ($) =>
      seq('[', optional(seq(commaSep1(choice($._expression, $.optional_argument)), optional(seq('|', field('tail', $._expression))))), ']'),

    struct: ($) =>
      seq(
        '%',
        optional(seq(field('space', $.identifier), '.')),
        field('name', $.module_name),
        '{',
        optional(seq(field('base', $._expression), '|')),
        commaSep($.field),
        '}',
      ),

    short_struct: ($) =>
      seq('%', '{', optional(seq(field('base', $._expression), '|')), commaSep1($.field), '}'),

    map: ($) => seq('%', '{', commaSep($.map_entry), '}'),

    // The type of a map given as an argument, `decode(%{String => Int?})`, is read as a map too.
    map_entry: ($) =>
      seq(field('key', $._expression), '=>', field('value', choice($._expression, $.optional_argument))),

    field: ($) => seq(field('name', $.key), field('value', $._expression)),

    parenthesized_expression: ($) => seq('(', $._expression, ')'),

    anonymous_function: ($) =>
      seq(
        'fn',
        commaSep($.function_parameter),
        '->',
        optional(field('body', $.block)),
        'end',
      ),

    function_parameter: ($) =>
      choice(field('name', $.identifier), seq(field('name', $.key), field('type', $._type))),

    case: ($) =>
      seq(
        'case',
        field('subject', $._expression),
        optional(seq('with_timeout', field('timeout', $._expression))),
        'do',
        $._case_clauses,
        'end',
      ),

    _case_clauses: ($) => seq($._case_clause, repeat(seq($._newline, $._case_clause))),

    _case_clause: ($) => choice($.clause, $.exception_clause),

    // `exception :reason, detail -> ...`
    exception_clause: ($) =>
      seq(
        'exception',
        field('reason', choice($.atom, $.identifier)),
        optional(seq(',', field('detail', $._expression))),
        optional(seq('when', field('guard', $._expression))),
        '->',
        field('body', $.block),
      ),

    _clauses: ($) => seq($.clause, repeat(seq($._newline, $.clause))),

    clause: ($) =>
      seq(
        field('pattern', $._expression),
        optional(seq('when', field('guard', $._expression))),
        '->',
        field('body', $.block),
      ),

    if: ($) =>
      choice(
        seq(
          'if',
          '(', field('condition', $._expression), ')',
          'do',
          optional(field('consequence', $.block)),
          optional(seq('else', optional(field('alternative', $.block)))),
          'end',
        ),
        seq(
          'if',
          '(', field('condition', $._expression), ')',
          ',',
          'do:',
          field('consequence', $._expression),
          optional(seq(',', 'else:', field('alternative', $._expression))),
        ),
      ),

    while: ($) =>
      seq('while', '(', field('condition', $._expression), ')', 'do', optional(field('body', $.block)), 'end'),

    // What each item of a `for` is taken apart with. One that may leave an item out is read too, and told by the compiler.
    _item_pattern: ($) =>
      choice(
        $.tuple,
        $.struct,
        $.short_struct,
        $.list,
        $.string,
        $.atom,
        $.integer,
        $.boolean,
        $.nil,
        $.binary_expression,
        $.parenthesized_expression,
      ),

    for: ($) =>
      seq(
        'for',
        '(',
        choice(field('name', $.identifier), field('pattern', $._item_pattern)),
        'in',
        field('source', $._expression),
        ')',
        'do',
        optional(field('body', $.block)),
        'end',
      ),

    cond: ($) => seq('cond', 'do', $.cond_clause, repeat(seq($._newline, $.cond_clause)), 'end'),

    cond_clause: ($) =>
      seq(field('condition', $._expression), '->', field('body', $.block)),

    with: ($) =>
      seq(
        'with',
        commaSep1($.with_step),
        'do',
        optional(field('body', $.block)),
        optional(seq('else', $._clauses)),
        'end',
      ),

    with_step: ($) =>
      seq(
        field('pattern', $._expression),
        choice(seq(optional(seq('when', field('guard', $._expression))), '<-'), '='),
        field('value', $._expression),
      ),

    receive: ($) =>
      seq('receive', 'do', optional($._clauses), optional($.after), 'end'),

    after: ($) =>
      seq('after', field('timeout', $._expression), '->', field('body', $.block)),

    string: ($) =>
      choice(
        seq('"', repeat(choice($.string_content, $.escape_sequence, $.interpolation)), '"'),
        $.raw_string,
      ),

    raw_string: (_) => token(/r"[^"]*"/),

    escape_sequence: (_) =>
      token.immediate(seq('\\', choice(/[ntr0\\"#]/, /x[0-9a-fA-F]{2}/, /u\{[0-9a-fA-F]+\}/))),

    interpolation: ($) => seq(token.immediate(prec(1, '#{')), $._expression, '}'),

    integer: (_) => token(choice(/0x[0-9a-fA-F_]+/, /0o[0-7_]+/, /0b[01_]+/, /[0-9][0-9_]*/)),

    float: (_) => token(/[0-9][0-9_]*\.[0-9][0-9_]*([eE][+-]?[0-9]+)?/),

    boolean: (_) => choice('true', 'false'),

    nil: (_) => 'nil',

    // A hyphen at the end of the name is a piece of its own, for here the arrow of `:a->1` is longer and wins.
    atom: (_) =>
      seq(
        token(seq(':', /[A-Za-z_][A-Za-z0-9_]*(-+[A-Za-z0-9_]+)*[?!]?/)),
        optional(token.immediate('-')),
      ),

    key: (_) => token(seq(choice(/[a-z_][A-Za-z0-9_]*[?!]?/, /[A-Z][A-Za-z0-9]*/), ':')),

    module_name: (_) => token(/[A-Z][A-Za-z0-9]*(\.[A-Z][A-Za-z0-9]*)*/),

    identifier: (_) => /[a-z_][A-Za-z0-9_]*[?!]?/,
  },
});
