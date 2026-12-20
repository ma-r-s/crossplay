#include "SketchActivity.h"

#include <Arduino.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#if defined(BOARD_HAS_PSRAM) && defined(ESP_PLATFORM)
#include <esp_heap_caps.h>
#endif

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "../Shelf.h"
#include "../ui/Toybox.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxMetrics.h"
#include "../ui/ToyboxTheme.h"
#include "SketchExample.h"

namespace fui = freeink::ui;

namespace {

constexpr char kSketchDir[] = "/sketches";
constexpr char kConfigPath[] = "/.crosspoint/sketch.cfg";
constexpr fui::ActionId kActionHeaderBtn = 1;
constexpr int kBtnStroke = 2;
constexpr int kPagerBoxW = 36;
constexpr int kPagerBoxH = 36;
constexpr int kPagerGap = 8;
constexpr size_t kMaxBmpBytes = 256 * 1024;

uint8_t* allocCanvasBuffer(const size_t bytes) {
#if defined(BOARD_HAS_PSRAM) && defined(ESP_PLATFORM)
  void* ptr = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (ptr) return static_cast<uint8_t*>(ptr);
#endif
  return static_cast<uint8_t*>(std::malloc(bytes));
}

void freeCanvasBuffer(uint8_t* ptr) {
  if (!ptr) return;
#if defined(BOARD_HAS_PSRAM) && defined(ESP_PLATFORM)
  heap_caps_free(ptr);
#else
  std::free(ptr);
#endif
}

std::string sketchPathFor(const int id) {
  char name[32];
  if (!sketch::formatSketchFilename(id, name, sizeof(name))) return {};
  return std::string(kSketchDir) + "/" + name;
}

void drawFilledDisc(const GfxRenderer& renderer, const int cx, const int cy, const int radius, const bool black) {
  if (radius <= 0) {
    renderer.drawPixel(cx, cy, black);
    return;
  }
  const int r2 = radius * radius + radius / 2;
  for (int dy = -radius; dy <= radius; ++dy) {
    int dx = radius;
    while (dx > 0 && dx * dx + dy * dy > r2) --dx;
    renderer.fillRect(cx - dx, cy + dy, 2 * dx + 1, 1, black);
  }
}

}  // namespace

std::unique_ptr<Activity> SketchActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<SketchActivity>(renderer, mappedInput);
}

void SketchActivity::onEnter() {
  Activity::onEnter();
  RenderLock lock;
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  toybox::ensureFonts(renderer);

  const int sw = renderer.getScreenWidth();
  const int sh = renderer.getScreenHeight();
  canvasLayout_ = sketch::computeCanvasLayout(sw, sh, toybox::kChromeHeight);
  pagesLayout_ = sketch::computePagesLayout(sw, sh, toybox::kChromeHeight);

  if (!canvas_.init(canvasLayout_.canvas.w, canvasLayout_.canvas.h, allocCanvasBuffer, freeCanvasBuffer)) {
    LOG_ERR("SKETCH", "OOM: canvas %dx%d", canvasLayout_.canvas.w, canvasLayout_.canvas.h);
  } else {
    history_.configure(canvas_.sizeBytes(), allocCanvasBuffer, freeCanvasBuffer);
  }

  const bool hadConfig = loadConfig();
  mirroredTool_.store(static_cast<uint8_t>(config_.tool), std::memory_order_release);
  mirroredSize_.store(static_cast<uint8_t>(config_.size), std::memory_order_release);

  scanSketches();
  if (sketchCount_ > 0) {
    bool found = false;
    for (int i = 0; i < sketchCount_; ++i) {
      if (sketchIds_[i] == config_.activeId) {
        found = true;
        break;
      }
    }
    if (!found) config_.activeId = sketchIds_[sketchCount_ - 1];
    loadSketch(config_.activeId);
  } else if (!hadConfig && sketch::decodePackBitsIntoCanvas(sketch::kExampleSketchRle, sketch::kExampleSketchRleSize,
                                                            sketch::kExampleWidth, sketch::kExampleHeight, canvas_)) {
    // Seed the built-in example once on first launch; saving sketch.cfg ensures
    // deleting the example later leaves an empty canvas instead of re-seeding it.
    config_.activeId = 1;
    saveCurrentSketch();
  } else {
    config_.activeId = 1;
    canvas_.clear();
  }

  dirty_ = false;
  strokeActive_ = false;
  strokeInProgress_ = false;
  pendingCount_ = 0;
  strokesSinceClean_ = 0;
  confirmDeleteId_ = -1;
  view_ = View::Canvas;
  nextRefresh_ = HalDisplay::HALF_REFRESH;
  viewGate_.arm();
  viewGate_.markBuilt();
  ready_.store(true, std::memory_order_release);
  requestUpdate();
}

