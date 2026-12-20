#pragma once

// Freestanding Sketchpad core: 1-bit canvas, circular-cap stroke rasterizer,
// bounded undo/redo history, standard 1-bit BMP codec, ink-preserving thumbnail
// downsampler, layout geometry, and plain-text config codec.
//
// No Arduino, GfxRenderer, or HalStorage dependencies so host-tests/sketch can
// exercise every path natively under -Wall -Wextra -Werror.

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace sketch {

enum class Tool : uint8_t { Pen = 0, Eraser = 1 };
enum class BrushSize : uint8_t { Small = 0, Medium = 1, Large = 2 };

constexpr int kToolCount = 6;
constexpr int kMaxUndo = 12;
constexpr int kMaxSketches = 99;
constexpr int kCardsPerPage = 4;

constexpr int brushRadius(const Tool tool, const BrushSize size) {
  if (tool == Tool::Eraser) {
    switch (size) {
      case BrushSize::Small:
        return 6;
      case BrushSize::Medium:
        return 12;
      case BrushSize::Large:
        return 20;
    }
    return 12;
  }
  switch (size) {
    case BrushSize::Small:
      return 1;
    case BrushSize::Medium:
      return 2;
    case BrushSize::Large:
      return 4;
  }
  return 2;
}

constexpr int previewDotRadius(const BrushSize size) {
  switch (size) {
    case BrushSize::Small:
      return 3;
    case BrushSize::Medium:
      return 6;
    case BrushSize::Large:
      return 10;
  }
  return 6;
}

constexpr BrushSize nextBrushSize(const BrushSize size) {
  switch (size) {
    case BrushSize::Small:
      return BrushSize::Medium;
    case BrushSize::Medium:
      return BrushSize::Large;
    case BrushSize::Large:
      return BrushSize::Small;
  }
  return BrushSize::Medium;
}

struct Rect {
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;

  bool contains(const int px, const int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

enum class ToolbarButton : uint8_t {
  Pen = 0,
  Eraser = 1,
  Size = 2,
  Undo = 3,
  Redo = 4,
  Clear = 5,
};

struct CanvasLayout {
  int margin = 16;
  Rect toolbar[kToolCount] = {};
  Rect canvasFrame = {};
  Rect canvas = {};
};

// Computes toolbar and canvas rectangles for any portrait panel (480x800 on X4 Pro,
// 552x768 on EEGO A4). `chromeHeight` is toybox::kChromeHeight.
inline CanvasLayout computeCanvasLayout(const int screenW, const int screenH, const int chromeHeight) {
  CanvasLayout out{};
  constexpr int kMargin = 16;
  constexpr int kToolbarGap = 6;
  constexpr int kToolbarTopGap = 10;
  constexpr int kToolbarH = 50;
  constexpr int kCanvasTopGap = 10;
  constexpr int kBorder = 2;

  out.margin = kMargin;
  const int fullW = screenW - 2 * kMargin;
  const int toolY = chromeHeight + kToolbarTopGap;
  const int totalGap = kToolbarGap * (kToolCount - 1);
  const int baseW = (fullW - totalGap) / kToolCount;
  const int extraW = (fullW - totalGap) % kToolCount;

  int curX = kMargin;
  for (int i = 0; i < kToolCount; ++i) {
    const int w = baseW + (i < extraW ? 1 : 0);
    out.toolbar[i] = Rect{curX, toolY, w, kToolbarH};
    curX += w + kToolbarGap;
  }

  const int frameY = toolY + kToolbarH + kCanvasTopGap;
  const int frameH = std::max(64, screenH - kMargin - frameY);
  // Keep inner canvas width byte-aligned (multiple of 8) and centered inside the frame.
  const int maxInnerW = std::max(8, fullW - 2 * kBorder);
  const int innerW = maxInnerW & ~7;
  const int innerH = std::max(8, frameH - 2 * kBorder);
  const int frameW = innerW + 2 * kBorder;
  const int frameX = (screenW - frameW) / 2;

  out.canvasFrame = Rect{frameX, frameY, frameW, innerH + 2 * kBorder};
  out.canvas = Rect{frameX + kBorder, frameY + kBorder, innerW, innerH};
  return out;
}

struct PageCardLayout {
  Rect card = {};
  Rect thumb = {};
  Rect labelBand = {};
  Rect delBtn = {};
};

struct PagesLayout {
  PageCardLayout cards[kCardsPerPage] = {};
  Rect pagerBand = {};
};

inline PagesLayout computePagesLayout(const int screenW, const int screenH, const int chromeHeight) {
  PagesLayout out{};
  constexpr int kMargin = 16;
  constexpr int kGap = 12;
  constexpr int kTopGap = 14;
  constexpr int kPagerH = 44;
  constexpr int kFooterGap = 10;
  constexpr int kLabelH = 40;
  constexpr int kThumbPad = 6;
  constexpr int kDelW = 58;

  const int topY = chromeHeight + kTopGap;
  const int pagerY = screenH - kMargin - kPagerH;
  out.pagerBand = Rect{kMargin, pagerY, screenW - 2 * kMargin, kPagerH};

  const int gridH = std::max(160, pagerY - kFooterGap - topY);
  const int cardW = (screenW - 2 * kMargin - kGap) / 2;
  const int cardH = (gridH - kGap) / 2;

  for (int i = 0; i < kCardsPerPage; ++i) {
    const int col = i % 2;
    const int row = i / 2;
    const int cx = kMargin + col * (cardW + kGap);
    const int cy = topY + row * (cardH + kGap);
    PageCardLayout& c = out.cards[i];
    c.card = Rect{cx, cy, cardW, cardH};
    c.thumb = Rect{cx + kThumbPad, cy + kThumbPad, std::max(8, cardW - 2 * kThumbPad),
                   std::max(8, cardH - kLabelH - 2 * kThumbPad)};
    c.labelBand = Rect{cx, cy + cardH - kLabelH, cardW, kLabelH};
    c.delBtn = Rect{cx + cardW - kDelW - 4, cy + cardH - kLabelH + 4, kDelW, kLabelH - 8};
  }
  return out;
}

// ---- Memory allocator hooks (default: std::malloc / std::free) ----

using AllocFn = uint8_t* (*)(size_t);
using FreeFn = void (*)(uint8_t*);

inline uint8_t* defaultAlloc(const size_t bytes) { return static_cast<uint8_t*>(std::malloc(bytes)); }
inline void defaultFree(uint8_t* ptr) { std::free(ptr); }

// ---- 1-bit packed canvas (MSB-first, 1 = white, 0 = black ink) ----

class Canvas {
 public:
  Canvas() = default;
  ~Canvas() { release(); }

  Canvas(const Canvas&) = delete;
  Canvas& operator=(const Canvas&) = delete;

  bool init(const int w, const int h, AllocFn allocFn = defaultAlloc, FreeFn freeFn = defaultFree) {
    release();
    if (w <= 0 || h <= 0) return false;
    allocFn_ = allocFn ? allocFn : defaultAlloc;
    freeFn_ = freeFn ? freeFn : defaultFree;
    const int rb = (w + 7) / 8;
    const size_t total = static_cast<size_t>(rb) * static_cast<size_t>(h);
    uint8_t* mem = allocFn_(total);
    if (!mem) return false;
    data_ = mem;
    width_ = w;
    height_ = h;
    rowBytes_ = rb;
    sizeBytes_ = total;
    clear();
    return true;
  }

  void release() {
    if (data_ && freeFn_) {
      freeFn_(data_);
    }
    data_ = nullptr;
    width_ = 0;
    height_ = 0;
    rowBytes_ = 0;
    sizeBytes_ = 0;
  }

  bool valid() const { return data_ != nullptr && width_ > 0 && height_ > 0; }
  int width() const { return width_; }
  int height() const { return height_; }
  int rowBytes() const { return rowBytes_; }
  size_t sizeBytes() const { return sizeBytes_; }
  uint8_t* data() { return data_; }
  const uint8_t* data() const { return data_; }

  void clear() {
    if (data_) std::memset(data_, 0xFF, sizeBytes_);
  }

  bool isBlank() const {
    if (!valid()) return true;
    const int fullBytes = width_ / 8;
    const int remBits = width_ & 7;
    const uint8_t tailMask = remBits ? static_cast<uint8_t>(0xFFu << (8 - remBits)) : 0;
    for (int y = 0; y < height_; ++y) {
      const uint8_t* row = data_ + static_cast<size_t>(y) * static_cast<size_t>(rowBytes_);
      for (int b = 0; b < fullBytes; ++b) {
        if (row[b] != 0xFF) return false;
      }
      if (remBits && ((row[fullBytes] & tailMask) != tailMask)) return false;
    }
    return true;
  }

  bool getPixel(const int x, const int y) const {
    if (!valid() || x < 0 || x >= width_ || y < 0 || y >= height_) return false;
    const uint8_t byte = data_[static_cast<size_t>(y) * static_cast<size_t>(rowBytes_) + static_cast<size_t>(x >> 3)];
    return (byte & static_cast<uint8_t>(0x80u >> (x & 7))) == 0;
  }

  void setPixel(const int x, const int y, const bool ink) {
    if (!valid() || x < 0 || x >= width_ || y < 0 || y >= height_) return;
    uint8_t& byte = data_[static_cast<size_t>(y) * static_cast<size_t>(rowBytes_) + static_cast<size_t>(x >> 3)];
    const uint8_t mask = static_cast<uint8_t>(0x80u >> (x & 7));
    if (ink) {
      byte = static_cast<uint8_t>(byte & ~mask);
    } else {
      byte = static_cast<uint8_t>(byte | mask);
    }
  }

  // Fast horizontal span fill [x0, x1] inclusive at row y.
  void fillSpan(const int y, int x0, int x1, const bool ink) {
    if (!valid() || y < 0 || y >= height_) return;
    if (x0 > x1) std::swap(x0, x1);
    if (x1 < 0 || x0 >= width_) return;
    if (x0 < 0) x0 = 0;
    if (x1 >= width_) x1 = width_ - 1;

    uint8_t* row = data_ + static_cast<size_t>(y) * static_cast<size_t>(rowBytes_);
    const int b0 = x0 >> 3;
    const int b1 = x1 >> 3;
    const uint8_t headMask = static_cast<uint8_t>(0xFFu >> (x0 & 7));
    const uint8_t tailMask = static_cast<uint8_t>(0xFFu << (7 - (x1 & 7)));

    if (b0 == b1) {
      const uint8_t mask = static_cast<uint8_t>(headMask & tailMask);
      row[b0] = ink ? static_cast<uint8_t>(row[b0] & ~mask) : static_cast<uint8_t>(row[b0] | mask);
      return;
    }

    row[b0] = ink ? static_cast<uint8_t>(row[b0] & ~headMask) : static_cast<uint8_t>(row[b0] | headMask);
    if (b1 > b0 + 1) {
      std::memset(row + b0 + 1, ink ? 0x00 : 0xFF, static_cast<size_t>(b1 - b0 - 1));
    }
    row[b1] = ink ? static_cast<uint8_t>(row[b1] & ~tailMask) : static_cast<uint8_t>(row[b1] | tailMask);
  }

  // Filled circular brush stamp centered at (cx, cy).
  void stampDisc(const int cx, const int cy, const int radius, const bool ink) {
    if (!valid()) return;
    if (radius <= 0) {
      setPixel(cx, cy, ink);
      return;
    }
    const int r2 = radius * radius + radius / 2;
    for (int dy = -radius; dy <= radius; ++dy) {
      const int y = cy + dy;
      if (y < 0 || y >= height_) continue;
      const int dy2 = dy * dy;
      int dx = radius;
      while (dx > 0 && dx * dx + dy2 > r2) --dx;
      fillSpan(y, cx - dx, cx + dx, ink);
    }
  }

  // Draws a smooth round-capped stroke segment between (x0, y0) and (x1, y1).
  void drawSegment(int x0, int y0, const int x1, const int y1, const int radius, const bool ink) {
    if (!valid()) return;
    stampDisc(x0, y0, radius, ink);
    if (x0 == x1 && y0 == y1) return;

    const int dx = std::abs(x1 - x0);
    const int sx = x0 < x1 ? 1 : -1;
    const int dy = -std::abs(y1 - y0);
    const int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    const int stride = radius >= 6 ? std::max(1, radius / 3) : 1;
    int steps = 0;

    while (x0 != x1 || y0 != y1) {
      const int e2 = 2 * err;
      if (e2 >= dy) {
        err += dy;
        x0 += sx;
      }
      if (e2 <= dx) {
        err += dx;
        y0 += sy;
      }
      ++steps;
      if (steps >= stride) {
        stampDisc(x0, y0, radius, ink);
        steps = 0;
      }
    }
    if (steps != 0) {
      stampDisc(x1, y1, radius, ink);
    }
  }

 private:
  uint8_t* data_ = nullptr;
  int width_ = 0;
  int height_ = 0;
  int rowBytes_ = 0;
  size_t sizeBytes_ = 0;
  AllocFn allocFn_ = defaultAlloc;
  FreeFn freeFn_ = defaultFree;
};

// ---- Bounded Undo/Redo snapshot history with buffer pooling ----

class History {
 public:
  History() = default;
  ~History() { release(); }

  History(const History&) = delete;
  History& operator=(const History&) = delete;

  void configure(const size_t snapshotBytes, AllocFn allocFn = defaultAlloc, FreeFn freeFn = defaultFree) {
    if (snapshotBytes_ == snapshotBytes && allocFn_ == (allocFn ? allocFn : defaultAlloc) &&
        freeFn_ == (freeFn ? freeFn : defaultFree)) {
      clear();
      return;
    }
    release();
    snapshotBytes_ = snapshotBytes;
    allocFn_ = allocFn ? allocFn : defaultAlloc;
    freeFn_ = freeFn ? freeFn : defaultFree;
  }

  void clear() {
    while (undoCount_ > 0) returnToPool(undoBufs_[--undoCount_]);
    while (redoCount_ > 0) returnToPool(redoBufs_[--redoCount_]);
  }

  void release() {
    clear();
    while (poolCount_ > 0) {
      if (freeFn_) freeFn_(pool_[--poolCount_]);
    }
    snapshotBytes_ = 0;
  }

  bool canUndo() const { return undoCount_ > 0; }
  bool canRedo() const { return redoCount_ > 0; }
  int undoDepth() const { return undoCount_; }
  int redoDepth() const { return redoCount_; }

  // Records `canvas` before a destructive edit (new stroke or Clear).
  bool pushUndo(const Canvas& canvas) {
    if (!canvas.valid() || canvas.sizeBytes() != snapshotBytes_ || snapshotBytes_ == 0) return false;
    while (redoCount_ > 0) returnToPool(redoBufs_[--redoCount_]);

    uint8_t* slot = nullptr;
    if (undoCount_ == kMaxUndo) {
      slot = undoBufs_[0];
      for (int i = 1; i < kMaxUndo; ++i) undoBufs_[i - 1] = undoBufs_[i];
      --undoCount_;
    } else {
      slot = acquireBuffer();
      if (!slot) {
        if (undoCount_ == 0) return false;
        slot = undoBufs_[0];
        for (int i = 1; i < undoCount_; ++i) undoBufs_[i - 1] = undoBufs_[i];
        --undoCount_;
      }
    }
    std::memcpy(slot, canvas.data(), snapshotBytes_);
    undoBufs_[undoCount_++] = slot;
    return true;
  }

  bool undo(Canvas& canvas) {
    if (undoCount_ == 0 || !canvas.valid() || canvas.sizeBytes() != snapshotBytes_) return false;
    uint8_t* redoSlot = acquireBuffer();
    if (!redoSlot && redoCount_ == kMaxUndo) {
      redoSlot = redoBufs_[0];
      for (int i = 1; i < kMaxUndo; ++i) redoBufs_[i - 1] = redoBufs_[i];
      --redoCount_;
    }
    uint8_t* prev = undoBufs_[--undoCount_];
    if (redoSlot) {
      if (redoCount_ == kMaxUndo) {
        returnToPool(redoBufs_[0]);
        for (int i = 1; i < kMaxUndo; ++i) redoBufs_[i - 1] = redoBufs_[i];
        --redoCount_;
      }
      std::memcpy(redoSlot, canvas.data(), snapshotBytes_);
      redoBufs_[redoCount_++] = redoSlot;
    }
    std::memcpy(canvas.data(), prev, snapshotBytes_);
    returnToPool(prev);
    return true;
  }

  bool redo(Canvas& canvas) {
    if (redoCount_ == 0 || !canvas.valid() || canvas.sizeBytes() != snapshotBytes_) return false;
    uint8_t* undoSlot = acquireBuffer();
    if (!undoSlot && undoCount_ == kMaxUndo) {
      undoSlot = undoBufs_[0];
      for (int i = 1; i < kMaxUndo; ++i) undoBufs_[i - 1] = undoBufs_[i];
      --undoCount_;
    }
    uint8_t* next = redoBufs_[--redoCount_];
    if (undoSlot) {
      if (undoCount_ == kMaxUndo) {
        returnToPool(undoBufs_[0]);
        for (int i = 1; i < kMaxUndo; ++i) undoBufs_[i - 1] = undoBufs_[i];
        --undoCount_;
      }
      std::memcpy(undoSlot, canvas.data(), snapshotBytes_);
      undoBufs_[undoCount_++] = undoSlot;
    }
    std::memcpy(canvas.data(), next, snapshotBytes_);
    returnToPool(next);
    return true;
  }

 private:
  static constexpr int kPoolCap = kMaxUndo + 2;

  uint8_t* acquireBuffer() {
    if (poolCount_ > 0) return pool_[--poolCount_];
    if (!allocFn_ || snapshotBytes_ == 0) return nullptr;
    return allocFn_(snapshotBytes_);
  }

  void returnToPool(uint8_t* buf) {
    if (!buf) return;
    if (poolCount_ < kPoolCap) {
      pool_[poolCount_++] = buf;
    } else if (freeFn_) {
      freeFn_(buf);
    }
  }

  uint8_t* undoBufs_[kMaxUndo] = {};
  uint8_t* redoBufs_[kMaxUndo] = {};
  uint8_t* pool_[kPoolCap] = {};
  int undoCount_ = 0;
  int redoCount_ = 0;
  int poolCount_ = 0;
  size_t snapshotBytes_ = 0;
  AllocFn allocFn_ = defaultAlloc;
  FreeFn freeFn_ = defaultFree;
};

// ---- Standard 1-bit monochrome Windows BMP encoder / decoder ----

constexpr size_t kBmpHeaderSize = 62;

inline size_t bmpRowStride(const int width) { return static_cast<size_t>(((width + 31) / 32) * 4); }

inline size_t bmpFileSize(const int width, const int height) {
  if (width <= 0 || height <= 0) return 0;
  return kBmpHeaderSize + bmpRowStride(width) * static_cast<size_t>(height);
}

inline void putLe16(uint8_t* dst, const uint16_t v) {
  dst[0] = static_cast<uint8_t>(v & 0xFFu);
  dst[1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
}

inline void putLe32(uint8_t* dst, const uint32_t v) {
  dst[0] = static_cast<uint8_t>(v & 0xFFu);
  dst[1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
  dst[2] = static_cast<uint8_t>((v >> 16) & 0xFFu);
  dst[3] = static_cast<uint8_t>((v >> 24) & 0xFFu);
}

inline uint16_t getLe16(const uint8_t* src) {
  return static_cast<uint16_t>(src[0]) | static_cast<uint16_t>(static_cast<uint16_t>(src[1]) << 8);
}

inline uint32_t getLe32(const uint8_t* src) {
  return static_cast<uint32_t>(src[0]) | (static_cast<uint32_t>(src[1]) << 8) | (static_cast<uint32_t>(src[2]) << 16) |
         (static_cast<uint32_t>(src[3]) << 24);
}

// Writes the 62-byte monochrome BMP header (palette: 0 = black, 1 = white).
inline void buildBmpHeader(const int width, const int height, uint8_t out[kBmpHeaderSize]) {
  std::memset(out, 0, kBmpHeaderSize);
  const uint32_t stride = static_cast<uint32_t>(bmpRowStride(width));
  const uint32_t imgBytes = stride * static_cast<uint32_t>(height);
  const uint32_t fileBytes = static_cast<uint32_t>(kBmpHeaderSize) + imgBytes;

  // BITMAPFILEHEADER (14 bytes)
  out[0] = 'B';
  out[1] = 'M';
  putLe32(out + 2, fileBytes);
  putLe32(out + 10, static_cast<uint32_t>(kBmpHeaderSize));

  // BITMAPINFOHEADER (40 bytes)
  putLe32(out + 14, 40);
  putLe32(out + 18, static_cast<uint32_t>(width));
  putLe32(out + 22, static_cast<uint32_t>(height));  // positive = bottom-up
  putLe16(out + 26, 1);                              // planes
  putLe16(out + 28, 1);                              // bits per pixel
  putLe32(out + 30, 0);                              // BI_RGB
  putLe32(out + 34, imgBytes);
  putLe32(out + 38, 8661);  // ~220 DPI
  putLe32(out + 42, 8661);
  putLe32(out + 46, 2);
  putLe32(out + 50, 2);

  // Color table (8 bytes): index 0 = black, index 1 = white.
  out[54] = 0x00;
  out[55] = 0x00;
  out[56] = 0x00;
  out[57] = 0x00;
  out[58] = 0xFF;
  out[59] = 0xFF;
  out[60] = 0xFF;
  out[61] = 0x00;
}

// Encodes `canvas` as a standard 1-bit bottom-up BMP into `out`.
// Returns total bytes written, or 0 if `outCap` is too small.
inline size_t encodeBmp1Bit(const Canvas& canvas, uint8_t* out, const size_t outCap) {
  if (!canvas.valid() || !out) return 0;
  const size_t total = bmpFileSize(canvas.width(), canvas.height());
  if (total == 0 || outCap < total) return 0;

  buildBmpHeader(canvas.width(), canvas.height(), out);
  const size_t dstStride = bmpRowStride(canvas.width());
  const size_t srcStride = static_cast<size_t>(canvas.rowBytes());
  const int h = canvas.height();

  for (int row = 0; row < h; ++row) {
    const int srcY = h - 1 - row;  // BMP bottom-up order
    uint8_t* dstRow = out + kBmpHeaderSize + static_cast<size_t>(row) * dstStride;
    const uint8_t* srcRow = canvas.data() + static_cast<size_t>(srcY) * srcStride;
    std::memcpy(dstRow, srcRow, srcStride);
    if (dstStride > srcStride) {
      std::memset(dstRow + srcStride, 0xFF, dstStride - srcStride);
    }
  }
  return total;
}

struct BmpInfo {
  int width = 0;
  int height = 0;
  uint32_t pixelOffset = 0;
  size_t rowStride = 0;
  bool topDown = false;
  bool invertBits = false;  // true if palette index 1 is darker than index 0
};

// Parses a 1-bit uncompressed BMP header (at least 54 bytes, plus optional 8-byte palette).
inline bool parseBmpHeader(const uint8_t* data, const size_t size, BmpInfo& info) {
  if (!data || size < 54) return false;
  if (data[0] != 'B' || data[1] != 'M') return false;
  const uint32_t pixelOffset = getLe32(data + 10);
  const uint32_t dibSize = getLe32(data + 14);
  if (dibSize < 40 || pixelOffset < 14 + dibSize) return false;
  const int32_t rawW = static_cast<int32_t>(getLe32(data + 18));
  const int32_t rawH = static_cast<int32_t>(getLe32(data + 22));
  const uint16_t planes = getLe16(data + 26);
  const uint16_t bpp = getLe16(data + 28);
  const uint32_t compression = getLe32(data + 30);
  if (rawW <= 0 || rawH == 0 || planes != 1 || bpp != 1 || compression != 0) return false;
  if (rawW > 4096 || std::abs(rawH) > 4096) return false;

  info.width = rawW;
  info.height = rawH < 0 ? -rawH : rawH;
  info.topDown = rawH < 0;
  info.pixelOffset = pixelOffset;
  info.rowStride = bmpRowStride(info.width);
  info.invertBits = false;

  const size_t palOff = 14 + dibSize;
  if (palOff + 8 <= size && palOff + 8 <= pixelOffset) {
    const int luma0 = data[palOff + 0] + data[palOff + 1] + data[palOff + 2];
    const int luma1 = data[palOff + 4] + data[palOff + 5] + data[palOff + 6];
    info.invertBits = (luma0 > luma1);
  }
  return true;
}

// Decodes a 1-bit BMP buffer into `canvas`, centering if dimensions differ.
inline bool decodeBmp1Bit(const uint8_t* data, const size_t size, Canvas& canvas) {
  if (!canvas.valid()) return false;
  BmpInfo info{};
  if (!parseBmpHeader(data, size, info)) return false;
  const size_t needed = static_cast<size_t>(info.pixelOffset) + info.rowStride * static_cast<size_t>(info.height);
  if (size < needed) return false;

  canvas.clear();
  const int offX = (canvas.width() - info.width) / 2;
  const int offY = (canvas.height() - info.height) / 2;

  // Fast path: exact dimensions and matching polarity.
  if (offX == 0 && offY == 0 && info.width == canvas.width() && info.height == canvas.height() && !info.invertBits) {
    const size_t copyBytes = static_cast<size_t>(canvas.rowBytes());
    for (int y = 0; y < info.height; ++y) {
      const int fileRow = info.topDown ? y : (info.height - 1 - y);
      const uint8_t* srcRow = data + info.pixelOffset + static_cast<size_t>(fileRow) * info.rowStride;
      uint8_t* dstRow = canvas.data() + static_cast<size_t>(y) * copyBytes;
      std::memcpy(dstRow, srcRow, copyBytes);
    }
    return true;
  }

  for (int y = 0; y < info.height; ++y) {
    const int dstY = y + offY;
    if (dstY < 0 || dstY >= canvas.height()) continue;
    const int fileRow = info.topDown ? y : (info.height - 1 - y);
    const uint8_t* srcRow = data + info.pixelOffset + static_cast<size_t>(fileRow) * info.rowStride;
    for (int x = 0; x < info.width; ++x) {
      const int dstX = x + offX;
      if (dstX < 0 || dstX >= canvas.width()) continue;
      const bool bitIsZero = (srcRow[x >> 3] & static_cast<uint8_t>(0x80u >> (x & 7))) == 0;
      const bool ink = info.invertBits ? !bitIsZero : bitIsZero;
      if (ink) canvas.setPixel(dstX, dstY, true);
    }
  }
  return true;
}

// Ink-preserving downsample of a 1-bit BMP into a thumbnail `dst` canvas.
// Any black source pixel falling inside a destination cell lights that cell,
// so thin pen lines remain visible in gallery thumbnails.
inline bool downsampleBmpToCanvas(const uint8_t* data, const size_t size, Canvas& dst) {
  if (!dst.valid()) return false;
  BmpInfo info{};
  if (!parseBmpHeader(data, size, info)) return false;
  const size_t needed = static_cast<size_t>(info.pixelOffset) + info.rowStride * static_cast<size_t>(info.height);
  if (size < needed) return false;

  dst.clear();
  const int dw = dst.width();
  const int dh = dst.height();
  for (int sy = 0; sy < info.height; ++sy) {
    const int dy = (sy * dh) / info.height;
    const int fileRow = info.topDown ? sy : (info.height - 1 - sy);
    const uint8_t* srcRow = data + info.pixelOffset + static_cast<size_t>(fileRow) * info.rowStride;
    const uint8_t blankByte = info.invertBits ? 0x00 : 0xFF;
    const int rowBytes = (info.width + 7) / 8;
    for (int b = 0; b < rowBytes; ++b) {
      const uint8_t byte = srcRow[b];
      if (byte == blankByte) continue;
      const int baseX = b * 8;
      for (int bit = 0; bit < 8; ++bit) {
        const int sx = baseX + bit;
        if (sx >= info.width) break;
        const bool bitIsZero = (byte & static_cast<uint8_t>(0x80u >> bit)) == 0;
        const bool ink = info.invertBits ? !bitIsZero : bitIsZero;
        if (ink) {
          const int dx = (sx * dw) / info.width;
          dst.setPixel(dx, dy, true);
        }
      }
    }
  }
  return true;
}

// Decodes a PackBits-RLE 1-bit bitmap (MSB-first, 1 = white, 0 = black) of size
// `srcW x srcH` centered into `dst`. Used for the built-in first-launch example.
inline bool decodePackBitsIntoCanvas(const uint8_t* rle, const size_t rleSize, const int srcW, const int srcH,
                                     Canvas& dst) {
  if (!rle || rleSize == 0 || srcW <= 0 || srcH <= 0 || !dst.valid()) return false;
  const int srcRb = (srcW + 7) / 8;
  const size_t expected = static_cast<size_t>(srcRb) * static_cast<size_t>(srcH);
  const int offX = (dst.width() - srcW) / 2;
  const int offY = (dst.height() - srcH) / 2;

  dst.clear();
  size_t outIdx = 0;
  size_t pos = 0;

  auto emitByte = [&](const uint8_t byte) {
    if (outIdx >= expected) return;
    if (byte != 0xFF) {
      const int sy = static_cast<int>(outIdx / static_cast<size_t>(srcRb));
      const int sb = static_cast<int>(outIdx % static_cast<size_t>(srcRb));
      const int dy = sy + offY;
      if (dy >= 0 && dy < dst.height()) {
        const int baseX = sb * 8;
        for (int bit = 0; bit < 8; ++bit) {
          const int sx = baseX + bit;
          if (sx >= srcW) break;
          if ((byte & static_cast<uint8_t>(0x80u >> bit)) == 0) {
            dst.setPixel(sx + offX, dy, true);
          }
        }
      }
    }
    ++outIdx;
  };

  while (pos < rleSize && outIdx < expected) {
    const uint8_t code = rle[pos++];
    if (code < 128) {
      const size_t count = static_cast<size_t>(code) + 1;
      if (pos + count > rleSize) return false;
      for (size_t i = 0; i < count; ++i) emitByte(rle[pos++]);
    } else if (code > 128) {
      if (pos >= rleSize) return false;
      const size_t count = static_cast<size_t>(257 - code);
      const uint8_t val = rle[pos++];
      for (size_t i = 0; i < count; ++i) emitByte(val);
    }
  }
  return outIdx == expected;
}

// ---- Sketch filenames, IDs, and persisted config ----

// Parses "sketch-001.bmp" (case-insensitive) into its positive ID, or -1 if invalid.
inline int parseSketchId(const char* name) {
  if (!name) return -1;
  constexpr const char* kPrefix = "sketch-";
  for (int i = 0; i < 7; ++i) {
    if (std::tolower(static_cast<unsigned char>(name[i])) != kPrefix[i]) return -1;
  }
  const char* p = name + 7;
  if (!std::isdigit(static_cast<unsigned char>(*p))) return -1;
  int id = 0;
  int digits = 0;
  while (std::isdigit(static_cast<unsigned char>(*p))) {
    if (digits >= 4) return -1;
    id = id * 10 + (*p - '0');
    ++digits;
    ++p;
  }
  if (id <= 0 || id > 9999) return -1;
  constexpr const char* kExt = ".bmp";
  for (int i = 0; i < 4; ++i) {
    if (std::tolower(static_cast<unsigned char>(p[i])) != kExt[i]) return -1;
  }
  if (p[4] != '\0') return -1;
  return id;
}

// Formats "sketch-001.bmp". Buffer must hold at least 24 bytes for fmtwidth safety.
inline bool formatSketchFilename(const int id, char* out, const size_t outSize) {
  if (!out || outSize < 24 || id <= 0) return false;
  std::snprintf(out, outSize, "sketch-%03d.bmp", id);
  return true;
}

// Formats "SKETCH 1". Buffer must hold at least 20 bytes for fmtwidth safety.
inline bool formatSketchTitle(const int id, char* out, const size_t outSize) {
  if (!out || outSize < 20 || id <= 0) return false;
  std::snprintf(out, outSize, "SKETCH %d", id);
  return true;
}

inline int nextAvailableId(const int* ids, const int count) {
  int maxId = 0;
  for (int i = 0; i < count; ++i) {
    if (ids[i] > maxId) maxId = ids[i];
  }
  return maxId + 1;
}

struct Config {
  int activeId = 1;
  Tool tool = Tool::Pen;
  BrushSize size = BrushSize::Medium;
};

// Plain key=value config so it can be inspected on the SD card.
inline size_t encodeConfig(const Config& cfg, char* out, const size_t outSize) {
  if (!out || outSize < 64) return 0;
  const int n = std::snprintf(out, outSize, "active=%d\ntool=%d\nsize=%d\n", cfg.activeId, static_cast<int>(cfg.tool),
                              static_cast<int>(cfg.size));
  if (n < 0 || static_cast<size_t>(n) >= outSize) return 0;
  return static_cast<size_t>(n);
}

inline bool decodeConfig(const char* data, const size_t len, Config& out) {
  if (!data || len == 0) return false;
  Config parsed{};
  bool sawAny = false;
  size_t pos = 0;
  while (pos < len) {
    size_t end = pos;
    while (end < len && data[end] != '\n' && data[end] != '\r') ++end;
    const size_t lineLen = end - pos;
    if (lineLen > 0) {
      const char* line = data + pos;
      auto parseIntAfter = [&](const char* key, int& valOut) -> bool {
        const size_t klen = std::strlen(key);
        if (lineLen <= klen || std::memcmp(line, key, klen) != 0) return false;
        int v = 0;
        bool hasDigit = false;
        for (size_t i = klen; i < lineLen; ++i) {
          const unsigned char ch = static_cast<unsigned char>(line[i]);
          if (ch == ' ' || ch == '\t') continue;
          if (!std::isdigit(ch)) return false;
          if (v > 100000) return false;
          v = v * 10 + (ch - '0');
          hasDigit = true;
        }
        if (!hasDigit) return false;
        valOut = v;
        return true;
      };

      int v = 0;
      if (parseIntAfter("active=", v) && v >= 1 && v <= 9999) {
        parsed.activeId = v;
        sawAny = true;
      } else if (parseIntAfter("tool=", v) && v >= 0 && v <= 1) {
        parsed.tool = static_cast<Tool>(v);
        sawAny = true;
      } else if (parseIntAfter("size=", v) && v >= 0 && v <= 2) {
        parsed.size = static_cast<BrushSize>(v);
        sawAny = true;
      }
    }
    pos = end + 1;
  }
  if (!sawAny) return false;
  out = parsed;
  return true;
}

}  // namespace sketch
