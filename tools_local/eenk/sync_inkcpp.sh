#!/bin/sh
# Vendors the inkcpp RUNTIME (not the compiler, tests or bindings) from a local
# checkout of t0mg/inkcpp (branch eenk-patches) into lib/inkcpp/.
#
#   tools_local/eenk/sync_inkcpp.sh /path/to/inkcpp
#
# Vendored rather than a submodule: check.sh withholds its verdict on a drifted
# submodule, and .gitmodules is an upstream file. lib/decNumber is the precedent.
#
# The ONE local change: shared/public/config.h gets the three INKCPP_NO_* switches
# defined at its top. inkcpp is configured only through those macros, and the
# library's own translation units and every app file that includes its headers
# must agree on them (a mismatch changes class layouts: an ODR violation that
# links fine and corrupts memory). Defining them in the header the whole runtime
# already includes first makes disagreement impossible without a build flag,
# which would otherwise mean editing upstream's platformio.ini.
set -eu

SRC="${1:?usage: $0 /path/to/inkcpp-checkout}"
REPO="$(cd "$(dirname "$0")/../.." && pwd)"
DST="$REPO/lib/inkcpp"

[ -f "$SRC/shared/public/config.h" ] || { echo "not an inkcpp checkout: $SRC" >&2; exit 1; }
SHA="$(git -C "$SRC" rev-parse HEAD)"
BRANCH="$(git -C "$SRC" rev-parse --abbrev-ref HEAD)"
if [ -n "$(git -C "$SRC" status --porcelain -- inkcpp shared)" ]; then
  echo "refusing: $SRC has uncommitted runtime changes" >&2
  exit 1
fi

rm -rf "$DST"
mkdir -p "$DST/src/shared"
# Runtime only. One rearrangement, so that inkcpp's GENERIC header names
# (config.h, system.h, types.h, list.h, version.h, ...) can never resolve to
# somebody else's file on CrossPlay's long include path: shared/public's
# headers are merged INTO inkcpp/include/, beside the public headers that
# include them with quotes, so every such include finds its sibling first.
#   src/inkcpp/            runtime sources, private headers, collections/
#   src/inkcpp/include/    every public header; apps write
#                          #include <inkcpp/include/runner.h>, the same
#                          spelling that resolves in the eenk tree
#   src/shared/private/    shared/private
cp -R "$SRC/inkcpp" "$DST/src/inkcpp"
rm -f "$DST/src/inkcpp/CMakeLists.txt"
cp "$SRC"/shared/public/*.h "$DST/src/inkcpp/include/"
cp -R "$SRC/shared/private" "$DST/src/shared/private"
cp "$SRC/LICENSE.txt" "$DST/LICENSE.txt"

CFG="$DST/src/inkcpp/include/config.h"
grep -q '^#pragma once' "$CFG" || { echo "config.h has no #pragma once anchor" >&2; exit 1; }
tmp="$CFG.tmp"
awk '
  { print }
  /^#pragma once/ && !done {
    print ""
    print "// CROSSPLAY VENDOR PATCH (tools_local/eenk/sync_inkcpp.sh): the runtime is"
    print "// always built without STL, RTTI and exceptions here, matching eenk ESP32"
    print "// builds. Defined in this header so the library and every includer agree."
    print "#ifndef INKCPP_NO_STD"
    print "#\tdefine INKCPP_NO_STD"
    print "#endif"
    print "#ifndef INKCPP_NO_RTTI"
    print "#\tdefine INKCPP_NO_RTTI"
    print "#endif"
    print "#ifndef INKCPP_NO_EXCEPTIONS"
    print "#\tdefine INKCPP_NO_EXCEPTIONS"
    print "#endif"
    done = 1
  }
' "$CFG" >"$tmp"
mv "$tmp" "$CFG"
grep -q 'CROSSPLAY VENDOR PATCH' "$CFG" || { echo "config.h patch did not apply" >&2; exit 1; }

# Patch two cppcheck high-severity false positives so `pio check --fail-on-defect high`
# passes cleanly without editing upstream's platformio.ini:
#   1. system.h: disable the dead INK_ENABLE_UNREAL 2-arg inkAssert macro that
#      cppcheck explores across all #ifdef configurations and fails on 1-arg calls.
#   2. runner_impl.cpp: silence false-positive danglingTemporaryLifetime on
#      &_fallback_choice.value() (which returns an lvalue reference).
SYS="$DST/src/inkcpp/include/system.h"
python3 - "$SYS" <<'PY'
import sys
p = sys.argv[1]
s = open(p, "r", encoding="utf-8").read()
old = "#ifdef INK_ENABLE_UNREAL\n#\tdefine inkAssert(condition, text, ...) checkf(condition, TEXT(text), ##__VA_ARGS__)"
new = "#if 0 /* CROSSPLAY VENDOR PATCH: INK_ENABLE_UNREAL unused; avoids cppcheck 2-arg inkAssert syntaxError */\n#\tdefine inkAssert(condition, text, ...) checkf(condition, TEXT(text), ##__VA_ARGS__)"
assert old in s, "system.h inkAssert anchor not found"
open(p, "w", encoding="utf-8").write(s.replace(old, new, 1))
PY

