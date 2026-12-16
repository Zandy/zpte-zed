/**
 * ZPTE 模板语言的 tree-sitter 语法（Zed 扩展 E8 用）
 *
 * 语法形态对齐：
 * - php-template-engine/docs/syntax.md（语法参考）
 * - zpte-vscode/data/zpte.json（指令 / 过滤器 / is 类型清单数据源）
 *
 * 设计要点：
 * - HTML 静态文本（html_text）为分行化兜底规则（不跨换行），透传片段不误吞模板结构
 * - literal / php 块内容透传：用「前缀分解法」避开闭合标签
 *   （tree-sitter 使用 Rust regex，不支持前瞻断言）
 * - 节点命名对齐 Zed 高亮约定：directive / output / filter / comment
 * - is 测试（11 种类型）在逻辑标签参数体内结构化解析为 is_test 节点
 * - 未知 / 插件自定义指令解析为 custom_directive（引擎行为：指令字面保留）
 */

// 指令全集（对齐 data/zpte.json 的 directives 清单，含插件指令）
const DIRECTIVE_KEYWORDS = [
  // 条件
  "if", "elseif", "else",
  // 循环
  "loop", "loop-else", "foreach", "foreach-else", "for", "for-else",
  // switch 家族
  "switch", "case", "default", "break-case", "break-default", "break", "continue",
  // 代码与赋值
  "php", "literal", "set",
  // 模板包含与上下文
  "template", "include", "include_once", "autoescape", "trans",
  // 模板继承（template-inheritance 插件）
  "extends", "block", "parent",
  // 插件指令
  "custom-loop", "when", "else-when", "end-when",
  "date-format", "debug-info", "seo_meta", "seo_og", "seo_jsonld",
  "macro", "call", "cache",
  // 组件与槽（component 插件，v1.19.0；embed 为 component 同义指令）
  "component", "slot", "embed",
  // 组件属性契约（component 插件，v1.21.2：默认值/类型/必填校验）
  "props",
  // 可视化调试栏（debug-bar 插件，v1.19.0）
  "debug-bar",
];

// is 测试类型全集（对齐 data/zpte.json 的 isTypes 清单，共 11 种）
const IS_TYPES = [
  "empty", "null", "array", "object", "int", "string",
  "bool", "float", "numeric", "callable", "scalar",
];

/**
 * 生成「避开闭合序列 close」的内容片段正则组。
 *
 * tree-sitter 的正则引擎是 Rust regex，不支持前瞻断言（(?!...)），
 * 因此用前缀分解法：对 close 的每个非空前缀 p（长度 k），
 * 生成规则「p 后跟一个不等于 close[k] 的字符」，
 * 再加一条「不含 close 首字符的连续段」兜底。
 * 这样任何文本都能被消费，除非它恰好开始出现完整闭合序列。
 */
function passthroughAlternatives(close) {
  // 转义正则元字符（用于字面拼接）
  const escapePattern = (s) => s.replace(/[\\^$.*+?()[\]{}|]/g, "\\$&");
  // 转义字符类内的特殊字符
  const escapeClassChar = (c) => c.replace(/[\\\]^]/g, "\\$&");

  const alternatives = [
    // 不含闭合首字符的连续段（最常见的透传内容）
    new RegExp("[^" + escapeClassChar(close[0]) + "]+"),
  ];
  // 逐前缀生成「已进入闭合序列前缀、但下一字符偏离」的片段
  for (let k = 1; k < close.length; k++) {
    const prefix = escapePattern(close.slice(0, k));
    const excluded = escapeClassChar(close[k]);
    alternatives.push(new RegExp(prefix + "[^" + excluded + "]"));
  }
  return alternatives;
}

