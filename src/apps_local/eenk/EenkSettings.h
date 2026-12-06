#pragma once

// Freestanding user preferences for the eenk CrossPlay app.
// Persisted atomically to /.crosspoint/eenk/settings.cfg.
// No Arduino, no HalStorage, no GfxRenderer: tested directly in host-tests/eenk/.

#include <cstddef>
#include <cstdint>
#include <string>

namespace eenksettings {

constexpr int kFormatVersion = 1;

enum class FontSize : uint8_t {
  System = 0,
  Small = 1,
  Medium = 2,
  Large = 3,
  XLarge = 4,
};

enum class Margins : uint8_t {
  Compact = 0,
  Normal = 1,
  Wide = 2,
};

struct Settings {
  FontSize fontSize = FontSize::System;
  Margins margins = Margins::Normal;
  bool overrideStoryFont = false;
};

const char* fontSizeLabel(FontSize v);
const char* marginsLabel(Margins v);
int marginPixels(Margins v);
uint16_t ttfPointSize(FontSize v, uint16_t systemPointSize);

FontSize nextFontSize(FontSize v);
Margins nextMargins(Margins v);

std::string pack(const Settings& s);
bool unpack(const char* data, size_t len, Settings& out);

}  // namespace eenksettings
