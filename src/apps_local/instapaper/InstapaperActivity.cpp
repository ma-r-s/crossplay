#include "InstapaperActivity.h"

#include <BidiUtils.h>
#include <BlePageTurner.h>
#include <Epub/Page.h>
#include <FontCacheManager.h>
#include <HalClock.h>
#include <HalGPIO.h>
#include <HalMemory.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <Utf8.h>
#include <WiFi.h>
#if defined(FREEINK_NET_WOLFSSL)
#include <TrustedTime.h>
#include <esp_heap_caps.h>
#include <esp_mac.h>
#endif

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <optional>
#include <utility>

#include "../../CrossPointSettings.h"
#include "../../SilentRestart.h"
#include "../../WifiCredentialStore.h"
#include "../../activities/network/WifiSelectionActivity.h"
#include "../../activities/reader/DictionaryWordSelectActivity.h"
#include "../../activities/reader/ReaderUtils.h"
#include "../../clippings/ClippingsManager.h"
#include "../../components/UITheme.h"
#include "../../fontIds.h"
#include "../../util/QrUtils.h"
#include "../ClockFloor.h"
#include "../Shelf.h"
#include "../readingstats/ReadingStatsLog.h"
#include "../ui/Toybox.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxFormat.h"
#include "../ui/ToyboxIcons.h"
#include "../ui/ToyboxText.h"
#include "../ui/ToyboxTheme.h"
#include "DevMode.h"

namespace {

namespace fui = freeink::ui;

// How long to wait between polls of a running job. The bridge fetches and
// converts a handful of articles, so this is seconds rather than tens of them,
// and each poll is one HTTP round trip on a battery.
constexpr uint32_t kPollIntervalMs = 1500;
// Consecutive polls that never reached the bridge before a sync is called off.
// Six of them is nine seconds of silence, which is longer than any hiccup this
// reader survives on the desk and shorter than a reader will wait for a screen
// that is lying about being busy.
// A poll that fails at the transport carries a 30s timeout of its own
// (BridgeHttp), so counting misses would have bounded this by anything
// between nine seconds and three minutes depending on HOW they failed. The
// bound a reader actually experiences is time, so time is what is measured:
// three quarters of a minute of no contact ends the sync.
constexpr uint32_t kPollMissWindowMs = 45000;
constexpr size_t kSelectionMaxLineBytes = 220;
constexpr size_t kSelectionMaxWords = (kSelectionMaxLineBytes + 1) / 2;
constexpr size_t kSelectionHeapHeadroom = 8 * 1024;
constexpr size_t kSelectionPageWindow = 2;

// Heap-owned only while packing temporary selection pages for
// ClipSelectionActivity / DictionaryWordSelectActivity; keeps the loop task's
// stack small. Mirrors DictionaryDefinitionActivity::PlainSelectionLine.
struct PlainSelectionLine {
  std::string text;
  std::vector<std::string> words;
  std::vector<int16_t> positions;
  std::vector<EpdFontFamily::Style> styles;
  std::vector<TextBlock::SourceRange> ranges;
  std::vector<uint16_t> visualOrder;
  std::vector<std::string> visualWords;
  std::vector<TextBlock::SourceRange> visualRanges;
  BlockStyle style;

  void layout(const GfxRenderer& renderer, const int fontId, const uint32_t offset) {
    const char* bytes = text.c_str();
    const size_t length = text.size();
    words.clear();
    positions.clear();
    styles.clear();
    ranges.clear();
    size_t i = 0;
    while (i < length) {
      if (bytes[i] == ' ' || bytes[i] == '\t' || bytes[i] == '\r') {
        ++i;
        continue;
      }
      const size_t start = i;
      auto* ptr = reinterpret_cast<const unsigned char*>(bytes + i);
      uint32_t previous = utf8NextCodepoint(&ptr);
      i = static_cast<size_t>(ptr - reinterpret_cast<const unsigned char*>(bytes));
      while (i < length && bytes[i] != ' ' && bytes[i] != '\t' && bytes[i] != '\r') {
        ptr = reinterpret_cast<const unsigned char*>(bytes + i);
        const uint32_t cp = utf8NextCodepoint(&ptr);
        if (!utf8IsHangul(previous) && !utf8IsHangul(cp) && (utf8IsCjkBreakable(previous) || utf8IsCjkBreakable(cp)) &&
            !utf8IsCombiningMark(cp)) {
          break;
        }
        previous = cp;
        i = static_cast<size_t>(ptr - reinterpret_cast<const unsigned char*>(bytes));
      }
      words.emplace_back(bytes + start, i - start);
      styles.push_back(EpdFontFamily::REGULAR);
      ranges.push_back({static_cast<uint32_t>(offset + start), static_cast<uint32_t>(offset + i)});
    }
    style.isRtl = BidiUtils::detectParagraphLevel(bytes) == 1;
    const bool reordered = BidiUtils::computeVisualWordOrder(words, style.isRtl, visualOrder);
    int x = 0;
    char gapBuf[64];
    for (size_t n = 0; n < words.size(); ++n) {
      const size_t index = reordered ? visualOrder[n] : n;
      if (n > 0) {
        const size_t previous = reordered ? visualOrder[n - 1] : n - 1;
        const size_t left = std::min(previous, index);
        const size_t right = std::max(previous, index);
        if (right == left + 1) {
          const size_t gapStart = ranges[left].end - offset;
          const size_t gapLen = ranges[right].start - ranges[left].end;
          if (gapLen > 0 && gapLen < sizeof(gapBuf)) {
            std::memcpy(gapBuf, bytes + gapStart, gapLen);
            gapBuf[gapLen] = '\0';
            x += renderer.getTextAdvanceX(fontId, gapBuf, EpdFontFamily::REGULAR);
          } else {
            x += renderer.getSpaceWidth(fontId, EpdFontFamily::REGULAR);
          }
        } else {
          x += renderer.getSpaceWidth(fontId, EpdFontFamily::REGULAR);
        }
      }
      positions.push_back(static_cast<int16_t>(x));
      x += renderer.getTextAdvanceX(fontId, words[index].c_str(), EpdFontFamily::REGULAR);
    }
    if (reordered) {
      visualWords.clear();
      visualRanges.clear();
      for (const auto index : visualOrder) {
        visualWords.push_back(std::move(words[index]));
        visualRanges.push_back(ranges[index]);
      }
      words.swap(visualWords);
      ranges.swap(visualRanges);
    }
  }

  std::unique_ptr<TextBlock> pack() const {
    return makeUniqueNoThrow<TextBlock>(words, positions, styles, std::vector<uint8_t>{}, std::vector<uint16_t>{},
                                        style, std::vector<std::string>{}, std::vector<TextBlock::LinkSpan>{}, ranges);
  }
};

std::string formatArticleMeta(const instapaper::Article& article) {
  std::string out;
  if (!article.domain.empty()) {
    out += article.domain;
  }
  if (article.savedAt > 0) {
    static constexpr const char* kMonths[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                                "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    const time_t when = static_cast<time_t>(article.savedAt);
    struct tm saved{};
    localtime_r(&when, &saved);
    if (saved.tm_mon >= 0 && saved.tm_mon < 12 && saved.tm_mday >= 1 && saved.tm_mday <= 31) {
      if (!out.empty()) out += " | ";
      out += kMonths[saved.tm_mon];
      out += ' ';
      out += std::to_string(saved.tm_mday);
      const int64_t nowEpoch = static_cast<int64_t>(std::time(nullptr));
      bool showYear = true;
      if (clockfloor::trusted(nowEpoch)) {
        const time_t nowTime = static_cast<time_t>(nowEpoch);
        struct tm nowTm{};
        localtime_r(&nowTime, &nowTm);
        showYear = saved.tm_year != nowTm.tm_year;
      }
      if (showYear) {
        out += ", ";
        out += std::to_string(saved.tm_year + 1900);
      }
    }
  }
  if (article.minutes > 0) {
    if (!out.empty()) out += " | ";
    out += std::to_string(static_cast<unsigned>(article.minutes));
    out += " min";
  }
  return out;
}

}  // namespace

std::unique_ptr<Activity> InstapaperActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<InstapaperActivity>(renderer, mappedInput);
}

// A clock earlier than this firmware's build has never been set, or was set
// wrong: a reading position stamped there would either be dropped by the bridge
// or, worse, believed by Instapaper. 0 is "no time".
uint32_t InstapaperActivity::nowOrZero() {
  const int64_t now = static_cast<int64_t>(std::time(nullptr));
  return clockfloor::trusted(now) ? static_cast<uint32_t>(now) : 0u;
}

// --- Lifecycle -----------------------------------------------------------

void InstapaperActivity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);

  library_.load();
  library_.loadBridgeState(bridge_);
  rowsFitted_ = false;
  // Opens on the queue, offline. Everything the reader already has is
  // readable with no radio at all, which is the point of a read-later app: a
  // train, a plane, and no network is the normal case rather than the failure.
  phase_ = Phase::Queue;
  LOG_INF("INSTA", "opened: %d articles, %s", static_cast<int>(library_.articles().size()),
          bridge_.paired ? "paired" : "not paired");
  const int64_t resumeId = library_.loadResumeId();
  if (resumeId > 0) {
    const instapaper::Article* resumeArticle = library_.find(resumeId);
    if (resumeArticle != nullptr && !resumeArticle->archivePending && resumeArticle->renderable &&
        library_.hasArticle(resumeId)) {
      LOG_INF("INSTA", "resuming article %lld", static_cast<long long>(resumeId));
      openArticle(resumeId, /*persistResume=*/false);
      return;
    }
    library_.saveResumeId(0);
  }
  // Without this the app enters, loads its queue, logs that it did, and draws
  // NOTHING: the panel keeps showing the shelf it was opened from. Nothing in
  // a build or a log says so -- the log line above is what made it look like
  // the app had run. See docs/building-apps.md.
  requestUpdate();
}

void InstapaperActivity::onExit() {
  if (phase_ == Phase::Reading && openId_ != 0) {
    saveProgress(/*writeToCard=*/true);
    flushReadingSession();
  } else if (progressDirtyOnCard_) {
    flushProgressToCard();
  }
  if (auto* fcm = renderer.getFontCacheManager()) {
    fcm->releaseSdFontCaches();
  }
  restorePortraitOrientation();
  Activity::onExit();
  // The radio has to come down before the activity does. Not ours to put down
  // if Developer Mode brought it up: silentRestart() reboots, and doing that
  // every time this app exits while dev mode is on is indistinguishable from a
  // crash.
  if (WiFi.getMode() != WIFI_MODE_NULL && !devmode::holdsRadio()) {
    WiFi.disconnect(false);
    delay(30);
    silentRestart();
  }
}

void InstapaperActivity::prepareForSleep() {
  if (phase_ == Phase::Reading && openId_ != 0) {
    saveProgress(/*writeToCard=*/true);
    flushReadingSession();
  } else if (progressDirtyOnCard_) {
    flushProgressToCard();
  }
}

bool InstapaperActivity::handleForcedRefresh() {
  if (phase_ != Phase::Reading) return false;
  pagesUntilFullRefresh_ = 1;
  requestUpdate();
  return true;
}

// --- Scheduling the slow parts -------------------------------------------

void InstapaperActivity::request(const Step next, const char* busyMessage) {
  {
    RenderLock lock(*this);
    phase_ = Phase::Busy;
    busyMessage_ = busyMessage;
    if (next != Step::Download && next != Step::JoinWifi) {
      busyDetail_[0] = '\0';
    }
    step_ = next;
  }
  // Paint the busy screen now. The work happens on the next loop pass, so the
  // panel is never blank while the radio works.
  requestUpdate();
}

void InstapaperActivity::releaseQueueMemory() {
  RenderLock lock(*this);
  rows_.clear();
  rows_.shrink_to_fit();
  rowIds_.clear();
  rowIds_.shrink_to_fit();
  rowLabels_.clear();
  rowLabels_.shrink_to_fit();
  rowLabelFitted_.clear();
  rowLabelFitted_.shrink_to_fit();
  rowSubtitles_.clear();
  rowSubtitles_.shrink_to_fit();
  rowValues_.clear();
  rowValues_.shrink_to_fit();
  fittedTitleWidth_ = 0;
  rowsFitted_ = false;
  library_.unload();
  if (auto* fcm = renderer.getFontCacheManager()) {
    fcm->releaseSdFontCaches();
    fcm->clearCache();
  }
}

void InstapaperActivity::launchWifiPicker(const bool autoConnect) {
  // No step until the picker answers: its push can wait a few passes for the
  // Bluetooth page turner to let go of the radio, and loop() runs meanwhile.
  step_ = Step::None;
  WiFi.mode(WIFI_STA);
  startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput, autoConnect),
                         [this](const ActivityResult& result) { onWifiChosen(!result.isCancelled); });
}

