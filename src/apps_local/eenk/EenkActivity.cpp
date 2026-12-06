#include "EenkActivity.h"

#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <Utf8.h>
#include <eenk/EenkIo.h>
#include <eenk/EenkMeta.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>

#if defined(ARDUINO_ARCH_ESP32)
#include <esp_heap_caps.h>
#include <esp_random.h>
#endif

#include "../../CrossPointSettings.h"
#include "../../components/UiAppHelpers.h"
#include "../../fontIds.h"
#include "../Shelf.h"
#include "../ShelfScreen.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxTheme.h"
#include "EenkPackageInstaller.h"
#include "EenkScreens.h"
#include "EenkSession.h"
#include "EenkSettings.h"
#include "EenkSleep.h"

namespace {

constexpr const char* kTag = "EENK";
constexpr const char* kStoriesDir = "/stories";
constexpr const char* kSavesDir = "/.eenk_saves";
constexpr const char* kConfigDir = "/.crosspoint/eenk";
constexpr const char* kSessionPath = "/.crosspoint/eenk/session.cfg";
constexpr const char* kSessionTmpPath = "/.crosspoint/eenk/session.cfg.tmp";
constexpr const char* kSettingsPath = "/.crosspoint/eenk/settings.cfg";
constexpr const char* kSettingsTmpPath = "/.crosspoint/eenk/settings.cfg.tmp";
constexpr size_t kMaxStoryBytes = 6u * 1024u * 1024u;
constexpr size_t kMaxLibraryStories = 128;

namespace fui = freeink::ui;

class HalReaderAdapter final : public eenk::IReader {
 public:
  explicit HalReaderAdapter(HalFile& f) : file_(f), size_(f.fileSize()), buf_(new (std::nothrow) uint8_t[kBufSize]) {}

  size_t read(void* dest, const size_t size) override {
    if (size == 0 || pos_ >= size_) return 0;
    if (!buf_) {
      const int n = file_.read(dest, size);
      if (n <= 0) return 0;
      pos_ += static_cast<size_t>(n);
      return static_cast<size_t>(n);
    }
    auto* out = static_cast<uint8_t*>(dest);
    size_t total = 0;
    while (total < size && pos_ < size_) {
      const size_t avail = bufLen_ - bufPos_;
      if (avail > 0) {
        const size_t take = std::min(avail, size - total);
        std::memcpy(out + total, buf_.get() + bufPos_, take);
        bufPos_ += take;
        pos_ += take;
        total += take;
        continue;
      }
      bufPos_ = 0;
      bufLen_ = 0;
      if (size - total >= kBufSize) {
        const int n = file_.read(out + total, size - total);
        if (n <= 0) break;
        pos_ += static_cast<size_t>(n);
        total += static_cast<size_t>(n);
        break;
      }
      const int n = file_.read(buf_.get(), kBufSize);
      if (n <= 0) break;
      bufLen_ = static_cast<size_t>(n);
    }
    return total;
  }

  bool seek(const size_t offset) override {
    if (offset > size_) return false;
    if (buf_ && bufLen_ > 0) {
      const size_t bufStart = pos_ - bufPos_;
      if (offset >= bufStart && offset <= bufStart + bufLen_) {
        bufPos_ = offset - bufStart;
        pos_ = offset;
        return true;
      }
    }
    if (!file_.seek(offset)) return false;
    pos_ = offset;
    bufPos_ = 0;
    bufLen_ = 0;
    return true;
  }

  size_t tell() const override { return pos_; }
  size_t size() const override { return size_; }

 private:
  static constexpr size_t kBufSize = 4096;
  HalFile& file_;
  size_t size_ = 0;
  size_t pos_ = 0;
  std::unique_ptr<uint8_t[]> buf_;
  size_t bufPos_ = 0;
  size_t bufLen_ = 0;
};

class HalWriterAdapter final : public eenk::IWriter {
 public:
  explicit HalWriterAdapter(HalFile& f) : file_(f), buf_(new (std::nothrow) uint8_t[kBufSize]) {}

  bool write(const void* data, const size_t size) override {
    if (size == 0) return true;
    const auto* src = static_cast<const uint8_t*>(data);
    if (!buf_) {
      return file_.write(src, size) == size;
    }
    if (used_ > 0 && used_ + size > kBufSize) {
      if (!flush()) return false;
    }
    if (size >= kBufSize) {
      return file_.write(src, size) == size;
    }
    std::memcpy(buf_.get() + used_, src, size);
    used_ += size;
    return true;
  }

  bool flush() {
    if (used_ == 0) return true;
    const size_t wrote = file_.write(buf_.get(), used_);
    const bool ok = (wrote == used_);
    used_ = 0;
    return ok;
  }

 private:
  static constexpr size_t kBufSize = 4096;
  HalFile& file_;
  std::unique_ptr<uint8_t[]> buf_;
  size_t used_ = 0;
};

eenk::FileSystemOps makeHalFileSystemOps() {
  eenk::FileSystemOps ops;
  ops.fileExists = [](const char* path) { return Storage.exists(path); };
  ops.readStream = [](const char* path, const std::function<bool(eenk::IReader&)>& fn) {
    HalFile file;
    if (!Storage.openFileForRead(kTag, path, file)) return false;
    HalReaderAdapter reader(file);
    const bool ok = fn(reader);
    file.close();
    return ok;
  };
  ops.writeStream = [](const char* path, const std::function<bool(eenk::IWriter&)>& fn) {
    Storage.ensureDirectoryExists(kSavesDir);
    HalFile file;
    if (!Storage.openFileForWrite(kTag, path, file)) return false;
    HalWriterAdapter writer(file);
    bool ok = fn(writer);
    if (ok) ok = writer.flush();
    file.flush();
    file.close();
    return ok;
  };
  ops.renameFile = [](const char* oldPath, const char* newPath) { return Storage.rename(oldPath, newPath); };
  ops.deleteFile = [](const char* path) { return Storage.remove(path); };
  return ops;
}

void* allocStoryBuffer(const size_t n) {
#if defined(ARDUINO_ARCH_ESP32)
  return heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
  return std::malloc(n);
#endif
}

uint32_t randomSeed() {
#if defined(ARDUINO_ARCH_ESP32)
  uint32_t s = esp_random();
  return s != 0 ? s : 1337u;
#else
  uint32_t s = static_cast<uint32_t>(millis()) ^ 0x9E3779B9u;
  return s != 0 ? s : 1337u;
#endif
}

bool endsWithBin(const char* name) {
  const size_t len = std::strlen(name);
  if (len < 4) return false;
  const char* ext = name + len - 4;
  return ext[0] == '.' && (ext[1] == 'b' || ext[1] == 'B') && (ext[2] == 'i' || ext[2] == 'I') &&
         (ext[3] == 'n' || ext[3] == 'N');
}

bool ciLess(const std::string& a, const std::string& b) {
  const size_t n = std::min(a.size(), b.size());
  for (size_t i = 0; i < n; ++i) {
    const unsigned char ca = static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(a[i])));
    const unsigned char cb = static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(b[i])));
    if (ca != cb) return ca < cb;
  }
  return a.size() < b.size();
}

