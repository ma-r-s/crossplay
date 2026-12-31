#include "WikipediaActivity.h"

#include <Arduino.h>
#include <Epub/hyphenation/Hyphenator.h>
#include <FontCacheManager.h>
#include <HalGPIO.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "../../CrossPointSettings.h"
#include "../../SilentRestart.h"
#include "../../activities/RenderLock.h"
#include "../../activities/reader/EpubReaderUtils.h"
#include "../../components/UITheme.h"
#include "../../fontIds.h"
#include "../../util/QrUtils.h"
#include "../Shelf.h"
#include "../ui/ToyboxKeyboard.h"
#include "../ui/ToyboxTheme.h"

namespace fui = freeink::ui;

namespace {

constexpr const char* kTag = "WIKI";
// The root pack's article cache, where it has always been; every other pack's
// is a folder inside it, "lang-<code>", which no numbered article and no file
// of the root's can be, so switching language keeps both.
constexpr const char* kCacheRoot = "/.crosspoint/wikipedia";
// Which pack was opened last: its folder name, empty for the root's.
constexpr const char* kChosenPath = "/.crosspoint/wikipedia/chosen";
constexpr const char* kInstallUrl = "https://crossplay.ma-r-s.com/wikipedia";
constexpr const char* kInstallUrlShown = "crossplay.ma-r-s.com/wikipedia";
constexpr int kCachedArticles = 32;
constexpr int16_t kPageSide = 18;
constexpr int16_t kPageTop = 6;
constexpr size_t kBuildMinHeap = 40 * 1024;
// A cue costs one panel waveform (about 680ms on the X4 Pro), and it is free
// only while real work runs underneath it. Which opens have that work is not
// a guess: see openLocator(), where the card's own cache answers it.

// "7,238,251"
void withCommas(char* out, const size_t cap, const uint32_t n) {
  char raw[16];
  snprintf(raw, sizeof(raw), "%lu", static_cast<unsigned long>(n));
  const size_t len = strlen(raw);
  size_t o = 0;
  for (size_t i = 0; i < len && o + 1 < cap; ++i) {
    if (i > 0 && (len - i) % 3 == 0 && o + 1 < cap) out[o++] = ',';
    out[o++] = raw[i];
  }
  out[o] = '\0';
}

// "2026-05-13" -> "MAY 2026". Caps, because the line is set in Jersey, which
// has no lowercase voice anywhere else in the fork.
void snapshotWords(char* out, const size_t cap, const std::string& snapshot) {
  std::string words = wikipedia::snapshotMonth(snapshot);
  for (char& c : words) {
    if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
  }
  snprintf(out, cap, "%s", words.c_str());
}

bool ensureDir(const char* path) { return Storage.exists(path) || Storage.mkdir(path); }

bool writeFile(const char* path, const std::string& data) {
  HalFile file;
  if (!Storage.openFileForWrite(kTag, path, file)) return false;
  const uint8_t* p = reinterpret_cast<const uint8_t*>(data.data());
  size_t done = 0;
  while (done < data.size()) {
    const size_t want = std::min<size_t>(4096, data.size() - done);
    if (file.write(p + done, want) != want) return false;
    done += want;
  }
  return true;
}

std::string readSmallFile(const char* path) {
  HalFile file;
  if (!Storage.exists(path) || !Storage.openFileForRead(kTag, path, file)) return {};
  const size_t size = file.size();
  if (size == 0 || size > 4096) return {};
  std::string out(size, '\0');
  if (file.read(out.data(), size) != static_cast<int>(size)) return {};
  return out;
}

// Removes a cache directory and the files it holds (one level deep is all it has).
void removeArticleCache(const std::string& dir) {
  const char* const names[] = {"/article.html", "/sections/0.bin", "/sections/0.bin.part"};
  for (const char* n : names) {
    const std::string p = dir + n;
    if (Storage.exists(p.c_str())) Storage.remove(p.c_str());
  }
  const std::string sections = dir + "/sections";
  if (Storage.exists(sections.c_str())) Storage.rmdir(sections.c_str());
  if (Storage.exists(dir.c_str())) Storage.rmdir(dir.c_str());
}

}  // namespace

std::unique_ptr<Activity> WikipediaActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<WikipediaActivity>(renderer, mappedInput);
}

WikipediaActivity::~WikipediaActivity() = default;

void WikipediaActivity::onEnter() {
  Activity::onEnter();
  if (returnToCaller_) {
    savedOrientation_ = renderer.getOrientation();
    if (savedOrientation_ != GfxRenderer::Orientation::Portrait) {
      renderer.setOrientation(GfxRenderer::Orientation::Portrait);
      restoreOrientationOnExit_ = true;
    }
  }
  // The shelf registers the toybox faces on the way in, but the restart after
  // a storage handoff (and a wake) lands here directly: on the panel every
  // Jersey string on the home was missing, the serif prose intact.
  toybox::ensureFonts(renderer);
  keyboardShown_ = false;
  pendingLookupTitle_ = wikipedia::cleanLookupTitle(initialTitle_);
  // No pack: the install screen. One: it opens as it always has, no chooser
  // for a choice of one. More: the chooser.
  showChooser();
}

bool WikipediaActivity::openPack(const int index, const bool enterSearch) {
  if (index < 0 || index >= static_cast<int>(packs_.size())) return false;
  // The render task reads the pack, the state and the strings below.
  RenderLock lock;
  closePack();
  const wikipedia::PackSummary& summary = packs_[index];
  packOpen_ = pack_.open(summary.dir);
  if (!packOpen_) {
    LOG_ERR(kTag, "pack in %s did not open", wikipedia::packPath(summary.dir).c_str());
    return false;
  }
  packIndex_ = index;
  state_ = wikipedia::State{};
  pack_.loadState(state_);
  const wikipedia::Manifest& m = pack_.manifest();
  char count[16];
  withCommas(count, sizeof(count), m.articles);
  char when[32];
  snapshotWords(when, sizeof(when), m.snapshot);
  footer_ = std::string(count) + " ARTICLES, " + when;
  partsLine_.clear();
  if (pack_.shardsPresent() < pack_.shardsTotal()) {
    char line[64];
    snprintf(line, sizeof(line), "%d OF %d PARTS ON THE CARD", pack_.shardsPresent(), pack_.shardsTotal());
    partsLine_ = line;
  }
  factsHeading_ = wikipedia::factsHeading(m);
  // The search keyboard types the pack's letters: a German pack's titles
  // have umlauts and an eszett, which the English keys cannot reach.
  const std::string lang = wikipedia::packLanguage(m);
  lang_ = lang;
  keyboard_ = lang == "de"   ? fui::KeyboardLayoutId::QwertzDe
              : lang == "fr" ? fui::KeyboardLayoutId::AzertyFr
              : lang == "es" ? fui::KeyboardLayoutId::SpanishEs
                             : fui::KeyboardLayoutId::QwertyEn;
  shifted_ = false;
  symbols_ = false;
  if (packs_.size() > 1) {
    std::string code = m.pack;
    for (char& c : code) {
      if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    }
    bandTitle_ = "WIKIPEDIA " + code;
  } else {
    bandTitle_ = "WIKIPEDIA";
  }
  // The root pack's cache is where it always was; every other pack's is a
  // folder of it that no numbered article and no file of the root's can be.
  cacheRoot_ = summary.dir.empty() ? std::string(kCacheRoot) : std::string(kCacheRoot) + "/lang-" + summary.dir;
  // A cache laid out from another pack must not answer for this one: the
  // build too, since one snapshot was built three times in one evening and
  // the article behind a locator moved each time.
  const std::string markerPath = cacheRoot_ + "/pack";
  const std::string lruPath = cacheRoot_ + "/lru";
  const std::string marker = m.pack + " " + m.snapshot + " " + m.built;
  if (readSmallFile(markerPath.c_str()) != marker) {
    const std::string lru = readSmallFile(lruPath.c_str());
    size_t pos = 0;
    while (pos < lru.size()) {
      const size_t nl = lru.find('\n', pos);
      const std::string id = lru.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
      if (!id.empty()) removeArticleCache(cacheRoot_ + "/" + id);
      if (nl == std::string::npos) break;
      pos = nl + 1;
    }
    ensureDir("/.crosspoint");
    ensureDir(kCacheRoot);
    ensureDir(cacheRoot_.c_str());
    writeFile(lruPath.c_str(), "");
    writeFile(markerPath.c_str(), marker);
  }
  if (packs_.size() > 1) {
    ensureDir("/.crosspoint");
    ensureDir(kCacheRoot);
    writeFile(kChosenPath, "dir:" + summary.dir);
  }
  LOG_INF(kTag, "opened %s, %d pack(s) on the card", wikipedia::packPath(summary.dir).c_str(),
          static_cast<int>(packs_.size()));
  lock.unlock();
  if (enterSearch) go(View::Search);
  return true;
}