RUN="$DST/src/inkcpp/runner_impl.cpp"
python3 - "$RUN" <<'PY'
import sys
p = sys.argv[1]
s = open(p, "r", encoding="utf-8").read()
old = "\t\t\t\t\tcurrent_choice->setup("
new = "\t\t\t\t\t// cppcheck-suppress danglingTemporaryLifetime\n\t\t\t\t\tcurrent_choice->setup("
assert old in s, "runner_impl.cpp setup anchor not found"
open(p, "w", encoding="utf-8").write(s.replace(old, new, 1))
PY

cat >"$DST/library.json" <<'JSON'
{
  "name": "inkcpp",
  "version": "0.0.0-eenk",
  "description": "Vendored inkcpp runtime (t0mg/inkcpp eenk-patches), MIT. See VENDORED.md",
  "license": "MIT",
  "build": {
    "srcDir": "src",
    "includeDir": "src",
    "srcFilter": [
      "+<inkcpp/*.cpp>",
      "+<inkcpp/collections/*.cpp>",
      "+<shared/private/*.cpp>"
    ],
    "flags": [
      "-Isrc/inkcpp/include",
      "-Isrc/shared/private",
      "-Isrc/inkcpp",
      "-Isrc/inkcpp/collections"
    ]
  }
}
JSON

cat >"$DST/.clang-format" <<'EOF'
# Vendored code: keep it byte-identical to t0mg/inkcpp so re-syncs diff
# cleanly. clang-format -style=file stops at the nearest .clang-format, so this
# opts the directory out of bin/clang-format-fix without editing that script.
DisableFormat: true
SortIncludes: Never
EOF

cat >"$DST/VENDORED.md" <<EOF
# Vendored inkcpp runtime

- Source: https://github.com/t0mg/inkcpp (branch \`$BRANCH\`)
- Commit: \`$SHA\`
- Synced by: \`tools_local/eenk/sync_inkcpp.sh\`

Only \`inkcpp/\` and \`shared/\` are copied (no compiler, tests or bindings),
rearranged so every public header sits in \`src/inkcpp/include/\` (include them
as \`<inkcpp/include/runner.h>\`; the generic names must not meet CrossPlay's
include path unqualified).
The vendored content patches (all applied and verified by this script) are:
- The INKCPP_NO_* block at the top of \`src/inkcpp/include/config.h\`.
- Two cppcheck fixes (\`src/inkcpp/include/system.h\` disabling the unused
  \`INK_ENABLE_UNREAL\` macro branch and \`src/inkcpp/runner_impl.cpp\`
  \`danglingTemporaryLifetime\` inline suppression) so
  \`pio check --fail-on-defect high\` passes without editing \`platformio.ini\`.
Do not edit files here by hand: change t0mg/inkcpp and re-run the script.

The compiled story format (\`.bin\`) and save snapshots must come from the same
inkcpp commit as eenky's \`inkcpp_cl\` and the eenk firmware.
EOF

echo "vendored inkcpp $SHA into lib/inkcpp"
