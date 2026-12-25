#pragma once

// Tic-Tac-Toe, the rules. Freestanding: no renderer, no Activity, no storage.
//
// Three modes share one compact, trivially copyable Game struct (103 bytes,
// well under linkplay's 192-byte wire limit):
//
//   - Classic (3x3): standard three in a row.
//   - Bolt (3x3, 3-piece): each side holds at most three marks; placing a
//     fourth removes that side's oldest mark first, so games never draw.
//   - Ultimate (9x9): nine 3x3 mini-boards arranged in a 3x3 macro grid.
//     Playing in sub-cell c sends the opponent to mini-board c (or any open
//     mini-board if c is already won or full). Win three mini-boards in a row.

#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace tictactoe {

constexpr int kSmallCells = 9;
constexpr int kUltimateCells = 81;
constexpr int kMacroBoards = 9;
constexpr int kBoltLimit = 3;
constexpr int kLine = 3;

constexpr uint8_t kEmpty = 0;
constexpr uint8_t kX = 1;
constexpr uint8_t kO = 2;
// Macro mini-board status for Ultimate mode (kEmpty, kX, kO, or kMacroDraw).
constexpr uint8_t kMacroDraw = 3;

constexpr int8_t kNoCell = -1;
constexpr int8_t kAnyBoard = -1;

enum class Mode : uint8_t {
  Classic = 0,
  Bolt = 1,
  Ultimate = 2,
};

enum class Opponent : uint8_t {
  Computer = 0,
  Human = 1,
};

enum class Level : uint8_t {
  Easy = 0,
  Normal = 1,
  Hard = 2,
};

enum class Outcome : uint8_t {
  Running = 0,
  XWins = 1,
  OWins = 2,
  Draw = 3,
};

struct Game {
  Mode mode;
  // Classic & Bolt use cells[0..8] (row * 3 + col).
  // Ultimate uses cells[board * 9 + subcell] for board 0..8, subcell 0..8.
  uint8_t cells[kUltimateCells];
  // Ultimate mini-board winners: kEmpty (open), kX, kO, or kMacroDraw.
  uint8_t macro[kMacroBoards];
  // Bolt FIFO queues (oldest at index 0, newest at count - 1).
  uint8_t queueX[kBoltLimit];
  uint8_t queueO[kBoltLimit];
  uint8_t countX;
  uint8_t countO;
  // Ultimate forced mini-board (0..8) or kAnyBoard (-1).
  int8_t activeBoard;
  // Last played cell index (0..8 for Classic/Bolt, 0..80 for Ultimate) or kNoCell.
  int8_t lastCell;
  uint8_t turn;
  Outcome outcome;
};

static_assert(std::is_trivially_copyable<Game>::value, "Game must be trivially copyable for linkplay");
static_assert(sizeof(Game) <= 192, "Game must fit in a single linkplay packet");

constexpr int kLines[8][3] = {
    {0, 1, 2}, {3, 4, 5}, {6, 7, 8}, {0, 3, 6}, {1, 4, 7}, {2, 5, 8}, {0, 4, 8}, {2, 4, 6},
};

inline uint8_t other(const uint8_t side) { return side == kX ? kO : kX; }

inline bool validMode(const Mode mode) { return mode == Mode::Classic || mode == Mode::Bolt || mode == Mode::Ultimate; }

inline Mode nextMode(const Mode mode) {
  switch (mode) {
    case Mode::Classic:
      return Mode::Bolt;
    case Mode::Bolt:
      return Mode::Ultimate;
    case Mode::Ultimate:
      return Mode::Classic;
  }
  return Mode::Classic;
}

inline Level nextLevel(const Level level) {
  switch (level) {
    case Level::Easy:
      return Level::Normal;
    case Level::Normal:
      return Level::Hard;
    case Level::Hard:
      return Level::Easy;
  }
  return Level::Normal;
}

inline const char* modeLabel(const Mode mode) {
  switch (mode) {
    case Mode::Classic:
      return "CLASSIC";
    case Mode::Bolt:
      return "BOLT";
    case Mode::Ultimate:
      return "ULTIMATE";
  }
  return "CLASSIC";
}

