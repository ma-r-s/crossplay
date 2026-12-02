#pragma once

// Pomodoro logic with no Arduino, renderer or SD card, so host-tests/pomodoro
// compiles it directly. The digit-entry rules follow limengdu/reTerminal_Sticky_Bunny
// (MIT) pomodoro_custom_input.h; everything else here is new.

#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace pomodoro {

// The panel repaints about every 5 s, not every second: a repaint costs ~0.75 s of
// panel time, so a per-second countdown would leave the panel refreshing nearly
// continuously. The alarm itself is timed to the millisecond, independent of this.
constexpr uint32_t DISPLAY_STEP_SECONDS = 5;
constexpr uint32_t MAX_SECONDS = 99U * 3600U + 59U * 60U + 59U;  // the 99:59:59 the keypad can enter
constexpr uint32_t DEFAULT_SECONDS = 25U * 60U;

// ---- Custom time entry ------------------------------------------------------------

enum class Field : uint8_t { Hours, Minutes, Seconds };

// Three fixed two-digit fields. Typing into a field replaces it on the first digit,
// then shifts like a calculator; DEL steps back one digit.
struct Entry {
  uint8_t value[3] = {0, 0, 0};
  Field active = Field::Minutes;
  bool replace = true;            // the next digit replaces the field instead of shifting
  bool backspacePending = false;  // DEL left a lone tens digit that the next digit completes

  uint8_t& cur() { return value[static_cast<size_t>(active)]; }

  void select(const Field f) {
    active = f;
    replace = true;
    backspacePending = false;
  }

  void digit(const uint8_t d) {
    uint8_t& v = cur();
    if (backspacePending) {
      v = static_cast<uint8_t>((v / 10U) * 10U + d);
    } else if (replace) {
      v = d;
    } else {
      v = static_cast<uint8_t>((v % 10U) * 10U + d);
    }
    replace = false;
    backspacePending = false;
  }

  void clear() {
    cur() = 0;
    replace = true;
    backspacePending = false;
  }

  void backspace() {
    uint8_t& v = cur();
    if (backspacePending || v < 10U) {
      v = 0;
      replace = true;
      backspacePending = false;
      return;
    }
    v = static_cast<uint8_t>((v / 10U) * 10U);
    replace = false;
    backspacePending = true;
  }

  // Minutes and seconds past 59 roll over (90 min stays 90 min); capped at MAX_SECONDS.
  uint32_t seconds() const {
    const uint32_t s = value[0] * 3600U + value[1] * 60U + value[2];
    return s > MAX_SECONDS ? MAX_SECONDS : s;
  }

  void setSeconds(const uint32_t total) {
    value[0] = static_cast<uint8_t>(total / 3600U);
    value[1] = static_cast<uint8_t>(total / 60U % 60U);
    value[2] = static_cast<uint8_t>(total % 60U);
  }
};

// ---- Countdown --------------------------------------------------------------------

// What the screen shows: the remaining time rounded UP to the display step, so the
// text never reads 00:00 while a few seconds are still left, and the number only
// changes once per step.
constexpr uint32_t displaySeconds(const uint32_t remainingMs) {
  const uint32_t stepMs = DISPLAY_STEP_SECONDS * 1000U;
  return (remainingMs + stepMs - 1U) / stepMs * DISPLAY_STEP_SECONDS;
}

// Driven by the caller's millisecond counter. Unsigned subtraction keeps it right
// across the counter's 49-day wrap; the longest session is 4 days.
struct Timer {
  uint32_t totalMs = 0;
  uint32_t leftAtStartMs = 0;  // what remained when the current run began
  uint32_t startedAtMs = 0;
  bool running = false;

  void start(const uint32_t seconds, const uint32_t nowMs) {
    totalMs = seconds * 1000U;
    leftAtStartMs = totalMs;
    startedAtMs = nowMs;
    running = true;
  }
  uint32_t remainingMs(const uint32_t nowMs) const {
    if (!running) return leftAtStartMs;
    const uint32_t elapsed = nowMs - startedAtMs;
    return elapsed >= leftAtStartMs ? 0 : leftAtStartMs - elapsed;
  }
  void pause(const uint32_t nowMs) {
    leftAtStartMs = remainingMs(nowMs);
    running = false;
  }
  void resume(const uint32_t nowMs) {
    startedAtMs = nowMs;
    running = true;
  }
  bool finished(const uint32_t nowMs) const { return running && remainingMs(nowMs) == 0; }
  // The remaining time as displayed, never above the session length: a 12 s session
  // starts at 00:12, not at the 00:15 the step rounding alone would give.
  uint32_t shownSeconds(const uint32_t nowMs) const {
    const uint32_t shown = displaySeconds(remainingMs(nowMs));
    const uint32_t cap = (totalMs + 999U) / 1000U;
    return shown < cap ? shown : cap;
  }
};

// How many of `segments` ring segments are still lit with `leftSeconds` of `totalSeconds` to go:
// all of them at the start, one fewer each time another 1/segments of the session has passed,
// none at zero. Rounded up so a started segment stays lit until it is fully used.
constexpr uint32_t ringSegmentsLeft(const uint32_t leftSeconds, const uint32_t totalSeconds, const uint32_t segments) {
  if (totalSeconds == 0) return 0;
  const uint32_t left = leftSeconds > totalSeconds ? totalSeconds : leftSeconds;
  return static_cast<uint32_t>((static_cast<uint64_t>(left) * segments + totalSeconds - 1U) / totalSeconds);
}

// "MM:SS", or "H:MM:SS" from one hour up.
inline void formatClock(char* out, const size_t size, const uint32_t seconds) {
  if (seconds >= 3600U) {
    snprintf(out, size, "%lu:%02lu:%02lu", static_cast<unsigned long>(seconds / 3600U),
             static_cast<unsigned long>(seconds / 60U % 60U), static_cast<unsigned long>(seconds % 60U));
  } else {
    snprintf(out, size, "%02lu:%02lu", static_cast<unsigned long>(seconds / 60U),
             static_cast<unsigned long>(seconds % 60U));
  }
}

// ---- Alarm ------------------------------------------------------------------------

constexpr uint32_t ALARM_CYCLE_MS = 2000;
constexpr uint32_t ALARM_MAX_MS = 60U * 1000U;  // then silence: nobody is there, spare the battery

// The tone to sound `elapsedMs` after the alarm began, 0 for silence. A pure function
// of time, so the activity needs no note queue: it asks each loop and acts on a change.
constexpr uint32_t alarmToneHz(const uint32_t elapsedMs) {
  if (elapsedMs >= ALARM_MAX_MS) return 0;
  const uint32_t t = elapsedMs % ALARM_CYCLE_MS;
  if (t < 150) return 1319;
  if (t >= 250 && t < 400) return 1319;
  if (t >= 500 && t < 800) return 1568;
  return 0;
}

}  // namespace pomodoro