void SketchActivity::onExit() {
  ready_.store(false, std::memory_order_release);
  // ActivityManager::exitActivity() already holds RenderLock here; never re-acquire it
  // or leaving Sketchpad (Back, Home, or auto-sleep) self-deadlocks Core 0.
  drainStrokeOps();
  saveCurrentIfDirty();
  saveConfig();
  for (int i = 0; i < sketch::kCardsPerPage; ++i) {
    thumbs_[i].release();
    thumbValid_[i] = false;
  }
  history_.release();
  canvas_.release();
  Activity::onExit();
}

void SketchActivity::queueStrokeOp(const StrokeOp& op) {
  std::lock_guard<std::mutex> guard(strokeMutex_);
  if (pendingCount_ < kPendingCap) {
    pendingOps_[pendingCount_++] = op;
    return;
  }
  // If the queue is full during a very long fast drag, coalesce consecutive Moves
  // so Begin/End transitions are never dropped.
  if (op.kind == StrokeOp::Kind::Move && pendingOps_[pendingCount_ - 1].kind == StrokeOp::Kind::Move) {
    pendingOps_[pendingCount_ - 1] = op;
  } else if (op.kind == StrokeOp::Kind::End) {
    pendingOps_[pendingCount_ - 1] = op;
  }
}

bool SketchActivity::drainStrokeOps() {
  StrokeOp local[kPendingCap];
  int count = 0;
  {
    std::lock_guard<std::mutex> guard(strokeMutex_);
    count = pendingCount_;
    if (count > 0) {
      std::memcpy(local, pendingOps_, static_cast<size_t>(count) * sizeof(StrokeOp));
      pendingCount_ = 0;
    }
  }
  if (count == 0 || !canvas_.valid()) return false;

  bool changed = false;
  for (int i = 0; i < count; ++i) {
    const StrokeOp& op = local[i];
    const int radius = sketch::brushRadius(op.tool, op.size);
    const bool ink = op.tool == sketch::Tool::Pen;
    switch (op.kind) {
      case StrokeOp::Kind::Begin:
        history_.pushUndo(canvas_);
        canvas_.stampDisc(op.x, op.y, radius, ink);
        strokeInProgress_ = true;
        strokeLastX_ = op.x;
        strokeLastY_ = op.y;
        dirty_ = true;
        changed = true;
        break;
      case StrokeOp::Kind::Move:
        if (strokeInProgress_) {
          canvas_.drawSegment(strokeLastX_, strokeLastY_, op.x, op.y, radius, ink);
        } else {
          canvas_.stampDisc(op.x, op.y, radius, ink);
          strokeInProgress_ = true;
        }
        strokeLastX_ = op.x;
        strokeLastY_ = op.y;
        dirty_ = true;
        changed = true;
        break;
      case StrokeOp::Kind::End:
        if (strokeInProgress_) {
          strokeInProgress_ = false;
          ++strokesSinceClean_;
          if (strokesSinceClean_ >= kDeghostEveryStrokes) {
            strokesSinceClean_ = 0;
            nextRefresh_ = HalDisplay::HALF_REFRESH;
          }
          changed = true;
        }
        break;
    }
  }
  return changed;
}

bool SketchActivity::loadConfig() {
  std::string data;
  if (Storage.readFileToString("SKETCH", kConfigPath, 256, data)) {
    sketch::decodeConfig(data.data(), data.size(), config_);
    return true;
  }
  return false;
}

void SketchActivity::saveConfig() const {
  char buf[96];
  const size_t n = sketch::encodeConfig(config_, buf, sizeof(buf));
  if (n == 0) return;
  Storage.ensureDirectoryExists("/.crosspoint");
  if (!Storage.writeFile(kConfigPath, String(buf))) {
    LOG_ERR("SKETCH", "Could not write %s", kConfigPath);
  }
}

void SketchActivity::scanSketches() {
  sketchCount_ = 0;
  auto dir = Storage.open(kSketchDir);
  if (!dir || !dir.isDirectory()) return;

  char name[64];
  for (auto entry = dir.openNextFile(); entry; entry = dir.openNextFile()) {
    if (entry.isDirectory()) continue;
    entry.getName(name, sizeof(name));
    const int id = sketch::parseSketchId(name);
    if (id <= 0) continue;
    if (sketchCount_ < sketch::kMaxSketches) {
      sketchIds_[sketchCount_++] = id;
    }
  }
  std::sort(sketchIds_, sketchIds_ + sketchCount_);
}

void SketchActivity::ensureActiveIdInList() {
  for (int i = 0; i < sketchCount_; ++i) {
    if (sketchIds_[i] == config_.activeId) return;
  }
  if (sketchCount_ < sketch::kMaxSketches) {
    sketchIds_[sketchCount_++] = config_.activeId;
    std::sort(sketchIds_, sketchIds_ + sketchCount_);
  }
}

