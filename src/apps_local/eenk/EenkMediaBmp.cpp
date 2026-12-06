#include "EenkMediaBmp.h"

#include <cstdio>
#include <cstring>
#include <vector>

namespace eenkmedia {

namespace {

void putLe16(uint8_t* p, const uint16_t v) {
  p[0] = static_cast<uint8_t>(v & 0xFFu);
  p[1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
}

void putLe32(uint8_t* p, const uint32_t v) {
  p[0] = static_cast<uint8_t>(v & 0xFFu);
  p[1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
  p[2] = static_cast<uint8_t>((v >> 16) & 0xFFu);
  p[3] = static_cast<uint8_t>((v >> 24) & 0xFFu);
}

}  // namespace

void build1BppTopDownBmpHeader(uint8_t outHeader[kBmpHeaderSize], const uint32_t width, const uint32_t height) {
  std::memset(outHeader, 0, kBmpHeaderSize);

  const uint32_t dstRowBytes = bmpRowStride(width);
  const uint32_t imageBytes = dstRowBytes * height;
  const uint32_t fileBytes = kBmpHeaderSize + imageBytes;

  // BITMAPFILEHEADER (14 bytes)
  outHeader[0] = 'B';
  outHeader[1] = 'M';
  putLe32(outHeader + 2, fileBytes);
  putLe32(outHeader + 10, kBmpHeaderSize);

  // BITMAPINFOHEADER (40 bytes)
  putLe32(outHeader + 14, 40u);
  putLe32(outHeader + 18, width);
  // Negative height selects top-down scanline order, matching ENKM.
  const uint32_t negHeight = static_cast<uint32_t>(-static_cast<int32_t>(height));
  putLe32(outHeader + 22, negHeight);
  putLe16(outHeader + 26, 1u);  // planes
  putLe16(outHeader + 28, 1u);  // bpp
  putLe32(outHeader + 30, 0u);  // BI_RGB
  putLe32(outHeader + 34, imageBytes);
  putLe32(outHeader + 46, 2u);  // biClrUsed

  // 2-entry BGRA palette: index 0 = black (ink), index 1 = white (paper).
  outHeader[54] = 0x00;
  outHeader[55] = 0x00;
  outHeader[56] = 0x00;
  outHeader[57] = 0x00;
  outHeader[58] = 0xFF;
  outHeader[59] = 0xFF;
  outHeader[60] = 0xFF;
  outHeader[61] = 0x00;
}

bool writeEntryAs1BppBmp(eenk::IReader& reader, const eenk::ImageMeta& entry, eenk::IWriter& writer) {
  if (entry.width == 0 || entry.height == 0 || entry.width > 2048 || entry.height > 3072) {
    return false;
  }

  const uint32_t srcRowBytes = enkmRowStride(entry.width);
  const uint32_t dstRowBytes = bmpRowStride(entry.width);
  if (entry.size < srcRowBytes * entry.height) {
    return false;
  }

  uint8_t header[kBmpHeaderSize];
  build1BppTopDownBmpHeader(header, entry.width, entry.height);
  if (!writer.write(header, sizeof(header))) {
    return false;
  }

  if (!reader.seek(entry.offset)) {
    return false;
  }

  std::vector<uint8_t> row(dstRowBytes, 0xFFu);
  for (uint32_t y = 0; y < entry.height; ++y) {
    if (reader.read(row.data(), srcRowBytes) != srcRowBytes) {
      return false;
    }
    // Pad trailing bytes in each 4-byte-aligned scanline with white (0xFF).
    for (uint32_t b = srcRowBytes; b < dstRowBytes; ++b) {
      row[b] = 0xFFu;
    }
    if (!writer.write(row.data(), dstRowBytes)) {
      return false;
    }
  }
  return true;
}

std::string formatCoverCacheKey(const std::string& storyPath, const eenk::ImageMeta& entry) {
  char buf[96];
  std::snprintf(buf, sizeof(buf), "|%u|%u|%u|%u", static_cast<unsigned>(entry.offset),
                static_cast<unsigned>(entry.size), static_cast<unsigned>(entry.width),
                static_cast<unsigned>(entry.height));
  return storyPath + buf;
}

}  // namespace eenkmedia