std::string fallbackTitleFromFolder(const char* folderName) {
  std::string s(folderName ? folderName : "Story");
  if (endsWithBin(s.c_str())) s.resize(s.size() - 4);
  for (char& ch : s) {
    if (ch == '_' || ch == '-') ch = ' ';
  }
  return s;
}

bool readStoryMeta(const char* path, eenk::StoryMetadata& outMeta) {
  HalFile f;
  if (!Storage.openFileForRead(kTag, path, f)) return false;
  uint8_t buf[eenk::StoryMetadata::SIZE];
  const int n = f.read(buf, sizeof(buf));
  f.close();
  if (n < static_cast<int>(eenk::StoryMetadata::SIZE)) return false;
  return eenk::StoryMetadata::parse(buf, static_cast<size_t>(n), &outMeta);
}

bool probeStoryThumb(const std::string& binPath, std::string& outMediaPath, eenk::ImageMeta& outThumb) {
  const std::string mediaPath = eenk::mediaPathForStory(binPath.c_str());
  HalFile f;
  if (!Storage.openFileForRead(kTag, mediaPath, f)) return false;
  HalReaderAdapter reader(f);
  eenk::MediaIndex index;
  const bool loaded = index.load(reader);
  f.close();
  if (!loaded) return false;

  eenk::ImageMeta entry{};
  if (!index.lookup("@thumbnail", entry) && !index.lookup("@cover", entry)) {
    return false;
  }
  if (entry.width == 0 || entry.height == 0) return false;

  outMediaPath = mediaPath;
  outThumb = entry;
  return true;
}

void draw1BppThumb(GfxRenderer& renderer, const std::string& mediaPath, const eenk::ImageMeta& entry,
                   const fui::Rect& dst) {
  if (dst.width <= 0 || dst.height <= 0 || entry.width == 0 || entry.height == 0) return;

  const uint32_t srcW = entry.width;
  const uint32_t srcH = entry.height;
  const uint32_t rowStride = (srcW + 7u) / 8u;
  if (entry.size < rowStride * srcH) return;

  HalFile f;
  if (!Storage.openFileForRead(kTag, mediaPath, f)) return;

  std::vector<uint8_t> rowBuf(rowStride);

  if (srcW == static_cast<uint32_t>(dst.width) && srcH == static_cast<uint32_t>(dst.height)) {
    // Exact 1:1 path (the standard 152x152 @thumbnail): zero scaling loss.
    if (!f.seek(entry.offset)) {
      f.close();
      return;
    }
    for (int dy = 0; dy < dst.height; ++dy) {
      if (f.read(rowBuf.data(), rowStride) != static_cast<int>(rowStride)) break;
      for (int dx = 0; dx < dst.width; ++dx) {
        const uint8_t byte = rowBuf[static_cast<size_t>(dx) >> 3];
        if ((byte & (0x80u >> (dx & 7))) == 0) {
          renderer.drawPixel(dst.x + dx, dst.y + dy, true);
        }
      }
    }
    f.close();
    return;
  }

  // Fallback for non-152 thumbnails or @cover fallback: aspect-fill center crop.
  uint32_t cropW = srcW;
  uint32_t cropH = srcH;
  if (srcW * static_cast<uint32_t>(dst.height) > srcH * static_cast<uint32_t>(dst.width)) {
    cropW = (srcH * static_cast<uint32_t>(dst.width)) / static_cast<uint32_t>(dst.height);
  } else {
    cropH = (srcW * static_cast<uint32_t>(dst.height)) / static_cast<uint32_t>(dst.width);
  }
  if (cropW == 0) cropW = 1;
  if (cropH == 0) cropH = 1;
  const uint32_t cropX = (srcW - cropW) / 2u;
  const uint32_t cropY = (srcH - cropH) / 2u;

  int lastSrcY = -1;
  for (int dy = 0; dy < dst.height; ++dy) {
    const uint32_t sy = cropY + (static_cast<uint32_t>(dy) * cropH) / static_cast<uint32_t>(dst.height);
    if (static_cast<int>(sy) != lastSrcY) {
      if (!f.seek(entry.offset + sy * rowStride) || f.read(rowBuf.data(), rowStride) != static_cast<int>(rowStride)) {
        break;
      }
      lastSrcY = static_cast<int>(sy);
    }
    for (int dx = 0; dx < dst.width; ++dx) {
      const uint32_t sx = cropX + (static_cast<uint32_t>(dx) * cropW) / static_cast<uint32_t>(dst.width);
      const uint8_t byte = rowBuf[sx >> 3];
      if ((byte & (0x80u >> (sx & 7))) == 0) {
        renderer.drawPixel(dst.x + dx, dst.y + dy, true);
      }
    }
  }
  f.close();
}

}  // namespace

EenkActivity::EenkActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("Eenk", renderer, mappedInput) {}

EenkActivity::~EenkActivity() { releaseStory(); }

std::unique_ptr<Activity> EenkActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<EenkActivity>(renderer, mappedInput);
}

int EenkActivity::readerFontId() const {
  if (storyFont_.isLoaded()) return storyFont_.fontId();
  const auto builtin = storyFont_.builtinFamily();
  if (builtin == eenkfont::BuiltinFamily::Serif || builtin == eenkfont::BuiltinFamily::SerifSmall) {
    if (settings_.fontSize == eenksettings::FontSize::Small ||
        (settings_.fontSize == eenksettings::FontSize::System && builtin == eenkfont::BuiltinFamily::SerifSmall)) {
      return toybox::kReadingSmallFontId;
    }
    return toybox::kReadingFontId;
  }
  if (builtin == eenkfont::BuiltinFamily::Sans || builtin == eenkfont::BuiltinFamily::SansSmall) {
    switch (settings_.fontSize) {
      case eenksettings::FontSize::Small:
        return NOTOSANS_12_FONT_ID;
      case eenksettings::FontSize::Medium:
        return NOTOSANS_14_FONT_ID;
      case eenksettings::FontSize::Large:
        return NOTOSANS_16_FONT_ID;
      case eenksettings::FontSize::XLarge:
        return NOTOSANS_18_FONT_ID;
      case eenksettings::FontSize::System:
      default:
        return builtin == eenkfont::BuiltinFamily::SansSmall ? NOTOSANS_12_FONT_ID : NOTOSANS_14_FONT_ID;
    }
  }
  switch (settings_.fontSize) {
    case eenksettings::FontSize::Small:
      return NOTOSANS_12_FONT_ID;
    case eenksettings::FontSize::Medium:
      return NOTOSANS_14_FONT_ID;
    case eenksettings::FontSize::Large:
      return NOTOSANS_16_FONT_ID;
    case eenksettings::FontSize::XLarge:
      return NOTOSANS_18_FONT_ID;
    case eenksettings::FontSize::System:
    default:
      return SETTINGS.getReaderFontId();
  }
}