void InstapaperActivity::needNetwork(const Step next, const char* busyMessage) {
  if (next == Step::SyncStart) {
    syncCycle_ = 0;
    totalDownloaded_ = 0;
    totalArchived_ = 0;
    totalSentPositions_ = 0;
    downloadFailures_ = 0;
    lastFailed_ = 0;
    lastWithheld_ = 0;
    lastQueueCount_ = 0;
  }
  // Reclaim BLE radio (~47 KB internal DRAM), queue strings, index rows, and
  // SD/TTF font caches BEFORE bringing up Wi-Fi or opening TLS. On a 100+
  // article queue those hold ~50-60 KB of internal DRAM that esp_wifi_start()/
  // lwIP need when the radio starts cold.
  bleturner::stopNow(2000);
  releaseQueueMemory();
  if (WiFi.status() == WL_CONNECTED) {
    request(next, busyMessage);
    return;
  }
  afterWifiStep_ = next;
  afterWifiMessage_ = busyMessage;

  // Try joining a saved Wi-Fi network silently (last connected first, then any
  // visible saved network by signal strength) without flashing the full picker.
  // Fall back to the picker only if nothing is saved or no saved network joins.
  if (!devmode::holdsRadio()) {
    WIFI_STORE.loadFromFile();
    if (WIFI_STORE.getCredentialCount() > 0) {
      std::optional<WifiCredential> cred;
      const std::string lastSsid = WIFI_STORE.getLastConnectedSsid();
      if (!lastSsid.empty()) cred = WIFI_STORE.findCredential(lastSsid);
      if (!cred.has_value() && WIFI_STORE.getCredentialCount() == 1) cred = WIFI_STORE.getCredentialAt(0);
      if (cred.has_value()) {
        std::snprintf(busyDetail_, sizeof(busyDetail_), "%s", cred->ssid.c_str());
      } else {
        busyDetail_[0] = '\0';
      }
      request(Step::JoinWifi, "CONNECTING");
      return;
    }
  }
  launchWifiPicker(/*autoConnect=*/true);
}

bool InstapaperActivity::doJoinWifi() {
#if !defined(FREEINK_NET_WOLFSSL)
  request(afterWifiStep_, afterWifiMessage_);
  return true;
#else
  WIFI_STORE.loadFromFile();
  const size_t savedCount = WIFI_STORE.getCredentialCount();
  if (savedCount == 0) {
    launchWifiPicker(/*autoConnect=*/false);
    return false;
  }

  // Stand Developer Mode down for the join so DevMode::update() cannot race
  // our WiFi.begin() when dev mode is enabled but still backing off. RAII keeps
  // pause/resume strictly 1:1 across every early return.
  struct DevModeYield {
    DevModeYield() { devmode::pause(); }
    ~DevModeYield() { devmode::resume(); }
  };

  enum class JoinOutcome : uint8_t { Connected, Failed, Cancelled };

  {
    DevModeYield devModeYield;

    LOG_INF("INSTA", "silently joining saved Wi-Fi (saved=%u, dram=%u maxblk=%u)", static_cast<unsigned>(savedCount),
            static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
            static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)));
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    // Match WifiSelectionActivity::attemptConnection() so multi-AP/mesh routers
    // pick the strongest BSSID instead of the first channel hit.
    WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
    WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
    uint8_t mac[6] = {};
    if (esp_read_mac(mac, ESP_MAC_WIFI_STA) == ESP_OK) {
      char hostname[sizeof("CrossPlay-") + 12];
      std::snprintf(hostname, sizeof(hostname), "CrossPlay-%02X%02X%02X%02X%02X%02X", mac[0], mac[1], mac[2], mac[3],
                    mac[4], mac[5]);
      WiFi.setHostname(hostname);
    }

    const auto setDetail = [&](const char* detail) {
      bool changed = false;
      {
        RenderLock lock(*this);
        if (std::strncmp(busyDetail_, detail, sizeof(busyDetail_) - 1) != 0) {
          std::snprintf(busyDetail_, sizeof(busyDetail_), "%s", detail);
          changed = true;
        }
      }
      if (changed) requestUpdate(true);
    };

    const auto tryCredential = [&](const WifiCredential& cred, const unsigned long timeoutMs) -> JoinOutcome {
      setDetail(cred.ssid.c_str());
      // Radio off, not just disconnected: only a restart clears the last
      // network's failure, which would otherwise be read as this one's.
      WiFi.disconnect(true, true);
      delay(100);
      WiFi.begin(cred.ssid.c_str(), cred.password.empty() ? nullptr : cred.password.c_str());

      const unsigned long attemptStart = millis();
      const unsigned long deadline = attemptStart + timeoutMs;
      while (static_cast<long>(deadline - millis()) > 0) {
        const wl_status_t status = WiFi.status();
        if (status == WL_CONNECTED) {
          // Wait for DHCP IP assignment and a brief settle before opening TLS so
          // the first POST right after a cold association does not drop on DNS/ARP.
          const unsigned long ipDeadline = millis() + 2000;
          while (WiFi.localIP() == IPAddress(0, 0, 0, 0) && static_cast<long>(ipDeadline - millis()) > 0) {
            mappedInput.update();
            if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
              WiFi.disconnect(true);
              WiFi.mode(WIFI_OFF);
              showQueue();
              return JoinOutcome::Cancelled;
            }
            delay(50);
          }
          delay(300);
          LOG_INF("INSTA", "joined '%s' (rssi=%d)", cred.ssid.c_str(), static_cast<int>(WiFi.RSSI()));
          if (halClock.isAvailable() &&
              (!SETTINGS.clockHasBeenSynced || !clockfloor::trusted(static_cast<int64_t>(std::time(nullptr))))) {
            if (halClock.syncFromNTP()) {
              SETTINGS.clockHasBeenSynced = 1;
              SETTINGS.saveToFile();
            }
          }
          trustedtime::startSync();
          WIFI_STORE.setLastConnectedSsid(cred.ssid);
          return JoinOutcome::Connected;
        }
        // Fail fast when the AP is absent or rejected credentials instead of
        // burning the whole timeout before trying other visible saved networks.
        if (millis() - attemptStart >= 500 && (status == WL_NO_SSID_AVAIL || status == WL_CONNECT_FAILED)) {
          LOG_INF("INSTA", "saved Wi-Fi '%s' failed fast (status=%d)", cred.ssid.c_str(), static_cast<int>(status));
          return JoinOutcome::Failed;
        }
        mappedInput.update();
        if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
          WiFi.disconnect(true);
          WiFi.mode(WIFI_OFF);
          showQueue();
          return JoinOutcome::Cancelled;
        }
        delay(80);
      }

      LOG_INF("INSTA", "saved Wi-Fi '%s' timed out (status=%d)", cred.ssid.c_str(), static_cast<int>(WiFi.status()));
      return JoinOutcome::Failed;
    };

    std::vector<std::string> attempted;
    attempted.reserve(savedCount);
    const auto alreadyTried = [&](const std::string& ssid) {
      return std::find(attempted.begin(), attempted.end(), ssid) != attempted.end();
    };

    // 1. Try the last connected network (or sole saved credential) directly for
    // speed and hidden-SSID support.
    std::optional<WifiCredential> primary;
    const std::string lastSsid = WIFI_STORE.getLastConnectedSsid();
    if (!lastSsid.empty()) primary = WIFI_STORE.findCredential(lastSsid);
    if (!primary.has_value() && savedCount == 1) primary = WIFI_STORE.getCredentialAt(0);
    if (primary.has_value()) {
      attempted.push_back(primary->ssid);
      const unsigned long timeoutMs = savedCount > 1 ? 10000 : 15000;
      const JoinOutcome outcome = tryCredential(*primary, timeoutMs);
      if (outcome == JoinOutcome::Connected) {
        request(afterWifiStep_, afterWifiMessage_);
        return true;
      }
      if (outcome == JoinOutcome::Cancelled) return false;
    }

    // 2. If other saved networks exist, scan and try every visible saved
    // network in strongest-RSSI order (matching WifiSelectionActivity's
    // auto-connect so away-from-home syncs still connect automatically).
    if (savedCount > attempted.size()) {
      setDetail("");
      WiFi.disconnect(false);
      delay(100);
      WiFi.scanNetworks(/*async=*/true);

      const unsigned long scanDeadline = millis() + 8000;
      int16_t scanCount = WIFI_SCAN_RUNNING;
      while (static_cast<long>(scanDeadline - millis()) > 0) {
        scanCount = WiFi.scanComplete();
        if (scanCount != WIFI_SCAN_RUNNING) break;
        mappedInput.update();
        if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
          WiFi.scanDelete();
          WiFi.disconnect(true);
          WiFi.mode(WIFI_OFF);
          showQueue();
          return false;
        }
        delay(80);
      }

      struct Candidate {
        std::string ssid;
        int32_t rssi;
      };
      std::vector<Candidate> candidates;
      if (scanCount > 0) {
        for (int i = 0; i < scanCount; ++i) {
          char ssidBuf[33];
          strlcpy(ssidBuf, WiFi.SSID(i).c_str(), sizeof(ssidBuf));
          if (ssidBuf[0] == '\0') continue;
          const std::string ssid(ssidBuf);
          if (alreadyTried(ssid) || !WIFI_STORE.hasSavedCredential(ssid)) continue;
          const int32_t rssi = WiFi.RSSI(i);
          auto it =
              std::find_if(candidates.begin(), candidates.end(), [&](const Candidate& c) { return c.ssid == ssid; });
          if (it == candidates.end()) {
            candidates.push_back(Candidate{ssid, rssi});
          } else if (rssi > it->rssi) {
            it->rssi = rssi;
          }
        }
        std::sort(candidates.begin(), candidates.end(),
                  [](const Candidate& a, const Candidate& b) { return a.rssi > b.rssi; });
      }
      WiFi.scanDelete();

      for (const Candidate& c : candidates) {
        const auto cred = WIFI_STORE.findCredential(c.ssid);
        if (!cred.has_value()) continue;
        attempted.push_back(cred->ssid);
        const JoinOutcome outcome = tryCredential(*cred, 10000);
        if (outcome == JoinOutcome::Connected) {
          request(afterWifiStep_, afterWifiMessage_);
          return true;
        }
        if (outcome == JoinOutcome::Cancelled) return false;
      }
    }

    LOG_INF("INSTA", "no saved Wi-Fi reachable; opening picker");
    WiFi.disconnect(false);
    delay(100);
  }
  busyDetail_[0] = '\0';
  // Every visible saved network has already been tried above, so open straight
  // into the scanned network list instead of retrying them again.
  launchWifiPicker(/*autoConnect=*/false);
  return false;
#endif
}

void InstapaperActivity::onWifiChosen(const bool connected) {
  if (!connected) {
    // They backed out of the picker, so they did not want to sync. The queue
    // still works, which is why this returns there rather than leaving.
    step_ = Step::None;
    showQueue();
    return;
  }
  request(afterWifiStep_, afterWifiMessage_);
}

void InstapaperActivity::applyReaderOrientation() { ReaderUtils::applyOrientation(renderer, SETTINGS.orientation); }

void InstapaperActivity::restorePortraitOrientation() { renderer.setOrientation(GfxRenderer::Orientation::Portrait); }

void InstapaperActivity::showQueue() {
  {
    // Scoped, and the repaint is outside it: that is the shape every other
    // caller in this fork uses, and holding a render lock across the call that
    // asks for a render is not a shape worth being the exception to.
    RenderLock lock(*this);
    restorePortraitOrientation();
    phase_ = Phase::Queue;
    rowsFitted_ = false;
  }
  requestUpdate();
}

void InstapaperActivity::showNotice(const char* headline, std::string message, const bool unreadable) {
  {
    RenderLock lock(*this);
    noticeHeadline_ = headline;
    noticeMessage_ = std::move(message);
    noticeUnreadable_ = unreadable;
    phase_ = Phase::Notice;
  }
  requestUpdate();
}

void InstapaperActivity::showDisconnectConfirm() {
  {
    RenderLock lock(*this);
    phase_ = Phase::DisconnectConfirm;
  }
  requestUpdate();
}

// Busy screen, painted immediately, for a caller that is about to block on a
// socket in this same call stack. requestUpdate(true) notifies the render task
// now; the default defers to a flag ActivityManager::loop() consumes at a tail
// it cannot reach until the blocking call returns, so nothing would repaint at
// all. The frame RACES the socket rather than being guaranteed ahead of it --
// rendering is milliseconds and a network call is seconds, so it wins in
// practice, and losing means the message is late rather than absent.
//
// request() above defers on purpose: its work happens on the NEXT loop pass, so
// that tail IS reached. This is for the callers that block inline. Card #306.
//
// A helper because there are TWO of these on the same TLS client one switch
// branch apart, and the first fix landed only on the one in front of me. See
// fix-the-twin-too.
void InstapaperActivity::paintBusyNow(const char* headline) {
  {
    RenderLock lock(*this);
    phase_ = Phase::Busy;
    busyMessage_ = headline;
    // Only the download step writes this, and nothing else cleared it, so a
    // busy screen could carry "3 of 5" left over from a previous download.
    busyDetail_[0] = '\0';
    step_ = Step::None;
  }
  requestUpdate(true);
}

