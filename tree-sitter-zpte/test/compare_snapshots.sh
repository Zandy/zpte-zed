#!/usr/bin/env bash
# 语法树回归对照：parse 全部夹具 → 与基线快照逐字节比对
# 任何差异（含 ERROR 节点出现）都以非零退出——回归护栏
cd "$(dirname "$0")/.." || exit 1
TMP_DIR="$(mktemp -d "${TMPDIR:-/tmp}/zte_cmp.XXXXXX")" || exit 1
trap 'rm -rf "$TMP_DIR"' EXIT
FAIL=0
for F in test/fixtures/*.zpte.htm; do
  N=$(basename "$F" .zpte.htm)
  tree-sitter parse "$F" 2>/dev/null > "$TMP_DIR/$N.tree"
  if ! diff -q "test/snapshots/$N.baseline" "$TMP_DIR/$N.tree" > /dev/null 2>&1; then
    echo "SNAPSHOT DIFF: $N"
    diff "test/snapshots/$N.baseline" "$TMP_DIR/$N.tree" | head -10
    FAIL=1
  fi
  grep -q "ERROR" "$TMP_DIR/$N.tree" && { echo "ERROR NODE: $N"; FAIL=1; }
done
[ $FAIL -eq 0 ] && echo "语法树回归对照：全部通过" || echo "语法树回归对照：存在差异"
exit $FAIL
