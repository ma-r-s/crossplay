// Host tests for this fork's screens. No device, no PlatformIO, no renderer:
// FreeInkUI is freestanding C++17 and the screen builders were written to stay
// that way, so a laptop can build a screen against a fake draw target and ask
// what it drew and what it made tappable.
//
// This is the half of the app that used to be untestable. The chess *rules* had
// 2940 assertions and the screens had none, which was backwards: the rules are
// stable and the screens change every time Mario asks for something. Two real
// bugs this file would have caught the day they were written are pinned below.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "../../src/apps_local/ShelfScreen.h"
#include "../../src/apps_local/backgammon/BackgammonScreens.h"
#include "../../src/apps_local/battleship/BattleshipScreens.h"
#include "../../src/apps_local/checkers/CheckersScreens.h"
#include "../../src/apps_local/chess/ChessScreens.h"
#include "../../src/apps_local/connectfour/ConnectFourScreens.h"
#include "../../src/apps_local/connections/ConnectionsScreens.h"
#include "../../src/apps_local/dungeon/DungeonScreens.h"
#include "../../src/apps_local/forehead/ForeheadScreens.h"
#include "../../src/apps_local/go/GoScreens.h"
#include "../../src/apps_local/hackernews/HackerNewsScreens.h"
#include "../../src/apps_local/hearts/HeartsBrain.h"
#include "../../src/apps_local/hearts/HeartsScreens.h"
#include "../../src/apps_local/hex/HexScreens.h"
#include "../../src/apps_local/insider/InsiderScreens.h"
#include "../../src/apps_local/instapaper/InstapaperScreens.h"
#include "../../src/apps_local/jaipur/JaipurScreens.h"
#include "../../src/apps_local/knucklebones/KnucklebonesScreens.h"
#include "../../src/apps_local/link/LinkScreens.h"
#include "../../src/apps_local/minesweeper/MinesweeperScreens.h"
#include "../../src/apps_local/murdle/MurdleScreens.h"
#include "../../src/apps_local/murdle/MurdleText.h"
#include "../../src/apps_local/notes/NotesScreens.h"
#include "../../src/apps_local/picross/PicrossScreens.h"
#include "../../src/apps_local/player/PlayerAvatar.h"
#include "../../src/apps_local/player/PlayerScreen.h"
#include "../../src/apps_local/readingstats/ReadingStatsScreens.h"
#include "../../src/apps_local/readingstats/ReadingStatsTitles.h"
#include "../../src/apps_local/rss/RssScreens.h"
#include "../../src/apps_local/seasalt/SeaSaltScreens.h"
#include "../../src/apps_local/solitaire/SolitaireScreens.h"
#include "../../src/apps_local/study/StudyScreens.h"
#include "../../src/apps_local/sudoku/SudokuScreens.h"
#include "../../src/apps_local/toybattle/ToyBattleMenus.h"
#include "../../src/apps_local/toybattle/ToyBattleScreens.h"
#include "../../src/apps_local/traintracks/TrainTracksScreens.h"
#include "../../src/apps_local/trivia/TriviaScreens.h"
#include "../../src/apps_local/ui/ToyboxFormat.h"
#include "../../src/apps_local/ui/ToyboxIcons.h"
#include "../../src/apps_local/ui/ToyboxInk.h"
#include "../../src/apps_local/ui/ToyboxText.h"
#include "../../src/apps_local/ui/ToyboxWrappedText.h"
#include "../../src/apps_local/wallpapers/WallpapersCore.h"
#include "../../src/apps_local/wallpapers/WallpapersScreens.h"
#include "../../src/apps_local/wavelength/WavelengthScreens.h"
#include "../../src/apps_local/weather/WeatherScreens.h"
#include "../../src/apps_local/wikipedia/WikipediaScreens.h"
#include "../../src/apps_local/wordle/WordleScreens.h"
#include "../../src/apps_local/xkcd/XkcdScreens.h"
#include "../../src/apps_local/yahtzee/YahtzeeScreens.h"

namespace fui = freeink::ui;

namespace {

int checksRun = 0;
int checksFailed = 0;

void check(const bool condition, const char* what, const int line) {
  ++checksRun;
  if (!condition) {
    ++checksFailed;
    std::printf("FAIL %s:%d  %s\n", "test_ui.cpp", line, what);
  }
}

#define CHECK(cond) check((cond), #cond, __LINE__)

// Records what was drawn instead of drawing it. Text is what the assertions
// mostly care about; the rects matter for the hit-testing checks.
class FakeTarget final : public fui::DrawTarget {
 public:
  struct TextRun {
    fui::Rect rect;
    std::string text;
    fui::Color color;
    // The whole style, not just the ink. A single-line run wider than its rect
    // is a silent truncation -- the SDK ellipsizes and logs nothing -- and that
    // is what put "IN THE BAR: TILE = TROOPS IN HAND, TRIANGLE = LEFT ..." on
    // the terrain card for as long as the card existed. It is only assertable
    // if the assertion can see maxLines.
    fui::TextStyle style;
    // The line height the run's font had WHEN it was drawn. A screen that
    // rebinds its slots between passes draws two runs in one slot at two
    // sizes, and only this says which size a run was.
    int16_t line = 0;
    // And its measured width at that moment, for the same reason.
    int16_t width = 0;
  };

  // An avatar is four stacked 1-bpp masks and no text at all, so without
  // recording these there is nothing to assert about a face: it would draw, or
  // not draw, or draw in the same colour as the bar behind it, and every one of
  // those would look identical from here.
  struct Blit {
    fui::Rect rect;
    const uint8_t* data;
    fui::Color color;
  };

  std::vector<TextRun> texts;
  std::vector<fui::Rect> fills;
  // The paint too, not just the rect. A state expressed only as a different
  // ground -- Battlefield freezing a card -- is otherwise untestable, and it is
  // exactly the kind of state a screenshot will not happen to contain.
  std::vector<fui::Paint> fillPaints;
  std::vector<Blit> blits;
  // Outlines and marks, which used to be dropped on the floor. "Does this look
  // like a button" is a question about a BORDER, so a target that records only
  // text and fills cannot be asked it -- and that is why the forehead start
  // control shipped as a bare headline that three rounds of tests called fine.
  struct Stroke {
    fui::Rect rect;
    uint8_t width;
  };
  std::vector<Stroke> strokes;
  struct Triangle {
    fui::Point a, b, c;
    fui::Color color;
  };
  std::vector<Triangle> triangles;

  // Strokes drawn as LINES, which this target used to throw away. A mark made
  // of lines was therefore invisible to every test: picross draws the player's
  // X and the game's mistake asterisk this way, so "is a mistake still a solid
  // black cell?" and "do the two marks differ?" were questions no assertion
  // could reach, only a screenshot. Recording them costs a vector and turns
  // both into checks.
  struct Segment {
    fui::Point a, b;
    uint8_t width;
    fui::Color color;
  };
  std::vector<Segment> lines;

  // A fixed cell, but not a fixed LINE. A layout that reserves a constant
  // number of pixels for wrapped text is correct at one metric and wrong at
  // every other, and 20 happens to be small enough to hide it: the rules
  // caption was given a flat 132px, which fits four fake lines and not four
  // real ones (the display cut is 45). Tests that care re-run at a taller
  // line, where a hardcoded box overflows exactly as it does on the device.
  int16_t lineH = 20;

  // Every measureText this target is asked for, counted. This is the
  // instrument the reader's cost is stated in: textAreaWalk() asks for one
  // measurement per candidate character position, so the count is the work a
  // wrap does, and it is the same number before and after a change. A device
  // stopwatch is not available to a host suite; an operation count is.
  mutable long measureCalls = 0;

  // A character's width. Ten unless a test is asking what happens when the
  // reading size changes under a wrap that has already been taken.
  int16_t charW = 10;
  // Per-font and per-weight widths. BOTH DEFAULT TO OFF, so the eighty
  // thousand checks that assume a uniform ten-pixel cell are untouched.
  //
  // They exist because a staleness test that only moves `charW` cannot tell
  // whether the code under test passes `style` to measureText at all: every
  // font and every weight would answer the same, so a fingerprint that
  // ignored the style entirely would still change. These can tell.
  std::vector<std::pair<fui::FontId, int16_t>> fontWidths;
  int16_t boldBonus = 0;
  // Extra width whenever `kernSeq` appears in the run. A target whose answer
  // depends on which characters are ADJACENT, which is what kerning is: it
  // cannot be predicted from the width of each character on its own, and it is
  // therefore the one metrics change a per-character fingerprint can miss.
  std::string kernSeq;
  int16_t kernBonus = 0;
  // More than one pair, and a pair may get NARROWER. A real change of cut
  // moves pair widths in both directions, and it is the compensating case --
  // one paragraph gaining a line while another loses one -- that a check
  // counting lines cannot see at all.
  std::vector<std::pair<std::string, int16_t>> kerns;
  // One cell per CHARACTER rather than per byte. Off by default like the two
  // above. The keyboard test needs it: a key cap is one letter, and at a byte
  // a cell an "ü" or a "й" would read as two letters wide and fail a key it
  // fits on the panel.
  bool perCodePoint = false;

  fui::Size measureText(const fui::FontId font, const char* text, const fui::TextStyle style) const override {
    ++measureCalls;
    if (text == nullptr) return fui::Size{0, lineH};
    int16_t cell = charW;
    for (const auto& entry : fontWidths) {
      if (entry.first == font) {
        cell = entry.second;
        break;
      }
    }
    if (style.bold) cell = static_cast<int16_t>(cell + boldBonus);
    int32_t chars = static_cast<int32_t>(std::strlen(text));
    if (perCodePoint) {
      chars = 0;
      for (const char* c = text; *c != 0; ++c) {
        if ((static_cast<unsigned char>(*c) & 0xC0) != 0x80) ++chars;
      }
    }
    int32_t w = chars * cell;
    if ((kernBonus != 0 && !kernSeq.empty()) || !kerns.empty()) {
      const std::string run(text);
      if (kernBonus != 0 && !kernSeq.empty()) {
        for (size_t at = run.find(kernSeq); at != std::string::npos; at = run.find(kernSeq, at + 1)) w += kernBonus;
      }
      for (const auto& pair : kerns) {
        if (pair.first.empty()) continue;
        for (size_t at = run.find(pair.first); at != std::string::npos; at = run.find(pair.first, at + 1)) {
          w += pair.second;
        }
      }
    }
    if (w < 0) w = 0;
    return fui::Size{static_cast<int16_t>(w), lineH};
  }
  // Per-font line heights, OFF by default like fontWidths below. A screen that
  // places text by its ink needs a target whose slots answer the real cuts'
  // line heights, so ToyboxTokens' cut table finds their metrics.
  std::vector<std::pair<fui::FontId, int16_t>> fontLines;
  int16_t lineHeight(const fui::FontId font) const override {
    for (const auto& entry : fontLines) {
      if (entry.first == font) return entry.second;
    }
    return lineH;
  }

  void fill(const fui::Rect rect, const fui::Paint paint, const uint8_t = 0, const uint8_t = 0xFF) override {
    if (paint.kind != fui::PaintKind::None) {
      fills.push_back(rect);
      fillPaints.push_back(paint);
    }
  }
  void stroke(const fui::Rect rect, const fui::Paint paint, const uint8_t width, const uint8_t = 0,
              const uint8_t = 0xFF) override {
    if (paint.kind != fui::PaintKind::None) strokes.push_back(Stroke{rect, width});
  }
  void line(const fui::Point a, const fui::Point b, const uint8_t width, const fui::Paint paint) override {
    if (paint.kind != fui::PaintKind::None) lines.push_back(Segment{a, b, width, paint.color});
  }
  void triangle(const fui::Point a, const fui::Point b, const fui::Point c, const fui::Paint paint) override {
    triangles.push_back(Triangle{a, b, c, paint.color});
  }
  void text(const fui::Rect rect, const char* text, const fui::TextStyle style) override {
    if (text != nullptr) {
      texts.push_back(
          TextRun{rect, text, style.color, style, lineHeight(style.font), measureText(style.font, text, style).width});
    }
  }
  void bitmap(const fui::Rect rect, const fui::BitmapRef bitmap, const fui::BitmapMode, const fui::Paint paint = {},
              const fui::Rotation = fui::Rotation::None) override {
    blits.push_back(Blit{rect, bitmap.data, paint.color});
  }

  // Where this exact face was painted, and in what colour. Returns a zero rect
  // unless every one of its layers landed on the *same* rect in the *same*
  // colour, which is the property that matters: the layers are separate
  // bitmaps of one drawing, so a face out of register is a mouth on a forehead.
  //
  // Asked this way rather than "was something drawn near here" because the
  // pointers come from player::avatarFor, so a pass means this name's face and
  // no other.
  fui::Rect faceRect(const player::Avatar& avatar, const fui::Color color) const {
    fui::Rect agreed{};
    bool first = true;
    for (int i = 0; i < player::Avatar::kLayerCount; ++i) {
      if (avatar.layer[i] == nullptr) continue;
      bool found = false;
      for (const auto& blit : blits) {
        if (blit.data != avatar.layer[i]->bits || blit.color != color) continue;
        if (first) {
          agreed = blit.rect;
          first = false;
          found = true;
          break;
        }
        if (blit.rect.x == agreed.x && blit.rect.y == agreed.y && blit.rect.width == agreed.width &&
            blit.rect.height == agreed.height) {
          found = true;
          break;
        }
      }
      if (!found) return fui::Rect{};
    }
    return agreed;
  }

  int layersOf(const player::Avatar& avatar) const {
    int count = 0;
    for (int i = 0; i < player::Avatar::kLayerCount; ++i) {
      if (avatar.layer[i] != nullptr) count++;
    }
    return count;
  }

  bool drew(const char* needle) const {
    for (const auto& run : texts) {
      // cppcheck-suppress useStlAlgorithm
      if (run.text == needle) return true;
    }
    return false;
  }

  bool outlined(const fui::Rect rect) const {
    for (const auto& s : strokes) {
      if (s.width == 0) continue;  // a zero-width stroke draws nothing
      if (s.rect.x == rect.x && s.rect.y == rect.y && s.rect.width == rect.width && s.rect.height == rect.height) {
        return true;
      }
    }
    return false;
  }

  bool triangleInside(const fui::Rect rect, const fui::Color color = fui::Color::Black) const {
    for (const auto& tri : triangles) {
      if (tri.color != color) continue;
      const fui::Point pts[3] = {tri.a, tri.b, tri.c};
      bool all = true;
      for (const auto& p : pts) {
        if (p.x < rect.x || p.x > rect.x + rect.width || p.y < rect.y || p.y > rect.y + rect.height) all = false;
      }
      if (all) return true;
    }
    return false;
  }

  const TextRun* find(const char* needle) const {
    for (const auto& run : texts) {
      if (run.text == needle) return &run;
    }
    return nullptr;
  }
};

// Where the ink actually lands, which is not where the rect is.
//
// GfxRendererTarget places a single-line run at
// `rect.y + max(0, (rect.height - lineHeight) / 2)` and draws from there with
// the y as the top of the ascender box. That rule is restated here rather than
// assumed, so a change to the target's arithmetic fails these checks instead of
// being silently agreed with.
int inkTopIn(const fui::Rect& given, const toybox::CutMetrics& cut) {
  const int offset = given.height - cut.lineHeight > 0 ? (given.height - cut.lineHeight) / 2 : 0;
  return given.y + offset + cut.ascender - cut.inkHeight;
}

// Sea Salt, and every other game on the default faces, binds the three slots to
// the Jersey cuts. Which cut a recorded run was set in is therefore knowable
// from its slot, and that is what turns a rect back into the ink inside it.
const toybox::CutMetrics& cutForSlot(const fui::FontId slot) {
  if (slot == toybox::kDisplayFont) return toybox::kDisplayCut;
  if (slot == toybox::kUiFont) return toybox::kUiCut;
  return toybox::kTileCut;
}

// The band a recorded run puts ink in. Wrapped runs keep their rect: the target
// lays those out by the block, and this rule is the single-line one.
fui::Rect inkBandOf(const FakeTarget::TextRun& run) {
  if (run.style.maxLines > 1) return run.rect;
  const toybox::CutMetrics& cut = cutForSlot(run.style.font);
  return fui::makeRect(run.rect.x, static_cast<int16_t>(inkTopIn(run.rect, cut)), run.rect.width, cut.inkHeight);
}

// The X4 Pro's logical frame.
fui::DeviceContext device() {
  fui::DeviceContext ctx;
  ctx.width = 480;
  ctx.height = 800;
  ctx.hasTouch = true;
  ctx.hasButtons = true;
  return ctx;
}

// A default Draft as an lvalue. GCC 14 ICEs gimplifying `d = toybattle::Draft{}`
// inside the answerability walk (gimple_add_tmp_var, gimplify.cc:774) while
// Apple clang compiles it happily -- so the ui suite was green here and red on
// CI for two pushes. There is no temporary to gimplify when the right-hand side
// has a name. See the ci-gcc-clang-gap note: a green local suite is not a green
// CI, and this is the second time that gap has been a compiler and not a test.
const toybattle::Draft kFreshDraft{};

// --- the chrome probe ------------------------------------------------------
//
// What Mario reported twice: content sitting on the header. The header work
// that answered it both times fixed the HEADER, and the header was never the
// half that was wrong -- every screen decides for itself where its content
// starts, and a dozen of them decided it from toybox::kHeaderHeight, a constant
// that names the black band and knows nothing about the rule drawn under it.
//
// So this is not a per-screen test. A per-screen test is the thing that failed:
// it covers the screen you thought of, and Mario opens the other one. It lives
// in ~Rendered, so EVERY screen this suite renders is measured -- including the
// ones written after this comment by someone who never read it.
//
// The rule: the chrome owns rows 0..kChromeHeight (the band, the gap, the
// rule), and the first content pixel below it clears kGutter. That is the same
// number card #295 gave the Yahtzee dice, so this is the fork's own answer to
// "how far must content clear the header" applied everywhere rather than once.
// A screen may still draw INSIDE the band -- folder marks, medal tallies, face
// doors -- and those are placed by bandCenterY()/headerInkRect() on purpose.
//
// Text is measured as INK, not as its line box. A run's rect is the box the
// text was given and the glyphs sit inset within it (see inkTopIn), so
// measuring the rect would report collisions the eye cannot see and move type
// that already clears.
//
// KNOWN UNDERSTATEMENT, and it points the wrong way: inkBandOf resolves a cut
// through cutForSlot, which knows the three Jersey cuts and nothing else. The
// readers rebind their slots -- readingChromeFaces() puts the UI cut in the
// SMALL slot -- so a SMALL-slot run in reader chrome is measured against
// kTileCut when kUiCut drew it, and the probe puts its ink about five pixels
// LOWER than the truth. Nothing is close enough for that to matter today
// (Hacker News and Instapaper start 24px clear of the floor), but the margin is
// what protects them, not this check. A probe that resolved the cut from the
// theme actually in force would close it.

// The band a render actually painted, or 0. Taken from the paint rather than
// from kHeaderHeight, because the band is a THEME token and Solitaire raises
// it: a probe keyed to the constant would measure that screen against a line
// seven rows from where its rule is, and would have to be told to skip it --
// which is how a screen ends up outside the only check that would have caught
// it. headerBand() paints one full-width rect at row 0 and nothing else does.
fui::Rect bandRectOf(const FakeTarget& t) {
  fui::Rect band{};
  for (size_t i = 0; i < t.fills.size(); ++i) {
    const fui::Rect& r = t.fills[i];
    // Full-bleed from the panel's top-left corner. The width is not asserted
    // against 480: Solitaire is landscape, and a probe that assumed portrait
    // would silently stop looking at the one app whose band is not standard.
    if (r.x != 0 || r.y != 0 || r.width < 480 || r.height <= 0) continue;
    if (r.height > toybox::kHeaderHeight) continue;
    // And its RULE. A black strip at row 0 is not on its own a header: the
    // Forehead round screen paints one across each long edge to label the two
    // physical keys, and it has no header at all. headerBand() draws the band
    // and the rule together, so the pair is the signature and a lone strip is
    // not.
    bool ruled = false;
    for (size_t j = 0; j < t.fills.size(); ++j) {
      const fui::Rect& q = t.fills[j];
      if (q.x == 0 && q.width == r.width && q.height == toybox::kRule && q.y == r.height + toybox::kBandRuleGap) {
        ruled = true;
        break;
      }
    }
    if (!ruled) continue;
    if (r.height > band.height) band = r;
  }
  return band;
}

// The first row below the chrome that content may use.
int16_t chromeFloorFor(const fui::Rect& band) {
  return static_cast<int16_t>(band.height + toybox::kBandRuleGap + toybox::kRule + toybox::kGutter);
}

// True for the two rects headerBand() itself paints, which are allowed to be
// exactly where they are and nowhere else.
bool isChromePaint(const fui::Rect& r, const fui::Rect& band) {
  if (r.x != 0 || r.width != band.width) return false;
  if (r.y == 0 && r.height == band.height) return true;                                     // the band
  if (r.y == band.height + toybox::kBandRuleGap && r.height == toybox::kRule) return true;  // the rule
  return false;
}

// Anything wholly inside the band is band ink, and belongs there.
bool insideBand(const fui::Rect& r, const fui::Rect& band) { return r.bottom() <= band.height; }

struct ChromeHit {
  fui::Rect rect{};
  std::string what;
  bool found = false;
};

void noteHit(ChromeHit& hit, const fui::Rect& r, const std::string& what) {
  if (hit.found && hit.rect.y <= r.y) return;
  hit = ChromeHit{r, what, true};
}

// The topmost thing that fails to clear the chrome, or nothing.
ChromeHit chromeIntrusion(const FakeTarget& t, const fui::Rect& band) {
  ChromeHit hit;
  const int16_t floor = chromeFloorFor(band);
  for (size_t i = 0; i < t.fills.size(); ++i) {
    const fui::Rect& r = t.fills[i];
    if (isChromePaint(r, band) || insideBand(r, band) || r.height <= 0 || r.width <= 0) continue;
    if (r.y < floor) noteHit(hit, r, "fill");
  }
  for (const auto& run : t.texts) {
    const fui::Rect ink = inkBandOf(run);
    if (insideBand(ink, band)) continue;
    if (ink.y < floor) noteHit(hit, ink, "text \"" + run.text + "\"");
  }
  for (const auto& blit : t.blits) {
    if (insideBand(blit.rect, band)) continue;
    if (blit.rect.y < floor) noteHit(hit, blit.rect, "bitmap");
  }
  for (const auto& st : t.strokes) {
    if (insideBand(st.rect, band)) continue;
    if (st.rect.y < floor) noteHit(hit, st.rect, "stroke");
  }
  // Triangles too. FakeTarget records them and this walk used to skip them, so
  // a chevron or a pointer in the chrome's rows was invisible -- and five apps
  // draw with them (insider, connections, jaipur, forehead, toy battle). A
  // probe that reads four of the five op kinds reports clean on the fifth.
  for (const auto& tri : t.triangles) {
    const int16_t top =
        tri.a.y < tri.b.y ? (tri.a.y < tri.c.y ? tri.a.y : tri.c.y) : (tri.b.y < tri.c.y ? tri.b.y : tri.c.y);
    const int16_t bottom =
        tri.a.y > tri.b.y ? (tri.a.y > tri.c.y ? tri.a.y : tri.c.y) : (tri.b.y > tri.c.y ? tri.b.y : tri.c.y);
    if (bottom <= band.height) continue;
    if (top < floor) noteHit(hit, fui::makeRect(0, top, 1, static_cast<int16_t>(bottom - top)), "triangle");
  }
  return hit;
}

// The title, so a failure says which screen without anyone having to guess.
// How many renders the probe actually measured, and how many it passed over.
// Printed at the end of the run: a probe whose coverage silently drops to zero
// reports exactly what a clean tree reports.
int chromeScreensMeasured = 0;
int chromeScreensSkipped = 0;

std::string bandLabel(const FakeTarget& t, const fui::Rect& band) {
  for (const auto& run : t.texts) {
    if (insideBand(inkBandOf(run), band)) return run.text;
  }
  return "?";
}

// A text box that crosses a drawn outline without sitting inside it: a title
// running into a header chip, a label over a button's border. Card #759: the
// Wikipedia article's title ran into its back chip for weeks, because every
// probe here asked whether content cleared the CHROME and none asked whether
// two things inside it cleared each other. Measured on every render, like the
// chrome probe, so no screen has to remember to ask.
bool rectsCross(const fui::Rect& a, const fui::Rect& b) {
  return a.x < b.right() && b.x < a.right() && a.y < b.bottom() && b.y < a.bottom();
}
bool rectInside(const fui::Rect& inner, const fui::Rect& outer) {
  return inner.x >= outer.x && inner.y >= outer.y && inner.right() <= outer.right() && inner.bottom() <= outer.bottom();
}
// Inside the header band only. Everywhere else a text box (the line box, taller
// than its ink) legitimately crosses outlines: fanned cards, a digit seated on a
// tile's top edge. In the band every outline is a chip and every text run is a
// title, a label or a chip's own word, so a crossing is always a defect.
void checkBandTextClearsChips(const FakeTarget& target, const fui::Rect& band) {
  if (band.height == 0) return;
  for (const auto& run : target.texts) {
    if (run.text.empty() || run.rect.width <= 0 || run.rect.height <= 0 || run.rect.y >= band.bottom()) continue;
    for (const auto& stroke : target.strokes) {
      if (stroke.width == 0 || stroke.rect.y >= band.bottom()) continue;
      if (!rectsCross(run.rect, stroke.rect) || rectInside(run.rect, stroke.rect)) continue;
      ++checksFailed;
      std::printf("FAIL band text: \"%s\" [%d,%d %dx%d] runs into a chip [%d,%d %dx%d]\n",
                  run.text.substr(0, 40).c_str(), run.rect.x, run.rect.y, run.rect.width, run.rect.height,
                  stroke.rect.x, stroke.rect.y, stroke.rect.width, stroke.rect.height);
      break;
    }
  }
}

// The back control and the title share one line. Study's count once sat
// 12.5px above its own back arrow because two pieces of code each placed half
// of the row; this asks every header render the same question the screenshot
// check (tools_local/header_row_check.py) asks every simulator shot, so a
// header drawn by this library cannot drift either. Ink to ink: the control's
// box centre (icons and chips are drawn centred in their boxes) against the
// title's capital ink, never the title's line box.
int headerRowsMeasured = 0;
void checkBandRowAligned(const FakeTarget& target, const fui::Rect& band) {
  if (band.height == 0) return;
  fui::Rect control{};
  bool found = false;
  const auto consider = [&](const fui::Rect& r) {
    if (r.bottom() > band.height || r.x >= 60 || r.height < 14 || r.width >= 90) return;
    if (!found || r.x < control.x || (r.x == control.x && r.height > control.height)) {
      control = r;
      found = true;
    }
  };
  for (const auto& blit : target.blits) consider(blit.rect);
  for (const auto& stroke : target.strokes) consider(stroke.rect);
  if (!found) return;
  const FakeTarget::TextRun* title = nullptr;
  for (const auto& run : target.texts) {
    if (run.text.empty() || run.style.maxLines > 1 || run.rect.bottom() > band.height) continue;
    const int gap = run.rect.x - control.right();
    if (gap < 0 || gap > 60) continue;
    if (title == nullptr || run.rect.x < title->rect.x) title = &run;
  }
  if (title == nullptr) return;
  ++headerRowsMeasured;
  const fui::Rect ink = inkBandOf(*title);
  const int controlMid2 = 2 * control.y + control.height;  // doubled: no half pixels lost
  const int titleMid2 = 2 * ink.y + ink.height;
  if (std::abs(controlMid2 - titleMid2) <= 2 * 3) return;
  ++checksFailed;
  std::printf("FAIL header row: [%s] control [%d,%d %dx%d] centred at %.1f, title ink centred at %.1f\n",
              title->text.substr(0, 40).c_str(), control.x, control.y, control.width, control.height, controlMid2 / 2.0,
              titleMid2 / 2.0);
}

// One rendered screen, with everything the assertions need to inspect.
struct Rendered {
  FakeTarget target;
  toybox::Interactions interactions;
  // One per rendered screen, which is what an Activity holds: a reader keeps
  // its wrap between paints, so a test that wants to ask "did the second paint
  // wrap again" has to reuse the same Rendered.
  toybox::WrappedText wrap;
  // The words themselves, which used to ride on the model. Kept here so the
  // helpers below hand the SAME pointer and style to the counting and the
  // drawing, which is the whole point of bundling them. Defaulted to a
  // sentence that wraps, so the reader tests that only care about the chrome
  // still have a body to draw.
  const char* bodyText = "Some words that go on for a while and wrap onto more than one line of the panel.";

  // Whether the paint registered any control carrying this action. Asking the
  // TABLE rather than the pixels is what separates "the button is drawn" from
  // "the button can be tapped", and the trash square on Go's front door is one
  // control where the two came apart: it is drawn over a list row that was
  // registered at full width, so the hit test decides which one wins.
  bool has(const fui::ActionId action) const {
    for (size_t i = 0; i < interactions.count(); ++i) {
      if (interactions.data()[i].action == action) return true;
    }
    return false;
  }

  // Routes a tap at logical (x, y) against what was just drawn, which is the
  // whole point: the table under test is the one the paint produced.
  fui::ActionEvent tap(const int x, const int y) {
    fui::InputSnapshot input;
    input.touchReleased = true;
    input.touchX = static_cast<int16_t>(x);
    input.touchY = static_cast<int16_t>(y);
    return interactions.route(input);
  }

  // Measured on the way out, so no test has to remember to ask. See the chrome
  // probe above for why this is not a per-screen assertion.
  ~Rendered() {
    const fui::Rect band = bandRectOf(target);
    ++checksRun;
    checkBandTextClearsChips(target, band);
    checkBandRowAligned(target, band);
    if (band.height == 0) {
      // Not a header render: a popup, a headerless play screen (Forehead's
      // round, every Wavelength screen), or a build that drew nothing. Counted
      // rather than ignored, because "measured and clean" and "never looked at"
      // are the same silence otherwise.
      ++chromeScreensSkipped;
      return;
    }
    ++chromeScreensMeasured;
    const ChromeHit hit = chromeIntrusion(target, band);
    if (hit.found) {
      std::printf("FAIL chrome: [%s] %s at y=%d clears the %dpx band's rule by %d, needs %d\n",
                  bandLabel(target, band).c_str(), hit.what.c_str(), static_cast<int>(hit.rect.y),
                  static_cast<int>(band.height),
                  static_cast<int>(hit.rect.y - band.height - toybox::kBandRuleGap - toybox::kRule), toybox::kGutter);
    }
    check(!hit.found, "content clears the header chrome by a gutter", __LINE__);
  }
};

// Present is not the same as legible. drewText() sees the string the builder
// HANDED the renderer, and the renderer is what shortens it -- so a button
// whose box is too narrow for its own label passes every "did it draw?" check
// while the panel says "UNDO A...". This asks the target to measure the run it
// recorded against the rect it was given, which is the one comparison the
// truncation is decided by.
bool drewLabelWhole(const Rendered& out, const char* needle) {
  bool found = false;
  for (const auto& run : out.target.texts) {
    if (run.text != needle) continue;
    found = true;
    if (out.target.measureText(run.style.font, run.text.c_str(), run.style).width > run.rect.width) return false;
  }
  return found;
}

// The height this text needs with the LINE CAP LIFTED, against the width it was
// drawn into.
//
// Measuring with the run's own style is a tautology wherever the builder sized
// the rect from that same call: the check restates the line it is guarding and
// can only fail if that line disappears entirely. Worse, it is blind to the
// mechanism it exists to catch. layoutText clamps to style.maxLines and
// ellipsizes whatever is left over, so a wording that needs five lines under a
// four-line cap is silently cut, the capped measure dutifully reports four, and
// the reserved rect matches it exactly.
//
// style.maxLines saturates at layoutText's own MAX_LINES (16), so asking for 16
// is asking for as many lines as the sentence takes. Comparing THAT against the
// reserved rect is the comparison the truncation is actually decided by.
int16_t uncappedWrappedHeight(const FakeTarget& target, const FakeTarget::TextRun& run) {
  fui::TextStyle uncapped = run.style;
  uncapped.maxLines = 16;
  return fui::measureWrappedText(target, run.text.c_str(), uncapped, run.rect.width).height;
}

void buildSettings(Rendered& out, const chessui::SettingsModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  chessui::buildSettings(screen, model);
}

void buildBoard(Rendered& out, const chessui::BoardModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  chessui::buildBoardChrome(screen, model);
}

void buildTriviaMenu(Rendered& out, const triviaui::MenuModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  triviaui::buildMenu(screen, model);
}

void buildTriviaSettings(Rendered& out, const triviaui::SettingsModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  triviaui::buildSettings(screen, model);
}

void buildChoice(Rendered& out, const triviaui::ChoiceModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  triviaui::buildChoice(screen, model);
}

void buildLink(Rendered& out, const linkui::LinkModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  linkui::buildLink(screen, model);
}

// --- the shared multiplayer screen -----------------------------------------

linkui::LinkModel searchingModel() {
  linkui::LinkModel model;
  model.gameTitle = "CHESS";
  model.headline = "LOOKING FOR A PLAYER";
  model.yourName = "MARIO";
  model.you = linkui::SeatState::Ready;
  model.them = linkui::SeatState::Looking;
  return model;
}

void testSearchingAsksNothing() {
  // The whole claim: tap MULTIPLAYER and the only thing on screen is that it is
  // looking. No device list, no host/join, no pairing code, no retry.
  Rendered out;
  buildLink(out, searchingModel());

  CHECK(out.target.drew("CHESS"));
  CHECK(out.target.drew("LOOKING FOR A PLAYER"));
  CHECK(out.target.drew("MARIO"));
  // The empty seat shows the shape of the absence rather than a blank row.
  CHECK(out.target.drew("- - - -"));
  CHECK(out.target.drew("LOOKING"));

  // One control, and it is the way out rather than a choice. PLAY AGAIN has no
  // business here: there is no game yet to play again.
  CHECK(out.target.drew("BACK"));
  CHECK(!out.target.drew("PLAY AGAIN"));
  const FakeTarget::TextRun* back = out.target.find("BACK");
  CHECK(back != nullptr);
  if (back != nullptr) {
    const fui::ActionEvent event = out.tap(back->rect.x + back->rect.width / 2, back->rect.y + back->rect.height / 2);
    CHECK(event.action == linkui::ActionLeaveLink);
  }
  // The seats are not buttons: a tap on one must do nothing, or a mis-drawn hit
  // region would hand the player a control that cannot work.
  const FakeTarget::TextRun* seat = out.target.find("MARIO");
  CHECK(seat != nullptr);
  if (seat != nullptr) {
    const fui::ActionEvent event = out.tap(seat->rect.x + seat->rect.width / 2, seat->rect.y + seat->rect.height / 2);
    CHECK(event.action == fui::NO_ACTION);
  }
}

void testSeatsSayWhatEachPlayerHasDecided() {
  // The rematch used to be a guess: you tapped PLAY AGAIN and stared at a
  // screen that could not tell you whether they had. Each seat now reads out.
  CHECK(strcmp(linkui::seatValue(linkui::SeatState::Looking, false), "LOOKING") == 0);
  // Once linked, an empty-handed seat is waiting on a person, not on a search.
  CHECK(strcmp(linkui::seatValue(linkui::SeatState::Looking, true), "WAITING") == 0);
  CHECK(strcmp(linkui::seatValue(linkui::SeatState::Deciding, true), "DECIDING") == 0);
  CHECK(strcmp(linkui::seatValue(linkui::SeatState::Ready, true), "READY") == 0);
  CHECK(strcmp(linkui::seatValue(linkui::SeatState::Left, true), "LEFT") == 0);
  CHECK(strcmp(linkui::seatValue(linkui::SeatState::Lost, true), "LOST") == 0);
}

void testTheRematchShowsBothAnswers() {
  Rendered out;
  linkui::LinkModel model;
  model.gameTitle = "CHESS";
  model.headline = "CHECKMATE";
  model.yourName = "MARIO";
  model.theirName = "LUIGI";
  model.you = linkui::SeatState::Ready;
  model.them = linkui::SeatState::Deciding;
  model.linked = true;
  model.offerPlayAgain = true;
  buildLink(out, model);

  CHECK(out.target.drew("CHECKMATE"));
  CHECK(out.target.drew("MARIO"));
  CHECK(out.target.drew("LUIGI"));
  // You have answered and they have not, and the screen says exactly that.
  CHECK(out.target.drew("READY"));
  CHECK(out.target.drew("DECIDING"));

  CHECK(out.target.drew("PLAY AGAIN"));
  const FakeTarget::TextRun* again = out.target.find("PLAY AGAIN");
  CHECK(again != nullptr);
  if (again != nullptr) {
    const fui::ActionEvent event =
        out.tap(again->rect.x + again->rect.width / 2, again->rect.y + again->rect.height / 2);
    CHECK(event.action == linkui::ActionPlayAgain);
  }
  // Stacked pills must not share a hit band.
  const FakeTarget::TextRun* back = out.target.find("BACK");
  CHECK(back != nullptr);
  if (back != nullptr) {
    const fui::ActionEvent event = out.tap(back->rect.x + back->rect.width / 2, back->rect.y + back->rect.height / 2);
    CHECK(event.action == linkui::ActionLeaveLink);
  }
}

// The bottom band is not a style choice, and this is the assertion that says so.
//
// y = 800 - kMargin - kPillHeight = 732 is where every link game's board puts
// the status capsule that becomes PLAY AGAIN at game over. This screen replaces
// that board in the same pass that ends the game, with no announcement and no
// settle, so whatever occupies 732 is what a thumb already on its way there
// hits. LEAVE used to be it: the rematch tap killed the radio instead.
//
// Asserted as "the destructive action is nowhere in the band" rather than as a
// literal rect, so a layout change that moves BACK back down fails here even if
// it moves it by a different arithmetic.
void testTheRematchBandIsNotTheWayOut() {
  Rendered out;
  linkui::LinkModel model;
  model.gameTitle = "CHESS";
  model.headline = "CHECKMATE";
  model.yourName = "YOU";
  model.theirName = "LUIGI";
  model.you = linkui::SeatState::Deciding;
  model.them = linkui::SeatState::Deciding;
  model.linked = true;
  model.offerPlayAgain = true;
  buildLink(out, model);

  // The band the boards hand over: the full pill, at the full content width.
  const int bandTop = 800 - toybox::kMargin - toybox::kPillHeight;
  const int bandBottom = 800 - toybox::kMargin;
  for (int y = bandTop; y < bandBottom; y += 4) {
    for (int x = toybox::kMargin; x < 480 - toybox::kMargin; x += 16) {
      const fui::ActionEvent event = out.tap(x, y);
      CHECK(event.action != linkui::ActionLeaveLink);
      CHECK(event.action == linkui::ActionPlayAgain);
    }
  }
  // Battleship's capsule is inset by the opponent face, so its own game-over
  // PLAY AGAIN starts at x=76. That exact pixel must not leave the match.
  CHECK(out.tap(76 + 4, bandTop + toybox::kPillHeight / 2).action == linkui::ActionPlayAgain);

  // And BACK is still reachable, one row up, where no board draws a control.
  const FakeTarget::TextRun* back = out.target.find("BACK");
  CHECK(back != nullptr);
  if (back != nullptr) {
    CHECK(back->rect.y < bandTop);
    const fui::ActionEvent event = out.tap(back->rect.x + back->rect.width / 2, back->rect.y + back->rect.height / 2);
    CHECK(event.action == linkui::ActionLeaveLink);
  }

  // The two pills must not share a pixel: a leave that overlaps the rematch by
  // one row is the same bug wearing a smaller number.
  const FakeTarget::TextRun* again = out.target.find("PLAY AGAIN");
  CHECK(again != nullptr);
  if (again != nullptr && back != nullptr) {
    CHECK(back->rect.y + back->rect.height <= again->rect.y);
  }
}

// Alone, BACK keeps the bottom band. Nothing is at risk there -- the only
// screens that reach this state are the search (which replaces a menu) and an
// opponent who has already gone -- and a single pill floating one row up over
// an empty margin reads as a layout that lost something.
void testTheLoneWayOutKeepsTheBottomBand() {
  Rendered out;
  buildLink(out, searchingModel());
  const int bandMid = 800 - toybox::kMargin - toybox::kPillHeight / 2;
  CHECK(out.tap(240, bandMid).action == linkui::ActionLeaveLink);
}

void testAnOpponentWhoHasGoneTakesTheButtonWithThem() {
  // A button that cannot work is worse than one that is not there.
  Rendered out;
  linkui::LinkModel model;
  model.gameTitle = "CHESS";
  model.headline = "LUIGI LEFT";
  model.yourName = "MARIO";
  model.theirName = "LUIGI";
  model.you = linkui::SeatState::Deciding;
  model.them = linkui::SeatState::Left;
  model.linked = true;
  model.offerPlayAgain = false;
  buildLink(out, model);

  CHECK(out.target.drew("LUIGI LEFT"));
  CHECK(out.target.drew("LEFT"));
  CHECK(!out.target.drew("PLAY AGAIN"));
  CHECK(out.target.drew("BACK"));
}

// --- the settings menu's row model ----------------------------------------

void testRowModel() {
  chessui::SettingsModel vsComputer;
  vsComputer.opponent = chessui::Opponent::Computer;
  CHECK(chessui::visibleRows(vsComputer) == 6);
  CHECK(chessui::rowAt(vsComputer, 0) == chessui::MenuRow::NewGame);
  CHECK(chessui::rowAt(vsComputer, 3) == chessui::MenuRow::Level);
  CHECK(chessui::rowAt(vsComputer, 4) == chessui::MenuRow::PlayAs);
  CHECK(chessui::rowAt(vsComputer, 5) == chessui::MenuRow::Hints);

  // Two people sharing the device: Level and Play As mean nothing, so they are
  // not shown and the remaining rows close the gap rather than leaving holes.
  chessui::SettingsModel vsFriend;
  vsFriend.opponent = chessui::Opponent::PassAndPlay;
  CHECK(chessui::visibleRows(vsFriend) == 4);
  CHECK(chessui::rowAt(vsFriend, 0) == chessui::MenuRow::NewGame);
  CHECK(chessui::rowAt(vsFriend, 1) == chessui::MenuRow::TakeBack);
  CHECK(chessui::rowAt(vsFriend, 2) == chessui::MenuRow::Opponent);
  CHECK(chessui::rowAt(vsFriend, 3) == chessui::MenuRow::Hints);

  // Out-of-range indices clamp instead of reading past the table. Reachable
  // whenever the row set shrinks under a selection that was already lower.
  CHECK(chessui::rowAt(vsFriend, 99) == chessui::MenuRow::Hints);
  CHECK(chessui::rowAt(vsFriend, -1) == chessui::MenuRow::NewGame);
  CHECK(chessui::rowAt(vsComputer, 99) == chessui::MenuRow::Hints);

  chessui::SettingsModel model;
  model.level = 0;
  CHECK(std::string(chessui::rowValue(model, chessui::MenuRow::Level)) == "EASY");
  model.level = 2;
  CHECK(std::string(chessui::rowValue(model, chessui::MenuRow::Level)) == "HARD");
  model.humanPlaysWhite = false;
  CHECK(std::string(chessui::rowValue(model, chessui::MenuRow::PlayAs)) == "BLACK");
  model.opponent = chessui::Opponent::PassAndPlay;
  CHECK(std::string(chessui::rowValue(model, chessui::MenuRow::Opponent)) == "P&P");
  model.canTakeBack = false;
  CHECK(std::string(chessui::rowValue(model, chessui::MenuRow::TakeBack)) == "NONE");
  model.canTakeBack = true;
  CHECK(std::string(chessui::rowValue(model, chessui::MenuRow::TakeBack)) == "");
}

// --- the settings screen ---------------------------------------------------

void testSettingsOpenedFromTheMenuOffersOnlyPreferences() {
  // Settings has two doors and they are not the same screen. NEW GAME and TAKE
  // BACK act on a board you are looking at; reached from the start menu there
  // is no such board, so offering them is a row that drops you somewhere you
  // were never going. The close button has to say where it lands, too.
  chessui::SettingsModel fromMenu;
  fromMenu.fromMenu = true;
  fromMenu.opponent = chessui::Opponent::Computer;
  CHECK(chessui::visibleRows(fromMenu) == 4);
  CHECK(chessui::rowAt(fromMenu, 0) == chessui::MenuRow::Opponent);
  CHECK(chessui::rowAt(fromMenu, 3) == chessui::MenuRow::Hints);
  // Neither game action is reachable at any index.
  for (int i = 0; i < chessui::visibleRows(fromMenu); ++i) {
    const chessui::MenuRow row = chessui::rowAt(fromMenu, i);
    CHECK(row != chessui::MenuRow::NewGame && row != chessui::MenuRow::TakeBack);
  }

  fromMenu.opponent = chessui::Opponent::PassAndPlay;
  CHECK(chessui::visibleRows(fromMenu) == 2);
  CHECK(chessui::rowAt(fromMenu, 0) == chessui::MenuRow::Opponent);
  CHECK(chessui::rowAt(fromMenu, 1) == chessui::MenuRow::Hints);

  Rendered out;
  fromMenu.opponent = chessui::Opponent::Computer;
  buildSettings(out, fromMenu);
  CHECK(!out.target.drew("NEW GAME"));
  CHECK(!out.target.drew("TAKE BACK"));
  CHECK(out.target.drew("BACK TO MENU"));
  CHECK(!out.target.drew("BACK TO BOARD"));

  // From the board it is the screen it always was.
  Rendered board;
  chessui::SettingsModel fromBoard;
  fromBoard.opponent = chessui::Opponent::Computer;
  buildSettings(board, fromBoard);
  CHECK(board.target.drew("NEW GAME"));
  CHECK(board.target.drew("BACK TO BOARD"));
  CHECK(!board.target.drew("BACK TO MENU"));

  // And a pending restart outranks both, because that is what leaving will do.
  Rendered pending;
  fromMenu.restartPending = true;
  buildSettings(pending, fromMenu);
  CHECK(pending.target.drew("START NEW GAME"));
  CHECK(!pending.target.drew("BACK TO MENU"));
}

void testSettingsScreen() {
  chessui::SettingsModel model;
  model.opponent = chessui::Opponent::Computer;
  Rendered vsComputer;
  buildSettings(vsComputer, model);

  CHECK(vsComputer.target.drew("SETTINGS"));
  CHECK(vsComputer.target.drew("NEW GAME"));
  CHECK(vsComputer.target.drew("LEVEL"));
  CHECK(vsComputer.target.drew("PLAY AS"));
  CHECK(!vsComputer.interactions.overflowed());

  // The header title is knocked out of a solid black band. Drawn in the default
  // black it is invisible, which is exactly how it shipped once.
  const FakeTarget::TextRun* title = vsComputer.target.find("SETTINGS");
  CHECK(title != nullptr && title->color == fui::Color::White);

  // Header text lines up with the rows beneath it. Left to inherit, the raw
  // component falls back to 6px and the title sits 10px adrift.
  const FakeTarget::TextRun* row = vsComputer.target.find("NEW GAME");
  CHECK(title != nullptr && row != nullptr && title->rect.x == toybox::kMargin);

  // Rows span the page margins exactly once. The content rect already carries
  // the margin, so a non-zero listInset on top of it indents them twice, which
  // is a look regression no assertion about text or actions would notice.
  CHECK(row != nullptr && row->rect.x == toybox::kMargin + toybox::kGutter);

  // Friend mode hides the two engine-only rows.
  model.opponent = chessui::Opponent::PassAndPlay;
  Rendered vsFriend;
  buildSettings(vsFriend, model);
  CHECK(vsFriend.target.drew("OPPONENT"));
  CHECK(!vsFriend.target.drew("LEVEL"));
  CHECK(!vsFriend.target.drew("PLAY AS"));

  // The close button's label is the confirmation that a pending change will
  // cost you the current game.
  CHECK(vsFriend.target.drew("BACK TO BOARD"));
  model.restartPending = true;
  Rendered pending;
  buildSettings(pending, model);
  CHECK(pending.target.drew("START NEW GAME"));
  CHECK(!pending.target.drew("BACK TO BOARD"));
}

void testSettingsRouting() {
  chessui::SettingsModel model;
  model.opponent = chessui::Opponent::Computer;
  Rendered screen;
  buildSettings(screen, model);

  // A tap on the first row activates the first row. The interesting part is
  // that the rect being tested is the one the paint produced, so this fails if
  // the layout moves and the hit-testing does not.
  const int firstRowY = toybox::kHeaderHeight + toybox::kGutter * 3 + toybox::kRowHeight / 2;
  const fui::ActionEvent first = screen.tap(240, firstRowY);
  CHECK(first.action == chessui::ActionMenuRow);
  CHECK(first.value == 0);

  const fui::ActionEvent third = screen.tap(240, firstRowY + 2 * (toybox::kRowHeight + 4));
  CHECK(third.action == chessui::ActionMenuRow);
  CHECK(third.value == 2);

  // The close button spans the full content width, so its far edges respond.
  const int closeY = 800 - toybox::kMargin - toybox::kPillHeight / 2;
  CHECK(screen.tap(240, closeY).action == chessui::ActionCloseSettings);
  CHECK(screen.tap(toybox::kMargin + 4, closeY).action == chessui::ActionCloseSettings);
  CHECK(screen.tap(480 - toybox::kMargin - 4, closeY).action == chessui::ActionCloseSettings);
}

// --- the dice clear the chrome ---------------------------------------------
//
// Mario: "Yahtzee dices touch the top header after rolled." They did, by five
// pixels: the band owns 0..kHeaderHeight, headerRule paints kRule below it,
// and contentTop() shaved four more off the gutter that was supposed to
// separate them.
//
// Asked of dieRect() rather than of the constant, so this measures where the
// die is DRAWN. A test that re-derived contentTop() from kHeaderHeight would
// agree with the bug.
//
// And note what this does NOT test, because it was the fix that was tried and
// did not work: making the header shorter moves the band and the dice
// together and changes the clearance by nothing.
// Mario asked for the decorative line on EVERY screen, and for no screen's
// content to move to buy it. Both halves are asserted here, against
// headerBand() itself rather than against any one app's screen: a per-app
// assertion is precisely what let 12 of the fork's 41 band sites ship with no
// rule at all, the Yahtzee card among them.

// --- Hearts ---------------------------------------------------------------
//
// The three checks below are mechanical versions of the three things a person
// looking at a screen calls "butchered": something on top of something else,
// something off the edge, and a control that draws but cannot be tapped.
//
// They exist because a play-tester found all three classes on this app's first
// renders -- a trick card 26px through the place underneath it, an empty seat
// marker whose NAME was cut to "...", and a table drawn during a phase that has
// no table -- and every one of them was invisible to a suite that only asked
// whether a builder ran.
fui::DeviceContext heartsDevice() {
  fui::DeviceContext ctx;
  ctx.width = 800;
  ctx.height = 480;
  ctx.hasTouch = true;
  ctx.hasButtons = true;
  return ctx;
}

toybox::Screen heartsScreen(toybox::Frame& frame, fui::ThemeTokens& tokens) {
  tokens = toybox::themeTokens();
  tokens.headerHeight = heartsui::kHeaderBand;
  return toybox::Screen(frame, tokens);
}

bool rectsOverlap(const fui::Rect& a, const fui::Rect& b) {
  return a.x < b.right() && b.x < a.right() && a.y < b.bottom() && b.y < a.bottom();
}

// Deals and passes so the game is in Phase::Playing with a real hand.
void heartsDealIntoPlay(hearts::Game& game, uint32_t& seed) {
  hearts::newGame(game, seed);
  for (int s = 0; s < hearts::kSeats; ++s) {
    uint8_t three[hearts::kPassCount] = {game.hands[s].at(0), game.hands[s].at(1), game.hands[s].at(2)};
    hearts::setPass(game, static_cast<hearts::Seat>(s), three, hearts::kPassCount);
  }
  hearts::commitPass(game);
}

void heartsFillModel(heartsui::BoardModel& model, const hearts::Game& game) {
  static const char* kNames[hearts::kSeats] = {"YOU", "WEST", "NORTH", "EAST"};
  model.game = &game;
  for (int s = 0; s < hearts::kSeats; ++s) {
    model.seats[s].name = kNames[s];
    model.seats[s].initial = kNames[s][0];
    model.seats[s].total = 10 * s;
    model.seats[s].taken = s;
    model.seats[s].isMe = s == 0;
    model.seats[s].isTurn = game.turn == static_cast<hearts::Seat>(s);
  }
  const hearts::Hand& hand = game.hands[0];
  for (int i = 0; i < hand.count; ++i) {
    model.legal[i] = hearts::isLegalPlay(game, hearts::Seat::South, hand.at(i));
  }
  // READ OUT OF THE APP, not retyped. This said "HEARTS SHUT" -- a string the
  // app deleted two commits ago -- which is a corpus already drifting in the
  // sibling suite of the one built to stop exactly that.
  model.status = heartsui::statusTemplate(heartsui::Status::FollowSuit);
  model.subStatus = heartsui::heartsStateText(false);
}

void heartsDrawsNothingOnTopOfAnythingElse() {
  const fui::DeviceContext ctx = heartsDevice();
  const fui::InputSnapshot noInput{};
  uint32_t seed = 4242;
  hearts::Game game;
  heartsDealIntoPlay(game, seed);
  // Put three cards on the table so the diamond is at its fullest.
  for (int i = 0; i < 3; ++i) {
    uint8_t legal[hearts::kHandSize];
    const int n = hearts::legalPlays(game, game.turn, legal);
    CHECK(n > 0);
    if (n > 0) hearts::playCard(game, legal[0]);
  }

  Rendered board;
  heartsui::Layout layout;
  {
    toybox::Frame frame(board.target, ctx, noInput, board.interactions);
    fui::ThemeTokens tokens;
    toybox::Screen screen = heartsScreen(frame, tokens);
    heartsui::BoardModel model;
    heartsFillModel(model, game);
    heartsui::buildBoard(screen, model, layout);
  }

  // The probe SAW this screen. Without this, a render that drew no chrome at
  // all would pass exactly as well as one that drew it correctly.
  CHECK(bandRectOf(board.target).height == heartsui::kHeaderBand);
  CHECK(board.target.drew("HEARTS"));
  CHECK(board.target.drew(heartsui::statusTemplate(heartsui::Status::FollowSuit)));

  // 1. THE FOUR PLACES DO NOT TOUCH. North's card ran six pixels into South's
  //    place once, and the two read as one object.
  for (int a = 0; a < hearts::kSeats; ++a) {
    for (int b = a + 1; b < hearts::kSeats; ++b) {
      CHECK(!rectsOverlap(layout.trickCard[a], layout.trickCard[b]));
    }
  }

  // 2. THE DIAMOND IS INSIDE ITS PANEL. A card that fits the screen but not the
  //    table still reads as spilled.
  for (int i = 0; i < hearts::kSeats; ++i) {
    const fui::Rect& slot = layout.trickCard[i];
    CHECK(slot.x >= layout.felt.x);
    CHECK(slot.y >= layout.felt.y);
    CHECK(slot.right() <= layout.felt.right());
    CHECK(slot.bottom() <= layout.felt.bottom());
  }

  // 3. NOTHING RUNS OFF THE PANEL, and the hand never reaches the table.
  CHECK(layout.handCount == game.hands[0].count);
  for (int i = 0; i < layout.handCount; ++i) {
    const fui::Rect& card = layout.handCard[i];
    CHECK(card.x >= 0);
    CHECK(card.right() <= ctx.width);
    CHECK(card.bottom() <= ctx.height);
    CHECK(card.y >= layout.felt.bottom());
  }

  // 4. EVERY CARD IS REACHABLE, AND A TAP LANDS ON THE CARD IT LOOKS LIKE.
  //    kMaxInteractions is 24 and the buffer drops silently past it, so a
  //    thirteen-card hand is close enough to the ceiling to be worth asserting.
  CHECK(!board.interactions.overflowed());
  for (int i = 0; i < layout.handCount; ++i) {
    const fui::Rect& card = layout.handCard[i];
    // The left edge of a fanned card is the part of it you can see.
    const fui::ActionEvent hit = board.tap(card.x + 4, card.y + 20);
    CHECK(hit.action == heartsui::ActionHandCard);
    CHECK(hit.value == i);
  }
}

// The pass is a different screen wearing the same frame, and it was the one
// that drew a table for a phase that has none.
void heartsPassOwnsTheTable() {
  const fui::DeviceContext ctx = heartsDevice();
  const fui::InputSnapshot noInput{};
  uint32_t seed = 77;
  hearts::Game game;
  hearts::newGame(game, seed);
  CHECK(game.phase == hearts::Phase::Passing);

  Rendered pass;
  heartsui::Layout layout;
  {
    toybox::Frame frame(pass.target, ctx, noInput, pass.interactions);
    fui::ThemeTokens tokens;
    toybox::Screen screen = heartsScreen(frame, tokens);
    heartsui::BoardModel model;
    heartsFillModel(model, game);
    model.picked[0] = true;
    model.picked[1] = true;
    model.picked[2] = true;
    model.pickedCount = 3;
    model.status = "PICK THREE CARDS TO PASS LEFT";
    model.showConfirm = true;
    model.confirmLabel = "PASS";
    model.confirmEnabled = true;
    heartsui::buildBoard(screen, model, layout);
  }
  CHECK(pass.target.drew("PASSING LEFT"));
  CHECK(pass.target.drew("PICK THREE CARDS TO PASS LEFT"));
  // The confirm button is registered, not merely drawn.
  CHECK(pass.has(heartsui::ActionButton));
  CHECK(!pass.interactions.overflowed());
  // A full thirteen-card hand is still individually tappable during the pass.
  CHECK(layout.handCount == hearts::kHandSize);
  for (int i = 0; i < layout.handCount; ++i) {
    CHECK(layout.handCard[i].right() <= ctx.width);
    CHECK(layout.handCard[i].x >= 0);
  }
}

// The score screen, at the two shapes it has: an ordinary hand and a moon.
void heartsScoreSaysWhatHappened() {
  const fui::DeviceContext ctx = heartsDevice();
  const fui::InputSnapshot noInput{};
  hearts::Game game;
  for (int s = 0; s < hearts::kSeats; ++s) game.total[s] = 0;
  game.taken[0] = 5;
  game.taken[1] = 8;
  game.taken[2] = 13;
  game.taken[3] = 0;
  hearts::scoreHand(game);

  static const char* kNames[hearts::kSeats] = {"YOU", "WEST", "NORTH", "EAST"};
  {
    Rendered score;
    toybox::Frame frame(score.target, ctx, noInput, score.interactions);
    fui::ThemeTokens tokens;
    toybox::Screen screen = heartsScreen(frame, tokens);
    heartsui::ScoreModel model;
    model.game = &game;
    for (int s = 0; s < hearts::kSeats; ++s) {
      model.seats[s].name = kNames[s];
      model.seats[s].initial = kNames[s][0];
      model.seats[s].isMe = s == 0;
    }
    heartsui::buildScore(screen, model);
    CHECK(score.target.drew("HAND OVER"));
    CHECK(score.target.drew("NEXT HAND"));
    CHECK(bandRectOf(score.target).height == heartsui::kHeaderBand);
  }

  // GAME OVER, which no test set. The bars come off here: left running, the
  // fullest bar on the final screen is the LOSER's, because the meter is a race
  // to a hundred and reaching it is how you lose.
  {
    hearts::Game over;
    // Distinct totals, so there IS a winner to name. The first version of this
    // put three seats on 40 and then asserted a winner was drawn: the code was
    // right and the test was wrong, which is the only way round worth having.
    over.total[seatIndex(hearts::Seat::South)] = 96;
    over.total[seatIndex(hearts::Seat::West)] = 31;
    over.total[seatIndex(hearts::Seat::North)] = 52;
    over.total[seatIndex(hearts::Seat::East)] = 44;
    over.taken[seatIndex(hearts::Seat::South)] = 13;
    hearts::scoreHand(over);
    CHECK(over.phase == hearts::Phase::GameOver);
    CHECK(!hearts::isTied(over));
    Rendered score;
    toybox::Frame frame(score.target, ctx, noInput, score.interactions);
    fui::ThemeTokens tokens;
    toybox::Screen screen = heartsScreen(frame, tokens);
    heartsui::ScoreModel model;
    model.game = &over;
    for (int s = 0; s < hearts::kSeats; ++s) {
      model.seats[s].name = kNames[s];
      model.seats[s].initial = kNames[s][0];
      model.seats[s].isMe = s == 0;
    }
    model.gameOver = true;
    heartsui::buildScore(screen, model);
    CHECK(score.target.drew("GAME OVER"));
    CHECK(score.target.drew("PLAY AGAIN"));
    // EVERY ROW CARRIES ITS PLACE. Taking the bars off the final screen fixed a
    // backwards signal and left a ~490px void inside three of the four bordered
    // rows; the places fill the span the bars vacated.
    CHECK(score.target.drew("1ST"));
    CHECK(score.target.drew("2ND"));
    CHECK(score.target.drew("3RD"));
    CHECK(score.target.drew("4TH"));
    // The note names the winner and the MARGIN, not the total the row already
    // shows. "YOU WINS" is the conjugation bug this screen had once.
    // drew() matches a whole run, so the margin is spelled out: West on 31,
    // East second on 44.
    CHECK(score.target.drew("WEST WINS BY 13"));
    CHECK(!score.target.drew("YOU WINS"));
  }

  // AND A TIE NAMES NOBODY. isTied() is true for any n > 1, and the note used
  // to say "TWO LEAD" whatever n actually was.
  {
    hearts::Game drawn;
    for (int s = 0; s < hearts::kSeats; ++s) drawn.total[s] = 37;
    drawn.total[seatIndex(hearts::Seat::South)] = 101;
    drawn.taken[seatIndex(hearts::Seat::South)] = 13;
    hearts::scoreHand(drawn);
    CHECK(drawn.phase == hearts::Phase::GameOver);
    CHECK(hearts::isTied(drawn));
    Rendered tie;
    toybox::Frame frame(tie.target, ctx, noInput, tie.interactions);
    fui::ThemeTokens tokens;
    toybox::Screen screen = heartsScreen(frame, tokens);
    heartsui::ScoreModel model;
    model.game = &drawn;
    for (int s = 0; s < hearts::kSeats; ++s) {
      model.seats[s].name = kNames[s];
      model.seats[s].initial = kNames[s][0];
      model.seats[s].isMe = s == 0;
    }
    model.gameOver = true;
    heartsui::buildScore(screen, model);
    CHECK(tie.target.drew("TIED ON 37"));
    CHECK(!tie.target.drew("WINS"));
  }

  // A moon inverts the whole hand. A scoreboard that just shows three seats
  // gaining 26 looks like a bug, so it is said in words.
  hearts::Game moon;
  for (int s = 0; s < hearts::kSeats; ++s) moon.total[s] = 0;
  moon.taken[1] = hearts::kMoonPoints;
  hearts::scoreHand(moon);
  CHECK(moon.lastHand.moon);
  {
    Rendered score;
    toybox::Frame frame(score.target, ctx, noInput, score.interactions);
    fui::ThemeTokens tokens;
    toybox::Screen screen = heartsScreen(frame, tokens);
    heartsui::ScoreModel model;
    model.game = &moon;
    for (int s = 0; s < hearts::kSeats; ++s) {
      model.seats[s].name = kNames[s];
      model.seats[s].initial = kNames[s][0];
      model.seats[s].isMe = s == 0;
    }
    heartsui::buildScore(screen, model);
    CHECK(score.target.drew("WEST SHOT THE MOON"));

    // THE BANNER HAS TO BE PAID FOR. It pushes the rows down 62px, and when
    // nothing accounted for that the standings line landed 8px INSIDE the foot:
    // painted over by the button plate on its left and printed through the rule
    // text on its right, on the one screen a moon has earned. Asserted against
    // the button's own drawn rect rather than against a number, so it still
    // holds when a row height changes.
    const fui::Rect* note = nullptr;
    const fui::Rect* button = nullptr;
    for (const auto& run : score.target.texts) {
      if (run.text.find("BEHIND") != std::string::npos || run.text.find("LEAD") != std::string::npos ||
          run.text.find("LEVEL") != std::string::npos) {
        note = &run.rect;
      }
      if (run.text == "NEXT HAND") button = &run.rect;
    }
    CHECK(note != nullptr);
    CHECK(button != nullptr);
    if (note != nullptr && button != nullptr) {
      CHECK(note->bottom() <= button->y);
    }
  }
}

// The rules screen exists and says the two things that catch every new player,
// plus the one line that is about this screen rather than about Hearts.
void heartsHowToTeachesTheTwoTrickyRules() {
  const fui::DeviceContext ctx = heartsDevice();
  const fui::InputSnapshot noInput{};
  CHECK(heartsui::howToPages() >= 3);
  bool sawLeadRule = false;
  bool sawFirstTrickRule = false;
  bool sawGreyCardRule = false;
  bool sawMoon = false;
  for (int page = 0; page < heartsui::howToPages(); ++page) {
    Rendered out;
    toybox::Frame frame(out.target, ctx, noInput, out.interactions);
    fui::ThemeTokens tokens;
    toybox::Screen screen = heartsScreen(frame, tokens);
    heartsui::HowToModel model;
    model.page = page;
    heartsui::buildHowTo(screen, model);
    CHECK(out.target.drew("HOW TO PLAY"));
    CHECK(!out.interactions.overflowed());
    // Every page can be left, or the screen is a trap.
    CHECK(out.has(heartsui::ActionButton));
    // MATCHED ON A PHRASE, NOT A WHOLE LINE. Asserting the exact line means the
    // test breaks every time a line is reworded to fit -- which it was, when
    // host-tests/fittedtitle started measuring these in the real face -- and a
    // test that has to be edited alongside the string it guards is a test that
    // will eventually be edited to agree with a mistake. What this cares about
    // is that the four rules a player needs are SOMEWHERE on some page.
    for (int line = 0; line < heartsui::howToLines(page); ++line) {
      const std::string text = heartsui::howToLine(page, line);
      if (text.find("MAY NOT LEAD A HEART") != std::string::npos) sawLeadRule = true;
      if (text.find("NO HEART AND NO") != std::string::npos) sawFirstTrickRule = true;
      if (text.find("GREY CARD") != std::string::npos) sawGreyCardRule = true;
      if (text.find("THE MOON") != std::string::npos) sawMoon = true;
      // And every line the corpus holds really did reach the panel.
      CHECK(out.target.drew(text.c_str()));
    }
  }
  CHECK(sawLeadRule);
  CHECK(sawFirstTrickRule);
  CHECK(sawGreyCardRule);
  CHECK(sawMoon);
}

void heartsMenuFillsItsPanel() {
  const fui::DeviceContext ctx = heartsDevice();
  const fui::InputSnapshot noInput{};
  Rendered menu;
  toybox::Frame frame(menu.target, ctx, noInput, menu.interactions);
  fui::ThemeTokens tokens;
  toybox::Screen screen = heartsScreen(frame, tokens);
  heartsui::MenuModel model;
  model.hasSave = true;
  model.savedHand = 3;
  model.gamesPlayed = 7;
  model.gamesWon = 2;
  model.bestPlace = 1;
  model.sharp = true;
  heartsui::buildMenu(screen, model);
  CHECK(menu.target.drew("HEARTS"));
  CHECK(menu.target.drew("TABLE WAITING"));
  CHECK(menu.target.drew("RESUME"));
  CHECK(menu.target.drew("TABLE: SHARP"));
  // The door to the rules is on the menu, and it is a label that cannot
  // truncate: "HOW TO PLAY" did not fit its button and shipped as "HOW TO P...".
  CHECK(menu.target.drew("RULES"));
  // DRAWN IS NOT TAPPABLE. The rules button sits in the header band, which is
  // absolute chrome, and "it is on screen" says nothing about whether the hit
  // table carries it. Routed at the pixel it was drawn at, which is the only
  // question that matters.
  {
    const fui::ActionEvent hit = menu.tap(800 - 152 + 68, 8 + (heartsui::kHeaderBand - 16) / 2);
    CHECK(hit.action == heartsui::ActionButton);
    CHECK(hit.value == heartsui::ButtonHowTo);
  }
  // And so are the three in the foot.
  {
    const fui::ActionEvent resume = menu.tap(32 + 118, 480 - 12 - 68 + 34);
    CHECK(resume.action == heartsui::ActionButton);
    CHECK(resume.value == heartsui::ButtonConfirm);
    const fui::ActionEvent fresh = menu.tap(280 + 100, 480 - 12 - 68 + 34);
    CHECK(fresh.action == heartsui::ActionButton);
    CHECK(fresh.value == heartsui::ButtonMenu);
    const fui::ActionEvent table = menu.tap(492 + 138, 480 - 12 - 68 + 34);
    CHECK(table.action == heartsui::ActionButton);
    CHECK(table.value == heartsui::ButtonHint);
  }
  CHECK(!menu.interactions.overflowed());
  CHECK(bandRectOf(menu.target).height == heartsui::kHeaderBand);
}

// --- Solitaire ------------------------------------------------------------
//
// The one app the ui suite COMPILED and never rendered. That is not a gap in
// its own tests -- host-tests/solitaire covers the rules -- it is a gap in this
// file's chrome probe, which measures whatever is rendered here and therefore
// measured nothing at all for the only landscape screen in the fork and the
// only one that raises its header band. Card #248 found it by asking which
// screens the probe had actually seen, which a green run does not say.
//
// Three renders, because Solitaire has three bands and the fault it had -- a
// top row nine pixels under the rule, plus a rule drawn a second time by hand
// on top of the one headerBand() draws -- was on all three.
fui::DeviceContext solitaireDevice() {
  fui::DeviceContext ctx;
  ctx.width = 800;
  ctx.height = 480;
  ctx.hasTouch = true;
  ctx.hasButtons = true;
  return ctx;
}

toybox::Screen solitaireScreen(toybox::Frame& frame, fui::ThemeTokens& tokens) {
  tokens = toybox::themeTokens();
  tokens.headerHeight = solitaireui::kHeaderBand;
  return toybox::Screen(frame, tokens);
}

// The two Trivia screens the report feature added, rendered here for one
// reason: the chrome probe measures what this suite DRAWS, so a screen no test
// constructs is a screen the probe has never looked at. That is not a
// hypothetical -- Solitaire below was in exactly that state, and these two
// landed in the same window as card #248 with their own suite covering the
// queue and the pack rather than the pixels.
void triviaReportScreensClearTheChrome() {
  {
    Rendered reasons;
    const fui::DeviceContext ctx = device();
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(reasons.target, ctx, noInput, reasons.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    triviaui::ReasonModel model;
    model.count = 4;
    const char* labels[4] = {"THE ANSWER IS WRONG", "THE QUESTION MAKES NO SENSE", "IT IS A DUPLICATE",
                             "SOMETHING ELSE"};
    for (int i = 0; i < model.count; ++i) {
      model.label[i] = labels[i];
      model.value[i] = i;
    }
    triviaui::buildReasons(screen, model);
    CHECK(reasons.target.drew("THE ANSWER IS WRONG"));
    // The probe SAW this screen. Without this the test would pass just as well
    // on a render that drew no chrome at all, and "measured" and "skipped"
    // would look identical from the outside -- which is the whole failure mode
    // these renders exist to close.
    CHECK(bandRectOf(reasons.target).height > 0);
  }
  {
    Rendered notice;
    const fui::DeviceContext ctx = device();
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(notice.target, ctx, noInput, notice.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    triviaui::NoticeModel model;
    model.headline = "REPORT SENT";
    model.body = "It goes up with the next pack sync.";
    model.actionLabel = "BACK";
    model.action = 1;
    triviaui::buildNotice(screen, model);
    CHECK(notice.target.drew("REPORT SENT"));
    CHECK(bandRectOf(notice.target).height > 0);
  }
}

void solitaireDrawsOneRuleAndClearsIt() {
  const fui::DeviceContext ctx = solitaireDevice();
  const fui::InputSnapshot noInput{};
  solitaire::Game game;
  game.deal(12345, false);

  // The board. ~Rendered measures the clearance; what is asserted here is the
  // half a clearance check cannot see: exactly ONE rule under the band.
  Rendered board;
  {
    toybox::Frame frame(board.target, ctx, noInput, board.interactions);
    fui::ThemeTokens tokens;
    toybox::Screen screen = solitaireScreen(frame, tokens);
    solitaireui::BoardModel model;
    model.game = &game;
    solitaireui::Layout layout;
    solitaireui::buildBoard(screen, model, layout);
  }
  int rules = 0;
  for (size_t i = 0; i < board.target.fills.size(); ++i) {
    const fui::Rect& r = board.target.fills[i];
    if (r.x == 0 && r.width == ctx.width && r.height == toybox::kRule &&
        r.y == solitaireui::kHeaderBand + toybox::kBandRuleGap) {
      ++rules;
    }
  }
  // Two, until this card: headerBand() draws the rule for every screen in the
  // fork, and this app kept drawing its own on the same pixels. Identical ink,
  // so nothing looked wrong -- which is the point. A second copy of the
  // chrome's geometry in an app file is a bug that is waiting rather than a bug
  // that is showing.
  CHECK(rules == 1);
  // And the probe recognised this band, which is a 56px one. A render it does
  // not recognise is a render it silently skips.
  CHECK(bandRectOf(board.target).height == solitaireui::kHeaderBand);

  Rendered menu;
  {
    toybox::Frame frame(menu.target, ctx, noInput, menu.interactions);
    fui::ThemeTokens tokens;
    toybox::Screen screen = solitaireScreen(frame, tokens);
    solitaireui::MenuModel model;
    model.hasSave = true;
    model.savedMoves = 42;
    model.played = 9;
    model.wins = 3;
    model.streak = 1;
    solitaireui::buildMenu(screen, model);
  }
  CHECK(menu.target.drew("SOLITAIRE"));
  CHECK(bandRectOf(menu.target).height == solitaireui::kHeaderBand);

  Rendered win;
  {
    toybox::Frame frame(win.target, ctx, noInput, win.interactions);
    fui::ThemeTokens tokens;
    toybox::Screen screen = solitaireScreen(frame, tokens);
    solitaireui::WinModel model;
    model.moves = 120;
    model.wins = 4;
    model.streak = 2;
    solitaireui::buildWin(screen, model);
  }
  CHECK(win.target.texts.size() > 0);
  CHECK(bandRectOf(win.target).height == solitaireui::kHeaderBand);

  // And the band this app raises is the number the Activity hands the theme.
  // It was 56 typed twice in two files; the builders and the token could
  // disagree and nothing would say so.
  CHECK(solitaireui::kHeaderBand == 56);
}

// Report box #703: "if there is a long column with open cards, the only card
// whose number and suit can be seen is the card at the very bottom." A
// landscape column has ~138px to fan into, and the even share a deep column
// fell back to gave every card ~7px, under the strip the rank's ink needs. The
// open cards of a Klondike column are always one alternating run, so its top
// card and its bottom card name every card between: the top one keeps a
// readable strip however deep the column is.
void solitaireDeepColumnKeepsItsTopOpenCardReadable() {
  using cards::Suit;
  solitaire::Game::Save save;
  bool used[cards::kDeck] = {};
  const auto put = [&](const int pile, const uint8_t card) {
    save.piles[pile][save.counts[pile]++] = card;
    used[static_cast<int>(cards::suitOf(card)) * cards::kRanks + cards::rankOf(card)] = true;
  };
  // The deepest column Klondike can make: six face-down under King-to-Ace.
  constexpr int kColumn = solitaire::kTableauPiles - 1;
  constexpr int kDown = 6;
  const int pile = solitaire::kFirstTableau + kColumn;
  for (int r = 0; r < kDown; ++r) put(pile, cards::makeCard(Suit::Clubs, r));
  for (int r = cards::kRanks - 1; r >= 0; --r) {
    put(pile, cards::faceUp(cards::makeCard(r % 2 == 0 ? Suit::Spades : Suit::Hearts, r)));
  }
  // The rest wherever there is room: the stock holds 24, not 33.
  for (int i = 0; i < cards::kDeck; ++i) {
    if (used[i]) continue;
    const int into = save.counts[solitaire::kStockPile] < solitaire::kPileCapacity ? solitaire::kStockPile
                                                                                   : solitaire::kFirstTableau;
    put(into, cards::makeCard(static_cast<Suit>(i / cards::kRanks), i % cards::kRanks));
  }
  solitaire::Game game;
  CHECK(game.restore(save));

  const fui::DeviceContext ctx = solitaireDevice();
  const fui::InputSnapshot noInput{};
  Rendered board;
  solitaireui::Layout layout;
  {
    toybox::Frame frame(board.target, ctx, noInput, board.interactions);
    fui::ThemeTokens tokens;
    toybox::Screen screen = solitaireScreen(frame, tokens);
    solitaireui::BoardModel model;
    model.game = &game;
    solitaireui::buildBoard(screen, model, layout);
  }
  const int16_t* offset = layout.cardOffset[kColumn];
  const int last = game.pile(pile).count - 1;
  CHECK(offset[kDown + 1] - offset[kDown] >= solitaireui::kOpenCardStrip);
  // Still on the panel, top card whole.
  CHECK(layout.y[pile] + offset[last] + layout.cardHeight <= ctx.height);
  // And every card keeps a strip of its own, so a tap can still find it.
  for (int c = 0; c < last; ++c) CHECK(offset[c + 1] - offset[c] >= 3);
}

// The probe, tested. Every op kind FakeTarget records is planted one pixel
// inside the chrome's forbidden rows and must be caught.
//
// This exists because the probe shipped blind to triangles: it walked fills,
// texts, blits and strokes, and five apps draw with triangles. Nothing failed,
// which is what being blind looks like. A check whose own failure has never
// been demonstrated is a check nobody has tested, and the fork has paid for
// that distinction more than once -- so each kind is asserted to be SEEN here,
// rather than the whole probe being asserted to be clean somewhere else.
void theChromeProbeCatchesEveryDrawKind() {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  // One row below the band's bottom, which is inside the gap the rule sits in
  // and well inside the gutter every screen must clear.
  const int16_t inside = static_cast<int16_t>(toybox::kHeaderHeight + 1);

  struct Case {
    const char* what;
    void (*draw)(toybox::Screen&, int16_t);
  };
  const Case cases[] = {
      {"fill",
       [](toybox::Screen& screen, const int16_t y) {
         screen.target().fill(fui::makeRect(10, y, 40, 20), fui::Paint::solid(fui::Color::Black));
       }},
      {"text",
       [](toybox::Screen& screen, const int16_t y) {
         fui::TextStyle style;
         style.font = toybox::kUiFont;
         screen.target().text(fui::makeRect(10, y, 200, 40), "TOO HIGH", style);
       }},
      {"bitmap",
       [](toybox::Screen& screen, const int16_t y) {
         screen.target().bitmap(fui::makeRect(10, y, 32, 32), fui::bitmapFromIcon(icon_mineflag_32),
                                fui::BitmapMode::Contain, fui::Paint::solid(fui::Color::Black));
       }},
      {"stroke",
       [](toybox::Screen& screen, const int16_t y) {
         screen.target().stroke(fui::makeRect(10, y, 40, 20), fui::Paint::solid(fui::Color::Black), 2);
       }},
      {"triangle",
       [](toybox::Screen& screen, const int16_t y) {
         screen.target().triangle(fui::Point{10, y}, fui::Point{50, y}, fui::Point{30, static_cast<int16_t>(y + 20)},
                                  fui::Paint::solid(fui::Color::Black));
       }},
  };

  for (const Case& c : cases) {
    FakeTarget target;
    toybox::Interactions interactions;
    toybox::Frame frame(target, ctx, noInput, interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    fui::HeaderProps props;
    props.title = "TITLE";
    toybox::headerBand(screen, props);
    c.draw(screen, inside);

    const fui::Rect band = bandRectOf(target);
    CHECK(band.height == toybox::kHeaderHeight);
    const ChromeHit hit = chromeIntrusion(target, band);
    if (!hit.found) std::printf("FAIL the chrome probe is blind to a %s\n", c.what);
    CHECK(hit.found);
  }

  // And the same five, placed a gutter below the chrome, are NOT caught. A
  // probe that flagged everything would pass the loop above and be useless.
  for (const Case& c : cases) {
    FakeTarget target;
    toybox::Interactions interactions;
    toybox::Frame frame(target, ctx, noInput, interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    fui::HeaderProps props;
    props.title = "TITLE";
    toybox::headerBand(screen, props);
    // Well clear: the text case is measured as ink, which sits lower than its
    // box, so the box itself starting at the floor is the tightest legal case.
    c.draw(screen, static_cast<int16_t>(toybox::kChromeHeight + toybox::kGutter));

    const ChromeHit hit = chromeIntrusion(target, bandRectOf(target));
    if (hit.found) std::printf("FAIL the chrome probe flags a legal %s at the floor\n", c.what);
    CHECK(!hit.found);
  }
}

void everyBandCarriesItsRule() {
  Rendered out;
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  fui::HeaderProps props;
  props.title = "TITLE";
  toybox::headerBand(screen, props);

  // Half one: the chrome reserves every row it paints. The band's black stops
  // at kHeaderHeight and the rule is drawn kBandRuleGap below that, so the
  // first row a screen owns is kChromeHeight -- and screen.body().y says so.
  //
  // This assertion used to read `== kHeaderHeight`, on the reasoning that no
  // screen's content should move to buy the rule. That was true of the rule
  // and false of the body: it left body().y pointing at the top of a line the
  // header had already drawn, so the honest way of laying out a screen -- take
  // the body and add a gutter -- put content five pixels under the rule. The
  // Connections calendar and the Wallpapers grid both did precisely that, and
  // both are correct now without either file being touched, which is the only
  // kind of fix that survives the next twenty screens. See card #248.
  CHECK(screen.body().y == toybox::kChromeHeight);
  CHECK(screen.body().y == toybox::kHeaderHeight + toybox::kBandRuleGap + toybox::kRule);

  // Half two: a black, full-bleed rule, kBandRuleGap below the band.
  bool ruled = false;
  for (size_t i = 0; i < out.target.fills.size(); ++i) {
    const fui::Rect& r = out.target.fills[i];
    const fui::Paint& paint = out.target.fillPaints[i];
    if (paint.kind != fui::PaintKind::Solid || paint.color != fui::Color::Black) continue;
    if (r.y != toybox::kHeaderHeight + toybox::kBandRuleGap || r.height != toybox::kRule) continue;
    if (r.x == 0 && r.width == ctx.screen().width) ruled = true;
  }
  CHECK(ruled);

  // The band's own black must still reach kHeaderHeight, or the rule is not a
  // rule under a band -- it is a stripe in a gap. This is the assertion that
  // fails on the arrangement tried first, which carved the gap and rule out of
  // the header's height: that shortened the band to 70, tripped the vertical
  // clamp on the title's line box, and stopped the header looking centred
  // behind the X4 Pro's bezel.
  bool bandFull = false;
  for (size_t i = 0; i < out.target.fills.size(); ++i) {
    const fui::Rect& r = out.target.fills[i];
    if (r.y == 0 && r.height == toybox::kHeaderHeight && r.width == ctx.screen().width) bandFull = true;
  }
  CHECK(bandFull);

  // headerRule() is a no-op now. 27 call sites still name it, and if it drew
  // anything they would each paint a SECOND line down in the body.
  const size_t before = out.target.fills.size();
  toybox::headerRule(screen);
  CHECK(out.target.fills.size() == before);
}

// Yahtzee's other three screens, rendered so the chrome probe can see them.
//
// yahtzeeDiceClearTheHeader() below asks dieRect() where a die goes, which is
// the one number card #295 fixed -- and no test in this suite had ever BUILT
// any Yahtzee screen. So the app Mario named three times was, for the probe,
// four screens none of which had been looked at; buildCard is the very screen
// whose missing rule he opened and asked about. The renders are the coverage,
// and ~Rendered supplies the assertion.
void yahtzeeScreensClearTheChrome() {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};

  Rendered menu;
  {
    toybox::Frame frame(menu.target, ctx, noInput, menu.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    yzui::MenuModel model;
    model.played = 12;
    model.won = 5;
    model.best = 312;
    model.yahtzees = 2;
    model.yahtzeeFace = 4;
    yzui::buildMenu(screen, model);
  }
  CHECK(bandRectOf(menu.target).height == toybox::kHeaderHeight);

  Rendered card;
  {
    toybox::Frame frame(card.target, ctx, noInput, card.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    yzui::CardModel model;
    model.yourTurn = true;
    yzui::buildCard(screen, model);
  }
  CHECK(bandRectOf(card.target).height == toybox::kHeaderHeight);

  Rendered result;
  {
    toybox::Frame frame(result.target, ctx, noInput, result.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    yzui::ResultModel model;
    model.yourTotal = 240;
    model.theirTotal = 198;
    yzui::buildResult(screen, model);
  }
  CHECK(bandRectOf(result.target).height == toybox::kHeaderHeight);

  Rendered howTo;
  {
    toybox::Frame frame(howTo.target, ctx, noInput, howTo.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    yzui::HowToModel model;
    yzui::buildHowTo(screen, model);
  }
  CHECK(bandRectOf(howTo.target).height == toybox::kHeaderHeight);
}

void yahtzeeDiceClearTheHeader() {
  const fui::DeviceContext ctx = device();
  const fui::Rect die = yzui::dieRect(ctx, 0);

  // A full gutter below the whole chrome -- band, gap AND rule -- which is
  // what kChromeHeight names. Measuring it from kHeaderHeight instead is the
  // bug: it counts the band and forgets the line drawn under it, which is how
  // the dice came to sit five pixels beneath a rule nobody had counted. The
  // value this replaced was `kHeaderHeight + kGutter - 4`, a fudge that
  // borrowed four pixels from above the table to spend below it.
  CHECK(die.y == toybox::kChromeHeight + toybox::kGutter);
  CHECK(die.y - (toybox::kHeaderHeight + toybox::kBandRuleGap + toybox::kRule) == toybox::kGutter);

  // Every die shares the row, so none of them can be the exception.
  for (int i = 1; i < 5; ++i) CHECK(yzui::dieRect(ctx, i).y == die.y);
}

// --- the board's chrome ----------------------------------------------------

void testBoardChrome() {
  // Mid-game the status capsule is a label, not a button. It said "YOUR MOVE"
  // and a tap on it must do nothing at all.
  chessui::BoardModel playing;
  playing.status = "YOUR MOVE";
  playing.gameOver = false;
  Rendered mid;
  const fui::Rect body = [&] {
    const fui::DeviceContext ctx = device();
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(mid.target, ctx, noInput, mid.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    return chessui::buildBoardChrome(screen, playing);
  }();

  CHECK(mid.target.drew("CHESS"));
  CHECK(mid.target.drew("YOUR MOVE"));
  const int statusY = 800 - toybox::kMargin - toybox::kPillHeight / 2;
  CHECK(mid.tap(240, statusY).action == fui::NO_ACTION);

  // The body left for the board sits under the header and above the capsule.
  CHECK(body.y >= toybox::kHeaderHeight);
  CHECK(body.bottom() <= 800 - toybox::kMargin - toybox::kPillHeight);
  CHECK(body.width == 480 - 2 * toybox::kMargin);

  // Game over turns the same capsule into a button, and the whole width of it
  // responds. It did not: the old code painted the capsule full width while
  // hit-testing a narrower centred rect, so its outer thirds were dead.
  chessui::BoardModel finished;
  finished.status = "PLAY AGAIN";
  finished.gameOver = true;
  Rendered over;
  buildBoard(over, finished);
  CHECK(over.target.drew("PLAY AGAIN"));
  CHECK(over.tap(240, statusY).action == chessui::ActionPlayAgain);
  CHECK(over.tap(toybox::kMargin + 4, statusY).action == chessui::ActionPlayAgain);
  CHECK(over.tap(480 - toybox::kMargin - 4, statusY).action == chessui::ActionPlayAgain);

  // A tap on the board area is the board's business, not the chrome's.
  CHECK(over.tap(240, 400).action == fui::NO_ACTION);
}

// --- connections: a finished board ------------------------------------------

connections::Puzzle connectionsPuzzle() {
  connections::Puzzle p;
  p.id = 1;
  p.date = 20230612;
  const char* names[4] = {"WET WEATHER", "NBA TEAMS", "KEYBOARD KEYS", "PALINDROMES"};
  const char* words[4][4] = {{"HAIL", "RAIN", "SLEET", "SNOW"},
                             {"BUCKS", "HEAT", "JAZZ", "NETS"},
                             {"OPTION", "RETURN", "SHIFT", "TAB"},
                             {"KAYAK", "LEVEL", "MOM", "RACECAR"}};
  for (int g = 0; g < 4; ++g) {
    std::snprintf(p.groups[g].name, sizeof(p.groups[g].name), "%s", names[g]);
    for (int m = 0; m < 4; ++m) {
      std::snprintf(p.groups[g].members[m], sizeof(p.groups[g].members[m]), "%s", words[g][m]);
    }
  }
  return p;
}

void renderConnectionsBoard(Rendered& out, const connections::Game& game) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  connectionsui::BoardModel model;
  model.game = &game;
  model.date = game.puzzle().date;
  const connectionsui::BoardLayout layout = connectionsui::buildBoardChrome(screen, model);
  connectionsui::buildBoardTiles(screen, model, layout);
}

void testConnectionsLostBoard() {
  // Losing reveals all four groups as rows. The tiles that were never guessed
  // are still on the board as far as the core is concerned, so drawing both put
  // the answers in the four slots and the leftover words underneath them.
  connections::Game game;
  game.start(connectionsPuzzle(), 5);
  connections::Game::Save lost;
  lost.seed = 5;
  lost.mistakes = connections::kMaxMistakes;
  CHECK(game.restore(lost));
  CHECK(game.result() == connections::Result::Lost);
  CHECK(game.revealedCount() == 4);
  // The core still holds them; it is the screen's job not to draw them.
  CHECK(game.tileCount() == 16);

  Rendered screen;
  renderConnectionsBoard(screen, game);
  CHECK(screen.target.drew("WET WEATHER"));
  CHECK(screen.target.drew("PALINDROMES"));
  // No loose tile words anywhere on a finished board.
  CHECK(!screen.target.drew("HAIL"));
  CHECK(!screen.target.drew("RACECAR"));
  // And no tile is tappable once the game is over.
  CHECK(screen.tap(67, 434).action == fui::NO_ACTION);
}

void testConnectionsWonBoard() {
  connections::Game game;
  game.start(connectionsPuzzle(), 5);
  for (int g = 0; g < 4; ++g) {
    game.deselectAll();
    for (int i = 0; i < game.tileCount(); ++i) {
      if (game.tileGroup(i) == g) game.toggleTile(i);
    }
    game.submit();
  }
  CHECK(game.result() == connections::Result::Won);
  CHECK(game.tileCount() == 0);

  Rendered screen;
  renderConnectionsBoard(screen, game);
  CHECK(screen.target.drew("WET WEATHER"));
  CHECK(!screen.target.drew("HAIL"));
}

// Sixteen tiles, one size.
//
// A word too long for its tile used to be set a quarter smaller than the
// fifteen beside it, each tile sized against its own word. On a board whose
// premise is sixteen interchangeable candidates a size difference reads as
// significance that is not there, and roughly three boards in five of the
// published archive contain such a word.
//
// This target answers a flat ten pixels a character for every cut, so it cannot
// say WHICH cut a board should pick -- only the real face at draw time can, and
// that is what the simulator shots are for. What it can say is the invariant
// that regressed: whatever cut the board picks, every tile is set in it.
void testConnectionsTilesShareOneSize() {
  connections::Puzzle puzzle = connectionsPuzzle();
  // Eleven characters is 110 against the 105px a tile gives its word, so this
  // one cannot fit and the other fifteen can. Under per-tile sizing that was
  // enough to set it in a different cut.
  std::snprintf(puzzle.groups[0].members[0], sizeof(puzzle.groups[0].members[0]), "%s", "DECORATIONS");
  connections::Game game;
  game.start(puzzle, 5);
  CHECK(game.tileCount() == 16);

  Rendered screen;
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(screen.target, ctx, noInput, screen.interactions);
  toybox::Screen built(frame, toybox::themeTokens());
  connectionsui::BoardModel model;
  model.game = &game;
  model.date = game.puzzle().date;
  const connectionsui::BoardLayout layout = connectionsui::buildBoardChrome(built, model);
  // Everything after this index is the tile pass, which is the only text the
  // board sizes for itself; the chrome above speaks the fork's voice.
  const size_t chromeRuns = screen.target.texts.size();
  connectionsui::buildBoardTiles(built, model, layout);
  CHECK(screen.target.texts.size() > chromeRuns);

  const fui::FontId cut = screen.target.texts[chromeRuns].style.font;
  bool oneSize = true;
  for (size_t i = chromeRuns; i < screen.target.texts.size(); ++i) {
    if (screen.target.texts[i].style.font != cut) oneSize = false;
  }
  CHECK(oneSize);
  // And the fifteen that fit are still whole words, not casualties of the
  // sixteenth: shrinking the board must not start breaking them across lines.
  CHECK(screen.target.drew("RACECAR"));
  CHECK(screen.target.drew("OPTION"));
  CHECK(screen.target.drew("SLEET"));
}

// Every date in the fullest possible month has to be reachable.
//
// This is the test that was missing. The calendar took an interaction slot per
// playable date -- 31 of them, plus TODAY and four steppers, against a 24-slot
// buffer -- so the buffer filled partway through the month and every date from
// the 20th on was dead. It shipped in v1.2.1 and a tester found it. The board
// was covered here from the start; the calendar never was.
//
// A 31-day month starting on a Saturday is the worst case: six week rows and
// the most days that can be live at once.
// A day's mark sits below its number, never on it. The sparkle used to start
// inside the number's own line, so a solved 22 read as a star over "22" (Mario,
// in Wordle's archive, which draws this same calendar). Checked for the three
// marks a day can carry: sparkle (solved), cross (lost), ring (started).
void testCalendarMarksClearTheirDate() {
  connectionsui::CalendarDay cells[42] = {};
  for (int d = 1; d <= 30; ++d) {
    cells[d - 1].day = static_cast<uint8_t>(d);
    cells[d - 1].inArchive = true;
  }
  cells[21].played = cells[21].finished = true;                // 22: solved, sparkle
  cells[9].played = cells[9].finished = cells[9].lost = true;  // 10: lost, cross
  cells[4].played = true;                                      // 5: started, ring
  connectionsui::CalendarModel model;
  model.cells = cells;
  Rendered out;
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  const connectionsui::CalendarLayout layout = connectionsui::buildCalendar(screen, model);

  // Not merely clear: a mark two pixels under its number was clear and still
  // read as touching it (Mario, the second time). Six is the least gap asked.
  constexpr int kClearance = 6;
  const auto numberBottom = [&out](const char* label) {
    for (const auto& run : out.target.texts) {
      if (run.text == label) return run.rect.y + run.rect.height + kClearance;
    }
    return -1;
  };
  const auto cellOf = [&layout](const int index) {
    const int step = layout.cell + layout.gap;
    return fui::makeRect(layout.originX + (index % layout.cols) * step, layout.originY + (index / layout.cols) * step,
                         layout.cell, layout.cell);
  };
  const auto inside = [](const fui::Rect& r, const int x, const int y) {
    return x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height;
  };

  // Sparkle: every triangle point inside cell 22 is below its number.
  const fui::Rect c22 = cellOf(21);
  const int b22 = numberBottom("22");
  int sparklePoints = 0;
  bool sparkleClear = true;
  for (const auto& t : out.target.triangles) {
    for (const fui::Point p : {t.a, t.b, t.c}) {
      if (!inside(c22, p.x, p.y)) continue;
      ++sparklePoints;
      if (p.y < b22) sparkleClear = false;
    }
  }
  CHECK(b22 > 0 && sparklePoints > 0);
  check(sparkleClear, "a solved day's sparkle starts below its number", __LINE__);

  // Cross: both strokes of day 10's cross are below its number.
  const fui::Rect c10 = cellOf(9);
  const int b10 = numberBottom("10");
  int crossEnds = 0;
  bool crossClear = true;
  for (const auto& l : out.target.lines) {
    for (const fui::Point p : {l.a, l.b}) {
      if (!inside(c10, p.x, p.y)) continue;
      ++crossEnds;
      if (p.y < b10) crossClear = false;
    }
  }
  CHECK(b10 > 0 && crossEnds > 0);
  check(crossClear, "a lost day's cross starts below its number", __LINE__);

  // Ring: the started day's outline is below its number.
  const fui::Rect c5 = cellOf(4);
  const int b5 = numberBottom("5");
  bool ringFound = false;
  bool ringClear = true;
  for (const auto& st : out.target.strokes) {
    if (!inside(c5, st.rect.x, st.rect.y) || (st.rect.width == c5.width && st.rect.height == c5.height)) continue;
    ringFound = true;
    if (st.rect.y < b5) ringClear = false;
  }
  CHECK(b5 > 0 && ringFound);
  check(ringClear, "a started day's ring starts below its number", __LINE__);
}

void testConnectionsCalendarEveryDayIsReachable() {
  connectionsui::CalendarDay cells[42] = {};
  constexpr int kLead = 6;   // 1st falls on a Saturday
  constexpr int kDays = 31;  // the longest month
  for (int d = 1; d <= kDays; ++d) {
    cells[kLead + d - 1].day = static_cast<uint8_t>(d);
    cells[kLead + d - 1].inArchive = true;
  }
  connectionsui::CalendarModel model;
  model.cells = cells;
  model.todayCell = kLead + kDays - 1;

  Rendered out;
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  const connectionsui::CalendarLayout layout = connectionsui::buildCalendar(screen, model);

  // The whole month in one region, so a fuller month cannot push anything out.
  CHECK(!out.interactions.overflowed());
  CHECK(out.interactions.count() <= toybox::kMaxInteractions);
  CHECK(layout.valid);

  // Tap the centre of every live date and confirm it routes to that date and no
  // other. Routing, not just registration: the failure this replaces was a cell
  // that existed on screen and had no entry in the table behind it.
  const int step = layout.cell + layout.gap;
  for (int i = 0; i < 42; ++i) {
    if (cells[i].day == 0) continue;
    const int x = layout.originX + (i % layout.cols) * step + layout.cell / 2;
    const int y = layout.originY + (i / layout.cols) * step + layout.cell / 2;
    const fui::ActionEvent hit = out.tap(x, y);
    CHECK(hit.action == connectionsui::ActionCalendarDay);
    int cell = -1;
    CHECK(connectionsui::dayCellAt(layout, x, y, cell));
    CHECK(cell == i);
  }

  // Outside the block is not a date. The steppers and TODAY sit above and below
  // it, and swallowing their taps would trade one dead control for three.
  int spill = -1;
  CHECK(!connectionsui::dayCellAt(layout, layout.originX - 4, layout.originY + 4, spill));
  CHECK(!connectionsui::dayCellAt(layout, layout.originX + 4, layout.originY - 4, spill));
  CHECK(!connectionsui::dayCellAt(layout, layout.originX + layout.cols * step + 4, layout.originY + 4, spill));

  // TODAY and both steppers still answer, which is the whole risk of collapsing
  // the month into one region that sits between them.
  bool sawToday = false;
  bool sawYear = false;
  bool sawMonth = false;
  for (size_t s = 0; s < out.interactions.count(); ++s) {
    const fui::ActionId action = out.interactions.data()[s].action;
    if (action == connectionsui::ActionCalendarToday) sawToday = true;
    if (action == connectionsui::ActionCalendarYear) sawYear = true;
    if (action == connectionsui::ActionCalendarMonth) sawMonth = true;
  }
  CHECK(sawToday);
  CHECK(sawYear);
  CHECK(sawMonth);
}

// The ornament is a control, and the how-to exists.
//
// The bracketed 4x4 in the middle of the menu is the largest object on the
// screen and wears the chess board's corner brackets; it drew for a year and
// answered nothing, and a tester tapped it and reported the app as broken.
// It routes to the archive now, which is what a picture of your last sixteen
// days should open.
void testConnectionsMenuOrnamentOpensArchive() {
  connectionsui::MenuModel model;
  model.hasPuzzles = true;
  model.newestDate = 20260812;
  model.puzzleCount = 1150;
  model.played = 12;
  model.perfect = 4;
  model.streak = 3;

  Rendered out;
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  connectionsui::buildMenu(screen, model);

  CHECK(!out.interactions.overflowed());
  CHECK(out.target.drew("HOW TO PLAY"));
  CHECK(out.target.drew("LAST 16 DAYS"));

  // Dead centre of the block. Its geometry is body-relative, so this asserts
  // through the caption rather than against a hardcoded rect: whatever the
  // block's own bounds are, the middle of the screen between the stats rule and
  // the doors belongs to it.
  const FakeTarget::TextRun* caption = out.target.find("LAST 16 DAYS");
  CHECK(caption != nullptr);
  if (caption != nullptr) {
    const fui::ActionEvent hit = out.tap(ctx.width / 2, caption->rect.y - 60);
    CHECK(hit.action == connectionsui::ActionNewest);
    CHECK(hit.value == 1);  // 1 = archive, the same value the ARCHIVE row sends
  }

  // All three doors still answer. The third row was bought by shrinking the
  // ornament, so this is the assertion that catches it being bought by pushing
  // a door off the bottom instead.
  int archive = 0;
  int puzzles = 0;
  int howTo = 0;
  for (size_t i = 0; i < out.interactions.count(); ++i) {
    const fui::Interaction& it = out.interactions.data()[i];
    if (it.action != connectionsui::ActionNewest) continue;
    if (it.value == 1) ++archive;
    if (it.value == 2) ++puzzles;
    if (it.value == 3) ++howTo;
  }
  CHECK(archive == 2);  // the ARCHIVE row and the ornament
  CHECK(puzzles == 1);
  CHECK(howTo == 1);
}

void testConnectionsHowToFitsOnePage() {
  Rendered out;
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  connectionsui::buildHowTo(screen);

  CHECK(!out.interactions.overflowed());
  CHECK(out.target.drew("SIXTEEN WORDS, FOUR GROUPS"));
  // The board is the page. All sixteen words, and the taken group's name.
  CHECK(out.target.drew("WET WEATHER"));
  CHECK(out.target.drew("HAIL"));
  CHECK(out.target.drew("CERES"));
  // The two facts the picture cannot say, which the chosen variant was missing
  // until they were added: what the pips mean and what SHUFFLE does.
  CHECK(out.target.drew("wrong guesses left"));
  CHECK(out.target.drew("SHUFFLE only moves the tiles. It never changes the answer."));

  // One page means one page: nothing may be drawn below the fold. A how-to that
  // runs off the bottom is worse than none, because the part that falls off is
  // the part the reader has not read yet and there is no scrollbar to say so.
  for (const auto& run : out.target.texts) {
    CHECK(run.rect.y + run.rect.height <= ctx.height);
  }

  // Tap anywhere leaves.
  const fui::ActionEvent hit = out.tap(ctx.width / 2, ctx.height / 2);
  CHECK(hit.action == connectionsui::ActionHowTo);
}

void buildConnectionsImport(Rendered& out, const connectionsui::ImportModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  connectionsui::buildImport(screen, model);
}

// GET PUZZLES fetches a 1.3MB archive over a socket that blocks the loop for
// about a minute, and for the whole of that minute the panel holds whatever
// frame was on it when the fetch began. This screen IS the fix: the bug was
// never that the download is slow, it was that `default:` in
// ConnectionsActivity::render() sat on the same label as View::Menu, so the
// import painted the menu -- byte-identical to the frame before the tap -- and
// a person holding the device put it down believing it had crashed.
//
// So what this asserts is not that a builder exists. It is that the frame the
// user stares at for a minute answers the only question they are asking.
void testConnectionsImportSaysSomethingIsHappening() {
  // --- while it works -------------------------------------------------------
  Rendered working;
  connectionsui::ImportModel busy;
  busy.detail = "DOWNLOADING";
  buildConnectionsImport(working, busy);

  CHECK(!working.interactions.overflowed());
  // It is a different screen from the menu, and it says which screen.
  CHECK(working.target.drew("GET PUZZLES"));
  // The two sentences that turn "it has crashed" into "it is working": the
  // wait is expected, AND the stillness is expected. Either alone is half an
  // answer -- a screen that says only "please wait" still looks hung.
  CHECK(working.target.drew("THIS TAKES A MINUTE. THE SCREEN WILL SIT STILL."));
  // And what it is doing right now, in its own words.
  CHECK(working.target.drew("DOWNLOADING"));
  // The control says working rather than offering an action that cannot act.
  // See the disabled-styling rule: a control that cannot act must not look
  // like one that can.
  CHECK(working.target.drew("WORKING"));

  // NO COUNT while it works. Nothing repaints during the fetch, so a counter
  // drawn here would sit on 0 for the whole minute and read as "found
  // nothing" -- a number that lies is worse than no number. A climbing count
  // was written into this screen once and could never climb.
  CHECK(!working.target.drew("0"));

  // --- when it finishes -----------------------------------------------------
  Rendered done;
  connectionsui::ImportModel finished;
  finished.puzzles = 1140;
  finished.done = true;
  buildConnectionsImport(done, finished);
  CHECK(done.target.drew("1140"));
  CHECK(done.target.drew("PUZZLES ON THE CARD"));
  CHECK(done.target.drew("PLAY"));
  // The waiting sentence is gone the moment there is nothing to wait for.
  CHECK(!done.target.drew("THIS TAKES A MINUTE. THE SCREEN WILL SIT STILL."));

  // --- when it fails --------------------------------------------------------
  Rendered failed;
  connectionsui::ImportModel broke;
  broke.detail = "DOWNLOAD FAILED";
  broke.failed = true;
  buildConnectionsImport(failed, broke);
  CHECK(failed.target.drew("--"));
  CHECK(failed.target.drew("DOWNLOAD FAILED"));
  // A way onward that is not the hardware Back key.
  CHECK(failed.target.drew("BACK"));

  // No embedded newline anywhere, in any state. The caption used to be one
  // string with a '\n' in it, and the serif cut carries no glyph for that --
  // a glyph a face lacks draws as NOTHING, so the sentence break vanished and
  // took the space with it. This is the only place that can see it: the
  // simulator's glyph gate reports a missing glyph only at the 10px cut.
  for (const Rendered* screen : {&working, &done, &failed}) {
    for (const auto& run : screen->target.texts) {
      CHECK(run.text.find('\n') == std::string::npos);
      // And nothing is set wider than the box it was given. FakeTarget bills a
      // flat ten pixels a character, so this is the same arithmetic the target
      // used, asked of the layout rather than of the renderer's ellipsis.
      const int lines = run.style.maxLines > 0 ? run.style.maxLines : 1;
      CHECK(static_cast<int>(run.text.size()) * screen->target.charW <= run.rect.width * lines);
    }
  }
}

// --- battleship -------------------------------------------------------------

void buildBattleshipStart(Rendered& out, const bshipui::StartModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  bshipui::buildStartMenu(screen, model);
}

void buildBattleshipBoard(Rendered& out, const bshipui::BoardModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  bshipui::buildBoardChrome(screen, model);
}

void buildBattleshipPlace(Rendered& out, const bshipui::PlaceModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  bshipui::buildPlaceChrome(screen, model);
}

// The paint clock is one global counter, and every other test in this file
// runs with it at zero -- which is exactly the "nothing has been shown yet"
// state that leaves the gate open. A test that advances it therefore has to
// put it back, or it silently gates the ~600 tests that come after it.
struct PaintClockGuard {
  uint32_t saved = paintclock::counter();
  ~PaintClockGuard() { paintclock::counter() = saved; }
};

// The one this whole mechanism exists for.
//
// BattleshipScreens.cpp:160 registers the bottom capsule as
//     gameOver ? ActionPlayAgain : (canFire ? ActionFire : NO_ACTION)
// so one rect means FIRE for the whole game and becomes PLAY AGAIN the instant
// the last shot lands. FIRE is tapped dozens of times a game; the player's
// thumb lives on that pixel. The rebuild happens BEFORE displayBuffer(), which
// blocks 0.3-2s, so without a gate the capsule is already PLAY AGAIN while the
// panel still reads FIRE.
//
// This drives the real builder through that exact sequence, and it is written
// so that "the capsule is live over a frame that still says FIRE" cannot pass.
void testACapsuleThatChangedMeaningWaitsForThePanel() {
  PaintClockGuard clock;
  Rendered out;

  bshipui::BoardModel firing;
  firing.status = "FIRE";
  firing.canFire = true;
  firing.theirName = "LUIGI";

  // Mid-game: the board is built and the panel has shown it.
  buildBattleshipBoard(out, firing);
  paintclock::notePainted();

  // The capsule, in the bottom band. x=300 is inside it whether or not the
  // opponent's face has taken the left strip.
  const int capsuleY = 800 - toybox::kMargin - toybox::kPillHeight / 2;
  CHECK(out.tap(300, capsuleY).action == bshipui::ActionFire);

  // The last shot lands. The activity rebuilds and has NOT painted yet: this
  // is the window, and the panel is still showing FIRE.
  bshipui::BoardModel over = firing;
  over.canFire = false;
  over.gameOver = true;
  over.status = "PLAY AGAIN";
  buildBattleshipBoard(out, over);

  // The rect now says PLAY AGAIN in the table. A thumb already travelling to
  // FIRE must get nothing at all -- not FIRE (the game is over) and above all
  // not PLAY AGAIN (a rematch nobody asked for).
  const fui::ActionEvent duringPaint = out.tap(300, capsuleY);
  CHECK(duringPaint.action != bshipui::ActionPlayAgain);
  CHECK(duringPaint.action != bshipui::ActionFire);
  CHECK(duringPaint.action == fui::NO_ACTION);
  CHECK(!out.interactions.routable());

  // The panel catches up. From here the control is real and answers.
  paintclock::notePainted();
  CHECK(out.interactions.routable());
  CHECK(out.tap(300, capsuleY).action == bshipui::ActionPlayAgain);
}

// The other half, and the one that decides whether this fix is worth having:
// input must NOT go dead. MappedInputManager::rowTouch() reports Down after
// 90ms of contact, apps repaint to highlight the row, and then act on the
// RELEASE of that same contact. That repaint rebuilds an identical table while
// the finger is still down, so if an ordinary repaint gated the release, every
// list in the fork would highlight and then do nothing.
void testARepaintThatChangedNothingStillAnswers() {
  PaintClockGuard clock;
  Rendered out;

  bshipui::BoardModel firing;
  firing.status = "FIRE";
  firing.canFire = true;

  buildBattleshipBoard(out, firing);
  paintclock::notePainted();
  const int capsuleY = 800 - toybox::kMargin - toybox::kPillHeight / 2;
  CHECK(out.tap(300, capsuleY).action == bshipui::ActionFire);

  // Rebuilt with the same model, mid-contact, with no paint since. Same table,
  // same meaning: the release still has to land.
  buildBattleshipBoard(out, firing);
  CHECK(out.interactions.routable());
  CHECK(out.tap(300, capsuleY).action == bshipui::ActionFire);

  // And repeatedly, because a highlight can repaint several times before the
  // finger lifts. Nothing here may accumulate into a closed gate.
  for (int repaint = 0; repaint < 5; ++repaint) {
    buildBattleshipBoard(out, firing);
    CHECK(out.tap(300, capsuleY).action == bshipui::ActionFire);
  }
}

// A changed screen that is rebuilt again before it is ever painted must stay
// gated. The panel is still showing the table from two builds ago, so adopting
// the intermediate one as "shown" would reopen the gate on a frame nobody saw.
void testAnUnshownRebuildDoesNotCountAsShown() {
  PaintClockGuard clock;
  Rendered out;

  bshipui::BoardModel firing;
  firing.status = "FIRE";
  firing.canFire = true;
  buildBattleshipBoard(out, firing);
  paintclock::notePainted();
  const int capsuleY = 800 - toybox::kMargin - toybox::kPillHeight / 2;
  CHECK(out.tap(300, capsuleY).action == bshipui::ActionFire);

  bshipui::BoardModel over = firing;
  over.canFire = false;
  over.gameOver = true;
  buildBattleshipBoard(out, over);
  CHECK(!out.interactions.routable());

  // Rebuilt again, still unpainted. FIRE is what the panel shows and PLAY
  // AGAIN is what the table says; the gate stays shut.
  buildBattleshipBoard(out, over);
  CHECK(!out.interactions.routable());
  CHECK(out.tap(300, capsuleY).action == fui::NO_ACTION);

  // One paint is all it takes to open, and it opens fully.
  paintclock::notePainted();
  CHECK(out.tap(300, capsuleY).action == bshipui::ActionPlayAgain);
}

// Chess and Sea Salt share the shape through a different door: the capsule is
// NO_ACTION mid-game, so the table has no entry there at all, and at game over
// one appears. Making the action safe does not survive this window -- it is
// precisely where the two tables disagree.
void buildWin(Rendered& out, const dungeonui::WinModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  dungeonui::buildWin(screen, model);
}

// StateDisabled is not a cosmetic bit, and the digest has to know that.
//
// InteractionBuffer::findTouch skips disabled entries, so flipping
// StateDisabled changes what a tap DOES. DungeonScreens.cpp:832 registers
// NEXT with an identical rect, action, value and inputMask and flips only
// that bit on model.moreToPlay. A dead control becoming live under a
// stationary finger is the same defect as FIRE becoming PLAY AGAIN, and it
// would slip a digest that treated state as decoration.
void testAControlComingBackToLifeAlsoWaits() {
  PaintClockGuard clock;
  Rendered out;

  dungeonui::WinModel done;
  done.dungeonName = "THE CELLAR";
  done.solvedCount = 8;
  done.total = 8;
  done.moreToPlay = false;  // NEXT is registered, and disabled.

  buildWin(out, done);
  paintclock::notePainted();

  // Find NEXT by its label so this does not hard-code the footer arithmetic.
  const FakeTarget::TextRun* next = out.target.find("NEXT");
  CHECK(next != nullptr);
  if (next == nullptr) return;
  const int nextX = next->rect.x + next->rect.width / 2;
  const int nextY = next->rect.y + next->rect.height / 2;

  // Disabled: the tap finds nothing, which is the point of the state.
  CHECK(out.tap(nextX, nextY).action == fui::NO_ACTION);

  // More dungeons arrive and the same pixel comes alive, with every other
  // field of the interaction identical. Not yet painted, so not yet live.
  dungeonui::WinModel more = done;
  more.moreToPlay = true;
  buildWin(out, more);
  CHECK(!out.interactions.routable());
  CHECK(out.tap(nextX, nextY).action == fui::NO_ACTION);

  // Shown: now it answers.
  paintclock::notePainted();
  CHECK(out.tap(nextX, nextY).action == dungeonui::ActionButton);
}

// paintclock::RevealGate is the same decision UiAppHost makes, lifted out so
// it can be tested: UiAppHost needs a GfxRenderer and an Arduino and cannot be
// built here, and a restatement of its logic in a test would only ever agree
// with itself. This exercises the object the firmware actually uses.
void testTheRevealGateWaitsForOnePaintAndThenLatches() {
  PaintClockGuard clock;
  paintclock::RevealGate gate;

  // Unarmed: never in the way.
  CHECK(gate.revealed());

  // A screen entry. Built, but the panel still shows the previous screen.
  gate.arm();
  gate.markBuilt();
  CHECK(!gate.revealed());

  // A render that rebuilds several times before its single paint (which is
  // what UiListActivity does, up to 8 passes) must measure from the LAST
  // build, or the gate opens on a paint that predates the table.
  paintclock::notePainted();
  gate.markBuilt();
  CHECK(!gate.revealed());

  // One paint from any source releases it.
  paintclock::notePainted();
  CHECK(gate.revealed());

  // And it latches: a later build with no arm() must not re-close it, or an
  // ordinary repaint would start eating input.
  gate.markBuilt();
  CHECK(gate.revealed());
  CHECK(gate.revealed());

  // Only a fresh screen entry closes it again.
  gate.arm();
  gate.markBuilt();
  CHECK(!gate.revealed());
  paintclock::notePainted();
  CHECK(gate.revealed());
}

// The eight games that hit-test a board against GEOMETRY never reach route(),
// so no table digest can see their taps -- and what such a tap MEANS is not in
// the table either. MinesweeperScreens.cpp registers the FLAG capsule with an
// identical rect, action, value and inputMask and flips only StateSelected,
// which the digest ignores as paint, while that same mode bit decides whether
// a grid tap digs or flags. paintclock::SurfaceGate is the decision those apps
// make instead; this drives the object the firmware uses, not a restatement.
void testTheSurfaceGateHoldsAChangedMeaningAndPassesAnUnchangedOne() {
  PaintClockGuard clock;
  paintclock::SurfaceGate gate;

  // Before the first paint of all there is no shown frame to disagree with,
  // so nothing is gated -- the boot splash window, and every other test here.
  CHECK(gate.routable(0));
  CHECK(gate.routable(12345));

  // Minesweeper, DIG mode, on the panel.
  const uint32_t dig = 0;
  const uint32_t flag = 1;
  gate.noteBuilt(dig);
  paintclock::notePainted();
  CHECK(gate.routable(dig));

  // The FLAG capsule is tapped: flagMode flips and the board is rebuilt. The
  // panel still reads DIG for the length of the refresh, so a grid tap in this
  // window must NOT flag.
  gate.noteBuilt(flag);
  CHECK(!gate.routable(flag));

  // The refresh completes. The panel now reads FLAG and the board is live.
  paintclock::notePainted();
  CHECK(gate.routable(flag));

  // THE safety property, and the reason this is a digest rather than a
  // suppression: a repaint that changed nothing still answers. Minesweeper
  // holds a finger on a cell, requestUpdate() repaints the outline, and the
  // LIFT of that same contact is what digs. Gating it would eat the move and
  // read as a frozen device.
  gate.noteBuilt(flag);
  CHECK(gate.routable(flag));
  gate.noteBuilt(flag);
  CHECK(gate.routable(flag));

  // Back to DIG on the panel, so the next block measures from a known frame.
  paintclock::notePainted();
  gate.noteBuilt(dig);
  CHECK(!gate.routable(dig));
  paintclock::notePainted();
  CHECK(gate.routable(dig));

  // A render that rebuilds several times before its single paint must measure
  // from the frame the panel last SHOWED, not from an intermediate build the
  // user never saw. Two builds, no paint between: the gate stays shut against
  // the meaning that ends up built...
  const uint32_t pencil = 2;
  gate.noteBuilt(flag);
  gate.noteBuilt(pencil);
  CHECK(!gate.routable(pencil));
  // ...and open against the one still on the glass, which is DIG and not the
  // intermediate FLAG build. Taking the intermediate as "shown" is the bug
  // this check exists to catch.
  CHECK(gate.routable(dig));
  CHECK(!gate.routable(flag));

  paintclock::notePainted();
  CHECK(gate.routable(pencil));
}

// Several small values fold into one meaning, and they must not collide when
// they swap places: "selected e2, white to move" is not "selected d4, black to
// move".
void testMeaningsMixPositionally() {
  const uint32_t a = paintclock::mixMeaning(paintclock::mixMeaning(paintclock::kMeaningSeed, 4), 7);
  const uint32_t b = paintclock::mixMeaning(paintclock::mixMeaning(paintclock::kMeaningSeed, 7), 4);
  CHECK(a != b);
  const uint32_t again = paintclock::mixMeaning(paintclock::mixMeaning(paintclock::kMeaningSeed, 4), 7);
  CHECK(a == again);
}

// OptionPopup and KeyboardEntryActivity hold their own buffers at their own
// capacities (17 and 48) and opt into the SDK's double-buffered publish cycle,
// which the 24-slot toybox screens do not. beginBuild() therefore has to
// digest the PUBLISHED generation: by the time a publishing caller builds,
// building_ has already flipped and data() is a rebuild from two generations
// ago, which would be compared against as though the panel had shown it.
void testAPublishingBufferDigestsWhatThePanelIsShowing() {
  PaintClockGuard clock;
  paintclock::RevealedInteractions<17> iact;
  freeink::ui::InteractionBuffer<17>& raw = iact;

  const auto slot = [](const freeink::ui::ActionId action, const int16_t value) {
    freeink::ui::Interaction hit{};
    hit.rect = fui::Rect{0, 0, 100, 40};
    hit.action = action;
    hit.value = value;
    hit.inputMask = fui::InputTouch;
    return hit;
  };
  const auto tap = [&iact]() {
    fui::InputSnapshot in{};
    in.touchReleased = true;
    in.touchX = 10;
    in.touchY = 10;
    return iact.routePublished(in);
  };

  // A popup is shown and the panel catches up.
  iact.beginBuild();
  iact.beginPublishCycle();
  raw.clear();
  raw.addInteraction(slot(1, 3));
  iact.publish();
  paintclock::notePainted();
  CHECK(iact.publishedRoutable());
  CHECK(tap().value == 3);

  // A second popup replaces it on the same object. Published, not yet painted:
  // a finger resting where the first popup's row was must not select the
  // second popup's row under it.
  iact.beginBuild();
  iact.beginPublishCycle();
  raw.clear();
  raw.addInteraction(slot(1, 9));
  iact.publish();
  CHECK(!iact.publishedRoutable());
  CHECK(!tap());

  paintclock::notePainted();
  CHECK(iact.publishedRoutable());
  CHECK(tap().value == 9);

  // The touch-down highlight repaint: same options, only StateFocused moves,
  // which the digest ignores. It must still answer, or every popup would
  // highlight a row and then do nothing.
  iact.beginBuild();
  iact.beginPublishCycle();
  raw.clear();
  freeink::ui::Interaction focused = slot(1, 9);
  focused.state = fui::StateFocused;
  raw.addInteraction(focused);
  iact.publish();
  CHECK(iact.publishedRoutable());
  CHECK(tap().value == 9);
}

// beginBuild() digests the PUBLISHED generation, not the one being built into.
// The two are the same array for a caller that never publishes, and for one
// that calls beginBuild() before beginPublishCycle() (which is what
// OptionPopup does). They diverge for a caller that flips generations FIRST,
// and then data() is the table from two generations ago -- compared against as
// though the panel had shown it. This drives that order deliberately, because
// nothing else in the suite can tell the two apart.
void testBeginBuildDigestsThePublishedGenerationNotTheBuildingOne() {
  PaintClockGuard clock;
  paintclock::RevealedInteractions<17> iact;
  freeink::ui::InteractionBuffer<17>& raw = iact;

  const auto put = [&raw](const int16_t value) {
    freeink::ui::Interaction hit{};
    hit.rect = fui::Rect{0, 0, 100, 40};
    hit.action = 1;
    hit.value = value;
    hit.inputMask = fui::InputTouch;
    raw.clear();
    raw.addInteraction(hit);
  };

  // Generation 1 ends up holding table A, generation 0 holding table B, and B
  // is what the panel is showing.
  iact.beginBuild();
  iact.beginPublishCycle();
  put(1);
  iact.publish();
  paintclock::notePainted();

  iact.beginBuild();
  iact.beginPublishCycle();
  put(2);
  iact.publish();
  paintclock::notePainted();
  CHECK(iact.publishedRoutable());

  // Now the order that matters: flip generations FIRST, so data() is the stale
  // A from two renders ago while publishedData() is still the B on the glass.
  iact.beginPublishCycle();
  iact.beginBuild();
  put(1);
  iact.publish();

  // The panel shows B and the table is A, so this tap must be held. Digesting
  // data() instead would have adopted the stale A as "shown", found the new
  // table identical to it, and let the tap straight through.
  CHECK(!iact.publishedRoutable());
  paintclock::notePainted();
  CHECK(iact.publishedRoutable());
}

// OptionPopup's real render sequence, through the SDK component it actually
// calls. The hand-built test above proves the gate; this proves the thing a
// hand-built table cannot -- that the touch-down HIGHLIGHT repaint produces a
// byte-identical table. Get that wrong and every popup in the firmware lights
// a row up and then refuses it, which is the frozen-device failure this whole
// mechanism is shaped around, and no assertion on the gate alone would notice.
void testAnOptionPopupHighlightRepaintStillAnswers() {
  PaintClockGuard clock;
  FakeTarget target;
  paintclock::RevealedInteractions<17> interactions;

  static const char* const kLabels[3] = {"ONE", "TWO", "THREE"};

  // Mirrors OptionPopup::render(): beginBuild() before the publish cycle, the
  // chrome guard rect first, the dialog after, publish() last.
  const auto build = [&](const int selectedIndex, const uint8_t count) {
    const fui::DeviceContext ctx = device();
    const fui::InputSnapshot noInput{};
    interactions.beginBuild();
    interactions.beginPublishCycle();
    fui::Frame<17> frame(target, ctx, noInput, interactions);

    fui::DialogOption options[3];
    for (uint8_t i = 0; i < count; ++i) {
      options[i].label = kLabels[i];
      options[i].action = 1;
      options[i].value = static_cast<int16_t>(i);
      options[i].state = (i == selectedIndex) ? fui::StateFocused : fui::StateNormal;
    }

    fui::OptionDialogProps props;
    props.title = "PICK";
    props.options = options;
    props.optionCount = count;
    props.verticalOptions = true;
    props.inputMask = fui::InputTouch;
    props.buttonHeight = 40;

    const fui::Rect dialog = fui::centeredRect(ctx.screen(), fui::Size{300, 300});
    frame.hit(dialog, 2, 0, fui::InputTouch);
    fui::optionDialog(frame, dialog, props);
    interactions.publish();
  };

  build(0, 3);
  paintclock::notePainted();
  CHECK(interactions.publishedRoutable());
  const size_t slots = interactions.publishedCount();
  CHECK(slots > 1);  // the guard plus at least one option, or this proves nothing

  // The highlight moving is the ONLY change. optionDialog derives each option
  // rect from geometry and the state only reaches Interaction::state, which the
  // digest reads for StateDisabled and nothing else -- so the release of the
  // contact that caused this repaint must still route.
  build(1, 3);
  CHECK(interactions.publishedRoutable());
  CHECK(interactions.publishedCount() == slots);
  build(2, 3);
  CHECK(interactions.publishedRoutable());

  // A different popup on the same object is a different table, and waits.
  build(0, 2);
  CHECK(!interactions.publishedRoutable());
  paintclock::notePainted();
  CHECK(interactions.publishedRoutable());
}

void testACapsuleThatWasDeadMidGameAlsoWaits() {
  PaintClockGuard clock;
  Rendered out;

  chessui::BoardModel playing;
  playing.status = "THEIR MOVE";
  playing.gameOver = false;
  buildBoard(out, playing);
  paintclock::notePainted();

  const int capsuleY = 800 - toybox::kMargin - toybox::kPillHeight / 2;
  CHECK(out.tap(300, capsuleY).action == fui::NO_ACTION);

  chessui::BoardModel finished = playing;
  finished.gameOver = true;
  finished.status = "CHECKMATE";
  buildBoard(out, finished);
  CHECK(!out.interactions.routable());
  CHECK(out.tap(300, capsuleY).action != chessui::ActionPlayAgain);

  paintclock::notePainted();
  CHECK(out.tap(300, capsuleY).action == chessui::ActionPlayAgain);
}

void testBattleshipStartMenu() {
  // A row that would do nothing is not drawn, exactly as in chess: with no
  // saved game there is nothing to continue, so the first row is NEW GAME.
  bshipui::StartModel fresh;
  fresh.played = 0;
  CHECK(bshipui::startRows(fresh) == 2);
  CHECK(bshipui::startRowAt(fresh, 0) == bshipui::StartRow::NewGame);
  CHECK(bshipui::startRowAt(fresh, 1) == bshipui::StartRow::PlayNearby);
  // Out of range clamps rather than reading past the end.
  CHECK(bshipui::startRowAt(fresh, 9) == bshipui::StartRow::PlayNearby);
  CHECK(bshipui::startRowAt(fresh, -1) == bshipui::StartRow::NewGame);

  bshipui::StartModel saved;
  saved.hasSavedGame = true;
  saved.played = 12;
  saved.won = 7;
  saved.streak = 3;
  CHECK(bshipui::startRows(saved) == 3);
  CHECK(bshipui::startRowAt(saved, 0) == bshipui::StartRow::Continue);

  Rendered out;
  buildBattleshipStart(out, saved);
  CHECK(out.target.drew("BATTLESHIP"));
  CHECK(out.target.drew("CONTINUE"));
  // No receipt beside the word: how the game stands is drawn in the slot this
  // builder returns, in the same marks the board uses.
  CHECK(!out.target.drew("14 SHOTS, 2 SUNK"));
  CHECK(out.target.drew("PLAY NEARBY"));
  // The record is one line, not three rows.
  CHECK(out.target.drew("12 PLAYED   7 WON   STREAK 3"));

  const FakeTarget::TextRun* nearby = out.target.find("PLAY NEARBY");
  CHECK(nearby != nullptr);
  if (nearby != nullptr) {
    const fui::ActionEvent event =
        out.tap(nearby->rect.x + nearby->rect.width / 2, nearby->rect.y + nearby->rect.height / 2);
    CHECK(event.action == bshipui::ActionStartRow);
    CHECK(bshipui::startRowAt(saved, event.value) == bshipui::StartRow::PlayNearby);
  }
}

void testBattleshipCapsuleIsOnlyATriggerWhenItSaysSo() {
  // The capsule does three jobs and the hit table has to agree with the label
  // every time. Chess shipped a PLAY AGAIN that was dead on its edges; these
  // assertions are that bug pinned for this app.
  Rendered reporting;
  bshipui::BoardModel model;
  model.status = "MARIO FIRED AT C4";
  buildBattleshipBoard(reporting, model);
  const FakeTarget::TextRun* label = reporting.target.find("MARIO FIRED AT C4");
  CHECK(label != nullptr);
  if (label != nullptr) {
    const fui::ActionEvent event =
        reporting.tap(label->rect.x + label->rect.width / 2, label->rect.y + label->rect.height / 2);
    CHECK(event.action == fui::NO_ACTION);
  }

  Rendered armed;
  bshipui::BoardModel aiming;
  aiming.status = "FIRE AT C4";
  aiming.canFire = true;
  buildBattleshipBoard(armed, aiming);
  const FakeTarget::TextRun* fire = armed.target.find("FIRE AT C4");
  CHECK(fire != nullptr);
  if (fire != nullptr) {
    CHECK(armed.tap(fire->rect.x + fire->rect.width / 2, fire->rect.y + fire->rect.height / 2).action ==
          bshipui::ActionFire);
    // Both edges, because a capsule painted wider than it hit-tests is exactly
    // how this went wrong before.
    CHECK(armed.tap(fire->rect.x + 2, fire->rect.y + fire->rect.height / 2).action == bshipui::ActionFire);
    CHECK(armed.tap(fire->rect.right() - 2, fire->rect.y + fire->rect.height / 2).action == bshipui::ActionFire);
  }

  Rendered finished;
  bshipui::BoardModel over;
  over.status = "PLAY AGAIN";
  over.gameOver = true;
  buildBattleshipBoard(finished, over);
  const FakeTarget::TextRun* again = finished.target.find("PLAY AGAIN");
  CHECK(again != nullptr);
  if (again != nullptr) {
    CHECK(finished.tap(again->rect.x + again->rect.width / 2, again->rect.y + again->rect.height / 2).action ==
          bshipui::ActionPlayAgain);
  }
}

// #243: the waiting capsule ("TAP A TARGET") must not draw the disabled-button
// dither. That style knocks white text out of a DarkGray dither, and on the
// panel a dither is a sparse pattern of black pixels: low-contrast to read and,
// being sparse, exactly what a partial refresh leaves residue from -- so the one
// control on the opening screen you most need to read was the one that ghosted.
// It is a status line, not a disabled control, so it keeps the solid capsule
// chess's inert status already uses, told apart from the armed FIRE by its label
// alone. The ghosting itself is analog and no host test can see it; the dither
// that causes it is what this pins, and it goes red on the borrowed style.
void testBattleshipWaitingCapsuleIsNotDithered() {
  Rendered out;
  bshipui::BoardModel waiting;  // not gameOver, not canFire: only reporting
  waiting.status = "TAP A TARGET";
  buildBattleshipBoard(out, waiting);

  const FakeTarget::TextRun* label = out.target.find("TAP A TARGET");
  CHECK(label != nullptr);
  if (label == nullptr) return;

  // The ground the label sits on, found by the label rather than by arithmetic
  // on the band. Later fills draw over earlier ones, so the last fill covering
  // the label's centre is the capsule's own ground.
  const int16_t cx = static_cast<int16_t>(label->rect.x + label->rect.width / 2);
  const int16_t cy = static_cast<int16_t>(label->rect.y + label->rect.height / 2);
  bool found = false;
  fui::Paint ground{};
  for (size_t i = 0; i < out.target.fills.size(); ++i) {
    const fui::Rect r = out.target.fills[i];
    if (cx < r.x || cx >= r.right() || cy < r.y || cy >= r.bottom()) continue;
    ground = out.target.fillPaints[i];
    found = true;
  }
  CHECK(found);
  // Names the bug (the borrowed disabled dither) rather than the fix.
  CHECK(!(ground.kind == fui::PaintKind::Dither && ground.color == fui::Color::DarkGray));
  // And positively: the capsule draws solid, like FIRE and like chess's inert
  // status. Reinstate disabledButtonStyles() here and both checks go red.
  CHECK(ground.kind == fui::PaintKind::Solid);
}

void testBattleshipPlacementControls() {
  Rendered out;
  bshipui::PlaceModel model;
  model.status = "TAP A SHIP TO MOVE IT";
  buildBattleshipPlace(out, model);
  // "PLACE YOUR FLEET" came out of the band as "PLACE YOUR FLEE" on the device:
  // the display cut is wide and the header does not shrink to fit.
  CHECK(out.target.drew("YOUR FLEET"));
  CHECK(out.target.drew("TAP A SHIP TO MOVE IT"));
  CHECK(out.target.drew("SHUFFLE"));
  CHECK(out.target.drew("READY"));

  const FakeTarget::TextRun* shuffle = out.target.find("SHUFFLE");
  const FakeTarget::TextRun* ready = out.target.find("READY");
  CHECK(shuffle != nullptr && ready != nullptr);
  if (shuffle != nullptr && ready != nullptr) {
    // Two controls side by side, so the risk is one swallowing the other's
    // half of the footer. Each is checked at both its edges.
    CHECK(out.tap(shuffle->rect.x + 2, shuffle->rect.y + shuffle->rect.height / 2).action == bshipui::ActionShuffle);
    CHECK(out.tap(shuffle->rect.right() - 2, shuffle->rect.y + shuffle->rect.height / 2).action ==
          bshipui::ActionShuffle);
    CHECK(out.tap(ready->rect.x + 2, ready->rect.y + ready->rect.height / 2).action == bshipui::ActionReady);
    CHECK(out.tap(ready->rect.right() - 2, ready->rect.y + ready->rect.height / 2).action == bshipui::ActionReady);
    CHECK(shuffle->rect.right() < ready->rect.x);
  }

  // Waiting for the other device: the buttons stay where they are and stop
  // working, rather than vanishing and moving the grid.
  Rendered waiting;
  bshipui::PlaceModel sent;
  sent.status = "WAITING FOR MARIO";
  sent.canEdit = false;
  buildBattleshipPlace(waiting, sent);
  CHECK(waiting.target.drew("SHUFFLE"));
  CHECK(waiting.target.drew("READY"));
  const FakeTarget::TextRun* inert = waiting.target.find("READY");
  CHECK(inert != nullptr);
  if (inert != nullptr) {
    CHECK(waiting.tap(inert->rect.x + inert->rect.width / 2, inert->rect.y + inert->rect.height / 2).action ==
          fui::NO_ACTION);
  }
}

// --- a shelf folder --------------------------------------------------------

void buildShelf(Rendered& out, const shelfui::MenuModel& model) {
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, device(), noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  shelfui::buildMenu(screen, model);
}

void testShelfFolderDrawsItsOwnNameAndRows() {
  fui::ListItem items[4] = {};
  const char* titles[4] = {"CHESS", "BATTLESHIP", "CONNECTIONS", "SOLITAIRE"};
  for (int i = 0; i < 4; ++i) {
    items[i].label = titles[i];
    items[i].actionValue = static_cast<int16_t>(i);
  }

  shelfui::MenuModel model;
  // One builder draws every folder, so the title is data, not a literal. If it
  // were hardcoded again the APPS folder would call itself GAMES.
  model.title = "GAMES";
  model.items = items;
  model.count = 4;
  model.playerName = "SPIKY GRIM BEARD";

  Rendered menu;
  buildShelf(menu, model);
  CHECK(menu.target.drew("GAMES"));
  CHECK(menu.target.drew("CHESS"));
  CHECK(menu.target.drew("SOLITAIRE"));
  CHECK(menu.target.drew("SPIKY GRIM BEARD"));
  CHECK(!menu.interactions.overflowed());

  const int firstRowY = toybox::kHeaderHeight + toybox::kGutter * 3 + toybox::kRowHeight / 2;
  const fui::ActionEvent first = menu.tap(240, firstRowY);
  CHECK(first.action == shelfui::ActionOpen);
  CHECK(first.value == 0);

  // The same builder, a different folder. Asserting the name changed is the
  // only thing standing between one builder and a hardcoded header.
  shelfui::MenuModel apps = model;
  apps.title = "APPS";
  Rendered other;
  buildShelf(other, apps);
  CHECK(other.target.drew("APPS"));
  CHECK(!other.target.drew("GAMES"));
}

// A folder with more rows than fit, which is every GAMES folder from the tenth
// game onward.
//
// The row icons are drawn by this fork rather than by the list component, so
// they carry their own idea of where a row is, and it used to be the absolute
// item index. That is the same thing as the row only while nothing scrolls. At
// ten items the tenth icon painted below the band in black, on top of the black
// player footer; once scrolled, every icon sat a row away from its label. The
// three shelf tests that already existed all used lists short enough to fit, so
// none of them could see it.
//
// Asserted as "each visible label has its own icon on its own row" rather than
// as a count, because the count was right the whole time the positions were
// wrong. A distinct icon per row is what makes an off-by-N detectable at all.
//
// Driven at both pages, because they fail differently and an earlier draft of
// this test only had the second. On page one the rows past the fold must simply
// not be drawn, which is the tenth-icon-on-the-footer case. On page two the
// drawn ones must have moved up with their labels.
void checkShelfIconsSitOnTheirRows(const int page) {
  constexpr int kCount = 12;
  const freeink::Icon* const palette[kCount] = {&icon_chess_32,     &icon_battleship_32, &icon_connections_32,
                                                &icon_solitaire_32, &icon_nearby_32,     &icon_games_32,
                                                &icon_apps_32,      &icon_hackernews_32, &icon_unreadable_32,
                                                &icon_study_32,     &icon_dungeon_32,    &icon_insider_32};

  fui::ListItem items[kCount] = {};
  char labels[kCount][8] = {};
  for (int i = 0; i < kCount; ++i) {
    std::snprintf(labels[i], sizeof(labels[i]), "GAME%02d", i);
    items[i].label = labels[i];
    items[i].actionValue = static_cast<int16_t>(i);
  }

  const fui::ThemeTokens tokens = toybox::themeTokens();
  const shelfui::Paging paging = shelfui::pagingFor(device(), tokens, true, kCount);
  // The list has to overflow one page or neither case under test exists.
  CHECK(paging.pageCount > 1);
  const fui::Rect band = shelfui::listBand(device(), true, true);

  shelfui::MenuModel model;
  model.title = "GAMES";
  model.playerName = "SPIKY GRIM BEARD";
  model.page = page;
  model.pageCount = paging.pageCount;

  // The screen is handed one page, sliced, exactly as the activity hands it one.
  // The last page is short, so this is not always rowsPerPage.
  const int first = page * paging.rowsPerPage;
  const int onThisPage = kCount - first < paging.rowsPerPage ? kCount - first : paging.rowsPerPage;
  model.items = items + first;
  model.icons = palette + first;
  model.count = onThisPage;

  Rendered menu;
  buildShelf(menu, model);

  // Tight, because half a row was not. This read `tokens.rowHeight / 2` (31px)
  // on the reasoning that an icon one row out of place is a whole row away --
  // true of a clean off-by-one, and false of the drift that actually happened.
  // v1.13.4 moved each icon 4px further down than the last, so the eighth was a
  // full row out while the first was 3px out, and the average stayed under 31.
  // The suite was green on the screen in qa-artifacts/games-broken.png.
  //
  // An icon and its label are centred on the same row, so their midpoints agree
  // to within text metrics alone. Anything larger is a grid disagreement, which
  // is the whole class of bug this test exists for.
  const int tolerance = 8;
  int paired = 0;
  for (int i = 0; i < kCount; ++i) {
    const fui::Rect* icon = nullptr;
    for (const auto& blit : menu.target.blits) {
      if (blit.data == palette[i]->bits) {
        icon = &blit.rect;
        break;
      }
    }
    const fui::Rect* label = nullptr;
    for (const auto& run : menu.target.texts) {
      if (run.text == labels[i]) {
        label = &run.rect;
        break;
      }
    }

    // Scrolled off the top, or below the fold. The icon must be gone too: this
    // is the half that used to paint onto the player footer.
    if (label == nullptr) {
      CHECK(icon == nullptr);
      continue;
    }

    // Guarded rather than asserted-and-continued: a missing icon here used to
    // segfault the rest of the loop, which is a worse failure report than the
    // one line that is actually wrong.
    CHECK(icon != nullptr);
    if (icon == nullptr) continue;

    CHECK(icon->y >= band.y);
    CHECK(icon->y + icon->height <= band.y + band.height);
    const int iconMid = icon->y + icon->height / 2;
    const int labelMid = label->y + label->height / 2;
    CHECK(iconMid >= labelMid - tolerance && iconMid <= labelMid + tolerance);
    ++paired;
  }

  CHECK(paired == onThisPage);
}

// No row of a shelf folder is ever marked.
//
// The X4 Pro has two physical keys, both of which PAGE, and `frontButtonConfirm`
// resolves to an unassigned pin -- so an inverted row is a cursor that nothing
// can move and nothing can act on. It shipped as a landmark explaining why a
// restored folder did not open on page one, and it was read as a cursor
// instead: the row it marked was the last app opened, so APPS wore a permanent
// highlight on whichever app was used most.
//
// Asserted as ink rather than as a field so it survives the field: a selected
// row draws its label paper-on-black, so every label being ink is the property
// that actually matters, whatever the model grows later. The icons are checked
// the same way, because they are drawn by this fork rather than by the list
// component and used to invert on their own.
void testShelfFolderMarksNoRow() {
  constexpr int kCount = 5;
  const freeink::Icon* const palette[kCount] = {&icon_study_32, &icon_hackernews_32, &icon_xkcd_32, &icon_games_32,
                                                &icon_apps_32};
  const char* titles[kCount] = {"STUDY", "HACKER NEWS", "XKCD", "WALLPAPERS", "INSTAPAPER"};
  fui::ListItem items[kCount] = {};
  for (int i = 0; i < kCount; ++i) {
    items[i].label = titles[i];
    items[i].actionValue = static_cast<int16_t>(i);
  }

  shelfui::MenuModel model;
  model.title = "APPS";
  model.items = items;
  model.icons = palette;
  model.count = kCount;

  Rendered menu;
  buildShelf(menu, model);

  // Every row label present, and every one of them ink. White here would be a
  // row drawn inverted, which is the mark under test.
  int checked = 0;
  for (int i = 0; i < kCount; ++i) {
    const FakeTarget::TextRun* row = menu.target.find(titles[i]);
    CHECK(row != nullptr);
    if (row == nullptr) continue;
    CHECK(row->color == fui::Color::Black);
    ++checked;
  }
  CHECK(checked == kCount);

  // And the icons, which invert separately from the label.
  for (int i = 0; i < kCount; ++i) {
    for (const auto& blit : menu.target.blits) {
      if (blit.data == palette[i]->bits) CHECK(blit.color == fui::Color::Black);
    }
  }
}

// --- the chooser ------------------------------------------------------------
//
// The corner chip, the boxes it puts on the rows, and the empty folder that a
// person who hides everything lands in. What is being defended here is not that
// the mode works: it is that entering it does not move the list. Every page of
// every folder draws its rows at the same eight screen positions, so a list
// that shifted under a mode switch is indistinguishable from one that did not
// until something opens -- which on this screen has already cost one cold
// tester the wrong game (docs/shelf.md).

// The same artwork, by its BYTES rather than by its address. ToyboxIcons.h
// declares every icon `static const`, so the copy the screen builder blits is a
// different object from the copy this test can name -- one per translation
// unit. An icon the test hands IN through the model compares by pointer; one
// the builder reaches for itself, like this tick, cannot.
bool sameIcon(const uint8_t* drawn, const freeink::Icon& icon) {
  if (drawn == nullptr) return false;
  const size_t bytes = static_cast<size_t>((icon.w + 7) / 8) * icon.h;
  return std::memcmp(drawn, icon.bits, bytes) == 0;
}

// One folder's worth of rows, for the tests below: enough to page, with the
// player bar GAMES carries.
struct ChooserFixture {
  static constexpr int kCount = 12;
  char labels[kCount][8] = {};
  fui::ListItem items[kCount] = {};
  bool checks[kCount] = {};
  const freeink::Icon* icons[kCount] = {};

  ChooserFixture() {
    for (int i = 0; i < kCount; ++i) {
      std::snprintf(labels[i], sizeof(labels[i]), "GAME%02d", i);
      items[i].label = labels[i];
      items[i].actionValue = static_cast<int16_t>(i);
      checks[i] = true;
      icons[i] = &icon_chess_32;
    }
  }

  shelfui::MenuModel page(const int first, const int onThisPage, const bool choosing) {
    shelfui::MenuModel model;
    model.title = "GAMES";
    model.items = items + first;
    model.icons = icons + first;
    model.count = onThisPage;
    model.checks = choosing ? checks + first : nullptr;
    // Set in BOTH modes: the name is a fact about the folder, and the screen
    // decides what goes in the band it buys -- the player bar while browsing,
    // the chooser's caption while choosing. A model that dropped the name while
    // choosing would drop the band with it and reflow the list.
    model.playerName = "SPIKY GRIM BEARD";
    return model;
  }
};

void testTheHeaderBandOpensAndClosesTheChooser() {
  ChooserFixture fixture;

  // Browsing: no button anywhere. The band is the way in and the folder's mark
  // is what sits in it, which is the whole of Mario's redirection -- a
  // permanent EDIT chip was the first design and it shouted on every visit for
  // a thing done once.
  Rendered browsing;
  shelfui::MenuModel model = fixture.page(0, 6, false);
  model.mark = &icon_games_32;
  buildShelf(browsing, model);
  CHECK(!browsing.target.drew(shelfui::kDoneChip));
  CHECK(!browsing.target.drew("EDIT"));

  bool drewTheMark = false;
  for (const auto& blit : browsing.target.blits) {
    if (blit.data != icon_games_32.bits) continue;
    drewTheMark = true;
    // On the band, in the corner, and in PAPER: the band is solid black and a
    // mark drawn in ink there is not there at all.
    CHECK(blit.rect.y < toybox::kHeaderHeight);
    CHECK(blit.rect.right() > 480 - 60);
    CHECK(blit.color == fui::Color::White);
  }
  CHECK(drewTheMark);

  // The band answers a tap on the mark, on the title, and in the empty middle:
  // a 32px glyph is under half a thumb, so the target is the strip.
  CHECK(browsing.tap(456, 40).action == shelfui::ActionChoose);
  CHECK(browsing.tap(60, 40).action == shelfui::ActionChoose);
  CHECK(browsing.tap(240, 40).action == shelfui::ActionChoose);

  // Choosing: the corner becomes the way OUT, because a mode whose exit is
  // invisible is a trap. Same action, so the band still closes it too.
  Rendered choosing;
  shelfui::MenuModel chooser = fixture.page(0, 6, true);
  chooser.mark = &icon_games_32;
  buildShelf(choosing, chooser);
  CHECK(choosing.target.drew(shelfui::kDoneChip));
  bool markWhileChoosing = false;
  for (const auto& blit : choosing.target.blits) {
    if (blit.data == icon_games_32.bits) markWhileChoosing = true;
  }
  CHECK(!markWhileChoosing);

  const FakeTarget::TextRun* done = choosing.target.find(shelfui::kDoneChip);
  CHECK(done != nullptr);
  if (done != nullptr) {
    CHECK(choosing.tap(done->rect.x + done->rect.width / 2, done->rect.y + done->rect.height / 2).action ==
          shelfui::ActionChoose);
  }
  CHECK(choosing.tap(60, 40).action == shelfui::ActionChoose);
}

// The page counter shares the right-hand end of the band with whatever is in the
// corner -- the folder's mark while browsing, DONE while choosing, and they are
// not the same width. It used to be placed by hand at a hardcoded offset, which
// is fine for exactly one of those two and wrong for the other.
void testThePageCounterClearsTheCorner() {
  ChooserFixture fixture;
  for (const bool choosing : {false, true}) {
    Rendered menu;
    shelfui::MenuModel model = fixture.page(0, 6, choosing);
    model.mark = &icon_games_32;
    model.page = 1;
    model.pageCount = 3;
    buildShelf(menu, model);

    const FakeTarget::TextRun* counter = menu.target.find("2/3");
    CHECK(counter != nullptr);
    if (counter == nullptr) continue;
    // Paper: the band is solid black, and a label left at the token's default
    // colour is painted black on black and simply is not there.
    CHECK(counter->color == fui::Color::White);
    if (choosing) {
      const FakeTarget::TextRun* chip = menu.target.find(shelfui::kDoneChip);
      CHECK(chip != nullptr);
      if (chip != nullptr) CHECK(counter->rect.right() <= chip->rect.x);
      continue;
    }
    // Browsing, the corner holds the folder's mark instead, and the counter has
    // to clear THAT -- which is what header.rightReserve buys.
    for (const auto& blit : menu.target.blits) {
      if (blit.data != icon_games_32.bits) continue;
      CHECK(counter->rect.right() <= blit.rect.x);
      // And sit on the same line as it. Both are centred on their own INK in
      // the visible band, which is the rule that makes them agree; the header
      // component's rightLabel slot bottom-aligns to the TITLE's line box
      // instead, and a display cut's line box runs well below its glyphs, so
      // the counter landed under the baseline and read as dropped.
      const int16_t counterInkCentre =
          static_cast<int16_t>(counter->rect.y + toybox::kUiCut.ascender - toybox::kUiCut.inkHeight / 2);
      const int16_t markCentre = static_cast<int16_t>(blit.rect.y + blit.rect.height / 2);
      CHECK(std::abs(counterInkCentre - markCentre) <= 2);
    }
  }
}

// Entering the chooser must not reflow the list. This is the property the whole
// mode is arranged around, and it is asserted where it can actually fail: the
// same folder rendered both ways, with every label required to land on the same
// pixel row.
//
// The first version of this test compared pagingFor() against itself -- both
// arguments reduced to the same bool -- and would have passed against an
// implementation that reflowed. What follows goes through the builder.
void checkTheChooserKeepsTheRowsWhereTheyWere(const bool showsDeviceName) {
  ChooserFixture fixture;
  const int first = 0;
  const int onThisPage = 6;

  Rendered browsing;
  shelfui::MenuModel a = fixture.page(first, onThisPage, false);
  a.playerName = showsDeviceName ? "SPIKY GRIM BEARD" : nullptr;
  buildShelf(browsing, a);

  Rendered choosing;
  shelfui::MenuModel b = fixture.page(first, onThisPage, true);
  b.playerName = showsDeviceName ? "SPIKY GRIM BEARD" : nullptr;
  buildShelf(choosing, b);

  int compared = 0;
  for (int i = 0; i < onThisPage; ++i) {
    const FakeTarget::TextRun* before = browsing.target.find(fixture.labels[first + i]);
    const FakeTarget::TextRun* after = choosing.target.find(fixture.labels[first + i]);
    CHECK(before != nullptr);
    CHECK(after != nullptr);
    if (before == nullptr || after == nullptr) continue;
    // The label moves RIGHT by the box's gutter, and must not move DOWN at all.
    CHECK(before->rect.y == after->rect.y);
    CHECK(after->rect.x > before->rect.x);
    ++compared;
  }
  CHECK(compared == onThisPage);

  // And a FULL page, both ways, because that is where a band the mode took for
  // itself would actually show: the activity hands the builder as many rows as
  // pagingFor promised, and a builder that then reserved a strip of its own
  // would drop the last one -- no crash, no log, just a game that is not on the
  // page the counter says it is on.
  const fui::ThemeTokens tokens = toybox::themeTokens();
  const shelfui::Paging paging = shelfui::pagingFor(device(), tokens, showsDeviceName, 40);
  CHECK(paging.rowsPerPage > 0);
  CHECK(paging.pageCount > 1);

  std::vector<std::string> labels(static_cast<size_t>(paging.rowsPerPage));
  std::vector<fui::ListItem> full(static_cast<size_t>(paging.rowsPerPage));
  std::vector<bool> shown(static_cast<size_t>(paging.rowsPerPage), true);
  std::vector<char> flags(static_cast<size_t>(paging.rowsPerPage), 1);
  for (int i = 0; i < paging.rowsPerPage; ++i) {
    labels[static_cast<size_t>(i)] = "FULL" + std::to_string(i);
    full[static_cast<size_t>(i)].label = labels[static_cast<size_t>(i)].c_str();
    full[static_cast<size_t>(i)].actionValue = static_cast<int16_t>(i);
  }

  for (const bool choosingNow : {false, true}) {
    Rendered page;
    shelfui::MenuModel model;
    model.title = "GAMES";
    model.items = full.data();
    model.count = paging.rowsPerPage;
    model.checks = choosingNow ? reinterpret_cast<const bool*>(flags.data()) : nullptr;
    model.playerName = showsDeviceName ? "SPIKY GRIM BEARD" : nullptr;
    model.page = 0;
    model.pageCount = paging.pageCount;
    buildShelf(page, model);
    int drawn = 0;
    for (int i = 0; i < paging.rowsPerPage; ++i) {
      if (page.target.drew(labels[static_cast<size_t>(i)].c_str())) ++drawn;
    }
    CHECK(drawn == paging.rowsPerPage);
    CHECK(!page.interactions.overflowed());
  }
}

void testTheChooserKeepsTheSamePageGeometry() {
  // GAMES, which has the player bar the caption borrows.
  checkTheChooserKeepsTheRowsWhereTheyWere(true);
  // And APPS, which has no bar at all -- the case a mode-owned band would have
  // reflowed, ten rows browsing against nine choosing.
  checkTheChooserKeepsTheRowsWhereTheyWere(false);
}

// A box on every row, filled for a game on the list and outlined for one that
// is off it, and the tick only on the filled ones. Asserted as a count of each
// rather than "a box was drawn", because the two states are the whole control:
// a chooser that drew the same box on every row would pass any test that only
// looked for boxes.
void testTheChooserDrawsABoxPerRowAndTicksTheShownOnes() {
  ChooserFixture fixture;
  fixture.checks[1] = false;
  fixture.checks[3] = false;

  Rendered menu;
  shelfui::MenuModel model = fixture.page(0, 6, true);
  buildShelf(menu, model);

  int ticks = 0;
  for (const auto& blit : menu.target.blits) {
    if (!sameIcon(blit.data, icon_tick_24)) continue;
    ++ticks;
    // Paper on the slab. Ink would be invisible and nothing would warn.
    CHECK(blit.color == fui::Color::White);
  }
  CHECK(ticks == 4);

  // The four filled slabs are the ticks' own grounds, and the two hidden rows
  // are outlines instead: an outline is a stroke, and nothing else on this
  // screen strokes a 32px square.
  int outlines = 0;
  for (const auto& stroke : menu.target.strokes) {
    if (stroke.rect.width == toybox::kIconSize && stroke.rect.height == toybox::kIconSize) ++outlines;
  }
  CHECK(outlines == 2);

  // The app's own icon is still on the right of every row: the box is a second
  // mark, not a replacement for the first.
  int appIcons = 0;
  for (const auto& blit : menu.target.blits) {
    if (blit.data == icon_chess_32.bits) ++appIcons;
  }
  CHECK(appIcons == 6);

  // And the caption, which is the only thing on the panel that says a tap now
  // changes a row rather than opening one. Measured rather than merely found:
  // the first wording was four characters too wide for the band, the renderer
  // ellipsized it to "TAP A ROW TO SHOW OR HI..." on the panel, and drew() saw
  // the string the builder handed over and passed.
  CHECK(drewLabelWhole(menu, "TAP TO SHOW OR HIDE"));
  CHECK(!menu.target.drew("SPIKY GRIM BEARD"));
}

// The caption and the empty folder's sentences have a PIXEL budget, and the
// fake target's ten-pixel cell is half the panel's.
//
// This is the trap that got the first wording: "TAP A ROW TO SHOW OR HIDE IT"
// measured 280px here and fit the 448px band, and came back from the simulator
// as "TAP A ROW TO SHOW OR HI...". The renderer ellipsizes and logs nothing, so
// only a measurement can see it -- and only one taken against a cell the size
// of the real cut. Twenty is conservative for toybox_20, whose capitals run
// about nineteen.
void testTheChooserWordsFitTheirBands() {
  ChooserFixture fixture;
  Rendered menu;
  menu.target.charW = 20;
  shelfui::MenuModel model = fixture.page(0, 6, true);
  buildShelf(menu, model);
  CHECK(drewLabelWhole(menu, "TAP TO SHOW OR HIDE"));

  // And the empty folder, whose headline is set in the DISPLAY cut -- the
  // widest in the fork, and the one with the least room to be wrong in.
  Rendered empty;
  empty.target.charW = 30;
  shelfui::MenuModel nothing;
  nothing.title = "GAMES";
  nothing.count = 0;
  nothing.playerName = "SPIKY GRIM BEARD";
  buildShelf(empty, nothing);
  CHECK(drewLabelWhole(empty, "NOTHING HERE"));
  // The sentence under it wraps rather than truncating, so what it must not do
  // is need more lines than the rect reserved for it.
  const FakeTarget::TextRun* hint = empty.target.find("TAP TO CHOOSE WHAT THIS FOLDER SHOWS");
  CHECK(hint != nullptr);
  if (hint != nullptr) CHECK(uncappedWrappedHeight(empty.target, *hint) <= hint->rect.height);
}

// A row in the chooser toggles. It must not open: the same pixel means "play
// CHESS" one tap earlier, and a mode read from anywhere but the model is how
// that goes wrong.
void testAChooserRowTogglesInsteadOfOpening() {
  ChooserFixture fixture;
  const int firstRowY = toybox::kHeaderHeight + toybox::kGutter * 3 + toybox::kRowHeight / 2;

  Rendered browsing;
  shelfui::MenuModel model = fixture.page(0, 6, false);
  buildShelf(browsing, model);
  const fui::ActionEvent opens = browsing.tap(240, firstRowY);
  CHECK(opens.action == shelfui::ActionOpen);
  CHECK(opens.value == 0);

  Rendered choosing;
  shelfui::MenuModel chooser = fixture.page(0, 6, true);
  buildShelf(choosing, chooser);
  const fui::ActionEvent toggles = choosing.tap(240, firstRowY);
  CHECK(toggles.action == shelfui::ActionToggleShown);
  CHECK(toggles.value == 0);

  // The value is the row's place in the whole list, not in the page, so the
  // second page reports the games it is showing rather than rows 0-5 again.
  Rendered second;
  shelfui::MenuModel later = fixture.page(6, 6, true);
  buildShelf(second, later);
  const fui::ActionEvent sixth = second.tap(240, firstRowY);
  CHECK(sixth.action == shelfui::ActionToggleShown);
  CHECK(sixth.value == 6);
}

// Hiding everything is allowed, and the folder it leaves must not be a dead
// end. The whole empty band is the way back in -- the chip is 400px away at the
// top of an 800px panel, and a caption pointing at a control the reader has not
// found is worse than no caption at all.
void testAnEmptyFolderIsItsOwnWayBack() {
  shelfui::MenuModel model;
  model.title = "GAMES";
  model.count = 0;
  model.playerName = "SPIKY GRIM BEARD";

  Rendered menu;
  buildShelf(menu, model);
  CHECK(menu.target.drew("NOTHING HERE"));

  const FakeTarget::TextRun* headline = menu.target.find("NOTHING HERE");
  CHECK(headline != nullptr);
  if (headline != nullptr) {
    // Off the band, so it has to be ink. The display cut's token colour is
    // paper, and taken as given here the sentence is white on white.
    CHECK(headline->color == fui::Color::Black);
    // The sentence under it, and the tap that acts on it. Both are the same
    // band, so the tap is checked well away from the words.
    CHECK(menu.tap(240, headline->rect.y + 200).action == shelfui::ActionChoose);
    CHECK(menu.tap(240, headline->rect.y).action == shelfui::ActionChoose);
  }

  // And nothing claims to be a row.
  CHECK(!menu.interactions.overflowed());
}

// The token the fork positions rows BY is the geometry the list draws WITH.
//
// These are two different numbers in the SDK and nothing makes them agree.
// Screen::resolveListProps() sizes a row from its label font, its padding and
// the device touch minimum; theme().rowHeight is not an input to it. But
// toybox::listRowRect -- and so every icon drawn by iconAtRowRight, on nine
// screens -- computes its row grid from theme().rowHeight and listRowGap.
// While the two agree the icons sit on their rows. When they stopped agreeing
// (v1.13.4: 62/4 intended, 56/6 resolved) every icon walked 4px further down
// per row until the last one fell outside the band, and the shelf reserved
// rows at the wrong pitch and left dead space under the list.
//
// Asserted on BOTH device shapes because the divergence was touch-only: the
// clamps that overrode the theme are listTouchMinRowHeight and
// listTouchRowGap, so a non-touch check alone would have stayed green through
// the whole regression.
void testToyboxRowGeometryIsWhatTheListActuallyUses() {
  const fui::ThemeTokens tokens = toybox::themeTokens();

  for (const bool touch : {true, false}) {
    fui::DeviceContext ctx = device();
    ctx.hasTouch = touch;

    Rendered out;
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(out.target, ctx, noInput, out.interactions);
    toybox::Screen screen(frame, tokens);

    // A list with nothing set: exactly what every Toybox screen passes, and
    // the case resolveListProps computes rather than takes.
    const fui::ListProps resolved = screen.resolveListProps(fui::ListProps{});

    CHECK(resolved.rowHeight == tokens.rowHeight);
    CHECK(resolved.rowGap == tokens.listRowGap);
  }
}

void testShelfIconsFollowTheRowsWhenTheListScrolls() {
  // Page one of a folder that overflows: the rows past the fold are the ones
  // that used to paint their icons onto the player footer.
  checkShelfIconsSitOnTheirRows(0);
  // And page two, where every drawn icon has moved up by a page and the ones
  // above the band must be gone.
  checkShelfIconsSitOnTheirRows(1);
}

// The shelf pages rather than scrolls, which is what makes a folder of forty
// games reachable on a panel whose only gesture is a tap: there is no swipe
// anywhere in this fork, and the list component's 3px overflow track is drawn
// but not tappable, so before this every row past the ninth could be reached
// only with the physical buttons.
void testTheShelfPagesWhenAFolderOverflows() {
  constexpr int kCount = 12;
  fui::ListItem items[kCount] = {};
  char labels[kCount][8] = {};
  for (int i = 0; i < kCount; ++i) {
    std::snprintf(labels[i], sizeof(labels[i]), "GAME%02d", i);
    items[i].label = labels[i];
    items[i].actionValue = static_cast<int16_t>(i);
  }

  const fui::ThemeTokens tokens = toybox::themeTokens();

  // A folder that fits pays nothing for paging: no bar, and every row it could
  // hold before it is still there.
  const shelfui::Paging small = shelfui::pagingFor(device(), tokens, true, 3);
  CHECK(small.pageCount == 1);
  CHECK(small.rowsPerPage ==
        fui::listVisibleRows(shelfui::listBand(device(), true, false), tokens.rowHeight, tokens.listRowGap));

  const shelfui::Paging paging = shelfui::pagingFor(device(), tokens, true, kCount);
  CHECK(paging.pageCount == 2);
  // The bar costs a row, so a paged folder holds fewer than an unpaged one.
  CHECK(paging.rowsPerPage < small.rowsPerPage);
  CHECK(paging.rowsPerPage * paging.pageCount >= kCount);

  // Every item is on exactly one page. This is the assertion that catches the
  // list component clamping topIndex to count - visible so its last screen is
  // full (list.h:164): under that rule page two of twelve showed items four to
  // eleven, repeating half of page one. It is why the screen is handed a slice.
  for (int page = 0; page < paging.pageCount; ++page) {
    const int first = page * paging.rowsPerPage;
    const int onThisPage = kCount - first < paging.rowsPerPage ? kCount - first : paging.rowsPerPage;

    shelfui::MenuModel model;
    model.title = "GAMES";
    model.playerName = "SPIKY GRIM BEARD";
    model.items = items + first;
    model.count = onThisPage;
    model.page = page;
    model.pageCount = paging.pageCount;

    Rendered menu;
    buildShelf(menu, model);
    for (int i = 0; i < kCount; ++i) {
      const bool belongsHere = i >= first && i < first + onThisPage;
      CHECK(menu.target.drew(labels[i]) == belongsHere);
    }
  }

  // And the pips are reachable. Rendered page one, tapping the bar must offer
  // every other page, because being able to leave page one is the entire point.
  shelfui::MenuModel model;
  model.title = "GAMES";
  model.playerName = "SPIKY GRIM BEARD";
  model.items = items;
  model.count = paging.rowsPerPage;
  model.page = 0;
  model.pageCount = paging.pageCount;

  Rendered menu;
  buildShelf(menu, model);
  const fui::Rect band = shelfui::listBand(device(), true, true);

  // Found by probing rather than by recomputing the layout, so the test cannot
  // agree with the builder by making the same arithmetic mistake twice.
  int barY = -1;
  for (int y = band.y + band.height; y < 800 && barY < 0; ++y) {
    if (menu.tap(device().width / 2, y).action == shelfui::ActionGoToPage) barY = y;
  }
  CHECK(barY > 0);
  CHECK(barY > band.y + band.height);

  // Every page is one tap away, and the targets are contiguous *within the
  // cluster*: a sweep hits pages in ascending order with no dead pixel between
  // the first target and the last. Outside the cluster there is deliberately
  // nothing, because the marks are a position indicator with air around them
  // rather than a bar of buttons -- so this asserts no gap rather than no miss.
  // A gap between adjacent pages is a strip the thumb finds and the eye cannot.
  int reached[8] = {};
  int firstHit = -1;
  int lastHit = -1;
  int gaps = 0;
  int previous = -1;
  for (int x = toybox::kMargin; x < device().width - toybox::kMargin; ++x) {
    const fui::ActionEvent hit = menu.tap(x, barY);
    if (hit.action != shelfui::ActionGoToPage) {
      if (firstHit >= 0 && lastHit == x - 1) continue;  // past the cluster's end
      continue;
    }
    CHECK(hit.value >= 0 && hit.value < paging.pageCount);
    if (firstHit < 0) firstHit = x;
    if (lastHit >= 0 && x != lastHit + 1) ++gaps;
    // Ascending left to right: page one is on the left, as it reads.
    CHECK(hit.value >= previous);
    previous = hit.value;
    lastHit = x;
    if (hit.value < 8) ++reached[hit.value];
  }
  CHECK(firstHit > 0);
  CHECK(gaps == 0);
  for (int p = 0; p < paging.pageCount; ++p) CHECK(reached[p] > 0);
  // A cluster, not the whole bar: it must leave the edges alone or it is the
  // control this was rewritten to stop being.
  CHECK(lastHit - firstHit < band.width - 2 * toybox::kMargin);
}

// One input, one page, and the same page whichever input it was.
//
// The shelf pages from three places -- the two side keys, a horizontal swipe and
// a tap on a page mark -- and they used to do their own modular arithmetic each.
// Asserted as arithmetic because arithmetic is the half a cold tester cannot
// see: three of them reported a single press advancing two pages, and the press
// was never the variable. Where the folder had OPENED was.
void testAPageStepMovesExactlyOnePage() {
  CHECK(shelfui::pageStep(0, 3, 1) == 1);
  CHECK(shelfui::pageStep(1, 3, 1) == 2);
  // Wraps, because there is no cursor to run off the end of.
  CHECK(shelfui::pageStep(2, 3, 1) == 0);
  CHECK(shelfui::pageStep(0, 3, -1) == 2);
  CHECK(shelfui::pageStep(2, 3, -1) == 1);
  CHECK(shelfui::pageStep(1, 3, -1) == 0);
  // A folder that fits has nowhere to step to, and a key that quietly moved the
  // resumed row to the top instead would be a step that changed something
  // without going anywhere.
  CHECK(shelfui::pageStep(0, 1, 1) == 0);
  CHECK(shelfui::pageStep(0, 1, -1) == 0);

  // The property, not three examples of it: from any page of any folder, a step
  // moves by exactly one page and the opposite step undoes it. A guard that
  // fixed a double advance by making the key dead passes every example above
  // and fails the second line here.
  for (int pages = 2; pages <= 6; ++pages) {
    for (int from = 0; from < pages; ++from) {
      const int forward = shelfui::pageStep(from, pages, 1);
      const int back = shelfui::pageStep(from, pages, -1);
      CHECK((forward - from + pages) % pages == 1);
      CHECK((from - back + pages) % pages == 1);
      CHECK(shelfui::pageStep(forward, pages, -1) == from);
      CHECK(shelfui::pageStep(back, pages, 1) == from);
    }
  }
}

// The shelf's own step STOPS at both ends, and that is the fix for a wrong game
// being launched twice by two different testers.
//
// Every page of a folder draws its rows at the same eight screen positions, so
// a page arrived at by accident is indistinguishable from the page that was
// wanted until something opens. Walking forward off the last page is the step
// nobody ever means; with a wrap it silently rehomes you two pages back, and the
// next tap opens the game that happens to sit in that row instead.
void testTheShelfStepStopsAtBothEnds() {
  CHECK(shelfui::pageStepClamped(0, 3, 1) == 1);
  CHECK(shelfui::pageStepClamped(1, 3, 1) == 2);
  CHECK(shelfui::pageStepClamped(1, 3, -1) == 0);
  // The two that a wrap gets wrong, and the whole reason this exists.
  CHECK(shelfui::pageStepClamped(2, 3, 1) == 2);
  CHECK(shelfui::pageStepClamped(0, 3, -1) == 0);
  // A folder that fits has nowhere to step to at all.
  CHECK(shelfui::pageStepClamped(0, 1, 1) == 0);
  CHECK(shelfui::pageStepClamped(0, 1, -1) == 0);

  // The property, not five examples of it: a step lands on a real page, moves by
  // at most one, and moves by exactly one unless it was already at that end.
  // Written as a property because the failure it guards is arithmetic that only
  // misbehaves at the two rows nobody writes an example for.
  for (int pages = 2; pages <= 6; ++pages) {
    for (int from = 0; from < pages; ++from) {
      const int forward = shelfui::pageStepClamped(from, pages, 1);
      const int back = shelfui::pageStepClamped(from, pages, -1);
      CHECK(forward >= 0 && forward < pages);
      CHECK(back >= 0 && back < pages);
      CHECK(forward == (from == pages - 1 ? from : from + 1));
      CHECK(back == (from == 0 ? from : from - 1));
      // Never around the horn. A wrap satisfies every line above except these.
      CHECK(forward >= from);
      CHECK(back <= from);
    }
  }

  // A stored row that outlived its folder still lands on a page that exists, so
  // a step from it cannot walk off either end.
  CHECK(shelfui::pageStepClamped(9, 3, 1) == 2);
  CHECK(shelfui::pageStepClamped(-4, 3, -1) == 0);
}

// A folder comes back to the page it was left on, and it is a ROW that carries
// that across the reboot.
//
// Mario, on the device, after the restored page had been made visible: "if I
// navigate to page two and then leave to read a book and then come back, I
// should still be taken to page two." What was stored was the page holding the
// game he last LAUNCHED, which is the same page right up until he browses and
// walks away, and browsing and walking away is most of what a shelf is for.
//
// Asserted as arithmetic because the activity that writes the row cannot be
// built here -- it needs the ActivityManager. What can be pinned down here is
// the pair of rules that make the stored row mean a page at all: that a page
// round-trips through the row that stands for it, and what happens when the page
// it stood for is gone.
void testAFolderComesBackToThePageItWasLeftOn() {
  // A page is stored as its first row, and comes back as the same page. Every
  // page of every plausible folder, not three examples: a stored row that
  // reopened one page out is the original bug wearing different clothes.
  for (int rows = 1; rows <= 12; ++rows) {
    for (int page = 0; page < 9; ++page) {
      CHECK(shelfui::pageFor(shelfui::rowForPage(page, rows), rows) == page);
    }
  }
  // The first row of page one is the top of the list, which is where a folder
  // nobody has left anywhere opens: an unvisited folder needs no stored value to
  // behave, and page zero must not be a special case anywhere else either.
  CHECK(shelfui::rowForPage(0, 9) == 0);

  // A row inside the folder is where it says it is.
  CHECK(shelfui::resumeRowFor(0, 19) == 0);
  CHECK(shelfui::resumeRowFor(13, 19) == 13);
  CHECK(shelfui::resumeRowFor(18, 19) == 18);

  // A row past the end lands on the LAST page, never back at the top. This is
  // the removed-game case: the card outlives the firmware that wrote it, so the
  // folder can be shorter than it was, and page one throws away the one thing
  // that was remembered.
  for (int count = 1; count <= 24; ++count) {
    for (int rows = 1; rows <= 10; ++rows) {
      const int last = shelfui::pageCountFor(count, rows) - 1;
      for (int stored = count; stored < count + 30; ++stored) {
        const int row = shelfui::resumeRowFor(stored, count);
        CHECK(row == count - 1);
        CHECK(shelfui::pageFor(row, rows) == last);
      }
    }
  }

  // And the shrink is a real one, not a folder that collapsed to a single page:
  // nineteen games remembered at the end, two removed, still the last page and
  // still not page one. A "fix" that reset an out-of-range row to the top passes
  // every check above this one and fails these two.
  constexpr int kWas = 19;
  constexpr int kNow = 17;
  const shelfui::Paging paging = shelfui::pagingFor(device(), toybox::themeTokens(), true, kNow);
  CHECK(paging.pageCount > 1);
  const int resumed = shelfui::pageFor(shelfui::resumeRowFor(kWas - 1, kNow), paging.rowsPerPage);
  CHECK(resumed == paging.pageCount - 1);
  CHECK(resumed != 0);

  // An empty folder has one page and it is page one. There is no such folder in
  // the registry today, and the arithmetic must not divide by it if there ever
  // is: a folder that shrank to nothing is the limit of the case above.
  CHECK(shelfui::resumeRowFor(7, 0) == 0);
  CHECK(shelfui::pageFor(shelfui::resumeRowFor(7, 0), 9) == 0);
  CHECK(shelfui::pageCountFor(0, 9) == 1);

  // A corrupt or negative row is the top, which is also what an unwritten file
  // gives. Nothing here may go below zero and index off the front of a page.
  CHECK(shelfui::resumeRowFor(-4, 19) == 0);
  CHECK(shelfui::rowForPage(-1, 9) == 0);
  CHECK(shelfui::resumeRowFor(5, -1) == 0);
}

// The marks are a control, and a control has to look like one.
//
// They were always tappable and always the reliable way to page; two cold
// testers found them by accident and a third never tried them, because ten
// pixels of ink with air around them read as decoration. The frame is the
// smallest thing here that reads as touchable, and it has to sit on exactly the
// strip the taps land in or it promises a hit where there is none.
void testThePageMarksReadAsAControl() {
  constexpr int kCount = 20;
  fui::ListItem items[kCount] = {};
  for (int i = 0; i < kCount; ++i) {
    items[i].label = "GAME";
    items[i].actionValue = static_cast<int16_t>(i);
  }

  const fui::ThemeTokens& tokens = toybox::themeTokens();
  const shelfui::Paging paging = shelfui::pagingFor(device(), tokens, true, kCount);
  CHECK(paging.pageCount > 1);

  shelfui::MenuModel model;
  model.title = "GAMES";
  model.playerName = "SPIKY GRIM BEARD";
  model.items = items;
  model.count = paging.rowsPerPage;
  model.page = 0;
  model.pageCount = paging.pageCount;

  Rendered menu;
  buildShelf(menu, model);
  const fui::Rect band = shelfui::listBand(device(), true, true);

  // Probed, not recomputed, so the test cannot make the builder's arithmetic
  // mistake twice. Both edges of the strip, because the ink has to sit ON the
  // strip the taps land in: ink outside it promises a hit where there is none,
  // and that is the half a screenshot cannot show.
  int barY = -1;
  int barBottom = -1;
  for (int y = band.y + band.height; y < 800; ++y) {
    if (menu.tap(device().width / 2, y).action != shelfui::ActionGoToPage) continue;
    if (barY < 0) barY = y;
    barBottom = y;
  }
  CHECK(barY > 0);
  CHECK(barBottom > barY);

  int firstHit = -1;
  int lastHit = -1;
  for (int x = 0; x < device().width; ++x) {
    if (menu.tap(x, barY).action != shelfui::ActionGoToPage) continue;
    if (firstHit < 0) firstHit = x;
    lastHit = x;
  }
  CHECK(firstHit > 0);

  // It stays a cluster: ink as wide as the list is the bar of slabs the marks
  // were deliberately rewritten not to be.
  CHECK(lastHit - firstHit < band.width);

  const int pitch = (lastHit - firstHit + 1) / model.pageCount;
  CHECK(pitch > 20);

  // Every page carries a box of ink filling most of its own cell, and the
  // current one is FILLED where the others are outlined. Ten pixels of ink in a
  // forty-four pixel cell -- what this replaced, and what a cold tester called
  // "the size of a full stop" -- passes "something was drawn down there" and
  // fails the width check here.
  for (int p = 0; p < model.pageCount; ++p) {
    const int left = firstHit + p * pitch;
    const int right = left + pitch - 1;
    const auto ownCell = [&](const fui::Rect& r) {
      if (r.y < barY || r.y + r.height - 1 > barBottom) return false;
      if (r.x < left || r.x + r.width - 1 > right) return false;
      return r.width * 2 >= pitch;
    };
    int filled = 0;
    int outlined = 0;
    for (const auto& r : menu.target.fills) {
      if (ownCell(r)) ++filled;
    }
    for (const auto& s : menu.target.strokes) {
      if (s.width > 0 && ownCell(s.rect)) ++outlined;
    }
    // Asserted as a pair, both ways round: a mutant that filled every cell says
    // you are on all three pages, and one that outlined every cell says you are
    // on none. Either reads as a control and answers nothing.
    CHECK(filled == (p == model.page ? 1 : 0));
    CHECK(outlined == (p == model.page ? 0 : 1));

    // And it says which page it is, in words. This is the whole reason the
    // marks changed: the folder resumes on the page it was left on, so the row
    // in position two is a different game on each visit, and "which page is
    // this" has to be answerable before any tap is safe.
    char number[toybox::kIntTextChars];
    std::snprintf(number, sizeof(number), "%d", p + 1);
    CHECK(menu.target.drew(number));
  }

  // Said twice, and the second time in the header, where the eye already is
  // while it is on the rows. The bar sits at the bottom of an 800px panel; a
  // cold tester did not misread it, they never looked at it.
  //
  // Composed rather than written out, so the strings cannot go stale the first
  // time a game is added and the folder gains a page.
  char onFirst[12];
  char onSecond[12];
  std::snprintf(onFirst, sizeof(onFirst), "1/%d", model.pageCount);
  std::snprintf(onSecond, sizeof(onSecond), "2/%d", model.pageCount);
  CHECK(menu.target.drew(onFirst));

  // The count moves with the page. A header that always says 1/N is worse than
  // no header at all.
  shelfui::MenuModel second = model;
  second.page = 1;
  Rendered later;
  buildShelf(later, second);
  CHECK(later.target.drew(onSecond));
  CHECK(!later.target.drew(onFirst));

  // A folder that fits draws no bar and no counter: "1/1" is furniture.
  shelfui::MenuModel lone = model;
  lone.count = 3;
  lone.page = 0;
  lone.pageCount = 1;
  Rendered single;
  buildShelf(single, lone);
  CHECK(!single.target.drew("1/1"));
}

// A row on a restored page opens ITS OWN game, not the game at that position on
// page one.
//
// The screen is handed one page as a slice, so the row a tap lands on is
// page-relative while the game it stands for is absolute. Kept as its own test
// because every other shelf tap test runs on page one, where the two are the
// same number and an off-by-a-page cannot show.
void testARowOnARestoredPageOpensItsOwnGame() {
  fui::ListItem items[3] = {};
  const char* titles[3] = {"MURDLE", "CHECKERS", "CONNECT FOUR"};
  for (int i = 0; i < 3; ++i) {
    items[i].label = titles[i];
    items[i].actionValue = static_cast<int16_t>(8 + i);
  }

  shelfui::MenuModel model;
  model.title = "GAMES";
  model.playerName = "SPIKY GRIM BEARD";
  model.items = items;
  model.count = 3;
  model.page = 1;
  model.pageCount = 3;

  Rendered menu;
  buildShelf(menu, model);

  const int rowY = toybox::kHeaderHeight + toybox::kGutter * 3 + toybox::kRowHeight + toybox::kRowHeight / 2;
  const fui::ActionEvent hit = menu.tap(240, rowY);
  CHECK(hit.action == shelfui::ActionOpen);
  CHECK(hit.value == 9);

  // And nothing on a restored page is marked. This is the page the mark used to
  // live on -- it existed to explain why the list had not opened at the top --
  // so it is the page where a reintroduced cursor would show first.
  for (const auto& run : menu.target.texts) {
    for (const char* title : titles) {
      if (run.text == title) CHECK(run.color == fui::Color::Black);
    }
  }
}

void testAFolderWithoutADeviceNameHasNoFooter() {
  fui::ListItem items[1] = {};
  items[0].label = "STUDY";

  shelfui::MenuModel model;
  model.title = "APPS";
  model.items = items;
  model.count = 1;
  // APPS does not show the device name: it exists for playing against somebody
  // in the room, and here it would be a word with no job.
  model.playerName = nullptr;

  Rendered menu;
  buildShelf(menu, model);
  CHECK(menu.target.drew("STUDY"));
  CHECK(!menu.target.drew("SPIKY GRIM BEARD"));

  // Not drawing the name is not enough: the control must not be there at all.
  // A footer built from a null label draws nothing visible, so an assertion on
  // the text alone passes while an invisible door to PLAYER sits at the bottom
  // of the screen waiting to be pressed. Tap where it would be.
  const int footerY = 800 - toybox::kMargin - toybox::kRowHeight / 2;
  CHECK(menu.tap(240, footerY).action != shelfui::ActionOpenPlayer);
  // And nothing painted a face there either. The bar is gone, not blanked.
  CHECK(menu.target.blits.empty());

  // The footer is not just hidden, its space is returned to the list. A folder
  // that reserved room for a control it never draws is dead space, and the list
  // would think it had one row less than it does.
  const fui::Rect withName = shelfui::listBand(device(), true, false);
  const fui::Rect without = shelfui::listBand(device(), false, false);
  CHECK(without.height > withName.height);
  CHECK(without.height - withName.height == toybox::kRowHeight + toybox::kGutter);
}

void testTheShelfFooterIsADoorWithAFaceOnIt() {
  fui::ListItem items[1] = {};
  items[0].label = "CHESS";

  shelfui::MenuModel model;
  model.title = "GAMES";
  model.items = items;
  model.count = 1;
  model.playerName = "PUNK SLY GOATEE";

  Rendered menu;
  buildShelf(menu, model);

  const FakeTarget::TextRun* bar = menu.target.find("PUNK SLY GOATEE");
  CHECK(bar != nullptr);
  if (bar == nullptr) return;

  // It opens PLAYER. It used to reroll in place, which meant the only way to
  // look at your name was also the only way to lose it.
  const fui::ActionEvent event = menu.tap(240, bar->rect.y + bar->rect.height / 2);
  CHECK(event.action == shelfui::ActionOpenPlayer);
  // Both edges, because a bar this wide is exactly where a hit region computed
  // separately from the paint goes dead at the ends -- which is how PLAY AGAIN
  // shipped with dead outer thirds.
  CHECK(menu.tap(toybox::kMargin + 2, bar->rect.y + bar->rect.height / 2).action == shelfui::ActionOpenPlayer);
  CHECK(menu.tap(480 - toybox::kMargin - 2, bar->rect.y + bar->rect.height / 2).action == shelfui::ActionOpenPlayer);

  // The face is the name's face, drawn in paper. This bar is filled solid
  // black, so a face in ink would be perfectly invisible and nothing would say
  // so -- the multiplayer mark went black-on-black once for exactly this
  // reason, and then white-on-white when it moved.
  const player::Avatar face = player::avatarFor("PUNK SLY GOATEE", player::AvatarSize::Row);
  const int16_t size = player::avatarPixels(player::AvatarSize::Row);
  const fui::Rect paper = menu.target.faceRect(face, fui::Color::White);
  CHECK(paper.width == size && paper.height == size);
  CHECK(menu.target.faceRect(face, fui::Color::Black).width == 0);
  // Inside the bar, and at its left.
  CHECK(paper.x >= toybox::kMargin);
  CHECK(paper.bottom() <= 800 - toybox::kMargin);

  // The name gets a band of its own that touches neither the face nor the
  // chevron. This is asserted as geometry rather than as "the face is in the
  // left quarter", which is what the previous version checked and why it passed
  // while the widest name ran straight through both marks: the label was handed
  // to the button, the button centred it across the whole bar, and the fake
  // font here is narrower than the real one so nothing collided in the test.
  //
  // Three things cannot share one centre line. Comparing the rects compares
  // what was actually drawn, at any font.
  const fui::Rect chevron = menu.target.blits.back().rect;
  CHECK(chevron.x > bar->rect.x);
  CHECK(bar->rect.x >= paper.right());
  CHECK(bar->rect.right() <= chevron.x);
  // ...and with air, not merely abutting.
  CHECK(bar->rect.x - paper.right() >= toybox::kGutter);
  CHECK(chevron.x - bar->rect.right() >= toybox::kGutter);
}

// --- PLAYER ----------------------------------------------------------------

void buildPlayer(Rendered& out, const playerui::PlayerModel& model) {
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, device(), noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  playerui::buildPlayer(screen, model);
}

playerui::PlayerModel playerModel() {
  playerui::PlayerModel model;
  model.name = "SPIKY GRIM BEARD";
  model.words[0] = "SPIKY";
  model.words[1] = "GRIM";
  model.words[2] = "BEARD";
  return model;
}

void testPlayerOffersThreeSeparateWords() {
  Rendered out;
  buildPlayer(out, playerModel());

  CHECK(out.target.drew("PLAYER"));
  CHECK(out.target.drew("SPIKY"));
  CHECK(out.target.drew("GRIM"));
  CHECK(out.target.drew("BEARD"));
  CHECK(out.target.drew("BACK"));
  CHECK(!out.interactions.overflowed());

  // The name is not spelled out a second time. Two copies of one string are two
  // things that can disagree, and the words already read as the name.
  CHECK(!out.target.drew("SPIKY GRIM BEARD"));

  // Each word rolls its own slot and nothing else. One action carrying the slot
  // as its value, so a fourth slot would need no new branch -- but the values
  // have to actually differ, or all three buttons roll the hair.
  const char* words[3] = {"SPIKY", "GRIM", "BEARD"};
  for (int slot = 0; slot < 3; ++slot) {
    const FakeTarget::TextRun* run = out.target.find(words[slot]);
    CHECK(run != nullptr);
    if (run == nullptr) continue;
    const fui::ActionEvent event = out.tap(run->rect.x + run->rect.width / 2, run->rect.y + run->rect.height / 2);
    CHECK(event.action == playerui::ActionStepSlot);
    CHECK(event.value == slot);
  }
}

void testPlayerWordsTileTheRowWithoutGapsOrOverlap() {
  Rendered out;
  buildPlayer(out, playerModel());

  const char* words[3] = {"SPIKY", "GRIM", "BEARD"};
  const FakeTarget::TextRun* runs[3] = {};
  for (int slot = 0; slot < 3; ++slot) runs[slot] = out.target.find(words[slot]);
  CHECK(runs[0] != nullptr && runs[1] != nullptr && runs[2] != nullptr);
  if (runs[0] == nullptr || runs[1] == nullptr || runs[2] == nullptr) return;

  // Left to right in slot order, which is the whole reading of the name.
  CHECK(runs[0]->rect.x < runs[1]->rect.x);
  CHECK(runs[1]->rect.x < runs[2]->rect.x);
  CHECK(runs[0]->rect.y == runs[1]->rect.y && runs[1]->rect.y == runs[2]->rect.y);

  // Sweep the whole band a pixel at a time and ask what each column does. This
  // is the assertion, rather than comparing rect edges, because what a player
  // hits is the routed action and the label's rect is inset from the control
  // that owns it. Three across a fixed band is where integer division shows up:
  // the last one ends short of the margin, or two overlap and one swallows the
  // other's taps.
  const int y = runs[0]->rect.y + runs[0]->rect.height / 2;
  // Right() is exclusive, so the last column inside the band is one short of
  // the margin.
  const int lastColumn = 480 - toybox::kMargin - 1;
  int owner[481];
  for (int x = toybox::kMargin; x <= lastColumn; ++x) {
    const fui::ActionEvent event = out.tap(x, y);
    owner[x] = event.action == playerui::ActionStepSlot ? event.value : -1;
  }

  // Both outer edges of the band belong to the outer words: no dead margin.
  CHECK(owner[toybox::kMargin] == 0);
  CHECK(owner[lastColumn] == 2);
  // Every slot owns a contiguous run, in order, and nothing owns two runs.
  int transitions = 0;
  int deadColumns = 0;
  int outOfOrder = 0;
  int lastOwner = 0;
  for (int x = toybox::kMargin; x <= lastColumn; ++x) {
    if (owner[x] < 0) {
      deadColumns++;
      continue;
    }
    if (owner[x] != lastOwner) {
      transitions++;
      if (owner[x] < lastOwner) outOfOrder++;
      lastOwner = owner[x];
    }
  }
  CHECK(transitions == 2);
  CHECK(outOfOrder == 0);
  // Only the two gutters may be untappable, and only if the controls do not
  // already cover them.
  CHECK(deadColumns <= 2 * toybox::kGutter);
}

void testPlayerDrawsTheFaceItsNameDescribes() {
  Rendered out;
  buildPlayer(out, playerModel());

  const player::Avatar face = player::avatarFor("SPIKY GRIM BEARD", player::AvatarSize::Portrait);
  const fui::Rect drawn = out.target.faceRect(face, fui::Color::Black);

  // Every layer on one rect, exactly kFaceSize, horizontally centred in the
  // content band. The sampler is nearest-neighbour, so an integer multiple of
  // the 120px asset doubles every pixel evenly and anything else leaves some
  // strokes a pixel fatter than their neighbours.
  CHECK(drawn.width == playerui::kFaceSize && drawn.height == playerui::kFaceSize);
  CHECK(drawn.x == toybox::kMargin + (480 - 2 * toybox::kMargin - playerui::kFaceSize) / 2);
  CHECK(drawn.y > toybox::kHeaderHeight);
  CHECK(playerui::kFaceSize % player::avatarPixels(player::AvatarSize::Portrait) == 0);

  // A different name is a different face. Without this the whole feature could
  // be one static drawing and every assertion above would still pass.
  Rendered other;
  playerui::PlayerModel changed = playerModel();
  changed.name = "BALD GLAD GRIN";
  changed.words[0] = "BALD";
  changed.words[1] = "GLAD";
  changed.words[2] = "GRIN";
  buildPlayer(other, changed);
  const player::Avatar theirs = player::avatarFor("BALD GLAD GRIN", player::AvatarSize::Portrait);
  CHECK(other.target.faceRect(theirs, fui::Color::Black).width == playerui::kFaceSize);
  CHECK(face.layer[1] != theirs.layer[1]);
  CHECK(face.layer[2] != theirs.layer[2]);
  CHECK(face.layer[3] != theirs.layer[3]);
  // The first face is not on this screen at all: the eyes and mouth it named
  // are gone, not merely overdrawn.
  CHECK(other.target.faceRect(face, fui::Color::Black).width == 0);
}

void testPlayerBackLeaves() {
  Rendered out;
  buildPlayer(out, playerModel());
  const FakeTarget::TextRun* back = out.target.find("BACK");
  CHECK(back != nullptr);
  if (back == nullptr) return;
  CHECK(out.tap(back->rect.x + back->rect.width / 2, back->rect.y + back->rect.height / 2).action ==
        playerui::ActionLeavePlayer);
  // The face is not a button. It is the biggest thing on the screen, so a
  // stray hit region over it would swallow most taps aimed at nothing.
  CHECK(out.tap(240, toybox::kHeaderHeight + toybox::kGutter * 4 + playerui::kFaceSize / 2).action == fui::NO_ACTION);
}

// --- the artwork and the vocabulary ----------------------------------------

void testEveryWordHasTheArtworkItNames() {
  // Two hand-maintained lists in two files: the words in PlayerName.cpp and the
  // bitmaps in PlayerAvatar.cpp. A static_assert pins their lengths. Nothing
  // but this pins their ORDER, and getting that wrong is silent -- swap two
  // hair words and every device quietly grows different hair, with no build
  // error and no visible defect until somebody who knows their own name looks
  // at their own face.
  int mismatched = 0;
  for (int slot = 0; slot < player::kSlotCount; ++slot) {
    for (uint8_t index = 0; index < player::wordCount(slot); ++index) {
      const char* word = player::word(slot, index);
      const char* art = player::artWord(slot, index);
      if (word == nullptr || art == nullptr || std::strcmp(word, art) != 0) mismatched++;
    }
  }
  CHECK(mismatched == 0);

  // Every triple resolves to a full face at both sizes, so no combination has a
  // hole in it.
  int incomplete = 0;
  for (uint8_t hair = 0; hair < player::wordCount(player::SlotHair); ++hair) {
    for (uint8_t eyes = 0; eyes < player::wordCount(player::SlotEyes); ++eyes) {
      for (uint8_t mouth = 0; mouth < player::wordCount(player::SlotMouth); ++mouth) {
        player::Name name;
        name.word[player::SlotHair] = hair;
        name.word[player::SlotEyes] = eyes;
        name.word[player::SlotMouth] = mouth;
        for (const player::AvatarSize size : {player::AvatarSize::Row, player::AvatarSize::Portrait}) {
          const player::Avatar avatar = player::avatarFor(name, size);
          // Four layers for every triple, including BALD -- its drawing is
          // deliberately empty, but it is a drawing, so the table has no holes
          // and the draw loop has no special case.
          for (int layer = 0; layer < player::Avatar::kLayerCount; ++layer) {
            if (avatar.layer[layer] == nullptr) incomplete++;
          }
        }
      }
    }
  }
  CHECK(incomplete == 0);
}

void testAnUnreadableNameDrawsThePlainHead() {
  // What a device running a different word list sends. It must come out as the
  // portrait everyone starts from, not as the wrong person and not as nothing.
  // PEERING is seven letters, so no future list can contain it -- the 20-char
  // name budget caps a word at six. A sample built from a word that happens not
  // to exist yet stops testing anything the day somebody adds it, which is what
  // happened to the previous one when CROSS became a real pair of eyes.
  const player::Avatar stranger = player::avatarFor("MOHAWK PEERING BEARD", player::AvatarSize::Row);
  CHECK(stranger.layer[0] != nullptr);
  CHECK(stranger.layer[1] == nullptr);
  CHECK(stranger.layer[2] == nullptr);
  // The third word IS one of ours, and a name we can half read draws the half
  // we understand rather than being thrown away whole.
  CHECK(stranger.layer[3] != nullptr);

  const player::Avatar nobody = player::avatarFor("", player::AvatarSize::Row);
  CHECK(nobody.layer[0] != nullptr);
  for (int i = 1; i < player::Avatar::kLayerCount; ++i) CHECK(nobody.layer[i] == nullptr);
}

void testABoardShowsWhoYouArePlaying() {
  // Faces used to appear only while pairing, so the person you were playing
  // vanished the moment you started playing them. Both link games put the
  // opponent beside the status capsule now, through one shared helper, so they
  // cannot place it differently.
  const char* them = "BALD SPECS GRIN";
  const player::Avatar face = player::avatarFor(them, player::AvatarSize::Row);

  Rendered match;
  chessui::BoardModel playing;
  playing.status = "BALD'S MOVE";
  playing.theirName = them;
  const fui::Rect matchBody = [&] {
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(match.target, device(), noInput, match.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    return chessui::buildBoardChrome(screen, playing);
  }();

  // Their face, at row size, down at the status band rather than up in the
  // board's rect.
  const fui::Rect drawn = match.target.faceRect(face, fui::Color::Black);
  CHECK(drawn.width == player::avatarPixels(player::AvatarSize::Row));
  CHECK(drawn.x == toybox::kMargin);
  CHECK(drawn.y >= matchBody.bottom());

  // The capsule moved over rather than being drawn under the face. Comparing
  // the drawn rects is the check that matters: the label is centred in whatever
  // rect it gets, so a helper that returned the band unshortened would overlap
  // the face and no text assertion would notice.
  const FakeTarget::TextRun* label = match.target.find("BALD'S MOVE");
  CHECK(label != nullptr);
  if (label != nullptr) CHECK(label->rect.x >= drawn.right());

  // Solo against the engine: nobody to show, and the capsule keeps the full
  // width it has always had. A face that appeared from nowhere would move the
  // capsule between modes for no reason the player could name.
  Rendered solo;
  chessui::BoardModel alone;
  alone.status = "YOUR MOVE";
  alone.theirName = nullptr;
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(solo.target, device(), noInput, solo.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  chessui::buildBoardChrome(screen, alone);
  CHECK(solo.target.blits.empty());
  const FakeTarget::TextRun* soloLabel = solo.target.find("YOUR MOVE");
  CHECK(soloLabel != nullptr);
  if (soloLabel != nullptr && label != nullptr) {
    // Wider, and starting further left, which is the whole difference between
    // them. Not compared against kMargin: the button insets its own label, and
    // how much is the component's business rather than this test's.
    CHECK(soloLabel->rect.width > label->rect.width);
    CHECK(soloLabel->rect.x < label->rect.x);
    CHECK(soloLabel->rect.width - label->rect.width == player::avatarPixels(player::AvatarSize::Row) + toybox::kGutter);
  }

  // Battleship takes the identical treatment from the identical helper.
  Rendered bship;
  bshipui::BoardModel fleet;
  fleet.report = "BALD SANK YOUR CRUISER";
  fleet.status = "THEIR MOVE";
  fleet.theirName = them;
  const fui::InputSnapshot none{};
  toybox::Frame bframe(bship.target, device(), none, bship.interactions);
  toybox::Screen bscreen(bframe, toybox::themeTokens());
  bshipui::buildBoardChrome(bscreen, fleet);
  const fui::Rect bdrawn = bship.target.faceRect(face, fui::Color::Black);
  CHECK(bdrawn.width == drawn.width);
  CHECK(bdrawn.x == drawn.x);
  CHECK(bdrawn.y == drawn.y);
}

void testBothSeatsWearTheirOwnFace() {
  // The payoff, and the reason the avatar is derived rather than stored: their
  // name already crossed the radio, so their face costs no wire bytes and
  // cannot arrive stale.
  Rendered out;
  linkui::LinkModel model = searchingModel();
  // Your seat is LABELLED "YOU" and drawn from your NAME. Those are two fields
  // on purpose, and this is the case that proves it: the first version derived
  // the face from the label, so every player saw a blank head in their own seat
  // -- "YOU" parses to no words at all. Nothing failed, nothing logged, and the
  // test passed because it had helpfully put a real name in the label.
  model.yourName = "YOU";
  model.yourFaceName = "SPIKY GRIM BEARD";
  model.theirName = "BALD SPECS GRIN";
  model.them = linkui::SeatState::Ready;
  model.linked = true;
  buildLink(out, model);

  CHECK(out.target.drew("YOU"));
  CHECK(!out.target.drew("SPIKY GRIM BEARD"));

  const player::Avatar mine = player::avatarFor("SPIKY GRIM BEARD", player::AvatarSize::Row);
  const player::Avatar theirs = player::avatarFor("BALD SPECS GRIN", player::AvatarSize::Row);
  // Different names, so at least one layer differs -- otherwise this test would
  // pass on a screen that drew the same face twice.
  CHECK(mine.layer[1] != theirs.layer[1]);

  int mineDrawn = 0;
  int theirsDrawn = 0;
  for (const auto& blit : out.target.blits) {
    for (int i = 0; i < player::Avatar::kLayerCount; ++i) {
      if (mine.layer[i] != nullptr && blit.data == mine.layer[i]->bits) mineDrawn++;
      if (theirs.layer[i] != nullptr && blit.data == theirs.layer[i]->bits) theirsDrawn++;
    }
  }
  // The base is shared, so it lands twice; each face's own layers land once.
  CHECK(mineDrawn == out.target.layersOf(mine) + 1);
  CHECK(theirsDrawn == out.target.layersOf(theirs) + 1);

  // An empty seat still gets a head: "somebody will be here" is what LOOKING
  // means, and the plain portrait says it without a special case.
  Rendered searching;
  buildLink(searching, searchingModel());
  const player::Avatar vacant = player::avatarFor("", player::AvatarSize::Row);
  CHECK(searching.target.layersOf(vacant) == 1);
  int vacantDrawn = 0;
  for (const auto& blit : searching.target.blits) {
    if (blit.data == vacant.layer[0]->bits) vacantDrawn++;
  }
  // Both seats: yours (MARIO, which parses to nothing) and the empty one.
  CHECK(vacantDrawn == 2);
}

// --- Hacker News -----------------------------------------------------------

void buildHnReader(Rendered& out, const hnui::ReaderModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  hnui::ReaderBody body;
  body.text = out.bodyText;
  body.style = toybox::themeTokens().bodyText;
  body.wrap = &out.wrap;
  hnui::buildReader(screen, model, body);
}

void buildHnNotice(Rendered& out, const hnui::NoticeModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  hnui::buildNotice(screen, model);
}

hnui::ReaderModel articleModel() {
  hnui::ReaderModel model;
  model.title = "A tiny e-ink game console";
  // set on the Rendered by the caller; see buildInstaReader/buildHnReader
  model.pageLabel = "1/3";
  model.showingComments = false;
  model.swapAvailable = true;
  model.canPagePrev = false;
  model.canPageNext = true;
  return model;
}

// Mario 2026-11-17, on the review shots: "I see some stuff overlapping". The
// Wikipedia article's title ran into its outlined back chip, and a reader's
// page count into its SAVE chip. Both are the header component's placement,
// so both are measured on the real screens: every text box in the band clears
// every outlined chip in it.
std::vector<fui::Rect> bandChips(const Rendered& out) {
  std::vector<fui::Rect> chips;
  for (const auto& stroke : out.target.strokes) {
    if (stroke.rect.y < toybox::kHeaderHeight && stroke.rect.height >= 24) chips.push_back(stroke.rect);
  }
  std::sort(chips.begin(), chips.end(), [](const fui::Rect& a, const fui::Rect& b) { return a.x < b.x; });
  return chips;
}

const FakeTarget::TextRun* runOf(const Rendered& out, const char* text) {
  for (const auto& run : out.target.texts) {
    if (run.text == text) return &run;
  }
  return nullptr;
}

void testHeaderTextClearsItsChips() {
  constexpr int kClear = 6;
  {
    Rendered wiki;
    const fui::DeviceContext ctx = device();
    const fui::InputSnapshot noInput{};
    {
      toybox::Frame frame(wiki.target, ctx, noInput, wiki.interactions);
      toybox::Screen screen(frame, toybox::themeTokens());
      wikiui::ArticleChromeModel model;
      model.title = "Pharming (genetics)";
      wikiui::buildArticleChrome(screen, model);
    }
    const auto chips = bandChips(wiki);
    const auto* title = runOf(wiki, "Pharming (genetics)");
    CHECK(title != nullptr && chips.size() >= 2);
    if (title != nullptr && chips.size() >= 2) {
      CHECK(title->rect.x >= chips.front().right() + kClear);
      CHECK(title->rect.right() <= chips.back().x - kClear);
    }
  }
  {
    Rendered hn;
    hnui::ReaderModel model = articleModel();
    model.canSave = true;
    buildHnReader(hn, model);
    const auto chips = bandChips(hn);
    const auto* label = runOf(hn, "1/3");
    CHECK(label != nullptr && !chips.empty());
    if (label != nullptr && !chips.empty()) CHECK(label->rect.right() <= chips.back().x - kClear);
  }
}

bool drewText(const Rendered& out, const char* needle) {
  for (const auto& run : out.target.texts) {
    if (run.text.find(needle) != std::string::npos) return true;
  }
  return false;
}

void testHnReaderFooter() {
  Rendered out;
  hnui::ReaderModel model = articleModel();
  model.canPagePrev = true;
  buildHnReader(out, model);

  // The middle button says where it goes, and it is the wide one because it is
  // the only control here that changes what is being read.
  CHECK(drewText(out, "COMMENTS"));
  CHECK(drewText(out, "1/3"));

  // Find the footer row and tap the far edges of each control. This is the
  // PLAY AGAIN bug class: a button whose painted width and hit rect disagree is
  // dead on its edges and looks perfectly fine in a screenshot.
  const fui::Rect body = hnui::readerBody(device());
  const int footerY = body.y + body.height + 24;

  bool sawPrev = false;
  bool sawNext = false;
  bool sawSwap = false;
  for (int x = 0; x < 480; ++x) {
    const fui::ActionEvent event = out.tap(x, footerY);
    if (event.action == hnui::ActionPagePrev) sawPrev = true;
    if (event.action == hnui::ActionPageNext) sawNext = true;
    if (event.action == hnui::ActionSwapView) sawSwap = true;
  }
  CHECK(sawPrev);
  CHECK(sawNext);
  CHECK(sawSwap);
}

void testHnReaderDisabledControls() {
  Rendered out;
  hnui::ReaderModel model = articleModel();
  model.canPagePrev = false;  // page one: there is nowhere back to go
  model.canPageNext = false;
  buildHnReader(out, model);

  const fui::Rect body = hnui::readerBody(device());
  const int footerY = body.y + body.height + 24;
  for (int x = 0; x < 480; ++x) {
    const fui::ActionEvent event = out.tap(x, footerY);
    // A dimmed control keeps its place in the bar so nothing moves, but it must
    // not fire. Dimming is drawn in the fill, because there is no grey text on
    // this panel and a coloured label would just draw solid black.
    CHECK(event.action != hnui::ActionPagePrev);
    CHECK(event.action != hnui::ActionPageNext);
  }
}

void testHnReaderSwapLabelFollowsMode() {
  Rendered article;
  buildHnReader(article, articleModel());
  CHECK(drewText(article, "COMMENTS"));
  CHECK(!drewText(article, "ARTICLE  "));

  Rendered comments;
  hnui::ReaderModel model = articleModel();
  model.showingComments = true;
  buildHnReader(comments, model);
  // One action, and the model decides which way it points, so the label and the
  // effect cannot disagree.
  CHECK(drewText(comments, "ARTICLE"));
}

void testHnReaderTextStaysInItsRect() {
  Rendered out;
  buildHnReader(out, articleModel());

  // The Activity pages by counting the lines that fit in readerBody(). If the
  // text were drawn anywhere else, a page turn would skip or repeat lines and
  // nothing would report it.
  const fui::Rect body = hnui::readerBody(device());
  bool sawBodyText = false;
  for (const auto& run : out.target.texts) {
    if (run.text.find("Some words") == std::string::npos) continue;
    sawBodyText = true;
    CHECK(run.rect.y >= body.y);
    CHECK(run.rect.y < body.y + body.height);
    CHECK(run.rect.x >= body.x);
  }
  CHECK(sawBodyText);
}

void testHnNotice() {
  Rendered unreadable;
  hnui::NoticeModel model;
  model.headline = "NOT READABLE HERE";
  model.message = "This link is not a page of text.";
  model.mark = &icon_unreadable_32;
  // Both halves of the control, because buildNotice now draws it only when both
  // are set. A label with no action is a button that answers nothing.
  model.actionLabel = "READ THE COMMENTS";
  model.action = hnui::ActionNotice;
  buildHnNotice(unreadable, model);

  CHECK(drewText(unreadable, "NOT READABLE HERE"));
  CHECK(drewText(unreadable, "READ THE COMMENTS"));

  // The mark is a 1-bpp mask painted in one colour, so it is invisible on a
  // background of that colour and nothing warns you. This one sits on paper, so
  // it has to be black; drawn white it would be a blank square nobody notices.
  bool markDrawnInInk = false;
  for (const auto& blit : unreadable.target.blits) {
    if (blit.color == fui::Color::Black) markDrawnInInk = true;
  }
  CHECK(markDrawnInInk);

  // Comments are always reachable, which is the promise this screen exists to
  // keep: the only button on it leads there.
  bool foundWayOut = false;
  for (int y = 0; y < 800; y += 4) {
    for (int x = 0; x < 480; x += 8) {
      if (unreadable.tap(x, y).action == hnui::ActionNotice) foundWayOut = true;
    }
  }
  CHECK(foundWayOut);

  // A busy notice has nothing to decide yet, so it offers no button at all.
  Rendered busy;
  hnui::NoticeModel loading;
  loading.headline = "HACKER NEWS";
  loading.message = "FETCHING THE FRONT PAGE";
  buildHnNotice(busy, loading);
  CHECK(drewText(busy, "FETCHING THE FRONT PAGE"));
  for (int y = 0; y < 800; y += 4) {
    CHECK(busy.tap(240, y).action != hnui::ActionNotice);
  }
}

// EVERY notice has a way off it, and the notice that is not about an unreadable
// link is the one that did not.
//
// This screen has no segment strip and no list under it, so a notice with no
// control is a full-screen dead end whose only exit is a left-edge swipe that
// nothing on it mentions -- with the SAVED shelf, the half of this app that
// needs no network, on the far side of it. A failed ARTICLE or THREAD fetch
// showed exactly that, and it is the common failure: on a train every tap on a
// cached front page lands there. The fix for a failed FRONT PAGE went into one
// arm of the same `if` and not into its twin.
void testHnEveryNoticeCarriesAWayOff() {
  // The rule itself, asked directly. It cannot answer "no control": that is the
  // whole reason it is a function rather than a ternary at the call site, where
  // the nullptr half quietly covered four different failures.
  for (const bool unreadable : {false, true}) {
    const hnui::NoticeControl control = hnui::noticeControl(unreadable);
    CHECK(control.label != nullptr);
    CHECK(control.action != fui::NO_ACTION);
  }
  // And the two are DIFFERENT doors. A failure screen must not offer to fetch a
  // thread over the network it has just reported down.
  CHECK(hnui::noticeControl(false).action != hnui::noticeControl(true).action);

  // Drawn, live, and legible. The failure notice as the Activity builds it: no
  // mark, the same sentence the list's own failure shows, and the control the
  // rule above hands out.
  Rendered failure;
  hnui::NoticeModel model;
  model.headline = "NO LUCK";
  model.message = "Could not reach Hacker News. Saved articles still work.";
  const hnui::NoticeControl control = hnui::noticeControl(false);
  model.actionLabel = control.label;
  model.action = control.action;
  buildHnNotice(failure, model);

  // Two questions, and the first one is the one the bug was about: does ANY
  // pixel on this screen answer a finger. Asked separately from "is it the
  // right door" because a dead end fails the first and a mis-wired control
  // fails only the second.
  //
  // The door is named by its literal id, never by control.action. Comparing a
  // tap against control.action would make a revert that answers NO_ACTION pass
  // vacuously: every blank pixel on the panel returns NO_ACTION, so the sweep
  // would find its "door" in the margin. A test derived from the value under
  // test cannot falsify it.
  bool answersAFinger = false;
  bool foundTheDoor = false;
  for (int y = 0; y < 800; y += 4) {
    for (int x = 0; x < 480; x += 8) {
      const fui::ActionId action = failure.tap(x, y).action;
      if (action != fui::NO_ACTION) answersAFinger = true;
      if (action == hnui::ActionNoticeBack) foundTheDoor = true;
    }
  }
  CHECK(answersAFinger);
  CHECK(foundTheDoor);
  // Present is not legible: a label wider than its pill is ellipsized by the
  // renderer and drewText would still find it. Guarded so that a regression
  // answering nullptr here reports as the named CHECKs above rather than as a
  // segfault, which names nothing and cannot be counted.
  if (control.label != nullptr) CHECK(drewLabelWhole(failure, control.label));

  // The pairing rule, from the side that makes the control invisible rather
  // than dead. A label with no action used to be drawable; it would paint a
  // pill that answers nothing, which is worse than no pill at all because the
  // reader tries it and concludes the screen is frozen.
  Rendered orphan;
  hnui::NoticeModel unpaired;
  unpaired.headline = "NO LUCK";
  unpaired.message = "Could not reach Hacker News. Saved articles still work.";
  unpaired.actionLabel = "BACK TO THE LIST";
  buildHnNotice(orphan, unpaired);
  CHECK(!drewText(orphan, "BACK TO THE LIST"));
}

// The save mark, identified by being the only bitmap the reader draws and NOT
// by its pointer: ToyboxIcons.h declares every icon `static` at namespace
// scope, so this file's `icon_saved_32.bits` is a different array from the
// screen builder's and a pointer comparison silently never matches.
const FakeTarget::Blit* saveMarkIn(const Rendered& out) {
  return out.target.blits.size() == 1 ? &out.target.blits[0] : nullptr;
}

// Whether a solid paper fill sits under `rect`. The chip is that fill, and
// nothing else on this screen paints one.
bool paperChipUnder(const Rendered& out, const fui::Rect& rect) {
  for (size_t i = 0; i < out.target.fills.size(); ++i) {
    const fui::Paint& paint = out.target.fillPaints[i];
    if (paint.kind != fui::PaintKind::Solid || paint.color != fui::Color::White) continue;
    const fui::Rect& fill = out.target.fills[i];
    if (fill.x <= rect.x && fill.y <= rect.y && fill.x + fill.width >= rect.x + rect.width &&
        fill.y + fill.height >= rect.y + rect.height) {
      return true;
    }
  }
  return false;
}

fui::ActionEvent tapTheMark(Rendered& out, const fui::Rect& mark) {
  return out.tap(mark.x + mark.width / 2, mark.y + mark.height / 2);
}

// The thing about this mark that a screenshot cannot tell you: the header band
// is SOLID BLACK, so the two ordinary style sets swap weights on it. A black
// fill IS the band and disappears; a white fill is the loudest thing on the
// screen. Styled "filled means saved" out of those, the mark reads backwards --
// which is exactly how two cold testers read it, one of them removing an
// article they believed they had just kept.
//
// So the claim under test is about WEIGHT, not about which style was passed:
// the state carrying the paper-coloured chip has to be the saved one.
void testHnSaveMarkIsLoudestWhenSaved() {
  Rendered kept;
  hnui::ReaderModel model = articleModel();
  model.canSave = true;
  model.saved = true;
  buildHnReader(kept, model);

  const FakeTarget::Blit* keptMark = saveMarkIn(kept);
  CHECK(keptMark != nullptr);
  if (keptMark != nullptr) {
    // On the device: a paper chip with the bookmark knocked out of it.
    CHECK(paperChipUnder(kept, keptMark->rect));
    CHECK(keptMark->color == fui::Color::Black);
    CHECK(tapTheMark(kept, keptMark->rect).action == hnui::ActionUnsave);
  }
  // The glyph is one 1-bpp mask and never fills, so the chip was the only thing
  // that ever changed and nothing said what a tap had just done. A word does.
  CHECK(kept.target.drew("SAVED"));
  CHECK(!kept.target.drew("SAVE"));

  Rendered offer;
  model.saved = false;
  buildHnReader(offer, model);

  const FakeTarget::Blit* offerMark = saveMarkIn(offer);
  CHECK(offerMark != nullptr);
  if (offerMark != nullptr) {
    // The quiet state. A paper chip here is the bug: it outshouts the kept one.
    CHECK(!paperChipUnder(offer, offerMark->rect));
    // Drawn in paper so it is visible AT ALL on a black band -- the same trap
    // that made the page label invisible for two renders.
    CHECK(offerMark->color == fui::Color::White);
    CHECK(tapTheMark(offer, offerMark->rect).action == hnui::ActionSave);
  }
  CHECK(offer.target.drew("SAVE"));
  CHECK(!offer.target.drew("SAVED"));
}

// A thread carries the mark too. The stories worth keeping for a train are the
// ones whose page will not render here, and for those the conversation is the
// only thing there is to keep.
void testHnAThreadCanBeKept() {
  Rendered out;
  hnui::ReaderModel model = articleModel();
  model.showingComments = true;
  model.canSave = true;
  model.saved = false;
  buildHnReader(out, model);

  const FakeTarget::Blit* mark = saveMarkIn(out);
  CHECK(mark != nullptr);
  if (mark != nullptr) CHECK(tapTheMark(out, mark->rect).action == hnui::ActionSave);

  // And a reader with nothing to key an entry by draws no mark at all, rather
  // than offering a control that cannot work.
  Rendered none;
  hnui::ReaderModel unkeyed = articleModel();
  unkeyed.canSave = false;
  buildHnReader(none, unkeyed);
  CHECK(saveMarkIn(none) == nullptr);
  CHECK(!none.target.drew("SAVE"));
  CHECK(!none.target.drew("SAVED"));
}

void testHnReaderShowsWhereYouAre() {
  Rendered out;
  hnui::ReaderModel model = articleModel();
  model.pageLabel = "3/12";
  buildHnReader(out, model);

  // The page indicator has to be drawn in paper. The band is solid black and
  // the component takes rightLabel's style from the theme's subtitle, whose
  // colour is Black -- so a label left at the default is painted black on black
  // and is indistinguishable from never having been set. It went missing
  // through two renders exactly that way.
  bool paperOnTheBand = false;
  for (const auto& run : out.target.texts) {
    if (run.text == "3/12" && run.color == fui::Color::White) paperOnTheBand = true;
  }
  CHECK(paperOnTheBand);

  // The band carries the story's own headline, in paper for the same reason,
  // and in its own case: a title is content, not chrome. The mode word the
  // band used to shout belongs to the footer's swap button alone.
  bool headlineOnTheBand = false;
  for (const auto& run : out.target.texts) {
    if (run.text == "A tiny e-ink game console" && run.color == fui::Color::White) headlineOnTheBand = true;
  }
  CHECK(headlineOnTheBand);
  CHECK(!drewText(out, "ARTICLE"));
}

// A card that would not take a save says so OVER the reader, not by replacing
// it. Card #40: a failed save called showNotice(), which switched the Activity
// to its full-screen Notice phase and threw the reader out of the page it was
// on -- for the one failure that leaves what you were reading perfectly intact.
// buildReader now draws the refusal from the model as a transient toast, so the
// reader's own chrome is still there beneath it and nothing navigated away.
void testHnReaderSaveFailedToastStaysOnTheReader() {
  Rendered out;
  hnui::ReaderModel model = articleModel();
  model.canSave = true;
  model.saveNotice = "Not saved: the card is full.";
  buildHnReader(out, model);

  // The refusal is on the page.
  CHECK(drewText(out, "card is full"));
  // And the reader is STILL the reader underneath it: the swap control, the
  // page label and the save mark are all drawn, which a full-screen notice
  // would not carry. That is the whole of #40 -- an overlay, not a new screen.
  CHECK(drewText(out, "COMMENTS"));
  CHECK(drewText(out, "1/3"));
  CHECK(saveMarkIn(out) != nullptr);

  // The ordinary paint, with nothing refused, is clean: the toast is drawn only
  // when the model carries a reason.
  Rendered clean;
  hnui::ReaderModel plain = articleModel();
  plain.canSave = true;
  buildHnReader(clean, plain);
  CHECK(!drewText(clean, "card is full"));
}

void testHnFitLines() {
  // The fake target bills every character at 10px, so the arithmetic here is
  // exact: a 200px line holds 20 characters.
  FakeTarget target;
  fui::TextStyle style;

  const auto fit = [&](const char* text, int16_t width, int lines) {
    return hnui::fitLines(target, text, width, lines, style);
  };

  // Fits outright: returned untouched, with no ellipsis bolted on.
  CHECK(fit("Waymo in Dallas", 200, 2) == "Waymo in Dallas");
  CHECK(fit("Waymo in Dallas", 150, 1) == "Waymo in Dallas");

  // Wraps across two lines and still fits: also untouched. This is the case the
  // first implementation got wrong -- it appended the ellipsis to the whole
  // string and measured that against ONE line, so anything that wrapped was
  // trimmed back to a single line and the front page read "In Memory of My...".
  CHECK(fit("There Will Come Soft Rains", 150, 2) == "There Will Come Soft Rains");
  CHECK(fit("There Will Come Soft Rains", 150, 1) != "There Will Come Soft Rains");

  // Genuinely too long: cut on a space, never inside a word, and marked.
  const std::string cut = fit("In Memory of My Wife Elise Cawley with Thanks for Many Years", 200, 2);
  CHECK(cut.size() > 3);
  CHECK(cut.rfind("...") == cut.size() - 3);
  const std::string body = cut.substr(0, cut.size() - 3);
  // Every word kept is a whole word from the original.
  CHECK(std::string("In Memory of My Wife Elise Cawley with Thanks for Many Years").rfind(body, 0) == 0);
  CHECK(!body.empty() && body.back() != ' ');

  // Two lines really do hold more than one.
  CHECK(fit("In Memory of My Wife Elise Cawley with Thanks", 200, 2).size() >
        fit("In Memory of My Wife Elise Cawley with Thanks", 200, 1).size());

  // A single word wider than the whole line cannot be broken on a space, so it
  // is allowed through rather than looping forever hunting for a break.
  const std::string huge = fit("Supercalifragilisticexpialidocious", 100, 2);
  CHECK(!huge.empty());

  // Degenerate inputs return something drawable rather than misbehaving.
  CHECK(fit(nullptr, 200, 2).empty());
  CHECK(fit("anything", 0, 2).empty());
  CHECK(fit("anything", 200, 0).empty());
  CHECK(fit("", 200, 2).empty());
}

void testHnList() {
  Rendered out;
  fui::ListItem items[3];
  items[0].label = "First story";
  items[0].subtitle = "412 points, 88 comments";
  items[0].actionValue = 0;
  items[1].label = "Second story";
  items[1].subtitle = "12 points, 3 comments";
  items[1].actionValue = 1;
  items[2].label = "Third story";
  items[2].subtitle = "9 points, 0 comments";
  items[2].actionValue = 2;

  hnui::ListModel model;
  model.items = items;
  model.count = 3;
  model.selected = 1;

  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  hnui::buildList(screen, model);

  CHECK(drewText(out, "First story"));
  CHECK(drewText(out, "412 points, 88 comments"));

  // Every row opens, and each carries its own index: a row that routes the
  // wrong value opens somebody else's story.
  bool opened[3] = {false, false, false};
  const fui::Rect band = hnui::listBand(ctx);
  for (int y = band.y; y < band.y + band.height; ++y) {
    const fui::ActionEvent event = out.tap(240, y);
    if (event.action == hnui::ActionOpenStory && event.value >= 0 && event.value < 3) opened[event.value] = true;
  }
  CHECK(opened[0]);
  CHECK(opened[1]);
  CHECK(opened[2]);

  // An empty front page says so rather than drawing a blank panel.
  Rendered empty;
  hnui::ListModel none;
  toybox::Frame emptyFrame(empty.target, ctx, noInput, empty.interactions);
  toybox::Screen emptyScreen(emptyFrame, toybox::themeTokens());
  hnui::buildList(emptyScreen, none);
  CHECK(drewText(empty, "NOTHING TO READ"));

  // An empty SAVED shelf is the ordinary state of a new device, and both lines
  // of it have to be IN INK. The display cut's token colour is paper because it
  // is otherwise only ever set on the black band, so a headline taken straight
  // from the theme lands white on white paper and the shelf answers with one
  // small sentence and an expanse of nothing.
  Rendered shelf;
  hnui::ListModel nothingSaved;
  nothingSaved.title = "SAVED";
  nothingSaved.showingSaved = true;
  nothingSaved.emptyHeadline = "NOTHING SAVED YET";
  nothingSaved.emptyMessage = "Tap SAVE while you read.";
  toybox::Frame shelfFrame(shelf.target, ctx, noInput, shelf.interactions);
  toybox::Screen shelfScreen(shelfFrame, toybox::themeTokens());
  hnui::buildList(shelfScreen, nothingSaved);
  const FakeTarget::TextRun* headline = shelf.target.find("NOTHING SAVED YET");
  CHECK(headline != nullptr);
  if (headline != nullptr) CHECK(headline->color == fui::Color::Black);
  const FakeTarget::TextRun* line = shelf.target.find("Tap SAVE while you read.");
  CHECK(line != nullptr);
  if (line != nullptr) CHECK(line->color == fui::Color::Black);
  // And they must not be drawn ON each other. centeredText centres in the
  // content rect and consumes nothing, so two calls land on the same y: the
  // headline was painted over the sentence for as long as it was invisible.
  if (headline != nullptr && line != nullptr) {
    CHECK(headline->rect.y + headline->rect.height <= line->rect.y);
  }
}

// The empty front page is the screen a device that has never joined a network
// opens on, so it is the one that has to carry a way onward. Text alone will
// not do: an empty shelf and an unloaded front page are the same expanse of
// paper, and a live control drawn like a dead one is one nobody tries.
void testHnEmptyFrontPageOffersAWayOnward() {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};

  Rendered cold;
  hnui::ListModel model;
  model.emptyHeadline = "NOT LOADED YET";
  model.emptyMessage = "The front page needs a connection. Saved articles do not.";
  model.emptyActionLabel = "LOAD";
  model.emptyAction = hnui::ActionLoadFrontPage;
  toybox::Frame coldFrame(cold.target, ctx, noInput, cold.interactions);
  toybox::Screen coldScreen(coldFrame, toybox::themeTokens());
  hnui::buildList(coldScreen, model);

  CHECK(drewText(cold, "NOT LOADED YET"));
  // Whole, not merely present. drewText sees the string the builder HANDED the
  // renderer and the renderer is what shortens it, so a pill too narrow for its
  // own label passes every "did it draw?" check while the panel says "LO...".
  // This control is the only way off the screen a device with no network opens
  // on, so it is the last label in the app that can afford to be a guess.
  CHECK(drewLabelWhole(cold, "LOAD"));

  // The control is reachable by a finger, which is the only thing that makes it
  // a control. Swept rather than tapped at one guessed point.
  bool foundLoad = false;
  for (int y = 0; y < ctx.height; ++y) {
    if (cold.tap(240, y).action == hnui::ActionLoadFrontPage) foundLoad = true;
  }
  CHECK(foundLoad);

  // It must not sit on the segment strip. The segments are the map between the
  // two shelves, and a control stealing their taps would strand the reader on
  // the half that needs the network. Swept across the panel rather than down one
  // column, because the segments are half-width and the control is not.
  int loadBottom = -1;
  int savedTop = ctx.height;
  bool foundSaved = false;
  for (const int x : {60, 240, 380}) {
    for (int y = 0; y < ctx.height; ++y) {
      const fui::ActionEvent event = cold.tap(static_cast<int16_t>(x), static_cast<int16_t>(y));
      if (event.action == hnui::ActionLoadFrontPage && y > loadBottom) loadBottom = y;
      if (event.action == hnui::ActionShowSaved) {
        foundSaved = true;
        if (y < savedTop) savedTop = y;
      }
    }
  }
  CHECK(foundSaved);
  CHECK(loadBottom >= 0);
  CHECK(loadBottom < savedTop);
  CHECK(!cold.interactions.overflowed());

  // The same screen after a failed fetch is a DIFFERENT screen and still
  // carries the control. This is where the app used to put a full-screen notice
  // with no segments and no buttons, so a failed front page was a dead end with
  // the offline shelf on the other side of it.
  Rendered failed;
  hnui::ListModel retry;
  retry.emptyHeadline = "NO LUCK";
  retry.emptyMessage = "Could not reach Hacker News. Saved articles still work.";
  retry.emptyActionLabel = "TRY AGAIN";
  retry.emptyAction = hnui::ActionLoadFrontPage;
  toybox::Frame failedFrame(failed.target, ctx, noInput, failed.interactions);
  toybox::Screen failedScreen(failedFrame, toybox::themeTokens());
  hnui::buildList(failedScreen, retry);
  CHECK(drewText(failed, "NO LUCK"));
  CHECK(drewLabelWhole(failed, "TRY AGAIN"));
  bool foundRetry = false;
  for (int y = 0; y < ctx.height; ++y) {
    if (failed.tap(240, y).action == hnui::ActionLoadFrontPage) foundRetry = true;
  }
  CHECK(foundRetry);

  // And the empty SAVED shelf carries NO such control: it is the half that
  // needs no network, and the only thing a button there could do is fetch the
  // other half.
  Rendered shelf;
  hnui::ListModel nothingSaved;
  nothingSaved.title = "SAVED";
  nothingSaved.showingSaved = true;
  nothingSaved.emptyHeadline = "NOTHING SAVED YET";
  nothingSaved.emptyMessage = "Tap SAVE while you read.";
  toybox::Frame shelfFrame(shelf.target, ctx, noInput, shelf.interactions);
  toybox::Screen shelfScreen(shelfFrame, toybox::themeTokens());
  hnui::buildList(shelfScreen, nothingSaved);
  for (int y = 0; y < ctx.height; ++y) {
    CHECK(shelf.tap(240, y).action != hnui::ActionLoadFrontPage);
  }
}

// The block stacks: headline, sentence, control, none of them on each other.
// The sentence used to reserve one line however long it was, so the line that
// has to explain what still works with no network was ellipsised at the panel
// edge with nothing to say it had been.
void testHnEmptyStateStacksWithoutOverlap() {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};

  Rendered out;
  hnui::ListModel model;
  model.emptyHeadline = "NOT LOADED YET";
  // Long enough to need two lines at every plausible cut, which is the case the
  // single reserved line got wrong.
  model.emptyMessage = "The front page needs a connection. Saved articles do not.";
  model.emptyActionLabel = "LOAD";
  model.emptyAction = hnui::ActionLoadFrontPage;
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  hnui::buildList(screen, model);

  const FakeTarget::TextRun* headline = out.target.find("NOT LOADED YET");
  const FakeTarget::TextRun* message = out.target.find(model.emptyMessage);
  const FakeTarget::TextRun* label = out.target.find("LOAD");
  CHECK(headline != nullptr);
  CHECK(message != nullptr);
  CHECK(label != nullptr);
  if (headline != nullptr && message != nullptr) {
    CHECK(headline->rect.y + headline->rect.height <= message->rect.y);
  }
  if (message != nullptr && label != nullptr) {
    CHECK(message->rect.y + message->rect.height <= label->rect.y);
  }
  // The sentence is given the lines the SDK's own wrap will emit into it. A
  // rect one line tall for a two-line sentence is a silent truncation: the SDK
  // ellipsizes and logs nothing, which is how "Tap the mark on an article to
  // ke" shipped -- and estimating the count from a single-line width divided by
  // the column is one short whenever the wrap cannot fill a line, which is how
  // "Saved articles do ..." reached a render on this very screen.
  //
  // Measured with the CAP LIFTED, which is the only version of this check that
  // can fail. See uncappedWrappedHeight: the builder reserves
  // measureWrappedText(style) and this used to assert against
  // measureWrappedText(style), so it restated the production expression and
  // went green on the exact case it names -- a wording longer than maxLines,
  // clipped and ellipsized, with the reserved rect matching the clipped
  // measurement perfectly.
  if (message != nullptr) {
    CHECK(message->rect.height >= uncappedWrappedHeight(out.target, *message));
  }
  if (headline != nullptr) {
    CHECK(headline->rect.height >= uncappedWrappedHeight(out.target, *headline));
  }

  // And with no sentence between them, the control still clears the headline by
  // the gap it is supposed to sit below by. The stack used to step over the
  // message's height whether or not a message had been drawn, so the button
  // landed a bare gutter below the TOP of the headline -- the same compositing
  // bug that already put this headline on top of its own sentence.
  //
  // Measured against the BUTTON'S HIT RECT and against the full intended
  // clearance, not against "does it overlap". Overlap is not expressible here:
  // FakeTarget's line height is smaller than the gutter, so the broken layout
  // draws them apart on this target and on top of each other on the panel,
  // where the display cut is more than twice as tall.
  Rendered bare;
  hnui::ListModel terse;
  terse.emptyHeadline = "NOT LOADED YET";
  terse.emptyMessage = nullptr;
  terse.emptyActionLabel = "LOAD";
  terse.emptyAction = hnui::ActionLoadFrontPage;
  toybox::Frame bareFrame(bare.target, ctx, noInput, bare.interactions);
  toybox::Screen bareScreen(bareFrame, toybox::themeTokens());
  hnui::buildList(bareScreen, terse);
  const FakeTarget::TextRun* bareHeadline = bare.target.find("NOT LOADED YET");
  CHECK(bareHeadline != nullptr);
  int buttonTop = ctx.height;
  for (int y = 0; y < ctx.height; ++y) {
    if (bare.tap(240, static_cast<int16_t>(y)).action == hnui::ActionLoadFrontPage && y < buttonTop) buttonTop = y;
  }
  CHECK(buttonTop < ctx.height);
  if (bareHeadline != nullptr) {
    CHECK(buttonTop >= bareHeadline->rect.y + bareHeadline->rect.height + toybox::kGutter * 2);
  }
}

// --- the study deck screen -------------------------------------------------

void buildStudyDeck(Rendered& out, const studyui::DeckModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  studyui::buildDeck(screen, model);
}

studyui::DeckModel deckWithWork(const int* forecast) {
  studyui::DeckModel model;
  model.name = "Mandarin: Vocabulary";
  model.due = 289;
  model.fresh = 4700;
  model.total = 5001;
  model.forecast = forecast;
  return model;
}

void testStudyDeckLeadsWithTheCount() {
  int forecast[studyui::kForecastDays] = {289, 4, 0, 12, 0, 0, 3, 0, 0, 0, 1, 0, 0, 0};
  Rendered out;
  buildStudyDeck(out, deckWithWork(forecast));

  // The headline is the number, because that is the only question the screen
  // is answering when you open it.
  CHECK(out.target.drew("4989 TO GO"));
  CHECK(out.target.drew("289 DUE   4700 NEW"));
  CHECK(out.target.drew("Mandarin: Vocabulary   5001 CARDS"));
  CHECK(out.target.drew("START REVIEWING"));

  // The caption carries the number scheduled ahead. Without it an all-backlog
  // deck draws an empty panel that reads as a panel that failed.
  CHECK(out.target.drew("2 WEEKS BACK   TODAY   20 DUE AHEAD"));
}

void testStudyHeadlineIsTheHitTarget() {
  int forecast[studyui::kForecastDays] = {};
  forecast[0] = 5;
  Rendered out;
  buildStudyDeck(out, deckWithWork(forecast));

  // The most common action must be a tap on the largest thing on the screen,
  // not on a button beside it. Tapping the headline block starts the session.
  const auto* headline = out.target.find("4989 TO GO");
  CHECK(headline != nullptr);
  if (headline != nullptr) {
    const fui::ActionEvent onHeadline = out.tap(headline->rect.x + 20, headline->rect.y + 10);
    CHECK(onHeadline.action == studyui::ActionStudy);
  }

  // And the bottom door does the same thing, so the two cannot drift apart.
  const auto* door = out.target.find("START REVIEWING");
  CHECK(door != nullptr);
  if (door != nullptr) {
    const fui::ActionEvent onDoor = out.tap(door->rect.x + 20, door->rect.y + 10);
    CHECK(onDoor.action == studyui::ActionStudy);
  }
}

// The ornament's brackets sit on the page's margin, as every bracketed front
// door's do. Study's stood 8px from the panel's edges.
void testStudyDeckBracketsSitOnTheMargin() {
  int forecast[studyui::kForecastDays] = {289, 4, 0, 12, 0, 0, 3, 0, 0, 0, 1, 0, 0, 0};
  Rendered out;
  buildStudyDeck(out, deckWithWork(forecast));
  int left = 480;
  int right = -1;
  int arms = 0;
  for (const auto& fill : out.target.fills) {
    const bool arm =
        (fill.width == 32 && fill.height == toybox::kFrame) || (fill.width == toybox::kFrame && fill.height == 32);
    if (!arm) continue;
    ++arms;
    left = std::min<int>(left, fill.x);
    right = std::max<int>(right, fill.right());
  }
  CHECK(arms == 8);
  CHECK(left == toybox::kMargin);
  CHECK(right == 480 - toybox::kMargin);
}

// Report #727: a Sticky whose clock read February in November counted a deck
// full of due cards as nothing due, and the screen said so in its largest type.
// The activity now marks that clock untrusted (study::clockUntrusted); this is
// what the screen must do with it.
void testStudyDeckUnderAWrongClockSaysTheDateNotTheCount() {
  int forecast[studyui::kForecastDays] = {};
  for (const int fresh : {0, 23}) {
    Rendered out;
    // The UI cut's real letters: Jersey at 20 runs about 19 to the capital
    // (measure.py 20: SYNC TO SET THE CLOCK 392px, REVIEW AFTER SYNC 326px).
    // At the fake's ten, a door label cut short on the panel fits here.
    out.target.fontWidths.push_back({toybox::kUiFont, 19});
    studyui::DeckModel model;
    model.name = "Vocabulary";
    model.due = 0;
    model.fresh = fresh;  // new cards are counted whatever the date says
    model.total = 23;
    model.forecast = forecast;
    model.clockUnset = true;
    buildStudyDeck(out, model);

    CHECK(out.target.drew("WRONG DATE"));
    CHECK(out.target.drew("SYNC TO SET THE CLOCK"));
    CHECK(!out.target.drew("ALL CLEAR"));
    CHECK(!out.target.drew("NOTHING DUE TODAY"));
    CHECK(!out.target.drew("NOTHING TO REVIEW"));
    CHECK(!out.target.drew("23 TO GO"));

    // The review door is shut and its label is whole on the glass; the
    // instruction is whole too, on a line wide enough for it.
    CHECK(drewLabelWhole(out, "REVIEW AFTER SYNC"));
    CHECK(drewLabelWhole(out, "SYNC TO SET THE CLOCK"));
    const auto* door = out.target.find("REVIEW AFTER SYNC");
    CHECK(door != nullptr);
    if (door != nullptr) {
      CHECK(out.tap(door->rect.x + 20, door->rect.y + 10).action != studyui::ActionStudy);
    }
    // And so is the headline, the other way into a session: a tap there under
    // a wrong clock opened cards whose answers the review log then refused.
    const auto* headline = out.target.find("WRONG DATE");
    CHECK(headline != nullptr);
    if (headline != nullptr) {
      CHECK(out.tap(headline->rect.x + 20, headline->rect.y + 10).action != studyui::ActionStudy);
    }
    // SYNC, the way out, still answers.
    const auto* sync = out.target.find("SYNC");
    CHECK(sync != nullptr);
    if (sync != nullptr) {
      const fui::ActionEvent onSync = out.tap(sync->rect.x + 20, sync->rect.y + 10);
      CHECK(onSync.action == studyui::ActionStudy && onSync.value == 2);
    }
  }
  // With other decks on the card, what waits in them was counted from the
  // same wrong date, so it is not offered either.
  {
    Rendered out;
    studyui::DeckModel model;
    model.name = "Vocabulary";
    model.total = 23;
    model.forecast = forecast;
    model.deckCount = 2;
    model.otherWaiting = 3;
    model.clockUnset = true;
    buildStudyDeck(out, model);
    CHECK(out.target.drew("WRONG DATE"));
    CHECK(!out.target.drew("3 WAITING IN YOUR OTHER DECK"));
    CHECK(!out.target.drew("REVIEW ANOTHER DECK"));
  }
}

// The ornament's top bracket stands as far below the words above it as the
// bottom bracket stands above its caption, ink to ink. With a deck name and a
// scope line it stood 5px under the scope line against the caption's 16
// (#340 review). Every state the door has above the ornament, and every door
// count below it.
void testStudyDeckBracketsClearTheWordsAboveThem() {
  int forecast[studyui::kForecastDays] = {289, 4, 0, 12, 0, 0, 3, 0, 0, 0, 1, 0, 0, 0};
  for (int state = 0; state < 4; ++state) {
    for (const bool paired : {false, true}) {
      studyui::DeckModel model = deckWithWork(forecast);
      model.paired = paired;
      if (state >= 1) {
        model.lifetimeReviews = 40;
        model.retention = 85;
        model.streak = 3;
      }
      if (state >= 2) {
        model.deckCount = 3;
        model.deckIndex = 1;
        model.otherWaiting = 2293;
      }
      if (state == 3) model.writeFailed = true;
      Rendered out;
      buildStudyDeck(out, model);
      int armTop = 800;
      int armBottom = -1;
      for (const auto& fill : out.target.fills) {
        const bool arm =
            (fill.width == 32 && fill.height == toybox::kFrame) || (fill.width == toybox::kFrame && fill.height == 32);
        if (!arm) continue;
        armTop = std::min<int>(armTop, fill.y);
        armBottom = std::max<int>(armBottom, fill.bottom());
      }
      // The words above: the lowest ink above the top arm. The caption: the
      // first ink below the bottom arm.
      int above = -1;
      int below = 800;
      for (const auto& run : out.target.texts) {
        if (run.text.empty()) continue;
        const fui::Rect ink = inkBandOf(run);
        if (ink.bottom() <= armTop && run.rect.y > toybox::kHeaderHeight) above = std::max<int>(above, ink.bottom());
        if (ink.y >= armBottom) below = std::min<int>(below, ink.y);
      }
      CHECK(armBottom > 0 && above > 0 && below < 800);
      const int topAir = armTop - above;
      const int bottomAir = below - armBottom;
      if (topAir < bottomAir) {
        ++checksFailed;
        std::printf(
            "FAIL study door (state %d%s): top bracket %dpx under the words above it, caption %dpx under "
            "the bottom bracket\n",
            state, paired ? ", paired" : "", topAir, bottomAir);
      }
      ++checksRun;
    }
  }
}

void testStudyDeckRowSwitchesOnlyWhenThereIsSomewhereToGo() {
  int forecast[studyui::kForecastDays] = {};
  forecast[0] = 5;

  // One deck: no switcher door. A control that cycles through one thing is a
  // control that does nothing, and drawing it would advertise a feature the
  // card does not have.
  {
    Rendered out;
    buildStudyDeck(out, deckWithWork(forecast));
    CHECK(!out.target.drew("CHANGE DECK"));
  }

  // More than one: a third door beside START REVIEWING and SYNC. It says the
  // position rather than the name (the name is the row above the ornament),
  // and tapping it is the switch -- value 3 on the shared study action.
  {
    Rendered out;
    studyui::DeckModel model = deckWithWork(forecast);
    model.deckIndex = 1;
    model.deckCount = 3;
    buildStudyDeck(out, model);
    const auto* row = out.target.find("CHANGE DECK");
    CHECK(row != nullptr);
    CHECK(out.target.drew("2 OF 3"));
    if (row != nullptr) {
      const fui::ActionEvent onRow = out.tap(row->rect.x + 20, row->rect.y + 10);
      CHECK(onRow.action == studyui::ActionStudy);
      CHECK(onRow.value == 3);
    }
  }
}

void testStudyOffersNothingWhenNothingIsDue() {
  int forecast[studyui::kForecastDays] = {};
  studyui::DeckModel model;
  model.name = "Mandarin";
  model.total = 5001;
  model.forecast = forecast;
  model.reviewed = 40;
  model.recalled = 34;
  model.sessionOver = true;

  Rendered out;
  buildStudyDeck(out, model);

  // Finishing is a state of the same screen, not a separate page: the session
  // result replaces the due counts and the door stops offering.
  CHECK(out.target.drew("DONE"));
  CHECK(out.target.drew("40 REVIEWED   85% RIGHT"));
  CHECK(out.target.drew("NOTHING TO REVIEW"));
  CHECK(!out.target.drew("START REVIEWING"));

  // A control that cannot act must not still be armed. Tapping where the
  // headline was, with nothing to study, must do nothing at all.
  const auto* headline = out.target.find("DONE");
  CHECK(headline != nullptr);
  if (headline != nullptr) {
    const fui::ActionEvent event = out.tap(headline->rect.x + 20, headline->rect.y + 10);
    CHECK(event.action == fui::NO_ACTION);
  }
}

void testStudyForecastBarsStayInsideTheirPanel() {
  // Everything overdue piles onto today, so today's bar is an order of
  // magnitude taller than the rest. Scaling to it flattened the forecast to
  // one column and thirteen empty slots; today clips instead. Either way no
  // bar may escape the panel it was given.
  int forecast[studyui::kForecastDays] = {4000, 3, 1, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  Rendered out;
  buildStudyDeck(out, deckWithWork(forecast));

  const auto* caption = out.target.find("2 WEEKS BACK   TODAY   6 DUE AHEAD");
  CHECK(caption != nullptr);
  if (caption == nullptr) return;

  // Every fill must sit above the caption and below the header band: a bar
  // scaled off a 4000-card backlog would otherwise run up through the title.
  int bars = 0;
  for (const auto& rect : out.target.fills) {
    if (rect.width > 40) continue;  // rules and dividers, not bars
    ++bars;
    CHECK(rect.y >= toybox::kHeaderHeight);
    CHECK(rect.y + rect.height <= caption->rect.y);
  }
  // Today plus the three non-zero days ahead, each of which draws at least one
  // fill. If the scale ever silently drops a small day this count falls.
  CHECK(bars >= 4);
}

void testStudyRecordShowsTheStreak() {
  int forecast[studyui::kForecastDays] = {};
  int history[studyui::kHistoryDays] = {40, 22, 31};

  studyui::DeckModel model = deckWithWork(forecast);
  model.history = history;
  model.streak = 3;
  model.retention = 90;
  model.lifetimeReviews = 1204;
  Rendered out;
  buildStudyDeck(out, model);

  // The Record band is what you have done, which is the half of "stats" that
  // belongs on the front door rather than behind another tap.
  CHECK(out.target.drew("STREAK 3   90% RECALL   1204 REVIEWS"));

  // With no history at all it falls back to naming the deck rather than
  // printing a row of zeroes, which would read as a broken counter.
  Rendered fresh;
  studyui::DeckModel blank = deckWithWork(forecast);
  buildStudyDeck(fresh, blank);
  CHECK(fresh.target.drew("Mandarin: Vocabulary   5001 CARDS"));
  CHECK(!fresh.target.drew("STREAK 0   -1% RECALL   0 REVIEWS"));
}

void testStudyPanelSaysSoWhenItHasNothing() {
  // A fresh install with a backlog has no history and nothing scheduled ahead,
  // so every column is zero. An empty bracketed box reads as a panel that
  // failed to draw; this is the first thing a new deck shows.
  int forecast[studyui::kForecastDays] = {};
  forecast[0] = 289;  // all overdue, which lands on today and is not a column
  int history[studyui::kHistoryDays] = {};

  studyui::DeckModel model = deckWithWork(forecast);
  model.history = history;
  Rendered out;
  buildStudyDeck(out, model);
  CHECK(out.target.drew("NOTHING RECORDED YET"));

  // One day of history is enough to stop saying it.
  history[3] = 12;
  Rendered some;
  buildStudyDeck(some, model);
  CHECK(!some.target.drew("NOTHING RECORDED YET"));
}

// --- the study card pager (card #761) ----------------------------------------
//
// A card longer than its screen pages, and the pager at the foot of the card
// body is the touch route to the pages the side keys turn. Drawn into the
// card body the review screen uses: below the header, above the 128px footer.

fui::Rect studyCardBody() { return fui::makeRect(0, 89, 480, 800 - 89 - 128); }

bool insideRect(const fui::Rect& outer, const fui::Rect& inner) {
  return inner.x >= outer.x && inner.y >= outer.y && inner.right() <= outer.right() && inner.bottom() <= outer.bottom();
}

bool pointInside(const fui::Rect& outer, const fui::Point& p) {
  return p.x >= outer.x && p.x <= outer.right() && p.y >= outer.y && p.y <= outer.bottom();
}

void testStudyPagerTakesTheFootOfTheCard() {
  const fui::Rect body = studyCardBody();
  const studyui::CardPagerLayout pager = studyui::cardPagerLayout(body);
  // The band is the foot of the body, so the card's text stops above it and
  // the footer below it is untouched.
  CHECK(pager.band.y == body.bottom() - studyui::kCardPagerBand);
  CHECK(pager.band.bottom() == body.bottom());
  CHECK(pager.band.x == body.x && pager.band.width == body.width);
  CHECK(insideRect(pager.band, pager.pill));
  CHECK(pager.pill.x - body.x == body.right() - pager.pill.right());  // centred
  // The two targets are inside the band, do not overlap, and each covers the
  // arrow drawn at its end of the pill.
  CHECK(insideRect(pager.band, pager.previous));
  CHECK(insideRect(pager.band, pager.next));
  CHECK(pager.previous.right() <= pager.next.x);
  CHECK(pager.previous.x <= pager.pill.x && pager.previous.right() > pager.pill.x + 20);
  CHECK(pager.next.right() >= pager.pill.right() && pager.next.x < pager.pill.right() - 20);
}

void testStudyPagerDrawsOnlyForALongFace() {
  const fui::Rect body = studyCardBody();
  const studyui::CardPagerLayout pager = studyui::cardPagerLayout(body);

  // One page: nothing at all, so a card that fits looks as it always did.
  Rendered single;
  studyui::drawCardPager(single.target, pager, 0, 1);
  CHECK(single.target.texts.empty() && single.target.fills.empty() && single.target.strokes.empty() &&
        single.target.lines.empty());

  // Three pages, on the first: the count, the outline, and both chevrons, all
  // inside the band.
  Rendered first;
  studyui::drawCardPager(first.target, pager, 0, 3);
  CHECK(first.target.drew("1 / 3"));
  CHECK(first.target.outlined(pager.pill));
  bool linesInside = !first.target.lines.empty();
  for (const auto& segment : first.target.lines) {
    linesInside = linesInside && pointInside(pager.pill, segment.a) && pointInside(pager.pill, segment.b);
  }
  CHECK(linesInside);
  // Two strokes per chevron, two dividers.
  CHECK(first.target.lines.size() == 6);
  // The count sits inside the pill, one line of it.
  CHECK(first.target.texts.size() == 1);
  for (const auto& run : first.target.texts) CHECK(insideRect(pager.pill, run.rect) && run.style.maxLines == 1);
}

// Whether a dithered ground was laid over the left or the right end of the pill.
bool dimmedAt(const Rendered& out, const studyui::CardPagerLayout& pager, const bool right) {
  for (size_t i = 0; i < out.target.fills.size(); ++i) {
    if (out.target.fillPaints[i].kind != fui::PaintKind::Dither) continue;
    const fui::Rect& rect = out.target.fills[i];
    const int centre = rect.x + rect.width / 2;
    if (right ? centre > pager.pill.x + pager.pill.width / 2 : centre < pager.pill.x + pager.pill.width / 2) {
      return true;
    }
  }
  return false;
}

void testStudyPagerDimsTheSpentArrow() {
  const studyui::CardPagerLayout pager = studyui::cardPagerLayout(studyCardBody());
  // A control that cannot act dims; it does not disappear
  // (docs/design-language.md). Both arrows are always drawn.
  Rendered first;
  studyui::drawCardPager(first.target, pager, 0, 3);
  CHECK(dimmedAt(first, pager, false));
  CHECK(!dimmedAt(first, pager, true));

  Rendered middle;
  studyui::drawCardPager(middle.target, pager, 1, 3);
  CHECK(middle.target.drew("2 / 3"));
  CHECK(!dimmedAt(middle, pager, false));
  CHECK(!dimmedAt(middle, pager, true));

  Rendered last;
  studyui::drawCardPager(last.target, pager, 2, 3);
  CHECK(last.target.drew("3 / 3"));
  CHECK(!dimmedAt(last, pager, false));
  CHECK(dimmedAt(last, pager, true));
  CHECK(last.target.lines.size() == first.target.lines.size());
}

void testStudyPagerArrowsAreWhereTheyAreDrawn() {
  const studyui::CardPagerLayout pager = studyui::cardPagerLayout(studyCardBody());
  const int midY = pager.pill.y + pager.pill.height / 2;
  using Hit = studyui::CardPagerHit;
  // On each chevron, and beside it out to the edge of the band.
  CHECK(studyui::cardPagerHit(pager, pager.pill.x + 22, midY) == Hit::Previous);
  CHECK(studyui::cardPagerHit(pager, pager.pill.right() - 22, midY) == Hit::Next);
  CHECK(studyui::cardPagerHit(pager, 2, pager.band.y + 2) == Hit::Previous);
  CHECK(studyui::cardPagerHit(pager, 477, pager.band.bottom() - 2) == Hit::Next);
  // The count between them takes the tap and is neither.
  CHECK(studyui::cardPagerHit(pager, pager.pill.x + pager.pill.width / 2, midY) == Hit::Between);
  // Above the band is the card, and below it the footer.
  CHECK(studyui::cardPagerHit(pager, pager.pill.x + 22, pager.band.y - 1) == Hit::Outside);
  CHECK(studyui::cardPagerHit(pager, pager.pill.x + 22, pager.band.bottom()) == Hit::Outside);
}

void testStudyWarnsWhenAReviewDidNotSave() {
  int forecast[studyui::kForecastDays] = {};
  studyui::DeckModel model = deckWithWork(forecast);
  model.writeFailed = true;

  Rendered out;
  buildStudyDeck(out, model);
  // The one failure this app must never swallow.
  CHECK(out.target.drew("SOME REVIEWS DID NOT SAVE"));

  Rendered quiet;
  studyui::DeckModel ok = deckWithWork(forecast);
  buildStudyDeck(quiet, ok);
  CHECK(!quiet.target.drew("SOME REVIEWS DID NOT SAVE"));
}

// --- insider ---------------------------------------------------------------

// The whole game rests on one screen keeping one secret, so that is what these
// assert. A Citizen's card that leaked the word would look completely normal:
// the layout is the same, the icon is the same, and the only difference is a
// string that should not be there.

void buildInsiderPass(Rendered& out, const insiderui::PassModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  insiderui::buildPass(screen, model);
}

void buildInsiderVote(Rendered& out, const insiderui::VoteModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  insiderui::buildVote(screen, model);
}

// Substring rather than whole-run equality: the word can share a run with
// anything, and "did this string reach the panel at all" is the question.
bool anyTextContains(const Rendered& out, const char* needle) {
  for (const auto& run : out.target.texts) {
    if (run.text.find(needle) != std::string::npos) return true;
  }
  return false;
}

// Taps the middle of whatever run drew `label`, so the tap follows the drawing
// instead of a second copy of the layout maths.
fui::ActionEvent tapTextCentre(Rendered& out, const char* label) {
  const auto* run = out.target.find(label);
  if (run == nullptr) return fui::ActionEvent{};
  return out.tap(run->rect.x + run->rect.width / 2, run->rect.y + run->rect.height / 2);
}

void testInsiderCitizenIsNeverToldTheWord() {
  insiderui::PassModel model;
  model.seat = 2;
  model.players = 5;
  model.revealed = true;
  model.role = insider::Role::Citizen;
  model.word = "PEACOCK";
  Rendered out;
  buildInsiderPass(out, model);

  CHECK(out.target.drew("CITIZEN"));
  // The one assertion this whole app exists to keep true.
  CHECK(!anyTextContains(out, "PEACOCK"));

  // And the mirror: the two roles that are supposed to know it, do.
  for (const insider::Role role : {insider::Role::Master, insider::Role::Insider}) {
    insiderui::PassModel knows = model;
    knows.role = role;
    Rendered told;
    buildInsiderPass(told, knows);
    CHECK(told.target.drew("PEACOCK"));
    CHECK(told.target.drew("THE WORD IS"));
  }
}

void testInsiderFaceDownCardShowsNothingAtAll() {
  // The state the device is in while it is being handed over. If the role or
  // the word reached the panel here, the person passing it would see it.
  insiderui::PassModel model;
  model.seat = 1;
  model.players = 5;
  model.revealed = false;
  model.role = insider::Role::Insider;
  model.word = "PEACOCK";
  Rendered out;
  buildInsiderPass(out, model);

  CHECK(!anyTextContains(out, "PEACOCK"));
  CHECK(!anyTextContains(out, "INSIDER"));
  CHECK(out.target.drew("PLAYER 2"));
  CHECK(out.target.drew("TAP TO SEE YOUR ROLE"));
}

void testInsiderFaceDownCardTakesATapAnywhere() {
  insiderui::PassModel model;
  model.seat = 0;
  model.players = 4;
  Rendered out;
  buildInsiderPass(out, model);
  // Deliberately away from any label: the body is the target because the
  // device is being put into somebody's hand as they tap it.
  CHECK(out.tap(40, 700).action == insiderui::ActionAdvance);
  CHECK(out.tap(440, 200).action == insiderui::ActionAdvance);
}

void testInsiderMasterCannotBeAccused() {
  insiderui::VoteModel model;
  model.players = 5;
  model.masterSeat = 2;
  Rendered out;
  buildInsiderVote(out, model);

  // The Master's seat is drawn -- it dims rather than disappearing -- and is
  // not tappable. A hole in the grid and a live-but-wrong chip look the same
  // from the code; only the routed action tells them apart.
  CHECK(out.target.drew("MASTER"));
  CHECK(tapTextCentre(out, "3").action == fui::NO_ACTION);

  // Every other seat accuses itself and nobody else.
  const char* labels[5] = {"1", "2", "3", "4", "5"};
  for (int i = 0; i < 5; ++i) {
    if (i == model.masterSeat) continue;
    Rendered each;
    buildInsiderVote(each, model);
    const fui::ActionEvent event = tapTextCentre(each, labels[i]);
    CHECK(event.action == insiderui::ActionAccuse);
    CHECK(event.value == i);
  }
}

void testInsiderVoteWaitsForAChoice() {
  insiderui::VoteModel model;
  model.players = 5;
  model.masterSeat = 0;
  Rendered idle;
  buildInsiderVote(idle, model);
  CHECK(idle.target.drew("CHOOSE SOMEBODY"));
  // Dimmed, and genuinely inert: the label alone would be a lie the compiler
  // cannot catch.
  CHECK(tapTextCentre(idle, "CHOOSE SOMEBODY").action == fui::NO_ACTION);

  model.chosen = 3;
  Rendered ready;
  buildInsiderVote(ready, model);
  CHECK(ready.target.drew("ACCUSE PLAYER 4"));
  CHECK(tapTextCentre(ready, "ACCUSE PLAYER 4").action == insiderui::ActionConfirmVote);

  model.chosen = insider::kNoInsider;
  Rendered nobody;
  buildInsiderVote(nobody, model);
  CHECK(nobody.target.drew("SAY NOBODY"));
  CHECK(tapTextCentre(nobody, "SAY NOBODY").action == insiderui::ActionConfirmVote);
}

void testInsiderSteppersDieAtTheEnds() {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};

  insiderui::MenuModel model;
  insider::Record record;
  model.record = &record;

  model.players = insider::kMinPlayers;
  Rendered floor;
  {
    toybox::Frame frame(floor.target, ctx, noInput, floor.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    insiderui::buildMenu(screen, model);
  }
  CHECK(floor.target.drew("4 PLAYERS"));
  CHECK(tapTextCentre(floor, "-").action == fui::NO_ACTION);
  const fui::ActionEvent up = tapTextCentre(floor, "+");
  CHECK(up.action == insiderui::ActionPlayers);
  CHECK(up.value == 1);

  model.players = insider::kMaxPlayers;
  Rendered ceiling;
  {
    toybox::Frame frame(ceiling.target, ctx, noInput, ceiling.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    insiderui::buildMenu(screen, model);
  }
  CHECK(ceiling.target.drew("8 PLAYERS"));
  CHECK(tapTextCentre(ceiling, "+").action == fui::NO_ACTION);
  const fui::ActionEvent down = tapTextCentre(ceiling, "-");
  CHECK(down.action == insiderui::ActionPlayers);
  CHECK(down.value == -1);
}

void testInsiderRevealAlwaysSaysTheWord() {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};

  // Every ending, including the one nobody won, has to end with the word --
  // otherwise a round that times out leaves the table with no answer at all.
  const insider::Outcome endings[3] = {insider::Outcome::Won, insider::Outcome::Lost, insider::Outcome::OutOfTime};
  for (const insider::Outcome ending : endings) {
    insiderui::RevealModel model;
    model.outcome = ending;
    model.insiderSeat = 3;
    model.accused = 1;
    model.players = 5;
    model.word = "PEACOCK";
    Rendered out;
    {
      toybox::Frame frame(out.target, ctx, noInput, out.interactions);
      toybox::Screen screen(frame, toybox::themeTokens());
      insiderui::buildReveal(screen, model);
    }
    CHECK(out.target.drew("PEACOCK"));
    CHECK(out.target.drew("THE WORD WAS"));
    CHECK(out.target.drew("THE INSIDER WAS"));
  }

  // And the round where the role was never dealt says so in words, rather than
  // leaving the seat block empty and looking like a drawing bug.
  insiderui::RevealModel none;
  none.outcome = insider::Outcome::Won;
  none.insiderSeat = insider::kNoInsider;
  none.accused = insider::kNoInsider;
  none.word = "PEACOCK";
  Rendered out;
  {
    toybox::Frame frame(out.target, ctx, noInput, out.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    insiderui::buildReveal(screen, none);
  }
  CHECK(!out.target.drew("THE INSIDER WAS"));
  CHECK(anyTextContains(out, "NO INSIDER"));
  CHECK(out.target.drew("PEACOCK"));
}

void testInsiderTutorialLosesNoWords() {
  // The bug this pins, from the page the tutorial replaced: text was drawn into
  // a rect it did not fit, the renderer ellipsised the tail into a glyph the
  // Toybox face does not have, and the sentence simply stopped -- on screen and
  // in no test. So the assertion is not "it looks right", it is "every word
  // survived, on every page".
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};

  CHECK(insiderui::tutorialPages() >= 3);
  for (int page = 0; page < insiderui::tutorialPages(); ++page) {
    Rendered out;
    insiderui::TutorialModel model;
    model.page = page;
    {
      toybox::Frame frame(out.target, ctx, noInput, out.interactions);
      toybox::Screen screen(frame, toybox::themeTokens());
      insiderui::buildTutorial(screen, model);
    }

    // Every page says something, is tappable end to end, and never ellipsises.
    CHECK(!out.target.texts.empty());
    CHECK(out.tap(240, 300).action == insiderui::ActionAdvance);
    for (const auto& run : out.target.texts) {
      if (run.text.find("\xE2\x80\xA6") != std::string::npos) {
        std::printf("  tutorial page %d ellipsised: %s\n", page, run.text.c_str());
        CHECK(false);
      }
      // Every line drawn into a rect wide enough for it. The fake target
      // records whatever it is handed and never truncates, so without this a
      // line drawn into half its width looks identical from here.
      // FakeTarget::measureText is ten pixels a character.
      if (run.text == "HOW TO PLAY") continue;
      const int needed = static_cast<int>(run.text.size()) * 10;
      if (needed > run.rect.width) {
        std::printf("  tutorial page %d needs %d in %d: %s\n", page, needed, run.rect.width, run.text.c_str());
        CHECK(false);
      }
    }
  }
}

}  // namespace

// ---------------------------------------------------------------------------
// Murdle
//
// The grid is the thing worth testing here. It is 144 cells at four categories
// of four against an interaction buffer that holds 24, so it registers one hit
// region and resolves the cell itself -- which means the arithmetic that turns
// a tap into a square is app code rather than component code, and it is the
// kind of code that is wrong by one and looks fine.

murdle::Puzzle murdleCase(const murdle::Tier tier, const uint32_t seed) {
  static murdle::Scratch scratch;
  const murdle::Shape shape = murdle::shapeOf(tier);
  uint8_t cast[murdle::kMaxCats][murdle::kMaxItems];
  murdle::drawCast(seed, shape, cast);
  murdle::Puzzle puzzle;
  murdle::generate(tier, seed, cast, murdle::attrMasksFor(cast, shape), scratch, puzzle);
  return puzzle;
}

murdleui::GridLayout buildMurdleCase(Rendered& out, const murdleui::CaseModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  return murdleui::buildCase(screen, model).grid;
}

void testMurdleGridResolvesEveryCellItDrew() {
  // Walk every live square of the staircase, tap its centre, and demand the
  // pair back. An off-by-one in either axis marks somebody else's square, which
  // is invisible until a solved grid disagrees with the answer.
  for (const murdle::Tier tier : {murdle::Tier::Elementary, murdle::Tier::HardBoiled}) {
    murdle::Puzzle puzzle = murdleCase(tier, 4242u);
    murdle::Marks marks;
    marks.reset(puzzle.shape);

    Rendered out;
    murdleui::CaseModel model;
    model.puzzle = &puzzle;
    model.marks = &marks;
    model.face = murdleui::Face::Grid;
    const murdleui::GridLayout grid = buildMurdleCase(out, model);
    CHECK(grid.valid);

    int live = 0;
    for (int r = 0; r < grid.groups * grid.items; ++r) {
      for (int c = 0; c < grid.groups * grid.items; ++c) {
        const int x = grid.cellX(c) + grid.cell / 2;
        const int y = grid.cellY(r) + grid.cell / 2;
        murdleui::GridCell cell;
        const bool hit = murdleui::cellAt(grid, x, y, cell);
        if (!grid.blockLive(r / grid.items, c / grid.items)) {
          // The empty corner of the staircase is not a square.
          CHECK(!hit);
          continue;
        }
        ++live;
        CHECK(hit);
        if (!hit) continue;
        CHECK(cell.catA == grid.rowCat[r / grid.items]);
        CHECK(cell.catB == grid.colCat[c / grid.items]);
        CHECK(cell.itemA == r % grid.items);
        CHECK(cell.itemB == c % grid.items);
      }
    }
    // Three blocks at three categories, six at four; never a pair twice.
    CHECK(live == puzzle.shape.cats * (puzzle.shape.cats - 1) / 2 * grid.items * grid.items);
  }
}

void testMurdleGridEdgesAreLive() {
  // The dead-on-its-edges class of bug: a square that draws normally and only
  // answers taps in its middle. Checked at the far corners of the whole grid,
  // one pixel inside.
  murdle::Puzzle puzzle = murdleCase(murdle::Tier::HardBoiled, 77u);
  murdle::Marks marks;
  marks.reset(puzzle.shape);
  Rendered out;
  murdleui::CaseModel model;
  model.puzzle = &puzzle;
  model.marks = &marks;
  model.face = murdleui::Face::Grid;
  const murdleui::GridLayout grid = buildMurdleCase(out, model);

  murdleui::GridCell topLeft;
  CHECK(murdleui::cellAt(grid, grid.originX, grid.originY, topLeft));
  CHECK(topLeft.itemA == 0 && topLeft.itemB == 0);

  const int last = grid.groups * grid.items - 1;
  murdleui::GridCell bottomOfFirstColumn;
  CHECK(murdleui::cellAt(grid, grid.cellX(0) + grid.cell - 1, grid.cellY(last) + grid.cell - 1, bottomOfFirstColumn));
  CHECK(bottomOfFirstColumn.itemA == grid.items - 1);

  // And just outside is not a square.
  murdleui::GridCell outside;
  CHECK(!murdleui::cellAt(grid, grid.originX - 1, grid.originY, outside));
  CHECK(!murdleui::cellAt(grid, grid.originX, grid.originY - 1, outside));
}

void testMurdleRefusalDoesNotMoveTheGrid() {
  // Mario, 2026-09-04: the refusal line "moves the whole board which is bad
  // UX". It did, twice over -- the band was taken out of the top of the body
  // only when there was something to put in it, so the grid's origin dropped
  // AND its cell was re-measured against a shorter area. On this panel that is
  // a full refresh of the one surface being read by position.
  //
  // Mario, 2026-09-05: the fixed band was in the wrong place -- "on top of the
  // screen" -- and he wants it "between the board and between the bottom names
  // of the objects, people, places, and motives". So the band now sits BETWEEN
  // the grid and the key, and this test pins all three facts that made the move
  // safe: the grid does not move whether or not a notice shows (no-jump), the
  // band draws below the grid and above the key, and the key does not move.
  //
  // Every tier, because the cell size is the min of a width fit and a height
  // fit and only the height fit moves: a tier that happened to be height-bound
  // would shrink where the others do not.
  for (const murdle::Tier tier :
       {murdle::Tier::Elementary, murdle::Tier::Nosy, murdle::Tier::HardBoiled, murdle::Tier::Impossible}) {
    murdle::Puzzle puzzle = murdleCase(tier, 4242u);
    murdle::Marks marks;
    marks.reset(puzzle.shape);

    murdleui::CaseModel quiet;
    quiet.puzzle = &puzzle;
    quiet.marks = &marks;
    quiet.face = murdleui::Face::Grid;

    murdleui::CaseModel refused = quiet;
    // The only thing blockedLine can produce; see the reserved band in
    // buildCase and the measurement in host-tests/murdle.
    refused.notice = murdletext::kBlockedNotice;

    Rendered without;
    Rendered with;
    const murdleui::GridLayout before = buildMurdleCase(without, quiet);
    const murdleui::GridLayout after = buildMurdleCase(with, refused);

    CHECK(before.valid && after.valid);
    CHECK(after.originX == before.originX);
    CHECK(after.originY == before.originY);
    CHECK(after.cell == before.cell);
    CHECK(after.gutter == before.gutter);
    CHECK(after.headerH == before.headerH);

    // The bottom edge of the last grid cell, and the top of the first key row.
    // The band has to fall strictly between them: below the grid, above the
    // key. Reserving the band off the bottom of the grid's room puts it there.
    const int16_t gridCellsBottom = static_cast<int16_t>(after.originY + after.groups * after.items * after.cell);
    const int16_t lineH = with.target.lineHeight(toybox::kTileFont);
    int16_t firstKeyRowY = 0x7fff;
    for (const auto& run : with.target.texts) {
      if (run.text.find('=') != std::string::npos && run.rect.y < firstKeyRowY) firstKeyRowY = run.rect.y;
    }
    CHECK(firstKeyRowY != 0x7fff);  // the key really drew

    // The notice really drew, or every check above is satisfied by a screen
    // that simply threw the message away.
    int noticeRuns = 0;
    for (const auto& run : with.target.texts) {
      if (run.text.find(murdletext::kBlockedNotice) == std::string::npos) continue;
      ++noticeRuns;
      // BETWEEN THE GRID AND THE KEY. The band starts 8px under the last grid
      // cell -- the reserved gap it has always carried -- and its foot clears
      // the top of the first key row. Above the grid (the old placement) or
      // over the key both fail here.
      CHECK(run.rect.y == gridCellsBottom + 8);
      CHECK(run.rect.y >= gridCellsBottom);
      CHECK(run.rect.y + run.rect.height <= firstKeyRowY);
      // The box the wrap sees, tied to the number host-tests/murdle measures
      // the worst-case notice against rather than written down twice. This IS
      // the body width: paragraph() draws each line into the rect it was given.
      CHECK(run.rect.width == 448);
      // THE BAND IS ONE LINE. Reserved on every frame, so a second line is a
      // line of dead space on every frame of the face.
      CHECK(run.rect.height == lineH);
    }
    // One run, because the message is one line. Two runs is the wording that
    // wrapped, which is the other half of what made the band cost two lines.
    CHECK(noticeRuns == 1);

    // The quiet render says nothing in the band it reserved.
    for (const auto& run : without.target.texts) {
      CHECK(run.text.find(murdletext::kBlockedNotice) == std::string::npos);
    }

    // NO JUMP, proved on the drawn rects and not just the layout struct: the
    // only difference between the quiet render and the one carrying a notice is
    // the single notice run inserted between the grid and the key. Every other
    // run -- every grid label AND every key row -- is at a byte-identical rect,
    // so neither the grid nor the key moves when a tap is refused or cleared.
    std::vector<const FakeTarget::TextRun*> quietRuns;
    for (const auto& run : without.target.texts) quietRuns.push_back(&run);
    std::vector<const FakeTarget::TextRun*> loudRuns;
    for (const auto& run : with.target.texts) {
      if (run.text.find(murdletext::kBlockedNotice) != std::string::npos) continue;
      loudRuns.push_back(&run);
    }
    CHECK(loudRuns.size() == quietRuns.size());
    for (size_t i = 0; i < loudRuns.size() && i < quietRuns.size(); ++i) {
      CHECK(loudRuns[i]->text == quietRuns[i]->text);
      CHECK(loudRuns[i]->rect.x == quietRuns[i]->rect.x);
      CHECK(loudRuns[i]->rect.y == quietRuns[i]->rect.y);
      CHECK(loudRuns[i]->rect.width == quietRuns[i]->rect.width);
      CHECK(loudRuns[i]->rect.height == quietRuns[i]->rect.height);
    }

    // The key still gets room under the grid. The band is paid for out of that
    // slack, so this is the check that the payment did not empty it.
    int legendRows = 0;
    for (const auto& run : without.target.texts) {
      if (run.text.find('=') != std::string::npos) ++legendRows;
    }
    CHECK(legendRows >= puzzle.shape.cats * puzzle.shape.items);
  }
}

void testMurdleGridDrawsMarksItIsGiven() {
  murdle::Puzzle puzzle = murdleCase(murdle::Tier::Elementary, 5u);
  murdle::Marks marks;
  marks.reset(puzzle.shape);
  Rendered out;
  murdleui::CaseModel model;
  model.puzzle = &puzzle;
  model.marks = &marks;
  model.face = murdleui::Face::Grid;
  buildMurdleCase(out, model);
  // The whole grid is one hit region, not one per cell, or the 24-slot buffer
  // would be gone before the chrome got a look in.
  CHECK(!out.interactions.overflowed());
}

void testMurdleClueFaceIsPagedAndNeverOverflows() {
  // The densest screen in the app: four categories, the longest clue list, and
  // a pager. A control past the buffer limit draws normally and cannot be
  // tapped, with no log line.
  murdle::Puzzle puzzle = murdleCase(murdle::Tier::Impossible, 31u);
  murdle::Marks marks;
  marks.reset(puzzle.shape);
  for (int page = 0; page < 6; ++page) {
    Rendered out;
    murdleui::CaseModel model;
    model.puzzle = &puzzle;
    model.marks = &marks;
    model.face = murdleui::Face::Clues;
    model.page = page;
    const fui::DeviceContext ctx = device();
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(out.target, ctx, noInput, out.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    const murdleui::CaseReport report = murdleui::buildCase(screen, model);
    CHECK(!out.interactions.overflowed());
    // One page, even at Impossible. The cast used to be paged into the front
    // of this same stream, which is what made a case three or four pages deep;
    // it has its own face now, so twelve clues fit once. If a future change
    // makes clues longer this goes above one and the pager at the foot of the
    // face becomes reachable again -- which is the thing worth noticing, so
    // assert the floor rather than a fixed count.
    CHECK(report.pages >= 1);
    // A page past the end is clamped rather than drawn blank.
    CHECK(report.page < report.pages);
    CHECK(out.target.drew("ACCUSE"));
  }
}

void testMurdleSettingsPicksAnAbsoluteTier() {
  Rendered out;
  murdleui::SettingsModel model;
  model.tier = murdle::Tier::Elementary;
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  murdleui::buildSettings(screen, model);

  CHECK(out.target.drew("ELEMENTARY"));
  CHECK(out.target.drew("IMPOSSIBLE"));
  const FakeTarget::TextRun* hard = out.target.find("HARD BOILED");
  CHECK(hard != nullptr);
  if (hard != nullptr) {
    const fui::ActionEvent event = out.tap(hard->rect.x + 10, hard->rect.y + hard->rect.height / 2);
    CHECK(event.action == murdleui::ActionTier);
    // Absolute, not a step: the screen shows all four, so there is nothing to
    // walk and a delta would depend on where you already were.
    CHECK(event.value == static_cast<int>(murdle::Tier::HardBoiled));
  }
}

void testMurdleAccusationIsInertUntilComplete() {
  murdle::Puzzle puzzle = murdleCase(murdle::Tier::HardBoiled, 9u);
  murdleui::AccuseModel model;
  model.puzzle = &puzzle;

  Rendered empty;
  {
    const fui::DeviceContext ctx = device();
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(empty.target, ctx, noInput, empty.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    murdleui::buildAccuse(screen, model);
  }
  CHECK(!model.complete());
  const FakeTarget::TextRun* confirm = empty.target.find("THAT IS MY ACCUSATION");
  CHECK(confirm != nullptr);
  if (confirm != nullptr) {
    // It draws, dimmed, rather than disappearing -- and it must not act.
    const fui::ActionEvent event =
        empty.tap(confirm->rect.x + confirm->rect.width / 2, confirm->rect.y + confirm->rect.height / 2);
    CHECK(event.action == fui::NO_ACTION);
  }

  for (int c = 0; c < puzzle.shape.cats; ++c) model.picks[c] = 0;
  CHECK(model.complete());
  Rendered full;
  {
    const fui::DeviceContext ctx = device();
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(full.target, ctx, noInput, full.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    murdleui::buildAccuse(screen, model);
  }
  const FakeTarget::TextRun* live = full.target.find("THAT IS MY ACCUSATION");
  CHECK(live != nullptr);
  if (live != nullptr) {
    const fui::ActionEvent event = full.tap(live->rect.x + live->rect.width / 2, live->rect.y + live->rect.height / 2);
    CHECK(event.action == murdleui::ActionConfirm);
  }
}

void testMurdleMenuHeadlineIsTheDoorAcrossItsWidth() {
  Rendered out;
  murdleui::MenuModel model;
  model.hasCase = true;
  model.caseNumber = 3;
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  murdleui::buildMenu(screen, model);

  const FakeTarget::TextRun* headline = out.target.find("THE CASE");
  CHECK(headline != nullptr);
  if (headline != nullptr) {
    // Both far edges, because a headline hit-tested narrower than it draws is
    // the PLAY AGAIN bug wearing a different label.
    const int y = headline->rect.y + headline->rect.height / 2;
    CHECK(out.tap(headline->rect.x + 2, y).action == murdleui::ActionPlay);
    CHECK(out.tap(headline->rect.x + headline->rect.width - 2, y).action == murdleui::ActionPlay);
  }
  CHECK(out.target.drew("NEW CASE"));
  CHECK(!out.interactions.overflowed());
}

// --- connect four ----------------------------------------------------------

template <typename Model, void (*Build)(toybox::Screen&, const Model&)>
void buildC4(Rendered& out, const Model& model) {
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, device(), noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  Build(screen, model);
}

// The load-bearing one. The whole column is the target, so every pixel of it
// must resolve to that column and nothing outside it may.
void testTheColumnYouTapIsTheColumnTheRulesGet() {
  for (int column = 0; column < connectfour::kColumns; ++column) {
    const fui::Rect slot = c4ui::slotRect(device(), column);
    const fui::Rect bottom = c4ui::cellRect(device(), column, 0);
    const int probes[6][2] = {
        {slot.x, slot.y},
        {slot.x + slot.width - 1, slot.y},
        {slot.x, slot.y + slot.height - 1},
        {bottom.x, bottom.y},
        {bottom.x + bottom.width - 1, bottom.y + bottom.height - 1},
        {slot.x + slot.width / 2, (slot.y + bottom.y) / 2},
    };
    for (const auto& probe : probes) {
      CHECK(c4ui::columnAt(device(), probe[0], probe[1]) == column);
    }
  }
  // Each column is a distinct strip: neighbours never share a pixel.
  for (int column = 0; column + 1 < connectfour::kColumns; ++column) {
    const fui::Rect a = c4ui::cellRect(device(), column, 0);
    const fui::Rect b = c4ui::cellRect(device(), column + 1, 0);
    CHECK(a.x + a.width == b.x);
  }
}

// Row 0 is the bottom in the rules. If that flip ever inverts, discs pile
// downward from the ceiling and nothing else in the app would notice.
void testRowZeroIsDrawnAtTheBottom() {
  const fui::Rect floorCell = c4ui::cellRect(device(), 3, 0);
  const fui::Rect topCell = c4ui::cellRect(device(), 3, connectfour::kRows - 1);
  CHECK(floorCell.y > topCell.y);
  CHECK(floorCell.y - topCell.y == (connectfour::kRows - 1) * floorCell.height);
  // And the slot sits above everything, because that is where a disc goes in.
  CHECK(c4ui::slotRect(device(), 3).y < topCell.y);
}

void testTheConnectFourGridKeepsOffTheChrome() {
  const int capsuleY = 800 - toybox::kMargin - toybox::kPillHeight / 2;
  CHECK(c4ui::columnAt(device(), 240, capsuleY) == connectfour::kNoColumn);
  CHECK(c4ui::columnAt(device(), 240, toybox::kHeaderHeight / 2) == connectfour::kNoColumn);
  // And off the sides, where there is no column at all.
  const fui::Rect first = c4ui::cellRect(device(), 0, 0);
  CHECK(c4ui::columnAt(device(), first.x - 1, first.y) == connectfour::kNoColumn);
  const fui::Rect last = c4ui::cellRect(device(), connectfour::kColumns - 1, 0);
  CHECK(c4ui::columnAt(device(), last.x + last.width, last.y) == connectfour::kNoColumn);
  // The board clears the capsule.
  CHECK(last.y + last.height + toybox::kBoardFrame + toybox::kPillHeight + toybox::kGutter * 2 <= 800);
  CHECK(c4ui::slotRect(device(), 0).y >= toybox::kHeaderHeight);
}

void testTheBoardSaysWhoseDrop() {
  c4ui::BoardModel model;
  connectfour::start(model.game);
  model.open = connectfour::openColumns(model.game);
  model.yourTurn = true;

  Rendered mine;
  buildC4<c4ui::BoardModel, c4ui::buildBoard>(mine, model);
  CHECK(mine.target.drew("YOUR DROP"));
  CHECK(!mine.interactions.overflowed());

  model.yourTurn = false;
  Rendered theirs;
  buildC4<c4ui::BoardModel, c4ui::buildBoard>(theirs, model);
  CHECK(theirs.target.drew("THEIR DROP"));
  CHECK(!theirs.target.drew("YOUR DROP"));
}

void testTheConnectFourResultNamesTheOutcomeFromYourSeat() {
  c4ui::ResultModel won;
  connectfour::start(won.game);
  won.outcome = connectfour::Outcome::LightWins;
  won.seat = connectfour::kLight;
  Rendered a;
  buildC4<c4ui::ResultModel, c4ui::buildResult>(a, won);
  CHECK(a.target.drew("YOU WIN"));

  c4ui::ResultModel lost = won;
  lost.seat = connectfour::kDark;
  Rendered b;
  buildC4<c4ui::ResultModel, c4ui::buildResult>(b, lost);
  CHECK(b.target.drew("THEY WIN"));

  c4ui::ResultModel drawn = won;
  drawn.outcome = connectfour::Outcome::Draw;
  Rendered c;
  buildC4<c4ui::ResultModel, c4ui::buildResult>(c, drawn);
  CHECK(c.target.drew("A DRAW"));
}

// Card 247, Mario: "I dont get the change of the top row on connect 4 from
// circles to some kind of squares when the cpu is thinking, looks weird."
//
// The lip drew an available slot as a ring and an unavailable one as a filled
// RECT, while the comment over it said "the slot keeps its size and its place
// and loses only its solidity". A dithered square does not keep its place and
// lose only its solidity; it changes shape. On the opponent's turn no column
// has its waiting bit set, so all seven took that branch at once and the row
// read as a mode change rather than a state.
//
// Asked of the drawn fills rather than of a flag, because "is it round" is a
// pixel question: a disc is many one-pixel rows of differing widths, a rect is
// one fill as wide as it is tall.
void testTheConnectFourLipDimsWithoutChangingShape() {
  struct Slot {
    int rows = 0;
    int16_t widest = 0;
    int16_t narrowest = 32767;
    int16_t top = 32767;
    int16_t bottom = -32768;
    bool square = false;  // one fill covering the whole slot, corner to corner
    bool centred = true;  // every row centred on the same x
  };

  // The slot is the tappable column strip; the disc sits in the middle of it.
  // Gather every dithered DarkGray fill that lands inside one, which is what
  // the unavailable treatment paints and nothing else on the board does.
  const auto slotsOf = [](const Rendered& out) {
    std::vector<Slot> slots(static_cast<size_t>(connectfour::kColumns));
    for (int column = 0; column < connectfour::kColumns; ++column) {
      const fui::Rect box = c4ui::slotRect(device(), column);
      Slot& slot = slots[static_cast<size_t>(column)];
      int16_t widestCentre = 0;
      for (size_t i = 0; i < out.target.fills.size(); ++i) {
        const fui::Paint paint = out.target.fillPaints[i];
        if (paint.kind != fui::PaintKind::Dither || paint.color != fui::Color::DarkGray) continue;
        const fui::Rect r = out.target.fills[i];
        if (r.x < box.x || r.x + r.width > box.x + box.width) continue;
        if (r.y < box.y || r.y + r.height > box.y + box.height) continue;
        ++slot.rows;
        if (r.width > slot.widest) {
          slot.widest = r.width;
          widestCentre = static_cast<int16_t>(r.x + r.width / 2);
        }
        if (r.width < slot.narrowest) slot.narrowest = r.width;
        if (r.y < slot.top) slot.top = r.y;
        if (r.y + r.height > slot.bottom) slot.bottom = static_cast<int16_t>(r.y + r.height);
        if (r.height >= r.width) slot.square = true;
      }
      for (size_t i = 0; i < out.target.fills.size(); ++i) {
        const fui::Paint paint = out.target.fillPaints[i];
        if (paint.kind != fui::PaintKind::Dither || paint.color != fui::Color::DarkGray) continue;
        const fui::Rect r = out.target.fills[i];
        if (r.x < box.x || r.x + r.width > box.x + box.width) continue;
        if (r.y < box.y || r.y + r.height > box.y + box.height) continue;
        if (r.x + r.width / 2 != widestCentre) slot.centred = false;
      }
    }
    return slots;
  };

  const auto checkDisc = [](const Slot& slot) {
    // Many rows, not one block: this is the assertion the rect fails.
    CHECK(slot.rows > 8);
    CHECK(!slot.square);
    // Round: the rows are not all the same width, and they are stacked on one
    // axis. A stack of equal rows is a rectangle drawn the slow way.
    CHECK(slot.narrowest < slot.widest);
    CHECK(slot.centred);
    // AND IT STILL OCCUPIES THE SLOT. The bug this branch already fixed was a
    // control that vanished; a disc that shrank to a dot would be the same bug
    // wearing a different shape. Its extent is the diameter it draws at.
    CHECK(slot.widest >= 30);
    CHECK(slot.bottom - slot.top >= 30);
  };

  // THEIR turn: every column takes the unavailable branch at once, which is the
  // frame the card is about.
  c4ui::BoardModel theirs;
  connectfour::start(theirs.game);
  theirs.open = connectfour::openColumns(theirs.game);
  theirs.yourTurn = false;
  Rendered t;
  buildC4<c4ui::BoardModel, c4ui::buildBoard>(t, theirs);
  const std::vector<Slot> onTheirTurn = slotsOf(t);
  for (int column = 0; column < connectfour::kColumns; ++column) {
    checkDisc(onTheirTurn[static_cast<size_t>(column)]);
  }

  // YOUR turn with one column FULL: the same branch, one slot at a time. This
  // is the case the comment was written about and it was square all along --
  // never seven at once, which is why nobody saw it.
  c4ui::BoardModel mine;
  connectfour::start(mine.game);
  for (int i = 0; i < connectfour::kRows; ++i) CHECK(connectfour::drop(mine.game, 2));
  mine.open = connectfour::openColumns(mine.game);
  mine.yourTurn = true;
  CHECK((mine.open & (1u << 2)) == 0);
  Rendered m;
  buildC4<c4ui::BoardModel, c4ui::buildBoard>(m, mine);
  const std::vector<Slot> onMyTurn = slotsOf(m);
  checkDisc(onMyTurn[2]);
  // And an open column is untouched by the dimmed treatment -- otherwise the
  // check above would pass on a lip that dithered everything.
  for (int column = 0; column < connectfour::kColumns; ++column) {
    if (column == 2) continue;
    CHECK(onMyTurn[static_cast<size_t>(column)].rows == 0);
  }
}

// A board full of discs is a lot of registered controls if anyone ever
// registers them. Forty-two cells plus seven slots is well past the
// twenty-four slot cap, so this asserts the arithmetic path is really being
// taken rather than the buffer silently dropping half the board.
void testAFullBoardDoesNotOverflowTheInteractionBuffer() {
  c4ui::BoardModel model;
  connectfour::start(model.game);
  uint32_t rng = 0x2468ACE0u;
  while (!connectfour::over(model.game)) {
    int legal[connectfour::kColumns];
    int count = 0;
    for (int c = 0; c < connectfour::kColumns; ++c) {
      if (connectfour::canDrop(model.game, c)) legal[count++] = c;
    }
    rng = rng * 1664525u + 1013904223u;
    connectfour::drop(model.game, legal[rng % static_cast<uint32_t>(count)]);
  }
  model.open = connectfour::openColumns(model.game);
  Rendered out;
  buildC4<c4ui::BoardModel, c4ui::buildBoard>(out, model);
  CHECK(!out.interactions.overflowed());
}

// --- go --------------------------------------------------------------------

template <typename Model, void (*Build)(toybox::Screen&, const Model&)>
void buildGo(Rendered& out, const Model& model) {
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, device(), noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  Build(screen, model);
}

// The load-bearing one. A hundred and sixty nine points do not fit the
// interaction table, so the board is hit-tested arithmetically from the
// geometry that drew it, and the two have to be exact inverses or a tap plays
// somewhere else.
//
// Go's version is harder than a squared board's in one specific way: a point is
// a CROSSING, and the quadrant around it belongs to it. Computing a small
// target on each line instead leaves dead gutters between the points, which on
// a touch board reads as the game ignoring taps.
//
// Both boards, because the pitch and the pad differ and a nine by nine number
// left in a thirteen by thirteen path plays a stone four lines away.
void testThePointYouTapIsThePointTheRulesGet() {
  for (const int size : {go::kSmallSize, go::kLargeSize}) {
    for (int point = 0; point < size * size; ++point) {
      int16_t cx = 0;
      int16_t cy = 0;
      goui::stoneCentre(device(), size, point, cx, cy);
      int got = -1;
      CHECK(goui::pointAt(device(), size, cx, cy, got));
      CHECK(got == point);

      // And the whole quadrant around it, up to but not including the halfway
      // line to the neighbour.
      const int16_t reach = static_cast<int16_t>(goui::stoneRadius(size));
      const int probes[4][2] = {
          {cx - reach, cy - reach}, {cx + reach, cy - reach}, {cx - reach, cy + reach}, {cx + reach, cy + reach}};
      for (const auto& probe : probes) {
        int near = -1;
        if (!goui::pointAt(device(), size, probe[0], probe[1], near)) continue;
        CHECK(near == point);
      }
    }
  }
}

void testTheBoardKeepsOffTheChromeAndTheSeats() {
  for (const int size : {go::kSmallSize, go::kLargeSize}) {
    int got = -1;
    // The header, the seat bands and the PASS row are not the board.
    CHECK(!goui::pointAt(device(), size, 240, toybox::kHeaderHeight / 2, got));
    CHECK(!goui::pointAt(device(), size, 240, 800 - toybox::kMargin - toybox::kPillHeight / 2, got));

    int16_t cx = 0;
    int16_t cy = 0;
    goui::stoneCentre(device(), size, go::pointAt(size, 0, 0), cx, cy);
    CHECK(cy - goui::stoneRadius(size) > toybox::kChromeHeight);
    goui::stoneCentre(device(), size, go::pointAt(size, size - 1, size - 1), cx, cy);
    CHECK(cy + goui::stoneRadius(size) < 800 - toybox::kMargin - toybox::kPillHeight);

    // Both boards occupy the SAME square, which is what keeps every other
    // element on the screen in one place across the two.
    int16_t topLeftX = 0;
    int16_t topLeftY = 0;
    int16_t bottomRightX = 0;
    int16_t bottomRightY = 0;
    goui::stoneCentre(device(), size, go::pointAt(size, 0, 0), topLeftX, topLeftY);
    goui::stoneCentre(device(), size, go::pointAt(size, size - 1, size - 1), bottomRightX, bottomRightY);
    CHECK(bottomRightX - topLeftX == (size == go::kSmallSize ? 49 * 8 : 33 * 12));
    CHECK(bottomRightY - topLeftY == bottomRightX - topLeftX);
  }
}

void testTheBoardSaysWhoseMoveAndWhatIsWrongWithTheMove() {
  goui::BoardModel model;
  go::reset(model.game);
  model.yourTurn = true;

  Rendered mine;
  buildGo<goui::BoardModel, goui::buildBoard>(mine, model);
  CHECK(mine.target.drew("PASS"));

  // The two cautions are the whole value of placing a stone in two taps: they
  // are the only moment a warning can reach the player before the stone exists.
  model.caution = go::Caution::FillsOwnEye;
  Rendered eye;
  buildGo<goui::BoardModel, goui::buildBoard>(eye, model);
  CHECK(eye.target.drew("THAT FILLS YOUR OWN EYE"));

  model.caution = go::Caution::SelfAtari;
  Rendered atari;
  buildGo<goui::BoardModel, goui::buildBoard>(atari, model);
  CHECK(atari.target.drew("THAT STONE WOULD BE IN ATARI"));
  CHECK(!atari.target.drew("THAT FILLS YOUR OWN EYE"));

  // And the one message that explains a screen the player did not ask for. The
  // machine refuses a count it disagrees with and the game resumes; a board
  // that reappears saying nothing reads as a fault rather than as a rule.
  model.caution = go::Caution::None;
  model.disagreed = true;
  Rendered back;
  buildGo<goui::BoardModel, goui::buildBoard>(back, model);
  CHECK(back.target.drew("IT DISAGREES. KEEP PLAYING."));
}

void testTheCountScreenOffersBothWaysOut() {
  goui::CountModel model;
  go::reset(model.game);
  model.game.stage = static_cast<uint8_t>(go::Stage::Scoring);
  Rendered out;
  buildGo<goui::CountModel, goui::buildCount>(out, model);
  // Accepting the count and playing on are BOTH doors, because a player who
  // passed too early has no other way back and that is the common beginner
  // mistake.
  CHECK(out.target.drew("ACCEPT"));
  CHECK(out.target.drew("PLAY ON"));
  CHECK(out.target.drew("TAP A DEAD GROUP"));
}

void testTheResultNamesTheWinnerFromYourSeat() {
  goui::ResultModel model;
  go::reset(model.game);
  model.game.stage = static_cast<uint8_t>(go::Stage::Over);
  model.seat = go::kBlack;
  model.blackHalves = 90;
  model.whiteHalves = 75;

  Rendered won;
  buildGo<goui::ResultModel, goui::buildResult>(won, model);
  CHECK(won.target.drew("YOU WIN"));

  model.seat = go::kWhite;
  Rendered lost;
  buildGo<goui::ResultModel, goui::buildResult>(lost, model);
  CHECK(lost.target.drew("THEY WIN"));
  CHECK(!lost.target.drew("YOU WIN"));

  // Two people sharing one device have no "you", so the headline names the
  // colour instead. Saying YOU WIN to a pair of players names the wrong one.
  model.sharedDevice = true;
  Rendered shared;
  buildGo<goui::ResultModel, goui::buildResult>(shared, model);
  CHECK(shared.target.drew("BLACK WINS"));
  CHECK(!shared.target.drew("YOU WIN"));
  CHECK(!shared.target.drew("THEY WIN"));
}

void testTheSettingsRowsSayWhatTheyAre() {
  goui::SettingsModel model;
  model.opponent = go::Opponent::Computer;
  model.level = go::Level::Medium;
  Rendered computer;
  buildGo<goui::SettingsModel, goui::buildSettings>(computer, model);
  CHECK(computer.target.drew("OPPONENT"));
  CHECK(computer.target.drew("COMPUTER"));
  CHECK(computer.target.drew("MEDIUM"));
  CHECK(computer.target.drew("YOU PLAY"));
  // The handicap and the board are rows of their own. The handicap used to be a
  // property of the level, so EASY meant "weaker AND two free stones" and
  // neither half could be had without the other.
  CHECK(computer.target.drew("HANDICAP"));
  CHECK(computer.target.drew("NONE"));
  CHECK(computer.target.drew("BOARD"));
  CHECK(computer.target.drew("9x9"));

  model.handicap = 3;
  model.boardSize = go::kLargeSize;
  Rendered spotted;
  buildGo<goui::SettingsModel, goui::buildSettings>(spotted, model);
  CHECK(spotted.target.drew("3 STONES"));
  CHECK(spotted.target.drew("13x13"));
  model.handicap = 0;
  model.boardSize = go::kSmallSize;

  // Two people sharing the device: the machine's rows dim rather than vanish,
  // so the list does not jump under the finger and the row still says what it
  // would do.
  model.opponent = go::Opponent::Human;
  Rendered humans;
  buildGo<goui::SettingsModel, goui::buildSettings>(humans, model);
  CHECK(humans.target.drew("2 PLAYERS"));
  CHECK(humans.target.drew("LEVEL"));
  CHECK(humans.target.drew("YOU PLAY"));
  CHECK(humans.target.drew("HANDICAP"));
  // The board is the one machine-independent row: two people sharing a device
  // choose it too.
  CHECK(humans.target.drew("BOARD"));
  CHECK(humans.target.drew("9x9"));
}

void testTheFrontDoorIsThreeDoors() {
  goui::MenuModel model;
  Rendered fresh;
  buildGo<goui::MenuModel, goui::buildMenu>(fresh, model);
  CHECK(fresh.target.drew("PLAY"));
  CHECK(fresh.target.drew("PLAY NEARBY"));
  CHECK(fresh.target.drew("SETTINGS"));
  CHECK(fresh.target.drew("NO GAMES YET"));
  // Nothing to throw away yet, so no trash button: a destructive control
  // offered on a device that has never played is a control that can only be
  // tapped by mistake.
  CHECK(!fresh.has(goui::ActionDiscard));

  // A part-played game is RESUMED, not thrown away. Starting a new one from the
  // front door with no warning is how a player loses the game they left on the
  // train -- so the row resumes, and a square on its END throws it away.
  go::Game live;
  go::reset(live, go::kLargeSize);
  CHECK(go::play(live, go::pointAt(go::kLargeSize, 6, 6)));
  uint8_t points[go::kMaxPoints] = {};
  for (int i = 0; i < live.points(); ++i) points[i] = live.at(i);

  model.inProgress = true;
  model.boardPoints = points;
  model.boardSize = live.size;
  model.moveNumber = live.moveNumber;
  Rendered resumed;
  buildGo<goui::MenuModel, goui::buildMenu>(resumed, model);
  CHECK(resumed.target.drew("RESUME GAME"));
  CHECK(resumed.has(goui::ActionDiscard));
  // And the front door shows the game you are IN, not a blank space until the
  // first one is over.
  CHECK(resumed.target.drew("IN PROGRESS   13x13   MOVE 1"));

  // With no game running it falls back to the last one finished.
  goui::MenuModel after;
  uint8_t finished[go::kMaxPoints] = {};
  finished[0] = go::kBlack;
  after.hasHistory = true;
  after.boardPoints = finished;
  after.boardSize = go::kSmallSize;
  after.lastWon = true;
  after.lastMarginHalves = 11;
  after.wins = 1;
  Rendered over;
  buildGo<goui::MenuModel, goui::buildMenu>(over, after);
  CHECK(over.target.drew("LAST GAME: WON BY 5.5"));
  CHECK(!over.has(goui::ActionDiscard));
}

// --- hex --------------------------------------------------------------------

template <typename Model, void (*Build)(toybox::Screen&, const Model&)>
void buildHex(Rendered& out, const Model& model) {
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, device(), noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  Build(screen, model);
}

// The load-bearing one. A hundred and twenty one cells do not fit the
// interaction table, so the board is hit-tested arithmetically from the
// geometry that drew it, and the two have to be exact inverses or a tap places
// a stone somewhere else.
//
// Hex's version is harder than a squared board's and harder than go's, because
// a hexagonal lattice is not a grid: the inverse is a fractional axial
// coordinate put through cube rounding, and rounding the row and the column
// independently instead claims the RHOMBUS of four centres rather than the
// hexagon. That is wrong by up to a third of a cell along every slanted edge,
// which is most of the board.
void testTheHexCellYouTapIsTheCellTheRulesGet() {
  const hexui::Layout layout = hexui::boardLayout(device());
  for (int cell = 0; cell < hex::kCells; ++cell) {
    int16_t cx = 0;
    int16_t cy = 0;
    hexui::cellCentre(layout, cell, cx, cy);
    int got = -1;
    CHECK(hexui::cellAt(layout, cx, cy, got));
    CHECK(got == cell);

    // And the rest of the hexagon with it. These six probes sit inside every
    // edge -- the four slanted ones at (a, h/2) and the two points at (2a, 0)
    // -- so between them they cover the directions a finger misses in.
    const int probes[6][2] = {{cx - layout.a, cy - layout.h / 2}, {cx + layout.a, cy - layout.h / 2},
                              {cx - layout.a, cy + layout.h / 2}, {cx + layout.a, cy + layout.h / 2},
                              {cx - 2 * layout.a + 2, cy},        {cx + 2 * layout.a - 2, cy}};
    for (const auto& probe : probes) {
      int near = -1;
      CHECK(hexui::cellAt(layout, probe[0], probe[1], near));
      CHECK(near == cell);
    }
  }

  // Every cell is reachable and no two share a centre, which is the other half
  // of "exact inverse": a mapping that sent two cells to one pixel would pass
  // the walk above in one direction and be useless in the other.
  bool seen[hex::kCells] = {};
  for (int cell = 0; cell < hex::kCells; ++cell) {
    int16_t cx = 0;
    int16_t cy = 0;
    hexui::cellCentre(layout, cell, cx, cy);
    int got = -1;
    hexui::cellAt(layout, cx, cy, got);
    CHECK(!seen[got]);
    seen[got] = true;
  }
}

void testTheHexBoardRunsCornerToCornerAndClearsTheChrome() {
  const hexui::Layout layout = hexui::boardLayout(device());
  const int16_t radius = hexui::stoneRadius(layout);
  CHECK(radius > 12);

  // Corner to corner: cell (0,0) is at the top left of the box and (10,10) at
  // the bottom right, which is what makes the rhombus fill a PORTRAIT panel
  // rather than a band across the middle of it.
  int16_t topLeftX = 0;
  int16_t topLeftY = 0;
  int16_t bottomRightX = 0;
  int16_t bottomRightY = 0;
  hexui::cellCentre(layout, hex::cellAt(0, 0), topLeftX, topLeftY);
  hexui::cellCentre(layout, hex::cellAt(10, 10), bottomRightX, bottomRightY);
  CHECK(bottomRightX > topLeftX);
  CHECK(bottomRightY > topLeftY);
  // And it is TALLER than it is wide, which is the whole argument for drawing
  // the hexagons flat-top: the conventional pointy-top layout is width-bound
  // and would leave most of this panel empty.
  CHECK(bottomRightY - topLeftY > bottomRightX - topLeftX);

  // Every one of the 121 cells sits clear of the chrome and inside the panel,
  // stone and all.
  for (int cell = 0; cell < hex::kCells; ++cell) {
    int16_t cx = 0;
    int16_t cy = 0;
    hexui::cellCentre(layout, cell, cx, cy);
    CHECK(cy - layout.h >= toybox::kChromeHeight);
    CHECK(cy + layout.h <= device().height);
    CHECK(cx - 2 * layout.a >= 0);
    CHECK(cx + 2 * layout.a <= device().width);
  }

  // The chrome is not the board, and neither is the paper below it. A tap that
  // lands on the header must not place a stone. The mid-line comes from the
  // device, not from 240: this file's own rule, and the board it is testing
  // takes both extents the same way.
  const int16_t midX = static_cast<int16_t>(device().width / 2);
  int got = -1;
  CHECK(!hexui::cellAt(layout, midX, toybox::kHeaderHeight / 2, got));
  CHECK(!hexui::cellAt(layout, midX, device().height - 4, got));

  // And every pixel of every control the notches hold. This is the assertion
  // that was missing when "PLAY AG..." shipped: the board is hit-tested from
  // geometry BEFORE the interaction table is routed, so a control the rhombus
  // overlaps is a control whose taps place a stone instead -- drawn, listed in
  // the table, and unreachable. A screenshot caught the elision; nothing at all
  // would have caught the overlap.
  //
  // Walked point by point rather than corner by corner, because the boundary
  // this clears is a ZIGZAG of hexagon edges: four corners miss the tooth
  // between them, which is exactly the shape that would creep back.
  const fui::Rect notches[] = {hexui::theirCardRect(layout), hexui::yourCardRect(layout),
                               hexui::againButtonRect(layout), hexui::doneButtonRect(layout)};
  int probed = 0;
  int overlapped = 0;
  for (const fui::Rect& box : notches) {
    CHECK(box.width > 0 && box.height > 0);
    for (int16_t y = box.y; y < box.bottom(); ++y) {
      for (int16_t x = box.x; x < box.right(); ++x) {
        ++probed;
        int cell = -1;
        if (!hexui::cellAt(layout, x, y, cell)) continue;
        // Reported once, with the point, because "a control overlaps the board"
        // is unactionable and "(264,103) is cell 5" is a number to move.
        if (overlapped == 0) {
          std::printf("      hex notch: (%d,%d) inside a control is cell %d\n", static_cast<int>(x),
                      static_cast<int>(y), cell);
        }
        ++overlapped;
      }
    }
  }
  // Before believing the probe said no, prove the probe can say yes: a loop
  // over four empty rects is silent in exactly the same way as a clean one.
  CHECK(probed > 20000);
  CHECK(overlapped == 0);
}

void testTheHexBoardNamesBothSeatsAndTheirEdges() {
  hexui::BoardModel model;
  hex::reset(model.game);
  model.seat = hex::kBlack;
  model.opponentName = "MARIO";

  Rendered out;
  buildHex<hexui::BoardModel, hexui::buildBoard>(out, model);
  CHECK(out.target.drew("YOU"));
  CHECK(out.target.drew("MARIO"));
  // The edges are named in WORDS, not left to the border strips. A player who
  // has to work out which pair is theirs from two shades of bar is a player who
  // plays a move for the wrong goal, and there is no taking it back.
  CHECK(out.target.drew("TOP TO BOTTOM"));
  CHECK(out.target.drew("LEFT TO RIGHT"));
  CHECK(!out.interactions.overflowed());

  // Thinking is said in the band, because the board is the whole panel and
  // there is no status line under it to put it in.
  model.thinking = true;
  Rendered busy;
  buildHex<hexui::BoardModel, hexui::buildBoard>(busy, model);
  CHECK(busy.target.drew("THINKING"));

  // Two people sharing one device have no "you": the cards name the colours.
  model.thinking = false;
  model.sharedDevice = true;
  model.opponentName = nullptr;
  Rendered shared;
  buildHex<hexui::BoardModel, hexui::buildBoard>(shared, model);
  CHECK(shared.target.drew("BLACK"));
  CHECK(shared.target.drew("WHITE"));
  CHECK(!shared.target.drew("YOU"));
}

void testTheHexResultNamesTheWinnerFromYourSeat() {
  hexui::ResultModel model;
  hex::reset(model.game);
  for (int row = 0; row < hex::kSize; ++row) {
    model.game.toMove = hex::kBlack;
    hex::play(model.game, hex::cellAt(row, 5));
  }
  CHECK(model.game.winner == hex::kBlack);
  CHECK(hex::winningChain(model.game, model.chain));

  model.seat = hex::kBlack;
  Rendered won;
  buildHex<hexui::ResultModel, hexui::buildResult>(won, model);
  CHECK(won.target.drew("YOU WIN"));
  // Both doors, and both of them tappable: PLAY AGAIN sitting where the
  // opponent's card was is the one place on this screen with room for them.
  CHECK(won.has(hexui::ActionAgain));
  CHECK(won.has(hexui::ActionDone));
  CHECK(won.target.drew("PLAY AGAIN"));
  CHECK(won.target.drew("DONE"));
  CHECK(!won.interactions.overflowed());

  model.seat = hex::kWhite;
  Rendered lost;
  buildHex<hexui::ResultModel, hexui::buildResult>(lost, model);
  CHECK(lost.target.drew("THEY WIN"));
  CHECK(!lost.target.drew("YOU WIN"));

  // Two people sharing one device have no "you", so the headline names the
  // colour instead. Saying YOU WIN to a pair of players names the wrong one.
  model.sharedDevice = true;
  Rendered shared;
  buildHex<hexui::ResultModel, hexui::buildResult>(shared, model);
  CHECK(shared.target.drew("BLACK WINS"));
  CHECK(!shared.target.drew("YOU WIN"));
  CHECK(!shared.target.drew("THEY WIN"));
}

void testTheHexSettingsRowsSayWhatTheyAre() {
  hexui::SettingsModel model;
  model.opponent = hex::Opponent::Computer;
  model.level = hex::Level::Normal;
  Rendered computer;
  buildHex<hexui::SettingsModel, hexui::buildSettings>(computer, model);
  CHECK(computer.target.drew("OPPONENT"));
  CHECK(computer.target.drew("COMPUTER"));
  CHECK(computer.target.drew("LEVEL"));
  CHECK(computer.target.drew("NORMAL"));
  CHECK(computer.target.drew("YOU PLAY"));
  CHECK(computer.target.drew("BLACK"));

  model.playAs = hex::kWhite;
  model.level = hex::Level::Hard;
  Rendered white;
  buildHex<hexui::SettingsModel, hexui::buildSettings>(white, model);
  CHECK(white.target.drew("WHITE"));
  CHECK(white.target.drew("HARD"));

  // There is no BOARD row and there must not be one: eleven is the only size
  // this game is played at here. And there is no SWAP row either -- the pie
  // rule is a decided trade, not a setting somebody can turn on.
  CHECK(!computer.target.drew("BOARD"));
  CHECK(!computer.target.drew("SWAP"));

  // Two people sharing the device: the machine's rows dim rather than vanish,
  // so the list does not jump under the finger and the row still says what it
  // would do.
  model.opponent = hex::Opponent::Human;
  Rendered humans;
  buildHex<hexui::SettingsModel, hexui::buildSettings>(humans, model);
  CHECK(humans.target.drew("2 PLAYERS"));
  CHECK(humans.target.drew("LEVEL"));
  CHECK(humans.target.drew("YOU PLAY"));
}

void testTheHexFrontDoorIsThreeDoors() {
  hexui::MenuModel model;
  Rendered fresh;
  buildHex<hexui::MenuModel, hexui::buildMenu>(fresh, model);
  CHECK(fresh.target.drew("PLAY"));
  CHECK(fresh.target.drew("PLAY NEARBY"));
  CHECK(fresh.target.drew("SETTINGS"));
  CHECK(fresh.target.drew("NO GAMES"));
  CHECK(fresh.target.drew("PLAYED YET"));
  CHECK(!fresh.interactions.overflowed());

  // A part-played game is RESUMED, not thrown away, and the front door draws
  // the game you are IN rather than a blank space until the first one is over.
  hex::Game live;
  hex::reset(live);
  CHECK(hex::play(live, hex::cellAt(5, 5)));
  CHECK(hex::play(live, hex::cellAt(4, 6)));
  model.inProgress = true;
  model.boardCells = live.cell;
  Rendered resumed;
  buildHex<hexui::MenuModel, hexui::buildMenu>(resumed, model);
  CHECK(resumed.target.drew("RESUME GAME"));

  // With no game running it falls back to the last one finished.
  hexui::MenuModel after;
  hex::Game finished;
  hex::reset(finished);
  after.boardCells = finished.cell;
  after.wins = 1;
  Rendered over;
  buildHex<hexui::MenuModel, hexui::buildMenu>(over, after);
  CHECK(over.target.drew("1 PLAYED"));
  CHECK(over.target.drew("1 WON"));
}

// Mario's notes on the Hex screens, 2026-09-28, one test each. Every one of
// these fails on the screens as they arrived from the fork.

// "The edge seems discontinuous, make it look continuous, no gaps." Each border
// edge used to be its own bar pushed straight out from its edge, so every joint
// of the staircase left a notch. Now the strips are mitred: the outer corner a
// strip ends on is the outer corner the next one starts from, all the way round.
void checkHexBorderIsOneBand(const hexui::Layout& layout) {
  hexui::BorderStrip strips[hexui::kMaxBorderStrips];
  const int count = hexui::borderStrips(layout, strips);
  int edges = 0;
  for (int cell = 0; cell < hex::kCells; ++cell) {
    for (int dir = 0; dir < 6; ++dir) {
      if (hex::neighbour(cell, dir) == hex::kNoCell) ++edges;
    }
  }
  CHECK(edges > 40);
  CHECK(count == edges);

  int joined = 0;
  for (int i = 0; i < count; ++i) {
    int next = -1;
    for (int j = 0; j < count; ++j) {
      if (strips[j].from.x == strips[i].to.x && strips[j].from.y == strips[i].to.y) next = j;
    }
    CHECK(next >= 0);
    if (next < 0) continue;
    if (strips[next].outFrom.x == strips[i].outTo.x && strips[next].outFrom.y == strips[i].outTo.y) {
      ++joined;
    } else if (joined == i) {
      std::printf("      hex band: strip %d ends at (%d,%d), the next starts at (%d,%d)\n", i, strips[i].outTo.x,
                  strips[i].outTo.y, strips[next].outFrom.x, strips[next].outFrom.y);
    }
    // And the band is outside the board: its outer corners are on no cell.
    int cell = -1;
    CHECK(!hexui::cellAt(layout, strips[i].outTo.x, strips[i].outTo.y, cell));
  }
  CHECK(joined == count);
}

void testTheHexBorderIsOneBandRoundTheBoard() {
  checkHexBorderIsOneBand(hexui::boardLayout(device()));
  // The front door's miniature is drawn by the same code at a smaller size.
  hexui::Layout mini;
  mini.a = 6;
  mini.h = 10;
  mini.left = 138;
  mini.top = 150;
  checkHexBorderIsOneBand(mini);

  // Black's band is drawn AFTER the cells. Drawn first, each hexagon's paper
  // fill nibbled its inner edge, which is the ragged inside of the slanted
  // strips. Every black triangle on this screen is band; every white one is a
  // cell or White's paper strip.
  hexui::BoardModel model;
  hex::reset(model.game);
  Rendered out;
  buildHex<hexui::BoardModel, hexui::buildBoard>(out, model);
  int lastWhite = -1;
  int firstBlack = -1;
  for (size_t i = 0; i < out.target.triangles.size(); ++i) {
    const auto& t = out.target.triangles[i];
    if (t.color == fui::Color::White) lastWhite = static_cast<int>(i);
    if (t.color == fui::Color::Black && firstBlack < 0) firstBlack = static_cast<int>(i);
  }
  CHECK(firstBlack >= 0);
  CHECK(firstBlack > lastWhite);
}

// "This needs better centering", on both seat cards. The stone sat thirty
// pixels from the card's left edge and the text started at a fixed fifty-six,
// so every card had a strip of empty card on the right; and each line was
// centred in its own half, which left the name riding high over the stone.
void testTheHexSeatCardIsCentredAsOneGroup() {
  const hexui::Layout layout = hexui::boardLayout(device());
  Rendered out;
  struct Card {
    fui::Rect box;
    const char* who;
    const char* edges;
  };
  const Card cards[] = {{hexui::theirCardRect(layout), "THEM", "LEFT TO RIGHT"},
                        {hexui::yourCardRect(layout), "YOU", "TOP TO BOTTOM"},
                        {hexui::theirCardRect(layout), "PORCUPINE", "TOP TO BOTTOM"}};
  for (const Card& card : cards) {
    const hexui::SeatCardLayout at = hexui::seatCardLayout(out.target, card.box, card.who, card.edges);
    fui::TextStyle name;
    name.font = toybox::kUiFont;
    fui::TextStyle edges;
    edges.font = toybox::kTileFont;
    const int16_t nameWidth = out.target.measureText(name.font, card.who, name).width;
    const int16_t edgesWidth = out.target.measureText(edges.font, card.edges, edges).width;
    const int16_t textRight = static_cast<int16_t>(at.name.x + (nameWidth > edgesWidth ? nameWidth : edgesWidth));
    const int leftMargin = at.stoneX - hexui::kCardStoneRadius - card.box.x;
    const int rightMargin = card.box.right() - textRight;
    if (std::abs(leftMargin - rightMargin) > 1) {
      std::printf("      hex card %s: %d px left of the group, %d right\n", card.who, leftMargin, rightMargin);
    }
    CHECK(std::abs(leftMargin - rightMargin) <= 1);
    CHECK(at.name.x >= at.stoneX + hexui::kCardStoneRadius);
    CHECK(at.edges.x == at.name.x);

    const int capTop = at.name.y + (toybox::kUiCut.ascender - toybox::kUiCut.inkHeight);
    const int capBottom = at.edges.y + toybox::kTileCut.ascender;
    CHECK(std::abs((capTop - card.box.y) - (card.box.bottom() - capBottom)) <= 1);
    CHECK(at.stoneY == card.box.y + card.box.height / 2);
  }

  // And the board draws from that layout rather than a copy of it.
  hexui::BoardModel model;
  hex::reset(model.game);
  Rendered board;
  buildHex<hexui::BoardModel, hexui::buildBoard>(board, model);
  const hexui::SeatCardLayout them =
      hexui::seatCardLayout(board.target, hexui::theirCardRect(layout), "THEM", "LEFT TO RIGHT");
  bool found = false;
  for (const auto& run : board.target.texts) {
    if (run.text != "THEM") continue;
    found = true;
    CHECK(run.rect.x == them.name.x && run.rect.y == them.name.y);
  }
  CHECK(found);
}

// "Too close to the board... remove the bottom block that says YOU because the
// game is done, and move the done button to where that block is." The doors now
// take the two cards' places, each keeping clear of the board's band.
double hexDistanceToRect(const double x, const double y, const fui::Rect& r) {
  const double dx = x < r.x ? r.x - x : (x > r.right() ? x - r.right() : 0.0);
  const double dy = y < r.y ? r.y - y : (y > r.bottom() ? y - r.bottom() : 0.0);
  return std::sqrt(dx * dx + dy * dy);
}

double hexClearance(const hexui::Layout& layout, const fui::Rect& box) {
  hexui::BorderStrip strips[hexui::kMaxBorderStrips];
  const int count = hexui::borderStrips(layout, strips);
  double nearest = 1e9;
  for (int i = 0; i < count; ++i) {
    const fui::Point corners[4] = {strips[i].from, strips[i].to, strips[i].outTo, strips[i].outFrom};
    for (int k = 0; k < 4; ++k) {
      const fui::Point a = corners[k];
      const fui::Point b = corners[(k + 1) % 4];
      for (int step = 0; step <= 32; ++step) {
        const double x = a.x + (b.x - a.x) * step / 32.0;
        const double y = a.y + (b.y - a.y) * step / 32.0;
        const double d = hexDistanceToRect(x, y, box);
        if (d < nearest) nearest = d;
      }
    }
  }
  return nearest;
}

void testTheHexResultDoorsKeepClearOfTheBoard() {
  const hexui::Layout layout = hexui::boardLayout(device());
  // Sixteen pixels: more than the band itself is deep, so the eye reads a
  // door and the board as two things rather than one crowding the other.
  constexpr double kClearance = 16.0;
  const fui::Rect again = hexui::againButtonRect(layout);
  const fui::Rect done = hexui::doneButtonRect(layout);
  const double againGap = hexClearance(layout, again);
  const double doneGap = hexClearance(layout, done);
  std::printf("  hex doors: PLAY AGAIN %.1f px and DONE %.1f px from the board's band\n", againGap, doneGap);
  CHECK(againGap >= kClearance);
  CHECK(doneGap >= kClearance);

  // PLAY AGAIN in the top notch, DONE in the bottom one: where the two cards
  // stand during play.
  CHECK(again.y == hexui::theirCardRect(layout).y);
  CHECK(again.x == hexui::theirCardRect(layout).x);
  CHECK(done.bottom() == hexui::yourCardRect(layout).bottom());
  CHECK(done.x == hexui::yourCardRect(layout).x);

  // And no seat card on a finished game.
  hexui::ResultModel model;
  hex::reset(model.game);
  for (int row = 0; row < hex::kSize; ++row) {
    model.game.toMove = hex::kBlack;
    hex::play(model.game, hex::cellAt(row, 5));
  }
  CHECK(hex::winningChain(model.game, model.chain));
  model.seat = hex::kBlack;
  Rendered won;
  buildHex<hexui::ResultModel, hexui::buildResult>(won, model);
  CHECK(won.target.drew("YOU WIN"));
  CHECK(!won.target.drew("YOU"));
  CHECK(!won.target.drew("TOP TO BOTTOM"));
  CHECK(!won.target.drew("LEFT TO RIGHT"));
}

// "I don't like this text, looks bloated and hard to read." The settings screen
// now draws its title and its rows and nothing else.
void testTheHexSettingsSayOnlyTheirRows() {
  const char* allowed[] = {"SETTINGS", "OPPONENT", "COMPUTER", "2 PLAYERS", "LEVEL", "EASY",
                           "NORMAL",   "HARD",     "--",       "YOU PLAY",  "BLACK", "WHITE"};
  for (const hex::Opponent opponent : {hex::Opponent::Computer, hex::Opponent::Human}) {
    for (const hex::Level level : {hex::Level::Easy, hex::Level::Normal, hex::Level::Hard}) {
      hexui::SettingsModel model;
      model.opponent = opponent;
      model.level = level;
      Rendered out;
      buildHex<hexui::SettingsModel, hexui::buildSettings>(out, model);
      CHECK(!out.target.texts.empty());
      for (const auto& run : out.target.texts) {
        bool known = false;
        for (const char* word : allowed) known = known || run.text == word;
        if (!known) std::printf("      hex settings: unexpected text \"%s\"\n", run.text.c_str());
        CHECK(known);
      }
    }
  }
}

// "Text needs more space... use the available space in the best way possible",
// and then: the small font was hard to read and the words under the board were
// filler. The front door now carries its record in the miniature's top-right
// notch, two lines in the UI cut, clear of the band -- and no other words than
// the title, the record and the list's own rows.
void testTheHexFrontDoorIsTheBoardAndTheRecord() {
  hex::Game live;
  hex::reset(live);
  CHECK(hex::play(live, hex::cellAt(5, 5)));
  CHECK(hex::play(live, hex::cellAt(4, 6)));

  hexui::MenuModel fresh;
  hexui::MenuModel inProgress;
  inProgress.inProgress = true;
  inProgress.boardCells = live.cell;
  inProgress.wins = 3;
  inProgress.losses = 5;
  hexui::MenuModel finished;
  finished.boardCells = live.cell;
  finished.wins = 99;
  finished.losses = 900;

  const char* record[] = {"NO GAMES", "PLAYED YET", "8 PLAYED", "3 WON", "999 PLAYED", "99 WON"};
  const char* chrome[] = {"HEX", "PLAY", "RESUME GAME", "PLAY NEARBY", "SETTINGS"};
  for (const hexui::MenuModel* model : {&fresh, &inProgress, &finished}) {
    Rendered out;
    // The UI cut's real letters, not the fake target's ten pixels: Jersey at
    // 20 averages 19 to 21 per capital (toybox_20.h's advances). At ten, PLAYED
    // YET fitted here and fell to the small cut on the device.
    out.target.fontWidths.push_back({toybox::kUiFont, 21});
    buildHex<hexui::MenuModel, hexui::buildMenu>(out, *model);

    // Every triangle on this screen is the miniature: its cells and its band.
    int left = 32767;
    int right = -1;
    std::vector<fui::Point> ink;
    for (const auto& t : out.target.triangles) {
      const fui::Point corners[3] = {t.a, t.b, t.c};
      for (int k = 0; k < 3; ++k) {
        const fui::Point a = corners[k];
        const fui::Point b = corners[(k + 1) % 3];
        left = a.x < left ? a.x : left;
        right = a.x > right ? a.x : right;
        for (int step = 0; step <= 8; ++step) {
          ink.push_back(fui::Point{static_cast<int16_t>(a.x + (b.x - a.x) * step / 8),
                                   static_cast<int16_t>(a.y + (b.y - a.y) * step / 8)});
        }
      }
    }
    // Bigger than the 204 pixels it was when a line of words sat above it.
    CHECK(right - left >= 34 * 7);

    int recordLines = 0;
    for (const auto& run : out.target.texts) {
      bool isRecord = false;
      for (const char* word : record) isRecord = isRecord || run.text == word;
      bool isChrome = false;
      for (const char* word : chrome) isChrome = isChrome || run.text == word;
      if (!isRecord && !isChrome) std::printf("      hex front door: filler \"%s\"\n", run.text.c_str());
      CHECK(isRecord || isChrome);
      if (!isRecord) continue;
      ++recordLines;
      // The big cut, not the small one.
      CHECK(run.style.font == toybox::kUiFont);
      const int16_t width = out.target.measureText(run.style.font, run.text.c_str(), run.style).width;
      const fui::Rect inkBox =
          fui::makeRect(static_cast<int16_t>(run.rect.right() - width),
                        static_cast<int16_t>(run.rect.y + toybox::kUiCut.ascender - toybox::kUiCut.inkHeight), width,
                        toybox::kUiCut.inkHeight);
      double nearest = 1e9;
      for (const fui::Point p : ink) {
        const double d = hexDistanceToRect(p.x, p.y, inkBox);
        nearest = d < nearest ? d : nearest;
      }
      if (nearest < 12.0) {
        std::printf("      hex front door: \"%s\" is %.1f px from the miniature\n", run.text.c_str(), nearest);
      }
      CHECK(nearest >= 12.0);
      CHECK(inkBox.x >= 0 && inkBox.right() <= device().width);
    }
    CHECK(recordLines == 2);
  }
}

// --- checkers --------------------------------------------------------------

template <typename Model, void (*Build)(toybox::Screen&, const Model&)>
void buildCk(Rendered& out, const Model& model) {
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, device(), noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  Build(screen, model);
}

// The load-bearing one, and harder here than in Minesweeper: the board is drawn
// from the playing side's end, so the same square is in a different place for
// each seat. squareRect and squareAt must be exact inverses for BOTH.
void testTheSquareYouTapIsTheSquareTheRulesGet() {
  const uint8_t seats[] = {checkers::kLight, checkers::kDarkSeat};
  for (const uint8_t seat : seats) {
    for (int file = 0; file < checkers::kSize; ++file) {
      for (int rank = 0; rank < checkers::kSize; ++rank) {
        const fui::Rect box = checkui::squareRect(device(), file, rank, seat);
        const int probes[4][2] = {{box.x, box.y},
                                  {box.x + box.width - 1, box.y},
                                  {box.x, box.y + box.height - 1},
                                  {box.x + box.width - 1, box.y + box.height - 1}};
        for (const auto& probe : probes) {
          int gotFile = -1;
          int gotRank = -1;
          CHECK(checkui::squareAt(device(), probe[0], probe[1], seat, gotFile, gotRank));
          CHECK(gotFile == file);
          CHECK(gotRank == rank);
        }
      }
    }
    // And the two seats really do disagree about where a square is, or the
    // flip is not happening at all.
    const fui::Rect mine = checkui::squareRect(device(), 0, 0, seat);
    const fui::Rect theirs =
        checkui::squareRect(device(), 0, 0, seat == checkers::kLight ? checkers::kDarkSeat : checkers::kLight);
    CHECK(mine.x != theirs.x || mine.y != theirs.y);
  }
}

void testTheBoardKeepsOffTheChrome() {
  int f = -1;
  int r = -1;
  const int capsuleY = 800 - toybox::kMargin - toybox::kPillHeight / 2;
  CHECK(!checkui::squareAt(device(), 240, capsuleY, checkers::kLight, f, r));
  CHECK(!checkui::squareAt(device(), 240, toybox::kHeaderHeight / 2, checkers::kLight, f, r));

  const fui::Rect last = checkui::squareRect(device(), checkers::kSize - 1, checkers::kSize - 1, checkers::kLight);
  CHECK(last.y + last.height + toybox::kPillHeight + toybox::kGutter * 2 <= 800);
  const fui::Rect first = checkui::squareRect(device(), 0, 0, checkers::kLight);
  CHECK(first.y >= toybox::kHeaderHeight + toybox::kRule);
}

void testTheBoardSaysWhoseMoveAndWho() {
  checkui::BoardModel model;
  checkers::start(model.game);
  model.yourTurn = true;

  Rendered mine;
  buildCk<checkui::BoardModel, checkui::buildBoard>(mine, model);
  CHECK(mine.target.drew("YOUR MOVE"));

  model.yourTurn = false;
  Rendered theirs;
  buildCk<checkui::BoardModel, checkui::buildBoard>(theirs, model);
  CHECK(theirs.target.drew("THEIR MOVE"));
  CHECK(!theirs.target.drew("YOUR MOVE"));
}

void testTheResultNamesTheOutcomeFromYourSeat() {
  checkui::ResultModel won;
  won.outcome = checkers::Outcome::LightWins;
  won.seat = checkers::kLight;
  Rendered a;
  buildCk<checkui::ResultModel, checkui::buildResult>(a, won);
  CHECK(a.target.drew("YOU WIN"));

  // The same outcome, from the other seat, must read the other way.
  checkui::ResultModel lost = won;
  lost.seat = checkers::kDarkSeat;
  Rendered b;
  buildCk<checkui::ResultModel, checkui::buildResult>(b, lost);
  CHECK(b.target.drew("THEY WIN"));

  checkui::ResultModel drawn;
  drawn.outcome = checkers::Outcome::Draw;
  Rendered c;
  buildCk<checkui::ResultModel, checkui::buildResult>(c, drawn);
  CHECK(c.target.drew("A DRAW"));
  // And it says why, because a draw nobody understands reads as a bug.
  CHECK(c.target.drew("FORTY MOVES EACH WITH NOTHING TAKEN."));
}

void testTheCheckersHowToPagesAndEnds() {
  // The tutorial shape: the whole page is the button, the tap line says
  // whether another page follows, and the counter lives in the band.
  for (int page = 0; page < checkui::howToPages(); ++page) {
    checkui::HowToModel model;
    model.page = page;
    Rendered out;
    buildCk<checkui::HowToModel, checkui::buildHowTo>(out, model);
    CHECK(out.target.drew(page + 1 < checkui::howToPages() ? "TAP TO CONTINUE" : "TAP TO FINISH"));
    char progress[16];
    std::snprintf(progress, sizeof(progress), "%d OF %d", page + 1, checkui::howToPages());
    CHECK(out.target.drew(progress));
    CHECK(out.tap(240, 300).action == checkui::ActionHowToNext);
  }
}

// --- knucklebones ----------------------------------------------------------

template <typename Model, void (*Build)(toybox::Screen&, const Model&)>
void buildKb(Rendered& out, const Model& model) {
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, device(), noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  Build(screen, model);
}

void testKnucklebonesMenuOffersItsThreeRows() {
  knuckleui::MenuModel model;
  Rendered menu;
  buildKb<knuckleui::MenuModel, knuckleui::buildMenu>(menu, model);

  CHECK(menu.target.drew("KNUCKLEBONES"));
  CHECK(menu.target.drew("PLAY"));
  CHECK(menu.target.drew("PLAY NEARBY"));
  CHECK(menu.target.drew("HOW TO PLAY"));
  CHECK(!menu.interactions.overflowed());

  // The doors anchor to the bottom now, so the first row is found from the
  // content's floor rather than the header -- the same arithmetic the builder
  // uses, exercised from the other end.
  const int listHeight = 3 * toybox::kRowHeight + 2 * (toybox::kGutter / 2) + toybox::kGutter;
  const int firstRowY = 800 - toybox::kMargin - listHeight + toybox::kRowHeight / 2;
  const fui::ActionEvent first = menu.tap(240, firstRowY);
  CHECK(first.action == knuckleui::ActionMenuRow);
  CHECK(first.value == static_cast<int>(knuckleui::MenuRow::Play));

  // The nearby row says who when somebody is there, rather than promising into
  // an empty room a thing the device cannot deliver.
  knuckleui::MenuModel withPeer = model;
  withPeer.nearbyName = "MOP SPECS GRIN";
  Rendered peer;
  buildKb<knuckleui::MenuModel, knuckleui::buildMenu>(peer, withPeer);
  CHECK(peer.target.drew("MOP SPECS GRIN"));
  CHECK(!menu.target.drew("MOP SPECS GRIN"));
}

// The one that matters on a touch device: the column a thumb lands on has to be
// the column the rules receive. Asserted by tapping the drawn target rather
// than by recomputing the geometry, so the test cannot agree with the builder
// by repeating its mistake.
void testTappingAColumnReportsThatColumn() {
  knuckleui::BoardModel model;
  model.die = 4;
  model.yourTurn = true;

  Rendered board;
  buildKb<knuckleui::BoardModel, knuckleui::buildBoard>(board, model);

  for (int column = 0; column < knucklebones::kColumns; ++column) {
    const fui::Rect target = knuckleui::columnRect(device(), column, true);
    const fui::ActionEvent hit =
        board.tap(target.x + target.width / 2, static_cast<int16_t>(target.y + target.height / 2));
    CHECK(hit.action == knuckleui::ActionColumn);
    CHECK(hit.value == column);
  }
}

void testTheBoardOnlyAcceptsAColumnOnYourOwnTurn() {
  knuckleui::BoardModel model;
  model.die = 4;
  model.yourTurn = false;

  Rendered board;
  buildKb<knuckleui::BoardModel, knuckleui::buildBoard>(board, model);

  // Still drawn -- you watch them play, because a board that blanks on their
  // turn makes a slow panel look broken -- but nothing is live.
  CHECK(board.target.drew("THEIR ROLL"));
  for (int column = 0; column < knucklebones::kColumns; ++column) {
    const fui::Rect target = knuckleui::columnRect(device(), column, true);
    CHECK(board.tap(target.x + target.width / 2, static_cast<int16_t>(target.y + target.height / 2)).action !=
          knuckleui::ActionColumn);
  }

  // A full column offers no target either, on your own turn. A tap that does
  // nothing reads, on a panel this slow, as the device having missed it.
  knuckleui::BoardModel filled;
  filled.die = 4;
  filled.yourTurn = true;
  for (int row = 0; row < knucklebones::kRows; ++row) filled.yours.cell[1][row] = 2;

  Rendered some;
  buildKb<knuckleui::BoardModel, knuckleui::buildBoard>(some, filled);
  const fui::Rect fullColumn = knuckleui::columnRect(device(), 1, true);
  CHECK(some.tap(fullColumn.x + fullColumn.width / 2, static_cast<int16_t>(fullColumn.y + fullColumn.height / 2))
            .action != knuckleui::ActionColumn);
  const fui::Rect openColumn = knuckleui::columnRect(device(), 0, true);
  CHECK(some.tap(openColumn.x + openColumn.width / 2, static_cast<int16_t>(openColumn.y + openColumn.height / 2))
            .action == knuckleui::ActionColumn);
}

void testTheBoardFitsThePanel() {
  // The first layout was 12px too tall for the panel and nothing complained:
  // the opponent's column scores drew behind the header band and mine ran off
  // the bottom. Arithmetic that overflows silently is exactly what a test is
  // for, so the extremes of the drawn board are pinned to the screen.
  const fui::Rect theirs = knuckleui::columnRect(device(), 0, false);
  const fui::Rect mine = knuckleui::columnRect(device(), 0, true);
  // Clear of the header band and its rule, so no score can hide under it.
  CHECK(theirs.y >= toybox::kHeaderHeight + toybox::kRule);
  // And clear of the bottom edge. No room is reserved beneath it: both score
  // rows sit on the inner edges beside the strip, which is the fix -- outside,
  // one collided with the header and the other with the panel's bottom.
  CHECK(mine.y + mine.height <= 800);
  // The scores really are between the grids, not outside them.
  CHECK(theirs.y + theirs.height < mine.y);
}

void testTheTwoGridsDoNotOverlap() {
  // They face each other across the strip. If the arithmetic ever puts one on
  // top of the other the dice would draw over each other, and no assertion
  // about text would notice.
  for (int column = 0; column < knucklebones::kColumns; ++column) {
    const fui::Rect mine = knuckleui::columnRect(device(), column, true);
    const fui::Rect theirs = knuckleui::columnRect(device(), column, false);
    CHECK(theirs.y + theirs.height <= mine.y);
    CHECK(mine.y + mine.height <= 800);
    CHECK(theirs.y >= toybox::kHeaderHeight);
  }
}

void testTheResultNamesTheOutcome() {
  knuckleui::ResultModel won;
  won.yourScore = 40;
  won.theirScore = 12;
  Rendered a;
  buildKb<knuckleui::ResultModel, knuckleui::buildResult>(a, won);
  CHECK(a.target.drew("YOU WIN"));
  CHECK(a.target.drew("40 - 12"));

  knuckleui::ResultModel lost;
  lost.yourScore = 12;
  lost.theirScore = 40;
  Rendered b;
  buildKb<knuckleui::ResultModel, knuckleui::buildResult>(b, lost);
  CHECK(b.target.drew("THEY WIN"));

  knuckleui::ResultModel drew;
  drew.yourScore = 20;
  drew.theirScore = 20;
  Rendered c;
  buildKb<knuckleui::ResultModel, knuckleui::buildResult>(c, drew);
  CHECK(c.target.drew("A DRAW"));
}

void testTheHowToEndsOnGotIt() {
  for (int page = 0; page < knuckleui::howToPages(); ++page) {
    knuckleui::HowToModel model;
    model.page = page;
    Rendered out;
    buildKb<knuckleui::HowToModel, knuckleui::buildHowTo>(out, model);
    CHECK(out.target.drew("HOW TO PLAY"));
    // Where you are in the sequence. Without it the only cue is NEXT becoming
    // GOT IT, which arrives too late to be one.
    char progress[toybox::kSlashCounterChars];
    std::snprintf(progress, sizeof(progress), "%d/%d", page + 1, knuckleui::howToPages());
    CHECK(out.target.drew(progress));
    // The last page says so, or a player pages forever looking for the end.
    CHECK(out.target.drew(page + 1 < knuckleui::howToPages() ? "NEXT" : "GOT IT"));
  }
}

// --- minesweeper -----------------------------------------------------------

template <typename Model, void (*Build)(toybox::Screen&, const Model&)>
void buildMs(Rendered& out, const Model& model) {
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, device(), noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  Build(screen, model);
}

// The load-bearing one on a touch device: the cell a thumb lands on must be the
// cell the rules receive.
//
// The grid is hit-tested arithmetically rather than registered as eighty
// buttons -- the interaction buffer holds twenty-four, and a regular grid is
// not what that buffer is for. So this asserts the two directions against each
// other: every cell's drawn rect must map back to that same cell, from all four
// of its corners, and points outside the board must map to nothing.
void testTheCellYouTapIsTheCellTheRulesGet() {
  for (int column = 0; column < minesweeper::kColumns; ++column) {
    for (int row = 0; row < minesweeper::kRows; ++row) {
      const fui::Rect box = mineui::cellRect(device(), column, row);
      const int probes[4][2] = {{box.x, box.y},
                                {box.x + box.width - 1, box.y},
                                {box.x, box.y + box.height - 1},
                                {box.x + box.width - 1, box.y + box.height - 1}};
      for (const auto& probe : probes) {
        int gotColumn = -1;
        int gotRow = -1;
        CHECK(mineui::cellAt(device(), probe[0], probe[1], gotColumn, gotRow));
        CHECK(gotColumn == column);
        CHECK(gotRow == row);
      }
    }
  }

  // Off the board in every direction, including the capsule and the header,
  // which are other people's controls.
  const fui::Rect first = mineui::cellRect(device(), 0, 0);
  const fui::Rect last = mineui::cellRect(device(), minesweeper::kColumns - 1, minesweeper::kRows - 1);
  int c = -1;
  int r = -1;
  CHECK(!mineui::cellAt(device(), first.x - 1, first.y, c, r));
  CHECK(!mineui::cellAt(device(), first.x, first.y - 1, c, r));
  CHECK(!mineui::cellAt(device(), last.x + last.width, last.y, c, r));
  CHECK(!mineui::cellAt(device(), last.x, last.y + last.height, c, r));
  CHECK(!mineui::cellAt(device(), 240, 780, c, r));
}

void testTheMinesweeperBoardFitsThePanel() {
  // Eighty cells, a tool capsule and a counter on one 800px panel. Arithmetic
  // that overflows is silent, so the extremes are pinned.
  const fui::Rect first = mineui::cellRect(device(), 0, 0);
  const fui::Rect last = mineui::cellRect(device(), minesweeper::kColumns - 1, minesweeper::kRows - 1);
  CHECK(first.x >= 0);
  CHECK(first.y >= toybox::kHeaderHeight + toybox::kRule);
  CHECK(last.x + last.width <= 480);
  // Room left under the board for the counter and the tool capsule.
  CHECK(last.y + last.height + toybox::kPillHeight + toybox::kGutter * 2 <= 800);
}

void testTheCounterSaysWhatItCounts() {
  mineui::BoardModel model;
  minesweeper::start(model.game, 5u);
  model.game.status = minesweeper::Status::Playing;

  Rendered out;
  buildMs<mineui::BoardModel, mineui::buildBoard>(out, model);
  // A bare numeral could not say what it counted, and with no total on screen
  // the player could not recover the denominator.
  CHECK(out.target.drew("10 OF 10"));

  minesweeper::toggleFlag(model.game, 0, 0);
  minesweeper::toggleFlag(model.game, 1, 0);
  Rendered flagged;
  buildMs<mineui::BoardModel, mineui::buildBoard>(flagged, model);
  CHECK(flagged.target.drew("8 OF 10"));

  // The tool switch says what a tap will do: the resting mode reads DIG, and
  // only flag mode wears the other word.
  CHECK(out.target.drew("DIG"));
  CHECK(!out.target.drew("FLAG"));
  mineui::BoardModel flagging = model;
  flagging.flagMode = true;
  Rendered mode;
  buildMs<mineui::BoardModel, mineui::buildBoard>(mode, flagging);
  CHECK(mode.target.drew("FLAG"));
}

void testTheBoardStaysWithinItsOwnArea() {
  // The capsule at the bottom belongs to the tool switch, and the header to the
  // device. A grid hit-tested by arithmetic would happily claim both if its
  // bounds were wrong, and nothing on screen would show it.
  int c = -1;
  int r = -1;
  const int stripY = 800 - toybox::kMargin - toybox::kPillHeight / 2;
  CHECK(!mineui::cellAt(device(), 120, stripY, c, r));
  CHECK(!mineui::cellAt(device(), 360, stripY, c, r));
  CHECK(!mineui::cellAt(device(), 240, toybox::kHeaderHeight / 2, c, r));
}

void testTheMinesweeperResultNamesTheOutcome() {
  mineui::ResultModel won;
  won.won = true;
  Rendered a;
  buildMs<mineui::ResultModel, mineui::buildResult>(a, won);
  CHECK(a.target.drew("CLEARED"));
  // The verdict as a sentence, not just a band word: Mario read the old
  // result screen and could not tell whether he had won.
  CHECK(a.target.drew("YOU CLEARED THE FIELD"));

  mineui::ResultModel lost;
  Rendered b;
  buildMs<mineui::ResultModel, mineui::buildResult>(b, lost);
  CHECK(b.target.drew("BOOM"));
  CHECK(b.target.drew("YOU HIT A MINE"));
}

void testTheSettledBoardStaysAndWearsItsVerdict() {
  // The ending is the board: a settled game keeps the minefield on screen and
  // swaps the tool strip for a verdict capsule that doors to the stats. The
  // first version navigated away the tick the game settled, so the finished
  // field -- mines bared -- flashed for under a repaint.
  mineui::BoardModel model;
  minesweeper::start(model.game, 5u);
  model.game.status = minesweeper::Status::Won;
  model.showMines = true;

  Rendered won;
  buildMs<mineui::BoardModel, mineui::buildBoard>(won, model);
  CHECK(won.target.drew("CLEARED"));
  CHECK(!won.target.drew("DIG"));
  CHECK(!won.target.drew("OF 10"));

  // The capsule sits where the strip was, and is the door to the stats.
  const fui::ActionEvent door = won.tap(240, 800 - toybox::kMargin - toybox::kPillHeight / 2);
  CHECK(door.action == mineui::ActionSeeResult);

  model.game.status = minesweeper::Status::Lost;
  Rendered lost;
  buildMs<mineui::BoardModel, mineui::buildBoard>(lost, model);
  CHECK(lost.target.drew("BOOM"));
}

void testTheHowToPagesAndEndsOnGotIt() {
  // Five pages now: the win condition (flags are notes, none are needed) got
  // a page of its own in the art pass, and the chord got the fifth -- a move
  // that cannot be discovered by tapping, because the cell it wants is one the
  // player has learnt is spent.
  CHECK(mineui::howToPages() == 5);
  for (int page = 0; page < mineui::howToPages(); ++page) {
    mineui::HowToModel model;
    model.page = page;
    Rendered out;
    buildMs<mineui::HowToModel, mineui::buildHowTo>(out, model);
    CHECK(out.target.drew("HOW TO PLAY"));
    CHECK(out.target.drew(page + 1 < mineui::howToPages() ? "NEXT" : "GOT IT"));
    // The counter lives in the black band, jaipur's way.
    char progress[16];
    std::snprintf(progress, sizeof(progress), "%d OF %d", page + 1, mineui::howToPages());
    CHECK(out.target.drew(progress));

    // The lesson fits the box it is drawn into, measured with the LINE CAP
    // LIFTED. buildHowTo hands the sentence a flat 150px rect at maxLines 4, so
    // a wording needing five lines is clipped and ellipsized -- and above the
    // 10px cut the Toybox faces carry NO ellipsis glyph, so the overrun draws
    // as nothing at all and the screenshot still looks fine.
    //
    // **What this can and cannot catch.** The fake target answers a flat width
    // per character, far narrower than the real Jersey cut: all five of these
    // lines measure 40-60px against the 150px box, so the check has enormous
    // slack and would only fail on a runaway string. It is a floor, not the
    // margin. The marginal case is not measured here at all -- it is avoided,
    // by keeping every lesson line shorter than one already shipping and
    // rendering correctly. Measuring it properly needs the real cuts, which is
    // what host-tests/tilefit does for Connections and what this suite cannot.
    //
    // The lesson is identified by its box, the only 150px-tall text rect on the
    // screen, and a page where that box is not found FAILS rather than
    // skipping: a layout change must break this test, not silence it.
    const FakeTarget::TextRun* lesson = nullptr;
    for (const auto& run : out.target.texts) {
      if (run.rect.height == 150) lesson = &run;
    }
    CHECK(lesson != nullptr);
    if (lesson != nullptr) {
      CHECK(lesson->rect.height >= uncappedWrappedHeight(out.target, *lesson));
    }
  }
}

// --- sea salt & paper -------------------------------------------------------

template <typename Model>
fui::Rect buildSs(Rendered& out, fui::Rect (*build)(toybox::Screen&, const Model&), const Model& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  const fui::Rect grid = build(screen, model);
  CHECK(!out.interactions.overflowed());
  return grid;
}

// The card you tap is the card the rules get: every cell the grid draws
// resolves back to its own index, at the centre and at the awkward corner.
void testTheSeaSaltCardYouTapIsTheCardTheRulesGet() {
  for (const int count : {1, 4, 8, 12, 16}) {
    seasaltui::BoardModel model;
    model.tileCount = count;
    for (int i = 0; i < count; ++i) {
      model.tiles[i].kind = static_cast<uint8_t>(i % 14);
      model.tiles[i].colour = static_cast<uint8_t>(i % 11);
    }
    Rendered out;
    const fui::Rect grid = buildSs(out, seasaltui::buildBoard, model);
    for (int i = 0; i < count; ++i) {
      const fui::Rect cell = seasaltui::cardCellRect(grid, i, count);
      CHECK(seasaltui::cardIndexAt(grid, count, static_cast<int16_t>(cell.x + cell.width / 2),
                                   static_cast<int16_t>(cell.y + cell.height / 2)) == i);
      CHECK(seasaltui::cardIndexAt(grid, count, cell.x, cell.y) == i);
      CHECK(seasaltui::cardIndexAt(grid, count, static_cast<int16_t>(cell.x + cell.width - 1),
                                   static_cast<int16_t>(cell.y + cell.height - 1)) == i);
      // And the whole grid stays inside the rect the builder returned.
      CHECK(cell.y + cell.height <= grid.y + grid.height);
    }
    // The gap between cards belongs to nobody.
    if (count >= 2) {
      const fui::Rect first = seasaltui::cardCellRect(grid, 0, count);
      CHECK(seasaltui::cardIndexAt(grid, count, static_cast<int16_t>(first.x + first.width + 3), first.y) != 0);
    }
  }
}

void testTheSeaSaltChromeIsTappableAndTheCallPillIsEarned() {
  seasaltui::BoardModel model;
  model.tab = 0;
  model.canCall = false;
  model.primaryLabel = "END TURN";
  model.primaryEnabled = true;
  Rendered out;
  buildSs(out, seasaltui::buildBoard, model);

  // The three tabs, the deck and both piles all resolve to their actions.
  bool sawTab = false, sawDeck = false, sawPile = false, sawCall = false;
  for (int16_t y = 0; y < 800; y += 7) {
    for (int16_t x = 0; x < 480; x += 7) {
      const fui::ActionId a = out.tap(x, y).action;
      sawTab |= a == seasaltui::ActionTabYours;
      sawDeck |= a == seasaltui::ActionDeck;
      sawPile |= a == seasaltui::ActionPileA;
      sawCall |= a == seasaltui::ActionCall;
    }
  }
  CHECK(sawTab);
  CHECK(sawDeck);
  CHECK(sawPile);
  CHECK(!sawCall);  // no call pill below 7 points

  // With the call earned, the pill exists and says the points.
  model.canCall = true;
  model.callPoints = 10;
  Rendered earned;
  buildSs(earned, seasaltui::buildBoard, model);
  CHECK(earned.target.drew("10 - CALL IT"));
  bool callNow = false;
  for (int16_t x = 0; x < 480; x += 5) {
    callNow |= earned.tap(x, 780).action == seasaltui::ActionCall;
  }
  CHECK(callNow);
}

void testTheSeaSaltCallChoiceSaysWhatEachWordCosts() {
  seasaltui::CallModel model;
  model.yourPoints = 11;
  Rendered out;
  buildSs(out, seasaltui::buildCallChoice, model);
  CHECK(out.target.drew("STOP"));
  CHECK(out.target.drew("LAST CHANCE"));
  CHECK(out.target.drew("11 PTS"));
  bool stop = false, bet = false;
  for (int16_t y = 0; y < 800; y += 7) {
    const fui::ActionId a = out.tap(240, y).action;
    stop |= a == seasaltui::ActionStop;
    bet |= a == seasaltui::ActionLastChance;
  }
  CHECK(stop);
  CHECK(bet);
}

void testTheSeaSaltRoundOverNamesTheBet() {
  seasaltui::RoundModel model;
  model.wasLastChance = true;
  model.youCalled = true;
  model.betWon = true;
  model.yourCards = 12;
  model.yourBonus = 4;
  model.yourBanked = 16;
  model.theirBanked = 2;
  Rendered out;
  buildSs(out, seasaltui::buildRoundOver, model);
  CHECK(out.target.drew("YOUR BET CAME OFF."));
  CHECK(out.target.drew("NEXT ROUND"));

  seasaltui::RoundModel dry;
  dry.deckOut = true;
  Rendered out2;
  buildSs(out2, seasaltui::buildRoundOver, dry);
  CHECK(out2.target.drew("THE DECK RAN OUT. NOBODY SCORES."));
}

// Every hint must fit the hint box: the split lines run ~9.5 device px per
// character on the small face, and the box's inner width holds 46. This is
// the check that would have caught "PLAYING THEM BUYS ANOTHER TURN" running
// off the panel before Mario did.

// The card's bands must stay apart at EVERY height the grid can hand out, not
// just the 125 the constants were once tuned for. A three-row hand gets 121,
// and at 121 the old fixed offsets printed the name through the supply mark --
// which is what Mario caught on the shot that was about to become the site's.
void testTheSeaSaltCardBandsNeverCollide() {
  for (const int count : {1, 2, 4, 8, 12, 16}) {
    seasaltui::BoardModel model;
    model.tileCount = count;
    for (int i = 0; i < count; ++i) {
      model.tiles[i].kind = static_cast<uint8_t>(i % 14);
      model.tiles[i].colour = static_cast<uint8_t>(i % 11);
      model.tiles[i].supply = 9;
    }
    Rendered out;
    const fui::Rect grid = buildSs(out, seasaltui::buildBoard, model);
    const fui::Rect cell = seasaltui::cardCellRect(grid, 0, count);

    // Every text the card drew, top to bottom, must be disjoint and inside it.
    //
    // Measured as INK, not as the rect handed to the target. Those are the same
    // thing only while a band is at least a line box tall; the short ones go
    // through toybox::inkCentred, whose rect is deliberately taller than the
    // band and would read here as an overlap that no reader can see.
    std::vector<fui::Rect> lines;
    for (const auto& drawn : out.target.texts) {
      if (drawn.rect.x < cell.x || drawn.rect.x >= cell.x + cell.width) continue;
      if (drawn.rect.y < cell.y || drawn.rect.y >= cell.y + cell.height) continue;
      lines.push_back(inkBandOf(drawn));
    }
    for (size_t i = 0; i < lines.size(); ++i) {
      CHECK(lines[i].y + lines[i].height <= cell.y + cell.height);
      for (size_t j = i + 1; j < lines.size(); ++j) {
        const bool disjoint = lines[i].y + lines[i].height <= lines[j].y ||
                              lines[j].y + lines[j].height <= lines[i].y || lines[i].x + lines[i].width <= lines[j].x ||
                              lines[j].x + lines[j].width <= lines[i].x;
        CHECK(disjoint);
      }
    }
  }
}

void testEverySeaSaltHintFitsTheBox() {
  constexpr int kMaxLine = 46;
  auto worstLine = [](const char* text) {
    int worst = 0, run = 0;
    for (const char* at = text; *at; ++at) {
      if (*at == '.' && at[1] == ' ') {
        run += 1;  // the period stays on the line
        if (run > worst) worst = run;
        run = 0;
        ++at;  // skip the space
        continue;
      }
      ++run;
    }
    if (run > worst) worst = run;
    return worst;
  };
  for (int k = 0; k < 14; ++k) CHECK(worstLine(seasaltui::kindHint(k)) <= kMaxLine);
  for (int k = 0; k < 5; ++k) CHECK(worstLine(seasaltui::pairHint(k)) <= kMaxLine);
}

void testTheSeaSaltTutorialPagesAndEnds() {
  for (int page = 0; page < seasaltui::tutorialPages(); ++page) {
    seasaltui::TutorialModel model;
    model.page = page;
    Rendered out;
    const fui::DeviceContext ctx = device();
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(out.target, ctx, noInput, out.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    seasaltui::buildTutorial(screen, model);
    CHECK(!out.interactions.overflowed());
    CHECK(out.tap(240, 400).action == seasaltui::ActionAdvance);
  }
}

void testTheMinesweeperMenuLeadsWithTheRecord() {
  // The front door in the band order: record line on top, the last field with
  // its verdict as the ornament, doors anchored to the floor with PLAY first.
  mineui::MenuModel model;
  model.hasHistory = true;
  model.wins = 12;
  model.losses = 5;
  minesweeper::start(model.lastBoard, 9u);
  model.lastBoard.cell[3][4] |= minesweeper::kMine | minesweeper::kRevealed;

  Rendered out;
  buildMs<mineui::MenuModel, mineui::buildMenu>(out, model);
  CHECK(out.target.drew("17 PLAYED   12 CLEARED"));
  CHECK(out.target.drew("LAST GAME: BOOM"));
  CHECK(out.target.drew("HOW TO PLAY"));
  CHECK(!out.interactions.overflowed());

  // The same floor arithmetic the builder uses, exercised from the other end.
  const int listHeight = 2 * toybox::kRowHeight + toybox::kGutter / 2 + toybox::kGutter;
  const int firstRowY = 800 - toybox::kMargin - listHeight + toybox::kRowHeight / 2;
  const fui::ActionEvent first = out.tap(240, firstRowY);
  CHECK(first.action == mineui::ActionMenuRow);
  CHECK(first.value == static_cast<int>(mineui::MenuRow::Play));

  // A mine that was never dug reads CLEARED instead.
  mineui::MenuModel won = model;
  minesweeper::start(won.lastBoard, 9u);
  won.lastBoard.cell[3][4] |= minesweeper::kMine;
  Rendered cleared;
  buildMs<mineui::MenuModel, mineui::buildMenu>(cleared, won);
  CHECK(cleared.target.drew("LAST GAME: CLEARED"));
}

// --- toy battle -------------------------------------------------------------

// The rack holds eight TROOPS, not eight kinds. Drawing two used to add one
// tile whenever one of the two was a duplicate, and the second lived as a 4px
// pip nobody could see -- which is how Mario found it: "I drew two and only got
// one."
void testTheRackShowsEveryTroopYouHold() {
  toybattle::Game game;
  game.newGame(4242u, static_cast<int>(toybattle::TerrainId::CastleField), 0);

  // Force the case that broke: two of the same kind, plus one other.
  for (int k = 0; k < toybattle::kTroopKinds; ++k) game.rack[0][k] = 0;
  game.rack[0][static_cast<int>(toybattle::Troop::Skully)] = 2;
  game.rack[0][static_cast<int>(toybattle::Troop::Roxy)] = 1;

  int filled = 0;
  int seen[toybattle::kTroopKinds] = {};
  for (int position = 0; position < toybattle::kTroopKinds; ++position) {
    const int kind = tbui::handKindAt(game, 0, position);
    if (kind < 0) continue;
    ++filled;
    ++seen[kind];
  }
  CHECK(filled == 3);
  CHECK(seen[static_cast<int>(toybattle::Troop::Skully)] == 2);
  CHECK(seen[static_cast<int>(toybattle::Troop::Roxy)] == 1);

  // And the count of occupied slots tracks the rack exactly, at every size a
  // hand can be, so a draw always shows up.
  for (int k = 0; k < toybattle::kTroopKinds; ++k) game.rack[0][k] = 0;
  for (int total = 0; total <= toybattle::kRackLimit; ++total) {
    for (int k = 0; k < toybattle::kTroopKinds; ++k) game.rack[0][k] = 0;
    int left = total;
    for (int k = 0; k < toybattle::kTroopKinds && left > 0; ++k) {
      const int take = left > toybattle::kCopiesEach ? toybattle::kCopiesEach : left;
      game.rack[0][k] = static_cast<uint8_t>(take);
      left -= take;
    }
    int occupied = 0;
    for (int position = 0; position < toybattle::kTroopKinds; ++position) {
      if (tbui::handKindAt(game, 0, position) >= 0) ++occupied;
    }
    CHECK(occupied == game.rackSize(0));
  }
}

// A tap has to land on the troop that was drawn there, duplicates included.
void testTheRackTileYouTapIsTheTroopYouGet() {
  toybattle::Game game;
  game.newGame(7u, static_cast<int>(toybattle::TerrainId::CastleField), 0);
  for (int k = 0; k < toybattle::kTroopKinds; ++k) game.rack[0][k] = 0;
  game.rack[0][static_cast<int>(toybattle::Troop::Capn)] = 3;
  game.rack[0][static_cast<int>(toybattle::Troop::Star)] = 1;

  for (int position = 0; position < toybattle::kTroopKinds; ++position) {
    const fui::Rect tile = tbui::rackTile(device(), position);
    const int expected = tbui::handKindAt(game, 0, position);
    const int probes[4][2] = {
        {tile.x + 4, tile.y + 4},
        {tile.x + tile.width - 5, tile.y + 4},
        {tile.x + 4, tile.y + tile.height - 5},
        {tile.x + tile.width / 2, tile.y + tile.height / 2},
    };
    for (const auto& probe : probes) {
      CHECK(tbui::rackAt(device(), game, kFreshDraft, 0, probe[0], probe[1]) == expected);
    }
  }
  {
    // EVERY OPEN QUESTION MUST BE ANSWERABLE FROM THE SCREEN.
    //
    // Cursed Cemetery asks "RAISE ONE FROM THE DISCARD?" and, until Mario hit
    // it in a real game on 2026-08-11, offered nothing that could answer it:
    // candidateTroops returns 0 unless the ask is Troop, candidateSlots does
    // not handle ExhumeKind, and the rack row drew the HAND. SKIP and BACK
    // were the only tappable things on the screen.
    //
    // The flow fuzzer missed it because it calls answerTarget on the model
    // directly. The model was always fine. It answered a question the UI never
    // let a human answer, which is the shape of bug a test driving the model
    // cannot see, so this one goes through the SCREEN's own hit test.
    toybattle::Game g;
    g.newGame(7u, static_cast<int>(toybattle::TerrainId::CursedCemetery), 0, true);
    const toybattle::Terrain& b = g.board();

    // A reachable grave. No grave on this board touches an H.Q., so walk to
    // the nearest one and hold every base on the way: the placement is then
    // legal for the ordinary connection reason and nothing is special-cased.
    int hq = -1;
    for (int slot = b.baseCount; slot < b.slotCount(); ++slot) {
      if (b.hqSeat[slot - b.baseCount] == 0) hq = slot;
    }
    CHECK(hq >= 0);

    int parent[toybattle::kMaxSlots];
    for (int i = 0; i < toybattle::kMaxSlots; ++i) parent[i] = -2;
    int queue[toybattle::kMaxSlots];
    int head = 0, tail = 0;
    queue[tail++] = hq;
    parent[hq] = -1;
    int grave = -1;
    while (head < tail && grave < 0) {
      const int at = queue[head++];
      for (int next = 0; next < b.baseCount; ++next) {
        if (parent[next] != -2) continue;
        if (!(b.adj[at] & (uint64_t{1} << next))) continue;
        parent[next] = at;
        queue[tail++] = next;
        if (b.specialAt(next) == toybattle::Special::Exhume) {
          grave = next;
          break;
        }
      }
    }
    CHECK(grave >= 0);

    // Hold everything between the H.Q. and the grave, but not the grave.
    for (int at = parent[grave]; at >= 0 && at < b.baseCount; at = parent[at]) {
      g.placeSlot[g.placementCount] = static_cast<uint8_t>(at);
      g.placeTile[g.placementCount] = static_cast<uint8_t>((0 << 3) | static_cast<int>(toybattle::Troop::Roxy));
      ++g.placementCount;
    }

    g.discarded[0][static_cast<int>(toybattle::Troop::Jumbo)] = 1;
    g.discarded[0][static_cast<int>(toybattle::Troop::Star)] = 1;
    for (int k = 0; k < toybattle::kTroopKinds; ++k) g.rack[0][k] = 0;
    // Roxy, because it is the one troop with no effect of its own: the base is
    // then the only thing left to ask about.
    g.rack[0][static_cast<int>(toybattle::Troop::Skully)] = 1;
    g.rack[0][static_cast<int>(toybattle::Troop::Roxy)] = 1;

    toybattle::Draft d{};
    CHECK(toybattle::answerTroop(g, d, toybattle::Troop::Roxy));
    CHECK(toybattle::answerSlot(g, d, grave));
    CHECK(toybattle::pending(g, d) == toybattle::Ask::ExhumeKind);

    // The row must now be the DISCARD, and every troop in it must be reachable
    // by a tap. Two in the discard means two tiles, and they must be the two
    // kinds that are actually there.
    bool sawJumbo = false, sawStar = false;
    int offered = 0;
    for (int position = 0; position < toybattle::kTroopKinds; ++position) {
      const fui::Rect tile = tbui::rackTile(device(), position);
      const int kind = tbui::rackAt(device(), g, d, 0, tile.x + tile.width / 2, tile.y + tile.height / 2);
      if (kind < 0) continue;
      ++offered;
      if (kind == static_cast<int>(toybattle::Troop::Jumbo)) sawJumbo = true;
      if (kind == static_cast<int>(toybattle::Troop::Star)) sawStar = true;
      // And the model must accept exactly what the screen offered.
      toybattle::Draft probe = d;
      CHECK(toybattle::answerTarget(g, probe, kind));
    }
    CHECK(offered == 2);
    CHECK(sawJumbo);
    CHECK(sawStar);

    // The hand is NOT what is on the row while the question is open: Skully is
    // held but is not in the discard, so it must not be tappable here.
    bool sawSkully = false;
    for (int position = 0; position < toybattle::kTroopKinds; ++position) {
      const fui::Rect tile = tbui::rackTile(device(), position);
      const int kind = tbui::rackAt(device(), g, d, 0, tile.x + tile.width / 2, tile.y + tile.height / 2);
      if (kind == static_cast<int>(toybattle::Troop::Skully)) sawSkully = true;
    }
    CHECK(!sawSkully);
  }

  {
    // EVERY QUESTION THE GAME ASKS MUST BE ANSWERABLE FROM THE SCREEN.
    //
    // The Exhume bug was one instance of a class: the model opens a question
    // and the screen offers nothing that can answer it. Checking that class by
    // reading the code is exactly what missed it, so this walks real games and
    // checks every question it actually meets.
    //
    // The check is "something the model ACCEPTS", not "something is tappable".
    // The weaker version passed with the original bug in place, because the row
    // still drew the hand and a tile that only earns a refusal looks tappable.
    int seen[16] = {};
    int deadEnds = 0;
    const int boards[] = {
        static_cast<int>(toybattle::TerrainId::CursedCemetery), static_cast<int>(toybattle::TerrainId::CastleField),
        static_cast<int>(toybattle::TerrainId::VolcanicJungle), static_cast<int>(toybattle::TerrainId::Battlefield),
        static_cast<int>(toybattle::TerrainId::CityOfClouds),
    };
    uint32_t rng = 0x2026u;
    auto next = [&rng]() {
      rng = rng * 1664525u + 1013904223u;
      return rng >> 16;
    };

    for (int bi = 0; bi < 5; ++bi) {
      for (int gameNo = 0; gameNo < 120; ++gameNo) {
        toybattle::Game g;
        g.newGame(next() | 1u, boards[bi], static_cast<int>(next() & 1u), true);
        toybattle::Draft d{};
        for (int step = 0; step < 400 && g.currentPhase() == toybattle::Phase::Playing; ++step) {
          const toybattle::Ask ask = toybattle::pending(g, d);
          const int idx = static_cast<int>(ask);
          if (idx < 16) ++seen[idx];
          const bool yesNo = ask == toybattle::Ask::DrawOffer || ask == toybattle::Ask::StealOffer ||
                             ask == toybattle::Ask::ChainOffer || ask == toybattle::Ask::BaseOffer;

          if (ask != toybattle::Ask::Ready && !yesNo) {
            bool answerable = toybattle::candidateSlots(g, d) != 0;
            // An empty rack is not a dead end: DRAW 2 is the answer, and the
            // capsule always draws it.
            if (ask == toybattle::Ask::Troop && g.canDraw(g.turn)) answerable = true;
            for (int pos = 0; pos < toybattle::kTroopKinds && !answerable; ++pos) {
              const fui::Rect tl = tbui::rackTile(device(), pos);
              const int kind = tbui::rackAt(device(), g, d, g.turn, tl.x + tl.width / 2, tl.y + tl.height / 2);
              if (kind < 0) continue;
              toybattle::Draft probe = d;
              if (ask == toybattle::Ask::Troop ? toybattle::answerTroop(g, probe, static_cast<toybattle::Troop>(kind))
                                               : toybattle::answerTarget(g, probe, kind)) {
                answerable = true;
              }
            }
            if (!answerable) ++deadEnds;
          }

          bool moved = false;
          if (ask == toybattle::Ask::Ready) {
            moved = g.apply(d.move);
            d = kFreshDraft;
          } else if (yesNo) {
            moved = toybattle::answerOffer(g, d, (next() & 1u) != 0);
          } else if (ask == toybattle::Ask::Troop) {
            const int spin = static_cast<int>(next() % toybattle::kTroopKinds);
            for (int i = 0; i < toybattle::kTroopKinds && !moved; ++i)
              moved = toybattle::answerTroop(g, d, static_cast<toybattle::Troop>((spin + i) % toybattle::kTroopKinds));
          } else if (ask == toybattle::Ask::ExhumeKind) {
            for (int k = 0; k < toybattle::kTroopKinds && !moved; ++k) moved = toybattle::answerTarget(g, d, k);
          } else {
            // From a random offset: always taking the lowest index meant the
            // walk never landed on Castle Field's wells, so RecallFrom was
            // never met and the count said nothing about it.
            const uint64_t mask = toybattle::candidateSlots(g, d);
            const int spin = static_cast<int>(next() % 64u);
            for (int i = 0; i < 64 && !moved; ++i) {
              const int slot = (spin + i) % 64;
              if (!(mask & (uint64_t{1} << slot))) continue;
              moved =
                  ask == toybattle::Ask::Slot ? toybattle::answerSlot(g, d, slot) : toybattle::answerTarget(g, d, slot);
            }
          }
          if (!moved) {
            if (!g.apply(toybattle::Move::draw())) break;
            d = kFreshDraft;
          }
        }
      }
    }

    CHECK(deadEnds == 0);
    // The walk has to have MET these, or the zero above is a zero about nothing.
    CHECK(seen[static_cast<int>(toybattle::Ask::Troop)] > 0);
    CHECK(seen[static_cast<int>(toybattle::Ask::Slot)] > 0);
    CHECK(seen[static_cast<int>(toybattle::Ask::ExhumeKind)] > 0);
    CHECK(seen[static_cast<int>(toybattle::Ask::RecallFrom)] > 0);
    CHECK(seen[static_cast<int>(toybattle::Ask::ShoveFrom)] > 0);
    // The Cap'n chain used to be excluded here by name, because inside one the
    // Exhume question offered troops an earlier grave had already taken and
    // then refused the answer. Fixed by counting what the chain has claimed
    // (discardLeft), so the exclusion is gone and the general check covers it.
    CHECK(seen[static_cast<int>(toybattle::Ask::ChainOffer)] > 0);
  }

  // Neighbouring tiles never share a pixel.
  for (int position = 0; position + 1 < toybattle::kTroopKinds; ++position) {
    const fui::Rect a = tbui::rackTile(device(), position);
    const fui::Rect b = tbui::rackTile(device(), position + 1);
    CHECK(a.x + a.width == b.x);
  }
}

// --- toy battle: the shell -------------------------------------------------

void buildTbMenu(Rendered& out, const tbui::MenuModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  tbui::buildMenu(screen, model);
}

void buildTbSetup(Rendered& out, const tbui::SetupModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  tbui::buildSetup(screen, model);
}

void buildTbMaps(Rendered& out, const tbui::MapPickModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  tbui::buildMapPick(screen, model);
}

void buildTbBrief(Rendered& out, const tbui::BriefModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  tbui::buildBrief(screen, model);
}

void buildTbHowTo(Rendered& out, const tbui::HowToModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  tbui::buildHowTo(screen, model);
}

void buildTbBoard(Rendered& out, const tbui::BoardModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  tbui::buildBoard(screen, model);
}

// Counts rack tiles filled with a given dither level, by matching the fill rect
// against the geometry the rack itself computes.
int rackTilesPainted(const Rendered& out, const fui::Color shade) {
  int found = 0;
  for (size_t i = 0; i < out.target.fills.size(); ++i) {
    const fui::Paint& paint = out.target.fillPaints[i];
    if (paint.kind != fui::PaintKind::Dither || paint.color != shade) continue;
    for (int position = 0; position < 8; ++position) {
      const fui::Rect tile = tbui::rackTile(device(), position);
      const fui::Rect& r = out.target.fills[i];
      if (r.x > tile.x - 6 && r.x < tile.x + 6 && r.y > tile.y - 6 && r.y < tile.y + 6) ++found;
    }
  }
  return found;
}

void testAFrozenCardLooksDifferent() {
  // Battlefield points at a troop on your rack without looking, and it sits out
  // your turn. That is a state done TO you, so it cannot look the same as "there
  // is nowhere legal to put this" -- and it is not something a screenshot of an
  // ordinary game will contain, so it is asserted here instead.
  toybattle::Game game;
  game.newGame(31u, static_cast<int>(toybattle::TerrainId::Battlefield), 0, true);

  int held = -1;
  for (int position = 0; position < 8 && held < 0; ++position) held = tbui::handKindAt(game, 0, position);
  CHECK(held >= 0);

  tbui::BoardModel model;
  model.game = game;
  model.seat = 0;
  model.yourTurn = true;
  model.prompt = "";
  model.canDraw = true;

  Rendered plain;
  buildTbBoard(plain, model);
  const int darkBefore = rackTilesPainted(plain, fui::Color::DarkGray);

  model.game.frozenKind[0] = static_cast<uint8_t>(held);
  Rendered frozen;
  buildTbBoard(frozen, model);
  const int darkAfter = rackTilesPainted(frozen, fui::Color::DarkGray);

  // Nothing on the rack wears the dark dither until a troop is frozen, and then
  // exactly one does.
  CHECK(darkBefore == 0);
  CHECK(darkAfter == 1);
  // And it is still a troop you are holding: freezing must not remove it.
  CHECK(toybattle::whyNotTroop(model.game, tbui::BoardModel{}.draft, static_cast<toybattle::Troop>(held)) ==
        toybattle::Refusal::Pinned);
}

void testToyBattleShell() {
  // The row set shifts rather than leaving a hole, so no index ever names a row
  // that is not on the screen.
  tbui::MenuModel bare;
  CHECK(tbui::shellRowCount(bare) == static_cast<int>(tbui::ShellRow::Count) - 1);
  CHECK(tbui::shellRowAt(bare, 0) == tbui::ShellRow::Play);
  tbui::MenuModel saved;
  saved.hasSave = true;
  CHECK(tbui::shellRowAt(saved, 0) == tbui::ShellRow::Continue);
  for (int i = -2; i < 8; ++i) {
    CHECK(tbui::shellRowAt(bare, i) != tbui::ShellRow::Count);
    CHECK(tbui::shellRowAt(saved, i) != tbui::ShellRow::Count);
  }

  toybattle::Game preview;
  preview.newGame(7u, 0, 0, true);

  for (int save = 0; save < 2; ++save) {
    tbui::MenuModel model;
    model.hasSave = save != 0;
    model.saveDetail = "2-1";
    model.preview = &preview;
    model.played = 3;
    model.won = 2;
    Rendered out;
    buildTbMenu(out, model);
    // The 24-rect ceiling. Past it a control draws and registers nothing, which
    // looks exactly like a control that works.
    CHECK(out.interactions.count() <= toybox::kMaxInteractions);
    CHECK(out.interactions.count() > 0);
    CHECK(out.target.drew("PLAY NEARBY"));
    CHECK(out.target.drew("HOW TO PLAY"));
    // A save that is offered has to say what it is offering.
    CHECK(out.target.drew("CONTINUE") == (save != 0));
    // The record line carries the tally it is handed. It read a permanent
    // "0 PLAYED 0 WON" for the app's whole life because the counters were never
    // persisted (#195): here the model has them, and they have to reach ink.
    CHECK(out.target.drew("3 PLAYED   2 WON"));
  }

  {
    // A player who has never finished a game gets a sentence, not three noughts.
    tbui::MenuModel model;
    model.preview = &preview;
    model.played = 0;
    model.won = 0;
    Rendered out;
    buildTbMenu(out, model);
    CHECK(out.target.drew("NO BATTLES YET"));
    CHECK(!out.target.drew("0 PLAYED   0 WON"));
  }

  for (int link = 0; link < 2; ++link) {
    tbui::SetupModel model;
    model.forLink = link != 0;
    model.selected = 0;
    Rendered out;
    buildTbSetup(out, model);
    CHECK(out.interactions.count() <= toybox::kMaxInteractions);
    CHECK(out.target.drew("START"));
    // Against a person there is no difficulty to choose, and the row that would
    // set one must not be on the screen at all.
    //
    // Asks for whatever rung the model actually holds, not for "SERGEANT".
    // This said SERGEANT until 2026-08-11 and broke the moment the default
    // moved to GENERAL -- it was testing the default's NAME while meaning
    // "the difficulty row is present", so it failed for a change it had no
    // opinion about.
    CHECK(out.target.drew(tbui::skillName(model.options.skill)) == (link == 0));
  }

  {
    // Every map has to be REACHABLE, which is not the same as every map being
    // drawn: the list held five at a fixed card height and silently dropped the
    // sixth. Walk the pages and require the whole table to turn up across them.
    CHECK(tbui::mapsPerPage() >= 1);
    CHECK(tbui::mapPages() * tbui::mapsPerPage() >= toybattle::kPlayableTerrainCount);
    for (int n = 0; n < toybattle::kPlayableTerrainCount; ++n) {
      const int i = toybattle::playableTerrainAt(n);
      bool found = false;
      for (int page = 0; page < tbui::mapPages() && !found; ++page) {
        tbui::MapPickModel model;
        model.page = page;
        Rendered out;
        buildTbMaps(out, model);
        CHECK(out.interactions.count() <= toybox::kMaxInteractions);
        found = out.target.drew(toybattle::terrainAt(i).name);
      }
      CHECK(found);
    }
    // The other direction, and the one that rots silently: PROVING GROUND is
    // ours and must never appear beside nine real boards. Without this, any
    // future off-by-one in the offset puts it back and every check above still
    // passes, because they only ever ask whether the real maps are present.
    for (int page = 0; page < tbui::mapPages(); ++page) {
      tbui::MapPickModel model;
      model.page = page;
      Rendered out;
      buildTbMaps(out, model);
      // BY NAME. This said terrainAt(0) and passed while the picker was
      // hiding the wrong board, because terrainAt(0) is Castle Field.
      CHECK(!out.target.drew("PROVING GROUND"));
    }
    // And nothing on the page is inverted, because a picker has no cursor.
    tbui::MapPickModel first;
    Rendered out;
    buildTbMaps(out, first);
    CHECK(rackTilesPainted(out, fui::Color::DarkGray) == 0);
  }

  for (int page = 0; page < tbui::howToPages(); ++page) {
    tbui::HowToModel model;
    model.page = page;
    Rendered out;
    buildTbHowTo(out, model);
    CHECK(out.interactions.count() <= toybox::kMaxInteractions);
    // Every page has a way forward. The first version of this in another game
    // put NEXT after three early-returning branches, so two of three pages had
    // none.
    CHECK(out.interactions.count() > 0);
    CHECK(out.target.drew(page + 1 == tbui::howToPages() ? "PLAY" : "NEXT"));
  }
}

// A single-line run wider than the rect it was given is a silent truncation:
// the SDK ellipsizes, draws, and logs nothing, so it looks exactly like text
// that fits. That is what the terrain card did to "IN THE BAR: TILE = TROOPS IN
// HAND, TRIANGLE = LEFT TO DRAW, CROSS = OUT OF THE GAME. TOP ROW IS THEIRS."
// for as long as the card existed -- 110 characters into a 448px row -- and
// what the header did to CURSED CEMETERY, which came out as CURSED CEMETER.
//
// Checked over every playable terrain, because the card is per-map and only the
// two maps with the longest names and the most special kinds ever showed it.
void testTheTerrainCardNeverTruncatesWhatItDraws() {
  for (int nth = 0; nth < toybattle::kPlayableTerrainCount; ++nth) {
    const int index = toybattle::playableTerrainAt(nth);
    const toybattle::Terrain& terrain = toybattle::terrainAt(index);
    for (int special = 0; special < 2; ++special) {
      tbui::BriefModel model;
      model.board = &terrain;
      model.specialBases = special != 0;
      Rendered out;
      buildTbBrief(out, model);
      for (const auto& run : out.target.texts) {
        if (run.style.maxLines != 1) continue;
        const fui::Size size = out.target.measureText(run.style.font, run.text.c_str(), run.style);
        CHECK(size.width <= run.rect.width);
      }
      // And the card itself fits the panel: the special-base list grows with
      // the map, and the troop list under it was already within one row of the
      // bottom edge on the four-kind maps.
      for (const auto& run : out.target.texts) {
        CHECK(run.rect.y >= 0);
        CHECK(run.rect.bottom() <= 800);
      }
    }
  }
}

// Nothing any rules page draws may land on the buttons, at any line height.
//
// The line height is the point. The old deck reserved a flat 132px for its
// caption, which holds four lines of the 20px cell this fake target used to
// have and three of the 45px cell the device actually renders -- so the suite
// was green while SPECIAL BASES drew its fourth line straight through PREV and
// PLAY. A layout that survives 20, 45 and 60 is one that measured rather than
// guessed.
void testNoRulesPageDrawsOverItsOwnButtons() {
  constexpr int16_t kActionTop = 800 - toybox::kMargin - toybox::kPillHeight;
  const int16_t heights[] = {20, 45, 60};
  for (const int16_t lineH : heights) {
    for (int page = 0; page < tbui::howToPages(); ++page) {
      tbui::HowToModel model;
      model.page = page;
      Rendered out;
      out.target.lineH = lineH;
      buildTbHowTo(out, model);
      CHECK(out.interactions.count() <= toybox::kMaxInteractions);
      // Every page still has a way forward, whatever the metric.
      CHECK(out.target.drew(page + 1 == tbui::howToPages() ? "PLAY" : "NEXT"));
      for (const auto& run : out.target.texts) {
        // The pill labels live in the action band by definition.
        if (run.text == "BACK" || run.text == "PREV" || run.text == "NEXT" || run.text == "PLAY") continue;
        CHECK(run.rect.bottom() <= kActionTop);
        CHECK(run.rect.y >= 0);
        CHECK(run.rect.x >= 0);
        CHECK(run.rect.right() <= 480);
      }
      // Pictures too: a spotlight bracket or a verdict mark hangs outside the
      // node it belongs to, and the inset has to cover the widest of them.
      for (const auto& rect : out.target.fills) {
        CHECK(rect.x >= 0);
        CHECK(rect.y >= 0);
        CHECK(rect.right() <= 480);
        CHECK(rect.bottom() <= 800);
      }
    }
  }

  // The ? card is one screen carrying two lists, and the one that varies is the
  // map's. Every playable board, at every metric: nothing off the panel.
  for (const int16_t lineH : heights) {
    for (int nth = 0; nth < toybattle::kPlayableTerrainCount; ++nth) {
      tbui::BriefModel model;
      model.board = &toybattle::terrainAt(toybattle::playableTerrainAt(nth));
      Rendered out;
      out.target.lineH = lineH;
      buildTbBrief(out, model);
      CHECK(out.interactions.count() <= toybox::kMaxInteractions);
      for (const auto& run : out.target.texts) {
        CHECK(run.rect.bottom() <= 800);
        CHECK(run.rect.right() <= 480);
        CHECK(run.rect.y >= 0);
      }
      // And every troop is still on it: a budget that silently drops the tail
      // of the list looks exactly like a list that fits.
      for (int k = 0; k < toybattle::kTroopKinds; ++k) {
        CHECK(out.target.drew(tbui::troopBlurb(static_cast<toybattle::Troop>(k))));
      }
    }
  }
}

// Every troop the rules deck draws has to be one that could be standing there.
//
// The pages are hand-authored, so nothing in the drawing enforces it, and they
// did not hold: COVERING put two enemy troops on bases with no walk back to
// their own H.Q. -- the exact rule the page after it teaches. A deck that
// breaks the game's rules in its own illustrations teaches them wrong.
//
// The walk is Game::reachable's: start from your H.Q., grow only through bases
// you hold. An H.Q. is the starting point and never a stepping stone. The one
// page about a base that has LOST its walk home marks that base with a cross,
// and those are the only exceptions allowed.
void testEveryRulesPositionCouldExist() {
  const int nodes = tbui::howToNodeCount();
  for (int page = 0; page < tbui::howToPages(); ++page) {
    for (int seat = 0; seat < 2; ++seat) {
      bool reached[16] = {};
      // Seed from this seat's H.Q.
      for (int n = 0; n < nodes; ++n) {
        if (!tbui::howToIsHq(n) || tbui::howToHqSeat(n) != seat) continue;
        for (int e = 0; e < tbui::howToLinkCount(); ++e) {
          int a = 0, b = 0;
          tbui::howToLinkAt(e, a, b);
          if (a == n) reached[b] = true;
          if (b == n) reached[a] = true;
        }
      }
      for (bool grew = true; grew;) {
        grew = false;
        for (int n = 0; n < nodes; ++n) {
          if (!reached[n] || tbui::howToIsHq(n)) continue;
          if (tbui::howToOwnerAt(page, n) != seat) continue;
          for (int e = 0; e < tbui::howToLinkCount(); ++e) {
            int a = 0, b = 0;
            tbui::howToLinkAt(e, a, b);
            const int other = a == n ? b : (b == n ? a : -1);
            if (other >= 0 && !reached[other]) {
              reached[other] = true;
              grew = true;
            }
          }
        }
      }
      for (int n = 0; n < nodes; ++n) {
        if (tbui::howToIsHq(n)) continue;
        if (tbui::howToOwnerAt(page, n) != seat) continue;
        if (tbui::howToCutOff(page, n)) continue;  // the page about losing the walk
        CHECK(reached[n]);
      }
    }
  }
}

// The board stays up when the game ends, so it has to carry the ending itself:
// the verdict is in the hint line, the way on is in the action bar, and the
// reason is marked where it happened. Mario, 2026-08-12 -- winning used to
// sweep the position away and replace it with a sentence.
void testTheFinishedBoardCarriesItsOwnEnding() {
  for (int mine = 0; mine < 2; ++mine) {
    toybattle::Game game;
    game.newGame(11u, static_cast<int>(toybattle::TerrainId::CastleField), 0, true);
    // Walk a troop onto an H.Q. the short way: hand the winner the slot.
    const toybattle::Terrain& b = game.board();
    int hq = -1;
    for (int s = b.baseCount; s < b.slotCount(); ++s) {
      if (b.hqOwner(s) == (mine == 1 ? 1 : 0)) hq = s;
    }
    CHECK(hq >= 0);
    game.placeSlot[game.placementCount] = static_cast<uint8_t>(hq);
    game.placeTile[game.placementCount] =
        static_cast<uint8_t>(((mine == 1 ? 0 : 1) << 3) | static_cast<int>(toybattle::Troop::Roxy));
    ++game.placementCount;
    game.winner = static_cast<uint8_t>(mine == 1 ? 0 : 1);
    game.ending = static_cast<uint8_t>(toybattle::Ending::HqCaptured);
    game.phase = static_cast<uint8_t>(toybattle::Phase::GameOver);

    tbui::BoardModel model;
    model.game = game;
    model.seat = 0;
    model.yourTurn = false;
    model.prompt = mine == 1 ? "YOU WIN: THEIR H.Q. IS TAKEN" : "YOU LOSE: YOUR H.Q. IS TAKEN";
    Rendered out;
    buildTbBoard(out, model);

    // The verdict is on screen, and so is the way on -- the objection that sent
    // this to its own screen the first time was that there was none.
    CHECK(out.target.drew(model.prompt));
    CHECK(out.target.drew("HOW IT ENDED"));
    // And none of the mid-turn controls, which would offer moves in a game that
    // is over.
    CHECK(!out.target.drew("DRAW 2"));
    CHECK(!out.target.drew("SKIP"));
    CHECK(!out.target.drew("WAIT"));

    // The way on has to ANSWER, not just draw (#197): a tap where HOW IT ENDED
    // sits routes to ActionResult, and the ? beside it to ActionBrief. Drawn
    // and dead is this fork's "a silent screen reads as a crash". The Activity's
    // gameLoop() no longer returns before this route on a finished board.
    const FakeTarget::TextRun* how = out.target.find("HOW IT ENDED");
    CHECK(how != nullptr);
    if (how != nullptr) {
      const fui::ActionEvent hit = out.tap(how->rect.x + how->rect.width / 2, how->rect.y + how->rect.height / 2);
      CHECK(hit.action == tbui::ActionResult);
    }
    const FakeTarget::TextRun* brief = out.target.find("?");
    CHECK(brief != nullptr);
    if (brief != nullptr) {
      const fui::ActionEvent hit =
          out.tap(brief->rect.x + brief->rect.width / 2, brief->rect.y + brief->rect.height / 2);
      CHECK(hit.action == tbui::ActionBrief);
    }
  }
}

void buildTbResult(Rendered& out, const tbui::ResultModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  tbui::buildResult(screen, model);
}

// HOW IT ENDED opens the Result screen, which was unreachable dead code until
// #197 routed its button -- so buildResult() had never drawn and nothing tested
// it. It names which of the three endings happened, and its two buttons answer.
void testTheResultScreenReads() {
  toybattle::Game game;
  game.newGame(11u, static_cast<int>(toybattle::TerrainId::CastleField), 0, true);
  // Seat 0 captures an H.Q., the same construction the finished-board test uses.
  const toybattle::Terrain& b = game.board();
  int hq = -1;
  for (int s = b.baseCount; s < b.slotCount(); ++s) {
    if (b.hqOwner(s) == 1) hq = s;
  }
  CHECK(hq >= 0);
  game.placeSlot[game.placementCount] = static_cast<uint8_t>(hq);
  game.placeTile[game.placementCount] = static_cast<uint8_t>((0 << 3) | static_cast<int>(toybattle::Troop::Roxy));
  ++game.placementCount;
  game.winner = 0;
  game.ending = static_cast<uint8_t>(toybattle::Ending::HqCaptured);
  game.phase = static_cast<uint8_t>(toybattle::Phase::GameOver);

  tbui::ResultModel model;
  model.game = game;
  model.seat = 0;
  Rendered out;
  buildTbResult(out, model);

  CHECK(out.interactions.count() <= toybox::kMaxInteractions);
  CHECK(out.target.drew("YOU WIN"));
  CHECK(out.target.drew("YOU TOOK THEIR H.Q."));
  CHECK(out.target.drew("DONE"));
  CHECK(out.target.drew("PLAY AGAIN"));

  const FakeTarget::TextRun* done = out.target.find("DONE");
  CHECK(done != nullptr);
  if (done != nullptr) {
    const fui::ActionEvent hit = out.tap(done->rect.x + done->rect.width / 2, done->rect.y + done->rect.height / 2);
    CHECK(hit.action == tbui::ActionDone);
  }
  const FakeTarget::TextRun* again = out.target.find("PLAY AGAIN");
  CHECK(again != nullptr);
  if (again != nullptr) {
    const fui::ActionEvent hit = out.tap(again->rect.x + again->rect.width / 2, again->rect.y + again->rect.height / 2);
    CHECK(hit.action == tbui::ActionAgain);
  }
}

void buildJaipurStart(Rendered& out, const jaipurui::StartModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  jaipurui::buildStartMenu(screen, model);
}

// Jaipur's front door drew "0 PLAYED 0 WON" for the app's whole life because
// startModel() never set the counters and the activity kept no tally (#196).
// With a real tally on the model, the record line has to print it.
void testJaipurRecordLine() {
  jaipurui::StartModel model;
  model.played = 12;
  model.won = 5;
  Rendered out;
  buildJaipurStart(out, model);
  CHECK(out.interactions.count() <= toybox::kMaxInteractions);
  CHECK(out.interactions.count() > 0);
  CHECK(out.target.drew("12 PLAYED   5 WON"));
  CHECK(!out.target.drew("0 PLAYED   0 WON"));
}

// Playing the other side has to be the same game seen from the other chair, not
// the same picture with the labels swapped. Two boards are not symmetric -- La
// Croisette's H.Q. are not mirror images, Caribbean Sea gives seat 0 two H.Q.
// against seat 1's one -- so on those, seat 1 was a game nobody could reach.
void testEitherSideSeesItsOwnHqAtTheBottom() {
  const int boards[] = {static_cast<int>(toybattle::TerrainId::LaCroisette),
                        static_cast<int>(toybattle::TerrainId::CaribbeanSea),
                        static_cast<int>(toybattle::TerrainId::CastleField)};
  for (const int which : boards) {
    for (int seat = 0; seat < 2; ++seat) {
      toybattle::Game game;
      game.newGame(5u, which, 0, true);
      const toybattle::Terrain& b = game.board();

      // Your own H.Q. is drawn below the middle of the board, whichever seat
      // you took, because the board turns round with you.
      int mine = -1;
      for (int s = b.baseCount; s < b.slotCount(); ++s) {
        if (b.hqOwner(s) == seat) mine = s;
      }
      CHECK(mine >= 0);
      const fui::Point at = tbui::slotCenter(device(), b, mine, seat);
      CHECK(at.y > 400);

      // And the letter under it says H. It read `hqOwner == 0`, which labelled
      // seat 1's own H.Q. as the enemy's.
      tbui::BoardModel model;
      model.game = game;
      model.seat = static_cast<uint8_t>(seat);
      model.yourTurn = game.turn == seat;
      model.prompt = "";
      Rendered out;
      buildTbBoard(out, model);
      const FakeTarget::TextRun* h = out.target.find("H");
      CHECK(h != nullptr);
      if (h != nullptr) CHECK(h->rect.y > 400);

      // The tap that lands on a slot is the slot the player is looking at.
      for (int s = 0; s < b.slotCount(); ++s) {
        const fui::Point p = tbui::slotCenter(device(), b, s, seat);
        CHECK(tbui::slotAt(device(), b, p.x, p.y, seat) == s);
      }

      // And YOUR troops are the ones knocked out of black, theirs the ones on
      // the ground -- the inversion is what says whose a troop is, so getting
      // it backwards swaps the two armies while the board still looks like a
      // board. Give each seat one troop and read the ink back.
      toybattle::Game two = game;
      two.placeSlot[two.placementCount] = 0;
      two.placeTile[two.placementCount] = static_cast<uint8_t>((seat << 3) | static_cast<int>(toybattle::Troop::Roxy));
      ++two.placementCount;
      two.placeSlot[two.placementCount] = 1;
      two.placeTile[two.placementCount] =
          static_cast<uint8_t>(((seat ^ 1) << 3) | static_cast<int>(toybattle::Troop::Jumbo));
      ++two.placementCount;

      tbui::BoardModel pair;
      pair.game = two;
      pair.seat = static_cast<uint8_t>(seat);
      pair.yourTurn = two.turn == seat;
      pair.prompt = "";
      Rendered ink;
      buildTbBoard(ink, pair);
      const FakeTarget::TextRun* yours = ink.target.find("7");   // Roxy, placed for `seat`
      const FakeTarget::TextRun* theirs = ink.target.find("3");  // Jumbo, placed for the other
      CHECK(yours != nullptr);
      CHECK(theirs != nullptr);
      if (yours != nullptr) CHECK(yours->color == fui::Color::White);
      if (theirs != nullptr) CHECK(theirs->color == fui::Color::Black);
    }
  }
}

// --- sudoku ------------------------------------------------------------------

sudoku::Workspace& sudokuWorkspace() {
  // 1.1KB. Static rather than a local so the stack frames here stay small.
  static sudoku::Workspace work;
  return work;
}

sudoku::Game aSudokuGame(const sudoku::Level level) {
  uint32_t rng = 0x51DA0000u + static_cast<uint32_t>(level) * 7919u;
  sudoku::Puzzle puzzle;
  const bool made = sudoku::generate(puzzle, level, sudokuWorkspace(), rng, 400);
  CHECK(made);
  sudoku::Game game;
  sudoku::startGame(game, puzzle);
  return game;
}

void buildSudokuBoard(Rendered& out, const sudokuui::BoardModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  sudokuui::buildBoard(screen, model);
}

// Every action a tap can reach anywhere on the panel. The grid and the pad are
// deliberately NOT in the interaction table -- ninety regions against a
// twenty-four slot buffer -- so this is the direct assertion that they are not,
// and it needs no access to the private geometry to make it.
std::vector<int> sudokuReachableActions(Rendered& out) {
  // A 7px lattice. The smallest control on any of these screens is a 50px grid
  // cell, so nothing tappable can hide between the samples, and a prime step
  // cannot line up with the 50px and 69px pitches and miss a whole column.
  std::vector<int> found;
  for (int y = 2; y < 800; y += 7) {
    for (int x = 2; x < 480; x += 7) {
      const fui::ActionEvent event = out.tap(x, y);
      if (event.action == fui::NO_ACTION) continue;
      bool seen = false;
      for (const int action : found) {
        if (action == static_cast<int>(event.action)) seen = true;
      }
      if (!seen) found.push_back(static_cast<int>(event.action));
    }
  }
  return found;
}

bool contains(const std::vector<int>& actions, const int action) {
  for (const int found : actions) {
    if (found == action) return true;
  }
  return false;
}

// Report box #695: "make the lines on the top grid darker, so that it is
// easier to differentiate each sub grid." The four rules between boxes were
// 3px, a third of the 9px frame around them, and read as cell lines. They
// are drawn at kBoxRule now: measured off the rendered board, not the constant.
void testSudokuBoxRulesStandOutFromCellLines() {
  sudokuui::BoardModel model;
  model.game = aSudokuGame(sudoku::Level::Easy);
  Rendered board;
  buildSudokuBoard(board, model);
  const int side = sudokuui::kGridSide;
  int boxRules = 0;
  int cellLines = 0;
  for (size_t i = 0; i < board.target.fills.size(); ++i) {
    const fui::Rect& r = board.target.fills[i];
    const bool across = r.width == side && r.height < side;
    const bool down = r.height == side && r.width < side;
    if (!across && !down) continue;
    const int weight = across ? r.height : r.width;
    if (weight == sudokuui::kBoxRule) boxRules++;
    if (weight == toybox::kHairline) cellLines++;
  }
  CHECK(boxRules == 4);
  CHECK(cellLines == 12);
  CHECK(sudokuui::kBoxRule > toybox::kRule);
  CHECK(sudokuui::kBoxRule < toybox::kBoardFrame);
}

// The pair has to be an exact inverse, not merely agree at the centres. Both
// halves matter: a rect the hit test does not cover is a dead region, and a
// point the hit test claims for a cell outside that cell's rect is a tap that
// lands somewhere the player did not touch.
void testTheSudokuGridAndItsHitTestAreExactInverses() {
  const fui::DeviceContext ctx = device();
  bool everyPixelMapsHome = true;
  bool everyClaimIsInsideItsRect = true;
  for (int cell = 0; cell < sudoku::kCells; ++cell) {
    const fui::Rect box = sudokuui::cellRect(ctx, cell);
    for (int y = box.y; y < box.bottom(); ++y) {
      for (int x = box.x; x < box.right(); ++x) {
        int got = -1;
        if (!sudokuui::cellAt(ctx, x, y, got) || got != cell) everyPixelMapsHome = false;
      }
    }
  }
  for (int y = 0; y < 800; ++y) {
    for (int x = 0; x < 480; ++x) {
      int got = -1;
      if (!sudokuui::cellAt(ctx, x, y, got)) continue;
      const fui::Rect box = sudokuui::cellRect(ctx, got);
      if (x < box.x || x >= box.right() || y < box.y || y >= box.bottom()) everyClaimIsInsideItsRect = false;
    }
  }
  CHECK(everyPixelMapsHome);
  CHECK(everyClaimIsInsideItsRect);

  // And the grid claims nothing in the header band or below the board.
  int stray = -1;
  CHECK(!sudokuui::cellAt(ctx, 240, 40, stray));
  CHECK(!sudokuui::cellAt(ctx, 240, 700, stray));
  CHECK(!sudokuui::cellAt(ctx, 2, 300, stray));
}

void testTheSudokuPadAndItsHitTestAreExactInverses() {
  const fui::DeviceContext ctx = device();
  bool everyPixelMapsHome = true;
  bool everyClaimIsInsideItsRect = true;
  for (int digit = 1; digit <= sudoku::kSize; ++digit) {
    const fui::Rect key = sudokuui::padKeyRect(ctx, digit);
    for (int y = key.y; y < key.bottom(); ++y) {
      for (int x = key.x; x < key.right(); ++x) {
        int got = -1;
        if (!sudokuui::padKeyAt(ctx, x, y, got) || got != digit) everyPixelMapsHome = false;
      }
    }
  }
  for (int y = 0; y < 800; ++y) {
    for (int x = 0; x < 480; ++x) {
      int got = -1;
      if (!sudokuui::padKeyAt(ctx, x, y, got)) continue;
      const fui::Rect key = sudokuui::padKeyRect(ctx, got);
      if (x < key.x || x >= key.right() || y < key.y || y >= key.bottom()) everyClaimIsInsideItsRect = false;
    }
  }
  CHECK(everyPixelMapsHome);
  CHECK(everyClaimIsInsideItsRect);

  // The pad sits under the grid and never over it: no point belongs to both.
  bool disjoint = true;
  for (int y = 0; y < 800; ++y) {
    for (int x = 0; x < 480; ++x) {
      int cell = -1;
      int digit = -1;
      if (sudokuui::cellAt(ctx, x, y, cell) && sudokuui::padKeyAt(ctx, x, y, digit)) disjoint = false;
    }
  }
  CHECK(disjoint);
}

// The board screen spends three interactions, and the ninety regions the player
// spends most of their time tapping spend none. This is the assertion that the
// twenty-four slot buffer is respected structurally rather than by luck.
void testTheSudokuBoardSpendsThreeInteractions() {
  sudokuui::BoardModel model;
  model.game = aSudokuGame(sudoku::Level::Easy);
  Rendered out;
  buildSudokuBoard(out, model);
  CHECK(!out.interactions.overflowed());

  const std::vector<int> actions = sudokuReachableActions(out);
  CHECK(actions.size() == 2);
  CHECK(contains(actions, sudokuui::ActionUndo));
  CHECK(contains(actions, sudokuui::ActionHint));

  // Every cell and every key answers nothing here, because both are hit-tested
  // by the activity against the geometry that drew them.
  const fui::DeviceContext ctx = device();
  bool gridIsSilent = true;
  for (int cell = 0; cell < sudoku::kCells; ++cell) {
    const fui::Rect box = sudokuui::cellRect(ctx, cell);
    if (out.tap(box.x + box.width / 2, box.y + box.height / 2).action != fui::NO_ACTION) gridIsSilent = false;
  }
  bool padIsSilent = true;
  for (int digit = 1; digit <= sudoku::kSize; ++digit) {
    const fui::Rect key = sudokuui::padKeyRect(ctx, digit);
    if (out.tap(key.x + key.width / 2, key.y + key.height / 2).action != fui::NO_ACTION) padIsSilent = false;
  }
  CHECK(gridIsSilent);
  CHECK(padIsSilent);
}

// The status capsule is a readout while you solve and a door once you are
// finished. A readout that answers a tap is a control the player has to learn
// is not one, which is the bug chess's own capsule test pins.
void testTheSudokuCapsuleIsInertUntilTheGridIsFinished() {
  sudokuui::BoardModel playing;
  playing.game = aSudokuGame(sudoku::Level::Easy);
  Rendered mid;
  buildSudokuBoard(mid, playing);
  CHECK(!contains(sudokuReachableActions(mid), sudokuui::ActionSeeResult));

  sudokuui::BoardModel solved;
  solved.game = playing.game;
  for (int cell = 0; cell < sudoku::kCells; ++cell) {
    if (sudoku::isGiven(solved.game, cell)) continue;
    solved.game.entry[cell] = solved.game.puzzle.solution[cell];
  }
  solved.game.solvedFlag = 1;
  Rendered done;
  buildSudokuBoard(done, solved);
  CHECK(!done.interactions.overflowed());
  CHECK(contains(sudokuReachableActions(done), sudokuui::ActionSeeResult));
}

// --- train tracks ------------------------------------------------------------

namespace traintrackstest {

namespace tt = traintracks;

tt::GenWork& work() {
  // ~8.5KB of solver scratch; static so no test frame carries it.
  static tt::GenWork scratch;
  return scratch;
}

struct Game {
  tt::Puzzle puzzle{};
  tt::Board board{};
};

Game aGame(const tt::Level level) {
  Game game;
  tt::Generated made;
  const bool ok = tt::generate(level, 0x7A1A0000u + static_cast<uint32_t>(level), 400, made, work());
  CHECK(ok);
  game.puzzle = made.puzzle;
  tt::resetBoard(game.board, game.puzzle);
  return game;
}

traintracksui::BoardModel modelOf(const Game& game, const tt::Level level) {
  traintracksui::BoardModel model;
  model.puzzle = &game.puzzle;
  model.board = &game.board;
  model.level = level;
  return model;
}

void build(Rendered& out, const traintracksui::BoardModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  traintracksui::buildBoard(screen, model);
}

std::vector<int> reachable(Rendered& out) { return sudokuReachableActions(out); }

constexpr tt::Level kAllLevels[] = {tt::Level::Easy, tt::Level::Medium, tt::Level::Hard};

// The grid is hit-tested by the activity from the geometry that drew it, so
// the pair must be exact inverses at every size a level can deal: every pixel
// of a square maps home, and nothing outside a square is claimed for it.
void gridAndHitTestAreExactInverses() {
  const fui::DeviceContext ctx = device();
  for (const tt::Level level : kAllLevels) {
    const int n = tt::spec(level).size;
    const traintracksui::Geometry g = traintracksui::boardGeometry(ctx, n);
    bool home = true;
    bool inside = true;
    for (int r = 0; r < n; ++r) {
      for (int c = 0; c < n; ++c) {
        const fui::Rect box = traintracksui::cellRect(g, r, c);
        for (int y = box.y; y < box.bottom(); ++y) {
          for (int x = box.x; x < box.right(); ++x) {
            int gr = -1;
            int gc = -1;
            if (!traintracksui::cellAt(g, x, y, gr, gc) || gr != r || gc != c) home = false;
          }
        }
      }
    }
    for (int y = 0; y < 800; ++y) {
      for (int x = 0; x < 480; ++x) {
        int gr = -1;
        int gc = -1;
        if (!traintracksui::cellAt(g, x, y, gr, gc)) continue;
        const fui::Rect box = traintracksui::cellRect(g, gr, gc);
        if (x < box.x || x >= box.right() || y < box.y || y >= box.bottom()) inside = false;
      }
    }
    CHECK(home);
    CHECK(inside);
  }
}

// The sizes the doc quotes, and the order things stack in: clue band, grid,
// status, controls, all inside the panel with the grid clear of the controls.
void eachLevelFitsThePanel() {
  const fui::DeviceContext ctx = device();
  const int16_t expected[] = {64, 50, 40};
  int k = 0;
  for (const tt::Level level : kAllLevels) {
    const int n = tt::spec(level).size;
    const traintracksui::Geometry g = traintracksui::boardGeometry(ctx, n);
    CHECK(g.cell == expected[k++]);
    const fui::Rect last = traintracksui::cellRect(g, n - 1, n - 1);
    CHECK(g.rowClueX >= 0);
    CHECK(last.right() <= ctx.width);
    CHECK(g.colClueY < g.gridY);
    CHECK(last.bottom() < g.statusY);
    CHECK(g.statusY < g.controlsY);
    CHECK(g.controlsY < ctx.height);
  }
  // 6x6 is held at the cap rather than filling the width with tiles.
  CHECK(traintracksui::boardGeometry(ctx, 6).cell < (480 - 80) / 6);
}

// Five controls and nothing else: the 144 squares are hit-tested by the
// activity, so they spend none of the twenty-four slots, and every label is
// whole in its box.
void theBoardSpendsFiveControls() {
  for (const tt::Level level : kAllLevels) {
    Game game = aGame(level);
    // Two moves and one undone, so both history controls are live.
    int moves = 0;
    for (int i = 0; i < tt::kMaxCells && moves < 2; ++i) {
      const int r = tt::rowOf(i);
      const int c = tt::colOf(i);
      if (r < game.puzzle.size && c < game.puzzle.size && tt::tapCell(game.board, game.puzzle, r, c)) ++moves;
    }
    CHECK(moves == 2);
    CHECK(tt::undo(game.board) >= 0);
    Rendered out;
    build(out, modelOf(game, level));
    CHECK(!out.interactions.overflowed());
    const std::vector<int> actions = reachable(out);
    CHECK(actions.size() == 5);
    CHECK(contains(actions, traintracksui::ActionUndo));
    CHECK(contains(actions, traintracksui::ActionRedo));
    CHECK(contains(actions, traintracksui::ActionCheck));
    CHECK(contains(actions, traintracksui::ActionHint));
    CHECK(contains(actions, traintracksui::ActionMenu));
    for (const char* label : {"UNDO", "REDO", "CHECK", "HINT", "MENU"}) CHECK(drewLabelWhole(out, label));
    // The header is the name alone; the level is on the SOLVED header.
    CHECK(drewLabelWhole(out, "TRAIN TRACKS"));
    CHECK(!drewText(out, traintracksui::levelName(level)));

    const traintracksui::Geometry g = traintracksui::boardGeometry(device(), game.puzzle.size);
    bool silent = true;
    for (int r = 0; r < game.puzzle.size; ++r) {
      for (int c = 0; c < game.puzzle.size; ++c) {
        const fui::Rect box = traintracksui::cellRect(g, r, c);
        if (out.tap(box.x + box.width / 2, box.y + box.height / 2).action != fui::NO_ACTION) silent = false;
      }
    }
    CHECK(silent);
  }
}

// Every clue is drawn, and drawn whole, including the two-digit "10".
void everyClueIsWhole() {
  Game game = aGame(tt::Level::Hard);
  game.puzzle.rowClue[0] = 10;  // the widest a clue can be
  Rendered out;
  build(out, modelOf(game, tt::Level::Hard));
  CHECK(drewLabelWhole(out, "10"));
  for (int i = 1; i < game.puzzle.size; ++i) {
    char text[12];
    std::snprintf(text, sizeof(text), "%d", game.puzzle.colClue[i]);
    CHECK(drewLabelWhole(out, text));
  }
}

// A fresh board has nothing to undo or redo, and those two are drawn but
// cannot be tapped. MENU is always the way out of a deal.
void aFreshBoardOffersNoHistory() {
  Game game = aGame(tt::Level::Easy);
  Rendered out;
  build(out, modelOf(game, tt::Level::Easy));
  const std::vector<int> actions = reachable(out);
  CHECK(!contains(actions, traintracksui::ActionUndo));
  CHECK(!contains(actions, traintracksui::ActionRedo));
  CHECK(contains(actions, traintracksui::ActionMenu));
  CHECK(drewText(out, "UNDO"));
}

// Solved, the board is finished: CHECK and HINT have nothing left to say.
void aSolvedBoardStopsOfferingHelp() {
  Game game = aGame(tt::Level::Easy);
  traintracksui::BoardModel model = modelOf(game, tt::Level::Easy);
  model.solved = true;
  Rendered out;
  build(out, model);
  const std::vector<int> actions = reachable(out);
  CHECK(!contains(actions, traintracksui::ActionCheck));
  CHECK(!contains(actions, traintracksui::ActionHint));
  CHECK(contains(actions, traintracksui::ActionNewGame));
  CHECK(drewText(out, "SOLVED"));
}

// While solving the status line is blank: the clues already say how each line
// stands. It speaks only for CHECK and HINT, and says nothing about counts.
void theStatusIsQuietWhileSolving() {
  Game game = aGame(tt::Level::Medium);
  Rendered quiet;
  build(quiet, modelOf(game, tt::Level::Medium));
  for (const auto& run : quiet.target.texts) CHECK(run.text.find("LAID") == std::string::npos);

  traintracksui::BoardModel model = modelOf(game, tt::Level::Medium);
  model.notice = "2 WRONG";
  Rendered told;
  build(told, model);
  CHECK(drewLabelWhole(told, "2 WRONG"));
  CHECK(drewLabelWhole(told, "2ND HINT") == false);
  model.notice = "2ND HINT";
  Rendered hinted;
  build(hinted, model);
  CHECK(drewLabelWhole(hinted, "2ND HINT"));
  model.notice = "LAST MOVE IS YOURS";
  Rendered last;
  build(last, model);
  CHECK(drewLabelWhole(last, "LAST MOVE IS YOURS"));
  model.notice = "NOTHING WRONG SO FAR";
  Rendered fine;
  build(fine, model);
  CHECK(drewLabelWhole(fine, "NOTHING WRONG SO FAR"));
}

// CHECK marks each wrong square with a notch in its corner and nothing else,
// and HINT brackets the square it filled: marks on the cell, never over the
// rail. A solved board wears neither.
void checkAndHintMarkTheSquareNotThePiece() {
  Game game = aGame(tt::Level::Easy);
  uint8_t wrong[tt::kMaxCells] = {};
  int target = -1;
  for (int i = 0; i < tt::kMaxCells && target < 0; ++i) {
    if (tt::inside(game.puzzle, tt::rowOf(i), tt::colOf(i)) && !game.puzzle.solution[i]) target = i;
  }
  CHECK(target >= 0);
  game.board.cell[target] = tt::kTrack;
  CHECK(tt::checkBoard(game.puzzle, game.board, wrong) == 1);

  traintracksui::BoardModel model = modelOf(game, tt::Level::Easy);
  Rendered plain;
  build(plain, model);
  model.wrong = wrong;
  Rendered checked;
  build(checked, model);
  CHECK(checked.target.triangles.size() == plain.target.triangles.size() + 1);

  model.wrong = nullptr;
  model.hintCell = target;
  Rendered hinted;
  build(hinted, model);
  CHECK(hinted.target.fills.size() == plain.target.fills.size() + 8);  // four corner brackets, two bars each

  model.solved = true;
  model.wrong = wrong;
  Rendered done;
  build(done, model);
  model.wrong = nullptr;
  model.hintCell = -1;
  Rendered doneBare;
  build(doneBare, model);
  CHECK(done.target.triangles.size() == doneBare.target.triangles.size());
  CHECK(done.target.fills.size() == doneBare.target.fills.size());
}

// CHECK's notch marks the square, not the piece: on a curve that turns
// through the notch's own corner, no sleeper reaches into it, at any level.
void theCheckNotchClearsACornerCurve() {
  for (const tt::Level level : {tt::Level::Easy, tt::Level::Medium, tt::Level::Hard}) {
    Game game = aGame(level);
    int at = -1;
    for (int i = 0; i < tt::kMaxCells && at < 0; ++i) {
      if (tt::inside(game.puzzle, tt::rowOf(i), tt::colOf(i)) && !game.puzzle.given[i] &&
          tt::gateSide(game.puzzle, tt::rowOf(i), tt::colOf(i)) < 0) {
        at = i;
      }
    }
    game.board.cell[at] = tt::kTrack;
    game.board.pin[at] = tt::dirBit(tt::kNorth) | tt::dirBit(tt::kEast);
    uint8_t wrong[tt::kMaxCells] = {};
    wrong[at] = 1;
    traintracksui::BoardModel model = modelOf(game, level);
    model.wrong = wrong;
    Rendered out;
    build(out, model);
    const traintracksui::Geometry g = traintracksui::boardGeometry(device(), game.puzzle.size);
    const fui::Rect box = traintracksui::cellRect(g, tt::rowOf(at), tt::colOf(at));
    const int right = box.x + box.width - 1;
    const int topY = box.y + 1;
    // The notch: the triangle with a corner at the square's top right.
    int leg = 0;
    for (const auto& t : out.target.triangles) {
      for (const fui::Point q : {t.a, t.b, t.c}) {
        if (q.x == right && q.y > topY) leg = std::max(leg, q.y - topY);
      }
    }
    CHECK(leg > 0);
    // Every stroke drawn in the square stays outside it, with a little air:
    // measured as distance in from the corner along both edges, plus half
    // the stroke.
    for (const auto& seg : out.target.lines) {
      for (const fui::Point q : {seg.a, seg.b}) {
        if (q.x < box.x || q.y < box.y || q.x >= box.x + box.width || q.y >= box.y + box.height) continue;
        const int inX = right - q.x;
        const int inY = q.y - topY;
        CHECK(inX + inY - seg.width / 2 > leg);
      }
    }
  }
}

// The how-to board stands still while the pages turn: the same grid, in the
// same place, on every page, so only the marks on it change.
void theHowToBoardStandsStill() {
  fui::Rect first{};
  for (int page = 0; page < traintracksui::howToPages(); ++page) {
    traintracksui::HowToModel model;
    model.page = page;
    Rendered out;
    const fui::DeviceContext ctx = device();
    const fui::InputSnapshot noInput{};
    {
      toybox::Frame frame(out.target, ctx, noInput, out.interactions);
      toybox::Screen screen(frame, toybox::themeTokens());
      traintracksui::buildHowTo(screen, model);
    }
    // The board's frame: the largest square black fill on the page.
    fui::Rect frame{};
    for (size_t k = 0; k < out.target.fills.size(); ++k) {
      const fui::Rect& f = out.target.fills[k];
      if (f.width == f.height && out.target.fillPaints[k].color == fui::Color::Black && f.width > frame.width)
        frame = f;
    }
    CHECK(frame.width > 100);
    if (page == 0) {
      first = frame;
    } else {
      CHECK(frame.x == first.x && frame.y == first.y && frame.width == first.width);
    }
  }
}

// The play and solved screens' buttons keep the front door's page margin;
// only the board runs nearly to the panel's edge.
void theBoardButtonsKeepThePageMargin() {
  for (const bool solved : {false, true}) {
    Game game = aGame(tt::Level::Hard);
    traintracksui::BoardModel model = modelOf(game, tt::Level::Hard);
    model.solved = solved;
    Rendered out;
    build(out, model);
    int left = 9999;
    int right = 0;
    for (size_t i = 0; i < out.interactions.count(); ++i) {
      const fui::Rect& r = out.interactions.data()[i].rect;
      left = std::min<int>(left, r.x);
      right = std::max<int>(right, r.x + r.width);
    }
    CHECK(left == toybox::kMargin);
    CHECK(right == device().width - toybox::kMargin);
    const traintracksui::Geometry g = traintracksui::boardGeometry(device(), game.puzzle.size);
    CHECK(g.rowClueX < toybox::kMargin);  // the board itself is not inset
  }
}

// The two stations are the same ringed dot, one on each opening in the frame:
// the line can be laid from either end, so neither says which way it runs.
void theStationsAreTwoMatchingDots() {
  Game game = aGame(tt::Level::Medium);
  traintracksui::BoardModel model = modelOf(game, tt::Level::Medium);
  Rendered out;
  build(out, model);
  // No arrows, and with no CHECK marks nothing else draws a triangle.
  CHECK(out.target.triangles.empty());
  const traintracksui::Geometry g = traintracksui::boardGeometry(device(), game.puzzle.size);
  int dots = 0;
  int holes = 0;
  for (size_t k = 0; k < out.target.fills.size(); ++k) {
    const fui::Rect& f = out.target.fills[k];
    if (f.width != f.height || f.width < 15 || f.width > 31) continue;
    // Centred on the frame, outside the grid's own squares.
    const int cx = f.x + f.width / 2;
    const int cy = f.y + f.height / 2;
    const int side = g.n * g.cell;
    const bool onFrame = cx < g.gridX || cy < g.gridY || cx >= g.gridX + side || cy >= g.gridY + side;
    if (!onFrame) continue;
    if (out.target.fillPaints[k].color == fui::Color::Black) ++dots;
    if (out.target.fillPaints[k].color == fui::Color::White) ++holes;
  }
  CHECK(dots == 2);
  CHECK(holes == 2);
}

// The finished board keeps its place and trades the rail for one door in the
// same footprint, says SOLVED in the band, and gives the time, large, with
// whether help was used under it, in ink rather than in a second solid shape.
void theSolvedBoardIsTheResult() {
  Game game = aGame(tt::Level::Hard);
  traintracksui::BoardModel model = modelOf(game, tt::Level::Hard);
  model.solved = true;
  model.elapsedMs = (4 * 60 + 12) * 1000;
  Rendered unaided;
  build(unaided, model);
  CHECK(drewText(unaided, "SOLVED"));
  CHECK(drewLabelWhole(unaided, "4:12"));
  CHECK(drewLabelWhole(unaided, "CLEAN WIN"));
  CHECK(drewLabelWhole(unaided, "NEW PUZZLE"));
  {
    const traintracksui::Geometry g = traintracksui::boardGeometry(device(), game.puzzle.size);
    int timeAt = -1;
    int tallyAt = -1;
    for (const auto& run : unaided.target.texts) {
      if (run.text == "4:12") {
        CHECK(run.style.font == toybox::kDisplayFont);
        timeAt = run.rect.y;
      }
      if (run.text == "CLEAN WIN") tallyAt = run.rect.y;
    }
    // Under the board, the time above the tally.
    CHECK(timeAt > g.gridY && tallyAt > timeAt);
  }
  const std::vector<int> actions = reachable(unaided);
  CHECK(actions.size() == 1);
  CHECK(contains(actions, traintracksui::ActionNewGame));

  // Every square of a finished route is drawn as rail, never as the open
  // block that means "not resolved yet", however tightly the route winds.
  {
    Game full = aGame(tt::Level::Hard);
    for (int i = 0; i < tt::kMaxCells; ++i) {
      if (tt::inside(full.puzzle, tt::rowOf(i), tt::colOf(i)))
        full.board.cell[i] = full.puzzle.solution[i] ? tt::kTrack : tt::kCross;
    }
    traintracksui::BoardModel finished = modelOf(full, tt::Level::Hard);
    finished.solved = true;
    Rendered out;
    build(out, finished);
    const traintracksui::Geometry g = traintracksui::boardGeometry(device(), full.puzzle.size);
    int openBlocks = 0;
    for (const auto& stroke : out.target.strokes) {
      if (stroke.width == toybox::kRule && stroke.rect.width == g.cell - 2 * (g.cell / 4)) ++openBlocks;
    }
    CHECK(openBlocks == 0);
  }

  // Every curve is six chords of arc and two sleepers across it, a straight's
  // rail is one line (its sleepers are fills), and every cross two strokes;
  // nothing else on the board is drawn as a line. So a
  // finished board's line count is exact, and a curve that lost its sleepers
  // shows up here.
  {
    Game full = aGame(tt::Level::Hard);
    int curves = 0;
    int straights = 0;
    int crosses = 0;
    for (int i = 0; i < tt::kMaxCells; ++i) {
      if (!tt::inside(full.puzzle, tt::rowOf(i), tt::colOf(i))) continue;
      const uint8_t mask = full.puzzle.solution[i];
      full.board.cell[i] = mask ? tt::kTrack : tt::kCross;
      if (!mask) {
        ++crosses;
      } else if ((mask & 0x5) == 0x5 || (mask & 0xA) == 0xA) {
        ++straights;
      } else {
        ++curves;
      }
    }
    CHECK(curves > 0);
    traintracksui::BoardModel finished = modelOf(full, tt::Level::Hard);
    finished.solved = true;
    Rendered out;
    build(out, finished);
    CHECK(static_cast<int>(out.target.lines.size()) == 8 * curves + straights + 2 * crosses);
  }

  // The help it took, counted, and never cut however long the tally runs.
  model.hints = 2;
  model.checks = 1;
  Rendered helped;
  build(helped, model);
  CHECK(drewLabelWhole(helped, "2 HINTS, 1 CHECK"));
  model.hints = 1;
  model.checks = 0;
  Rendered oneHint;
  build(oneHint, model);
  CHECK(drewLabelWhole(oneHint, "1 HINT"));
  model.hints = 0;
  model.checks = 3;
  Rendered checks;
  build(checks, model);
  CHECK(drewLabelWhole(checks, "3 CHECKS"));
  model.elapsedMs = (61 * 60 + 2) * 1000;
  model.hints = 65535;
  model.checks = 65535;
  Rendered worst;
  build(worst, model);
  CHECK(drewLabelWhole(worst, "1:01:02"));
  CHECK(drewLabelWhole(worst, "65535 HINTS, 65535 CHECKS"));
}

// A finger resting on a square long enough to mean a cross draws the square's
// four grid lines heavy and a ring outside the board's frame, so the hold is
// visibly registering before it fires.
void aHoldIsDrawnBeforeItFires() {
  Game game = aGame(tt::Level::Easy);
  traintracksui::BoardModel model = modelOf(game, tt::Level::Easy);
  Rendered plain;
  build(plain, model);
  model.holdCell = tt::cellIndex(2, 2);
  Rendered held;
  build(held, model);
  CHECK(held.target.fills.size() == plain.target.fills.size() + 8);
  model.solved = true;
  Rendered done;
  build(done, model);
  model.holdCell = -1;
  Rendered doneBare;
  build(doneBare, model);
  CHECK(done.target.fills.size() == doneBare.target.fills.size());
}

// --- the front door ---

void buildMenu(Rendered& out, const traintracksui::MenuModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  traintracksui::buildMenu(screen, model);
}

void buildNewGame(Rendered& out, const traintracksui::NewGameModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  traintracksui::buildNewGame(screen, model);
}

tt::Game asGame(const Game& from, const tt::Level level) {
  tt::Game game;
  game.level = level;
  game.puzzle = from.puzzle;
  game.board = from.board;
  game.elapsedMs = 95 * 1000;
  return game;
}

// The front door while a game is unfinished: the game, CONTINUE, and NEW
// PUZZLE, and nothing else. No difficulty: that is chosen where its puzzle can
// be seen.
void theFrontDoorIsContinueOrNew() {
  tt::Game game = asGame(aGame(tt::Level::Medium), tt::Level::Medium);
  traintracksui::MenuModel saved;
  saved.game = &game;
  Rendered resume;
  buildMenu(resume, saved);
  CHECK(!resume.interactions.overflowed());
  CHECK(drewLabelWhole(resume, "CONTINUE"));
  CHECK(drewLabelWhole(resume, "NEW PUZZLE"));
  CHECK(drewText(resume, "MEDIUM IN PROGRESS, 1:35"));
  CHECK(!drewText(resume, "HOW TO PLAY"));
  CHECK(!resume.has(traintracksui::ActionLevel));
  const std::vector<int> actions = reachable(resume);
  CHECK(actions.size() == 2);
  CHECK(contains(actions, traintracksui::ActionPlay));
  CHECK(contains(actions, traintracksui::ActionNewGame));
}

// The new-puzzle screen, which is also the front door with nothing unfinished:
// every difficulty a tap away with the chosen one inverted, the deal it made
// on show, PLAY PUZZLE once there is one, and HOW TO PLAY. It is the same
// screen whatever is saved.
void theNewPuzzleScreenShowsWhatItDeals() {
  for (const tt::Level level : kAllLevels) {
    Game made = aGame(level);
    tt::Game preview = asGame(made, level);

    traintracksui::NewGameModel laying;
    laying.selected = level;
    Rendered wait;
    buildNewGame(wait, laying);
    CHECK(!wait.interactions.overflowed());
    CHECK(drewLabelWhole(wait, "LAYING TRACK"));
    CHECK(!wait.has(traintracksui::ActionPlayPreview));

    traintracksui::NewGameModel ready = laying;
    ready.preview = &preview;
    Rendered dealt;
    buildNewGame(dealt, ready);
    CHECK(!dealt.interactions.overflowed());
    CHECK(drewLabelWhole(dealt, "PLAY PUZZLE"));
    CHECK(drewLabelWhole(dealt, "HOW TO PLAY"));
    CHECK(!drewText(dealt, "LAYING TRACK"));
    for (const char* name : {"EASY", "MEDIUM", "HARD"}) CHECK(drewLabelWhole(dealt, name));
    const std::vector<int> actions = reachable(dealt);
    CHECK(contains(actions, traintracksui::ActionPlayPreview));
    CHECK(contains(actions, traintracksui::ActionHowTo));
    CHECK(contains(actions, traintracksui::ActionLevel));
    CHECK(actions.size() == 3);
    int levels = 0;
    for (size_t i = 0; i < dealt.interactions.count(); ++i) {
      if (dealt.interactions.data()[i].action == traintracksui::ActionLevel) ++levels;
    }
    CHECK(levels == tt::kLevelCount);
    bool chosenInverted = false;
    for (const auto& run : dealt.target.texts) {
      if (run.text == traintracksui::levelName(level) && run.color == fui::Color::White) chosenInverted = true;
    }
    CHECK(chosenInverted);
    // The preview is the deal itself: its stations are drawn, a ringed dot
    // each (a black disc with a white one inside, both square fills, far
    // smaller than the frame, which is drawn the same way). No size
    // line; the difficulty already says it.
    int rings = 0;
    for (size_t k = 0; k + 1 < dealt.target.fills.size(); ++k) {
      const fui::Rect& a = dealt.target.fills[k];
      const fui::Rect& b = dealt.target.fills[k + 1];
      if (a.width == a.height && b.width == b.height && b.width < a.width && a.width >= 9 && a.width <= 40 &&
          dealt.target.fillPaints[k].color == fui::Color::Black &&
          dealt.target.fillPaints[k + 1].color == fui::Color::White && a.x + a.width / 2 == b.x + b.width / 2 &&
          a.y + a.height / 2 == b.y + b.height / 2) {
        ++rings;
      }
    }
    CHECK(rings == 2);
    for (const auto& run : dealt.target.texts) CHECK(run.text.find(" BY ") == std::string::npos);
  }
}

// The bottom row owns the bottom edge. On the Picco, taps aimed at it read 781
// to 794 against a drawn 732 to 784, so each control there must answer right
// down to the panel's last row, and nothing above it may lose its own taps.
void theBottomRowReachesTheEdge() {
  const int edgeY = 798;
  Game game = aGame(tt::Level::Medium);
  // Two moves and one undone, so UNDO and REDO are both live.
  int moves = 0;
  for (int i = 0; i < tt::kMaxCells && moves < 2; ++i) {
    if (tt::inside(game.puzzle, tt::rowOf(i), tt::colOf(i)) &&
        tt::tapCell(game.board, game.puzzle, tt::rowOf(i), tt::colOf(i))) {
      ++moves;
    }
  }
  tt::undo(game.board);
  Rendered board;
  build(board, modelOf(game, tt::Level::Medium));
  CHECK(board.tap(120, edgeY).action == traintracksui::ActionUndo);
  CHECK(board.tap(360, edgeY).action == traintracksui::ActionRedo);

  traintracksui::BoardModel solvedModel = modelOf(game, tt::Level::Medium);
  solvedModel.solved = true;
  Rendered solved;
  build(solved, solvedModel);
  CHECK(solved.tap(240, edgeY).action == traintracksui::ActionNewGame);

  tt::Game saved = asGame(game, tt::Level::Medium);
  traintracksui::MenuModel menu;
  menu.game = &saved;
  Rendered door;
  buildMenu(door, menu);
  CHECK(door.tap(240, edgeY).action == traintracksui::ActionNewGame);

  traintracksui::NewGameModel deal;
  deal.selected = tt::Level::Medium;
  deal.preview = &saved;
  Rendered dealt;
  buildNewGame(dealt, deal);
  CHECK(dealt.tap(240, edgeY).action == traintracksui::ActionHowTo);
  // PLAY PUZZLE, just above, keeps its own taps.
  CHECK(dealt.tap(240, 700).action == traintracksui::ActionPlayPreview);

  for (int page = 0; page < traintracksui::howToPages(); ++page) {
    traintracksui::HowToModel how;
    how.page = page;
    Rendered out;
    const fui::DeviceContext ctx = device();
    const fui::InputSnapshot noInput{};
    {
      toybox::Frame frame(out.target, ctx, noInput, out.interactions);
      toybox::Screen screen(frame, toybox::themeTokens());
      traintracksui::buildHowTo(screen, how);
    }
    CHECK(out.tap(240, edgeY).action == traintracksui::ActionHowToNext);
  }
}

// --- how to play ---

void everyHowToPageFitsAndMovesOn() {
  const int pages = traintracksui::howToPages();
  CHECK(pages >= 2 && pages <= 4);
  for (int page = 0; page < pages; ++page) {
    traintracksui::HowToModel model;
    model.page = page;
    Rendered out;
    const fui::DeviceContext ctx = device();
    const fui::InputSnapshot noInput{};
    {
      toybox::Frame frame(out.target, ctx, noInput, out.interactions);
      toybox::Screen screen(frame, toybox::themeTokens());
      traintracksui::buildHowTo(screen, model);
    }
    CHECK(!out.interactions.overflowed());
    CHECK(drewLabelWhole(out, page + 1 < pages ? "NEXT" : "GOT IT"));
    const std::vector<int> actions = reachable(out);
    CHECK(actions.size() == 1);
    CHECK(contains(actions, traintracksui::ActionHowToNext));
    // A real board, drawn by the play screen's own code: its clues are there.
    CHECK(drewText(out, "3"));
    // Every sentence whole: none may be cut on the panel.
    for (const auto& run : out.target.texts) {
      if (run.style.maxLines == 1 && run.text.size() > 1) {
        CHECK(out.target.measureText(run.style.font, run.text.c_str(), run.style).width <= run.rect.width);
      }
    }
  }
}

}  // namespace traintrackstest

// A control that cannot act dims. It does not disappear, because a button that
// vanishes takes its space with it and the layout jumps.
void testTheSudokuUndoDimsRatherThanVanishing() {
  sudokuui::BoardModel model;
  model.game = aSudokuGame(sudoku::Level::Easy);
  CHECK(!sudoku::canUndo(model.game));
  Rendered fresh;
  buildSudokuBoard(fresh, model);
  CHECK(fresh.target.find("UNDO") != nullptr);
  CHECK(fresh.target.find("HINT") != nullptr);

  sudoku::tapCell(model.game, 0);
  CHECK(sudoku::canUndo(model.game));
  Rendered used;
  buildSudokuBoard(used, model);
  CHECK(used.target.find("UNDO") != nullptr);
}

// The front door destroys the saved puzzle unless it says RESUME, so the label
// and the caption above it have to agree about which case this is. They are
// written from one switch on sudoku::menuOffer, but nothing in the rules suite
// can see buildMenu -- host-tests/sudoku links only SudokuCore.cpp. So the
// pairing is asserted HERE, on the drawn strings, where a wrong label is
// exactly what a player would read.
void testTheSudokuDoorAgreesWithItsCaption() {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  const sudoku::Game medium = aSudokuGame(sudoku::Level::Medium);

  struct Case {
    const char* what;
    bool hasGame;
    bool solved;
    sudoku::Level menuLevel;
    const char* action;
    const char* caption;
  };
  const Case cases[] = {
      {"no save at all", false, false, sudoku::Level::Medium, "NEW PUZZLE", "NOT STARTED"},
      {"an unsolved game at its own level", true, false, sudoku::Level::Medium, "RESUME", nullptr},
      {"the same game, menu moved away", true, false, sudoku::Level::Hard, "NEW PUZZLE", "HARD, STARTING FRESH"},
      {"a finished game at its own level", true, true, sudoku::Level::Medium, "NEW PUZZLE", "LAST ONE SOLVED"},
  };

  for (const auto& one : cases) {
    sudokuui::MenuModel model;
    model.hasGame = one.hasGame;
    model.game = medium;
    model.game.solvedFlag = one.solved ? 1 : 0;
    model.level = one.menuLevel;
    Rendered out;
    toybox::Frame frame(out.target, ctx, noInput, out.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    sudokuui::buildMenu(screen, model);

    // RESUME appears when and ONLY when the door opens the saved grid. The
    // shipped bug was a door labelled one thing and wired to another.
    const bool resumes = sudoku::canResume(model.game, model.hasGame, model.level);
    CHECK(resumes == (std::strcmp(one.action, "RESUME") == 0));
    CHECK(out.target.find(one.action) != nullptr);
    CHECK(out.target.find(resumes ? "NEW PUZZLE" : "RESUME") == nullptr);
    if (one.caption != nullptr) {
      CHECK(out.target.find(one.caption) != nullptr);
    }
    // "STARTING FRESH" is the warning that the door replaces the grid, so it
    // must never sit over a RESUME.
    CHECK(!(resumes && out.target.find("STARTING FRESH") != nullptr));
  }
}

void testEverySudokuScreenStaysOnThePanel() {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  const sudoku::Game game = aSudokuGame(sudoku::Level::Medium);

  {
    sudokuui::MenuModel model;
    model.hasGame = true;
    model.game = game;
    model.level = sudoku::Level::Medium;
    model.record.solved[1] = 3;
    model.record.bestMs[1] = 512000;
    Rendered out;
    toybox::Frame frame(out.target, ctx, noInput, out.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    sudokuui::buildMenu(screen, model);
    CHECK(!out.interactions.overflowed());
    const std::vector<int> actions = sudokuReachableActions(out);
    CHECK(contains(actions, sudokuui::ActionPlay));
    CHECK(contains(actions, sudokuui::ActionMenuRow));
    for (const auto& run : out.target.texts) {
      CHECK(run.rect.y >= 0);
      CHECK(run.rect.bottom() <= 800);
      CHECK(run.rect.x >= 0);
      CHECK(run.rect.right() <= 480);
    }
  }
  {
    sudokuui::ResultModel model;
    model.level = sudoku::Level::Expert;
    model.hardest = sudoku::Technique::XYWing;
    model.elapsedMs = 3721000;  // past the hour, which is the long clock
    model.bestMs = 900000;
    model.hintsUsed = 2;
    model.clues = 26;
    model.solvedAtThisLevel = 7;
    Rendered out;
    toybox::Frame frame(out.target, ctx, noInput, out.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    sudokuui::buildResult(screen, model);
    CHECK(!out.interactions.overflowed());
    const std::vector<int> actions = sudokuReachableActions(out);
    CHECK(contains(actions, sudokuui::ActionAgain));
    CHECK(contains(actions, sudokuui::ActionDone));
    CHECK(out.target.find("1:02:01") != nullptr);
    for (const auto& run : out.target.texts) {
      CHECK(run.rect.y >= 0);
      CHECK(run.rect.bottom() <= 800);
    }
  }
}

void testEverySudokuLessonPagesAndClearsItsButton() {
  for (int page = 0; page < sudokuui::howToPages(); ++page) {
    sudokuui::HowToModel model;
    model.page = page;
    Rendered out;
    const fui::DeviceContext ctx = device();
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(out.target, ctx, noInput, out.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    sudokuui::buildHowTo(screen, model);
    CHECK(!out.interactions.overflowed());
    CHECK(contains(sudokuReachableActions(out), sudokuui::ActionHowToNext));

    // The button is taken from the bottom before the page draws, so nothing the
    // page draws may reach it. Its own label is the exception.
    const FakeTarget::TextRun* button = out.target.find(page + 1 < sudokuui::howToPages() ? "NEXT" : "GOT IT");
    CHECK(button != nullptr);
    for (const auto& run : out.target.texts) {
      if (run.rect.y == button->rect.y) continue;
      CHECK(run.rect.bottom() <= button->rect.y);
    }
  }
}

// The design language's test for anything decorative: would a screenshot of it
// be identical on everyone's device? The ornament is the player's own grid, so
// two different puzzles have to produce two different pictures, and progress
// through one puzzle has to change it.
void testTheSudokuOrnamentCarriesTheGame() {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  auto drawnRects = [&ctx, &noInput](const sudokuui::MenuModel& model) {
    Rendered out;
    toybox::Frame frame(out.target, ctx, noInput, out.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    sudokuui::buildMenu(screen, model);
    return out.target.fills.size();
  };

  sudokuui::MenuModel easy;
  easy.hasGame = true;
  easy.game = aSudokuGame(sudoku::Level::Easy);
  sudokuui::MenuModel expert;
  expert.hasGame = true;
  expert.level = sudoku::Level::Expert;
  expert.game = aSudokuGame(sudoku::Level::Expert);

  sudokuui::MenuModel empty;
  empty.hasGame = false;
  CHECK(drawnRects(easy) != drawnRects(empty));

  // And filling cells in adds to it, which is what makes it worth coming back to.
  sudokuui::MenuModel partway = easy;
  const size_t before = drawnRects(partway);
  int filled = 0;
  for (int cell = 0; cell < sudoku::kCells && filled < 12; ++cell) {
    if (sudoku::isGiven(partway.game, cell)) continue;
    partway.game.entry[cell] = partway.game.puzzle.solution[cell];
    ++filled;
  }
  CHECK(drawnRects(partway) > before);
}

// --- vertical centring -------------------------------------------------------

// Every cut the fork ships, so a regenerated face is checked here as well as by
// verifyCutMetrics() on the device.
const toybox::CutMetrics kEveryCut[] = {
    toybox::kTileCut,       toybox::kButtonCut,           toybox::kUiCut,         toybox::kDisplayCut,
    toybox::kSerifSmallCut, toybox::kSerifTileCut,        toybox::kSerifTitleCut, toybox::kReadingSmallCut,
    toybox::kReadingCut,    toybox::kReadingBoldSmallCut, toybox::kReadingBoldCut};

void testInkCentredPutsTheInkInTheMiddleOfAnyBox() {
  for (const toybox::CutMetrics& cut : kEveryCut) {
    // From well under the line box to well over it. Under is where the target's
    // clamp bites; over is where it already worked, and must keep working.
    for (int16_t height = cut.inkHeight; height <= 100; ++height) {
      const fui::Rect box = fui::makeRect(40, 120, 200, height);
      const fui::Rect given = toybox::inkCentred(box, cut);
      const int above = inkTopIn(given, cut) - box.y;
      const int below = box.y + box.height - (inkTopIn(given, cut) + cut.inkHeight);
      // Centred means the two gaps match, to the pixel a whole-pixel offset can
      // manage. Stated as a symmetry rather than as a formula, so the check
      // cannot pass by restating the code it is checking.
      CHECK(above >= 0 && below >= 0);
      CHECK(above - below <= 1 && below - above <= 1);
      // The x axis is the caller's business and must survive untouched.
      CHECK(given.x == box.x);
      CHECK(given.width == box.width);
    }
  }
}

// The other half of the same claim: handing the target the box itself is wrong
// once the box is shorter than the line box, and wrong by more the smaller it
// gets. Without this the check above could pass against a target that never
// needed correcting.
void testAShortBoxIsWhatMakesTheCorrectionNecessary() {
  const toybox::CutMetrics& cut = toybox::kDisplayCut;
  // A 50px box under a 63px line box: the clamp pins the offset at zero, so the
  // ink lands `ascender - inkHeight` down and its foot leaves the box. That is
  // exactly what a Knucklebones total used to do.
  const fui::Rect tight = fui::makeRect(0, 0, 100, 50);
  CHECK(inkTopIn(tight, cut) == cut.ascender - cut.inkHeight);
  CHECK(inkTopIn(tight, cut) + cut.inkHeight > tight.height);
  CHECK(inkTopIn(toybox::inkCentred(tight, cut), cut) + cut.inkHeight <= tight.height);
  // And the error grows as the box shrinks, which is why it reads as an
  // intermittent font problem rather than as a rule.
  const fui::Rect tighter = fui::makeRect(0, 0, 100, 44);
  const int offBy = [&](const fui::Rect& box) { return inkTopIn(box, cut) - (box.height - cut.inkHeight) / 2; }(tight);
  const int offByMore = [&](const fui::Rect& box) {
    return inkTopIn(box, cut) - (box.height - cut.inkHeight) / 2;
  }(tighter);
  CHECK(offByMore > offBy);
}

// And the same claim at a call site, so removing a wrapper fails a test rather
// than only looking slightly wrong in a render.
void testAMinesweeperDigitIsCentredInItsCell() {
  mineui::BoardModel model;
  minesweeper::start(model.game, 5u);
  // The first dig is what lays the mines, so the board has to be played into
  // rather than assembled by hand.
  minesweeper::reveal(model.game, 0, 0);
  for (int c = 0; c < minesweeper::kColumns; ++c) {
    for (int r = 0; r < minesweeper::kRows; ++r) {
      if ((model.game.cell[c][r] & minesweeper::kMine) == 0) model.game.cell[c][r] |= minesweeper::kRevealed;
    }
  }
  model.game.status = minesweeper::Status::Playing;
  Rendered out;
  buildMs<mineui::BoardModel, mineui::buildBoard>(out, model);

  int checked = 0;
  for (int c = 0; c < minesweeper::kColumns && checked == 0; ++c) {
    for (int r = 0; r < minesweeper::kRows && checked == 0; ++r) {
      if ((model.game.cell[c][r] & minesweeper::kMine) != 0) continue;
      if (minesweeper::neighbouringMines(model.game, c, r) <= 0) continue;
      const fui::Rect cell = mineui::cellRect(device(), c, r);
      for (const auto& run : out.target.texts) {
        if (run.style.font != toybox::kDisplayFont) continue;
        if (run.rect.x != cell.x || run.rect.width != cell.width) continue;
        // Derived, not literal: the rect handed to the target is one line box
        // tall wherever it sits, and the ink it produces is centred in the cell.
        CHECK(run.rect.height == toybox::kDisplayCut.lineHeight);
        CHECK(inkTopIn(run.rect, toybox::kDisplayCut) == cell.y + (cell.height - toybox::kDisplayCut.inkHeight) / 2);
        ++checked;
        break;
      }
    }
  }
  CHECK(checked == 1);
}

// Knucklebones' column total is the one Mario saw first: the ui cut in a 28px
// band, where the clamp drops it six pixels out of the bottom.
void testAKnucklebonesColumnTotalClearsItsBand() {
  knuckleui::BoardModel model;
  // One die in one column, so the total is the die and the label is known.
  model.yours.cell[0][0] = 5;
  model.yourTurn = true;
  model.die = 3;
  Rendered out;
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, device(), noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  knuckleui::buildBoard(screen, model);

  const FakeTarget::TextRun* total = out.target.find("5");
  CHECK(total != nullptr);
  if (total != nullptr) CHECK(total->rect.height == toybox::kUiCut.lineHeight);
}

// No two lines of the front door's prose may share ink.
//
// Measured as INK, not as the rect handed to the component. Those are not the
// same thing in either direction: `inkCentred` returns a rect one line box tall
// that deliberately overhangs its band, and a plain rect holds a line box far
// taller than the letters in it. Comparing rects reports collisions that are
// not there and misses the one that is.
//
// The one that was there: the state and the record shared a band, set left and
// right, which is invisible while both strings are short -- "35 LEFT" beside
// "10 SOLVED BEST 8:32" -- and runs them through each other the moment neither
// is. Checked in BOTH states, because the empty card is the one nobody renders:
// every screenshot of this screen had been taken against a seeded save.
fui::Rect sudokuInkBand(const FakeTarget::TextRun& run) {
  toybox::CutMetrics cut = toybox::kUiCut;
  if (run.style.font == toybox::kSmallFont) cut = toybox::kTileCut;
  if (run.style.font == toybox::kDisplayFont) cut = toybox::kDisplayCut;
  // What GfxRendererTarget::text does: centre the line box in the rect, clamped
  // at zero, then drawText places the ascender box at that y.
  const int16_t slack = static_cast<int16_t>(run.rect.height - cut.lineHeight);
  const int16_t y = static_cast<int16_t>(run.rect.y + (slack > 0 ? slack / 2 : 0) + cut.ascender - cut.inkHeight);
  return fui::makeRect(run.rect.x, y, run.rect.width, cut.inkHeight);
}

void testTheSudokuFrontDoorNeverSharesInkBetweenTwoLines() {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  for (int seeded = 0; seeded < 2; ++seeded) {
    sudokuui::MenuModel model;
    model.level = sudoku::Level::Easy;
    model.hasGame = seeded != 0;
    if (seeded) {
      model.game = aSudokuGame(sudoku::Level::Easy);
      model.record.solved[0] = 10;
      model.record.bestMs[0] = 512000;
    }
    Rendered out;
    toybox::Frame frame(out.target, ctx, noInput, out.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    sudokuui::buildMenu(screen, model);

    // The header band lays its own title and label out; this is about the prose
    // the screen builder places itself.
    for (size_t a = 0; a < out.target.texts.size(); ++a) {
      if (out.target.texts[a].rect.y < toybox::kHeaderHeight) continue;
      for (size_t b = a + 1; b < out.target.texts.size(); ++b) {
        if (out.target.texts[b].rect.y < toybox::kHeaderHeight) continue;
        const fui::Rect one = sudokuInkBand(out.target.texts[a]);
        const fui::Rect two = sudokuInkBand(out.target.texts[b]);
        const bool sameColumn = one.x < two.right() && two.x < one.right();
        const bool sameRows = one.y < two.bottom() && two.y < one.bottom();
        CHECK(!(sameColumn && sameRows));
      }
    }
  }
}

// --- FOREHEAD ---------------------------------------------------------------

namespace {

// The round is played in landscape, so its tests are too. Everything the key
// bands claim is claimed about THIS frame.
fui::DeviceContext landscapeDevice() {
  fui::DeviceContext ctx;
  ctx.width = 800;
  ctx.height = 480;
  ctx.hasTouch = true;
  ctx.hasButtons = true;
  return ctx;
}

void buildForeheadPlay(Rendered& out, const foreheadui::PlayModel& model) {
  const fui::DeviceContext ctx = landscapeDevice();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  foreheadui::buildPlay(screen, model);
}

void buildForeheadMenu(Rendered& out, const foreheadui::MenuModel& model) {
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, device(), noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  foreheadui::buildMenu(screen, model);
}

void buildForeheadPicker(Rendered& out, const foreheadui::PickerModel& model) {
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, device(), noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  foreheadui::buildPicker(screen, model);
}

void buildForeheadResult(Rendered& out, const foreheadui::ResultModel& model) {
  const fui::DeviceContext ctx = landscapeDevice();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  foreheadui::buildResult(screen, model);
}

}  // namespace

// THE test for this app.
//
// The guesser cannot see the screen. The room reads the two edge labels aloud
// and the guesser presses what the room tells them, so a label on the wrong
// edge is not cosmetic -- it makes every player in the room give the wrong
// instruction, and it would look exactly like the player being bad at the game.
//
// Asserting the labels alone would prove nothing: this fork already shipped a
// FACE TO FACE setting that was verified by screenshotting its own label. So
// this checks the label's POSITION and the ACTION a tap in that half returns,
// together, from one paint.
void testTheForeheadKeyLabelsSitOnTheEdgesTheyAct() {
  Rendered out;
  foreheadui::PlayModel model;
  model.word = "PENGUIN";
  model.secondsLeft = 42;
  model.lengthSeconds = 60;
  buildForeheadPlay(out, model);

  const FakeTarget::TextRun* pass = out.target.find("PASS");
  const FakeTarget::TextRun* got = out.target.find("GOT IT");
  CHECK(pass != nullptr);
  CHECK(got != nullptr);
  if (pass == nullptr || got == nullptr) return;

  // PASS is on the top edge, GOT IT on the bottom, and they are on opposite
  // halves of the panel rather than merely in that order.
  CHECK(pass->rect.y < 240);
  CHECK(got->rect.y >= 240);

  // And the halves do what their labels say. Tapping the middle of the top
  // half gives up on the card; the bottom half scores it.
  CHECK(out.tap(400, 160).action == foreheadui::ActionMissed);
  Rendered again;
  buildForeheadPlay(again, model);
  CHECK(again.tap(400, 320).action == foreheadui::ActionGot);
}

void testTheForeheadRoundIgnoresTapsWhereFingersGrip() {
  Rendered out;
  foreheadui::PlayModel model;
  model.word = "PENGUIN";
  model.secondsLeft = 42;
  buildForeheadPlay(out, model);
  // The guesser's hands are on the short edges and their fingers curl over the
  // long ones to reach the keys. A half-screen target would sit under both, so
  // the corners and the extreme edges answer nothing.
  CHECK(out.tap(20, 240).action == fui::NO_ACTION);
  Rendered b;
  buildForeheadPlay(b, model);
  CHECK(b.tap(780, 30).action == fui::NO_ACTION);
  Rendered c;
  buildForeheadPlay(c, model);
  CHECK(c.tap(400, 10).action == fui::NO_ACTION);
  Rendered d;
  buildForeheadPlay(d, model);
  CHECK(d.tap(400, 470).action == fui::NO_ACTION);
}

void testTheForeheadCardNeverDrawsPastItsBox() {
  // The fake target measures ten pixels a character at every size, so this pins
  // the ALGORITHM -- greedy wrap, never inside a word, at most three lines --
  // and not the real fit. Real fit is held by the generator's 22-character cap
  // and by looking at a render.
  //
  // NARROW boxes as well as the real one, and that is the whole point. At the
  // panel's 768px every 22-character entry is 220 fake pixels and fits on one
  // line, so a mutant that let the ladder accept three times the box width
  // survived: the wrap it was supposed to break had never once run. A fixture
  // more convenient than the real caller stops testing the real caller.
  const fui::DeviceContext ctx = landscapeDevice();
  // 200 and 150 are chosen so the wrap is FORCED at the fake metric: 20 and 15
  // characters a line against a 22-character longest entry and a 15-character
  // longest word. 240 was the first try and it fits every entry on one line,
  // which is how a width can look narrow and test nothing.
  const int16_t widths[] = {768, 200, 150};
  for (const int16_t width : widths) {
    const fui::Rect box = fui::makeRect(16, 100, width, 300);
    bool anyWrapped = false;
    for (int entry = 0; entry < forehead::kEntryCount; ++entry) {
      Rendered out;
      const fui::InputSnapshot noInput{};
      toybox::Frame frame(out.target, ctx, noInput, out.interactions);
      toybox::Screen screen(frame, toybox::themeTokens());
      const char* text = forehead::kEntries[entry];
      const foreheadui::CardLayout layout = foreheadui::layOutCard(screen, box, text);
      CHECK(layout.lines >= 1 && layout.lines <= foreheadui::kCardMaxLines);
      if (layout.lines > 1) anyWrapped = true;
      int covered = 0;
      for (int line = 0; line < layout.lines; ++line) {
        CHECK(layout.width[line] <= box.width);
        CHECK(layout.end[line] > layout.start[line]);
        // A break lands on a space or on the end of the string: a word split in
        // half is unreadable in a way a smaller word never is.
        const int at = layout.end[line];
        CHECK(text[at] == '\0' || text[at] == ' ');
        covered += layout.end[line] - layout.start[line];
      }
      // Every character is drawn once, so nothing is silently dropped.
      CHECK(covered >= static_cast<int>(std::strlen(text)) - (layout.lines - 1));
    }
    // At the two narrow widths the wrap MUST have run, or the loop above was
    // checking a property nothing exercises.
    if (width < 768) CHECK(anyWrapped);
  }
}

void buildForeheadSettings(Rendered& out, const foreheadui::SettingsModel& model) {
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, device(), noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  foreheadui::buildSettings(screen, model);
}

void testTheForeheadPagingWraps() {
  // Forward off the end returns to the first page, back off the front reaches
  // the last. The complaint that produced this was a key that stopped
  // answering on the last page, which on a 0.3s panel is indistinguishable
  // from a key that was not registered at all.
  CHECK(foreheadui::pageAfter(0, 1, 3) == 1);
  CHECK(foreheadui::pageAfter(2, 1, 3) == 0);
  CHECK(foreheadui::pageAfter(0, -1, 3) == 2);
  CHECK(foreheadui::pageAfter(1, -1, 3) == 0);
  // One page: every key is a no-op, and specifically not an index of 1 into a
  // one-page screen.
  CHECK(foreheadui::pageAfter(0, 1, 1) == 0);
  CHECK(foreheadui::pageAfter(0, -1, 1) == 0);
  // Never out of range, in either direction, for any real page count.
  for (int pages = 1; pages <= 12; ++pages) {
    for (int page = 0; page < pages; ++page) {
      for (const int step : {1, -1}) {
        const int next = foreheadui::pageAfter(page, step, pages);
        CHECK(next >= 0);
        CHECK(next < pages);
      }
    }
    // And it is a CYCLE: stepping forward `pages` times comes home, which a
    // clamp would also satisfy at the end but not on the way there.
    int walk = 0;
    for (int i = 0; i < pages; ++i) walk = foreheadui::pageAfter(walk, 1, pages);
    CHECK(walk == 0);
  }
  // A screen with nothing on it does not page to a negative index.
  CHECK(foreheadui::pageAfter(0, 1, 0) == 0);
}

void testTheForeheadResetSaysWhatItDestroysAndAsksFirst() {
  Rendered armed;
  foreheadui::SettingsModel model;
  model.anythingToClear = true;
  model.roundSeconds = 90;
  buildForeheadSettings(armed, model);
  // The row enumerates what "everything" means before it is tapped. All three
  // things, because the reset also drops the chosen category and the round
  // length: a row promising only scores that also moves you back to the first
  // list is a surprise found later, on a different screen.
  CHECK(armed.target.drew("SCORES WORDS AND SETTINGS"));
  CHECK(armed.target.drew("90 SECONDS"));
  CHECK(!armed.target.drew("TAP AGAIN TO CONFIRM"));

  // Offered means TAPPABLE. Without this the row could be made permanently
  // inert and the suite would not notice -- proved by mutation: forcing
  // enabled=false left 0 failures before this line existed.
  const fui::ActionEvent hit = armed.tap(240, 220);
  CHECK(hit.action == foreheadui::ActionSettingsRow);
  CHECK(hit.value == static_cast<int>(foreheadui::SettingRow::Reset));

  Rendered asking;
  model.confirmingReset = true;
  buildForeheadSettings(asking, model);
  // The LABEL changes, not only the subtitle: an armed destructive action
  // that looks almost identical to an unarmed one is one you can arm by
  // accident and never notice.
  CHECK(asking.target.drew("TAP AGAIN TO WIPE"));
  CHECK(asking.target.drew("THIS CANNOT BE UNDONE"));
  CHECK(!asking.target.drew("RESET EVERYTHING"));
  // Still tappable while armed, or the confirmation could never be given.
  CHECK(asking.tap(240, 220).action == foreheadui::ActionSettingsRow);

  // With nothing to clear the row is not offered at all, so the one
  // irreversible control on the device cannot be armed by a player who has
  // never played -- and cannot be armed twice by one who just used it.
  Rendered fresh;
  foreheadui::SettingsModel blank;
  blank.anythingToClear = false;
  buildForeheadSettings(fresh, blank);
  CHECK(fresh.target.drew("NOTHING TO CLEAR YET"));
  CHECK(fresh.tap(240, 220).action != foreheadui::ActionSettingsRow);
}

void testTheForeheadStartControlLooksLikeAButton() {
  Rendered out;
  forehead::Record record;
  record.push(0, 11);
  foreheadui::MenuModel model;
  model.category = 0;
  model.record = &record;
  buildForeheadMenu(out, model);

  // The thing that starts the game is a BOX with a play mark in it. It used to
  // be the category name with "TAP TO PLAY" under it and no border at all,
  // which read as a heading on a screen whose three real controls are bordered
  // rows -- so the one element that was tappable was the only one that did not
  // look it.
  //
  // Asserted as geometry rather than as a caption, because a caption is what it
  // had: the old screen SAID "TAP TO PLAY" in words and still nobody tapped it.
  CHECK(!out.target.strokes.empty());
  fui::Rect box{};
  for (const auto& s : out.target.strokes) {
    if (s.width == 0) continue;
    if (s.rect.height >= 100 && s.rect.width >= 300) box = s.rect;
  }
  CHECK(box.width > 0);
  // Drawn AND visible. A zero-width border and a white-on-white triangle both
  // used to pass this: the target threw the stroke width away and never read
  // the triangle's colour back, so the two things the test is named for were
  // the two things it could not see.
  CHECK(out.target.outlined(box));
  CHECK(out.target.triangleInside(box, fui::Color::Black));
  CHECK(!out.target.triangleInside(box, fui::Color::White));

  // The border is the tap target, not a decoration drawn near one. Corners
  // included: a box you can only press in the middle is worse than no box,
  // because it teaches the wrong edge.
  const int midX = box.x + box.width / 2;
  const int midY = box.y + box.height / 2;
  CHECK(out.tap(midX, midY).action == foreheadui::ActionReady);
  CHECK(out.tap(box.x + 4, box.y + 4).action == foreheadui::ActionReady);
  CHECK(out.tap(box.x + box.width - 4, box.y + box.height - 4).action == foreheadui::ActionReady);
  // And it does not swallow the screen: below the box is the record line, which
  // is not a control at all.
  CHECK(out.tap(midX, box.y + box.height + 30).action != foreheadui::ActionReady);

  // The state band says ONE thing. It used to append the category best, which
  // is the same number the record line below already prints under its own
  // label, so the screen said it twice.
  CHECK(out.target.find("TAP TO PLAY   BEST HERE 11") == nullptr);

  Rendered doors;
  buildForeheadMenu(doors, model);
  const fui::ActionEvent row = doors.tap(240, 620);
  CHECK(row.action == foreheadui::ActionMenuRow);
  CHECK(row.value == static_cast<int>(foreheadui::MenuRow::Category));
}

void testTheForeheadPickerReportsAbsoluteCategories() {
  Rendered out;
  foreheadui::PickerModel model;
  model.page = 1;
  model.current = 0;
  buildForeheadPicker(out, model);
  // The screen is handed a slice, but a tap has to report WHICH LIST it is,
  // not which row of which page -- the shelf learned this the hard way.
  const fui::ActionEvent hit = out.tap(240, 150);
  CHECK(hit.action == foreheadui::ActionCategoryRow);
  CHECK(hit.value == foreheadui::pickerRowsPerPage());
  CHECK(hit.value < forehead::kCategoryCount);
}

void testTheForeheadResultsMarkTheUnansweredCardApart() {
  forehead::Deck deck;
  deck.reset();
  forehead::Rng rng(5u);
  forehead::Round round;
  round.begin(0, 60, deck, rng);
  round.got(deck, rng);
  round.missed(deck, rng);
  round.expire();

  Rendered out;
  foreheadui::ResultModel model;
  model.category = 0;
  model.score = round.score();
  model.round = &round;
  buildForeheadResult(out, model);

  // Three cards, three different marks. The card in hand when the clock ran
  // out is neither got nor given up on, and the table will argue about it, so
  // it must not be drawn as either.
  CHECK(round.cards() == 3);
  CHECK(out.target.find(round.textAt(0)) != nullptr);
  CHECK(out.target.find(round.textAt(1)) != nullptr);
  CHECK(out.target.find(round.textAt(2)) != nullptr);
  CHECK(out.target.find("OUT OF 3") != nullptr);
  // One point, and the screen says WORD rather than WORDS for it.
  CHECK(out.target.find("WORD") != nullptr);
}

// --- Instapaper ------------------------------------------------------------

void buildInstaQueue(Rendered& out, const instapaperui::QueueModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  instapaperui::buildQueue(screen, model);
}

void buildInstaReader(Rendered& out, const instapaperui::ReaderModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  instapaperui::ReaderBody body;
  body.text = out.bodyText;
  body.style = toybox::themeTokens().bodyText;
  body.wrap = &out.wrap;
  instapaperui::buildReader(screen, model, body);
}

instapaperui::ReaderModel instaArticleModel() {
  instapaperui::ReaderModel model;
  model.title = "What the panel does with a long article";
  // set on the Rendered by the caller; see buildInstaReader/buildHnReader
  model.pageLabel = "1 / 3";
  model.canPagePrev = false;
  model.canPageNext = true;
  return model;
}

// --- What a paint of the reader costs -------------------------------------
//
// Mario reported it from real use: a long article takes a long time to open,
// and every page turn pays the same again. The instrument is the count of
// measureText() calls one paint asks the target for, because that is the work
// a word wrap is made of -- textAreaWalk() asks for one measurement per
// candidate character position -- and a host suite has no device stopwatch.
//
// The number is stated per paint and against document length, so it can be
// read as "does the cost of a page turn depend on how long the article is",
// which is the actual question.

// A magazine feature's worth of prose, built rather than pasted so the cost
// can be asked at more than one length.
//
// Deliberately NON-REPEATING. A corpus built by rotating a handful of
// sentences wraps periodically, and a wrap read from the WRONG offset then
// lands on a line identical to the right one -- so a staleness test compares
// two different answers, gets the same text back, and passes because it cannot
// tell them apart. That happened here: the kerning test below was green
// against a repeating corpus before this was changed.
std::string longArticle(const size_t bytes) {
  static const char* kWords[] = {
      "the",  "panel", "is",    "a",     "page",   "of",          "text", "and",  "reader", "holds",  "it",     "still",
      "wrap", "walks", "every", "byte",  "asking", "font",        "how",  "wide", "each",   "prefix", "paying", "once",
      "cost", "twice", "bug",   "three", "none",   "constraints", "said", "walk", "had",    "happen"};
  std::string doc;
  uint32_t seed = 12345u;
  size_t i = 0;
  char stamp[24];
  while (doc.size() < bytes) {
    // Every stretch carries its own number, then a run of words of
    // unpredictable length, so no two parts of the document wrap alike.
    std::snprintf(stamp, sizeof(stamp), "[%zu]", i);
    doc += stamp;
    seed = seed * 1103515245u + 12345u;
    const int run = 4 + static_cast<int>((seed >> 16) % 11);
    for (int w = 0; w < run; ++w) {
      seed = seed * 1103515245u + 12345u;
      doc += ' ';
      doc += kWords[(seed >> 16) % 34];
    }
    doc += ' ';
    if (++i % 6 == 0) doc += '\n';
  }
  return doc;
}

// One paint of Phase::Reading, in the order InstapaperActivity::render() does
// it: count the lines of the whole document against readerBody()'s width, then
// build the screen. Returns what that paint asked the target to measure.
// `out` is held ACROSS paints on purpose: an Activity keeps its wrap between
// them, so a page turn measured against a fresh one would be measuring an
// opening and would have reported the fix as no fix at all.
long readerPaintCost(Rendered& out, const std::string& doc, const uint32_t topLine, uint32_t* lineCountOut = nullptr) {
  const fui::DeviceContext ctx = device();
  const fui::ThemeTokens& tokens = toybox::themeTokens();

  out.target.measureCalls = 0;
  // The SAME words the drawing will get. Handing the counting one document
  // and the drawing another is what the bundling exists to prevent, and doing
  // it here would make the wrap thrash between two texts and read as no fix
  // at all -- which is exactly what this instrument reported when the two were
  // briefly allowed to differ.
  out.bodyText = doc.c_str();
  instapaperui::ReaderBody counted;
  counted.text = out.bodyText;
  counted.style = tokens.bodyText;
  counted.wrap = &out.wrap;
  const uint32_t lines = instapaperui::readerLineCount(out.target, ctx, counted);
  if (lineCountOut != nullptr) *lineCountOut = lines;

  instapaperui::ReaderModel model;
  model.title = "A long article";

  model.topLine = topLine;
  model.pageLabel = "3 / 40";
  model.canPagePrev = topLine > 0;
  model.canPageNext = true;
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, tokens);
  instapaperui::ReaderBody body;
  body.text = out.bodyText;
  body.style = toybox::themeTokens().bodyText;
  body.wrap = &out.wrap;
  instapaperui::buildReader(screen, model, body);
  return out.target.measureCalls;
}

void reportReaderPaintCost() {
  const size_t kSizes[] = {4u * 1024u, 16u * 1024u, 64u * 1024u};
  for (const size_t bytes : kSizes) {
    const std::string doc = longArticle(bytes);
    uint32_t lines = 0;
    Rendered out;  // one reader, opened once and then paged, as on the device
    const long opening = readerPaintCost(out, doc, 0, &lines);
    const long deep = readerPaintCost(out, doc, lines > 40 ? lines - 40 : 0);
    std::printf("READER COST  %6zu bytes  %5u lines   open %8ld   page-turn %8ld  measureText calls\n", doc.size(),
                static_cast<unsigned>(lines), opening, deep);
  }
}

// What fui::textArea() would have put on the panel, for the same rect, text,
// style and topLine. The wrap is only allowed to be faster; a single line of
// difference here is a page turn that skips or repeats a line, and Instapaper
// computes the reading position it sends to a real account from exactly this.
std::vector<std::string> linesFromTextArea(FakeTarget& target, const fui::Rect rect, const char* text,
                                           const fui::TextStyle& style, const uint32_t topLine) {
  toybox::Interactions interactions;
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(target, device(), noInput, interactions);
  fui::TextAreaProps props;
  props.text = text;
  props.topLine = topLine;
  props.showCaret = false;
  props.style = style;
  target.texts.clear();
  fui::textArea(frame, rect, props);
  std::vector<std::string> out;
  for (const auto& run : target.texts) {
    char where[48];
    std::snprintf(where, sizeof(where), "%d,%d|", static_cast<int>(run.rect.x), static_cast<int>(run.rect.y));
    out.push_back(std::string(where) + run.text);
  }
  return out;
}

std::vector<std::string> linesFromWrap(FakeTarget& target, toybox::WrappedText& wrap, const fui::Rect rect,
                                       const char* text, const fui::TextStyle& style, const uint32_t topLine) {
  target.texts.clear();
  wrap.draw(target, rect, text, style, topLine);
  std::vector<std::string> out;
  for (const auto& run : target.texts) {
    char where[48];
    std::snprintf(where, sizeof(where), "%d,%d|", static_cast<int>(run.rect.x), static_cast<int>(run.rect.y));
    out.push_back(std::string(where) + run.text);
  }
  return out;
}

// The whole promise, and the reason the count and the drawing come from one
// object: what the window draws is what wrapping the entire document would
// have drawn, at every page of it, in the same place, to the byte.
void testTheWindowDrawsWhatTheWholeDocumentWouldHave() {
  const std::string doc = longArticle(24u * 1024u);
  const fui::TextStyle style = toybox::themeTokens().bodyText;
  const fui::Rect body = instapaperui::readerBody(device());

  FakeTarget slow;
  FakeTarget fast;
  toybox::WrappedText wrap;
  const uint32_t total = wrap.lineCount(fast, body.width, doc.c_str(), style);
  CHECK(total > 400);

  const uint16_t visible = fui::textAreaVisibleLines(body, fast.lineHeight(style.font));
  CHECK(visible > 0);
  // Every page, not a sample of them: the first, the last, the one that ends
  // exactly on a checkpoint and the one that straddles two.
  int pages = 0;
  for (uint32_t top = 0; top < total; top += visible) {
    ++pages;
    CHECK(linesFromWrap(fast, wrap, body, doc.c_str(), style, top) ==
          linesFromTextArea(slow, body, doc.c_str(), style, top));
  }
  CHECK(pages > 10);
  // And the awkward tops a page turn never lands on but a restored reading
  // position does: one line in, one line short of the end, past the end.
  const uint32_t odd[] = {1u, 2u, 15u, 16u, 17u, total > 1 ? total - 1 : 0, total};
  for (const uint32_t top : odd) {
    CHECK(linesFromWrap(fast, wrap, body, doc.c_str(), style, top) ==
          linesFromTextArea(slow, body, doc.c_str(), style, top));
  }
}

// The reported bug, as a number. Before this existed, opening a 64KB article
// and turning one page of it cost the same 136,952 measurements each, because
// both wrapped the whole article twice. A page turn must now cost a page.
void testAPageTurnDoesNotCostTheWholeArticle() {
  const std::string small = longArticle(4u * 1024u);
  const std::string large = longArticle(64u * 1024u);

  Rendered shortRead;
  uint32_t shortLines = 0;
  readerPaintCost(shortRead, small, 0, &shortLines);
  const long shortTurn = readerPaintCost(shortRead, small, shortLines > 40 ? shortLines - 40 : 0);

  Rendered longRead;
  uint32_t longLines = 0;
  const long longOpen = readerPaintCost(longRead, large, 0, &longLines);
  const long longTurn = readerPaintCost(longRead, large, longLines > 40 ? longLines - 40 : 0);

  CHECK(longLines > shortLines * 10);  // the article really is much longer
  // Stated as a shape rather than a threshold: turning a page of the long
  // article costs what turning a page of the short one costs. A wrap that
  // crept back onto the render path would make this grow with longLines and
  // there is no constant to tune that would hide it.
  CHECK(longTurn < shortTurn * 2);
  // And the opening, which does have to wrap once, is worlds away from it.
  CHECK(longTurn * 20 < longOpen);
}

// Once per opening is the fix; once per paint is the bug. Asked of the wrap
// itself so that a future change that keeps the cost down by some other route
// still has to say out loud that it is not re-wrapping.
void testAnArticleIsWrappedOnceHoweverManyPagesAreTurned() {
  const std::string doc = longArticle(32u * 1024u);
  const fui::TextStyle style = toybox::themeTokens().bodyText;
  const fui::Rect body = instapaperui::readerBody(device());
  FakeTarget target;
  toybox::WrappedText wrap;

  const uint32_t total = wrap.lineCount(target, body.width, doc.c_str(), style);
  CHECK(wrap.wraps() == 1);
  const uint16_t visible = fui::textAreaVisibleLines(body, target.lineHeight(style.font));
  for (uint32_t top = 0; top < total; top += visible) {
    wrap.draw(target, body, doc.c_str(), style, top);
    wrap.lineCount(target, body.width, doc.c_str(), style);
  }
  CHECK(wrap.wraps() == 1);
}

// --- The failure this fix INTRODUCES ---------------------------------------
//
// Everything above is about the bug being gone. These are about the new one: a
// wrap kept after the thing it describes has moved. It is silent by nature --
// the lines still draw, the page label still counts, and the reading position
// that goes to somebody's Instapaper account is simply wrong -- so each of
// these turns a silent wrong answer into an assertion.

// A rotation is a different width, and a width is the whole wrap.
void testANarrowerPanelIsNotDrawnFromTheWiderPanelsWrap() {
  const std::string doc = longArticle(16u * 1024u);
  const fui::TextStyle style = toybox::themeTokens().bodyText;
  FakeTarget target;
  toybox::WrappedText wrap;

  const uint32_t wide = wrap.lineCount(target, 440, doc.c_str(), style);
  const uint32_t narrow = wrap.lineCount(target, 260, doc.c_str(), style);
  CHECK(wrap.wraps() == 2);
  CHECK(narrow > wide);
  // Not just a different number: the narrow panel's own answer.
  toybox::WrappedText fresh;
  FakeTarget clean;
  CHECK(narrow == fresh.lineCount(clean, 260, doc.c_str(), style));
  // And back again, so this is not one-way.
  CHECK(wrap.lineCount(target, 440, doc.c_str(), style) == wide);
}

// A bigger reading size, or a different cut installed off the SD card: the
// width is the same and the style object is the same, and every line of the
// article is somewhere else. Nothing in the app announces this, which is why
// the key asks the target instead of waiting to be told.
void testABiggerReadingSizeIsNotDrawnFromTheSmallerOnesWrap() {
  const std::string doc = longArticle(16u * 1024u);
  const fui::TextStyle style = toybox::themeTokens().bodyText;
  const fui::Rect body = instapaperui::readerBody(device());
  FakeTarget target;
  toybox::WrappedText wrap;

  const uint32_t small = wrap.lineCount(target, body.width, doc.c_str(), style);
  target.charW = 16;
  const uint32_t big = wrap.lineCount(target, body.width, doc.c_str(), style);
  CHECK(wrap.wraps() == 2);
  CHECK(big > small);

  toybox::WrappedText fresh;
  FakeTarget clean;
  clean.charW = 16;
  CHECK(big == fresh.lineCount(clean, body.width, doc.c_str(), style));
  // What is drawn moves with it, not only what is counted.
  FakeTarget slow;
  slow.charW = 16;
  CHECK(linesFromWrap(target, wrap, body, doc.c_str(), style, 40) ==
        linesFromTextArea(slow, body, doc.c_str(), style, 40));
}

// The next article, which a reader reaches by opening it -- and which can land
// in the same buffer, at the same address, at the same length. A key made of a
// pointer and a length would call this the same document and page through the
// previous one's line breaks.
void testAnotherArticleOfTheSameLengthIsNotDrawnFromTheFirstsWrap() {
  const fui::TextStyle style = toybox::themeTokens().bodyText;
  const fui::Rect body = instapaperui::readerBody(device());
  FakeTarget target;
  toybox::WrappedText wrap;

  std::string first = longArticle(8u * 1024u);
  const uint32_t firstLines = wrap.lineCount(target, body.width, first.c_str(), style);
  // Same buffer, same length, different words: one long unbroken run wraps
  // into a very different number of lines from prose of the same size.
  std::string second = first;
  for (char& c : second) c = (c == ' ' || c == '\n') ? 'x' : c;
  CHECK(second.size() == first.size());
  CHECK(second != first);
  const uint32_t secondLines = wrap.lineCount(target, body.width, second.c_str(), style);
  CHECK(wrap.wraps() == 2);
  CHECK(secondLines != firstLines);

  toybox::WrappedText fresh;
  FakeTarget clean;
  CHECK(secondLines == fresh.lineCount(clean, body.width, second.c_str(), style));
}

// The gap the key cannot close, and the layer that closes it.
//
// The key measures every character the document is written in, one at a time
// and then all of them run together. A target whose answer depends on which
// characters sit NEXT TO each other -- kerning -- can move a wrap while every
// one of those probes comes back with the number it came back with before, as
// long as the pair does not happen to occur in the probe run. That is a real
// metrics change the fingerprint does not see.
//
// So the window walk has to catch it: the walk that draws is the walk that
// disagrees, and a disagreement rebuilds rather than draws.
void testAKernPairTheKeyCannotSeeIsCaughtByTheWindow() {
  // "zqx" never appears in the probe run, which is the document's alphabet in
  // code-point order, so widening it moves the wrap and not the key.
  // Real prose with the pair sprinkled through it, so a window read from the
  // wrong offset shows visibly different words rather than the same sentence
  // one repeat over.
  std::string doc = longArticle(24u * 1024u);
  for (size_t at = 40; at + 3 < doc.size(); at += 97) {
    doc[at] = 'z';
    doc[at + 1] = 'q';
    doc[at + 2] = 'x';
  }
  const fui::TextStyle style = toybox::themeTokens().bodyText;
  const fui::Rect body = instapaperui::readerBody(device());

  FakeTarget target;
  toybox::WrappedText wrap;
  const uint32_t before = wrap.lineCount(target, body.width, doc.c_str(), style);
  const uint32_t wrapsBefore = wrap.wraps();

  target.kernSeq = "zqx";
  target.kernBonus = 90;
  // The key is genuinely blind to it: asking for the count alone still
  // believes the old wrap. This CHECK is the point of the test -- if it ever
  // fails, layer 1 grew to cover this and layer 2 is no longer load-bearing
  // here, which is worth knowing rather than silently enjoying.
  CHECK(wrap.lineCount(target, body.width, doc.c_str(), style) == before);
  CHECK(wrap.wraps() == wrapsBefore);

  // Drawing is what notices, and it rebuilds before it draws anything.
  FakeTarget slow;
  slow.kernSeq = "zqx";
  slow.kernBonus = 90;
  const std::vector<std::string> drawn = linesFromWrap(target, wrap, body, doc.c_str(), style, 120);
  CHECK(wrap.wraps() > wrapsBefore);
  CHECK(drawn == linesFromTextArea(slow, body, doc.c_str(), style, 120));
  // And the count it hands the pager afterwards is the new panel's count.
  toybox::WrappedText fresh;
  FakeTarget clean;
  clean.kernSeq = "zqx";
  clean.kernBonus = 90;
  CHECK(wrap.lineCount(target, body.width, doc.c_str(), style) ==
        fresh.lineCount(clean, body.width, doc.c_str(), style));
}

// Every page of the article, one after another, as the reader would see them.
std::string everyPageConcatenated(FakeTarget& target, toybox::WrappedText& wrap, const fui::Rect rect, const char* text,
                                  const fui::TextStyle& style) {
  const uint16_t visible = fui::textAreaVisibleLines(rect, target.lineHeight(style.font));
  const uint32_t total = wrap.lineCount(target, rect.width, text, style);
  std::string seen;
  for (uint32_t top = 0; top < total; top += visible) {
    target.texts.clear();
    wrap.draw(target, rect, text, style, top);
    for (const auto& run : target.texts) seen += run.text;
  }
  return seen;
}

// Nothing is dropped between one page and the next.
//
// Asked of the DOCUMENT rather than of fui::textArea, which matters: every
// other test here compares the wrap against the SDK, so a fault the two share
// is invisible to all of them. This one knows what the article says. The SDK
// promises each source byte belongs to exactly one visual line and that a
// consumed '\n' is the only thing dropped, so the pages read end to end are
// the article with its newlines removed -- and a break that moves under a
// stale index deletes a word from between two pages without changing how many
// lines there are.
void testEveryPageTogetherIsTheWholeArticle() {
  const std::string doc = longArticle(24u * 1024u);
  const fui::TextStyle style = toybox::themeTokens().bodyText;
  const fui::Rect body = instapaperui::readerBody(device());
  FakeTarget target;
  toybox::WrappedText wrap;

  std::string want;
  for (const char c : doc) {
    if (c != '\n') want += c;
  }
  CHECK(everyPageConcatenated(target, wrap, body, doc.c_str(), style) == want);
}

// The one the previous version of this file could not ask.
//
// The old layer 2 compared how many lines the window produced against how many
// the index recorded. A metrics change that moves where the breaks fall while
// leaving the COUNT alone therefore slipped through it completely: the window
// was cut at a byte the stale index chose and re-wrapped with the new metrics,
// so the page began in the wrong place and the text between two pages was
// simply never shown.
//
// The adversarial case is SEARCHED FOR rather than assumed. A hand-picked
// kern delta that happens to change the line count tests the thing layer 2
// already measured, which is how this survived: the test was derived from the
// code's own assumption. Here the test hunts for a delta that preserves the
// count and changes the words, and says so out loud if it cannot find one.
// A document of even paragraphs, each its own block of lines, so that widening
// one and narrowing another are independent events whose effects on a line
// COUNT can cancel exactly.
std::string paragraphedArticle() {
  std::string doc;
  char stamp[32];
  for (int p = 0; p < 400; ++p) {
    std::snprintf(stamp, sizeof(stamp), "[%d] ", p);
    doc += stamp;
    for (int w = 0; w < 14; ++w) doc += "wordy ";
    doc += '\n';
  }
  return doc;
}

void testABreakThatMovesWithoutChangingTheCountIsStillCaught() {
  // Not guessed: hunted for offline against the SDK's own wrap, then pinned
  // here. Paragraph 5 gains a line when "zqx" widens by 52, paragraph 6 loses
  // one when "wjv" narrows by 4, and the result is that the byte the index
  // recorded for line 16 IS NO LONGER THE START OF A LINE -- while the number
  // of lines between that byte and the one recorded for line 48 still comes
  // out at 32. So a page drawn from it begins in the middle of a line, and
  // counting the lines it produced says everything is fine.
  //
  // Four earlier versions of this test looked for the case and reported PASS
  // without ever finding one. Two of them searched with a single planted
  // token, which shifts one paragraph and changes the stretch's length -- the
  // one thing the count check does see. The third required the stretch's ENDS
  // to agree, which is the case that comes out right anyway, because the draw
  // re-wraps from the end it starts at. The case that matters is the one where
  // the START moved and the count did not.
  std::string doc = paragraphedArticle();
  char ka[32], kb[32];
  std::snprintf(ka, sizeof(ka), "[%d] ", 5);
  std::snprintf(kb, sizeof(kb), "[%d] ", 6);
  const size_t a = doc.find(ka);
  const size_t b = doc.find(kb);
  CHECK(a != std::string::npos);
  CHECK(b != std::string::npos);
  doc.replace(a + std::strlen(ka), 3, "zqx");
  doc.replace(b + std::strlen(kb), 3, "wjv");

  const fui::TextStyle style = toybox::themeTokens().bodyText;
  const fui::Rect body = instapaperui::readerBody(device());

  // A wrap taken before the cut changed.
  FakeTarget stale;
  toybox::WrappedText held;
  const uint32_t was = held.lineCount(stale, body.width, doc.c_str(), style);
  const uint32_t wrapsBefore = held.wraps();

  // The cut changes. Neither pair appears in the fingerprint's run, which is
  // the document's alphabet in code-point order, so layer 1 is genuinely
  // blind -- and that is the point of the test, not an accident of it.
  const std::vector<std::pair<std::string, int16_t>> cut = {{"zqx", 52}, {"wjv", -4}};
  stale.kerns = cut;
  FakeTarget truth;
  truth.kerns = cut;
  toybox::WrappedText fresh;
  const uint32_t now = fresh.lineCount(truth, body.width, doc.c_str(), style);
  CHECK(now == was);  // the count really is unchanged; that is the trap
  CHECK(held.wraps() == wrapsBefore);

  // Every page across the disturbed stretch must be the page the changed panel
  // really has, not one begun at a byte the old wrap chose.
  // EVERY top line, not every page. A reader restoring a saved position lands
  // on an arbitrary line, and more to the point the disturbance here is two
  // paragraphs wide: sampling only page starts stepped straight over it and
  // read as a pass, because paragraphs realign the wrap within a few lines of
  // any change and a window that begins past them comes out right.
  int wrong = 0;
  uint32_t firstWrong = 0;
  for (uint32_t top = 0; top < 128; ++top) {
    if (linesFromWrap(stale, held, body, doc.c_str(), style, top) !=
        linesFromWrap(truth, fresh, body, doc.c_str(), style, top)) {
      if (wrong == 0) firstWrong = top;
      ++wrong;
    }
  }
  CHECK(wrong == 0);
  if (wrong != 0) {
    std::printf("     %d page(s) drawn from a stale wrap, first at line %u\n", wrong,
                static_cast<unsigned>(firstWrong));
  }

  // And the same page reached COLD, with no earlier page drawn first.
  //
  // The sweep above starts at line 0, and drawing that page walks through the
  // first bad checkpoint and rebuilds -- so by the time it reaches the page
  // that matters, the index has already been repaired and the test passes
  // whatever the window does about its own starting byte. A reader reopening
  // an article does not read from line 0: topLineFor() drops them straight
  // onto their saved position, which is the case where the window's first
  // checkpoint has never been walked into and is simply believed.
  FakeTarget cold;
  toybox::WrappedText coldWrap;
  coldWrap.lineCount(cold, body.width, doc.c_str(), style);
  cold.kerns = cut;
  CHECK(linesFromWrap(cold, coldWrap, body, doc.c_str(), style, 16) ==
        linesFromWrap(truth, fresh, body, doc.c_str(), style, 16));

  // And nothing has gone missing from between the pages.
  std::string want;
  for (const char c : doc) {
    if (c != '\n') want += c;
  }
  FakeTarget after;
  after.kerns = cut;
  CHECK(everyPageConcatenated(after, held, body, doc.c_str(), style) == want);
}

// A different reading size is a different FONT, not the same font drawn wider.
// The earlier version of this moved `charW`, which every font answered to --
// so it passed even against a fingerprint that never passed `style` to
// measureText at all. This moves one font id and one weight.
// The count a caller is allowed to keep is the one the PANEL was drawn from.
//
// buildReader() draws through the wrap, and drawing is where a wrap that no
// longer describes this panel is caught and rebuilt. A caller that keeps the
// count it took a moment earlier is holding the length of an article this
// screen is not showing -- and in Instapaper that number is divided into the
// top line and sent to somebody's real account, with nothing on screen to say
// it was wrong. So buildReader returns the count rather than leaving it to be
// asked for again, and this is the test that the returned one is the drawn one.
void testTheCountBuildReaderReturnsIsTheOneItDrew() {
  // A change of cut the fingerprint cannot see that DOES move the line count.
  // The pinned case used elsewhere in this file is the opposite -- built so
  // the count survives -- and against that one this test can prove nothing,
  // because the number taken before the drawing and the number after it are
  // equal whether the ordering is right or wrong.
  std::string doc = longArticle(24u * 1024u);
  for (size_t at = 40; at + 3 < doc.size(); at += 97) {
    doc[at] = 'z';
    doc[at + 1] = 'q';
    doc[at + 2] = 'x';
  }
  const std::vector<std::pair<std::string, int16_t>> cut = {{"zqx", 90}};

  Rendered out;
  out.bodyText = doc.c_str();
  const fui::DeviceContext ctx = device();
  const fui::ThemeTokens& tokens = toybox::themeTokens();

  instapaperui::ReaderBody bodyText;
  bodyText.text = out.bodyText;
  bodyText.style = tokens.bodyText;
  bodyText.wrap = &out.wrap;

  // A wrap taken before the cut changed, then the cut changes.
  const uint32_t before = instapaperui::readerLineCount(out.target, ctx, bodyText);
  out.target.kerns = cut;
  // The count taken BEFORE the drawing still believes the old wrap: neither
  // the width nor the text moved, and the fingerprint cannot see a pair.
  const uint32_t taken = instapaperui::readerLineCount(out.target, ctx, bodyText);
  CHECK(taken == before);

  instapaperui::ReaderModel model;
  model.title = "A long article";
  model.topLine = 120;
  model.pageLabel = "2 / 40";
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, tokens);
  const uint32_t drawn = instapaperui::buildReader(screen, model, bodyText);

  // What a fresh wrap of the same document under the same cut says.
  FakeTarget clean;
  clean.kerns = cut;
  toybox::WrappedText fresh;
  const uint32_t honest = fresh.lineCount(clean, instapaperui::readerBody(ctx).width, doc.c_str(), tokens.bodyText);

  CHECK(drawn == honest);
  // And it really was a different number from the one taken beforehand, or
  // this test would pass without the ordering mattering at all.
  CHECK(drawn != taken);
}

void testTheFingerprintReadsTheStyleAndNotJustTheTarget() {
  const std::string doc = longArticle(16u * 1024u);
  const fui::TextStyle style = toybox::themeTokens().bodyText;
  const fui::Rect body = instapaperui::readerBody(device());

  FakeTarget target;
  toybox::WrappedText wrap;
  const uint32_t before = wrap.lineCount(target, body.width, doc.c_str(), style);

  // Only THIS font gets wider. A fingerprint that ignored style.font would
  // measure with some other id and see nothing move.
  target.fontWidths.push_back({style.font, 16});
  const uint32_t after = wrap.lineCount(target, body.width, doc.c_str(), style);
  CHECK(wrap.wraps() == 2);
  CHECK(after > before);

  // And the weight, which is a style field rather than a font id.
  FakeTarget weight;
  toybox::WrappedText boldWrap;
  fui::TextStyle plain = style;
  plain.bold = false;
  const uint32_t light = boldWrap.lineCount(weight, body.width, doc.c_str(), plain);
  weight.boldBonus = 8;
  fui::TextStyle heavy = style;
  heavy.bold = true;
  const uint32_t heavyCount = boldWrap.lineCount(weight, body.width, doc.c_str(), heavy);
  CHECK(heavyCount > light);
  CHECK(boldWrap.wraps() == 2);
}

// A document that ends in a newline has an empty final line, and the whole
// document's wrap counts it. The slice the last page is cut from runs to the
// end of the document, so it must NOT have that newline trimmed off -- and
// nothing above would notice if it did, because the rebuild that follows
// repairs the page and only the wrap COUNT gives it away.
void testADocumentEndingInANewlineIsStillWrappedOnce() {
  std::string doc = longArticle(24u * 1024u);
  while (!doc.empty() && doc.back() == '\n') doc.pop_back();
  doc += '\n';
  CHECK(doc.back() == '\n');

  const fui::TextStyle style = toybox::themeTokens().bodyText;
  const fui::Rect body = instapaperui::readerBody(device());
  FakeTarget target;
  toybox::WrappedText wrap;
  const uint32_t total = wrap.lineCount(target, body.width, doc.c_str(), style);
  const uint16_t visible = fui::textAreaVisibleLines(body, target.lineHeight(style.font));
  for (uint32_t top = 0; top < total; top += visible) {
    wrap.draw(target, body, doc.c_str(), style, top);
  }
  // Once. A trim that ate the empty final line would make the last page
  // disagree with the index and rebuild, every time it was drawn.
  CHECK(wrap.wraps() == 1);
}

// The same shape in the other reader. Hacker News flattens a whole comment
// thread into one buffer and pages through it, and it had the identical two
// walks with not even a branch to hang a cache on.
void testTheHackerNewsReaderAlsoWrapsOncePerDocument() {
  const std::string doc = longArticle(32u * 1024u);
  const fui::TextStyle style = toybox::themeTokens().bodyText;
  const fui::Rect body = hnui::readerBody(device());
  FakeTarget target;
  toybox::WrappedText wrap;

  hnui::ReaderBody counted;
  counted.text = doc.c_str();
  counted.style = style;
  counted.wrap = &wrap;
  const uint32_t total = hnui::readerLineCount(target, device(), counted);
  CHECK(total > 400);
  CHECK(wrap.wraps() == 1);
  const uint16_t visible = fui::textAreaVisibleLines(body, target.lineHeight(style.font));
  FakeTarget slow;
  for (uint32_t top = 0; top < total; top += visible) {
    CHECK(linesFromWrap(target, wrap, body, doc.c_str(), style, top) ==
          linesFromTextArea(slow, body, doc.c_str(), style, top));
  }
  CHECK(wrap.wraps() == 1);
}

// An empty queue still has to offer the door. It is the one moment a reader
// certainly wants to pull, and a control that appears only once there is
// something to do teaches nobody where it lives.
void testTheEmptyQueueStillOffersSync() {
  Rendered out;
  const instapaperui::QueueModel model;
  buildInstaQueue(out, model);

  CHECK(drewText(out, "NOTHING TO READ"));
  const fui::DeviceContext ctx = device();
  const fui::ActionEvent event = out.tap(ctx.width / 2, ctx.height - toybox::kMargin - toybox::kPillHeight / 2);
  CHECK(event.action == instapaperui::ActionSync);
}

void testTappingAQueueRowOpensThatArticle() {
  Rendered out;
  fui::ListItem rows[3];
  const char* titles[3] = {"First article", "Second article", "Third article"};
  for (int i = 0; i < 3; ++i) {
    rows[i] = fui::ListItem{};
    rows[i].label = titles[i];
    rows[i].subtitle = "6 min . example.com";
    rows[i].value = "";
    rows[i].actionValue = static_cast<int16_t>(i);
  }
  instapaperui::QueueModel model;
  model.items = rows;
  model.count = 3;
  model.lastSync = "SYNCED 14:32";
  buildInstaQueue(out, model);

  CHECK(drewText(out, "Second article"));
  CHECK(!out.interactions.overflowed());

  const fui::Rect band = instapaperui::queueBand(device());
  const int16_t rowH = instapaperui::queueRowHeight(out.target, toybox::themeTokens());
  // The middle of the second row, computed from the same numbers the builder
  // handed the component.
  const fui::ActionEvent event = out.tap(band.x + band.width / 2, band.y + rowH + rowH / 2);
  CHECK(event.action == instapaperui::ActionOpenArticle);
  CHECK(event.value == 1);
}

// The row's title gets one line, because a subtitle collapses the title band
// to one line and a wrapping label would draw straight through the subtitle.
// So the width the Activity fits against has to be the width the component
// draws into, and it has to leave room for the value.
void testTheQueueTitleWidthLeavesRoomForThePosition() {
  Rendered out;
  const fui::Rect band = instapaperui::queueBand(device());
  const int16_t titleWidth = instapaperui::queueTitleWidth(out.target, device(), toybox::themeTokens());
  CHECK(titleWidth > 0);
  CHECK(titleWidth < band.width);

  // A title filled to each width has to reach the panel whole, with the value
  // beside it and without one.
  for (const bool hasValue : {true, false}) {
    Rendered row;
    const fui::ThemeTokens tokens = toybox::themeTokens();
    const int16_t room = instapaperui::queueTitleWidth(row.target, device(), tokens, true, hasValue);
    std::string title = "M";
    while (row.target.measureText(tokens.bodyText.font, (title + "M").c_str(), tokens.bodyText).width <= room) {
      title += "M";
    }
    fui::ListItem item;
    item.label = title.c_str();
    item.subtitle = "4 min, example.com";
    item.value = hasValue ? "100%" : nullptr;
    instapaperui::QueueModel model;
    model.items = &item;
    model.count = 1;
    model.archiveIcon = &icon_tick_24;
    buildInstaQueue(row, model);
    bool whole = false;
    for (const auto& run : row.target.texts) {
      if (run.text == title) whole = run.width <= run.rect.width && room <= run.rect.width;
    }
    CHECK(whole);
  }
  CHECK(instapaperui::queueTitleWidth(out.target, device(), toybox::themeTokens(), true, false) >
        instapaperui::queueTitleWidth(out.target, device(), toybox::themeTokens(), true, true));
}

void testTheReaderPagesAndArchives() {
  // Normal reading pages hide ARCHIVE and navigation chrome to maximize
  // reading space; tapping the center toggles the overlay with Back & Archive.
  Rendered clean;
  buildInstaReader(clean, instaArticleModel());
  const fui::DeviceContext ctx = device();
  const int16_t stripY = static_cast<int16_t>(ctx.height - 20);
  for (int x = toybox::kMargin; x < ctx.width - toybox::kMargin; x += 8) {
    CHECK(clean.tap(x, stripY).action != instapaperui::ActionArchive);
  }

  Rendered overlay;
  instapaperui::ReaderModel model = instaArticleModel();
  model.showOverlay = true;
  buildInstaReader(overlay, model);
  const int16_t barY = static_cast<int16_t>(ctx.height - toybox::kGutter - toybox::kPillHeight / 2);
  bool sawBack = false;
  bool sawArchive = false;
  for (int x = toybox::kMargin; x < ctx.width - toybox::kMargin; x += 8) {
    const fui::ActionEvent event = overlay.tap(x, barY);
    if (event.action == instapaperui::ActionCloseReader) sawBack = true;
    if (event.action == instapaperui::ActionArchive) sawArchive = true;
  }
  CHECK(sawBack);
  CHECK(sawArchive);

  // Landscape with bottom bezel safe area: tapping right near the bottom edge
  // of BACK TO LIST or ARCHIVE must still hit the button rather than falling
  // through the safe-area margin and dismissing the overlay.
  Rendered landscapeOverlay;
  fui::DeviceContext landCtx = device();
  landCtx.width = 800;
  landCtx.height = 480;
  landCtx.safeArea = fui::Insets{8, 12, 16, 12};
  instapaperui::ReaderBody landBody;
  landBody.text = landscapeOverlay.bodyText;
  landBody.style = toybox::themeTokens().bodyText;
  landBody.wrap = &landscapeOverlay.wrap;
  const fui::InputSnapshot noInput{};
  toybox::Frame landFrame(landscapeOverlay.target, landCtx, noInput, landscapeOverlay.interactions);
  toybox::Screen landScreen(landFrame, toybox::themeTokens());
  instapaperui::buildReader(landScreen, model, landBody);
  const int16_t edgeY = static_cast<int16_t>(landCtx.height - 2);
  CHECK(landscapeOverlay.tap(landCtx.width / 4, edgeY).action == instapaperui::ActionCloseReader);
  CHECK(landscapeOverlay.tap((landCtx.width * 3) / 4, edgeY).action == instapaperui::ActionArchive);
}

// The end-of-article action bar lives inside the reserved bottom strip on the
// last page, offering BACK TO LIST, ARCHIVE, and (when another unread article
// exists) ARCHIVE & NEXT without ever overlapping the last line of text
// in portrait, landscape, wide margins, or large fonts.
void testArchiveIsLiveOnTheLastPage() {
  const std::string longDoc = longArticle(12u * 1024u);

  // 1. Last page with NO next article: 2 buttons (BACK TO LIST + ARCHIVE).
  {
    Rendered out;
    instapaperui::ReaderModel model = instaArticleModel();
    model.canPagePrev = true;
    model.canPageNext = false;
    model.hasNextArticle = false;
    buildInstaReader(out, model);

    const fui::DeviceContext ctx = device();
    const int16_t stripY = static_cast<int16_t>(ctx.height - 20);
    bool sawBack = false;
    bool sawArchive = false;
    bool sawNext = false;
    for (int x = toybox::kMargin; x < ctx.width - toybox::kMargin; x += 8) {
      const fui::ActionId action = out.tap(x, stripY).action;
      if (action == instapaperui::ActionCloseReader) sawBack = true;
      if (action == instapaperui::ActionArchive) sawArchive = true;
      if (action == instapaperui::ActionArchiveNext) sawNext = true;
    }
    CHECK(sawBack);
    CHECK(sawArchive);
    CHECK(!sawNext);
    CHECK(drewLabelWhole(out, "ARCHIVE"));
  }

  // 2. Last page WITH a next article across portrait & landscape, margins, and
  //    multiple font line heights: 3 buttons, labels fit whole, bottom-edge
  //    taps work, and body text never touches or overlaps the bottom bar.
  struct FormatCase {
    int16_t w;
    int16_t h;
    fui::Insets safe;
    int16_t margin;
    int16_t lineH;
  };
  const FormatCase cases[] = {
      {800, 480, fui::Insets{8, 12, 16, 12}, 16, 20},  {800, 480, fui::Insets{8, 12, 16, 12}, 24, 34},
      {480, 800, fui::Insets{12, 12, 16, 12}, 30, 20}, {480, 800, fui::Insets{12, 12, 16, 12}, 10, 42},
      {480, 800, fui::Insets{0, 0, 0, 0}, 8, 16},
  };
  for (const FormatCase& fc : cases) {
    Rendered out;
    out.target.lineH = fc.lineH;
    out.bodyText = longDoc.c_str();
    fui::DeviceContext ctx = device();
    ctx.width = fc.w;
    ctx.height = fc.h;
    ctx.safeArea = fc.safe;

    instapaperui::ReaderBody body;
    body.text = out.bodyText;
    body.style = toybox::themeTokens().bodyText;
    body.wrap = &out.wrap;
    const fui::Rect bodyRect = instapaperui::readerBody(ctx, fc.margin);
    const uint32_t totalLines = instapaperui::readerLineCount(out.target, ctx, body, fc.margin);
    const uint16_t visible = fui::textAreaVisibleLines(bodyRect, fc.lineH);

    instapaperui::ReaderModel model = instaArticleModel();
    model.margin = fc.margin;
    model.topLine = totalLines > visible ? totalLines - visible : 0;
    model.canPagePrev = model.topLine > 0;
    model.canPageNext = false;
    model.hasNextArticle = true;

    const fui::InputSnapshot noInput{};
    toybox::Frame frame(out.target, ctx, noInput, out.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    instapaperui::buildReader(screen, model, body);

    const int16_t edgeY = static_cast<int16_t>(ctx.height - 2);
    // Each label's own column at the bottom edge fires its own action, and the
    // button that archives says so whole.
    const auto edgeUnder = [&](const char* label) {
      for (const auto& run : out.target.texts) {
        if (run.text == label) return out.tap(run.rect.x + run.rect.width / 2, edgeY).action;
      }
      return fui::ActionId{};
    };
    CHECK(out.tap(2, edgeY).action == instapaperui::ActionCloseReader);
    CHECK(edgeUnder("ARCHIVE") == instapaperui::ActionArchive);
    CHECK(edgeUnder("ARCHIVE & NEXT") == instapaperui::ActionArchiveNext);
    CHECK(out.tap(ctx.width - 2, edgeY).action == instapaperui::ActionArchiveNext);
    CHECK(drewLabelWhole(out, "BACK TO LIST") || drewLabelWhole(out, "LIST"));
    CHECK(drewLabelWhole(out, "ARCHIVE"));
    CHECK(drewLabelWhole(out, "ARCHIVE & NEXT"));

    // Body text must stay strictly above the bottom bar hairline.
    const int16_t barTop = static_cast<int16_t>(bodyRect.bottom() + 1);
    for (const auto& run : out.target.texts) {
      if (run.rect.y < bodyRect.bottom()) {
        CHECK(run.rect.bottom() < barTop);
      }
    }
  }
}

// The queue offers a dedicated archive column on the right edge of each row,
// separated from the open-article tap target and backed by the PUT BACK undo.
void testArchiveIsNotBetweenThePageControls() {
  Rendered out;
  fui::ListItem rows[3];
  const char* titles[3] = {"First article", "Second article", "Third article"};
  for (int i = 0; i < 3; ++i) {
    rows[i] = fui::ListItem{};
    rows[i].label = titles[i];
    rows[i].subtitle = "6 min, example.com";
    rows[i].value = "";
    rows[i].actionValue = static_cast<int16_t>(i);
  }
  instapaperui::QueueModel model;
  model.items = rows;
  model.count = 3;
  model.archiveIcon = &icon_tick_24;
  model.sortLabel = "NEW";
  model.accountIcon = &icon_account_32;
  buildInstaQueue(out, model);
  CHECK(!out.interactions.overflowed());
  CHECK(drewText(out, "NEW"));

  const fui::Rect band = instapaperui::queueBand(device());
  const int16_t rowH = instapaperui::queueRowHeight(out.target, toybox::themeTokens());
  const int16_t rowY = static_cast<int16_t>(band.y + rowH + toybox::themeTokens().listRowGap + rowH / 2);
  const fui::ActionEvent openEvent = out.tap(band.x + 60, rowY);
  CHECK(openEvent.action == instapaperui::ActionOpenArticle);
  CHECK(openEvent.value == 1);
  const fui::ActionEvent archiveEvent = out.tap(band.x + band.width - 24, rowY);
  CHECK(archiveEvent.action == instapaperui::ActionArchiveRow);
  CHECK(archiveEvent.value == 1);

  const fui::DeviceContext ctx = device();
  const int16_t footerY = static_cast<int16_t>(ctx.height - toybox::kMargin - toybox::kPillHeight / 2);
  bool sawSync = false;
  bool sawSort = false;
  bool sawAccount = false;
  for (int x = toybox::kMargin; x < ctx.width - toybox::kMargin; x += 8) {
    const fui::ActionId action = out.tap(x, footerY).action;
    if (action == instapaperui::ActionSync) sawSync = true;
    if (action == instapaperui::ActionToggleSort) sawSort = true;
    if (action == instapaperui::ActionAccount) sawAccount = true;
  }
  CHECK(sawSync);
  CHECK(sawSort);
  CHECK(sawAccount);
}

// The undo lives on the queue and only while there is something to undo. It is
// what makes a mis-tapped archive recoverable without charging every
// deliberate archive a confirmation tap.
void testTheQueueOffersUndoOnlyAfterAnArchive() {
  fui::ListItem row{};
  row.label = "Something to read";
  row.subtitle = "6 min . example.com";
  row.value = "";
  row.actionValue = 0;

  const fui::DeviceContext ctx = device();
  const int16_t footerY = static_cast<int16_t>(ctx.height - toybox::kMargin - toybox::kPillHeight / 2);

  Rendered quiet;
  instapaperui::QueueModel model;
  model.items = &row;
  model.count = 1;
  buildInstaQueue(quiet, model);
  CHECK(!drewText(quiet, "PUT BACK"));
  for (int x = toybox::kMargin; x < ctx.width - toybox::kMargin; x += 8) {
    CHECK(quiet.tap(x, footerY).action != instapaperui::ActionUndoArchive);
  }

  Rendered offered;
  model.canUndoArchive = true;
  buildInstaQueue(offered, model);
  // Either label is fine -- the builder drops to the short one at a cut where
  // the long one will not fit -- but whichever it drew has to fit its box.
  CHECK(drewLabelWhole(offered, "PUT BACK") || drewLabelWhole(offered, "BACK"));
  bool sawUndo = false;
  bool sawSync = false;
  for (int x = toybox::kMargin; x < ctx.width - toybox::kMargin; x += 4) {
    const fui::ActionId action = offered.tap(x, footerY).action;
    if (action == instapaperui::ActionUndoArchive) sawUndo = true;
    if (action == instapaperui::ActionSync) sawSync = true;
  }
  // Both, because an undo that took the whole bar would cost the reader the
  // control they came to this screen for.
  CHECK(sawUndo);
  CHECK(sawSync);
  CHECK(!offered.interactions.overflowed());
}

// When paired, the queue grows an account control at the FAR RIGHT of the
// footer and SYNC gives up exactly that width -- but SYNC keeps its left edge,
// the primary-action home a thumb learns, so the tap a reader makes without
// looking still syncs. An unpaired reader sees no account control and no change
// to SYNC. The control opens the disconnect flow; it destroys nothing itself.
void testPairedQueueOffersAccountBesideSync() {
  fui::ListItem row{};
  row.label = "Something to read";
  row.subtitle = "6 min . example.com";
  row.value = "";
  row.actionValue = 0;

  const fui::DeviceContext ctx = device();
  const int16_t footerY = static_cast<int16_t>(ctx.height - toybox::kMargin - toybox::kPillHeight / 2);

  // Unpaired: no account control anywhere on the footer.
  Rendered unpaired;
  instapaperui::QueueModel plain;
  plain.items = &row;
  plain.count = 1;
  buildInstaQueue(unpaired, plain);
  for (int x = toybox::kMargin; x < ctx.width - toybox::kMargin; ++x) {
    CHECK(unpaired.tap(x, footerY).action != instapaperui::ActionAccount);
  }

  // Paired: the account control answers at the right end, and SYNC still answers
  // on the left where it has always been.
  Rendered paired;
  instapaperui::QueueModel model = plain;
  model.accountIcon = &icon_account_32;
  buildInstaQueue(paired, model);
  CHECK(!paired.interactions.overflowed());

  const fui::ActionEvent right =
      paired.tap(static_cast<int>(ctx.width - toybox::kMargin - toybox::kPillHeight / 2), footerY);
  CHECK(right.action == instapaperui::ActionAccount);

  const fui::ActionEvent left = paired.tap(toybox::kMargin + 8, footerY);
  CHECK(left.action == instapaperui::ActionSync);
}

// The disconnect confirm is the whole safety of a destructive wipe, so it makes
// the SAFE answer the prominent one: KEEP IT takes the primary action band at
// the bottom, where a thumb -- and any tap carried across the phase change from
// the queue's account icon -- lands. DISCONNECT is a smaller control set apart
// above it, on pixels no queue control ever occupied. Both answer; the
// destructive one is nowhere the primary band is; and the count is on screen
// before the tap, so a reader knows what they are agreeing to lose.
void testDisconnectConfirmMakesKeepThePrimaryAnswer() {
  Rendered out;
  instapaperui::DisconnectModel model;
  model.account = "reader@example.com";
  model.articleCount = 4;
  {
    const fui::DeviceContext ctx = device();
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(out.target, ctx, noInput, out.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    instapaperui::buildDisconnectConfirm(screen, model);
  }
  CHECK(!out.interactions.overflowed());
  CHECK(drewText(out, "DISCONNECT?"));

  const fui::DeviceContext ctx = device();
  // The primary band -- the full-width bottom pill -- is the SAFE answer.
  const int16_t primaryY = static_cast<int16_t>(ctx.height - toybox::kMargin - toybox::kPillHeight / 2);
  const int16_t primaryTop = static_cast<int16_t>(ctx.height - toybox::kMargin - toybox::kPillHeight);
  CHECK(out.tap(ctx.width / 2, primaryY).action == instapaperui::ActionDisconnectCancel);

  bool sawDisconnect = false;
  bool sawKeep = false;
  bool disconnectOnPrimaryBand = false;
  for (int y = toybox::kMargin; y < ctx.height - toybox::kMargin; y += 4) {
    for (int x = toybox::kMargin; x < ctx.width - toybox::kMargin; x += 8) {
      const fui::ActionId action = out.tap(x, y).action;
      if (action == instapaperui::ActionDisconnect) {
        sawDisconnect = true;
        if (y >= primaryTop) disconnectOnPrimaryBand = true;
      }
      if (action == instapaperui::ActionDisconnectCancel) sawKeep = true;
    }
  }
  CHECK(sawDisconnect);
  CHECK(sawKeep);
  // The destructive control never sits where the safe primary button is, so no
  // remembered tap can reach it.
  CHECK(!disconnectOnPrimaryBand);

  // The count is on the screen. Joined across runs, because the sentence wraps
  // and a line break can fall anywhere in it.
  std::string joined;
  for (const auto& run : out.target.texts) {
    joined += run.text;
    joined += ' ';
  }
  CHECK(joined.find("4 article") != std::string::npos);
  // And whose account it is, drawn whole (an email is one unbreakable token).
  CHECK(drewText(out, "reader@example.com"));
}

// A title wider than the band must be cut on a word and marked, never clipped
// mid-word: a word broken in half reads as a rendering fault.
void testALongTitleIsEllipsisedRatherThanClipped() {
  Rendered out;
  instapaperui::ReaderModel model = instaArticleModel();
  model.title =
      "An extremely long article title that could not possibly fit across the header band of this panel at any cut";
  buildInstaReader(out, model);
  CHECK(drewText(out, "..."));
}

void testTheReaderTextGoesInTheReaderBody() {
  Rendered out;
  buildInstaReader(out, instaArticleModel());
  const fui::Rect body = instapaperui::readerBody(device());
  bool drewInside = false;
  for (const auto& run : out.target.texts) {
    if (run.text.find("Some words") == std::string::npos) continue;
    drewInside = run.rect.y >= body.y && run.rect.bottom() <= body.bottom();
  }
  CHECK(drewInside);
}

// One unbreakable token wider than its box. The word-boundary rule has nothing
// to work with, and before this it returned the ellipsis and nothing else --
// which is how the Instapaper pairing screen came to ask "IS THIS YOU?" over a
// row reading "...". Half an address beats none of one.
// A tap places the marker, so every slot on the strip must be reachable by one.
// A rounding error at either end silently makes slot 1 or slot 20 untappable,
// and those are the two the deck's clearest clues point at.
// Every reachable WAVELENGTH screen must offer a way onward that is not the
// hardware Back key. A practice reveal once lost its NEXT ROUND button to an
// early return and looked entirely finished without it: a cold table tried
// fourteen different gestures and sixteen seconds of waiting on the first round
// of the very first session.
// Nothing is drawn through anything else. Three separate times this app moved
// or added one element and did not check what it landed on: a large session
// average composited into a small reference number on the end screen, and a
// hairline rule struck straight through the label under the guess. Both looked
// completely finished in code and were only visible in a render.
//
// Two checks, because the two failures have different shapes: no two pieces of
// text may overlap, and a RULE -- a fill thin enough to be a hairline -- may not
// cross any text. Thick fills are buttons and legitimately sit under their own
// labels, so they are excluded rather than special-cased away.
void testWavelengthNothingIsDrawnThroughAnything() {
  const auto inkOf = [](const FakeTarget::TextRun& run) {
    const int16_t measured = static_cast<int16_t>(run.text.size() * 10);
    const int16_t w = measured < run.rect.width ? measured : run.rect.width;
    int16_t x = run.rect.x;
    if (run.style.align == fui::TextAlign::Right)
      x = static_cast<int16_t>(run.rect.x + run.rect.width - w);
    else if (run.style.align == fui::TextAlign::Center)
      x = static_cast<int16_t>(run.rect.x + (run.rect.width - w) / 2);
    return fui::Rect{x, run.rect.y, w, run.rect.height};
  };
  const auto overlaps = [](const fui::Rect& a, const fui::Rect& b) {
    return a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height && b.y < a.y + a.height;
  };
  struct Case {
    const char* name;
    void (*build)(Rendered&);
  };
  static const Case kCases[] = {
      {"dial",
       [](Rendered& out) {
         const fui::DeviceContext ctx = device();
         const fui::InputSnapshot noInput{};
         toybox::Frame frame(out.target, ctx, noInput, out.interactions);
         toybox::Screen screen(frame, toybox::themeTokens());
         wavelengthui::DialModel m;
         m.spectrum = wavelengthui::Spectrum{"UNDERRATED LETTER OF THE ALPHABET", "MOVIE THAT GODZILLA WOULD IMPROVE"};
         m.guess = 13;
         m.roundNumber = 12;
         wavelengthui::renderDial(screen, m);
       }},
      {"summary",
       [](Rendered& out) {
         const fui::DeviceContext ctx = device();
         const fui::InputSnapshot noInput{};
         toybox::Frame frame(out.target, ctx, noInput, out.interactions);
         toybox::Screen screen(frame, toybox::themeTokens());
         wavelengthui::SummaryModel m;
         m.rounds = 7;
         m.total = 19;
         m.averageTenths = 27;
         wavelengthui::renderSummary(screen, m);
       }},
      // Every screen the 2026-09-01 wording pass re-laid out. Two screens were
      // covered here and eight were not, which is why a rule through a label
      // had to be found by looking at a render.
      {"how to play",
       [](Rendered& out) {
         const fui::DeviceContext ctx = device();
         const fui::InputSnapshot noInput{};
         toybox::Frame frame(out.target, ctx, noInput, out.interactions);
         toybox::Screen screen(frame, toybox::themeTokens());
         wavelengthui::renderHowTo(screen);
       }},
      {"menu, no session",
       [](Rendered& out) {
         const fui::DeviceContext ctx = device();
         const fui::InputSnapshot noInput{};
         toybox::Frame frame(out.target, ctx, noInput, out.interactions);
         toybox::Screen screen(frame, toybox::themeTokens());
         wavelengthui::MenuModel m;
         wavelengthui::renderMenu(screen, m);
       }},
      {"menu, session running",
       [](Rendered& out) {
         const fui::DeviceContext ctx = device();
         const fui::InputSnapshot noInput{};
         toybox::Frame frame(out.target, ctx, noInput, out.interactions);
         toybox::Screen screen(frame, toybox::themeTokens());
         wavelengthui::MenuModel m;
         m.sessionInProgress = true;
         m.sessionRound = 7;
         m.sessionTotal = 8;
         m.sessionScored = 5;
         wavelengthui::renderMenu(screen, m);
       }},
      {"pause",
       [](Rendered& out) {
         const fui::DeviceContext ctx = device();
         const fui::InputSnapshot noInput{};
         toybox::Frame frame(out.target, ctx, noInput, out.interactions);
         toybox::Screen screen(frame, toybox::themeTokens());
         wavelengthui::PauseModel m;
         m.roundNumber = 4;
         m.total = 11;
         m.abandoned = 2;
         wavelengthui::renderPause(screen, m);
       }},
      {"pass, abandoned",
       [](Rendered& out) {
         const fui::DeviceContext ctx = device();
         const fui::InputSnapshot noInput{};
         toybox::Frame frame(out.target, ctx, noInput, out.interactions);
         toybox::Screen screen(frame, toybox::themeTokens());
         wavelengthui::PassModel m;
         m.roundNumber = 4;
         m.total = 11;
         m.abandoned = true;
         m.abandonedCount = 2;
         wavelengthui::renderPassLeft(screen, m);
       }},
      {"pass, practice",
       [](Rendered& out) {
         const fui::DeviceContext ctx = device();
         const fui::InputSnapshot noInput{};
         toybox::Frame frame(out.target, ctx, noInput, out.interactions);
         toybox::Screen screen(frame, toybox::themeTokens());
         wavelengthui::PassModel m;
         m.practice = true;
         wavelengthui::renderPassLeft(screen, m);
       }},
      {"clue",
       [](Rendered& out) {
         const fui::DeviceContext ctx = device();
         const fui::InputSnapshot noInput{};
         toybox::Frame frame(out.target, ctx, noInput, out.interactions);
         toybox::Screen screen(frame, toybox::themeTokens());
         wavelengthui::ClueModel m;
         m.spectrum = wavelengthui::Spectrum{"HOT", "COLD"};
         wavelengthui::renderClue(screen, m);
       }},
      {"peek, revealed",
       [](Rendered& out) {
         const fui::DeviceContext ctx = device();
         const fui::InputSnapshot noInput{};
         toybox::Frame frame(out.target, ctx, noInput, out.interactions);
         toybox::Screen screen(frame, toybox::themeTokens());
         wavelengthui::PeekModel m;
         m.spectrum = wavelengthui::Spectrum{"HOT", "COLD"};
         m.target = 14;
         m.revealed = true;
         m.everRevealed = true;
         wavelengthui::renderPeek(screen, m);
       }},
      {"reveal, scored",
       [](Rendered& out) {
         const fui::DeviceContext ctx = device();
         const fui::InputSnapshot noInput{};
         toybox::Frame frame(out.target, ctx, noInput, out.interactions);
         toybox::Screen screen(frame, toybox::themeTokens());
         wavelengthui::RevealModel m;
         m.spectrum = wavelengthui::Spectrum{"HOT", "COLD"};
         m.guess = 12;
         m.target = 13;
         m.points = 4;
         m.callWasRight = true;
         m.roundNumber = 4;
         m.total = 11;
         wavelengthui::renderReveal(screen, m);
       }},
      // EXACT and TWO OFF depend on a random target and did not come up in
      // twenty-five driven rounds, so the only place their layout is exercised
      // is here: EXACT also takes the side call's NOT NEEDED branch.
      {"reveal, exact",
       [](Rendered& out) {
         const fui::DeviceContext ctx = device();
         const fui::InputSnapshot noInput{};
         toybox::Frame frame(out.target, ctx, noInput, out.interactions);
         toybox::Screen screen(frame, toybox::themeTokens());
         wavelengthui::RevealModel m;
         m.spectrum = wavelengthui::Spectrum{"HOT", "COLD"};
         m.guess = 9;
         m.target = 9;
         m.points = wavelength::kPointsExact;
         m.roundNumber = 6;
         m.total = 17;
         wavelengthui::renderReveal(screen, m);
       }},
      {"reveal, two off",
       [](Rendered& out) {
         const fui::DeviceContext ctx = device();
         const fui::InputSnapshot noInput{};
         toybox::Frame frame(out.target, ctx, noInput, out.interactions);
         toybox::Screen screen(frame, toybox::themeTokens());
         wavelengthui::RevealModel m;
         m.spectrum = wavelengthui::Spectrum{"HOT", "COLD"};
         m.guess = 9;
         m.target = 11;
         m.points = wavelength::kPointsOffByTwo;
         m.roundNumber = 7;
         m.total = 18;
         wavelengthui::renderReveal(screen, m);
       }},
      {"reveal, practice",
       [](Rendered& out) {
         const fui::DeviceContext ctx = device();
         const fui::InputSnapshot noInput{};
         toybox::Frame frame(out.target, ctx, noInput, out.interactions);
         toybox::Screen screen(frame, toybox::themeTokens());
         wavelengthui::RevealModel m;
         m.spectrum = wavelengthui::Spectrum{"HOT", "COLD"};
         m.guess = 6;
         m.target = 9;
         m.practice = true;
         wavelengthui::renderReveal(screen, m);
       }},
      {"resume",
       [](Rendered& out) {
         const fui::DeviceContext ctx = device();
         const fui::InputSnapshot noInput{};
         toybox::Frame frame(out.target, ctx, noInput, out.interactions);
         toybox::Screen screen(frame, toybox::themeTokens());
         wavelengthui::ResumeModel m;
         m.roundNumber = 12;
         m.total = 137;
         m.scored = 11;
         m.roundInFlight = true;
         m.minutesAgo = 6 * 24 * 60;
         wavelengthui::renderResume(screen, m);
       }},
      {"resume, nothing optional",
       [](Rendered& out) {
         const fui::DeviceContext ctx = device();
         const fui::InputSnapshot noInput{};
         toybox::Frame frame(out.target, ctx, noInput, out.interactions);
         toybox::Screen screen(frame, toybox::themeTokens());
         wavelengthui::ResumeModel m;
         m.roundNumber = 2;
         m.total = 0;
         m.scored = 0;
         wavelengthui::renderResume(screen, m);
       }},
  };

  for (const Case& c : kCases) {
    Rendered out;
    c.build(out);
    const auto& texts = out.target.texts;
    for (size_t i = 0; i < texts.size(); ++i) {
      for (size_t j = i + 1; j < texts.size(); ++j) {
        if (!overlaps(inkOf(texts[i]), inkOf(texts[j]))) continue;
        std::printf("  %s: %s overlaps %s\n", c.name, texts[i].text.c_str(), texts[j].text.c_str());
        CHECK(false);
        return;
      }
    }
    for (const fui::Rect& f : out.target.fills) {
      if (f.height > toybox::kRule) continue;  // a rule, not a button
      for (const FakeTarget::TextRun& t : texts) {
        if (!overlaps(f, inkOf(t))) continue;
        std::printf("  %s: a rule is drawn through %s\n", c.name, t.text.c_str());
        CHECK(false);
        return;
      }
    }
  }
}

void testWavelengthEveryRevealOffersAWayOn() {
  for (const bool practice : {false, true}) {
    Rendered out;
    const fui::DeviceContext ctx = device();
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(out.target, ctx, noInput, out.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    wavelengthui::RevealModel model;
    model.spectrum = wavelengthui::Spectrum{"HOT", "COLD"};
    model.practice = practice;
    model.guess = 7;
    model.target = 9;
    wavelengthui::renderReveal(screen, model);
    bool found = false;
    for (const FakeTarget::TextRun& run : out.target.texts)
      if (run.text == "NEXT ROUND") found = true;
    if (!found) std::printf("  reveal with practice=%d has no way forward\n", static_cast<int>(practice));
    CHECK(found);
  }
}

// The two ends of one spectrum are a single object and must be set at a single
// size. Sized independently, the longer pole dropped a whole cut: PHYSICAL
// ACTIVITY printed at half the height of MENTAL ACTIVITY in the same card, and
// a cold table read the pair as a heading with a subheading rather than as two
// ends of a scale.
void testWavelengthSpectrumEndsShareOneSize() {
  const struct {
    const char* top;
    const char* bottom;
  } kPairs[] = {
      {"MENTAL ACTIVITY", "PHYSICAL ACTIVITY"},
      {"HOT", "UNDERRATED LETTER OF THE ALPHABET"},
      {"MOVIE THAT GODZILLA WOULD IMPROVE", "COLD"},
      {"LOUD", "QUIET"},
  };
  for (const auto& pair : kPairs) {
    Rendered out;
    const fui::DeviceContext ctx = device();
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(out.target, ctx, noInput, out.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    wavelengthui::PickModel model;
    model.first = wavelengthui::Spectrum{pair.top, pair.bottom};
    model.second = wavelengthui::Spectrum{"NEAR", "FAR"};
    wavelengthui::renderPick(screen, model);

    fui::FontId topFont = 0;
    fui::FontId bottomFont = 0;
    for (const FakeTarget::TextRun& run : out.target.texts) {
      if (run.text == pair.top) topFont = run.style.font;
      if (run.text == pair.bottom) bottomFont = run.style.font;
    }
    if (topFont != bottomFont)
      std::printf("  %s / %s drawn in different slots (%d vs %d)\n", pair.top, pair.bottom, static_cast<int>(topFont),
                  static_cast<int>(bottomFont));
    CHECK(topFont == bottomFont);
  }
}

// Four fixes that a reconciliation silently dropped once and shipped. Each has
// a test now rather than a claim in a release note, because a note is written
// by whoever did the merge and these were lost by exactly that person checking
// one place and assuming the rest.
void testWavelengthTheFourThatWereDropped() {
  const int16_t w = 480;
  const int16_t h = 800;

  // 1. THE RESULT MUST NOT DRAW A BUTTON WHERE THE FINGER ALREADY IS. The lock
  // fires while the thumb is down, so the result appears under it; if its
  // NEXT ROUND shares the lock bar's rect, releasing presses it and the round's
  // whole payoff is gone before the table sees it.
  const fui::Rect lockBar = wavelengthui::lockBarRect(w, h);
  Rendered rev;
  {
    const fui::DeviceContext ctx = device();
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(rev.target, ctx, noInput, rev.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    wavelengthui::RevealModel m;
    m.spectrum = wavelengthui::Spectrum{"HOT", "COLD"};
    m.guess = 13;
    m.target = 10;
    wavelengthui::renderReveal(screen, m);
  }
  bool clash = false;
  for (const fui::Rect& f : rev.target.fills) {
    if (f.height <= toybox::kRule) continue;
    const bool overlapsLock = f.x < lockBar.x + lockBar.width && lockBar.x < f.x + f.width &&
                              f.y < lockBar.y + lockBar.height && lockBar.y < f.y + f.height;
    if (overlapsLock) clash = true;
  }
  if (clash) std::printf("  the reveal draws a button over the lock bar's rect\n");
  CHECK(!clash);

  // 2. THE LOCK BAR MUST NOT REACH THE BOTTOM CORNERS, where a thumb rests when
  // a portrait slab is lifted off a table. It locked the guess at the untouched
  // default with nobody having decided anything.
  CHECK(lockBar.x > toybox::kMargin);
  CHECK(lockBar.x + lockBar.width < w - toybox::kMargin);

  // 3. THE STRIP'S LEFT GUTTER IS NOT THE STRIP. The numerals hang left of the
  // board; a tap at x=25 moved the table's guess.
  bool gutterLive = false;
  for (int16_t y = 0; y < h; ++y)
    if (wavelengthui::dialSlotAt(w, h, 25, y) != 0) gutterLive = true;
  if (gutterLive) std::printf("  a tap in the numeral gutter moves the guess\n");
  CHECK(!gutterLive);

  // 4. BEFORE THE NUMBER HAS BEEN SEEN THERE IS NO SECOND BUTTON. A disabled
  // one whose label is an imperative reads as the other way to do the thing;
  // testers in two separate rounds tapped it and concluded the device had
  // frozen. Exactly one filled control on that screen until it has been held.
  Rendered peek;
  {
    const fui::DeviceContext ctx = device();
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(peek.target, ctx, noInput, peek.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    wavelengthui::PeekModel m;
    m.spectrum = wavelengthui::Spectrum{"HOT", "COLD"};
    m.target = 8;
    m.everRevealed = false;
    wavelengthui::renderPeek(screen, m);
  }
  int wideBars = 0;
  for (const fui::Rect& f : peek.target.fills)
    if (f.height > 30 && f.width > 200) ++wideBars;
  if (wideBars != 1) std::printf("  peek shows %d full-width bars before the number is seen, want 1\n", wideBars);
  CHECK(wideBars == 1);
}

// A STALE SAVE MUST NOT GREET A NEW TABLE WITH SOMEBODY ELSE'S ROUND 2.
//
// The round, the hidden number and the score are written to the card on every
// screen change so that Home, or the device sleeping mid-argument, does not
// cost the table its game. That save had no notion of going stale, so days
// later a completely different group opened the app and was dropped into the
// middle of the previous group's session with nothing on the panel saying so.
//
// The decision itself is wavelength::resumeFor and is tested exhaustively in
// host-tests/wavelength. What is checked here is the screen it produces, and
// above all WHERE ITS TWO ANSWERS SIT. This screen appears in the front door's
// place, so a returning table's blind tap lands on it -- and every coordinate
// below is read out of the two renders rather than written down, because a
// second copy of a control's geometry is how three bugs in this app started.
void testWavelengthAStaleGameIsOfferedNotTaken() {
  const int16_t w = 480;
  const int16_t h = 800;

  const auto buildResume = [](Rendered& out, const wavelengthui::ResumeModel& m) {
    const fui::DeviceContext ctx = device();
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(out.target, ctx, noInput, out.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    wavelengthui::renderResume(screen, m);
  };

  wavelengthui::ResumeModel model;
  model.roundNumber = 4;
  model.total = 11;
  model.scored = 3;
  model.roundInFlight = true;
  model.minutesAgo = 6 * 24 * 60;
  Rendered ask;
  buildResume(ask, model);

  // The front door as it would look with that same evening on it, which is what
  // this screen is standing in front of.
  Rendered menu;
  {
    const fui::DeviceContext ctx = device();
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(menu.target, ctx, noInput, menu.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    wavelengthui::MenuModel m;
    m.sessionInProgress = true;
    m.sessionRound = 4;
    m.sessionTotal = 11;
    m.sessionScored = 3;
    wavelengthui::renderMenu(screen, m);
  }

  // 1. IT SAYS WHAT IT WOULD CARRY ON INTO, in the front door's own words and
  // counted the front door's own way. A group that cannot see what they are
  // being offered cannot tell it is not theirs, which is the whole failure.
  bool namesTheRound = false;
  bool namesTheScore = false;
  bool datesIt = false;
  bool saysNewGameCosts = false;
  for (const FakeTarget::TextRun& run : ask.target.texts) {
    if (run.text == "CARRY ON ROUND 4") namesTheRound = true;
    if (run.text == "11 POINTS IN 3 ROUNDS") namesTheScore = true;
    if (run.text == "6 DAYS AGO") datesIt = true;
    if (run.text.find("DROPS THE SCORE") != std::string::npos) saysNewGameCosts = true;
  }
  if (!namesTheRound) std::printf("  the ask screen does not name the round it would carry on into\n");
  if (!namesTheScore) std::printf("  the ask screen does not name the score it would carry on\n");
  if (!datesIt) std::printf("  the ask screen has a date and does not show it\n");
  if (!saysNewGameCosts) std::printf("  the ask screen does not say what starting a new game costs\n");
  CHECK(namesTheRound);
  CHECK(namesTheScore);
  CHECK(datesIt);
  CHECK(saysNewGameCosts);

  // 2. WITH NO CLOCK IT SAYS NOTHING RATHER THAN GUESSING. Most devices here
  // have no RTC or have never synced one, so this is the common case, not the
  // odd one.
  Rendered undated;
  {
    wavelengthui::ResumeModel m = model;
    m.minutesAgo = -1;
    buildResume(undated, m);
  }
  bool inventedADate = false;
  for (const FakeTarget::TextRun& run : undated.target.texts)
    if (run.text.find("AGO") != std::string::npos) inventedADate = true;
  if (inventedADate) std::printf("  the ask screen dates a save it cannot date\n");
  CHECK(!inventedADate);
  // And it still offers both answers. A screen that loses a control when an
  // optional row is absent is the shape that once left a reveal with no way
  // forward at all.
  bool undatedCarries = false;
  bool undatedFreshens = false;
  for (int16_t x = 0; x < w; x = static_cast<int16_t>(x + 4))
    for (int16_t y = 0; y < h; y = static_cast<int16_t>(y + 4)) {
      const fui::ActionId a = undated.tap(x, y).action;
      if (a == wavelengthui::ActionCarryOn) undatedCarries = true;
      if (a == wavelengthui::ActionStartFresh) undatedFreshens = true;
    }
  if (!undatedCarries || !undatedFreshens) std::printf("  an undated ask screen has lost one of its two answers\n");
  CHECK(undatedCarries);
  CHECK(undatedFreshens);

  // 3. NO PIXEL THAT THROWS THE EVENING AWAY DOES ANYTHING ON THE FRONT DOOR.
  // This screen replaces the front door, so a remembered tap aimed at any of
  // the menu's three buttons must not be able to land on START A NEW GAME.
  // Same pixel, different action is how this fork has destroyed data before.
  bool freshOverlapsAMenuControl = false;
  int freshPixels = 0;
  for (int16_t x = 0; x < w && !freshOverlapsAMenuControl; x = static_cast<int16_t>(x + 2))
    for (int16_t y = 0; y < h; y = static_cast<int16_t>(y + 2)) {
      if (ask.tap(x, y).action != wavelengthui::ActionStartFresh) continue;
      ++freshPixels;
      if (menu.tap(x, y).action == fui::NO_ACTION) continue;
      std::printf("  START A NEW GAME at (%d,%d) sits on a live front-door control\n", static_cast<int>(x),
                  static_cast<int>(y));
      freshOverlapsAMenuControl = true;
      break;
    }
  if (freshPixels == 0) std::printf("  the ask screen has no way to start a new game\n");
  CHECK(freshPixels > 0);
  CHECK(!freshOverlapsAMenuControl);

  // 4. AND THE BLIND TAP IS THE SAFE ANSWER. A table coming back to a device it
  // left mid-evening taps PLAY ROUND N without reading, and that tap has to be
  // harmless. Checked over the WHOLE of the shared rect in both directions,
  // because sampling for an overlap is not the same property: a version of this
  // screen with CARRY ON nudged 60px up still touched the front door's button
  // and still passed, while a returning thumb would have hit dead paper.
  const fui::Rect play = wavelengthui::frontDoorPlayRect(w);
  bool sharedRectIsWholly = true;
  for (int16_t x = play.x; x < play.x + play.width && sharedRectIsWholly; x = static_cast<int16_t>(x + 3))
    for (int16_t y = play.y; y < play.y + play.height; y = static_cast<int16_t>(y + 3)) {
      const fui::ActionId onMenu = menu.tap(x, y).action;
      const fui::ActionId onAsk = ask.tap(x, y).action;
      if (onMenu == wavelengthui::ActionStartRound && onAsk == wavelengthui::ActionCarryOn) continue;
      std::printf("  (%d,%d) is not the shared primary button: menu says %d, the ask says %d\n", static_cast<int>(x),
                  static_cast<int>(y), static_cast<int>(onMenu), static_cast<int>(onAsk));
      sharedRectIsWholly = false;
      break;
    }
  CHECK(sharedRectIsWholly);

  // And nothing that plays a round on the front door may start a new one here.
  bool blindTapIsSafe = true;
  for (int16_t x = 0; x < w && blindTapIsSafe; x = static_cast<int16_t>(x + 2))
    for (int16_t y = 0; y < h; y = static_cast<int16_t>(y + 2)) {
      if (menu.tap(x, y).action != wavelengthui::ActionStartRound) continue;
      const fui::ActionId here = ask.tap(x, y).action;
      if (here == fui::NO_ACTION || here == wavelengthui::ActionCarryOn) continue;
      std::printf("  a blind PLAY ROUND tap at (%d,%d) does something else here (action %d)\n", static_cast<int>(x),
                  static_cast<int>(y), static_cast<int>(here));
      blindTapIsSafe = false;
      break;
    }
  CHECK(blindTapIsSafe);

  // 5. TWO ANSWERS AND NO THIRD. A screen with a way onward it did not mean to
  // offer is how a group leaves by a door nobody designed.
  bool onlyTheTwo = true;
  for (int16_t x = 0; x < w && onlyTheTwo; x = static_cast<int16_t>(x + 2))
    for (int16_t y = 0; y < h; y = static_cast<int16_t>(y + 2)) {
      const fui::ActionId a = ask.tap(x, y).action;
      if (a == fui::NO_ACTION || a == wavelengthui::ActionCarryOn || a == wavelengthui::ActionStartFresh) continue;
      std::printf("  the ask screen offers a third action %d at (%d,%d)\n", static_cast<int>(a), static_cast<int>(x),
                  static_cast<int>(y));
      onlyTheTwo = false;
      break;
    }
  CHECK(onlyTheTwo);
}

// THE LOCK IS AN ORDINARY BUTTON, and the stray tap it used to guard against is
// stopped by geometry instead of by a duration.
//
// It shipped as HOLD TO LOCK: the activity watched for 600ms of held finger on
// the bar's rect and fired while the finger was still down. Two things were
// wrong with that. Nothing on the panel said 600 -- a hold whose duration is
// invisible is a guessing game, not a safeguard -- and firing mid-contact meant
// the reveal drew under a finger that was already down, so the lift-off pressed
// whatever the new screen put there. Four cold testers advanced past their own
// score without ever seeing it.
//
// What the hold was really buying is that this control sits in the same footer
// band as the strip the table has just been tapping. That is what the geometry
// now buys instead, and these checks are the ones that go red if it drifts back.
void testWavelengthTheLockIsAnOrdinaryButton() {
  const int16_t w = 480;
  const int16_t h = 800;
  const fui::Rect lockBar = wavelengthui::lockBarRect(w, h);

  Rendered dial;
  {
    const fui::DeviceContext ctx = device();
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(dial.target, ctx, noInput, dial.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    wavelengthui::DialModel m;
    m.spectrum = wavelengthui::Spectrum{"HOT", "COLD"};
    m.guess = 13;
    wavelengthui::renderDial(screen, m);
  }

  // 1. ONE PRESS LOCKS. The rect has to carry the action, because that is what
  // makes the frame route it on the touch RELEASE like every other control in
  // the fork. With no action on it the bar was inert to the router and only the
  // activity's hold timer could commit.
  const int16_t midX = static_cast<int16_t>(lockBar.x + lockBar.width / 2);
  const int16_t midY = static_cast<int16_t>(lockBar.y + lockBar.height / 2);
  if (dial.tap(midX, midY).action != wavelengthui::ActionLock)
    std::printf("  a tap in the middle of the lock bar does not lock\n");
  CHECK(dial.tap(midX, midY).action == wavelengthui::ActionLock);
  // And across the whole face of it, not just the centre.
  bool everyPixelLocks = true;
  for (int16_t x = lockBar.x; x < lockBar.x + lockBar.width; x = static_cast<int16_t>(x + 4))
    for (int16_t y = lockBar.y; y < lockBar.y + lockBar.height; y = static_cast<int16_t>(y + 4))
      if (dial.tap(x, y).action != wavelengthui::ActionLock) everyPixelLocks = false;
  CHECK(everyPixelLocks);

  // 2. AND IT SAYS SO. A label asking for a hold is the thing Mario named: the
  // player cannot know whether it wants 200ms or four seconds.
  bool sawLabel = false;
  bool askedForAHold = false;
  for (const FakeTarget::TextRun& run : dial.target.texts) {
    if (run.text == "LOCK IT IN") sawLabel = true;
    if (run.text.find("HOLD") != std::string::npos) askedForAHold = true;
  }
  if (!sawLabel) std::printf("  the dial has no LOCK IT IN button\n");
  if (askedForAHold) std::printf("  the dial still asks for a hold\n");
  CHECK(sawLabel);
  CHECK(!askedForAHold);

  // 3. THE STRIP'S COLUMN AND THE BUTTON'S COLUMN ARE DISJOINT. This is the
  // replacement for the hold and the only one of these checks that stops the
  // stray tap the hold existed for: the table moves the marker by tapping the
  // strip, dozens of times a round, and the bar used to span x=80..399 while
  // dialSlotAt answers out to x=226. A finger sliding off the bottom of the
  // board was over the commit control. Now nothing below the strip is live at
  // all -- not a smaller target, no target.
  bool sharesAColumn = false;
  for (int16_t x = lockBar.x; x < lockBar.x + lockBar.width && !sharesAColumn; ++x)
    for (int16_t y = 0; y < h; ++y)
      if (wavelengthui::dialSlotAt(w, h, x, y) != 0) {
        std::printf("  the lock button shares column x=%d with the strip (slot at y=%d)\n", static_cast<int>(x),
                    static_cast<int>(y));
        sharesAColumn = true;
        break;
      }
  CHECK(!sharesAColumn);
  // The other direction: nothing that moves the marker can also lock.
  bool oneTapDoesBoth = false;
  for (int16_t x = 0; x < w && !oneTapDoesBoth; ++x)
    for (int16_t y = 0; y < h; y = static_cast<int16_t>(y + 3)) {
      if (wavelengthui::dialSlotAt(w, h, x, y) == 0) continue;
      if (dial.tap(x, y).action != wavelengthui::ActionLock) continue;
      std::printf("  a tap at (%d,%d) both moves the marker and locks it\n", static_cast<int>(x), static_cast<int>(y));
      oneTapDoesBoth = true;
      break;
    }
  CHECK(!oneTapDoesBoth);

  // 4. AND THERE IS DEAD PAPER BETWEEN THEM, not merely a column boundary: the
  // strip's live region has to stop well above the button, or an overshoot that
  // drifts right lands on it anyway.
  int16_t lowestLive = 0;
  for (int16_t y = 0; y < h; ++y)
    for (int16_t x = 0; x < w; ++x)
      if (wavelengthui::dialSlotAt(w, h, x, y) != 0 && y > lowestLive) lowestLive = y;
  if (lockBar.y - lowestLive < 32)
    std::printf("  only %dpx of paper between the strip and the lock button\n",
                static_cast<int>(lockBar.y - lowestLive));
  CHECK(lockBar.y - lowestLive >= 32);

  // 5. NEITHER BOTTOM CORNER. Stronger than testWavelengthTheFourThatWereDropped
  // asks for, which is the point: that test set the floor at the old 64px inset
  // and the button no longer needs to be anywhere near the left one.
  CHECK(lockBar.x > toybox::kMargin + 64);
  CHECK(lockBar.x + lockBar.width <= w - toybox::kMargin - 64);

  // 6. THE REVEAL PUTS NOTHING WHERE THE LOCK WAS. testWavelengthTheFourThatWereDropped
  // checks this against the FILLS, which catches a button drawn there; this
  // checks the routing table, which is the thing that actually fires. The rule
  // is about the rect's MEANING changing across the transition, so separating
  // the coordinates is the only defence -- the touch table is live before the
  // panel has painted, so "the action is harmless" is not one.
  Rendered reveal;
  {
    const fui::DeviceContext ctx = device();
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(reveal.target, ctx, noInput, reveal.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    wavelengthui::RevealModel m;
    m.spectrum = wavelengthui::Spectrum{"HOT", "COLD"};
    m.guess = 13;
    m.target = 10;
    wavelengthui::renderReveal(screen, m);
  }
  bool revealAnswersUnderTheLock = false;
  for (int16_t x = lockBar.x; x < lockBar.x + lockBar.width && !revealAnswersUnderTheLock;
       x = static_cast<int16_t>(x + 2))
    for (int16_t y = lockBar.y; y < lockBar.y + lockBar.height; y = static_cast<int16_t>(y + 2)) {
      const fui::ActionId landed = reveal.tap(x, y).action;
      if (landed == 0) continue;
      std::printf("  the reveal answers action %d at (%d,%d), inside the lock button's rect\n",
                  static_cast<int>(landed), static_cast<int>(x), static_cast<int>(y));
      revealAnswersUnderTheLock = true;
      break;
    }
  CHECK(!revealAnswersUnderTheLock);
  // And the reverse: the reveal's own control must not sit over anything that
  // locks, or a double tap on NEXT ROUND would commit the next round's guess.
  bool sharedPixel = false;
  for (int16_t x = 0; x < w && !sharedPixel; x = static_cast<int16_t>(x + 2))
    for (int16_t y = 0; y < h; y = static_cast<int16_t>(y + 2)) {
      if (reveal.tap(x, y).action != wavelengthui::ActionNextRound) continue;
      if (dial.tap(x, y).action != wavelengthui::ActionLock) continue;
      std::printf("  NEXT ROUND and LOCK IT IN share the pixel (%d,%d)\n", static_cast<int>(x), static_cast<int>(y));
      sharedPixel = true;
      break;
    }
  CHECK(!sharedPixel);

  CHECK(!dial.interactions.overflowed());
}

void testWavelengthEverySlotIsTappable() {
  const int16_t w = 480;
  const int16_t h = 800;
  bool seen[wavelength::kSlots + 1] = {};
  for (int16_t y = 0; y < h; ++y) {
    const int slot = wavelengthui::dialSlotAt(w, h, 140, y);
    if (slot >= 1 && slot <= wavelength::kSlots) seen[slot] = true;
  }
  for (int i = 1; i <= wavelength::kSlots; ++i) {
    if (!seen[i]) std::printf("  slot %d cannot be tapped\n", i);
    CHECK(seen[i]);
  }

  // One slot of overshoot at either end clamps to that end rather than being
  // ignored. Beyond that it is off the board and must stay inert.
  bool sawTop = false;
  bool sawBottom = false;
  bool clampedFarAway = false;
  for (int16_t y = 0; y < h; ++y) {
    const int slot = wavelengthui::dialSlotAt(w, h, 140, y);
    if (slot == wavelength::kSlots) sawTop = true;
    if (slot == 1) sawBottom = true;
  }
  CHECK(sawTop);
  CHECK(sawBottom);
  if (wavelengthui::dialSlotAt(w, h, 140, 0) != 0) clampedFarAway = true;
  if (wavelengthui::dialSlotAt(w, h, 140, static_cast<int16_t>(h - 1)) != 0) clampedFarAway = true;
  if (clampedFarAway) std::printf("  a tap far off the board still moves the mark\n");
  CHECK(!clampedFarAway);

  // And the other half: the instruction column is not part of the board.
  for (int16_t y = 0; y < h; ++y) {
    if (wavelengthui::dialSlotAt(w, h, 300, y) != 0) {
      std::printf("  tapping the instruction column at y=%d moves the mark\n", static_cast<int>(y));
      CHECK(false);
      return;
    }
  }
}

void testFitLinesCutsAnUnbreakableTokenRatherThanVanishing() {
  Rendered out;
  const fui::TextStyle style = toybox::themeTokens().bodyText;
  const std::string fitted = toybox::fitLines(out.target, "mario@averylongdomainnameindeed.example.com", 80, 1, style);
  CHECK(fitted.size() > 3);
  CHECK(fitted.rfind("...") == fitted.size() - 3);
  CHECK(fitted.compare(0, 5, "mario") == 0);
  // And it still fits, which is the whole point of cutting it.
  CHECK(out.target.measureText(style.font, fitted.c_str(), style).width <= 80);

  // A box too narrow for even one character plus the mark gives back nothing
  // rather than a bare ellipsis, so a caller drawing it shows an empty row
  // instead of a row that looks like it lost its content.
  CHECK(toybox::fitLines(out.target, "mario@example.com", 4, 1, style).empty());

  // The ordinary case is untouched: a sentence wide enough for several words
  // still breaks between them and never mid-word. Width chosen to hold more
  // than one word, or this would assert nothing.
  const std::string sentence = toybox::fitLines(out.target, "one two three four five six seven", 240, 1, style);
  CHECK(sentence.find(' ') != std::string::npos);
  CHECK(sentence.find("...") != std::string::npos);
  // The cut lands on a boundary: the character before the mark is not a
  // fragment of a word that continues.
  const std::string kept = sentence.substr(0, sentence.size() - 3);
  CHECK(std::string("one two three four five six seven").compare(0, kept.size(), kept) == 0);
}

// --- trivia ------------------------------------------------------------------

// Every option must register its OWN index. Frame::hit's value parameter
// defaults to 0, so all four boxes reported option 1: solo scoring was decided
// by whether the answer happened to land in the top slot, and a cold tester
// measured 3/12 across twelve questions, which is chance. It shipped in v1.12.0.
//
// Nothing caught it because nothing in this repo had ever tapped a solo option
// -- shoot-trivia.sh taps QUIZMASTER and REVEAL, and no host suite compiled
// these screens at all until now. Taps are routed against the table the paint
// produced, so this fails if the index is dropped again.
void testTriviaOptionsCarryTheirIndex() {
  triviaui::ChoiceModel model;
  model.clue = "Which one?";
  static const char* kLabels[trivia::kOptions] = {"ALPHA", "BRAVO", "CHARLIE", "DELTA"};
  for (int i = 0; i < trivia::kOptions; ++i) model.option[i] = kLabels[i];
  model.correct = 2;

  Rendered out;
  buildChoice(out, model);

  for (int i = 0; i < trivia::kOptions; ++i) {
    const FakeTarget::TextRun* run = out.target.find(kLabels[i]);
    CHECK(run != nullptr);
    if (run == nullptr) continue;
    const fui::ActionEvent event = out.tap(run->rect.x + run->rect.width / 2, run->rect.y + run->rect.height / 2);
    CHECK(event.action == triviaui::ActionOption);
    CHECK(event.value == i);
  }
}

// The way out, in both states and in the SAME place. Solo had no exit at all:
// no footer action before an answer, no header target, and the app is
// touch-only, so Back did nothing and only the HOME key escaped -- which also
// meant there was no way to finish deliberately and see a score.
// With no question at the chosen difficulty the clue carries the message and
// there are no options -- so no option boxes, and nothing tappable that would
// score a question that is not there. Found by looking at a render, not by a
// suite: four empty boxes draw exactly like four real ones.
void testTriviaDrawsNoOptionsWithoutAQuestion() {
  triviaui::ChoiceModel model;
  model.clue = "No multiple-choice question available at this difficulty.";
  // option[] left null, which is what the activity passes in this state.

  Rendered out;
  buildChoice(out, model);

  CHECK(out.target.drew("No multiple-choice question available at this difficulty."));
  // No question means no difficulty meter. Five pips beside that message
  // described a question that was not there, filled from a default rather than
  // from anything the player had set.
  CHECK(!out.target.drew("DIFFICULTY"));
  // The way out is still offered; it is the only control that should exist here.
  CHECK(out.target.drew("END"));

  // Nothing in the option band answers a tap. The boxes sat above the footer,
  // so probe the band rather than one point.
  for (int y = 430; y <= 700; y += 30) {
    const fui::ActionEvent event = out.tap(240, y);
    CHECK(event.action != triviaui::ActionOption);
  }
}

void testTriviaAlwaysOffersAWayOut() {
  triviaui::ChoiceModel model;
  model.clue = "Which one?";
  static const char* kLabels[trivia::kOptions] = {"ALPHA", "BRAVO", "CHARLIE", "DELTA"};
  for (int i = 0; i < trivia::kOptions; ++i) model.option[i] = kLabels[i];
  model.correct = 2;

  fui::Rect unanswered{};
  {
    Rendered out;
    buildChoice(out, model);
    CHECK(out.target.drew("END"));
    CHECK(!out.target.drew("NEXT"));  // nothing to advance to yet
    const FakeTarget::TextRun* end = out.target.find("END");
    CHECK(end != nullptr);
    if (end != nullptr) {
      unanswered = end->rect;
      const fui::ActionEvent event = out.tap(end->rect.x + end->rect.width / 2, end->rect.y + end->rect.height / 2);
      CHECK(event.action == triviaui::ActionQuit);
    }
  }

  model.chosen = 0;
  {
    Rendered out;
    buildChoice(out, model);
    CHECK(out.target.drew("END"));
    CHECK(out.target.drew("NEXT"));
    const FakeTarget::TextRun* end = out.target.find("END");
    CHECK(end != nullptr);
    if (end != nullptr) {
      // Same place with NEXT beside it. A way out that moves under the finger
      // when the question is answered would be its own bug.
      CHECK(end->rect.x == unanswered.x);
      CHECK(end->rect.y == unanswered.y);
      const fui::ActionEvent event = out.tap(end->rect.x + end->rect.width / 2, end->rect.y + end->rect.height / 2);
      CHECK(event.action == triviaui::ActionQuit);
    }
  }
}

// --- trivia settings (card #311) ---------------------------------------------
//
// The US-centric toggle shipped in v1.12.29 as a row in the DEVICE's Settings >
// System list, beside sleep timeout and Developer Mode, and only TriviaActivity
// ever read it. CrossPoint owns the reader, the keyboard and the system; a
// CrossPlay app's own options belong inside that app. host-tests/appsettings
// guards the settings list; these guard the screen it moved to.

// Both rows draw, and the toggle says which way it is set IN WORDS. Chess and
// toybattle both spell a boolean as ON or OFF rather than drawing the SDK's
// switch glyph: at arm's length on e-ink a knob's position is a guess and a
// word is not.
void testTriviaSettingsShowsTheToggleAndItsState() {
  triviaui::SettingsModel model;
  model.usCentric = false;

  {
    Rendered out;
    buildTriviaSettings(out, model);
    CHECK(out.target.drew("US QUESTIONS"));
    CHECK(out.target.drew("OFF"));
    // The VALUE column says one thing. drew() is exact string equality, so this
    // is about the value cell, not the screen: the subtitle legitimately starts
    // with the word OFF in both states, and asserting no substring "ON"
    // anywhere would fail on "WOULD KNOW".
    CHECK(!out.target.drew("ON"));
    CHECK(out.target.drew("BACK TO MENU"));
    // DIFFICULTY is a per-session mood and stays on the front door; this
    // screen is for the app's persistent preference. Carrying it here as well
    // would be a second place to set one thing.
    CHECK(!out.target.drew("DIFFICULTY"));
  }

  model.usCentric = true;
  {
    Rendered out;
    buildTriviaSettings(out, model);
    CHECK(out.target.drew("ON"));
    CHECK(!out.target.drew("OFF"));
  }
}

// Each row answers for ITSELF. Frame::hit's value parameter defaults to 0, so a
// row that forgets it reports as the first one -- which is exactly how solo's
// four options all scored as option 1 in v1.12.0. A settings list has the same
// failure mode and it is quieter: tapping US QUESTIONS would cycle DIFFICULTY.
void testTriviaSettingsRowsCarryTheirIndex() {
  triviaui::SettingsModel model;
  Rendered out;
  buildTriviaSettings(out, model);

  const FakeTarget::TextRun* run = out.target.find("US QUESTIONS");
  CHECK(run != nullptr);
  if (run != nullptr) {
    const fui::ActionEvent event = out.tap(run->rect.x + run->rect.width / 2, run->rect.y + run->rect.height / 2);
    CHECK(event.action == triviaui::ActionSettingsRow);
    CHECK(event.value == static_cast<int>(triviaui::SettingRow::UsCentric));
  }

  // And the way out is a different action, not a third row.
  const FakeTarget::TextRun* back = out.target.find("BACK TO MENU");
  CHECK(back != nullptr);
  if (back != nullptr) {
    const fui::ActionEvent event = out.tap(back->rect.x + back->rect.width / 2, back->rect.y + back->rect.height / 2);
    CHECK(event.action == triviaui::ActionCloseSettings);
  }
}

// The front door gained a row without either of the two below it moving to the
// wrong action. The activity used to route "0, 1, or anything else", where
// anything else cycled the difficulty -- so the SETTINGS row added beside
// DIFFICULTY would silently have been a second difficulty control. Each row
// must report its OWN MenuRow, and DIFFICULTY must still be here: it is a
// per-session mood, not a preference, and burying it taxes the common path.
void testTriviaMenuRowsCarryTheirOwnAction() {
  triviaui::MenuModel model;
  model.difficulty = 0;
  model.packCount = 50000;
  model.seenCount = 12;

  Rendered out;
  buildTriviaMenu(out, model);

  struct Case {
    const char* label;
    triviaui::MenuRow row;
  };
  const Case cases[] = {
      {"QUIZMASTER", triviaui::MenuRow::Quizmaster},
      {"SOLO", triviaui::MenuRow::Solo},
      {"DIFFICULTY", triviaui::MenuRow::Difficulty},
      {"SETTINGS", triviaui::MenuRow::Settings},
  };
  for (const Case& c : cases) {
    const FakeTarget::TextRun* run = out.target.find(c.label);
    CHECK(run != nullptr);
    if (run == nullptr) continue;
    const fui::ActionEvent event = out.tap(run->rect.x + run->rect.width / 2, run->rect.y + run->rect.height / 2);
    CHECK(event.action == triviaui::ActionMenuRow);
    CHECK(event.value == static_cast<int>(c.row));
  }

  // The difficulty VALUE is on the front door too, not just its label -- the
  // whole point of leaving it here is that it reads without opening anything.
  CHECK(out.target.drew("Any difficulty"));
}

// --- the header band under the bezel ---------------------------------------
//
// Every other test in this file builds against device(), whose safeArea is
// empty -- which pins the same geometry with and without the glass BY
// CONSTRUCTION, and is exactly why nothing here could see this. The X4 Pro's
// bezel covers the panel's top ten rows and one column each side
// (docs/bezel-insets.md), and a band that starts painting below them leaves
// paper where the eye expects ink. Head-on that strip is under the glass and
// invisible; from below, the glass sits above the panel and the eye sees past
// its edge, so a white line appears over every black header in the fork. Mario
// reported it off-axis on APPS and GAMES; it was on every toybox band in the
// fork -- 41 call sites across 27 files.

// The X4 Pro's frame WITH its measured insets. Only a context that has them can
// fail the checks below.
fui::DeviceContext bezelDevice() {
  fui::DeviceContext ctx = device();
  ctx.safeArea = fui::Insets{10, 1, 0, 1};
  return ctx;
}

bool blackPaintCovers(const FakeTarget& target, const int16_t x, const int16_t y) {
  for (size_t i = 0; i < target.fills.size() && i < target.fillPaints.size(); ++i) {
    const fui::Paint& paint = target.fillPaints[i];
    if (paint.kind == fui::PaintKind::Solid && paint.color == fui::Color::Black && target.fills[i].contains(x, y)) {
      return true;
    }
  }
  return false;
}

// No paper anywhere in the covered rows, across the full panel width. Asserted
// per pixel row rather than as one rect: the band is assembled from more than
// one fill, and what matters is the union leaving no gap.
void checkBandReachesThePanelTop(const FakeTarget& target, const char* what) {
  const fui::DeviceContext ctx = bezelDevice();
  bool covered = true;
  for (int16_t y = 0; y < ctx.safeArea.top; ++y) {
    for (const int16_t x :
         {static_cast<int16_t>(0), static_cast<int16_t>(ctx.width / 2), static_cast<int16_t>(ctx.width - 1)}) {
      if (!blackPaintCovers(target, x, y)) covered = false;
    }
  }
  check(covered, what, __LINE__);
}

// The other two sides. A band taken off the safe rect was inset on THREE edges,
// and a check that only reads the covered rows calls half of that fixed: the
// white columns down the sides are the same defect seen from the side of the
// device rather than from below. Sampled just under the covered rows, where the
// band is certainly still band whatever height the chrome gave it.
void checkBandReachesThePanelSides(const FakeTarget& target, const char* what) {
  const fui::DeviceContext ctx = bezelDevice();
  const int16_t y = static_cast<int16_t>(ctx.safeArea.top + 1);
  const bool covered =
      blackPaintCovers(target, 0, y) && blackPaintCovers(target, static_cast<int16_t>(ctx.width - 1), y);
  check(covered, what, __LINE__);
}

template <typename Model, void (*Build)(toybox::Screen&, const Model&)>
void renderWithBezel(Rendered& out, const Model& model) {
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, bezelDevice(), noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  Build(screen, model);
}

void testNoPaperAboveAnyHeaderBand() {
  // The shelf: absolute chrome, the band's bottom pinned at kHeaderHeight. This
  // is the screen Mario was looking at.
  {
    fui::ListItem items[2] = {};
    items[0].label = "CHESS";
    items[1].label = "BATTLESHIP";
    shelfui::MenuModel model;
    model.title = "GAMES";
    model.items = items;
    model.count = 2;
    Rendered out;
    renderWithBezel<shelfui::MenuModel, shelfui::buildMenu>(out, model);
    checkBandReachesThePanelTop(out.target, "shelf folder: band reaches the panel top");
    checkBandReachesThePanelSides(out.target, "shelf folder: band reaches the panel sides");
  }

  // The five game screens that took their band from the safe rect instead, so
  // it was inset on three sides: a white strip above it AND a white column down
  // each side. Their menus never were, which is what made the seam show up
  // between a game's own screens.
  {
    c4ui::BoardModel model;
    connectfour::start(model.game);
    model.open = connectfour::openColumns(model.game);
    Rendered out;
    renderWithBezel<c4ui::BoardModel, c4ui::buildBoard>(out, model);
    checkBandReachesThePanelTop(out.target, "connect four board: band reaches the panel top");
    checkBandReachesThePanelSides(out.target, "connect four board: band reaches the panel sides");
  }
  {
    checkui::BoardModel model;
    checkers::start(model.game);
    Rendered out;
    renderWithBezel<checkui::BoardModel, checkui::buildBoard>(out, model);
    checkBandReachesThePanelTop(out.target, "checkers board: band reaches the panel top");
    checkBandReachesThePanelSides(out.target, "checkers board: band reaches the panel sides");
  }
  {
    mineui::BoardModel model;
    Rendered out;
    renderWithBezel<mineui::BoardModel, mineui::buildBoard>(out, model);
    checkBandReachesThePanelTop(out.target, "minesweeper board: band reaches the panel top");
    checkBandReachesThePanelSides(out.target, "minesweeper board: band reaches the panel sides");
  }
  {
    knuckleui::BoardModel model;
    Rendered out;
    renderWithBezel<knuckleui::BoardModel, knuckleui::buildBoard>(out, model);
    checkBandReachesThePanelTop(out.target, "knucklebones board: band reaches the panel top");
    checkBandReachesThePanelSides(out.target, "knucklebones board: band reaches the panel sides");
  }
  {
    xkcdui::MenuModel model;
    Rendered out;
    renderWithBezel<xkcdui::MenuModel, xkcdui::buildMenu>(out, model);
    checkBandReachesThePanelTop(out.target, "xkcd menu: band reaches the panel top");
    checkBandReachesThePanelSides(out.target, "xkcd menu: band reaches the panel sides");
  }
}

// The other half of the split: paint bleeds under the glass, ink does not. A
// band filled to row 0 by a fix that also moved the title up there would pass
// the check above and be a worse bug than the one it closed.
void testTheHeaderTitleStaysOutOfTheCoveredRows() {
  fui::ListItem items[1] = {};
  items[0].label = "CHESS";
  shelfui::MenuModel model;
  model.title = "GAMES";
  model.items = items;
  model.count = 1;

  Rendered out;
  renderWithBezel<shelfui::MenuModel, shelfui::buildMenu>(out, model);
  const FakeTarget::TextRun* title = out.target.find("GAMES");
  CHECK(title != nullptr);
  if (title != nullptr) {
    // Centred in the VISIBLE part, not in the whole band: equal air above and
    // below, measured from the bezel's safe top rather than from row 0. Filling
    // the band to row 0 and centring the title over all of it passes every
    // coverage check above and drops the title's air into rows nobody can see,
    // which is the bug this fix could easily have introduced.
    const fui::Rect ink = inkBandOf(*title);
    const int above = ink.y - bezelDevice().safeArea.top;
    const int below = toybox::kHeaderHeight - ink.bottom();
    CHECK(above > 0);
    CHECK(above - below <= 1 && below - above <= 1);
  }
}

// And the third: the band's BOTTOM edge is what every layout below it is tuned
// against, so widening the paint upward must not move it. Under absolute chrome
// that edge is kHeaderHeight, with or without the glass.
// And the band is absolute WITHOUT the screen asking, which is the half that
// was missing. absoluteChrome() used to be an opt-in call placed before
// headerBand(), and screens forgot it the same way they forgot the rule:
// Yahtzee called it on its menu and not on its card, so the card's band began
// at the bezel's safe top and painted 85 rows where the menu painted 76. Two
// headers, two heights, in one game. This drives headerBand() directly on a
// bezelled frame with no absoluteChrome() call of its own, which is exactly
// what those screens did.
void testTheBandIsAbsoluteWithoutBeingAsked() {
  Rendered out;
  const fui::DeviceContext ctx = bezelDevice();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  fui::HeaderProps props;
  props.title = "TITLE";
  toybox::headerBand(screen, props);

  // The bezel must not push the band down. Both numbers matter: a band that
  // starts at the safe top AND keeps its height ends kHeaderHeight + 10 down
  // the panel, which is the 85px band Mario saw. Measured at the body's top,
  // which is the band plus the rule under it -- the whole chrome, because the
  // whole chrome is what a screen has to clear.
  CHECK(screen.body().y == toybox::kChromeHeight);

  bool paintedFromRowZero = false;
  for (size_t i = 0; i < out.target.fills.size(); ++i) {
    const fui::Rect& r = out.target.fills[i];
    if (r.y == 0 && r.height == toybox::kHeaderHeight && r.width == ctx.screen().width) paintedFromRowZero = true;
  }
  CHECK(paintedFromRowZero);

  // And the rule tracks it, rather than sitting 10px lower on this screen than
  // on its sibling.
  bool ruled = false;
  for (size_t i = 0; i < out.target.fills.size(); ++i) {
    const fui::Rect& r = out.target.fills[i];
    if (r.y == toybox::kHeaderHeight + toybox::kBandRuleGap && r.height == toybox::kRule) ruled = true;
  }
  CHECK(ruled);
}

void testTheHeaderBandBottomIgnoresTheBezel() {
  fui::ListItem items[1] = {};
  items[0].label = "CHESS";
  shelfui::MenuModel model;
  model.title = "GAMES";
  model.items = items;
  model.count = 1;

  Rendered bare;
  {
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(bare.target, device(), noInput, bare.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    shelfui::buildMenu(screen, model);
  }
  Rendered glassed;
  renderWithBezel<shelfui::MenuModel, shelfui::buildMenu>(glassed, model);

  const FakeTarget::TextRun* bare0 = bare.target.find("CHESS");
  const FakeTarget::TextRun* glassed0 = glassed.target.find("CHESS");
  CHECK(bare0 != nullptr);
  CHECK(glassed0 != nullptr);
  if (bare0 != nullptr && glassed0 != nullptr) {
    CHECK(bare0->rect.y == glassed0->rect.y);
  }
}

// --- the BODY under the bezel -----------------------------------------------
//
// The band absorbs the glass. The body must not absorb it a second time.
//
// toybox::kHeaderHeight, kChromeHeight and kBodyTop are ABSOLUTE panel rows:
// headerBand() calls absoluteChrome() before it takes the band, so the band
// paints from row 0 and its bottom edge lands at kHeaderHeight whatever the
// bezel hides -- testTheBandIsAbsoluteWithoutBeingAsked above pins exactly
// that. The ten covered rows are therefore already inside the band's paint,
// and a screen that adds safeArea.top to a chrome-derived top pushes its body
// ten pixels below every other app's and buys nothing.
//
// xkcd and Wallpapers did, for as long as both apps had existed, and the
// comment above each constant claimed it lined up with the shelf. NOTHING
// here could see it: every other test in this file builds against device(),
// whose safeArea is empty, and twice nothing is nothing. That absent coverage
// is the defect card 358 was really about, so the checks come in two parts:
// the alignment (all four apps on one row) and the rule that keeps it (the
// glass may not move a body top), the second of which a screen written
// tomorrow cannot pass by accident.

// Every row a screen's own content occupies: the y of everything drawn at or
// below kChromeHeight, which is where headerBand()'s ownership ends.
//
// The WHOLE list, sorted, not just the topmost. Comparing only the first row
// would pass a screen whose first element is absolute and whose later ones add
// safe.y -- and half a screen compensating is exactly the shape this fork keeps
// shipping (see the two-input-paths notes). Sorted rather than positional
// because draw order is not layout order.
//
// Rects rather than ink bands on purpose. toybox::inkCentred() expands a text
// rect around its cut, so a recorded rect can start above the band it was laid
// into -- xkcd's menu headline draws at y=102 for a band at 112. That expansion
// is identical in both contexts, so it cancels in a comparison and would only
// mislead an absolute assertion. The absolute row is asserted from the exported
// geometry instead, in testEveryAppsBodyStartsOnTheSameRow.
std::vector<int> bodyRows(const FakeTarget& target) {
  std::vector<int> rows;
  for (const FakeTarget::TextRun& run : target.texts) {
    if (run.rect.y >= toybox::kChromeHeight) rows.push_back(run.rect.y);
  }
  for (const fui::Rect& r : target.fills) {
    if (r.y >= toybox::kChromeHeight) rows.push_back(r.y);
  }
  for (const FakeTarget::Stroke& st : target.strokes) {
    if (st.rect.y >= toybox::kChromeHeight) rows.push_back(st.rect.y);
  }
  for (const FakeTarget::Blit& b : target.blits) {
    if (b.rect.y >= toybox::kChromeHeight) rows.push_back(b.rect.y);
  }
  std::sort(rows.begin(), rows.end());
  return rows;
}

template <typename Model, void (*Build)(toybox::Screen&, const Model&)>
void render(Rendered& out, const Model& model) {
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, device(), noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  Build(screen, model);
}

// The rule: rendered twice, once on a bare frame and once behind the glass,
// every body row lands in the same place. Nothing about the app's own gutter is
// assumed, which is what lets a screen nobody has written yet be added here in
// two lines.
//
// The emptiness check is not ceremony. Comparing two renders that drew NOTHING
// below the chrome compares two empty lists and passes, so a model that fails
// to produce a body -- a wrong fixture, a builder that early-returns -- would
// report this rule as satisfied. That is the failure mode a guard has when its
// subject is absent, and it is the one this suite has been bitten by before.
template <typename Model, void (*Build)(toybox::Screen&, const Model&)>
void checkTheGlassDoesNotMoveTheBody(const Model& model, const char* what) {
  Rendered bare;
  render<Model, Build>(bare, model);
  Rendered glassed;
  renderWithBezel<Model, Build>(glassed, model);
  const std::vector<int> bareRows = bodyRows(bare.target);
  const std::vector<int> glassedRows = bodyRows(glassed.target);
  check(!bareRows.empty(), what, __LINE__);
  check(bareRows == glassedRows, what, __LINE__);
}

void testTheGlassNeverMovesABodyTop() {
  fui::ListItem rows[3] = {};
  rows[0].label = "First";
  rows[1].label = "Second";
  rows[2].label = "Third";

  {
    shelfui::MenuModel model;
    model.title = "GAMES";
    model.items = rows;
    model.count = 3;
    checkTheGlassDoesNotMoveTheBody<shelfui::MenuModel, shelfui::buildMenu>(
        model, "shelf folder: the glass does not move the body");
  }
  {
    hnui::ListModel model;
    model.items = rows;
    model.count = 3;
    checkTheGlassDoesNotMoveTheBody<hnui::ListModel, hnui::buildList>(
        model, "hacker news list: the glass does not move the body");
  }
  {
    xkcdui::ListModel model;
    model.items = rows;
    model.count = 3;
    checkTheGlassDoesNotMoveTheBody<xkcdui::ListModel, xkcdui::buildList>(
        model, "xkcd list: the glass does not move the body");
  }
  {
    // The front door, whose headline is the one run inkCentred() expands.
    xkcdui::MenuModel model;
    checkTheGlassDoesNotMoveTheBody<xkcdui::MenuModel, xkcdui::buildMenu>(
        model, "xkcd menu: the glass does not move the body");
  }
  {
    xkcdui::NumberModel model;
    model.typed = "12";
    model.firstNum = 1;
    model.maxNum = 3281;
    checkTheGlassDoesNotMoveTheBody<xkcdui::NumberModel, xkcdui::buildNumber>(
        model, "xkcd number pad: the glass does not move the body");
  }
  {
    wallpapersui::GridChromeModel model;
    model.title = "WALLPAPERS";
    model.warning = "Card is nearly full";
    checkTheGlassDoesNotMoveTheBody<wallpapersui::GridChromeModel, wallpapersui::buildGridChrome>(
        model, "wallpapers grid: the glass does not move the body");
  }
  // Card 365's two screens, added to card 358's guard rather than left outside
  // it. The grid above was the only wallpapers screen listed, and these two
  // reach the panel by a different route (a hold, not a tap), so a clean run of
  // the list above said nothing at all about them -- which is exactly how the
  // ten-pixel drop survived in this app while twenty others were right.
  {
    wallpapersui::SheetModel model;
    model.name = "Holiday In Lisbon";
    checkTheGlassDoesNotMoveTheBody<wallpapersui::SheetModel, wallpapersui::buildSheet>(
        model, "wallpapers hold sheet: the glass does not move the body");
  }
  {
    wallpapersui::ConfirmModel model;
    model.name = "Holiday In Lisbon";
    model.consequence = "Your own wallpaper. The card holds the only copy, so this cannot be undone.";
    checkTheGlassDoesNotMoveTheBody<wallpapersui::ConfirmModel, wallpapersui::buildConfirm>(
        model, "wallpapers delete confirm: the glass does not move the body");
  }
}

// Moving a body top moves everything under it, and this fork has already
// shipped a box nudged to satisfy one rule that landed on its neighbour. So:
// what did card 358 land on?
//
// Wallpapers is the screen that pays. Its grid is height-constrained between
// the hint strip and the page dots, so the fourteen pixels the fix gave back
// to the top come out of the THUMBNAILS, not off the bottom -- gridGeom()
// re-fits the cells into whatever height is left, which is also why a
// collision assertion here would be untestable: the cells shrink toward 1px
// rather than ever overlapping the dots. Verified by inflating kBodyTop by
// 300 and watching six other suites go red while a collision check stayed
// green.
//
// A floor on the cell is therefore the assertion that can actually fail. The
// measured size behind the glass is 150x249 after the fix, down from 154x256 --
// BOTH axes, because the cell is height-bound here and the width follows the
// aspect, so the thumbnails lost about 5.2% of their area.
//
// WHAT THIS DOES NOT CATCH, so nobody reads it as more than it is: the floor
// trips at roughly +28px of body top on height and +44px on width, so it would
// stay GREEN if this very bug were reintroduced -- a ten-pixel push leaves the
// cell at 145x241, comfortably inside it. It is a gross-degradation guard, not
// a guard on this card's defect; testTheGlassNeverMovesABodyTop and
// testEveryAppsBodyStartsOnTheSameRow are what catch that, exactly. Set from
// the measured size minus a little slack rather than tight against it, because
// a floor that trips on any legitimate re-tuning gets deleted rather than
// heeded.
void testTheWallpapersThumbnailsStayBigEnoughToRead() {
  for (const fui::DeviceContext& ctx : {device(), bezelDevice()}) {
    const wallpapersui::GridGeom g = wallpapersui::gridGeom(ctx);
    CHECK(g.cellW >= 140);
    CHECK(g.cellH >= 240);
    // And the first row still starts under the hint strip rather than in it.
    CHECK(wallpapersui::cellRect(g, 0).y >= toybox::kBodyTop + 30);
    // The bottom seam, for completeness: the last caption is above the dots.
    CHECK(wallpapersui::captionRect(g, g.perPage - 1).bottom() <= g.pageDotsY);
  }
}

// The two paths to a body top, pinned to each other.
//
// A screen holding a Screen& gets its body from headerBand()'s reservation
// plus insetContent(); a geometry function an Activity shares with its builder
// has no Screen and reaches for toybox::kBodyTop instead. Those are two
// expressions of one fact, and card 248 is the proof they drift: it moved the
// reservation from the band alone to band + gap + rule, and any kBodyTop
// written as its own sum of kHeaderHeight and three gutters would have kept the
// old number while every component-laid screen moved seven pixels down. Nothing
// would have gone red -- both paths are internally consistent, they just stop
// agreeing with each other.
//
// So kBodyTop is DERIVED (bodyTopBelow -> chromeBelow), and this asserts the
// derivation against what the component path actually produces. Change either
// side alone and this is what fails.
void testTheHandRolledBodyTopMatchesTheReservedOne() {
  for (const fui::DeviceContext& ctx : {device(), bezelDevice()}) {
    Rendered out;
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(out.target, ctx, noInput, out.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    fui::HeaderProps props;
    props.title = "TITLE";
    toybox::headerBand(screen, props);
    screen.insetContent(fui::Insets{toybox::kBodyGutter, toybox::kMargin, toybox::kMargin, toybox::kMargin});
    CHECK(screen.body().y == toybox::kBodyTop);
  }
  // And the derivation is the reservation's, not a second sum that happens to
  // agree today: kBodyTop must track a band height it was not written against.
  // 56 is Solitaire's landscape band (solitaireui::kHeaderBand), the one real
  // case where kHeaderHeight is not the band height.
  CHECK(toybox::bodyTopBelow(toybox::kHeaderHeight) == toybox::kBodyTop);
  CHECK(toybox::bodyTopBelow(56) == toybox::chromeBelow(56) + toybox::kBodyGutter);
  CHECK(toybox::bodyTopBelow(56) != toybox::kBodyTop);

  // A REAL screen, not just the synthetic chrome above. The assertions so far
  // drive headerBand() directly; this drives one of the ~41 app screens that
  // reach insetContent({kBodyGutter, ...}) through their own chrome() helper,
  // and reads where its first component-laid element actually landed.
  //
  // Without this the suite measures screen.body().y in exactly two places, both
  // against kHeaderHeight, and no app screen's component-laid body top is
  // measured anywhere -- so the two halves of the fork's layout could disagree
  // with nothing to say so. takeTop() returns a rect at content_.y and consumes
  // the gap AFTER it, so the first one is the body top exactly, and this run is
  // drawn from a raw rect with no inkCentred() expansion.
  for (const fui::DeviceContext& ctx : {device(), bezelDevice()}) {
    wallpapersui::EmptyModel empty;
    empty.title = "WALLPAPERS";
    empty.warning = nullptr;
    Rendered out;
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(out.target, ctx, noInput, out.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    wallpapersui::buildEmpty(screen, empty);
    const FakeTarget::TextRun* headline = out.target.find("NO WALLPAPERS");
    CHECK(headline != nullptr);
    if (headline != nullptr) CHECK(headline->rect.y == toybox::kBodyTop);
  }
}

// And the alignment itself, from the geometry the Activities share rather than
// from a render, so the number is the one the paging arithmetic uses too.
// Asserted BEHIND THE GLASS: on a bare frame these agreed all along, which is
// the whole reason the misalignment shipped.
void testEveryAppsBodyStartsOnTheSameRow() {
  const fui::DeviceContext glass = bezelDevice();
  CHECK(shelfui::listBand(glass, true, false).y == toybox::kBodyTop);
  CHECK(hnui::listBand(glass).y == toybox::kBodyTop);
  CHECK(xkcdui::listBand(glass).y == toybox::kBodyTop);

  // Wallpapers is deliberately NOT in the list above, and the reason is worth
  // stating because this test used to assert it was.
  //
  // Its hint strip was standing in for a body top this screen does not export.
  // That strip is CHROME -- one line about the grid, the twin of a subtitle --
  // and its body is the grid itself, which hangs a fixed distance lower and
  // never lined up with anybody's first row anyway. Pinning the strip to
  // kBodyTop spent the whole body gutter above the sentence and left a sixth
  // of it below, so it read as a caption stuck to the tiles. Mario reported
  // that three times.
  //
  // What actually has to hold is below: the strip is centred between the rule
  // and the grid, and the GRID has not moved, because on this screen every row
  // given to the top comes out of the thumbnails
  // (testTheWallpapersThumbnailsStayBigEnoughToRead).
  wallpapersui::GridChromeModel model;
  model.title = "WALLPAPERS";
  model.warning = "Card is nearly full";
  Rendered out;
  renderWithBezel<wallpapersui::GridChromeModel, wallpapersui::buildGridChrome>(out, model);
  const FakeTarget::TextRun* hint = out.target.find("Card is nearly full");
  CHECK(hint != nullptr);
  if (hint != nullptr) {
    const wallpapersui::GridGeom g = wallpapersui::gridGeom(bezelDevice());
    const int16_t ruleBottom = toybox::kChromeHeight;
    const int16_t above = static_cast<int16_t>(hint->rect.y - ruleBottom);
    const int16_t below = static_cast<int16_t>(g.originY - hint->rect.bottom());
    // Within the strip's own slack: the box is centred, and where the ink sits
    // inside it belongs to the cut's line box, not to this layout.
    const int16_t skew = static_cast<int16_t>(above > below ? above - below : below - above);
    CHECK(skew <= 4);
    // And the strip sits BELOW the rule with room, never under the band.
    CHECK(above > 0);
  }
}

// The ink rule again, for the labels apps draw on the band THEMSELVES.
//
// The header component centres each run on its own line box, so an app whose
// right label uses a different cut from the title draws it by hand -- and then
// owns the centring headerBand() would have done. Boxed over the whole band it
// centres partly in rows the bezel covers and sits above the title beside it,
// which is the same bug as the white strip wearing the other face: paint that
// stops at the safe top, ink that starts at the panel top.
void testAHandDrawnRightLabelSitsOnTheTitlesLine() {
  triviaui::QuestionModel model;
  model.clue = "WHAT IS THE CAPITAL OF PERU";
  model.difficulty = 3;

  Rendered out;
  renderWithBezel<triviaui::QuestionModel, triviaui::buildQuestion>(out, model);
  const FakeTarget::TextRun* title = out.target.find("TRIVIA");
  const FakeTarget::TextRun* label = out.target.find("QUESTION");
  CHECK(title != nullptr);
  CHECK(label != nullptr);
  if (title != nullptr && label != nullptr) {
    // Their ink centres agree. Not their rects: the two runs use different cuts
    // on purpose, and it is the ink the eye lines up, which is the whole reason
    // the label is drawn by hand rather than handed to HeaderProps.
    const fui::Rect titleInk = inkBandOf(*title);
    const fui::Rect labelInk = inkBandOf(*label);
    const int titleMid = titleInk.y + titleInk.height / 2;
    const int labelMid = labelInk.y + labelInk.height / 2;
    CHECK(titleMid - labelMid <= 2 && labelMid - titleMid <= 2);
  }
}

// ---------------------------------------------------------------------------
// Picross. A grid too big for the interaction buffer (a 10x10 is a hundred
// cells against twenty-four slots), hit-tested through its Layout, plus a mode
// capsule and a picker that must not spoil an unsolved picture.
// ---------------------------------------------------------------------------

void buildPicrossBoard(Rendered& out, const picrossui::BoardModel& model, picrossui::Layout& layout) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  picrossui::buildBoard(screen, model, layout);
}

void buildPicrossMenu(Rendered& out, const picrossui::MenuModel& model, picrossui::PickerLayout& layout) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  picrossui::buildMenu(screen, model, layout);
}

void buildPicrossWin(Rendered& out, const picrossui::WinModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  picrossui::buildWin(screen, model);
}

// A mid-game board: two correct fills, one locked mistake, one annotation.
picross::Board picrossMidGame() {
  picross::Board board;
  board.load(0);
  int filled = 0;
  for (int r = 0; r < board.size() && filled < 2; ++r)
    for (int c = 0; c < board.size() && filled < 2; ++c)
      if (board.solid(r, c)) {
        board.fill(r, c);
        ++filled;
      }
  for (int r = 0; r < board.size(); ++r)
    for (int c = 0; c < board.size(); ++c)
      if (!board.solid(r, c)) {
        board.fill(r, c);
        goto marked;
      }  // one wrong fill -> mistake
marked:
  for (int r = 0; r < board.size(); ++r)
    for (int c = 0; c < board.size(); ++c)
      if (!board.solid(r, c) && board.cell(r, c) == picross::Cell::Blank) {
        board.mark(r, c);
        return board;
      }
  return board;
}

// Where a cell of the drawn board is.
fui::Rect picrossCellRect(const picrossui::Layout& layout, const int row, const int col) {
  return fui::makeRect(static_cast<int16_t>(layout.board.x + col * layout.cell),
                       static_cast<int16_t>(layout.board.y + row * layout.cell), layout.cell, layout.cell);
}

// Was any solid fill painted over the middle of this cell? The grid paints the
// whole board white first, so "a fill somewhere near" is not the question --
// the question is whether a BLACK fill covers the cell's centre, which is what
// a filled picture cell is and what a mistake used to be.
bool picrossCellIsInked(const Rendered& out, const fui::Rect& cell) {
  const int cx = cell.x + cell.width / 2;
  const int cy = cell.y + cell.height / 2;
  for (std::size_t i = 0; i < out.target.fills.size(); ++i) {
    const fui::Rect& r = out.target.fills[i];
    if (out.target.fillPaints[i].color != fui::Color::Black) continue;
    if (cx >= r.x && cx < r.right() && cy >= r.y && cy < r.bottom()) return true;
  }
  return false;
}

// The line segments whose midpoint lands in this cell.
std::vector<FakeTarget::Segment> picrossMarksIn(const Rendered& out, const fui::Rect& cell) {
  std::vector<FakeTarget::Segment> found;
  for (const FakeTarget::Segment& seg : out.target.lines) {
    const int mx = (seg.a.x + seg.b.x) / 2;
    const int my = (seg.a.y + seg.b.y) / 2;
    if (mx >= cell.x && mx < cell.right() && my >= cell.y && my < cell.bottom()) found.push_back(seg);
  }
  return found;
}

bool allDigits(const std::string& s) {
  if (s.empty()) return false;
  for (const char ch : s)
    if (ch < '0' || ch > '9') return false;
  return true;
}

// The whole grid is one target, so every one of a hundred cells does not land in
// a twenty-four slot buffer. The direct assertion is that a full-panel sweep
// reaches only the handful of real controls, and the grid through its Layout.
void testPicrossBoardSpendsFewInteractions() {
  picross::Board board = picrossMidGame();
  Rendered out;
  picrossui::BoardModel model;
  model.board = &board;
  model.mode = picrossui::ModeFill;
  model.solvedCount = 0;
  model.total = picross::kPuzzleCount;
  picrossui::Layout layout;
  buildPicrossBoard(out, model, layout);

  std::vector<int> actions;
  bool sawFill = false, sawMark = false, sawRestart = false, sawPuzzles = false, sawBoard = false;
  for (int y = 2; y < 800; y += 7) {
    for (int x = 2; x < 480; x += 7) {
      const fui::ActionEvent e = out.tap(x, y);
      if (e.action == fui::NO_ACTION) continue;
      bool seen = false;
      for (const int a : actions) seen = seen || a == static_cast<int>(e.action);
      if (!seen) actions.push_back(static_cast<int>(e.action));
      if (e.action == picrossui::ActionBoard) sawBoard = true;
      if (e.action == picrossui::ActionMode && e.value == picrossui::ModeFill) sawFill = true;
      if (e.action == picrossui::ActionMode && e.value == picrossui::ModeMark) sawMark = true;
      if (e.action == picrossui::ActionButton && e.value == picrossui::ButtonRestart) sawRestart = true;
      if (e.action == picrossui::ActionButton && e.value == picrossui::ButtonPuzzles) sawPuzzles = true;
    }
  }
  // Only the real controls answer, and the grid is one of them (not a hundred).
  CHECK(actions.size() <= 4);
  CHECK(sawBoard);
  CHECK(sawFill && sawMark);  // both halves of the mode capsule report their mode
  CHECK(sawRestart && sawPuzzles);
}

// The pair has to be an exact inverse over the board it actually drew: a rect the
// hit test misses is a dead cell, and a point it claims outside a cell's rect is
// a tap that lands where the finger did not.
void testPicrossGridHitTestIsExactInverse() {
  picross::Board board = picrossMidGame();
  Rendered out;
  picrossui::BoardModel model;
  model.board = &board;
  picrossui::Layout layout;
  buildPicrossBoard(out, model, layout);

  const int n = layout.size;
  bool everyPixelMapsHome = true;
  bool everyClaimIsInsideItsRect = true;
  for (int r = 0; r < n; ++r) {
    for (int c = 0; c < n; ++c) {
      const fui::Rect box =
          fui::makeRect(static_cast<int16_t>(layout.board.x + c * layout.cell),
                        static_cast<int16_t>(layout.board.y + r * layout.cell), layout.cell, layout.cell);
      for (int y = box.y; y < box.bottom(); ++y) {
        for (int x = box.x; x < box.right(); ++x) {
          int gotR = -1, gotC = -1;
          if (!layout.cellAt(x, y, gotR, gotC) || gotR != r || gotC != c) everyPixelMapsHome = false;
        }
      }
    }
  }
  for (int y = layout.board.y; y < layout.board.bottom(); ++y) {
    for (int x = layout.board.x; x < layout.board.right(); ++x) {
      int gotR = -1, gotC = -1;
      if (!layout.cellAt(x, y, gotR, gotC)) continue;
      const fui::Rect box =
          fui::makeRect(static_cast<int16_t>(layout.board.x + gotC * layout.cell),
                        static_cast<int16_t>(layout.board.y + gotR * layout.cell), layout.cell, layout.cell);
      if (x < box.x || x >= box.right() || y < box.y || y >= box.bottom()) everyClaimIsInsideItsRect = false;
    }
  }
  CHECK(everyPixelMapsHome);
  CHECK(everyClaimIsInsideItsRect);

  // It claims nothing in the header band or the clue gutters.
  int rr = -1, cc = -1;
  CHECK(!layout.cellAt(240, 40, rr, cc));
  CHECK(!layout.cellAt(layout.board.x - 4, layout.board.y + 4, rr, cc));
}

// Every clue number is drawn -- the fittedtitle/fmtwidth lesson: a clue elided
// for want of gutter is a puzzle that cannot be solved. Count the digit-only
// runs and match the clue total the board must show.
void testPicrossDrawsEveryClue() {
  // Spread across the bank rather than one puzzle: the gutter is sized from the
  // BUSIEST clue line, so a puzzle with more runs than the one that was checked
  // is where a clue gets elided.
  for (const int idx : {0, picross::kPuzzleCount / 2, picross::kPuzzleCount - 1}) {
    picross::Board board;
    board.load(idx);
    Rendered out;
    picrossui::BoardModel model;
    model.board = &board;
    picrossui::Layout layout;
    buildPicrossBoard(out, model, layout);

    uint8_t buf[picross::kMaxSize];
    int expected = 0;
    for (int r = 0; r < board.size(); ++r) {
      const int k = board.rowClues(r, buf);
      expected += k == 0 ? 1 : k;
    }
    for (int c = 0; c < board.size(); ++c) {
      const int k = board.colClues(c, buf);
      expected += k == 0 ? 1 : k;
    }
    int drawn = 0;
    for (const FakeTarget::TextRun& run : out.target.texts)
      if (allDigits(run.text)) ++drawn;
    CHECK(drawn == expected);
  }
}

// --- Wallpapers -------------------------------------------------------------

void buildWallpapersChrome(Rendered& out, const wallpapersui::GridChromeModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  wallpapersui::buildGridChrome(screen, model);
}

void buildWallpapersEmpty(Rendered& out, const wallpapersui::EmptyModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  wallpapersui::buildEmpty(screen, model);
}

// Two columns, always -- the point of the grid -- and slot 1 is to the right of
// slot 0 on the same row; slot 2 drops to the next row's first column.
void testWallpapersGridHasTwoColumns() {
  const wallpapersui::GridGeom g = wallpapersui::gridGeom(device());
  CHECK(g.cols == 2);
  CHECK(g.perPage >= 2);
  const fui::Rect c0 = wallpapersui::cellRect(g, 0);
  const fui::Rect c1 = wallpapersui::cellRect(g, 1);
  CHECK(c1.x > c0.x);
  CHECK(c1.y == c0.y);
  if (g.perPage >= 3) {
    const fui::Rect c2 = wallpapersui::cellRect(g, 2);
    CHECK(c2.y > c0.y);
    CHECK(c2.x == c0.x);
  }
}

// Every cell sits inside the panel: a thumbnail drawn off-screen is one nobody
// sees.
void testWallpapersCellsStayOnScreen() {
  const fui::DeviceContext dev = device();
  const wallpapersui::GridGeom g = wallpapersui::gridGeom(dev);
  for (int slot = 0; slot < g.perPage; ++slot) {
    const fui::Rect c = wallpapersui::cellRect(g, slot);
    CHECK(c.x >= 0);
    CHECK(c.y >= 0);
    CHECK(c.right() <= dev.width);
    CHECK(c.bottom() <= dev.height);
  }
}

// The picker must never show an unsolved puzzle's name -- the picture is the
// reward, and its name gives it away. With nothing solved, no name is drawn.
void testPicrossPickerHidesUnsolvedNames() {
  picross::Progress progress;  // nothing solved
  Rendered out;
  picrossui::MenuModel model;
  model.progress = &progress;
  model.selectedIndex = 0;
  model.inProgressIndex = -1;
  model.solvedCount = 0;
  model.total = picross::kPuzzleCount;
  picrossui::PickerLayout layout;
  buildPicrossMenu(out, model, layout);

  CHECK(out.target.drew("PICROSS"));
  CHECK(out.target.drew("PLAY"));
  // Nothing on this screen is a NAME. Asserted as an ALLOW-LIST -- every run is
  // chrome, a button, a counter, a tile number or a size tab -- rather than as
  // "none of the bank's names was drawn". The bank ships every puzzle titled
  // now, so a sweep over kPuzzles[i].name would be a real check; it would also
  // pass the moment a title happened not to be drawn for some other reason.
  // Naming what the screen IS allowed to say catches an unexpected string
  // whatever its source.
  std::vector<std::string> tabLabels;
  for (int p = 0; p < picross::kPuzzleCount; ++p) {
    char label[16];
    std::snprintf(label, sizeof(label), "%dx%d", picross::kPuzzles[p].size, picross::kPuzzles[p].size);
    bool seen = false;
    for (const std::string& l : tabLabels) seen = seen || l == label;
    if (!seen) tabLabels.push_back(label);
  }
  for (const FakeTarget::TextRun& run : out.target.texts) {
    if (run.text == "PICROSS" || run.text == "PLAY" || run.text == "RESUME") continue;
    if (run.text.find('/') != std::string::npos) continue;  // the n/total counter
    if (allDigits(run.text)) continue;                      // a tile's number
    bool isTab = false;
    for (const std::string& l : tabLabels) isTab = isTab || l == run.text;
    if (isTab) continue;  // a size tab
    std::printf("  the picker drew %s, which is neither chrome, a number nor a size tab\n", run.text.c_str());
    CHECK(false);
  }

  // The picker registers one target for the whole grid and resolves the tile
  // through the layout, so a full sweep reaches ActionPick and the PLAY button.
  bool sawPick = false;
  for (int y = 2; y < 800; y += 9)
    for (int x = 2; x < 480; x += 9)
      if (out.tap(x, y).action == picrossui::ActionPick) sawPick = true;
  CHECK(sawPick);
  CHECK(layout.indexAt(layout.grid.x + 2, layout.grid.y + 2) == 0);
}

// The picker pages WITHIN the size group on screen, and every tile hit-tests
// back to its own GLOBAL puzzle index through the layout. A tap-resolution bug
// here opens the wrong puzzle, which the sim cannot catch (it never runs
// InputManager).
void testPicrossPickerPagesTheWholeBank() {
  picross::Progress progress;

  // Page 0 starts at puzzle 0, and the centre of every drawn tile resolves to
  // its own index -- an exact inverse.
  int perPage = 0;
  {
    Rendered out;
    picrossui::MenuModel model;
    model.progress = &progress;
    model.total = picross::kPuzzleCount;
    model.page = 0;
    picrossui::PickerLayout layout;
    buildPicrossMenu(out, model, layout);
    CHECK(layout.firstIndex == 0);
    CHECK(layout.cols == 4);
    CHECK(layout.count > 0);
    perPage = layout.cols * layout.rows;
    // Derived, never pinned to a literal: the tiles per page follow the panel
    // (gridGeom), and the sixteen this used to assert was the number that fitted
    // UNDER a 60px size-tab band. Removing the band changed it, and a literal
    // here would have made a correct layout look like a regression.
    CHECK(layout.count == perPage || layout.pageCount == 1);
    const int pitch = layout.cell + layout.gap;
    for (int k = 0; k < layout.count; ++k) {
      const int r = k / layout.cols;
      const int c = k % layout.cols;
      const int cx = layout.grid.x + c * pitch + layout.cell / 2;
      const int cy = layout.grid.y + r * pitch + layout.cell / 2;
      CHECK(layout.indexAt(cx, cy) == k);
    }
    // The pages cover THIS TIER exactly, with none past the last page (which
    // would be unreachable and silent). The tier is the first run in the bank,
    // derived here rather than written down.
    int tier0 = 0;
    while (tier0 < picross::kPuzzleCount && picross::kPuzzles[tier0].size == picross::kPuzzles[0].size) ++tier0;
    CHECK(layout.pageCount * perPage >= tier0);
    CHECK((layout.pageCount - 1) * perPage < tier0);
  }

  // The LAST page starts where the arithmetic says and holds the remainder --
  // the off-by-one that leaves the final puzzles unreachable lives here.
  {
    Rendered probe;
    picrossui::MenuModel model;
    model.progress = &progress;
    model.total = picross::kPuzzleCount;
    picrossui::PickerLayout layout;
    buildPicrossMenu(probe, model, layout);
    const int last = layout.pageCount - 1;

    Rendered out;
    model.page = last;
    picrossui::PickerLayout tail;
    buildPicrossMenu(out, model, tail);
    int tier0 = 0;
    while (tier0 < picross::kPuzzleCount && picross::kPuzzles[tier0].size == picross::kPuzzles[0].size) ++tier0;
    CHECK(tail.pageOnScreen == last);
    CHECK(tail.firstIndex == last * perPage);
    CHECK(tail.firstIndex + tail.count == tier0);
    CHECK(tail.indexAt(tail.grid.x + 2, tail.grid.y + 2) == tail.firstIndex);
  }

  // A page past the end is CLAMPED to a real page rather than drawing an empty
  // grid: the side keys and a stale saved page both hand it out-of-range values.
  {
    Rendered out;
    picrossui::MenuModel model;
    model.progress = &progress;
    model.total = picross::kPuzzleCount;
    model.page = 9999;
    picrossui::PickerLayout layout;
    buildPicrossMenu(out, model, layout);
    CHECK(layout.count > 0);
    CHECK(layout.pageOnScreen == layout.pageCount - 1);
  }

  // followSelection opens on the page holding the selection, whatever `page`
  // says. This is how the picker lands on the resumable puzzle, and the
  // activity deliberately does NOT compute the page itself -- it used to divide
  // by a literal 16 that stopped being the page size the moment the tabs went.
  {
    const int target = picross::kPuzzleCount - 1;
    Rendered out;
    picrossui::MenuModel model;
    model.progress = &progress;
    model.total = picross::kPuzzleCount;
    model.selectedIndex = target;
    model.page = 0;
    model.followSelection = true;
    picrossui::PickerLayout layout;
    buildPicrossMenu(out, model, layout);
    // followSelection resolves the TAB as well as the page, so the last puzzle
    // in the bank is on screen even though it lives in the last tier. This is
    // the whole reason the activity does not compute either number.
    CHECK(layout.firstIndex <= target);
    CHECK(target < layout.firstIndex + layout.count);
    CHECK(layout.tabOnScreen == layout.tabCount - 1);
  }
}

// EVERY SIZE TAB IS DRAWN AND EVERY ONE ANSWERS A TAP, and between them they
// reach every puzzle in the bank.
//
// This is the check that would have caught the bug this picker's group array
// was written against: the slots were a literal 4 with a `break` under them, so
// a bank producing a fifth run lost every puzzle after it -- unreachable from
// the tabs, drawn nowhere, logged nowhere, with nothing on the screen looking
// wrong. The bank ships four groups today, which is exactly that boundary.
//
// So it does not ask "are there tabs". It sweeps for a live ActionTab rect per
// group, then opens each one and adds up what the pages actually hold, and
// requires the total to be the whole bank. A tab that draws but answers nothing
// fails the first half; a tier the pages cannot reach fails the second.
void testPicrossPickerTabsReachEveryTier() {
  picross::Progress progress;

  Rendered out;
  picrossui::MenuModel model;
  model.progress = &progress;
  model.total = picross::kPuzzleCount;
  picrossui::PickerLayout layout;
  buildPicrossMenu(out, model, layout);

  // One tab per distinct size in the bank, and the generator's count is what
  // the picker drew.
  CHECK(layout.tabCount == picross::kSizeGroupCount);

  // Wide enough to read and to hit. Checked against the shipped constant, not a
  // copy of the number: "10x10" measures 83px in the body cut and the tabs land
  // at 106px, but that margin is only there while the group count is four.
  if (layout.tabWidth < picrossui::kTabMinWidth)
    std::printf("  a size tab is %dpx wide, under the %dpx floor\n", layout.tabWidth, picrossui::kTabMinWidth);
  CHECK(layout.tabWidth >= picrossui::kTabMinWidth);

  // A LIVE TAP TARGET FOR EVERY TAB. Swept off the real frame rather than read
  // back from the layout, because a rect the builder recorded and the frame
  // never registered looks identical from the layout's side -- and the picker
  // has a fixed interaction budget that a growing bank eats into.
  std::vector<int> tabValues;
  for (int y = 2; y < 800; y += 3)
    for (int x = 2; x < 480; x += 3) {
      const fui::ActionEvent e = out.tap(x, y);
      if (e.action != picrossui::ActionTab) continue;
      bool seen = false;
      for (const int v : tabValues) seen = seen || v == e.value;
      if (!seen) tabValues.push_back(e.value);
    }
  if (static_cast<int>(tabValues.size()) != layout.tabCount)
    std::printf("  %d tabs drawn but %d answer a tap\n", layout.tabCount, static_cast<int>(tabValues.size()));
  CHECK(static_cast<int>(tabValues.size()) == layout.tabCount);
  for (int t = 0; t < layout.tabCount; ++t) {
    bool found = false;
    for (const int v : tabValues) found = found || v == t;
    if (!found) std::printf("  tab %d has no tap target\n", t);
    CHECK(found);
  }

  // Open each tab in turn and walk its pages, adding up the tiles actually laid
  // out. The sum is the bank or something is unreachable.
  int reached = 0;
  int sizesSeen = 0;
  int previousSize = 0;
  for (int t = 0; t < layout.tabCount; ++t) {
    picrossui::MenuModel tabModel;
    tabModel.progress = &progress;
    tabModel.total = picross::kPuzzleCount;
    tabModel.sizeTab = t;

    Rendered probe;
    picrossui::PickerLayout first;
    buildPicrossMenu(probe, tabModel, first);
    CHECK(first.tabOnScreen == t);
    // The tier this tab opened on, and it must be a NEW size: two tabs landing
    // on the same run is the shape that overflows the group slots.
    const int size = picross::kPuzzles[first.firstIndex].size;
    CHECK(t == 0 || size > previousSize);
    previousSize = size;
    ++sizesSeen;

    for (int page = 0; page < first.pageCount; ++page) {
      Rendered sheet;
      tabModel.page = page;
      picrossui::PickerLayout pageLayout;
      buildPicrossMenu(sheet, tabModel, pageLayout);
      CHECK(pageLayout.pageOnScreen == page);
      CHECK(pageLayout.count > 0);
      // Every tile on this page is in this tier, and resolves to itself.
      for (int k = 0; k < pageLayout.count; ++k) {
        const int index = pageLayout.firstIndex + k;
        CHECK(picross::kPuzzles[index].size == size);
      }
      reached += pageLayout.count;
    }
  }
  CHECK(sizesSeen == picross::kSizeGroupCount);

  // EVERY PAGE STARTS ITS GRID AT THE SAME Y, including a short last page.
  //
  // The grid is centred in the body's leftover space, and centring by the rows
  // THIS page happens to draw would float a short last page halfway down the
  // panel while every other page sits under the tabs -- the grid would appear
  // to jump as you page through a tier. It is centred by the full page height
  // instead, and this is what says so.
  {
    int gridTop = -1;
    for (int t = 0; t < layout.tabCount; ++t) {
      picrossui::MenuModel m;
      m.progress = &progress;
      m.total = picross::kPuzzleCount;
      m.sizeTab = t;
      Rendered probe;
      picrossui::PickerLayout first;
      buildPicrossMenu(probe, m, first);
      for (int page = 0; page < first.pageCount; ++page) {
        m.page = page;
        Rendered sheet;
        picrossui::PickerLayout pl;
        buildPicrossMenu(sheet, m, pl);
        if (gridTop < 0) gridTop = pl.grid.y;
        if (pl.grid.y != gridTop)
          std::printf("  tab %d page %d starts its grid at y=%d, not %d\n", t, page, pl.grid.y, gridTop);
        CHECK(pl.grid.y == gridTop);
      }
    }
    CHECK(gridTop > 0);
  }

  if (reached != picross::kPuzzleCount)
    std::printf("  the tabs reach %d of %d puzzles\n", reached, picross::kPuzzleCount);
  CHECK(reached == picross::kPuzzleCount);

  // THE BIGGEST TIER IS THE ONE THAT CAN OVERFLOW THE HIT TABLE, and overflow
  // only LOGS -- toybox::reportOverflow writes a line and the screen ships with
  // dead controls. So it is checked here, on the worst case rather than on the
  // tab that happens to open first.
  //
  // The picker's budget is one rect for the whole grid, one per page dot, one
  // per size tab and one for PLAY. The dots are the term that grows: the tabs
  // added four rects at the same moment the bank grew from 137 puzzles to 199,
  // and a page dot is a rect per page of the largest tier. This is the sum that
  // silently exceeds kMaxInteractions the next time either number moves.
  int widestTab = 0;
  int mostPages = 0;
  for (int t = 0; t < layout.tabCount; ++t) {
    picrossui::MenuModel probeModel;
    probeModel.progress = &progress;
    probeModel.total = picross::kPuzzleCount;
    probeModel.sizeTab = t;
    Rendered probe;
    picrossui::PickerLayout probeLayout;
    buildPicrossMenu(probe, probeModel, probeLayout);
    if (probeLayout.pageCount > mostPages) {
      mostPages = probeLayout.pageCount;
      widestTab = t;
    }
    if (probe.interactions.overflowed())
      std::printf("  tab %d overflowed the hit table at %d pages\n", t, probeLayout.pageCount);
    CHECK(!probe.interactions.overflowed());
  }

  // On that worst tab, every tab AND every page dot still answers a tap. A
  // control that drew but registered no rect is invisible from the layout's
  // side, which is exactly what overflow produces.
  {
    picrossui::MenuModel worstModel;
    worstModel.progress = &progress;
    worstModel.total = picross::kPuzzleCount;
    worstModel.sizeTab = widestTab;
    Rendered worst;
    picrossui::PickerLayout worstLayout;
    buildPicrossMenu(worst, worstModel, worstLayout);

    std::vector<int> tabs;
    std::vector<int> dots;
    for (int y = 2; y < 800; y += 3)
      for (int x = 2; x < 480; x += 3) {
        const fui::ActionEvent e = worst.tap(x, y);
        std::vector<int>* bucket = nullptr;
        if (e.action == picrossui::ActionTab) bucket = &tabs;
        if (e.action == picrossui::ActionPage) bucket = &dots;
        if (bucket == nullptr) continue;
        bool seen = false;
        for (const int v : *bucket) seen = seen || v == e.value;
        if (!seen) bucket->push_back(e.value);
      }
    if (static_cast<int>(tabs.size()) != worstLayout.tabCount)
      std::printf("  on the %d-page tier only %d of %d tabs answer\n", worstLayout.pageCount,
                  static_cast<int>(tabs.size()), worstLayout.tabCount);
    CHECK(static_cast<int>(tabs.size()) == worstLayout.tabCount);
    if (static_cast<int>(dots.size()) != worstLayout.pageCount)
      std::printf("  on the %d-page tier only %d page dots answer\n", worstLayout.pageCount,
                  static_cast<int>(dots.size()));
    CHECK(static_cast<int>(dots.size()) == worstLayout.pageCount);
  }
}

// THE SIZE IS ON THE TABS AND NOWHERE ELSE.
//
// The tabs say it because it is the one thing a player picks between, and each
// carries its own solved count so the row also answers "which tier still has
// puzzles left". Everywhere else it is still noise: it was on every tile and in
// the board's status strip, repeating a fact the player has already chosen and
// cannot change from there. Mario's call, and it survives the tabs coming back.
//
// The tab label is "10x10" and NOT "10 x 10", which is a measurement rather
// than a preference: at four tabs the band gives each pill 106px and "10 x 10"
// sets 103px of it, one and a half pixels of air inside a 20px corner radius.
// Asserted here so a later session tidying the label back to the spaced form
// gets a red test instead of a cramped row nobody looks at closely.
void testPicrossShowsTheSizeOnlyOnTheTabs() {
  char spaced[16];
  std::snprintf(spaced, sizeof(spaced), "%d x %d", picross::kPuzzles[0].size, picross::kPuzzles[0].size);
  char tight[16];
  std::snprintf(tight, sizeof(tight), "%dx%d", picross::kPuzzles[0].size, picross::kPuzzles[0].size);

  picross::Progress progress;
  Rendered menu;
  picrossui::MenuModel model;
  model.progress = &progress;
  model.total = picross::kPuzzleCount;
  picrossui::PickerLayout layout;
  buildPicrossMenu(menu, model, layout);

  // The tab for the tier on screen says its size, in the tight form.
  if (!menu.target.drew(tight)) std::printf("  no size tab drew %s\n", tight);
  CHECK(menu.target.drew(tight));
  if (menu.target.drew(spaced)) std::printf("  a size tab drew the spaced %s, which overruns its pill\n", spaced);
  CHECK(!menu.target.drew(spaced));

  // A tile still shows a number, never a size: "10x10" under every one of
  // twenty tiles is the noise that was removed and it stays removed.
  //
  // THE BOUND IS ONE, NOT tabCount. Each size labels exactly ONE tab -- the
  // sizes are distinct, which bankTiersAreReachable proves -- so `<= tabCount`
  // left room for three tiles to put the label back and still pass. A bound
  // loose enough to admit the thing it forbids is not a bound.
  int tightRuns = 0;
  for (const FakeTarget::TextRun& run : menu.target.texts)
    if (run.text == tight) ++tightRuns;
  if (tightRuns != 1) std::printf("  %s is drawn %d times; exactly one tab carries it\n", tight, tightRuns);
  CHECK(tightRuns == 1);

  // The picker's actions are exactly the four it has: the grid, the buttons,
  // the page dots and the tabs. Anything else is a control nobody designed.
  std::vector<int> actions;
  for (int y = 2; y < 800; y += 5)
    for (int x = 2; x < 480; x += 5) {
      const fui::ActionEvent e = menu.tap(x, y);
      if (e.action == fui::NO_ACTION) continue;
      bool seen = false;
      for (const int a : actions) seen = seen || a == static_cast<int>(e.action);
      if (!seen) actions.push_back(static_cast<int>(e.action));
    }
  for (const int a : actions)
    CHECK(a == picrossui::ActionPick || a == picrossui::ActionButton || a == picrossui::ActionPage ||
          a == picrossui::ActionTab);

  // THE BOARD still says nothing about size, in either form. You chose the tier
  // on the way in; repeating it over the puzzle is the noise that was removed.
  picross::Board board = picrossMidGame();
  Rendered play;
  picrossui::BoardModel bm;
  bm.board = &board;
  bm.total = picross::kPuzzleCount;
  picrossui::Layout blayout;
  buildPicrossBoard(play, bm, blayout);
  if (play.target.drew(spaced)) std::printf("  the board still says %s\n", spaced);
  CHECK(!play.target.drew(spaced));
  if (play.target.drew(tight)) std::printf("  the board still says %s\n", tight);
  CHECK(!play.target.drew(tight));
  // The strip still carries the thing that DOES change, or the removal took the
  // wrong line with it.
  CHECK(play.target.drew("MISTAKES  1") || play.target.drew("NO MISTAKES"));
}

// A MISTAKE IS NOT A SOLID CELL ANY MORE. It was a white X knocked out of a
// filled black square, and a filled black square is what the PICTURE is made
// of -- so every mistake added a black cell to the image the player is trying
// to read, and a dozen of them made it a different picture. Mario: "The x is
// not heavy. What's heavy is the x with black background when a mistake is
// made."
//
// Two assertions, and the first is the one that matters: no black fill under
// the mistake. The second says the two marks are still TELLABLE APART, which is
// the risk of taking the fill away -- the mistake is a six-armed asterisk
// (three segments, one of them vertical) and the player's own X is two
// diagonals with no vertical among them.
void testPicrossMistakeIsAMarkNotAFilledCell() {
  picross::Board board;
  board.load(0);
  const int n = board.size();
  // A wrong fill, and a hand mark, on cells we can name afterwards.
  int mr = -1, mc = -1, xr = -1, xc = -1;
  for (int r = 0; r < n; ++r)
    for (int c = 0; c < n; ++c) {
      if (board.solid(r, c)) continue;
      if (mr < 0) {
        mr = r;
        mc = c;
      } else if (xr < 0) {
        xr = r;
        xc = c;
      }
    }
  CHECK(mr >= 0 && xr >= 0);
  CHECK(board.fill(mr, mc));
  CHECK(board.cell(mr, mc) == picross::Cell::Mistake);
  CHECK(board.mark(xr, xc));
  CHECK(board.cell(xr, xc) == picross::Cell::Crossed);

  Rendered out;
  picrossui::BoardModel model;
  model.board = &board;
  model.total = picross::kPuzzleCount;
  picrossui::Layout layout;
  buildPicrossBoard(out, model, layout);

  const fui::Rect mistake = picrossCellRect(layout, mr, mc);
  if (picrossCellIsInked(out, mistake)) std::printf("  the mistake cell is still filled solid\n");
  CHECK(!picrossCellIsInked(out, mistake));

  // A FILLED cell, by contrast, IS solid -- otherwise this test would pass on a
  // board that had simply stopped drawing.
  int fr = -1, fc = -1;
  for (int r = 0; r < n && fr < 0; ++r)
    for (int c = 0; c < n && fr < 0; ++c)
      if (board.solid(r, c)) {
        fr = r;
        fc = c;
      }
  CHECK(fr >= 0);
  CHECK(board.fill(fr, fc));
  Rendered withFill;
  picrossui::Layout l2;
  buildPicrossBoard(withFill, model, l2);
  CHECK(picrossCellIsInked(withFill, picrossCellRect(l2, fr, fc)));

  // The two marks differ by GLYPH: three strokes with a vertical against two
  // diagonals with none. At cell scale that vertical is the tell.
  const std::vector<FakeTarget::Segment> asterisk = picrossMarksIn(out, mistake);
  const std::vector<FakeTarget::Segment> cross = picrossMarksIn(out, picrossCellRect(layout, xr, xc));
  if (asterisk.size() != 3)
    std::printf("  the mistake drew %d strokes, expected 3\n", static_cast<int>(asterisk.size()));
  CHECK(asterisk.size() == 3);
  CHECK(cross.size() == 2);
  int uprights = 0;
  for (const FakeTarget::Segment& seg : asterisk)
    if (seg.a.x == seg.b.x) ++uprights;
  CHECK(uprights == 1);
  for (const FakeTarget::Segment& seg : cross) CHECK(seg.a.x != seg.b.x);
  // Both are ink on plain paper, so neither may be white-on-black any more.
  for (const FakeTarget::Segment& seg : asterisk) CHECK(seg.color == fui::Color::Black);
  for (const FakeTarget::Segment& seg : cross) CHECK(seg.color == fui::Color::Black);
}

// The two side keys are the only buttons the X4 Pro has, and on the picker they
// turn the page. Nothing about a key PRESS is provable off-device (the sim never
// runs InputManager), so what is tested is the decision the press feeds.
void testPicrossPageStepClampsAtBothEnds() {
  CHECK(picrossui::stepPage(0, 5, +1) == 1);
  CHECK(picrossui::stepPage(3, 5, +1) == 4);
  CHECK(picrossui::stepPage(4, 5, +1) == 4);  // last page: stays
  CHECK(picrossui::stepPage(1, 5, -1) == 0);
  CHECK(picrossui::stepPage(0, 5, -1) == 0);  // first page: stays
  // One page, or none: there is nowhere to go and page 0 is the only answer.
  CHECK(picrossui::stepPage(0, 1, +1) == 0);
  CHECK(picrossui::stepPage(0, 1, -1) == 0);
  CHECK(picrossui::stepPage(3, 0, +1) == 0);
  // A page index that is already out of range comes back INSIDE it rather than
  // stepping further out -- a stale saved page must not strand the picker.
  CHECK(picrossui::stepPage(99, 5, +1) == 4);
  CHECK(picrossui::stepPage(-9, 5, -1) == 0);

  // And every page of the real bank is walkable end to end with the keys alone,
  // which is what Mario could not do: touch was the only way through 137
  // puzzles.
  picross::Progress progress;
  Rendered out;
  picrossui::MenuModel model;
  model.progress = &progress;
  model.total = picross::kPuzzleCount;
  picrossui::PickerLayout layout;
  buildPicrossMenu(out, model, layout);
  int page = 0;
  int visited = 1;
  for (int step = 0; step < layout.pageCount + 4; ++step) {
    const int next = picrossui::stepPage(page, layout.pageCount, +1);
    if (next != page) ++visited;
    page = next;
  }
  CHECK(visited == layout.pageCount);
  CHECK(page == layout.pageCount - 1);
  for (int step = 0; step < layout.pageCount + 4; ++step) page = picrossui::stepPage(page, layout.pageCount, -1);
  CHECK(page == 0);
}

// The picker's FIRST and LAST page must fit the 24-rect interaction buffer --
// and the page dots are the reason this is not obvious. The tiles are one hit
// rect for the whole grid (resolved geometrically), but the dots are ONE RECT
// PER PAGE, so the buffer's headroom shrinks as the bank grows. The failure mode
// is silent: past the ceiling a dot draws, looks live, and routes nowhere.
//
// The page count is derived from the bank here rather than written down, so this
// fails when a future import outgrows the buffer instead of when somebody
// remembers to update a literal.
void testPicrossPickerFitsTheInteractionBuffer() {
  picross::Progress progress;
  int pageCount = 1;
  {
    Rendered probe;
    picrossui::MenuModel model;
    model.progress = &progress;
    model.total = picross::kPuzzleCount;
    model.page = 0;
    picrossui::PickerLayout layout;
    buildPicrossMenu(probe, model, layout);
    pageCount = layout.pageCount;
  }
  const int pages[2] = {0, pageCount - 1};
  for (int which = 0; which < 2; ++which) {
    Rendered out;
    picrossui::MenuModel model;
    model.progress = &progress;
    model.total = picross::kPuzzleCount;
    model.page = pages[which];
    picrossui::PickerLayout layout;
    buildPicrossMenu(out, model, layout);
    if (out.interactions.overflowed() || out.interactions.count() > toybox::kMaxInteractions)
      std::printf("  picker page %d of %d spends %d of %d interaction slots\n", pages[which], pageCount,
                  static_cast<int>(out.interactions.count()), static_cast<int>(toybox::kMaxInteractions));
    CHECK(!out.interactions.overflowed());
    CHECK(out.interactions.count() <= toybox::kMaxInteractions);
  }

  // And every page is actually REACHABLE by touch: sweeping the dot band has to
  // yield an ActionPage for each page index, not just for some. The side keys
  // are an alias for this, never a replacement -- touch must stay complete.
  CHECK(pageCount > 1);
  Rendered out;
  picrossui::MenuModel model;
  model.progress = &progress;
  model.total = picross::kPuzzleCount;
  picrossui::PickerLayout layout;
  buildPicrossMenu(out, model, layout);
  std::vector<bool> reached(static_cast<size_t>(pageCount), false);
  for (int y = 2; y < 800; y += 2)
    for (int x = 2; x < 480; x += 2) {
      const fui::ActionEvent e = out.tap(x, y);
      if (e.action == picrossui::ActionPage && e.value >= 0 && e.value < pageCount)
        reached[static_cast<size_t>(e.value)] = true;
    }
  for (int p = 0; p < pageCount; ++p) {
    if (!reached[static_cast<size_t>(p)]) std::printf("  page %d of %d has no tap target\n", p, pageCount);
    CHECK(reached[static_cast<size_t>(p)]);
  }
}

// THE WIN SCREEN NO LONGER CREDITS THE DESIGNER, and there is nobody to credit.
//
// It read "PUZZLE BY <name>" for a bank of six named designers' work. Mario,
// having seen it: "it just looks bad", and then, on the flash it cost, "as long
// as it doesn't reach firmware anywhere and uses space there I'm good" -- 137
// source URLs were ~34KB of an ~51KB bank. Those puzzles are gone now, and the
// current bank carries no attribution obligation at all: no author, no licence,
// no source, and no file anywhere recording one.
//
// This asserts the absence, because the absence is the thing a later session
// will read as an oversight and helpfully undo.
void testPicrossWinDrawsNoDesignerCredit() {
  Rendered out;
  picrossui::WinModel model;
  model.cleared = &picross::kPuzzles[0];
  model.total = picross::kPuzzleCount;
  buildPicrossWin(out, model);
  for (const FakeTarget::TextRun& run : out.target.texts) {
    if (run.text.find("PUZZLE BY") != std::string::npos) std::printf("  the win screen drew %s\n", run.text.c_str());
    CHECK(run.text.find("PUZZLE BY") == std::string::npos);
  }
}

// The reveal names the picture and grades the solve. Zero mistakes is PERFECT.
//
// The NAME comes from a synthetic puzzle rather than from the bank, and that
// stays deliberate even though the bank is now fully named. Reading
// kPuzzles[0].name would tie this test to whichever picture happens to sort
// first, so a bank change would move it for reasons that have nothing to do
// with whether the screen draws a name and a grade.
void testPicrossWinRevealsNameAndGrade() {
  picross::Puzzle named = picross::kPuzzles[0];
  named.name = "RABBIT";

  Rendered out;
  picrossui::WinModel model;
  model.cleared = &named;
  model.mistakes = 0;
  model.solvedCount = 1;
  model.total = picross::kPuzzleCount;
  model.moreToPlay = true;
  buildPicrossWin(out, model);
  CHECK(out.target.drew("SOLVED"));
  CHECK(out.target.drew("RABBIT"));
  CHECK(drewLabelWhole(out, "RABBIT"));
  CHECK(out.target.drew("PERFECT -- NO MISTAKES"));
  CHECK(out.target.drew("NEXT"));

  Rendered flawed;
  picrossui::WinModel two = model;
  two.mistakes = 2;
  buildPicrossWin(flawed, two);
  CHECK(flawed.target.drew("SOLVED WITH 2 MISTAKES"));

  // The longest name the namer will hand over, drawn WHOLE. drew() only proves
  // the string reached the renderer, and the renderer is what shrinks it: a name
  // too wide for its band passes "did it draw?" while the panel shows it at half
  // size. FakeTarget measures a uniform 10px per character, so this bounds the
  // name's LENGTH against the band (448px, ~44 characters at that cell), not
  // real glyph metrics -- the real cut is checked by looking at a render.
  picross::Puzzle longest = picross::kPuzzles[0];
  longest = picross::kPuzzles[0];
  char widest[picross::kMaxNameLen > 9 ? picross::kMaxNameLen + 1 : 10];
  for (std::size_t i = 0; i + 1 < sizeof(widest); ++i) widest[i] = 'W';
  widest[sizeof(widest) - 1] = '\0';
  longest.name = widest;
  Rendered wide;
  picrossui::WinModel big = model;
  big.cleared = &longest;
  buildPicrossWin(wide, big);
  if (!drewLabelWhole(wide, widest))
    std::printf("  a %d-character name does not fit its band\n", static_cast<int>(sizeof(widest) - 1));
  CHECK(drewLabelWhole(wide, widest));
}

// A puzzle NOBODY HAS NAMED YET reveals its picture with no name band at all --
// not an empty one. The names are hand-written, so a part-named bank is the
// normal state, and a blank 52px gap over the picture reads as a name that
// failed to render rather than as a picture without one. The picture must also
// GROW into the space, or the band is still there in everything but ink.
void testPicrossWinWithoutANameDrawsNoBand() {
  picross::Puzzle blank = picross::kPuzzles[0];
  blank.name = "";

  Rendered out;
  picrossui::WinModel model;
  model.cleared = &blank;
  model.total = picross::kPuzzleCount;
  buildPicrossWin(out, model);
  CHECK(out.target.drew("SOLVED"));
  // Nothing but the chrome, the grade and the buttons: no stray empty run where
  // the name would have been.
  for (const FakeTarget::TextRun& run : out.target.texts) CHECK(!run.text.empty());

  picross::Puzzle named = picross::kPuzzles[0];
  named.name = "RABBIT";
  Rendered withName;
  picrossui::WinModel two = model;
  two.cleared = &named;
  buildPicrossWin(withName, two);

  // And the 52px the band would have taken goes to the PICTURE rather than
  // being left as a hole. The picture cannot get bigger -- it is square and
  // width-limited on this panel, which is worth knowing and is why the first
  // version of this check ("it grows") was wrong and went red -- so what proves
  // the space was reclaimed is that the picture sits LOWER, centred in a taller
  // area, while losing none of its size.
  //
  // Measured from the ink actually painted, and only from SQUARE fills: the
  // buttons are fills too, at the foot of both screens, and a bounding box that
  // swallowed them measured the gap above the buttons instead of the picture.
  auto pictureBox = [](const Rendered& r) {
    fui::Rect box{};
    bool first = true;
    for (std::size_t i = 0; i < r.target.fills.size(); ++i) {
      if (r.target.fillPaints[i].color != fui::Color::Black) continue;
      const fui::Rect& f = r.target.fills[i];
      if (f.width != f.height || f.width <= 0) continue;  // a picture cell, not a control
      if (f.y < 300) continue;                            // below the chrome
      if (first) {
        box = f;
        first = false;
        continue;
      }
      const int16_t x0 = box.x < f.x ? box.x : f.x;
      const int16_t y0 = box.y < f.y ? box.y : f.y;
      const int16_t x1 = box.right() > f.right() ? box.right() : f.right();
      const int16_t y1 = box.bottom() > f.bottom() ? box.bottom() : f.bottom();
      box = fui::makeRect(x0, y0, static_cast<int16_t>(x1 - x0), static_cast<int16_t>(y1 - y0));
    }
    return box;
  };
  const fui::Rect bare = pictureBox(out);
  const fui::Rect withBand = pictureBox(withName);
  CHECK(bare.height > 0 && withBand.height > 0);
  if (bare.bottom() <= withBand.bottom())
    std::printf("  the empty name band was left as a hole (picture bottom %d vs %d)\n", bare.bottom(),
                withBand.bottom());
  CHECK(bare.bottom() > withBand.bottom());
  CHECK(bare.height >= withBand.height);
}

// The tap hit-test reads the SAME rectangles the Activity draws into: the centre
// of each cell routes to that cell, and a point up in the header routes to none.
void testWallpapersCellHitTestMatchesDraw() {
  const wallpapersui::GridGeom g = wallpapersui::gridGeom(device());
  for (int slot = 0; slot < g.perPage; ++slot) {
    const fui::Rect c = wallpapersui::cellRect(g, slot);
    CHECK(wallpapersui::cellAt(g, c.x + c.width / 2, c.y + c.height / 2) == slot);
  }
  CHECK(wallpapersui::cellAt(g, 0, 0) == -1);
  CHECK(wallpapersui::cellAt(g, -5, -5) == -1);
}

// A grid with nothing set must SAY to tap one, or it reads as a selection that
// failed to draw (a-silent-screen-reads-as-a-crash).
void testWallpapersChromeSaysTapToSetWhenNothingIsSet() {
  Rendered out;
  wallpapersui::GridChromeModel model;
  model.rightLabel = "6 SAVED";
  model.hasActive = false;
  buildWallpapersChrome(out, model);
  CHECK(drewText(out, "WALLPAPERS"));
  CHECK(drewText(out, "6 SAVED"));
  CHECK(drewText(out, "Tap one to set"));
}

// With one set, the hint is gone -- the thick border the Activity draws is the
// indicator.
void testWallpapersChromeIsQuietWhenSomethingIsSet() {
  Rendered out;
  wallpapersui::GridChromeModel model;
  model.rightLabel = "6 SAVED";
  model.hasActive = true;
  buildWallpapersChrome(out, model);
  CHECK(!drewText(out, "Tap a wallpaper"));
}

// The page label is shown verbatim so a paged library says where you are.
void testWallpapersChromeShowsThePage() {
  Rendered out;
  wallpapersui::GridChromeModel model;
  model.rightLabel = "PAGE 2 / 3";
  model.hasActive = true;
  buildWallpapersChrome(out, model);
  CHECK(drewText(out, "PAGE 2 / 3"));
}

// LIVE IS SHOWING, and the strip has to say so. Without this the grid drew the
// selection marker on the "Your phone" tile while the strip said "Tap one to
// set your sleep screen." -- nothing is set, beside a mark saying something is.
// That is card #354's shape: the marker and the words disagreeing, with nothing
// on the screen to say why.
void testWallpapersChromeSaysWhenLiveIsTheSleepScreen() {
  Rendered out;
  wallpapersui::GridChromeModel model;
  model.rightLabel = "6 SAVED";
  // hasActive stays false on purpose: Live and a pinned wallpaper are mutually
  // exclusive, so this is exactly the state the old strip got wrong.
  model.hasActive = false;
  model.liveOn = true;
  buildWallpapersChrome(out, model);
  CHECK(drewText(out, wallpapersui::liveStripLine()));
  CHECK(!drewText(out, "Tap one to set"));
}

// A note on the sleep screen is a standing state like Live, and it outranks
// Live: with Sleep Screen on Note the sleep path never reads /sleep.bmp.
void testWallpapersChromeSaysWhenANoteIsTheSleepScreen() {
  {
    Rendered out;
    wallpapersui::GridChromeModel model;
    model.hasActive = false;
    model.noteOn = true;
    buildWallpapersChrome(out, model);
    CHECK(drewText(out, wallpapersui::noteStripLine()));
    CHECK(!drewText(out, "Tap one to set"));
  }
  {
    Rendered out;
    wallpapersui::GridChromeModel model;
    model.noteOn = true;
    model.liveOn = true;
    buildWallpapersChrome(out, model);
    CHECK(drewText(out, wallpapersui::noteStripLine()));
    CHECK(!drewText(out, wallpapersui::liveStripLine()));
  }
  {
    // News still wins, as it does over Live.
    Rendered out;
    wallpapersui::GridChromeModel model;
    model.noteOn = true;
    model.note = "Was Note, now Custom.";
    buildWallpapersChrome(out, model);
    CHECK(drewText(out, "Was Note, now Custom."));
    CHECK(!drewText(out, wallpapersui::noteStripLine()));
  }
}

// ...but it does not silence the two lines above it. Both are NEWS -- something
// changed behind the user's back, or the card is filling -- and Live being on
// is a standing state that would suppress either for the whole session. That
// suppression is #354 itself, so the order is asserted rather than assumed.
void testWallpapersChromeLiveDoesNotDisplaceTheNoteOrTheWarning() {
  {
    Rendered out;
    wallpapersui::GridChromeModel model;
    model.hasActive = false;
    model.liveOn = true;
    model.note = "Sleep screen was off. It is on now.";
    buildWallpapersChrome(out, model);
    CHECK(drewText(out, "Sleep screen was off."));
    CHECK(!drewText(out, wallpapersui::liveStripLine()));
  }
  {
    Rendered out;
    wallpapersui::GridChromeModel model;
    model.hasActive = false;
    model.liveOn = true;
    model.warning = "Could not check card space.";
    buildWallpapersChrome(out, model);
    CHECK(drewText(out, "Could not check card space."));
    CHECK(!drewText(out, wallpapersui::liveStripLine()));
  }
}

// The free-space advisory wins the hint strip and is shown verbatim: "full" and
// "could not tell" are different sentences.
void testWallpapersChromeWarningVerbatim() {
  Rendered out;
  wallpapersui::GridChromeModel model;
  model.rightLabel = "1 SAVED";
  model.hasActive = false;
  model.warning = "Could not check card space.";
  buildWallpapersChrome(out, model);
  CHECK(drewText(out, "Could not check card space."));
  CHECK(!drewText(out, "Tap a wallpaper"));
}

// The selection marker lives in the padding, and the caption's line box is
// reserved for EVERY cell whether or not it is selected. A cell whose contents
// move when it becomes selected is the same defect class as a marker that reads
// as image content: selecting should ADD A MARK, never re-flow the cell.
void testWallpapersCaptionNeverCollidesWithArtwork() {
  const wallpapersui::GridGeom g = wallpapersui::gridGeom(device());
  // The marker is drawn kMarkerGap (5) outside the thumbnail and is
  // kMarkerWeight (4) thick, so it reaches 9px below the artwork.
  const int markerReach = 5 + 4;
  CHECK(g.markerRoom > markerReach);  // clearance, not a collision
  for (int slot = 0; slot < g.perPage; ++slot) {
    const fui::Rect th = wallpapersui::thumbRect(g, slot);
    const fui::Rect cap = wallpapersui::captionRect(g, slot);
    // The caption starts below the artwork AND below the marker's reach.
    CHECK(cap.y >= th.bottom() + g.markerRoom);
    CHECK(cap.y > th.bottom() + markerReach);
    // It is inside the cell, so a caption cannot spill onto the row below.
    const fui::Rect cell = wallpapersui::cellRect(g, slot);
    CHECK(cap.bottom() <= cell.bottom());
    CHECK(cap.y >= cell.y);
  }
}

// The empty state names the gap and how to fix it -- and no longer sends anyone
// to a computer. It named File Transfer until the phone flow existed.
void testWallpapersEmptyStateSaysSomething() {
  Rendered out;
  wallpapersui::EmptyModel model;
  buildWallpapersEmpty(out, model);
  CHECK(drewText(out, "NO WALLPAPERS"));
  CHECK(drewText(out, "+ Add a wallpaper"));
  CHECK(!drewText(out, "File Transfer"));
}

// The address the QR encodes is NOT the one printed large, and the printed
// second line disappears when there is nothing true to put in it.
//
// This pins the fix for a fault the code could already see: startAddServer()
// logged a failed MDNS.begin() and then encoded the .local name anyway, so the
// phone said "cannot find server" while the prose blamed the user's WiFi. The
// activity now hands an EMPTY altUrl in that case, and this asserts the screen
// draws nothing rather than an address that cannot resolve.
void testWallpapersAddScreenDropsAnAddressItCannotStandBehind() {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  {
    Rendered out;
    toybox::Frame frame(out.target, ctx, noInput, out.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    wallpapersui::AddModel model;
    model.url = "http://crossplay-a1b2c3.local/w";
    model.altUrl = "http://192.168.1.42/w";
    const wallpapersui::AddRects rects = wallpapersui::buildAdd(screen, model);
    CHECK(drewText(out, "SCAN THIS CODE"));
    CHECK(drewText(out, "crossplay-a1b2c3.local/w"));
    CHECK(drewText(out, "192.168.1.42/w"));
    // The scheme is encoded, never drawn: it costs the address its type cut.
    CHECK(!drewText(out, "http://crossplay-a1b2c3.local/w"));
    CHECK(rects.qr.width > 0 && rects.qr.height > 0);
    // Nothing has arrived, so there is no picture to place and the Activity is
    // told so rather than left to work it out from a name it does not have.
    CHECK(rects.thumb.width == 0 && rects.thumb.height == 0);
    // And once one has, the picture takes the square and the address goes with
    // the code: the whole screen changes, so neither rect may be left behind.
    {
      Rendered landed;
      toybox::Frame f2(landed.target, ctx, noInput, landed.interactions);
      toybox::Screen s2(f2, toybox::themeTokens());
      wallpapersui::AddModel arrived = model;
      arrived.arrived = "w0007";
      const wallpapersui::AddRects r2 = wallpapersui::buildAdd(s2, arrived);
      CHECK(r2.thumb.width == wallpapersui::addPictureSide());
      CHECK(r2.qr.width == 0 && r2.qr.height == 0);
      CHECK(drewText(landed, "w0007"));
      CHECK(!drewText(landed, "SCAN THIS CODE"));
      CHECK(!drewText(landed, "crossplay-a1b2c3.local/w"));
    }
  }
  {
    Rendered out;
    toybox::Frame frame(out.target, ctx, noInput, out.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    wallpapersui::AddModel model;
    model.url = "http://192.168.1.42/w";  // mDNS did not start: the address takes the line
    model.altUrl = nullptr;
    wallpapersui::buildAdd(screen, model);
    CHECK(drewText(out, "192.168.1.42/w"));
    CHECK(!drewText(out, ".local"));
  }
}

// The Offer screen is the ONLY screen a factory device shows, so the phone flow
// has to be reachable from it. It was a sentence, and ActionAddOwn was routed
// but drawn by nothing at all -- so a new reader could not reach the feature
// this app is now built around.
void testWallpapersOfferReachesTheAddFlow() {
  Rendered out;
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  wallpapersui::OfferModel model;
  model.count = 21;
  model.bytes = 1009302;
  wallpapersui::buildOffer(screen, model);
  bool addOwn = false;
  for (size_t i = 0; i < out.interactions.count(); ++i)
    if (out.interactions.data()[i].action == wallpapersui::ActionAddOwn) addOwn = true;
  CHECK(addOwn);
  CHECK(!out.interactions.overflowed());
}

// --- Wallpapers: the hold sheet ---------------------------------------------

void buildWallpapersSheet(Rendered& out, const wallpapersui::SheetModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  wallpapersui::buildSheet(screen, model);
}

void buildWallpapersConfirm(Rendered& out, const wallpapersui::ConfirmModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  wallpapersui::buildConfirm(screen, model);
}

bool registered(const Rendered& out, const fui::ActionId action) {
  for (size_t i = 0; i < out.interactions.count(); ++i) {
    if (out.interactions.data()[i].action == action) return true;
  }
  return false;
}

// The sheet a hold opens: it names the wallpaper, offers exactly the two things
// a tap cannot do, and says how to get out of the preview BEFORE opening it --
// the preview draws no chrome at all, so this is the only place that can.
void testWallpapersSheetOffersPreviewAndDelete() {
  Rendered out;
  wallpapersui::SheetModel model;
  model.name = "Duerer: Four Horsemen";
  buildWallpapersSheet(out, model);
  CHECK(drewText(out, "WALLPAPER"));
  CHECK(drewText(out, "Duerer: Four Horsemen"));
  CHECK(drewText(out, "PREVIEW"));
  CHECK(drewText(out, "DELETE"));
  CHECK(drewText(out, "tap it to come back"));
  CHECK(registered(out, wallpapersui::ActionPreview));
  CHECK(registered(out, wallpapersui::ActionDelete));
  // The sheet is the SAFE screen: nothing on it deletes anything. That is what
  // makes reusing its DELETE pixels for the confirm's KEEP IT sound.
  CHECK(!registered(out, wallpapersui::ActionConfirmDelete));
}

// The sheet says so when the wallpaper it is about is the one in use, because
// the delete's consequence differs for it and the user should learn that before
// the confirm rather than in it.
void testWallpapersSheetSaysWhenItIsTheOneInUse() {
  Rendered active;
  wallpapersui::SheetModel model;
  model.name = "Bauhaus";
  model.isActive = true;
  buildWallpapersSheet(active, model);
  CHECK(drewText(active, "on your sleep screen now"));

  Rendered idle;
  model.isActive = false;
  buildWallpapersSheet(idle, model);
  CHECK(!drewText(idle, "on your sleep screen now"));
}

// The confirm carries BOTH halves and says what deleting costs. The consequence
// text itself is proved over all four of its combinations in
// host-tests/wallpapers; this is that it reaches the panel at all.
void testWallpapersConfirmSaysTheCostAndOffersBoth() {
  Rendered out;
  wallpapersui::ConfirmModel model;
  model.name = "Bauhaus";
  // Held in a named local: c_str() on the temporary would dangle before the
  // builder ever read it, and the panel would draw whatever was left on the
  // stack -- which is exactly the class of bug toybox::detail::OwnedDevice
  // exists for.
  const std::string cost = wallpapers::deleteConsequence(true, true);
  model.consequence = cost.c_str();
  buildWallpapersConfirm(out, model);
  CHECK(drewText(out, "DELETE WALLPAPER"));
  CHECK(drewText(out, "Bauhaus"));
  CHECK(drewText(out, "whole set again"));
  CHECK(drewText(out, "KEEP IT"));
  CHECK(drewText(out, "DELETE IT"));
  CHECK(registered(out, wallpapersui::ActionKeep));
  CHECK(registered(out, wallpapersui::ActionConfirmDelete));
}

// A wallpaper the user added is named by its FILE, and the sheet must SHRINK
// that name rather than mark it: no Toybox cut above toybox_10 carries U+2026,
// so an ellipsis there draws as a hole and the name stops with a gap after it.
// wallcaption proves toybox::fittedTitle behaves; this proves buildSheet CALLS
// it, which is the half a helper-only test cannot see -- the builder used a
// bare fitLines at the display cut until this went in.
void testWallpapersSheetShrinksALongNameRatherThanMarkingIt() {
  const auto runFor = [](const Rendered& out, const char* needle, fui::TextStyle& style) {
    for (const auto& run : out.target.texts) {
      if (run.text.find(needle) == std::string::npos) continue;
      style = run.style;
      return true;
    }
    return false;
  };

  Rendered shortName;
  wallpapersui::SheetModel sm;
  sm.name = "Bauhaus";
  buildWallpapersSheet(shortName, sm);
  fui::TextStyle shortStyle{};
  CHECK(runFor(shortName, "Bauhaus", shortStyle));
  CHECK(shortStyle.font == fui::FONT_SLOT_TITLE);  // a name that fits keeps the display cut

  Rendered longName;
  const char* huge = "supercalifragilisticexpialidociouswallpaperfromaphone";
  sm.name = huge;
  buildWallpapersSheet(longName, sm);
  fui::TextStyle longStyle{};
  bool found = false;
  std::string drawn;
  for (const auto& run : longName.target.texts) {
    if (run.text.compare(0, 6, "superc") != 0) continue;
    longStyle = run.style;
    drawn = run.text;
    found = true;
  }
  CHECK(found);
  // Either it kept the whole name (by stepping down), or it marked it -- and if
  // it marked it, only in the one cut that can draw the mark.
  CHECK(drawn == huge || longStyle.font == fui::FONT_SLOT_SMALL);
  // It must not still be sitting on the display cut untouched and overflowing.
  CHECK(!(drawn == huge && longStyle.font == fui::FONT_SLOT_TITLE));
}

// The whole defence against same-pixel-different-action, asserted on the rects
// the builders actually draw into rather than on the ones they were meant to.
// wallcaption proves the same identity against the published helpers; this
// proves the SHEET AND THE CONFIRM USE THEM, which is the half a helper-only
// test cannot see.
void testWallpapersConfirmReusesTheSheetsDeletePixelsForItsSafeHalf() {
  const fui::DeviceContext ctx = device();
  const fui::Rect sheetDelete = wallpapersui::sheetDeleteRect(ctx);
  const fui::Rect kill = wallpapersui::confirmDeleteRect(ctx);

  const auto rectOf = [](const Rendered& out, fui::ActionId action, fui::Rect& found) {
    for (size_t i = 0; i < out.interactions.count(); ++i) {
      if (out.interactions.data()[i].action != action) continue;
      found = out.interactions.data()[i].rect;
      return true;
    }
    return false;
  };

  Rendered sheet;
  wallpapersui::SheetModel sm;
  sm.name = "Bauhaus";
  buildWallpapersSheet(sheet, sm);
  fui::Rect drawnSheetDelete{};
  CHECK(rectOf(sheet, wallpapersui::ActionDelete, drawnSheetDelete));
  CHECK(drawnSheetDelete.x == sheetDelete.x && drawnSheetDelete.y == sheetDelete.y &&
        drawnSheetDelete.width == sheetDelete.width && drawnSheetDelete.height == sheetDelete.height);

  Rendered confirm;
  wallpapersui::ConfirmModel cm;
  cm.name = "Bauhaus";
  cm.consequence = "x";
  buildWallpapersConfirm(confirm, cm);
  fui::Rect drawnKeep{};
  fui::Rect drawnKill{};
  CHECK(rectOf(confirm, wallpapersui::ActionKeep, drawnKeep));
  CHECK(rectOf(confirm, wallpapersui::ActionConfirmDelete, drawnKill));

  // A second press of the pixels that opened this screen CANCELS.
  CHECK(drawnKeep.x == drawnSheetDelete.x && drawnKeep.y == drawnSheetDelete.y &&
        drawnKeep.width == drawnSheetDelete.width && drawnKeep.height == drawnSheetDelete.height);
  // And the destructive button is somewhere else entirely.
  CHECK(drawnKill.y == kill.y);
  CHECK(!(drawnKill.y < drawnSheetDelete.y + drawnSheetDelete.height &&
          drawnSheetDelete.y < drawnKill.y + drawnKill.height));
}

// The layout is DERIVED now (positions hang off screen.body().y and off each
// other) rather than written as ~100 absolute panel literals. This pins the
// result of that derivation to the exact coordinates the literals used to
// produce, so a cursor-arithmetic slip is a red suite rather than a screen that
// looks nearly right; and it checks the one property the derivation buys that
// the old literals could not -- the front door rect tracks the content top.
void testWavelengthLayoutIsDerivedNotAbsolute() {
  const auto hasFill = [](const Rendered& r, int16_t x, int16_t y, int16_t w, int16_t h) {
    for (const fui::Rect& f : r.target.fills)
      if (f.x == x && f.y == y && f.width == w && f.height == h) return true;
    return false;
  };
  const int16_t R = toybox::kRule;

  // The front door button derives from the content top: at top 0 it is where the
  // literal put it, and shifting the content top shifts it by the same amount.
  // This is what lets a later contentTop sweep move the whole screen without
  // touching this rect by hand.
  const fui::Rect fd0 = wavelengthui::frontDoorPlayRect(480, 0);
  CHECK(fd0.x == 16 && fd0.y == 530 && fd0.width == 448 && fd0.height == 66);
  const fui::Rect fd30 = wavelengthui::frontDoorPlayRect(480, 30);
  CHECK(fd30.y == 560 && fd30.height == 66);

  {  // Menu, session running: rule, ornament frame, and the three stacked buttons.
    Rendered out;
    const fui::DeviceContext ctx = device();
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(out.target, ctx, noInput, out.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    wavelengthui::MenuModel m;
    m.sessionInProgress = true;
    m.sessionRound = 7;
    m.sessionTotal = 8;
    m.sessionScored = 5;
    wavelengthui::renderMenu(screen, m);
    CHECK(hasFill(out, 16, 190, 448, R));                               // the rule under the session line
    CHECK(hasFill(out, 16, 296, 14, 4));                                // the ornament's top-left bracket arm
    CHECK(out.tap(240, 563).action == wavelengthui::ActionStartRound);  // PLAY, y 530..596
    CHECK(out.tap(240, 639).action == wavelengthui::ActionHowTo);       // HOW TO PLAY, y 612..666
    CHECK(out.tap(240, 701).action == wavelengthui::ActionEndSession);  // score sheet, y 674..728
  }
  {  // Resume: two rules, the shared CARRY ON rect, and START A NEW GAME below all.
    Rendered out;
    const fui::DeviceContext ctx = device();
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(out.target, ctx, noInput, out.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    wavelengthui::ResumeModel m;
    m.roundNumber = 3;
    m.total = 8;
    m.scored = 5;
    m.roundInFlight = true;
    m.minutesAgo = 12;
    wavelengthui::renderResume(screen, m);
    CHECK(hasFill(out, 16, 126, 448, R));
    CHECK(hasFill(out, 16, 246, 448, R));
    CHECK(out.tap(240, 563).action == wavelengthui::ActionCarryOn);     // shares the front door rect
    CHECK(out.tap(240, 763).action == wavelengthui::ActionStartFresh);  // y 736..790
  }
  {  // Summary: the divider rule, the play button and the ending button.
    Rendered out;
    const fui::DeviceContext ctx = device();
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(out.target, ctx, noInput, out.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    wavelengthui::SummaryModel m;
    m.rounds = 7;
    m.total = 19;
    m.averageTenths = 27;
    m.abandoned = 2;
    m.nextRound = 8;
    wavelengthui::renderSummary(screen, m);
    CHECK(hasFill(out, 16, 252, 448, R));
    CHECK(hasFill(out, 16, 434, 14, 4));                                 // ornament frame at its floor height
    CHECK(out.tap(240, 641).action == wavelengthui::ActionKeepPlaying);  // y 612..670
    CHECK(out.tap(240, 763).action == wavelengthui::ActionNewSession);   // y 736..790
  }
  {  // Pause: the two rules and RESUME between them, the grid unchanged.
    Rendered out;
    const fui::DeviceContext ctx = device();
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(out.target, ctx, noInput, out.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    wavelengthui::PauseModel m;
    m.roundNumber = 4;
    m.total = 11;
    m.abandoned = 2;
    wavelengthui::renderPause(screen, m);
    CHECK(hasFill(out, 16, 126, 448, R));
    CHECK(hasFill(out, 16, 440, 448, R));
    CHECK(out.tap(240, 376).action == wavelengthui::ActionResume);  // y 340..412
  }
}

// The front door's dimmed score button used to promise "SEE THE SCORE SO FAR"
// even with no session, so the dimming read as a broken button rather than an
// unavailable one -- it named a score that did not exist. The label is honest in
// both states now, at the same rect so the layout still does not jump.
void testWavelengthNoSessionScoreButtonIsHonest() {
  const auto build = [](Rendered& out, bool sessionInProgress) {
    const fui::DeviceContext ctx = device();
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(out.target, ctx, noInput, out.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    wavelengthui::MenuModel m;
    m.sessionInProgress = sessionInProgress;
    m.sessionRound = 7;
    m.sessionTotal = 8;
    m.sessionScored = 5;
    wavelengthui::renderMenu(screen, m);
  };

  Rendered none;
  build(none, false);
  // No score exists, so the button must not claim to show one, and pressing it
  // does nothing.
  CHECK(!none.target.drew("SEE THE SCORE SO FAR"));
  CHECK(none.target.drew("NO SCORE YET"));
  CHECK(none.tap(240, 701).action == fui::NO_ACTION);

  Rendered live;
  build(live, true);
  // With a session the label is true again and the button acts.
  CHECK(live.target.drew("SEE THE SCORE SO FAR"));
  CHECK(!live.target.drew("NO SCORE YET"));
  CHECK(live.tap(240, 701).action == wavelengthui::ActionEndSession);

  // Same rect in both states: the dimmed control holds its place, no jump.
  const FakeTarget::TextRun* off = none.target.find("NO SCORE YET");
  const FakeTarget::TextRun* on = live.target.find("SEE THE SCORE SO FAR");
  CHECK(off != nullptr && on != nullptr);
  if (off && on) CHECK(off->rect.y == on->rect.y && off->rect.height == on->rect.height);
}

// Icons earn their place only if they cost no text. Every mark this game draws
// sits in an empty margin; this renders the icon-bearing screens (at whatever
// WL_ICONS level is compiled) and asserts no icon bitmap lands on a text run's
// ink. It fails loudly on the exact mistake a first megaphone made -- an icon in
// the margin left of a centred title, merged into its first letters.
void testWavelengthIconsClearOfText() {
  const auto inkOf = [](const FakeTarget::TextRun& run) {
    const int16_t measured = static_cast<int16_t>(run.text.size() * 10);
    const int16_t w = measured < run.rect.width ? measured : run.rect.width;
    int16_t x = run.rect.x;
    if (run.style.align == fui::TextAlign::Right)
      x = static_cast<int16_t>(run.rect.x + run.rect.width - w);
    else if (run.style.align == fui::TextAlign::Center)
      x = static_cast<int16_t>(run.rect.x + (run.rect.width - w) / 2);
    return fui::Rect{x, run.rect.y, w, run.rect.height};
  };
  const auto overlaps = [](const fui::Rect& a, const fui::Rect& b) {
    return a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height && b.y < a.y + a.height;
  };
  struct Case {
    const char* name;
    void (*build)(Rendered&);
  };
  static const Case kCases[] = {
      {"menu, session",
       [](Rendered& out) {
         const fui::DeviceContext ctx = device();
         const fui::InputSnapshot noInput{};
         toybox::Frame frame(out.target, ctx, noInput, out.interactions);
         toybox::Screen screen(frame, toybox::themeTokens());
         wavelengthui::MenuModel m;
         m.sessionInProgress = true;
         m.sessionRound = 7;
         m.sessionTotal = 8;
         m.sessionScored = 5;
         wavelengthui::renderMenu(screen, m);
       }},
      {"pass",
       [](Rendered& out) {
         const fui::DeviceContext ctx = device();
         const fui::InputSnapshot noInput{};
         toybox::Frame frame(out.target, ctx, noInput, out.interactions);
         toybox::Screen screen(frame, toybox::themeTokens());
         wavelengthui::PassModel m;
         m.roundNumber = 3;
         m.total = 8;
         wavelengthui::renderPassLeft(screen, m);
       }},
      {"peek, not revealed",
       [](Rendered& out) {
         const fui::DeviceContext ctx = device();
         const fui::InputSnapshot noInput{};
         toybox::Frame frame(out.target, ctx, noInput, out.interactions);
         toybox::Screen screen(frame, toybox::themeTokens());
         wavelengthui::PeekModel m;
         m.spectrum = wavelengthui::Spectrum{"FLEXIBLE", "INFLEXIBLE"};
         m.target = 12;
         wavelengthui::renderPeek(screen, m);
       }},
      {"reveal, wide verdict",
       [](Rendered& out) {
         const fui::DeviceContext ctx = device();
         const fui::InputSnapshot noInput{};
         toybox::Frame frame(out.target, ctx, noInput, out.interactions);
         toybox::Screen screen(frame, toybox::themeTokens());
         wavelengthui::RevealModel m;
         m.spectrum = wavelengthui::Spectrum{"HOT", "COLD"};
         m.guess = 1;
         m.target = 18;  // miss 17 -> "SEVENTEEN OFF", the deck's widest verdict
         m.roundNumber = 5;
         m.total = 12;
         wavelengthui::renderReveal(screen, m);
       }},
      {"summary",
       [](Rendered& out) {
         const fui::DeviceContext ctx = device();
         const fui::InputSnapshot noInput{};
         toybox::Frame frame(out.target, ctx, noInput, out.interactions);
         toybox::Screen screen(frame, toybox::themeTokens());
         wavelengthui::SummaryModel m;
         m.rounds = 7;
         m.total = 19;
         m.averageTenths = 27;
         m.nextRound = 8;
         wavelengthui::renderSummary(screen, m);
       }},
  };
  for (const Case& c : kCases) {
    Rendered out;
    c.build(out);
    for (const FakeTarget::Blit& b : out.target.blits) {
      for (const FakeTarget::TextRun& t : out.target.texts) {
        if (!overlaps(b.rect, inkOf(t))) continue;
        std::printf("  %s: an icon at (%d,%d %dx%d) lands on \"%s\"\n", c.name, b.rect.x, b.rect.y, b.rect.width,
                    b.rect.height, t.text.c_str());
        CHECK(false);
      }
    }
  }
}

// ------------------------------------------------------------------ Wikipedia

void buildWikiSearch(Rendered& out, const wikiui::SearchModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  wikiui::buildSearch(screen, model);
}

fui::Rect buildWikiArticleChrome(Rendered& out, const wikiui::ArticleChromeModel& model,
                                 const wikiui::ArticleFooterModel& footer) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  const fui::Rect page = wikiui::buildArticleChrome(screen, model);
  wikiui::buildArticleFooter(screen, footer);
  return page;
}

int buildWikiContents(Rendered& out, const wikiui::ContentsModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  return wikiui::buildContents(screen, model);
}

fui::Rect buildWikiInstall(Rendered& out, const wikiui::InstallModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  return wikiui::buildInstall(screen, model);
}

fui::ActionEvent tapRun(Rendered& out, const FakeTarget::TextRun* run) {
  return out.tap(run->rect.x + run->rect.width / 2, run->rect.y + run->rect.height / 2);
}

// The home with nothing typed: the doors back in. With a query: the matches,
// each carrying its row, and the eighth still on the panel above the keyboard.
void testWikipediaSearchRowsCarryTheirIndex() {
  wikiui::SearchModel model;
  model.query = "new y";
  static const char* kTitles[wikiui::kMaxResults] = {"New Year",        "New York",        "New York City",
                                                     "New York Giants", "New York Knicks", "New York Mets",
                                                     "New York Times",  "New Yorker"};
  for (int i = 0; i < wikiui::kMaxResults; ++i) model.results[i].title = kTitles[i];
  model.resultCount = wikiui::kMaxResults;
  // The keyboard's real height on the panel: rows of a thumb's height fit
  // eight matches above it and not one more.
  model.keyboardHeight = 252;
  {
    Rendered out;
    buildWikiSearch(out, model);
    CHECK(out.target.drew("WIKIPEDIA"));
    CHECK(out.target.drew("new y"));
    CHECK(out.target.drew("New Yorker"));
    CHECK(!out.target.drew("RANDOM ARTICLE"));
    for (int i = 0; i < wikiui::kMaxResults; ++i) {
      const FakeTarget::TextRun* row = out.target.find(kTitles[i]);
      CHECK(row != nullptr);
      if (row == nullptr) continue;
      CHECK(row->rect.bottom() <= 800 - 252);
      const fui::ActionEvent event = tapRun(out, row);
      CHECK(event.action == wikiui::ActionResult);
      CHECK(event.value == i);
    }
    const FakeTarget::TextRun* clear = out.target.find("X");
    CHECK(clear != nullptr);
    if (clear != nullptr) CHECK(tapRun(out, clear).action == wikiui::ActionClear);
  }
  // Nothing typed.
  wikiui::SearchModel home;
  home.continueTitle = "Photosynthesis";
  home.recent[0].title = "Photosynthesis";
  home.recent[1].title = "Ray Charles";
  home.recentCount = 2;
  home.footer = "7,238,251 ARTICLES, MAY 2026";
  home.partsLine = "3 OF 46 PARTS ON THE CARD";
  home.keyboardHeight = 252;
  {
    Rendered out;
    buildWikiSearch(out, home);
    CHECK(out.target.drew("SEARCH WIKIPEDIA"));
    CHECK(out.target.drew("RANDOM ARTICLE"));
    CHECK(out.target.drew("CONTINUE"));
    CHECK(out.target.drew("RECENT"));
    CHECK(out.target.drew("7,238,251 ARTICLES, MAY 2026"));
    const FakeTarget::TextRun* count = out.target.find("7,238,251 ARTICLES, MAY 2026");
    CHECK(count != nullptr);
    if (count != nullptr) CHECK(count->rect.bottom() <= 800 - 252);
    const FakeTarget::TextRun* random = out.target.find("RANDOM ARTICLE");
    CHECK(random != nullptr && tapRun(out, random).action == wikiui::ActionRandom);
    const FakeTarget::TextRun* recent = out.target.find("Ray Charles");
    CHECK(recent != nullptr);
    if (recent != nullptr) {
      const fui::ActionEvent event = tapRun(out, recent);
      CHECK(event.action == wikiui::ActionRecent && event.value == 1);
    }
    const FakeTarget::TextRun* parts = out.target.find("3 OF 46 PARTS ON THE CARD");
    CHECK(parts != nullptr && tapRun(out, parts).action == wikiui::ActionInstall);
    // The trail can be emptied from its own caption (#372).
    const FakeTarget::TextRun* clearRecent = out.target.find("CLEAR");
    CHECK(clearRecent != nullptr);
    if (clearRecent != nullptr && recent != nullptr) {
      CHECK(tapRun(out, clearRecent).action == wikiui::ActionClearRecent);
      CHECK(clearRecent->rect.bottom() <= recent->rect.y);
      // Just under the caption is the first row, not CLEAR.
      const fui::ActionEvent first = out.tap(clearRecent->rect.x, clearRecent->rect.bottom() + 6);
      CHECK(first.action == wikiui::ActionRecent);
    }
    // The count line is the way to a newer pack too, complete or not.
    const FakeTarget::TextRun* countLine = out.target.find(home.footer);
    CHECK(countLine != nullptr && tapRun(out, countLine).action == wikiui::ActionInstall);
  }
  // No trail, no CLEAR.
  {
    wikiui::SearchModel empty = home;
    empty.recentCount = 0;
    Rendered out;
    buildWikiSearch(out, empty);
    CHECK(!out.target.drew("RECENT"));
    CHECK(!out.target.drew("CLEAR"));
  }
  // More matches than the panel holds: the last line says so, above the keys.
  wikiui::SearchModel more = model;
  more.moreResults = true;
  {
    Rendered out;
    buildWikiSearch(out, more);
    const FakeTarget::TextRun* keep = out.target.find("KEEP TYPING FOR MORE");
    CHECK(keep != nullptr);
    if (keep != nullptr) CHECK(keep->rect.bottom() <= 800 - 252);
  }
  // A title is never elided: one too wide for the row wraps, and the row grows
  // to hold it, so the match under it starts lower.
  wikiui::SearchModel wide;
  wide.query = "list";
  wide.results[0].title = "List of countries and dependencies by population density (United Nations)";
  wide.results[1].title = "List of lists";
  wide.resultCount = 2;
  wide.keyboardHeight = 252;
  {
    Rendered out;
    buildWikiSearch(out, wide);
    const FakeTarget::TextRun* longRow = out.target.find(wide.results[0].title);
    const FakeTarget::TextRun* nextRow = out.target.find("List of lists");
    CHECK(longRow != nullptr && nextRow != nullptr);
    if (longRow != nullptr && nextRow != nullptr) {
      CHECK(longRow->style.maxLines == 2);
      CHECK(longRow->rect.height == 2 * out.target.lineHeight(toybox::kBodyFont));
      CHECK(out.target.measureText(longRow->style.font, longRow->text.c_str(), longRow->style).width >
            longRow->rect.width);
      CHECK(nextRow->rect.y > longRow->rect.bottom());
      CHECK(nextRow->style.maxLines == 1);
    }
  }
  // Nothing read yet: the card is there, dimmed, and not a target.
  wikiui::SearchModel fresh;
  fresh.footer = "49,715 ARTICLES, MAY 2026";
  {
    Rendered out;
    buildWikiSearch(out, fresh);
    CHECK(out.target.drew("CONTINUE"));
    CHECK(out.target.drew("Open any article and it waits here."));
    const FakeTarget::TextRun* waits = out.target.find("Open any article and it waits here.");
    CHECK(waits != nullptr);
    if (waits != nullptr) CHECK(tapRun(out, waits).action != wikiui::ActionContinue);
    CHECK(out.target.drew("RANDOM ARTICLE"));
    CHECK(!out.target.drew("X"));
    // A complete pack is no dead end: the count line opens the install screen,
    // and says so on its own line (the count plus "GET NEWER" did not fit one).
    const FakeTarget::TextRun* door = out.target.find(fresh.footer);
    CHECK(door != nullptr && tapRun(out, door).action == wikiui::ActionInstall);
    const FakeTarget::TextRun* hint = out.target.find("TAP HERE FOR A NEWER PACK");
    CHECK(hint != nullptr && tapRun(out, hint).action == wikiui::ActionInstall);
    if (door != nullptr && hint != nullptr) CHECK(hint->rect.y > door->rect.y);
  }
  // The keyboard up with nothing typed: the doors stay, and the boxed X at
  // the field's end is what puts the keyboard down.
  wikiui::SearchModel raised;
  raised.continueTitle = "Photosynthesis";
  raised.keyboardHeight = 252;
  {
    Rendered out;
    buildWikiSearch(out, raised);
    CHECK(out.target.drew("RANDOM ARTICLE"));
    const FakeTarget::TextRun* x = out.target.find("X");
    CHECK(x != nullptr);
    if (x != nullptr) CHECK(tapRun(out, x).action == wikiui::ActionClear);
  }
  // A query with nothing under it says so instead of showing an empty panel.
  wikiui::SearchModel miss;
  miss.query = "qzx";
  miss.noMatch = true;
  miss.keyboardHeight = 300;
  {
    Rendered out;
    buildWikiSearch(out, miss);
    CHECK(out.target.drew("No article with that name"));
  }
}

// The band carries CONTENTS, the footer the page and the section, and the
// rect handed back for the page clears both.
void testWikipediaArticleChromeLeavesThePageItsRoom() {
  wikiui::ArticleChromeModel model;
  model.title = "Photosynthesis";
  wikiui::ArticleFooterModel footer;
  footer.left = "12 of 87";
  footer.right = "Light-dependent reactions";
  Rendered out;
  const fui::Rect page = buildWikiArticleChrome(out, model, footer);
  CHECK(out.target.drew("Photosynthesis"));
  CHECK(out.target.drew("12 of 87"));
  CHECK(out.target.drew("Light-dependent reactions"));
  CHECK(page.y >= toybox::kChromeHeight);
  CHECK(page.height > 600);
  // CONTENTS is the list icon in a square at the band's right end.
  CHECK(out.tap(480 - 16 - 30, toybox::kHeaderHeight / 2).action == wikiui::ActionContents);
  const FakeTarget::TextRun* footerRun = out.target.find("12 of 87");
  CHECK(footerRun != nullptr);
  if (footerRun != nullptr) {
    CHECK(footerRun->rect.y >= page.bottom());
    // The footer's line box ends above the glass: the small cut's descenders
    // once ran off row 799 of the panel.
    CHECK(footerRun->rect.height == out.target.lineHeight(toybox::kSmallFont));
    CHECK(footerRun->rect.bottom() <= 800 - toybox::kGutter);
  }
  // The band's leading chevron is the way back.
  CHECK(out.tap(6 + 20, toybox::kHeaderHeight / 2).action == wikiui::ActionPrevious);
  // The title is bold at the reading size when it fits one line; a longer one
  // is two lines of the small cut, drawn whole.
  const FakeTarget::TextRun* title = out.target.find("Photosynthesis");
  CHECK(title != nullptr);
  if (title != nullptr) {
    CHECK(title->style.bold);
    CHECK(title->style.maxLines == 1);
    CHECK(title->style.font == toybox::kDisplayFont);
  }
  wikiui::ArticleChromeModel wide;
  wide.title = "Transition from Ming to Qing (1618)";
  Rendered two;
  buildWikiArticleChrome(two, wide, footer);
  const FakeTarget::TextRun* wideRun = two.target.find(wide.title);
  CHECK(wideRun != nullptr);
  if (wideRun != nullptr) {
    CHECK(two.target.measureText(wideRun->style.font, wideRun->text.c_str(), wideRun->style).width >
          wideRun->rect.width);
    CHECK(wideRun->style.maxLines == 2);
    CHECK(wideRun->style.font == toybox::kSmallFont);
    CHECK(wideRun->style.bold);
  }
}

// The article band's two chips mirror each other, and the progress band at
// the foot keeps the page's margin above the glass. The back chip sat 4px from
// the left edge beside a contents chip 12px from the right, and the progress
// band 4px from the bottom.
void testWikipediaArticleChromeKeepsItsMargins() {
  wikiui::ArticleChromeModel model;
  model.title = "Photosynthesis";
  model.back = true;
  model.contents = true;
  wikiui::ArticleFooterModel footer;
  footer.left = "12 of 87";
  footer.right = "Light-dependent reactions";
  footer.page = 12;
  footer.total = 87;
  Rendered out;
  buildWikiArticleChrome(out, model, footer);
  int leftChip = 480;
  int rightChip = -1;
  for (const auto& stroke : out.target.strokes) {
    if (stroke.rect.bottom() > toybox::kHeaderHeight) continue;
    leftChip = std::min<int>(leftChip, stroke.rect.x);
    rightChip = std::max<int>(rightChip, stroke.rect.right());
  }
  CHECK(leftChip < 60 && rightChip > 420);
  CHECK(leftChip == 480 - rightChip);
  CHECK(out.tap(leftChip + 20, toybox::kHeaderHeight / 2).action == wikiui::ActionPrevious);
  int barBottom = -1;
  for (const auto& fill : out.target.fills) {
    if (fill.y > 700 && fill.height >= 1 && fill.height <= 5) barBottom = std::max<int>(barBottom, fill.bottom());
  }
  CHECK(barBottom > 700);
  CHECK(barBottom <= 800 - toybox::kMargin);
}

// The recent trail is divided, not underlined: the last row's own rule sat 8px
// over the count line's hairline and read as a double line.
void testWikipediaRecentTrailIsDivided() {
  wikiui::SearchModel home;
  home.continueTitle = "Photosynthesis";
  static const char* kRecent[] = {"Ray Charles", "Polish-Russian War (1654-1667)", "Kluane", "Bern", "Tokyo"};
  for (int i = 0; i < 5; ++i) home.recent[i].title = kRecent[i];
  home.recentCount = 5;
  home.footer = "50,034 ARTICLES, MAY 2026";
  Rendered out;
  buildWikiSearch(out, home);
  const FakeTarget::TextRun* caption = out.target.find("RECENT");
  const FakeTarget::TextRun* count = out.target.find(home.footer);
  CHECK(caption != nullptr && count != nullptr);
  if (caption == nullptr || count == nullptr) return;
  std::vector<int> rules;
  for (const auto& fill : out.target.fills) {
    if (fill.height == toybox::kHairline && fill.width > 300) rules.push_back(fill.y);
  }
  std::sort(rules.begin(), rules.end());
  int rows = 0;
  for (int i = 0; i < 5; ++i) rows += out.target.find(kRecent[i]) != nullptr ? 1 : 0;
  CHECK(rows >= 2);
  int between = 0;
  for (const int y : rules) between += y > caption->rect.bottom() && y < count->rect.y - 8 ? 1 : 0;
  CHECK(between == rows - 1);
  for (size_t i = 1; i < rules.size(); ++i) CHECK(rules[i] - rules[i - 1] >= toybox::kGutter);
}

// The article band's title is chosen -- one line of the display cut, or two of
// the small one -- against the room the band will really give it. The choice
// was made before toybox::headerBand() moved the back chip 12px in, so it
// counted 8px the title never got: a title in that 8px was sent to one line,
// found too wide there, and drawn shortened and marked instead of wrapping
// whole (#340 review).
void testWikipediaArticleTitleFitsTheRoomItGets() {
  int windows = 0;
  for (int16_t charW = 7; charW <= 13; ++charW) {
    for (int n = 20; n <= 60; ++n) {
      // Words, so a title too wide for one line has somewhere to wrap.
      std::string title;
      for (int i = 0; i < n; ++i) title += (i % 5 == 4) ? ' ' : 'x';
      wikiui::ArticleChromeModel model;
      model.title = title.c_str();
      model.back = true;
      model.contents = true;
      wikiui::ArticleFooterModel footer;
      Rendered out;
      out.target.charW = charW;
      buildWikiArticleChrome(out, model, footer);
      const FakeTarget::TextRun* run = nullptr;
      for (const auto& text : out.target.texts) {
        if (text.rect.bottom() <= toybox::kHeaderHeight && text.text.find('x') != std::string::npos) run = &text;
      }
      if (run == nullptr) {
        ++checksFailed;
        std::printf("FAIL wiki title: %d chars at %dpx drew no title\n", n, charW);
        continue;
      }
      ++checksRun;
      const int16_t width = out.target.measureText(run->style.font, title.c_str(), run->style).width;
      if (run->style.maxLines <= 1 && width > run->rect.width - 8 && width <= run->rect.width + 8) ++windows;
      // One line only when the whole title fits it. A title the band's room
      // cannot hold on one line goes to the two-line cut -- where a title
      // past two lines takes the running head's one permitted cut, which is
      // the rule above and not this one.
      const bool oneLine = run->style.maxLines <= 1;
      if (oneLine && (run->text != title || width > run->rect.width)) {
        ++checksFailed;
        std::printf("FAIL wiki title: %d chars at %dpx drew %d chars in font %d (%d lines, %dpx in %dpx)\n", n, charW,
                    static_cast<int>(run->text.size()), static_cast<int>(run->style.font), run->style.maxLines, width,
                    run->rect.width);
      }
    }
  }
  // The sweep reaches titles within 8px either side of the room, or it proves
  // nothing about the 8px it is here for.
  CHECK(windows > 0);
}

void testWikipediaContentsRowsCarryTheHeading() {
  static const char* kHeadings[] = {"Quick facts",     "Overview",    "Light-dependent reactions",
                                    "Carbon fixation", "History",     "Evolution",
                                    "Research",        "See also",    "Gallery",
                                    "Notes",           "Sources",     "Bibliography",
                                    "External links",  "Fourteenth",  "Fifteenth",
                                    "Sixteenth",       "Seventeenth", "Eighteenth",
                                    "Nineteenth",      "Twentieth"};
  static const int kPages[] = {0, 1, 3, 6, 9, 12, 15, 18, 21, 24, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
  wikiui::ContentsModel model;
  model.title = "Photosynthesis";
  model.headings = kHeadings;
  model.pages = kPages;
  model.count = 20;
  model.current = 2;
  Rendered out;
  // As many rows as fit above the window line, and not one more: the rest
  // wait for the next window.
  const int shown = buildWikiContents(out, model);
  CHECK(shown >= 12 && shown < 20);
  CHECK(out.target.drew("CLOSE"));
  CHECK(out.target.drew("Carbon fixation"));
  CHECK(out.target.drew(kHeadings[shown - 1]));
  CHECK(!out.target.drew(kHeadings[shown]));
  char where[32];
  snprintf(where, sizeof(where), "1-%d of 20", shown);
  CHECK(out.target.drew(where));
  CHECK(out.target.drew("MORE >"));
  const FakeTarget::TextRun* lastRow = out.target.find(kHeadings[shown - 1]);
  CHECK(lastRow != nullptr);
  if (lastRow != nullptr) CHECK(lastRow->rect.bottom() <= 800 - 40);
  // Each row carries its page, 1-based, and none while the layout has not
  // reached it; the section the page is in is set in the bold slot, clear of
  // the bar in the margin.
  CHECK(out.target.drew("4"));
  CHECK(out.target.drew("25"));
  CHECK(!out.target.drew("0"));
  const FakeTarget::TextRun* here = out.target.find("Light-dependent reactions");
  const FakeTarget::TextRun* other = out.target.find("Overview");
  CHECK(here != nullptr && other != nullptr);
  if (here != nullptr && other != nullptr) {
    CHECK(here->style.font == toybox::kDisplayFont);
    CHECK(other->style.font == toybox::kBodyFont);
    CHECK(here->rect.x >= 32);
    CHECK(here->rect.x == other->rect.x);
  }
  const FakeTarget::TextRun* more = out.target.find("MORE >");
  CHECK(more != nullptr && tapRun(out, more).action == wikiui::ActionMore);
  const FakeTarget::TextRun* row = out.target.find("Carbon fixation");
  CHECK(row != nullptr);
  if (row != nullptr) {
    const fui::ActionEvent event = tapRun(out, row);
    CHECK(event.action == wikiui::ActionHeading && event.value == 3);
  }
  const FakeTarget::TextRun* close = out.target.find("CLOSE");
  CHECK(close != nullptr && tapRun(out, close).action == wikiui::ActionClose);
}

// The address first, a square for the code, and the cable's state in words.
void testWikipediaInstallSaysTheAddressFirst() {
  wikiui::InstallModel model;
  model.url = "crossplay.ma-r-s.com/wikipedia";
  Rendered out;
  const fui::Rect qr = buildWikiInstall(out, model);
  CHECK(out.target.drew("GET WIKIPEDIA"));
  // The address has no space to wrap at, so as one run it ended in an
  // ellipsis on the panel: the host and the path are two whole lines.
  CHECK(!out.target.drew("crossplay.ma-r-s.com/wikipedia"));
  CHECK(qr.width == qr.height && qr.width >= 200);
  const FakeTarget::TextRun* url = out.target.find("crossplay.ma-r-s.com");
  const FakeTarget::TextRun* path = out.target.find("/wikipedia");
  CHECK(url != nullptr && path != nullptr);
  if (url != nullptr && path != nullptr) {
    CHECK(url->rect.y < qr.y);
    CHECK(path->rect.y == url->rect.y + out.target.lineHeight(toybox::kBodyFont));
    // The reading face, bold, one line each.
    CHECK(url->style.font == toybox::kBodyFont && path->style.font == toybox::kBodyFont);
    CHECK(url->style.bold && path->style.bold);
    CHECK(url->style.maxLines == 1 && path->style.maxLines == 1);
    CHECK(url->rect.height == out.target.lineHeight(toybox::kBodyFont));
  }
  // Each sentence is as tall as its words wrap to, in lines of the face.
  const FakeTarget::TextRun* open = out.target.find("Open this in Chrome or Edge on a computer.");
  CHECK(open != nullptr);
  if (open != nullptr) {
    CHECK(open->rect.height == open->style.maxLines * out.target.lineHeight(toybox::kBodyFont));
  }
  // No time on the device: it was "About ten minutes" for every language and
  // route, and the page now works one out per language (14 minutes for
  // English by cable, 12 for German) and shows it beside the choice.
  for (const auto& run : out.target.texts) {
    check(run.text.find("minute") == std::string::npos && run.text.find("hour") == std::string::npos,
          "the install screen states no time", __LINE__);
  }
  CHECK(!out.target.drew("TRY AGAIN"));
  model.stage = wikiui::InstallModel::Stage::Failed;
  Rendered failed;
  buildWikiInstall(failed, model);
  const FakeTarget::TextRun* retry = failed.target.find("TRY AGAIN");
  CHECK(retry != nullptr && tapRun(failed, retry).action == wikiui::ActionRetry);
}

// --- Wikipedia in more than one language ------------------------------------

void buildWikiChooser(Rendered& out, const wikiui::ChooserModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  wikiui::buildChooser(screen, model);
}

// Two packs on the card: a card each, the one opened last filled, each card
// naming its language and the article it was left on, a tap on a card
// opening that pack and ADD A LANGUAGE opening the install screen.
void testWikipediaChooserCardsOpenTheirPack() {
  wikiui::ChooserModel model;
  model.count = 2;
  model.rows[0] = {"English", "EN", "50,034 ARTICLES, MAY 2026", "Photosynthesis"};
  model.rows[1] = {"Deutsch", "DE", "50,000 ARTICLES, OCTOBER 2026", "Johann Wolfgang von Goethe"};
  model.last = 1;
  Rendered out;
  buildWikiChooser(out, model);
  CHECK(out.target.drew("WIKIPEDIA"));
  for (int i = 0; i < 2; ++i) {
    const FakeTarget::TextRun* name = out.target.find(model.rows[i].name);
    const FakeTarget::TextRun* waits = out.target.find(model.rows[i].continueTitle);
    CHECK(name != nullptr && waits != nullptr && out.target.drew(model.rows[i].detail));
    if (name == nullptr || waits == nullptr) continue;
    // the language's own name is in the reading face, whose letters reach
    // past ASCII; the app's caps cut does not
    CHECK(name->style.font == toybox::kBodyFont && name->style.bold);
    const fui::ActionEvent byName = tapRun(out, name);
    const fui::ActionEvent byTitle = tapRun(out, waits);
    CHECK(byName.action == wikiui::ActionPack && byName.value == i);
    CHECK(byTitle.action == wikiui::ActionPack && byTitle.value == i);
    CHECK(waits->rect.y > name->rect.y);
    // paper ink on the filled card, black on the outlined one
    CHECK((name->style.color == fui::Color::White) == (i == model.last));
  }
  const FakeTarget::TextRun* add = out.target.find("ADD A LANGUAGE");
  CHECK(add != nullptr && tapRun(out, add).action == wikiui::ActionInstall);
  // nothing tappable reaches under the glass
  for (size_t i = 0; i < out.interactions.count(); ++i) {
    CHECK(out.interactions.data()[i].rect.bottom() <= 800);
  }
  // a card never opened says so instead of naming nothing
  wikiui::ChooserModel fresh = model;
  fresh.rows[1].continueTitle = nullptr;
  fresh.last = -1;
  Rendered blank;
  buildWikiChooser(blank, fresh);
  CHECK(blank.target.drew("Nothing opened yet."));
}

// The most packs the chooser lists all fit: with no room for every card's
// article, the cards drop the article line, never a language.
void testWikipediaChooserFitsEveryPack() {
  wikiui::ChooserModel model;
  static const char* kNames[wikiui::kMaxPacks] = {"English", "Deutsch",  "Français",
                                                  "Español", "Italiano", "Nederlands"};
  model.count = wikiui::kMaxPacks;
  for (int i = 0; i < wikiui::kMaxPacks; ++i) {
    model.rows[i] = {kNames[i], "XX", "50,000 ARTICLES, OCTOBER 2026",
                     "A long title that wraps onto a second line of the reading face"};
  }
  model.last = 0;
  Rendered out;
  buildWikiChooser(out, model);
  for (int i = 0; i < wikiui::kMaxPacks; ++i) {
    const FakeTarget::TextRun* name = out.target.find(kNames[i]);
    CHECK(name != nullptr);
    if (name != nullptr) CHECK(tapRun(out, name).action == wikiui::ActionPack && tapRun(out, name).value == i);
  }
  CHECK(!out.target.drew("A long title that wraps onto a second line of the reading face"));
  const FakeTarget::TextRun* add = out.target.find("ADD A LANGUAGE");
  const FakeTarget::TextRun* lastName = out.target.find(kNames[wikiui::kMaxPacks - 1]);
  CHECK(add != nullptr && lastName != nullptr);
  if (add != nullptr && lastName != nullptr) CHECK(lastName->rect.bottom() < add->rect.y);
  // two packs keep their articles
  model.count = 2;
  Rendered two;
  buildWikiChooser(two, model);
  CHECK(two.target.drew("A long title that wraps onto a second line of the reading face"));
}

// With more than one pack the home's band names the language and its chevron
// goes back to the chooser; with one, the band is the one it always was.
void testWikipediaHomeBandNamesTheLanguage() {
  wikiui::SearchModel model;
  model.footer = "50,000 ARTICLES, OCTOBER 2026";
  model.bandTitle = "WIKIPEDIA DE";
  model.languagesBack = true;
  Rendered out;
  buildWikiSearch(out, model);
  CHECK(out.target.drew("WIKIPEDIA DE"));
  CHECK(out.tap(6 + 20, toybox::kHeaderHeight / 2).action == wikiui::ActionLanguages);
  wikiui::SearchModel one;
  one.footer = "50,034 ARTICLES, MAY 2026";
  Rendered single;
  buildWikiSearch(single, one);
  CHECK(single.target.drew("WIKIPEDIA"));
  CHECK(!single.has(wikiui::ActionLanguages));
}

// The install screen says which language it is about, in the reading face,
// between the cable's status and the parts line, inside the panel.
void testWikipediaInstallNamesTheLanguage() {
  wikiui::InstallModel model;
  model.url = "crossplay.ma-r-s.com/wikipedia";
  model.languageLine = "On the card: Deutsch, October 2026.";
  model.partsLine = "1 OF 2 PARTS ON THE CARD";
  Rendered out;
  buildWikiInstall(out, model);
  const FakeTarget::TextRun* line = out.target.find("On the card: Deutsch, October 2026.");
  const FakeTarget::TextRun* status = out.target.find("Then plug the reader into the computer with its cable.");
  const FakeTarget::TextRun* parts = out.target.find("1 OF 2 PARTS ON THE CARD");
  CHECK(line != nullptr && status != nullptr && parts != nullptr);
  if (line != nullptr && status != nullptr && parts != nullptr) {
    CHECK(line->style.font == toybox::kBodyFont);
    CHECK(line->rect.y >= status->rect.bottom());
    CHECK(parts->rect.y >= line->rect.bottom());
    CHECK(parts->rect.bottom() <= 800);
  }
  wikiui::InstallModel first;
  first.url = "crossplay.ma-r-s.com/wikipedia";
  first.languageLine = "Choose the language on the page.";
  Rendered blank;
  buildWikiInstall(blank, first);
  CHECK(blank.target.drew("Choose the language on the page."));
}

// --- The Wikipedia keyboard's Shift reads one way everywhere ------------------
//
// Card #651's review: German letters drew an arrow, English letters the word
// "Shift" (filling the key edge to edge in Classic) or the arrow (RoundedRaff),
// and both symbol pages "Shift", the second one not saying which page it was.
// The search keyboard passes no Shift word now (test_keyboard_props.py holds
// it to that), so this pins what the component draws without one: the arrow
// on every letter page, at both theme gaps and every cell, and on the symbol
// pages the two different labels the layouts carry.
void testWikipediaShiftReadsOneWayEverywhere() {
  using Id = fui::KeyboardLayoutId;
  const fui::BitmapRef arrow = fui::lucideArrowBigUpIcon24();
  static const Id kIds[] = {Id::QwertyEn, Id::QwertzDe, Id::AzertyFr, Id::SpanishEs};
  for (const Id id : kIds) {
    for (const int16_t gap : {static_cast<int16_t>(0), static_cast<int16_t>(10)}) {
      for (const int16_t cell : {static_cast<int16_t>(10), static_cast<int16_t>(12), static_cast<int16_t>(14)}) {
        std::string symbolPage[2];
        for (int layer = 0; layer < 4; ++layer) {
          const bool shifted = (layer & 1) != 0;
          const bool symbols = (layer & 2) != 0;
          FakeTarget target;
          target.charW = cell;
          target.perCodePoint = true;
          fui::InteractionBuffer<56> table;
          const fui::DeviceContext ctx = device();
          const fui::InputSnapshot noInput{};
          fui::Frame<56> frame(target, ctx, noInput, table);
          fui::KeyboardProps props;
          const fui::KeyboardLayout& layout = fui::builtinKeyboardLayout(id, shifted, symbols, true, false);
          props.layout = &layout;
          props.keyAction = 1;
          props.okLabel = "GO";
          props.modeLabel = symbols ? "abc" : "?123";
          props.labelText.font = toybox::kBodyFont;
          props.altText.font = toybox::kSmallFont;
          props.gap = gap;
          props.padding = fui::Insets{0, 0, 0, 0};
          const int16_t height = static_cast<int16_t>(layout.rowCount * 56 + (layout.rowCount - 1) * gap);
          fui::keyboard(frame, fui::Rect{14, static_cast<int16_t>(792 - height), 451, height}, props);
          bool drewArrow = false;
          for (const auto& blit : target.blits) drewArrow |= blit.data == arrow.data;
          CHECK(!target.drew("Shift"));
          if (!symbols) {
            CHECK(drewArrow);
          } else {
            CHECK(!drewArrow);
            symbolPage[shifted ? 1 : 0] = target.drew("#+=") ? "#+=" : (target.drew("123") ? "123" : "");
          }
        }
        // each symbol page names the other, so the key says which page this is
        CHECK(symbolPage[0] == "#+=" && symbolPage[1] == "123");
      }
    }
  }
}

// --- Titles break where their language breaks words -------------------------
//
// Card #651's review: the home's RECENT row split "Hochleistungsflüssigkeits-
// chromatographie" between "chrom" and "atographie" with nothing to say so,
// while the article's own text hyphenates German correctly. The device and the
// component wrap at spaces only and split a word that is wider than the line
// anywhere, so the screens break titles themselves (wikiui::breakTitle) at the
// soft hyphens the activity puts in from the pack's patterns. Here the soft
// hyphens are written by hand, as the activity's would be.

// The lines a run is drawn in: the component's own wrap (fui::layoutText,
// which the device's wrap matches at spaces), over the run's rect.
std::vector<std::string> wrappedLines(const FakeTarget& target, const FakeTarget::TextRun& run) {
  std::vector<std::string> lines;
  fui::layoutText(target, run.rect, run.text.c_str(), run.style,
                  [&](const char* line, const fui::Rect) { lines.push_back(line); });
  return lines;
}

bool hasSoftHyphen(const std::string& s) { return s.find("\xC2\xAD") != std::string::npos; }

// "Aufmerksamkeitsdefizit-/Hyperaktivitaetsstoerung" with the pack's soft
// hyphens. At every width it breaks, no line starts with the "/": the break
// goes after "-/" or at a soft hyphen, never between the two.
void testWikipediaTitleNeverStartsALineWithASlash() {
  static const char* kAdhs =
      "Auf\xC2\xAD"
      "merk\xC2\xAD"
      "sam\xC2\xAD"
      "keits\xC2\xAD"
      "de\xC2\xAD"
      "fi\xC2\xAD"
      "zit-/Hy\xC2\xAD"
      "per\xC2\xAD"
      "ak\xC2\xAD"
      "ti\xC2\xAD"
      "vi\xC2\xAD"
      "t\xC3\xA4ts\xC2\xAD"
      "st\xC3\xB6"
      "rung";
  FakeTarget t;
  t.charW = 10;
  fui::TextStyle style;
  int breaks = 0;
  for (int16_t width = 60; width <= 320; width = static_cast<int16_t>(width + 10)) {
    const std::string out = wikiui::breakTitle(t, style, kAdhs, width);
    size_t start = 0;
    while (start <= out.size()) {
      size_t end = out.find(' ', start);
      if (end == std::string::npos) end = out.size();
      const std::string line = out.substr(start, end - start);
      check(line.empty() || line[0] != '/', line.c_str(), __LINE__);
      if (end != out.size()) ++breaks;
      start = end + 1;
    }
  }
  CHECK(breaks > 0);  // the sweep really broke the title
}

// RECENT is drawn only with a row under it. The guard assumed a one-line
// first row; a two-line German compound in the last row's worth of room above
// the keyboard left the caption alone (RoundedRaff, keyboard up).
void testWikipediaRecentCaptionNeverStandsAlone() {
  static const char* kLong = "Hochleistungsfl\xC3\xBCssigkeitschromatographie und mehr";
  int alone = 0;
  int withRows = 0;
  int without = 0;
  for (int16_t keyboard = 0; keyboard <= 640; keyboard = static_cast<int16_t>(keyboard + 4)) {
    wikiui::SearchModel home;
    home.footer = "50,000 ARTICLES, OCTOBER 2026";
    home.recent[0].title = kLong;
    home.recent[1].title = "Hauptbahnhof";
    home.recentCount = 2;
    home.keyboardHeight = keyboard;
    Rendered out;
    out.target.charW = 12;
    out.target.perCodePoint = true;
    buildWikiSearch(out, home);
    bool row = false;
    for (const auto& run : out.target.texts) {
      if (run.text.rfind("Hoch", 0) == 0) row = true;
    }
    const bool caption = out.target.drew("RECENT");
    if (caption && !row) ++alone;
    if (caption && row) ++withRows;
    if (!caption) ++without;
  }
  CHECK(alone == 0);
  CHECK(withRows > 0 && without > 0);  // the sweep crossed the edge both ways
}

void testWikipediaTitlesBreakWhereTheirLanguageDoes() {
  static const char* kHplc =
      "Hoch\xC2\xAD"
      "leis\xC2\xAD"
      "tungs\xC2\xAD"
      "fl\xC3\xBC"
      "s\xC2\xAD"
      "sig\xC2\xAD"
      "keits\xC2\xAD"
      "chro\xC2\xAD"
      "ma\xC2\xAD"
      "to\xC2\xAD"
      "gra\xC2\xAD"
      "phie";
  static const char* kPlain = "Hochleistungsfl\xC3\xBCssigkeitschromatographie";
  wikiui::SearchModel home;
  home.footer = "50,000 ARTICLES, OCTOBER 2026";
  home.recent[0].title = kHplc;
  home.recent[1].title = "Hauptbahnhof";
  home.recent[2].title = "Aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
  home.recentCount = 3;
  Rendered out;
  out.target.charW = 12;
  out.target.perCodePoint = true;
  buildWikiSearch(out, home);
  const FakeTarget::TextRun* hplc = nullptr;
  const FakeTarget::TextRun* forced = nullptr;
  for (const auto& run : out.target.texts) {
    CHECK(!hasSoftHyphen(run.text));  // a soft hyphen never reaches the panel
    if (run.text.rfind("Hochleistungs", 0) == 0) hplc = &run;
    if (run.text.rfind("Aaaa", 0) == 0) forced = &run;
  }
  CHECK(out.target.drew("Hauptbahnhof"));  // a title that fits is untouched
  CHECK(hplc != nullptr && forced != nullptr);
  if (hplc != nullptr) {
    const std::vector<std::string> lines = wrappedLines(out.target, *hplc);
    CHECK(lines.size() == 2 && static_cast<int>(lines.size()) <= hplc->style.maxLines);
    if (lines.size() == 2) {
      // broken at a soft hyphen, with the hyphen drawn
      CHECK(lines[0].back() == '-');
      CHECK(lines[0].substr(0, lines[0].size() - 1) + lines[1] == kPlain);
      // and at one of the soft hyphens, not between two other letters
      bool atPoint = false;
      const std::string marked(kHplc);
      std::string prefix;
      for (size_t at = 0; at < marked.size(); ++at) {
        if (marked.compare(at, 2, "\xC2\xAD") == 0) {
          atPoint = atPoint || prefix + "-" == lines[0];
          ++at;
          continue;
        }
        prefix += marked[at];
      }
      check(atPoint, lines[0].c_str(), __LINE__);
    }
    for (const auto& line : lines) {
      CHECK(out.target.measureText(hplc->style.font, line.c_str(), hplc->style).width <= hplc->rect.width);
    }
  }
  if (forced != nullptr) {
    // no break point at all: split between letters, still with a hyphen
    const std::vector<std::string> lines = wrappedLines(out.target, *forced);
    CHECK(lines.size() == 2 && !lines.empty() && lines[0].back() == '-');
  }
  // breakTitle itself, at a 10px letter in an 80px line.
  {
    FakeTarget t;
    t.charW = 10;
    fui::TextStyle style;
    // fits: unchanged but for its soft hyphens
    CHECK(wikiui::breakTitle(t, style,
                             "ab\xC2\xAD"
                             "cd",
                             80) == "abcd");
    // at a soft hyphen, drawn as "-"; where the line holds the piece but not
    // its "-", at the soft hyphen before it
    CHECK(wikiui::breakTitle(t, style,
                             "abc\xC2\xAD"
                             "defg\xC2\xAD"
                             "hij",
                             80) == "abcdefg- hij");
    CHECK(wikiui::breakTitle(t, style,
                             "abcd\xC2\xAD"
                             "efgh\xC2\xAD"
                             "ij",
                             80) == "abcd- efghij");
    // a piece that fits only without its "-": split between letters, and the
    // rest of it comes before the piece after it
    CHECK(wikiui::breakTitle(t, style,
                             "abcdefgh\xC2\xAD"
                             "ijk",
                             80) == "abcdefg- hijk");
    // after a hyphen or a slash already there, nothing added
    CHECK(wikiui::breakTitle(t, style, "abcdef-/ghij", 80) == "abcdef-/ ghij");
    // spaces stay spaces
    CHECK(wikiui::breakTitle(t, style, "abc defg hij", 80) == "abc defg hij");
  }
  // A title of more lines than three is drawn whole too: the row grows. The
  // 100-byte Borat title was cut at "...Kasachstan zu ..." by a three-line cap.
  wikiui::SearchModel borat;
  borat.footer = "50,000 ARTICLES, OCTOBER 2026";
  borat.recent[0].title =
      "Borat \xE2\x80\x93 Kulturelle Lernung von Amerika, um Benefiz f\xC3\xBCr glorreiche Nation von Kasachstan "
      "zu machen";
  borat.recentCount = 1;
  Rendered tall;
  tall.target.charW = 16;
  tall.target.perCodePoint = true;
  buildWikiSearch(tall, borat);
  const FakeTarget::TextRun* row = nullptr;
  for (const auto& run : tall.target.texts) {
    if (run.text.rfind("Borat", 0) == 0) row = &run;
  }
  CHECK(row != nullptr);
  if (row != nullptr) {
    const std::vector<std::string> lines = wrappedLines(tall.target, *row);
    CHECK(lines.size() > 3);
    std::string joined;
    for (const auto& line : lines) joined += (joined.empty() ? "" : " ") + line;
    CHECK(joined == borat.recent[0].title);
  }
}

// The article band holds a long one-word title on its two lines when it is
// broken where German breaks it, and says when it cannot hold one at all: the
// page keeps its h1 exactly then. It used to keep it only past 56 bytes, so
// the 41-byte "Hochleistungs..." was cut in the band and appeared nowhere whole.
void testWikipediaArticleBandSaysWhenItCutsTheTitle() {
  static const char* kHplc =
      "Hoch\xC2\xAD"
      "leis\xC2\xAD"
      "tungs\xC2\xAD"
      "fl\xC3\xBC"
      "s\xC2\xAD"
      "sig\xC2\xAD"
      "keits\xC2\xAD"
      "chro\xC2\xAD"
      "ma\xC2\xAD"
      "to\xC2\xAD"
      "gra\xC2\xAD"
      "phie";
  const auto band = [](Rendered& out, const char* title, bool* whole) {
    out.target.charW = 12;
    out.target.perCodePoint = true;
    wikiui::ArticleChromeModel model;
    model.title = title;
    wikiui::ArticleFooterModel footer;
    {
      const fui::DeviceContext ctx = device();
      const fui::InputSnapshot noInput{};
      toybox::Interactions scratch;
      toybox::Frame frame(out.target, ctx, noInput, scratch);
      toybox::Screen screen(frame, toybox::themeTokens());
      *whole = wikiui::articleTitleWhole(screen, model);
    }
    buildWikiArticleChrome(out, model, footer);
    for (const auto& run : out.target.texts) {
      if (run.rect.y < toybox::kHeaderHeight && run.rect.height > 0 && run.text.rfind("Hoch", 0) == 0) return &run;
      if (run.rect.y < toybox::kHeaderHeight && run.text.rfind("A ", 0) == 0) return &run;
    }
    return static_cast<const FakeTarget::TextRun*>(nullptr);
  };
  bool whole = false;
  Rendered out;
  const FakeTarget::TextRun* run = band(out, kHplc, &whole);
  CHECK(whole);
  CHECK(run != nullptr);
  if (run != nullptr) {
    CHECK(!hasSoftHyphen(run->text));
    CHECK(run->style.maxLines == 2);
    const std::vector<std::string> lines = wrappedLines(out.target, *run);
    CHECK(lines.size() == 2 && lines[0].back() == '-');
    for (const auto& line : lines) CHECK(line.find("...") == std::string::npos);
  }
  // Far more than two lines hold: the band cuts it and says so.
  bool longWhole = true;
  Rendered longOut;
  band(longOut,
       "A title of very many words that two lines of the band could never hold whole however it is broken across them",
       &longWhole);
  CHECK(!longWhole);
  // One line at the reading size: whole, and nothing broken.
  bool shortWhole = false;
  Rendered shortOut;
  band(shortOut, "Wien", &shortWhole);
  CHECK(shortWhole);
}

// --- The install screen: every state, nothing cut, nothing on anything ------
//
// Card #651's review: in the "could not be shared" state the parts line was
// drawn under TRY AGAIN (the language line pushed it down; the button sat at a
// fixed spot), and a two-line box cut "Deutsch on the card is not complete.
// The page copies wh...". Both came from fixed boxes, so this asks every
// state for the two properties that make either impossible, at the reading
// cut's real line height (40px, reading_serif_14) and about its width per
// letter: every run holds its words, and no run, the button or the code's
// square lands on another.
void testWikipediaInstallFitsEveryState() {
  using Stage = wikiui::InstallModel::Stage;
  const auto overlaps = [](const fui::Rect& a, const fui::Rect& b) {
    return a.x < b.right() && b.x < a.right() && a.y < b.bottom() && b.y < a.bottom();
  };
  static const Stage kStages[] = {Stage::Waiting, Stage::Connected, Stage::Failed};
  static const char* const kLines[] = {
      nullptr,
      "Choose the language on the page.",
      "On the card: Deutsch, October 2026.",
      "Deutsch on the card is not complete. The page copies what is missing.",
      // the most the chooser lists, and the sentence after them
      "On the card: English, Deutsch, Fran\xC3\xA7"
      "ais, Espa\xC3\xB1ol, Italiano, Nederlands. The page lists "
      "the languages you can add.",
  };
  static const char* const kParts[] = {nullptr, "1 OF 2 PARTS ON THE CARD", "38 OF 41 PARTS ON THE CARD"};
  int cases = 0;
  for (const Stage stage : kStages) {
    for (const char* line : kLines) {
      for (const char* parts : kParts) {
        wikiui::InstallModel model;
        model.stage = stage;
        model.url = "crossplay.ma-r-s.com/wikipedia";
        model.languageLine = line;
        model.partsLine = parts;
        Rendered out;
        out.target.lineH = 40;
        out.target.charW = 11;
        out.target.perCodePoint = true;
        const fui::Rect qr = buildWikiInstall(out, model);
        ++cases;
        char where[96];
        std::snprintf(where, sizeof where, "stage %d, line \"%.24s\", parts %s", static_cast<int>(stage),
                      line ? line : "-", parts ? parts : "-");
        check(qr.width == qr.height && qr.width >= 132, where, __LINE__);
        // the button's fill, when there is one
        fui::Rect button{};
        const FakeTarget::TextRun* retry = out.target.find("TRY AGAIN");
        check((retry != nullptr) == (stage == Stage::Failed), where, __LINE__);
        if (retry != nullptr) {
          for (const fui::Rect& f : out.target.fills) {
            if (f.x <= retry->rect.x && f.right() >= retry->rect.right() && f.y <= retry->rect.y + 20 &&
                f.bottom() >= retry->rect.y + 20) {
              button = f;
            }
          }
          check(button.width > 0 && button.bottom() <= 800, where, __LINE__);
        }
        for (size_t i = 0; i < out.target.texts.size(); ++i) {
          const FakeTarget::TextRun& run = out.target.texts[i];
          if (run.rect.y < toybox::kHeaderHeight) continue;  // the band
          // holds its words: one line wide enough, or as many lines as they wrap to
          fui::TextStyle all = run.style;
          all.maxLines = 16;
          const int16_t need = fui::measureWrappedText(out.target, run.text.c_str(), all, run.rect.width).height;
          const int lines = need / out.target.lineH;
          if (run.style.maxLines <= 1) {
            check(out.target.measureText(run.style.font, run.text.c_str(), run.style).width <= run.rect.width, where,
                  __LINE__);
          } else {
            check(lines <= run.style.maxLines && need <= run.rect.height, where, __LINE__);
          }
          check(run.rect.bottom() <= 800, where, __LINE__);
          check(!overlaps(run.rect, qr), where, __LINE__);
          if (button.width > 0 && &run != retry) check(!overlaps(run.rect, button), where, __LINE__);
          for (size_t j = i + 1; j < out.target.texts.size(); ++j) {
            const FakeTarget::TextRun& other = out.target.texts[j];
            if (other.rect.y < toybox::kHeaderHeight) continue;
            if (overlaps(run.rect, other.rect)) {
              std::printf("  %s: \"%s\" lands on \"%s\"\n", where, run.text.c_str(), other.text.c_str());
              check(false, where, __LINE__);
            }
          }
        }
        if (button.width > 0) check(!overlaps(qr, button), where, __LINE__);
      }
    }
  }
  check(cases == 3 * 5 * 3, "every stage, language line and parts line was drawn", __LINE__);
}

// --- The keyboard draws every key label whole -------------------------------
//
// German search drew its Shift key as "Sh..." (card #651). "Shift" is 53.6px in
// the body face, and an eleven-key row leaves its one-and-a-half-unit shift
// key 53.5px inside the button's padding, so the renderer cut it. Nothing
// asserted anything about it: the label was handed over whole, and it is the
// renderer that shortens a run wider than its rect, so every "did it draw"
// check passed.
//
// The keyboard decides its own labels, so this drives the component itself
// rather than one app: every built-in layout and every layer, both theme gaps
// (0 for Base and Lyra, 10 for RoundedRaff), the Shift label in each of its
// translations, and glyph cells from narrower to wider than the panel's face.
// Wikipedia's search and Weather's city search pass exactly these props.
void testNoKeyboardLabelIsElided() {
  using Id = fui::KeyboardLayoutId;
  static const Id kIds[] = {Id::QwertyEn,   Id::AzertyFr,   Id::QwertzDe, Id::SpanishEs, Id::CyrillicRu, Id::CyrillicUk,
                            Id::CyrillicBe, Id::CyrillicKk, Id::HebrewIl, Id::ArabicAr,  Id::GreekEl};
  // Every distinct STR_KEY_SHIFT in lib/I18n/translations.
  static const char* const kShift[] = {"Shift", "Maj", "Mayús", "Posuň", "OOk!", "Maiúsculas"};
  static const int16_t kGaps[] = {0, 10};
  static const int16_t kCells[] = {8, 10, 12, 14};
  const fui::BitmapRef arrow = fui::lucideArrowBigUpIcon24();
  int elided = 0;
  int boards = 0;
  bool englishSaysShift = false;
  bool germanSaysShift = false;
  bool germanCutShift = false;
  bool germanArrow = false;
  std::string firstCut;
  for (const Id id : kIds) {
    for (int layer = 0; layer < 16; ++layer) {
      const bool shifted = (layer & 1) != 0;
      const bool symbols = (layer & 2) != 0;
      const bool numberRow = (layer & 4) != 0;
      const bool langKey = (layer & 8) != 0;
      const fui::KeyboardLayout& layout = fui::builtinKeyboardLayout(id, shifted, symbols, numberRow, langKey);
      for (const int16_t gap : kGaps) {
        for (const int16_t cell : kCells) {
          for (const char* shift : kShift) {
            FakeTarget target;
            target.charW = cell;
            target.perCodePoint = true;
            // A face's W is wider than its average letter: 23.2px in the
            // panel's body face, which an eleven-key row at RoundedRaff's gap
            // cut to "..." while every uniform cell here fitted.
            target.kerns = {{"W", static_cast<int16_t>(cell * 3 / 4)}};
            fui::InteractionBuffer<56> table;
            const fui::DeviceContext ctx = device();
            const fui::InputSnapshot noInput{};
            fui::Frame<56> frame(target, ctx, noInput, table);
            fui::KeyboardProps props;
            props.layout = &layout;
            props.keyAction = 1;
            props.okLabel = "GO";
            props.shiftLabel = shift;
            props.modeLabel = symbols ? "abc" : "?123";
            props.inputMask = static_cast<uint16_t>(fui::InputTouch);
            props.labelText.font = toybox::kBodyFont;
            props.altText.font = toybox::kSmallFont;
            props.gap = gap;
            props.padding = fui::Insets{0, 0, 0, 0};
            // WikipediaActivity::keyboardRect(): 94% of the panel, 56px rows.
            const int16_t rows = layout.rowCount;
            const int16_t height = static_cast<int16_t>(rows * 56 + (rows - 1) * gap);
            const fui::Rect kb{14, static_cast<int16_t>(800 - 8 - height), 451, height};
            fui::keyboard(frame, kb, props);
            ++boards;
            for (const auto& run : target.texts) {
              const int16_t wide = target.measureText(run.style.font, run.text.c_str(), run.style).width;
              if (run.style.maxLines == 1 && wide > run.rect.width) {
                if (firstCut.empty()) {
                  char where[160];
                  std::snprintf(where, sizeof where, "layout %d layer %d gap %d cell %d: \"%s\" %dpx in %dpx",
                                static_cast<int>(id), layer, gap, cell, run.text.c_str(), wide, run.rect.width);
                  firstCut = where;
                }
                ++elided;
                if (id == Id::QwertzDe && run.text == "Shift") germanCutShift = true;
              }
            }
            // Where the label fits it stays: English at the panel's own gap,
            // and German once its cell is narrow enough.
            const bool letters = !symbols && std::strcmp(shift, "Shift") == 0;
            if (letters && gap == 0 && cell == 10 && id == Id::QwertyEn) englishSaysShift = target.drew("Shift");
            if (letters && gap == 0 && cell == 8 && id == Id::QwertzDe) germanSaysShift = target.drew("Shift");
            // Where it does not, the key carries the arrow the system keyboard
            // draws, never a cut word.
            if (letters && gap == 0 && cell == 12 && id == Id::QwertzDe) {
              for (const auto& blit : target.blits) germanArrow |= blit.data == arrow.data;
            }
          }
        }
      }
    }
  }
  if (!firstCut.empty()) std::printf("  first elided key label: %s\n", firstCut.c_str());
  check(elided == 0, "no key label on any built-in keyboard is cut short", __LINE__);
  check(!germanCutShift, "the German Shift key is never drawn as a cut word", __LINE__);
  check(boards == 11 * 16 * 2 * 4 * 6, "every layout, layer, gap, cell and Shift label was drawn", __LINE__);
  check(englishSaysShift, "English still says Shift where it fits", __LINE__);
  check(germanSaysShift, "German says Shift too where its key is wide enough", __LINE__);
  check(germanArrow, "a German Shift key too narrow for the word draws the shift arrow", __LINE__);
}

// --- Notes: every line of a long item is drawn, fits, and is struck --------
//
// Mario, 2026-09-28: "a done task that takes two lines doesnt cross both lines,
// think about all cases, long notes, long todos". The strike split the string
// on '\n', which wrapped text never contains, so a two-line item got ONE bar,
// as wide as the whole sentence, on its first line. These pin the rule that
// replaced it: the screen chooses every line itself, draws each as its own
// single-line run, and strikes each run it drew.

namespace notestest {

void buildNote(Rendered& out, const notesui::NoteModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  notesui::buildNote(screen, model);
}

void buildDeck(Rendered& out, const notesui::DeckModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  notesui::buildDeck(screen, model);
}

// A drawn line with any trailing ellipsis taken off, so the last line of an
// item that had to be cut still matches the sentence it came from.
std::string withoutEllipsis(const std::string& line) {
  for (const char* mark : {"...", "\xE2\x80\xA6"}) {
    const size_t n = std::strlen(mark);
    if (line.size() >= n && line.compare(line.size() - n, n, mark) == 0) return line.substr(0, line.size() - n);
  }
  return line;
}

// The runs that belong to `text`: every drawn run that is a word-for-word piece
// of it. Title and footer runs are never pieces of an item's sentence, and the
// row's invisible tap target draws an EMPTY label, which is a piece of every
// sentence and of none.
bool isPieceOf(const FakeTarget::TextRun& run, const std::string& text) {
  const std::string piece = withoutEllipsis(run.text);
  return piece.size() > 2 && text.find(piece) != std::string::npos;
}

std::vector<const FakeTarget::TextRun*> runsOf(const Rendered& out, const std::string& text) {
  std::vector<const FakeTarget::TextRun*> found;
  for (const auto& run : out.target.texts) {
    if (isPieceOf(run, text)) found.push_back(&run);
  }
  return found;
}

// A strike is a 2px black fill. Nothing else on the note screen is 2px tall:
// separators are 1px, the tick-box mark and the bars are taller.
std::vector<fui::Rect> strikes(const Rendered& out) {
  std::vector<fui::Rect> found;
  for (const auto& rect : out.target.fills) {
    if (rect.height == 2) found.push_back(rect);
  }
  return found;
}

std::string joined(const std::vector<const FakeTarget::TextRun*>& runs) {
  std::string whole;
  for (const auto* run : runs) whole += (whole.empty() ? "" : " ") + run->text;
  return whole;
}

void aWrappedDoneItemIsStruckOnEveryLine() {
  const std::string text = "Pick up the dry cleaning before the shop closes at six on Friday";
  notesui::Task tasks[] = {{text.c_str(), true}};
  notesui::NoteModel model;
  model.title = "Errands";
  model.tasks = tasks;
  model.count = 1;
  model.done = 1;
  model.total = 1;
  Rendered out;
  buildNote(out, model);

  const auto runs = runsOf(out, text);
  check(runs.size() == 2, "a two-line item is drawn as two single-line runs", __LINE__);
  check(joined(runs) == text, "and between them they say the whole item, word for word", __LINE__);
  const auto bars = strikes(out);
  // 64 characters at ten pixels against a 396px column is two lines, counted
  // here from the metrics rather than from the code under test.
  check(bars.size() == 2, "a done two-line item carries TWO strikes", __LINE__);
  check(bars.size() == runs.size(), "one strike per line it runs to, whatever that number is", __LINE__);
  for (size_t i = 0; i < runs.size() && i < bars.size(); i++) {
    const auto& run = *runs[i];
    const int16_t ink = out.target.measureText(run.style.font, run.text.c_str(), run.style).width;
    check(run.style.maxLines == 1, "each line is handed to the renderer as ONE line, so it cannot re-wrap it",
          __LINE__);
    check(ink <= run.rect.width, "each line fits the width it was given", __LINE__);
    check(bars[i].x == run.rect.x && bars[i].width == ink, "each bar is exactly as wide as its own line", __LINE__);
    check(bars[i].y > run.rect.y && bars[i].y < run.rect.y + run.rect.height,
          "each bar crosses its own line, not the one above it", __LINE__);
  }
}

void anUndoneWrappedItemIsNotStruck() {
  const std::string text = "Pick up the dry cleaning before the shop closes at six on Friday";
  notesui::Task tasks[] = {{text.c_str(), false}};
  notesui::NoteModel model;
  model.title = "Errands";
  model.tasks = tasks;
  model.count = 1;
  model.total = 1;
  Rendered out;
  buildNote(out, model);
  check(runsOf(out, text).size() == 2, "the undone twin wraps the same way", __LINE__);
  check(strikes(out).empty(), "and carries no strike at all", __LINE__);
}

// Every run the note screen draws for an item stays inside the row it belongs
// to and inside the width it was handed, at every length a person might type.
void longItemsNeverLeaveTheirRow(const bool page) {
  const std::string lengths[] = {
      "Milk",
      "Book for the plane and a charger that works with the old phone",
      "Call the landlord about the heating, the window in the back bedroom that will not close, and the key",
      "https://example.com/a/very/long/link/that/somebody/pasted/from/their/phone/without/any/spaces",
      "Ask whether the second batch of hinges arrives before June, because if it does not we have to "
      "rethink the whole order and tell the three people who are waiting on it, which is going to be "
      "awkward, and write it down this time so nobody has to ask again",
  };
  for (const auto& text : lengths) {
    notesui::Task tasks[] = {{text.c_str(), !page}, {"Next item", false}};
    notesui::NoteModel model;
    model.title = "Long";
    model.page = page;
    model.tasks = tasks;
    model.count = 2;
    model.done = page ? 0 : 1;
    model.total = page ? 0 : 2;
    Rendered out;
    buildNote(out, model);
    const fui::DeviceContext ctx = device();
    const FakeTarget::TextRun* next = nullptr;
    for (const auto& run : out.target.texts) {
      if (run.text == "Next item") next = &run;
    }
    check(next != nullptr, "the item after a long one is still drawn", __LINE__);
    for (const auto& run : out.target.texts) {
      if (&run == next || run.text == "Long") continue;
      const int16_t ink = out.target.measureText(run.style.font, run.text.c_str(), run.style).width;
      check(ink <= run.rect.width, "no line of a long item is wider than its box", __LINE__);
      check(run.rect.x >= 0 && run.rect.x + run.rect.width <= ctx.width, "and no box leaves the panel", __LINE__);
      if (next != nullptr && isPieceOf(run, text)) {
        check(run.rect.y + run.rect.height <= next->rect.y, "a long item never runs into the item under it", __LINE__);
      }
    }
    if (!page) {
      check(strikes(out).size() == runsOf(out, text).size(),
            "a done long item is struck on every line it shows, whatever its length", __LINE__);
    }
  }
}

void longItemsNeverLeaveTheirRowOnAList() { longItemsNeverLeaveTheirRow(false); }
void longLinesNeverLeaveTheirRowOnANote() { longItemsNeverLeaveTheirRow(true); }

// The deck: a long name and a long first line both stay inside their card.
void longDeckCardsStayInsideTheirCard() {
  const std::string preview =
      "The hinge is the part that fails first, and the second batch needs checking before anything ships";
  notesui::DeckItem items[] = {
      {"Groceries for the long weekend at the lake", nullptr, preview.c_str(), 0, 0},
      {"Packing", "3/12", nullptr, 3, 12},
  };
  notesui::DeckModel model;
  model.items = items;
  model.count = 2;
  Rendered out;
  buildDeck(out, model);
  const fui::DeviceContext ctx = device();
  bool sawPreview = false;
  for (const auto& run : out.target.texts) {
    const int16_t ink = out.target.measureText(run.style.font, run.text.c_str(), run.style).width;
    check(ink <= run.rect.width, "nothing on a deck card is wider than its box", __LINE__);
    check(run.rect.x + run.rect.width <= ctx.width, "and no box leaves the panel", __LINE__);
    if (run.text.size() > 3 && run.text.compare(run.text.size() - 3, 3, "...") == 0) sawPreview = true;
  }
  check(sawPreview, "a preview longer than its card says it was cut, with three periods", __LINE__);
}

// One long item used to set the geometry of the WHOLE list: when it would not
// fit two body lines, every row dropped to the small cut. The cut is the body
// cut for every row now, whatever the longest one needs.
void aLongItemDoesNotShrinkTheOthers() {
  std::string words;
  for (int i = 0; i < 40; i++) words += "longword ";
  notesui::Task tasks[] = {{"Eggs", false}, {words.c_str(), true}, {"Bread", false}};
  notesui::NoteModel model;
  model.title = "Pasted";
  model.tasks = tasks;
  model.count = 3;
  model.done = 1;
  model.total = 3;
  Rendered out;
  buildNote(out, model);
  int items = 0;
  for (const auto& run : out.target.texts) {
    if (run.text == "Eggs" || isPieceOf(run, words)) {
      items++;
      check(run.style.font == toybox::kBodyFont, "every row keeps the body cut beside a long item", __LINE__);
    }
  }
  check(items >= 2, "the short item and the long one were both drawn", __LINE__);
}

// Draws page `start` of `model` into `out`.
void notePage(Rendered& out, notesui::NoteModel model, const int start) {
  model.firstVisible = start;
  buildNote(out, model);
}

// Every item is on exactly one page, whole, and no page draws past its band.
void everyItemLandsOnExactlyOnePage() {
  std::vector<std::string> texts;
  for (int i = 0; i < 30; i++) {
    std::string text = "Item " + std::to_string(i);
    for (int w = 0; w < i % 7; w++) text += " with some more words";
    texts.push_back(text);
  }
  std::vector<notesui::Task> tasks;
  for (const auto& text : texts) tasks.push_back({text.c_str(), false});
  notesui::NoteModel model;
  model.title = "Many";
  model.tasks = tasks.data();
  model.count = static_cast<int>(tasks.size());
  model.total = model.count;
  model.pageLabel = "1 / 9";
  FakeTarget measure;
  const std::vector<int> starts = notesui::notePageStarts(measure, device(), model);
  check(starts.size() > 1 && starts.front() == 0, "thirty items page, and page one starts at the top", __LINE__);
  const int16_t footerTop = static_cast<int16_t>(device().height - toybox::kMargin - toybox::kPillHeight);
  std::vector<int> seen(texts.size(), 0);
  for (const int start : starts) {
    Rendered out;
    notePage(out, model, start);
    for (const auto& run : out.target.texts) {
      for (size_t i = 0; i < texts.size(); i++) {
        if (run.text.rfind("Item " + std::to_string(i), 0) == 0 &&
            (run.text.size() == ("Item " + std::to_string(i)).size() ||
             run.text[("Item " + std::to_string(i)).size()] == ' ')) {
          seen[i]++;
          check(run.rect.y + run.rect.height <= footerTop, "no item line is drawn over the footer", __LINE__);
        }
      }
    }
  }
  for (size_t i = 0; i < seen.size(); i++) {
    check(seen[i] == 1, "every item starts on exactly one page -- none skipped, none twice", __LINE__);
  }
}

// A note's paragraphs flow across pages: every word is drawn once, in order,
// and nothing is drawn past the band.
void aLongNoteFlowsWithoutLosingAWord() {
  std::string para;
  // Long enough at the fake ten-pixel cell that three of them cannot share a
  // page, so the note must page and the flow across pages is exercised.
  for (int i = 0; i < 200; i++) para += "w" + std::to_string(i) + " ";
  para.pop_back();
  const std::string texts[] = {para, "short one", para, para};
  notesui::Task tasks[4];
  for (int i = 0; i < 4; i++) tasks[i] = {texts[i].c_str(), false};
  notesui::NoteModel model;
  model.title = "Long";
  model.page = true;
  model.tasks = tasks;
  model.count = 4;
  model.pageLabel = "1 / 9";
  FakeTarget measure;
  const std::vector<int> starts = notesui::notePageStarts(measure, device(), model);
  check(starts.size() > 1, "a note longer than a page pages", __LINE__);
  const int16_t footerTop = static_cast<int16_t>(device().height - toybox::kMargin - toybox::kPillHeight);
  std::string drawn;
  for (const int start : starts) {
    Rendered out;
    notePage(out, model, start);
    for (const auto& run : out.target.texts) {
      if (run.text.empty() || run.text == "Long" || run.text == "ADD" || run.text == "1 / 9") continue;
      check(run.rect.y + run.rect.height <= footerTop, "no line of a note is drawn over the footer", __LINE__);
      check(out.target.measureText(run.style.font, run.text.c_str(), run.style).width <= run.rect.width,
            "no line of a note is wider than the page", __LINE__);
      drawn += (drawn.empty() ? "" : " ") + run.text;
    }
  }
  const std::string whole = texts[0] + " " + texts[1] + " " + texts[2] + " " + texts[3];
  check(drawn == whole, "across every page the note says exactly what the file says, once, in order", __LINE__);
}

// A deck name that needs two lines takes them at the body cut, inside its card.
void aLongDeckNameWrapsInsideItsCard() {
  notesui::DeckItem items[] = {
      {"Groceries for the long weekend at the lake", nullptr, "Milk and eggs", 0, 0},
      {"Packing", "3/12", nullptr, 3, 12},
  };
  notesui::DeckModel model;
  model.items = items;
  model.count = 2;
  Rendered out;
  buildDeck(out, model);
  int nameLines = 0;
  int16_t nameBottom = 0;
  int16_t previewTop = 0;
  int16_t packingTop = 0;
  for (const auto& run : out.target.texts) {
    if (std::string("Groceries for the long weekend at the lake").find(run.text) != std::string::npos &&
        run.text.size() > 3) {
      nameLines++;
      check(run.style.font == toybox::kBodyFont, "a long name keeps the body cut", __LINE__);
      nameBottom = static_cast<int16_t>(run.rect.y + run.rect.height);
    }
    if (run.text == "Milk and eggs") previewTop = run.rect.y;
    if (run.text == "Packing") packingTop = run.rect.y;
  }
  check(nameLines == 2, "a name too long for one line wraps to two instead of shrinking", __LINE__);
  check(previewTop > 0 && previewTop >= nameBottom - 12, "its preview sits under the name, not on it", __LINE__);
  check(packingTop > previewTop, "and the card under it starts below the preview", __LINE__);
}

// Review finding 1: the note's lone-line rule ran on LISTS too. A list's items
// carry no paragraphs, so the whole list read as one paragraph and the rule
// moved a page's last row to the next page although it had room.
void aListPageHoldsEveryRowItHasRoomFor() {
  FakeTarget measure;
  std::vector<std::string> texts;
  std::vector<notesui::Task> tasks;
  auto modelOf = [&](const int n) {
    texts.assign(static_cast<size_t>(n), "Milk");
    tasks.clear();
    for (const auto& text : texts) tasks.push_back({text.c_str(), false});
    notesui::NoteModel model;
    model.title = "Shopping";
    model.tasks = tasks.data();
    model.count = n;
    model.total = n;
    return model;
  };
  int fit = 1;
  while (notesui::notePageStarts(measure, device(), modelOf(fit + 1)).size() == 1) fit++;
  const std::vector<int> starts = notesui::notePageStarts(measure, device(), modelOf(fit + 1));
  check(starts.size() == 2 && starts[1] == fit,
        "when N rows fit one page, N+1 rows put exactly N on the first page, not one fewer", __LINE__);
}

// Review finding 2: an item cut at its cap lost its ellipsis when a long run of
// letters inside it split into more lines than the cut had counted.
void anItemCutAtItsCapStillSaysSo() {
  std::string text = "Note " + std::string(150, 'x');
  for (int i = 0; i < 400; i++) text += " word" + std::to_string(i);
  text += " THEEND";
  notesui::Task tasks[] = {{text.c_str(), false}};
  notesui::NoteModel model;
  model.title = "Pasted";
  model.tasks = tasks;
  model.count = 1;
  model.total = 1;
  Rendered out;
  buildNote(out, model);
  const FakeTarget::TextRun* last = nullptr;
  for (const auto& run : out.target.texts) {
    if (isPieceOf(run, text)) {
      last = &run;
      check(out.target.measureText(run.style.font, run.text.c_str(), run.style).width <= run.rect.width,
            "every line of a capped item fits its row", __LINE__);
    }
  }
  check(last != nullptr && last->text.size() >= 3 && last->text.compare(last->text.size() - 3, 3, "...") == 0,
        "an item longer than a page ends in three periods, so it reads as cut", __LINE__);
}

// Review finding 3: adding a paragraph jumped to the LAST page, but a note's
// paragraphs flow, so one added at the end can begin on the page before it.
void everyItemIsOnThePageItsSaidToBeginOn() {
  std::vector<std::string> texts;
  for (int i = 0; i < 14; i++) {
    std::string text = "Para" + std::to_string(i);
    for (int w = 0; w < (i * 7) % 23; w++) text += " filler words here";
    texts.push_back(text);
  }
  std::vector<notesui::Task> tasks;
  for (const auto& text : texts) tasks.push_back({text.c_str(), false});
  for (const bool page : {true, false}) {
    notesui::NoteModel model;
    model.title = "Flow";
    model.page = page;
    model.tasks = tasks.data();
    model.count = static_cast<int>(tasks.size());
    model.total = page ? 0 : model.count;
    FakeTarget measure;
    const std::vector<int> starts = notesui::notePageStarts(measure, device(), model);
    check(starts.size() > 1, "the flow test pages", __LINE__);
    for (int i = 0; i < model.count; i++) {
      const int onPage = notesui::notePageOfItem(measure, device(), model, i);
      check(onPage >= 0 && onPage < static_cast<int>(starts.size()), "the page an item begins on exists", __LINE__);
      Rendered out;
      notePage(out, model, starts[static_cast<size_t>(onPage)]);
      const std::string head = "Para" + std::to_string(i);
      bool begins = false;
      for (const auto& run : out.target.texts) {
        if (run.text.rfind(head, 0) == 0 && (run.text.size() == head.size() || run.text[head.size()] == ' ')) {
          begins = true;
        }
      }
      check(begins, "an item's first line is on the page notePageOfItem names", __LINE__);
    }
  }
}

// Review finding 4: splitting a long unbroken run measured every prefix of
// every tail -- cubic -- and a run wider than 32767px wrapped negative in the
// int16 width, read as fitting, and was silently cut by the renderer.
void aHugeUnbrokenRunIsCheapAndLosesNothing() {
  const std::string blob(4000, 'q');
  notesui::Task tasks[] = {{blob.c_str(), false}};
  notesui::NoteModel model;
  model.title = "Blob";
  model.page = true;
  model.tasks = tasks;
  model.count = 1;
  FakeTarget measure;
  measure.measureCalls = 0;
  const std::vector<int> starts = notesui::notePageStarts(measure, device(), model);
  check(measure.measureCalls < 3000, "laying out a 4000-byte run takes a few measures per line, not millions",
        __LINE__);
  std::string drawn;
  for (const int start : starts) {
    Rendered out;
    notePage(out, model, start);
    for (const auto& run : out.target.texts) {
      if (!run.text.empty() && run.text.find_first_not_of('q') == std::string::npos) {
        // Computed in int from the fake cell, NOT through measureText: that
        // returns int16_t, which is the very width that overflows, so asking it
        // would pass a 40000px line as a negative one.
        check(static_cast<int>(run.text.size()) * out.target.charW <= run.rect.width,
              "each piece of the run fits the page", __LINE__);
        drawn += run.text;
      }
    }
  }
  check(drawn == blob, "every byte of a 4000-byte run is drawn exactly once across the pages", __LINE__);
}

// The sleep screen draws a note read-only: nobody can press anything on a
// sleeping device, so nothing is registered and no footer is drawn, and the
// rows take the footer's height. The awake twin is asserted beside it, so the
// checks are shown able to fail on this same model.
void aNoteAsleepIsReadOnlyAndTaller() {
  std::vector<std::string> texts;
  for (int i = 0; i < 40; i++) texts.push_back("Item " + std::to_string(i));
  std::vector<notesui::Task> tasks;
  for (const auto& text : texts) tasks.push_back({text.c_str(), (tasks.size() % 3) == 0});
  notesui::NoteModel model;
  model.title = "Groceries";
  model.tasks = tasks.data();
  model.count = static_cast<int>(tasks.size());
  model.anyDone = true;
  model.done = 14;
  model.total = model.count;

  Rendered awake;
  buildNote(awake, model);
  check(awake.has(notesui::ActionToggleTask) && awake.has(notesui::ActionAddLine),
        "awake, the rows and ADD are tappable (the control for the checks below)", __LINE__);

  model.asleep = true;
  Rendered asleep;
  buildNote(asleep, model);
  check(asleep.interactions.count() == 0, "asleep, NOTHING is registered: no row, no footer, no menu", __LINE__);
  bool footerWords = false;
  for (const auto& run : asleep.target.texts) {
    if (run.text == "ADD" || run.text == "CLEAR DONE") footerWords = true;
  }
  check(!footerWords, "asleep, the footer's buttons are not drawn", __LINE__);

  FakeTarget measure;
  model.asleep = false;
  const std::vector<int> awakeStarts = notesui::notePageStarts(measure, device(), model);
  model.asleep = true;
  const std::vector<int> asleepStarts = notesui::notePageStarts(measure, device(), model);
  check(awakeStarts.size() > 1 && asleepStarts.size() > 1, "forty items do not fit one page either way", __LINE__);
  check(asleepStarts.size() > 1 && awakeStarts.size() > 1 && asleepStarts[1] > awakeStarts[1],
        "asleep, the first page holds MORE rows: the footer's height went to the list", __LINE__);
}

// Report #652, "How to edit a note?". Changing a note's words happens on the
// phone page and nowhere else, and the menu row that opens it said TYPE ON
// YOUR PHONE: nothing on any Notes screen said edit, which is the word he
// looked for. The row says it now, on a note and on a list alike.
void theMenuSaysWhereEditingIs() {
  for (const bool isList : {false, true}) {
    Rendered out;
    const fui::DeviceContext ctx = device();
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(out.target, ctx, noInput, out.interactions);
    toybox::Screen screen(frame, toybox::themeTokens());
    notesui::MenuModel model;
    model.title = "Errands";
    model.isList = isList;
    notesui::buildMenu(screen, model);

    const FakeTarget::TextRun* row = nullptr;
    for (const auto& run : out.target.texts) {
      if (run.text.rfind("EDIT", 0) == 0) row = &run;
    }
    check(row != nullptr, "a menu row starts with EDIT", __LINE__);
    if (row == nullptr) continue;
    check(drewLabelWhole(out, row->text.c_str()), "and is drawn whole", __LINE__);
    check(out.tap(static_cast<int16_t>(row->rect.x + 20), static_cast<int16_t>(row->rect.y + row->rect.height / 2))
                  .action == notesui::ActionUsePhone,
          "and opens the phone page, where editing happens", __LINE__);
  }
}

}  // namespace notestest

namespace wordletest {

void buildGame(Rendered& out, const wordleui::GameModel& model, wordleui::KeyboardLayout& keys) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  keys = wordleui::buildGame(screen, model);
}

void buildMenu(Rendered& out, const wordleui::MenuModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  wordleui::buildMenu(screen, model);
}

bool alwaysWord(void*, const char*) { return true; }

void play(wordle::Game& game, const char* word) {
  for (int i = 0; i < 5; ++i) game.type(word[i]);
  game.submit(alwaysWord, nullptr);
}

// Every key is found where it is drawn: the tap at the centre of each drawn
// letter resolves to that letter, and the two wide keys to ENTER and delete.
// The keyboard is one hit region, so this geometry is the only thing standing
// between a tap and the wrong letter.
void everyKeyIsWhereItIsDrawn() {
  wordle::Game game;
  game.start(0, "PLANT");
  play(game, "CRANE");
  wordleui::GameModel model;
  model.game = &game;
  model.date = "SEP 28";
  Rendered out;
  wordleui::KeyboardLayout keys;
  buildGame(out, model, keys);

  int letters = 0;
  bool allFound = true;
  for (const auto& run : out.target.texts) {
    if (run.text.size() != 1 || run.rect.y < keys.top) continue;
    const char letter = run.text[0];
    if (letter < 'A' || letter > 'Z') continue;
    ++letters;
    const int cx = run.rect.x + run.rect.width / 2;
    const int cy = run.rect.y + run.rect.height / 2;
    if (wordleui::keyAt(keys, cx, cy) != letter) {
      allFound = false;
      std::printf("FAIL wordle: key %c drawn at (%d,%d) resolves to %d\n", letter, cx, cy,
                  static_cast<int>(wordleui::keyAt(keys, cx, cy)));
    }
    if (run.rect.x < 0 || run.rect.x + run.rect.width > 480) allFound = false;
  }
  check(letters == 26, "all 26 letter keys are drawn below the grid", __LINE__);
  check(allFound, "every drawn key resolves to its own letter, inside the panel", __LINE__);

  int enters = 0;
  int erases = 0;
  for (const auto& blit : out.target.blits) {
    if (blit.rect.y < keys.top) continue;
    const char key = wordleui::keyAt(keys, blit.rect.x + blit.rect.width / 2, blit.rect.y + blit.rect.height / 2);
    if (key == wordleui::kEnter) ++enters;
    if (key == wordleui::kErase) ++erases;
  }
  check(enters == 1 && erases == 1, "the tick is ENTER and the backspace is delete", __LINE__);
  check(wordleui::keyAt(keys, 2, keys.top + 2) == 0, "the margin beside the keys is not a key", __LINE__);
  check(out.has(wordleui::ActionKeyboard) && !out.has(wordleui::ActionArchive) && !out.has(wordleui::ActionNext),
        "playing, the keyboard takes taps and the end-of-game buttons are not there", __LINE__);
  check(out.interactions.count() <= 24, "the game fits the interaction table", __LINE__);
}

// The end: the answer in the header, the result beside it, and any tap goes
// back to the menu -- the keyboard stops taking letters.
void aFinishedGameShowsTheAnswerAndLetsGo() {
  wordle::Game game;
  game.start(0, "PLANT");
  play(game, "CRANE");
  play(game, "PLANT");
  wordleui::GameModel model;
  model.game = &game;
  model.date = "SEP 28";
  Rendered out;
  wordleui::KeyboardLayout keys;
  buildGame(out, model, keys);
  check(drewText(out, "PLANT") && drewText(out, "2 / 6"), "won: the header says the answer and the guess count",
        __LINE__);
  check(!drewText(out, "SEP 28"), "won: the date gives way to the result", __LINE__);
  // The keyboard gives way to the result and where to go next.
  check(drewText(out, "SOLVED IN 2") && drewText(out, "ARCHIVE") && drewText(out, "NEXT"),
        "won: the result, ARCHIVE and NEXT replace the keyboard", __LINE__);
  check(keys.keyW == 0 && !out.has(wordleui::ActionKeyboard), "won: no key is drawn or takes a letter", __LINE__);
  bool keyLetters = false;
  for (const auto& run : out.target.texts) {
    if (run.text == "Q" || run.text == "Z") keyLetters = true;
  }
  check(!keyLetters, "won: the keyboard is gone", __LINE__);
  check(!out.has(wordleui::ActionNext) && out.has(wordleui::ActionArchive),
        "won with nothing left to play: NEXT is greyed and takes no tap, ARCHIVE does", __LINE__);
  check(out.tap(240, 300).action == fui::NO_ACTION, "won: a tap on the grid does nothing", __LINE__);

  model.canNext = true;
  Rendered withNext;
  buildGame(withNext, model, keys);
  check(withNext.has(wordleui::ActionNext) && withNext.has(wordleui::ActionArchive),
        "won with a day left: both buttons take a tap", __LINE__);
  bool nextRoutes = false;
  for (size_t i = 0; i < withNext.interactions.count(); ++i) {
    const auto& entry = withNext.interactions.data()[i];
    if (entry.action != wordleui::ActionNext) continue;
    const fui::Rect r = entry.rect;
    nextRoutes = withNext.tap(r.x + r.width / 2, r.y + r.height / 2).action == wordleui::ActionNext;
  }
  check(nextRoutes, "won: a tap on NEXT routes to NEXT", __LINE__);
  model.canNext = false;

  wordle::Game lost;
  lost.start(0, "PLANT");
  for (int i = 0; i < 6; ++i) play(lost, "CRANE");
  Rendered lostOut;
  model.game = &lost;
  buildGame(lostOut, model, keys);
  check(drewText(lostOut, "PLANT") && drewText(lostOut, "X / 6") && drewText(lostOut, "NOT SOLVED"),
        "lost: the header still says the answer, and the result says so", __LINE__);
}

void theNotAWordLineIsDrawn() {
  wordle::Game game;
  game.start(0, "PLANT");
  wordleui::GameModel model;
  model.game = &game;
  model.message = "Not in the word list.";
  Rendered out;
  wordleui::KeyboardLayout keys;
  buildGame(out, model, keys);
  check(drewText(out, "Not in the word list."), "the refusal is on the screen", __LINE__);
}

void theMenuOffersTodayOnlyWhenThereIsOne() {
  wordleui::MenuModel model;
  Rendered empty;
  buildMenu(empty, model);
  check(drewText(empty, "NONE YET") && drewText(empty, "GET PUZZLES"), "empty: nothing to play, one thing to do",
        __LINE__);
  check(empty.tap(100, 180).action != wordleui::ActionMenu || empty.tap(100, 180).value != 0,
        "empty: the date line opens nothing", __LINE__);

  model.date = "28 SEP 2026";
  model.state = "SOLVED IN 4";
  model.stats.played = 3;
  model.stats.won = 2;
  model.stats.streak = 2;
  model.stats.wins[3] = 2;
  model.puzzles = 1928;
  model.upToDate = true;
  Rendered full;
  buildMenu(full, model);
  check(drewText(full, "28 SEP 2026") && drewText(full, "SOLVED IN 4") && drewText(full, "ALL CAUGHT UP"),
        "full: today, how it went, and nothing to fetch", __LINE__);
  check(full.interactions.count() <= 24, "the menu fits the interaction table", __LINE__);
}

}  // namespace wordletest

// --- RSS -------------------------------------------------------------------

void buildRssPosts(Rendered& out, const rssui::ListModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  rssui::buildPosts(screen, model);
}

void buildRssFeeds(Rendered& out, const rssui::ListModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  rssui::buildFeeds(screen, model);
}

// The rows the activity hands over: a window of the page on screen, each row
// carrying its ABSOLUTE index, with a mark in front and a site at the right.
struct RssRows {
  std::vector<std::string> labels;
  std::vector<std::string> values;
  std::vector<fui::ListItem> items;
  RssRows(const int first, const int count, const bool marks) {
    labels.reserve(static_cast<size_t>(count));
    values.reserve(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) {
      labels.push_back("Post number " + std::to_string(first + i));
      values.push_back(i % 2 == 0 ? "Kettle" : "Field Notes");
    }
    for (int i = 0; i < count; ++i) {
      fui::ListItem item;
      item.label = labels[static_cast<size_t>(i)].c_str();
      item.value = values[static_cast<size_t>(i)].c_str();
      item.actionValue = static_cast<int16_t>(first + i);
      if (marks) item.icon = i % 2 == 0 ? rssui::unreadMark() : rssui::readMark();
      items.push_back(item);
    }
  }
};

int rssVisibleRows() {
  FakeTarget target;
  return fui::listVisibleRows(rssui::postsBand(device()), rssui::postRowHeight(target, toybox::themeTokens()),
                              toybox::themeTokens().listRowGap);
}

void testRssPostsRowsOpenTheirOwnPost() {
  // Page three of a long list: the rows handed over are a window, and a tap must
  // open the post at the row's ABSOLUTE index, or page three opens page one.
  const int perPage = rssVisibleRows();
  CHECK(perPage >= 4);
  const int first = perPage * 2;
  RssRows rows(first, perPage, true);
  rssui::ListModel model;
  model.items = rows.items.data();
  model.count = perPage * 5;
  model.windowFirst = first;
  model.windowCount = perPage;
  model.topIndex = first;
  Rendered out;
  buildRssPosts(out, model);
  CHECK(!out.interactions.overflowed());
  CHECK(drewText(out, rows.labels[0].c_str()));
  CHECK(drewText(out, "Kettle"));

  std::vector<bool> opened(static_cast<size_t>(perPage), false);
  const fui::Rect band = rssui::postsBand(device());
  for (int y = band.y; y < band.y + band.height; ++y) {
    const fui::ActionEvent event = out.tap(240, y);
    if (event.action != rssui::ActionOpenPost) continue;
    CHECK(event.value >= first && event.value < first + perPage);
    if (event.value >= first && event.value < first + perPage) opened[static_cast<size_t>(event.value - first)] = true;
  }
  for (int i = 0; i < perPage; ++i) CHECK(opened[static_cast<size_t>(i)]);

  // The unread mark is drawn, and the read one is the same size: the headline
  // starts at one x whether or not its post has been opened.
  CHECK(rssui::unreadMark().width == rssui::readMark().width);
  CHECK(rssui::unreadMark().height == rssui::readMark().height);
  bool sawDot = false;
  for (const auto& blit : out.target.blits) sawDot = sawDot || blit.data == rssui::unreadMark().data;
  CHECK(sawDot);
}

// Every page of every list length, built the way the activity builds it: the
// window rssui::pageWindow names, handed to the real list. 1.15.0 built the
// window from the page it was on, while the list fills its last page from
// `count - visible`, so whenever the length was not a multiple of the page
// the last page started before the window and drew nothing at all: its posts
// could not be reached (All, one feed and Saved, and the feeds list too).
void testRssEveryPageDrawsItsRows() {
  FakeTarget measure;
  struct Shape {
    bool feeds;
    int perPage;
  };
  const Shape shapes[] = {
      {false, rssVisibleRows()},
      {true, fui::listVisibleRows(rssui::feedsBand(device()), rssui::feedRowHeight(measure, toybox::themeTokens()),
                                  toybox::themeTokens().listRowGap)},
  };
  for (const Shape& shape : shapes) {
    const int perPage = shape.perPage;
    CHECK(perPage >= 4);
    const fui::ActionId open = shape.feeds ? rssui::ActionOpenFeed : rssui::ActionOpenPost;
    for (int count = 1; count <= 3 * perPage + 1; ++count) {
      const int pages = (count + perPage - 1) / perPage;
      for (int page = 0; page < pages; ++page) {
        const int topIndex = page * perPage;
        const rssui::PageWindow window = rssui::pageWindow(count, perPage, topIndex);
        RssRows rows(window.first, window.count, !shape.feeds);
        rssui::ListModel model;
        model.tab = shape.feeds ? rssui::Tab::Feeds : rssui::Tab::All;
        model.items = rows.items.empty() ? nullptr : rows.items.data();
        model.count = count;
        model.windowFirst = window.first;
        model.windowCount = window.count;
        model.topIndex = topIndex;
        Rendered out;
        if (shape.feeds) {
          buildRssFeeds(out, model);
        } else {
          buildRssPosts(out, model);
        }
        std::vector<bool> shown(static_cast<size_t>(count), false);
        int drawn = 0;
        bool inWindow = true;
        for (int y = 0; y < device().height; ++y) {
          const fui::ActionEvent event = out.tap(240, y);
          if (event.action != open) continue;
          if (event.value < window.first || event.value >= window.first + window.count) {
            inWindow = false;
            continue;
          }
          if (!shown[static_cast<size_t>(event.value)]) ++drawn;
          shown[static_cast<size_t>(event.value)] = true;
        }
        const bool full = drawn == std::min(count, perPage);
        const bool reachesEnd = page != pages - 1 || shown[static_cast<size_t>(count - 1)];
        // One line per failing shape, not one per row of it.
        if (!full || !reachesEnd || !inWindow) {
          ++checksFailed;
          std::printf("FAIL rss %s: %d rows, page %d of %d drew %d rows (want %d)%s%s\n",
                      shape.feeds ? "feeds" : "posts", count, page + 1, pages, drawn, std::min(count, perPage),
                      reachesEnd ? "" : ", the last row unreachable", inWindow ? "" : ", a row outside the window");
        }
        ++checksRun;
      }
    }
  }
}

// The scroll track stands half a gutter off the row outlines. It stood 2px
// off, which reads as the track touching them.
void testRssScrollTrackHasItsAir() {
  const int perPage = rssVisibleRows();
  RssRows rows(0, perPage, true);
  rssui::ListModel model;
  model.items = rows.items.data();
  model.count = perPage * 3;
  model.windowCount = perPage;
  Rendered out;
  buildRssPosts(out, model);
  const fui::Rect band = rssui::postsBand(device());
  int rowRight = -1;
  for (const auto& stroke : out.target.strokes) {
    if (stroke.rect.y >= band.y && stroke.rect.width > band.width / 2)
      rowRight = std::max<int>(rowRight, stroke.rect.right());
  }
  int trackX = -1;
  for (const auto& fill : out.target.fills) {
    if (fill.width == toybox::themeTokens().listScrollWidth && fill.height > 20 && fill.y >= band.y) trackX = fill.x;
  }
  CHECK(rowRight > 0 && trackX > 0);
  CHECK(trackX - rowRight == toybox::spaceBetween);
  // And the headline fitted to the row is the one the row draws: the room the
  // track takes is the theme's, not a guess beside it.
  CHECK(trackX + toybox::themeTokens().listScrollWidth <= band.x + band.width);
}

// A Toybox list's scroll track spans its rows, not the rect they sit in. The
// rect is taller than the rows whenever its height is not a whole number of
// rows, and the track ran on past the last row into empty paper: 29px under
// RSS's posts and Hacker News's saved shelf, 65px under the RSS feeds (#340
// review).
void testToyboxScrollTrackEndsWithTheRows() {
  const auto measure = [](const Rendered& out, const fui::Rect& band, int& rowsBottom, int& trackBottom) {
    rowsBottom = -1;
    trackBottom = -1;
    for (const auto& stroke : out.target.strokes) {
      if (stroke.rect.y >= band.y && stroke.rect.width > band.width / 2)
        rowsBottom = std::max<int>(rowsBottom, stroke.rect.bottom());
    }
    for (const auto& fill : out.target.fills) {
      if (fill.width == toybox::themeTokens().listScrollWidth && fill.height > 20 && fill.y >= band.y)
        trackBottom = std::max<int>(trackBottom, fill.bottom());
    }
  };
  struct Case {
    const char* name;
    bool feeds;
  };
  for (const Case& c : {Case{"rss posts", false}, Case{"rss feeds", true}}) {
    FakeTarget sizing;
    const fui::Rect band = c.feeds ? rssui::feedsBand(device()) : rssui::postsBand(device());
    const int perPage = c.feeds ? fui::listVisibleRows(band, rssui::feedRowHeight(sizing, toybox::themeTokens()),
                                                       toybox::themeTokens().listRowGap)
                                : rssVisibleRows();
    RssRows rows(0, perPage, !c.feeds);
    rssui::ListModel model;
    model.tab = c.feeds ? rssui::Tab::Feeds : rssui::Tab::All;
    model.items = rows.items.data();
    model.count = perPage * 3;
    model.windowCount = perPage;
    Rendered out;
    if (c.feeds) {
      buildRssFeeds(out, model);
    } else {
      buildRssPosts(out, model);
    }
    int rowsBottom = 0;
    int trackBottom = 0;
    measure(out, band, rowsBottom, trackBottom);
    CHECK(rowsBottom > 0 && trackBottom > 0);
    if (trackBottom != rowsBottom) {
      ++checksFailed;
      std::printf("FAIL %s: the scroll track ends at %d, the rows at %d\n", c.name, trackBottom, rowsBottom);
    }
    ++checksRun;
  }
  // Hacker News, a front page longer than its screen.
  std::vector<std::string> labels;
  std::vector<fui::ListItem> items(40);
  labels.reserve(40);
  for (int i = 0; i < 40; ++i) labels.push_back("Story number " + std::to_string(i));
  for (int i = 0; i < 40; ++i) {
    items[static_cast<size_t>(i)].label = labels[static_cast<size_t>(i)].c_str();
    items[static_cast<size_t>(i)].actionValue = static_cast<int16_t>(i);
  }
  hnui::ListModel model;
  model.items = items.data();
  model.count = 40;
  Rendered out;
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  hnui::buildList(screen, model);
  int rowsBottom = 0;
  int trackBottom = 0;
  measure(out, hnui::listBand(device()), rowsBottom, trackBottom);
  CHECK(rowsBottom > 0 && trackBottom > 0);
  if (trackBottom != rowsBottom) {
    ++checksFailed;
    std::printf("FAIL hacker news: the scroll track ends at %d, the rows at %d\n", trackBottom, rowsBottom);
  }
  ++checksRun;
}

void testRssSegments() {
  RssRows rows(0, 2, true);
  const fui::DeviceContext ctx = device();
  const int y = ctx.height - toybox::kMargin - toybox::kPillHeight / 2;
  const auto routes = [&](const rssui::ListModel& model, const bool feeds, const int x) {
    Rendered out;
    if (feeds) {
      buildRssFeeds(out, model);
    } else {
      buildRssPosts(out, model);
    }
    return out.tap(x, y).action;
  };
  rssui::ListModel all;
  all.items = rows.items.data();
  all.count = 2;
  all.windowCount = 2;
  // Where you are is filled and inert; the other two are live, edge to edge.
  CHECK(routes(all, false, toybox::kMargin + 2) == fui::NO_ACTION);
  CHECK(routes(all, false, ctx.width / 2) == rssui::ActionShowFeeds);
  CHECK(routes(all, false, ctx.width - toybox::kMargin - 2) == rssui::ActionShowSaved);

  // A list narrowed to one feed keeps FEEDS filled -- and live, because it is
  // the way back to the list of feeds.
  rssui::ListModel narrowed = all;
  narrowed.tab = rssui::Tab::Feeds;
  narrowed.narrowed = true;
  narrowed.title = "Field Notes";
  CHECK(routes(narrowed, false, ctx.width / 2) == rssui::ActionShowFeeds);
  CHECK(routes(narrowed, false, toybox::kMargin + 2) == rssui::ActionShowAll);

  // On the feeds list itself FEEDS is inert again.
  rssui::ListModel feeds = all;
  feeds.tab = rssui::Tab::Feeds;
  feeds.title = "FEEDS";
  CHECK(routes(feeds, true, ctx.width / 2) == fui::NO_ACTION);
}

void testRssFeedsScreen() {
  // A full page of feeds and the door to the phone, all reachable.
  FakeTarget measure;
  const int perPage =
      fui::listVisibleRows(rssui::feedsBand(device()), rssui::feedRowHeight(measure, toybox::themeTokens()),
                           toybox::themeTokens().listRowGap);
  CHECK(perPage >= 4);
  RssRows rows(0, perPage, false);
  rssui::ListModel model;
  model.tab = rssui::Tab::Feeds;
  model.title = "FEEDS";
  model.items = rows.items.data();
  model.count = perPage + 3;
  model.windowCount = perPage;
  Rendered out;
  buildRssFeeds(out, model);
  CHECK(!out.interactions.overflowed());
  CHECK(drewLabelWhole(out, "ADD OR REMOVE"));
  bool door = false;
  std::vector<bool> opened(static_cast<size_t>(perPage), false);
  for (int y = 0; y < device().height; ++y) {
    const fui::ActionEvent event = out.tap(240, y);
    if (event.action == rssui::ActionAddFeeds) door = true;
    if (event.action == rssui::ActionOpenFeed && event.value >= 0 && event.value < perPage) {
      opened[static_cast<size_t>(event.value)] = true;
    }
  }
  CHECK(door);
  for (int i = 0; i < perPage; ++i) CHECK(opened[static_cast<size_t>(i)]);
  // The rows stop above the door: no feed row is drawn under the button.
  const fui::Rect band = rssui::feedsBand(device());
  CHECK(band.y + band.height <= device().height - toybox::kMargin - 2 * toybox::kPillHeight - toybox::kGutter);
}

void testRssEmptyStates() {
  // No feeds at all: the first screen, and it carries the way to add some.
  const rssui::Empty first = rssui::emptyFor(rssui::Tab::All, false, false);
  CHECK(first.action == rssui::ActionAddFeeds);
  rssui::ListModel model;
  model.emptyHeadline = first.headline;
  model.emptyMessage = first.message;
  model.emptyActionLabel = first.actionLabel;
  model.emptyAction = first.action;
  Rendered out;
  buildRssPosts(out, model);
  CHECK(drewText(out, "NO FEEDS YET"));
  CHECK(drewLabelWhole(out, "ADD FEEDS"));
  bool found = false;
  for (int y = 0; y < device().height && !found; ++y) found = out.tap(240, y).action == rssui::ActionAddFeeds;
  CHECK(found);
  const FakeTarget::TextRun* headline = out.target.find("NO FEEDS YET");
  CHECK(headline != nullptr && headline->color == fui::Color::Black);

  // The saved shelf empty is complete, not a fault: no control.
  CHECK(rssui::emptyFor(rssui::Tab::Saved, true, false).action == fui::NO_ACTION);
  CHECK(rssui::emptyFor(rssui::Tab::Saved, false, false).action == fui::NO_ACTION);
  // Feeds that have no posts yet, and one narrowed feed with none, say so
  // without offering to add what is already there.
  CHECK(rssui::emptyFor(rssui::Tab::All, true, false).action == fui::NO_ACTION);
  CHECK(rssui::emptyFor(rssui::Tab::Feeds, true, true).action == fui::NO_ACTION);
  CHECK(std::string(rssui::emptyFor(rssui::Tab::Feeds, true, true).headline) !=
        rssui::emptyFor(rssui::Tab::All, true, false).headline);
}

void testRssPhoneScreen() {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  Rendered out;
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  rssui::PhoneModel model;
  model.url = "http://192.168.68.76/r";
  model.readable = "http://crossplay-a1b2c3.local/r";
  model.status = "Added Hacker News: Front Page.";
  const fui::Rect qr = rssui::buildPhone(screen, model);
  // A square, on the panel, clear of the band and of DONE.
  CHECK(qr.width == qr.height);
  CHECK(qr.width >= 120);
  CHECK(qr.y >= toybox::kBodyTop);
  CHECK(qr.x >= 0 && qr.x + qr.width <= ctx.width);
  const FakeTarget::TextRun* address = out.target.find(model.readable);
  const FakeTarget::TextRun* status = out.target.find(model.status);
  CHECK(address != nullptr);
  CHECK(status != nullptr);
  if (address != nullptr) CHECK(address->rect.y >= qr.y + qr.height);
  if (address != nullptr && status != nullptr) CHECK(status->rect.y >= address->rect.y + address->rect.height);
  bool done = false;
  int doneTop = ctx.height;
  for (int y = 0; y < ctx.height; ++y) {
    if (out.tap(240, y).action == rssui::ActionPhoneDone) {
      done = true;
      doneTop = std::min(doneTop, y);
    }
  }
  CHECK(done);
  // Nothing the phone page says is drawn under DONE.
  if (status != nullptr) CHECK(status->rect.y + status->rect.height <= doneTop);
  CHECK(!out.interactions.overflowed());
}

void testRssReaderHasNoSecondView() {
  // RSS reads its posts through Hacker News's reader with no second view: no
  // COMMENTS door that never opens, and two arrows that share the footer.
  Rendered out;
  hnui::ReaderModel model = articleModel();
  model.hasSwap = false;
  model.canPagePrev = true;
  model.canSave = true;
  buildHnReader(out, model);
  CHECK(!drewText(out, "COMMENTS"));
  CHECK(!out.has(hnui::ActionSwapView));
  CHECK(out.has(hnui::ActionSave));
  const int y = device().height - toybox::kMargin - toybox::kPillHeight / 2;
  // Edge to edge, and nothing dead in the middle.
  CHECK(out.tap(toybox::kMargin + 2, y).action == hnui::ActionPagePrev);
  CHECK(out.tap(device().width / 2 - toybox::kGutter / 2 - 2, y).action == hnui::ActionPagePrev);
  CHECK(out.tap(device().width / 2 + toybox::kGutter / 2 + 2, y).action == hnui::ActionPageNext);
  CHECK(out.tap(device().width - toybox::kMargin - 2, y).action == hnui::ActionPageNext);

  // Hacker News keeps its three.
  Rendered hn;
  hnui::ReaderModel three = articleModel();
  buildHnReader(hn, three);
  CHECK(hn.has(hnui::ActionSwapView));
}

void testRssRefreshCarriesAWayOut() {
  // A refresh across many feeds is the longest wait in the app, and the
  // left-edge swipe that is Back is written nowhere: the screen carries STOP,
  // under the app's own band rather than Hacker News's.
  Rendered out;
  hnui::NoticeModel model;
  model.band = "RSS";
  model.headline = "REFRESHING";
  model.message = "Hacker News: Front Page\n4 of 9";
  model.actionLabel = "STOP";
  model.action = rssui::ActionStopRefresh;
  buildHnNotice(out, model);
  CHECK(drewText(out, "RSS"));
  CHECK(!drewText(out, "HACKER NEWS"));
  CHECK(drewLabelWhole(out, "STOP"));
  bool stop = false;
  for (int y = 0; y < device().height && !stop; ++y) stop = out.tap(240, y).action == rssui::ActionStopRefresh;
  CHECK(stop);
  // And Hacker News's own notices still say Hacker News.
  Rendered hn;
  hnui::NoticeModel plain;
  plain.headline = "NO LUCK";
  buildHnNotice(hn, plain);
  CHECK(drewText(hn, "HACKER NEWS"));
}

void testRssHeadlineRoomFollowsTheSite() {
  // Each row's headline gets what ITS site name leaves, so a short name gives
  // the headline more room and no name gives it all.
  const fui::DeviceContext ctx = device();
  const fui::ThemeTokens& tokens = toybox::themeTokens();
  const int16_t none = rssui::postTitleWidth(ctx, tokens, 0);
  const int16_t shortName = rssui::postTitleWidth(ctx, tokens, 40);
  const int16_t longest = rssui::postTitleWidth(ctx, tokens, rssui::postSiteWidth());
  CHECK(none > shortName);
  CHECK(shortName > longest);
  CHECK(longest > rssui::postsBand(ctx).width / 2);
  CHECK(none < rssui::postsBand(ctx).width);
}

// --- Weather ---------------------------------------------------------------
//
// Every weather screen is built the way the device builds it: through the
// screen's own draw function, which binds its faces pass by pass through the
// Rebind it is handed. The fake binds each face's real line height (so the cut
// table finds its metrics) and roughly its width, so a run's line height says
// which face drew it and a test can ask whether that face has its letters.

namespace weathertest {

struct FaceMetrics {
  int16_t line;
  int16_t width;
};

FaceMetrics metricsOf(const weatherui::Face face) {
  switch (face) {
    case weatherui::Face::ReadingSmall:
      return {toybox::kReadingSmallCut.lineHeight, 9};
    case weatherui::Face::Reading:
      return {toybox::kReadingCut.lineHeight, 11};
    case weatherui::Face::ReadingBoldSmall:
      return {toybox::kReadingBoldSmallCut.lineHeight, 10};
    case weatherui::Face::ReadingBold:
      return {toybox::kReadingBoldCut.lineHeight, 12};
    case weatherui::Face::Button:
      return {toybox::kButtonCut.lineHeight, 13};
    case weatherui::Face::Ui:
      return {toybox::kUiCut.lineHeight, 24};
    case weatherui::Face::Display:
      return {toybox::kDisplayCut.lineHeight, 26};
    case weatherui::Face::Huge:
      return {toybox::kHugeCut.lineHeight, 46};
  }
  return {20, 10};
}

constexpr weatherui::Face kFaces[] = {weatherui::Face::ReadingSmall,     weatherui::Face::Reading,
                                      weatherui::Face::ReadingBoldSmall, weatherui::Face::ReadingBold,
                                      weatherui::Face::Button,           weatherui::Face::Ui,
                                      weatherui::Face::Display,          weatherui::Face::Huge};

// The face a run was drawn in, from the line height it had: every face here
// has its own.
bool faceOf(const FakeTarget::TextRun& run, weatherui::Face& face) {
  for (const weatherui::Face f : kFaces) {
    if (metricsOf(f).line == run.line) {
      face = f;
      return true;
    }
  }
  return false;
}

void bindFaces(void* context, const weatherui::Pass& pass) {
  FakeTarget& t = *static_cast<FakeTarget*>(context);
  t.fontLines = {{fui::FONT_SLOT_SMALL, metricsOf(pass.small).line},
                 {fui::FONT_SLOT_BODY, metricsOf(pass.body).line},
                 {fui::FONT_SLOT_TITLE, metricsOf(pass.title).line}};
  t.fontWidths = {{fui::FONT_SLOT_SMALL, metricsOf(pass.small).width},
                  {fui::FONT_SLOT_BODY, metricsOf(pass.body).width},
                  {fui::FONT_SLOT_TITLE, metricsOf(pass.title).width}};
}

void buildMain(Rendered& out, const weatherui::MainModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  weatherui::drawMain(screen, model, weatherui::Rebind{&out.target, &bindFaces});
}

weatherui::SearchLayout buildSearch(Rendered& out, const weatherui::SearchModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  return weatherui::drawSearch(screen, model, weatherui::Rebind{&out.target, &bindFaces});
}

void buildMenu(Rendered& out, const weatherui::MenuModel& model) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  weatherui::drawMenu(screen, model, weatherui::Rebind{&out.target, &bindFaces});
}

weatherui::MainModel fullWeek() {
  weatherui::MainModel m;
  m.place = "Z\xC3\xBCrich, Switzerland";
  m.hasForecast = true;
  m.now = 7;
  m.hasNow = true;
  m.nowIcon = weather::Icon::CloudSun;
  m.sky = "PARTLY CLOUDY";
  m.today.name = "TUE";
  m.today.icon = weather::Icon::CloudSun;
  m.today.high = 9;
  m.today.low = 3;
  m.today.hasHigh = true;
  m.today.hasLow = true;
  m.today.rain = 20;
  m.chance = "RAIN";
  static const char* const kNames[] = {"WED", "THU", "FRI", "SAT", "SUN", "MON"};
  for (int i = 0; i < weatherui::kRows; ++i) {
    weatherui::DayRow& d = m.days[i];
    d.name = kNames[i];
    d.icon = i % 2 ? weather::Icon::Rain : weather::Icon::Snow;
    d.high = 8 - i * 3;
    d.low = -1 - i * 2;
    d.hasHigh = true;
    d.hasLow = true;
    d.rain = i * 15;
  }
  m.dayCount = weatherui::kRows;
  m.updated = "UPDATED 14:07";
  return m;
}

// Whether a tap anywhere on the panel reaches `action` (with `value`, when
// one is asked for), and the first place it does.
bool reaches(Rendered& out, const fui::ActionId action, int value = -1, fui::Point* where = nullptr) {
  for (int y = 0; y < 800; y += 3) {
    for (int x = 0; x < 480; x += 6) {
      const fui::ActionEvent e = out.tap(x, y);
      if (e.action == action && (value < 0 || e.value == value)) {
        if (where) *where = fui::Point{static_cast<int16_t>(x), static_cast<int16_t>(y)};
        return true;
      }
    }
  }
  return false;
}

bool drewExactly(const Rendered& out, const char* text) {
  for (const auto& run : out.target.texts) {
    if (run.text == text) return true;
  }
  return false;
}

// A run's ink: cap top of its first line to the baseline of its last, as wide
// as it measured when it was drawn, placed by its alignment.
fui::Rect inkOf(const FakeTarget::TextRun& run) {
  const toybox::CutMetrics* cut = toybox::cutForLineHeight(run.line);
  const int16_t capTop =
      cut ? static_cast<int16_t>(cut->ascender - cut->inkHeight) : static_cast<int16_t>(run.line / 5);
  const int16_t capH = cut ? cut->inkHeight : static_cast<int16_t>(run.line * 3 / 5);
  const int lines = run.line > 0 ? std::max(1, std::min<int>(run.style.maxLines, run.rect.height / run.line)) : 1;
  const int16_t width = lines > 1 ? run.rect.width : std::min(run.width, run.rect.width);
  const int16_t blockH = static_cast<int16_t>(lines * run.line);
  int16_t x = run.rect.x;
  if (run.style.align == fui::TextAlign::Center) x = static_cast<int16_t>(run.rect.x + (run.rect.width - width) / 2);
  if (run.style.align == fui::TextAlign::Right) x = static_cast<int16_t>(run.rect.right() - width);
  const int16_t y = static_cast<int16_t>(run.rect.y + std::max(0, (run.rect.height - blockH) / 2) + capTop);
  return fui::makeRect(x, y, width, static_cast<int16_t>((lines - 1) * run.line + capH));
}

// The ink of a 1-bpp icon as blitted at its own size (bit 0 = ink).
fui::Rect inkOf(const FakeTarget::Blit& blit) {
  const int w = blit.rect.width, h = blit.rect.height, stride = (w + 7) / 8;
  int x0 = w, y0 = h, x1 = -1, y1 = -1;
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      if ((blit.data[y * stride + x / 8] >> (7 - x % 8)) & 1) continue;
      x0 = std::min(x0, x);
      x1 = std::max(x1, x);
      y0 = std::min(y0, y);
      y1 = std::max(y1, y);
    }
  }
  if (x1 < 0) return fui::makeRect(blit.rect.x, blit.rect.y, 0, 0);
  return fui::makeRect(static_cast<int16_t>(blit.rect.x + x0), static_cast<int16_t>(blit.rect.y + y0),
                       static_cast<int16_t>(x1 - x0 + 1), static_cast<int16_t>(y1 - y0 + 1));
}

const FakeTarget::TextRun* runAt(const Rendered& out, const char* text) {
  for (const auto& run : out.target.texts) {
    if (run.text == text && run.rect.y >= toybox::kHeaderHeight) return &run;
  }
  return nullptr;
}

bool overlapsVertically(const fui::Rect& a, const fui::Rect& b) { return a.y < b.bottom() && b.y < a.bottom(); }
bool overlapsHorizontally(const fui::Rect& a, const fui::Rect& b) { return a.x < b.right() && b.x < a.right(); }
bool contains(const fui::Rect& outer, const fui::Rect& inner) {
  return outer.x <= inner.x && outer.y <= inner.y && outer.right() >= inner.right() && outer.bottom() >= inner.bottom();
}

// Every run below the band: inside the panel's margins, never cut by the
// renderer (a single-line run wider than its rect is ellipsized in silence),
// never ending in an ellipsis this file did not mean, and no two inks
// sharing pixels.
bool laidOutCleanly(const Rendered& out, std::string& why) {
  const int top = toybox::kHeaderHeight;
  std::vector<const FakeTarget::TextRun*> runs;
  for (const auto& run : out.target.texts) {
    if (run.rect.y < top || run.text.empty()) continue;
    runs.push_back(&run);
    if (run.rect.x < 0 || run.rect.right() > 480 || run.rect.bottom() > 800) {
      why = "off the panel: " + run.text;
      return false;
    }
    if (run.style.maxLines <= 1 && run.width > run.rect.width) {
      why = "wider than its box: " + run.text;
      return false;
    }
  }
  for (size_t i = 0; i < runs.size(); ++i) {
    for (size_t j = i + 1; j < runs.size(); ++j) {
      const fui::Rect a = inkOf(*runs[i]);
      const fui::Rect b = inkOf(*runs[j]);
      if (a.x < b.right() && b.x < a.right() && a.y < b.bottom() && b.y < a.bottom()) {
        why = "\"" + runs[i]->text + "\" through \"" + runs[j]->text + "\"";
        return false;
      }
    }
  }
  return true;
}

bool clean(const Rendered& out, const char* screen) {
  std::string why;
  const bool ok = laidOutCleanly(out, why);
  if (!ok) std::printf("  weather %s: %s\n", screen, why.c_str());
  return ok;
}

// Every letter of every run is one its face can draw: Jersey carries ASCII,
// the reading cuts Latin-1. A letter outside its face prints as a hole.
std::vector<std::string> missingGlyphs(const Rendered& out) {
  std::vector<std::string> found;
  for (const auto& run : out.target.texts) {
    weatherui::Face face{};
    if (!faceOf(run, face)) {
      found.push_back("\"" + run.text + "\" in a face no pass binds");
      continue;
    }
    const unsigned char* p = reinterpret_cast<const unsigned char*>(run.text.c_str());
    while (*p) {
      uint32_t cp = *p;
      int extra = 0;
      if (cp >= 0xF0) {
        cp &= 0x07;
        extra = 3;
      } else if (cp >= 0xE0) {
        cp &= 0x0F;
        extra = 2;
      } else if (cp >= 0xC0) {
        cp &= 0x1F;
        extra = 1;
      }
      ++p;
      for (int i = 0; i < extra && *p; ++i, ++p) cp = (cp << 6) | (*p & 0x3F);
      const bool drawable = weatherui::carriesAccents(face) ? cp <= 0xFF : cp < 0x80;
      if (!drawable) {
        char hex[16];
        std::snprintf(hex, sizeof(hex), "U+%04X", static_cast<unsigned>(cp));
        found.push_back(std::string(hex) + " in \"" + run.text + "\", drawn in a face without it");
        break;
      }
    }
  }
  return found;
}

bool allDrawable(const Rendered& out, const char* screen) {
  const std::vector<std::string> found = missingGlyphs(out);
  for (size_t i = 0; i < found.size() && i < 3; ++i) std::printf("  weather %s: %s\n", screen, found[i].c_str());
  return found.empty();
}

// Every collision on a weather screen, by ink: text through text is
// laidOutCleanly's job; this one is text against everything that is not text.
// An icon keeps a full gutter from any text beside or above it, and a filled
// shape (a bar, a disc, a minus) may not cross text unless it is the ground
// the text is printed on.
std::vector<std::string> weatherCollisions(const Rendered& out) {
  std::vector<std::string> found;
  const int top = toybox::kHeaderHeight + toybox::kBandRuleGap + toybox::kRule;
  std::vector<std::pair<fui::Rect, std::string>> inks;
  for (const auto& run : out.target.texts) {
    if (run.rect.y < top || run.text.empty()) continue;
    inks.push_back({inkOf(run), run.text});
  }
  for (const auto& blit : out.target.blits) {
    if (blit.rect.y < top) continue;
    const fui::Rect icon = inkOf(blit);
    for (const auto& ink : inks) {
      const bool sideBySide = overlapsVertically(icon, ink.first);
      const bool stacked = overlapsHorizontally(icon, ink.first);
      const int dx = std::max(icon.x - ink.first.right(), ink.first.x - icon.right());
      const int dy = std::max(icon.y - ink.first.bottom(), ink.first.y - icon.bottom());
      if ((sideBySide && dx < toybox::kGutter) || (stacked && dy < toybox::kGutter) || (sideBySide && stacked)) {
        found.push_back("icon at x=" + std::to_string(icon.x) + " within a gutter of \"" + ink.second + "\"");
      }
    }
  }
  for (size_t i = 0; i < out.target.fills.size(); ++i) {
    const fui::Rect& fill = out.target.fills[i];
    if (fill.y < top || fill.width <= 0 || fill.height <= 0) continue;
    for (const auto& ink : inks) {
      if (overlapsVertically(fill, ink.first) && overlapsHorizontally(fill, ink.first) && !contains(fill, ink.first)) {
        found.push_back("a fill at x=" + std::to_string(fill.x) + " y=" + std::to_string(fill.y) + " crosses \"" +
                        ink.second + "\"");
      }
    }
  }
  return found;
}

bool collisionFree(const Rendered& out, const char* screen) {
  const std::vector<std::string> found = weatherCollisions(out);
  for (size_t i = 0; i < found.size() && i < 4; ++i) std::printf("  weather %s: %s\n", screen, found[i].c_str());
  return found.empty();
}

weatherui::SearchModel results(const int count) {
  static const char* const kRegions[] = {"Illinois, United States", "Missouri, United States", "Ohio, United States"};
  weatherui::SearchModel m;
  m.query = "Springfield";
  m.state = weatherui::SearchModel::State::Results;
  m.rowCount = count;
  for (int i = 0; i < count; ++i) {
    m.rows[i].name = "Springfield";
    m.rows[i].region = kRegions[i % 3];
  }
  return m;
}

// Every state every weather screen can be in, built: what the no-provider,
// no-hole and no-collision checks run over.
struct Shot {
  std::string name;
  Rendered out;
};

std::vector<std::unique_ptr<Shot>> everyScreen() {
  std::vector<std::unique_ptr<Shot>> shots;
  const auto add = [&shots](const std::string& name) {
    shots.push_back(std::make_unique<Shot>());
    shots.back()->name = name;
    return &shots.back()->out;
  };
  static const weatherui::Status kStatuses[] = {weatherui::Status::Current, weatherui::Status::Updating,
                                                weatherui::Status::Offline, weatherui::Status::Failed};
  static const char* const kStatusNames[] = {"current", "updating", "offline", "failed"};
  for (int s = 0; s < 4; ++s) {
    weatherui::MainModel week = fullWeek();
    week.status = kStatuses[s];
    week.updated = "UPDATED YESTERDAY 12:59 PM";
    buildMain(*add(std::string("main, ") + kStatusNames[s]), week);
    weatherui::MainModel empty;
    empty.place = "Z\xC3\xBCrich, Switzerland";
    empty.status = kStatuses[s];
    buildMain(*add(std::string("main with nothing, ") + kStatusNames[s]), empty);
    weatherui::MainModel stale = empty;
    stale.stale = true;
    stale.updated = "UPDATED 8 NOV";
    buildMain(*add(std::string("main, stale, ") + kStatusNames[s]), stale);
  }
  for (const bool firstRun : {false, true}) {
    for (const int16_t keyboard : {int16_t{0}, int16_t{360}}) {
      const std::string how = std::string(firstRun ? "first run" : "changing") + (keyboard ? ", keyboard up" : "");
      weatherui::SearchModel m;
      m.firstRun = firstRun;
      m.keyboardHeight = keyboard;
      buildSearch(*add("search typing, " + how), m);
      m.query = "Springfield";
      m.state = weatherui::SearchModel::State::Searching;
      buildSearch(*add("search searching, " + how), m);
      m.state = weatherui::SearchModel::State::NoMatch;
      buildSearch(*add("search no match, " + how), m);
      m.state = weatherui::SearchModel::State::Failed;
      m.offline = false;
      buildSearch(*add("search failed, " + how), m);
      m.offline = true;
      buildSearch(*add("search offline, " + how), m);
      weatherui::SearchModel found = results(weather::kMaxMatches);
      found.firstRun = firstRun;
      found.keyboardHeight = keyboard;
      for (int page = 0; page < 3; ++page) {
        found.page = page;
        buildSearch(*add("search results page " + std::to_string(page) + ", " + how), found);
      }
    }
  }
  for (const bool fahrenheit : {false, true}) {
    weatherui::MenuModel m;
    m.place = "Z\xC3\xBCrich, Switzerland";
    m.fahrenheit = fahrenheit;
    m.updated = "UPDATED 14:07";
    buildMenu(*add(fahrenheit ? "menu, F" : "menu, C"), m);
  }
  return shots;
}

// --- The main screen ----------------------------------------------------------

void mainDrawsTheWeekAndOnlyTheGearIsTappable() {
  Rendered out;
  buildMain(out, fullWeek());
  CHECK(!out.interactions.overflowed());
  CHECK(drewExactly(out, "Z\xC3\xBCrich, Switzerland"));
  CHECK(drewText(out, "PARTLY CLOUDY"));
  CHECK(drewExactly(out, "UPDATED 14:07"));
  for (const char* day : {"WED", "THU", "FRI", "SAT", "SUN", "MON"}) CHECK(drewText(out, day));
  CHECK(drewExactly(out, "RAIN"));
  CHECK(drewExactly(out, "20%"));
  CHECK(clean(out, "main"));
  CHECK(reaches(out, weatherui::ActionMenu));
  // The gear is the only control: the forecast itself is not a button.
  bool bodyInert = true;
  for (int y = toybox::kBodyTop; y < 800; y += 5) {
    for (int x = 0; x < 480; x += 20) bodyInert = bodyInert && out.tap(x, y).action == fui::NO_ACTION;
  }
  CHECK(bodyInert);
}

// The radio's state and the time the forecast was read are two lines, so the
// longest of either is drawn whole: "COULD NOT UPDATE. UPDATED YESTERDAY
// 2:07 PM" on one line was cut to "...UPDATED YESTER..." on the panel.
void mainSaysWhatTheRadioDidAndWhenInFull() {
  const struct {
    weatherui::Status status;
    const char* words;
  } kStates[] = {{weatherui::Status::Updating, "UPDATING..."},
                 {weatherui::Status::Offline, "OFFLINE"},
                 {weatherui::Status::Failed, "COULD NOT UPDATE"}};
  for (const auto& state : kStates) {
    for (const char* updated : {"UPDATED YESTERDAY 12:59 PM", "UPDATED YESTERDAY 23:59", "UPDATED WED 12:59 AM"}) {
      weatherui::MainModel m = fullWeek();
      m.status = state.status;
      m.updated = updated;
      Rendered out;
      buildMain(out, m);
      CHECK(drewExactly(out, state.words));
      CHECK(drewExactly(out, updated));
      CHECK(clean(out, "main, status"));
    }
  }
  // Nothing to say when the forecast is the latest.
  Rendered current;
  buildMain(current, fullWeek());
  CHECK(!drewText(current, "UPDATING"));
  CHECK(!drewText(current, "OFFLINE"));
}

// The forecast on the card was read on an earlier day and the update failed:
// there is no reading for now, so no number is drawn where now goes, and
// today's sky stands in at its left edge, then today's words and range.
void aReadingFromAnotherDayIsNeverNow() {
  weatherui::MainModel m = fullWeek();
  m.hasNow = false;
  m.nowIcon = weather::Icon::Cloud;
  m.sky = "OVERCAST";
  m.status = weatherui::Status::Failed;
  m.updated = "UPDATED SUN 19:03";
  Rendered out;
  buildMain(out, m);
  for (const auto& run : out.target.texts) {
    weatherui::Face face{};
    const bool huge = faceOf(run, face) && face == weatherui::Face::Huge;
    if (huge) std::printf("  weather: \"%s\" drawn where now goes\n", run.text.c_str());
    CHECK(!huge);
  }
  // Today's sky, its ink at the left margin, a group under the place and a
  // line over today's words.
  const FakeTarget::TextRun* place = runAt(out, "Z\xC3\xBCrich, Switzerland");
  const FakeTarget::TextRun* words = runAt(out, "OVERCAST");
  CHECK(place && words);
  bool found = false;
  for (const auto& blit : out.target.blits) {
    if (blit.rect.width != 88) continue;
    found = true;
    const fui::Rect ink = inkOf(blit);
    CHECK(ink.x == toybox::kMargin);
    if (place && words) {
      CHECK(ink.y - inkOf(*place).bottom() == 36);
      CHECK(inkOf(*words).y - ink.bottom() == 12);
    }
  }
  CHECK(found);
  CHECK(drewExactly(out, "H"));
  CHECK(clean(out, "main, no reading"));
  CHECK(collisionFree(out, "main, no reading"));

  // No sky for today either: the words of the range line follow the place.
  m.nowIcon = weather::Icon::None;
  m.sky = "";
  Rendered bare;
  buildMain(bare, m);
  const FakeTarget::TextRun* place2 = runAt(bare, "Z\xC3\xBCrich, Switzerland");
  const FakeTarget::TextRun* h = runAt(bare, "H");
  CHECK(place2 && h);
  if (place2 && h) CHECK(inkOf(*h).y - inkOf(*place2).bottom() == 36);
  CHECK(clean(bare, "main, no reading, no sky"));
}

void mainDrawsOnlyTheDaysItHas() {
  weatherui::MainModel m = fullWeek();
  m.dayCount = 4;
  m.today.hasHigh = false;
  Rendered out;
  buildMain(out, m);
  CHECK(drewText(out, "SAT"));
  CHECK(!drewText(out, "SUN"));
  CHECK(!drewText(out, "MON"));
  // A temperature that was not given is said to be missing, not drawn as 0.
  CHECK(drewText(out, "--"));
}

// A day whose code was null has no sky: nothing is drawn in its place, where
// a cloud used to be.
void aDayWithNoSkyDrawsNoSky() {
  weatherui::MainModel m = fullWeek();
  Rendered all;
  buildMain(all, m);
  m.days[2].icon = weather::Icon::None;
  m.nowIcon = weather::Icon::None;
  Rendered gap;
  buildMain(gap, m);
  CHECK(gap.target.blits.size() + 2 == all.target.blits.size());
  CHECK(clean(gap, "main, no sky"));
  CHECK(collisionFree(gap, "main, no sky"));
  // A week with no skies at all has no sky column.
  for (int i = 0; i < m.dayCount; ++i) m.days[i].icon = weather::Icon::None;
  Rendered none;
  buildMain(none, m);
  CHECK(clean(none, "main, no skies"));
  CHECK(weatherui::skyBitmap(weather::Icon::None, 32) == nullptr);
}

// Under a snow code the chance is labelled SNOW; under anything else RAIN.
void theChanceSaysWhatItIsAChanceOf() {
  weatherui::MainModel m = fullWeek();
  m.chance = "SNOW";
  m.today.rain = 70;
  Rendered snow;
  buildMain(snow, m);
  CHECK(drewExactly(snow, "SNOW"));
  CHECK(!drewExactly(snow, "RAIN"));
  CHECK(drewExactly(snow, "70%"));
}

// "H -28  L -40": a word space between the letter and its value, and a minus
// that is drawn, a figure wide at the middle of the capitals, never Jersey's
// short hyphen typed against the figures.
void aNegativeReadingHasAMinusAndRoom() {
  weatherui::MainModel m = fullWeek();
  m.now = -32;
  m.today.high = -28;
  m.today.low = -40;
  Rendered out;
  buildMain(out, m);
  for (const auto& run : out.target.texts) {
    const bool typedMinus = run.text.size() > 1 && run.text[0] == '-' && run.text[1] >= '0' && run.text[1] <= '9';
    if (typedMinus) std::printf("  weather: a typed minus in \"%s\"\n", run.text.c_str());
    CHECK(!typedMinus);
  }
  for (const char* pair : {"H", "L"}) {
    const FakeTarget::TextRun* letter = runAt(out, pair);
    CHECK(letter != nullptr);
    if (!letter) continue;
    const fui::Rect ink = inkOf(*letter);
    // The nearest fill to its right on its line is the minus.
    int gap = 1000;
    fui::Rect minus{};
    for (const auto& fill : out.target.fills) {
      if (fill.x >= ink.right() && overlapsVertically(fill, ink) && fill.x - ink.right() < gap) {
        gap = fill.x - ink.right();
        minus = fill;
      }
    }
    CHECK(gap >= toybox::kGutter / 2 && gap < toybox::kGutter * 2);
    // At the middle of the capitals, about a figure wide, thinner than tall.
    const int middle = ink.y + ink.height / 2;
    CHECK(minus.y <= middle && minus.bottom() >= middle);
    CHECK(minus.width >= 8 && minus.height < minus.width);
  }
  CHECK(runAt(out, "28") && runAt(out, "40") && runAt(out, "32"));
  CHECK(clean(out, "main, negative"));
  CHECK(collisionFree(out, "main, negative"));
}

void aLongPlaceKeepsItsWeightAndBreaksAtItsHyphens() {
  // A hyphenated name with no space in it takes its second line before
  // anything is cut, in bold.
  weatherui::MainModel m = fullWeek();
  m.place = "Saint-Remy-en-Bouzemont-Saint-Genest-et-Isson, Grand Est";
  Rendered out;
  buildMain(out, m);
  std::vector<const FakeTarget::TextRun*> lines;
  for (const auto& run : out.target.texts) {
    if (run.text.find("Saint") != std::string::npos || run.text.find("Grand Est") != std::string::npos) {
      lines.push_back(&run);
    }
  }
  CHECK(lines.size() == 2);
  std::string whole;
  for (const auto* run : lines) {
    whole += run->text;
    weatherui::Face face{};
    CHECK(faceOf(*run, face));
    CHECK(face == weatherui::Face::ReadingBold || face == weatherui::Face::ReadingBoldSmall);
    CHECK(run->text.find("...") == std::string::npos);
  }
  if (!lines.empty()) CHECK(lines[0]->text.back() == '-');
  CHECK(whole == "Saint-Remy-en-Bouzemont-Saint-Genest-et-Isson, Grand Est" ||
        whole == "Saint-Remy-en-Bouzemont-Saint-Genest-et-Isson,Grand Est");
  CHECK(clean(out, "main, hyphenated place"));
  CHECK(drewText(out, "MON"));

  // Longer than two lines of the smaller cut: still bold, cut once, marked.
  m.place = "Llanfairpwllgwyngyllgogerychwyrndrobwllllantysiliogogogoch Llanfairpwllgwyngyllgogerychwyrndrobwll";
  Rendered cut;
  buildMain(cut, m);
  int marked = 0;
  for (const auto& run : cut.target.texts) {
    if (run.text.find("Llanfair") == std::string::npos) continue;
    weatherui::Face face{};
    CHECK(faceOf(run, face) && face == weatherui::Face::ReadingBoldSmall);
    if (run.text.find("...") != std::string::npos) ++marked;
  }
  CHECK(marked == 1);
  CHECK(clean(cut, "main, place too long"));
}

void aMainWithNoWeekSaysWhyAndOffersWhatHelps() {
  weatherui::MainModel m;
  m.place = "Z\xC3\xBCrich, Switzerland";
  // Nothing on the card yet.
  m.status = weatherui::Status::Updating;
  Rendered getting;
  buildMain(getting, m);
  CHECK(drewText(getting, "GETTING THE FORECAST"));
  CHECK(!reaches(getting, weatherui::ActionRetry));
  m.status = weatherui::Status::Offline;
  Rendered offline;
  buildMain(offline, m);
  CHECK(drewText(offline, "NO FORECAST YET"));
  CHECK(drewText(offline, "Connect to Wi-Fi to get one."));
  CHECK(reaches(offline, weatherui::ActionRetry));
  CHECK(reaches(offline, weatherui::ActionMenu));
  CHECK(clean(offline, "main, nothing yet"));
  m.status = weatherui::Status::Failed;
  Rendered failed;
  buildMain(failed, m);
  CHECK(drewText(failed, "COULD NOT GET THE FORECAST"));
  CHECK(reaches(failed, weatherui::ActionRetry));
  CHECK(clean(failed, "main, failed"));

  // Every day on the card is past: the place, how old it is and UPDATE NOW,
  // and no week, because a week that has happened is not the coming one.
  weatherui::MainModel stale = fullWeek();
  stale.hasForecast = false;
  stale.stale = true;
  stale.updated = "UPDATED 8 NOV";
  stale.status = weatherui::Status::Offline;
  Rendered old;
  buildMain(old, stale);
  CHECK(drewText(old, "NO FORECAST FOR TODAY"));
  CHECK(drewExactly(old, "UPDATED 8 NOV"));
  CHECK(drewExactly(old, "OFFLINE"));
  CHECK(drewText(old, "UPDATE NOW"));
  CHECK(reaches(old, weatherui::ActionRetry));
  for (const char* day : {"WED", "THU", "MON", "PARTLY CLOUDY", "7"}) CHECK(!drewExactly(old, day));
  CHECK(clean(old, "main, stale"));
  stale.status = weatherui::Status::Updating;
  Rendered updating;
  buildMain(updating, stale);
  CHECK(drewExactly(updating, "UPDATING..."));
  CHECK(!reaches(updating, weatherui::ActionRetry));
}

// --- Search ------------------------------------------------------------------

void searchRowsChooseTheirOwnPlace() {
  Rendered out;
  const weatherui::SearchLayout layout = buildSearch(out, results(3));
  CHECK(layout.shown == 3 && layout.pageCount == 1);
  CHECK(!out.interactions.overflowed());
  for (int i = 0; i < 3; ++i) CHECK(reaches(out, weatherui::ActionMatch, i));
  CHECK(!reaches(out, weatherui::ActionMatch, 3));
  CHECK(!reaches(out, weatherui::ActionPage));
  CHECK(reaches(out, weatherui::ActionField));
  CHECK(drewText(out, "Missouri, United States"));
  CHECK(clean(out, "search"));
}

// Ten places on pages: every one of them reachable, a page at a time, each
// page's number a door to it, and no row under the page numbers.
void everyPlaceFoundIsReachable() {
  weatherui::SearchModel m = results(weather::kMaxMatches);
  Rendered first;
  const weatherui::SearchLayout one = buildSearch(first, m);
  CHECK(one.pageCount > 1);
  CHECK(one.first == 0 && one.shown > 0 && one.shown < weather::kMaxMatches);
  CHECK(reaches(first, weatherui::ActionPage, 1));
  CHECK(drewExactly(first, "1") && drewExactly(first, "2"));
  bool reached[weather::kMaxMatches] = {};
  for (int page = 0; page < one.pageCount; ++page) {
    m.page = page;
    Rendered out;
    const weatherui::SearchLayout layout = buildSearch(out, m);
    CHECK(layout.page == page);
    for (int i = layout.first; i < layout.first + layout.shown; ++i)
      reached[i] = reaches(out, weatherui::ActionMatch, i);
    CHECK(clean(out, "search, a page"));
    CHECK(collisionFree(out, "search, a page"));
  }
  bool all = true;
  for (const bool r : reached) all = all && r;
  CHECK(all);
  // A page asked for past the last is the last.
  m.page = 99;
  Rendered past;
  CHECK(buildSearch(past, m).page == one.pageCount - 1);
}

// With the keyboard up the field is being edited: the places found for what
// it said before are not shown, and nothing reaches under the keyboard.
void searchStaysAboveTheKeyboard() {
  weatherui::SearchModel m = results(weather::kMaxMatches);
  m.keyboardHeight = 360;
  Rendered out;
  const weatherui::SearchLayout layout = buildSearch(out, m);
  CHECK(layout.shown == 0);
  CHECK(!reaches(out, weatherui::ActionMatch));
  CHECK(drewText(out, "Type at least two letters"));
  for (const auto& run : out.target.texts) {
    if (run.rect.y > toybox::kHeaderHeight) CHECK(run.rect.bottom() <= 800 - m.keyboardHeight);
  }
}

// A place with no region is one line tall: nothing is drawn under it and the
// next place follows a row gap after its name.
void aPlaceWithNoRegionIsOneLine() {
  weatherui::SearchModel m = results(3);
  m.rows[0].name = "35.69N 139.69E";
  m.rows[0].region = "";
  Rendered out;
  buildSearch(out, m);
  const FakeTarget::TextRun* bare = runAt(out, "35.69N 139.69E");
  CHECK(bare != nullptr);
  const FakeTarget::TextRun* next = nullptr;
  for (const auto& run : out.target.texts) {
    if (!bare || run.text != "Springfield" || run.rect.y <= bare->rect.y) continue;
    if (!next || run.rect.y < next->rect.y) next = &run;
  }
  CHECK(next != nullptr);
  if (bare && next) {
    const int gap = inkOf(*next).y - inkOf(*bare).bottom();
    if (gap != 24) std::printf("  weather: a place without a region is followed %d px later\n", gap);
    CHECK(gap == 24);
  }
}

// What was typed stays in view from its END, in the same bold throughout,
// with the caret after its last letter.
void theFieldShowsTheEndOfWhatWasTyped() {
  weatherui::SearchModel m;
  m.query = "Llanfairpwllgwyngyllgogerychwyrndrobwlll";
  m.keyboardHeight = 360;
  Rendered out;
  buildSearch(out, m);
  const FakeTarget::TextRun* typed = nullptr;
  for (const auto& run : out.target.texts) {
    if (run.text.find("obwlll") != std::string::npos) typed = &run;
  }
  CHECK(typed != nullptr);
  if (!typed) return;
  CHECK(typed->text.rfind("...", 0) == 0);
  CHECK(typed->text.size() > 6 && typed->text.compare(typed->text.size() - 6, 6, "obwlll") == 0);
  weatherui::Face face{};
  CHECK(faceOf(*typed, face) && face == weatherui::Face::ReadingBold);
  // The caret: a thin fill just after the last letter.
  const fui::Rect ink = inkOf(*typed);
  bool caret = false;
  for (const auto& fill : out.target.fills) {
    caret = caret ||
            (fill.width <= 4 && fill.x >= ink.right() && fill.x - ink.right() <= 6 && overlapsVertically(fill, ink));
  }
  CHECK(caret);
  // Short enough to fit: whole, bold.
  m.query = "Spr";
  Rendered shortQuery;
  buildSearch(shortQuery, m);
  const FakeTarget::TextRun* spr = runAt(shortQuery, "Spr");
  CHECK(spr && faceOf(*spr, face) && face == weatherui::Face::ReadingBold);
}

// A place's name in the list is fitted as it is everywhere else: bold 16,
// then bold 12, two lines, and never the regular cut the regions are set in
// ("Saint-Remy-en-Bouzemont-Saint-Genest..." was cut at bold 16 while bold 12
// held all of it).
void longNamesInTheListKeepTheirWeight() {
  for (const char* longName : {"Saint-Remy-en-Bouzemont-Saint-Genest-et-Isson",
                               "Saint-Remy-en-Bouzemont-Saint-Genest-et-Isson-sur-la-Riviere-du-Nord-et-du-Sud"}) {
    weatherui::SearchModel m = results(2);
    m.rows[0].name = longName;
    Rendered out;
    buildSearch(out, m);
    const std::string name = longName;
    int lines = 0;
    std::string whole;
    for (const auto& run : out.target.texts) {
      if (run.text.size() < 4 || name.find(run.text) == std::string::npos) continue;
      ++lines;
      whole += run.text;
      weatherui::Face face{};
      CHECK(faceOf(run, face) && (face == weatherui::Face::ReadingBold || face == weatherui::Face::ReadingBoldSmall));
    }
    CHECK(lines == 2);
    if (whole != name) std::printf("  weather list name drawn as \"%s\"\n", whole.c_str());
    CHECK(whole == name);
    CHECK(clean(out, "search, long name"));
  }
}

void searchSaysWhatHappened() {
  weatherui::SearchModel m;
  m.query = "Xyzzy";
  m.state = weatherui::SearchModel::State::NoMatch;
  Rendered none;
  buildSearch(none, m);
  CHECK(drewText(none, "No place called \"Xyzzy\"."));
  CHECK(!reaches(none, weatherui::ActionMatch));
  CHECK(reaches(none, weatherui::ActionField));

  m.state = weatherui::SearchModel::State::Failed;
  m.offline = true;
  Rendered offline;
  buildSearch(offline, m);
  CHECK(drewText(offline, "Could not search."));
  CHECK(drewText(offline, "Not connected to Wi-Fi."));
  m.offline = false;
  Rendered failed;
  buildSearch(failed, m);
  CHECK(drewText(failed, "Could not search."));
  CHECK(!drewText(failed, "Wi-Fi"));
  // A second line of advice, as a missed search has: what to do, not why.
  CHECK(drewExactly(failed, "Press GO to try again."));
  CHECK(clean(failed, "search, failed"));

  m.state = weatherui::SearchModel::State::Searching;
  Rendered busy;
  buildSearch(busy, m);
  CHECK(drewText(busy, "Searching"));

  m.state = weatherui::SearchModel::State::Typing;
  m.query = "";
  m.firstRun = true;
  Rendered first;
  buildSearch(first, m);
  CHECK(drewText(first, "CHOOSE A CITY"));
  CHECK(drewText(first, "Tap here to type a city"));
  CHECK(clean(first, "search, first run"));
}

// --- Menu --------------------------------------------------------------------------

void menuDoorsGoWhereTheySay() {
  weatherui::MenuModel m;
  m.place = "Springfield, Illinois";
  m.updated = "UPDATED 14:07";
  Rendered c;
  buildMenu(c, m);
  CHECK(!c.interactions.overflowed());
  CHECK(reaches(c, weatherui::ActionChangeCity));
  CHECK(reaches(c, weatherui::ActionFahrenheit));
  // The units in force are filled and do nothing.
  CHECK(!reaches(c, weatherui::ActionCelsius));
  CHECK(reaches(c, weatherui::ActionRefresh));
  CHECK(reaches(c, weatherui::ActionCloseMenu));
  CHECK(drewExactly(c, "Springfield, Illinois"));
  CHECK(drewText(c, "UPDATE NOW"));
  CHECK(clean(c, "menu"));
  m.fahrenheit = true;
  Rendered f;
  buildMenu(f, m);
  CHECK(reaches(f, weatherui::ActionCelsius));
  CHECK(!reaches(f, weatherui::ActionFahrenheit));
}

// The menu's row takes the place as the main screen does: a second line
// before anything is cut, and when even two lines will not hold it, a cut
// between words, never through one ("Bouzemont-S...").
void theMenuFitsThePlaceLikeTheMainScreen() {
  weatherui::MenuModel m;
  m.place = "Saint-Remy-en-Bouzemont-Saint-Genest-et-Isson";
  m.region = "Grand Est";
  m.updated = "UPDATED 14:07";
  Rendered two;
  buildMenu(two, m);
  std::string whole;
  int lines = 0;
  const std::string title = "Saint-Remy-en-Bouzemont-Saint-Genest-et-Isson, Grand Est";
  for (const auto& run : two.target.texts) {
    if (run.text.size() < 4 || title.find(run.text) == std::string::npos) continue;
    whole += run.text;
    ++lines;
  }
  CHECK(lines == 2);
  CHECK(whole == "Saint-Remy-en-Bouzemont-Saint-Genest-et-Isson,Grand Est" ||
        whole == "Saint-Remy-en-Bouzemont-Saint-Genest-et-Isson, Grand Est");
  CHECK(clean(two, "menu, two lines"));
  CHECK(collisionFree(two, "menu, two lines"));

  const std::string longer = "Saint Remy en Bouzemont Saint Genest et Isson sur la Riviere du Nord et du Sud";
  m.place = longer.c_str();
  Rendered cut;
  buildMenu(cut, m);
  int marked = 0;
  for (const auto& run : cut.target.texts) {
    const size_t dots = run.text.find("...");
    if (dots == std::string::npos) continue;
    ++marked;
    // What is kept is whole words: the next letter of the name is a space.
    const std::string kept = run.text.substr(0, dots);
    const size_t at = longer.find(kept);
    CHECK(at != std::string::npos);
    if (at != std::string::npos) {
      const char next = longer[at + kept.size()];
      if (next != ' ') std::printf("  weather menu cut a word: \"%s\"\n", run.text.c_str());
      CHECK(next == ' ');
    }
  }
  CHECK(marked == 1);
  // And the region kept its line.
  CHECK(drewExactly(cut, "Grand Est"));
  CHECK(clean(cut, "menu, cut"));
}

// The region is never the first thing lost: a name too long for its lines
// gives way and the region keeps the last line, whole. A one-word name wider
// than a line ("Llanfairpwllgwyngyllgogerychwyrndrobwllllantysiliogogogoch")
// took "Wales" down with it while a second line stood empty.
void theRegionIsNeverTheFirstThingLost() {
  const char* const kName = "Llanfairpwllgwyngyllgogerychwyrndrobwllllantysiliogogogoch";
  const char* const kLonger = "Saint Remy en Bouzemont Saint Genest et Isson sur la Riviere du Nord et du Sud";
  for (const char* name : {kName, kLonger}) {
    weatherui::MainModel main = fullWeek();
    main.place = name;
    main.region = "Wales";
    Rendered a;
    buildMain(a, main);
    weatherui::MenuModel menu;
    menu.place = name;
    menu.region = "Wales";
    menu.updated = "UPDATED 14:07";
    Rendered b;
    buildMenu(b, menu);
    for (Rendered* out : {&a, &b}) {
      CHECK(drewExactly(*out, "Wales"));
      int nameLines = 0;
      for (const auto& run : out->target.texts) {
        if (run.text.rfind("Llanfair", 0) == 0 || run.text.rfind("Saint", 0) == 0) ++nameLines;
        // Nothing ends on a comma before its ellipsis.
        const bool dangling = run.text.find(",...") != std::string::npos || run.text.find(", ...") != std::string::npos;
        if (dangling) std::printf("  weather: \"%s\" ends on a comma\n", run.text.c_str());
        CHECK(!dangling);
      }
      CHECK(nameLines == 1);
      CHECK(clean(*out, "a name that gives way to its region"));
    }
  }
}

// A region line that will not fit keeps whole parts: "North Rhine-
// Westphalia..." rather than "North Rhine-Westphalia,...".
void aRegionIsCutAtAWholePart() {
  weatherui::SearchModel m = results(3);
  m.rows[0].name = "M\xC3\xBCnster";
  m.rows[0].region = "North Rhine-Westphalia, Germany, Western Europe, Earth";
  m.rows[1].name = "Santo Domingo";
  m.rows[1].region = "Distrito Nacional, Dominican Republic, Caribbean Islands";
  Rendered out;
  buildSearch(out, m);
  bool sawCut = false;
  for (const auto& run : out.target.texts) {
    const size_t dots = run.text.find("...");
    if (dots == std::string::npos) continue;
    sawCut = true;
    const bool dangling = dots > 0 && (run.text[dots - 1] == ',' || run.text[dots - 1] == ' ');
    if (dangling) std::printf("  weather: \"%s\" ends on a comma\n", run.text.c_str());
    CHECK(!dangling);
    // What is kept is whole parts of the region.
    const std::string kept = run.text.substr(0, dots);
    const std::string region = run.text.rfind("North", 0) == 0 ? m.rows[0].region : m.rows[1].region;
    CHECK(region.rfind(kept, 0) == 0 && region.compare(kept.size(), 2, ", ") == 0);
  }
  CHECK(sawCut);
  CHECK(clean(out, "search, cut regions"));
}

// --- Every screen, every state ---------------------------------------------------------

// The places that printed holes: a name the menu fitted down into Jersey's
// button cut lost every letter past ASCII ("So Bernardo do Campo"). Every
// place a city is drawn, at every size its ladder can reach.
void everyPlaceIsDrawnInAFaceWithItsLetters() {
  const char* const kNames[] = {"S\xC3\xA3o Bernardo do Campo, S\xC3\xA3o Paulo",
                                "Saint-\xC3\x89tienne-du-Rouvray, Normandy",
                                "M\xC3\xBCnster, North Rhine-Westphalia",
                                "Lodz, Lodz Voivodeship",
                                "Bad M\xC3\xBCnstereifel, North Rhine-Westphalia",
                                ("Se\xC3\xB1ora de Gu\xC3\xA1nica y Pe\xC3\xB1\xC3\xBA"
                                 "elas, Puerto Rico")};
  for (const char* name : kNames) {
    // As cleanName leaves them: Lodz is folded whole, since two of its
    // letters are not in the reading cuts.
    const std::string place = name;

    weatherui::MainModel main = fullWeek();
    main.place = place.c_str();
    Rendered a;
    buildMain(a, main);
    CHECK(allDrawable(a, "main"));
    CHECK(drewText(a, place.substr(0, 4).c_str()));

    weatherui::MenuModel menu;
    menu.place = place.c_str();
    menu.updated = "UPDATED 14:07";
    Rendered b;
    buildMenu(b, menu);
    CHECK(allDrawable(b, "menu"));
    CHECK(drewText(b, place.substr(0, 4).c_str()));

    weatherui::SearchModel search = results(3);
    const std::string region = place.substr(place.find(", ") + 2);
    const std::string city = place.substr(0, place.find(", "));
    search.rows[1].name = city.c_str();
    search.rows[1].region = region.c_str();
    Rendered c;
    buildSearch(c, search);
    CHECK(allDrawable(c, "search"));
    CHECK(drewText(c, city.substr(0, 4).c_str()));
  }
  for (auto& shot : everyScreen()) CHECK(allDrawable(shot->out, shot->name.c_str()));
}

// The screens never name the forecast's provider, and never explain what can
// be read off them: the credit is in the notices, the docs and the site.
void noScreenNamesItsProviderOrExplainsItself() {
  const char* const kNever[] = {"Open-Meteo",
                                "OPEN-METEO",
                                "open-meteo",
                                "Meteo",
                                "METEO",
                                "Which city is the forecast for?",
                                "Try again in a minute.",
                                "It stays on the card",
                                "Tap the field and press GO",
                                "did not answer"};
  for (auto& shot : everyScreen()) {
    for (const auto& run : shot->out.target.texts) {
      for (const char* never : kNever) {
        if (run.text.find(never) == std::string::npos) continue;
        std::printf("  weather %s: \"%s\"\n", shot->name.c_str(), run.text.c_str());
        CHECK(false);
      }
    }
  }
}

void noWeatherScreenPrintsIntoAnything() {
  for (auto& shot : everyScreen()) {
    CHECK(clean(shot->out, shot->name.c_str()));
    CHECK(collisionFree(shot->out, shot->name.c_str()));
  }
  weatherui::MainModel m = fullWeek();
  m.place = "Llanfairpwllgwyngyll in Anglesey on the Menai Strait";
  Rendered out;
  buildMain(out, m);
  CHECK(collisionFree(out, "main, long place"));
}

void everySkyHasItsBitmapAtEverySize() {
  bool all = true;
  for (int i = 0; i < static_cast<int>(weather::Icon::None); ++i) {
    for (const int size : {32, 88}) {
      const freeink::Icon* icon = weatherui::skyBitmap(static_cast<weather::Icon>(i), size);
      all = all && icon != nullptr && icon->w == size && icon->h == size && icon->bits != nullptr;
    }
  }
  CHECK(all);
  // Two different skies are two different pictures.
  CHECK(weatherui::skyBitmap(weather::Icon::Rain, 32)->bits != weatherui::skyBitmap(weather::Icon::Snow, 32)->bits);
}

// --- Ink, not line boxes -----------------------------------------------------
//
// Measured the way a person sees it: by where the INK is, cap top to baseline
// (Mario, 2026-11-18, measured 47.5 / 25.5 / 19.5 / 17.5 / 14.5 / 17.5 / 20.5 /
// ~29 px down the main screen when it stacked line boxes). One scale on every
// screen: 12 between lines of a block, 24 between rows, 36 between groups.

int gapBetween(const Rendered& out, const char* above, const char* below) {
  const FakeTarget::TextRun* a = runAt(out, above);
  const FakeTarget::TextRun* b = runAt(out, below);
  if (!a || !b) {
    std::printf("  weather: no \"%s\" or no \"%s\" to measure between\n", above, below);
    return -1;
  }
  return inkOf(*b).y - inkOf(*a).bottom();
}

void mainInkFollowsOneScale() {
  weatherui::MainModel m = fullWeek();
  m.status = weatherui::Status::Offline;
  Rendered out;
  buildMain(out, m);
  // Inside the reading: one gap, measured ink to ink, between every pair.
  const int g1 = gapBetween(out, "7", "PARTLY CLOUDY");
  const int g2 = gapBetween(out, "PARTLY CLOUDY", "H");
  const int g3 = gapBetween(out, "H", "OFFLINE");
  const int g4 = gapBetween(out, "OFFLINE", "UPDATED 14:07");
  if (!(g1 == 12 && g2 == 12 && g3 == 12 && g4 == 12))
    std::printf("  weather reading gaps %d %d %d %d\n", g1, g2, g3, g4);
  CHECK(g1 == 12 && g2 == 12 && g3 == 12 && g4 == 12);
  CHECK(gapBetween(out, "Z\xC3\xBCrich, Switzerland", "7") == 36);

  // The week: one pitch for every row, whatever the reading above it took.
  std::vector<int> tops;
  for (const char* day : {"WED", "THU", "FRI", "SAT", "SUN", "MON"}) {
    const FakeTarget::TextRun* run = runAt(out, day);
    CHECK(run != nullptr);
    if (run) tops.push_back(inkOf(*run).y);
  }
  bool even = tops.size() == 6;
  for (size_t i = 2; i < tops.size(); ++i) even = even && tops[i] - tops[i - 1] == tops[1] - tops[0];
  CHECK(even);

  // The space the composition did not need is placed, not left over: as much
  // above the place as below the last row.
  const FakeTarget::TextRun* place = runAt(out, "Z\xC3\xBCrich, Switzerland");
  const FakeTarget::TextRun* last = runAt(out, "MON");
  CHECK(place && last);
  if (place && last) {
    const int above = inkOf(*place).y - (toybox::kHeaderHeight + toybox::kBandRuleGap + toybox::kRule);
    const int below = device().height - inkOf(*last).bottom();
    if (std::abs(above - below) > 1) std::printf("  weather space above %d, below %d\n", above, below);
    CHECK(std::abs(above - below) <= 1);
  }
}

// The menu and the search on the main screen's scale: a caption a line gap
// over what it labels, groups three gutters apart, rows two, by ink.
void menuAndSearchFollowTheSameScale() {
  weatherui::MenuModel menu;
  menu.place = "Springfield, Illinois";
  menu.updated = "UPDATED 14:07";
  Rendered c;
  buildMenu(c, menu);
  const FakeTarget::TextRun* city = runAt(c, "CITY");
  const FakeTarget::TextRun* place = runAt(c, "Springfield, Illinois");
  const FakeTarget::TextRun* units = runAt(c, "UNITS");
  const FakeTarget::TextRun* forecast = runAt(c, "FORECAST");
  const FakeTarget::TextRun* updated = runAt(c, "UPDATED 14:07");
  CHECK(city && place && units && forecast && updated);
  if (city && place && units && forecast && updated) {
    const int first = inkOf(*city).y - (toybox::kHeaderHeight + toybox::kBandRuleGap + toybox::kRule);
    // The boxes under each caption, found by what they hold.
    fui::Rect row{}, units0{}, update{};
    for (const auto& s : c.target.strokes) {
      if (contains(s.rect, inkOf(*place))) row = s.rect;
    }
    for (const auto& run : c.target.texts) {
      if (run.text == "CELSIUS") units0 = run.rect;
      if (run.text == "UPDATE NOW") update = run.rect;
    }
    const int captionToRow = row.y - inkOf(*city).bottom();
    const int rowToUnits = inkOf(*units).y - row.bottom();
    const int unitsToForecast = inkOf(*forecast).y - (units0.y + units0.height / 2 + toybox::kPillHeight / 2);
    const int placeAbove = inkOf(*place).y - row.y;
    const int placeBelow = row.bottom() - inkOf(*place).bottom();
    if (!(first == 36 && captionToRow == 12 && rowToUnits == 36 && unitsToForecast == 36 && placeAbove == placeBelow)) {
      std::printf("  weather menu gaps: first %d, caption-row %d, row-units %d, units-forecast %d, place %d/%d\n",
                  first, captionToRow, rowToUnits, unitsToForecast, placeAbove, placeBelow);
    }
    CHECK(first == 36);
    CHECK(captionToRow == 12);
    CHECK(rowToUnits == 36);
    CHECK(unitsToForecast == 36);
    CHECK(std::abs(placeAbove - placeBelow) <= 1);
    (void)update;
  }

  Rendered s;
  buildSearch(s, results(3));
  fui::Rect field{};
  for (const auto& stroke : s.target.strokes) {
    if (stroke.rect.y > toybox::kHeaderHeight && field.height == 0) field = stroke.rect;
  }
  const int fieldGap = field.y - (toybox::kHeaderHeight + toybox::kBandRuleGap + toybox::kRule);
  std::vector<fui::Rect> inks;
  for (const auto& run : s.target.texts) {
    if (run.rect.y > field.bottom()) inks.push_back(inkOf(run));
  }
  std::sort(inks.begin(), inks.end(), [](const fui::Rect& a, const fui::Rect& b) { return a.y < b.y; });
  CHECK(inks.size() == 6);
  if (inks.size() == 6) {
    const int toFirst = inks[0].y - field.bottom();
    const int inRow = inks[1].y - inks[0].bottom();
    const int betweenRows = inks[2].y - inks[1].bottom();
    if (!(fieldGap == 36 && toFirst == 36 && inRow == 12 && betweenRows == 24)) {
      std::printf("  weather search gaps: band-field %d, field-row %d, in row %d, between rows %d\n", fieldGap, toFirst,
                  inRow, betweenRows);
    }
    CHECK(fieldGap == 36);
    CHECK(toFirst == 36);
    CHECK(inRow == 12);
    CHECK(betweenRows == 24);
  }
}

void theInkHelperPlacesByInk() {
  // A column of three inks: the gaps between inks are the ones asked for, and
  // the spare space goes half above, half below.
  toybox::InkColumn<4> column;
  const int a = column.add(99, 20);  // the first block's gap is ignored
  const int b = column.add(12, 30);
  const int c = column.add(24, 10);
  CHECK(column.height() == 20 + 12 + 30 + 24 + 10);
  column.centre(100, 300);
  CHECK(column.top(a) - 100 == 300 - column.bottom(c));
  CHECK(column.top(b) - column.bottom(a) == 12);
  CHECK(column.top(c) - column.bottom(b) == 24);
  // Too tall for its span: it starts at the minimum edge rather than above it.
  column.centre(100, 150, 16);
  CHECK(column.top(a) == 116);
  CHECK(column.add(0, 1) >= 0 && column.add(0, 1) == -1);

  // inkRect puts the cap top where it is asked, in a real cut's metrics.
  FakeTarget target;
  target.lineH = toybox::kUiCut.lineHeight;
  const fui::Rect r = toybox::inkRect(target, toybox::kUiFont, 10, 200, 100);
  CHECK(r.y + (toybox::kUiCut.ascender - toybox::kUiCut.inkHeight) == 200);
  CHECK(r.height == toybox::kUiCut.lineHeight);
  CHECK(toybox::inkHeight(target, toybox::kUiFont, 2) == toybox::kUiCut.lineHeight + toybox::kUiCut.inkHeight);

  // iconInk finds the drawn shape inside the square: a 32px cloud is wider
  // than it is tall and does not touch the square's edges.
  const fui::Rect cloud = toybox::iconInk(*weatherui::skyBitmap(weather::Icon::Cloud, 32));
  CHECK(cloud.width > cloud.height);
  CHECK(cloud.x > 0 && cloud.y > 0 && cloud.right() < 32 && cloud.bottom() < 32);
}

}  // namespace weathertest

// --- Reading Stats -------------------------------------------------------

namespace rstats {

// A fortnight ending on a Wednesday: this week is the last four columns.
rstatsui::MainModel weekModel(const rstatsui::BookRow* books, const int count) {
  rstatsui::MainModel model;
  model.anySession = true;
  model.year = 2026;
  model.weekSeconds = 214 * 60;
  model.streak = 9;
  const char letters[] = "TFSSMTWTFSSMTW";
  const uint32_t minutes[] = {28, 0, 120, 83, 0, 53, 46, 39, 32, 101, 124, 41, 34, 15};
  for (int i = 0; i < rstatsui::kChartCells; ++i) {
    model.chart[i].seconds = minutes[i] * 60;
    model.chart[i].letter = letters[i];
    model.chart[i].thisWeek = i >= 10;
    model.chart[i].today = i == 13;
  }
  model.books = books;
  model.bookCount = count;
  return model;
}

const rstatsui::BookRow kBooks[] = {
    {"The Left Hand of Darkness", "16 NOV"},
    {"The Hitchhiker's Guide to the Galaxy", "2 NOV"},
    {"Le Comte de Monte-Cristo", "1 OCT"},
    {"The Strange Case of Dr Jekyll and Mr Hyde", "8 SEP"},
    {"Master and Margarita", "19 AUG"},
    {"Godel, Escher, Bach", "2 JUL"},
    {"Zen and the Art of Motorcycle Maintenance", "14 JUN"},
    {"Sapiens", "30 APR"},
    {"Cien anos de soledad", "21 MAR"},
    {"Norwegian Wood", "3 FEB"},
    {"Frankenstein", "9 JAN"},
};
constexpr int kBookCount = static_cast<int>(sizeof(kBooks) / sizeof(kBooks[0]));

void buildMain(Rendered& out, const rstatsui::MainModel& model, rstatsui::Titles& titles) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  rstatsui::buildMain(screen, model, titles);
}

void buildBooks(Rendered& out, const rstatsui::BooksModel& model, rstatsui::Titles& titles) {
  const fui::DeviceContext ctx = device();
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(out.target, ctx, noInput, out.interactions);
  toybox::Screen screen(frame, toybox::themeTokens());
  rstatsui::buildBooks(screen, model, titles);
}

const FakeTarget::TextRun* runOf(const Rendered& out, const char* exact) {
  for (const auto& run : out.target.texts) {
    if (run.text == exact) return &run;
  }
  return nullptr;
}

bool overlaps(const fui::Rect& a, const fui::Rect& b) {
  return a.x < b.right() && b.x < a.right() && a.y < b.bottom() && b.y < a.bottom();
}

}  // namespace rstats

void testReadingStatsMainSaysTheWeekTheStreakAndTheYear() {
  Rendered out;
  rstatsui::Titles titles;
  rstats::buildMain(out, rstats::weekModel(rstats::kBooks, rstats::kBookCount), titles);
  CHECK(drewText(out, "READING STATS"));
  CHECK(rstats::runOf(out, "3 HR 34 MIN") != nullptr);
  CHECK(rstats::runOf(out, "THIS WEEK") != nullptr);
  CHECK(rstats::runOf(out, "9 DAY STREAK") != nullptr);
  CHECK(rstats::runOf(out, "FINISHED IN 2026") != nullptr);
  CHECK(rstats::runOf(out, "11 BOOKS") != nullptr);
  // Every column with reading carries its number, and the empty ones none.
  CHECK(rstats::runOf(out, "124") != nullptr && rstats::runOf(out, "28") != nullptr);
  CHECK(rstats::runOf(out, "0") == nullptr);
  // Today's letter is knocked out of black; no other letter is.
  int whiteLetters = 0;
  for (const auto& run : out.target.texts) {
    if (run.text.size() == 1 && run.color == fui::Color::White) ++whiteLetters;
  }
  CHECK(whiteLetters == 1);
}

void testReadingStatsThisWeekIsSolidAndLastWeekDithered() {
  Rendered out;
  rstatsui::Titles titles;
  const rstatsui::MainModel model = rstats::weekModel(rstats::kBooks, 2);
  rstats::buildMain(out, model, titles);
  int dithered = 0;
  for (const fui::Paint& paint : out.target.fillPaints) {
    if (paint.kind == fui::PaintKind::Dither) ++dithered;
  }
  int earlierDays = 0;
  for (const rstatsui::Day& day : model.chart) {
    if (!day.thisWeek && day.seconds >= 60) ++earlierDays;
  }
  CHECK(earlierDays == 8);
  CHECK(dithered == earlierDays);
}

void testReadingStatsChartNumbersNeverCollide() {
  Rendered out;
  rstatsui::Titles titles;
  rstatsui::MainModel model = rstats::weekModel(rstats::kBooks, 0);
  // The widest numbers a column can carry, side by side.
  for (rstatsui::Day& day : model.chart) day.seconds = 999 * 60;
  model.chart[5].seconds = 1439 * 60;  // a whole day: hours, not four digits
  rstats::buildMain(out, model, titles);
  std::vector<fui::Rect> numbers;
  for (const auto& run : out.target.texts) {
    if (run.text == "999" || run.text == "23H") numbers.push_back(run.rect);
  }
  CHECK(numbers.size() == 14);
  CHECK(rstats::runOf(out, "1439") == nullptr);
  bool apart = true;
  for (size_t i = 0; i < numbers.size(); ++i) {
    for (size_t j = i + 1; j < numbers.size(); ++j) apart = apart && !rstats::overlaps(numbers[i], numbers[j]);
  }
  CHECK(apart);
}

void testReadingStatsDoorOpensTheYearAndNothingSitsOnIt() {
  Rendered out;
  rstatsui::Titles titles;
  rstats::buildMain(out, rstats::weekModel(rstats::kBooks, rstats::kBookCount), titles);
  const fui::DeviceContext ctx = device();
  const int doorY = ctx.height - toybox::kMargin - toybox::kPillHeight / 2;
  CHECK(out.tap(ctx.width / 2, doorY).action == rstatsui::ActionAllBooks);
  CHECK(out.tap(toybox::kMargin + 4, doorY).action == rstatsui::ActionAllBooks);
  CHECK(out.tap(ctx.width - toybox::kMargin - 4, doorY).action == rstatsui::ActionAllBooks);
  CHECK(rstats::runOf(out, "ALL 11 BOOKS") != nullptr);
  // The rows the screen showed are the newest, in order, and none of them
  // reaches the door or the foot of the panel.
  CHECK(titles.count >= 2 && titles.count < rstats::kBookCount);
  const fui::Rect door =
      fui::makeRect(toybox::kMargin, static_cast<int16_t>(ctx.height - toybox::kMargin - toybox::kPillHeight),
                    static_cast<int16_t>(ctx.width - 2 * toybox::kMargin), toybox::kPillHeight);
  for (int i = 0; i < titles.count; ++i) {
    CHECK(std::string(titles.slots[i].title) == rstats::kBooks[i].title);
    CHECK(!rstats::overlaps(titles.slots[i].box, door));
    CHECK(titles.slots[i].box.right() <= ctx.width - toybox::kMargin);
  }
  // Each title sits beside its own date, on the same row.
  for (int i = 0; i < titles.count; ++i) {
    const auto* date = rstats::runOf(out, rstats::kBooks[i].date);
    CHECK(date != nullptr && date->rect.y >= titles.slots[i].box.y - 10 &&
          date->rect.bottom() <= titles.slots[i].box.bottom() + 10);
    CHECK(date != nullptr && date->rect.right() <= titles.slots[i].box.x);
  }
}

void testReadingStatsAShortYearHasNoDoor() {
  Rendered out;
  rstatsui::Titles titles;
  rstats::buildMain(out, rstats::weekModel(rstats::kBooks, 2), titles);
  CHECK(!out.has(rstatsui::ActionAllBooks));
  CHECK(titles.count == 2);
  CHECK(rstats::runOf(out, "2 BOOKS") != nullptr);
  Rendered one;
  rstatsui::Titles oneTitle;
  rstats::buildMain(one, rstats::weekModel(rstats::kBooks, 1), oneTitle);
  CHECK(rstats::runOf(one, "1 BOOK") != nullptr);
}

void testReadingStatsFirstRunSaysWhatWillAppear() {
  Rendered out;
  rstatsui::Titles titles;
  rstatsui::MainModel model;
  model.year = 2026;
  rstats::buildMain(out, model, titles);
  CHECK(rstats::runOf(out, "0 MIN") != nullptr);
  CHECK(rstats::runOf(out, "NO STREAK") != nullptr);
  CHECK(rstats::runOf(out, "MINUTES READ SHOW UP HERE") != nullptr);
  CHECK(rstats::runOf(out, "NONE YET") != nullptr);
  CHECK(titles.count == 0);
  CHECK(!out.has(rstatsui::ActionAllBooks));
}

void testReadingStatsWithoutAClockShowsOnlyHowToSetIt() {
  Rendered out;
  rstatsui::Titles titles;
  rstatsui::MainModel model = rstats::weekModel(rstats::kBooks, rstats::kBookCount);
  model.clockSet = false;
  rstats::buildMain(out, model, titles);
  CHECK(rstats::runOf(out, "NO DATE YET") != nullptr);
  CHECK(rstats::runOf(out, "JOIN WI-FI TO SET IT") != nullptr);
  CHECK(rstats::runOf(out, "THIS WEEK") == nullptr);
  CHECK(rstats::runOf(out, "FINISHED IN 2026") == nullptr);
  CHECK(titles.count == 0);
  // Every line of it fits the panel at the fake ten pixels a character.
  for (const auto& run : out.target.texts) {
    CHECK(static_cast<int>(run.text.size()) * out.target.charW <= device().width - 2 * toybox::kMargin);
  }
}

void testReadingStatsBooksPageThroughTheYear() {
  const int perPage = rstatsui::booksPerPage(device());
  CHECK(perPage >= 8);
  CHECK(perPage < rstats::kBookCount);
  Rendered first;
  rstatsui::Titles page1;
  rstatsui::BooksModel model;
  model.year = 2026;
  model.books = rstats::kBooks;
  model.count = rstats::kBookCount;
  model.pageLabel = "1/2";
  rstats::buildBooks(first, model, page1);
  CHECK(page1.count == perPage);
  CHECK(drewText(first, "1/2"));
  CHECK(rstats::runOf(first, "11 BOOKS") != nullptr);
  CHECK(page1.slots[perPage - 1].box.bottom() <= device().height - toybox::kMargin);

  Rendered second;
  rstatsui::Titles page2;
  model.first = perPage;
  model.pageLabel = "2/2";
  rstats::buildBooks(second, model, page2);
  CHECK(page2.count == rstats::kBookCount - perPage);
  CHECK(std::string(page2.slots[0].title) == rstats::kBooks[perPage].title);
}

// The title fitter, at the fake metric: lines within the box, never more than
// it holds, broken at spaces in Latin and between characters in CJK.
void testReadingStatsTitlesFitTheirBox() {
  FakeTarget target;
  target.lineH = 20;
  const int16_t width = 200;  // twenty fake characters
  const rstatsui::TitleLayout shortOne = rstatsui::layOutTitle(target, "Dune", width, 58);
  CHECK(shortOne.lines == 1 && shortOne.text[0] == "Dune" && shortOne.whole);

  const rstatsui::TitleLayout twoLines = rstatsui::layOutTitle(target, "The Left Hand of Darkness and More", width, 58);
  CHECK(twoLines.lines == 2 && twoLines.whole);
  CHECK(twoLines.text[0] == "The Left Hand of" && twoLines.text[1] == "Darkness and More");

  // No space anywhere: CJK breaks between characters (3 bytes, 30 fake px each).
  const std::string cjk =
      "\xe6\xba\x90\xe6\xb0\x8f\xe7\x89\xa9\xe8\xaa\x9e\xe6\xba\x90\xe6\xb0\x8f\xe7\x89\xa9\xe8\xaa\x9e";
  const rstatsui::TitleLayout broken = rstatsui::layOutTitle(target, cjk.c_str(), 180, 58);
  CHECK(broken.lines == 2 && broken.whole);
  // ...at the LARGEST cut. Breaking between characters is CJK's ordinary line
  // break, not the smallest cut's last resort for a word too wide for its line;
  // a fitter that saw one long word would only manage it at the smallest.
  CHECK(broken.font == fui::FONT_SLOT_TITLE);
  CHECK(broken.text[0] == "\xe6\xba\x90\xe6\xb0\x8f\xe7\x89\xa9\xe8\xaa\x9e\xe6\xba\x90\xe6\xb0\x8f");

  // Past what the box can hold: the lines stay in it and the last says so.
  std::string longest;
  for (int i = 0; i < 40; ++i) longest += "word ";
  const rstatsui::TitleLayout cut = rstatsui::layOutTitle(target, longest.c_str(), width, 58);
  CHECK(!cut.whole);
  CHECK(cut.lines * cut.lineHeight <= 58);
  bool narrow = true;
  for (int i = 0; i < cut.lines; ++i) {
    narrow = narrow && target.measureText(cut.font, cut.text[i].c_str(), fui::TextStyle{}).width <= width;
  }
  CHECK(narrow);
  CHECK(cut.text[cut.lines - 1].size() >= 3 &&
        cut.text[cut.lines - 1].compare(cut.text[cut.lines - 1].size() - 3, 3, "...") == 0);

  // And drawn, every line lands inside the box.
  FakeTarget drawn;
  const fui::Rect box = fui::makeRect(90, 400, width, 58);
  rstatsui::drawTitle(drawn, box, twoLines);
  CHECK(drawn.texts.size() == 2);
  for (const auto& run : drawn.texts) {
    CHECK(run.rect.y >= box.y && run.rect.bottom() <= box.bottom() && run.rect.x == box.x &&
          run.rect.width == box.width);
  }
}

void testBackgammonCheckersContrast() {
  FakeTarget target;
  toybox::Interactions interactions;
  fui::DeviceContext ctx{};
  ctx.width = 800;
  ctx.height = 480;
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(target, ctx, noInput, interactions);
  toybox::Screen screen(frame);
  bgui::BoardModel model;
  model.game.point[0] = -1;
  model.game.point[1] = 1;
  model.game.point[2] = 1;
  model.game.point[3] = -1;
  model.game.whiteBar = 1;
  model.game.blackBar = 1;
  bgui::buildBoard(screen, model);

  auto colorAt = [&](int x, int y) {
    for (size_t i = target.fills.size(); i > 0; --i) {
      const auto& rect = target.fills[i - 1];
      if (x >= rect.x && x < rect.right() && y >= rect.y && y < rect.bottom()) {
        return target.fillPaints[i - 1].color;
      }
    }
    return fui::Color::Transparent;
  };
  auto checkChecker = [&](int x, int y, bool white) {
    CHECK(colorAt(x, y) == (white ? fui::Color::White : fui::Color::Black));
    CHECK(colorAt(x + 11, y) == fui::Color::Black);
    CHECK(colorAt(x + 13, y) == fui::Color::White);
  };
  checkChecker(719, 100, false);
  checkChecker(665, 100, true);
  checkChecker(611, 100, true);
  checkChecker(557, 100, false);
  checkChecker(400, 236, true);
  checkChecker(400, 272, false);

  auto hasEdge = [&](fui::Point from, fui::Point to) {
    for (const auto& line : target.lines) {
      if (line.color == fui::Color::Black && line.width > 0 &&
          ((line.a.x == from.x && line.a.y == from.y && line.b.x == to.x && line.b.y == to.y) ||
           (line.b.x == from.x && line.b.y == from.y && line.a.x == to.x && line.a.y == to.y))) {
        return true;
      }
    }
    return false;
  };
  CHECK(target.triangles.size() == backgammon::kPoints);
  for (const auto& triangle : target.triangles) {
    if (triangle.color != fui::Color::White) continue;
    CHECK(hasEdge(triangle.a, triangle.b));
    CHECK(hasEdge(triangle.b, triangle.c));
    CHECK(hasEdge(triangle.c, triangle.a));
  }
}

void testBackgammonBoardGeometry() {
  fui::DeviceContext ctx{};
  ctx.width = 800;
  ctx.height = 480;
  for (int half = 0; half < 2; ++half) {
    const int start = half * 12;
    const int left = half == 0 ? start + 11 : start;
    const int right = half == 0 ? start : start + 11;
    CHECK(bgui::pointRect(ctx, left).x == 54);
    CHECK(bgui::pointRect(ctx, right).right() == 746);
    for (int column = 0; column < 12; ++column) {
      const int index = half == 0 ? start + 11 - column : start + column;
      const fui::Rect rect = bgui::pointRect(ctx, index);
      if (column != 5 && column != 11) {
        CHECK(rect.right() == bgui::pointRect(ctx, index + (half == 0 ? -1 : 1)).x);
      }
      int selected = -2;
      CHECK(bgui::pointAt(ctx, rect.x, rect.y, selected) && selected == index);
      CHECK(bgui::pointAt(ctx, rect.right() - 1, rect.bottom() - 1, selected) && selected == index);
    }
    CHECK(bgui::pointRect(ctx, 11).x == bgui::pointRect(ctx, 12).x);
    CHECK(bgui::pointRect(ctx, 0).x == bgui::pointRect(ctx, 23).x);
    const int y = bgui::pointRect(ctx, start).y + 10;
    int selected = -2;
    CHECK(bgui::pointAt(ctx, 378, y, selected) && selected == backgammon::kFromBar);
    CHECK(bgui::pointAt(ctx, 421, y, selected) && selected == backgammon::kFromBar);
    CHECK(bgui::pointAt(ctx, 746, y, selected) && selected == backgammon::kBearOff);
  }

  FakeTarget target;
  toybox::Interactions interactions;
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(target, ctx, noInput, interactions);
  toybox::Screen screen(frame);
  bgui::buildBoard(screen, bgui::BoardModel{});
  CHECK(target.triangles.size() == backgammon::kPoints);
  for (size_t i = 0; i < target.triangles.size(); ++i) {
    const fui::Rect rect = bgui::pointRect(ctx, static_cast<int>(i));
    const auto& triangle = target.triangles[i];
    for (const auto& point : {triangle.a, triangle.b, triangle.c}) {
      CHECK(point.x >= rect.x && point.x < rect.right());
      CHECK(point.y >= rect.y && point.y < rect.bottom());
    }
  }
}

void testBackgammonSelection() {
  FakeTarget target;
  toybox::Interactions interactions;
  fui::DeviceContext ctx{};
  ctx.width = 800;
  ctx.height = 480;
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(target, ctx, noInput, interactions);
  toybox::Screen screen(frame);
  bgui::BoardModel model;
  backgammon::start(model.game);
  backgammon::roll(model.game, 3, 5);
  model.picked = 11;
  bgui::buildBoard(screen, model);
  const fui::Rect selected = bgui::pointRect(ctx, 11);
  bool selectionOutlined = false;
  for (const auto& stroke : target.strokes) {
    if (stroke.rect.x == selected.x && stroke.rect.y == selected.y && stroke.rect.width == selected.width &&
        stroke.rect.height == selected.height)
      selectionOutlined = true;
  }
  CHECK(selectionOutlined);
  for (int dest : {14, 16}) {
    const fui::Rect r = bgui::pointRect(ctx, dest);
    const int x = r.x + r.width / 2;
    const int y = r.y + 18;
    bool marked = false;
    for (size_t i = 0; i < target.fills.size(); ++i) {
      const auto& fill = target.fills[i];
      if (target.fillPaints[i].color == fui::Color::Black && x >= fill.x && x < fill.right() && y >= fill.y &&
          y < fill.bottom())
        marked = true;
    }
    CHECK(marked);
  }
}

void testBackgammonDiceText() {
  FakeTarget target;
  toybox::Interactions interactions;
  fui::DeviceContext ctx{};
  ctx.width = 800;
  ctx.height = 480;
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(target, ctx, noInput, interactions);
  toybox::Screen screen(frame);
  bgui::BoardModel model;
  model.game.diceCount = 2;
  model.game.dice[0] = 5;
  model.game.dice[1] = 2;
  bgui::buildBoard(screen, model);
  const FakeTarget::TextRun* score = nullptr;
  const FakeTarget::TextRun* dice = nullptr;
  for (const auto& text : target.texts) {
    if (text.text == "OFF 0 / 0") score = &text;
    if (text.text == "DICE 5 2") dice = &text;
  }
  CHECK(score != nullptr);
  CHECK(dice != nullptr);
  if (score && dice) {
    CHECK(dice->style.font == score->style.font);
    CHECK(dice->rect.right() <= ctx.width);
    CHECK(score->rect.x + score->width <= dice->rect.right() - dice->width);
  }
}

void testBackgammonComputerTurn() {
  FakeTarget target;
  toybox::Interactions interactions;
  fui::DeviceContext ctx{};
  ctx.width = 800;
  ctx.height = 480;
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(target, ctx, noInput, interactions);
  toybox::Screen screen(frame);
  bgui::BoardModel model;
  backgammon::start(model.game);
  model.game.turn = backgammon::kWhite;
  model.yourTurn = true;
  model.computerTurn = true;
  model.computerDieA = 4;
  model.computerDieB = 6;
  model.game.diceCount = 2;
  model.game.dice[0] = 4;
  model.game.dice[1] = 6;
  model.computerDestination = 17;
  bgui::buildBoard(screen, model);
  bool diceFound = false;
  bool rollFound = false;
  for (const auto& text : target.texts) {
    if (text.text == "CPU DICE 4 6") diceFound = true;
    if (text.text == "ROLL") rollFound = true;
  }
  CHECK(diceFound && !rollFound);
  const fui::Rect destination = bgui::pointRect(ctx, 17);
  bool outlined = false;
  for (const auto& stroke : target.strokes) {
    if (stroke.rect.x == destination.x && stroke.rect.y == destination.y && stroke.rect.width == destination.width &&
        stroke.rect.height == destination.height)
      outlined = true;
  }
  CHECK(outlined);
}

void testBackgammonComputerDice() {
  for (int count = 4; count >= 0; --count) {
    FakeTarget target;
    toybox::Interactions interactions;
    fui::DeviceContext ctx{};
    ctx.width = 800;
    ctx.height = 480;
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(target, ctx, noInput, interactions);
    toybox::Screen screen(frame);
    bgui::BoardModel model;
    model.computerTurn = true;
    model.computerDieA = 3;
    model.computerDieB = 3;
    model.computerDestination = count == 0 ? 1 : -2;
    model.game.diceCount = static_cast<uint8_t>(count);
    for (int i = 0; i < count; ++i) model.game.dice[i] = 3;
    bgui::buildBoard(screen, model);
    std::string expected = count == 0 ? "CPU TURN DONE" : "CPU DICE";
    for (int i = 0; i < count; ++i) expected += " 3";
    bool found = false;
    for (const auto& text : target.texts)
      if (text.text == expected) found = true;
    CHECK(found);
  }
  FakeTarget target;
  toybox::Interactions interactions;
  fui::DeviceContext ctx{};
  ctx.width = 800;
  ctx.height = 480;
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(target, ctx, noInput, interactions);
  toybox::Screen screen(frame);
  bgui::BoardModel blocked;
  blocked.computerTurn = true;
  blocked.computerDieA = blocked.computerDieB = 2;
  bgui::buildBoard(screen, blocked);
  bool found = false;
  for (const auto& text : target.texts)
    if (text.text == "CPU DICE 2 2 2 2") found = true;
  CHECK(found);
}

void testBackgammonPassNotice() {
  for (int kind = 0; kind < 3; ++kind) {
    FakeTarget target;
    toybox::Interactions interactions;
    fui::DeviceContext ctx{};
    ctx.width = 800;
    ctx.height = 480;
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(target, ctx, noInput, interactions);
    toybox::Screen screen(frame);
    bgui::BoardModel model;
    model.yourTurn = true;
    model.passNotice = kind != 2;
    model.passWasYours = kind == 0;
    model.computerTurn = kind == 2;
    model.computerPassed = kind == 2;
    model.game.dice[0] = model.game.dice[1] = 2;
    model.computerDieA = model.computerDieB = 2;
    bgui::buildBoard(screen, model);
    const char* expected = kind == 0   ? "YOU PASS: 2 2 2 2"
                           : kind == 1 ? "OPPONENT PASSES: 2 2 2 2"
                                       : "CPU PASSES: 2 2 2 2";
    bool found = false;
    for (const auto& text : target.texts) {
      if (text.text == expected) {
        found = true;
        CHECK(text.width <= text.rect.width);
      }
      CHECK(text.text != "ROLL");
    }
    CHECK(found);
  }
}

void testBackgammonDifficulty() {
  FakeTarget target;
  toybox::Interactions interactions;
  fui::DeviceContext ctx{};
  ctx.width = 800;
  ctx.height = 480;
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(target, ctx, noInput, interactions);
  toybox::Screen screen(frame);
  bgui::buildDifficulty(screen);
  for (int value = 0; value < 3; ++value) {
    bool found = false;
    for (size_t i = 0; i < interactions.count(); ++i) {
      const auto& item = interactions.data()[i];
      if (item.action == bgui::ActionDifficulty && item.value == value && item.rect.width > 0 && item.rect.height > 0)
        found = true;
    }
    CHECK(found);
  }
}

void testBackgammonContinueAndOpening() {
  for (const bool available : {false, true}) {
    FakeTarget target;
    toybox::Interactions interactions;
    fui::DeviceContext ctx{};
    ctx.width = 800;
    ctx.height = 480;
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(target, ctx, noInput, interactions);
    toybox::Screen screen(frame);
    bgui::MenuModel model;
    model.canContinue = available;
    bgui::buildMenu(screen, model);
    bool found = false;
    bool rows[static_cast<int>(bgui::MenuRow::Count)] = {};
    for (size_t i = 0; i < interactions.count(); ++i) {
      const auto& item = interactions.data()[i];
      if (item.action != bgui::ActionMenuRow) continue;
      if (item.value == static_cast<int>(bgui::MenuRow::Continue)) found = true;
      if (item.value >= 0 && item.value < static_cast<int>(bgui::MenuRow::Count)) {
        rows[item.value] = item.rect.width > 0 && item.rect.height > 0 && item.rect.bottom() <= ctx.height;
      }
    }
    CHECK(found == available);
    CHECK(rows[static_cast<int>(bgui::MenuRow::Play)]);
    CHECK(rows[static_cast<int>(bgui::MenuRow::PlayNearby)]);
    CHECK(rows[static_cast<int>(bgui::MenuRow::HowTo)]);
    CHECK(rows[static_cast<int>(bgui::MenuRow::Stats)]);
  }
  FakeTarget target;
  toybox::Interactions interactions;
  fui::DeviceContext ctx{};
  ctx.width = 800;
  ctx.height = 480;
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(target, ctx, noInput, interactions);
  toybox::Screen screen(frame);
  bgui::BoardModel model;
  model.openingNotice = true;
  model.openingWhite = 2;
  model.openingBlack = 6;
  model.game.diceCount = 2;
  bgui::buildBoard(screen, model);
  bool found = false;
  for (const auto& text : target.texts)
    if (text.text == "OPENING: WHITE 2  BLACK 6") found = true;
  CHECK(found);
}

void testBackgammonStats() {
  for (bool confirm : {false, true}) {
    FakeTarget target;
    target.fontLines = {{toybox::kSmallFont, toybox::kTileCut.lineHeight},
                        {toybox::kUiFont, toybox::kUiCut.lineHeight},
                        {toybox::kDisplayFont, toybox::kDisplayCut.lineHeight}};
    toybox::Interactions interactions;
    fui::DeviceContext ctx{};
    ctx.width = 800;
    ctx.height = 480;
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(target, ctx, noInput, interactions);
    toybox::Screen screen(frame);
    bgui::StatsModel model;
    model.stats = {12, 3, 25, 4, 5};
    model.confirmingReset = confirm;
    model.saveError = true;
    bgui::buildStats(screen, model);
    int dataBottom = 0;
    const FakeTarget::TextRun* won = nullptr;
    const FakeTarget::TextRun* lost = nullptr;
    const FakeTarget::TextRun* heading = nullptr;
    const FakeTarget::TextRun* you = nullptr;
    const FakeTarget::TextRun* computer = nullptr;
    const FakeTarget::TextRun* nearby = nullptr;
    for (const auto& text : target.texts) {
      if (text.text == "WON: 12") won = &text;
      if (text.text == "LOST: 3") lost = &text;
      if (text.text == "POINTS") heading = &text;
      if (text.text == "YOU: 25") you = &text;
      if (text.text == "COMPUTER: 4") computer = &text;
      if (text.text == "NEARBY: 5") nearby = &text;
    }
    CHECK(won && lost && heading && you && computer && nearby);
    if (won && lost && heading && you && computer && nearby) {
      CHECK(won->rect.y == lost->rect.y);
      CHECK(won->rect.x == you->rect.x);
      CHECK(lost->rect.x == computer->rect.x && lost->rect.x > won->rect.x);
      CHECK(nearby->rect.x > computer->rect.x);
      CHECK(you->rect.y == computer->rect.y && you->rect.y == nearby->rect.y);
      CHECK(heading->rect.y > won->rect.bottom());
      CHECK(you->rect.y > heading->rect.bottom());
      CHECK(heading->style.font == toybox::kDisplayFont && won->style.font == toybox::kUiFont);
    }
    for (const char* expected : {"STATISTICS", "WON: 12", "LOST: 3", "POINTS", "YOU: 25", "COMPUTER: 4",
                                 "NEARBY: 5", "STATISTICS STORAGE ERROR", confirm ? "CONFIRM RESET" : "RESET", "DONE"}) {
      bool found = false;
      for (const auto& text : target.texts) {
        if (text.text == expected) {
          found = true;
          CHECK(text.width <= text.rect.width);
          CHECK(text.rect.height > 0);
          CHECK(text.rect.bottom() <= ctx.height);
          if (text.text == "STATISTICS STORAGE ERROR") dataBottom = text.rect.bottom();
        }
      }
      CHECK(found);
    }
    bool reset = false;
    bool done = false;
    for (size_t i = 0; i < interactions.count(); ++i) {
      const auto& item = interactions.data()[i];
      if (item.action == bgui::ActionResetStats)
        reset = item.rect.height > 0 && item.rect.bottom() <= ctx.height && item.rect.y >= dataBottom;
      if (item.action == bgui::ActionStatsDone) done = item.rect.height > 0 && item.rect.bottom() <= ctx.height;
    }
    CHECK(reset && done);
  }
}

void testBackgammonHowTo() {
  FakeTarget target;
  target.fontLines = {{toybox::kSmallFont, toybox::kButtonCut.lineHeight},
                      {toybox::kUiFont, toybox::kUiCut.lineHeight}};
  toybox::Interactions interactions;
  fui::DeviceContext ctx{};
  ctx.width = 800;
  ctx.height = 480;
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(target, ctx, noInput, interactions);
  toybox::Screen screen(frame);
  bgui::buildHowTo(screen, bgui::HowToModel{});
  CHECK(bgui::howToPages() == 1);
  int bottom = 0;
  int headings = 0;
  int body = 0;
  for (const auto& text : target.texts) {
    if (text.text == "MOVE:" || text.text == "HIT:" || text.text == "BEAR OFF:") {
      CHECK(text.style.font == toybox::kUiFont);
      ++headings;
      bottom = std::max(bottom, static_cast<int>(text.rect.bottom()));
    }
    if (text.text == "Roll, then tap a checker and a marked point." ||
        text.text == "White moves lower right; black upper right." ||
        text.text == "Hit a lone enemy onto the bar; re-enter first." ||
        text.text == "Bring all checkers home, then tap OFF.") {
      CHECK(text.style.font == toybox::kUiFont);
      CHECK(text.width <= text.rect.width);
      ++body;
      bottom = std::max(bottom, static_cast<int>(text.rect.bottom()));
    }
  }
  CHECK(headings == 3 && body == 4);
  bool doneFound = false;
  for (size_t i = 0; i < interactions.count(); ++i) {
    if (interactions.data()[i].action == bgui::ActionHowToNext) {
      CHECK(bottom <= interactions.data()[i].rect.y);
      doneFound = true;
    }
  }
  CHECK(doneFound);
}

int main() {
  testBackgammonCheckersContrast();
  testBackgammonBoardGeometry();
  testBackgammonSelection();
  testBackgammonDiceText();
  testBackgammonComputerTurn();
  testBackgammonComputerDice();
  testBackgammonPassNotice();
  testBackgammonDifficulty();
  testBackgammonContinueAndOpening();
  testBackgammonStats();
  testBackgammonHowTo();
  weathertest::mainDrawsTheWeekAndOnlyTheGearIsTappable();
  weathertest::mainSaysWhatTheRadioDidAndWhenInFull();
  weathertest::mainDrawsOnlyTheDaysItHas();
  weathertest::aReadingFromAnotherDayIsNeverNow();
  weathertest::aDayWithNoSkyDrawsNoSky();
  weathertest::theChanceSaysWhatItIsAChanceOf();
  weathertest::aNegativeReadingHasAMinusAndRoom();
  weathertest::aLongPlaceKeepsItsWeightAndBreaksAtItsHyphens();
  weathertest::aMainWithNoWeekSaysWhyAndOffersWhatHelps();
  weathertest::searchRowsChooseTheirOwnPlace();
  weathertest::everyPlaceFoundIsReachable();
  weathertest::searchStaysAboveTheKeyboard();
  weathertest::aPlaceWithNoRegionIsOneLine();
  weathertest::theFieldShowsTheEndOfWhatWasTyped();
  weathertest::longNamesInTheListKeepTheirWeight();
  weathertest::searchSaysWhatHappened();
  weathertest::menuDoorsGoWhereTheySay();
  weathertest::theMenuFitsThePlaceLikeTheMainScreen();
  weathertest::theRegionIsNeverTheFirstThingLost();
  weathertest::aRegionIsCutAtAWholePart();
  weathertest::everyPlaceIsDrawnInAFaceWithItsLetters();
  weathertest::noScreenNamesItsProviderOrExplainsItself();
  weathertest::noWeatherScreenPrintsIntoAnything();
  weathertest::everySkyHasItsBitmapAtEverySize();
  weathertest::mainInkFollowsOneScale();
  weathertest::menuAndSearchFollowTheSameScale();
  weathertest::theInkHelperPlacesByInk();
  notestest::aNoteAsleepIsReadOnlyAndTaller();
  wordletest::everyKeyIsWhereItIsDrawn();
  wordletest::aFinishedGameShowsTheAnswerAndLetsGo();
  wordletest::theNotAWordLineIsDrawn();
  wordletest::theMenuOffersTodayOnlyWhenThereIsOne();
  notestest::aWrappedDoneItemIsStruckOnEveryLine();
  notestest::anUndoneWrappedItemIsNotStruck();
  notestest::longItemsNeverLeaveTheirRowOnAList();
  notestest::longLinesNeverLeaveTheirRowOnANote();
  notestest::longDeckCardsStayInsideTheirCard();
  notestest::aLongItemDoesNotShrinkTheOthers();
  notestest::everyItemLandsOnExactlyOnePage();
  notestest::aLongNoteFlowsWithoutLosingAWord();
  notestest::aLongDeckNameWrapsInsideItsCard();
  notestest::aListPageHoldsEveryRowItHasRoomFor();
  notestest::anItemCutAtItsCapStillSaysSo();
  notestest::everyItemIsOnThePageItsSaidToBeginOn();
  notestest::aHugeUnbrokenRunIsCheapAndLosesNothing();
  notestest::theMenuSaysWhereEditingIs();
  heartsDrawsNothingOnTopOfAnythingElse();
  heartsPassOwnsTheTable();
  heartsScoreSaysWhatHappened();
  heartsMenuFillsItsPanel();
  heartsHowToTeachesTheTwoTrickyRules();
  testWallpapersGridHasTwoColumns();
  testWallpapersCellsStayOnScreen();
  testWallpapersCellHitTestMatchesDraw();
  testWallpapersChromeSaysTapToSetWhenNothingIsSet();
  testWallpapersChromeIsQuietWhenSomethingIsSet();
  testWallpapersChromeShowsThePage();
  testWallpapersChromeWarningVerbatim();
  testWallpapersChromeSaysWhenLiveIsTheSleepScreen();
  testWallpapersChromeSaysWhenANoteIsTheSleepScreen();
  testWallpapersChromeLiveDoesNotDisplaceTheNoteOrTheWarning();
  testWallpapersEmptyStateSaysSomething();
  testWallpapersCaptionNeverCollidesWithArtwork();
  // testWallpapersHelpCardPointsAtTheUploader is NOT here: app/wallqr deleted
  // buildHelp and the test with it. Both sides' remaining wallpapers tests run.
  testWallpapersSheetOffersPreviewAndDelete();
  testWallpapersSheetSaysWhenItIsTheOneInUse();
  testWallpapersConfirmSaysTheCostAndOffersBoth();
  testWallpapersSheetShrinksALongNameRatherThanMarkingIt();
  testWallpapersConfirmReusesTheSheetsDeletePixelsForItsSafeHalf();
  testWallpapersAddScreenDropsAnAddressItCannotStandBehind();
  testWallpapersOfferReachesTheAddFlow();
  testNoPaperAboveAnyHeaderBand();
  testAHandDrawnRightLabelSitsOnTheTitlesLine();
  testTheHeaderTitleStaysOutOfTheCoveredRows();
  testTheHeaderBandBottomIgnoresTheBezel();
  testTheBandIsAbsoluteWithoutBeingAsked();
  testTheGlassNeverMovesABodyTop();
  testTheHandRolledBodyTopMatchesTheReservedOne();
  testEveryAppsBodyStartsOnTheSameRow();
  testTheWallpapersThumbnailsStayBigEnoughToRead();
  testTriviaOptionsCarryTheirIndex();
  testTriviaAlwaysOffersAWayOut();
  testTriviaDrawsNoOptionsWithoutAQuestion();
  testWikipediaSearchRowsCarryTheirIndex();
  testWikipediaArticleChromeLeavesThePageItsRoom();
  testWikipediaArticleChromeKeepsItsMargins();
  testWikipediaRecentTrailIsDivided();
  testWikipediaArticleTitleFitsTheRoomItGets();
  testWikipediaContentsRowsCarryTheHeading();
  testWikipediaInstallSaysTheAddressFirst();
  testWikipediaChooserCardsOpenTheirPack();
  testWikipediaChooserFitsEveryPack();
  testWikipediaHomeBandNamesTheLanguage();
  testWikipediaInstallNamesTheLanguage();
  testWikipediaInstallFitsEveryState();
  testWikipediaTitleNeverStartsALineWithASlash();
  testWikipediaRecentCaptionNeverStandsAlone();
  testWikipediaTitlesBreakWhereTheirLanguageDoes();
  testWikipediaShiftReadsOneWayEverywhere();
  testWikipediaArticleBandSaysWhenItCutsTheTitle();
  testNoKeyboardLabelIsElided();
  testTriviaSettingsShowsTheToggleAndItsState();
  testTriviaSettingsRowsCarryTheirIndex();
  testTriviaMenuRowsCarryTheirOwnAction();
  testTheSeaSaltCardYouTapIsTheCardTheRulesGet();
  testTheSeaSaltChromeIsTappableAndTheCallPillIsEarned();
  testTheSeaSaltCallChoiceSaysWhatEachWordCosts();
  testTheSeaSaltRoundOverNamesTheBet();
  testTheSeaSaltCardBandsNeverCollide();
  testEverySeaSaltHintFitsTheBox();
  testTheSeaSaltTutorialPagesAndEnds();
  testEitherSideSeesItsOwnHqAtTheBottom();
  testTheFinishedBoardCarriesItsOwnEnding();
  testTheResultScreenReads();
  testJaipurRecordLine();
  testEveryRulesPositionCouldExist();
  testTheTerrainCardNeverTruncatesWhatItDraws();
  testNoRulesPageDrawsOverItsOwnButtons();
  testTheForeheadKeyLabelsSitOnTheEdgesTheyAct();
  testTheForeheadRoundIgnoresTapsWhereFingersGrip();
  testTheForeheadCardNeverDrawsPastItsBox();
  testTheForeheadPagingWraps();
  testTheForeheadResetSaysWhatItDestroysAndAsksFirst();
  testTheForeheadStartControlLooksLikeAButton();
  testTheForeheadPickerReportsAbsoluteCategories();
  testTheForeheadResultsMarkTheUnansweredCardApart();
  testToyBattleShell();
  testAFrozenCardLooksDifferent();
  testSearchingAsksNothing();
  testTheSudokuGridAndItsHitTestAreExactInverses();
  testHeaderTextClearsItsChips();
  testSudokuBoxRulesStandOutFromCellLines();
  testTheSudokuPadAndItsHitTestAreExactInverses();
  testTheSudokuBoardSpendsThreeInteractions();
  traintrackstest::gridAndHitTestAreExactInverses();
  traintrackstest::eachLevelFitsThePanel();
  traintrackstest::theBoardSpendsFiveControls();
  traintrackstest::everyClueIsWhole();
  traintrackstest::aFreshBoardOffersNoHistory();
  traintrackstest::aSolvedBoardStopsOfferingHelp();
  traintrackstest::theStatusIsQuietWhileSolving();
  traintrackstest::checkAndHintMarkTheSquareNotThePiece();
  traintrackstest::theCheckNotchClearsACornerCurve();
  traintrackstest::theHowToBoardStandsStill();
  traintrackstest::theBoardButtonsKeepThePageMargin();
  traintrackstest::theStationsAreTwoMatchingDots();
  traintrackstest::theSolvedBoardIsTheResult();
  traintrackstest::theFrontDoorIsContinueOrNew();
  traintrackstest::theNewPuzzleScreenShowsWhatItDeals();
  traintrackstest::everyHowToPageFitsAndMovesOn();
  traintrackstest::theBottomRowReachesTheEdge();
  traintrackstest::aHoldIsDrawnBeforeItFires();
  testTheSudokuCapsuleIsInertUntilTheGridIsFinished();
  testTheSudokuUndoDimsRatherThanVanishing();
  testTheSudokuDoorAgreesWithItsCaption();
  testEverySudokuScreenStaysOnThePanel();
  testEverySudokuLessonPagesAndClearsItsButton();
  testTheSudokuOrnamentCarriesTheGame();
  testTheSudokuFrontDoorNeverSharesInkBetweenTwoLines();
  testPicrossBoardSpendsFewInteractions();
  testPicrossGridHitTestIsExactInverse();
  testPicrossDrawsEveryClue();
  testPicrossPickerHidesUnsolvedNames();
  testPicrossPickerPagesTheWholeBank();
  testPicrossShowsTheSizeOnlyOnTheTabs();
  testPicrossPickerTabsReachEveryTier();
  testPicrossMistakeIsAMarkNotAFilledCell();
  testPicrossPageStepClampsAtBothEnds();
  testPicrossPickerFitsTheInteractionBuffer();
  testPicrossWinDrawsNoDesignerCredit();
  testPicrossWinRevealsNameAndGrade();
  testPicrossWinWithoutANameDrawsNoBand();
  testMurdleGridResolvesEveryCellItDrew();
  testMurdleGridEdgesAreLive();
  testMurdleRefusalDoesNotMoveTheGrid();
  testMurdleGridDrawsMarksItIsGiven();
  testMurdleClueFaceIsPagedAndNeverOverflows();
  testMurdleSettingsPicksAnAbsoluteTier();
  testMurdleAccusationIsInertUntilComplete();
  testMurdleMenuHeadlineIsTheDoorAcrossItsWidth();
  testSeatsSayWhatEachPlayerHasDecided();
  testTheRematchShowsBothAnswers();
  testTheRematchBandIsNotTheWayOut();
  testTheLoneWayOutKeepsTheBottomBand();
  testACapsuleThatChangedMeaningWaitsForThePanel();
  testARepaintThatChangedNothingStillAnswers();
  testAnUnshownRebuildDoesNotCountAsShown();
  testACapsuleThatWasDeadMidGameAlsoWaits();
  testAControlComingBackToLifeAlsoWaits();
  testTheRevealGateWaitsForOnePaintAndThenLatches();
  testTheSurfaceGateHoldsAChangedMeaningAndPassesAnUnchangedOne();
  testMeaningsMixPositionally();
  testAPublishingBufferDigestsWhatThePanelIsShowing();
  testBeginBuildDigestsThePublishedGenerationNotTheBuildingOne();
  testAnOptionPopupHighlightRepaintStillAnswers();
  testAnOpponentWhoHasGoneTakesTheButtonWithThem();
  testRowModel();
  testSettingsOpenedFromTheMenuOffersOnlyPreferences();
  testSettingsScreen();
  testSettingsRouting();
  testBoardChrome();
  testConnectionsLostBoard();
  testConnectionsWonBoard();
  testConnectionsTilesShareOneSize();
  testConnectionsCalendarEveryDayIsReachable();
  testCalendarMarksClearTheirDate();
  testConnectionsMenuOrnamentOpensArchive();
  testConnectionsHowToFitsOnePage();
  testConnectionsImportSaysSomethingIsHappening();
  testBattleshipStartMenu();
  testBattleshipCapsuleIsOnlyATriggerWhenItSaysSo();
  testBattleshipWaitingCapsuleIsNotDithered();
  testBattleshipPlacementControls();
  testHnReaderFooter();
  testHnReaderDisabledControls();
  testHnReaderSwapLabelFollowsMode();
  testHnReaderTextStaysInItsRect();
  testHnNotice();
  testHnEveryNoticeCarriesAWayOff();
  testRssPostsRowsOpenTheirOwnPost();
  testRssEveryPageDrawsItsRows();
  testRssScrollTrackHasItsAir();
  testToyboxScrollTrackEndsWithTheRows();
  testRssSegments();
  testRssFeedsScreen();
  testRssEmptyStates();
  testRssPhoneScreen();
  testRssReaderHasNoSecondView();
  testRssRefreshCarriesAWayOut();
  testRssHeadlineRoomFollowsTheSite();
  testHnList();
  testHnEmptyFrontPageOffersAWayOnward();
  testHnEmptyStateStacksWithoutOverlap();
  testHnFitLines();
  testHnReaderShowsWhereYouAre();
  testHnReaderSaveFailedToastStaysOnTheReader();
  testHnSaveMarkIsLoudestWhenSaved();
  testHnAThreadCanBeKept();
  testTheColumnYouTapIsTheColumnTheRulesGet();
  testRowZeroIsDrawnAtTheBottom();
  testTheConnectFourGridKeepsOffTheChrome();
  testTheBoardSaysWhoseDrop();
  testTheConnectFourResultNamesTheOutcomeFromYourSeat();
  testTheConnectFourLipDimsWithoutChangingShape();
  testTheRackShowsEveryTroopYouHold();
  testTheRackTileYouTapIsTheTroopYouGet();
  testAFullBoardDoesNotOverflowTheInteractionBuffer();
  testThePointYouTapIsThePointTheRulesGet();
  testTheBoardKeepsOffTheChromeAndTheSeats();
  testTheBoardSaysWhoseMoveAndWhatIsWrongWithTheMove();
  testTheCountScreenOffersBothWaysOut();
  testTheResultNamesTheWinnerFromYourSeat();
  testTheSettingsRowsSayWhatTheyAre();
  testTheFrontDoorIsThreeDoors();
  testTheHexCellYouTapIsTheCellTheRulesGet();
  testTheHexBoardRunsCornerToCornerAndClearsTheChrome();
  testTheHexBoardNamesBothSeatsAndTheirEdges();
  testTheHexResultNamesTheWinnerFromYourSeat();
  testTheHexSettingsRowsSayWhatTheyAre();
  testTheHexFrontDoorIsThreeDoors();
  testTheHexBorderIsOneBandRoundTheBoard();
  testTheHexSeatCardIsCentredAsOneGroup();
  testTheHexResultDoorsKeepClearOfTheBoard();
  testTheHexSettingsSayOnlyTheirRows();
  testTheHexFrontDoorIsTheBoardAndTheRecord();
  testTheSquareYouTapIsTheSquareTheRulesGet();
  testTheBoardKeepsOffTheChrome();
  testTheBoardSaysWhoseMoveAndWho();
  testTheResultNamesTheOutcomeFromYourSeat();
  testTheCheckersHowToPagesAndEnds();
  testShelfFolderDrawsItsOwnNameAndRows();
  testShelfFolderMarksNoRow();
  testToyboxRowGeometryIsWhatTheListActuallyUses();
  testShelfIconsFollowTheRowsWhenTheListScrolls();
  testTheHeaderBandOpensAndClosesTheChooser();
  testThePageCounterClearsTheCorner();
  testTheChooserKeepsTheSamePageGeometry();
  testTheChooserDrawsABoxPerRowAndTicksTheShownOnes();
  testTheChooserWordsFitTheirBands();
  testAChooserRowTogglesInsteadOfOpening();
  testAnEmptyFolderIsItsOwnWayBack();
  testTheShelfPagesWhenAFolderOverflows();
  testAPageStepMovesExactlyOnePage();
  testTheShelfStepStopsAtBothEnds();
  testAFolderComesBackToThePageItWasLeftOn();
  testThePageMarksReadAsAControl();
  testARowOnARestoredPageOpensItsOwnGame();
  testAFolderWithoutADeviceNameHasNoFooter();
  testTheShelfFooterIsADoorWithAFaceOnIt();
  testPlayerOffersThreeSeparateWords();
  testPlayerWordsTileTheRowWithoutGapsOrOverlap();
  testPlayerDrawsTheFaceItsNameDescribes();
  testPlayerBackLeaves();
  testEveryWordHasTheArtworkItNames();
  testAnUnreadableNameDrawsThePlainHead();
  testABoardShowsWhoYouArePlaying();
  testBothSeatsWearTheirOwnFace();
  testStudyDeckLeadsWithTheCount();
  testStudyDeckBracketsSitOnTheMargin();
  testStudyDeckBracketsClearTheWordsAboveThem();
  testStudyHeadlineIsTheHitTarget();
  testStudyDeckUnderAWrongClockSaysTheDateNotTheCount();
  testStudyDeckRowSwitchesOnlyWhenThereIsSomewhereToGo();
  testStudyOffersNothingWhenNothingIsDue();
  testStudyForecastBarsStayInsideTheirPanel();
  testStudyRecordShowsTheStreak();
  testStudyPanelSaysSoWhenItHasNothing();
  testStudyWarnsWhenAReviewDidNotSave();
  testStudyPagerTakesTheFootOfTheCard();
  testStudyPagerDrawsOnlyForALongFace();
  testStudyPagerDimsTheSpentArrow();
  testStudyPagerArrowsAreWhereTheyAreDrawn();
  testInsiderCitizenIsNeverToldTheWord();
  testInsiderFaceDownCardShowsNothingAtAll();
  testInsiderFaceDownCardTakesATapAnywhere();
  testInsiderMasterCannotBeAccused();
  testInsiderVoteWaitsForAChoice();
  testInsiderSteppersDieAtTheEnds();
  testInsiderRevealAlwaysSaysTheWord();
  testInsiderTutorialLosesNoWords();

  testKnucklebonesMenuOffersItsThreeRows();
  testTappingAColumnReportsThatColumn();
  testTheBoardOnlyAcceptsAColumnOnYourOwnTurn();
  testTheMinesweeperBoardFitsThePanel();
  testTheCounterSaysWhatItCounts();
  testTheBoardStaysWithinItsOwnArea();
  testTheMinesweeperResultNamesTheOutcome();
  testTheSettledBoardStaysAndWearsItsVerdict();
  testTheHowToPagesAndEndsOnGotIt();
  testTheMinesweeperMenuLeadsWithTheRecord();
  testTheTwoGridsDoNotOverlap();

  testMurdleGridResolvesEveryCellItDrew();
  testTheCellYouTapIsTheCellTheRulesGet();

  reportReaderPaintCost();
  testTheWindowDrawsWhatTheWholeDocumentWouldHave();
  testAPageTurnDoesNotCostTheWholeArticle();
  testAnArticleIsWrappedOnceHoweverManyPagesAreTurned();
  testANarrowerPanelIsNotDrawnFromTheWiderPanelsWrap();
  testABiggerReadingSizeIsNotDrawnFromTheSmallerOnesWrap();
  testAnotherArticleOfTheSameLengthIsNotDrawnFromTheFirstsWrap();
  testAKernPairTheKeyCannotSeeIsCaughtByTheWindow();
  testEveryPageTogetherIsTheWholeArticle();
  testABreakThatMovesWithoutChangingTheCountIsStillCaught();
  testTheCountBuildReaderReturnsIsTheOneItDrew();
  testTheFingerprintReadsTheStyleAndNotJustTheTarget();
  testADocumentEndingInANewlineIsStillWrappedOnce();
  testTheHackerNewsReaderAlsoWrapsOncePerDocument();
  testTheEmptyQueueStillOffersSync();
  testTappingAQueueRowOpensThatArticle();
  testTheQueueTitleWidthLeavesRoomForThePosition();
  testTheReaderPagesAndArchives();
  testArchiveIsLiveOnTheLastPage();
  testArchiveIsNotBetweenThePageControls();
  testTheQueueOffersUndoOnlyAfterAnArchive();
  testPairedQueueOffersAccountBesideSync();
  testDisconnectConfirmMakesKeepThePrimaryAnswer();
  testALongTitleIsEllipsisedRatherThanClipped();
  testTheReaderTextGoesInTheReaderBody();
  testWavelengthSpectrumEndsShareOneSize();
  testWavelengthNothingIsDrawnThroughAnything();
  testWavelengthEveryRevealOffersAWayOn();
  testWavelengthTheFourThatWereDropped();
  testWavelengthTheLockIsAnOrdinaryButton();
  testWavelengthAStaleGameIsOfferedNotTaken();
  testWavelengthEverySlotIsTappable();
  testWavelengthLayoutIsDerivedNotAbsolute();
  testWavelengthNoSessionScoreButtonIsHonest();
  testWavelengthIconsClearOfText();
  testFitLinesCutsAnUnbreakableTokenRatherThanVanishing();

  testInkCentredPutsTheInkInTheMiddleOfAnyBox();
  testAShortBoxIsWhatMakesTheCorrectionNecessary();
  testAMinesweeperDigitIsCentredInItsCell();
  testAKnucklebonesColumnTotalClearsItsBand();
  triviaReportScreensClearTheChrome();
  solitaireDrawsOneRuleAndClearsIt();
  solitaireDeepColumnKeepsItsTopOpenCardReadable();
  theChromeProbeCatchesEveryDrawKind();
  everyBandCarriesItsRule();
  yahtzeeScreensClearTheChrome();
  yahtzeeDiceClearTheHeader();

  testReadingStatsMainSaysTheWeekTheStreakAndTheYear();
  testReadingStatsThisWeekIsSolidAndLastWeekDithered();
  testReadingStatsChartNumbersNeverCollide();
  testReadingStatsDoorOpensTheYearAndNothingSitsOnIt();
  testReadingStatsAShortYearHasNoDoor();
  testReadingStatsFirstRunSaysWhatWillAppear();
  testReadingStatsWithoutAClockShowsOnlyHowToSetIt();
  testReadingStatsBooksPageThroughTheYear();
  testReadingStatsTitlesFitTheirBox();

  std::printf("chrome probe: %d header renders measured, %d renders had no band\n", chromeScreensMeasured,
              chromeScreensSkipped);
  std::printf("header row probe: %d headers had a back control beside a title\n", headerRowsMeasured);
  // The probe measuring nothing is a silent regression, not a pass. This number
  // only goes up as screens are added; if it collapses, the renders stopped
  // drawing chrome and the probe quietly stopped being a check.
  check(chromeScreensMeasured >= 200, "the chrome probe measured the suite's header renders", __LINE__);
  std::printf("%d checks, %d failed\n", checksRun, checksFailed);
  return checksFailed == 0 ? 0 : 1;
}
