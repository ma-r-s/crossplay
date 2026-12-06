#include "EenkPackageInstaller.h"

#include <HalStorage.h>
#include <Logging.h>
#include <Print.h>
#include <Utf8.h>
#include <ZipFile.h>
#include <eenk/EenkMeta.h>
#include <eenk/EenkPackage.h>

#include <algorithm>
#include <cctype>
#include <cstring>

namespace eenkpkg {

namespace {

constexpr const char* kTag = "EENKPKG";
constexpr const char* kStoriesDir = "/stories";
constexpr const char* kInboxDir = "/stories/inbox";
constexpr size_t kMaxPendingPackages = 32;
constexpr size_t kStreamChunkBytes = 4096;

bool endsWithEenk(const char* name) {
  const size_t len = std::strlen(name);
  if (len < 5) return false;
  const char* ext = name + len - 5;
  return ext[0] == '.' && (ext[1] == 'e' || ext[1] == 'E') && (ext[2] == 'e' || ext[2] == 'E') &&
         (ext[3] == 'n' || ext[3] == 'N') && (ext[4] == 'k' || ext[4] == 'K');
}

std::string stemFromArchivePath(const std::string& path) {
  const size_t slash = path.find_last_of('/');
  std::string base = (slash != std::string::npos) ? path.substr(slash + 1) : path;
  if (endsWithEenk(base.c_str())) {
    base.resize(base.size() - 5);
  }
  return base;
}

void scanDirForPackages(const char* dirPath, std::vector<std::string>& out) {
  HalFile dir = Storage.open(dirPath);
  if (!dir || !dir.isDirectory()) return;

  char name[128];
  for (auto entry = dir.openNextFile(); entry && out.size() < kMaxPendingPackages; entry = dir.openNextFile()) {
    if (entry.isDirectory()) continue;
    if (entry.getName(name, sizeof(name)) == 0 || name[0] == '.') continue;
    if (!endsWithEenk(name)) continue;
    out.push_back(std::string(dirPath) + "/" + name);
  }
}

// Print sink that captures only the first 128-byte StoryMetadata header and
// returns a short write thereafter so ZipFile::readFileToStream(..., true)
// stops inflating immediately.
class HeaderProbePrint final : public Print {
 public:
  size_t write(const uint8_t b) override { return write(&b, 1); }

  size_t write(const uint8_t* buffer, const size_t size) override {
    if (!buffer || size == 0) return 0;
    if (filled_ >= eenk::StoryMetadata::SIZE) return 0;
    const size_t avail = eenk::StoryMetadata::SIZE - filled_;
    const size_t take = std::min(avail, size);
    std::memcpy(buf_ + filled_, buffer, take);
    filled_ += take;
    // Once we have all 128 bytes, signal short write if more bytes were offered
    // (or on the next chunk) so ZipFile triggers allowEarlyStop.
    return (filled_ >= eenk::StoryMetadata::SIZE && take < size) ? take : take;
  }

  const uint8_t* data() const { return buf_; }
  size_t filled() const { return filled_; }