void WikipediaActivity::openPendingLookup() {
  if (pendingLookupTitle_.empty()) return;
  std::string title = std::move(pendingLookupTitle_);
  pendingLookupTitle_.clear();
  openTitle(title);
}

void WikipediaActivity::closePack() {
  if (packOpen_) saveState();
  closeArticle();
  history_.clear();
  query_.clear();
  results_.clear();
  keyboardShown_ = false;
  // the last pack's keyboard may have had other keys in other places
  kbInteractions_.beginPublishCycle();
  kbInteractions_.publish();
  pack_.close();
  packOpen_ = false;
  packIndex_ = -1;
  state_ = wikipedia::State{};
}

void WikipediaActivity::showChooser() {
  RenderLock lock;
  closePack();
  partsLine_.clear();
  // What the cards say: the continue titles were read with the manifests,
  // and a pack left a moment ago has a newer one on the card.
  packs_ = wikipedia::Pack::discover();
  if (packs_.size() <= 1) {
    lock.unlock();
    if (packs_.empty()) {
      enterInstall();
    } else if (!openPack(0, pendingLookupTitle_.empty())) {
      enterInstall(packs_[0].pack);
    } else {
      openPendingLookup();
    }
    return;
  }
  if (!pendingLookupTitle_.empty() && !preferredLanguage_.empty()) {
    const int matched = wikipedia::matchPackForLanguage(packs_, preferredLanguage_);
    if (matched >= 0) {
      lock.unlock();
      if (!openPack(matched, false)) {
        enterInstall(packs_[matched].pack);
      } else {
        openPendingLookup();
      }
      return;
    }
  }
  packDetails_.clear();
  packCodes_.clear();
  const std::string chosen = readSmallFile(kChosenPath);
  chosenRow_ = -1;
  for (const auto& p : packs_) {
    if (chosen == "dir:" + p.dir) chosenRow_ = static_cast<int>(packDetails_.size());
    char count[16];
    withCommas(count, sizeof(count), p.articles);
    char when[32];
    snapshotWords(when, sizeof(when), p.snapshot);
    packDetails_.push_back(std::string(count) + " ARTICLES, " + when);
    std::string code = p.pack;
    for (char& c : code) {
      if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    }
    packCodes_.push_back(code);
  }
  LOG_INF(kTag, "chooser: %d packs, last opened row %d", static_cast<int>(packs_.size()), chosenRow_);
  lock.unlock();
  go(View::Chooser);
}

void WikipediaActivity::onExit() {
  if (usbActive_) leaveInstall();
  closePack();
  if (restoreOrientationOnExit_) {
    renderer.setOrientation(savedOrientation_);
    restoreOrientationOnExit_ = false;
  }
  Activity::onExit();
}

bool WikipediaActivity::skipLoopDelay() {
  return view_ == View::Article && section_ && section_->isBuilding() && !section_->isBuildComplete();
}

std::string WikipediaActivity::hyphenated(const std::string& title, const std::string& lang) {
  Hyphenator::setPreferredLanguage(lang);
  std::string out;
  out.reserve(title.size() + 24);
  size_t start = 0;
  while (start <= title.size()) {
    size_t end = title.find(' ', start);
    if (end == std::string::npos) end = title.size();
    // Each run between a hyphen or a slash is a word of its own to the
    // patterns: "Aufmerksamkeitsdefizit-/Hyperaktivitaetsstoerung" whole got
    // no break at all, and the screens split it between two letters. A break
    // after the hyphen or the slash is the screens' own to take.
    size_t seg = start;
    while (seg < end) {
      size_t cut = title.find_first_of("-/", seg);
      if (cut == std::string::npos || cut > end) cut = end;
      const std::string word = title.substr(seg, cut - seg);
      size_t taken = 0;
      for (const auto& at : Hyphenator::breakOffsets(word, false)) {
        if (!at.requiresInsertedHyphen || at.byteOffset <= taken || at.byteOffset >= word.size()) continue;
        out.append(word, taken, at.byteOffset - taken);
        out += "\xC2\xAD";
        taken = at.byteOffset;
      }
      out.append(word, taken, std::string::npos);
      if (cut < end) out += title[cut];
      seg = cut + 1;
    }
    if (end == title.size()) break;
    out += ' ';
    start = end + 1;
  }
  return out;
}

void WikipediaActivity::go(const View next) {
  view_ = next;
  interactionsReady_ = false;
  if (next == View::Search) kbGate_.arm();
  requestUpdate();
}

void WikipediaActivity::showNotice(const char* headline, const char* body, const char* actionLabel,
                                   const fui::ActionId action) {
  noticeHead_ = headline;
  noticeBody_ = body;
  noticeAction_ = actionLabel;
  noticeActionId_ = action;
  go(View::Notice);
}

// ---------------------------------------------------------------- search

void WikipediaActivity::refreshResults() {
  results_.clear();
  if (query_.empty() || !packOpen_) return;
  // One past the panel's worth, so the screen can say there are more.
  pack_.prefix(query_, wikiui::kMaxResults + 1, results_);
}

