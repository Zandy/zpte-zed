/**
 * ZPTE 外部扫描器：markdown 代码栅栏展示上下文（v1.17.0）
 *               + ICU MessageFormat 块（v1.19.0）
 *
 * 行首锚定的栅栏三件（open / 内容行 / close）无法用 Rust regex 表达
 * （html_text 的通用段若含换行会啃过栅栏行——与 tree-sitter-markdown
 * 采用外部扫描器同因）。
 *
 * 语义对齐引擎 literalizeDisplayFences（docs/syntax.md「展示上下文」）：
 * - open：行首（允许缩进）``` / ~~~ 三连以上，信息串不含同族栅栏字符
 * - close：行首同族栅栏标记（长度 ≥ open）且行内仅空白
 * - 内容行：inside 态下的其余任意行（含空行）
 * - 未闭合栅栏到 EOF：close 为 optional，容错恢复承接
 *
 * ICU 块（v1.19.0，docs/syntax.md「ICU MessageFormat 复数块 / 选择块」）：
 * - {$n, plural, =0 {零} one {1 项} other {# 项}}
 * - {$g, select, male {他} female {女士} other {TA}}
 * 内部词法无法表达：output_expression 的词法 token 在 `{$` 起点与 ICU
 * 递归规则竞争时恒胜（最长匹配压过 prec，GLR 静默剪枝），必须由外部
 * token 以「更长匹配」反压。探测失败一律 return false——运行时在
 * scan 返回 false 后会把 lexer 重置回扫描起点（ts_parser__lex 的
 * ts_lexer_reset(current_position)），内部词法从原位正常起扫。
 *
 * 职责边界：本扫描器只管栅栏与 ICU 块——花括号判别（{}/{$}/{time}... vs 静态）
 * 由内部 html_text 规则承担（分行化后与扫描器互不越界）。
 *
 * 安全设计（两级失败口径）：
 * - 探测失败（尚未产出 token）：return false——运行时把 lexer 重置回
 *   扫描起点（ts_parser__lex 源码：scan 返回 false 后
 *   ts_lexer_reset(&lexer, current_position)），ICU 前缀探测即此口径。
 * - 已消费且必须产出（栅栏语境）：凡 lookahead 命中栅栏字符即 advance
 *   计数，run < 3 时整行吞为 fence_junk（模板规则中恒有效）；行首空白
 *   消费后非栅栏/非 ICU 形态以 ws 段 fence_junk 封口——杜绝「已消费却
 *   无法返回」死锁。
 */

#include "tree_sitter/parser.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

enum TokenType {
  FENCE_OPEN,
  FENCE_LINE,
  FENCE_CLOSE,
  FENCE_JUNK,
  ICU_BLOCK,
};

typedef struct {
  bool inside;    // 是否处于栅栏内
  int32_t ch;     // 栅栏字符（` 或 ~）
  int32_t len;    // 开启标记长度（close 必须 ≥ len）
} ScannerState;

void *tree_sitter_zpte_external_scanner_create(void) {
  return calloc(1, sizeof(ScannerState));
}

void tree_sitter_zpte_external_scanner_destroy(void *payload) {
  free(payload);
}

void tree_sitter_zpte_external_scanner_reset(void *payload) {
  ScannerState *st = (ScannerState *)payload;
  st->inside = false;
  st->ch = 0;
  st->len = 0;
}

unsigned tree_sitter_zpte_external_scanner_serialize(
    void *payload, char *buffer) {
  ScannerState *st = (ScannerState *)payload;
  unsigned n = 0;
  if (n < TREE_SITTER_SERIALIZATION_BUFFER_SIZE) buffer[n++] = (char)st->inside;
  if (n < TREE_SITTER_SERIALIZATION_BUFFER_SIZE) buffer[n++] = (char)st->ch;
  if (n < TREE_SITTER_SERIALIZATION_BUFFER_SIZE) buffer[n++] = (char)st->len;
  return n;
}

void tree_sitter_zpte_external_scanner_deserialize(
    void *payload, const char *buffer, unsigned length) {
  ScannerState *st = (ScannerState *)payload;
  st->inside = false;
  st->ch = 0;
  st->len = 0;
  if (length >= 1) st->inside = buffer[0] != 0;
  if (length >= 2) st->ch = (int32_t)buffer[1];
  if (length >= 3) st->len = (int32_t)buffer[2];
}

/** 消费到行尾（含换行符本身） */
static void advance_to_eol(TSLexer *lexer) {
  while (lexer->lookahead != 0 && lexer->lookahead != '\n') {
    lexer->advance(lexer, false);
  }
  if (lexer->lookahead == '\n') {
    lexer->advance(lexer, false);
  }
}

