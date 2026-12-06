#!/bin/sh
# Host tests for the eenk app (no device, no PlatformIO, no SDL):
#   1. Vendored lib/EenkCore + lib/inkcpp compiled with the firmware's own
#      configuration (config.h vendor patch), playing real eenky stories.
#   2. Freestanding EenkCore compile check (-fno-exceptions -fno-rtti -Werror).
#   3. Freestanding EenkScreens compiled with ONLY FreeInkUI + Icons on the
#      include path (proves zero renderer/SD/Arduino coupling).
#
#   host-tests/eenk/run.sh
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-eenk-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"

INK=../../lib/inkcpp/src
CORE=../../lib/EenkCore/src
SDK=../../freeink-sdk/libs/ui/FreeInkUI
ICONS=../../freeink-sdk/libs/assets/Icons

# 1. Runtime smoke test against vendored inkcpp
"${CXX:-c++}" -std=c++17 -O1 -w \
  -I"$INK" -I"$INK/inkcpp/include" -I"$INK/shared/private" -I"$INK/inkcpp" -I"$INK/inkcpp/collections" \
  test_ink_smoke.cpp "$INK"/inkcpp/*.cpp "$INK"/inkcpp/collections/*.cpp \
  -o "$BUILD_DIR/test_ink_smoke"
"$BUILD_DIR/test_ink_smoke" fixtures

# 2. Freestanding EenkCore compile check under -fno-exceptions -fno-rtti -Werror
"${CXX:-c++}" -std=c++17 -O1 -fno-exceptions -fno-rtti -Wall -Wextra -Werror \
  -I"$CORE" -I"$INK" -I"$INK/inkcpp/include" \
  -c "$CORE"/eenk/*.cpp
rm -f Eenk*.o

# 3. Freestanding EenkScreens test (FreeInkUI + Icons ONLY on include path)
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -Wno-comment \
  -I"$SDK/include" -I"$ICONS/include" \
  "$SDK/src/FreeInkUI.cpp" \
  ../../src/apps_local/eenk/EenkScreens.cpp \
  test_eenk_screens.cpp \
  -o "$BUILD_DIR/test_eenk_screens"
"$BUILD_DIR/test_eenk_screens"

# 4. Freestanding EenkSession test (stdlib ONLY on include path)
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror \
  ../../src/apps_local/eenk/EenkSession.cpp \
  test_eenk_session.cpp \
  -o "$BUILD_DIR/test_eenk_session"
"$BUILD_DIR/test_eenk_session"

# 5. Freestanding EenkSettings test (stdlib ONLY on include path)
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror \
  ../../src/apps_local/eenk/EenkSettings.cpp \
  test_eenk_settings.cpp \
  -o "$BUILD_DIR/test_eenk_settings"
"$BUILD_DIR/test_eenk_settings"

# 5. Freestanding EenkSerialProtocol test (stdlib ONLY on include path)
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror \
  ../../src/apps_local/eenk/EenkSerialProtocol.cpp \
  test_eenk_serial.cpp \
  -o "$BUILD_DIR/test_eenk_serial"
"$BUILD_DIR/test_eenk_serial"

# 6. Freestanding EenkMediaBmp test (EenkCore headers + stdlib ONLY)
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror \
  -I"$CORE" \
  ../../src/apps_local/eenk/EenkMediaBmp.cpp \
  test_eenk_media_bmp.cpp \
  -o "$BUILD_DIR/test_eenk_media_bmp"
"$BUILD_DIR/test_eenk_media_bmp"

# 7. Pin the upstream seams so an upstream sync cannot silently drop them
# (see LOCAL_SCOPE.md).
grep -q "virtual bool ownsSerialStream() const" ../../src/activities/Activity.h
grep -q "bool ownsSerialStream() const;" ../../src/activities/ActivityManager.h
grep -q "ActivityManager::ownsSerialStream()" ../../src/activities/ActivityManager.cpp
grep -q "eenksleep::isActiveStoryOpen()" ../../src/activities/boot_sleep/SleepActivity.cpp
grep -q "eenksleep::prepareCoverBmp(" ../../src/activities/boot_sleep/SleepActivity.cpp
python3 - <<'PY'
text = open("../../src/main.cpp", "r", encoding="utf-8").read()
marker = "if (!activityManager.ownsSerialStream())"
idx = text.find(marker)
assert idx != -1, "src/main.cpp missing ownsSerialStream() guard"
# Find the matching closing brace of the guarded block and verify both
# devbridge::update() and logSerial.available() live inside it.
open_brace = text.find("{", idx)
assert open_brace != -1
depth = 0
end_brace = -1
for i in range(open_brace, len(text)):
    if text[i] == "{":
        depth += 1
    elif text[i] == "}":
        depth -= 1
        if depth == 0:
            end_brace = i
            break
assert end_brace != -1
block = text[open_brace:end_brace + 1]
assert "devbridge::update();" in block, "devbridge::update() is outside ownsSerialStream() guard"
assert "logSerial.available()" in block, "logSerial.available() is outside ownsSerialStream() guard"
print("eenk serial seam: ok")
PY
