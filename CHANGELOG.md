# Changelog

## 0.3.2（2026-12-17）

- 语法测试夹具（`test/fixtures/`）与目检模板 `visual-check.zpte.htm` 统一改为 `.zpte.htm`
  后缀，快照对照脚本同步匹配 `.zpte.htm` 并改用系统临时目录；README 补充后缀推荐说明

## 0.3.1（2026-12-16）

- 对齐引擎 v1.22.0 语法面：`DIRECTIVE_KEYWORDS` 补 `props` 指令；新增组件
  `cache` / `cache-key` / `cache-tags` / 裸 `defer` 属性与 `for $i--` 递减、
  字符串内 `is` 屏蔽的 fixture 与快照基线
- 修复 `--` 解析：普通字符段补连续连字符规则，`$i--`、`cache-key="a--b"` 等不再产生 ERROR
- 修复引号字符串与插值边界：无插值双/单引号字符串整段消费，内部 `is`、`--`、`}`
  不再暴露给外层规则；含 `{$var}` 插值的字符串显式保持开闭引号上下文，支持多次插值，
  插值后的 `is <类型>` 与 `}` 保持字面文本，同时保留 `title="{$t}"` 嵌套输出语义
- 修复 tree-sitter 语料：补齐三组语料共 7 处代码栅栏后 `fence_junk` 期望树，
  与外部扫描器实际行边界一致（39 例全过）
- 修正 LSP 配置：移除 `extension.toml` 中无效的 `[language_servers.zpte-lsp]` 段
  （纯 grammar 扩展声明该段会触发无 Rust lib 的 WASM 远端加载路径）；README 中英双语
  改为在 Zed `settings.json` 的 `"lsp"` 键配置 `zpte-language-server`，引擎基线更新至 v1.22.0