void WikipediaActivity::handleKey(const int value) {
  const fui::KeyboardLayout& layout = fui::builtinKeyboardLayout(keyboard_, shifted_, symbols_, true, false);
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
    case fui::QWERTY_KEY_ENTER:
      // GO means "done typing": the keyboard goes down and the matches get
      // the panel. It used to open the first match, which for "albert" was
      // Albert A. Michelson.
      keyboardShown_ = false;
      break;
    case fui::QWERTY_KEY_BACKSPACE: {
      if (query_.empty()) break;
      size_t pos = query_.size() - 1;
      while (pos > 0 && (static_cast<uint8_t>(query_[pos]) & 0xC0) == 0x80) --pos;
      query_.erase(pos);
      refreshResults();
      break;
    }
    default: {
      const char* out = fui::keyboardOutputFor(layout, static_cast<int16_t>(value));
      if (!out) return;
      if (query_.size() + strlen(out) > 120) return;
      query_ += out;
      if (shifted_ && !symbols_) shifted_ = false;
      refreshResults();
      break;
    }
  }
  requestUpdate();
}

void WikipediaActivity::noticeAbout(const char* headline, const char* fmt, const std::string& title) {
  char body[200];
  snprintf(body, sizeof(body), fmt, title.c_str());
  showNotice(headline, body, "BACK", wikiui::ActionBack);
}

void WikipediaActivity::openTitle(const std::string& title) {
  wikipedia::IndexEntry entry;
  if (!pack_.find(title, entry)) {
    LOG_INF(kTag, "no article called \"%s\"", title.c_str());
    if (returnToCaller_) {
      size_t len = std::min<size_t>(title.size(), 120);
      if (title.size() > 120) {
        while (len > 0 && (static_cast<uint8_t>(title[len]) & 0xC0) == 0x80) --len;
      }
      query_.assign(title, 0, len);
      refreshResults();
    }
    noticeAbout("NOT FOUND", tr(STR_WIKI_NO_ARTICLE_FMT), title);
    return;
  }
  if (!pack_.onCard(entry.locator)) {
    LOG_INF(kTag, "\"%s\" is not on the card", title.c_str());
    noticeAbout("NOT YET", tr(STR_WIKI_NOT_ON_CARD_FMT), title);
    return;
  }
  openLocator(entry.locator, 0, "", entry.title);
}

void WikipediaActivity::openRandom() {
  wikipedia::IndexEntry entry;
  if (!pack_.random(entry)) {
    showNotice("NOTHING YET", tr(STR_WIKI_NOT_ON_CARD), "BACK", wikiui::ActionBack);
    return;
  }
  openLocator(entry.locator, 0, "", entry.title);
}

fui::Rect WikipediaActivity::keyboardRect() const {
  return toybox::searchKeyboardRect(renderer, fui::builtinKeyboardLayout(keyboard_, shifted_, symbols_, true, false));
}

// The keyboard has its own table: it registers more hit rects than a toybox
// screen holds, and it is routed first. Weather draws the same one
// (ui/ToyboxKeyboard.h).
void WikipediaActivity::drawKeyboard() {
  toybox::drawSearchKeyboard(renderer, fui::builtinKeyboardLayout(keyboard_, shifted_, symbols_, true, false), symbols_,
                             wikiui::ActionKey, kbInteractions_);
  kbGate_.markBuilt();
}

// --------------------------------------------------------------- article

// What staging and laying out this many bytes took last time, scaled. Zero
// until an open has been timed, so the first article of a session never waits
// on a cue.
// The article's own band, with the title and an empty page, pushed with a
// DEFERRED refresh: the panel spends its ~700ms waveform showing this while
// this core stages the html and lays the first page out. The cost is one
// waveform, and it is only free while the work behind it lasts at least that
// long, so short articles skip it and simply appear (see kCueBytes).
void WikipediaActivity::paintOpeningCue(const std::string& title) {
  // A blocking cue would be pure added wait, which is the one thing asked not
  // to happen. Panels that cannot defer therefore get no cue.
  if (!renderer.supportsAsyncRefresh()) return;
  renderer.clearScreen();
  const int readerFont = SETTINGS.getReaderFontId();
  // Noto Sans is the only built-in family since CrossPoint 2.0 moved the serif
  // to the SD card, so its 12 is the reader's own small cut.
  const int readerSmall = NOTOSANS_12_FONT_ID;
  fui::GfxRendererTarget target = toybox::makeTarget(renderer, toybox::Faces{readerSmall, readerFont, readerFont});
  const fui::InputSnapshot noInput{};
  // Its own interactions: the cue is not touchable, and the render that
  // follows publishes the real ones a moment later.
  toybox::Interactions untouched;
  toybox::Frame frame(target, target.deviceContext(), noInput, untouched);
  toybox::Screen screen(frame);
  const std::string shown = hyphenated(title, lang_);
  wikiui::ArticleChromeModel chrome;
  chrome.title = shown.c_str();
  chrome.contents = false;  // nothing to jump to until the layout exists
  // The same builder render() uses, so the rect it returns is the viewport the
  // page will be laid out for; the contents icon does not move it.
  cueBody_ = wikiui::buildArticleChrome(screen, chrome);
  wikiui::ArticleFooterModel foot;
  foot.left = tr(STR_LOADING);
  wikiui::buildArticleFooter(screen, foot);
  renderer.displayBufferAsync();
  cuePainted_ = true;
}

bool WikipediaActivity::stageArticle(const uint32_t locator) {
  const char* error = nullptr;
  if (!pack_.readArticle(locator, article_, &error)) {
    LOG_ERR(kTag, "article %lu: %s", static_cast<unsigned long>(locator), error ? error : "");
    return false;
  }
  // Everything from here is proportional to the article: the staging write,
  // then the parse and layout in render(). That is what the cue hides, and
  // only when the last open says there is enough of it to hide.
  cacheDir_ = cacheRoot_ + "/" + std::to_string(locator);
  if (!ensureDir("/.crosspoint") || !ensureDir(kCacheRoot) || !ensureDir(cacheRoot_.c_str()) ||
      !ensureDir(cacheDir_.c_str())) {
    return false;
  }
  const std::string html = cacheDir_ + "/article.html";
  // The band carries the title, so the h1 inside the page would say it twice;
  // it stays only for a title the band cannot hold whole, which is the running
  // head's one permitted cut. Measured, not counted: "Hochleistungsfluessig-
  // keitschromatographie" is 41 bytes and was cut on one line with the h1 gone.
  const bool keepH1 = !bandHoldsTitle();
  const size_t h1 = keepH1 ? std::string::npos : article_.xhtml.find("<h1>");
  const size_t h1End = h1 == std::string::npos ? std::string::npos : article_.xhtml.find("</h1>", h1);
  const size_t stripped = h1End == std::string::npos ? 0 : h1End + 5 - h1;
  bool fresh = true;
  {
    HalFile file;
    if (Storage.exists(html.c_str()) && Storage.openFileForRead(kTag, html.c_str(), file)) {
      // Staged without its h1, so a match is "smaller by that much"; any
      // other size means a different article or a torn write.
      fresh = file.size() != article_.xhtml.size() - stripped;
    }
  }
  stagedFresh_ = fresh;
  if (fresh) {
    std::string staged = article_.xhtml;
    if (stripped) staged.erase(h1, stripped);
    if (!writeFile(html.c_str(), staged)) return false;
  }
  // Most recently used first; the tail is pruned.
  const std::string lruPath = cacheRoot_ + "/lru";
  std::string lru = readSmallFile(lruPath.c_str());
  const std::string id = std::to_string(locator);
  std::string rebuilt = id + "\n";
  int kept = 1;
  size_t pos = 0;
  while (pos < lru.size()) {
    const size_t nl = lru.find('\n', pos);
    const std::string entry = lru.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
    if (!entry.empty() && entry != id) {
      if (kept < kCachedArticles) {
        rebuilt += entry + "\n";
        ++kept;
      } else {
        removeArticleCache(cacheRoot_ + "/" + entry);
      }
    }
    if (nl == std::string::npos) break;
    pos = nl + 1;
  }
  writeFile(lruPath.c_str(), rebuilt);
  return true;
}

