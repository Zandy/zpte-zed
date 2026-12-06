# zpte-zed — Zed editor extension for the ZPTE template language

[ZPTE](../php-template-engine) is the template language of the Zandy_Template template engine
(`<!--{if $x}-->…<!--{/if}-->` logic tags + `{$var|filter}` output). This repository provides
syntax highlighting for the **Zed editor**, corresponding to editor-support item (E8) of
engine v1.19.0 — the v1.19 new syntax is already supported: {\|function output} / ICU
plural & select blocks / component/slot/embed directives (since extension 0.3.0).

## Recommended path: ZPTE's IDE support is LSP-centric (the industry standard)

ZPTE's semantic capabilities (diagnostics/completion/hover/definition/outline/folding) are
supplied uniformly by an independent backend, **zpte-language-server** (VSCode / JetBrains /
Neovim / Zed all support LSP natively). This repository's tree-sitter grammar is the
**highlighting fallback for the Zed platform** (without a grammar, Zed applies no coloring)
— for semantic capabilities, configure LSP:

```json
// Zed settings.json (langauge_servers pointing to zpte-lsp)
"languages": { "ZPTE": { "language_servers": ["zpte-lsp"] } },
"language_servers": { "zpte-lsp": { "binary": { "path": "/path/to/zpte-language-server/bin/zpte-lsp" } } }
```

What this grammar adds: syntax-tree structural highlighting (nesting and pass-through
semantics that TextMate/regex cannot replace).

### Optional: LSP semantic highlighting (`as` / `with` etc.)

Zed defaults to `semantic_tokens: "off"` (tree-sitter coloring only). To make
`loop ... as ...`, `template ... with ...` consistent with the TextMate version, enable
layering:

```json
"semantic_tokens": "combined"
```

Since zpte-language-server 0.3.1, standard `keyword` tokens are emitted for `as` / `with`;
the `combined` mode keeps tree-sitter structural highlighting and layers semantic coloring
on top.

## Repository layout

```
zpte-zed/
├── tree-sitter-zpte/           # tree-sitter grammar (Rust/JS crate form)
│   ├── grammar.js              # grammar definition (single source of truth)
│   ├── package.json            # npm-form metadata (tree-sitter-cli scripts)
│   └── test/corpus/            # corpus tests (logic / output / structure, 25 cases in 3 groups)
├── extensions/zpte/            # Zed extension directory (dev extension install target)
│   ├── extension.toml          # extension manifest (id/version/grammar registration)
│   └── languages/zpte/
│       ├── config.toml         # language metadata (file extensions zpte / zpte.htm)
│       ├── highlights.scm      # syntax tree nodes → Zed standard capture names
│       └── injections.scm      # HTML injection (static html_text spans highlighted as HTML, 0.2.1+)
└── README.md
```

## Syntax coverage

Using `php-template-engine/docs/syntax.md` and `zpte-vscode/server/data/zpte.json` as data
sources:

- **Logic tags**: `<!--{…}-->` delimiters + all directive names (if/elseif/else,
  loop/foreach/for and their -else variants,
  switch/case/break-case/break-default/default/break/continue, php, literal, set, template,
  include/include_once, autoescape, trans, extends/block/parent, custom-loop,
  when/else-when/end-when, date-format, debug-info, seo_meta/seo_og/seo_jsonld, macro/call,
  cache) + the `-` whitespace-trim modifier + a fallback for unknown/plugin-custom
  directives
- **Output**: `{$expr}`, `{time}`, `{now}`, `{date "fmt"}`, `{echo expr}`, `{LANG key}`,
  `{CONST}`, filter chains `|filter:param` (quoted parameters included)
- **is tests**: `is [not] empty/null/array/object/int/string/bool/float/numeric/callable/scalar`
  (11 types with structured parsing; ordinary words such as island/issue are not misparsed)
- **Template comments**: `<!--{* … *}-->`
- **literal / php protected zones**: content passes through unparsed (prefix decomposition
  avoids closing tags)
- **Display context (external scanner)**: directives/outputs inside ``` / ~~~ code fences at
  line start pass through unparsed (semantics aligned with the engine's
  literalizeDisplayFences)
- **HTML static text**: non-template curly braces (CSS `{color:red}`, `{Title}`, `{today}`)
  stay static

## Local development

### Grammar generation & tests

Requires the tree-sitter CLI (`npm i -g tree-sitter-cli`, `cargo install tree-sitter-cli`,
or `brew install tree-sitter` all work):

```bash
cd tree-sitter-zpte
tree-sitter generate
tree-sitter test          # all corpus cases passing = the grammar is correct
tree-sitter parse demo.zpte   # syntax tree preview of any template file
```

### Install as a Zed dev extension

1. The `[grammars.zpte].repository` in `extension.toml` points at the public GitHub repo by
   default; for local development, change it back to a local `file://` absolute
   path as needed (`path` locates the `tree-sitter-zpte` subdirectory).
