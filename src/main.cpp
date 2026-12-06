#include <Arduino.h>
#include <BlePageTurner.h>
#include <BoardConfig.h>
#include <Epub.h>
#include <FontCacheManager.h>
#include <FontDecompressor.h>
#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalDisplay.h>
#include <HalFrontlight.h>
#include <HalGPIO.h>
#include <HalMemory.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <HalSystem.h>
#include <HalTiltSensor.h>
#include <I18n.h>
#include <Logging.h>
#include <SPI.h>
#include <TrustedTime.h>
#include <VectorFontSupport.h>
#include <WiFi.h>
#include <XteinkDetect.h>
#include <builtinFonts/all.h>
#include <driver/gpio.h>
#include <esp_heap_caps.h>
#include <esp_sntp.h>
#include <esp_wifi.h>
#include <soc/soc_caps.h>
#include <time.h>

#include <atomic>
#include <cstdarg>
#include <cstring>

#include "CrossPointSettings.h"
#include "CrossPointState.h"
#include "DevMode.h"
#include "DevSerialBridge.h"
#include "KOReaderCredentialStore.h"
#include "LcpPassphraseStore.h"
#include "MappedInputManager.h"
#include "OpdsServerStore.h"
#include "OpdsTokenStore.h"
#include "RecentBooksStore.h"
#include "SdCardFontSystem.h"
#include "WifiCredentialStore.h"
#include "activities/Activity.h"
#include "activities/ActivityManager.h"
#include "activities/settings/SdFirmwareUpdateActivity.h"
#include "apps_local/Shelf.h"
#include "apps_local/live/LiveEngine.h"
#include "apps_local/powerprobe/PowerProbe.h"

// How long the device sleeps before waking itself, in microseconds. 0 means
// only the power button ends a sleep, which is how every build has behaved
// until now.
//
// A self-ending sleep is the mechanism Live needs, and it is also the only way
// a sleeping device can report anything: deep sleep drops the USB CDC, so a
// board that never wakes by itself cannot be read without a finger on the
// button.
#ifndef CROSSPLAY_TIMER_WAKE_SECONDS
#define CROSSPLAY_TIMER_WAKE_SECONDS 0
#endif
static constexpr uint64_t kTimerWakeMicros = static_cast<uint64_t>(CROSSPLAY_TIMER_WAKE_SECONDS) * 1000000ULL;

// The simulator links the simulator package's OWN HalGPIO and HalPowerManager,
// which shadow lib/hal (see platformio.sim.ini): they have neither the Timer
// wake reason nor startDeepSleep's timer argument. A simulator has no deep
// sleep to end, so the arming is compiled out there rather than stubbed -- a
// stub would be a second implementation of the one thing this feature is, and
// it would report success for a timer nothing armed.
//
// Live's FETCH is deliberately not behind this. It is ordinary networking and
// it runs in the simulator, which is the only place the whole loop can be
// driven against the real service without a device on a desk.
#if defined(SIMULATOR)
#define CROSSPLAY_CAN_ARM_TIMER 0
#else
#define CROSSPLAY_CAN_ARM_TIMER 1
#endif

// The simulator's deep sleep RETURNS when the window is closed
// (its HalGPIO::startDeepSleep polls SDL and returns on quit), so the
// attribute would be a lie there and -Winvalid-noreturn refuses the build.
#if defined(SIMULATOR)
#define CROSSPLAY_SLEEP_NORETURN
#else
#define CROSSPLAY_SLEEP_NORETURN [[noreturn]]
#endif

#include "components/UITheme.h"
#include "fontIds.h"
#include "network/DeviceReport.h"
#if FREEINK_DEVICE_PICCO && !defined(SIMULATOR)
#include "network/WolfsslPsramAllocators.h"
#endif
#include "nvs.h"
#include "platform/UsbSerialJtagHandoff.h"
#include "util/ButtonNavigator.h"
#include "util/PluginEvents.h"
#include "util/ScreenshotUtil.h"
#include "util/SlideSwitch.h"
#include "util/Timezones.h"
#include "util/WakePolicy.h"

#if CROSSPOINT_VECTOR_FONTS
// Rendering (incl. FreeType TTF rasterization) runs on the Arduino loop task.
// The default 8 KB stack overflows inside FreeType's FT_Open_Face / variable-font
// parsing. This runtime override applies even with the prebuilt (dio_opi) core,
// where CONFIG_ARDUINO_LOOP_STACK_SIZE from sdkconfig is baked in and ignored.
// Vector-font boards only: without TTF the stock loop stack has always sufficed,
// and non-PSRAM boards need the 16KB back in DRAM.
SET_LOOP_TASK_STACK_SIZE(24 * 1024)
#endif

GfxRenderer renderer(display);
MappedInputManager mappedInputManager(gpio, renderer);
ActivityManager activityManager(renderer, mappedInputManager);
FontDecompressor fontDecompressor;
SdCardFontSystem sdFontSystem;
FontCacheManager fontCacheManager(renderer.getFontMap(), renderer.getSdCardFonts(), renderer.getTtfFonts());
static unsigned long allowSleepAt = 0;

// Fonts
EpdFont notosans14RegularFont(&notosans_14_regular);
EpdFont notosans14BoldFont(&notosans_14_bold);
EpdFont notosans14ItalicFont(&notosans_14_italic);
EpdFont notosans14BoldItalicFont(&notosans_14_bolditalic);
EpdFontFamily notosans14FontFamily(14, &notosans14RegularFont, &notosans14BoldFont, &notosans14ItalicFont,
                                   &notosans14BoldItalicFont);
#ifndef OMIT_FONTS
EpdFont notosans12RegularFont(&notosans_12_regular);
EpdFont notosans12BoldFont(&notosans_12_bold);
EpdFont notosans12ItalicFont(&notosans_12_italic);
EpdFont notosans12BoldItalicFont(&notosans_12_bolditalic);
EpdFontFamily notosans12FontFamily(12, &notosans12RegularFont, &notosans12BoldFont, &notosans12ItalicFont,
                                   &notosans12BoldItalicFont);
EpdFont notosans16RegularFont(&notosans_16_regular);
EpdFont notosans16BoldFont(&notosans_16_bold);
EpdFont notosans16ItalicFont(&notosans_16_italic);
EpdFont notosans16BoldItalicFont(&notosans_16_bolditalic);
EpdFontFamily notosans16FontFamily(16, &notosans16RegularFont, &notosans16BoldFont, &notosans16ItalicFont,
                                   &notosans16BoldItalicFont);
EpdFont notosans18RegularFont(&notosans_18_regular);
EpdFont notosans18BoldFont(&notosans_18_bold);
EpdFont notosans18ItalicFont(&notosans_18_italic);
EpdFont notosans18BoldItalicFont(&notosans_18_bolditalic);
EpdFontFamily notosans18FontFamily(18, &notosans18RegularFont, &notosans18BoldFont, &notosans18ItalicFont,
                                   &notosans18BoldItalicFont);

#endif  // OMIT_FONTS

EpdFont smallFont(&ubuntu_8_regular);
EpdFontFamily smallFontFamily(8, &smallFont);

EpdFont ui10RegularFont(&ubuntu_10_regular);
EpdFont ui10BoldFont(&ubuntu_10_bold);
EpdFontFamily ui10FontFamily(10, &ui10RegularFont, &ui10BoldFont);

EpdFont ui12RegularFont(&ubuntu_12_regular);
EpdFont ui12BoldFont(&ubuntu_12_bold);
EpdFontFamily ui12FontFamily(12, &ui12RegularFont, &ui12BoldFont);

// Set while a boot the device gave itself is in progress, so that the fact
// survives a reset which loses the wake reason.
//
// `WakeupReason::Timer` is how setup() normally knows nobody is there, and it
// is only available on a clean deep-sleep wake. Two things destroy it, and
// both begin as a Live check: `esp_deep_sleep_start()` can refuse to sleep, in
// which case the SDK's PowerManager::deepSleep() calls esp_restart(); and the
// Live work itself can panic. Either way the next boot reads ESP_RST_SW or
// ESP_RST_PANIC with ESP_SLEEP_WAKEUP_UNDEFINED, which HalGPIO reports as
// Other -- indistinguishable from a person rebooting the device, so the panel
// would light in an empty room after all. This is the same trick
// silentRebootMagic uses, read and cleared on every boot.
RTC_NOINIT_ATTR uint32_t unattendedWakeMagic;
constexpr uint32_t UNATTENDED_WAKE_MAGIC = 0x0FF1A3E7;

// Definitions for SilentRestart.h. RTC_NOINIT survives ESP.restart() but not power loss.
RTC_NOINIT_ATTR uint32_t silentRebootMagic;
RTC_NOINIT_ATTR uint32_t silentRebootTarget;
RTC_NOINIT_ATTR uint32_t silentRebootPayload;
constexpr uint32_t SILENT_REBOOT_MAGIC = 0xC1EAB007;
constexpr uint32_t SILENT_REBOOT_TARGET_HOME = 0;
constexpr uint32_t SILENT_REBOOT_TARGET_READER = 1;
constexpr uint32_t SILENT_REBOOT_TARGET_SETTINGS = 2;
constexpr uint32_t SILENT_REBOOT_TARGET_JOIN_NETWORK = 3;
// The shelf app that was open. Numbered AFTER upstream's targets, never among
// them: upstream took 2 for Settings in 1.6.5 and 3 for Join Network in
// 2026-09, and a fork value sitting on an upstream number would resume the
// wrong screen the next time they add one. It moved from 3 to 4 when they did.
constexpr uint32_t SILENT_REBOOT_TARGET_APP = 4;
constexpr uint32_t SILENT_REBOOT_TARGET_MAX = SILENT_REBOOT_TARGET_APP;
constexpr uint32_t SILENT_REBOOT_LIGHT_ON = 1U << 0;
constexpr uint32_t SILENT_REBOOT_SUPPRESS_POWER = 1U << 1;

