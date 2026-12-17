English | [中文](#zpte-zed--zpte-模板语言的-zed-编辑器扩展)

# zpte-zed — Zed editor extension for the ZPTE template language

[ZPTE](../php-template-engine) is the template language of the Zandy_Template template engine
(`<!--{if $x}-->…<!--{/if}-->` logic tags + `{$var|filter}` output). This repository provides
syntax highlighting for the **Zed editor**, corresponding to editor-support item (E8) of
engine v1.22.0 — the v1.19+ new syntax is already supported: {\|function output} / ICU
plural & select blocks / component/slot/embed/props directives / component cache & defer attributes (since extension 0.3.0).

## Recommended path: ZPTE's IDE support is LSP-centric (the industry standard)

ZPTE's semantic capabilities (diagnostics/completion/hover/definition/outline/folding) are
supplied uniformly by an independent backend, **zpte-language-server** (VSCode / JetBrains /
Neovim / Zed all support LSP natively). This repository's tree-sitter grammar is the
**highlighting fallback for the Zed platform** (without a grammar, Zed applies no coloring)
— for semantic capabilities, configure LSP:

```json
// Zed settings.json (the "lsp" key configures the zpte-lsp binary)
"languages": { "ZPTE": { "language_servers": ["zpte-lsp"] } },
"lsp": { "zpte-lsp": { "binary": { "path": "/path/to/zpte-language-server/bin/zpte-lsp" } } }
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
│   └── test/corpus/            # corpus tests (logic / output / structure, 34 cases in 3 groups)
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
  cache, component/slot/embed/props, debug-bar) + the `-` whitespace-trim modifier +
  a fallback for unknown/plugin-custom
  directives
- **Component attributes**: `cache`/`cache-key`/`cache-tags`/`defer` on `component`/`embed`
  (passed through as argument text; `cache-key="a--b"` and bare `defer` included)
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
tree-sitter parse demo.zpte.htm   # syntax tree preview of any template file
```

Template suffix recommendation: **`.zpte.htm`** is recommended for new templates (previewable directly as HTML in a browser, with a dedicated file type); **`.zpte`** is also supported for pure IDE projects; plain `.htm` is kept for compatibility and is not taken over by the extension.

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

### Installing without direct GitHub access

When Zed builds the grammar it downloads wasi-sdk (~300MB) from GitHub — in environments
without direct access this fails with `Connection reset` (`resolving clang path`).

**Method 1: place wasi-sdk into Zed's cache directory manually**

Get wasi-sdk 34.0 (arm64-macos) through any channel that works for you, then:

```bash
# place the tarball here (or adjust the path below)
mkdir -p ~/Library/Application\ Support/Zed/extensions/build
tar -xzf wasi-sdk-34.0-arm64-macos.tar.gz -C /tmp
mv /tmp/wasi-sdk-34.0-arm64-macos ~/Library/Application\ Support/Zed/extensions/build/wasi-sdk
# then install the dev extension as usual — Zed detects the 34.0 cache and skips the download
```

**Public-internet users**: see the "Distribution" section below —
the official channel is the Zed extension marketplace (precompiled distribution, zero
wasi-sdk); during the transition, bring your own wasi-sdk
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

This repository is hosted on GitHub: `https://github.com/Zandy/zpte-zed`.
The grammar is built from the `tree-sitter-zpte` directory of this repo (see
`[grammars.zpte]` in `extensions/zpte/extension.toml`).

- **Official channel (planned)**: public GitHub repo → PR to the
  `zed-industries/extensions` official extension marketplace — Zed's official CI
  precompiles the grammar WASM, and public-internet users can install with one click by
  searching `zpte` in Zed's built-in Extensions panel, **no Rust, no wasi-sdk, zero
  downloads**.
- **Transitional channel**: `git clone https://github.com/Zandy/zpte-zed.git` →
  Install Dev Extension pointing at `extensions/zpte` → resolve the wasi-sdk download
  with Method 2/3 from this section.
- If machines cannot reach GitHub after publication: change `[grammars.zpte]`'s
  `repository` to a `file:///local path` (one line).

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

---

[English](#zpte-zed--zed-editor-extension-for-the-zpte-template-language) | 中文

# zpte-zed — ZPTE 模板语言的 Zed 编辑器扩展

[ZPTE](../php-template-engine) 是 Zandy_Template 模板引擎的模板语言（`<!--{if $x}-->…<!--{/if}-->` 逻辑标签 + `{$var|filter}` 输出）。本仓库为 **Zed 编辑器**提供语法高亮支持，对应引擎 v1.22.0 的编辑器支持项（E8）——已支持 v1.19+ 新语法：{\|函数输出} / ICU 复数选择块 / component/slot/embed/props 指令 / 组件 cache & defer 属性（扩展 0.3.0 起）。

## 推荐路径：ZPTE 的 IDE 支持以 LSP 为中心（业界标准）

ZPTE 的语义能力（诊断/补全/悬停/定义/大纲/折叠）由独立后端
**zpte-language-server** 统一供给（VSCode / JetBrains / Neovim / Zed 全部
原生支持 LSP）。本仓库的 tree-sitter grammar 是 **Zed 平台的高亮兜底**
（Zed 无 grammar 即无着色）——语义能力请配置 LSP：

```json
// Zed settings.json（"lsp" 键配置 zpte-lsp 二进制）
"languages": { "ZPTE": { "language_servers": ["zpte-lsp"] } },
"lsp": { "zpte-lsp": { "binary": { "path": "/path/to/zpte-language-server/bin/zpte-lsp" } } }
```

本 grammar 的价值：语法树结构高亮（TextMate/正则不可替代的嵌套与透传语义）。

### 可选：LSP 语义着色（`as` / `with` 等）

Zed 默认 `semantic_tokens: "off"`（仅 tree-sitter 着色）。要让
`loop ... as ...`、`template ... with ...` 与 TextMate 版一致，开启叠加：

```json
"semantic_tokens": "combined"
```

zpte-language-server 0.3.1 起对 `as` / `with` 发标准 `keyword` token；
`combined` 模式保留 tree-sitter 结构高亮并叠加语义着色。

## 仓库结构

```
zpte-zed/
├── tree-sitter-zpte/          # tree-sitter 语法（Rust/JS crate 形态）
│   ├── grammar.js             # 语法定义（唯一真源）
│   ├── package.json           # npm 形态元数据（tree-sitter-cli 脚本）
│   └── test/corpus/           # 语料测试（logic / output / structure 三组 34 例）
├── extensions/zpte/           # Zed 扩展目录（dev extension 安装目标）
│   ├── extension.toml         # 扩展清单（id/版本/grammar 注册）
│   └── languages/zpte/
│       ├── config.toml        # 语言元数据（文件后缀 zpte / zpte.htm）
│       ├── highlights.scm     # 语法树节点 → Zed 标准捕获名映射
│       └── injections.scm     # HTML 注入（html_text 静态段按 HTML 着色，0.2.1+）
└── README.md
```

## 语法覆盖

以 `php-template-engine/docs/syntax.md` 与 `zpte-vscode/server/data/zpte.json` 为数据源：

- **逻辑标签**：`<!--{…}-->` 定界符 + 全部指令名（if/elseif/else、loop/foreach/for 及 -else 变体、switch/case/break-case/break-default/default/break/continue、php、literal、set、template、include/include_once、autoescape、trans、extends/block/parent、custom-loop、when/else-when/end-when、date-format、debug-info、seo_meta/seo_og/seo_jsonld、macro/call、cache、component/slot/embed/props、debug-bar）+ `-` 空白修剪修饰符 + 未知/插件自定义指令兜底
- **组件属性**：component/embed 的 `cache`/`cache-key`/`cache-tags`/`defer`（作为参数文本透传；含 `cache-key="a--b"` 与裸 `defer`）
- **输出**：`{$expr}`、`{time}`、`{now}`、`{date "fmt"}`、`{echo expr}`、`{LANG key}`、`{CONST}`，过滤器链 `|filter:param`（含引号参数）
- **is 测试**：`is [not] empty/null/array/object/int/string/bool/float/numeric/callable/scalar`（11 种类型结构化解析，island/issue 等普通词不误判）
- **模板注释**：`<!--{* … *}-->`
- **literal / php 保护区**：内容透传不解析（前缀分解法避开闭合标签）
- **展示上下文（外部扫描器）**：行首 ``` / ~~~ 代码栅栏内指令/输出透传不解析（与引擎 literalizeDisplayFences 语义对齐）
- **HTML 静态文本**：非模板形态的花括号（CSS `{color:red}`、`{Title}`、`{today}`）保持静态

## 本地开发

### grammar 生成与测试

需要 tree-sitter CLI（`npm i -g tree-sitter-cli`、`cargo install tree-sitter-cli` 或 `brew install tree-sitter` 均可）：

```bash
cd tree-sitter-zpte
tree-sitter generate
tree-sitter test          # 语料全过即语法正确
tree-sitter parse demo.zpte.htm   # 任意模板文件的语法树预览
```

模板后缀推荐：新增模板推荐 **`.zpte.htm`**（浏览器可直接以 HTML 预览 + 专属文件类型）；纯 IDE 项目也可用 **`.zpte`**；普通 `.htm` 保留向后兼容，扩展不主动接管。

### 安装为 Zed dev extension

1. `extension.toml` 的 `[grammars.zpte].repository` 默认指向 GitHub 公开仓；本地开发时可按需改回本机 `file://` 绝对路径（`path` 定位 `tree-sitter-zpte` 子目录）。
2. 安装（二选一）：
   - 命令行：`zed --install-dev-extension /path/to/zpte-zed/extensions/zpte`
   - Zed 内：打开 Extensions 面板 → `Install Dev Extension`（或命令面板执行 `zed: install dev extension`）→ 选择 `extensions/zpte` 目录。

编译 grammar 需 Rust（wasm32-wasip2 目标，Zed 会自动安装）与 wasi-sdk（Zed 自动下载）。

### 无 GitHub 直连环境的安装

Zed 编译 grammar 时会从 GitHub 下载 wasi-sdk（约 300MB）——无直连环境会
`Connection reset` 失败（`resolving clang path`）。

**方法一（推荐）：使用本机已有的 wasi-sdk 34.0 缓存**

```bash
# 已有 wasi-sdk-34.0 压缩包时（任意来源；放当前目录或改下面路径），解压到 Zed 编译缓存位
mkdir -p ~/Library/Application\ Support/Zed/extensions/build
tar -xzf wasi-sdk-34.0-arm64-macos.tar.gz -C /tmp
mv /tmp/wasi-sdk-34.0-arm64-macos ~/Library/Application\ Support/Zed/extensions/build/wasi-sdk
# 之后正常安装 dev extension——Zed 检测到 34.0 缓存即跳过下载
```

**公网用户**：见下节「对外分发」——正式渠道是
Zed 官方扩展市场（预编译分发，零 wasi-sdk）；过渡期走 GitHub 公开仓 +
自备 wasi-sdk（方法二）或代理。

**方法二：`WASI_SDK_PATH` 环境变量（Zed 官方机制）**

自备 wasi-sdk 34.0（包管理器/镜像均可）后：

```bash
launchctl setenv WASI_SDK_PATH /path/to/wasi-sdk-34.0-arm64-macos
# 然后完全退出并重启 Zed（GUI 应用从 launchctl 取环境变量）
```

**方法三：代理/VPN**——让 Zed 直连 GitHub 下载成功即可，无需其他操作。

## 对外分发

本仓库以 GitHub 公开仓为主源与发行渠道：
`https://github.com/Zandy/zpte-zed`（grammar repository 已切至该地址）。

- **正式渠道（规划中）**：GitHub 公开仓 → PR 至
  `zed-industries/extensions` 官方扩展市场——Zed 官方 CI 预编译
  grammar WASM，公网用户从 Zed 内置 Extensions 面板搜 `zpte` 一键
  安装，**无需 Rust、无需 wasi-sdk、零下载**。
- **过渡渠道**：`git clone https://github.com/Zandy/zpte-zed.git` →
  Install Dev Extension 选 `extensions/zpte` → 按本节方法二/三解决
  wasi-sdk 下载。
- 公开后若机器无法访问 GitHub：把 `[grammars.zpte]` 的
  `repository` 改 `file:///本机路径` 即可（一行）。

## 高亮映射

| 语法元素 | 节点 | Zed 捕获 |
|---|---|---|
| 逻辑标签定界符 | directive_start/end | `@punctuation.special` |
| 指令名 | directive_keyword / custom_directive | `@keyword.directive`（回退 `@keyword`） |
| is 测试 | is_test / is_type | `@keyword.operator` / `@type` |
| 参数体 | arg_text | `@variable` |
| 输出定界符与 `$`、`\|` | output / variable_output / filter | `@punctuation.special` / `@operator` |
| 过滤器名 / 参数 | filter_name / filter_args | `@function` / `@string` |
| time/now | builtin_output | `@constant.builtin` |
| date/echo/LANG | 对应 output 节点 | `@function` |
| 常量 | const_name | `@constant` |
| 模板注释 | comment | `@comment` |
| literal/php 内容 | literal_content / php_content | 不捕获（透传默认样式） |

## 已知限制

- 块指令不做配对嵌套（开/闭标签为兄弟节点）——与主流模板 tree-sitter 语法一致
- php 块内容不嵌套 PHP 语法解析（透传节点）
- 定界符为引擎默认形态（`<!--{ }-->` / `{ }` / `<!--{* *}-->`）；自定义定界符（`[% %]` 等）不在本语法范围
- `{$var}` 输出表达式作为整体 token（不做 PHP 内部表达式结构化）
- `as` / `with` 在参数体内作为表达式文本，tree-sitter 默认不单独着色；
  需要与 TextMate 一致时开启 `"semantic_tokens": "combined"`（见上节）