inline const char* modeSettingsLabel(const Mode mode) {
  switch (mode) {
    case Mode::Classic:
      return "CLASSIC (3X3)";
    case Mode::Bolt:
      return "BOLT (3-PIECE)";
    case Mode::Ultimate:
      return "ULTIMATE (9X9)";
  }
  return "CLASSIC (3X3)";
}

// Wire GameId offset added to linkplay::GameId::TicTacToe so Classic (0x0C01),
// Bolt (0x0C02), and Ultimate (0x0C03) only pair with matching rulesets.
inline uint16_t modeWireOffset(const Mode mode) {
  switch (mode) {
    case Mode::Classic:
      return 0;
    case Mode::Bolt:
      return 1;
    case Mode::Ultimate:
      return 2;
  }
  return 0;
}

inline const char* modeLinkTitle(const Mode mode) {
  switch (mode) {
    case Mode::Classic:
      return "TIC-TAC-TOE 3X3";
    case Mode::Bolt:
      return "TIC-TAC-TOE BOLT";
    case Mode::Ultimate:
      return "TIC-TAC-TOE 9X9";
  }
  return "TIC-TAC-TOE 3X3";
}

inline const char* modeSearchingHeadline(const Mode mode) {
  switch (mode) {
    case Mode::Classic:
      return "LOOKING FOR 3X3";
    case Mode::Bolt:
      return "LOOKING FOR BOLT";
    case Mode::Ultimate:
      return "LOOKING FOR 9X9";
  }
  return "LOOKING FOR 3X3";
}

inline const char* levelLabel(const Level level) {
  switch (level) {
    case Level::Easy:
      return "EASY";
    case Level::Normal:
      return "NORMAL";
    case Level::Hard:
      return "HARD";
  }
  return "NORMAL";
}

inline void start(Game& game, const Mode mode = Mode::Classic) {
  game.mode = validMode(mode) ? mode : Mode::Classic;
  for (int i = 0; i < kUltimateCells; ++i) game.cells[i] = kEmpty;
  for (int i = 0; i < kMacroBoards; ++i) game.macro[i] = kEmpty;
  for (int i = 0; i < kBoltLimit; ++i) {
    game.queueX[i] = 0;
    game.queueO[i] = 0;
  }
  game.countX = 0;
  game.countO = 0;
  game.activeBoard = kAnyBoard;
  game.lastCell = kNoCell;
  game.turn = kX;
  game.outcome = Outcome::Running;
}

inline bool over(const Game& game) { return game.outcome != Outcome::Running; }

inline int cellCount(const Mode mode) { return mode == Mode::Ultimate ? kUltimateCells : kSmallCells; }

inline bool findLine3x3(const uint8_t* grid, const uint8_t side, int out[kLine]) {
  for (int i = 0; i < 8; ++i) {
    const int a = kLines[i][0];
    const int b = kLines[i][1];
    const int c = kLines[i][2];
    if (grid[a] == side && grid[b] == side && grid[c] == side) {
      if (out != nullptr) {
        out[0] = a;
        out[1] = b;
        out[2] = c;
      }
      return true;
    }
  }
  return false;
}

inline bool gridFull3x3(const uint8_t* grid) {
  for (int i = 0; i < kSmallCells; ++i) {
    if (grid[i] == kEmpty) return false;
  }
  return true;
}

// Returns the cell index (0..8) of `side`'s oldest mark that will vanish on
// their next move in Bolt mode, or kNoCell otherwise.
inline int fadingCell(const Game& game, const uint8_t side) {
  if (game.mode != Mode::Bolt || over(game)) return kNoCell;
  if (side == kX) return game.countX >= kBoltLimit ? static_cast<int>(game.queueX[0]) : kNoCell;
  if (side == kO) return game.countO >= kBoltLimit ? static_cast<int>(game.queueO[0]) : kNoCell;
  return kNoCell;
}

inline bool isBoardOpen(const Game& game, const int board) {
  if (board < 0 || board >= kMacroBoards) return false;
  return game.macro[board] == kEmpty;
}

inline bool isBoardPlayable(const Game& game, const int board) {
  if (game.mode != Mode::Ultimate || over(game)) return false;
  if (!isBoardOpen(game, board)) return false;
  return game.activeBoard == kAnyBoard || game.activeBoard == board;
}