bool WikipediaActivity::bandHoldsTitle() {
  // The faces render() binds for an article, and a screen that draws nothing.
  const int readerFont = SETTINGS.getReaderFontId();
  fui::GfxRendererTarget target =
      toybox::makeTarget(renderer, toybox::Faces{NOTOSANS_12_FONT_ID, readerFont, readerFont});
  const fui::InputSnapshot noInput{};
  toybox::Interactions untouched;
  toybox::Frame frame(target, target.deviceContext(), noInput, untouched);
  toybox::Screen screen(frame);
  const std::string title = hyphenated(article_.title, lang_);
  wikiui::ArticleChromeModel model;
  model.title = title.c_str();
  model.contents = !article_.headings.empty();
  const bool whole = wikiui::articleTitleWhole(screen, model);
  if (!whole) LOG_INF(kTag, "the band cuts \"%s\"; the page keeps its h1", article_.title.c_str());
  return whole;
}

bool WikipediaActivity::openLocator(const uint32_t locator, const int page, const std::string& anchor,
                                    const std::string& title) {
  // The render task may be mid-layout on the old section; the lock is what the
  // reader takes before touching its own.
  RenderLock lock;
  closeArticle();
  // MEASURED on an X4 Pro (unit 82:60, 2026-09-20), which is what decides the
  // cue rather than a prediction: an article read from the pack and laid out
  // for the first time costs 600 to 800ms (10 KB: 447 + 326; 23 KB: 201 + 420),
  // against a panel waveform of about 680ms. The same article opened again off
  // the card's cache costs about 190ms and no layout at all. So the question
  // is not how big the article is, it is whether this device has ever laid it
  // out: the cache file is the answer, and it is right on the FIRST open,
  // which is the one a prediction can never be.
  const std::string staged = cacheRoot_ + "/" + std::to_string(locator) + "/article.html";
  const bool cached = Storage.exists(staged.c_str());
  if (!cached) paintOpeningCue(title);
  const uint32_t stageStart = millis();
  if (!stageArticle(locator)) {
    if (cuePainted_) {
      // The cue is on the waveform and the notice is about to draw over it.
      renderer.waitRefreshComplete();
      cuePainted_ = false;
    }
    showNotice("SORRY", tr(STR_WIKI_OPEN_FAILED), "BACK", wikiui::ActionBack);
    return false;
  }
  stageMs_ = millis() - stageStart;
  LOG_INF(kTag, "PERF open %lu: %u bytes, stage %lums, %s, cue %s", static_cast<unsigned long>(locator),
          static_cast<unsigned>(article_.xhtml.size()), static_cast<unsigned long>(stageMs_),
          cached ? "cached" : "fresh", cuePainted_ ? "yes" : "no");
  locator_ = locator;
  targetPage_ = page;
  buildLogged_ = false;
  buildMs_ = 0;
  pendingAnchor_ = anchor;
  buildFailed_ = false;
  headingPages_.assign(article_.headings.size(), -1);
  headingPagesFinal_ = false;
  layOutUnderCue();
  state_.touch({article_.title, locator});
  state_.current = {article_.title, locator};
  state_.currentPage = page;
  saveState();
  go(View::Article);
  return true;
}

void WikipediaActivity::closeArticle() {
  section_.reset();
  links_.clear();
  article_ = wikipedia::Article{};
}

// Lays out up to the page or anchor wanted, creating the section on first use.
// Called from render(), which owns the geometry the spec is made from.
bool WikipediaActivity::ensureBuilt() {
  if (!section_) return false;
  while (section_->isBuilding() && !section_->isBuildComplete()) {
    if (!pendingAnchor_.empty()) {
      if (section_->findAnchor(pendingAnchor_)) break;
    } else if (section_->pageCount > targetPage_) {
      break;
    }
    if (!section_->buildSomeMore(8)) {
      buildFailed_ = true;
      return false;
    }
  }
  if (!pendingAnchor_.empty()) {
    if (const auto p = section_->findAnchor(pendingAnchor_)) targetPage_ = *p;
    pendingAnchor_.clear();
  }
  if (section_->pageCount > 0 && targetPage_ >= section_->pageCount) targetPage_ = section_->pageCount - 1;
  if (targetPage_ < 0) targetPage_ = 0;
  section_->currentPage = targetPage_;
  return true;
}

void WikipediaActivity::turnPage(const int delta) {
  RenderLock lock;
  if (!section_) return;
  int next = section_->currentPage + delta;
  if (next < 0) next = 0;
  if (section_->isBuildComplete() && next >= section_->pageCount) return;
  targetPage_ = next;
  state_.currentPage = next;
  requestUpdate();
}

void WikipediaActivity::pushHistory() {
  if (!section_) return;
  if (static_cast<int>(history_.size()) >= kHistoryDepth) history_.erase(history_.begin());
  history_.push_back({locator_, section_->currentPage, article_.title});
}

void WikipediaActivity::popHistory() {
  if (history_.empty()) {
    closeArticle();
    if (returnToCaller_) {
      finish();
    } else {
      go(View::Search);
    }
    return;
  }
  const Visit back = history_.back();
  history_.pop_back();
  openLocator(back.locator, back.page, "", back.title);
}

void WikipediaActivity::refreshHeadingPages() {
  if (!section_ || headingPagesFinal_) return;
  bool all = true;
  for (size_t i = 0; i < headingPages_.size(); ++i) {
    if (headingPages_[i] >= 0) continue;
    const std::string anchor = "s" + std::to_string(i + 1);
    if (const auto p = section_->findAnchor(anchor)) {
      headingPages_[i] = *p;
    } else {
      all = false;
    }
  }
  headingPagesFinal_ = all && section_->isBuildComplete();
}

int WikipediaActivity::headingForPage(const int page) const {
  int best = -1;
  for (size_t i = 0; i < headingPages_.size(); ++i) {
    if (headingPages_[i] >= 0 && headingPages_[i] <= page) best = static_cast<int>(i);
  }
  return best;
}

