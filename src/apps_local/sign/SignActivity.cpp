#include "SignActivity.h"

#include <Arduino.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>
#include <cstring>
#include <ctime>

#include "../../CrossPointSettings.h"
#include "../ClockFloor.h"
#include "../Shelf.h"
#include "../ui/Toybox.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxKeyboard.h"
#include "../ui/ToyboxTheme.h"

namespace fui = freeink::ui;

namespace {

constexpr char kSignFile[] = "/.crosspoint/sign.txt";

constexpr int MARGIN = toybox::kMargin;
constexpr int GAP = toybox::kGutter;
constexpr int KEY_STROKE = 2;  // the Calculator's digit keys
constexpr int TILE_HEIGHT = 84;
constexpr int WIDE_HEIGHT = 72;
constexpr int RECENT_HEIGHT = 58;
constexpr int BAR_HEIGHT = 120;  // the filled primary bar, as in the other apps
constexpr fui::ActionId kActionKey = 1;
constexpr fui::ActionId kActionTurn = 2;  // the header chip that turns the sign
// Act values the grouping helper needs (SignActivity::Act is private): BackAtTile and the recents.
constexpr int kBackAtTile = 5;
constexpr int kRecent0 = 7;
constexpr int kRecent2 = 9;

// The device's own sleep screen (Quick Resume) draws a small moon in one corner of the panel. A light sign's
// frame stands this far in from the edge, so the moon sits out in the margin and not on the frame (checked
// on a Sticky).
constexpr int MOON_MARGIN = 44;

// One sign line's cut: the display text sizes, largest first. `pitch` is the distance between baselines,
// worked out from the ink (cap height) because the cuts' own line boxes carry heavy leading.
struct Cut {
  int font;
  int ink;
  int pitch;
};
Cut cutAt(const int index) {
  switch (index) {
    case 0:
      return {toybox::kHugeFontId, toybox::kHugeCut.inkHeight, toybox::kHugeCut.inkHeight * 5 / 4};
    case 1:
      return {toybox::kLargeFontId, toybox::kLargeCut.inkHeight, toybox::kLargeCut.inkHeight * 5 / 4};
    case 2:
      return {toybox::kDisplayFontId, toybox::kDisplayCut.inkHeight, toybox::kDisplayCut.inkHeight * 5 / 4};
    default:
      return {toybox::kUiFontId, toybox::kUiCut.inkHeight, toybox::kUiCut.inkHeight * 5 / 4};
  }
}
constexpr int CUT_COUNT = 4;

// Wraps `text` in the largest cut whose lines fit `width` x `height`. The smallest cut always fits a
// whole sign (32 characters of the UI cut are narrower than the panel), so this does not fail.
struct Fitted {
  Cut cut;
  sign::Line lines[8];
  int count;
};
Fitted fit(const GfxRenderer& renderer, const char* text, const int width, const int height) {
  Fitted f{};
  for (int i = 0; i < CUT_COUNT; ++i) {
    const Cut cut = cutAt(i);
    const int maxLines = (height - cut.ink) / cut.pitch + 1;
    if (maxLines <= 0) continue;
    const auto measure = [&renderer, &cut, text](const char* p, const int length) {
      char buf[sign::MAX_TEXT + 1];
      const int n = length < static_cast<int>(sizeof(buf)) - 1 ? length : static_cast<int>(sizeof(buf)) - 1;
      memcpy(buf, p, static_cast<size_t>(n));
      buf[n] = '\0';
      (void)text;
      return renderer.getTextWidth(cut.font, buf);
    };
    const int n = sign::wrapBalanced(text, width, maxLines < 8 ? maxLines : 8, measure, f.lines);
    if (n > 0) {
      f.cut = cut;
      f.count = n;
      return f;
    }
  }
  f.cut = cutAt(CUT_COUNT - 1);
  f.count = 0;
  return f;
}

// A label's cut: the UI one, a step down when it would not fit the box.
int labelFont(const GfxRenderer& renderer, const char* text, const int width) {
  if (renderer.getTextWidth(toybox::kUiFontId, text) <= width) return toybox::kUiFontId;
  if (renderer.getTextWidth(toybox::kButtonFontId, text) <= width) return toybox::kButtonFontId;
  return toybox::kTileFontId;
}

}  // namespace

