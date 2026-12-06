#include "EenkSleep.h"

#include <HalStorage.h>
#include <Logging.h>
#include <eenk/EenkIo.h>
#include <eenk/EenkMeta.h>

#include <cstring>

#include "../Shelf.h"
#include "EenkMediaBmp.h"
#include "EenkSession.h"

namespace eenksleep {

namespace {

constexpr const char* kTag = "EENKSLP";
constexpr const char* kConfigDir = "/.crosspoint/eenk";
constexpr const char* kSessionPath = "/.crosspoint/eenk/session.cfg";
constexpr const char* kCoverBmpPath = "/.crosspoint/eenk/cover.bmp";
constexpr const char* kCoverBmpTmpPath = "/.crosspoint/eenk/cover.bmp.tmp";
constexpr const char* kCoverKeyPath = "/.crosspoint/eenk/cover.key";

class HalReader final : public eenk::IReader {
 public:
  explicit HalReader(HalFile& file) : file_(file), size_(static_cast<size_t>(file.size())) {}

  size_t read(void* dest, const size_t size) override {
    const int n = file_.read(static_cast<uint8_t*>(dest), size);
    return n > 0 ? static_cast<size_t>(n) : 0;
  }
  bool seek(const size_t offset) override { return file_.seek(offset); }
  size_t tell() const override { return static_cast<size_t>(file_.position()); }
  size_t size() const override { return size_; }

 private:
  HalFile& file_;
  size_t size_ = 0;
};

class HalWriter final : public eenk::IWriter {
 public:
  explicit HalWriter(HalFile& file) : file_(file) {}

  bool write(const void* data, const size_t size) override {
    return file_.write(static_cast<const uint8_t*>(data), size) == size;
  }

 private:
  HalFile& file_;
};

std::string readOpenStoryPath() {
  HalFile f;
  if (!Storage.openFileForRead(kTag, kSessionPath, f)) return {};
  char buf[512];
  const int n = f.read(buf, sizeof(buf) - 1);
  f.close();
  if (n <= 0) return {};
  buf[n] = '\0';
  eenksession::SessionState st;
  if (!eenksession::unpack(buf, static_cast<size_t>(n), st)) return {};
  return st.openStoryPath;
}

std::string readSmallTextFile(const char* path) {
  HalFile f;
  if (!Storage.openFileForRead(kTag, path, f)) return {};
  char buf[512];
  const int n = f.read(buf, sizeof(buf) - 1);
  f.close();
  if (n <= 0) return {};
  return std::string(buf, static_cast<size_t>(n));
}

bool writeSmallTextFile(const char* path, const std::string& text) {
  HalFile f;
  if (!Storage.openFileForWrite(kTag, path, f)) return false;
  const size_t written = f.write(reinterpret_cast<const uint8_t*>(text.data()), text.size());
  f.close();
  return written == text.size();
}

}  // namespace

bool isActiveStoryOpen() {
  if (!shelf::isSleepingFrom("EENK")) return false;
  return !readOpenStoryPath().empty();
}

void invalidateCoverCache() { Storage.remove(kCoverKeyPath); }

bool prepareCoverBmp(std::string& outBmpPath) {
  if (!shelf::isSleepingFrom("EENK")) return false;
  const std::string storyPath = readOpenStoryPath();
  if (storyPath.empty()) return false;

  const std::string mediaPath = eenk::mediaPathForStory(storyPath.c_str());
  HalFile mediaFile;
  if (!Storage.openFileForRead(kTag, mediaPath, mediaFile)) {
    return false;
  }

  HalReader reader(mediaFile);
  eenk::MediaIndex index;
  if (!index.load(reader)) {
    mediaFile.close();
    return false;
  }

  eenk::ImageMeta cover{};
  if (!index.lookup("@cover", cover)) {
    mediaFile.close();
    return false;
  }

  const std::string key = eenkmedia::formatCoverCacheKey(storyPath, cover) + "|" +
                          std::to_string(static_cast<unsigned long>(reader.size()));
  if (Storage.exists(kCoverBmpPath) && readSmallTextFile(kCoverKeyPath) == key) {
    mediaFile.close();
    outBmpPath = kCoverBmpPath;
    return true;
  }

  Storage.mkdir("/.crosspoint");
  Storage.mkdir(kConfigDir);
  Storage.remove(kCoverBmpTmpPath);

  HalFile outFile;
  if (!Storage.openFileForWrite(kTag, kCoverBmpTmpPath, outFile)) {
    LOG_ERR(kTag, "cannot open %s for write", kCoverBmpTmpPath);
    mediaFile.close();
    return false;
  }

  HalWriter writer(outFile);
  const bool ok = eenkmedia::writeEntryAs1BppBmp(reader, cover, writer);
  outFile.close();
  mediaFile.close();

  if (!ok) {
    LOG_ERR(kTag, "failed to export @cover from %s", mediaPath.c_str());
    Storage.remove(kCoverBmpTmpPath);
    return false;
  }

  Storage.remove(kCoverBmpPath);
  if (!Storage.rename(kCoverBmpTmpPath, kCoverBmpPath)) {
    LOG_ERR(kTag, "failed to promote %s", kCoverBmpPath);
    Storage.remove(kCoverBmpTmpPath);
    return false;
  }

  writeSmallTextFile(kCoverKeyPath, key);
  LOG_INF(kTag, "exported sleep cover %ux%u from %s", static_cast<unsigned>(cover.width),
          static_cast<unsigned>(cover.height), mediaPath.c_str());
  outBmpPath = kCoverBmpPath;
  return true;
}

}  // namespace eenksleep
