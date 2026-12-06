// Freestanding host tests for EenkMediaBmp (ENKM 1-bpp -> top-down Windows BMP).
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "../../src/apps_local/eenk/EenkMediaBmp.h"

namespace {

int checks = 0;
int failures = 0;

void check(const bool cond, const char* expr, const int line) {
  ++checks;
  if (!cond) {
    ++failures;
    std::printf("FAIL test_eenk_media_bmp.cpp:%d: %s\n", line, expr);
  }
}

#define CHECK(c) check((c), #c, __LINE__)

class MemReader final : public eenk::IReader {
 public:
  explicit MemReader(std::vector<uint8_t> data) : data_(std::move(data)) {}

  size_t read(void* dest, const size_t size) override {
    if (pos_ >= data_.size()) return 0;
    const size_t avail = data_.size() - pos_;
    const size_t n = size < avail ? size : avail;
    std::memcpy(dest, data_.data() + pos_, n);
    pos_ += n;
    return n;
  }
  bool seek(const size_t offset) override {
    if (offset > data_.size()) return false;
    pos_ = offset;
    return true;
  }
  size_t tell() const override { return pos_; }
  size_t size() const override { return data_.size(); }

 private:
  std::vector<uint8_t> data_;
  size_t pos_ = 0;
};

class MemWriter final : public eenk::IWriter {
 public:
  bool write(const void* data, const size_t size) override {
    const auto* p = static_cast<const uint8_t*>(data);
    out.insert(out.end(), p, p + size);
    return true;
  }
  std::vector<uint8_t> out;
};

uint16_t rd16(const std::vector<uint8_t>& b, const size_t off) {
  return static_cast<uint16_t>(b[off] | (static_cast<uint16_t>(b[off + 1]) << 8));
}

uint32_t rd32(const std::vector<uint8_t>& b, const size_t off) {
  return static_cast<uint32_t>(b[off]) | (static_cast<uint32_t>(b[off + 1]) << 8) |
         (static_cast<uint32_t>(b[off + 2]) << 16) | (static_cast<uint32_t>(b[off + 3]) << 24);
}

void test480x800Cover() {
  // 480/8 = 60 bytes/row (already 4-byte aligned), 800 rows = 48000 bytes.
  const uint32_t w = 480, h = 800;
  std::vector<uint8_t> buf(28 + 48000, 0xFFu);
  buf[28] = 0xAAu;  // first pixel byte on row 0
  buf[28 + 47999] = 0x55u;

  eenk::ImageMeta entry{};
  entry.offset = 28;
  entry.size = 48000;
  entry.width = w;
  entry.height = h;

  MemReader reader(buf);
  MemWriter writer;
  CHECK(eenkmedia::writeEntryAs1BppBmp(reader, entry, writer));
  CHECK(writer.out.size() == eenkmedia::kBmpHeaderSize + 48000);
  CHECK(writer.out[0] == 'B' && writer.out[1] == 'M');
  CHECK(rd32(writer.out, 2) == eenkmedia::kBmpHeaderSize + 48000);
  CHECK(rd32(writer.out, 10) == eenkmedia::kBmpHeaderSize);
  CHECK(rd32(writer.out, 14) == 40u);
  CHECK(rd32(writer.out, 18) == 480u);
  CHECK(static_cast<int32_t>(rd32(writer.out, 22)) == -800);  // top-down
  CHECK(rd16(writer.out, 26) == 1u);
  CHECK(rd16(writer.out, 28) == 1u);
  CHECK(rd32(writer.out, 30) == 0u);
  CHECK(rd32(writer.out, 46) == 2u);
  // Palette: 0=black, 1=white.
  CHECK(writer.out[54] == 0x00 && writer.out[55] == 0x00 && writer.out[56] == 0x00);
  CHECK(writer.out[58] == 0xFF && writer.out[59] == 0xFF && writer.out[60] == 0xFF);
  // Pixel payload matches top-down without flipping.
  CHECK(writer.out[62] == 0xAAu);
  CHECK(writer.out[62 + 47999] == 0x55u);
}

void testUnalignedRowPadding() {
  // 152x152 has srcRowStride = 19 bytes, bmpRowStride = 20 bytes (1 white pad byte).
  CHECK(eenkmedia::enkmRowStride(152) == 19);
  CHECK(eenkmedia::bmpRowStride(152) == 20);

  // 10x3 has srcRowStride = 2 bytes, bmpRowStride = 4 bytes (2 white pad bytes).
  std::vector<uint8_t> raw = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66};
  eenk::ImageMeta entry{};
  entry.offset = 0;
  entry.size = static_cast<uint32_t>(raw.size());
  entry.width = 10;
  entry.height = 3;

  MemReader reader(raw);
  MemWriter writer;
  CHECK(eenkmedia::writeEntryAs1BppBmp(reader, entry, writer));
  CHECK(writer.out.size() == eenkmedia::kBmpHeaderSize + 12);
  // Row 0: 0x11, 0x22, 0xFF, 0xFF
  CHECK(writer.out[62] == 0x11 && writer.out[63] == 0x22 && writer.out[64] == 0xFF && writer.out[65] == 0xFF);
  // Row 2: 0x55, 0x66, 0xFF, 0xFF
  CHECK(writer.out[70] == 0x55 && writer.out[71] == 0x66 && writer.out[72] == 0xFF && writer.out[73] == 0xFF);
}

void testRejectInvalid() {
  std::vector<uint8_t> tiny = {0x00};
  eenk::ImageMeta bad{};
  bad.width = 0;
  bad.height = 10;
  bad.size = 10;
  MemReader r1(tiny);
  MemWriter w1;
  CHECK(!eenkmedia::writeEntryAs1BppBmp(r1, bad, w1));

  // Truncated payload
  eenk::ImageMeta trunc{};
  trunc.width = 16;
  trunc.height = 4;
  trunc.size = 4;  // needs 8
  MemReader r2(tiny);
  MemWriter w2;
  CHECK(!eenkmedia::writeEntryAs1BppBmp(r2, trunc, w2));

  // Cache key includes story path and dimensions/offset/size
  eenk::ImageMeta e{};
  e.offset = 28;
  e.size = 48000;
  e.width = 480;
  e.height = 800;
  const std::string k = eenkmedia::formatCoverCacheKey("/stories/a/story.bin", e);
  CHECK(k == "/stories/a/story.bin|28|48000|480|800");
}

}  // namespace

int main() {
  test480x800Cover();
  testUnalignedRowPadding();
  testRejectInvalid();
  if (failures > 0) {
    std::printf("eenk media bmp: %d/%d FAILED\n", failures, checks);
    return 1;
  }
  std::printf("eenk media bmp: %d checks passed\n", checks);
  return 0;
}