std::unique_ptr<Activity> SignActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<SignActivity>(renderer, mappedInput);
}

void SignActivity::onEnter() {
  Activity::onEnter();
  // The render task starts as soon as requestUpdate() runs; everything it reads changes under the same lock.
  RenderLock lock;
  toybox::ensureFonts(renderer);
  std::string data;
  if (Storage.readFileToString("SIGN", kSignFile, 512, data) && sign::decode(data.data(), data.size(), state_)) {
    LOG_INF("SIGN", "Loaded: \"%s\"", state_.current.text);
  }
  changed();
}

void SignActivity::onExit() {
  // The orientation is global: leave it as found, or the shelf and the sleep screen come out turned.
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  Activity::onExit();
}

void SignActivity::setOrientationFor(const Page page) {
  GfxRenderer::Orientation o = GfxRenderer::Orientation::Portrait;
  if (page == Page::Display) {
    switch (state_.turn) {
      case sign::TURN_LANDSCAPE:
        o = GfxRenderer::Orientation::LandscapeCounterClockwise;  // the panel's native way up
        break;
      case sign::TURN_PORTRAIT_FLIPPED:
        o = GfxRenderer::Orientation::PortraitInverted;
        break;
      case sign::TURN_LANDSCAPE_FLIPPED:
        o = GfxRenderer::Orientation::LandscapeClockwise;
        break;
      default:
        break;
    }
  }
  renderer.setOrientation(o);
}

void SignActivity::save() const {
  char buf[512];
  const size_t n = sign::encode(state_, buf, sizeof(buf));
  if (n == 0) {
    LOG_ERR("SIGN", "Sign file too large to write");
    return;
  }
  Storage.ensureDirectoryExists("/.crosspoint");
  if (!Storage.writeFile(kSignFile, String(buf))) LOG_ERR("SIGN", "Could not write %s", kSignFile);
}

bool SignActivity::twelveHour() const { return SETTINGS.clockFormat == 1; }

// The local time when the clock can be trusted (it reads earlier than the firmware was built otherwise).
bool SignActivity::localNow(int64_t& epoch, int& hour, int& minute) const {
  const time_t now = time(nullptr);
  struct tm local{};
  if (!clockfloor::trusted(static_cast<int64_t>(now)) || localtime_r(&now, &local) == nullptr) return false;
  epoch = static_cast<int64_t>(now);
  hour = local.tm_hour;
  minute = local.tm_min;
  return true;
}

// ---- Layout: render() and the tap test both read btns_, so they cannot disagree ----