// How the device is coming back to life, resolved once at boot. Both resume
// flows suppress the splash and leave the panel holding its pre-boot frame; a
// plain boot shows the splash. See setup() for the resolution.
enum class BootResume : uint8_t {
  Splash,          // cold boot, flash, panic, or plain reboot
  Silent,          // heap-defrag ESP.restart() (RTC flag; lost on power loss)
  SplashlessWake,  // wake from deep sleep with the splash suppressed by the SD flag
};

// Latched true once enterDeepSleep() commits to sleeping, before it tears down
// the current activity. WiFi activities call silentRestart() in onExit() to
// clear heap fragmentation on the way out, but deep sleep is a full chip reset
// on wake and already clears the heap, so rebooting here would just power the
// device back up against the user's sleep gesture. Never cleared:
// startDeepSleep() does not return, so a set latch only ends at the wakeup reset.
static bool deepSleepInProgress = false;
static unsigned long lastInputTime = 0;

// Screens that block auto-sleep can hold one static image for as long as they
// run. Once input stops, power the panel down as sleep does; the next paint wakes it.
// The EEGO A4 does this on every screen, as its stock firmware does: its panel
// fuzzes and shows earlier screens when left powered. Its driver times the
// power-off itself, 500 ms after the last refresh, whatever the input does.
static void idleDisplayWhileAwake() {
  if (!BoardConfig::isEegoA4() && (!activityManager.preventAutoSleep() || millis() - lastInputTime < 30000)) return;
  RenderLock lock(RenderLock::Mode::Try);
  if (lock.ownsLock()) display.controllerIdle();
}

#if FREEINK_CAP_TOUCH
static bool finishWifiSessionWithoutRestart() {
  if (!BoardConfig::hasTouch()) return false;

  // A software reset does not cycle externally powered touch/frontlight rails.
  // Shut down the network stack in place so those peripherals retain state.
  if (esp_sntp_enabled()) {
    esp_sntp_stop();
  }
  WiFi.mode(WIFI_OFF);
  delay(100);
  LOG_DBG("MAIN", "WiFi stopped without restart on touch device");
  return true;
}
#endif

// A silent restart is internal maintenance, so the light must come back exactly
// as the user left it. SETTINGS.frontlightOn is the saved preference and
// legitimately diverges from the live state (a wake with Restore Light on Wake
// off leaves the light off while the saved "was on" preference is kept), so
// carry the live state across the reboot instead of re-deriving it from
// settings. Cleared with the magic in setup().
static void armSilentReboot(const uint32_t target) {
  silentRebootTarget = target;
  silentRebootPayload = Frontlight.isOn() ? SILENT_REBOOT_LIGHT_ON : 0;
  if (mappedInputManager.suppressPowerAfterRestart()) silentRebootPayload |= SILENT_REBOOT_SUPPRESS_POWER;
  silentRebootMagic = SILENT_REBOOT_MAGIC;
}

// Returns instead of rebooting when sleep supersedes the reboot; callers keep
// running in that case.
static void silentRestartTo(const uint32_t target, const char* targetName) {
  if (deepSleepInProgress) return;  // sleeping supersedes the heap-defrag reboot
#if FREEINK_CAP_TOUCH
  // FORK: a touch device tears WiFi down in place rather than rebooting, so the
  // externally powered touch and frontlight rails keep their state. Upstream
  // folded the three callers into this helper in 1.6.5, so the guard has to sit
  // here now: left on the callers it would reach none of them.
  if (finishWifiSessionWithoutRestart()) return;
#endif
  armSilentReboot(target);
  LOG_DBG("MAIN", "Silent restart (target=%s)", targetName);
  // E-ink retains the previous frame until the target's first paint lands
  // (~2-3s). Without an overlay, users don't see the reboot and fire input
  // through to the new activity. On Home, Select on the default
  // selectorIndex=0 opens the most-recent book, looking like a trampoline back
  // to the reader they just exited.
  GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
  delay(50);
  ESP.restart();
}

void silentRestart() { silentRestartTo(SILENT_REBOOT_TARGET_HOME, "home"); }

void silentRestartToReader() { silentRestartTo(SILENT_REBOOT_TARGET_READER, "reader"); }

void silentRestartToSettings() { silentRestartTo(SILENT_REBOOT_TARGET_SETTINGS, "settings"); }

void silentRestartToJoinNetwork() {
  if (deepSleepInProgress) return;
#if FREEINK_CAP_TOUCH
  // A software reset would cycle touch/frontlight rails; those boards proceed
  // into Join Network without the fresh-heap reboot (return, don't stop WiFi —
  // this runs on the way *in*, unlike the exit-time silentRestart()).
  if (BoardConfig::hasTouch()) return;
#endif
  armSilentReboot(SILENT_REBOOT_TARGET_JOIN_NETWORK);
  LOG_DBG("MAIN", "Silent restart (target=join-network)");
  GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
  delay(50);
  ESP.restart();
}

void restartToHomeAfterStorageHandoff() {
  if (deepSleepInProgress) return;  // sleeping supersedes the storage handoff reboot
  armSilentReboot(SILENT_REBOOT_TARGET_HOME);
  LOG_DBG("MAIN", "Restart after storage handoff (target=home)");
  GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
  delay(50);
  handoffUsbOtgToSerialJtag();
  ESP.restart();
}

void restartToAppAfterStorageHandoff() {
  if (deepSleepInProgress) return;  // sleeping supersedes the storage handoff reboot
  armSilentReboot(SILENT_REBOOT_TARGET_APP);
  LOG_DBG("MAIN", "Restart after storage handoff (target=app)");
  GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
  delay(50);
  handoffUsbOtgToSerialJtag();
  ESP.restart();
}

void toggleFrontlight() {
  if (!Frontlight.present()) return;
  const bool lightOn = !Frontlight.isOn();
  Frontlight.setOn(lightOn);
  SETTINGS.frontlightOn = lightOn ? 1 : 0;
  SETTINGS.saveToFile();
  LOG_INF("LIGHT", "Frontlight toggled %s", lightOn ? "on" : "off");
}

// Applies the slide switch's position to the bound function at boot, on each
// change, and when its binding changes; the physical position stays the source
// of truth, as on stock.
void handleSlideSwitch() {
  static int appliedAction = -1;
  static int appliedOn = -1;
  if (!gpio.hasToggleSwitch()) return;
  // Compare the position, not the change edge: transfer loops poll input and
  // clear the edge before this runs.
  const bool on = gpio.isToggleSwitchOn();
  if (appliedAction == SETTINGS.slideSwitchAction && appliedOn == static_cast<int>(on)) return;
  appliedAction = SETTINGS.slideSwitchAction;
  appliedOn = on;
  switch (SETTINGS.slideSwitchAction) {
    case CrossPointSettings::SLIDE_SWITCH_NIGHT_MODE:
      if ((SETTINGS.screenInverted != 0) == on) return;
      SETTINGS.screenInverted = on ? 1 : 0;
      break;
    case CrossPointSettings::SLIDE_SWITCH_TOUCH_CONTROLS:
      if ((SETTINGS.touchReaderControls != CrossPointSettings::TOUCH_READER_OFF) == on) return;
      SETTINGS.touchReaderControls = on ? CrossPointSettings::TOUCH_READER_ON : CrossPointSettings::TOUCH_READER_OFF;
      break;
    default:
      // Also compare the saved state: setup() lit the light from the switch
      // without updating it.
      if (!Frontlight.present() || (Frontlight.isOn() == on && (SETTINGS.frontlightOn != 0) == on)) return;
      Frontlight.setOn(on);
      SETTINGS.frontlightOn = on ? 1 : 0;
      break;
  }
  SETTINGS.saveToFile();
  activityManager.requestUpdate();
  LOG_INF("SWITCH", "Slide switch %s", on ? "on" : "off");
}

// Bluetooth page turner (lib/BlePageTurner): what the module may ask of this firmware. The module
// owns the radio; loop() tells it what is on screen, and the screen changes and sleep ask it to stop.
namespace pageturner {
std::atomic<bool> holdsCpu{false};

bleturner::Heap heap() {
  const auto h = HalMemory::getInternalHeap();
  return {h.freeBytes, h.largestBlockBytes};
}

// Runs on the radio's start task. Only TRIES the render lock: the render task can hold it through a
// chapter build that is waiting for this very radio.
bool releaseCaches() {
  RenderLock lock(RenderLock::Mode::Try);
  if (!lock.ownsLock()) return false;
  fontCacheManager.releaseSdFontCaches();
  return true;
}

bool deliver(const bleturner::Action action) {
  switch (action) {
    case bleturner::Action::NextPage:
      return activityManager.remoteTurn(true, false);
    case bleturner::Action::PrevPage:
      return activityManager.remoteTurn(false, false);
    case bleturner::Action::NextChapter:
      return activityManager.remoteTurn(true, true);
    case bleturner::Action::PrevChapter:
      return activityManager.remoteTurn(false, true);
    case bleturner::Action::Confirm:
      return activityManager.remoteClick(RemoteButton::Confirm);
    case bleturner::Action::Back:
      return activityManager.remoteClick(RemoteButton::Back);
    case bleturner::Action::ReaderMenu:
      return activityManager.remoteShortcut(true);
    case bleturner::Action::SaveQuote:
      return activityManager.remoteShortcut(false);
    case bleturner::Action::None:
      return false;
  }
  return false;
}

bool yieldForRadio() { return true; }        // the reader keeps no parser alive between pages
bool fileTransferActive() { return false; }  // file transfer is a screen of its own: the radio is off there
void restartIntoBook() { silentRestartToReader(); }

// The radio needs a steady clock while it is up or changing state.
void holdFullSpeed(const bool hold) {
  holdsCpu.store(hold);
  if (hold) powerManager.setPowerSaving(false);
}

void log(const bool error, const char* format, va_list args) {
#ifdef ENABLE_SERIAL_LOG
  if (!error && LOG_LEVEL < 1) return;
  char line[160];
  vsnprintf(line, sizeof(line), format, args);
  logPrintf(error ? "ERR" : "INF", "BLE", "%s", line);
#else
  (void)error;
  (void)format;
  (void)args;
#endif
}

const bleturner::Host host{heap,          releaseCaches, deliver, yieldForRadio, fileTransferActive, restartIntoBook,
                           holdFullSpeed, log,           nullptr};
}  // namespace pageturner

