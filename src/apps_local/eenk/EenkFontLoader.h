#pragma once

// Story-scoped @font TrueType/OpenType loader for the eenk CrossPlay app.
// Resolves <storyDir>/<stem>.ttf -> /.fonts/<stem>.ttf -> /fonts/<stem>.ttf
// (plus optional -bold/-italic/-bolditalic variants) and streams through
// CrossPlay's TtfEpdFont under a dedicated private font ID.
//
// Always unregisters from GfxRenderer before freeing TtfEpdFont or closing
// the backing HalFile handles.

#include <GfxRenderer.h>
#include <HalStorage.h>
#include <TtfEpdFont.h>
#include <eenk/EenkMeta.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace eenkfont {

// Private font ID ("EENK") outside CrossPoint's generated/SD font ID space.
constexpr int kStoryCustomFontId = 0x45454E4B;

enum class BuiltinFamily : uint8_t {
  None = 0,
  Sans = 1,
  SansSmall = 2,
  Serif = 3,
  SerifSmall = 4,
};

class StoryFontLoader {
 public:
  StoryFontLoader() = default;
  ~StoryFontLoader();

  StoryFontLoader(const StoryFontLoader&) = delete;
  StoryFontLoader& operator=(const StoryFontLoader&) = delete;

  // Attempt to load the story's @font hint at pointSize.
  // Returns true if a custom TTF/OTF/TTC font was loaded and registered under
  // kStoryCustomFontId; returns false if no custom font applies (in which case
  // builtinFamily() reports whether @font requested built-in sans or serif).
  bool loadForStory(GfxRenderer& renderer, const char* storyBinPath, const eenk::StoryMetadata& meta,
                    uint16_t pointSize, bool overrideStoryFont);

  // Unregister from GfxRenderer and release TtfEpdFont + backing SD handles.
  void unload(GfxRenderer& renderer);

  bool isLoaded() const { return loaded_; }
  BuiltinFamily builtinFamily() const { return builtinFamily_; }
  int fontId() const { return loaded_ ? kStoryCustomFontId : 0; }
  const std::string& loadedPath() const { return loadedPath_; }

 private:
#if CROSSPOINT_VECTOR_FONTS
  struct StreamSource {
    HalFile file;
    unsigned long size = 0;
    freeink::font::PsramVector<uint8_t> prefix;
    bool present = false;
  };

  static unsigned long streamRead(void* ctx, unsigned long offset, unsigned char* buffer, unsigned long count);
  bool openSource(uint8_t style, const std::string& path);

  std::unique_ptr<TtfEpdFont> ttf_;
  StreamSource sources_[4];
#endif
  GfxRenderer* registeredRenderer_ = nullptr;
  bool loaded_ = false;
  BuiltinFamily builtinFamily_ = BuiltinFamily::None;
  std::string loadedPath_;
};

}  // namespace eenkfont
