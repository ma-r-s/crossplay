#include "EenkFontLoader.h"

#include <Logging.h>
#include <Memory.h>
#include <SdCardFontRegistry.h>

#include <cctype>
#include <cstring>

#if defined(ARDUINO_ARCH_ESP32)
#include <esp_heap_caps.h>
#endif

namespace eenkfont {

namespace {

constexpr const char* kTag = "EENKFNT";

bool iequals(const char* a, const char* b) {
  if (!a || !b) return false;
  while (*a && *b) {
    if (std::tolower(static_cast<unsigned char>(*a)) != std::tolower(static_cast<unsigned char>(*b))) return false;
    ++a;
    ++b;
  }
  return *a == '\0' && *b == '\0';
}

// Find `<dir>/<stem>.<ext>` trying .ttf, .otf, .ttc in order.
std::string findFontFile(const std::string& dir, const std::string& stem, std::string& outExt) {
  static constexpr const char* kExts[] = {".ttf", ".otf", ".ttc", ".TTF", ".OTF", ".TTC"};
  for (const char* ext : kExts) {
    std::string candidate = dir + "/" + stem + ext;
    if (Storage.exists(candidate.c_str())) {
      outExt = ext;
      return candidate;
    }
  }
  return {};
}

std::string findVariantFile(const std::string& dir, const std::string& stem, const char* lowerSuffix,
                            const char* capSuffix, const std::string& preferredExt) {
  const char* suffixes[2] = {lowerSuffix, capSuffix};
  for (const char* suf : suffixes) {
    std::string candidate = dir + "/" + stem + suf + preferredExt;
    if (Storage.exists(candidate.c_str())) return candidate;
    std::string ext;
    candidate = findFontFile(dir, stem + suf, ext);
    if (!candidate.empty()) return candidate;
  }
  return {};
}

}  // namespace

StoryFontLoader::~StoryFontLoader() {
  if (registeredRenderer_ != nullptr) {
    unload(*registeredRenderer_);
  }
}

#if CROSSPOINT_VECTOR_FONTS

unsigned long StoryFontLoader::streamRead(void* ctx, const unsigned long offset, unsigned char* buffer,
                                          const unsigned long count) {
  auto* s = static_cast<StreamSource*>(ctx);
  if (!s || !s->present) return 0;
  if (count == 0) return 0;
  const unsigned long cached = static_cast<unsigned long>(s->prefix.size());
  if (offset < cached) {
    const unsigned long fromCache = (offset + count <= cached) ? count : cached - offset;
    std::memcpy(buffer, s->prefix.data() + offset, fromCache);
    if (fromCache == count) return count;
    return fromCache +
           SdCardFontRegistry::halFileRead(&s->file, offset + fromCache, buffer + fromCache, count - fromCache);
  }
  return SdCardFontRegistry::halFileRead(&s->file, offset, buffer, count);
}

bool StoryFontLoader::openSource(const uint8_t style, const std::string& path) {
  if (style >= 4 || path.empty()) return false;
  HalFile f = Storage.open(path.c_str());
  if (!f || f.isDirectory()) {
    if (f) f.close();
    return false;
  }
  const size_t len = f.fileSize();
  if (len == 0) {
    f.close();
    return false;
  }

  StreamSource& s = sources_[style];
  s.file = std::move(f);
  s.size = static_cast<unsigned long>(len);
  s.prefix.clear();

#if defined(ARDUINO_ARCH_ESP32)
  // Cache up to 256 KB prefix when PSRAM has ample headroom so cmap/loca/hmtx
  // faults stay fast without touching internal DRAM.
  constexpr size_t kPrefixCap = 256 * 1024;
  const size_t want = len < kPrefixCap ? len : kPrefixCap;
  if (heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) > want + 512 * 1024) {
    s.prefix.resize(want);
    if (!s.file.seek(0) || s.file.read(s.prefix.data(), want) != static_cast<int>(want)) {
      s.prefix.clear();
    }
  }
#endif
  s.present = true;
  return true;
}

#endif

void StoryFontLoader::unload(GfxRenderer& renderer) {
  if (loaded_) {
    renderer.unregisterTtfFont(kStoryCustomFontId);
    renderer.removeFont(kStoryCustomFontId);
    loaded_ = false;
  }
  builtinFamily_ = BuiltinFamily::None;
  registeredRenderer_ = nullptr;
  loadedPath_.clear();

#if CROSSPOINT_VECTOR_FONTS
  // Destroy TtfEpdFont BEFORE closing HalFiles (TtfEpdFont borrows sources_).
  ttf_.reset();
  for (auto& s : sources_) {
    if (s.file) s.file.close();
    s.prefix.clear();
    s.prefix.shrink_to_fit();
    s.size = 0;
    s.present = false;
  }
#endif
}

