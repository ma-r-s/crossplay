#include <cstdio>
#include <cstring>
#include <string>

#include "../../src/apps_local/sign/SignCore.h"

using namespace sign;

static int checks = 0, failures = 0;
#define CHECK(c)                                  \
  do {                                            \
    ++checks;                                     \
    if (!(c)) {                                   \
      ++failures;                                 \
      printf("FAIL line %d: %s\n", __LINE__, #c); \
    }                                             \
  } while (0)

static std::string norm(const char* in) {
  char out[MAX_TEXT + 1];
  normalise(in, out);
  return out;
}

static void text() {
  CHECK(norm("busy") == "BUSY");
  CHECK(norm("  in   a meeting  ") == "IN A MEETING");  // trimmed, runs collapsed
  CHECK(norm("caf\xC3\xA9 break") == "CAF BREAK");      // non-ASCII bytes dropped, not mangled
  CHECK(norm("tab\there") == "TABHERE");                // control characters dropped
  CHECK(norm("") == "" && norm("   ") == "");
  CHECK(norm("back at 3:30 pm!") == "BACK AT 3:30 PM!");
  // The cut never leaves a trailing space or exceeds the limit.
  const std::string cut = norm("aaaaaaaaaaaaaaaa bbbbbbbbbbbbbbbb cccc");
  CHECK(cut.size() <= MAX_TEXT && cut.back() != ' ');
  CHECK(norm("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa b") == "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA");  // 31 + space + b would be 33
  CHECK(norm("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa").size() == MAX_TEXT);
  CHECK(norm("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa").size() == MAX_TEXT);
  CHECK(presetIndex("BUSY") == 0 && presetIndex("OPEN TO TALK") == 3 && presetIndex("busy") == -1);
  CHECK(presetIndex("NOT A PRESET") == -1);
  CHECK(PRESETS[0].dark && PRESETS[1].dark && PRESETS[2].dark && !PRESETS[3].dark && !PRESETS[4].dark);
}

static void clocks() {
  char b[24];
  formatTime(9, 5, false, b, sizeof b);
  CHECK(!strcmp(b, "09:05"));
  formatTime(0, 0, true, b, sizeof b);
  CHECK(!strcmp(b, "12:00 AM"));
  formatTime(12, 30, true, b, sizeof b);
  CHECK(!strcmp(b, "12:30 PM"));
  formatTime(15, 30, true, b, sizeof b);
  CHECK(!strcmp(b, "3:30 PM"));
  formatStamp(9, 42, false, b, sizeof b);
  CHECK(!strcmp(b, "SET 09:42"));
  formatStamp(21, 7, true, b, sizeof b);
  CHECK(!strcmp(b, "SET 9:07 PM"));
}

static void backAt() {
  CHECK(wrapMinutes(1500) == 60 && wrapMinutes(-15) == 1425 && wrapMinutes(0) == 0 && wrapMinutes(1440) == 0);
  // Next quarter hour, at least a quarter hour away.
  CHECK(defaultBackAt(true, 14, 0) == 14 * 60 + 15);
  CHECK(defaultBackAt(true, 14, 1) == 14 * 60 + 30);
  CHECK(defaultBackAt(true, 14, 15) == 14 * 60 + 30);
  CHECK(defaultBackAt(true, 23, 50) == 15);  // rolls over midnight
  CHECK(defaultBackAt(false, 14, 1) == 12 * 60);
  char b[32];
  backAtText(15 * 60 + 30, false, b, sizeof b);
  CHECK(!strcmp(b, "BACK AT 15:30"));
  backAtText(15 * 60 + 30, true, b, sizeof b);
  CHECK(!strcmp(b, "BACK AT 3:30 PM"));
  backAtText(-30, false, b, sizeof b);  // steps below midnight wrap
  CHECK(!strcmp(b, "BACK AT 23:30"));
  char longest[MAX_TEXT + 1];
  backAtText(12 * 60 + 59, true, longest, sizeof longest);
  CHECK(strlen(longest) <= MAX_TEXT);
}

static void recents() {
  State s;
  rememberCustom(s, "LUNCH");
  rememberCustom(s, "FOCUS TIME");
  rememberCustom(s, "ON HOLIDAY");
  CHECK(!strcmp(s.recent[0], "ON HOLIDAY") && !strcmp(s.recent[1], "FOCUS TIME") && !strcmp(s.recent[2], "LUNCH"));
  rememberCustom(s, "LUNCH");  // moves to the front, nothing duplicated
  CHECK(!strcmp(s.recent[0], "LUNCH") && !strcmp(s.recent[1], "ON HOLIDAY") && !strcmp(s.recent[2], "FOCUS TIME"));
  rememberCustom(s, "NEW ONE");  // the oldest drops off
  CHECK(!strcmp(s.recent[0], "NEW ONE") && !strcmp(s.recent[2], "ON HOLIDAY"));
  rememberCustom(s, "BUSY");  // a preset has its own tile
  rememberCustom(s, "");
  rememberCustom(s, nullptr);
  CHECK(!strcmp(s.recent[0], "NEW ONE"));
}

static void turns() {
  CHECK(nextTurn(TURN_PORTRAIT) == TURN_LANDSCAPE && nextTurn(TURN_LANDSCAPE) == TURN_PORTRAIT_FLIPPED);
  CHECK(nextTurn(TURN_PORTRAIT_FLIPPED) == TURN_LANDSCAPE_FLIPPED && nextTurn(TURN_LANDSCAPE_FLIPPED) == TURN_PORTRAIT);
  CHECK(!strcmp(turnLabel(TURN_PORTRAIT), "PORTRAIT") && !strcmp(turnLabel(TURN_LANDSCAPE), "LANDSCAPE"));
  CHECK(!strcmp(turnLabel(TURN_PORTRAIT_FLIPPED), "UPSIDE DOWN"));
  CHECK(!strcmp(turnLabel(TURN_LANDSCAPE_FLIPPED), "LANDSCAPE 180"));
  CHECK(!isLandscape(TURN_PORTRAIT) && isLandscape(TURN_LANDSCAPE) && !isLandscape(TURN_PORTRAIT_FLIPPED) &&
        isLandscape(TURN_LANDSCAPE_FLIPPED));
  // Only native landscape has the sleep screen's moon at the stamp's usual corner.
  CHECK(stampOnLeft(TURN_LANDSCAPE) && !stampOnLeft(TURN_PORTRAIT) && !stampOnLeft(TURN_PORTRAIT_FLIPPED) &&
        !stampOnLeft(TURN_LANDSCAPE_FLIPPED));
  // Every label fits the header chip's allowance.
  for (int t = 0; t < TURN_COUNT; ++t) CHECK(strlen(turnLabel(t)) <= 13);
}

static void file() {
  State s;
  s.turn = TURN_LANDSCAPE;
  s.current.dark = true;
  s.current.setAt = 1796205433;
  strcpy(s.current.text, "ON CALL");
  rememberCustom(s, "LUNCH");
  rememberCustom(s, "BACK AT 3:30 PM");
  char buf[512];
  const size_t n = encode(s, buf, sizeof buf);
  CHECK(n > 0);
  State back;
  CHECK(decode(buf, n, back));
  CHECK(back.turn == TURN_LANDSCAPE);
  CHECK(back.current.dark && back.current.setAt == 1796205433 && !strcmp(back.current.text, "ON CALL"));
  CHECK(!strcmp(back.recent[0], "BACK AT 3:30 PM") && !strcmp(back.recent[1], "LUNCH") && back.recent[2][0] == '\0');

  // A SIGN1 file (written before the turn existed) still loads, upright.
  const char* v1 = "SIGN1\n1\n77\nBUSY\nLUNCH\n\n\n";
  State old;
  old.turn = TURN_LANDSCAPE;
  CHECK(decode(v1, strlen(v1), old));
  CHECK(old.turn == TURN_PORTRAIT && old.current.dark && old.current.setAt == 77 && !strcmp(old.current.text, "BUSY"));
  CHECK(!strcmp(old.recent[0], "LUNCH"));

  // Anything that is not a sign file is refused and leaves the state alone.
  State keep;
  strcpy(keep.current.text, "KEEP");
  CHECK(!decode("", 0, keep) && !decode("hello\n", 6, keep));
  const char* badMagic = "SIGN9\n0\n0\n0\nX\n\n\n\n";
  CHECK(!decode(badMagic, strlen(badMagic), keep));
  const char* badTurn = "SIGN2\n4\n0\n0\nX\n\n\n\n";
  CHECK(!decode(badTurn, strlen(badTurn), keep));
  const char* badTurn2 = "SIGN2\n12\n0\n0\nX\n\n\n\n";
  CHECK(!decode(badTurn2, strlen(badTurn2), keep));
  const char* badDark = "SIGN2\n0\n2\n0\nX\n\n\n\n";
  CHECK(!decode(badDark, strlen(badDark), keep));
  const char* badTime = "SIGN2\n0\n0\nabc\nX\n\n\n\n";
  CHECK(!decode(badTime, strlen(badTime), keep));
  const char* negTime = "SIGN2\n0\n0\n-5\nX\n\n\n\n";
  CHECK(!decode(negTime, strlen(negTime), keep));
  const char* shortFile = "SIGN2\n0\n0\n0\nX\n";
  CHECK(!decode(shortFile, strlen(shortFile), keep));
  const char* shortV1 = "SIGN1\n0\n0\nX\n";
  CHECK(!decode(shortV1, strlen(shortV1), keep));
  CHECK(!strcmp(keep.current.text, "KEEP"));

  // A hand-edited file cannot put anything on the sign the keyboard could not type.
  const char* edited = "SIGN2\n2\n1\n5\nbusy  now \xC3\xA9\n\n\n\n";
  State e;
  CHECK(decode(edited, strlen(edited), e));
  CHECK(!strcmp(e.current.text, "BUSY NOW") && e.turn == TURN_PORTRAIT_FLIPPED);
  // Too small a buffer is reported, not truncated into a half file.
  char tiny[8];
  CHECK(encode(s, tiny, sizeof tiny) == 0);
}

// Ten pixels a character, so a width is a character count and the wrap can be checked by eye.
static const auto TEN = [](const char*, int len) { return len * 10; };

static std::string lineOf(const char* text, const Line& l) { return std::string(text + l.start, l.length); }

static void wrap() {
  Line out[16];
  const char* t = "OPEN TO TALK";
  int n = wrapWords(t, 200, 4, TEN, out);
  CHECK(n == 1 && lineOf(t, out[0]) == "OPEN TO TALK");
  n = wrapWords(t, 100, 4, TEN, out);  // greedy: "OPEN TO" then "TALK"
  CHECK(n == 2 && lineOf(t, out[0]) == "OPEN TO" && lineOf(t, out[1]) == "TALK");
  n = wrapBalanced(t, 100, 4, TEN, out);  // a tie (both splits are 7 wide): still two lines
  CHECK(n == 2);
  const char* u = "A BBBB CC DDDD";
  n = wrapWords(u, 100, 4, TEN, out);  // greedy: 9 wide, then 4
  CHECK(n == 2 && lineOf(u, out[0]) == "A BBBB CC" && lineOf(u, out[1]) == "DDDD");
  n = wrapBalanced(u, 100, 4, TEN, out);  // balanced: 6 and 7
  CHECK(n == 2 && lineOf(u, out[0]) == "A BBBB" && lineOf(u, out[1]) == "CC DDDD");
  // A word wider than a line cannot be placed, and is never broken.
  CHECK(wrapWords("SUPERCALIFRAGILISTIC", 100, 4, TEN, out) == 0);
  CHECK(wrapWords("A SUPERCALIFRAGILISTIC", 100, 4, TEN, out) == 0);
  // Too many lines for the room.
  CHECK(wrapWords("ONE TWO THREE FOUR", 40, 2, TEN, out) == 0);
  CHECK(wrapWords("ONE TWO THREE FOUR", 50, 4, TEN, out) == 4);
  CHECK(wrapWords("", 100, 4, TEN, out) == 0);
  CHECK(wrapWords("X", 100, 0, TEN, out) == 0);
  // One word is one line, however it is balanced.
  CHECK(wrapBalanced("BUSY", 300, 4, TEN, out) == 1);
  // Every line of every wrap fits, and the lines rebuild the text.
  const char* long32 = "ON HOLIDAY UNTIL THE FIRST OF JU";
  for (int w = 70; w <= 330; w += 10) {
    const int k = wrapBalanced(long32, w, 8, TEN, out);
    if (k == 0) continue;
    std::string joined;
    bool fit = true;
    for (int i = 0; i < k; ++i) {
      fit = fit && out[i].length * 10 <= w;
      joined += (i ? " " : "") + lineOf(long32, out[i]);
    }
    CHECK(fit && joined == long32);
  }
  // Balancing never uses more lines than the greedy wrap.
  for (int w = 70; w <= 330; w += 10) {
    const int g = wrapWords(long32, w, 8, TEN, out);
    const int b = wrapBalanced(long32, w, 8, TEN, out);
    CHECK(g == b);
  }
}

int main() {
  text();
  clocks();
  backAt();
  recents();
  turns();
  file();
  wrap();
  printf("%d checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