constexpr char SLEEP_FRAME_FILE[] = "/.crosspoint/sleep_frame.bin";

static void saveSleepFrameBuffer() {
  HalFile file;
  if (!Storage.openFileForWrite("SLP", SLEEP_FRAME_FILE, file)) return;
  file.write(renderer.getFrameBuffer(), renderer.getBufferSize());
  file.close();
}

static bool loadSleepFrameBuffer() {
  HalFile file;
  if (!Storage.openFileForRead("SLP", SLEEP_FRAME_FILE, file)) return false;
  const size_t bufferSize = display.getBufferSize();
  const size_t bytesRead = file.read(display.getFrameBuffer(), bufferSize);
  file.close();
  if (bytesRead != bufferSize) {
    Storage.remove(SLEEP_FRAME_FILE);
    return false;
  }
  Storage.remove(SLEEP_FRAME_FILE);
  return true;
}

// [[noreturn]] so the compiler enforces what the boot path relies on: every
// branch that decides to sleep again leaves setup() here, which is why a boot
// that shows nobody a UI cannot reach the frontlight or the sleep-screen
// repaint below it. Without the attribute that guarantee was a comment, and
// the `break;` sitting after each of these calls is exactly the shape that
// would quietly fall through and light the panel if it ever stopped holding.
CROSSPLAY_SLEEP_NORETURN static void startDeepSleepArmed(const uint64_t timerMicros,
                                                         const bool wakeOnHeldButton = false) {
#if CROSSPLAY_CAN_ARM_TIMER
  powerManager.startDeepSleep(gpio, timerMicros, wakeOnHeldButton);
#else
  (void)timerMicros;
  (void)wakeOnHeldButton;
  powerManager.startDeepSleep(gpio);
#endif
}
// A bool in the timer slot would convert to a 1us timer and wake the device the
// instant it slept (the shape HalPowerManager::startDeepSleep deletes too).
static void startDeepSleepArmed(bool) = delete;

// THE ALARM FOR A SLEEP THAT SKIPS enterDeepSleep. A bump that did not hold the
// power button, and a USB-power cold boot, both go straight back down from
// setup() -- and both used to arm kTimerWakeMicros, which is 0 on every release
// env, so one bump disarmed Live and a fridge slept until a person woke it
// (card #620). Live's own number when it has one, the build's otherwise: the
// same choice enterDeepSleep makes.
[[maybe_unused]] static uint64_t resleepTimerMicros() {
  const uint32_t liveSeconds = live::engine::resleepSeconds();
  return liveSeconds > 0 ? static_cast<uint64_t>(liveSeconds) * 1000000ULL : kTimerWakeMicros;
}

// Plugin-event delivery on the way into deep sleep. sleep.enter is delivered
// now — over the live connection, or by bringing WiFi up when a plugin
// subscribes (e.g. fetching a fresh /sleep.bmp so THIS sleep shows it — the
// drain runs before goToSleep() renders the sleep screen). The connect path
// is bounded (join deadline + drain event budget), skipped on low battery,
// and sleep is never blocked on the network: a failed join or delivery just
// sleeps with the previous image and the queued events retry on the next
// drain (at-least-once). The caller's WiFi shutdown tears the radio down
// either way. Deferrable events already queued (reader.exit) ride along in
// the same drain.
static void deliverSleepPluginEvents(const bool allowNetwork) {
  // Activity-owned state must be queued before sleep.enter and before this
  // same-sleep drain. The hook is idempotent with ordinary activity teardown.
  activityManager.prepareForSleep();

  // Sleeping straight out of a book is the common flow, but the reader's own
  // reader.exit only fires later, inside goToSleep() — after this drain. Carry
  // the book and progress on sleep.enter itself so a sync handler bound to it
  // pushes current progress on THIS connection, not the next one.
  pluginevents::Var vars[3];
  size_t varCount = 0;
  char percent[8];
  char endPercent[8];
  const ScreenshotInfo info = activityManager.getScreenshotInfo();
  if (info.readerType != ScreenshotInfo::ReaderType::None && !APP_STATE.openEpubPath.empty()) {
    snprintf(percent, sizeof(percent), "%d", info.progressPercent);
    snprintf(endPercent, sizeof(endPercent), "%d", info.endProgressPercent);
    vars[varCount++] = {"book", APP_STATE.openEpubPath.c_str()};
    vars[varCount++] = {"percent", percent};
    vars[varCount++] = {"end_percent", endPercent};
  }
  pluginevents::emit(pluginevents::Event::SleepEnter, vars, varCount);
  if (!allowNetwork) return;
  if (WiFi.status() == WL_CONNECTED) {
    pluginevents::drain(&renderer);
    return;
  }
  // Any connect-flagged queued event justifies the join, not only
  // sleep.enter: reader.session is queued while reading and delivered on this
  // same sleep, and a progress-sync plugin usually subscribes to it alone.
  if (!pluginevents::wantsConnectAny()) return;
  if (powerManager.getBatteryPercentage() < 20) return;
  // Sleep can be the first WiFi use since boot or deep-sleep wake.
  WIFI_STORE.loadFromFile();
  const auto cred = WIFI_STORE.findCredential(WIFI_STORE.getLastConnectedSsid());
  if (!cred) return;

  GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
  WiFi.mode(WIFI_STA);
  WiFi.begin(cred->ssid.c_str(), cred->password.c_str());
  const unsigned long joinDeadline = millis() + 10000;
  while (WiFi.status() != WL_CONNECTED && millis() < joinDeadline) {
    delay(100);
  }
  if (WiFi.status() == WL_CONNECTED) {
    trustedtime::startSync();  // snap the clock floor while the network is up
    pluginevents::drain(&renderer);
  } else {
    LOG_DBG("MAIN", "Sleep-event WiFi join timed out; deferring delivery");
  }
}

#if FREEINK_DEVICE_PICCO
// Charge strip along the bottom of the retained sleep screen.
static void drawSleepChargeStrip(const bool charging, const uint16_t percent) {
  RenderLock lock;
  const int h = renderer.getLineHeight(SMALL_FONT_ID) + 12;
  const int y = renderer.getScreenHeight() - h;
  renderer.fillRect(0, y, renderer.getScreenWidth(), h, false);
  char text[48];
  snprintf(text, sizeof(text), "%s  %u%%", charging ? tr(STR_CHARGING) : tr(STR_CHARGED), percent);
  renderer.drawCenteredText(SMALL_FONT_ID, y + 6, text);
  if (!renderer.displayRetainedGrayscaleOverlay(0, y, renderer.getScreenWidth(), h)) {
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
  }
}

// Shows the charge strip while the power HAL holds sleep on USB power, and
// removes it again if USB goes away. Returns true when the power button ended
// the hold.
static bool holdSleepWhileUsbPowered() {
  if (!gpio.isUsbConnected()) return false;
  // Keep the sleep frame so unplugging can remove the strip. 48 KB of PSRAM,
  // freed when the hold ends.
  const size_t frameSize = renderer.getBufferSize();
  auto* const sleepFrame = static_cast<uint8_t*>(heap_caps_malloc(frameSize, MALLOC_CAP_SPIRAM));
  if (sleepFrame) memcpy(sleepFrame, renderer.getFrameBuffer(), frameSize);
  const bool buttonPressed = powerManager.holdWhileUsbPowered(gpio, drawSleepChargeStrip);
  if (!buttonPressed) {
    RenderLock lock;
    if (sleepFrame) memcpy(renderer.getFrameBuffer(), sleepFrame, frameSize);
    const int h = renderer.getLineHeight(SMALL_FONT_ID) + 12;
    const int y = renderer.getScreenHeight() - h;
    if (!renderer.displayRetainedGrayscaleOverlay(0, y, renderer.getScreenWidth(), h, true) && sleepFrame) {
      renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    }
  }
  heap_caps_free(sleepFrame);
  return buttonPressed;
}
#endif

