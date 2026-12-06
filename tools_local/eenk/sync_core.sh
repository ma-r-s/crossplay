#!/bin/sh
# Vendors the freestanding lib/EenkCore library from a local checkout of
# t0mg/eenk into lib/EenkCore/, and verifies that its lib/inkcpp submodule SHA
# matches our vendored lib/inkcpp/VENDORED.md so binary story and save snapshot
# formats cannot drift.
#
#   tools_local/eenk/sync_core.sh /path/to/eenk-checkout
set -eu

SRC="${1:?usage: $0 /path/to/eenk-checkout}"
REPO="$(cd "$(dirname "$0")/../.." && pwd)"
DST="$REPO/lib/EenkCore"

[ -f "$SRC/lib/EenkCore/library.json" ] || { echo "not an eenk checkout with lib/EenkCore: $SRC" >&2; exit 1; }
if [ -n "$(git -C "$SRC" status --porcelain -- lib/EenkCore)" ]; then
  echo "refusing: $SRC has uncommitted lib/EenkCore changes" >&2
  exit 1
fi

EENK_SHA="$(git -C "$SRC" rev-parse HEAD)"
EENK_BRANCH="$(git -C "$SRC" rev-parse --abbrev-ref HEAD)"
EENK_INK_SHA="$(git -C "$SRC/lib/inkcpp" rev-parse HEAD 2>/dev/null || true)"

if [ -n "$EENK_INK_SHA" ] && [ -f "$REPO/lib/inkcpp/VENDORED.md" ]; then
  if ! grep -q "$EENK_INK_SHA" "$REPO/lib/inkcpp/VENDORED.md"; then
    echo "refusing: inkcpp SHA drift! eenk pins $EENK_INK_SHA, but lib/inkcpp/VENDORED.md disagrees." >&2
    echo "Run tools_local/eenk/sync_inkcpp.sh $SRC/lib/inkcpp first." >&2
    exit 1
  fi
fi

rm -rf "$DST"
cp -R "$SRC/lib/EenkCore" "$DST"

cat >"$DST/.clang-format" <<'EOF'
# Vendored code: keep byte-identical to t0mg/eenk lib/EenkCore so re-syncs diff
# cleanly. clang-format -style=file stops at the nearest .clang-format.
DisableFormat: true
SortIncludes: Never
EOF

cat >"$DST/VENDORED.md" <<EOF
# Vendored EenkCore

- Source: https://github.com/t0mg/eenk (branch \`$EENK_BRANCH\`)
- Commit: \`$EENK_SHA\`
- Matching inkcpp commit: \`${EENK_INK_SHA:-unknown}\`
- Synced by: \`tools_local/eenk/sync_core.sh\`

Do not edit files here by hand: change \`lib/EenkCore\` in \`t0mg/eenk\` and
re-run \`tools_local/eenk/sync_core.sh\`.
EOF

echo "vendored EenkCore $EENK_SHA into lib/EenkCore (inkcpp $EENK_INK_SHA)"
