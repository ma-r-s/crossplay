#include "PomodoroActivity.h"

#include <Arduino.h>
#include <GfxRenderer.h>
#include <Memory.h>

#include <cmath>
#include <cstdio>

#include "../Shelf.h"
#include "../ui/Toybox.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxTheme.h"

// The SDK's Buzzer lib is linked only by envs that list it (the Sticky). Without it
// every tone call does nothing, which is also what a board with no buzzer wants.
#if __has_include(<Buzzer.h>)
#include <Buzzer.h>
#define POMODORO_HAS_BUZZER 1
#endif

namespace {

namespace fui = freeink::ui;

constexpr int MARGIN = toybox::kMargin;
constexpr int GAP = toybox::kGutter;
constexpr int KEY_STROKE = 2;    // the Calculator's digit keys
constexpr int BAR_HEIGHT = 120;  // the filled primary bar on every screen
constexpr int ROW_HEIGHT = 82;
// The countdown ring: 12 segments, as in Sticky Bunny's timer. It starts full and empties clockwise
// from 12 o'clock, so the lit part is the time left. A segment is solid while it is lit and an outline
// once spent, so it changes only every 1/12 of the session,
// which is what the ink budget asks of solid black.
constexpr int RING_SEGMENTS = 12;
constexpr int RING_OUTER = 190;
constexpr int RING_WEIGHT = 34;
constexpr int RING_GAP_DEG = 4;    // clear angle between neighbours
constexpr int RING_ARC_STEPS = 3;  // chords per segment; 10 degrees each stays within a pixel of the arc
constexpr float PI_F = 3.14159265f;

// Where Setup's list of choices starts: under the label, the time and a rule.
constexpr int setupRowsTop() {
  return toybox::kBodyTop + toybox::kUiCut.inkHeight + GAP * 2 + toybox::kHugeCut.inkHeight + GAP * 2 + toybox::kRule +
         GAP * 2;
}
// A repaint every 5 s leaves ghosts on a partial refresh; one slower, cleaner
// refresh every 60 ticks (5 min) wipes them.
constexpr uint32_t DEEP_CLEAN_EVERY_TICKS = 60;

#ifdef POMODORO_HAS_BUZZER
Buzzer buzzer;
#endif

// One ring segment from angle a0 to a1 (degrees clockwise from 12 o'clock) as a polygon.
void drawSegment(const GfxRenderer& renderer, const int cx, const int cy, const float a0, const float a1,
                 const bool solid) {
  constexpr int N = 2 * (RING_ARC_STEPS + 1);
  int xs[N];
  int ys[N];
  for (int k = 0; k <= RING_ARC_STEPS; ++k) {
    const float a = (a0 + (a1 - a0) * static_cast<float>(k) / RING_ARC_STEPS) * PI_F / 180.0f;
    const float sn = sinf(a);
    const float cs = cosf(a);
    xs[k] = cx + lroundf(RING_OUTER * sn);
    ys[k] = cy - lroundf(RING_OUTER * cs);
    // The inner edge runs back the other way so the points stay in polygon order.
    xs[N - 1 - k] = cx + lroundf((RING_OUTER - RING_WEIGHT) * sn);
    ys[N - 1 - k] = cy - lroundf((RING_OUTER - RING_WEIGHT) * cs);
  }
  if (solid) {
    renderer.fillPolygon(xs, ys, N, true);
    return;
  }
  for (int i = 0; i < N; ++i) {
    const int j = (i + 1) % N;
    renderer.drawLine(xs[i], ys[i], xs[j], ys[j], 3, true);
  }
}

}  // namespace

std::unique_ptr<Activity> PomodoroActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<PomodoroActivity>(renderer, mappedInput);
}

void PomodoroActivity::onEnter() {
  Activity::onEnter();
  // The render task starts as soon as requestUpdate() runs; everything it reads
  // changes under the same lock.
  RenderLock lock;
  toybox::ensureFonts(renderer);
#ifdef POMODORO_HAS_BUZZER
  hasBuzzer_ = buzzer.begin();
#endif
  changed();
}

void PomodoroActivity::onExit() {
  setTone(0);
#ifdef POMODORO_HAS_BUZZER
  if (hasBuzzer_) buzzer.end();
#endif
  hasBuzzer_ = false;
  Activity::onExit();
}

// Only starts or stops the tone when it changes, so loop() can call it freely.
void PomodoroActivity::setTone(const uint32_t hz) {
  if (!hasBuzzer_ || hz == toneHz_) return;
  toneHz_ = hz;
#ifdef POMODORO_HAS_BUZZER
  if (hz != 0) {
    buzzer.tone(hz, 0);  // duration 0 = until noTone(); a timed tone() would block loop()
  } else {
    buzzer.noTone();
  }
#endif
}