void WikipediaActivity::ensureSection(const fui::Rect& body) {
  if (section_) return;
  const uint16_t viewportWidth = static_cast<uint16_t>(body.width - kPageSide * 2);
  const uint16_t viewportHeight = static_cast<uint16_t>(body.height - kPageTop);
  ReaderRenderSpec spec = SETTINGS.readerRenderSpec(viewportWidth, viewportHeight);
  spec.embeddedStyle = false;
  // Ragged right, whatever the reader's setting for books: Wikipedia prose
  // is link-dense and name-dense on a 28-character measure, and two cold
  // reviews found rivers a fifth of the measure wide even with hyphenation
  // on. Hyphenation stays on; it tidies a ragged edge too.
  spec.paragraphAlignment = CrossPointSettings::LEFT_ALIGN;
  spec.hyphenationEnabled = true;
  // In a long article every prose section starts a fresh page. Quick facts
  // flows on after the lead: a grid on its own page left the first page
  // turn a third empty, which reads as the article having ended.
  std::vector<std::string> anchors;
  if (article_.xhtml.size() > kFreshPageBytes) {
    anchors.reserve(article_.headings.size());
    for (size_t i = 0; i < article_.headings.size(); ++i) {
      if (article_.headings[i] == factsHeading_) continue;
      anchors.push_back("s" + std::to_string(i + 1));
    }
  }
  section_ = makeUniqueNoThrow<Section>(cacheDir_ + "/article.html", cacheDir_, 0, renderer, std::move(anchors), false);
  if (section_) section_->setStandaloneLanguage(wikipedia::packLanguage(pack_.manifest()));
  if (!section_) {
    LOG_ERR(kTag, "OOM: Section");
    buildFailed_ = true;
  } else if (!section_->loadSectionFile(spec) || section_->isPartial()) {
    if (!section_->startBuild(spec, nullptr)) {
      LOG_ERR(kTag, "layout could not start");
      buildFailed_ = true;
    }
  }
}

// The whole point of the cue: the panel is busy for about 680ms after
// displayBufferAsync() returns, and this is the work that goes into that
// window. Before, render() waited for the waveform FIRST and only then laid
// the page out, so the cue could only ever add to the wait; the article was
// already decompressed by the time it was painted, and the layout came after
// it. Now the read happens under the cue and so does this.
void WikipediaActivity::layOutUnderCue() {
  if (!cuePainted_ || buildFailed_) return;
  const uint32_t start = millis();
  ensureSection(cueBody_);
  if (!buildFailed_) ensureBuilt();
  buildMs_ = millis() - start;
}

void WikipediaActivity::renderArticle(toybox::Screen& screen) {
  const std::string title = hyphenated(article_.title, lang_);
  wikiui::ArticleChromeModel model;
  model.title = title.c_str();
  model.contents = !article_.headings.empty();
  const fui::Rect body = wikiui::buildArticleChrome(screen, model);

  const int pageX = body.x + kPageSide;
  const int pageY = body.y + kPageTop;

  ensureSection(body);
  {
    // The other half of an open: the parse and the layout up to the page
    // being shown. Logged once per article, beside the stage time.
    const uint32_t buildStart = millis();
    if (!buildFailed_) ensureBuilt();
    if (!buildLogged_) {
      buildLogged_ = true;
      // Zero here when layOutUnderCue() already did it, which is the point.
      const uint32_t buildMs = buildMs_ + (millis() - buildStart);
      LOG_INF(kTag, "PERF build %lu: %lums to page %d%s; %s, open total %lums", static_cast<unsigned long>(locator_),
              static_cast<unsigned long>(buildMs), targetPage_ + 1,
              section_ && section_->isBuildComplete() ? ", complete" : "", stagedFresh_ ? "fresh" : "cached",
              static_cast<unsigned long>(stageMs_ + buildMs));
    }
  }

  links_.clear();
  if (section_ && !buildFailed_ && section_->pageCount > 0) {
    auto page = section_->loadPage(section_->currentPage);
    if (page) {
      links_ = std::move(page->links);
      linkMarginLeft_ = pageX;
      linkMarginTop_ = pageY;
      const int fontId = SETTINGS.getReaderFontId();
      auto* fcm = renderer.getFontCacheManager();
      auto scope = fcm->createPrewarmScope();
      page->render(renderer, fontId, pageX, pageY);
      scope.endScanAndPrewarm();
      page->render(renderer, fontId, pageX, pageY);
    }
  }
  // The footer, once the layout has said which page this is.
  char left[32] = "";
  char right[96] = "";
  // A section read back from its cache is complete without ever having built.
  const bool total = section_ && !buildFailed_ && (!section_->isBuilding() || section_->isBuildComplete());
  if (section_ && !buildFailed_) {
    refreshHeadingPages();
    const int shown = section_->currentPage + 1;
    if (total) {
      snprintf(left, sizeof(left), "%d of %d", shown, section_->pageCount);
    } else {
      snprintf(left, sizeof(left), "page %d", shown);
    }
    const int h = headingForPage(section_->currentPage);
    if (h >= 0 && h < static_cast<int>(article_.headings.size())) {
      snprintf(right, sizeof(right), "%s", article_.headings[h].c_str());
    }
  }
  wikiui::ArticleFooterModel footer;
  footer.left = left;
  footer.right = right;
  if (section_ && !buildFailed_) {
    footer.page = section_->currentPage + 1;
    footer.total = total ? section_->pageCount : 0;
  }
  wikiui::buildArticleFooter(screen, footer);
}

void WikipediaActivity::saveState() {
  if (!packOpen_) return;
  pack_.saveState(state_);
}

void WikipediaActivity::pruneCache() {}

// --------------------------------------------------------------- install

void WikipediaActivity::enterInstall(const std::string& failedPack) {
  // Everything the page needs to know, written before the card changes hands;
  // then no file of ours stays open while the host owns the card. Not the
  // free space: counting it walks the whole FAT (seven seconds on a 16 GB
  // card, before this screen could draw a thing), and the page sizes the copy
  // from the manifest and never reads the number.
  // "want" is the pack whose door opened this screen, or the one that would
  // not open, so the page offers it first; from the chooser or an empty card
  // the page asks.
  std::string want = packOpen_ ? pack_.manifest().pack : failedPack;
  const bool known = packOpen_ && packIndex_ >= 0 && packIndex_ < static_cast<int>(packs_.size());
  std::string line = wikipedia::installLine(packs_, known ? &packs_[packIndex_] : nullptr, packOpen_ ? "" : failedPack);
  wikipedia::Pack::writeInstallJson(wikipedia::installJson(packs_, want.c_str(), CROSSPOINT_VERSION, "X4 Pro"));
  LOG_INF(kTag, "install screen: want \"%s\", %d pack(s) on the card", want.c_str(), static_cast<int>(packs_.size()));
  {
    RenderLock lock;
    closePack();
    installLine_ = std::move(line);
    installWant_ = std::move(want);
  }
  startUsbDrive();
}

// Retry keeps what the screen and install.json already say: the pack is
// closed by now, so recomputing them would forget which one was asked for.
void WikipediaActivity::startUsbDrive() {
  LOG_INF(kTag, "USB drive for the page, asking for \"%s\"", installWant_.c_str());
  view_ = View::Install;
  interactionsReady_ = false;
  requestUpdateAndWait();
  if (!Storage.beginUsbDrive()) {
    LOG_ERR(kTag, "USB drive did not start");
    stage_ = wikiui::InstallModel::Stage::Failed;
  } else {
    usbActive_ = true;
    stage_ = wikiui::InstallModel::Stage::Waiting;
  }
  stageAt_ = millis();
  requestUpdate();
}