inline bool canPlay(const Game& game, const int cell) {
  if (over(game)) return false;
  if (game.mode == Mode::Ultimate) {
    if (cell < 0 || cell >= kUltimateCells) return false;
    const int board = cell / kSmallCells;
    if (!isBoardPlayable(game, board)) return false;
    return game.cells[cell] == kEmpty;
  }
  if (cell < 0 || cell >= kSmallCells) return false;
  return game.cells[cell] == kEmpty;
}

inline bool hasAnyMoves(const Game& game) {
  const int n = cellCount(game.mode);
  for (int i = 0; i < n; ++i) {
    if (canPlay(game, i)) return true;
  }
  return false;
}

inline bool hasMovesPlayed(const Game& game) { return game.lastCell != kNoCell; }

inline bool play(Game& game, const int cell) {
  if (!canPlay(game, cell)) return false;

  const uint8_t side = game.turn;
  if (game.mode == Mode::Classic) {
    game.cells[cell] = side;
    game.lastCell = static_cast<int8_t>(cell);
    if (findLine3x3(game.cells, side, nullptr)) {
      game.outcome = side == kX ? Outcome::XWins : Outcome::OWins;
    } else if (gridFull3x3(game.cells)) {
      game.outcome = Outcome::Draw;
    } else {
      game.turn = other(side);
    }
    return true;
  }

  if (game.mode == Mode::Bolt) {
    uint8_t* queue = side == kX ? game.queueX : game.queueO;
    uint8_t& count = side == kX ? game.countX : game.countO;
    if (count >= kBoltLimit) {
      const uint8_t oldest = queue[0];
      if (oldest < kSmallCells && game.cells[oldest] == side) {
        game.cells[oldest] = kEmpty;
      }
      queue[0] = queue[1];
      queue[1] = queue[2];
      queue[2] = static_cast<uint8_t>(cell);
      count = kBoltLimit;
    } else {
      queue[count++] = static_cast<uint8_t>(cell);
    }
    game.cells[cell] = side;
    game.lastCell = static_cast<int8_t>(cell);
    if (findLine3x3(game.cells, side, nullptr)) {
      game.outcome = side == kX ? Outcome::XWins : Outcome::OWins;
    } else {
      game.turn = other(side);
    }
    return true;
  }

  // Ultimate mode.
  const int board = cell / kSmallCells;
  const int sub = cell % kSmallCells;
  game.cells[cell] = side;
  game.lastCell = static_cast<int8_t>(cell);

  const uint8_t* subgrid = game.cells + board * kSmallCells;
  if (findLine3x3(subgrid, side, nullptr)) {
    game.macro[board] = side;
  } else if (gridFull3x3(subgrid)) {
    game.macro[board] = kMacroDraw;
  }

  if (findLine3x3(game.macro, side, nullptr)) {
    game.outcome = side == kX ? Outcome::XWins : Outcome::OWins;
    game.activeBoard = kAnyBoard;
    return true;
  }

  bool anyOpen = false;
  for (int b = 0; b < kMacroBoards; ++b) {
    if (game.macro[b] == kEmpty) {
      anyOpen = true;
      break;
    }
  }
  if (!anyOpen) {
    game.outcome = Outcome::Draw;
    game.activeBoard = kAnyBoard;
    return true;
  }

  game.activeBoard = isBoardOpen(game, sub) ? static_cast<int8_t>(sub) : kAnyBoard;
  game.turn = other(side);
  return true;
}

// Writes the three winning indices into `out`: cell indices (0..8) for
// Classic/Bolt, or macro board indices (0..8) for Ultimate.
inline bool winningLine(const Game& game, int out[kLine]) {
  if (game.outcome != Outcome::XWins && game.outcome != Outcome::OWins) return false;
  const uint8_t winner = game.outcome == Outcome::XWins ? kX : kO;
  if (game.mode == Mode::Ultimate) return findLine3x3(game.macro, winner, out);
  return findLine3x3(game.cells, winner, out);
}