bool SketchActivity::loadSketch(const int id) {
  if (!canvas_.valid()) return false;
  const std::string path = sketchPathFor(id);
  if (path.empty()) return false;

  HalFile file;
  if (!Storage.openFileForRead("SKETCH", path, file)) {
    canvas_.clear();
    history_.clear();
    return false;
  }
  const size_t size = static_cast<size_t>(file.size());
  if (size < sketch::kBmpHeaderSize || size > kMaxBmpBytes) {
    canvas_.clear();
    history_.clear();
    return false;
  }

  uint8_t* raw = allocCanvasBuffer(size);
  if (!raw) {
    LOG_ERR("SKETCH", "OOM reading %s (%u B)", path.c_str(), static_cast<unsigned>(size));
    return false;
  }
  const int got = file.read(raw, size);
  const bool ok = got == static_cast<int>(size) && sketch::decodeBmp1Bit(raw, size, canvas_);
  freeCanvasBuffer(raw);

  if (!ok) {
    canvas_.clear();
  }
  history_.clear();
  dirty_ = false;
  return ok;
}

bool SketchActivity::saveCurrentSketch() {
  if (!canvas_.valid()) return false;
  if (!Storage.ensureDirectoryExists(kSketchDir)) {
    LOG_ERR("SKETCH", "Could not create %s", kSketchDir);
    return false;
  }

  const std::string path = sketchPathFor(config_.activeId);
  if (path.empty()) return false;

  HalFile file;
  if (!Storage.openFileForWrite("SKETCH", path, file)) {
    LOG_ERR("SKETCH", "Could not open %s for write", path.c_str());
    return false;
  }

  uint8_t header[sketch::kBmpHeaderSize];
  sketch::buildBmpHeader(canvas_.width(), canvas_.height(), header);
  if (file.write(header, sizeof(header)) != sizeof(header)) {
    LOG_ERR("SKETCH", "Short BMP header write");
    return false;
  }

  const size_t bmpStride = sketch::bmpRowStride(canvas_.width());
  const size_t srcStride = static_cast<size_t>(canvas_.rowBytes());
  uint8_t rowBuf[128];
  if (bmpStride > sizeof(rowBuf)) {
    LOG_ERR("SKETCH", "Canvas row stride %u exceeds buffer", static_cast<unsigned>(bmpStride));
    return false;
  }
  for (int row = 0; row < canvas_.height(); ++row) {
    const int srcY = canvas_.height() - 1 - row;
    const uint8_t* srcRow = canvas_.data() + static_cast<size_t>(srcY) * srcStride;
    std::memcpy(rowBuf, srcRow, srcStride);
    if (bmpStride > srcStride) {
      std::memset(rowBuf + srcStride, 0xFF, bmpStride - srcStride);
    }
    if (file.write(rowBuf, bmpStride) != bmpStride) {
      LOG_ERR("SKETCH", "Short BMP row write at %d", row);
      return false;
    }
  }

  dirty_ = false;
  ensureActiveIdInList();
  saveConfig();
  return true;
}

void SketchActivity::saveCurrentIfDirty() {
  if (!dirty_) return;
  // Do not create an empty file for a never-drawn blank canvas unless it already exists on card.
  if (canvas_.isBlank()) {
    bool exists = false;
    for (int i = 0; i < sketchCount_; ++i) {
      if (sketchIds_[i] == config_.activeId) {
        exists = true;
        break;
      }
    }
    if (!exists) {
      dirty_ = false;
      return;
    }
  }
  saveCurrentSketch();
}

void SketchActivity::openNewSketch() {
  saveCurrentIfDirty();
  scanSketches();
  config_.activeId = sketch::nextAvailableId(sketchIds_, sketchCount_);
  canvas_.clear();
  history_.clear();
  dirty_ = false;
  strokesSinceClean_ = 0;
  confirmDeleteId_ = -1;
  view_ = View::Canvas;
  nextRefresh_ = HalDisplay::HALF_REFRESH;
  saveConfig();
  viewGate_.arm();
  viewGate_.markBuilt();
  requestUpdate();
}

void SketchActivity::deleteSketch(const int id) {
  const std::string path = sketchPathFor(id);
  if (!path.empty()) Storage.remove(path.c_str());
  confirmDeleteId_ = -1;
  scanSketches();

  if (config_.activeId == id) {
    if (sketchCount_ > 0) {
      config_.activeId = sketchIds_[sketchCount_ - 1];
      loadSketch(config_.activeId);
    } else {
      config_.activeId = 1;
      canvas_.clear();
      history_.clear();
      dirty_ = false;
    }
    saveConfig();
  }

  const int pages = pageCount();
  if (currentPage_ >= pages) currentPage_ = std::max(0, pages - 1);
  loadPageThumbnails();
  nextRefresh_ = HalDisplay::HALF_REFRESH;
  requestUpdate();
}