void InstapaperActivity::performDisconnect() {
  // pairAbandon() below is a TLS round trip on a blocking socket, and this
  // function had no busy state of any kind: the panel held the DISCONNECT
  // confirm -- the question the reader had just answered -- for the length of
  // a handshake, which reads as the wipe having hung half way.
  paintBusyNow("DISCONNECTING");

  // Best-effort server revoke, and only if the radio is already up. Possession
  // of the device token is the whole authorization -- POST /api/pair/abandon
  // resolves it to a uid and revokes it with no session -- so this hands the
  // LIVE token, not a pairing pollToken. (The endpoint's docstring says it
  // revokes "the registration poll() created before the human confirmed"; the
  // code revokes any device token it can resolve, which is what this wants.)
  // Not worth summoning the Wi-Fi picker for: the token is erased locally a line
  // below so this reader can never use it again either way, and the account page
  // at read.ma-r-s.com/devices revokes it server-side whenever this could not.
  if (!bridge_.token.empty() && WiFi.status() == WL_CONNECTED) {
    sync_.pairAbandon("", bridge_.token);
  }
  // The card, not just RAM. The token, the index and every downloaded article
  // are removed from storage here, so a wake -- which is a chip reset -- returns
  // to a reader that never paired rather than to a half-erased one. See
  // state-lives-in-ram-until-you-back-out.
  library_.wipeAccount();
  bridge_ = instapaper::BridgeState{};
  undoArchiveId_ = 0;
  topIndex_ = 0;
  LOG_INF("INSTA", "account disconnected; pairing and articles wiped");
  showQueue();
}

// --- The loop ------------------------------------------------------------

void InstapaperActivity::loop() {
  // The deferred step, one pass after the screen that announces it. Taken
  // before anything else so a queued step cannot be starved by input.
  if (step_ != Step::None && phase_ == Phase::Busy) {
    const Step what = step_;
    step_ = Step::None;
    bool ok = true;
    switch (what) {
      case Step::JoinWifi:
        ok = doJoinWifi();
        break;
      case Step::PairStart:
        ok = doPairStart();
        break;
      case Step::PairPoll:
        ok = doPairPoll();
        break;
      case Step::SyncStart:
        ok = doSyncStart();
        break;
      case Step::SyncPoll:
        ok = doSyncPoll();
        break;
      case Step::Download:
        ok = doDownload();
        break;
      case Step::None:
        break;
    }
    (void)ok;
    requestUpdate();
    return;
  }

  // Flush debounced reading-position writes once the reader pauses turning
  // pages, so rapid tapping never stalls on SD card I/O.
  if (progressDirtyOnCard_ && static_cast<long>(millis() - progressSaveAtMs_) >= 0) {
    flushProgressToCard();
  }

  // Back is read BEFORE the pairing poll, because that poll sleeps: checking
  // it afterwards would make walking away from the QR take up to a poll
  // interval to answer, which on a screen people stare at reads as a hang.
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    switch (phase_) {
      case Phase::Reading:
        if (readerOverlayOpen_) {
          readerOverlayOpen_ = false;
          requestUpdate();
        } else {
          closeArticle();
        }
        break;
      case Phase::Pairing:
      case Phase::PairConfirm:
        // Walking away from a pairing is worth telling the bridge about: the
        // code stops being claimable, and a registration the confirm screen
        // declined is revoked rather than left as a device nobody holds.
        //
        // Painted first for the same reason performDisconnect() is: the same
        // blocking TLS call on the same client, one switch branch away, and
        // without it the QR code sits frozen on the glass through the
        // handshake. #306, and fix-the-twin-too.
        paintBusyNow("CANCELLING");
        sync_.pairAbandon(pollToken_, pendingToken_);
        pollToken_.clear();
        pendingToken_.clear();
        pairCode_.clear();
        showQueue();
        break;
      case Phase::Notice:
      case Phase::Busy:
        showQueue();
        break;
      case Phase::DisconnectConfirm:
        // Back is the safe answer to "disconnect?": it keeps the account and
        // the reading list, exactly like KEEP IT.
        showQueue();
        break;
      case Phase::Queue:
        shelf::leave(renderer, mappedInput);
        break;
    }
    return;
  }

  // Pairing polls on its own screen rather than on the busy one: the QR has to
  // stay on the panel the whole time somebody is scanning it.
  //
  // Repainted only when the poll CHANGED something, and that is the important
  // half twice over. Repainting every interval would flash a QR code on e-ink
  // once a second; and the first version repainted only on failure, so the
  // confirm screen -- the one screen this whole handshake exists to show --
  // was reached and never drawn.
  if (phase_ == Phase::Pairing && !pollToken_.empty()) {
    delay(kPollIntervalMs);
    const Phase before = phase_;
    doPairPoll();
    if (phase_ != before) requestUpdate();
    return;
  }

  // Reader input: honor CrossPoint reader controls (page keys, tilt, BLE,
  // home/power shortcuts, long-press word selection, and touch gestures).
  if (phase_ == Phase::Reading) {
    if (showStatusMessage_ && (millis() - statusMessageAtMs_) >= ReaderUtils::BOOKMARK_MESSAGE_DURATION_MS) {
      showStatusMessage_ = false;
      requestUpdate();
    }

    switch (mappedInput.homeButtonAction()) {
      case HomeButtonAction::ReaderMenu:
        readerOverlayOpen_ = !readerOverlayOpen_;
        requestUpdate();
        return;
      case HomeButtonAction::Dictionary:
        readerOverlayOpen_ = false;
        startSelection(-1, -1, ClipSelectionActivity::Mode::Lookup);
        return;
      case HomeButtonAction::CreateClipping:
        readerOverlayOpen_ = false;
        startSelection(-1, -1, ClipSelectionActivity::Mode::Clip);
        return;
      default:
        break;
    }

    if (mappedInput.wasPowerSingleClick() && !mappedInput.wasReleased(MappedInputManager::Button::Down)) {
      if (SETTINGS.shortPwrBtn == CrossPointSettings::SHORT_PWRBTN::CREATE_CLIPPING) {
        readerOverlayOpen_ = false;
        startSelection(-1, -1, ClipSelectionActivity::Mode::Clip);
        return;
      }
      if (SETTINGS.shortPwrBtn == CrossPointSettings::SHORT_PWRBTN::PWR_READER_MENU) {
        readerOverlayOpen_ = !readerOverlayOpen_;
        requestUpdate();
        return;
      }
    }

    const auto [prevTriggered, nextTriggered, fromTilt] = ReaderUtils::detectPageTurn(mappedInput);
    if (prevTriggered || nextTriggered) {
      if (!fromTilt && SETTINGS.longPressButtonBehavior == CrossPointSettings::ORIENTATION_CHANGE &&
          mappedInput.getHeldTime() >= ReaderUtils::SKIP_HOLD_MS) {
        cycleReaderOrientation(!nextTriggered);
        return;
      }
      readerOverlayOpen_ = false;
      turnPage(nextTriggered ? 1 : -1);
      return;
    }

    int longPressX = 0;
    int longPressY = 0;
    const bool settled = !everShown_ || millis() - phaseShownAtMs_ >= kSettleMs;
    if (!readerOverlayOpen_ && settled && mappedInput.wasScreenLongPress(longPressX, longPressY) &&
        longPressX >= readerBodyRect_.x && longPressX < readerBodyRect_.right() && longPressY >= readerBodyRect_.y &&
        longPressY < readerBodyRect_.bottom()) {
      startSelection(longPressX, longPressY, ClipSelectionActivity::Mode::Clip);
      return;
    }

    if (mappedInput.hasTouch() &&
        (mappedInput.wasMenuGesture() ||
         (SETTINGS.showReaderMenu == CrossPointSettings::READER_MENU_SWIPE_UP && mappedInput.wasReaderMenuSwipeUp()))) {
      readerOverlayOpen_ = !readerOverlayOpen_;
      requestUpdate();
      return;
    }

    // Vertical swipes turn pages, matching Wikipedia and Hacker News;
    // horizontal swipes are left alone so the left-edge Back gesture stays the
    // single definition of Back across apps_local.
    if (SETTINGS.touchReaderControls) {
      const auto swipe = mappedInput.wasSwipe();
      if (swipe == MappedInputManager::SwipeDir::Up && ReaderUtils::gestureAllowsSwipe(SETTINGS.pageTurnGesture)) {
        readerOverlayOpen_ = false;
        turnPage(1);
        return;
      }
      if (swipe == MappedInputManager::SwipeDir::Down &&
          ReaderUtils::gestureAllowsSwipe(SETTINGS.previousPageGesture)) {
        readerOverlayOpen_ = false;
        turnPage(-1);
        return;
      }
    }
  }

  // The two side keys and vertical swipes PAGE the queue (Up = next, Down =
  // prev, matching Hacker News, RSS, and the Shelf; horizontal swipes are left
  // alone so the left-edge Back gesture stays consistent). The side keys are
  // the device's only physical buttons; a row cursor would need Confirm, which
  // is an unassigned pin on the X4 Pro and never fires. See docs/buttons.md.
  if (phase_ == Phase::Queue && !rows_.empty()) {
    const MappedInputManager::SwipeDir swipe = mappedInput.wasSwipe();
    const bool swipeNext = swipe == MappedInputManager::SwipeDir::Up;
    const bool swipePrev = swipe == MappedInputManager::SwipeDir::Down;
    const bool next = mappedInput.wasReleased(MappedInputManager::Button::Down) || swipeNext;
    const bool prev = mappedInput.wasReleased(MappedInputManager::Button::Up) || swipePrev;
    if (next || prev) {
      const int count = static_cast<int>(rows_.size());
      const int perPage = visibleRows_;
      if (perPage > 0) {
        const int pages = (count + perPage - 1) / perPage;
        if (pages > 1) {
          const int page = topIndex_ / perPage;
          // Wraps: a page key or swipe that stops working at the last page
          // reads as broken.
          topIndex_ = ((page + (next ? 1 : pages - 1)) % pages) * perPage;
          requestUpdate();
        }
      }
      return;
    }
  }

  int tapX = 0;
  int tapY = 0;
  if (!mappedInput.wasScreenTapped(tapX, tapY) || !interactionsReady_) return;

  // A tap that arrives within kSettleMs of this screen appearing is answering
  // the PREVIOUS screen -- see the note beside kSettleMs. Dropped rather than
  // queued: re-routing it once the window closes would still act on something
  // the user had not read.
  if (everShown_ && millis() - phaseShownAtMs_ < kSettleMs) return;

  fui::InputSnapshot input;
  input.touchReleased = true;
  input.touchX = static_cast<int16_t>(tapX);
  input.touchY = static_cast<int16_t>(tapY);
  const fui::ActionEvent event = interactions_.route(input);

  switch (event.action) {
    case instapaperui::ActionOpenArticle:
      if (event.value >= 0 && event.value < static_cast<int>(rowIds_.size())) {
        openArticle(rowIds_[static_cast<size_t>(event.value)]);
      }
      break;
    case instapaperui::ActionSync:
      if (bridge_.paired) {
        needNetwork(Step::SyncStart, "SYNCING");
      } else {
        needNetwork(Step::PairStart, "GETTING A CODE");
      }
      break;
    case instapaperui::ActionPagePrev:
      turnPage(-1);
      break;
    case instapaperui::ActionPageNext:
      turnPage(1);
      break;
    case instapaperui::ActionArchive:
      readerOverlayOpen_ = false;
      archiveCurrent();
      break;
    case instapaperui::ActionArchiveNext:
      readerOverlayOpen_ = false;
      archiveAndNext();
      break;
    case instapaperui::ActionArchiveRow:
      if (event.value >= 0 && event.value < static_cast<int>(rowIds_.size())) {
        archiveById(rowIds_[static_cast<size_t>(event.value)]);
      }
      break;
    case instapaperui::ActionToggleSort:
      bridge_.oldestFirst = !bridge_.oldestFirst;
      library_.saveBridgeState(bridge_);
      topIndex_ = 0;
      rowsFitted_ = false;
      requestUpdate();
      break;
    case instapaperui::ActionCloseReader:
      readerOverlayOpen_ = false;
      closeArticle();
      break;
    case instapaperui::ActionUndoArchive:
      undoArchive();
      break;
    case instapaperui::ActionPairConfirm:
      if (!pendingToken_.empty()) {
        bridge_.paired = true;
        bridge_.token = pendingToken_;
        // Kept so the account can be named on the disconnect confirm. This is
        // the one moment the device learns it; it is otherwise never shown.
        bridge_.user = pendingUser_;
        library_.saveBridgeState(bridge_);
        pendingToken_.clear();
        pollToken_.clear();
        LOG_INF("INSTA", "paired");
        needNetwork(Step::SyncStart, "SYNCING");
      }
      break;
    case instapaperui::ActionNotice:
      showQueue();
      break;
    case instapaperui::ActionAccount:
      // Opens the confirm. Destroys nothing: the wipe is a second, deliberate
      // press on the confirm's marked control.
      showDisconnectConfirm();
      break;
    case instapaperui::ActionDisconnect:
      performDisconnect();
      break;
    case instapaperui::ActionDisconnectCancel:
      showQueue();
      break;
    default:
      if (phase_ == Phase::Reading) {
        if (readerOverlayOpen_) {
          readerOverlayOpen_ = false;
          requestUpdate();
        } else {
          const int w = renderer.getScreenWidth();
          const int h = renderer.getScreenHeight();
          const bool inCenter = tapX >= w / 3 && tapX < (w * 2) / 3 && tapY >= h / 3 && tapY < (h * 2) / 3;
          if (inCenter && SETTINGS.showReaderMenu == CrossPointSettings::READER_MENU_TAP) {
            readerOverlayOpen_ = true;
            requestUpdate();
          } else if (SETTINGS.touchReaderControls) {
            const bool nextTaps = ReaderUtils::gestureAllowsTap(SETTINGS.pageTurnGesture);
            const bool prevTaps = ReaderUtils::gestureAllowsTap(SETTINGS.previousPageGesture);
            if (nextTaps || prevTaps) {
              const bool inverted = SETTINGS.pageTurnGesture == CrossPointSettings::INVERTED_TAP ||
                                    SETTINGS.previousPageGesture == CrossPointSettings::INVERTED_TAP;
              const bool nextZone = inverted ? tapX < (w * 2) / 3 : tapX >= w / 3;
              const bool goNext = nextTaps && (!prevTaps || nextZone);
              const bool goPrev = prevTaps && (!nextTaps || !nextZone);
              if (goNext)
                turnPage(1);
              else if (goPrev)
                turnPage(-1);
            }
          }
        }
      }
      break;
  }
}

