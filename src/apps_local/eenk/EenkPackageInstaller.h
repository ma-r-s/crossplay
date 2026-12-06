#pragma once

#include <string>
#include <vector>

namespace eenkpkg {

struct InstallResult {
  bool ok = false;
  std::string folderName;
  std::string storyTitle;
  std::string error;
};

// Find pending *.eenk archives in /stories and /stories/inbox (sorted, capped).
std::vector<std::string> findPendingPackages();

// Human-friendly folded display name derived from an archive path for status UI.
std::string packageDisplayName(const std::string& archivePath);

// Unpack a .eenk ZIP archive into /stories/<folder>/ for CrossPlay (keeps
// story.bin, story.media, and .ttf/.otf/.ttc/.cpfont; skips .epdfont).
// Deletes the archive after verifying story.bin on disk; renames corrupt
// archives to .eenk.bad so the library does not retry them in a loop.
InstallResult installPackage(const std::string& archivePath);

}  // namespace eenkpkg