void SignActivity::layout() {
  const int sw = renderer.getScreenWidth();
  const int sh = renderer.getScreenHeight();
  const int full = sw - 2 * MARGIN;
  btnCount_ = 0;
  const auto add = [this](const int x, const int y, const int w, const int h, const char* label, const Act act,
                          const bool filled = false) {
    if (btnCount_ < MAX_BTNS) btns_[btnCount_++] = Btn{x, y, w, h, label, act, filled};
  };

  if (page_ == Page::Menu) {
    const char* now = state_.current.text;
    const int half = (full - GAP) / 2;
    int y = toybox::kBodyTop;
    // Five presets and BACK AT, two to a row; the one on the sign now is filled.
    for (int i = 0; i < sign::PRESET_COUNT + 1; ++i) {
      const bool isBackAt = i == sign::PRESET_COUNT;
      const int col = i % 2;
      const int row = i / 2;
      const char* label = isBackAt ? "BACK AT" : sign::PRESETS[i].text;
      const bool on = isBackAt ? strncmp(now, "BACK AT", 7) == 0 : strcmp(now, sign::PRESETS[i].text) == 0;
      add(MARGIN + col * (half + GAP), y + row * (TILE_HEIGHT + GAP), half, TILE_HEIGHT, label,
          isBackAt ? Act::BackAtTile : static_cast<Act>(static_cast<int>(Act::Preset0) + i), on);
    }
    y += 3 * (TILE_HEIGHT + GAP);
    const bool customOn = now[0] != '\0' && sign::presetIndex(now) < 0 && strncmp(now, "BACK AT", 7) != 0;
    add(MARGIN, y, full, WIDE_HEIGHT, "CUSTOM SIGN", Act::CustomTile, customOn);
    y += WIDE_HEIGHT + GAP;
    y += toybox::kTileCut.inkHeight + GAP * 2;  // the RECENT label
    for (int i = 0; i < sign::RECENTS; ++i) {
      if (state_.recent[i][0] == '\0') continue;
      add(MARGIN, y + i * (RECENT_HEIGHT + GAP / 2), full, RECENT_HEIGHT, state_.recent[i],
          static_cast<Act>(static_cast<int>(Act::Recent0) + i), strcmp(now, state_.recent[i]) == 0);
    }
  } else if (page_ == Page::BackAt) {
    const int barY = sh - MARGIN - BAR_HEIGHT;
    const int quarter = (full - 3 * GAP) / 4;
    const int stepY = barY - GAP - 90;
    static const char* const LABELS[4] = {"- 1 H", "- 15", "+ 15", "+ 1 H"};
    static constexpr Act ACTS[4] = {Act::Minus1h, Act::Minus15, Act::Plus15, Act::Plus1h};
    for (int i = 0; i < 4; ++i) add(MARGIN + i * (quarter + GAP), stepY, quarter, 90, LABELS[i], ACTS[i]);
    add(MARGIN, barY, full, BAR_HEIGHT, "SHOW SIGN", Act::ShowBackAt, true);
  }
}

// ---- Behaviour ----------------------------------------------------------------------

void SignActivity::showSign(const char* text, const bool dark) {
  char clean[sign::MAX_TEXT + 1];
  if (sign::normalise(text, clean) == 0) return;
  strcpy(state_.current.text, clean);
  state_.current.dark = dark;
  int64_t epoch = 0;
  int hour = 0;
  int minute = 0;
  state_.current.setAt = localNow(epoch, hour, minute) ? epoch : 0;
  save();
  page_ = Page::Display;
  setOrientationFor(page_);
  changed();
}

void SignActivity::openCustom() {
  custom_[0] = '\0';
  shifted_ = true;
  symbols_ = false;
  kbGate_.arm();
  page_ = Page::Custom;
  changed();
}

void SignActivity::openBackAt() {
  int64_t epoch = 0;
  int hour = 0;
  int minute = 0;
  const bool known = localNow(epoch, hour, minute);
  backAt_ = sign::defaultBackAt(known, hour, minute);
  page_ = Page::BackAt;
  changed();
}

void SignActivity::press(const Act act) {
  const int a = static_cast<int>(act);
  if (a >= static_cast<int>(Act::Preset0) && a <= static_cast<int>(Act::Preset4)) {
    const int i = a - static_cast<int>(Act::Preset0);
    showSign(sign::PRESETS[i].text, sign::PRESETS[i].dark);
    return;
  }
  if (a >= static_cast<int>(Act::Recent0) && a <= static_cast<int>(Act::Recent2)) {
    // A recent is shown from a copy: showSign() may reorder the list it came from.
    char text[sign::MAX_TEXT + 1];
    strcpy(text, state_.recent[a - static_cast<int>(Act::Recent0)]);
    sign::rememberCustom(state_, text);
    showSign(text, false);
    return;
  }
  switch (act) {
    case Act::BackAtTile:
      openBackAt();
      return;
    case Act::CustomTile:
      openCustom();
      return;
    case Act::Minus1h:
      backAt_ = sign::wrapMinutes(backAt_ - sign::BACK_AT_STEP_LARGE);
      break;
    case Act::Minus15:
      backAt_ = sign::wrapMinutes(backAt_ - sign::BACK_AT_STEP_SMALL);
      break;
    case Act::Plus15:
      backAt_ = sign::wrapMinutes(backAt_ + sign::BACK_AT_STEP_SMALL);
      break;
    case Act::Plus1h:
      backAt_ = sign::wrapMinutes(backAt_ + sign::BACK_AT_STEP_LARGE);
      break;
    case Act::ShowBackAt: {
      char text[sign::MAX_TEXT + 1];
      sign::backAtText(backAt_, twelveHour(), text, sizeof(text));
      showSign(text, false);
      return;
    }
    default:
      return;
  }
  changed();
}