// --- Pairing -------------------------------------------------------------

bool InstapaperActivity::doPairStart() {
  instapaper::Sync::PairStart start;
  std::string message;
  if (!sync_.pairStart(start, message)) {
    showNotice("NO LUCK", message);
    return false;
  }
  RenderLock lock(*this);
  pairCode_ = start.code;
  pollToken_ = start.pollToken;
  phase_ = Phase::Pairing;
  return true;
}

bool InstapaperActivity::doPairPoll() {
  std::string username;
  std::string token;
  std::string message;
  const int result = sync_.pairPoll(pollToken_, username, token, message);
  if (result == 0) return true;  // still pending; the QR stays up
  if (result < 0) {
    pollToken_.clear();
    showNotice("THAT CODE IS GONE", message.empty() ? "Ask for a fresh one." : message);
    return false;
  }
  // Delivered. Nothing is stored until a button on THIS device is pressed:
  // that is what stops a phished QR pairing a stranger's account to a reader
  // its owner never touched, and what makes a shoulder-surfed code visible.
  RenderLock lock(*this);
  pendingToken_ = token;
  pendingUser_ = username;
  phase_ = Phase::PairConfirm;
  return true;
}

// --- Syncing -------------------------------------------------------------

bool InstapaperActivity::doSyncStart() {
  // Per sync, not per poll: a miss left over from a previous attempt would
  // spend this one's tolerance before it had lost anything.
  pollMissedSinceMs_ = 0;
  // Release rendered queue strings and font caches under RenderLock while Busy
  // is on screen so internal DRAM stays as free as possible for Wi-Fi/TCP
  // sockets; finishSync() rebuilds them via rowsFitted_ = false.
  releaseQueueMemory();
  if (!library_.load()) {
    showSyncFailure("The card could not be read. Try syncing again.");
    return false;
  }
  std::vector<int64_t> archive;
  for (const instapaper::Article& a : library_.articles()) {
    if (a.archivePending) archive.push_back(a.id);
  }

  // Only the rows whose text is really on the card: claiming one whose file
  // is missing suppresses it at Instapaper and deadlocks its download. See
  // composeHave in InstapaperIndex.h.
  std::vector<instapaper::Article> have = instapaper::composeHave(library_.articles(), library_.presentIds());

  // A clock that has never been set must not stamp a reading position. The
  // index keeps the progress either way -- it is only the timestamp that is
  // withheld, and without one the bridge leaves Instapaper's own value alone.
  if (nowOrZero() == 0) {
    for (instapaper::Article& a : have) a.progressAt = 0;
  }

  // Counted from `have` rather than from the library, because `have` is what
  // syncStart will actually put on the wire: a device whose clock has never
  // been set had its stamps cleared two lines up, and syncStart carries a
  // position only when it has one.
  sentPositions_ = 0;
  for (instapaper::Article& a : have) {
    if (a.progressDirty && a.progress > 0.0f && a.progressAt > 0) ++sentPositions_;
    // syncStart only sends id, hash, progress, progressAt; drop titles/domains
    // and unload the full library before opening TLS so large queues (100+
    // articles) do not exhaust internal DRAM.
    a.title.clear();
    a.title.shrink_to_fit();
    a.domain.clear();
    a.domain.shrink_to_fit();
    a.sha.clear();
    a.sha.shrink_to_fit();
  }
  toDownload_.clear();
  toDownload_.shrink_to_fit();
  library_.unload();
  {
    RenderLock lock(*this);
    if (auto* fcm = renderer.getFontCacheManager()) {
      fcm->releaseSdFontCaches();
      fcm->clearCache();
    }
  }
  // The intent is on its way up; taking it back locally from here would leave
  // the card and the account disagreeing about an article the service has
  // already been told to archive.
  undoArchiveId_ = 0;

  std::string message;
  if (!sync_.syncStart(bridge_, have, archive, jobId_, message)) {
    if (sync_.unpaired) {
      // The pairing is dead. Clearing it is what stops every future SYNC
      // repeating this same refusal forever.
      bridge_ = instapaper::BridgeState{};
      library_.clearBridgeState();
    }
    showSyncFailure(message);
    return false;
  }
  request(Step::SyncPoll, "SYNCING");
  return true;
}

bool InstapaperActivity::doSyncPoll() {
  std::string message;
  instapaper::SyncSummary summary;
  const std::string status = sync_.syncStatus(bridge_, jobId_, summary, message);
  if (status == "done") {
    // Re-read the index from the card before merging. If the card cannot be
    // read, bail out BEFORE mergeSummary()/saveIndex() so an empty in-memory
    // vector can never overwrite the reader's queue, progress, or pending
    // archives.
    if (!library_.load()) {
      showSyncFailure("The card could not be read, so the list was left untouched. Try syncing again.");
      return false;
    }
    // The whole merge is one pure function, and it decides what to fetch and
    // what to delete. See InstapaperIndex.h.
    const instapaper::MergePlan plan =
        instapaper::mergeSummary(library_.articles(), instapaper::deliveredArticles(summary), summary.deleteIds,
                                 summary.archived, library_.presentIds());
    for (const int64_t id : plan.drop) library_.removeArticle(id);
    // The index is saved BEFORE the downloads, on purpose. A download that
    // fails leaves a row whose text is missing, and the next sync's
    // presentIds() puts it straight back on the download list. The opposite
    // order loses the metadata for anything that did arrive.
    if (!library_.saveIndex()) {
      showSyncFailure("The list could not be saved to the card. Check that the card has free space.");
      return false;
    }

    toDownload_.clear();
    toDownload_.reserve(plan.download.size());
    for (const int64_t id : plan.download) {
      const instapaper::Article* article = library_.find(id);
      if (article == nullptr) continue;
      toDownload_.push_back(PendingDownload{id, article->hash, instapaper::deliveredBytes(summary, id)});
    }
    lastArchived_ = static_cast<int>(summary.archived.size());
    lastFailed_ = summary.failed;
    lastWithheld_ = summary.withheld;
    lastQueueCount_ = library_.articles().size();
    library_.unload();

    downloadIndex_ = 0;
    downloaded_ = 0;
    downloadFailures_ = 0;
    if (toDownload_.empty()) {
      finishSync();
      return true;
    }
    request(Step::Download, "FETCHING ARTICLES");
    return true;
  }
  if (status == "running" || status == "queued") {
    pollMissedSinceMs_ = 0;
    delay(kPollIntervalMs);
    request(Step::SyncPoll, "SYNCING");
    return true;
  }
  // An empty verdict is a request that never reached the bridge -- no answer,
  // no refusal, nothing to show a reader. The job on the other side is not
  // affected by it: it keeps fetching, and its summary is waiting whenever
  // the next poll gets through. A full sync takes fifteen seconds of Wi-Fi
  // over a tunnel, so treating the first lost packet as the end of the sync
  // threw away work that had already succeeded and said NOT SYNCED about it.
  if (status.empty()) {
    // 0 is the sentinel for "getting through", so never store it as a time.
    if (pollMissedSinceMs_ == 0) pollMissedSinceMs_ = millis() | 1u;
    if (millis() - pollMissedSinceMs_ < kPollMissWindowMs) {
      delay(kPollIntervalMs);
      request(Step::SyncPoll, "SYNCING");
      return true;
    }
  }
  if (sync_.unpaired) {
    bridge_ = instapaper::BridgeState{};
    library_.clearBridgeState();
  }
  if (message.empty()) {
    message = status.empty() ? "The reader lost contact with the service. Try syncing again."
                             : "The service stopped answering. Try again.";
  }
  showSyncFailure(message);
  return false;
}

bool InstapaperActivity::doDownload() {
  if (downloadIndex_ >= toDownload_.size()) {
    toDownload_.clear();
    toDownload_.shrink_to_fit();
    finishSync();
    return true;
  }
  const PendingDownload item = toDownload_[downloadIndex_++];
  instapaper::Article stub;
  stub.id = item.id;
  stub.hash = item.hash;
  std::string message;
  const std::string part = library_.partPathFor(item.id);
  if (sync_.downloadToPart(bridge_, stub, item.bytes, part, &cancelDownload_, message)) {
    // Renamed only once the whole file is on the card, so a failed or
    // interrupted download can never be read as an article.
    if (library_.commitPart(item.id)) {
      ++downloaded_;
    } else {
      ++downloadFailures_;
    }
  } else {
    library_.discardPart(item.id);
    ++downloadFailures_;
    LOG_ERR("INSTA", "article %lld did not arrive: %s", static_cast<long long>(item.id), message.c_str());
  }
  std::snprintf(busyDetail_, sizeof(busyDetail_), "%d of %d", static_cast<int>(downloadIndex_),
                static_cast<int>(toDownload_.size()));
  request(Step::Download, "FETCHING ARTICLES");
  return true;
}

std::string InstapaperActivity::formatSyncSummary(const bool includeWithheld) const {
  // The verdict names what a reader would otherwise discover later and blame
  // on the device: an article that could not be prepared, one that did not
  // arrive, and the ones still to come. Saying SYNCED and leaving a gap is
  // the failure this paragraph exists to avoid.
  //
  // The upward half comes first, because it is the half a reader did on purpose
  // and the half that used to be invisible: archives are reported from what the
  // service CONFIRMED, and reading positions from what syncStart actually put
  // on the wire. Failure counts come from the last completed cycle alone: the
  // bridge re-sends remembered preparation failures every cycle, and any
  // article whose download failed is re-queued on the next cycle.
  std::string body;
  if (totalArchived_ > 0 || totalSentPositions_ > 0) {
    body += "Sent up:";
    if (totalArchived_ > 0) {
      body += ' ';
      body += std::to_string(totalArchived_);
      body += " archived";
      body += totalSentPositions_ > 0 ? ',' : '.';
    }
    if (totalSentPositions_ > 0) {
      body += ' ';
      body += std::to_string(totalSentPositions_);
      body += " reading position";
      if (totalSentPositions_ != 1) body += 's';
      body += '.';
    }
    body += ' ';
  }
  body += std::to_string(totalDownloaded_);
  body += " new or updated.";
  if (includeWithheld && lastWithheld_ > 0 && lastQueueCount_ < instapaper::kMaxArticles) {
    body += ' ';
    body += std::to_string(lastWithheld_);
    body += " more next sync.";
  }
  if (lastFailed_ > 0) {
    body += ' ';
    body += std::to_string(lastFailed_);
    body += " Instapaper could not prepare.";
  }
  if (downloadFailures_ > 0) {
    body += ' ';
    body += std::to_string(downloadFailures_);
    body += " did not arrive; sync again.";
  }
  return body;
}

void InstapaperActivity::showSyncFailure(const std::string& message) {
  if (syncCycle_ == 0 || sync_.unpaired) {
    showNotice("NOT SYNCED", message);
    return;
  }
  // An earlier cycle in this sync already confirmed archives / downloaded
  // articles; report what succeeded alongside why the follow-up cycle stopped.
  std::string body = formatSyncSummary(/*includeWithheld=*/false);
  if (!message.empty()) {
    body += ' ';
    body += message;
  }
  showNotice("SYNCED, MOSTLY", std::move(body));
}

void InstapaperActivity::finishSync() {
  ++syncCycle_;
  totalDownloaded_ += downloaded_;
  totalArchived_ += lastArchived_;
  totalSentPositions_ += sentPositions_;

  bridge_.lastSyncAt = static_cast<int64_t>(std::time(nullptr));
  library_.saveBridgeState(bridge_);
  rowsFitted_ = false;
  topIndex_ = 0;

  // Automatically drain withheld batches (up to 4 cycles, safely under the
  // bridge's 6 syncs / 5 min rate limit) while the device is still below its
  // kMaxArticles cap so extra cycles do not fetch articles that mergeSummary
  // immediately trims.
  constexpr int kMaxAutoCycles = 4;
  if (lastWithheld_ > 0 && lastQueueCount_ < instapaper::kMaxArticles && syncCycle_ < kMaxAutoCycles &&
      WiFi.status() == WL_CONNECTED) {
    busyDetail_[0] = '\0';
    request(Step::SyncStart, "SYNCING MORE");
    return;
  }

  const bool clean = lastFailed_ == 0 && downloadFailures_ == 0;
  showNotice(clean ? "SYNCED" : "SYNCED, MOSTLY", formatSyncSummary(/*includeWithheld=*/true));
}