void SketchActivity::loadPageThumbnails() {
  for (int slot = 0; slot < sketch::kCardsPerPage; ++slot) {
    thumbValid_[slot] = false;
    const int idx = currentPage_ * sketch::kCardsPerPage + slot;
    if (idx >= sketchCount_) continue;

    const sketch::Rect& tr = pagesLayout_.cards[slot].thumb;
    if (!thumbs_[slot].valid() || thumbs_[slot].width() != tr.w || thumbs_[slot].height() != tr.h) {
      if (!thumbs_[slot].init(tr.w, tr.h, allocCanvasBuffer, freeCanvasBuffer)) continue;
    }

    const int id = sketchIds_[idx];
    const std::string path = sketchPathFor(id);
    HalFile file;
    if (!Storage.openFileForRead("SKETCH", path, file)) continue;
    const size_t size = static_cast<size_t>(file.size());
    if (size < sketch::kBmpHeaderSize || size > kMaxBmpBytes) continue;

    uint8_t* raw = allocCanvasBuffer(size);
    if (!raw) continue;
    const int got = file.read(raw, size);
    if (got == static_cast<int>(size) && sketch::downsampleBmpToCanvas(raw, size, thumbs_[slot])) {
      thumbValid_[slot] = true;
    }
    freeCanvasBuffer(raw);
  }
}

int SketchActivity::pageCount() const {
  if (sketchCount_ <= 0) return 1;
  return (sketchCount_ + sketch::kCardsPerPage - 1) / sketch::kCardsPerPage;
}

int SketchActivity::pagerMarkAt(const int x, const int y) const {
  const int pages = pageCount();
  if (pages <= 1) return -1;
  const sketch::Rect& band = pagesLayout_.pagerBand;
  if (y < band.y || y >= band.y + band.h) return -1;

  const int visible = std::min(pages, 9);
  const int totalW = visible * kPagerBoxW + (visible - 1) * kPagerGap;
  const int startX = band.x + (band.w - totalW) / 2;
  for (int i = 0; i < visible; ++i) {
    const int bx = startX + i * (kPagerBoxW + kPagerGap);
    if (x >= bx && x < bx + kPagerBoxW) return i;
  }
  return -1;
}

void SketchActivity::applyToolbarButton(const sketch::ToolbarButton btn) {
  drainStrokeOps();
  switch (btn) {
    case sketch::ToolbarButton::Pen:
      if (config_.tool == sketch::Tool::Pen) return;
      config_.tool = sketch::Tool::Pen;
      mirroredTool_.store(static_cast<uint8_t>(config_.tool), std::memory_order_release);
      saveConfig();
      requestUpdate();
      break;
    case sketch::ToolbarButton::Eraser:
      if (config_.tool == sketch::Tool::Eraser) return;
      config_.tool = sketch::Tool::Eraser;
      mirroredTool_.store(static_cast<uint8_t>(config_.tool), std::memory_order_release);
      saveConfig();
      requestUpdate();
      break;
    case sketch::ToolbarButton::Size:
      config_.size = sketch::nextBrushSize(config_.size);
      mirroredSize_.store(static_cast<uint8_t>(config_.size), std::memory_order_release);
      saveConfig();
      requestUpdate();
      break;
    case sketch::ToolbarButton::Undo:
      if (history_.undo(canvas_)) {
        dirty_ = true;
        lastStrokeEndMs_ = millis();
        strokesSinceClean_ = 0;
        nextRefresh_ = HalDisplay::HALF_REFRESH;
        requestUpdate();
      }
      break;
    case sketch::ToolbarButton::Redo:
      if (history_.redo(canvas_)) {
        dirty_ = true;
        lastStrokeEndMs_ = millis();
        strokesSinceClean_ = 0;
        nextRefresh_ = HalDisplay::HALF_REFRESH;
        requestUpdate();
      }
      break;
    case sketch::ToolbarButton::Clear:
      if (!canvas_.isBlank()) {
        history_.pushUndo(canvas_);
        canvas_.clear();
        dirty_ = true;
        lastStrokeEndMs_ = millis();
        strokesSinceClean_ = 0;
        nextRefresh_ = HalDisplay::HALF_REFRESH;
        requestUpdate();
      } else {
        // Already blank: run a clean refresh to clear any residual ghosting.
        strokesSinceClean_ = 0;
        nextRefresh_ = HalDisplay::HALF_REFRESH;
        requestUpdate();
      }
      break;
  }
}

