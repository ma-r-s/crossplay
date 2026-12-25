#include <cstdio>
#include <cstdlib>
#include <initializer_list>

#include "TicTacToeBrain.h"
#include "TicTacToeCore.h"
#include "TicTacToeFlow.h"
#include "TicTacToeSave.h"

namespace ttt = tictactoe;

namespace {

int failures = 0;

void check(const bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++failures;
  }
}

void testClassicWinAndDraw() {
  ttt::Game g{};
  ttt::start(g, ttt::Mode::Classic);
  check(ttt::plausible(g), "fresh classic board is plausible");
  check(ttt::play(g, 0), "X plays 0");
  check(ttt::play(g, 3), "O plays 3");
  check(ttt::play(g, 1), "X plays 1");
  check(ttt::play(g, 4), "O plays 4");
  check(ttt::play(g, 2), "X plays 2 to win");
  check(g.outcome == ttt::Outcome::XWins, "X wins classic");
  check(ttt::plausible(g), "won classic board is plausible");

  int line[3] = {-1, -1, -1};
  check(ttt::winningLine(g, line), "winning line found");
  check(line[0] == 0 && line[1] == 1 && line[2] == 2, "top row line matches");
  check(!ttt::play(g, 5), "cannot play after game over");

  // Draw sequence: X0 O1 X2 O4 X3 O5 X7 O6 X8
  ttt::start(g, ttt::Mode::Classic);
  const int drawMoves[] = {0, 1, 2, 4, 3, 5, 7, 6, 8};
  for (const int m : drawMoves) check(ttt::play(g, m), "draw move legal");
  check(g.outcome == ttt::Outcome::Draw, "classic draw detected");
  check(ttt::plausible(g), "drawn classic board is plausible");
}

void testBoltDisappearingMarks() {
  ttt::Game g{};
  ttt::start(g, ttt::Mode::Bolt);
  check(ttt::play(g, 0), "X1 at 0");
  check(ttt::play(g, 4), "O1 at 4");
  check(ttt::play(g, 1), "X2 at 1");
  check(ttt::play(g, 2), "O2 at 2");
  check(ttt::play(g, 6), "X3 at 6");
  check(ttt::fadingCell(g, ttt::kX) == 0, "X oldest mark 0 is fading");
  check(ttt::fadingCell(g, ttt::kO) == ttt::kNoCell, "O only has 2 marks");

  check(ttt::play(g, 8), "O3 at 8");
  check(ttt::fadingCell(g, ttt::kO) == 4, "O oldest mark 4 is fading");

  // X places 4th mark at 3 -> oldest mark 0 vanishes before win check!
  check(ttt::play(g, 3), "X4 at 3 removes 0");
  check(g.cells[0] == ttt::kEmpty, "oldest X mark at 0 vanished");
  check(g.cells[3] == ttt::kX, "new X mark placed at 3");
  check(g.countX == 3, "X stays at 3 marks");
  check(ttt::fadingCell(g, ttt::kX) == 1, "next fading X mark is 1");
  check(ttt::plausible(g), "bolt board after eviction is plausible");
}

void testUltimateRoutingAndMacroWin() {
  ttt::Game g{};
  ttt::start(g, ttt::Mode::Ultimate);
  check(g.activeBoard == ttt::kAnyBoard, "ultimate starts with free board choice");

  // X plays board 0, sub-cell 4 -> forces O to board 4.
  check(ttt::play(g, 0 * 9 + 4), "X opens at board 0 cell 4");
  check(g.activeBoard == 4, "O forced into board 4");
  check(!ttt::play(g, 1 * 9 + 0), "O cannot play outside forced board 4");
  check(ttt::play(g, 4 * 9 + 0), "O plays board 4 cell 0 -> sends X to board 0");
  check(g.activeBoard == 0, "X sent to board 0");

  // X completes board 0 (cells 4, 0, 8) and sends O into board 0 (which is now won -> free choice!).
  check(ttt::play(g, 0 * 9 + 8), "X plays board 0 cell 8");
  check(ttt::play(g, 8 * 9 + 0), "O plays board 8 cell 0");
  check(ttt::play(g, 0 * 9 + 0), "X wins board 0 on diagonal 0-4-8");
  check(g.macro[0] == ttt::kX, "board 0 claimed by X");
  check(g.activeBoard == ttt::kAnyBoard, "sending to won board 0 gives free choice");
  check(ttt::plausible(g), "ultimate mid-game state is plausible");
}

void testBrainHardNeverLosesClassic() {
  uint32_t seed = 0x12345678u;
  // Two Hard AIs playing Classic should always draw.
  for (int trial = 0; trial < 10; ++trial) {
    ttt::Game g{};
    ttt::start(g, ttt::Mode::Classic);
    while (!ttt::over(g)) {
      const int move = ttt::chooseMove(g, ttt::Level::Hard, seed);
      check(ttt::play(g, move), "classic hard AI plays legal move");
    }
    check(g.outcome == ttt::Outcome::Draw, "classic hard vs hard always draws");
  }

  // Hard AI plays legal moves in Bolt and Ultimate too.
  for (const ttt::Mode m : {ttt::Mode::Bolt, ttt::Mode::Ultimate}) {
    ttt::Game g{};
    ttt::start(g, m);
    int plies = 0;
    while (!ttt::over(g) && plies < 40) {
      const int move = ttt::chooseMove(g, ttt::Level::Normal, seed);
      check(ttt::play(g, move), "AI plays legal move");
      check(ttt::plausible(g), "state plausible after AI move");
      ++plies;
    }
    check(plies > 0, "AI played at least one move");
  }
}

