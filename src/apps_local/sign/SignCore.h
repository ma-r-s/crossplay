#pragma once

// Sign logic with no Arduino, renderer or SD card, so host-tests/sign compiles it directly.
//
// A sign is one short text shown full-screen. The e-ink panel holds it with the device asleep, which
// is the point of the app: nothing here ticks, redraws or wakes anything.

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace sign {

// What fits on a sign. Jersey is ASCII only, so a sign is printable ASCII, upper-cased.
constexpr size_t MAX_TEXT = 32;
constexpr int RECENTS = 3;

struct Preset {
  const char* text;
  bool dark;  // white on black: the "do not disturb" signs
};

// The tiles on the menu, in order. BACK AT and CUSTOM are tiles of their own (they build their text).
constexpr Preset PRESETS[] = {
    {"BUSY", true}, {"MEETING", true}, {"ON CALL", true}, {"OPEN TO TALK", false}, {"AWAY", false},
};
constexpr int PRESET_COUNT = static_cast<int>(sizeof(PRESETS) / sizeof(PRESETS[0]));

// ---- Text -------------------------------------------------------------------------

constexpr bool allowedChar(const char c) { return c >= 0x20 && c <= 0x7E; }

// What a typed character becomes on the sign: upper case. Anything outside printable ASCII is refused
// by the caller (allowedChar), not changed into something else.
constexpr char signChar(const char c) { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c; }

// `in` as a sign's text: printable ASCII only, upper-cased, runs of spaces collapsed, trimmed, and cut
// to MAX_TEXT. `out` holds MAX_TEXT + 1. Returns the length.
inline size_t normalise(const char* in, char* out) {
  size_t n = 0;
  bool pendingSpace = false;
  for (const char* p = in; p != nullptr && *p != '\0' && n < MAX_TEXT; ++p) {
    if (!allowedChar(*p)) continue;
    if (*p == ' ') {
      pendingSpace = n > 0;  // never a leading space
      continue;
    }
    if (pendingSpace) {
      if (n + 1 >= MAX_TEXT) break;  // no room for the space and a letter after it
      out[n++] = ' ';
      pendingSpace = false;
    }
    out[n++] = signChar(*p);
  }
  out[n] = '\0';
  return n;
}

// The preset whose text is `text`, or -1.
inline int presetIndex(const char* text) {
  for (int i = 0; i < PRESET_COUNT; ++i) {
    if (strcmp(PRESETS[i].text, text) == 0) return i;
  }
  return -1;
}

// ---- Clock text -------------------------------------------------------------------

// "15:30", or "3:30 PM" in 12-hour form. Hour 0..23, minute 0..59.
inline void formatTime(const int hour, const int minute, const bool twelveHour, char* out, const size_t size) {
  if (!twelveHour) {
    snprintf(out, size, "%02d:%02d", hour, minute);
    return;
  }
  const int h12 = hour % 12 == 0 ? 12 : hour % 12;
  snprintf(out, size, "%d:%02d %s", h12, minute, hour < 12 ? "AM" : "PM");
}

// The stamp in the sign's corner: when it was put up.
inline void formatStamp(const int hour, const int minute, const bool twelveHour, char* out, const size_t size) {
  char t[16];
  formatTime(hour, minute, twelveHour, t, sizeof(t));
  snprintf(out, size, "SET %s", t);
}

// ---- Turning the sign ---------------------------------------------------------------

// How the sign page is turned. The menu always stays upright; only the sign follows this.
constexpr int TURN_COUNT = 4;
constexpr int TURN_PORTRAIT = 0;
constexpr int TURN_LANDSCAPE = 1;  // the panel's native way up
constexpr int TURN_PORTRAIT_FLIPPED = 2;
constexpr int TURN_LANDSCAPE_FLIPPED = 3;

constexpr int nextTurn(const int turn) { return (turn + 1) % TURN_COUNT; }

constexpr const char* turnLabel(const int turn) {
  return turn == TURN_LANDSCAPE           ? "LANDSCAPE"
         : turn == TURN_PORTRAIT_FLIPPED  ? "UPSIDE DOWN"
         : turn == TURN_LANDSCAPE_FLIPPED ? "LANDSCAPE 180"
                                          : "PORTRAIT";
}

constexpr bool isLandscape(const int turn) { return turn == TURN_LANDSCAPE || turn == TURN_LANDSCAPE_FLIPPED; }

// The device's Quick Resume sleep screen draws a small moon at the device's own bottom-left corner as held
// in portrait, whatever way the sign is turned (seen on a Sticky). In native landscape that corner is the
// bottom-right of the sign, so the stamp moves to the bottom-left there; in the other three turns it is
// somewhere the stamp is not.
constexpr bool stampOnLeft(const int turn) { return turn == TURN_LANDSCAPE; }

// ---- BACK AT ----------------------------------------------------------------------

constexpr int MINUTES_PER_DAY = 24 * 60;
constexpr int BACK_AT_STEP_SMALL = 15;
constexpr int BACK_AT_STEP_LARGE = 60;

// Minutes since midnight, wrapped into one day (negative steps wrap too).
constexpr int wrapMinutes(const int minutes) {
  return ((minutes % MINUTES_PER_DAY) + MINUTES_PER_DAY) % MINUTES_PER_DAY;
}

// Where the stepper starts: the next quarter hour at least a quarter hour away, so it is never in the
// past or "now". With no trusted clock it starts at noon.
constexpr int defaultBackAt(const bool clockKnown, const int hour, const int minute) {
  if (!clockKnown) return 12 * 60;
  const int ahead = hour * 60 + minute + BACK_AT_STEP_SMALL;
  return wrapMinutes((ahead + BACK_AT_STEP_SMALL - 1) / BACK_AT_STEP_SMALL * BACK_AT_STEP_SMALL);
}

// "BACK AT 15:30". May run to 16 characters, well inside MAX_TEXT.
inline void backAtText(const int minutes, const bool twelveHour, char* out, const size_t size) {
  const int m = wrapMinutes(minutes);
  char t[16];
  formatTime(m / 60, m % 60, twelveHour, t, sizeof(t));
  snprintf(out, size, "BACK AT %s", t);
}

// ---- What is saved ----------------------------------------------------------------

struct Sign {
  char text[MAX_TEXT + 1] = {0};
  bool dark = false;
  int64_t setAt = 0;  // epoch seconds, 0 when the clock was not trusted
};

struct State {
  int turn = TURN_PORTRAIT;  // how the sign page is turned: TURN_*
  Sign current;
  char recent[RECENTS][MAX_TEXT + 1] = {{0}};  // newest first; custom texts only
};

// Puts `text` first in the recents: a custom text only (a preset has its own tile), no duplicates,
// the oldest drops off. Empty text is ignored.
inline void rememberCustom(State& state, const char* text) {
  if (text == nullptr || text[0] == '\0' || presetIndex(text) >= 0) return;
  int at = RECENTS - 1;  // where it is now, or the slot to drop
  for (int i = 0; i < RECENTS; ++i) {
    if (strcmp(state.recent[i], text) == 0) {
      at = i;
      break;
    }
  }
  for (int i = at; i > 0; --i) memcpy(state.recent[i], state.recent[i - 1], sizeof(state.recent[i]));
  strncpy(state.recent[0], text, MAX_TEXT);
  state.recent[0][MAX_TEXT] = '\0';
}

// A small text file, one value per line, so a person can read it from the card:
//   SIGN2 / turn / dark (0 or 1) / setAt / current text / recent 1 / recent 2 / recent 3
// A SIGN1 file (no turn line) is still read, as portrait.
constexpr char FILE_MAGIC[] = "SIGN2";
constexpr char FILE_MAGIC_V1[] = "SIGN1";

inline size_t encode(const State& s, char* out, const size_t cap) {
  const int n =
      snprintf(out, cap, "%s\n%d\n%d\n%lld\n%s\n%s\n%s\n%s\n", FILE_MAGIC, s.turn, s.current.dark ? 1 : 0,
               static_cast<long long>(s.current.setAt), s.current.text, s.recent[0], s.recent[1], s.recent[2]);
  return n < 0 || static_cast<size_t>(n) >= cap ? 0 : static_cast<size_t>(n);
}

// False for anything that is not a sign file, leaving `s` untouched. Texts go back through normalise(),
// so a hand-edited or damaged file cannot put anything on the sign that the keyboard could not type.
inline bool decode(const char* data, const size_t len, State& s) {
  char buf[512];
  if (len == 0 || len >= sizeof(buf)) return false;
  memcpy(buf, data, len);
  buf[len] = '\0';

  const char* lines[8] = {};
  size_t count = 0;
  char* p = buf;
  while (count < 8 && *p != '\0') {
    lines[count++] = p;
    char* nl = strchr(p, '\n');
    if (nl == nullptr) break;
    *nl = '\0';
    p = nl + 1;
  }
  // SIGN2 carries a turn line first; SIGN1 does not, so its fields start one line earlier.
  const bool v2 = count >= 1 && strcmp(lines[0], FILE_MAGIC) == 0;
  const bool v1 = count >= 1 && strcmp(lines[0], FILE_MAGIC_V1) == 0;
  if (!v1 && !v2) return false;
  const size_t need = v2 ? 8 : 7;
  if (count < need) return false;
  const char* const* f = lines + (v2 ? 2 : 1);  // dark, setAt, current, recents
  int turn = TURN_PORTRAIT;
  if (v2) {
    if (lines[1][0] < '0' || lines[1][0] > '0' + (TURN_COUNT - 1) || lines[1][1] != '\0') return false;
    turn = lines[1][0] - '0';
  }
  if (strcmp(f[0], "0") != 0 && strcmp(f[0], "1") != 0) return false;
  char* end = nullptr;
  const long long setAt = strtoll(f[1], &end, 10);
  if (end == f[1] || *end != '\0' || setAt < 0) return false;

  State next;
  next.turn = turn;
  next.current.dark = f[0][0] == '1';
  next.current.setAt = setAt;
  normalise(f[2], next.current.text);
  for (int i = 0; i < RECENTS; ++i) normalise(f[3 + i], next.recent[i]);
  s = next;
  return true;
}

// ---- Fitting text to the sign -----------------------------------------------------

struct Line {
  uint8_t start;
  uint8_t length;
};

// Greedy word wrap of `text` (single-spaced, as normalise() leaves it) into lines no wider than
// `maxWidth` as `width(ptr, length)` measures them. Returns the number of lines written to `out`, or 0
// when a single word is wider than a line or more than `maxLines` would be needed. Never breaks a word.
template <class WidthFn>
int wrapWords(const char* text, const int maxWidth, const int maxLines, WidthFn width, Line* out) {
  const size_t total = strlen(text);
  if (total == 0 || maxLines <= 0) return 0;
  int lines = 0;
  size_t lineStart = 0;
  size_t lineEnd = 0;  // end of the last word on the current line, 0 while it is empty
  size_t i = 0;
  while (i <= total) {
    const char* space = strchr(text + i, ' ');
    const size_t wordEnd = space != nullptr ? static_cast<size_t>(space - text) : total;
    if (wordEnd > i) {
      if (lineEnd == 0) {
        if (width(text + i, static_cast<int>(wordEnd - i)) > maxWidth) return 0;  // the word alone is too wide
        lineStart = i;
        lineEnd = wordEnd;
      } else if (width(text + lineStart, static_cast<int>(wordEnd - lineStart)) <= maxWidth) {
        lineEnd = wordEnd;
      } else {
        if (lines >= maxLines) return 0;
        out[lines++] = Line{static_cast<uint8_t>(lineStart), static_cast<uint8_t>(lineEnd - lineStart)};
        if (width(text + i, static_cast<int>(wordEnd - i)) > maxWidth) return 0;
        lineStart = i;
        lineEnd = wordEnd;
      }
    }
    i = wordEnd + 1;
  }
  if (lineEnd != 0) {
    if (lines >= maxLines) return 0;
    out[lines++] = Line{static_cast<uint8_t>(lineStart), static_cast<uint8_t>(lineEnd - lineStart)};
  }
  return lines;
}

// wrapWords() at the narrowest width that still gives the same number of lines, so the lines come out
// balanced ("OPEN / TO TALK" rather than "OPEN TO / TALK") instead of one long and one short.
template <class WidthFn>
int wrapBalanced(const char* text, const int maxWidth, const int maxLines, WidthFn width, Line* out) {
  const int lines = wrapWords(text, maxWidth, maxLines, width, out);
  if (lines <= 1) return lines;
  int lo = 1;
  int hi = maxWidth;  // hi always wraps to `lines` or fewer; lo may not
  Line probe[16];
  while (lo < hi) {
    const int mid = lo + (hi - lo) / 2;
    const int n = wrapWords(text, mid, lines, width, probe);
    if (n != 0 && n <= lines) {
      hi = mid;
    } else {
      lo = mid + 1;
    }
  }
  return wrapWords(text, hi, lines, width, out);
}

}  // namespace sign