void EenkActivity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);
  loadSettings();
  layout_.setMarginX(eenksettings::marginPixels(settings_.margins));
  view_ = View::Library;
  libraryPage_ = 0;
  checkpointsTop_ = 0;
  checkpointsVisibleRows_ = 1;
  checkpointsSheetH_ = 0;
  pendingStoryIndex_ = -1;
  currentStoryIndex_ = -1;
  currentStoryPath_.clear();
  pendingPackages_.clear();
  installingLabel_.clear();
  serialConnected_ = false;
  keepAwakeOneTick_ = false;
  interactionsReady_ = false;
  scanLibrary();

  // Resume the last open story (sleep/wake via shelf::resumeFromWake, or
  // re-entering EENK from APPS) only if that story still exists on the card.
  const std::string resumePath = readSessionPath();
  bool resuming = false;
  if (!resumePath.empty()) {
    for (size_t i = 0; i < library_.size(); ++i) {
      if (library_[i].path == resumePath) {
        pendingStoryIndex_ = static_cast<int>(i);
        currentTitle_ = library_[i].title;
        view_ = View::Loading;
        resuming = true;
        LOG_INF(kTag, "resuming open story %s", resumePath.c_str());
        break;
      }
    }
  }

  if (!resuming) {
    queuePendingPackagesOrShowLibrary();
  }

  requestUpdate();
}

void EenkActivity::onExit() {
  // ActivityManager::exitActivity already holds the RenderLock here.
  // Persist open story progress on exit and deep sleep (matching standalone
  // eenk firmware, which avoids greedy per-choice SD writes).
  if (saveDirty_ && view_ != View::Error && runner_.hasRunner()) {
    saveMainProgressNow();
  }
  releaseStory();
  library_.clear();
  checkpointRows_.clear();
  pendingPackages_.clear();
  installingLabel_.clear();
  serialConnected_ = false;
  keepAwakeOneTick_ = false;
  Activity::onExit();
}

bool EenkActivity::ownsSerialStream() const { return view_ == View::Library || view_ == View::Connected; }

bool EenkActivity::preventAutoSleep() { return serialConnected_ || view_ == View::Installing || keepAwakeOneTick_; }

void EenkActivity::queuePendingPackagesOrShowLibrary() {
  pendingPackages_ = eenkpkg::findPendingPackages();
  if (!pendingPackages_.empty()) {
    installingLabel_ = eenkpkg::packageDisplayName(pendingPackages_.front());
    view_ = View::Installing;
  } else {
    installingLabel_.clear();
    view_ = View::Library;
  }
}

void EenkActivity::releaseStory() {
  storyFont_.unload(renderer);
  mediaIndex_.clear();
  mediaPath_.clear();
  layout_.setMediaSource("", nullptr);
  runner_.unload();
  layout_.clear();
  if (storyBuffer_ != nullptr) {
    std::free(storyBuffer_);
    storyBuffer_ = nullptr;
  }
  storyBufferSize_ = 0;
  currentStoryIndex_ = -1;
  currentStoryPath_.clear();
  saveDirty_ = false;
  hasStagedCheckpoint_ = false;
}

void EenkActivity::loadSettings() {
  settings_ = eenksettings::Settings{};
  if (!Storage.exists(kSettingsPath) && Storage.exists(kSettingsTmpPath)) {
    Storage.rename(kSettingsTmpPath, kSettingsPath);
  }
  std::string raw;
  if (!Storage.readFileToString(kTag, kSettingsPath, 512, raw)) return;
  eenksettings::Settings parsed;
  if (eenksettings::unpack(raw.data(), raw.size(), parsed)) {
    settings_ = parsed;
  }
}

void EenkActivity::saveSettings() {
  Storage.ensureDirectoryExists(kConfigDir);
  const std::string bytes = eenksettings::pack(settings_);
  HalFile f;
  if (!Storage.openFileForWrite(kTag, kSettingsTmpPath, f)) return;
  const size_t wrote = f.write(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size());
  f.flush();
  f.close();
  if (wrote != bytes.size()) {
    Storage.remove(kSettingsTmpPath);
    return;
  }
  Storage.replaceFile(kSettingsTmpPath, kSettingsPath);
}

void EenkActivity::applySettingsToOpenStory() {
  layout_.setMarginX(eenksettings::marginPixels(settings_.margins));
  if (currentStoryPath_.empty()) return;

  const uint16_t pt = eenksettings::ttfPointSize(settings_.fontSize, SETTINGS.fontPointSize);
  storyFont_.loadForStory(renderer, currentStoryPath_.c_str(), currentMeta_, pt, settings_.overrideStoryFont);
  layout_.relayoutAll(renderer, readerFontId());
}

void EenkActivity::writeSessionPath(const std::string& path) {
  Storage.ensureDirectoryExists(kConfigDir);
  eenksession::SessionState state;
  state.openStoryPath = path;
  const std::string bytes = eenksession::pack(state);

  HalFile f;
  if (!Storage.openFileForWrite(kTag, kSessionTmpPath, f)) return;
  const size_t wrote = f.write(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size());
  f.flush();
  f.close();
  if (wrote != bytes.size()) {
    Storage.remove(kSessionTmpPath);
    return;
  }
  if (Storage.exists(kSessionPath)) {
    Storage.remove(kSessionPath);
  }
  Storage.rename(kSessionTmpPath, kSessionPath);
}

std::string EenkActivity::readSessionPath() {
  if (!Storage.exists(kSessionPath) && Storage.exists(kSessionTmpPath)) {
    Storage.rename(kSessionTmpPath, kSessionPath);
  }
  std::string raw;
  if (!Storage.readFileToString(kTag, kSessionPath, 512, raw)) return {};
  eenksession::SessionState state;
  if (!eenksession::unpack(raw.data(), raw.size(), state)) return {};
  return state.openStoryPath;
}

void EenkActivity::scanLibrary() {
  library_.clear();

  HalFile root = Storage.open(kStoriesDir);
  if (!root || !root.isDirectory()) {
    libraryPageCount_ = 1;
    libraryPage_ = 0;
    return;
  }

  char name[128];
  for (auto entry = root.openNextFile(); entry && library_.size() < kMaxLibraryStories; entry = root.openNextFile()) {
    if (entry.getName(name, sizeof(name)) == 0 || name[0] == '.') continue;

    std::string binPath;
    if (entry.isDirectory()) {
      std::string primary = std::string(kStoriesDir) + "/" + name + "/story.bin";
      if (Storage.exists(primary.c_str())) {
        binPath = std::move(primary);
      } else {
        char subName[128];
        for (auto sub = entry.openNextFile(); sub; sub = entry.openNextFile()) {
          if (!sub.isDirectory() && sub.getName(subName, sizeof(subName)) > 0 && subName[0] != '.' &&
              endsWithBin(subName)) {
            binPath = std::string(kStoriesDir) + "/" + name + "/" + subName;
            break;
          }
        }
      }
    } else if (endsWithBin(name)) {
      binPath = std::string(kStoriesDir) + "/" + name;
    }

    if (binPath.empty()) continue;

    LibraryEntry item;
    item.path = std::move(binPath);

    eenk::StoryMetadata meta{};
    if (readStoryMeta(item.path.c_str(), meta) && meta.title[0] != '\0') {
      item.title = utf8FoldTypography(meta.title);
      if (meta.author[0] != '\0') {
        item.author = utf8FoldTypography(meta.author);
      }
    } else {
      item.title = utf8FoldTypography(fallbackTitleFromFolder(name));
    }

    item.hasThumb = probeStoryThumb(item.path, item.mediaPath, item.thumb);

    library_.push_back(std::move(item));
  }

  std::sort(library_.begin(), library_.end(),
            [](const LibraryEntry& a, const LibraryEntry& b) { return ciLess(a.title, b.title); });

  const fui::GfxRendererTarget target = makeUiTarget(renderer);
  const fui::ThemeTokens tokens = uiThemeTokens(target);
  const eenkui::LibraryPaging paging =
      eenkui::libraryPagingFor(target.deviceContext(), target, tokens, static_cast<int>(library_.size()));
  libraryRowsPerPage_ = paging.rowsPerPage;
  libraryPageCount_ = paging.pageCount;
  if (libraryPage_ >= libraryPageCount_) libraryPage_ = libraryPageCount_ - 1;
  if (libraryPage_ < 0) libraryPage_ = 0;

  LOG_INF(kTag, "scanned %u stories (%d pages, %d/page)", static_cast<unsigned>(library_.size()), libraryPageCount_,
          libraryRowsPerPage_);
}