// Only reached when something outside this screen's loop ended the activity
// while the card was handed over. endUsbDrive() cannot remount the card (the
// SDK needs the reboot), so restart rather than leave a device where every
// SD open fails until someone power-cycles it. A deep sleep in progress makes
// the helper return, and its wake is a chip reset that remounts anyway.
void WikipediaActivity::leaveInstall() {
  if (!usbActive_) return;
  Storage.endUsbDrive();
  usbActive_ = false;
  restartToHomeAfterStorageHandoff();
}

// ------------------------------------------------------------------ loop

void WikipediaActivity::routeAction(const int action, const int value) {
  switch (action) {
    case wikiui::ActionResult:
      if (value >= 0 && value < static_cast<int>(results_.size())) {
        const auto entry = results_[value];
        if (!pack_.onCard(entry.locator)) {
          LOG_INF(kTag, "\"%s\" is not on the card", entry.title.c_str());
          noticeAbout("NOT YET", tr(STR_WIKI_NOT_ON_CARD_FMT), entry.title);
        } else {
          history_.clear();
          openLocator(entry.locator, 0, "", entry.title);
        }
      }
      return;
    case wikiui::ActionRecent:
      if (value >= 0 && value < wikiui::kMaxRecent && recentRows_[value] >= 0 &&
          recentRows_[value] < static_cast<int>(state_.recent.size())) {
        history_.clear();
        openLocator(state_.recent[recentRows_[value]].locator, 0, "", state_.recent[recentRows_[value]].title);
      }
      return;
    case wikiui::ActionContinue:
      history_.clear();
      openLocator(state_.current.locator, state_.currentPage, "", state_.current.title);
      return;
    case wikiui::ActionRandom:
      history_.clear();
      openRandom();
      return;
    case wikiui::ActionClearRecent:
      // The trail only: CONTINUE is where you are reading, not a record.
      LOG_INF(kTag, "recent cleared (%u)", static_cast<unsigned>(state_.recent.size()));
      state_.recent.clear();
      saveState();
      requestUpdate();
      return;
    case wikiui::ActionClear:
      // The X closes the search: the text goes and the keyboard with it.
      keyboardShown_ = false;
      query_.clear();
      results_.clear();
      requestUpdate();
      return;
    case wikiui::ActionField:
      if (!keyboardShown_) {
        keyboardShown_ = true;
        kbGate_.arm();
        requestUpdate();
      }
      return;
    case wikiui::ActionInstall:
      enterInstall();
      return;
    case wikiui::ActionPack:
      // A language that will not open is a pack the page can repair, as it
      // is when it is the only one on the card: the install screen names it
      // and the page copies what is missing.
      if (value >= 0 && value < static_cast<int>(packs_.size())) {
        if (!openPack(value, pendingLookupTitle_.empty())) {
          LOG_INF(kTag, "chooser: %s did not open, to the install screen", packs_[value].pack.c_str());
          enterInstall(packs_[value].pack);
        } else {
          openPendingLookup();
        }
      }
      return;
    case wikiui::ActionLanguages:
      showChooser();
      return;
    case wikiui::ActionContents:
      if (view_ == View::Article && !article_.headings.empty()) {
        refreshHeadingPages();
        // Row 0 is TOP; heading h is row h + 1. Open on the window holding
        // the section the page is in.
        const int row = (section_ ? headingForPage(section_->currentPage) : -1) + 1;
        contentsFirst_ = (row / wikiui::kContentsRows) * wikiui::kContentsRows;
        go(View::Contents);
      }
      return;
    case wikiui::ActionHeading:
      if (value == 0) {
        targetPage_ = 0;
        pendingAnchor_.clear();
        go(View::Article);
      } else if (value > 0 && value <= static_cast<int>(article_.headings.size())) {
        const int h = value - 1;
        pendingAnchor_ = "s" + std::to_string(h + 1);
        if (h < static_cast<int>(headingPages_.size()) && headingPages_[h] >= 0) {
          targetPage_ = headingPages_[h];
          pendingAnchor_.clear();
        }
        go(View::Article);
      }
      return;
    case wikiui::ActionClose:
      go(View::Article);
      return;
    case wikiui::ActionMore: {
      // The next window starts after what the last render fitted.
      const int count = static_cast<int>(article_.headings.size()) + 1;
      const int step = contentsShown_ > 0 ? contentsShown_ : wikiui::kContentsRows;
      contentsFirst_ = contentsFirst_ + step < count ? contentsFirst_ + step : 0;
      requestUpdate();
      return;
    }
    case wikiui::ActionPrevious:
      saveState();
      popHistory();
      return;
    case wikiui::ActionRetry:
      startUsbDrive();
      return;
    case wikiui::ActionBack:
      if (section_) {
        go(View::Article);
      } else if (!packOpen_ && packs_.size() > 1) {
        go(View::Chooser);
      } else {
        go(View::Search);
      }
      return;
    default:
      return;
  }
}