// ── ICU MessageFormat 块（v1.19.0）──
// 形态前缀：'{' '$' 表达式段 ',' ws* (plural|select) ws* ','
// 表达式段（doc 口径：变量/数组下标/函数调用）不含逗号、管道、花括号与换行
// （管道过滤形态为引擎非目标——`{$list|count, …}` 不按 ICU 处理）。

/** ICU 形态空白（逗号/关键字两侧，含换行——分支体常跨行） */
static bool icu_is_ws(int32_t c) {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static void icu_skip_ws(TSLexer *lexer) {
  while (icu_is_ws(lexer->lookahead)) {
    lexer->advance(lexer, false);
  }
}

/**
 * 前缀窗口确认（调用时 '{' '$' 已消费）：表达式段 → ',' → ws* →
 * plural|select（整词）→ ws* → ','。任何偏差返回 false——调用方
 * return false，运行时重置词法起点后内部词法照常竞争（{$var} 走
 * variable_output，{|…} 走 func_output，静态走 html_text）。
 */
static bool icu_prefix_confirmed(TSLexer *lexer) {
  // 表达式段：非空、无 , | { } 换行；48 字符有界（病态超长即判非 ICU）
  uint32_t steps = 0;
  bool has_expr = false;
  while (lexer->lookahead != ',' && lexer->lookahead != '|' &&
         lexer->lookahead != '{' && lexer->lookahead != '}' &&
         lexer->lookahead != '\n' && lexer->lookahead != 0) {
    lexer->advance(lexer, false);
    has_expr = true;
    if (++steps > 48) {
      return false;
    }
  }
  if (!has_expr || lexer->lookahead != ',') {
    return false;
  }
  lexer->advance(lexer, false);
  icu_skip_ws(lexer);
  // 类型关键字（引擎 v1.19 仅 plural / select；selectordinal 为非目标）
  const char *kw = NULL;
  if (lexer->lookahead == 'p') {
    kw = "plural";
  } else if (lexer->lookahead == 's') {
    kw = "select";
  } else {
    return false;
  }
  for (const char *p = kw; *p != '\0'; p++) {
    if (lexer->lookahead != (int32_t)(unsigned char)(*p)) {
      return false;
    }
    lexer->advance(lexer, false);
  }
  // 整词守卫：关键字后须为空白或逗号（selectordinal 等顺延字母 → 非 ICU）
  if (lexer->lookahead != ',' && !icu_is_ws(lexer->lookahead)) {
    return false;
  }
  icu_skip_ws(lexer);
  if (lexer->lookahead != ',') {
    return false;
  }
  lexer->advance(lexer, false);
  return true;
}

/**
 * 平衡消费 ICU 体（第二个 ',' 已消费）：引号感知（ICU quoted literal，
 * ' 成对切换；'' 净效果等价字面撇号）+ 花括号配对，到配对 '}' 封口产出。
 * 未闭合到 EOF / 超界（10 万字符防病态输入）：就地截断产出——引擎侧
 * ZTE110（分支体未闭合）诊断由编译期负责，语法树给出 icu_block 节点即可。
 */
static bool icu_scan_block(TSLexer *lexer) {
  int32_t depth = 1; // 起始 '{' 已消费
  bool in_quote = false;
  uint32_t steps = 0;
  for (;;) {
    if (lexer->lookahead == 0) {
      lexer->mark_end(lexer);
      return true;
    }
    if (lexer->lookahead == '\'') {
      lexer->advance(lexer, false);
      in_quote = !in_quote;
    } else if (in_quote) {
      lexer->advance(lexer, false);
    } else if (lexer->lookahead == '{') {
      lexer->advance(lexer, false);
      depth++;
    } else if (lexer->lookahead == '}') {
      lexer->advance(lexer, false);
      depth--;
      if (depth == 0) {
        lexer->mark_end(lexer);
        return true;
      }
    } else {
      lexer->advance(lexer, false);
    }
    if (++steps > 100000) {
      lexer->mark_end(lexer);
      return true;
    }
  }
}

bool tree_sitter_zpte_external_scanner_scan(
    void *payload, TSLexer *lexer, const bool *valid_symbols) {
  ScannerState *st = (ScannerState *)payload;

  if (st->inside) {
    // ── 栅栏内：close 检测（行首同族标记 ≥ open 长度，行内仅空白）或内容行 ──
    if (!valid_symbols[FENCE_CLOSE] && !valid_symbols[FENCE_LINE]) {
      return false;
    }
    bool close_candidate =
        valid_symbols[FENCE_CLOSE] && (lexer->lookahead == st->ch);
    if (close_candidate) {
      // 消费同族标记并计数（≥ len 才是 close）
      int32_t run = 0;
      while (lexer->lookahead == st->ch) {
        lexer->advance(lexer, false);
        run++;
      }
      // 行内仅空白（到行尾）才是 close；出现非空白 → 内容行
      bool ws_only = true;
      while (lexer->lookahead != 0 && lexer->lookahead != '\n') {
        if (lexer->lookahead != ' ' && lexer->lookahead != '\t') {
          ws_only = false;
        }
        lexer->advance(lexer, false);
      }
      if (lexer->lookahead == '\n') {
        lexer->advance(lexer, false);
      }
      if (run >= st->len && ws_only && valid_symbols[FENCE_CLOSE]) {
        st->inside = false;
        st->ch = 0;
        st->len = 0;
        lexer->result_symbol = FENCE_CLOSE;
        return true;
      }
      if (valid_symbols[FENCE_LINE]) {
        lexer->result_symbol = FENCE_LINE;
        return true;
      }
      return false;
    }
    // 非同族栅栏字符起头：整行内容行（fence_line 恒有效时）。
    // EOF 守卫：lookahead==0 时返回 FENCE_LINE = 零宽 token → 树无限
    // 循环（内存爆炸被 jetsam SIGKILL）——EOF 交容错恢复承接栅栏块
    if (valid_symbols[FENCE_LINE] && lexer->lookahead != 0) {
      advance_to_eol(lexer);
      lexer->result_symbol = FENCE_LINE;
      return true;
    }
    return false;
  }

  // ── 栅栏外 ──
  if (!valid_symbols[FENCE_OPEN] && !valid_symbols[FENCE_JUNK] &&
      !valid_symbols[ICU_BLOCK]) {
    return false;
  }
  if (lexer->lookahead == 0) {
    return false;
  }

  // 消费前导空白/换行（外部扫描器在 extras 之前被调——行首边界必须
  // 由本扫描器自行越过，否则 false 后内部词法会连栅栏行一起吞掉）。
  // 消费后：栅栏字符 → open/junk 行；其余 → ws-only junk 让位内部
  // （junk 无捕获 = 纯文本，渲染与 html_text 等价）
  bool ws_consumed = false;
  while (lexer->lookahead == ' ' || lexer->lookahead == '\t' ||
         lexer->lookahead == '\n' || lexer->lookahead == '\r') {
    lexer->advance(lexer, false);
    ws_consumed = true;
  }
  if (lexer->lookahead == '`' || lexer->lookahead == '~') {
    int32_t ch = lexer->lookahead;
    int32_t run = 0;
    while (lexer->lookahead == ch) {
      lexer->advance(lexer, false);
      run++;
    }
    advance_to_eol(lexer);
    if (run >= 3 && valid_symbols[FENCE_OPEN]) {
      st->inside = true;
      st->ch = ch;
      st->len = run;
      lexer->result_symbol = FENCE_OPEN;
      return true;
    }
    if (valid_symbols[FENCE_JUNK]) {
      lexer->result_symbol = FENCE_JUNK;
      return true;
    }
    return false;
  }

  // ── ICU MessageFormat 块探测（v1.19.0，栅栏外）──
  // '{' '$' 形态前缀确认后整块消费为单个 icu_block token（平衡扫描）；
  // 确认失败：已消费前导空白时以 ws 段 fence_junk 封口（行首字符前交
  // 内部词法），零空白消费时直接 return false 交内部词法竞争——运行时
  // 会把 lexer 重置回扫描起点，{$var} / {|func} / 静态文本均不受影响。
  if (valid_symbols[ICU_BLOCK] && lexer->lookahead == '{') {
    if (ws_consumed && valid_symbols[FENCE_JUNK]) {
      lexer->mark_end(lexer); // 失败兜底封口位：'{' 之前
    }
    lexer->advance(lexer, false); // '{'
    if (lexer->lookahead == '$') {
      lexer->advance(lexer, false); // '$'
      if (icu_prefix_confirmed(lexer) && icu_scan_block(lexer)) {
        // 成功：icu_scan_block 末尾的 mark_end 覆盖之前的兜底封口位
        lexer->result_symbol = ICU_BLOCK;
        return true;
      }
    }
    if (ws_consumed && valid_symbols[FENCE_JUNK]) {
      lexer->result_symbol = FENCE_JUNK;
      return true;
    }
    return false;
  }

  if (ws_consumed && valid_symbols[FENCE_JUNK]) {
    // 纯空白前缀 + 非栅栏行首：ws 段以 junk 让位（封口在行首字符前，
    // 内部词法从行首重新起扫——指令/输出/html_text 均正常竞争）
    lexer->mark_end(lexer);
    lexer->result_symbol = FENCE_JUNK;
    return true;
  }
  // 无空白消费且非栅栏字符（行中调用）：零消费交内部词法
  return false;
}