void SketchActivity::loop() {
  // Always read Back on the per-frame path above any tap gate (host-tests/backgesture).
  const bool back = mappedInput.wasReleased(MappedInputManager::Button::Back);

  if (!ready_.load(std::memory_order_acquire)) return;

  // Live freehand touch sampling runs without RenderLock so fast drags keep
  // collecting smooth points while displayBuffer() runs on the render task.
  if (view_ == View::Canvas && viewGate_.revealed()) {
    int tx = 0;
    int ty = 0;
    if (!strokeActive_) {
      if (mappedInput.wasScreenTouchPressed(tx, ty) && canvasLayout_.canvas.contains(tx, ty)) {
        const auto tool = static_cast<sketch::Tool>(mirroredTool_.load(std::memory_order_acquire));
        const auto size = static_cast<sketch::BrushSize>(mirroredSize_.load(std::memory_order_acquire));
        queueStrokeOp(StrokeOp{StrokeOp::Kind::Begin, static_cast<int16_t>(tx - canvasLayout_.canvas.x),
                               static_cast<int16_t>(ty - canvasLayout_.canvas.y), tool, size});
        strokeActive_ = true;
        lastTouchX_ = tx;
        lastTouchY_ = ty;
        requestUpdate();
        return;
      }
    } else {
      int hx = 0;
      int hy = 0;
      if (mappedInput.isScreenTouchHeld(hx, hy)) {
        const int cx = std::clamp(hx, canvasLayout_.canvas.x, canvasLayout_.canvas.x + canvasLayout_.canvas.w - 1);
        const int cy = std::clamp(hy, canvasLayout_.canvas.y, canvasLayout_.canvas.y + canvasLayout_.canvas.h - 1);
        if (std::abs(cx - lastTouchX_) >= 2 || std::abs(cy - lastTouchY_) >= 2) {
          const auto tool = static_cast<sketch::Tool>(mirroredTool_.load(std::memory_order_acquire));
          const auto size = static_cast<sketch::BrushSize>(mirroredSize_.load(std::memory_order_acquire));
          queueStrokeOp(StrokeOp{StrokeOp::Kind::Move, static_cast<int16_t>(cx - canvasLayout_.canvas.x),
                                 static_cast<int16_t>(cy - canvasLayout_.canvas.y), tool, size});
          lastTouchX_ = cx;
          lastTouchY_ = cy;
          requestUpdate();
        }
        return;
      }
      // Finger lifted: finish the stroke and suppress any left-edge Back swipe
      // synthesized from a horizontal line drawn across the canvas.
      queueStrokeOp(StrokeOp{StrokeOp::Kind::End, 0, 0, sketch::Tool::Pen, sketch::BrushSize::Medium});
      strokeActive_ = false;
      lastStrokeEndMs_ = millis();
      requestUpdate();
      return;
    }
  }

  // Exit to shelf when Back arrives outside an active canvas stroke.
  // ActivityManager invokes onExit() under its RenderLock to drain and save.
  if (back && view_ == View::Canvas) {
    shelf::leave(renderer, mappedInput);
    return;
  }

  RenderLock lock(back ? RenderLock::Mode::Blocking : RenderLock::Mode::Try);
  if (!lock.ownsLock()) return;

  if (back && view_ == View::Pages) {
    view_ = View::Canvas;
    confirmDeleteId_ = -1;
    nextRefresh_ = HalDisplay::HALF_REFRESH;
    viewGate_.arm();
    viewGate_.markBuilt();
    requestUpdate();
    return;
  }

  // Idle auto-save: persist to SD once the user pauses drawing, avoiding I/O during strokes.
  if (view_ == View::Canvas && dirty_ && !strokeActive_ && lastStrokeEndMs_ != 0 &&
      millis() - lastStrokeEndMs_ >= kAutoSaveIdleMs) {
    drainStrokeOps();
    saveCurrentIfDirty();
    lastStrokeEndMs_ = 0;
  }

  // Side keys: Up/Down act as Undo/Redo on Canvas and Prev/Next page on Pages.
  const bool upReleased = mappedInput.wasReleased(MappedInputManager::Button::Up);
  const bool downReleased = mappedInput.wasReleased(MappedInputManager::Button::Down);
  if (view_ == View::Canvas) {
    if (upReleased) {
      applyToolbarButton(sketch::ToolbarButton::Undo);
      return;
    }
    if (downReleased) {
      applyToolbarButton(sketch::ToolbarButton::Redo);
      return;
    }
  } else {
    const auto swipe = mappedInput.wasSwipe();
    const bool prevPage = upReleased || swipe == MappedInputManager::SwipeDir::Down;
    const bool nextPage = downReleased || swipe == MappedInputManager::SwipeDir::Up;
    if (prevPage && currentPage_ > 0) {
      --currentPage_;
      confirmDeleteId_ = -1;
      loadPageThumbnails();
      nextRefresh_ = HalDisplay::HALF_REFRESH;
      requestUpdate();
      return;
    }
    if (nextPage && currentPage_ + 1 < pageCount()) {
      ++currentPage_;
      confirmDeleteId_ = -1;
      loadPageThumbnails();
      nextRefresh_ = HalDisplay::HALF_REFRESH;
      requestUpdate();
      return;
    }
  }

  int tx = 0;
  int ty = 0;
  if (!mappedInput.wasScreenTapped(tx, ty)) return;
  if (!viewGate_.revealed()) return;

  // Header trailing chip (PAGES on Canvas, + NEW on Pages).
  fui::InputSnapshot input{};
  input.touchReleased = true;
  input.touchX = static_cast<int16_t>(tx);
  input.touchY = static_cast<int16_t>(ty);
  if (interactions_.route(input).action == kActionHeaderBtn) {
    if (view_ == View::Canvas) {
      drainStrokeOps();
      saveCurrentIfDirty();
      scanSketches();
      // Open the page that contains the active sketch.
      currentPage_ = 0;
      for (int i = 0; i < sketchCount_; ++i) {
        if (sketchIds_[i] == config_.activeId) {
          currentPage_ = i / sketch::kCardsPerPage;
          break;
        }
      }
      confirmDeleteId_ = -1;
      loadPageThumbnails();
      view_ = View::Pages;
      nextRefresh_ = HalDisplay::HALF_REFRESH;
      viewGate_.arm();
      viewGate_.markBuilt();
      requestUpdate();
    } else {
      openNewSketch();
    }
    return;
  }

  if (view_ == View::Canvas) {
    for (int i = 0; i < sketch::kToolCount; ++i) {
      if (canvasLayout_.toolbar[i].contains(tx, ty)) {
        applyToolbarButton(static_cast<sketch::ToolbarButton>(i));
        return;
      }
    }
    return;
  }

  // View::Pages hit tests: pager marks, card delete button, card open.
  const int targetPage = pagerMarkAt(tx, ty);
  if (targetPage >= 0 && targetPage != currentPage_) {
    currentPage_ = targetPage;
    confirmDeleteId_ = -1;
    loadPageThumbnails();
    nextRefresh_ = HalDisplay::HALF_REFRESH;
    requestUpdate();
    return;
  }

  for (int slot = 0; slot < sketch::kCardsPerPage; ++slot) {
    const int idx = currentPage_ * sketch::kCardsPerPage + slot;
    if (idx >= sketchCount_) break;
    const sketch::PageCardLayout& c = pagesLayout_.cards[slot];
    if (!c.card.contains(tx, ty)) continue;
    const int id = sketchIds_[idx];
    if (c.delBtn.contains(tx, ty)) {
      if (confirmDeleteId_ == id) {
        deleteSketch(id);
      } else {
        confirmDeleteId_ = id;
        requestUpdate();
      }
      return;
    }
    confirmDeleteId_ = -1;
    if (id != config_.activeId) {
      config_.activeId = id;
      loadSketch(id);
      saveConfig();
    }
    view_ = View::Canvas;
    nextRefresh_ = HalDisplay::HALF_REFRESH;
    viewGate_.arm();
    viewGate_.markBuilt();
    requestUpdate();
    return;
  }

  if (confirmDeleteId_ != -1) {
    confirmDeleteId_ = -1;
    requestUpdate();
  }
}