2. Install (either way):
   - Command line: `zed --install-dev-extension /path/to/zpte-zed/extensions/zpte`
   - Inside Zed: open the Extensions panel → `Install Dev Extension` (or run
     `zed: install dev extension` from the command palette) → pick the `extensions/zpte`
     directory.

Building the grammar requires Rust (wasm32-wasip2 target, installed automatically by Zed)
and wasi-sdk (downloaded automatically by Zed).

### Installing without direct GitHub access (wasi-sdk mirror)

When Zed builds the grammar it downloads wasi-sdk (~300MB) from GitHub — in environments
without direct access this fails with `Connection reset` (`resolving clang path`).

**Users with a pre-downloaded wasi-sdk: Method 1 (recommended) — download wasi-sdk from
the GitHub**

```bash
curl -L -o /tmp/wasi-sdk.tar.gz \
  "http://github.com/Zandy/zpte-zed/releases/download/v0.2.0/wasi-sdk-34.0-arm64-macos.tar.gz"
mkdir -p ~/Library/Application\ Support/Zed/extensions/build
tar -xzf /tmp/wasi-sdk.tar.gz -C /tmp
mv /tmp/wasi-sdk-34.0-arm64-macos ~/Library/Application\ Support/Zed/extensions/build/wasi-sdk
# then install the dev extension as usual — Zed detects the 34.0 cache and skips the download
```

**Public-internet users**: see the "Distribution" section below —
the official channel is the Zed extension marketplace (precompiled distribution, zero
wasi-sdk); during the transition, use the GitHub mirror repo + bring your own wasi-sdk
(Method 2) or a proxy.

**Method 2: the `WASI_SDK_PATH` environment variable (official Zed mechanism)**

After providing your own wasi-sdk 34.0 (package manager or mirror both work):

```bash
launchctl setenv WASI_SDK_PATH /path/to/wasi-sdk-34.0-arm64-macos
# then quit Zed completely and restart it (GUI apps take environment variables from launchctl)
```

**Method 3: proxy/VPN** — as long as Zed can download from GitHub directly, nothing else is
needed.

## Distribution

This repository's primary source is the GitHub; **external users should use the
public GitHub repo**: `https://github.com/Zandy/zpte-zed` (the grammar repository has been
switched to that address).

- **Official channel (planned)**: public GitHub repo → PR to the
  `zed-industries/extensions` official extension marketplace — Zed's official CI
  precompiles the grammar WASM, and public-internet users can install with one click by
  searching `zpte` in Zed's built-in Extensions panel, **no Rust, no wasi-sdk, zero
  downloads**.
- **Transitional channel**: `git clone https://github.com/Zandy/zpte-zed.git` →
  Install Dev Extension pointing at `extensions/zpte` → resolve the wasi-sdk download
  with Method 2/3 from this section.
- If machines cannot reach GitHub after publication: change `[grammars.zpte]`'s
  `repository` to a `file:///local path` or the GitHub address (one line).

## Highlight mapping

| Syntax element | Node | Zed capture |
|---|---|---|
| Logic tag delimiters | directive_start/end | `@punctuation.special` |
| Directive names | directive_keyword / custom_directive | `@keyword.directive` (fallback `@keyword`) |
| is tests | is_test / is_type | `@keyword.operator` / `@type` |
| Argument bodies | arg_text | `@variable` |
| Output delimiters, `$`, `\|` | output / variable_output / filter | `@punctuation.special` / `@operator` |
| Filter names / args | filter_name / filter_args | `@function` / `@string` |
| time/now | builtin_output | `@constant.builtin` |
| date/echo/LANG | corresponding output nodes | `@function` |
| Constants | const_name | `@constant` |
| Template comments | comment | `@comment` |
| literal/php content | literal_content / php_content | not captured (pass-through default style) |

## Known limitations

- Block directives are not paired into a nesting hierarchy (open/close tags are sibling
  nodes) — consistent with mainstream template tree-sitter grammars
- php block content is not parsed with nested PHP syntax (pass-through nodes)
- Delimiters are the engine defaults (`<!--{ }-->` / `{ }` / `<!--{* *}-->`); custom
  delimiters (`[% %]` etc.) are out of scope for this grammar
- `{$var}` output expressions are tokenized as a whole (no internal PHP expression
  structure)
- `as` / `with` inside argument bodies are plain expression text and are not colored
  separately by tree-sitter by default; enable `"semantic_tokens": "combined"` for
  TextMate-consistent coloring (see the section above)