// ---- Layout: render() and the tap test both read btns_, so they cannot disagree ----

void PomodoroActivity::layout() {
  const int sw = renderer.getScreenWidth();
  const int sh = renderer.getScreenHeight();
  const int top = toybox::kBodyTop;
  const int full = sw - 2 * MARGIN;
  const int barY = sh - MARGIN - BAR_HEIGHT;
  btnCount_ = 0;
  const auto add = [this](const int x, const int y, const int w, const int h, const char* label, const Act act,
                          const bool filled = false) {
    if (btnCount_ < MAX_BTNS) btns_[btnCount_++] = Btn{x, y, w, h, label, act, filled};
  };

  switch (page_) {
    case Page::Setup: {
      // The time, then four equal rows that fill the space down to the START bar, so
      // no band of the panel is left empty.
      const int rowsTop = setupRowsTop();
      const int rowH = (barY - GAP - rowsTop - 3 * GAP) / 4;
      const uint32_t s = selectedSeconds_;
      add(MARGIN, rowsTop, full, rowH, "15 MIN", Act::Preset15, s == 900);
      add(MARGIN, rowsTop + (rowH + GAP), full, rowH, "25 MIN", Act::Preset25, s == 1500);
      add(MARGIN, rowsTop + 2 * (rowH + GAP), full, rowH, "60 MIN", Act::Preset60, s == 3600);
      add(MARGIN, rowsTop + 3 * (rowH + GAP), full, rowH, "CUSTOM", Act::OpenCustom,
          s != 900 && s != 1500 && s != 3600);
      add(MARGIN, barY, full, BAR_HEIGHT, "START", Act::Start, true);
      break;
    }
    case Page::Custom: {
      const int third = (full - 2 * GAP) / 3;
      static constexpr Act FIELD_ACTS[3] = {Act::FieldHours, Act::FieldMinutes, Act::FieldSeconds};
      const int fieldH = 100;
      for (int i = 0; i < 3; ++i) {
        snprintf(fieldText_[i], sizeof(fieldText_[i]), "%02u", entry_.value[i]);
        add(MARGIN + i * (third + GAP), top, third, fieldH, fieldText_[i], FIELD_ACTS[i],
            static_cast<int>(entry_.active) == i);
      }
      static const char* const KEYS[12] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "CLR", "0", "DEL"};
      const int keyTop = top + fieldH + toybox::kTileCut.lineHeight + GAP;  // room for the HRS / MIN / SEC captions
      const int keyH = (barY - GAP - keyTop - 3 * GAP) / 4;
      for (int i = 0; i < 12; ++i) {
        const Act act = i == 9    ? Act::Clear
                        : i == 11 ? Act::Delete
                                  : static_cast<Act>(static_cast<int>(Act::Digit0) + (i == 10 ? 0 : i + 1));
        add(MARGIN + (i % 3) * (third + GAP), keyTop + (i / 3) * (keyH + GAP), third, keyH, KEYS[i], act);
      }
      add(MARGIN, barY, full, BAR_HEIGHT, "USE THIS TIME", Act::UseCustom, true);
      break;
    }
    case Page::Running:
      add(MARGIN, barY, full, BAR_HEIGHT, "PAUSE", Act::Pause, true);
      break;
    case Page::Paused: {
      const int half = (full - GAP) / 2;
      add(MARGIN, barY, half, BAR_HEIGHT, "END", Act::End);
      add(MARGIN + half + GAP, barY, half, BAR_HEIGHT, "RESUME", Act::Resume, true);
      break;
    }
    case Page::Alarm:
      add(MARGIN, barY, full, BAR_HEIGHT, "DONE", Act::Dismiss, true);
      break;
  }
}

// ---- Behaviour ----------------------------------------------------------------------

