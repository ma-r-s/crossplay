#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "../../src/apps_local/sketch/SketchCore.h"
#include "../../src/apps_local/sketch/SketchExample.h"

namespace {

int checks = 0;
int failed = 0;

void expect(const bool cond, const char* msg) {
  ++checks;
  if (!cond) {
    ++failed;
    std::printf("FAIL sketch  %s\n", msg);
  }
}

void testCanvasBasicsAndSpans() {
  sketch::Canvas c;
  expect(c.init(37, 25), "canvas init with non-byte-aligned width");
  expect(c.isBlank(), "fresh canvas is blank");
  expect(!c.getPixel(0, 0), "fresh pixel is white");
  expect(!c.getPixel(-1, 0) && !c.getPixel(37, 0), "out-of-bounds reads white");

  c.setPixel(0, 0, true);
  c.setPixel(36, 24, true);
  c.setPixel(-5, 10, true);   // clipped safely
  c.setPixel(100, 10, true);  // clipped safely
  expect(!c.isBlank(), "canvas with ink is not blank");
  expect(c.getPixel(0, 0) && c.getPixel(36, 24), "setPixel writes corner pixels");

  c.setPixel(0, 0, false);
  c.setPixel(36, 24, false);
  expect(c.isBlank(), "clearing ink restores blank");

  // Single-byte and multi-byte horizontal spans.
  c.fillSpan(5, 2, 5, true);
  for (int x = 0; x < 37; ++x) {
    expect(c.getPixel(x, 5) == (x >= 2 && x <= 5), "single-byte fillSpan");
  }
  c.fillSpan(6, 3, 33, true);
  for (int x = 0; x < 37; ++x) {
    expect(c.getPixel(x, 6) == (x >= 3 && x <= 33), "multi-byte fillSpan");
  }
  c.fillSpan(6, 10, 20, false);
  expect(c.getPixel(9, 6) && !c.getPixel(10, 6) && !c.getPixel(20, 6) && c.getPixel(21, 6), "erase span");
}

void testDiscAndSegment() {
  sketch::Canvas c;
  expect(c.init(64, 64), "canvas init 64x64");
  c.drawSegment(8, 8, 56, 40, sketch::brushRadius(sketch::Tool::Pen, sketch::BrushSize::Medium), true);
  expect(c.getPixel(8, 8), "segment start inked");
  expect(c.getPixel(56, 40), "segment end inked");
  expect(c.getPixel(32, 24), "segment midpoint inked");
  expect(!c.getPixel(0, 63), "far corner untouched");

  // Large eraser removes the midpoint cleanly.
  c.drawSegment(20, 24, 44, 24, sketch::brushRadius(sketch::Tool::Eraser, sketch::BrushSize::Medium), false);
  expect(!c.getPixel(32, 24), "eraser clears midpoint");
  expect(c.getPixel(8, 8), "start outside eraser remains inked");
}

void testHistoryUndoRedoAndEviction() {
  sketch::Canvas c;
  expect(c.init(32, 16), "history canvas init");
  sketch::History h;
  h.configure(c.sizeBytes());
  expect(!h.canUndo() && !h.canRedo(), "fresh history empty");

  // Push more than kMaxUndo states.
  for (int i = 0; i < sketch::kMaxUndo + 4; ++i) {
    expect(h.pushUndo(c), "pushUndo succeeds");
    c.setPixel(i % 32, i / 32, true);
  }
  expect(h.undoDepth() == sketch::kMaxUndo, "undo depth capped at kMaxUndo");
  expect(!h.canRedo(), "redo empty after pushes");

  expect(h.undo(c), "first undo succeeds");
  expect(h.canRedo() && h.redoDepth() == 1, "redo populated after undo");
  expect(!c.getPixel((sketch::kMaxUndo + 3) % 32, (sketch::kMaxUndo + 3) / 32), "last pixel undone");

  expect(h.redo(c), "redo restores pixel");
  expect(c.getPixel((sketch::kMaxUndo + 3) % 32, (sketch::kMaxUndo + 3) / 32), "pixel restored by redo");

  // New push after undo drops redo branch.
  expect(h.undo(c), "undo before branch");
  expect(h.pushUndo(c), "push clears redo branch");
  expect(!h.canRedo(), "redo cleared on new edit");
}

void testBmpCodecAndThumbnail() {
  sketch::Canvas src;
  // Width 45 is not a multiple of 32, exercising 4-byte BMP row padding.
  expect(src.init(45, 30), "src canvas init 45x30");
  src.drawSegment(2, 2, 42, 27, 1, true);
  src.setPixel(44, 0, true);
  src.setPixel(0, 29, true);

  const size_t need = sketch::bmpFileSize(src.width(), src.height());
  expect(need > sketch::kBmpHeaderSize, "bmpFileSize positive");
  std::vector<uint8_t> buf(need);
  expect(sketch::encodeBmp1Bit(src, buf.data(), buf.size() - 1) == 0, "short buffer rejected");
  const size_t written = sketch::encodeBmp1Bit(src, buf.data(), buf.size());
  expect(written == need, "encodeBmp1Bit writes exact size");
  expect(buf[0] == 'B' && buf[1] == 'M', "BMP magic");

  sketch::Canvas dst;
  expect(dst.init(45, 30), "dst canvas init");
  expect(sketch::decodeBmp1Bit(buf.data(), buf.size(), dst), "decodeBmp1Bit round-trip");
  bool exact = true;
  for (int y = 0; y < 30 && exact; ++y) {
    for (int x = 0; x < 45; ++x) {
      if (src.getPixel(x, y) != dst.getPixel(x, y)) {
        exact = false;
        break;
      }
    }
  }
  expect(exact, "BMP round-trip matches every pixel");

  // Decoding onto a larger canvas centers cleanly.
  sketch::Canvas bigger;
  expect(bigger.init(64, 48), "bigger canvas init");
  expect(sketch::decodeBmp1Bit(buf.data(), buf.size(), bigger), "decode onto larger canvas");
  expect(!bigger.isBlank(), "centered decode preserves ink");

  // Inverted palette (index 0 = white, index 1 = black) still decodes ink accurately.
  std::vector<uint8_t> inv = buf;
  inv[54] = inv[55] = inv[56] = 0xFF;
  inv[58] = inv[59] = inv[60] = 0x00;
  for (size_t i = sketch::kBmpHeaderSize; i < inv.size(); ++i) inv[i] = static_cast<uint8_t>(~inv[i]);
  sketch::Canvas dstInv;
  expect(dstInv.init(45, 30), "inverted palette dst init");
  expect(sketch::decodeBmp1Bit(inv.data(), inv.size(), dstInv), "decode inverted palette");
  expect(dstInv.getPixel(44, 0) && dstInv.getPixel(0, 29), "inverted palette preserves pixels");

  // Truncated buffer rejected.
  expect(!sketch::decodeBmp1Bit(buf.data(), 40, dst), "truncated header rejected");
  expect(!sketch::decodeBmp1Bit(buf.data(), buf.size() - 4, dst), "truncated pixel data rejected");

  // Ink-preserving thumbnail downsampling keeps thin diagonal visible.
  sketch::Canvas thumb;
  expect(thumb.init(16, 12), "thumb canvas init");
  expect(sketch::downsampleBmpToCanvas(buf.data(), buf.size(), thumb), "downsample succeeds");
  expect(!thumb.isBlank(), "thumbnail preserves thin pen ink");
  expect(thumb.getPixel(15, 0) && thumb.getPixel(0, 11), "thumbnail preserves corners");
}

void testNamesAndConfig() {
  expect(sketch::parseSketchId("sketch-001.bmp") == 1, "parse sketch-001.bmp");
  expect(sketch::parseSketchId("SKETCH-042.BMP") == 42, "parse uppercase SKETCH-042.BMP");
  expect(sketch::parseSketchId("sketch-000.bmp") == -1, "reject id 0");
  expect(sketch::parseSketchId("notes.bmp") == -1, "reject unrelated filename");
  expect(sketch::parseSketchId("sketch-1.png") == -1, "reject non-bmp");

  char name[32];
  expect(sketch::formatSketchFilename(7, name, sizeof(name)), "format filename");
  expect(std::strcmp(name, "sketch-007.bmp") == 0, "filename zero-padded");

  char title[32];
  expect(sketch::formatSketchTitle(7, title, sizeof(title)), "format title");
  expect(std::strcmp(title, "SKETCH 7") == 0, "title formatted");

  const int ids[] = {1, 3, 9, 4};
  expect(sketch::nextAvailableId(ids, 4) == 10, "nextAvailableId picks max + 1");
  expect(sketch::nextAvailableId(nullptr, 0) == 1, "nextAvailableId starts at 1");

  sketch::Config cfg{};
  cfg.activeId = 12;
  cfg.tool = sketch::Tool::Eraser;
  cfg.size = sketch::BrushSize::Large;
  char raw[96];
  const size_t n = sketch::encodeConfig(cfg, raw, sizeof(raw));
  expect(n > 0, "encodeConfig succeeds");

  sketch::Config parsed{};
  expect(sketch::decodeConfig(raw, n, parsed), "decodeConfig succeeds");
  expect(parsed.activeId == 12 && parsed.tool == sketch::Tool::Eraser && parsed.size == sketch::BrushSize::Large,
         "config round-trip");

  sketch::Config bogus{};
  expect(!sketch::decodeConfig("garbage=foo\n", 12, bogus), "decodeConfig rejects junk");
}

void testLayoutsOnAllPanels() {
  const int panels[][2] = {{480, 800}, {552, 768}};
  constexpr int kChromeHeight = 83;
  for (const auto& p : panels) {
    const int sw = p[0];
    const int sh = p[1];
    const sketch::CanvasLayout cl = sketch::computeCanvasLayout(sw, sh, kChromeHeight);
    expect(cl.canvas.w % 8 == 0 && cl.canvas.w >= 400, "canvas width byte-aligned and wide");
    expect(cl.canvas.y > cl.toolbar[0].y + cl.toolbar[0].h, "canvas clears toolbar");
    expect(cl.toolbar[0].y > kChromeHeight, "toolbar clears header chrome");
    expect(cl.canvasFrame.y + cl.canvasFrame.h <= sh, "canvas fits screen height");
    for (int i = 0; i < sketch::kToolCount; ++i) {
      expect(cl.toolbar[i].w >= 55 && cl.toolbar[i].h >= 44, "toolbar buttons thumb-sized");
      if (i > 0) {
        expect(cl.toolbar[i].x > cl.toolbar[i - 1].x + cl.toolbar[i - 1].w, "toolbar buttons non-overlapping");
      }
    }

    const sketch::PagesLayout pl = sketch::computePagesLayout(sw, sh, kChromeHeight);
    expect(pl.cards[0].card.y > kChromeHeight, "gallery cards clear header chrome");
    expect(pl.cards[3].card.y + pl.cards[3].card.h < pl.pagerBand.y, "gallery cards clear pager band");
    expect(pl.pagerBand.y + pl.pagerBand.h <= sh, "pager fits screen height");
  }
}

void testExampleSketchRle() {
  const int panels[][2] = {{480, 800}, {552, 768}};
  for (const auto& p : panels) {
    const sketch::CanvasLayout cl = sketch::computeCanvasLayout(p[0], p[1], 83);
    sketch::Canvas c;
    expect(c.init(cl.canvas.w, cl.canvas.h), "example canvas init");
    expect(sketch::decodePackBitsIntoCanvas(sketch::kExampleSketchRle, sketch::kExampleSketchRleSize,
                                            sketch::kExampleWidth, sketch::kExampleHeight, c),
           "decode built-in example sketch");
    expect(!c.isBlank(), "example sketch has ink");
    // Corners remain clean white margin.
    expect(!c.getPixel(0, 0) && !c.getPixel(c.width() - 1, c.height() - 1), "example sketch leaves clean margins");
  }

  // Truncated RLE stream fails cleanly.
  sketch::Canvas tiny;
  expect(tiny.init(64, 64), "tiny canvas init");
  const uint8_t badRle[] = {0x05, 0x00, 0x00};  // claims 6 literal bytes, only 2 present
  expect(!sketch::decodePackBitsIntoCanvas(badRle, sizeof(badRle), 16, 16, tiny), "truncated RLE rejected");
}

}  // namespace

int main() {
  testCanvasBasicsAndSpans();
  testDiscAndSegment();
  testHistoryUndoRedoAndEviction();
  testBmpCodecAndThumbnail();
  testNamesAndConfig();
  testLayoutsOnAllPanels();
  testExampleSketchRle();
  std::printf("%d checks, %d failed\n", checks, failed);
  return failed ? 1 : 0;
}
