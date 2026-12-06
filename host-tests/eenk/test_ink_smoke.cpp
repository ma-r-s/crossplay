// Phase 0 smoke test: the VENDORED inkcpp runtime (lib/inkcpp, exactly as the
// firmware compiles it: no STL, no RTTI, no exceptions, via the config.h patch)
// loads a real eenky-compiled story, header and all, and plays it.
//
// What it proves for the plan: the vendored layout compiles off-device, the
// include spelling <inkcpp/include/...> works, the 128-byte eenk header is
// skipped correctly, and the .bin format eenky ships today is the one this
// runtime reads. It is not the EenkCore suite; that arrives in Phase 1.
#include <inkcpp/include/choice.h>
#include <inkcpp/include/globals.h>
#include <inkcpp/include/runner.h>
#include <inkcpp/include/story.h>

#include <csetjmp>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#ifndef INKCPP_NO_STD
#error "config.h vendor patch missing: INKCPP_NO_STD is not defined"
#endif

static int failures = 0;
#define CHECK(cond, ...)                               \
  do {                                                 \
    if (!(cond)) {                                     \
      ++failures;                                      \
      std::printf("FAIL %s:%d: ", __FILE__, __LINE__); \
      std::printf(__VA_ARGS__);                        \
      std::printf("\n");                               \
    }                                                  \
  } while (0)

static std::vector<unsigned char> readAll(const char* path) {
  std::vector<unsigned char> out;
  FILE* f = std::fopen(path, "rb");
  if (!f) return out;
  unsigned char buf[4096];
  size_t n;
  while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.insert(out.end(), buf, buf + n);
  std::fclose(f);
  return out;
}

struct Played {
  bool loaded = false;
  std::string title;
  int turns = 0;
  int lines = 0;
  int choicesSeen = 0;
  bool ended = false;
  std::string firstLine;
  std::string error;
};

// Plays up to maxTurns, always taking choice (turn % count), with a fixed seed.
static Played play(const char* path, int maxTurns) {
  Played p;
  std::vector<unsigned char> file = readAll(path);
  if (file.size() <= 128) {
    p.error = "unreadable fixture";
    return p;
  }
  const unsigned char* data = file.data();
  size_t size = file.size();
  uint32_t magic = 0;
  std::memcpy(&magic, data, 4);
  if (magic == 0x6B6E6565) {  // "eenk"
    char t[65] = {};
    std::memcpy(t, data + 8, 64);
    p.title = t;
    data += 128;
    size -= 128;
  }
  ink::runtime::story* story = ink::runtime::story::from_binary(data, size, false);
  if (!story) {
    p.error = "from_binary failed";
    return p;
  }
  {
    ink::runtime::globals globals = story->new_globals();
    ink::runtime::runner runner = story->new_runner(globals);
    runner->set_rng_seed(1234);
    p.loaded = true;
    if (setjmp(ink::g_ink_jmp_buf) != 0) {
      ink::g_ink_has_jmp_buf = false;
      p.error = std::string("ink error: ") + ink::g_ink_last_error;
    } else {
      ink::g_ink_has_jmp_buf = true;
      for (; p.turns < maxTurns; ++p.turns) {
        while (runner->can_continue()) {
          const char* line = runner->getline_alloc();
          if (line && *line && *line != '\n') {
            if (p.firstLine.empty()) p.firstLine = line;
            ++p.lines;
          }
        }
        const int count = static_cast<int>(runner->num_choices());
        if (count == 0) {
          p.ended = true;
          break;
        }
        p.choicesSeen += count;
        runner->choose(static_cast<size_t>(p.turns % count));
      }
      ink::g_ink_has_jmp_buf = false;
    }
  }
  delete story;
  return p;
}

int main(int argc, char** argv) {
  const std::string dir = argc > 1 ? argv[1] : "fixtures";

  const Played hello = play((dir + "/hello.bin").c_str(), 5);
  CHECK(hello.loaded, "hello.bin did not load: %s", hello.error.c_str());
  CHECK(hello.title == "Test Story", "header title was '%s'", hello.title.c_str());
  CHECK(hello.firstLine.rfind("Hello world", 0) == 0, "first line was '%s'", hello.firstLine.c_str());
  CHECK(hello.ended, "hello.bin should end without choices");

  const std::string pontoonPath = dir + "/pontoon.bin";
  if (FILE* f = std::fopen(pontoonPath.c_str(), "rb")) {
    std::fclose(f);
    const Played pontoon = play(pontoonPath.c_str(), 40);
    CHECK(pontoon.loaded, "pontoon.bin did not load: %s", pontoon.error.c_str());
    CHECK(pontoon.error.empty(), "%s", pontoon.error.c_str());
    CHECK(pontoon.title == "Pontoon game", "header title was '%s'", pontoon.title.c_str());
    CHECK(pontoon.lines > 10, "only %d lines played", pontoon.lines);
    CHECK(pontoon.choicesSeen > 0, "no choices offered");
    std::printf("pontoon: %d turns, %d lines, %d choices seen, ended=%d\n", pontoon.turns, pontoon.lines,
                pontoon.choicesSeen, pontoon.ended ? 1 : 0);
  } else {
    std::printf("pontoon.bin not present, skipped (local-only fixture)\n");
  }

  if (failures) {
    std::printf("%d check(s) failed\n", failures);
    return 1;
  }
  std::printf("eenk ink smoke: all checks passed\n");
  return 0;
}