// Enter deep sleep mode
// `unattended` says the device woke itself and nobody ever saw a UI: it
// repaints the sleep screen and re-arms, and touches no state that belongs
// to the user's own sleep. See the block at the top.
void enterDeepSleep(bool fromTimeout = false, bool unattended = false) {
  HalPowerManager::Lock powerLock;  // Ensure we are at normal CPU frequency for sleep preparation

  // Sleep may end in a power-off (battery death, latch); persist the clock
  // floor now so a later cold boot resumes from it.
  trustedtime::note();

  // Stop Bluetooth before plugin delivery can start WiFi; a timeout defers delivery.
  deepSleepInProgress = true;
  const bool bluetoothStopped = bleturner::beforeSleep(2000);
  if (!bluetoothStopped) LOG_ERR("SLP", "Bluetooth did not stop; deferring sleep-event delivery");
  // Plugin events belong to a person's sleep. An unattended one has no
  // activity to prepare and nobody reading, and Live owns the radio there.
  if (!unattended) deliverSleepPluginEvents(bluetoothStopped);

  // An unattended sleep captures NOTHING. It is the tail of a boot nobody
  // asked for, running with no activity ever created, so every question below
  // would get the empty answer and write it over the real one: which book was
  // open, which app the shelf must reopen on the next press, whether the
  // splash is owed, the Quick Resume frame. None of that changed while the
  // device was asleep, and answering it from here would hand the user's next
  // power press somebody else's answer -- they would wake onto Home instead of
  // the game or the book they left. Everything from here to the teardown is
  // the attended sleep's business.
  const bool isQuickResumeSleep =
      !unattended && (SETTINGS.sleepScreen == CrossPointSettings::SLEEP_SCREEN_MODE::QUICK_RESUME ||
                      (fromTimeout && SETTINGS.quickResumeSleepScreen ==
                                          CrossPointSettings::QUICK_RESUME_SLEEP_SCREEN::QUICK_RESUME_AFTER_TIMEOUT));
  if (!unattended) {
    APP_STATE.lastSleepFromReader = activityManager.isReaderActivity();
    // Every sleep mode leaves a complete retained frame on the e-ink panel. Keep
    // it visible until the first useful reader or home paint replaces it.
    APP_STATE.showBootScreen = false;
    APP_STATE.saveToFile();

    // Before goToSleep() replaces the activity: after it, the thing on screen is
    // the sleep screen and the shelf can no longer tell what the user was doing.
    shelf::rememberForWake(activityManager.currentActivityName());
  }

  activityManager.goToSleep(fromTimeout);

  // LIVE, and this is the whole wake rule in three lines: the sleep screen is
  // already on the glass, so a refresh that is due is fetched BEHIND it and
  // pressing power never makes anyone wait on the radio. onSleep() returns the
  // seconds to arm the RTC timer for, or 0 when Live is off -- in which case
  // this device costs exactly what it cost before Live existed.
  //
  // The repaint happens ONLY when an image actually arrived. A failed or empty
  // check falls through with repaintNeeded false and the panel is never
  // touched, which is what leaves yesterday's message up: the correct failure
  // state, and the only one that looks like a working device from across a
  // kitchen.
  bool liveRepaintNeeded = false;
  const uint32_t liveTimerSeconds = live::engine::onSleep(liveRepaintNeeded);
  if (liveRepaintNeeded) {
    LOG_INF("MAIN", "Live brought a new message; repainting the sleep screen");
    activityManager.goToSleep(fromTimeout);
  }

  if (isQuickResumeSleep) {
    saveSleepFrameBuffer();
  } else if (!unattended && Storage.exists(SLEEP_FRAME_FILE)) {
    // A stale Quick Resume frame must not replace the selected sleep screen during wake.
    // Not from an unattended sleep: the frame there belongs to the user's own
    // sleep and is what their next press restores.
    Storage.remove(SLEEP_FRAME_FILE);
  }

  // Tear down WiFi so the modem power domain isn't held alive across deep sleep.
  // Wake from deep sleep is effectively a chip reset, so no state needs to survive.
  if (WiFi.getMode() != WIFI_MODE_NULL) {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
  }

#if FREEINK_DEVICE_PICCO
  // The I2C LED driver keeps its state through deep sleep; switch it off here
  // (SETTINGS.frontlightOn keeps the preference for restore-on-wake).
  Frontlight.setOn(false);
  const bool wakeOnHeldButton = holdSleepWhileUsbPowered();
#else
  const bool wakeOnHeldButton = false;
#endif

  halTiltSensor.deepSleep();
  display.deepSleep();
  powerprobe::beforeSleep();
  Storage.prepareForDeepSleep();
  LOG_DBG("MAIN", "Entering deep sleep");

  // Live's number wins over the build-time one when Live has an opinion. The
  // build-time constant stays as the power probe's own wake: it exists so a
  // sleeping board can be measured at all, and a device with Live off is still
  // the device that measurement describes.
  const uint64_t timerMicros =
      liveTimerSeconds > 0 ? static_cast<uint64_t>(liveTimerSeconds) * 1000000ULL : kTimerWakeMicros;
  startDeepSleepArmed(timerMicros, wakeOnHeldButton);
}

void setupDisplayAndFonts(bool seamless = false) {
#if !FREEINK_MCU_C3
  // C3 resolves its controller in HalGPIO::begin() before SPI claims the
  // display pins. X4 Pro skips that C3-only path, so probe here before
  // display.begin() selects and initializes its panel driver.
  static bool controllerResolved = false;
  if (!controllerResolved) {
    controllerResolved = true;
    if (freeink::applyXteinkDisplayController()) {
      LOG_DBG("MAIN", "Panel controller: UltraChip UC81xx variant detected");
    }
  }
#endif

  display.begin(seamless);
  renderer.begin();
  activityManager.begin();
  LOG_DBG("MAIN", "Display initialized");

  // Initialize font decompressor for compressed reader fonts
  if (!fontDecompressor.init()) {
    LOG_ERR("MAIN", "Font decompressor init failed");
  }
  fontCacheManager.setFontDecompressor(&fontDecompressor);
  renderer.setFontCacheManager(&fontCacheManager);
  renderer.insertFont(NOTOSANS_14_FONT_ID, notosans14FontFamily);
#ifndef OMIT_FONTS
  renderer.insertFont(NOTOSANS_12_FONT_ID, notosans12FontFamily);
  renderer.insertFont(NOTOSANS_16_FONT_ID, notosans16FontFamily);
  renderer.insertFont(NOTOSANS_18_FONT_ID, notosans18FontFamily);
#endif  // OMIT_FONTS
  renderer.insertFont(UI_10_FONT_ID, ui10FontFamily);
  renderer.insertFont(UI_12_FONT_ID, ui12FontFamily);
  renderer.insertFont(SMALL_FONT_ID, smallFontFamily);

  // Discover and load SD card fonts
  sdFontSystem.begin(renderer);

  LOG_DBG("MAIN", "Fonts setup");
}

