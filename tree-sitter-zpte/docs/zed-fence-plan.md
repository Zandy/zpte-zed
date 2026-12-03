# zed-fence 实施计划（栅栏展示上下文——zed 高亮对齐）

> 执行方式：inline（本会话），TDD/corpus-first 纪律平移引擎方法论。

**Goal:** zed tree-sitter grammar 支持 markdown 栅栏展示上下文——栅栏内指令/输出不再误高亮，与 vscode/jetbrains/vim 三端及引擎语义对齐。

**Architecture:** 外部扫描器（POC 已验证）扩展 text_line token——html_text 的 ~30 条前缀规避规则 C 化为判别矩阵；html_text 规则退役；corpus 快照先行护航。

**Tech Stack:** tree-sitter（JS grammar + C scanner），PHP 语法无关（纯高亮树）。

**Spec:** 台账「zed 栅栏高亮」三路线实录 + specs/zed-fence-scanner-poc.c（POC 已验证纯栅栏形态）。

## Global Constraints

- 现有高亮零回归：非栅栏模板的语法树除栅栏区外必须逐字节一致（corpus 快照对照）
- 前缀判别矩阵对齐 regex 版语义：`{$`/`{time`/`{now`/`{date`/`{echo`/`{LANG`/`{CONST}` = 输出；`{c`/`{Title`/`{color:red}`/`{{`/`{timex` 类 = 静态文本（含 2/3/4 字符前缀规避）
- 外部扫描器契约：返回 false 时不得消费任何字符（junk 兜底防死锁）
- 栅栏语义对齐引擎 literalizeDisplayFences：行首 ≥3 同族字符、close 同族 ≥ 长度且行内仅空白、未闭合到 EOF

## Review Focus

1. `{time`/`{timex` 类 2/3/4 字符前缀判别——错一条 = 一类输出高亮丢失
2. `{CONST}`（全大写常量输出）vs `{Title}`（静态）判别
3. 栅栏内含 `<!--{` / `{$` 的行——必须作为 fence_line 透传（不触发结构规则）
4. 混合行（text + directive + text）——text_line 在指令前缀处停止，指令后剩余文本继续 text_line
5. EOF 截断（未闭合栅栏、行尾无换行）

---

### Task 1: corpus 快照先行（特征化基线）

**Files:** `test/fixtures/*.zpte`（~18 例）、`test/snapshots/`（parse 基线）、`test/run_fixtures.sh`（对照脚本）

- [ ] 18 例夹具：普通指令/混合行/输出全家族/静态花括号/is 链式/literal/php/注释/trans/seo/macro/call/inheritance/HTML 形态/DOCTYPE/栅栏基线/未闭合栅栏/EOF 截断
- [ ] 基线快照落盘（改动前 tree-sitter parse 输出）
- [ ] 对照脚本：parse → diff 快照，差异清单化

### Task 2: scanner.c 扩展（text_line + 前缀判别矩阵）

- [ ] text_line：消费到结构前缀（`<!--{`/`{$`/`{time`/`{now`/`{date`/`{echo`/`{LANG`/`{`+大写）或 EOL
- [ ] fence_open/fence_line/fence_close 保留（POC 版），fence_junk 退役（text_line 覆盖）
- [ ] Task 1 基线对照：非栅栏区零差异（RED→GREEN）

### Task 3: html_text 退役

- [ ] grammar.js：template choice 中 $.html_text → $.text_line；html_text 规则删除
- [ ] 全夹具对照 GREEN + highlights.scm 核对（text_line 无捕获=纯文本）

### Task 4: 收口

- [ ] 你侧 Zed 实机目检（栅栏内纯文本/栅栏外高亮正常）
- [ ] 提交推送 + 台账销案更新