// --- Reading -------------------------------------------------------------

void InstapaperActivity::openArticle(const int64_t id, const bool persistResume) {
  const instapaper::Article* article = library_.find(id);
  if (article == nullptr) return;

  std::string text;
  if (!library_.readArticle(id, text) || text.empty()) {
    showNotice("NOT ON THE CARD", "This one did not finish downloading. Sync again to fetch it.");
    return;
  }
  if (!article->renderable) {
    // Said at the moment it is known, on its own screen, rather than marked in
    // the list: the list would be claiming something about text it has not
    // opened. The Hacker News gate's lesson, applied to a different failure.
    showNotice("NOT SHOWABLE HERE", "This article is written in a script this reader has no letters for.", true);
    return;
  }

  // The article is somebody else's prose, off somebody else's page: curly
  // quotes, em dashes and ellipses on nearly every screen of it, none of which
  // the reading cut has a glyph for. Folded when the file is READ rather than
  // when it is written, so the file on the card stays exactly what the bridge
  // sent and an article downloaded before this existed reads correctly the next
  // time it is opened. After the two early returns above, not before: the
  // not-showable path already knows it will draw none of this.
  text = utf8FoldTypography(text);

  RenderLock lock(*this);
  document_ = std::move(text);
  // Moving on to something else is the end of the undo offer: an UNDO button
  // still sitting there afterwards no longer says what it would undo.
  undoArchiveId_ = 0;
  openId_ = id;
  readerTitle_ = article->title;
  readerDomain_ = article->domain;
  readerMeta_ = formatArticleMeta(*article);
  readerSession_.reset();
  phase_ = Phase::Reading;
  // topLine_ is placed in render(), where the line count is finally known:
  // measuring needs a draw target. Marked with needsInitialPlacement_ so that
  // placement completes against the true rendered line count before any save.
  applyReaderOrientation();
  cachedLines_.clear();
  cachedDocId_ = 0;
  topLine_ = 0;
  lineCount_ = 0;
  needsInitialPlacement_ = true;
  pageTurned_ = false;
  readerOverlayOpen_ = false;
  showStatusMessage_ = false;
  hasNextArticle_ = nextUnreadArticleId(id) != 0;
  pagesUntilFullRefresh_ = 1;
  if (persistResume) library_.saveResumeId(id);
  requestUpdate();
}

void InstapaperActivity::saveProgress(const bool writeToCard) {
  if (openId_ == 0 || lineCount_ == 0 || visibleLines_ == 0 || needsInitialPlacement_) {
    if (writeToCard && progressDirtyOnCard_) flushProgressToCard();
    return;
  }
  instapaper::Article* article = library_.find(openId_);
  if (article == nullptr) return;
  const float progress = instapaper::progressFor(topLine_, visibleLines_, lineCount_);
  if (instapaper::positionWorthSaving(article->progress, progress, pageTurned_)) {
    const uint32_t stamp = nowOrZero();
    article->progress = progress;
    article->progressAt = stamp;
    article->progressDirty = stamp > 0;
    progressDirtyOnCard_ = true;
  }
  if (writeToCard && progressDirtyOnCard_) {
    flushProgressToCard();
  }
}

void InstapaperActivity::flushProgressToCard() {
  if (!progressDirtyOnCard_) return;
  library_.saveIndex();
  progressDirtyOnCard_ = false;
}

void InstapaperActivity::flushReadingSession() {
  if (openId_ == 0) {
    readerSession_.reset();
    return;
  }
  const std::string path = std::string(instapaper::Library::directory()) + "/" + instapaper::articleFileName(openId_);
  // Pass endPercent = 0 (and cap progressBp below 10000) so Instapaper reading
  // contributes to daily time and streaks without counting short web articles
  // as finished books in Reading Stats.
  readingstats::recordSession(path, readerTitle_, readerSession_, /*endPercent=*/0);
  readerSession_.reset();
}

void InstapaperActivity::showStatusMessage(const StrId message) {
  statusMessage_ = message;
  showStatusMessage_ = true;
  statusMessageAtMs_ = millis();
  requestUpdate();
}

void InstapaperActivity::cycleReaderOrientation(const bool clockwise) {
  saveProgress(/*writeToCard=*/false);
  const uint8_t nextOrientation =
      clockwise ? static_cast<uint8_t>((SETTINGS.orientation + 1) % CrossPointSettings::ORIENTATION_COUNT)
                : static_cast<uint8_t>((SETTINGS.orientation - 1 + CrossPointSettings::ORIENTATION_COUNT) %
                                       CrossPointSettings::ORIENTATION_COUNT);
  SETTINGS.orientation = nextOrientation;
  SETTINGS.saveToFile();
  applyReaderOrientation();
  cachedDocId_ = 0;
  needsInitialPlacement_ = true;
  readerOverlayOpen_ = false;
  pagesUntilFullRefresh_ = 1;
  requestUpdate();
}

std::unique_ptr<Page> InstapaperActivity::buildSelectionPage(const uint32_t firstLine) const {
  if (readerFontId_ == 0 || readerLineHeight_ <= 0 || visibleLines_ == 0 || firstLine >= cachedLines_.size()) {
    return nullptr;
  }
  const size_t scratchBytes =
      sizeof(PlainSelectionLine) + kSelectionMaxLineBytes + 1 +
      kSelectionMaxWords * (2 * sizeof(std::string) + sizeof(int16_t) + sizeof(EpdFontFamily::Style) +
                            2 * sizeof(TextBlock::SourceRange) + sizeof(uint16_t) + 4);
  auto heap = HalMemory::getDefaultHeap();
  if (heap.freeBytes < scratchBytes + kSelectionHeapHeadroom || heap.largestBlockBytes < scratchBytes) {
    LOG_ERR("INSTA", "Low heap for selection scratch");
    return nullptr;
  }
  auto scratch = makeUniqueNoThrow<PlainSelectionLine>();
  if (!scratch) return nullptr;
  scratch->text.reserve(kSelectionMaxLineBytes);
  scratch->words.reserve(kSelectionMaxWords);
  scratch->positions.reserve(kSelectionMaxWords);
  scratch->styles.reserve(kSelectionMaxWords);
  scratch->ranges.reserve(kSelectionMaxWords);
  scratch->visualOrder.reserve(kSelectionMaxWords);
  scratch->visualWords.reserve(kSelectionMaxWords);
  scratch->visualRanges.reserve(kSelectionMaxWords);

  auto page = makeUniqueNoThrow<Page>();
  if (!page) return nullptr;
  const uint32_t lastLine = std::min<uint32_t>(firstLine + visibleLines_, static_cast<uint32_t>(cachedLines_.size()));
  const size_t pageBytes = (lastLine - firstLine) * (sizeof(PageLine) + sizeof(std::unique_ptr<PageElement>));
  heap = HalMemory::getDefaultHeap();
  if (heap.freeBytes < pageBytes + kSelectionHeapHeadroom || heap.largestBlockBytes < pageBytes) return nullptr;
  page->elements.reserve(lastLine - firstLine);

  for (uint32_t row = firstLine; row < lastLine; ++row) {
    const LineSpan& span = cachedLines_[row];
    if (span.len == 0) continue;
    const size_t cap = std::min<size_t>(span.len, kSelectionMaxLineBytes);
    const size_t len =
        static_cast<size_t>(utf8SafeTruncateBuffer(document_.c_str() + span.start, static_cast<int>(cap)));
    if (len == 0) continue;
    scratch->text.assign(document_.c_str() + span.start, len);
    heap = HalMemory::getDefaultHeap();
    const size_t lineBytes = len * (sizeof(TextBlock::SourceRange) + 12) + sizeof(TextBlock) + 1024;
    if (heap.freeBytes < lineBytes + kSelectionHeapHeadroom || heap.largestBlockBytes < lineBytes) return nullptr;
    scratch->layout(renderer, readerFontId_, span.start);
    if (scratch->words.empty()) continue;
    auto block = scratch->pack();
    if (!block || !block->valid()) return nullptr;
    auto element =
        makeUniqueNoThrow<PageLine>(std::move(block), 0, static_cast<int16_t>((row - firstLine) * readerLineHeight_));
    if (!element) return nullptr;
    page->elements.push_back(std::move(element));
  }
  return page;
}

void InstapaperActivity::startSelection(const int initialX, const int initialY,
                                        const ClipSelectionActivity::Mode mode) {
  if (phase_ != Phase::Reading || cachedLines_.empty() || visibleLines_ == 0 || readerLineHeight_ <= 0) return;

  std::vector<std::unique_ptr<Page>> pages;
  pages.reserve(kSelectionPageWindow);
  for (size_t p = 0; p < kSelectionPageWindow; ++p) {
    const uint32_t firstLine = topLine_ + static_cast<uint32_t>(p) * visibleLines_;
    if (firstLine >= lineCount_) break;
    auto page = buildSelectionPage(firstLine);
    if (!page) break;
    pages.push_back(std::move(page));
  }
  if (pages.empty()) {
    requestUpdate();
    return;
  }

  const int marginLeft = readerBodyRect_.x;
  const int marginTop = readerBodyRect_.y + readerTextTopOffset_;
  const uint32_t origTopLine = topLine_;
  auto activity = makeUniqueNoThrow<ClipSelectionActivity>(renderer, mappedInput, std::move(pages), marginLeft,
                                                           marginTop, initialX, initialY, mode);
  if (!activity) {
    LOG_ERR("INSTA", "OOM: ClipSelectionActivity");
    requestUpdate();
    return;
  }
  activity->setAllowBookmark(false);

  startActivityForResult(std::move(activity), [this, marginLeft, marginTop, origTopLine](const ActivityResult& result) {
    if (result.isCancelled) {
      requestUpdate();
      return;
    }
    const auto& clipping = std::get<ClippingResult>(result.data);
    if (clipping.endPageOffset > 0 && visibleLines_ > 0) {
      const uint32_t newTop = origTopLine + static_cast<uint32_t>(clipping.endPageOffset) * visibleLines_;
      if (newTop < lineCount_) {
        topLine_ = newTop;
        saveProgress(/*writeToCard=*/false);
        if (progressDirtyOnCard_) progressSaveAtMs_ = millis() + 1500;
      }
    }

    const uint32_t startTop = origTopLine + static_cast<uint32_t>(clipping.startPageOffset) * visibleLines_;
    const instapaper::Pages startPages = instapaper::pagesFor(startTop, visibleLines_, lineCount_);

    if (clipping.action == ClippingResult::Action::Lookup) {
      auto page = buildSelectionPage(startTop < lineCount_ ? startTop : topLine_);
      if (!page) {
        requestUpdate();
        return;
      }
      VocabularyContext vocabulary;
      vocabulary.title = readerTitle_;
      vocabulary.author = readerDomain_;
      vocabulary.chapter = "Instapaper";
      vocabulary.page = static_cast<uint16_t>(startPages.page);
      vocabulary.startOffset = clipping.startOffset;
      auto lookup = makeUniqueNoThrow<DictionaryWordSelectActivity>(renderer, mappedInput, std::move(page), marginLeft,
                                                                    marginTop, clipping.text, std::move(vocabulary));
      if (!lookup) {
        LOG_ERR("INSTA", "OOM: DictionaryWordSelectActivity");
        requestUpdate();
        return;
      }
      startActivityForResult(std::move(lookup), [this](const ActivityResult&) { requestUpdate(); });
      return;
    }

    const bool saved =
        ClippingsManager::saveClipping(readerTitle_, readerDomain_.empty() ? "Instapaper" : readerDomain_, "Instapaper",
                                       static_cast<int>(startPages.page), clipping.text);
    showStatusMessage(saved ? StrId::STR_CLIPPING_SAVED : StrId::STR_CLIPPING_FAILED);
  });
}