void setup() {
  BoardConfig::holdPowerRails();

#ifdef ENABLE_SERIAL_LOG
#ifdef CROSSPOINT_WAIT_FOR_USB_SERIAL
  // Development builds preserve reliable early CDC logs; release builds let
  // enumeration proceed asynchronously so users do not pay this startup cost.
  delay(250);
#endif
  Serial.begin(115200);
#if LOG_SERIAL_HAS_TX_TIMEOUT
  logSerial.setTxTimeoutMs(1);  // This is a load-bearing 1. Do not modify.
#endif
#endif

#if CROSSPOINT_DEV_SERIAL_BRIDGE
  // Before any path that can end setup() early (SD failure ends it at the
  // error screen), so the bridge can drive and photograph even those states.
  devbridge::begin();
#endif

  HalSystem::begin();
  // checkPanic() clears the watchdog capture marker after a successful SD
  // dump, so retain the boot classification for the later activity route.
  const bool rebootedFromPanic = HalSystem::isRebootFromPanic();
  // And whether that panic wrote its reason down: the same marker, read
  // before checkPanic() clears it, so the device report can tell this crash's
  // reason from the last abort's.
  const bool panicReasonRecorded = HalSystem::panicReasonRecorded();

  // Read-and-clear so a panic later in setup() doesn't loop into silent reboot.
  // Bound the target range too — RTC_NOINIT memory is uninitialized on cold boot.
  const bool isSilentReboot = (silentRebootMagic == SILENT_REBOOT_MAGIC);
  const uint32_t snapshotTarget =
      (isSilentReboot && silentRebootTarget <= SILENT_REBOOT_TARGET_MAX) ? silentRebootTarget : 0;
  const bool silentRebootLightOn = isSilentReboot && (silentRebootPayload & SILENT_REBOOT_LIGHT_ON) != 0;
  const bool suppressRestartPower = isSilentReboot && (silentRebootPayload & SILENT_REBOOT_SUPPRESS_POWER) != 0;
  silentRebootMagic = 0;
  silentRebootTarget = 0;
  silentRebootPayload = 0;

  // Read-and-clear for the same reason: whatever this boot turns out to be,
  // the NEXT one is attended unless it stamps the flag again for itself.
  const bool startedUnattended = (unattendedWakeMagic == UNATTENDED_WAKE_MAGIC);
  unattendedWakeMagic = 0;

  gpio.begin();

#if !SOC_PM_SUPPORT_EXT1_WAKEUP
  // X4 battery latch: GPIO13 drives the battery MOSFET gate. Deep sleep holds
  // it low to power off (see HalPowerManager::startDeepSleep); on known units
  // the latch pulls itself on again at the next power-button press, but at
  // least one hardware revision in the field does not self-latch and stays
  // powered only while the button is physically held — the device dies a
  // second or two after release, at whatever boot stage it happened to reach.
  // Release any leftover sleep hold and actively drive the latch on. On
  // self-latching units this drives the pin to the state it is already in.
  if (gpio.isXteinkDevice() && !gpio.deviceIsX3()) {
    constexpr gpio_num_t X4_BATTERY_LATCH = GPIO_NUM_13;
    gpio_hold_dis(X4_BATTERY_LATCH);
    gpio_set_direction(X4_BATTERY_LATCH, GPIO_MODE_OUTPUT);
    gpio_set_level(X4_BATTERY_LATCH, 1);
  }
#endif

  powerManager.begin();

#if FREEINK_DEVICE_PICCO && !defined(SIMULATOR)
  useWolfsslPsramAllocators();
#endif

  // Board TX-power ceiling. It can only be set once WiFi has started, so it is
  // applied on every STA/AP start rather than at each place that brings WiFi up.
  if (BoardConfig::ACTIVE.wifiMaxTxPower != 0) {
    const auto applyTxCap = [](arduino_event_id_t, arduino_event_info_t) {
      const esp_err_t err = esp_wifi_set_max_tx_power(static_cast<int8_t>(BoardConfig::ACTIVE.wifiMaxTxPower));
      if (err != ESP_OK) LOG_ERR("WIFI", "TX power cap failed: %d", err);
    };
    WiFi.onEvent(applyTxCap, ARDUINO_EVENT_WIFI_STA_START);
    WiFi.onEvent(applyTxCap, ARDUINO_EVENT_WIFI_AP_START);
  }

  const auto wakeupReason = gpio.getWakeupReason();
  // Sample the wake hold now — a click wake is released within milliseconds of
  // boot — but defer the sleep-or-boot decision until SETTINGS is loaded below:
  // click-to-wake is a setting, and an X4 battery power-off cuts all power, so
  // only SD state survives to the next boot.
  // The Metalio boots after the button is released, so it skips the check.
  const bool wakeHoldVerified = wakeupReason != HalGPIO::WakeupReason::PowerButton || BoardConfig::isMetalioEInk4() ||
                                gpio.verifyPowerButtonWakeup();
  // EEGO A4: a power-button wake needs the button held until 400 ms after boot
  // unless a click is set to wake. Sampled here, at the deadline; the decision
  // waits for SETTINGS like the one above. A released button ends the wait.
  constexpr unsigned long EEGO_WAKE_HOLD_MS = 400;
  bool eegoWakeHeld = true;
  if (BoardConfig::isEegoA4() && wakeupReason == HalGPIO::WakeupReason::PowerButton) {
    while (millis() < EEGO_WAKE_HOLD_MS && gpio.isPowerButtonPhysicallyPressed()) delay(5);
    eegoWakeHeld = gpio.isPowerButtonPhysicallyPressed();
  }

  // X4 Pro and X4 Classic both map BTN_UP to GPIO0 — an ESP32-S3 boot strap — so
  // gate recovery on the non-strap Down key (GPIO7) to avoid a stuck-in-recovery loop.
  const auto recoveryButton = (BoardConfig::isX4Pro() || BoardConfig::isX4Classic()) ? MappedInputManager::Button::Down
                                                                                     : MappedInputManager::Button::Up;
  // The Picco has no second app slot to flash into (partitions_picco.csv).
  const bool recoveryFirmwareMode = wakeupReason == HalGPIO::WakeupReason::PowerButton && !BoardConfig::isPaperMono() &&
                                    !BoardConfig::isPicco() && mappedInputManager.isPressed(recoveryButton);

  halTiltSensor.begin();
  halClock.begin();

#if FREEINK_DEVICE_X4 || FREEINK_DEVICE_X3
  LOG_INF("MAIN", "Hardware detect: %s", gpio.deviceIsX3() ? "X3" : "X4");
#else
  LOG_INF("MAIN", "Device: %s", BoardConfig::ACTIVE.name);
#endif

  // SD Card Initialization
  // We need 6 open files concurrently when parsing a new chapter
  if (!Storage.begin()) {
    LOG_ERR("MAIN", "SD card initialization failed");
#if CROSSPOINT_DEV_SERIAL_BRIDGE
    // fork-local seam: a dev build keeps booting without a card, so a unit on
    // the desk that has none (a hardware sample) can still be driven over the
    // cable and its panel exercised. Every file call fails closed on an
    // unmounted card (SDCardManager checks `initialized`), so nothing is read
    // or saved. Release builds keep upstream's stop.
    LOG_ERR("MAIN", "dev build: continuing without an SD card; nothing will be read or saved");
#else
    setupDisplayAndFonts(isSilentReboot);
    activityManager.goToFullScreenMessage("SD card error", EpdFontFamily::BOLD);
    return;
#endif
  }
  // A virgin card has no /.crosspoint until the first PersistableStore save
  // happens to run (that path mkdirs for itself), and every plain HalFile
  // writer -- the game saves, the player identity -- just opens into it and
  // fails. On the first card the Sticky ever saw, that meant every game save
  // silently vanished until a store write happened to run first. Create it at
  // mount, idempotently, so no writer depends on which save ran first.
  Storage.mkdir("/.crosspoint");

  // Prices the sleep we just came out of, if there was one. Reads the gauge,
  // appends a line, clears the mark; silent when there is nothing to price.
  powerprobe::afterBoot();

  HalSystem::checkPanic();

  APP_STATE.loadFromFile();
  const bool isSleepWake = wakeupReason == HalGPIO::WakeupReason::PowerButton;
  const bool isPersistedSleepWake = isSleepWake && !APP_STATE.showBootScreen;

  if (recoveryFirmwareMode) {
    LOG_INF("MAIN", "Recovery firmware mode (%s + POWER held at boot)",
            (BoardConfig::isX4Pro() || BoardConfig::isX4Classic()) ? "DOWN" : "UP");
  }

  // Touch boards default the reader menu to the toolbar overlay instead of the
  // full-screen list. Seeded before the load: fromJson() falls back to the
  // in-memory value only when the file carries no readerMenuStyle key, so a
  // user's saved choice (either style) still wins.
  if (gpio.hasTouch()) {
    SETTINGS.readerMenuStyle = CrossPointSettings::READER_MENU_TOOLBAR;
  }
  SETTINGS.loadFromFile();
  // After checkPanic() so the panic record is still there to read, and after
  // the settings so the toggle is known; reads one card file, never the radio.
  // Upstream moved SETTINGS.loadFromFile()
  // below the touch readerMenuStyle seeding, so this moved with it rather than
  // reading settings that were not loaded yet.
  devreport::begin(rebootedFromPanic, panicReasonRecorded);
  // Push the saved timezone's POSIX rule into the clock (migrating the legacy
  // UTC-offset setting on first boot after the update).
  timezones::applyToClock();
  RECENT_BOOKS.loadFromFile();
  I18N.setLanguage(static_cast<Language>(SETTINGS.language));
  KOREADER_STORE.loadFromFile();
  OPDS_STORE.loadFromFile();
  OPDS_TOKENS.loadFromFile();
  LCP_PASSPHRASES.loadFromFile();
  UITheme::getInstance().reload();
  ButtonNavigator::setMappedInputManager(mappedInputManager);
  pluginevents::refreshSubscriptions();
  // Seed the system clock from the battery-backed RTC: on RTC boards it is the
  // only real clock across power-off, and time() is what plugin event
  // timestamps, TLS and file dates read. Placed before trustedtime::init(),
  // whose floor restore vetoes a lagging RTC and restores the floor instead.
  struct tm rtcLocal;
  if (halClock.localTime(rtcLocal)) {
    // localTime() renders the RTC's UTC epoch under the TZ rule applied above,
    // so mktime() inverts it exactly (tm_isdst included).
    trustedtime::adopt(static_cast<int64_t>(mktime(&rtcLocal)));
    LOG_INF("CLK", "RTC clock read: %04d-%02d-%02d %02d:%02d", rtcLocal.tm_year + 1900, rtcLocal.tm_mon + 1,
            rtcLocal.tm_mday, rtcLocal.tm_hour, rtcLocal.tm_min);
  }
  // Restore the monotonic clock floor before anything reads time() (event
  // timestamps, loan-expiry checks).
  trustedtime::init();
  bleturner::begin(pageturner::host, SETTINGS.ble);

  // Frontlight PWM up (no-op on boards without one). Brightness and warmth are
  // always restored from persisted settings, but the light itself comes up DARK
  // here and is turned on, if at all, only after the wake switch below.
  //
  // begin() still runs on every boot regardless: it releases any pad hold the
  // last sleep latched, re-attaches the LEDC channels and drives them to zero,
  // which is what makes "off" a driven level rather than whatever the reset
  // left behind. Skipping it on the sleeping paths would be trusting a pad we
  // never wrote. See FrontlightManager::begin and its releaseOnWake comment.
  // Designated, not positional: inserting or reordering a field in Saved would
  // otherwise rebind all three values here while the comments still read right.
  // A slide switch bound to the light decides it from its position instead of
  // the saved preference, on a user's boot; a silent reboot still replays the
  // live state and an unattended one still stays dark.
  const bool switchOwnsLight = slideSwitchOwnsLight();
  const wakepolicy::Saved savedLight = {
      .lightOn = switchOwnsLight ? gpio.isToggleSwitchOn() : SETTINGS.frontlightOn != 0,
      .restoreOnWake = switchOwnsLight || SETTINGS.frontlightRestoreOnWake != 0,
      .silentRebootLightOn = silentRebootLightOn,
  };
  wakepolicy::Boot bootKind = isSilentReboot ? wakepolicy::Boot::Silent : wakepolicy::Boot::User;
#if CROSSPLAY_CAN_ARM_TIMER
  // Live's own scheduled check, and it overrides every other classification:
  // see the note on Boot::Unattended. Guarded because the simulator links its
  // own HalGPIO, which has no Timer reason at all.
  if (wakeupReason == HalGPIO::WakeupReason::Timer) bootKind = wakepolicy::Boot::Unattended;
  // The same boot, arriving without its wake reason. See unattendedWakeMagic:
  // an aborted sleep entry or a panic during the Live check reboots into
  // Other, which is otherwise a person's reboot. Narrowed to Other on purpose
  // -- AfterUSBPower is somebody plugging a cable in, AfterFlash is somebody
  // flashing, and PowerButton is somebody pressing.
  //
  // A panic is deliberately NOT unattended. It is rare, it is not the 4am
  // refresh this rule exists for, and swallowing it would leave a device to
  // crash-loop with nothing on the glass ever saying so. The crash report is
  // worth a lit panel.
  if (startedUnattended && wakeupReason == HalGPIO::WakeupReason::Other && !rebootedFromPanic) {
    bootKind = wakepolicy::Boot::Unattended;
  }
#else
  (void)startedUnattended;
#endif
  Frontlight.begin(SETTINGS.frontlightBrightness, SETTINGS.frontlightWarmth, /*on=*/false);

  switch (wakeupReason) {
    case HalGPIO::WakeupReason::PowerButton:
#if CROSSPOINT_DEV_SERIAL_BRIDGE
      // A bridge-driven desk device has no finger to hold the button through
      // the wake check, and boards without USB detect (Sticky) classify every
      // cold boot as PowerButton -- so a dev build would deep-sleep on every
      // reset before the bridge could speak. Dev builds boot straight
      // through; release builds keep the real gate.
      LOG_DBG("MAIN", "Dev bridge build: skipping power button verification");
      break;
#else
      // With Short Power Button Press = Sleep, a single click wakes on any
      // device; otherwise the button must still be held (ghost-wake debounce).
      // Picco: plugging in USB pulses the wake line; power on, as stock does.
      if (!wakeHoldVerified && SETTINGS.shortPwrBtn != CrossPointSettings::SHORT_PWRBTN::SLEEP &&
          !(FREEINK_DEVICE_PICCO && gpio.isUsbConnected())) {
        LOG_DBG("MAIN", "Power-button wake not held through verification, sleeping");
        powerprobe::beforeSleep();
        Storage.prepareForDeepSleep();
        startDeepSleepArmed(resleepTimerMicros());
      }
      if (!eegoWakeHeld && SETTINGS.shortPwrBtn != CrossPointSettings::SHORT_PWRBTN::SLEEP) {
        LOG_DBG("MAIN", "Power-button wake released before %lu ms, sleeping", EEGO_WAKE_HOLD_MS);
        powerprobe::beforeSleep();
        Storage.prepareForDeepSleep();
        // Every way back into sleep carries Live's alarm (card #620).
        startDeepSleepArmed(resleepTimerMicros());
      }
      break;
#endif
#if CROSSPLAY_CAN_ARM_TIMER
    case HalGPIO::WakeupReason::Timer: {
      // The device woke itself, which is the wake Live exists for: nobody is
      // looking, so no UI is booted and the panel keeps its retained image
      // throughout.
      //
      // Stamped before anything can go wrong, so that a sleep entry the SoC
      // refuses, or a panic in the Live check below, still reboots knowing
      // nobody is in the room. Cleared at the top of the next setup().
      unattendedWakeMagic = UNATTENDED_WAKE_MAGIC;
      LOG_DBG("MAIN", "Timer wake: checking Live");
      bool timerBroughtSomething = false;
      const uint32_t nextWake = live::engine::onSleep(timerBroughtSomething, /*timerFired=*/true);
      if (timerBroughtSomething) {
        // A new message arrived, and drawing it needs the display and the fonts
        // that this path deliberately skipped. Breaking out of the switch lets
        // setup() finish, which paints and then sleeps again through
        // enterDeepSleep -- the same path every other sleep takes, so the image
        // reaches the glass through one piece of code rather than two.
        LOG_INF("MAIN", "Timer wake brought a new message; booting far enough to draw it");
        break;
      }
      // Nothing new. Straight back down, with Live's own number when it has one
      // so the next wake lands when the service asked for it rather than on the
      // probe's fixed interval.
      powerprobe::beforeSleep();
      Storage.prepareForDeepSleep();
      startDeepSleepArmed(nextWake > 0 ? static_cast<uint64_t>(nextWake) * 1000000ULL : kTimerWakeMicros);
      break;
    }
#endif

    case HalGPIO::WakeupReason::AfterUSBPower:
      // Most devices return to sleep after a USB-powered cold boot.
      LOG_DBG("MAIN", "Wakeup reason: After USB Power");
#if CROSSPOINT_DEV_SERIAL_BRIDGE
      // fork-local seam, the twin of the PowerButton one above: a Sticky that
      // reads as charging takes THIS branch on every reset, and opening the
      // bridge's port resets it, so a dev build would deep-sleep before the
      // bridge could speak. Dev builds stay up; release builds keep the rule.
      LOG_DBG("MAIN", "Dev bridge build: staying up after a USB-powered boot");
      break;
#elif FREEINK_DEVICE_X4PRO || FREEINK_DEVICE_X4CLASSIC || FREEINK_DEVICE_PAPERMONO || FREEINK_DEVICE_EEGO_A4 || \
    FREEINK_DEVICE_METALIO_EINK4 || FREEINK_DEVICE_PICCO
      // X4 Pro must stay awake so USB Serial/JTAG remains available after leaving
      // USB Drive and reconnecting the cable. Paper Mono has no armable GPIO wake
      // (its button is behind the PMIC). Metalio also needs native USB available
      // after a USB-powered boot, as does the Picco. EEGO A4's post-flash reset reads as
      // POWERON (native-USB), so a flash would otherwise be misclassified as a
      // USB-power cold boot and sleep. Sleeping any of these here would strand
      // the device in a USB-replug boot loop (or sleep right after a flash).
      break;
#else
      powerprobe::beforeSleep();
      Storage.prepareForDeepSleep();
      startDeepSleepArmed(resleepTimerMicros());
      break;
#endif
    case HalGPIO::WakeupReason::AfterFlash:
      // After flashing, just proceed to boot
    case HalGPIO::WakeupReason::Other:
    default:
      break;
  }

  // The light, and only now. Every branch above that decided to go back to
  // sleep did so through startDeepSleepArmed(), which does not return, so a
  // boot that never shows anybody a UI never reaches this line -- the ghost
  // power-button wake that failed its hold check and the USB-power cold boot
  // as well as Live's timer wake. That is the structural half of the rule;
  // restoreFrontlight() is the half a timer wake needs on its own, because the
  // wake that FOUND a message breaks out of the switch to draw it and gets
  // here with nobody in the room.
  if (wakepolicy::restoreFrontlight(bootKind, savedLight)) {
    Frontlight.setOn(true);
  }
  // Logged because this is the most consequential branch in the boot path and
  // it has no visible effect anybody can report except in a dark room, in a
  // subsystem whose whole history is silent failure. /api/dev/log answers the
  // next report without asking anyone what they did.
  LOG_DBG("LIGHT", "Wake policy: boot=%d ui=%d light=%d (saved on=%d restore=%d)", static_cast<int>(bootKind),
          wakepolicy::presentsUi(bootKind) ? 1 : 0, wakepolicy::restoreFrontlight(bootKind, savedLight) ? 1 : 0,
          savedLight.lightOn ? 1 : 0, savedLight.restoreOnWake ? 1 : 0);
  // No light to toggle: drop the action so single clicks do not wait for a double click.
  if (!Frontlight.present() && SETTINGS.doublePwrBtn == CrossPointSettings::PWR_FRONTLIGHT) {
    SETTINGS.doublePwrBtn = CrossPointSettings::IGNORE;
  }

  // And here the unattended boot ends, without ever having shown anybody
  // anything. It has the display and the fonts it needs to repaint the sleep
  // screen and nothing beyond that: no splash, no home screen, no book.
  //
  // Before this, a Live refresh that FOUND a drawing booted the whole reader
  // to put it on the glass. isSleepWake below is PowerButton-only, so a timer
  // wake fell to BootResume::Splash and drew the CrossPlay splash, then Home
  // or whatever book was last open, and only then the drawing. On e-ink each
  // of those is a full visible repaint, so a picture arriving at 3am announced
  // itself with a startup screen. It is the same complaint as the backlight
  // and the same cause: setup() doing things because a person is presumably
  // there.
  //
  // seamless=true because this is not the start of a session: it skips the
  // X3 initial-full-sync arming so the repaint stays a fast one over the frame
  // already on the panel.
  if (!wakepolicy::presentsUi(bootKind)) {
    LOG_INF("MAIN", "Unattended wake: repainting the sleep screen and going straight back down");
    setupDisplayAndFonts(/*seamless=*/true);
    enterDeepSleep(/*fromTimeout=*/false, /*unattended=*/true);
    return;  // startDeepSleepArmed() does not return; this is for the reader
  }

  // First serial output only here to avoid timing inconsistencies for power button press duration verification
  LOG_DBG("MAIN", "Starting CrossPlay version " CROSSPOINT_VERSION);

  // Apply a switch moved during sleep before the first paint, so the wake
  // screen does not draw in the old night mode and then repaint.
  handleSlideSwitch();

  // Resolve the single boot-presentation decision. Skipping the splash also
  // skips the panel-clearing pass and the X3 initial-full-sync arming (see
  // HalDisplay::begin), so the first paint is FAST_REFRESH (~500ms) over the
  // retained frame and input dispatches against a visible UI.
  // Only a verified deep-sleep wake may use the one-shot persisted flag.
  // Otherwise a stale flag could suppress the splash on a cold boot.
  const BootResume resume = isSilentReboot         ? BootResume::Silent
                            : isPersistedSleepWake ? BootResume::SplashlessWake
                                                   : BootResume::Splash;
  bool allowFastInitialReaderRefresh = false;
  bool needsWakeRefresh = false;

  setupDisplayAndFonts(resume != BootResume::Splash);

  switch (resume) {
    case BootResume::Silent:
      // Splash skipped: the routing block below picks the target activity; the
      // panel keeps showing the pre-reboot popup until that first paint lands.
      break;
    case BootResume::SplashlessWake:
      // One-shot flag: re-arm the splash for the next ordinary boot. Save
      // before any painting so a hang in the blocking paint path can't strand
      // us in a splashless-with-no-frame loop on the next boot.
      APP_STATE.showBootScreen = true;
      APP_STATE.saveToFile();
      if (Storage.exists(SLEEP_FRAME_FILE) && loadSleepFrameBuffer()) {
        if (gpio.deviceIsX3()) {
          // begin() clears the X3 controller RAM, so restore the saved frame as
          // the baseline for the first reader paint without refreshing the panel.
          renderer.cleanupGrayscaleWithFrameBuffer();
          allowFastInitialReaderRefresh = true;
        }
      } else {
        // With the fading fix the X3 wake refresh is not promoted to HALF, and
        // controller RAM is white; clean the retained sleep image on the first Home paint.
        needsWakeRefresh = true;
      }
      break;
    case BootResume::Splash:
      activityManager.goToBoot();
      break;
  }

  // Output polarity is resolved per render by ActivityManager (night mode
  // inverts only the reading surfaces), so nothing to restore here.

  if (recoveryFirmwareMode) {
    // Skip normal home/reader routing: jump straight into the SD firmware picker.
    activityManager.replaceActivity(
        std::make_unique<SdFirmwareUpdateActivity>(renderer, mappedInputManager, /*recoveryMode=*/true));
  } else if (rebootedFromPanic) {
    // If we rebooted from a panic, go to crash report screen to show the panic info
    activityManager.goToCrashReport();
  } else if (resume == BootResume::Silent && snapshotTarget == SILENT_REBOOT_TARGET_READER &&
             !APP_STATE.openEpubPath.empty()) {
    activityManager.goToReader(APP_STATE.openEpubPath);
  } else if (resume == BootResume::Silent && snapshotTarget == SILENT_REBOOT_TARGET_APP &&
             shelf::resumeFromWake(renderer, mappedInputManager)) {
    // Back into the shelf app that handed its card to a USB host (Wikipedia's
    // install screen), now that the host has let go.
  } else if (resume == BootResume::Silent && snapshotTarget == SILENT_REBOOT_TARGET_JOIN_NETWORK) {
    // Rebooted on the way *into* File Transfer > Join Network for a fresh heap;
    // resume that flow directly instead of landing on home.
    activityManager.goToJoinNetwork();
  } else if (resume == BootResume::Silent && snapshotTarget == SILENT_REBOOT_TARGET_SETTINGS) {
    // Back out of the WiFi rows and the user is where they left off, not on Home.
    activityManager.goToSettings(SettingsSection::Network);
  } else if (resume == BootResume::Silent) {
    // target == home (or reader with no open book): land on home — don't fall
    // through to the sleep-wake "resume reader" logic, which fires on stale
    // openEpubPath + lastSleepFromReader from a prior session.
    activityManager.goHome();
  } else if (resume == BootResume::SplashlessWake && !mappedInputManager.isPressed(MappedInputManager::Button::Back) &&
             shelf::resumeFromWake(renderer, mappedInputManager)) {
    // Woke from a sleep taken inside a game or app: back into it. Only on a
    // verified sleep wake, so a cold boot cannot resume off a stale card; and
    // not while Back is held, which is the same escape hatch the reader has for
    // an activity that will not load. Sleeping in a game is the common way to
    // put this device down, and Home is not where the user left off.
  } else if (APP_STATE.openEpubPath.empty() || !APP_STATE.lastSleepFromReader ||
             mappedInputManager.isPressed(MappedInputManager::Button::Back) || APP_STATE.readerActivityLoadCount > 0) {
    // Boot to home screen if no book is open, last sleep was not from reader, back button is held, or reader activity
    // crashed (indicated by readerActivityLoadCount > 0)
    activityManager.goHome(HomeMenuItem::NONE, needsWakeRefresh);
  } else {
    // Clear app state to avoid getting into a boot loop if the epub doesn't load
    const auto path = APP_STATE.openEpubPath;
    APP_STATE.openEpubPath = "";
    APP_STATE.readerActivityLoadCount++;
    APP_STATE.saveToFile();
    activityManager.goToReader(path, allowFastInitialReaderRefresh);
  }

  if (resume == BootResume::Silent) {
    // Block until the first paint physically completes. refreshDisplay()
    // waits on the panel BUSY pin so when this returns the user can see the
    // new activity. Without the wait, an edge captured by gpio.update()
    // during boot dispatches against an invisible Home and the default
    // selectorIndex=0 opens the most-recent book.
    activityManager.requestUpdateAndWait();
    // Absorb any button held at this point into currentState as a non-edge:
    // two gpio.update() calls separated by > InputManager's 5ms debounce
    // transition the held bit through lastDebounceTime into currentState
    // without setting pressedEvents, so the first loop()'s own gpio.update()
    // sees state == currentState and emits nothing.
    gpio.update();
    delay(10);
    gpio.update();
  }

  // Last, and non-blocking: storage is mounted by now (the setting and the
  // credentials are both files on the card) and boot must not wait on an AP.
  devmode::begin();

  mappedInputManager.beginPowerInput(!isSilentReboot || suppressRestartPower, mappedInputManager.isPowerHeld());
  allowSleepAt = millis() + (isSilentReboot ? 0 : 2000);
}