void WikipediaActivity::loop() {
  // The half megabyte an article needs, read once the search screen is on
  // the panel rather than before it: the open used to wait on it.
  if (packOpen_ && interactionsReady_ && !pack_.isWarm()) pack_.warm();
  if (view_ == View::Install) {
    if (restartRequested_) return;
    const auto state = Storage.usbDriveState();
    if (usbActive_) {
      if (state == UsbDriveState::Connected && stage_ != wikiui::InstallModel::Stage::Connected) {
        stage_ = wikiui::InstallModel::Stage::Connected;
        requestUpdate();
      } else if (state == UsbDriveState::Ejected || state == UsbDriveState::Disconnected) {
        // The host let go: come back into this app on the pack it wrote.
        restartRequested_ = true;
        Storage.endUsbDrive();
        usbActive_ = false;
        delay(20);
        restartToAppAfterStorageHandoff();
        return;
      } else if (state == UsbDriveState::IoError && stage_ != wikiui::InstallModel::Stage::Failed) {
        LOG_ERR(kTag, "USB drive I/O error");
        Storage.disconnectUsbDriveHost();
        stage_ = wikiui::InstallModel::Stage::Failed;
        requestUpdate();
      }
      // The cable pulled without an eject: the USB stack keeps saying
      // "mounted" (nothing on this bus tells it the plug is gone), so the
      // screen said Connected forever and every tap did nothing, until the
      // power button. The board's USB-detect line knows. Two seconds, so a
      // glitch on the line is not a restart; then back into the app on
      // whatever parts the page had written, which it names on its screen.
      if (stage_ == wikiui::InstallModel::Stage::Connected) {
        if (gpio.isUsbConnected()) {
          cableOutAt_ = 0;
        } else if (cableOutAt_ == 0) {
          cableOutAt_ = millis();
        } else if (millis() - cableOutAt_ >= kCableOutMs) {
          LOG_INF(kTag, "cable out without an eject; restarting on what arrived");
          restartRequested_ = true;
          Storage.endUsbDrive();
          usbActive_ = false;
          delay(20);
          restartToAppAfterStorageHandoff();
          return;
        }
      }
      // No host in half an hour: the card is still handed over, so a restart
      // is the only way to remount it. Home, not this app: coming back here
      // would begin the handoff again and a device with no pack would reboot
      // into its own install screen every half hour.
      if (stage_ == wikiui::InstallModel::Stage::Waiting && millis() - stageAt_ >= kHostWaitMs) {
        restartRequested_ = true;
        Storage.endUsbDrive();
        usbActive_ = false;
        restartToHomeAfterStorageHandoff();
        return;
      }
    }
    // Back means "not now". Only the host letting go (above) comes back into
    // this app; Back here restarting into the app would land on this screen
    // again, with the card handed over again, and nothing the user does would
    // ever reach Home.
    if (mappedInput.wasReleased(MappedInputManager::Button::Back) || mappedInput.wasHomeGesture()) {
      restartRequested_ = true;
      if (usbActive_) {
        Storage.endUsbDrive();
        usbActive_ = false;
      }
      restartToHomeAfterStorageHandoff();
      return;
    }
    fui::InputSnapshot input;
    int tx = 0, ty = 0;
    if (mappedInput.wasScreenTapped(tx, ty) && interactionsReady_) {
      input.touchReleased = true;
      input.touchX = static_cast<int16_t>(tx);
      input.touchY = static_cast<int16_t>(ty);
      const fui::ActionEvent ev = interactions_.route(input);
      routeAction(static_cast<int>(ev.action), static_cast<int>(ev.value));
    }
    return;
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    switch (view_) {
      case View::Search:
        if (returnToCaller_) {
          if (keyboardShown_) {
            keyboardShown_ = false;
            requestUpdate();
          } else {
            finish();
          }
        } else if (!query_.empty()) {
          query_.clear();
          results_.clear();
          requestUpdate();
        } else if (keyboardShown_) {
          keyboardShown_ = false;
          requestUpdate();
        } else if (packs_.size() > 1) {
          showChooser();
        } else {
          shelf::leave(renderer, mappedInput);
        }
        return;
      case View::Chooser:
        if (returnToCaller_) {
          finish();
        } else {
          shelf::leave(renderer, mappedInput);
        }
        return;
      case View::Article:
        // The edge swipe leaves the article for the main page; the band's
        // chevron is the one that walks the trail back (Mario, 2026-09-11:
        // "the back gesture and the back arrow do different things").
        saveState();
        history_.clear();
        closeArticle();
        if (returnToCaller_) {
          finish();
        } else {
          go(View::Search);
        }
        return;
      case View::Contents:
        go(View::Article);
        return;
      case View::Notice:
        routeAction(wikiui::ActionBack, 0);
        return;
      default:
        return;
    }
  }

  if (view_ == View::Article) {
    // The rest of the article lays out between renders, a couple of pages a
    // tick, so a page turn is a seek rather than a wait.
    // Under the render lock, as the reader does: render() lays out on the
    // other task, and two callers inside one expat parser end in a mismatched
    // tag that no document contains.
    if (section_ && section_->isBuilding() && !section_->isBuildComplete() && !buildFailed_ && !RenderLock::peek() &&
        ESP.getFreeHeap() > kBuildMinHeap) {
      RenderLock lock;
      if (section_->isBuilding() && !section_->isBuildComplete()) {
        if (!section_->buildSomeMore(2)) {
          buildFailed_ = true;
        } else if (section_->isBuildComplete()) {
          requestUpdate();
        }
      }
    }
    // A vertical swipe turns the page too, the way the shelf and Hacker News
    // page; a horizontal one is not read here, because the left-edge swipe
    // IS Button::Back and a second reading of it would be a second Back.
    const auto swipe = mappedInput.wasSwipe();
    if (swipe == MappedInputManager::SwipeDir::Up) {
      turnPage(1);
      return;
    }
    if (swipe == MappedInputManager::SwipeDir::Down) {
      turnPage(-1);
      return;
    }
    // The two side buttons, as the reader maps them; the X4 Pro has no
    // Confirm, Left or Right (docs/buttons.md).
    if (mappedInput.wasPressed(MappedInputManager::Button::PageBack) ||
        mappedInput.wasPressed(MappedInputManager::Button::Up)) {
      turnPage(-1);
      return;
    }
    if (mappedInput.wasPressed(MappedInputManager::Button::PageForward) ||
        mappedInput.wasPressed(MappedInputManager::Button::Down)) {
      turnPage(1);
      return;
    }
  } else if (view_ == View::Contents) {
    const int rows = wikiui::kContentsRows;
    const int count = static_cast<int>(article_.headings.size()) + 1;
    if (mappedInput.wasPressed(MappedInputManager::Button::Down)) {
      const int step = contentsShown_ > 0 ? contentsShown_ : rows;
      if (contentsFirst_ + step < count) {
        contentsFirst_ += step;
        requestUpdate();
      }
      return;
    }
    if (mappedInput.wasPressed(MappedInputManager::Button::Up)) {
      if (contentsFirst_ > 0) {
        contentsFirst_ = std::max(0, contentsFirst_ - rows);
        requestUpdate();
      }
      return;
    }
  }

  fui::InputSnapshot input;
  int tapX = 0;
  int tapY = 0;
  if (!mappedInput.wasScreenTapped(tapX, tapY)) return;
  input.touchReleased = true;
  input.touchX = static_cast<int16_t>(tapX);
  input.touchY = static_cast<int16_t>(tapY);

  if (view_ == View::Search && keyboardShown_ && kbGate_.revealed()) {
    const fui::ActionEvent key = kbInteractions_.routePublished(input);
    if (key.action == wikiui::ActionKey) {
      handleKey(static_cast<int>(key.value));
      return;
    }
  }
  if (!interactionsReady_) return;

  if (view_ == View::Article) {
    if (!links_.empty()) {
      const auto* link = EpubReaderUtils::linkAtPoint(links_, tapX, tapY, linkMarginLeft_, linkMarginTop_);
      if (link) {
        wikipedia::IndexEntry entry;
        if (!pack_.find(link->href, entry)) {
          LOG_INF(kTag, "link \"%s\": no such article", link->href);
          noticeAbout("NOT FOUND", tr(STR_WIKI_NO_ARTICLE_FMT), link->href);
        } else if (!pack_.onCard(entry.locator)) {
          LOG_INF(kTag, "link \"%s\": not on the card", link->href);
          noticeAbout("NOT YET", tr(STR_WIKI_NOT_ON_CARD_FMT), link->href);
        } else {
          LOG_INF(kTag, "link \"%s\" -> %lu", link->href, static_cast<unsigned long>(entry.locator));
          pushHistory();
          openLocator(entry.locator, 0, "", entry.title);
        }
        return;
      }
    }
    const fui::ActionEvent ev = interactions_.route(input);
    if (ev.action != fui::NO_ACTION) {
      routeAction(static_cast<int>(ev.action), static_cast<int>(ev.value));
      return;
    }
    // Tap zones: the left third turns back, the rest turns forward.
    if (tapY > toybox::kChromeHeight) turnPage(tapX < renderer.getScreenWidth() / 3 ? -1 : 1);
    return;
  }

  const fui::ActionEvent ev = interactions_.route(input);
  routeAction(static_cast<int>(ev.action), static_cast<int>(ev.value));
}

// ---------------------------------------------------------------- render

