# zpte-zed — ZPTE 模板语言的 Zed 编辑器扩展

[ZPTE](../php-template-engine) 是 Zandy_Template 模板引擎的模板语言（`<!--{if $x}-->…<!--{/if}-->` 逻辑标签 + `{$var|filter}` 输出）。本仓库为 **Zed 编辑器**提供语法高亮支持，对应引擎 v1.19.0 的编辑器支持项（E8）——已支持 v1.19 新语法：{\|函数输出} / ICU 复数选择块 / component/slot/embed 指令（扩展 0.3.0 起）。

## 推荐路径：ZPTE 的 IDE 支持以 LSP 为中心（业界标准）

ZPTE 的语义能力（诊断/补全/悬停/定义/大纲/折叠）由独立后端
**zpte-language-server** 统一供给（VSCode / JetBrains / Neovim / Zed 全部
原生支持 LSP）。本仓库的 tree-sitter grammar 是 **Zed 平台的高亮兜底**
（Zed 无 grammar 即无着色）——语义能力请配置 LSP：

```json
// Zed settings.json（langauge_servers 指到 zpte-lsp）
"languages": { "ZPTE": { "language_servers": ["zpte-lsp"] } },
"language_servers": { "zpte-lsp": { "binary": { "path": "/path/to/zpte-language-server/bin/zpte-lsp" } } }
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
│   └── test/corpus/           # 语料测试（logic / output / structure 三组 25 例）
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

- **逻辑标签**：`<!--{…}-->` 定界符 + 全部指令名（if/elseif/else、loop/foreach/for 及 -else 变体、switch/case/break-case/break-default/default/break/continue、php、literal、set、template、include/include_once、autoescape、trans、extends/block/parent、custom-loop、when/else-when/end-when、date-format、debug-info、seo_meta/seo_og/seo_jsonld、macro/call、cache）+ `-` 空白修剪修饰符 + 未知/插件自定义指令兜底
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
tree-sitter parse demo.zpte   # 任意模板文件的语法树预览
```

### 安装为 Zed dev extension

1. `extension.toml` 的 `[grammars.zpte].repository` 默认指向 GitHub 公开仓；本地开发时可按需改回本机 `file://` 绝对路径（`path` 定位 `tree-sitter-zpte` 子目录）。
2. 安装（二选一）：
   - 命令行：`zed --install-dev-extension /path/to/zpte-zed/extensions/zpte`
   - Zed 内：打开 Extensions 面板 → `Install Dev Extension`（或命令面板执行 `zed: install dev extension`）→ 选择 `extensions/zpte` 目录。

编译 grammar 需 Rust（wasm32-wasip2 目标，Zed 会自动安装）与 wasi-sdk（Zed 自动下载）。

### 无 GitHub 直连环境的安装（wasi-sdk 镜像）

Zed 编译 grammar 时会从 GitHub 下载 wasi-sdk（约 300MB）——无直连环境会
`Connection reset` 失败（`resolving clang path`）。

**用户（可访问GitHub）：方法一（推荐）——从 GitHub下载 wasi-sdk**

```bash
curl -L -o /tmp/wasi-sdk.tar.gz \
  "http://github.com/Zandy/zpte-zed/releases/download/v0.2.0/wasi-sdk-34.0-arm64-macos.tar.gz"
mkdir -p ~/Library/Application\ Support/Zed/extensions/build
tar -xzf /tmp/wasi-sdk.tar.gz -C /tmp
mv /tmp/wasi-sdk-34.0-arm64-macos ~/Library/Application\ Support/Zed/extensions/build/wasi-sdk
# 之后正常安装 dev extension——Zed 检测到 34.0 缓存即跳过下载
```

**公网用户（无法访问GitHub）**：见下节「对外分发」——正式渠道是
Zed 官方扩展市场（预编译分发，零 wasi-sdk）；过渡期走 GitHub 镜像仓 +
自备 wasi-sdk（方法二）或代理。

**方法二：`WASI_SDK_PATH` 环境变量（Zed 官方机制）**

自备 wasi-sdk 34.0（包管理器/镜像均可）后：

```bash
launchctl setenv WASI_SDK_PATH /path/to/wasi-sdk-34.0-arm64-macos
# 然后完全退出并重启 Zed（GUI 应用从 launchctl 取环境变量）
```

**方法三：代理/VPN**——让 Zed 直连 GitHub 下载成功即可，无需其他操作。

## 对外分发

本仓库主源为GitHub；**外部用户走 GitHub 公开仓**：
`https://github.com/Zandy/zpte-zed`（grammar repository 已切至该地址）。

- **正式渠道（规划中）**：GitHub 公开仓 → PR 至
  `zed-industries/extensions` 官方扩展市场——Zed 官方 CI 预编译
  grammar WASM，公网用户从 Zed 内置 Extensions 面板搜 `zpte` 一键
  安装，**无需 Rust、无需 wasi-sdk、零下载**。
- **过渡渠道**：`git clone https://github.com/Zandy/zpte-zed.git` →
  Install Dev Extension 选 `extensions/zpte` → 按本节方法二/三解决
  wasi-sdk 下载。
- 公开后若机器无法访问 GitHub：把 `[grammars.zpte]` 的
  `repository` 改 `file:///本机路径` 或GitHub 地址即可（一行）。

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