void PomodoroActivity::press(const Act act) {
  const uint32_t now = millis();
  switch (act) {
    case Act::Preset15:
      selectedSeconds_ = 900;
      break;
    case Act::Preset25:
      selectedSeconds_ = 1500;
      break;
    case Act::Preset60:
      selectedSeconds_ = 3600;
      break;
    case Act::OpenCustom:
      entry_.setSeconds(selectedSeconds_);
      entry_.select(pomodoro::Field::Minutes);
      page_ = Page::Custom;
      break;
    case Act::Start:
      timer_.start(selectedSeconds_, now);
      shownSeconds_ = timer_.shownSeconds(now);
      ticks_ = 0;
      page_ = Page::Running;
      break;
    case Act::FieldHours:
      entry_.select(pomodoro::Field::Hours);
      break;
    case Act::FieldMinutes:
      entry_.select(pomodoro::Field::Minutes);
      break;
    case Act::FieldSeconds:
      entry_.select(pomodoro::Field::Seconds);
      break;
    case Act::Clear:
      entry_.clear();
      break;
    case Act::Delete:
      entry_.backspace();
      break;
    case Act::UseCustom:
      if (entry_.seconds() == 0) return;  // nothing to count down; stay on the keypad
      selectedSeconds_ = entry_.seconds();
      page_ = Page::Setup;
      break;
    case Act::Pause:
      timer_.pause(now);
      shownSeconds_ = timer_.shownSeconds(now);
      page_ = Page::Paused;
      break;
    case Act::Resume:
      timer_.resume(now);
      page_ = Page::Running;
      break;
    case Act::End:
      timer_ = pomodoro::Timer();
      page_ = Page::Setup;
      break;
    case Act::Dismiss:
      setTone(0);
      alarmSounding_ = false;
      page_ = Page::Setup;
      break;
    default:  // Digit0..Digit9
      entry_.digit(static_cast<uint8_t>(static_cast<int>(act) - static_cast<int>(Act::Digit0)));
      break;
  }
  changed();
}

void PomodoroActivity::enterAlarm(const uint32_t now) {
  timer_ = pomodoro::Timer();
  alarmStartMs_ = now;
  alarmSounding_ = true;
  page_ = Page::Alarm;
  changed();
}

void PomodoroActivity::tick(const uint32_t now) {
  if (page_ == Page::Running) {
    if (timer_.finished(now)) {
      enterAlarm(now);
      return;
    }
    const uint32_t shown = timer_.shownSeconds(now);
    if (shown != shownSeconds_) {
      shownSeconds_ = shown;
      if (++ticks_ % DEEP_CLEAN_EVERY_TICKS == 0) deepClean_ = true;
      requestUpdate();
    }
  } else if (page_ == Page::Alarm && alarmSounding_) {
    const uint32_t elapsed = now - alarmStartMs_;
    setTone(pomodoro::alarmToneHz(elapsed));
    if (elapsed >= pomodoro::ALARM_MAX_MS) alarmSounding_ = false;  // let the device sleep again
  }
}

void PomodoroActivity::loop() {
  // Back steps out one level: a session screen or the keypad returns to Setup
  // (ending the session), Setup leaves the app via the shelf. Leaving takes the
  // render lock itself, so it comes before ours.
  const bool back = mappedInput.wasReleased(MappedInputManager::Button::Back);
  if (back && page_ == Page::Setup) {
    shelf::leave(renderer, mappedInput);
    return;
  }

  // A blocking lock for Back so the release event is never dropped; a try-lock for
  // the rest, because a repaint in flight holds the lock and loop() must not stall.
  RenderLock lock(back ? RenderLock::Mode::Blocking : RenderLock::Mode::Try);
  if (!lock.ownsLock()) return;

  if (back) {
    if (page_ == Page::Custom) {  // discards the typing rather than applying it
      page_ = Page::Setup;
      changed();
    } else {
      press(page_ == Page::Alarm ? Act::Dismiss : Act::End);
    }
    return;
  }

  tick(millis());

  int x = 0;
  int y = 0;
  if (!mappedInput.wasScreenTapped(x, y)) return;
  for (int i = 0; i < btnCount_; ++i) {
    const Btn& b = btns_[i];
    if (x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h) {
      press(b.act);
      return;
    }
  }
}

// ---- Drawing ------------------------------------------------------------------------

// Every label is Jersey capitals centred on their cap height, the way the Calculator's keys are.
void PomodoroActivity::drawButtons() const {
  for (int i = 0; i < btnCount_; ++i) {
    const Btn& b = btns_[i];
    if (b.filled) {
      renderer.fillRect(b.x, b.y, b.w, b.h, true);
    } else {
      renderer.drawRect(b.x, b.y, b.w, b.h, KEY_STROKE, true);
    }
    // The keypad's field values are numbers to read at a glance, so they take the large cut.
    const bool isField = b.act == Act::FieldHours || b.act == Act::FieldMinutes || b.act == Act::FieldSeconds;
    const int font = isField ? toybox::kLargeFontId : toybox::kUiFontId;
    toybox::drawCapsCentered(renderer, font, b.x + (b.w - renderer.getTextWidth(font, b.label)) / 2, b.y, b.h, b.label,
                             !b.filled);
  }
}

void PomodoroActivity::drawLabel(const int y, const int height, const char* text) const {
  toybox::drawCapsCentered(renderer, toybox::kUiFontId, toybox::kMargin, y, height, text, true);
}