bool StoryFontLoader::loadForStory(GfxRenderer& renderer, const char* storyBinPath, const eenk::StoryMetadata& meta,
                                   const uint16_t pointSize, const bool overrideStoryFont) {
  unload(renderer);

  if (overrideStoryFont) return false;

  char stemBuf[24] = {};
  if (!meta.getFontStem(stemBuf, sizeof(stemBuf)) || stemBuf[0] == '\0') {
    return false;
  }

  if (iequals(stemBuf, "sans") || iequals(stemBuf, "sans-medium")) {
    builtinFamily_ = BuiltinFamily::Sans;
    return false;
  }
  if (iequals(stemBuf, "sans-small")) {
    builtinFamily_ = BuiltinFamily::SansSmall;
    return false;
  }

  const bool isSerifMedium = iequals(stemBuf, "serif") || iequals(stemBuf, "serif-medium");
  const bool isSerifSmall = iequals(stemBuf, "serif-small");
  const bool isSerifToken = isSerifMedium || isSerifSmall;
  if (iequals(stemBuf, "mono")) {
    return false;
  }

#if !CROSSPOINT_VECTOR_FONTS
  (void)storyBinPath;
  (void)pointSize;
  if (isSerifSmall)
    builtinFamily_ = BuiltinFamily::SerifSmall;
  else if (isSerifMedium)
    builtinFamily_ = BuiltinFamily::Serif;
  return false;
#else
  std::string storyBase;
  std::string storyDir;
  eenk::parseStoryPath(storyBinPath, storyBase, storyDir);

  const std::string stem = isSerifToken ? std::string("serif") : std::string(stemBuf);
  std::string searchDirs[3];
  int dirCount = 0;
  if (!storyDir.empty()) searchDirs[dirCount++] = storyDir;
  searchDirs[dirCount++] = "/.fonts";
  searchDirs[dirCount++] = "/fonts";

  std::string regularPath;
  std::string foundDir;
  std::string ext;
  for (int i = 0; i < dirCount; ++i) {
    regularPath = findFontFile(searchDirs[i], stem, ext);
    if (!regularPath.empty()) {
      foundDir = searchDirs[i];
      break;
    }
  }
  if (regularPath.empty()) {
    if (isSerifSmall) {
      builtinFamily_ = BuiltinFamily::SerifSmall;
      LOG_DBG(kTag, "@font '%s' using built-in small serif cut", stemBuf);
    } else if (isSerifMedium) {
      builtinFamily_ = BuiltinFamily::Serif;
      LOG_DBG(kTag, "@font '%s' using built-in serif cut", stemBuf);
    } else {
      LOG_DBG(kTag, "@font '%s' not found on SD; using reader font", stem.c_str());
    }
    return false;
  }

  if (!openSource(TtfEpdFont::Regular, regularPath)) {
    LOG_ERR(kTag, "could not open @font %s", regularPath.c_str());
    unload(renderer);
    return false;
  }

  const std::string boldPath = findVariantFile(foundDir, stem, "-bold", "-Bold", ext);
  if (!boldPath.empty()) openSource(TtfEpdFont::Bold, boldPath);
  const std::string italicPath = findVariantFile(foundDir, stem, "-italic", "-Italic", ext);
  if (!italicPath.empty()) openSource(TtfEpdFont::Italic, italicPath);
  const std::string boldItalicPath = findVariantFile(foundDir, stem, "-bolditalic", "-BoldItalic", ext);
  if (!boldItalicPath.empty()) openSource(TtfEpdFont::BoldItalic, boldItalicPath);

  auto font = makeUniqueNoThrow<TtfEpdFont>();
  if (!font) {
    unload(renderer);
    return false;
  }

  for (uint8_t st = 0; st < 4; ++st) {
    if (sources_[st].present) {
      font->addStreamSource(st, &StoryFontLoader::streamRead, &sources_[st], sources_[st].size);
    }
  }

#if defined(ARDUINO_ARCH_ESP32)
  const bool havePsram = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) > 0;
  const size_t cacheBytes = havePsram ? 256 * 1024 : 32 * 1024;
  const uint16_t maxGlyphs = havePsram ? 1024 : 512;
#else
  const size_t cacheBytes = 256 * 1024;
  const uint16_t maxGlyphs = 1024;
#endif

  if (!font->load(pointSize, /*twoBit=*/true, cacheBytes, maxGlyphs)) {
    LOG_ERR(kTag, "TtfEpdFont::load failed for %s @%upt", regularPath.c_str(), static_cast<unsigned>(pointSize));
    unload(renderer);
    return false;
  }

  font->build(" ");
  ttf_ = std::move(font);
  renderer.insertFont(kStoryCustomFontId, ttf_->family());
  renderer.registerTtfFont(kStoryCustomFontId, ttf_.get());
  registeredRenderer_ = &renderer;
  loaded_ = true;
  loadedPath_ = regularPath;
  LOG_INF(kTag, "loaded @font %s @%upt", regularPath.c_str(), static_cast<unsigned>(pointSize));
  return true;
#endif
}

}  // namespace eenkfont
