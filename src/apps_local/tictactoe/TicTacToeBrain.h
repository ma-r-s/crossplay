#pragma once

// Tic-Tac-Toe AI opponent. Freestanding, zero heap allocation, bounded stack.
//
// - Classic (3x3): exact alpha-beta minimax.
// - Bolt (3-piece 3x3): depth-limited alpha-beta minimax (depth 7 on Hard,
//   where both sides hold 3 pieces and branching is <= 3-6, so it sees forced
//   tactics cleanly in < 2 ms).
// - Ultimate (9x9): alpha-beta minimax with macro + sub-board evaluation and
//   a hard node budget so every move finishes quickly on ESP32-S3 without
//   needing a dedicated search task.

#include <cstdint>

#include "TicTacToeCore.h"

namespace tictactoe {

namespace brain_detail {

constexpr int kInf = 100000;
constexpr int kWinScore = 10000;
constexpr int kMaxUltimateNodes = 9000;

inline uint32_t nextRand(uint32_t& seed) {
  seed ^= seed << 13;
  seed ^= seed >> 17;
  seed ^= seed << 5;
  return seed;
}

// Preferred cell order: center, corners, edges.
constexpr int kCellOrder[9] = {4, 0, 2, 6, 8, 1, 3, 5, 7};
constexpr int kBoardWeight[9] = {3, 2, 3, 2, 5, 2, 3, 2, 3};

inline int evalLine3(const uint8_t a, const uint8_t b, const uint8_t c, const uint8_t me, const uint8_t them,
                     const int twoWeight, const int oneWeight) {
  int mine = 0;
  int theirs = 0;
  if (a == me)
    ++mine;
  else if (a == them)
    ++theirs;
  if (b == me)
    ++mine;
  else if (b == them)
    ++theirs;
  if (c == me)
    ++mine;
  else if (c == them)
    ++theirs;

  if (mine > 0 && theirs > 0) return 0;
  if (mine == 2) return twoWeight;
  if (mine == 1) return oneWeight;
  if (theirs == 2) return -twoWeight;
  if (theirs == 1) return -oneWeight;
  return 0;
}

inline int evaluate3x3(const uint8_t* grid, const uint8_t me) {
  const uint8_t them = other(me);
  int score = 0;
  for (int i = 0; i < 8; ++i) {
    score += evalLine3(grid[kLines[i][0]], grid[kLines[i][1]], grid[kLines[i][2]], me, them, 18, 3);
  }
  if (grid[4] == me)
    score += 4;
  else if (grid[4] == them)
    score -= 4;
  return score;
}

inline int evaluateUltimate(const Game& game, const uint8_t me) {
  const uint8_t them = other(me);
  int score = 0;

  // Macro threats and owned boards.
  for (int b = 0; b < kMacroBoards; ++b) {
    if (game.macro[b] == me)
      score += 45 * kBoardWeight[b];
    else if (game.macro[b] == them)
      score -= 45 * kBoardWeight[b];
    else if (game.macro[b] == kEmpty) {
      const int sub = evaluate3x3(game.cells + b * kSmallCells, me);
      score += sub * kBoardWeight[b] / 2;
    }
  }

  for (int i = 0; i < 8; ++i) {
    score += evalLine3(game.macro[kLines[i][0]], game.macro[kLines[i][1]], game.macro[kLines[i][2]], me, them, 260, 28);
  }

  // Free board choice is a strong tactical advantage for whoever is to move.
  if (game.activeBoard == kAnyBoard) {
    score += (game.turn == me) ? 40 : -40;
  }

  return score;
}

inline int searchSmall(const Game& game, const int depth, int alpha, int beta, const uint8_t rootSide) {
  if (game.outcome == Outcome::XWins)
    return (rootSide == kX ? kWinScore : -kWinScore) + (rootSide == kX ? depth : -depth);
  if (game.outcome == Outcome::OWins)
    return (rootSide == kO ? kWinScore : -kWinScore) + (rootSide == kO ? depth : -depth);
  if (game.outcome == Outcome::Draw) return 0;
  if (depth <= 0) return evaluate3x3(game.cells, rootSide);

  const bool maximizing = (game.turn == rootSide);
  int best = maximizing ? -kInf : kInf;

  for (int idx = 0; idx < kSmallCells; ++idx) {
    const int cell = kCellOrder[idx];
    if (game.cells[cell] != kEmpty) continue;
    Game next = game;
    play(next, cell);
    const int score = searchSmall(next, depth - 1, alpha, beta, rootSide);
    if (maximizing) {
      if (score > best) best = score;
      if (best > alpha) alpha = best;
    } else {
      if (score < best) best = score;
      if (best < beta) beta = best;
    }
    if (beta <= alpha) break;
  }
  return best;
}

inline int searchUltimate(const Game& game, const int depth, int alpha, int beta, const uint8_t rootSide, int& nodes) {
  ++nodes;
  if (game.outcome == Outcome::XWins)
    return (rootSide == kX ? kWinScore : -kWinScore) + (rootSide == kX ? depth : -depth);
  if (game.outcome == Outcome::OWins)
    return (rootSide == kO ? kWinScore : -kWinScore) + (rootSide == kO ? depth : -depth);
  if (game.outcome == Outcome::Draw) return 0;
  if (depth <= 0 || nodes >= kMaxUltimateNodes) return evaluateUltimate(game, rootSide);

  const bool maximizing = (game.turn == rootSide);
  int best = maximizing ? -kInf : kInf;

  const int startB = game.activeBoard == kAnyBoard ? 0 : game.activeBoard;
  const int endB = game.activeBoard == kAnyBoard ? kMacroBoards - 1 : game.activeBoard;

  for (int bIdx = 0; bIdx < kMacroBoards; ++bIdx) {
    const int b = kCellOrder[bIdx];
    if (b < startB || b > endB) continue;
    if (game.macro[b] != kEmpty) continue;
    for (int cIdx = 0; cIdx < kSmallCells; ++cIdx) {
      const int cell = b * kSmallCells + kCellOrder[cIdx];
      if (game.cells[cell] != kEmpty) continue;
      Game next = game;
      play(next, cell);
      const int score = searchUltimate(next, depth - 1, alpha, beta, rootSide, nodes);
      if (maximizing) {
        if (score > best) best = score;
        if (best > alpha) alpha = best;
      } else {
        if (score < best) best = score;
        if (best < beta) beta = best;
      }
      if (beta <= alpha || nodes >= kMaxUltimateNodes) return best;
    }
  }
  return best;
}

inline int collectLegalMoves(const Game& game, int* out, const int capacity) {
  int count = 0;
  if (game.mode == Mode::Ultimate) {
    for (int bIdx = 0; bIdx < kMacroBoards; ++bIdx) {
      const int b = kCellOrder[bIdx];
      if (!isBoardPlayable(game, b)) continue;
      for (int cIdx = 0; cIdx < kSmallCells; ++cIdx) {
        const int cell = b * kSmallCells + kCellOrder[cIdx];
        if (game.cells[cell] == kEmpty && count < capacity) out[count++] = cell;
      }
    }
    return count;
  }
  for (int cIdx = 0; cIdx < kSmallCells; ++cIdx) {
    const int cell = kCellOrder[cIdx];
    if (game.cells[cell] == kEmpty && count < capacity) out[count++] = cell;
  }
  return count;
}

}  // namespace brain_detail

inline int chooseMove(const Game& game, const Level level, uint32_t& seed) {
  if (over(game)) return kNoCell;

  int legal[kUltimateCells];
  const int count = brain_detail::collectLegalMoves(game, legal, kUltimateCells);
  if (count == 0) return kNoCell;
  if (count == 1) return legal[0];

  const uint8_t side = game.turn;
  const Outcome myWin = side == kX ? Outcome::XWins : Outcome::OWins;

  // Always take an immediate winning move on Normal/Hard (and half the time on Easy).
  for (int i = 0; i < count; ++i) {
    Game next = game;
    play(next, legal[i]);
    if (next.outcome == myWin) {
      if (level != Level::Easy || (brain_detail::nextRand(seed) & 1u) != 0u) return legal[i];
      break;
    }
  }

  // Easy plays mostly random legal moves (with occasional tactical awareness).
  if (level == Level::Easy) {
    if ((brain_detail::nextRand(seed) % 100u) < 65u) {
      return legal[brain_detail::nextRand(seed) % static_cast<uint32_t>(count)];
    }
  }

  // Classic & Bolt: fast minimax with randomized tie-breaking.
  if (game.mode != Mode::Ultimate) {
    if (level == Level::Normal && (brain_detail::nextRand(seed) % 100u) < 28u) {
      // On Normal, still block an immediate 1-move loss before randomizing.
      Game probe = game;
      probe.turn = other(side);
      const Outcome theirWin = probe.turn == kX ? Outcome::XWins : Outcome::OWins;
      for (int i = 0; i < count; ++i) {
        Game next = probe;
        if (play(next, legal[i]) && next.outcome == theirWin) return legal[i];
      }
      return legal[brain_detail::nextRand(seed) % static_cast<uint32_t>(count)];
    }

    const int maxDepth =
        (game.mode == Mode::Classic) ? 9 : (level == Level::Hard ? 7 : (level == Level::Normal ? 4 : 2));
    int bestScore = -brain_detail::kInf - 1;
    int bestMoves[kSmallCells] = {};
    bestMoves[0] = legal[0];
    int bestCount = 1;

    for (int i = 0; i < count; ++i) {
      Game next = game;
      play(next, legal[i]);
      const int score = brain_detail::searchSmall(next, maxDepth - 1, -brain_detail::kInf, brain_detail::kInf, side);
      if (score > bestScore) {
        bestScore = score;
        bestMoves[0] = legal[i];
        bestCount = 1;
      } else if (score == bestScore && bestCount < kSmallCells) {
        bestMoves[bestCount++] = legal[i];
      }
    }
    return bestMoves[brain_detail::nextRand(seed) % static_cast<uint32_t>(bestCount)];
  }

  // Ultimate mode: depth-limited alpha-beta with a hard node cap.
  // Opening move on a completely empty Ultimate board: pick center-center or a
  // strong corner sub-cell immediately without spending search time.
  if (game.lastCell == kNoCell && level != Level::Easy) {
    constexpr int kOpenings[5] = {4 * 9 + 4, 0 * 9 + 4, 2 * 9 + 4, 6 * 9 + 4, 8 * 9 + 4};
    return kOpenings[brain_detail::nextRand(seed) % 5u];
  }

  const int depth = (level == Level::Hard) ? 4 : (level == Level::Normal ? 2 : 1);
  int bestScore = -brain_detail::kInf - 1;
  int bestMoves[kUltimateCells] = {};
  bestMoves[0] = legal[0];
  int bestCount = 1;
  int nodes = 0;

  for (int i = 0; i < count; ++i) {
    Game next = game;
    play(next, legal[i]);
    const int score =
        brain_detail::searchUltimate(next, depth - 1, -brain_detail::kInf, brain_detail::kInf, side, nodes);
    if (score > bestScore) {
      bestScore = score;
      bestMoves[0] = legal[i];
      bestCount = 1;
    } else if (score == bestScore && bestCount < kUltimateCells) {
      bestMoves[bestCount++] = legal[i];
    }
    if (nodes >= brain_detail::kMaxUltimateNodes) break;
  }
  return bestMoves[brain_detail::nextRand(seed) % static_cast<uint32_t>(bestCount)];
}

}  // namespace tictactoe