 private:
  uint8_t buf_[eenk::StoryMetadata::SIZE] = {};
  size_t filled_ = 0;
};

struct ExtractItem {
  std::string zipPath;
  eenk::PlannedEntry plan;
  size_t uncompressedSize = 0;
};

void quarantineBadArchive(const std::string& archivePath) {
  const std::string badPath = archivePath + ".bad";
  if (Storage.exists(badPath.c_str())) {
    Storage.remove(badPath.c_str());
  }
  Storage.rename(archivePath.c_str(), badPath.c_str());
}

}  // namespace

std::vector<std::string> findPendingPackages() {
  std::vector<std::string> found;
  scanDirForPackages(kStoriesDir, found);
  scanDirForPackages(kInboxDir, found);
  std::sort(found.begin(), found.end());
  return found;
}

std::string packageDisplayName(const std::string& archivePath) {
  std::string s = stemFromArchivePath(archivePath);
  for (char& ch : s) {
    if (ch == '_' || ch == '-') ch = ' ';
  }
  if (s.empty()) s = "STORY";
  return utf8FoldTypography(s);
}

InstallResult installPackage(const std::string& archivePath) {
  InstallResult res;
  const std::string fallbackStem = stemFromArchivePath(archivePath);

  ZipFile zip(archivePath);
  std::vector<ExtractItem> items;
  int storyIndex = -1;

  const bool listed = zip.enumerateFilePaths([&](const std::string_view entryPath) {
    const std::string pathStr(entryPath);
    eenk::PlannedEntry plan = eenk::planPackageEntry(pathStr.c_str(), eenk::TargetHost::CrossPlay);
    if (!plan.shouldExtract) return;
    if (plan.kind == eenk::PackageEntryKind::StoryBin) {
      if (storyIndex >= 0) return;  // keep first story.bin
      storyIndex = static_cast<int>(items.size());
    }
    items.push_back(ExtractItem{pathStr, std::move(plan), 0});
  });

  if (!listed || storyIndex < 0) {
    LOG_ERR(kTag, "invalid .eenk archive: %s (listed=%d storyIndex=%d)", archivePath.c_str(), listed ? 1 : 0,
            storyIndex);
    quarantineBadArchive(archivePath);
    res.error = "INVALID .EENK PACKAGE";
    return res;
  }

  // Probe the 128-byte StoryMetadata header from story.bin to determine the
  // canonical /stories/<folder> name and display title.
  HeaderProbePrint probe;
  eenk::StoryMetadata meta{};
  bool hasMeta = false;
  if (zip.readFileToStream(items[static_cast<size_t>(storyIndex)].zipPath.c_str(), probe, 256,
                           /*allowEarlyStop=*/true) &&
      probe.filled() >= eenk::StoryMetadata::SIZE) {
    hasMeta = eenk::StoryMetadata::parse(probe.data(), probe.filled(), &meta);
  }

  res.folderName = eenk::folderNameFromTitle(hasMeta ? meta.title : nullptr, fallbackStem.c_str());
  res.storyTitle =
      (hasMeta && meta.title[0] != '\0') ? utf8FoldTypography(meta.title) : packageDisplayName(archivePath);

  // Measure total uncompressed bytes and check free space before writing.
  uint64_t totalUncompressed = 0;
  for (auto& item : items) {
    size_t sz = 0;
    if (zip.getInflatedFileSize(item.zipPath.c_str(), &sz)) {
      item.uncompressedSize = sz;
      totalUncompressed += static_cast<uint64_t>(sz);
    }
  }
  uint64_t freeBytes = 0;
  if (Storage.freeBytes(freeBytes) && totalUncompressed > freeBytes) {
    LOG_ERR(kTag, "not enough space for %s (%llu B needed, %llu B free)", archivePath.c_str(),
            static_cast<unsigned long long>(totalUncompressed), static_cast<unsigned long long>(freeBytes));
    res.error = "NOT ENOUGH STORAGE SPACE";
    return res;
  }

  const std::string destDir = std::string(kStoriesDir) + "/" + res.folderName;
  if (!Storage.ensureDirectoryExists(destDir.c_str())) {
    LOG_ERR(kTag, "failed to create %s", destDir.c_str());
    res.error = "COULD NOT CREATE STORY FOLDER";
    return res;
  }

  const std::string tmpPath = destDir + "/.eenk_unpack.tmp";
  for (const auto& item : items) {
    const std::string destPath = destDir + "/" + item.plan.destFileName;
    if (Storage.exists(tmpPath.c_str())) {
      Storage.remove(tmpPath.c_str());
    }

    HalFile outFile;
    if (!Storage.openFileForWrite(kTag, tmpPath.c_str(), outFile)) {
      res.error = "COULD NOT WRITE EXTRACTED FILE";
      return res;
    }

    const bool ok = zip.readFileToStream(item.zipPath.c_str(), outFile, kStreamChunkBytes, /*allowEarlyStop=*/false);
    outFile.flush();
    outFile.close();

    if (!ok) {
      Storage.remove(tmpPath.c_str());
      LOG_ERR(kTag, "failed extracting %s from %s", item.zipPath.c_str(), archivePath.c_str());
      res.error = "CORRUPT PACKAGE ENTRY";
      return res;
    }

    if (!Storage.replaceFile(tmpPath.c_str(), destPath.c_str())) {
      Storage.remove(tmpPath.c_str());
      res.error = "COULD NOT FINALIZE STORY FILE";
      return res;
    }
  }

  // Verify story.bin landed with non-zero bytes before deleting the archive.
  const std::string finalStory = destDir + "/story.bin";
  HalFile verify;
  const bool verified = Storage.openFileForRead(kTag, finalStory.c_str(), verify) && verify.fileSize() > 0;
  if (verify) verify.close();
  if (!verified) {
    LOG_ERR(kTag, "story.bin verification failed at %s", finalStory.c_str());
    res.error = "STORY VERIFICATION FAILED";
    return res;
  }

  Storage.remove(archivePath.c_str());
  LOG_INF(kTag, "installed '%s' into %s (%u files)", res.storyTitle.c_str(), destDir.c_str(),
          static_cast<unsigned>(items.size()));
  res.ok = true;
  return res;
}

}  // namespace eenkpkg