// The time in the largest cut that fits the width: 25:00 takes the huge one, 1:05:07 steps down.
void PomodoroActivity::drawTime(const int y, const int height, const uint32_t seconds, const int boxWidth,
                                const bool centred) const {
  char text[16];
  pomodoro::formatClock(text, sizeof(text), seconds);
  const int font =
      renderer.getTextWidth(toybox::kHugeFontId, text) <= boxWidth ? toybox::kHugeFontId : toybox::kLargeFontId;
  const int x = centred ? (renderer.getScreenWidth() - renderer.getTextWidth(font, text)) / 2 : toybox::kMargin;
  toybox::drawCapsCentered(renderer, font, x, y, height, text, true);
}

void PomodoroActivity::render(RenderLock&& lock) {
  renderer.clearScreen();
  // The header band is the fork's shared chrome, so it goes through the same component every other app uses.
  fui::GfxRendererTarget target = toybox::makeTarget(renderer);
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(target, target.deviceContext(), noInput, interactions_);
  toybox::Screen screen(frame);
  fui::HeaderProps header;
  header.title = "POMODORO";
  header.borderEdges = fui::EdgesNone;
  toybox::headerBand(screen, header);

  const int sw = renderer.getScreenWidth();
  const int top = toybox::kBodyTop;
  const int labelH = toybox::kUiCut.inkHeight;
  const int timeH = toybox::kHugeCut.inkHeight;
  const int full = sw - 2 * MARGIN;

  switch (page_) {
    case Page::Setup:
      drawLabel(top, labelH, "FOCUS FOR");
      drawTime(top + labelH + GAP * 2, timeH, selectedSeconds_, full, false);
      renderer.fillRect(MARGIN, setupRowsTop() - GAP * 2 - toybox::kRule, full, toybox::kRule, true);
      break;
    case Page::Custom: {
      // The fields' values are their button labels; this names them.
      const int third = (full - 2 * GAP) / 3;
      static const char* const NAMES[3] = {"HRS", "MIN", "SEC"};
      for (int i = 0; i < 3; ++i) {
        const int tw = renderer.getTextWidth(toybox::kTileFontId, NAMES[i]);
        toybox::drawCapsCentered(renderer, toybox::kTileFontId, MARGIN + i * (third + GAP) + (third - tw) / 2,
                                 top + 100 + 2, toybox::kTileCut.lineHeight, NAMES[i], true);
      }
      break;
    }
    case Page::Running:
    case Page::Paused: {
      // The ring sits centred between the header and the button bar; the label and the time
      // sit inside it.
      const int areaBottom = renderer.getScreenHeight() - MARGIN - BAR_HEIGHT - GAP;
      const int cx = sw / 2;
      const int cy = top + (areaBottom - top) / 2;
      const uint32_t totalS = timer_.totalMs / 1000U;
      const int lit = static_cast<int>(pomodoro::ringSegmentsLeft(shownSeconds_, totalS, RING_SEGMENTS));
      constexpr float SPAN = 360.0f / RING_SEGMENTS;
      for (int i = 0; i < RING_SEGMENTS; ++i) {
        drawSegment(renderer, cx, cy, i * SPAN + RING_GAP_DEG / 2.0f, (i + 1) * SPAN - RING_GAP_DEG / 2.0f,
                    i >= RING_SEGMENTS - lit);
      }
      const int inner = 2 * (RING_OUTER - RING_WEIGHT) - 2 * GAP;
      const char* label = page_ == Page::Paused ? "PAUSED" : "FOCUS";
      const int lw = renderer.getTextWidth(toybox::kUiFontId, label);
      toybox::drawCapsCentered(renderer, toybox::kUiFontId, cx - lw / 2, cy - timeH / 2 - GAP * 2 - labelH, labelH,
                               label, true);
      drawTime(cy - timeH / 2, timeH, shownSeconds_, inner, true);
      break;
    }
    case Page::Alarm: {
      // Label, time and a rule, centred between the header and the button bar.
      const int blockH = labelH + GAP * 2 + timeH + GAP * 2 + toybox::kRule;
      const int areaBottom = renderer.getScreenHeight() - MARGIN - BAR_HEIGHT - GAP;
      int y = top + (areaBottom - top - blockH) / 2;
      drawLabel(y, labelH, "TIME'S UP");
      y += labelH + GAP * 2;
      drawTime(y, timeH, selectedSeconds_, full, false);
      y += timeH + GAP * 2;
      renderer.fillRect(MARGIN, y, full, toybox::kRule, true);
      break;
    }
  }
  drawButtons();
  toybox::reportOverflow(interactions_, "Pomodoro");

  const bool deep = deepClean_;
  deepClean_ = false;
  lock.unlock();  // drawing is done; the panel refresh touches no app state
  renderer.displayBuffer(deep ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
}