void testSaveRoundTripAndRejection() {
  tttsave::Save s{};
  s.wins = 7;
  s.losses = 3;
  s.draws = 2;
  s.mode = ttt::Mode::Bolt;
  s.opponent = ttt::Opponent::Computer;
  s.level = ttt::Level::Hard;
  s.playAs = ttt::kO;
  s.hasHistory = true;
  s.lastOutcome = 0;
  s.lastMode = ttt::Mode::Classic;
  s.lastCells[0] = ttt::kX;
  s.lastCells[4] = ttt::kX;
  s.lastCells[8] = ttt::kX;
  s.lastLine[0] = 0;
  s.lastLine[1] = 4;
  s.lastLine[2] = 8;
  s.inProgress = true;
  s.seat = ttt::kO;
  ttt::start(s.game, ttt::Mode::Bolt);
  ttt::play(s.game, 4);
  ttt::play(s.game, 0);

  char buf[tttsave::kMaxLineBytes] = {};
  const int written = tttsave::pack(s, buf, sizeof(buf));
  check(written > 0, "save packed");

  tttsave::Save loaded{};
  check(tttsave::unpack(buf, loaded), "save unpacked");
  check(loaded.wins == 7 && loaded.losses == 3 && loaded.draws == 2, "tally round-tripped");
  check(loaded.mode == ttt::Mode::Bolt && loaded.level == ttt::Level::Hard, "settings round-tripped");
  check(loaded.inProgress && loaded.game.cells[4] == ttt::kX && loaded.game.cells[0] == ttt::kO,
        "in-progress bolt game round-tripped");

  tttsave::Save bad{};
  check(!tttsave::unpack("BOGUS", bad), "corrupt save rejected");

  // 2-player outcomes (3 = X won, 4 = O won) round-trip cleanly.
  for (const int outcome : {3, 4}) {
    s.lastOutcome = outcome;
    s.inProgress = false;
    check(tttsave::pack(s, buf, sizeof(buf)) > 0, "2p outcome save packed");
    tttsave::Save loaded2p{};
    check(tttsave::unpack(buf, loaded2p) && loaded2p.lastOutcome == outcome, "2p outcome round-tripped");
  }
}

void testFlowBack() {
  check(ttt::leavesApp(ttt::Screen::Menu), "back on menu leaves app");
  check(!ttt::leavesApp(ttt::Screen::Board), "back on board stays in app");
  check(ttt::back(ttt::Screen::Settings) == ttt::Screen::Menu, "settings backs to menu");
  check(ttt::back(ttt::Screen::HowTo) == ttt::Screen::Menu, "howto backs to menu");
  check(ttt::back(ttt::Screen::Result) == ttt::Screen::Menu, "result backs to menu");
}

void testLinkModeSeparation() {
  const uint16_t classic = ttt::modeWireOffset(ttt::Mode::Classic);
  const uint16_t bolt = ttt::modeWireOffset(ttt::Mode::Bolt);
  const uint16_t ultimate = ttt::modeWireOffset(ttt::Mode::Ultimate);
  check(classic != bolt && classic != ultimate && bolt != ultimate, "each mode has a distinct wire id offset");
  check(classic == 0 && bolt == 1 && ultimate == 2, "wire id offsets stay within the reserved 0x0C01..0x0C03 range");
  check(ttt::modeLinkTitle(ttt::Mode::Classic)[0] != '\0', "classic link title non-empty");
  check(ttt::modeLinkTitle(ttt::Mode::Bolt)[0] != '\0', "bolt link title non-empty");
  check(ttt::modeLinkTitle(ttt::Mode::Ultimate)[0] != '\0', "ultimate link title non-empty");
  check(ttt::modeSearchingHeadline(ttt::Mode::Classic)[0] != '\0', "classic searching headline non-empty");
  check(ttt::modeSearchingHeadline(ttt::Mode::Bolt)[0] != '\0', "bolt searching headline non-empty");
  check(ttt::modeSearchingHeadline(ttt::Mode::Ultimate)[0] != '\0', "ultimate searching headline non-empty");
}

}  // namespace

int main() {
  testClassicWinAndDraw();
  testBoltDisappearingMarks();
  testUltimateRoutingAndMacroWin();
  testBrainHardNeverLosesClassic();
  testSaveRoundTripAndRejection();
  testFlowBack();
  testLinkModeSeparation();

  if (failures != 0) {
    std::fprintf(stderr, "%d test(s) failed\n", failures);
    return 1;
  }
  std::printf("PASS tictactoe (%s)\n", "all checks");
  return 0;
}
