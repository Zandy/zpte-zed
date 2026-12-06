; ZPTE 模板语言高亮查询
; 节点名对应 tree-sitter-zpte 的规则；捕获名映射 Zed 主题标准样式
; （层级捕获自动回退：keyword.directive → keyword）。

; ── 模板注释（编译期剥离）──
(comment) @comment

; ── 逻辑标签定界符（<!--{ }-->，含 - 空白修剪修饰符）──
(directive_start
  ["<!--{" "<!--{-"] @punctuation.special
  ["}-->" "-}-->"] @punctuation.special)

(directive_end
  ["<!--{" "<!--{-"] @punctuation.special
  "/" @punctuation.special
  ["}-->" "-}-->"] @punctuation.special)

; ── 指令名 ──
(directive_keyword) @keyword.directive
(custom_directive) @keyword.directive

; ── 指令参数体（PHP 表达式直通）──
(arg_text) @variable

; is 测试（is / not / 11 种类型；island、issue 等普通词不会进入 is_test 节点）
(is_test) @keyword.operator
(is_type) @type

; ── 输出 ──
(output
  ["{" "}"] @punctuation.special)

; {$expr|filter:arg}
(variable_output
  "$" @operator)
(output_expression) @variable

; {|func:args|filter}（v1.19 函数输出——expression/filter_chain 共享
;  output_expression/filter 捕获，此处补首字符 | 的操作符着色）
(func_output
  "|" @operator)

; ICU 复数/选择块（v1.19：{$n, plural, 分支序列}——整块按嵌入文本着色，
; 分支 { } 定界与 plural/select 关键字细分捕获）
(icu_block) @embedded
(icu_branch
  ["{" "}"] @punctuation.special)

; 过滤器链
(filter
  "|" @operator)
(filter_name) @function
(filter_args) @string

; {time} / {now}
(builtin_output) @constant.builtin

; {date "Y-m-d"} / {echo expr}
(date_output
  "date" @function)
(echo_output
  "echo" @function)

; {LANG key}
(lang_output
  "LANG" @function)
(lang_key) @string

; {CONST_NAME}
(const_name) @constant

; ── literal / php 保护区 ──
; 内容透传（literal_content / php_content）不捕获，保持默认文本样式，
; 与引擎「不解析、不插值」的语义一致。