void SignActivity::handleKey(const int value) {
  const fui::KeyboardLayout& layout =
      fui::builtinKeyboardLayout(fui::KeyboardLayoutId::QwertyEn, shifted_, symbols_, true, false);
  size_t len = strlen(custom_);
  switch (value) {
    case fui::QWERTY_KEY_SHIFT:
      shifted_ = !shifted_;
      break;
    case fui::QWERTY_KEY_MODE:
      symbols_ = !symbols_;
      shifted_ = false;
      break;
    case fui::QWERTY_KEY_LANG:
      return;
    case fui::QWERTY_KEY_ENTER: {
      char clean[sign::MAX_TEXT + 1];
      if (sign::normalise(custom_, clean) == 0) return;  // nothing to show yet
      sign::rememberCustom(state_, clean);
      showSign(clean, false);
      return;
    }
    case fui::QWERTY_KEY_BACKSPACE:
      if (len == 0) break;
      custom_[len - 1] = '\0';
      break;
    default: {
      const char* out = fui::keyboardOutputFor(layout, static_cast<int16_t>(value));
      if (out == nullptr) return;
      // Printable ASCII only, upper-cased; no leading or doubled spaces.
      for (const char* p = out; *p != '\0' && len < sign::MAX_TEXT; ++p) {
        if (!sign::allowedChar(*p)) continue;
        if (*p == ' ' && (len == 0 || custom_[len - 1] == ' ')) continue;
        custom_[len++] = sign::signChar(*p);
        custom_[len] = '\0';
      }
      break;
    }
  }
  requestUpdate();
}

void SignActivity::loop() {
  // Back steps out one level: the sign, the keyboard and BACK AT return to the menu; the menu leaves the
  // app via the shelf. Leaving takes the render lock itself, so it comes before ours.
  const bool back = mappedInput.wasReleased(MappedInputManager::Button::Back);
  if (back && page_ == Page::Menu) {
    shelf::leave(renderer, mappedInput);
    return;
  }

  // A blocking lock for Back so the release event is never dropped; a try-lock for the rest, because a
  // repaint in flight holds the lock and loop() must not stall.
  RenderLock lock(back ? RenderLock::Mode::Blocking : RenderLock::Mode::Try);
  if (!lock.ownsLock()) return;

  if (back) {
    page_ = Page::Menu;
    setOrientationFor(page_);
    changed();
    return;
  }

  int x = 0;
  int y = 0;
  if (!mappedInput.wasScreenTapped(x, y)) return;

  switch (page_) {
    case Page::Display:
      // Anywhere on the sign goes back to the menu.
      page_ = Page::Menu;
      setOrientationFor(page_);
      changed();
      break;
    case Page::Custom: {
      if (!kbGate_.revealed()) break;
      fui::InputSnapshot input{};
      input.touchReleased = true;
      input.touchX = static_cast<int16_t>(x);
      input.touchY = static_cast<int16_t>(y);
      const fui::ActionEvent key = kbInteractions_.routePublished(input);
      if (key.action == kActionKey) handleKey(static_cast<int>(key.value));
      break;
    }
    default:
      if (page_ == Page::Menu) {
        // The turn chip lives in the header band, which registered it when it was drawn.
        fui::InputSnapshot input{};
        input.touchReleased = true;
        input.touchX = static_cast<int16_t>(x);
        input.touchY = static_cast<int16_t>(y);
        if (interactions_.route(input).action == kActionTurn) {
          state_.turn = sign::nextTurn(state_.turn);
          save();
          requestUpdate();
          break;
        }
      }
      for (int i = 0; i < btnCount_; ++i) {
        const Btn& b = btns_[i];
        if (x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h) {
          press(b.act);
          break;
        }
      }
      break;
  }
}

