// Freestanding host tests for EenkSession pack/unpack (no Arduino/SD/renderer).
#include <cstdio>
#include <cstring>
#include <string>

#include "../../src/apps_local/eenk/EenkSession.h"

namespace {

int checks = 0;
int failures = 0;

void check(const bool cond, const char* expr, const int line) {
  ++checks;
  if (!cond) {
    ++failures;
    std::printf("FAIL test_eenk_session.cpp:%d: %s\n", line, expr);
  }
}

#define CHECK(c) check((c), #c, __LINE__)

void testRoundTripOpenStory() {
  eenksession::SessionState in;
  in.openStoryPath = "/stories/the_intercept/story.bin";
  const std::string payload = eenksession::pack(in);

  eenksession::SessionState out;
  CHECK(eenksession::unpack(payload.data(), payload.size(), out));
  CHECK(out.openStoryPath == in.openStoryPath);
}

void testRoundTripEmptyLibrary() {
  eenksession::SessionState in;
  const std::string payload = eenksession::pack(in);

  eenksession::SessionState out;
  out.openStoryPath = "/stale";
  CHECK(eenksession::unpack(payload.data(), payload.size(), out));
  CHECK(out.openStoryPath.empty());
}

void testUnknownLinesAndCrLf() {
  const char* raw = "EENK_SESSION 1\r\nfuture_key=hello\r\npath=/stories/demo/story.bin\r\n\r\n";
  eenksession::SessionState out;
  CHECK(eenksession::unpack(raw, std::strlen(raw), out));
  CHECK(out.openStoryPath == "/stories/demo/story.bin");
}

void testMalformedInputsFailClosed() {
  eenksession::SessionState out;
  out.openStoryPath = "/stale";
  CHECK(!eenksession::unpack(nullptr, 0, out));
  CHECK(out.openStoryPath.empty());

  CHECK(!eenksession::unpack("", 0, out));
  CHECK(out.openStoryPath.empty());

  const char* badMagic = "NOT_EENK 1\npath=/stories/a/story.bin\n";
  CHECK(!eenksession::unpack(badMagic, std::strlen(badMagic), out));
  CHECK(out.openStoryPath.empty());

  const char* futureVer = "EENK_SESSION 99\npath=/stories/a/story.bin\n";
  CHECK(!eenksession::unpack(futureVer, std::strlen(futureVer), out));
  CHECK(out.openStoryPath.empty());

  const char* zeroVer = "EENK_SESSION 0\npath=/stories/a/story.bin\n";
  CHECK(!eenksession::unpack(zeroVer, std::strlen(zeroVer), out));
  CHECK(out.openStoryPath.empty());

  const char* garbageVer = "EENK_SESSION 1abc\npath=/stories/a/story.bin\n";
  CHECK(!eenksession::unpack(garbageVer, std::strlen(garbageVer), out));
  CHECK(out.openStoryPath.empty());
}

void testInvalidPathsIgnored() {
  // Relative path must not be accepted.
  const char* rel = "EENK_SESSION 1\npath=stories/a/story.bin\n";
  eenksession::SessionState out;
  CHECK(eenksession::unpack(rel, std::strlen(rel), out));
  CHECK(out.openStoryPath.empty());

  // Embedded newline is stripped by pack() so it cannot smuggle a second field.
  eenksession::SessionState in;
  in.openStoryPath = "/stories/a\npath=/stories/b";
  const std::string payload = eenksession::pack(in);
  CHECK(eenksession::unpack(payload.data(), payload.size(), out));
  CHECK(out.openStoryPath.empty());

  // Oversized path is rejected on both pack and unpack.
  std::string huge = "/";
  huge.append(eenksession::kMaxPathLen + 10, 'x');
  in.openStoryPath = huge;
  const std::string hugePacked = eenksession::pack(in);
  CHECK(eenksession::unpack(hugePacked.data(), hugePacked.size(), out));
  CHECK(out.openStoryPath.empty());

  const std::string hugeRaw = "EENK_SESSION 1\npath=" + huge + "\n";
  CHECK(eenksession::unpack(hugeRaw.data(), hugeRaw.size(), out));
  CHECK(out.openStoryPath.empty());
}

}  // namespace

int main() {
  testRoundTripOpenStory();
  testRoundTripEmptyLibrary();
  testUnknownLinesAndCrLf();
  testMalformedInputsFailClosed();
  testInvalidPathsIgnored();

  if (failures > 0) {
    std::printf("%d of %d session check(s) failed\n", failures, checks);
    return 1;
  }
  std::printf("eenk session: %d checks passed\n", checks);
  return 0;
}