void WikipediaActivity::render(RenderLock&&) {
  // A cue may still be on the panel's waveform; the framebuffer is its
  // until it lands. No-op when none is outstanding.
  if (cuePainted_) {
    // What the cue actually costs: the part of its waveform the work did not
    // cover. Logged rather than reasoned about, because the work's length
    // varies by an order of magnitude between opens and the whole first
    // attempt died of predicting it.
    const uint32_t waitStart = millis();
    renderer.waitRefreshComplete();
    cuePainted_ = false;
    LOG_INF(kTag, "PERF cue cost %lums of waveform not covered by the work",
            static_cast<unsigned long>(millis() - waitStart));
  }
  renderer.clearScreen();
  // Titles are somebody else's words, and the toybox reading cuts stop at
  // Latin-1: the band showed "Chisinau" without its s-comma and a-breve. So
  // every slot that shows a title is the reader's own face, the one the page
  // is set in, whose coverage is what the builder's drawable class came from.
  // The article and contents bands: the reader's 12 for the footer and page
  // numbers, the reader's face for the rows and the band (bold by style); the
  // rest: Jersey for the app's own captions and buttons, the reader's face
  // for the field, the matches and the trail. The install screen is the one
  // exception, below.
  const int readerFont = SETTINGS.getReaderFontId();
  // Noto Sans is the only built-in family since CrossPoint 2.0 moved the serif
  // to the SD card, so its 12 is the reader's own small cut.
  const int readerSmall = NOTOSANS_12_FONT_ID;
  const bool prose = view_ == View::Article || view_ == View::Contents;
  // The install screen hands the card to USB and then redraws. The reader's
  // face may be an SD-card font whose glyphs load from the card on demand, so
  // there it drew only what was already resident ("helheeaehecehscable."). It
  // takes the reading cut compiled into the firmware instead.
  const int bodyFont = view_ == View::Install ? toybox::kReadingFontId : readerFont;
  const toybox::Faces faces = prose ? toybox::Faces{readerSmall, readerFont, readerFont}
                                    : toybox::Faces{toybox::kButtonFontId, bodyFont, toybox::kDisplayFontId};
  fui::GfxRendererTarget target = toybox::makeTarget(renderer, faces);
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(target, target.deviceContext(), noInput, interactions_);
  toybox::Screen screen(frame);

  switch (view_) {
    case View::Search: {
      // Every title as the screens break it: with soft hyphens where the
      // pack's language breaks words. Reserved whole, so the pointers the
      // model holds stay put.
      std::vector<std::string> titles;
      titles.reserve(wikiui::kMaxResults + wikiui::kMaxRecent + 1);
      const auto shown = [&](const std::string& title) {
        titles.push_back(hyphenated(title, lang_));
        return titles.back().c_str();
      };
      wikiui::SearchModel model;
      model.query = query_.c_str();
      model.resultCount = static_cast<int>(std::min<size_t>(results_.size(), wikiui::kMaxResults));
      for (int i = 0; i < model.resultCount; ++i) {
        model.results[i].title = shown(results_[i].title);
        model.results[i].redirect = results_[i].redirect;
      }
      model.noMatch = !query_.empty() && results_.empty();
      model.moreResults = results_.size() > static_cast<size_t>(wikiui::kMaxResults);
      model.continueTitle = state_.current.title.empty() ? nullptr : shown(state_.current.title);
      model.continuePage = state_.current.title.empty() ? 0 : state_.currentPage + 1;
      // The trail leaves out the article CONTINUE already names; VALUE is the
      // row in state_.recent, so the activity keeps the map.
      model.recentCount = 0;
      for (size_t i = 0; i < state_.recent.size() && model.recentCount < wikiui::kMaxRecent; ++i) {
        if (!state_.current.title.empty() && state_.recent[i].locator == state_.current.locator) continue;
        model.recent[model.recentCount].title = shown(state_.recent[i].title);
        recentRows_[model.recentCount] = static_cast<int>(i);
        ++model.recentCount;
      }
      model.footer = footer_.c_str();
      model.partsLine = partsLine_.empty() ? nullptr : partsLine_.c_str();
      model.bandTitle = bandTitle_.c_str();
      model.languagesBack = packs_.size() > 1;
      if (keyboardShown_) {
        const fui::Rect kb = keyboardRect();
        model.keyboardHeight = static_cast<int16_t>(renderer.getScreenHeight() - kb.y + 8);
      }
      wikiui::buildSearch(screen, model);
      break;
    }
    case View::Article:
      renderArticle(screen);
      break;
    case View::Contents: {
      // TOP first (page 1), then every section with its page once the layout
      // has reached it.
      std::vector<std::string> broken;
      std::vector<const char*> names;
      std::vector<int> pages;
      broken.reserve(article_.headings.size() + 1);
      names.reserve(article_.headings.size() + 1);
      pages.reserve(article_.headings.size() + 1);
      names.push_back("Top");
      pages.push_back(0);
      for (size_t i = 0; i < article_.headings.size(); ++i) {
        broken.push_back(hyphenated(article_.headings[i], lang_));
        names.push_back(broken.back().c_str());
        pages.push_back(i < headingPages_.size() ? headingPages_[i] : -1);
      }
      broken.push_back(hyphenated(article_.title, lang_));
      wikiui::ContentsModel model;
      model.title = broken.back().c_str();
      model.headings = names.data();
      model.pages = pages.data();
      model.count = static_cast<int>(names.size());
      model.current = (section_ ? headingForPage(section_->currentPage) : -1) + 1;
      model.first = contentsFirst_;
      contentsShown_ = wikiui::buildContents(screen, model);
      break;
    }
    case View::Install: {
      wikiui::InstallModel model;
      model.stage = stage_;
      model.url = kInstallUrlShown;
      model.partsLine = partsLine_.empty() ? nullptr : partsLine_.c_str();
      model.languageLine = installLine_.empty() ? nullptr : installLine_.c_str();
      const fui::Rect qr = wikiui::buildInstall(screen, model);
      QrUtils::drawQrCode(renderer, Rect{qr.x, qr.y, qr.width, qr.height}, kInstallUrl);
      break;
    }
    case View::Chooser: {
      wikiui::ChooserModel model;
      model.last = chosenRow_;
      model.count = static_cast<int>(std::min<size_t>(packs_.size(), wikiui::kMaxPacks));
      std::vector<std::string> waits;
      waits.reserve(wikiui::kMaxPacks);
      for (int i = 0; i < model.count; ++i) {
        model.rows[i].name = packs_[i].name.c_str();
        model.rows[i].code = packCodes_[i].c_str();
        model.rows[i].detail = packDetails_[i].c_str();
        waits.push_back(hyphenated(packs_[i].continueTitle, packs_[i].pack));
        model.rows[i].continueTitle = packs_[i].continueTitle.empty() ? nullptr : waits.back().c_str();
      }
      wikiui::buildChooser(screen, model);
      break;
    }
    case View::Notice: {
      wikiui::NoticeModel model;
      model.headline = noticeHead_.c_str();
      model.body = noticeBody_.c_str();
      model.actionLabel = noticeAction_;
      model.action = noticeActionId_;
      wikiui::buildNotice(screen, model);
      break;
    }
  }
  interactionsReady_ = true;
  toybox::reportOverflow(interactions_, "Wikipedia");
  if (view_ == View::Search && keyboardShown_) drawKeyboard();
  renderer.displayBuffer();
}