#if defined(SIMULATOR)
// The simulator's HWCDC shim writes to stderr: no ring, nothing to fill, and no
// availableForWrite() to ask.
static bool pacedWrite(const uint8_t* data, const size_t len, unsigned long) {
  logSerial.write(data, len);
  return true;
}
static bool pacedLine(const char* text, unsigned long) {
  logSerial.print(text);
  return true;
}
#else
// The release path's own writeAll. The dev bridge has one in DevSerialBridge.cpp
// and this file cannot reach it, because the bridge is compiled out of exactly
// the builds that ship -- which is how the release path kept the unguarded
// version long after the bridge was fixed. EVERY write on this path goes
// through here: a paced payload followed by a raw printf() terminator is still
// a raw printf() into the fullest ring of the whole transfer.
static bool pacedWrite(const uint8_t* data, const size_t len, const unsigned long timeoutMs) {
  size_t sent = 0;
  const unsigned long deadline = millis() + timeoutMs;
  while (sent < len && static_cast<long>(millis() - deadline) < 0) {
    const int space = logSerial.availableForWrite();
    if (space <= 0) {
      delay(2);
      continue;
    }
    const size_t want = static_cast<size_t>(space) < len - sent ? static_cast<size_t>(space) : len - sent;
    const size_t n = logSerial.write(data + sent, want);
    if (n == 0) {
      delay(2);
      continue;
    }
    sent += n;
  }
  return sent == len;
}
static bool pacedLine(const char* text, const unsigned long timeoutMs) {
  return pacedWrite(reinterpret_cast<const uint8_t*>(text), strlen(text), timeoutMs);
}
#endif