void EenkActivity::setLibraryPage(const int page) {
  const int clamped = std::clamp(page, 0, std::max(0, libraryPageCount_ - 1));
  if (clamped == libraryPage_) return;
  {
    RenderLock lock;
    libraryPage_ = clamped;
    interactionsReady_ = false;
  }
  requestUpdate();
}

void EenkActivity::scrollCheckpointsBy(const int deltaRows) {
  const int total = static_cast<int>(checkpointRows_.size());
  const int maxTop = std::max(0, total - checkpointsVisibleRows_);
  const int next = std::clamp(checkpointsTop_ + deltaRows, 0, maxTop);
  if (next == checkpointsTop_) return;
  {
    RenderLock lock;
    checkpointsTop_ = next;
    interactionsReady_ = false;
  }
  requestUpdate();
}

int EenkActivity::totalCheckpointCount() const {
  int count = saveStore_.hasUnnamedCheckpoint() ? 1 : 0;
  std::vector<std::pair<size_t, std::string>> named;
  saveStore_.namedCheckpoints(named);
  count += static_cast<int>(named.size());
  return count;
}

void EenkActivity::rebuildCheckpointsList() {
  checkpointRows_.clear();
  const int unnamedIdx = saveStore_.unnamedCheckpointIndex();
  if (unnamedIdx >= 0) {
    checkpointRows_.push_back(CheckpointRow{static_cast<size_t>(unnamedIdx), "Last Checkpoint", true});
  }
  std::vector<std::pair<size_t, std::string>> named;
  saveStore_.namedCheckpoints(named);
  for (const auto& pair : named) {
    checkpointRows_.push_back(CheckpointRow{pair.first, utf8FoldTypography(pair.second), false});
  }

  const fui::GfxRendererTarget target = makeUiTarget(renderer);
  const fui::ThemeTokens tokens = uiThemeTokens(target);
  checkpointsVisibleRows_ = eenkui::checkpointsVisibleRowsFor(target.deviceContext(), target, tokens);
  checkpointsSheetH_ =
      eenkui::checkpointsSheetHeight(target.deviceContext(), target, tokens, static_cast<int>(checkpointRows_.size()));
  checkpointsTop_ = 0;
}

void EenkActivity::openConfirmRewind(const size_t storeIndex, const std::string& title, const bool isUnnamed,
                                     const bool fromList) {
  {
    RenderLock lock;
    pendingRewindIndex_ = storeIndex;
    pendingRewindTitle_ = title;
    pendingRewindIsUnnamed_ = isUnnamed;
    confirmRewindFromList_ = fromList;
    if (isUnnamed) {
      confirmRewindMessage_ = "Are you sure you want to rewind to the last checkpoint?";
      confirmRewindSubmessage_ = "Current progress will be lost.";
    } else {
      confirmRewindMessage_ = "Are you sure you want to rewind to \"" + title + "\"?";
      confirmRewindSubmessage_ = "Progress after this point will be lost.";
    }
    view_ = View::ConfirmRewind;
    interactionsReady_ = false;
  }
  requestUpdate();
}

void EenkActivity::beginOpenStory(const int storyIndex) {
  if (storyIndex < 0 || static_cast<size_t>(storyIndex) >= library_.size()) return;
  {
    RenderLock lock;
    pendingStoryIndex_ = storyIndex;
    currentTitle_ = library_[static_cast<size_t>(storyIndex)].title;
    view_ = View::Loading;
    interactionsReady_ = false;
  }
  requestUpdateAndWait();
}

bool EenkActivity::loadStoryIntoPsram(const LibraryEntry& entry) {
  releaseStory();

  HalFile file;
  if (!Storage.openFileForRead(kTag, entry.path.c_str(), file)) {
    errorMessage_ = "COULD NOT OPEN STORY FILE";
    return false;
  }
  const size_t size = file.fileSize();
  if (size == 0 || size > kMaxStoryBytes) {
    file.close();
    errorMessage_ = "STORY FILE SIZE IS INVALID";
    return false;
  }

  const unsigned long t0 = millis();
  storyBuffer_ = static_cast<uint8_t*>(allocStoryBuffer(size));
  if (storyBuffer_ == nullptr) {
    file.close();
    errorMessage_ = "OUT OF MEMORY LOADING STORY";
    return false;
  }

  size_t got = 0;
  while (got < size) {
    const int n = file.read(storyBuffer_ + got, size - got);
    if (n <= 0) break;
    got += static_cast<size_t>(n);
  }
  file.close();

  if (got != size) {
    releaseStory();
    errorMessage_ = "COULD NOT READ FULL STORY";
    return false;
  }
  storyBufferSize_ = size;

  if (!runner_.loadFromBuffer(storyBuffer_, storyBufferSize_, currentMeta_, randomSeed())) {
    releaseStory();
    errorMessage_ = "INVALID OR CORRUPT STORY BINARY";
    return false;
  }

  currentStoryPath_ = entry.path;
  currentTitle_ = currentMeta_.title[0] != '\0' ? utf8FoldTypography(currentMeta_.title) : entry.title;

  // Load companion .media sidecar dictionary if present.
  const std::string candidateMedia = eenk::mediaPathForStory(entry.path.c_str());
  if (!candidateMedia.empty() && Storage.exists(candidateMedia.c_str())) {
    HalFile mf;
    if (Storage.openFileForRead(kTag, candidateMedia.c_str(), mf)) {
      HalReaderAdapter reader(mf);
      if (mediaIndex_.load(reader)) {
        mediaPath_ = candidateMedia;
        layout_.setMediaSource(mediaPath_, &mediaIndex_);
        LOG_INF(kTag, "loaded media sidecar %s (%u images)", mediaPath_.c_str(),
                static_cast<unsigned>(mediaIndex_.size()));
      }
      mf.close();
    }
  }

  // Resolve story @font hint (.ttf/.otf/.ttc) unless overridden in Settings.
  const uint16_t pt = eenksettings::ttfPointSize(settings_.fontSize, SETTINGS.fontPointSize);
  storyFont_.loadForStory(renderer, entry.path.c_str(), currentMeta_, pt, settings_.overrideStoryFont);
  layout_.setMarginX(eenksettings::marginPixels(settings_.margins));

  char savePathBuf[256] = {};
  eenk::StoryMetadata::getSavePath(entry.path.c_str(), savePathBuf, sizeof(savePathBuf));
  const uint32_t storyHash = eenk::crc32(storyBuffer_, storyBufferSize_);
  saveStore_.init(savePathBuf, storyHash);

  LOG_INF(kTag, "loaded %s (%u B) in %lums", entry.path.c_str(), static_cast<unsigned>(size), millis() - t0);
  return true;
}