// ---- Drawing ------------------------------------------------------------------------

// The group a button belongs to: the preset tiles are peers, so are the recents, and a grid of equals is set
// in one cut (Toybox's rule), the largest that fits the widest label, not each in its own.
static int groupOf(const int act) {
  if (act <= kBackAtTile) return 0;
  if (act >= kRecent0 && act <= kRecent2) return 1;
  return 2 + act;  // every other button stands alone
}

void SignActivity::drawButtons() const {
  for (int i = 0; i < btnCount_; ++i) {
    const Btn& b = btns_[i];
    if (b.filled) {
      renderer.fillRect(b.x, b.y, b.w, b.h, true);
    } else {
      renderer.drawRect(b.x, b.y, b.w, b.h, KEY_STROKE, true);
    }
    // The smallest cut any peer needs.
    int font = toybox::kUiFontId;
    for (int j = 0; j < btnCount_; ++j) {
      if (groupOf(static_cast<int>(btns_[j].act)) != groupOf(static_cast<int>(b.act))) continue;
      const int f = labelFont(renderer, btns_[j].label, btns_[j].w - 2 * GAP);
      if (f == toybox::kTileFontId || (f == toybox::kButtonFontId && font == toybox::kUiFontId)) font = f;
    }
    toybox::drawCapsCentered(renderer, font, b.x + (b.w - renderer.getTextWidth(font, b.label)) / 2, b.y, b.h, b.label,
                             !b.filled);
  }
}

// The RECENT label, and the note about what the device does when it sleeps.
void SignActivity::drawMenuExtras() const {
  const int sw = renderer.getScreenWidth();
  const int full = sw - 2 * MARGIN;
  const int tile = toybox::kTileFontId;
  const int ink = toybox::kTileCut.inkHeight;

  int y = toybox::kBodyTop + 3 * (TILE_HEIGHT + GAP) + WIDE_HEIGHT + GAP + GAP;
  toybox::drawCapsCentered(renderer, tile, MARGIN, y, ink, "RECENT", true);
  y += ink + GAP;
  bool any = false;
  for (int i = 0; i < sign::RECENTS; ++i) any = any || state_.recent[i][0] != '\0';
  if (!any) {
    toybox::drawCapsCentered(renderer, tile, MARGIN, y + 8, ink, "YOUR LAST CUSTOM SIGNS ARE KEPT HERE.", true);
  }

  // What happens when the device sleeps. Quick Resume leaves the last frame; any other sleep screen
  // replaces it, which would take the sign down.
  const bool manual = SETTINGS.sleepScreen == CrossPointSettings::SLEEP_SCREEN_MODE::QUICK_RESUME;
  const bool timeout = manual || SETTINGS.quickResumeSleepScreen ==
                                     CrossPointSettings::QUICK_RESUME_SLEEP_SCREEN::QUICK_RESUME_AFTER_TIMEOUT;
  const char* note = manual    ? "PRESS POWER TO SLEEP. THE SIGN STAYS ON THE SCREEN."
                     : timeout ? "THE SIGN STAYS WHEN THE DEVICE TIMES OUT, BUT THE POWER BUTTON REPLACES IT. "
                                 "SET SLEEP SCREEN TO QUICK RESUME."
                               : "THE SLEEP SCREEN REPLACES THE SIGN. SET SLEEP SCREEN TO QUICK RESUME IN SETTINGS.";
  sign::Line lines[4];
  const auto measure = [this, tile](const char* p, const int length) {
    char buf[96];
    const int n = length < static_cast<int>(sizeof(buf)) - 1 ? length : static_cast<int>(sizeof(buf)) - 1;
    memcpy(buf, p, static_cast<size_t>(n));
    buf[n] = '\0';
    return renderer.getTextWidth(tile, buf);
  };
  const int count = sign::wrapWords(note, full, 4, measure, lines);
  const int pitch = ink + 8;
  const int noteTop = renderer.getScreenHeight() - MARGIN - (ink + (count > 0 ? count - 1 : 0) * pitch);
  for (int i = 0; i < count; ++i) {
    char buf[96];
    const int n =
        lines[i].length < static_cast<int>(sizeof(buf)) - 1 ? lines[i].length : static_cast<int>(sizeof(buf)) - 1;
    memcpy(buf, note + lines[i].start, static_cast<size_t>(n));
    buf[n] = '\0';
    toybox::drawCapsCentered(renderer, tile, MARGIN, noteTop + i * pitch, ink, buf, true);
  }
}