void loop() {
  static unsigned long maxLoopDuration = 0;
  const unsigned long loopStartTime = millis();
  static unsigned long lastMemPrint = 0;

  gpio.setSharedConfirmPowerShortPressEmitsPower(SETTINGS.shortPwrBtn == CrossPointSettings::SHORT_PWRBTN::SLEEP);
  mappedInputManager.update();

  // Bluetooth page turner, before the USB drive's early return: a card handed to USB stops the radio
  // before anything else.
  bleturner::Scene scene{};
  // Home counts only for builds whose radio may start there (the S3 profile, RadioPolicy.h).
  const bool homeShown = activityManager.isForegroundHomeShown();
  const bool remoteContext = activityManager.isRemoteReaderContext();
  scene.where = remoteContext ? bleturner::Where::Reader
                : homeShown   ? bleturner::Where::Home
                              : bleturner::Where::Elsewhere;
  scene.visit = activityManager.visit();
  scene.pageShown = homeShown || remoteContext;
  scene.storageBusy = activityManager.requiresExclusiveStorageLoop();
  scene.wifiOn = WiFi.getMode() != WIFI_MODE_NULL;
  const bool remoteActed = bleturner::tick(scene);

  if (activityManager.requiresExclusiveStorageLoop()) {
    // USB Drive handed the raw SD card to the host. Do not run screenshots,
    // sleep, shortcuts, or normal navigation while its filesystem is detached.
    activityManager.loop();
    if (gpio.wasAnyPressed() || gpio.wasAnyReleased() || gpio.wasTouchActivity() || remoteActed) {
      lastInputTime = millis();
    }
    idleDisplayWhileAwake();
    if (activityManager.preventAutoSleep()) {
      powerManager.setPowerSaving(false);
      delay(10);
    } else {
      // No host is active, so a slower loop is safe. The activity itself times
      // out the raw-storage handoff rather than entering deep sleep detached.
      powerManager.setPowerSaving(true);
      delay(50);
    }
    return;
  }

  // After the exclusive-storage return: it saves settings to the SD card.
  handleSlideSwitch();
  halTiltSensor.update(SETTINGS.tiltPageTurn, SETTINGS.orientation, activityManager.isReaderActivity());

  // Under the render lock, so a step never overlaps the themes' gauge reads.
  static bool gaugeCapacityPending = true;
  if (gaugeCapacityPending) {
    RenderLock lock(RenderLock::Mode::Try);
    if (lock.ownsLock()) gaugeCapacityPending = BatteryMonitor::loadDesignCapacity();
  }

  renderer.setFadingFix(SETTINGS.fadingFix && CrossPointSettings::fadingFixSupported());

  // Every 60s, not 10, and at DBG. The RTC log ring is SIXTEEN lines, so a
  // ten-second heartbeat flushed the whole thing every 160 seconds -- which is
  // what made /api/dev/log and /api/dev/crash useless for diagnosing anything
  // that had already happened. This one was worse than the web server's twin:
  // LOG_INF ships in gh_release_* at LOG_LEVEL=1, so it was erasing crash tails
  // on users' devices, not just on desks. Heap trend at 60s is just as useful.
  // The ROM console does not depend on Arduino USB CDC's connection state.
  if ((Serial || FREEINK_LOG_TRANSPORT == FREEINK_LOG_TRANSPORT_ROM_PRINTF) && millis() - lastMemPrint >= 60000) {
    const auto heap = HalMemory::getInternalHeap();
    LOG_DBG("MEM", "Free: %zu bytes, Total: %zu bytes, Min Free: %zu bytes, MaxAlloc: %zu bytes", heap.freeBytes,
            heap.totalBytes, heap.minFreeBytes, heap.largestBlockBytes);
#ifdef BOARD_HAS_PSRAM
    const auto psram = HalMemory::getPsramHeap();
    LOG_DBG("MEM", "PSRAM: Free: %zu bytes, Total: %zu bytes, Min Free: %zu bytes, MaxAlloc: %zu bytes",
            psram.freeBytes, psram.totalBytes, psram.minFreeBytes, psram.largestBlockBytes);
#endif
    lastMemPrint = millis();
  }

  devmode::update();

  // fork-local seam: yield the serial stream while an activity (EENK library)
  // speaks its own USB transfer protocol.
  if (!activityManager.ownsSerialStream()) {
#if CROSSPOINT_DEV_SERIAL_BRIDGE
    // Dev builds route all serial commands (screenshot included) through the
    // bridge on the board's own transport, so exactly one reader owns the
    // stream.
    devbridge::update();
#else
    // Handle incoming serial commands,
    // nb: we use logSerial from logging to avoid deprecation warnings
    if (logSerial.available() > 0) {
      String line = logSerial.readStringUntil('\n');
      if (line.startsWith("CMD:")) {
        String cmd = line.substring(4);
        cmd.trim();
        if (cmd == "SCREENSHOT") {
          const uint32_t bufferSize = display.getBufferSize();
          const uint8_t* buf = display.getFrameBuffer();
          if (buf == nullptr) {
            // Say so. Silence here is indistinguishable at the host from a wedged
            // cable, and it costs the caller the full screenshot timeout to learn
            // nothing.
            pacedLine("ERR SCREENSHOT no framebuffer\n", 1000);
          } else {
            char head[48];
            snprintf(head, sizeof(head), "SCREENSHOT_START:%u\n", bufferSize);
            // Checked, not fired and forgotten: a header that went out short
            // hands the host a truncated digit string to parse as the frame
            // length, and 48KB of payload it cannot frame follows it.
            if (!pacedLine(head, 1000)) {
              LOG_ERR("MAIN", "screenshot: header did not go out");
            } else if (pacedWrite(buf, bufferSize, 5000)) {
              pacedLine("SCREENSHOT_END\n", 1000);
            } else {
              // The terminator ONLY when every byte went. Printing it anyway
              // tells the host a short frame is a whole one, which it then saves
              // with this very text over the image tail.
              pacedLine("\nERR SCREENSHOT truncated\n", 1000);
            }
          }
        }
      }
    }
#endif
  }

  // Check for any user activity (button press or release) or active background work
  static unsigned long lastActivityTime = millis();
  // devmode::holdsRadio() counts as activity. Deep sleep on this chip is a full
  // reset, so a sleeping device does not merely idle -- it leaves the network
  // and cannot be woken from it. A development device that disappears after the
  // sleep timeout is not one, and the cost is confined to devices whose owner
  // deliberately switched Developer Mode on.
  const bool userInput = gpio.wasAnyPressed() || gpio.wasAnyReleased() || gpio.wasTouchActivity() ||
                         halTiltSensor.hadActivity() || remoteActed;
  if (userInput) lastInputTime = millis();
  idleDisplayWhileAwake();
  if (userInput || activityManager.preventAutoSleep()) {
    lastActivityTime = millis();         // Reset inactivity timer
    powerManager.setPowerSaving(false);  // Restore normal CPU frequency on user activity
  }

  static bool screenshotButtonsReleased = true;
  static bool screenshotComboActive = false;
  if (gpio.isPressed(HalGPIO::BTN_POWER) && gpio.isPressed(HalGPIO::BTN_DOWN)) {
    mappedInputManager.resetPowerButtonInput();
    screenshotComboActive = true;
    if (screenshotButtonsReleased) {
      screenshotButtonsReleased = false;
      mappedInputManager.consumePowerGesture();
      {
        RenderLock lock;
        ScreenshotUtil::takeScreenshot(renderer);
      }
    }
    return;
  }
  if (screenshotComboActive) {
    mappedInputManager.resetPowerButtonInput();
    if (gpio.isPressed(HalGPIO::BTN_POWER)) return;
    if (gpio.wasReleased(HalGPIO::BTN_POWER)) {
      screenshotButtonsReleased = true;
      screenshotComboActive = false;
      return;
    }
    screenshotButtonsReleased = true;
    screenshotComboActive = false;
  }

  if (mappedInputManager.wasPowerReleaseConsumed()) {
    mappedInputManager.resetPowerButtonInput();
    if (!mappedInputManager.powerSleepRequested()) return;
  }

  if (mappedInputManager.powerSleepClick()) {
    enterDeepSleep();
    return;
  }
  const bool powerDoubleClickEnabled =
      CrossPointSettings::hasPowerDoubleClick() && SETTINGS.doublePwrBtn != CrossPointSettings::IGNORE;

  // Developer Mode blocks DEEP SLEEP only, and deliberately does not touch
  // lastActivityTime. Pinning that also suppressed the idle CPU downclock and
  // held the loop at delay(10) instead of delay(50) -- so the device ran fast
  // AND never slept, which is a worse battery story than the panel promises and
  // a faster clock for anything grinding the pairing endpoint. Idle power
  // saving still engages; the device simply stays reachable.
  const unsigned long sleepTimeoutMs = SETTINGS.getSleepTimeoutMs();
  if (sleepTimeoutMs > 0 && !devmode::inhibitsSleep() && millis() - lastActivityTime >= sleepTimeoutMs) {
    LOG_DBG("SLP", "Auto-sleep triggered after %lu ms of inactivity", sleepTimeoutMs);
    enterDeepSleep(true);
    // This should never be hit as `enterDeepSleep` calls esp_deep_sleep_start
    return;
  }

  // With a double-click action and SLEEP, a press still within the click window is a
  // double-click candidate — let it be released and evaluated above instead
  // of sleeping on button-down.
  const bool awaitingClickWindow = powerDoubleClickEnabled &&
                                   SETTINGS.shortPwrBtn == CrossPointSettings::SHORT_PWRBTN::SLEEP &&
                                   gpio.getPowerButtonHeldTime() <= PowerButtonClickInput::MAX_CLICK_HOLD_MS;

  if (!awaitingClickWindow && millis() >= allowSleepAt && mappedInputManager.powerSleepRequested()) {
    // If the screenshot combination is potentially being pressed, don't sleep
    if (gpio.isPressed(HalGPIO::BTN_DOWN)) {
      return;
    }
    LOG_DBG("MAIN", "Power button held %lums, sleeping", gpio.getPowerButtonHeldTime());
    enterDeepSleep();
    // This should never be hit as `enterDeepSleep` calls esp_deep_sleep_start
    return;
  }

  // A completed long hold stays consumed even when sleep is temporarily blocked.
  if (mappedInputManager.wasPowerReleaseConsumed()) return;

#if FREEINK_DEVICE_PAPERMONO
  // Paper Mono reports the PMIC power button as a one-tick click, so the held
  // path above cannot fire. With the default Ignore action, retain the normal
  // power-button meaning and shut down; explicit alternate bindings still win.
  if ((SETTINGS.shortPwrBtn == CrossPointSettings::SHORT_PWRBTN::SLEEP ||
       SETTINGS.shortPwrBtn == CrossPointSettings::SHORT_PWRBTN::IGNORE) &&
      millis() >= allowSleepAt && mappedInputManager.wasPowerSingleClick()) {
    enterDeepSleep();
    return;
  }
#endif

  // Refresh screen when power button is short-pressed with FORCE_REFRESH setting.
  if (mappedInputManager.homeButtonAction() == HomeButtonAction::ToggleFrontlight) {
    toggleFrontlight();
  }
  if (mappedInputManager.homeButtonAction() == HomeButtonAction::Refresh ||
      (SETTINGS.shortPwrBtn == CrossPointSettings::SHORT_PWRBTN::FORCE_REFRESH &&
       mappedInputManager.wasPowerSingleClick())) {
    LOG_DBG("MAIN", "Manual screen refresh triggered");
    if (!activityManager.handleForcedRefresh()) {
      RenderLock lock;
      renderer.displayBuffer(HalDisplay::HALF_REFRESH);
    }
  }

  // Refresh the battery icon when USB is plugged or unplugged.
  // Placed after sleep guards so we never queue a render that won't be processed.
  // Not while reading: there a repaint is a full page re-render (visible
  // flash, the AA pass re-running, and a frontlight dip under the refresh
  // load); the reader's status bar picks the charging state up on the next
  // page turn instead.
  if (gpio.wasUsbStateChanged() && !activityManager.isReaderActivity()) {
    activityManager.requestUpdate();
  }

  // While on external power the percent climbs with no user interaction to
  // repaint it (gauge boards like the X4 Pro report SoC continuously), so poll
  // for a change once a minute. Off-charger the percent moves too slowly to
  // justify unsolicited e-ink refreshes.
  if (gpio.isUsbConnected()) {
    static unsigned long lastBatteryPollTime = 0UL;
    static uint16_t lastBatteryPercent = 0xFFFF;
    if (millis() - lastBatteryPollTime >= 60000UL) {
      lastBatteryPollTime = millis();
      const uint16_t percent = powerManager.getBatteryPercentage();
      if (lastBatteryPercent != 0xFFFF && percent != lastBatteryPercent) {
        activityManager.requestUpdate();
      }
      lastBatteryPercent = percent;
    }
  }

  const unsigned long activityStartTime = millis();
  activityManager.loop();
  const unsigned long activityDuration = millis() - activityStartTime;

  const unsigned long loopDuration = millis() - loopStartTime;
  if (loopDuration > maxLoopDuration) {
    maxLoopDuration = loopDuration;
    if (maxLoopDuration > 50) {
      LOG_DBG("LOOP", "New max loop duration: %lu ms (activity: %lu ms)", maxLoopDuration, activityDuration);
    }
  }

  bool skipLoopDelay = false;
  {
    RenderLock lock(RenderLock::Mode::Try);
    if (!lock.ownsLock()) {
      // Let rendering advance without treating lock contention as idle.
      delay(10);
      return;
    }
    skipLoopDelay = activityManager.skipLoopDelay();
  }

  // Add delay at the end of the loop to prevent tight spinning
  // When an activity requests skip loop delay (e.g., webserver running), use yield() for faster response
  // Otherwise, use longer delay to save power
  if (skipLoopDelay) {
    powerManager.setPowerSaving(false);  // Make sure we're at full performance when skipLoopDelay is requested
    yield();                             // Give FreeRTOS a chance to run tasks, but return immediately
  } else {
    if (millis() - lastActivityTime >= HalPowerManager::IDLE_POWER_SAVING_MS && !pageturner::holdsCpu.load()) {
      // If we've been inactive for a while, increase the delay to save power
      powerManager.setPowerSaving(true);  // Lower CPU frequency after extended inactivity
      // Sleep in short slices and wake the poll as soon as a button contact closes.
      // InputManager commits a press only when two consecutive polls agree, so a
      // press shorter than one 50 ms sleep could land in a single sample and be lost.
      const unsigned long idleStart = millis();
      while (millis() - idleStart < 50) {
        delay(10);
        if (gpio.rawInputActive()) break;
      }
    } else {
      // Short delay to prevent tight loop while still being responsive
      delay(10);
    }
  }
}