void EenkActivity::saveMainProgressNow() {
  if (!runner_.hasRunner() || saveStore_.saveFilePath().empty()) return;
  const size_t snapLen = runner_.computeSnapshotSize();
  if (snapLen == 0) return;

  const auto fs = makeHalFileSystemOps();
  saveStore_.setMainProgressStreaming(snapLen, layout_.paragraphs(), [this](eenk::IWriter& writer) -> size_t {
    return runner_.streamSnapshotTo(writer);
  });
  if (!saveStore_.write(fs)) {
    LOG_ERR(kTag, "autosave write failed for %s", saveStore_.saveFilePath().c_str());
  } else {
    saveDirty_ = false;
    hasStagedCheckpoint_ = false;
  }
}

void EenkActivity::stageCheckpoint(const std::string& title, const std::vector<eenk::Paragraph>& history) {
  if (!runner_.hasRunner() || saveStore_.saveFilePath().empty()) return;
  std::vector<uint8_t> snap;
  if (!runner_.createSnapshotBytes(snap)) return;
  // Staged in memory and flushed atomically together with main progress at the
  // end of executeTurn() so each checkpointed turn performs a single SD write.
  saveStore_.setCheckpoint(title, snap.data(), snap.size(), history, /*borrowSnapshot=*/false);
  hasStagedCheckpoint_ = true;
  saveDirty_ = true;
  LOG_DBG(kTag, "staged checkpoint '%s' (%u B)", title.c_str(), static_cast<unsigned>(snap.size()));
}

void EenkActivity::stageCheckpoint(const std::string& title, const std::deque<eenk::Paragraph>& history) {
  if (!runner_.hasRunner() || saveStore_.saveFilePath().empty()) return;
  std::vector<eenk::Paragraph> copy;
  if (title.empty()) {
    copy.assign(history.begin(), history.end());
  }
  stageCheckpoint(title, copy);
}

void EenkActivity::restoreSavedOrStartFresh() {
  const auto fs = makeHalFileSystemOps();
  const int fontId = readerFontId();

  if (saveStore_.load(fs)) {
    if (saveStore_.hasMainProgress()) {
      std::vector<uint8_t> snap;
      std::vector<eenk::Paragraph> hist;
      if (saveStore_.takeMainProgress(snap, hist) && runner_.loadSnapshot(snap.data(), snap.size())) {
        const int newLines = layout_.restoreParagraphs(renderer, fontId, hist);
        if (runner_.hasChoices()) {
          std::vector<eenk::ChoiceInfo> choices;
          runner_.collectChoices(choices);
          layout_.setChoices(renderer, fontId, choices);
          layout_.positionAfterTurn(renderer, fontId, newLines, true);
          view_ = View::Playing;
          LOG_INF(kTag, "restored main save (%u paragraphs, %u choices)", static_cast<unsigned>(hist.size()),
                  static_cast<unsigned>(choices.size()));
          return;
        }
        // Restored mid-turn or at ending: advance cleanly.
        LOG_INF(kTag, "restored main save (%u paragraphs, continuing)", static_cast<unsigned>(hist.size()));
        executeTurn();
        return;
      }
    } else if (!saveStore_.checkpoints().empty()) {
      if (rewindToCheckpoint(saveStore_.checkpoints().size() - 1)) {
        return;
      }
    }

    // Save existed but failed snapshot restore: clear corrupt save and start fresh.
    saveStore_.clearAll(fs);
    if (!runner_.hasRunner()) {
      runner_.createFreshRunner(randomSeed());
    }
  }

  executeTurn();
}

bool EenkActivity::rewindToCheckpoint(const size_t checkpointIndex) {
  const auto fs = makeHalFileSystemOps();
  std::vector<uint8_t> snap;
  std::vector<eenk::Paragraph> hist;
  if (!saveStore_.loadCheckpointAndPrune(checkpointIndex, fs, snap, hist)) {
    return false;
  }
  if (!runner_.loadSnapshot(snap.data(), snap.size())) {
    if (!runner_.hasRunner()) runner_.createFreshRunner(randomSeed());
    return false;
  }

  // Persist the pruned checkpoint list immediately.
  saveStore_.write(fs);

  const int fontId = readerFontId();
  const int newLines = layout_.restoreParagraphs(renderer, fontId, hist);
  if (runner_.hasChoices()) {
    std::vector<eenk::ChoiceInfo> choices;
    runner_.collectChoices(choices);
    layout_.setChoices(renderer, fontId, choices);
    layout_.positionAfterTurn(renderer, fontId, newLines, true);
    view_ = View::Playing;
    saveMainProgressNow();
  } else {
    executeTurn();
  }
  LOG_INF(kTag, "rewound to checkpoint %u (%u paragraphs)", static_cast<unsigned>(checkpointIndex),
          static_cast<unsigned>(hist.size()));
  return true;
}

void EenkActivity::executeTurn() {
  eenk::TurnResult turn;
  runner_.stepTurn(turn, [this, &turn](const std::string& cpTitle) {
    // Snapshot mid-turn at the exact line carrying # CHECKPOINT / # CHAPTER.
    std::vector<eenk::Paragraph> combined;
    if (cpTitle.empty()) {
      combined.assign(layout_.paragraphs().begin(), layout_.paragraphs().end());
      combined.insert(combined.end(), turn.paragraphs.begin(), turn.paragraphs.end());
    }
    stageCheckpoint(cpTitle, combined);
  });

  if (turn.runtimeError) {
    errorMessage_ = utf8FoldTypography(turn.errorMessage);
    view_ = View::Error;
    return;
  }

  const int fontId = readerFontId();
  const int addedLines = layout_.appendParagraphs(renderer, fontId, turn.paragraphs);
  if (turn.storyEnded) {
    layout_.setStoryEndedChoices(renderer, fontId);
    layout_.positionAfterTurn(renderer, fontId, addedLines, true);
  } else {
    layout_.setChoices(renderer, fontId, turn.choices);
    layout_.positionAfterTurn(renderer, fontId, addedLines, !turn.choices.empty());
  }
  view_ = View::Playing;
  saveDirty_ = true;
  // Match standalone eenk: only flush to SD mid-game when @autocheckpoint or
  // an explicit # CHECKPOINT / # CHAPTER tag fired on this turn. Otherwise
  // progress is saved cleanly on sleep or exit.
  if (hasStagedCheckpoint_) {
    saveMainProgressNow();
  }
}

void EenkActivity::startFreshStory() {
  const auto fs = makeHalFileSystemOps();
  saveStore_.clearAll(fs);
  saveDirty_ = false;
  hasStagedCheckpoint_ = false;
  layout_.clear();
  if (!runner_.createFreshRunner(randomSeed())) {
    errorMessage_ = "COULD NOT RESTART STORY";
    view_ = View::Error;
    return;
  }
  executeTurn();
}

void EenkActivity::returnToLibrary() {
  writeSessionPath("");
  {
    RenderLock lock;
    if (saveDirty_ && view_ != View::Error && runner_.hasRunner()) {
      saveMainProgressNow();
    }
    releaseStory();
    queuePendingPackagesOrShowLibrary();
    interactionsReady_ = false;
  }
  requestUpdate();
}

