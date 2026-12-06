#pragma once

// Freestanding converter from an eenk 1-bpp ENKM media entry (MSB-first,
// bit==0 ink / bit==1 paper, top-down) to a standard top-down 1-bpp Windows
// BMP that CrossPlay's Bitmap / SleepActivity pipeline renders natively.

#include <eenk/EenkIo.h>
#include <eenk/EenkMeta.h>

#include <cstdint>
#include <string>

namespace eenkmedia {

constexpr uint32_t kBmpHeaderSize = 62;  // 14 file + 40 DIB + 8 (2-entry palette)

// Byte stride of one BMP scanline (1-bpp, padded to 4-byte boundary).
constexpr uint32_t bmpRowStride(const uint32_t width) { return ((width + 31u) / 32u) * 4u; }

// Byte stride of one ENKM scanline (1-bpp, packed to byte boundary).
constexpr uint32_t enkmRowStride(const uint32_t width) { return (width + 7u) / 8u; }

// Populates a 62-byte top-down 1-bpp Windows BMP header in `outHeader`
// (palette[0] = black, palette[1] = white, matching ENKM polarity).
void build1BppTopDownBmpHeader(uint8_t outHeader[kBmpHeaderSize], uint32_t width, uint32_t height);

// Streams a single ENKM entry from `reader` into a complete top-down 1-bpp BMP
// written to `writer`. Returns false on invalid dimensions or I/O error.
bool writeEntryAs1BppBmp(eenk::IReader& reader, const eenk::ImageMeta& entry, eenk::IWriter& writer);

// Formats a cache tag string uniquely identifying a story's @cover entry so
// SleepActivity can reuse an already-written cover.bmp without rewriting SD.
std::string formatCoverCacheKey(const std::string& storyPath, const eenk::ImageMeta& entry);

}  // namespace eenkmedia