void SignActivity::drawDisplay() const {
  const int sw = renderer.getScreenWidth();
  const int sh = renderer.getScreenHeight();
  const bool dark = state_.current.dark;
  int safeTop = 0, safeRight = 0, safeBottom = 0, safeLeft = 0;
  renderer.getOrientedViewableTRBL(&safeTop, &safeRight, &safeBottom, &safeLeft);

  // Black signs fill the whole panel (paint may bleed under the bezel); white signs get a heavy frame
  // inside the bezel's safe area, so they read as a sign and not as an empty page.
  const int inset = MOON_MARGIN + (safeLeft > safeTop ? safeLeft : safeTop);
  if (dark) {
    renderer.fillRect(0, 0, sw, sh, true);
  } else {
    renderer.drawRect(inset, inset, sw - 2 * inset, sh - 2 * inset, toybox::kFrame, true);
  }

  const int pad = inset + 28;
  const int stampH = toybox::kTileCut.inkHeight;
  const int areaTop = pad;
  const int areaBottom = sh - pad - stampH - GAP;
  const Fitted f = fit(renderer, state_.current.text, sw - 2 * pad, areaBottom - areaTop);
  const int total = f.count > 0 ? f.cut.ink + (f.count - 1) * f.cut.pitch : 0;
  int y = areaTop + (areaBottom - areaTop - total) / 2;
  for (int i = 0; i < f.count; ++i) {
    char buf[sign::MAX_TEXT + 1];
    memcpy(buf, state_.current.text + f.lines[i].start, f.lines[i].length);
    buf[f.lines[i].length] = '\0';
    const int w = renderer.getTextWidth(f.cut.font, buf);
    toybox::drawCapsCentered(renderer, f.cut.font, (sw - w) / 2, y, f.cut.ink, buf, !dark);
    y += f.cut.pitch;
  }

  // When it was put up, bottom right (bottom left in native landscape, where the moon's corner is).
  if (state_.current.setAt > 0) {
    const time_t at = static_cast<time_t>(state_.current.setAt);
    struct tm local{};
    if (localtime_r(&at, &local) != nullptr) {
      char stamp[24];
      sign::formatStamp(local.tm_hour, local.tm_min, twelveHour(), stamp, sizeof(stamp));
      const int w = renderer.getTextWidth(toybox::kTileFontId, stamp);
      const int x = sign::stampOnLeft(state_.turn) ? pad : sw - pad - w;
      toybox::drawCapsCentered(renderer, toybox::kTileFontId, x, sh - pad - stampH, stampH, stamp, !dark);
    }
  }
}

void SignActivity::drawBackAt() const {
  const int sw = renderer.getScreenWidth();
  const int sh = renderer.getScreenHeight();
  const int top = toybox::kBodyTop;
  const int barY = sh - MARGIN - BAR_HEIGHT;
  const int stepY = barY - GAP - 90;

  char t[16];
  sign::formatTime(backAt_ / 60, backAt_ % 60, twelveHour(), t, sizeof(t));
  const int font =
      renderer.getTextWidth(toybox::kHugeFontId, t) <= sw - 2 * MARGIN ? toybox::kHugeFontId : toybox::kLargeFontId;
  const int ink = font == toybox::kHugeFontId ? toybox::kHugeCut.inkHeight : toybox::kLargeCut.inkHeight;
  // Centred in the space between the header and the step buttons.
  const int spaceTop = top;
  const int y = spaceTop + (stepY - GAP - spaceTop - ink) / 2;
  toybox::drawCapsCentered(renderer, font, (sw - renderer.getTextWidth(font, t)) / 2, y, ink, t, true);
}