void InstapaperActivity::ensureLineCache(const int fontId, const int16_t width) {
  if (cachedDocId_ == openId_ && cachedFontId_ == fontId && cachedBodyWidth_ == width && !cachedLines_.empty()) {
    return;
  }
  cachedLines_.clear();
  cachedDocId_ = openId_;
  cachedFontId_ = fontId;
  cachedBodyWidth_ = width;
  if (document_.empty() || width <= 0) return;

  // Populate SD-card font advance tables in a single pass before measuring so
  // layout never faults individual glyphs through SdCardFont::onGlyphMiss.
  // No-op for built-in and TTF fonts.
  renderer.ensureSdCardFontReady(fontId, document_.c_str(), /*styleMask=*/0x01);

  const char* const text = document_.c_str();
  const uint32_t totalLen = static_cast<uint32_t>(document_.size());
  cachedLines_.reserve(totalLen / 40 + 8);

  constexpr uint32_t kMaxLineBytes = 220;
  const int spaceW = std::max(1, renderer.getSpaceWidth(fontId, EpdFontFamily::REGULAR));
  char buf[kMaxLineBytes + 4];
  const auto measure = [&](const uint32_t start, const uint32_t len) -> int {
    if (len == 0) return 0;
    const uint32_t n = len < kMaxLineBytes ? len : kMaxLineBytes;
    std::memcpy(buf, text + start, n);
    buf[n] = '\0';
    return renderer.getTextAdvanceX(fontId, buf, EpdFontFamily::REGULAR, 0, BidiUtils::BidiBaseDir::AUTO,
                                    GfxRenderer::TextMeasureMode::Layout);
  };
  // Exact predicate GfxRendererTarget::text() checks before truncating with
  // "...". Invoked only near the right edge so TTF kerning / right-bearing
  // differences can never trigger mid-word ellipsis truncation on a wrapped line.
  const auto measureRendered = [&](const uint32_t start, const uint32_t len) -> int {
    if (len == 0) return 0;
    const uint32_t n = len < kMaxLineBytes ? len : kMaxLineBytes;
    std::memcpy(buf, text + start, n);
    buf[n] = '\0';
    return renderer.getTextWidth(fontId, buf, EpdFontFamily::REGULAR);
  };
  constexpr int kEdgeCheckMargin = 32;

  uint32_t pos = 0;
  while (pos < totalLen) {
    if (text[pos] == '\n') {
      cachedLines_.push_back(LineSpan{pos, 0});
      ++pos;
      continue;
    }

    uint32_t paraEnd = pos;
    while (paraEnd < totalLen && text[paraEnd] != '\n') ++paraEnd;
    uint32_t contentEnd = paraEnd;
    while (contentEnd > pos && text[contentEnd - 1] == '\r') --contentEnd;

    if (contentEnd == pos) {
      cachedLines_.push_back(LineSpan{pos, 0});
      pos = paraEnd < totalLen ? paraEnd + 1 : totalLen;
      continue;
    }

    uint32_t lineStart = pos;
    uint32_t lineEnd = pos;
    int lineW = 0;
    uint32_t cursor = pos;

    while (cursor < contentEnd) {
      const uint32_t spaceStart = cursor;
      while (cursor < contentEnd && text[cursor] == ' ') ++cursor;
      const uint32_t spaceCount = cursor - spaceStart;
      if (cursor >= contentEnd) {
        if (lineEnd == lineStart) {
          cachedLines_.push_back(LineSpan{lineStart, 0});
          lineStart = lineEnd = cursor;
        }
        break;
      }

      const uint32_t wordStart = cursor;
      while (cursor < contentEnd && text[cursor] != ' ') ++cursor;
      const uint32_t wordEnd = cursor;
      const uint32_t wordLen = wordEnd - wordStart;
      const int spacesW = static_cast<int>(spaceCount) * spaceW;

      bool needsSplit = false;
      if (wordLen <= kMaxLineBytes) {
        const int wordW = measure(wordStart, wordLen);
        if (lineEnd > lineStart) {
          const int estW = lineW + spacesW + wordW;
          if (estW <= width && (wordEnd - lineStart) <= kMaxLineBytes &&
              (estW <= width - kEdgeCheckMargin || measureRendered(lineStart, wordEnd - lineStart) <= width)) {
            lineW = estW;
            lineEnd = wordEnd;
            continue;
          }
          cachedLines_.push_back(LineSpan{lineStart, static_cast<uint16_t>(lineEnd - lineStart)});
          lineStart = wordStart;
          lineEnd = wordStart;
          lineW = 0;
          if (wordW <= width && (wordW <= width - kEdgeCheckMargin || measureRendered(wordStart, wordLen) <= width)) {
            lineEnd = wordEnd;
            lineW = wordW;
            continue;
          }
          needsSplit = true;
        } else {
          const int estW = spacesW + wordW;
          if (estW <= width && (wordEnd - lineStart) <= kMaxLineBytes &&
              (estW <= width - kEdgeCheckMargin || measureRendered(lineStart, wordEnd - lineStart) <= width)) {
            lineEnd = wordEnd;
            lineW = estW;
            continue;
          }
          if (wordW <= width && (wordW <= width - kEdgeCheckMargin || measureRendered(wordStart, wordLen) <= width)) {
            lineStart = wordStart;
            lineEnd = wordEnd;
            lineW = wordW;
            continue;
          }
          lineStart = wordStart;
          needsSplit = true;
        }
      } else {
        if (lineEnd > lineStart) {
          cachedLines_.push_back(LineSpan{lineStart, static_cast<uint16_t>(lineEnd - lineStart)});
        }
        lineStart = wordStart;
        lineEnd = wordStart;
        lineW = 0;
        needsSplit = true;
      }

      if (needsSplit) {
        // Binary search UTF-8 codepoint boundaries for tokens wider than a line
        // (long URLs or unspaced scripts) in O(log len) width measurements.
        uint32_t seg = wordStart;
        while (seg < wordEnd) {
          const uint32_t rem = wordEnd - seg;
          if (rem <= kMaxLineBytes) {
            const int remW = measureRendered(seg, rem);
            if (remW <= width) {
              lineStart = seg;
              lineEnd = wordEnd;
              lineW = remW;
              break;
            }
          }
          const uint32_t cap = rem < kMaxLineBytes ? rem : kMaxLineBytes;
          uint16_t cpEnds[kMaxLineBytes];
          size_t cpCount = 0;
          uint32_t off = 0;
          while (off < cap && cpCount < kMaxLineBytes) {
            uint32_t next = off + 1;
            while (next < rem && (static_cast<uint8_t>(text[seg + next]) & 0xC0) == 0x80) ++next;
            if (next > cap && cpCount > 0) break;
            if (next > kMaxLineBytes) next = kMaxLineBytes;
            cpEnds[cpCount++] = static_cast<uint16_t>(next);
            off = next;
          }
          size_t bestIdx = 0;
          size_t lo = 1;
          size_t hi = cpCount;
          while (lo < hi) {
            const size_t mid = lo + (hi - lo) / 2;
            if (measureRendered(seg, cpEnds[mid]) <= width) {
              bestIdx = mid;
              lo = mid + 1;
            } else {
              hi = mid;
            }
          }
          const uint32_t step = cpEnds[bestIdx];
          cachedLines_.push_back(LineSpan{seg, static_cast<uint16_t>(step)});
          seg += step;
          lineStart = lineEnd = seg;
          lineW = 0;
        }
      }
    }

    if (lineEnd > lineStart) {
      cachedLines_.push_back(LineSpan{lineStart, static_cast<uint16_t>(lineEnd - lineStart)});
    }
    pos = paraEnd < totalLen ? paraEnd + 1 : totalLen;
  }
}

void InstapaperActivity::drawCachedPage(fui::DrawTarget& target, const fui::Rect& rect, const fui::TextStyle& style,
                                        const int16_t lineHeight, const uint32_t firstLine) const {
  if (rect.empty() || lineHeight <= 0 || visibleLines_ == 0 || cachedLines_.empty()) return;

  fui::TextStyle lineStyle = style;
  lineStyle.maxLines = 1;
  lineStyle.align = fui::TextAlign::Left;

  char buf[224];
  for (uint16_t i = 0; i < visibleLines_; ++i) {
    const uint32_t idx = firstLine + i;
    if (idx >= cachedLines_.size()) break;
    const LineSpan& span = cachedLines_[idx];
    const uint16_t n = span.len < 220 ? span.len : 220;
    std::memcpy(buf, document_.c_str() + span.start, n);
    buf[n] = '\0';
    const int16_t y = static_cast<int16_t>(rect.y + i * lineHeight);
    target.text(fui::Rect{rect.x, y, rect.width, lineHeight}, buf, lineStyle);
  }
}

void InstapaperActivity::displayReaderPage(fui::DrawTarget& target, const fui::Rect& bodyRect,
                                           const fui::TextStyle& bodyStyle, const int16_t lineHeight,
                                           const uint32_t firstLine, const bool overlayShown) {
  ReaderUtils::ReaderRefreshScope refreshScope;
  const auto grayscale = renderer.grayscaleCapabilities(HalDisplay::GrayscaleMode::Overlay);
  const bool useGray = !overlayShown && !showStatusMessage_ && SETTINGS.textAntiAliasing && grayscale.supported();
  const bool tiledGray = useGray && grayscale.stripUploads;
  const bool overlapRefresh = tiledGray && grayscale.asyncBase;
  const bool combinedBase = tiledGray && grayscale.base == HalDisplay::GrayscaleBase::Combined;
  auto renderGrayBody = [&]() { drawCachedPage(target, bodyRect, bodyStyle, lineHeight, firstLine); };

  if (tiledGray) {
    if (combinedBase) {
      ReaderUtils::displayBaseWithRefreshCycle(renderer, pagesUntilFullRefresh_);
    } else if (pagesUntilFullRefresh_ <= 1) {
      renderer.displayBuffer(HalDisplay::HALF_REFRESH);
      renderer.preconditionGrayscale();
      pagesUntilFullRefresh_ = SETTINGS.getRefreshFrequency();
    } else if (overlapRefresh) {
      ReaderUtils::displayWithRefreshCycle(renderer, pagesUntilFullRefresh_, /*async=*/true);
    } else {
      renderer.displayGrayscaleBase(HalDisplay::FAST_REFRESH);
      --pagesUntilFullRefresh_;
    }

    constexpr int kStripRows = 80;
    const int gh = renderer.getDisplayHeight();
    const int gwBytes = renderer.getDisplayWidthBytes();
    const size_t planeBytes = static_cast<size_t>(gwBytes) * gh;
    auto renderPlane = [&](const bool lsb, uint8_t* buf) {
      renderer.setRenderMode(lsb ? GfxRenderer::GRAYSCALE_LSB : GfxRenderer::GRAYSCALE_MSB);
      for (int y = 0; y < gh; y += kStripRows) {
        const int rows = (gh - y < kStripRows) ? (gh - y) : kStripRows;
        renderer.beginStripTarget(buf + static_cast<size_t>(y) * gwBytes, y, rows);
        renderer.clearScreen(0x00);
        renderGrayBody();
        renderer.endStripTarget();
      }
    };

    constexpr size_t kHeadroom = 60000;
    constexpr size_t kMaxBlockReserve = 16 * 1024;
    const auto fits = [planeBytes] {
      return ESP.getFreeHeap() >= planeBytes + kHeadroom && ESP.getMaxAllocHeap() >= planeBytes + kMaxBlockReserve;
    };
    auto lsbBuf = (overlapRefresh && fits()) ? makeUniqueNoThrow<uint8_t[]>(planeBytes) : nullptr;
    auto msbBuf = (lsbBuf && fits()) ? makeUniqueNoThrow<uint8_t[]>(planeBytes) : nullptr;

    if (lsbBuf) {
      renderPlane(true, lsbBuf.get());
      if (msbBuf) renderPlane(false, msbBuf.get());
      renderer.waitRefreshComplete();
      renderer.writeGrayscalePlaneStrip(true, lsbBuf.get(), 0, gh);
      if (msbBuf) {
        renderer.writeGrayscalePlaneStrip(false, msbBuf.get(), 0, gh);
      } else {
        renderPlane(false, lsbBuf.get());
        renderer.writeGrayscalePlaneStrip(false, lsbBuf.get(), 0, gh);
      }
      renderer.displayGrayBuffer();
      renderer.setRenderMode(GfxRenderer::BW);
      renderer.cleanupGrayscaleWithFrameBuffer();
    } else {
      auto scratch = makeUniqueNoThrow<uint8_t[]>(static_cast<size_t>(gwBytes) * kStripRows);
      renderer.waitRefreshComplete();
      if (scratch) {
        renderer.setRenderMode(GfxRenderer::GRAYSCALE_LSB);
        for (int y = 0; y < gh; y += kStripRows) {
          const int rows = (gh - y < kStripRows) ? (gh - y) : kStripRows;
          renderer.beginStripTarget(scratch.get(), y, rows);
          renderer.clearScreen(0x00);
          renderGrayBody();
          renderer.endStripTarget();
          renderer.writeGrayscalePlaneStrip(true, scratch.get(), y, rows);
        }
        renderer.setRenderMode(GfxRenderer::GRAYSCALE_MSB);
        for (int y = 0; y < gh; y += kStripRows) {
          const int rows = (gh - y < kStripRows) ? (gh - y) : kStripRows;
          renderer.beginStripTarget(scratch.get(), y, rows);
          renderer.clearScreen(0x00);
          renderGrayBody();
          renderer.endStripTarget();
          renderer.writeGrayscalePlaneStrip(false, scratch.get(), y, rows);
        }
        renderer.displayGrayBuffer();
        renderer.setRenderMode(GfxRenderer::BW);
        renderer.cleanupGrayscaleWithFrameBuffer();
      } else if (overlapRefresh || combinedBase) {
        renderer.cleanupGrayscaleWithFrameBuffer();
      }
    }
  } else if (useGray) {
    ReaderUtils::displayBaseWithRefreshCycle(renderer, pagesUntilFullRefresh_);
    ReaderUtils::renderAntiAliased(renderer, renderGrayBody);
  } else {
    ReaderUtils::displayWithRefreshCycle(renderer, pagesUntilFullRefresh_);
  }
}

