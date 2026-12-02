#pragma once

#include <PaintClock.h>

#include <memory>

#include "../../activities/Activity.h"
#include "../ui/ToyboxScreen.h"
#include "SignCore.h"

// A sign for a desk or a door: pick BUSY, MEETING, ON CALL, OPEN TO TALK, AWAY, a BACK AT time or your
// own words, and it fills the screen. E-ink holds the picture with the device asleep, provided the sleep
// screen is Quick Resume (Settings > Sleep Screen), which leaves the last frame as it is.
// Self-contained: no other app's code, so it can travel on its own.
class SignActivity final : public Activity {
 public:
  SignActivity(GfxRenderer& renderer, MappedInputManager& mappedInput) : Activity("Sign", renderer, mappedInput) {}
  ~SignActivity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  enum class Page : uint8_t { Menu, Display, Custom, BackAt };
  // Preset0..Preset4 are consecutive; Recent0..Recent2 likewise.
  enum class Act : uint8_t {
    Preset0,
    Preset1,
    Preset2,
    Preset3,
    Preset4,
    BackAtTile,
    CustomTile,
    Recent0,
    Recent1,
    Recent2,
    Minus1h,
    Minus15,
    Plus15,
    Plus1h,
    ShowBackAt,
  };
  struct Btn {
    int x, y, w, h;
    const char* label;
    Act act;
    bool filled;  // black with a knocked-out label: what the sign says now, or the primary action
  };
  static constexpr int MAX_BTNS = 16;

  void layout();  // rebuilds btns_ for the Menu and BackAt pages
  void changed() {
    layout();
    requestUpdate();
  }
  void press(Act act);
  void showSign(const char* text, bool dark);
  void openCustom();
  void openBackAt();
  void handleKey(int value);
  void save() const;
  void setOrientationFor(Page page);  // the sign page follows state_.turn; every other page is upright

  void drawButtons() const;
  void drawMenuExtras() const;
  void drawDisplay() const;
  void drawCustom();
  void drawBackAt() const;
  bool localNow(int64_t& epoch, int& hour, int& minute) const;
  bool twelveHour() const;

  // All of this is read by the render task. It changes only under RenderLock.
  Page page_ = Page::Menu;
  sign::State state_;
  char custom_[sign::MAX_TEXT + 1] = {0};
  int backAt_ = 12 * 60;
  bool shifted_ = true;  // the keyboard shows capitals: a sign is upper case anyway
  bool symbols_ = false;
  toybox::Interactions interactions_;  // the header band registers its controls here
  freeink::ui::InteractionBuffer<56> kbInteractions_;
  paintclock::RevealGate kbGate_;  // keys are not live until the panel has shown them
  Btn btns_[MAX_BTNS] = {};
  int btnCount_ = 0;
};
