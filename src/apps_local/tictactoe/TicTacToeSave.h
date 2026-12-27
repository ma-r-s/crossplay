#pragma once

// Persistence for Tic-Tac-Toe (/.crosspoint/tictactoe.sav).
// Freestanding text pack/unpack so host tests can round-trip and fuzz it.

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "TicTacToeCore.h"

namespace tttsave {

constexpr int kFormatVersion = 1;
constexpr int kMaxLineBytes = 512;

struct Save {
  int wins = 0;
  int losses = 0;
  int draws = 0;
  tictactoe::Mode mode = tictactoe::Mode::Classic;
  tictactoe::Opponent opponent = tictactoe::Opponent::Computer;
  tictactoe::Level level = tictactoe::Level::Normal;
  uint8_t playAs = tictactoe::kX;

  bool hasHistory = false;
  // 0 won, 1 lost, 2 draw, 3 X won (2P), 4 O won (2P).
  int lastOutcome = 2;
  tictactoe::Mode lastMode = tictactoe::Mode::Classic;
  uint8_t lastCells[tictactoe::kUltimateCells] = {};
  uint8_t lastMacro[tictactoe::kMacroBoards] = {};
  int lastLine[tictactoe::kLine] = {-1, -1, -1};

  bool inProgress = false;
  uint8_t seat = tictactoe::kX;
  tictactoe::Game game{};
};

inline int pack(const Save& save, char* out, const size_t capacity) {
  if (out == nullptr || capacity < 64) return 0;

  char lastCellsStr[tictactoe::kUltimateCells + 1];
  for (int i = 0; i < tictactoe::kUltimateCells; ++i) {
    lastCellsStr[i] = static_cast<char>('0' + (save.lastCells[i] <= 2 ? save.lastCells[i] : 0));
  }
  lastCellsStr[tictactoe::kUltimateCells] = '\0';

  char lastMacroStr[tictactoe::kMacroBoards + 1];
  for (int i = 0; i < tictactoe::kMacroBoards; ++i) {
    lastMacroStr[i] = static_cast<char>('0' + (save.lastMacro[i] <= 3 ? save.lastMacro[i] : 0));
  }
  lastMacroStr[tictactoe::kMacroBoards] = '\0';

  char gameCellsStr[tictactoe::kUltimateCells + 1];
  for (int i = 0; i < tictactoe::kUltimateCells; ++i) {
    gameCellsStr[i] = static_cast<char>('0' + (save.game.cells[i] <= 2 ? save.game.cells[i] : 0));
  }
  gameCellsStr[tictactoe::kUltimateCells] = '\0';

  char gameMacroStr[tictactoe::kMacroBoards + 1];
  for (int i = 0; i < tictactoe::kMacroBoards; ++i) {
    gameMacroStr[i] = static_cast<char>('0' + (save.game.macro[i] <= 3 ? save.game.macro[i] : 0));
  }
  gameMacroStr[tictactoe::kMacroBoards] = '\0';

  const int n = std::snprintf(
      out, capacity,
      "TTT%d %d %d %d %d %d %d %d %d %d %d %d %d %d %s %s %d %d %d %d %d %d %d %d %d %d %d %d %d %d %s %s\n",
      kFormatVersion, save.wins, save.losses, save.draws, static_cast<int>(save.mode), static_cast<int>(save.opponent),
      static_cast<int>(save.level), static_cast<int>(save.playAs), save.hasHistory ? 1 : 0, save.lastOutcome,
      static_cast<int>(save.lastMode), save.lastLine[0], save.lastLine[1], save.lastLine[2], lastCellsStr, lastMacroStr,
      save.inProgress ? 1 : 0, static_cast<int>(save.seat), static_cast<int>(save.game.mode),
      static_cast<int>(save.game.countX), static_cast<int>(save.game.countO), static_cast<int>(save.game.queueX[0]),
      static_cast<int>(save.game.queueX[1]), static_cast<int>(save.game.queueX[2]),
      static_cast<int>(save.game.queueO[0]), static_cast<int>(save.game.queueO[1]),
      static_cast<int>(save.game.queueO[2]), static_cast<int>(save.game.activeBoard),
      static_cast<int>(save.game.lastCell), static_cast<int>(save.game.turn), gameCellsStr, gameMacroStr);
  if (n <= 0 || static_cast<size_t>(n) >= capacity) return 0;
  return n;
}

inline bool parseTokenInt(const char*& cursor, int& out) {
  while (*cursor == ' ' || *cursor == '\t') ++cursor;
  if (*cursor == '\0' || *cursor == '\n' || *cursor == '\r') return false;
  char* end = nullptr;
  const long val = std::strtol(cursor, &end, 10);
  if (end == cursor) return false;
  out = static_cast<int>(val);
  cursor = end;
  return true;
}

inline bool parseDigitString(const char*& cursor, uint8_t* out, const int len, const uint8_t maxDigit) {
  while (*cursor == ' ' || *cursor == '\t') ++cursor;
  for (int i = 0; i < len; ++i) {
    const char c = cursor[i];
    if (c < '0' || c > static_cast<char>('0' + maxDigit)) return false;
    out[i] = static_cast<uint8_t>(c - '0');
  }
  cursor += len;
  if (*cursor != ' ' && *cursor != '\t' && *cursor != '\n' && *cursor != '\r' && *cursor != '\0') return false;
  return true;
}

inline bool unpack(const char* text, Save& out) {
  if (text == nullptr) return false;
  if (std::strncmp(text, "TTT1 ", 5) != 0) return false;

  Save parsed{};
  tictactoe::start(parsed.game, tictactoe::Mode::Classic);
  const char* cursor = text + 5;

  int modeInt = 0;
  int oppInt = 0;
  int levelInt = 0;
  int playAsInt = 0;
  int hasHistInt = 0;
  int lastModeInt = 0;
  if (!parseTokenInt(cursor, parsed.wins) || !parseTokenInt(cursor, parsed.losses) ||
      !parseTokenInt(cursor, parsed.draws) || !parseTokenInt(cursor, modeInt) || !parseTokenInt(cursor, oppInt) ||
      !parseTokenInt(cursor, levelInt) || !parseTokenInt(cursor, playAsInt) || !parseTokenInt(cursor, hasHistInt) ||
      !parseTokenInt(cursor, parsed.lastOutcome) || !parseTokenInt(cursor, lastModeInt) ||
      !parseTokenInt(cursor, parsed.lastLine[0]) || !parseTokenInt(cursor, parsed.lastLine[1]) ||
      !parseTokenInt(cursor, parsed.lastLine[2])) {
    return false;
  }
  if (!parseDigitString(cursor, parsed.lastCells, tictactoe::kUltimateCells, 2) ||
      !parseDigitString(cursor, parsed.lastMacro, tictactoe::kMacroBoards, 3)) {
    return false;
  }

  int inProgInt = 0;
  int seatInt = 0;
  int gModeInt = 0;
  int gCountX = 0;
  int gCountO = 0;
  int gQX[3] = {};
  int gQO[3] = {};
  int gActive = 0;
  int gLast = 0;
  int gTurn = 0;
  if (!parseTokenInt(cursor, inProgInt) || !parseTokenInt(cursor, seatInt) || !parseTokenInt(cursor, gModeInt) ||
      !parseTokenInt(cursor, gCountX) || !parseTokenInt(cursor, gCountO) || !parseTokenInt(cursor, gQX[0]) ||
      !parseTokenInt(cursor, gQX[1]) || !parseTokenInt(cursor, gQX[2]) || !parseTokenInt(cursor, gQO[0]) ||
      !parseTokenInt(cursor, gQO[1]) || !parseTokenInt(cursor, gQO[2]) || !parseTokenInt(cursor, gActive) ||
      !parseTokenInt(cursor, gLast) || !parseTokenInt(cursor, gTurn)) {
    return false;
  }
  if (!parseDigitString(cursor, parsed.game.cells, tictactoe::kUltimateCells, 2) ||
      !parseDigitString(cursor, parsed.game.macro, tictactoe::kMacroBoards, 3)) {
    return false;
  }

  if (parsed.wins < 0 || parsed.losses < 0 || parsed.draws < 0) return false;
  if (modeInt < 0 || modeInt > 2) return false;
  if (oppInt < 0 || oppInt > 1) return false;
  if (levelInt < 0 || levelInt > 2) return false;
  if (playAsInt != tictactoe::kX && playAsInt != tictactoe::kO) return false;
  if (lastModeInt < 0 || lastModeInt > 2) return false;
  if (gModeInt < 0 || gModeInt > 2) return false;
  if (parsed.lastOutcome < 0 || parsed.lastOutcome > 4) return false;
  if (seatInt != tictactoe::kX && seatInt != tictactoe::kO) return false;

  parsed.mode = static_cast<tictactoe::Mode>(modeInt);
  parsed.opponent = static_cast<tictactoe::Opponent>(oppInt);
  parsed.level = static_cast<tictactoe::Level>(levelInt);
  parsed.playAs = static_cast<uint8_t>(playAsInt);
  parsed.hasHistory = hasHistInt != 0;
  parsed.lastMode = static_cast<tictactoe::Mode>(lastModeInt);
  parsed.inProgress = inProgInt != 0;
  parsed.seat = static_cast<uint8_t>(seatInt);

  parsed.game.mode = static_cast<tictactoe::Mode>(gModeInt);
  parsed.game.countX = static_cast<uint8_t>(gCountX < 0 ? 0 : (gCountX > 3 ? 3 : gCountX));
  parsed.game.countO = static_cast<uint8_t>(gCountO < 0 ? 0 : (gCountO > 3 ? 3 : gCountO));
  for (int i = 0; i < 3; ++i) {
    parsed.game.queueX[i] = static_cast<uint8_t>(gQX[i] < 0 ? 0 : (gQX[i] > 8 ? 8 : gQX[i]));
    parsed.game.queueO[i] = static_cast<uint8_t>(gQO[i] < 0 ? 0 : (gQO[i] > 8 ? 8 : gQO[i]));
  }
  parsed.game.activeBoard = static_cast<int8_t>(gActive);
  parsed.game.lastCell = static_cast<int8_t>(gLast);
  parsed.game.turn = static_cast<uint8_t>(gTurn);
  parsed.game.outcome = tictactoe::Outcome::Running;

  if (parsed.inProgress && !tictactoe::plausible(parsed.game)) {
    parsed.inProgress = false;
    tictactoe::start(parsed.game, parsed.mode);
  }

  out = parsed;
  return true;
}

}  // namespace tttsave