void InstapaperActivity::closeArticle() {
  // Persist the current reading position before leaving, then clear the resume
  // marker because the reader deliberately returned to the queue.
  saveProgress(/*writeToCard=*/true);
  flushReadingSession();
  library_.saveResumeId(0);
  {
    // A paint still running reads these from the other core, and the next one
    // is the queue's.
    RenderLock lock(*this);
    phase_ = Phase::Queue;
    rowsFitted_ = false;
    openId_ = 0;
    needsInitialPlacement_ = false;
    readerOverlayOpen_ = false;
    showStatusMessage_ = false;
    cachedLines_.clear();
    cachedLines_.shrink_to_fit();
    cachedDocId_ = 0;
    document_.clear();
    document_.shrink_to_fit();
    readerDomain_.clear();
    readerDomain_.shrink_to_fit();
    readerMeta_.clear();
    readerMeta_.shrink_to_fit();
    if (auto* fcm = renderer.getFontCacheManager()) {
      fcm->releaseSdFontCaches();
    }
  }
  showQueue();
}

int64_t InstapaperActivity::nextUnreadArticleId(const int64_t currentId) const {
  std::vector<const instapaper::Article*> shown = instapaper::visible(library_.articles());
  if (bridge_.oldestFirst) std::reverse(shown.begin(), shown.end());
  if (shown.size() <= 1) return 0;
  size_t curIdx = shown.size();
  for (size_t i = 0; i < shown.size(); ++i) {
    if (shown[i]->id == currentId) {
      curIdx = i;
      break;
    }
  }
  const size_t start = curIdx < shown.size() ? curIdx + 1 : 0;
  for (size_t step = 0; step < shown.size(); ++step) {
    const instapaper::Article* candidate = shown[(start + step) % shown.size()];
    if (candidate->id == currentId) continue;
    if (candidate->renderable && library_.hasArticle(candidate->id)) return candidate->id;
  }
  return 0;
}

void InstapaperActivity::archiveCurrent() {
  // The id is taken BEFORE closing, because closeArticle() clears it -- and
  // closing first is what banks the reading position, so an article archived
  // half-read still tells Instapaper where the reader got to.
  const int64_t id = openId_;
  if (id == 0) return;
  closeArticle();
  archiveById(id);
}

void InstapaperActivity::archiveAndNext() {
  const int64_t id = openId_;
  if (id == 0) return;
  const int64_t nextId = nextUnreadArticleId(id);
  if (nextId == 0) {
    archiveCurrent();
    return;
  }
  saveProgress(/*writeToCard=*/false);
  flushReadingSession();
  instapaper::Article* article = library_.find(id);
  if (article != nullptr) {
    article->archivePending = true;
  }
  library_.saveIndex();
  progressDirtyOnCard_ = false;
  library_.saveResumeId(0);
  rowsFitted_ = false;
  LOG_INF("INSTA", "archive pending for %lld; opening next %lld", static_cast<long long>(id),
          static_cast<long long>(nextId));
  // The archived article stays whole until openArticle() swaps the next one in,
  // so a paint already under way never finds half of either.
  openArticle(nextId);
  if (phase_ != Phase::Reading) {
    RenderLock lock(*this);
    openId_ = 0;
    document_.clear();
    cachedLines_.clear();
  }
}

void InstapaperActivity::archiveById(const int64_t id) {
  if (id == 0) return;
  instapaper::Article* article = library_.find(id);
  if (article == nullptr) return;
  if (library_.loadResumeId() == id) library_.saveResumeId(0);
  // Recorded here, sent on the next sync. The intent survives a reboot and is
  // re-sent until the bridge confirms it, which is safe because archiving an
  // already-archived bookmark is a no-op on Instapaper's side. The row
  // disappears from the queue immediately, because "did I press it?" is worse
  // than a row that comes back if the sync fails -- and it cannot come back:
  // the flag is on the card.
  article->archivePending = true;
  library_.saveIndex();
  undoArchiveId_ = id;
  rowsFitted_ = false;
  LOG_INF("INSTA", "archive pending for %lld", static_cast<long long>(id));
  showQueue();
}

void InstapaperActivity::undoArchive() {
  // Local only, and that is what makes it safe rather than a second protocol:
  // an archive is a flag on the card until a sync carries it, and doSyncStart
  // drops the offer the moment it does. Nothing here can contradict the
  // service, because the service has not been told yet.
  const int64_t id = undoArchiveId_;
  undoArchiveId_ = 0;
  if (id == 0) return;
  instapaper::Article* article = library_.find(id);
  if (article != nullptr && article->archivePending) {
    article->archivePending = false;
    library_.saveIndex();
    LOG_INF("INSTA", "archive of %lld taken back", static_cast<long long>(id));
  }
  rowsFitted_ = false;
  showQueue();
}

void InstapaperActivity::turnPage(const int delta) {
  if (phase_ != Phase::Reading || visibleLines_ == 0) return;
  const uint32_t nextTop = instapaper::turnedTopLine(topLine_, visibleLines_, lineCount_, delta);
  readerSession_.noteTurn(delta > 0, nextTop != topLine_);
  if (nextTop == topLine_) return;
  topLine_ = nextTop;
  pageTurned_ = true;
  showStatusMessage_ = false;
  bleturner::acknowledgeLinkNote();
  // Kick off the render immediately; persist index.tsv once the user pauses
  // paging (or immediately on close/sleep) so SD writes never add page latency.
  requestUpdate();
  saveProgress(/*writeToCard=*/false);
  if (progressDirtyOnCard_) progressSaveAtMs_ = millis() + 1500;
}

bool InstapaperActivity::handleRemoteTurn(const bool forward, const bool chapter) {
  if (phase_ != Phase::Reading || readerOverlayOpen_ || needsInitialPlacement_.load(std::memory_order_acquire) ||
      visibleLines_ == 0) {
    return false;
  }
  const uint32_t before = topLine_;
  const int step = chapter ? 5 : 1;
  turnPage(forward ? step : -step);
  return topLine_ != before;
}

bool InstapaperActivity::handleRemoteShortcut(const bool readerMenu) {
  if (phase_ != Phase::Reading) return false;
  if (readerMenu) {
    readerOverlayOpen_ = !readerOverlayOpen_;
    requestUpdate();
    return true;
  }
  readerOverlayOpen_ = false;
  startSelection(-1, -1, ClipSelectionActivity::Mode::Clip);
  return true;
}

// --- Rendering -----------------------------------------------------------

