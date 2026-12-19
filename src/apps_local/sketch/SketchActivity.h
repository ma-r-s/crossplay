#pragma once

#include <HalDisplay.h>
#include <PaintClock.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>

#include "../../activities/Activity.h"
#include "../ui/ToyboxScreen.h"
#include "SketchCore.h"

// Freehand e-ink sketchpad: opens straight onto the active canvas with a compact
// top toolbar (pen, eraser, brush size, undo, redo, clear) and a thumbnail gallery
// of saved 1-bit BMP sketches under /sketches/.
//
// Touch sampling runs in loop() without holding RenderLock so drag points keep
// collecting at ~100 Hz while the render task drives the e-ink panel.
class SketchActivity final : public Activity {
 public:
  SketchActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Sketchpad", renderer, mappedInput) {}
  ~SketchActivity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool skipLoopDelay() override { return strokeActive_; }

 private:
  enum class View : uint8_t { Canvas, Pages };

  struct StrokeOp {
    enum class Kind : uint8_t { Begin, Move, End };
    Kind kind = Kind::Begin;
    int16_t x = 0;
    int16_t y = 0;
    sketch::Tool tool = sketch::Tool::Pen;
    sketch::BrushSize size = sketch::BrushSize::Medium;
  };

  static constexpr int kPendingCap = 256;
  static constexpr unsigned long kAutoSaveIdleMs = 2000;
  static constexpr int kDeghostEveryStrokes = 20;

  void queueStrokeOp(const StrokeOp& op);
  bool drainStrokeOps();

  bool loadConfig();
  void saveConfig() const;
  void scanSketches();
  bool loadSketch(int id);
  bool saveCurrentSketch();
  void saveCurrentIfDirty();
  void openNewSketch();
  void deleteSketch(int id);
  void loadPageThumbnails();
  void ensureActiveIdInList();

  void applyToolbarButton(sketch::ToolbarButton btn);
  void drawCanvasView();
  void drawToolbar() const;
  void drawCanvasPixels() const;
  void drawPagesView();
  void drawThumbPixels(const sketch::Canvas& thumb, const sketch::Rect& dst) const;
  int pageCount() const;
  int pagerMarkAt(int x, int y) const;

  // Layout is computed once in onEnter() for portrait geometry and read from both tasks.
  sketch::CanvasLayout canvasLayout_{};
  sketch::PagesLayout pagesLayout_{};
  std::atomic<bool> ready_{false};

  // Live stroke state owned by loop() (Core 0).
  bool strokeActive_ = false;
  int lastTouchX_ = 0;
  int lastTouchY_ = 0;
  unsigned long lastStrokeEndMs_ = 0;

  // Mirrored lock-free so loop() stamps queued stroke ops without RenderLock.
  std::atomic<uint8_t> mirroredTool_{static_cast<uint8_t>(sketch::Tool::Pen)};
  std::atomic<uint8_t> mirroredSize_{static_cast<uint8_t>(sketch::BrushSize::Medium)};

  // Pending stroke queue bridging loop() -> render().
  std::mutex strokeMutex_;
  StrokeOp pendingOps_[kPendingCap] = {};
  int pendingCount_ = 0;

  // Active stroke tracking inside render()/drainStrokeOps() under RenderLock.
  bool strokeInProgress_ = false;
  int16_t strokeLastX_ = 0;
  int16_t strokeLastY_ = 0;
  int strokesSinceClean_ = 0;

  // Shared app state guarded by RenderLock.
  View view_ = View::Canvas;
  sketch::Config config_{};
  sketch::Canvas canvas_{};
  sketch::History history_{};
  bool dirty_ = false;
  HalDisplay::RefreshMode nextRefresh_ = HalDisplay::HALF_REFRESH;

  // Gallery state (View::Pages).
  int sketchIds_[sketch::kMaxSketches] = {};
  int sketchCount_ = 0;
  int currentPage_ = 0;
  int confirmDeleteId_ = -1;
  sketch::Canvas thumbs_[sketch::kCardsPerPage] = {};
  bool thumbValid_[sketch::kCardsPerPage] = {};

  toybox::Interactions interactions_;
  paintclock::RevealGate viewGate_;
};