void SketchActivity::drawToolbar() const {
  static constexpr const char* kLabels[sketch::kToolCount] = {"PEN", "ERASE", "", "UNDO", "REDO", "CLEAR"};
  const int font = toybox::kTileFontId;

  for (int i = 0; i < sketch::kToolCount; ++i) {
    const sketch::Rect& r = canvasLayout_.toolbar[i];
    const auto btn = static_cast<sketch::ToolbarButton>(i);
    const bool active = (btn == sketch::ToolbarButton::Pen && config_.tool == sketch::Tool::Pen) ||
                        (btn == sketch::ToolbarButton::Eraser && config_.tool == sketch::Tool::Eraser);
    const bool disabled = (btn == sketch::ToolbarButton::Undo && !history_.canUndo()) ||
                          (btn == sketch::ToolbarButton::Redo && !history_.canRedo());

    if (active) {
      renderer.fillRect(r.x, r.y, r.w, r.h, true);
    } else if (disabled) {
      renderer.drawRect(r.x, r.y, r.w, r.h, 1, true);
    } else {
      renderer.drawRect(r.x, r.y, r.w, r.h, kBtnStroke, true);
    }

    if (btn == sketch::ToolbarButton::Size) {
      const int dotR = sketch::previewDotRadius(config_.size);
      drawFilledDisc(renderer, r.x + r.w / 2, r.y + r.h / 2, dotR, true);
    } else {
      const char* label = kLabels[i];
      const int tw = renderer.getTextWidth(font, label);
      toybox::drawCapsCentered(renderer, font, r.x + (r.w - tw) / 2, r.y, r.h, label, !active);
      if (disabled) {
        // Light dither overlay softens disabled buttons so Undo/Redo state reads at a glance.
        renderer.fillRectDither(r.x + 3, r.y + 3, r.w - 6, r.h - 6, Color::LightGray,
                                GfxRenderer::DitherMode::PreserveInk);
      }
    }
  }
}