void EenkActivity::activateChoice(const int choiceIndex) {
  if (choiceIndex < 0 || static_cast<size_t>(choiceIndex) >= layout_.choiceCount()) return;

  if (layout_.storyEnded()) {
    if (choiceIndex == 0) {
      {
        RenderLock lock;
        const bool flashed = layout_.drawChoiceSelected(renderer, readerFontId(), choiceIndex);
        if (flashed) renderer.displayBufferAsync(HalDisplay::FAST_REFRESH);
        startFreshStory();
        if (flashed) renderer.waitRefreshComplete();
      }
      requestUpdate();
    } else {
      {
        RenderLock lock;
        if (layout_.drawChoiceSelected(renderer, readerFontId(), choiceIndex)) {
          renderer.displayBuffer(HalDisplay::FAST_REFRESH);
        }
      }
      returnToLibrary();
    }
    return;
  }

  // Invert just the tapped choice directly on the existing framebuffer (<1ms,
  // no full-page redraw) and kick off an async FAST_REFRESH so the Ink turn,
  // layout, and buffered SD save overlap the panel waveform for free.
  {
    RenderLock lock;
    const bool flashed = layout_.drawChoiceSelected(renderer, readerFontId(), choiceIndex);
    if (flashed) {
      renderer.displayBufferAsync(HalDisplay::FAST_REFRESH);
    }

    // @autocheckpoint: capture pre-choice state before dimming history or choosing.
    if (currentMeta_.hasAutoCheckpoint()) {
      stageCheckpoint("", layout_.paragraphs());
    }

    layout_.markHistoryOld();
    const eenk::ChooseResult res = runner_.choose(static_cast<size_t>(choiceIndex));
    if (!res.ok) {
      errorMessage_ = res.runtimeError ? utf8FoldTypography(res.errorMessage) : "CHOICE FAILED";
      view_ = View::Error;
    } else {
      if (res.hasCheckpointTag) {
        stageCheckpoint(res.checkpointTitle, layout_.paragraphs());
      }
      executeTurn();
    }

    if (flashed) {
      renderer.waitRefreshComplete();
    }
  }
  requestUpdate();
}

uint32_t EenkActivity::surfaceMeaning() const {
  if (view_ != View::Playing) return 0;
  uint32_t m = paintclock::kMeaningSeed;
  m = paintclock::mixMeaning(m, static_cast<uint32_t>(view_));
  m = paintclock::mixMeaning(m, static_cast<uint32_t>(layout_.scrollY()));
  m = paintclock::mixMeaning(m, layout_.choicesRevealed() ? 1u : 0u);
  m = paintclock::mixMeaning(m, static_cast<uint32_t>(layout_.choiceCount()));
  return m;
}

void EenkActivity::routeToyboxInput() {
  const bool inDrawer = (view_ == View::StoryMenu || view_ == View::Settings || view_ == View::Checkpoints ||
                         view_ == View::ConfirmRestart || view_ == View::ConfirmRewind);
  if (inDrawer && mappedInput.homeButtonAction() == HomeButtonAction::ReaderMenu) {
    {
      RenderLock lock;
      view_ = View::Playing;
    }
    requestUpdate();
    return;
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (view_ == View::Library) {
      shelf::leave(renderer, mappedInput);
    } else if (view_ == View::StoryMenu) {
      {
        RenderLock lock;
        view_ = View::Playing;
      }
      requestUpdate();
    } else if (view_ == View::ConfirmRewind) {
      {
        RenderLock lock;
        view_ = confirmRewindFromList_ ? View::Checkpoints : View::StoryMenu;
        interactionsReady_ = false;
      }
      requestUpdate();
    } else if (view_ == View::Settings || view_ == View::Checkpoints || view_ == View::ConfirmRestart) {
      {
        RenderLock lock;
        view_ = View::StoryMenu;
        interactionsReady_ = false;
      }
      requestUpdate();
    } else {
      returnToLibrary();
    }
    return;
  }

  // Paging via vertical swipe and side keys in Library and Checkpoints.
  const bool canScrollCheckpoints =
      (view_ == View::Checkpoints && static_cast<int>(checkpointRows_.size()) > checkpointsVisibleRows_);
  if ((view_ == View::Library && libraryPageCount_ > 1) || canScrollCheckpoints) {
    const MappedInputManager::SwipeDir swipe = mappedInput.wasSwipe();
    int pageDelta = 0;
    if (swipe == MappedInputManager::SwipeDir::Up || mappedInput.wasReleased(MappedInputManager::Button::Down) ||
        mappedInput.wasReleased(MappedInputManager::Button::PageForward)) {
      pageDelta = 1;
    } else if (swipe == MappedInputManager::SwipeDir::Down || mappedInput.wasReleased(MappedInputManager::Button::Up) ||
               mappedInput.wasReleased(MappedInputManager::Button::PageBack)) {
      pageDelta = -1;
    }
    if (pageDelta != 0) {
      if (view_ == View::Library) {
        setLibraryPage(shelfui::pageStepClamped(libraryPage_, libraryPageCount_, pageDelta));
      } else {
        scrollCheckpointsBy(pageDelta * checkpointsVisibleRows_);
      }
      return;
    }
  }

  int tapX = 0;
  int tapY = 0;
  if (!mappedInput.wasScreenTapped(tapX, tapY) || !interactionsReady_) return;

  fui::InputSnapshot input;
  input.touchReleased = true;
  input.touchX = static_cast<int16_t>(tapX);
  input.touchY = static_cast<int16_t>(tapY);
  const fui::ActionEvent ev = interactions_.route(input);

  // Match CrossPoint's EPUB reader drawer: tapping the right-edge scrollbar
  // strip pages the list (upper half = previous page, lower half = next).
  if (canScrollCheckpoints && ev.action != eenkui::ActionDismissDrawer && tapX >= renderer.getScreenWidth() - 44 &&
      tapY >= renderer.getScreenHeight() - checkpointsSheetH_) {
    const int sheetMidY = renderer.getScreenHeight() - checkpointsSheetH_ / 2;
    scrollCheckpointsBy((tapY >= sheetMidY ? 1 : -1) * checkpointsVisibleRows_);
    return;
  }

  switch (ev.action) {
    case eenkui::ActionOpenStory:
      beginOpenStory(ev.value);
      break;
    case eenkui::ActionGoToPage:
      if (view_ == View::Library) {
        setLibraryPage(ev.value);
      }
      break;
    case eenkui::ActionDismissDrawer: {
      RenderLock lock;
      view_ = View::Playing;
    }
      requestUpdate();
      break;
    case eenkui::ActionStoryMenu:
      if (ev.value == eenkui::MenuRowRewindLast) {
        const int unnamedIdx = saveStore_.unnamedCheckpointIndex();
        if (unnamedIdx >= 0) {
          openConfirmRewind(static_cast<size_t>(unnamedIdx), "", true, false);
        } else {
          std::vector<std::pair<size_t, std::string>> named;
          saveStore_.namedCheckpoints(named);
          if (!named.empty()) {
            openConfirmRewind(named.back().first, utf8FoldTypography(named.back().second), false, false);
          }
        }
      } else if (ev.value == eenkui::MenuRowRewindList) {
        {
          RenderLock lock;
          rebuildCheckpointsList();
          view_ = View::Checkpoints;
          interactionsReady_ = false;
        }
        requestUpdate();
      } else if (ev.value == eenkui::MenuRowSettings) {
        {
          RenderLock lock;
          view_ = View::Settings;
          interactionsReady_ = false;
        }
        requestUpdate();
      } else if (ev.value == eenkui::MenuRowRestart) {
        {
          RenderLock lock;
          view_ = View::ConfirmRestart;
          interactionsReady_ = false;
        }
        requestUpdate();
      } else if (ev.value == eenkui::MenuRowLibrary) {
        returnToLibrary();
      }
      break;
    case eenkui::ActionToggleSetting: {
      {
        RenderLock lock;
        if (ev.value == eenkui::SettingFontSize) {
          settings_.fontSize = eenksettings::nextFontSize(settings_.fontSize);
        } else if (ev.value == eenkui::SettingMargins) {
          settings_.margins = eenksettings::nextMargins(settings_.margins);
        } else if (ev.value == eenkui::SettingOverrideFont) {
          settings_.overrideStoryFont = !settings_.overrideStoryFont;
        }
        applySettingsToOpenStory();
      }
      saveSettings();
      requestUpdate();
      break;
    }
    case eenkui::ActionRewindCheckpoint: {
      for (const auto& row : checkpointRows_) {
        if (static_cast<int16_t>(row.storeIndex) == ev.value) {
          openConfirmRewind(row.storeIndex, row.label, row.isUnnamed, true);
          break;
        }
      }
      break;
    }
    case eenkui::ActionConfirmRewind: {
      bool ok = false;
      {
        RenderLock lock;
        ok = rewindToCheckpoint(pendingRewindIndex_);
        if (!ok) {
          errorMessage_ = "COULD NOT RESTORE CHECKPOINT";
          view_ = View::Error;
        }
        interactionsReady_ = false;
      }
      requestUpdate();
      break;
    }
    case eenkui::ActionCancelRewind: {
      {
        RenderLock lock;
        view_ = confirmRewindFromList_ ? View::Checkpoints : View::StoryMenu;
        interactionsReady_ = false;
      }
      requestUpdate();
      break;
    }
    case eenkui::ActionConfirmRestart: {
      {
        RenderLock lock;
        startFreshStory();
      }
      requestUpdate();
      break;
    }
    case eenkui::ActionCancelRestart: {
      {
        RenderLock lock;
        view_ = View::StoryMenu;
        interactionsReady_ = false;
      }
      requestUpdate();
      break;
    }
    case eenkui::ActionNoticeBack:
      returnToLibrary();
      break;
    default:
      break;
  }
}

