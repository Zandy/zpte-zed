/**
 * ZPTE 外部扫描器：markdown 代码栅栏展示上下文（v1.17.0）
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
 * 职责边界：本扫描器只管栅栏——花括号判别（{}/{$}/{time}... vs 静态）
 * 由内部 html_text 规则承担（分行化后与扫描器互不越界）。
 *
 * 安全设计（外部扫描器契约：返回 false 时不得消费任何字符）：
 * 短于三连的行首栅栏字符在 fence 外无法预知长度——凡 lookahead 命中
 * 栅栏字符即 advance 计数，run < 3 时整行吞为 fence_junk（模板规则
 * 中恒有效），杜绝「已消费却无法返回」死锁。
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
  if (!valid_symbols[FENCE_OPEN] && !valid_symbols[FENCE_JUNK]) {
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
