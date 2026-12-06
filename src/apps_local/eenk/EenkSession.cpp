#include "EenkSession.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace eenksession {

namespace {

std::string trimLine(const char* begin, const char* end) {
  while (begin < end && (*begin == ' ' || *begin == '\t' || *begin == '\r' || *begin == '\n')) ++begin;
  while (end > begin && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' || end[-1] == '\n')) --end;
  return std::string(begin, static_cast<size_t>(end - begin));
}

}  // namespace

std::string pack(const SessionState& state) {
  std::string out;
  out.reserve(64 + state.openStoryPath.size());
  out += "EENK_SESSION ";
  out += std::to_string(kFormatVersion);
  out += '\n';
  if (!state.openStoryPath.empty() && state.openStoryPath.size() <= kMaxPathLen) {
    // Reject embedded newlines so the line format stays unambiguous.
    if (state.openStoryPath.find('\n') == std::string::npos && state.openStoryPath.find('\r') == std::string::npos) {
      out += "path=";
      out += state.openStoryPath;
      out += '\n';
    }
  }
  return out;
}

bool unpack(const char* data, const size_t len, SessionState& out) {
  out = SessionState{};
  if (data == nullptr || len == 0) return false;

  const char* p = data;
  const char* end = data + len;

  auto nextLine = [&](std::string& lineOut) -> bool {
    if (p >= end) return false;
    const char* nl = static_cast<const char*>(std::memchr(p, '\n', static_cast<size_t>(end - p)));
    const char* lineEnd = nl ? nl : end;
    lineOut = trimLine(p, lineEnd);
    p = nl ? nl + 1 : end;
    return true;
  };

  std::string header;
  if (!nextLine(header)) return false;
  constexpr const char* kPrefix = "EENK_SESSION ";
  constexpr size_t kPrefixLen = 13;
  if (header.size() <= kPrefixLen || header.compare(0, kPrefixLen, kPrefix) != 0) {
    return false;
  }

  char* numEnd = nullptr;
  const long version = std::strtol(header.c_str() + kPrefixLen, &numEnd, 10);
  if (numEnd == header.c_str() + kPrefixLen || *numEnd != '\0' || version < 1 || version > kFormatVersion) {
    return false;
  }

  std::string line;
  while (nextLine(line)) {
    if (line.empty()) continue;
    if (line.rfind("path=", 0) == 0) {
      std::string path = line.substr(5);
      if (path.size() <= kMaxPathLen && !path.empty() && path[0] == '/') {
        out.openStoryPath = std::move(path);
      }
    }
  }
  return true;
}

}  // namespace eenksession