void EenkActivity::routePlayerInput() {
  auto openStoryMenu = [this]() {
    {
      RenderLock lock;
      view_ = View::StoryMenu;
      interactionsReady_ = false;
    }
    requestUpdate();
  };

  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    openStoryMenu();
    return;
  }

  // Honor CrossPoint's Reader Menu bindings: Home-button / Power-button action
  // (default on X4 Pro: long-press Home) and non-tap touch menu gestures.
  if (mappedInput.homeButtonAction() == HomeButtonAction::ReaderMenu ||
      (mappedInput.hasTouch() &&
       (mappedInput.wasMenuGesture() ||
        (SETTINGS.showReaderMenu == CrossPointSettings::READER_MENU_SWIPE_UP && mappedInput.wasReaderMenuSwipeUp())))) {
    openStoryMenu();
    return;
  }

  const int fontId = readerFontId();

  const MappedInputManager::SwipeDir swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Up || mappedInput.wasReleased(MappedInputManager::Button::Down) ||
      mappedInput.wasReleased(MappedInputManager::Button::PageForward)) {
    bool moved = false;
    {
      RenderLock lock;
      moved = layout_.pageDown(renderer, fontId);
    }
    if (moved) requestUpdate();
    return;
  }
  if (swipe == MappedInputManager::SwipeDir::Down || mappedInput.wasReleased(MappedInputManager::Button::Up) ||
      mappedInput.wasReleased(MappedInputManager::Button::PageBack)) {
    bool moved = false;
    {
      RenderLock lock;
      moved = layout_.pageUp(renderer, fontId);
    }
    if (moved) requestUpdate();
    return;
  }

  int tapX = 0;
  int tapY = 0;
  if (!mappedInput.wasScreenTapped(tapX, tapY)) return;
  if (!surfaceRevealed()) return;

  const auto rects = layout_.visibleChoiceRects(renderer, fontId);
  for (const auto& r : rects) {
    if (r.contains(tapX, tapY)) {
      activateChoice(r.index);
      return;
    }
  }

  const int sh = renderer.getScreenHeight();
  const int sw = renderer.getScreenWidth();

  // Center-third tap for Reader Menu (checked AFTER choice buttons so tapping
  // a choice that sits in the center third always activates that choice).
  if (SETTINGS.showReaderMenu == CrossPointSettings::READER_MENU_TAP && tapX >= sw / 3 && tapX < sw - sw / 3 &&
      tapY >= sh / 3 && tapY < sh - sh / 3) {
    openStoryMenu();
    return;
  }

  if (tapY >= sh - 48) {
    bool moved = false;
    {
      RenderLock lock;
      moved = (tapX >= sw / 2) ? layout_.pageDown(renderer, fontId) : layout_.pageUp(renderer, fontId);
    }
    if (moved) requestUpdate();
  }
}

void EenkActivity::loop() {
  keepAwakeOneTick_ = false;

  if (view_ == View::Installing) {
    if (!pendingPackages_.empty()) {
      const std::string pkgPath = pendingPackages_.front();
      pendingPackages_.erase(pendingPackages_.begin());

      const eenkpkg::InstallResult res = eenkpkg::installPackage(pkgPath);
      if (!res.ok) {
        LOG_ERR(kTag, "package install failed for %s: %s", pkgPath.c_str(), res.error.c_str());
      } else {
        eenksleep::invalidateCoverCache();
      }

      {
        RenderLock lock;
        if (!pendingPackages_.empty()) {
          installingLabel_ = eenkpkg::packageDisplayName(pendingPackages_.front());
        } else {
          installingLabel_.clear();
          scanLibrary();
          view_ = View::Library;
        }
        interactionsReady_ = false;
      }
      requestUpdate();
      return;
    }

    {
      RenderLock lock;
      scanLibrary();
      view_ = View::Library;
      interactionsReady_ = false;
    }
    requestUpdate();
    return;
  }

  if (view_ == View::Loading && pendingStoryIndex_ >= 0) {
    const int idx = pendingStoryIndex_;
    pendingStoryIndex_ = -1;
    bool loaded = false;
    std::string openedPath;
    {
      RenderLock lock;
      if (idx >= 0 && static_cast<size_t>(idx) < library_.size() &&
          loadStoryIntoPsram(library_[static_cast<size_t>(idx)])) {
        currentStoryIndex_ = idx;
        openedPath = library_[static_cast<size_t>(idx)].path;
        restoreSavedOrStartFresh();
        loaded = (view_ == View::Playing);
      } else {
        view_ = View::Error;
      }
      interactionsReady_ = false;
    }
    if (loaded) {
      writeSessionPath(openedPath);
    } else {
      writeSessionPath("");
    }
    requestUpdate();
    return;
  }

  if (view_ == View::Library) {
    const bool ranSession = serialServer_.poll([this]() {
      {
        RenderLock lock;
        serialConnected_ = true;
        view_ = View::Connected;
        interactionsReady_ = false;
      }
      requestUpdateAndWait();
    });
    if (ranSession) {
      eenksleep::invalidateCoverCache();
      serialConnected_ = false;
      keepAwakeOneTick_ = true;
      {
        RenderLock lock;
        queuePendingPackagesOrShowLibrary();
        if (view_ == View::Library) {
          scanLibrary();
        }
        interactionsReady_ = false;
      }
      requestUpdate();
      return;
    }
  }

  if (view_ == View::Playing) {
    routePlayerInput();
  } else {
    routeToyboxInput();
  }
}

