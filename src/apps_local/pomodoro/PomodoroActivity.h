#pragma once

#include <memory>

#include "../../activities/Activity.h"
#include "../ui/ToyboxScreen.h"
#include "PomodoroCore.h"

// Focus timer: pick 15/25/60 minutes or type a custom time, count down, ring.
// Self-contained: no other app's code, so it can travel on its own.
class PomodoroActivity final : public Activity {
 public:
  PomodoroActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Pomodoro", renderer, mappedInput) {}
  ~PomodoroActivity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

  // A running countdown must not be cut short by the idle sleep, and neither may a
  // ringing alarm. Paused and setup screens may sleep; that drops the session.
  bool preventAutoSleep() override { return page_ == Page::Running || (page_ == Page::Alarm && alarmSounding_); }

 private:
  enum class Page : uint8_t { Setup, Custom, Running, Paused, Alarm };
  enum class Act : uint8_t {
    Preset15,
    Preset25,
    Preset60,
    OpenCustom,
    Start,
    FieldHours,
    FieldMinutes,
    FieldSeconds,
    Digit0,  // Digit0..Digit9 are consecutive
    Digit1,
    Digit2,
    Digit3,
    Digit4,
    Digit5,
    Digit6,
    Digit7,
    Digit8,
    Digit9,
    Clear,
    Delete,
    UseCustom,
    Pause,
    Resume,
    End,
    Dismiss,
  };
  struct Btn {
    int x, y, w, h;
    const char* label;
    Act act;
    bool filled;  // black with a knocked-out label: the chosen option, or the primary action
  };
  static constexpr int MAX_BTNS = 18;

  void layout();  // rebuilds btns_ for the current page
  void changed() {
    layout();
    requestUpdate();
  }
  void press(Act act);
  void tick(uint32_t now);
  void enterAlarm(uint32_t now);
  void setTone(uint32_t hz);

  void drawButtons() const;
  void drawTime(int y, int height, uint32_t seconds, int boxWidth, bool centred) const;
  void drawLabel(int y, int height, const char* text) const;

  // All of this is read by the render task. It changes only under RenderLock.
  Page page_ = Page::Setup;
  uint32_t selectedSeconds_ = pomodoro::DEFAULT_SECONDS;
  pomodoro::Entry entry_;
  pomodoro::Timer timer_;
  uint32_t shownSeconds_ = 0;  // the value on screen while running or paused
  uint32_t ticks_ = 0;
  bool deepClean_ = false;  // next paint uses the slower, ghost-clearing refresh
  uint32_t alarmStartMs_ = 0;
  uint32_t toneHz_ = 0;
  bool alarmSounding_ = false;
  bool hasBuzzer_ = false;
  char fieldText_[3][4] = {};          // the keypad's HRS/MIN/SEC values, which the buttons point at
  toybox::Interactions interactions_;  // the header band registers its controls here
  Btn btns_[MAX_BTNS] = {};
  int btnCount_ = 0;
};