module.exports = grammar({
  name: "zpte",

  // 词法关键字提取的基础单词规则（保证 if/loop 等关键字按整词识别）
  word: ($) => $.identifier,

  extras: ($) => [/\s/],

  // 外部扫描 token：栅栏三件 + fence_junk（栅栏外短跑行兜底）+ icu_block——
  // 行首栅栏的行锚定语义与 ICU 块的形态探测/平衡消费由 src/scanner.c 承载；
  // 花括号判别（{}/{$}/{time}... vs 静态）仍由内部 html_text 承担
  externals: ($) => [
    $.fence_open,
    $.fence_line,
    $.fence_close,
    $.fence_junk,
    $.icu_block,
  ],

  rules: {
    // 模板根节点：静态文本（html_text 分行段）与模板结构任意交错
    template: ($) =>
      repeat(
        choice(
          $.literal_block,
          $.php_block,
          $.comment,
          $.fence_block,
          $.fence_junk,
          $.directive,
          $.output,
          $.icu_block,
          $.html_text,
        ),
      ),


    /**
     * markdown 代码栅栏展示上下文（v1.17.0）：内容透传不解析。
     * 三件均为外部扫描 token（行首锚定由 src/scanner.c 实现）：
     * - open：行首（允许缩进）``` / ~~~ 三连以上，信息串不含同族字符
     * - line：栅栏内的内容行（含空行）
     * - close：行首同族标记（长度 ≥ open）且行内仅空白
     * 未闭合栅栏到 EOF 由 close 缺席 + 容错恢复承接。
     */
    fence_block: ($) =>
      prec(
        1,
        seq(
          field("open", $.fence_open),
          repeat(field("line", $.fence_line)),
          optional(field("close", $.fence_close)),
        ),
      ),

    /**
     * HTML 静态文本（外部片段 / 透传）——分行化（不跨换行：换行交
     * extras，行首边界让外部栅栏扫描器介入）。反引号起点行由 fence
     * 规则独占（三连=栅栏，1-2 连=行内散反引号静态文本）。
     * 花括号仅在非输出形态首字符时归入文本（排除 $、大写字母与 time/
     * now/date/echo/LANG 的首字母，并给出前缀规避规则），使 {color:red}、
     * {Title}、{today} 保持静态，而 {$var}、{time}、{CONST} 走输出规则。
     */
    html_text: ($) =>
      token(
        repeat1(
          choice(
              /[^<`\n{]+/,        // 普通字符段（不含反引号/换行）
              /`{1,2}[^<`\n{]*/,  // 行内散反引号（三连起点由 fence 独占）
              /<[^!\n]/,          // '<' 后非 '!'：普通 HTML 标签
              /<![^-\n]/,         // '<!' 后非 '-'：<!DOCTYPE 等
              /<!-[^-\n]/,        // '<!-' 后非 '--'：残缺注释前缀
              /<!--[^{*\n]/,      // '<!--' 后非 '{'/'*'：普通 HTML 注释
              /\{\{/,            // 双花括号字面（前端模板字符串等）
              /\{[^{$A-Ztnde\n|]/, // '{' 后非输出形态首字符（CSS/JS 花括号等；排除 | —— {|func} 函数输出走 func_output）
              // time 前缀规避
              /\{t[^i]/, /\{ti[^m]/, /\{tim[^e]/, /\{time[a-zA-Z0-9_]/,
              // now 前缀规避
              /\{n[^o]/, /\{no[^w]/, /\{now[a-zA-Z0-9_]/,
              // date 前缀规避
              /\{d[^a]/, /\{da[^t]/, /\{dat[^e]/, /\{date[a-zA-Z0-9_]/,
              // echo 前缀规避
              /\{e[^c]/, /\{ec[^h]/, /\{ech[^o]/, /\{echo[a-zA-Z0-9_]/,
              // LANG 前缀规避（大写 L 开头）
              /\{L[^A]/, /\{LA[^N]/, /\{LAN[^G]/, /\{LANG[a-zA-Z0-9_]/,
              // 大写开头但非全大写常量（如 {Title}）保持静态
              /\{[A-Z][a-z]/,
            ),
          ),
      ),

    // ── 模板注释：<!--{* ... *}-->，编译期剥离 ──
    comment: ($) =>
      seq(
        token("<!--{*"),
        optional(field("text", $.comment_text)),
        token("*}-->"),
      ),
    comment_text: ($) =>
      token(repeat1(choice(...passthroughAlternatives("*}-->")))),

    // ── literal 字面块：内容透传不解析 ──
    // 引擎规定：literal 闭合标签不支持空白修剪修饰符，故闭合 token 为精确形态
    literal_block: ($) =>
      prec(
        1,
        seq(
          $.literal_open,
          optional(field("content", $.literal_content)),
          $.literal_close,
        ),
      ),
    literal_open: ($) =>
      token(
        choice(
          "<!--{literal}-->",
          "<!--{-literal}-->",
          "<!--{literal-}-->",
          "<!--{-literal-}-->",
        ),
      ),
    literal_close: ($) => token("<!--{/literal}-->"),
    literal_content: ($) =>
      token(repeat1(choice(...passthroughAlternatives("<!--{/literal}-->")))),

    // ── php 代码块：内容透传（不做 PHP 嵌套解析）──
    php_block: ($) =>
      prec(
        1,
        seq(
          $.php_open,
          optional(field("content", $.php_content)),
          $.php_close,
        ),
      ),
    php_open: ($) =>
      token(
        choice(
          "<!--{php}-->",
          "<!--{-php}-->",
          "<!--{php-}-->",
          "<!--{-php-}-->",
        ),
      ),
    php_close: ($) => token("<!--{/php}-->"),
    php_content: ($) =>
      token(repeat1(choice(...passthroughAlternatives("<!--{/php}-->")))),

    // ── 逻辑标签 ──
    // 块结构以开标签 / 闭标签兄弟节点的形式呈现（不做配对嵌套，与主流模板语法一致）
    directive: ($) => choice($.directive_start, $.directive_end),

    // 开标签：<!--{ 指令名 [参数] }-->，支持 - 空白修剪修饰符
    directive_start: ($) =>
      seq(
        choice(token("<!--{"), token("<!--{-")),
        field("name", $.directive_name),
        optional(field("args", $.directive_args)),
        choice(token("}-->"), token("-}-->")),
      ),

    // 闭标签：<!--{/ 指令名 }-->
    directive_end: ($) =>
      seq(
        choice(token("<!--{"), token("<!--{-")),
        token("/"),
        field("name", $.directive_name),
        choice(token("}-->"), token("-}-->")),
      ),

    // 指令名：已知关键字 + 未知 / 插件自定义指令兜底
    directive_name: ($) =>
      choice(...DIRECTIVE_KEYWORDS.map((k) => alias(k, $.directive_keyword)), $.custom_directive),

    // 未知 / 插件自定义指令名（引擎行为：整段指令字面保留）
    custom_directive: ($) => /[a-zA-Z_][a-zA-Z0-9_]*(?:-[a-zA-Z0-9_]+)*/,

    // 词提取基础规则
    identifier: ($) => /[a-zA-Z_][a-zA-Z0-9_]*/,

    /**
     * 指令参数体：is 测试 / 输出嵌套 / 普通表达式文本任意交错。
     * - arg_text 为 PHP 表达式直通片段（避开 }-->/-}--> 终止符与 { 输出起点）
     * - is 测试结构化（keyword is / not 按整词识别，island、issue 等普通词不受影响）
     * - 输出 {$var} 可嵌套在参数内（如 seo_meta title="{$t}"）
     */
    directive_args: ($) =>
      repeat1(
        choice(
          $.is_test,
          $.arg_text,
          $.output,
          $._double_quoted_arg_string,
          $._single_quoted_arg_string,
        ),
      ),

    // is 测试：is [not] <类型>；主语（$var / $var['k']）留在前置 arg_text 文本中
    is_test: ($) =>
      prec(1, seq("is", optional("not"), field("type", $.is_type))),

    // is 测试类型（11 种，对齐 data/zpte.json isTypes）
    is_type: ($) =>
      prec(1, choice(...IS_TYPES)),

    /**
     * 含插值的引号字符串：显式保持开引号到闭引号的词法上下文。
     * 前缀 / 中间段 / 后缀仍别名为 arg_text，保持既有平坦语法树；
     * 字符串内的 is 类型与右花括号只能由字符串片段消费，不进入 is_test。
     */
    _double_quoted_arg_string: ($) =>
      prec(
        1,
        seq(
          alias($._double_arg_prefix, $.arg_text),
          $.output,
          repeat(
            seq(
              optional(alias($._double_arg_middle, $.arg_text)),
              $.output,
            ),
          ),
          alias($._double_arg_suffix, $.arg_text),
        ),
      ),
    _double_arg_prefix: ($) =>
      prec.right(1, seq(optional($._arg_text), $._double_arg_start)),
    _double_arg_start: ($) => /"[^{"\\]*(\\.[^{"\\]*)*/,
    _double_arg_middle: ($) => /(\\.|[^"\\{])+/,
    _double_arg_suffix: ($) =>
      prec.right(seq($._double_arg_end, optional($._arg_text))),
    _double_arg_end: ($) => /(\\.|[^"\\{])*"/,

    _single_quoted_arg_string: ($) =>
      prec(
        1,
        seq(
          alias($._single_arg_prefix, $.arg_text),
          $.output,
          repeat(
            seq(
              optional(alias($._single_arg_middle, $.arg_text)),
              $.output,
            ),
          ),
          alias($._single_arg_suffix, $.arg_text),
        ),
      ),
    _single_arg_prefix: ($) =>
      prec.right(1, seq(optional($._arg_text), $._single_arg_start)),
    _single_arg_start: ($) => /'[^{'\\]*(\\.[^{'\\]*)*/,
    _single_arg_middle: ($) => /(\\.|[^'\\{])+/,
    _single_arg_suffix: ($) =>
      prec.right(seq($._single_arg_end, optional($._arg_text))),
    _single_arg_end: ($) => /(\\.|[^'\\{])*'/,

    /**
     * 参数文本片段（PHP 表达式直通）。
     * 前缀分解规则避开 -}--> 与 }--> 终止符；is 前缀用整词守卫规避
     * （island / issue 归文本，裸 is 让位给 is_test 关键字）。
     * 无插值引号字符串整段消费，字符串内的 is / -- / } 不暴露给外层规则。
     * 右结合：连续文本片段归入同一 arg_text 节点
     * （消除与 directive_args 外层 repeat 的归约歧义）。
     */
    arg_text: ($) => $._arg_text,
    _arg_text: ($) =>
      prec.right(
        repeat1(
          choice(
            prec(-1, /"[^{"\\]*(\\.[^{"\\]*)*"/), // 双引号字符串（让位未转义的 { 输出）
            prec(-1, /'[^{'\\]*(\\.[^{'\\]*)*'/), // 单引号字符串
            prec(-1, /[^i}{'\"-]+/),   // 普通字符段（不含 i、{、}、-、引号）
            prec(-1, /"/),             // 孤立双引号（字符串含 { 输出时边界）
            prec(-1, /'/),             // 孤立单引号
            prec(-1, /i[^s}{-]/),      // i 不构成 is
            prec(-1, /is[a-zA-Z0-9_]/), // is + 词字符（island / issue 等）
            prec(-1, /i/),             // 孤立 i 兜底（如 $i++、$i-1）
            prec(-1, /--+/),           // 连续 '-'（$i--、a--b 递减/字面连字符）
            prec(-1, /-[^}{-]/),       // '-' 不构成 '-}-->'
            prec(-1, /-}[^-]/),
            prec(-1, /-}-[^-]/),
            prec(-1, /-}--[^>]/),
          ),
        ),
      ),

    // ── 输出 ──
    // {$expr|filter:arg} / {|func:arg|filter} / {time} / {now} / {date "fmt"} /
    // {echo expr} / {LANG key} / {CONST}
    output: ($) =>
      prec(
        1,
        seq(
          token("{"),
          choice(
            $.variable_output,
            $.func_output,
            $.builtin_output,
            $.date_output,
            $.echo_output,
            $.lang_output,
            $.const_output,
          ),
          token("}"),
        ),
      ),

    // 变量输出：$ 后接 PHP 表达式 + 可选过滤器链
    variable_output: ($) =>
      seq("$", field("expression", $.output_expression), optional($.filter_chain)),

    /**
     * 函数输出（v1.19.0）：`{` 后紧跟 `|` 的调用形态。
     * - 无参数：{|getcwd}；冒号参数：{|date:'Y-m-d'}；括号参数：{|trim("  abc  ")}
     * - 静态方法：{|Helper::shout:'hi'}（命名空间 / 前导 \ 由 output_expression 直通承接）
     * - 链首即过滤器链起点：{|str_repeat:'a', 3|upper|truncate:2}
     * 体内空白容忍（{| getcwd | upper }）由 output_expression 的字符集天然覆盖。
     */
    func_output: ($) =>
      seq("|", field("expression", $.output_expression), optional($.filter_chain)),

    // PHP 表达式直通（可含引号字符串，引号内的 | 不切断过滤器链）
    output_expression: ($) =>
      token(
        repeat1(
          choice(
            /[^|}"']/,
            /"[^"\\]*(\\.[^"\\]*)*"/,
            /'[^'\\]*(\\.[^'\\]*)*'/,
          ),
        ),
      ),

    // 过滤器链：|filter 或 |filter:args，从左到右依次执行
    filter_chain: ($) => repeat1($.filter),
    filter: ($) =>
      seq(
        token("|"),
        field("name", $.filter_name),
        optional(seq(token(":"), field("args", $.filter_args))),
      ),
    filter_name: ($) => $.identifier,
    // 过滤器参数（多参数逗号分隔，支持引号包裹含 | 的参数）
    filter_args: ($) =>
      token(
        repeat1(
          choice(
            /[^|}"']/,
            /"[^"\\]*(\\.[^"\\]*)*"/,
            /'[^'\\]*(\\.[^'\\]*)*'/,
          ),
        ),
      ),

    // 时间函数：{time} / {now}
    builtin_output: ($) => choice("time", "now"),

    // 日期输出：{date "Y-m-d"}（参数可选）
    date_output: ($) =>
      seq("date", optional(field("argument", alias($.output_expression, $.output_argument)))),

    // echo 表达式：{echo 表达式}
    echo_output: ($) =>
      seq("echo", field("argument", alias($.output_expression, $.output_argument))),

    // 语言包：{LANG key}
    lang_output: ($) => seq("LANG", field("key", $.lang_key)),
    lang_key: ($) => /[a-zA-Z0-9_.\-\/]+/,

    // PHP 常量：{CONST_NAME}（全大写 + 下划线）
    const_output: ($) => field("name", $.const_name),
    const_name: ($) => /[A-Z][A-Z0-9_]*/,
  },
});