void EenkActivity::render(RenderLock&&) {
  if (view_ == View::Playing) {
    layout_.render(renderer, readerFontId(), -1);
    renderer.displayBuffer();
    return;
  }

  const bool isDrawerOverlay = (view_ == View::StoryMenu || view_ == View::Settings || view_ == View::Checkpoints ||
                                view_ == View::ConfirmRestart || view_ == View::ConfirmRewind);
  if (isDrawerOverlay) {
    // Draw the live story underneath the CrossPoint UITheme bottom drawer so
    // the reader stays in context and Settings updates preview live above it.
    layout_.render(renderer, readerFontId(), -1);
  } else {
    renderer.clearScreen();
  }

  fui::GfxRendererTarget target = makeUiTarget(renderer);
  const fui::ThemeTokens tokens = uiThemeTokens(target);
  const fui::InputSnapshot noInput;
  toybox::Frame frame(target, target.deviceContext(), noInput, interactions_);
  toybox::Screen screen(frame, tokens);

  switch (view_) {
    case View::Library: {
      const int start = libraryPage_ * libraryRowsPerPage_;
      const int total = static_cast<int>(library_.size());
      const int sliceCount = std::max(0, std::min(libraryRowsPerPage_, total - start));
      std::vector<eenkui::LibraryItem> slice;
      slice.reserve(static_cast<size_t>(sliceCount));
      for (int i = 0; i < sliceCount; ++i) {
        const auto& e = library_[static_cast<size_t>(start + i)];
        eenkui::LibraryItem item;
        item.title = e.title.c_str();
        item.author = e.author.empty() ? nullptr : e.author.c_str();
        item.storyIndex = static_cast<int16_t>(start + i);
        item.hasThumb = e.hasThumb;
        slice.push_back(item);
      }
      std::vector<fui::Rect> thumbRects(static_cast<size_t>(sliceCount), fui::Rect{0, 0, 0, 0});
      eenkui::LibraryModel model;
      model.title = "eenk";
      model.items = slice.empty() ? nullptr : slice.data();
      model.count = sliceCount;
      model.page = libraryPage_;
      model.pageCount = libraryPageCount_;
      model.outThumbRects = thumbRects.empty() ? nullptr : thumbRects.data();
      eenkui::buildLibrary(screen, model);
      for (int i = 0; i < sliceCount; ++i) {
        const auto& e = library_[static_cast<size_t>(start + i)];
        if (e.hasThumb && thumbRects[static_cast<size_t>(i)].width > 0 &&
            thumbRects[static_cast<size_t>(i)].height > 0) {
          draw1BppThumb(renderer, e.mediaPath, e.thumb, thumbRects[static_cast<size_t>(i)]);
        }
      }
      toybox::reportOverflow(interactions_, "Eenk library");
      break;
    }
    case View::Installing: {
      eenkui::StatusModel model;
      model.title = "eenk";
      model.headline = "Installing";
      model.message = installingLabel_.empty() ? "Story package" : installingLabel_.c_str();
      eenkui::buildStatus(screen, model);
      break;
    }
    case View::Connected: {
      eenkui::StatusModel model;
      model.title = "eenk";
      model.headline = "USB Connected";
      model.message = "Transfer stories from eenky or the device manager.";
      eenkui::buildStatus(screen, model);
      break;
    }
    case View::Loading: {
      eenkui::StatusModel model;
      model.title = "eenk";
      model.headline = "Loading";
      model.message = currentTitle_.c_str();
      eenkui::buildStatus(screen, model);
      break;
    }
    case View::StoryMenu: {
      eenkui::StoryMenuModel model;
      model.storyTitle = currentTitle_.empty() ? "Story" : currentTitle_.c_str();
      model.checkpointCount = totalCheckpointCount();
      model.storyEnded = layout_.storyEnded();
      eenkui::buildStoryMenu(screen, model);
      toybox::reportOverflow(interactions_, "Eenk story menu");
      break;
    }
    case View::Settings: {
      eenkui::SettingsModel model;
      model.fontSizeValue = eenksettings::fontSizeLabel(settings_.fontSize);
      model.marginsValue = eenksettings::marginsLabel(settings_.margins);
      model.storyFontValue = settings_.overrideStoryFont ? "Device" : "Story";
      eenkui::buildSettings(screen, model);
      toybox::reportOverflow(interactions_, "Eenk settings");
      break;
    }
    case View::Checkpoints: {
      std::vector<fui::ListItem> items;
      items.reserve(checkpointRows_.size());
      for (const auto& row : checkpointRows_) {
        fui::ListItem item;
        item.label = row.label.c_str();
        item.actionValue = static_cast<int16_t>(row.storeIndex);
        items.push_back(item);
      }
      eenkui::CheckpointsModel model;
      model.title = "Rewind to...";
      model.items = items.empty() ? nullptr : items.data();
      model.count = static_cast<int>(items.size());
      model.topIndex = checkpointsTop_;
      eenkui::buildCheckpoints(screen, model);
      toybox::reportOverflow(interactions_, "Eenk checkpoints");
      break;
    }
    case View::ConfirmRestart: {
      eenkui::ConfirmModel model;
      eenkui::buildConfirmRestart(screen, model);
      toybox::reportOverflow(interactions_, "Eenk confirm restart");
      break;
    }
    case View::ConfirmRewind: {
      eenkui::ConfirmModel model;
      model.title = "Confirm Rewind";
      model.message = confirmRewindMessage_.c_str();
      model.submessage = confirmRewindSubmessage_.empty() ? nullptr : confirmRewindSubmessage_.c_str();
      model.confirmLabel = "Rewind";
      model.cancelLabel = "Cancel";
      model.confirmAction = eenkui::ActionConfirmRewind;
      model.cancelAction = eenkui::ActionCancelRewind;
      eenkui::buildConfirmDrawer(screen, model);
      toybox::reportOverflow(interactions_, "Eenk confirm rewind");
      break;
    }
    case View::Error: {
      eenkui::StatusModel model;
      model.title = "eenk";
      model.headline = "Story Error";
      model.message = errorMessage_.empty() ? "Could not load story." : errorMessage_.c_str();
      model.actionLabel = "Back";
      model.action = eenkui::ActionNoticeBack;
      eenkui::buildStatus(screen, model);
      toybox::reportOverflow(interactions_, "Eenk error");
      break;
    }
    case View::Playing:
      break;
  }

  interactionsReady_ = true;
  renderer.displayBuffer();
}