void SignActivity::drawCustom() {
  const int sw = renderer.getScreenWidth();
  const int full = sw - 2 * MARGIN;
  const fui::KeyboardLayout& layout =
      fui::builtinKeyboardLayout(fui::KeyboardLayoutId::QwertyEn, shifted_, symbols_, true, false);
  const int keyboardTop = toybox::searchKeyboardRect(renderer, layout).y;

  // The field: what has been typed so far, in the sign's own cut so it is what the sign will say. It fills
  // the space above the keyboard.
  const int fieldTop = toybox::kBodyTop;
  const int fieldH = keyboardTop - GAP - fieldTop - toybox::kTileCut.inkHeight - GAP;
  renderer.drawRect(MARGIN, fieldTop, full, fieldH, KEY_STROKE, true);
  if (custom_[0] == '\0') {
    const char* hint = "TYPE YOUR SIGN";
    const int hw = renderer.getTextWidth(toybox::kUiFontId, hint);
    toybox::drawCapsCentered(renderer, toybox::kUiFontId, (sw - hw) / 2, fieldTop, fieldH, hint, true);
  } else {
    const Fitted f = fit(renderer, custom_, full - 2 * GAP, fieldH - 2 * GAP);
    const int total = f.count > 0 ? f.cut.ink + (f.count - 1) * f.cut.pitch : 0;
    int y = fieldTop + (fieldH - total) / 2;
    for (int i = 0; i < f.count; ++i) {
      char buf[sign::MAX_TEXT + 1];
      memcpy(buf, custom_ + f.lines[i].start, f.lines[i].length);
      buf[f.lines[i].length] = '\0';
      const int w = renderer.getTextWidth(f.cut.font, buf);
      toybox::drawCapsCentered(renderer, f.cut.font, (sw - w) / 2, y, f.cut.ink, buf, true);
      y += f.cut.pitch;
    }
  }
  char count[24];
  snprintf(count, sizeof(count), "%u / %u", static_cast<unsigned>(strlen(custom_)),
           static_cast<unsigned>(sign::MAX_TEXT));
  const int cw = renderer.getTextWidth(toybox::kTileFontId, count);
  toybox::drawCapsCentered(renderer, toybox::kTileFontId, sw - MARGIN - cw, fieldTop + fieldH + GAP,
                           toybox::kTileCut.inkHeight, count, true);

  toybox::drawSearchKeyboard(renderer, layout, symbols_, kActionKey, kbInteractions_);
  kbGate_.markBuilt();
}

void SignActivity::render(RenderLock&& lock) {
  renderer.clearScreen();

  // The sign itself is the whole screen: no header band. Every other page wears the shared band.
  if (page_ == Page::Display) {
    drawDisplay();
  } else {
    fui::GfxRendererTarget target = toybox::makeTarget(renderer);
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(target, target.deviceContext(), noInput, interactions_);
    toybox::Screen screen(frame);
    fui::HeaderProps header;
    header.title = page_ == Page::Custom ? "CUSTOM SIGN" : page_ == Page::BackAt ? "BACK AT" : "SIGN";
    header.borderEdges = fui::EdgesNone;
    if (page_ == Page::Menu) {
      // How the sign will be turned; a tap steps to the next. The menu itself stays upright.
      header.trailingLabel = sign::turnLabel(state_.turn);
      header.trailingAction = kActionTurn;
      header.trailingText.font = toybox::kTileFont;
      header.trailingText.align = fui::TextAlign::Center;
      header.trailingText.color = fui::Color::White;
      header.trailingStyles = toybox::bandOutlineStyles();
      header.trailingRadius = toybox::kPillRadius / 2;
    }
    toybox::headerBand(screen, header);
    toybox::reportOverflow(interactions_, "Sign");

    switch (page_) {
      case Page::Menu:
        drawButtons();
        drawMenuExtras();
        break;
      case Page::BackAt:
        drawBackAt();
        drawButtons();
        break;
      case Page::Custom:
        drawCustom();
        break;
      default:
        break;
    }
  }

  lock.unlock();  // drawing is done; the panel refresh touches no app state
  renderer.displayBuffer();
}
