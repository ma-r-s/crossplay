// Freestanding host tests for EenkSettings pack/unpack and cycling helpers.
#include <cstdio>
#include <cstring>
#include <string>

#include "../../src/apps_local/eenk/EenkSettings.h"

namespace {

int checks = 0;
int failures = 0;

void check(const bool cond, const char* expr, const int line) {
  ++checks;
  if (!cond) {
    ++failures;
    std::printf("FAIL test_eenk_settings.cpp:%d: %s\n", line, expr);
  }
}

#define CHECK(c) check((c), #c, __LINE__)

void testRoundTrip() {
  eenksettings::Settings in;
  in.fontSize = eenksettings::FontSize::Large;
  in.margins = eenksettings::Margins::Wide;
  in.overrideStoryFont = true;
  const std::string payload = eenksettings::pack(in);

  eenksettings::Settings out;
  CHECK(eenksettings::unpack(payload.data(), payload.size(), out));
  CHECK(out.fontSize == eenksettings::FontSize::Large);
  CHECK(out.margins == eenksettings::Margins::Wide);
  CHECK(out.overrideStoryFont == true);
}

void testDefaultsAndMalformed() {
  eenksettings::Settings out;
  out.overrideStoryFont = true;
  CHECK(!eenksettings::unpack(nullptr, 0, out));
  CHECK(out.fontSize == eenksettings::FontSize::System);
  CHECK(out.margins == eenksettings::Margins::Normal);
  CHECK(!out.overrideStoryFont);

  const char* badHeader = "NOPE 1\nfont_size=2\n";
  CHECK(!eenksettings::unpack(badHeader, std::strlen(badHeader), out));

  const char* futureVer = "EENK_SETTINGS 99\nfont_size=2\n";
  CHECK(!eenksettings::unpack(futureVer, std::strlen(futureVer), out));

  // Out-of-range values are ignored cleanly without failing unpack.
  const char* oob = "EENK_SETTINGS 1\r\nfont_size=99\r\nmargins=-1\r\noverride_font=true\r\nfuture_key=foo\r\n";
  CHECK(eenksettings::unpack(oob, std::strlen(oob), out));
  CHECK(out.fontSize == eenksettings::FontSize::System);
  CHECK(out.margins == eenksettings::Margins::Normal);
  CHECK(out.overrideStoryFont == true);
}

void testCycleAndHelpers() {
  using namespace eenksettings;
  FontSize fs = FontSize::System;
  for (int i = 0; i < 5; ++i) fs = nextFontSize(fs);
  CHECK(fs == FontSize::System);

  Margins m = Margins::Compact;
  for (int i = 0; i < 3; ++i) m = nextMargins(m);
  CHECK(m == Margins::Compact);

  CHECK(marginPixels(Margins::Compact) < marginPixels(Margins::Normal));
  CHECK(marginPixels(Margins::Normal) < marginPixels(Margins::Wide));
  CHECK(ttfPointSize(FontSize::Small, 16) == 12);
  CHECK(ttfPointSize(FontSize::Medium, 16) == 14);
  CHECK(ttfPointSize(FontSize::Large, 16) == 16);
  CHECK(ttfPointSize(FontSize::XLarge, 16) == 18);
  CHECK(ttfPointSize(FontSize::System, 16) == 16);
  CHECK(ttfPointSize(FontSize::System, 0) == 14);
}

}  // namespace

int main() {
  testRoundTrip();
  testDefaultsAndMalformed();
  testCycleAndHelpers();

  if (failures > 0) {
    std::printf("%d of %d settings check(s) failed\n", failures, checks);
    return 1;
  }
  std::printf("eenk settings: %d checks passed\n", checks);
  return 0;
}