void InstapaperActivity::render(RenderLock&&) {
  const bool reading = phase_ == Phase::Reading;
  if (reading) {
    applyReaderOrientation();
  } else {
    restorePortraitOrientation();
  }
  renderer.clearScreen();

  int readerFont = toybox::kReadingFontId;
  if (reading) {
    const int settingFont = SETTINGS.getReaderFontId();
    if (settingFont != 0) readerFont = settingFont;
  }
  const toybox::Faces faces =
      reading ? toybox::Faces{NOTOSANS_12_FONT_ID, readerFont, readerFont} : toybox::readingFaces();
  fui::GfxRendererTarget target = toybox::makeTarget(renderer, faces);
  const fui::DeviceContext device = target.deviceContext();
  const fui::ThemeTokens& tokens = toybox::themeTokens();
  const fui::InputSnapshot noInput{};
  interactionsReady_ = false;
  toybox::Frame frame(target, device, noInput, interactions_);
  toybox::Screen screen(frame);

  fui::Rect grayBodyRect{};
  fui::TextStyle grayBodyStyle{};
  int16_t grayLineHeight = 0;
  // Read once per paint: a page turned between the base and the grayscale
  // passes would put one page's grays over another page's text.
  uint32_t pageTop = 0;
  bool overlayShown = false;
  std::optional<FontCacheManager::PrewarmScope> prewarmScope;
  const char* what = "Instapaper";

  switch (phase_) {
    case Phase::Busy: {
      instapaperui::NoticeModel model;
      model.headline = busyMessage_;
      model.message = busyDetail_;
      instapaperui::buildNotice(screen, model);
      what = "Instapaper busy";
      break;
    }

    case Phase::Notice: {
      instapaperui::NoticeModel model;
      model.headline = noticeHeadline_.c_str();
      model.message = noticeMessage_.c_str();
      if (noticeUnreadable_) model.mark = &icon_unreadable_32;
      model.actionLabel = "BACK TO THE LIST";
      instapaperui::buildNotice(screen, model);
      what = "Instapaper notice";
      break;
    }

    case Phase::Pairing: {
      const fui::Rect qr = instapaperui::buildPairQr(screen, pairCode_.c_str());
      QrUtils::drawQrCode(renderer, Rect{qr.x, qr.y, qr.width, qr.height}, instapaper::Sync::pairUrl(pairCode_));
      what = "Instapaper pairing";
      break;
    }

    case Phase::PairConfirm: {
      const instapaperui::PairConfirmLayout layout = instapaperui::buildPairConfirm(screen);
      // The READING cut, not the display cut, and two lines rather than one.
      // An Instapaper username is an email address: one long unbreakable
      // token, which at the display cut does not fit on any line of this panel
      // and cannot be broken between words because it has none. Drawn large it
      // came out as "..." -- a confirmation screen with no account on it.
      //
      // Two lines of the reading cut hold about fifty characters, which is
      // every real address, and fitLines now cuts mid-token rather than
      // vanishing if one ever exceeds that.
      fui::TextStyle name = tokens.bodyText;
      name.align = fui::TextAlign::Center;
      name.color = fui::Color::Black;
      name.maxLines = 2;
      const std::string shown = toybox::fitLines(target, pendingUser_.c_str(), layout.username.width, 2, name);
      target.text(layout.username, shown.c_str(), name);
      screen.frame().hit(layout.pill, instapaperui::ActionPairConfirm, 0);
      what = "Instapaper confirm";
      break;
    }

    case Phase::DisconnectConfirm: {
      instapaperui::DisconnectModel model;
      model.account = bridge_.user.c_str();
      // The number the reader is agreeing to lose is every row in the index --
      // which is exactly what wipeAccount() deletes off the card.
      library_.load();
      model.articleCount = static_cast<int>(library_.articles().size());
      instapaperui::buildDisconnectConfirm(screen, model);
      what = "Instapaper disconnect";
      break;
    }

    case Phase::Reading: {
      const int16_t margin =
          static_cast<int16_t>(std::max<int>(CrossPointSettings::SCREEN_MARGIN_MIN, SETTINGS.screenMargin));
      const fui::Rect body = instapaperui::readerBody(device, margin);
      const int16_t nativeLineHeight = target.lineHeight(tokens.bodyText.font);
      const int spacedLineHeight = renderer.getLineHeight(readerFont, SETTINGS.getReaderLineCompression());
      const int16_t lineHeight = static_cast<int16_t>(spacedLineHeight > 0 ? spacedLineHeight : nativeLineHeight);
      // Match ChapterHtmlSlimParser: line spacing can be tighter than a TTF
      // font's own advanceY (e.g. Andika), so reserve the bottom overhang so
      // the last line's glyphs stay clear of the status strip.
      const int16_t overhang = nativeLineHeight > lineHeight ? static_cast<int16_t>(nativeLineHeight - lineHeight) : 0;
      const fui::Rect fitBody = body.height > overhang ? fui::makeRect(body.x, body.y, body.width,
                                                                       static_cast<int16_t>(body.height - overhang))
                                                       : body;
      visibleLines_ = fui::textAreaVisibleLines(fitBody, lineHeight);
      if (visibleLines_ == 0 && body.height > 0 && lineHeight > 0) visibleLines_ = 1;
      readerBodyRect_ = body;
      readerLineHeight_ = lineHeight;
      readerTextTopOffset_ =
          lineHeight > nativeLineHeight ? static_cast<int16_t>((lineHeight - nativeLineHeight) / 2) : 0;
      readerFontId_ = readerFont;

      ensureLineCache(readerFont, body.width);
      lineCount_ = static_cast<uint32_t>(cachedLines_.size());

      if (needsInitialPlacement_ && lineCount_ > 0) {
        const instapaper::Article* article = library_.find(openId_);
        if (article != nullptr) topLine_ = instapaper::topLineFor(article->progress, visibleLines_, lineCount_);
        needsInitialPlacement_ = false;
      }
      pageTop = topLine_;
      overlayShown = readerOverlayOpen_;

      const auto sb = SETTINGS.statusBarSpec();
      const instapaper::Pages pages = instapaper::pagesFor(pageTop, visibleLines_, lineCount_);
      if (overlayShown && sb.showBookProgressPercent) {
        const float pctFloat = instapaper::progressFor(pageTop, visibleLines_, lineCount_) * 100.0f;
        const int pct = std::clamp(static_cast<int>(pctFloat + 0.5f), 0, 100);
        std::snprintf(pageLabel_, sizeof(pageLabel_), "%lu / %lu  %d%%", static_cast<unsigned long>(pages.page),
                      static_cast<unsigned long>(pages.count), pct);
      } else {
        std::snprintf(pageLabel_, sizeof(pageLabel_), "%lu / %lu", static_cast<unsigned long>(pages.page),
                      static_cast<unsigned long>(pages.count));
      }

      instapaperui::ReaderModel model;
      model.title = readerTitle_.c_str();
      model.topLine = pageTop;
      model.pageLabel = pageLabel_;
      if (overlayShown) {
        model.metaLabel = readerMeta_.empty() ? nullptr : readerMeta_.c_str();
        if (sb.showBattery) {
          model.showBattery = true;
          const uint16_t pct = powerManager.getBatteryPercentage();
          model.batteryPercent = static_cast<uint8_t>(pct > 100 ? 100 : pct);
          model.batteryCharging = gpio.isUsbConnected();
          if (sb.showBatteryPercent) {
            std::snprintf(batteryLabel_, sizeof(batteryLabel_), "%u%%", static_cast<unsigned>(model.batteryPercent));
            model.batteryLabel = batteryLabel_;
          }
        }
        if (sb.showsClock() && halClock.isAvailable() &&
            halClock.formatTime(clockLabel_, sizeof(clockLabel_), sb.clock12h)) {
          model.clockLabel = clockLabel_;
        }
      }
      model.canPagePrev = pageTop > 0;
      model.canPageNext = visibleLines_ > 0 && pageTop + visibleLines_ < lineCount_;
      model.hasNextArticle = hasNextArticle_;
      model.showOverlay = overlayShown;
      model.margin = margin;

      // Keep the prewarm scope alive across both drawCachedPage() and
      // displayReaderPage() (including grayscale strip passes) so ~PrewarmScope
      // does not clear the decompressed glyph cache before drawing begins.
      if (auto* fcm = renderer.getFontCacheManager()) {
        prewarmScope.emplace(*fcm);
        drawCachedPage(target, body, tokens.bodyText, lineHeight, pageTop);
        prewarmScope->endScanAndPrewarm();
      }

      drawCachedPage(target, body, tokens.bodyText, lineHeight, pageTop);
      instapaperui::buildReaderChrome(screen, model);
      if (showStatusMessage_) {
        GUI.drawPopup(renderer, I18N.get(statusMessage_));
      }
      grayBodyRect = body;
      grayBodyStyle = tokens.bodyText;
      grayLineHeight = lineHeight;
      what = "Instapaper reader";
      break;
    }

    case Phase::Queue: {
      if (!rowsFitted_) {
        // Build queue metadata once per change; title fitting is deferred to
        // the visible window below so opening a 100+ article queue does not
        // measure off-screen rows before painting page 1.
        library_.load();
        std::vector<const instapaper::Article*> shown = instapaper::visible(library_.articles());
        if (bridge_.oldestFirst) std::reverse(shown.begin(), shown.end());
        rowIds_.clear();
        rowLabels_.clear();
        rowLabelFitted_.clear();
        rowSubtitles_.clear();
        rowValues_.clear();
        rows_.clear();
        rowIds_.reserve(shown.size());
        rowLabels_.resize(shown.size());
        rowLabelFitted_.assign(shown.size(), 0);
        rowSubtitles_.reserve(shown.size());
        rowValues_.reserve(shown.size());

        for (const instapaper::Article* article : shown) {
          rowIds_.push_back(article->id);
          char subtitle[64];
          std::snprintf(subtitle, sizeof(subtitle), "%u min%s%s", static_cast<unsigned>(article->minutes),
                        article->domain.empty() ? "" : ", ", article->domain.c_str());
          rowSubtitles_.push_back(subtitle);
          // "%d%%"
          constexpr int kValueChars = toybox::kIntChars + toybox::literalChars("%") + 1;
          char value[kValueChars] = "";
          if (article->progress >= 0.995f) {
            std::snprintf(value, sizeof(value), "DONE");
          } else if (article->progress > 0.01f) {
            std::snprintf(value, sizeof(value), "%d%%", static_cast<int>(article->progress * 100.0f + 0.5f));
          }
          rowValues_.push_back(value);
        }
        // A second pass, because a push_back can reallocate and ListItem holds
        // pointers rather than copies.
        rows_.reserve(rowLabels_.size());
        for (size_t i = 0; i < rowLabels_.size(); ++i) {
          fui::ListItem row;
          row.label = rowLabels_[i].c_str();
          row.subtitle = rowSubtitles_[i].c_str();
          row.value = rowValues_[i].empty() ? nullptr : rowValues_[i].c_str();
          row.actionValue = static_cast<int16_t>(i);
          rows_.push_back(row);
        }
        fittedTitleWidth_ = 0;

        // The clock time and nothing else. "SYNCED 14:32" and "NEVER SYNCED"
        // both pushed INSTAPAPER off its own header band, and the renderer
        // marks that overflow with U+2026 -- which these cuts have no glyph
        // for, so the title simply read "INSTAPA" with nothing to say it had
        // been cut. Found by looking at the render; a build cannot see it and
        // neither can a log.
        //
        // Measured afterwards, against a 448px band interior, and the numbers
        // are worth keeping because they say how little room there is:
        //
        //   INSTAPAPER @toybox_30                        292.8px
        //     + "SYNCED 14:32"                           487.6px  OVERFLOWS
        //     + "NEVER SYNCED"                           511.4px  OVERFLOWS
        //     + "14:32"                                  366.3px  fits, 82 spare
        //
        // The trap in taking that measurement: the right label draws with the
        // theme's smallText, and ToyboxTokens sets smallText.font = kUiFont --
        // the BODY slot, which under readingFaces() is reading_serif_14 and
        // not the small cut it reads like. Measured in toybox_10 the same
        // string comes to 110px and every combination "fits", which contradicts
        // what the panel actually did. Measure in the face the call site
        // RESOLVES, not the one its name suggests.
        //
        // An empty label is right rather than a placeholder: a queue with
        // articles in it has synced by definition, so "never" only ever
        // appears beside an empty list that already says what to do.
        // Show the total visible article count beside the last sync time in
        // the header right slot ("115 | 14:32"). Measure against the actual
        // header band width in smallText so narrow boards gracefully drop the
        // clock time instead of pushing INSTAPAPER off the band.
        const int visibleCount = static_cast<int>(rows_.size());
        const int16_t titleW = target.measureText(tokens.titleText.font, "INSTAPAPER", tokens.titleText).width;
        const int16_t rightRoom =
            static_cast<int16_t>(device.width - 2 * toybox::kMargin - titleW - 2 * toybox::kGutter);
        if (visibleCount > 0 && bridge_.lastSyncAt > 0) {
          const time_t when = static_cast<time_t>(bridge_.lastSyncAt);
          struct tm parts{};
          localtime_r(&when, &parts);
          std::snprintf(lastSyncLabel_, sizeof(lastSyncLabel_), "%d | %02d:%02d", visibleCount, parts.tm_hour,
                        parts.tm_min);
          if (target.measureText(tokens.smallText.font, lastSyncLabel_, tokens.smallText).width > rightRoom) {
            std::snprintf(lastSyncLabel_, sizeof(lastSyncLabel_), "%d", visibleCount);
          }
        } else if (visibleCount > 0) {
          std::snprintf(lastSyncLabel_, sizeof(lastSyncLabel_), "%d", visibleCount);
        } else if (bridge_.lastSyncAt > 0) {
          const time_t when = static_cast<time_t>(bridge_.lastSyncAt);
          struct tm parts{};
          localtime_r(&when, &parts);
          std::snprintf(lastSyncLabel_, sizeof(lastSyncLabel_), "%02d:%02d", parts.tm_hour, parts.tm_min);
        } else {
          lastSyncLabel_[0] = '\0';
        }
        rowsFitted_ = true;
      }

      // The same row height the list will draw with, from the same function.
      // Computing it a second time here is how a list scrolls by a different
      // number of rows than it shows.
      const int16_t rowHeight = instapaperui::queueRowHeight(target, tokens);
      visibleRows_ = fui::listVisibleRows(instapaperui::queueBand(device), rowHeight, tokens.listRowGap);
      if (visibleRows_ > 0) {
        const int maxTop = static_cast<int>(rows_.size()) - visibleRows_;
        if (topIndex_ > maxTop) topIndex_ = maxTop < 0 ? 0 : maxTop;
        if (topIndex_ < 0) topIndex_ = 0;
      }

      // Fit only the rows visible on this page, caching each fitted title so
      // revisiting a page never re-measures it.
      if (!rows_.empty()) {
        const int16_t titleWidth = instapaperui::queueTitleWidth(target, device, tokens, /*hasArchiveColumn=*/true);
        const int16_t bareTitleWidth =
            instapaperui::queueTitleWidth(target, device, tokens, /*hasArchiveColumn=*/true, /*hasValue=*/false);
        if (fittedTitleWidth_ != titleWidth) {
          std::fill(rowLabelFitted_.begin(), rowLabelFitted_.end(), 0);
          fittedTitleWidth_ = titleWidth;
        }
        const size_t firstVis = topIndex_ > 0 ? static_cast<size_t>(topIndex_) : 0;
        const size_t countVis = static_cast<size_t>(visibleRows_ > 0 ? visibleRows_ : 1);
        const size_t lastVis = std::min(rows_.size(), firstVis + countVis);
        bool anyUnfitted = false;
        for (size_t i = firstVis; i < lastVis; ++i) {
          if (!rowLabelFitted_[i]) {
            anyUnfitted = true;
            break;
          }
        }
        if (anyUnfitted) {
          library_.load();
          fui::TextStyle titleStyle = tokens.bodyText;
          titleStyle.maxLines = 1;
          for (size_t i = firstVis; i < lastVis; ++i) {
            if (rowLabelFitted_[i]) continue;
            const instapaper::Article* article = library_.find(rowIds_[i]);
            const char* title = (article != nullptr && !article->title.empty())
                                    ? article->title.c_str()
                                    : (article != nullptr ? article->domain.c_str() : "");
            const int16_t room = rowValues_[i].empty() ? bareTitleWidth : titleWidth;
            if (target.measureText(titleStyle.font, title, titleStyle).width <= room) {
              rowLabels_[i] = title;
            } else {
              rowLabels_[i] = toybox::fitLines(target, title, room, 1, titleStyle);
            }
            rows_[i].label = rowLabels_[i].c_str();
            rowLabelFitted_[i] = 1;
          }
        }
      }

      instapaperui::QueueModel model;
      model.items = rows_.empty() ? nullptr : rows_.data();
      model.count = static_cast<int>(rows_.size());
      // No selected row. An inverted row is read as a cursor, and there is
      // nothing here that can move one: the X4 Pro's Confirm is an unassigned
      // pin, so a cursor could be walked and never used. What the highlight
      // used to mark -- row 0 until a tap moved it -- was not a fact about the
      // queue at all. The position column already says which articles are
      // started.
      model.selected = -1;
      model.topIndex = topIndex_;
      model.lastSync = lastSyncLabel_;
      model.canUndoArchive = undoArchiveId_ != 0;
      // The account door appears only when there is an account to manage. On an
      // unpaired reader this stays null and the footer is exactly what it was:
      // a full-width SYNC that starts pairing.
      model.accountIcon = bridge_.paired ? &icon_account_32 : nullptr;
      model.archiveIcon = &icon_tick_24;
      model.sortLabel = rows_.size() > 1 ? (bridge_.oldestFirst ? "OLD" : "NEW") : nullptr;
      instapaperui::buildQueue(screen, model);
      what = "Instapaper queue";
      break;
    }
  }

  interactionsReady_ = true;
  toybox::reportOverflow(interactions_, what);
  const bool phaseChanged = !everShown_ || phase_ != lastShownPhase_;

  // The two side keys do different things on the two screens that use them, so
  // the hints have to say which. Everything else here is reached by tapping,
  // because four of the six logical buttons are unassigned pins on the X4 Pro
  // and a control only a key can reach is a control nobody can reach.
  //
  // Both devices this fork builds for have touch, and drawButtonHints() returns
  // early on any board that does, so these labels reach no panel today. Kept
  // because every app here passes them and a lone exception would read as an
  // oversight -- but do not reach for them to explain a key: on the queue the
  // side keys page the list, and the only thing that said otherwise was an
  // inverted row pretending to be a cursor, which is gone.
  const auto labels = mappedInput.mapLabels("Back", "", reading ? "Prev" : "Up", reading ? "Next" : "Down");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  if (reading) {
    displayReaderPage(target, grayBodyRect, grayBodyStyle, grayLineHeight, pageTop, overlayShown);
    const float prog = instapaper::progressFor(pageTop, visibleLines_, lineCount_);
    const int progressBp = std::clamp(static_cast<int>(prog * 10000.0f + 0.5f), 0, 9999);
    readerSession_.onRenderComplete(static_cast<uint32_t>(millis()), static_cast<int64_t>(nowOrZero()), progressBp);
  } else {
    renderer.displayBuffer();
  }

  // Stamped AFTER the panel has been written, so the settle window measures
  // from when a person could first have seen this screen rather than from when
  // the state changed. displayBuffer() blocks on the panel, so by here it is
  // showing.
  if (phaseChanged) {
    lastShownPhase_ = phase_;
    phaseShownAtMs_ = millis();
    everShown_ = true;
  }
}