void SketchActivity::drawCanvasPixels() const {
  const sketch::Rect& frame = canvasLayout_.canvasFrame;
  const sketch::Rect& inner = canvasLayout_.canvas;
  renderer.drawRect(frame.x, frame.y, frame.w, frame.h, kBtnStroke, true);
  renderer.fillRect(inner.x, inner.y, inner.w, inner.h, false);
  if (!canvas_.valid()) return;

  const int w = std::min(inner.w, canvas_.width());
  const int h = std::min(inner.h, canvas_.height());
  const int rb = canvas_.rowBytes();
  const uint8_t* data = canvas_.data();

  // Skip all-white bytes so typical sketches blit in under 1 ms.
  for (int y = 0; y < h; ++y) {
    const uint8_t* row = data + static_cast<size_t>(y) * static_cast<size_t>(rb);
    const int py = inner.y + y;
    for (int b = 0; b < rb; ++b) {
      const uint8_t byte = row[b];
      if (byte == 0xFF) continue;
      const int baseX = b * 8;
      for (int bit = 0; bit < 8; ++bit) {
        const int x = baseX + bit;
        if (x >= w) break;
        if ((byte & static_cast<uint8_t>(0x80u >> bit)) == 0) {
          renderer.drawPixel(inner.x + x, py, true);
        }
      }
    }
  }
}

void SketchActivity::drawCanvasView() {
  fui::GfxRendererTarget target = toybox::makeTarget(renderer);
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(target, target.deviceContext(), noInput, interactions_);
  toybox::Screen screen(frame);

  char titleBuf[32];
  if (sketchCount_ > 1 || config_.activeId > 1) {
    sketch::formatSketchTitle(config_.activeId, titleBuf, sizeof(titleBuf));
  } else {
    std::snprintf(titleBuf, sizeof(titleBuf), "SKETCHPAD");
  }

  fui::HeaderProps header;
  header.title = titleBuf;
  header.borderEdges = fui::EdgesNone;
  header.trailingLabel = "PAGES";
  header.trailingAction = kActionHeaderBtn;
  header.trailingText.font = toybox::kTileFont;
  header.trailingText.align = fui::TextAlign::Center;
  header.trailingText.color = fui::Color::White;
  header.trailingStyles = toybox::bandOutlineStyles();
  header.trailingRadius = toybox::kPillRadius / 2;
  toybox::headerBand(screen, header);
  toybox::reportOverflow(interactions_, "Sketchpad");

  drawToolbar();
  drawCanvasPixels();
  viewGate_.markBuilt();
}

void SketchActivity::drawThumbPixels(const sketch::Canvas& thumb, const sketch::Rect& dst) const {
  if (!thumb.valid()) return;
  const int w = std::min(dst.w, thumb.width());
  const int h = std::min(dst.h, thumb.height());
  const int rb = thumb.rowBytes();
  const uint8_t* data = thumb.data();
  for (int y = 0; y < h; ++y) {
    const uint8_t* row = data + static_cast<size_t>(y) * static_cast<size_t>(rb);
    const int py = dst.y + y;
    for (int b = 0; b < rb; ++b) {
      const uint8_t byte = row[b];
      if (byte == 0xFF) continue;
      const int baseX = b * 8;
      for (int bit = 0; bit < 8; ++bit) {
        const int x = baseX + bit;
        if (x >= w) break;
        if ((byte & static_cast<uint8_t>(0x80u >> bit)) == 0) {
          renderer.drawPixel(dst.x + x, py, true);
        }
      }
    }
  }
}

