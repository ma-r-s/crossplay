#include "EenkSettings.h"

#include <cstdlib>
#include <cstring>

namespace eenksettings {

namespace {

std::string trimLine(const char* begin, const char* end) {
  while (begin < end && (*begin == ' ' || *begin == '\t' || *begin == '\r' || *begin == '\n')) ++begin;
  while (end > begin && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' || end[-1] == '\n')) --end;
  return std::string(begin, static_cast<size_t>(end - begin));
}

}  // namespace

const char* fontSizeLabel(const FontSize v) {
  switch (v) {
    case FontSize::Small:
      return "Small";
    case FontSize::Medium:
      return "Medium";
    case FontSize::Large:
      return "Large";
    case FontSize::XLarge:
      return "X-Large";
    case FontSize::System:
    default:
      return "System";
  }
}

const char* marginsLabel(const Margins v) {
  switch (v) {
    case Margins::Compact:
      return "Compact";
    case Margins::Wide:
      return "Wide";
    case Margins::Normal:
    default:
      return "Normal";
  }
}

int marginPixels(const Margins v) {
  switch (v) {
    case Margins::Compact:
      return 16;
    case Margins::Wide:
      return 36;
    case Margins::Normal:
    default:
      return 24;
  }
}

uint16_t ttfPointSize(const FontSize v, const uint16_t systemPointSize) {
  switch (v) {
    case FontSize::Small:
      return 12;
    case FontSize::Medium:
      return 14;
    case FontSize::Large:
      return 16;
    case FontSize::XLarge:
      return 18;
    case FontSize::System:
    default:
      return (systemPointSize >= 10 && systemPointSize <= 24) ? systemPointSize : 14;
  }
}

FontSize nextFontSize(const FontSize v) {
  const uint8_t next = static_cast<uint8_t>((static_cast<uint8_t>(v) + 1u) % 5u);
  return static_cast<FontSize>(next);
}

Margins nextMargins(const Margins v) {
  const uint8_t next = static_cast<uint8_t>((static_cast<uint8_t>(v) + 1u) % 3u);
  return static_cast<Margins>(next);
}

std::string pack(const Settings& s) {
  std::string out;
  out.reserve(96);
  out += "EENK_SETTINGS ";
  out += std::to_string(kFormatVersion);
  out += '\n';
  out += "font_size=";
  out += std::to_string(static_cast<int>(s.fontSize));
  out += '\n';
  out += "margins=";
  out += std::to_string(static_cast<int>(s.margins));
  out += '\n';
  out += "override_font=";
  out += s.overrideStoryFont ? "1" : "0";
  out += '\n';
  return out;
}

bool unpack(const char* data, const size_t len, Settings& out) {
  out = Settings{};
  if (data == nullptr || len == 0) return false;

  const char* p = data;
  const char* end = data + len;

  auto nextLine = [&](std::string& lineOut) -> bool {
    if (p >= end) return false;
    const char* nl = static_cast<const char*>(std::memchr(p, '\n', static_cast<size_t>(end - p)));
    const char* lineEnd = nl ? nl : end;
    lineOut = trimLine(p, lineEnd);
    p = nl ? nl + 1 : end;
    return true;
  };

  std::string header;
  if (!nextLine(header)) return false;
  constexpr const char* kPrefix = "EENK_SETTINGS ";
  constexpr size_t kPrefixLen = 14;
  if (header.size() <= kPrefixLen || header.compare(0, kPrefixLen, kPrefix) != 0) {
    return false;
  }

  char* numEnd = nullptr;
  const long version = std::strtol(header.c_str() + kPrefixLen, &numEnd, 10);
  if (numEnd == header.c_str() + kPrefixLen || *numEnd != '\0' || version < 1 || version > kFormatVersion) {
    return false;
  }

  std::string line;
  while (nextLine(line)) {
    if (line.empty()) continue;
    if (line.rfind("font_size=", 0) == 0) {
      char* e = nullptr;
      const long v = std::strtol(line.c_str() + 10, &e, 10);
      if (e != line.c_str() + 10 && *e == '\0' && v >= 0 && v <= 4) {
        out.fontSize = static_cast<FontSize>(v);
      }
    } else if (line.rfind("margins=", 0) == 0) {
      char* e = nullptr;
      const long v = std::strtol(line.c_str() + 8, &e, 10);
      if (e != line.c_str() + 8 && *e == '\0' && v >= 0 && v <= 2) {
        out.margins = static_cast<Margins>(v);
      }
    } else if (line.rfind("override_font=", 0) == 0) {
      const std::string val = line.substr(14);
      if (val == "1" || val == "true") {
        out.overrideStoryFont = true;
      } else if (val == "0" || val == "false") {
        out.overrideStoryFont = false;
      }
    }
  }
  return true;
}

}  // namespace eenksettings