// Strict structural check for any Game read from the radio or disk.
inline bool plausible(const Game& game) {
  if (!validMode(game.mode)) return false;
  if (game.turn != kX && game.turn != kO) return false;
  if (game.outcome != Outcome::Running && game.outcome != Outcome::XWins && game.outcome != Outcome::OWins &&
      game.outcome != Outcome::Draw) {
    return false;
  }

  const int n = cellCount(game.mode);
  if (game.lastCell < kNoCell || game.lastCell >= n) return false;
  for (int i = 0; i < n; ++i) {
    if (game.cells[i] != kEmpty && game.cells[i] != kX && game.cells[i] != kO) return false;
  }
  if (game.lastCell != kNoCell && game.cells[game.lastCell] == kEmpty) return false;

  if (game.mode == Mode::Classic) {
    int countX = 0;
    int countO = 0;
    for (int i = 0; i < kSmallCells; ++i) {
      if (game.cells[i] == kX) ++countX;
      if (game.cells[i] == kO) ++countO;
    }
    if (countX < countO || countX > countO + 1) return false;
    const bool xWon = findLine3x3(game.cells, kX, nullptr);
    const bool oWon = findLine3x3(game.cells, kO, nullptr);
    if (xWon && oWon) return false;
    if (game.outcome == Outcome::XWins && !xWon) return false;
    if (game.outcome == Outcome::OWins && !oWon) return false;
    if (game.outcome == Outcome::Draw && (xWon || oWon || !gridFull3x3(game.cells))) return false;
    if (game.outcome == Outcome::Running && (xWon || oWon || gridFull3x3(game.cells))) return false;
    return true;
  }

  if (game.mode == Mode::Bolt) {
    if (game.countX > kBoltLimit || game.countO > kBoltLimit) return false;
    bool seen[kSmallCells] = {};
    for (int i = 0; i < game.countX; ++i) {
      const uint8_t c = game.queueX[i];
      if (c >= kSmallCells || seen[c] || game.cells[c] != kX) return false;
      seen[c] = true;
    }
    for (int i = 0; i < game.countO; ++i) {
      const uint8_t c = game.queueO[i];
      if (c >= kSmallCells || seen[c] || game.cells[c] != kO) return false;
      seen[c] = true;
    }
    int boardX = 0;
    int boardO = 0;
    for (int i = 0; i < kSmallCells; ++i) {
      if (game.cells[i] == kX) ++boardX;
      if (game.cells[i] == kO) ++boardO;
    }
    if (boardX != game.countX || boardO != game.countO) return false;
    if (game.outcome == Outcome::Draw) return false;
    const bool xWon = findLine3x3(game.cells, kX, nullptr);
    const bool oWon = findLine3x3(game.cells, kO, nullptr);
    if (xWon && oWon) return false;
    if (game.outcome == Outcome::XWins && !xWon) return false;
    if (game.outcome == Outcome::OWins && !oWon) return false;
    if (game.outcome == Outcome::Running && (xWon || oWon)) return false;
    return true;
  }

  // Ultimate mode checks.
  if (game.activeBoard < kAnyBoard || game.activeBoard >= kMacroBoards) return false;
  for (int b = 0; b < kMacroBoards; ++b) {
    const uint8_t m = game.macro[b];
    if (m != kEmpty && m != kX && m != kO && m != kMacroDraw) return false;
    const uint8_t* sub = game.cells + b * kSmallCells;
    const bool xSub = findLine3x3(sub, kX, nullptr);
    const bool oSub = findLine3x3(sub, kO, nullptr);
    if (m == kX && !xSub) return false;
    if (m == kO && !oSub) return false;
    if (m == kMacroDraw && (xSub || oSub || !gridFull3x3(sub))) return false;
    if (m == kEmpty && (xSub || oSub || gridFull3x3(sub))) return false;
  }
  const bool xWon = findLine3x3(game.macro, kX, nullptr);
  const bool oWon = findLine3x3(game.macro, kO, nullptr);
  if (xWon && oWon) return false;
  if (game.outcome == Outcome::XWins && !xWon) return false;
  if (game.outcome == Outcome::OWins && !oWon) return false;
  bool anyOpen = false;
  for (int b = 0; b < kMacroBoards; ++b) {
    if (game.macro[b] == kEmpty) anyOpen = true;
  }
  if (game.outcome == Outcome::Draw && (xWon || oWon || anyOpen)) return false;
  if (game.outcome == Outcome::Running) {
    if (xWon || oWon || !anyOpen) return false;
    if (game.activeBoard != kAnyBoard && game.macro[game.activeBoard] != kEmpty) return false;
  }
  return true;
}

}  // namespace tictactoe
