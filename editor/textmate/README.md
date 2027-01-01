# Zysu TextMate grammar

`zysu.tmLanguage.json` highlights `.sz` files in editors that use TextMate
grammars (TextMate, Sublime Text, VS Code) and gives GitHub's Linguist the
grammar it needs. The scope is `source.zysu`. It follows the Zed grammar in
`editor/zed/languages/zysu/highlights.scm`; the tree-sitter grammar stays the
one the LSP and Zed use.

| Token | Scope |
|---|---|
| `# ...` | `comment.line.number-sign.zysu` |
| `"text#{expr}text"` | `string.quoted.double.zysu`, escapes, `meta.interpolation.zysu` |
| `:ok`, `:add` | `constant.other.symbol.zysu` |
| `true`, `false`, `nil` | `constant.language.boolean.zysu`, `constant.language.nil.zysu` |
| numbers | `constant.numeric.float.zysu`, `constant.numeric.integer.zysu` |
| keywords, `do:` and `else:` | `keyword.control.zysu` |
| `and`, `or`, `not`, `copy` | `keyword.operator.word.zysu` |
| `send`, `call`, `spawn`, `reply`, `try_call` and the like | `keyword.other.process.zysu` |
| `sink`, `inout`, `shared`, `const`, `hidden` | `storage.modifier.zysu` |
| `@annotation` | `entity.other.attribute-name.zysu` |
| `fn name(`, `module.fn(` | `entity.name.function.zysu` |
| `Type`, `Module.Type` | `entity.name.type.zysu` |
| `field:`, parameters | `variable.other.member.zysu` |
| `mod Name`, import paths | `entity.name.type.module.zysu`, `entity.name.namespace.zysu` |

## Editors

- VS Code: put the file in a small extension under `syntaxes/zysu.tmLanguage.json`
  and point a `zysu` language contribution at it.
- Sublime Text: copy the file to `Packages/Zysu/Zysu.tmLanguage`; Sublime
  loads `.tmLanguage` files.
- TextMate: bundle it as a `.tmbundle` with this file.

The grammar was checked with `vscode-textmate` and Oniguruma against
`examples/tour.sz`, `examples/web_server.sz` and generated edge cases. It does
not highlight the inside of `asm` blocks.

## GitHub

GitHub does not read this file from a repository. Its highlighting comes from
[Linguist](https://github.com/github-linguist/linguist), which only accepts a
new language after it is used in public repositories: at least 2000 files per
extension indexed during the last year for `.sz`. When that is true, the
change to send to Linguist, with this grammar in its own repository (or a
copy of this file there):

1. an entry in `lib/linguist/languages.yml`: `Zysu`, type `programming`,
   extension `.sz`, `tm_scope: source.zysu`, `ace_mode: text`, a color;
2. the grammar added with `script/add-grammar https://github.com/zysu-lang/...`
   (a separate repository, license compatible with Linguist's list: Apache-2.0
   is accepted);
3. at least two real samples in `samples/Zysu/` (small files, such as
   `examples/tour.sz` split up, with their license stated);
4. a pull request that links to GitHub code search results showing the usage,
   following the repository's template.