void SketchActivity::drawPagesView() {
  fui::GfxRendererTarget target = toybox::makeTarget(renderer);
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(target, target.deviceContext(), noInput, interactions_);
  toybox::Screen screen(frame);

  const int pages = pageCount();
  char pageLabel[32] = {0};
  if (pages > 1) {
    std::snprintf(pageLabel, sizeof(pageLabel), "%d/%d", currentPage_ + 1, pages);
  }

  fui::HeaderProps header;
  header.title = "SKETCHES";
  header.rightLabel = pages > 1 ? pageLabel : nullptr;
  header.borderEdges = fui::EdgesNone;
  header.trailingLabel = "+ NEW";
  header.trailingAction = kActionHeaderBtn;
  header.trailingText.font = toybox::kTileFont;
  header.trailingText.align = fui::TextAlign::Center;
  header.trailingText.color = fui::Color::White;
  header.trailingStyles = toybox::bandOutlineStyles();
  header.trailingRadius = toybox::kPillRadius / 2;
  toybox::headerBand(screen, header);
  toybox::reportOverflow(interactions_, "SketchpadPages");

  if (sketchCount_ == 0) {
    const char* msg = "NO SAVED SKETCHES YET";
    const int mw = renderer.getTextWidth(toybox::kUiFontId, msg);
    toybox::drawCapsCentered(renderer, toybox::kUiFontId, (renderer.getScreenWidth() - mw) / 2,
                             toybox::kChromeHeight + 120, 40, msg, true);
    const char* sub = "TAP + NEW OR SWIPE BACK TO DRAW";
    const int sw = renderer.getTextWidth(toybox::kTileFontId, sub);
    toybox::drawCapsCentered(renderer, toybox::kTileFontId, (renderer.getScreenWidth() - sw) / 2,
                             toybox::kChromeHeight + 170, 32, sub, true);
    viewGate_.markBuilt();
    return;
  }

  for (int slot = 0; slot < sketch::kCardsPerPage; ++slot) {
    const int idx = currentPage_ * sketch::kCardsPerPage + slot;
    if (idx >= sketchCount_) break;
    const int id = sketchIds_[idx];
    const sketch::PageCardLayout& c = pagesLayout_.cards[slot];
    const bool isCurrent = (id == config_.activeId);
    const bool confirmDel = (confirmDeleteId_ == id);

    renderer.drawRect(c.card.x, c.card.y, c.card.w, c.card.h, isCurrent ? 4 : kBtnStroke, true);
    if (thumbValid_[slot]) {
      drawThumbPixels(thumbs_[slot], c.thumb);
    }

    // Divider line above the card label band.
    renderer.fillRect(c.labelBand.x, c.labelBand.y, c.labelBand.w, 1, true);
    char label[32];
    sketch::formatSketchTitle(id, label, sizeof(label));
    toybox::drawCapsCentered(renderer, toybox::kTileFontId, c.labelBand.x + 8, c.labelBand.y, c.labelBand.h, label,
                             true);

    if (confirmDel) {
      renderer.fillRect(c.delBtn.x, c.delBtn.y, c.delBtn.w, c.delBtn.h, true);
      const char* txt = "SURE?";
      const int tw = renderer.getTextWidth(toybox::kTileFontId, txt);
      toybox::drawCapsCentered(renderer, toybox::kTileFontId, c.delBtn.x + (c.delBtn.w - tw) / 2, c.delBtn.y,
                               c.delBtn.h, txt, false);
    } else {
      renderer.drawRect(c.delBtn.x, c.delBtn.y, c.delBtn.w, c.delBtn.h, 1, true);
      const char* txt = "DEL";
      const int tw = renderer.getTextWidth(toybox::kTileFontId, txt);
      toybox::drawCapsCentered(renderer, toybox::kTileFontId, c.delBtn.x + (c.delBtn.w - tw) / 2, c.delBtn.y,
                               c.delBtn.h, txt, true);
    }
  }

  if (pages > 1) {
    const int visible = std::min(pages, 9);
    const sketch::Rect& band = pagesLayout_.pagerBand;
    const int totalW = visible * kPagerBoxW + (visible - 1) * kPagerGap;
    const int startX = band.x + (band.w - totalW) / 2;
    const int boxY = band.y + (band.h - kPagerBoxH) / 2;
    for (int i = 0; i < visible; ++i) {
      const int bx = startX + i * (kPagerBoxW + kPagerGap);
      const bool cur = (i == currentPage_);
      if (cur) {
        renderer.fillRect(bx, boxY, kPagerBoxW, kPagerBoxH, true);
      } else {
        renderer.drawRect(bx, boxY, kPagerBoxW, kPagerBoxH, kBtnStroke, true);
      }
      char num[16];
      std::snprintf(num, sizeof(num), "%d", i + 1);
      const int nw = renderer.getTextWidth(toybox::kTileFontId, num);
      toybox::drawCapsCentered(renderer, toybox::kTileFontId, bx + (kPagerBoxW - nw) / 2, boxY, kPagerBoxH, num, !cur);
    }
  }

  viewGate_.markBuilt();
}

void SketchActivity::render(RenderLock&& lock) {
  drainStrokeOps();
  renderer.clearScreen();

  if (view_ == View::Pages) {
    drawPagesView();
  } else {
    drawCanvasView();
  }

  const HalDisplay::RefreshMode mode = nextRefresh_;
  nextRefresh_ = HalDisplay::FAST_REFRESH;

  lock.unlock();  // Drawing is complete; panel refresh touches no app state.
  renderer.displayBuffer(mode);
}
