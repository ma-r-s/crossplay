#pragma once

#include "BackgammonCore.h"

namespace backgammon {

enum class Screen : uint8_t { Menu, Difficulty, HowTo, Stats, Board, Result };
enum class Difficulty : uint8_t { Easy, Medium, Hard };

class PageRefresh {
 public:
  bool changed(const Screen screen, const bool linkScreen) {
    const int page = linkScreen ? -1 : static_cast<int>(screen);
    if (page == lastPage_) return false;
    lastPage_ = page;
    return true;
  }

 private:
  int lastPage_ = -2;
};

inline Screen back(const Screen screen) {
  if (screen == Screen::HowTo) return Screen::Menu;
  if (screen == Screen::Board || screen == Screen::Result) return Screen::Menu;
  return Screen::Menu;
}

inline bool leavesApp(const Screen screen) { return screen == Screen::Menu; }

inline bool moveBetween(const Game& game, const int from, const int to, Move& out) {
  Move list[kMaxMoves];
  const int count = moves(game, list);
  for (int i = 0; i < count; ++i) {
    if (list[i].from == from && list[i].to == to) {
      out = list[i];
      return true;
    }
  }
  return false;
}

inline int destinations(const Game& game, const int from, int* out, const int capacity) {
  Move list[kMaxMoves];
  const int count = moves(game, list);
  int found = 0;
  for (int i = 0; i < count && found < capacity; ++i) {
    if (list[i].from != from) continue;
    bool duplicate = false;
    for (int j = 0; j < found; ++j)
      if (out[j] == list[i].to) duplicate = true;
    if (!duplicate) out[found++] = list[i].to;
  }
  return found;
}

inline bool canPick(const Game& game, const int point) {
  Move list[kMaxMoves];
  const int count = moves(game, list);
  for (int i = 0; i < count; ++i)
    if (list[i].from == point) return true;
  return false;
}

inline int positionScore(const Game& game, const uint8_t side) {
  if (over(game)) {
    const bool won = (side == kWhite && game.outcome == Outcome::WhiteWins) ||
                     (side == kBlack && game.outcome == Outcome::BlackWins);
    return won ? 100000 : -100000;
  }
  int score = 0;
  for (int player = 0; player < 2; ++player) {
    const uint8_t current = static_cast<uint8_t>(player);
    const int sign = current == side ? 1 : -1;
    score += sign * (offCount(game, current) * 120 - barCount(game, current) * 65);
    for (int point = 0; point < kPoints; ++point) {
      const int count = onPoint(game, point, current);
      if (count == 0) continue;
      const int distance = current == kWhite ? kPoints - point : point + 1;
      score -= sign * count * distance;
      if (count >= 2) score += sign * 12;
      if (count == 1) {
        int threats = 0;
        const uint8_t opponent = other(current);
        for (int die = 1; die <= 6; ++die) {
          const int from = opponent == kWhite ? point - die : point + die;
          if (barCount(game, opponent) > 0) {
            if (point == (opponent == kWhite ? die - 1 : kPoints - die)) ++threats;
          } else if (from >= 0 && from < kPoints && onPoint(game, from, opponent) > 0) {
            ++threats;
          }
        }
        score -= sign * (5 + threats * 7);
      }
    }
  }
  return score;
}

inline int bestContinuation(const Game& game, const uint8_t side, int& budget) {
  if (budget <= 0 || game.turn != side || over(game) || game.diceCount == 0) {
    return positionScore(game, side);
  }
  --budget;
  Move list[kMaxMoves];
  const int count = moves(game, list);
  if (count == 0) return positionScore(game, side);
  int best = -1000000;
  for (int i = 0; i < count && budget > 0; ++i) {
    Game next = game;
    if (!play(next, list[i])) continue;
    const int score = bestContinuation(next, side, budget);
    if (score > best) best = score;
  }
  return best == -1000000 ? positionScore(game, side) : best;
}

inline bool chooseComputerMove(const Game& game, const Difficulty difficulty, Move& chosen) {
  Move list[kMaxMoves];
  const int count = moves(game, list);
  if (count == 0) return false;
  chosen = list[0];
  if (difficulty == Difficulty::Easy) return true;
  int best = -1000000;
  for (int i = 0; i < count; ++i) {
    Game next = game;
    if (!play(next, list[i])) continue;
    int budget = 128;
    const int score =
        difficulty == Difficulty::Hard ? bestContinuation(next, game.turn, budget) : positionScore(next, game.turn);
    if (score > best) {
      best = score;
      chosen = list[i];
    }
  }
  return best != -1000000;
}

class ComputerTurn {
 public:
  enum class Stage : uint8_t { Idle, Rolled, Selected, Moved };
  enum class Step : uint8_t { Advanced, Finished, Error };

  void reset() { stage_ = Stage::Idle; }
  bool active() const { return stage_ != Stage::Idle; }
  Stage stage() const { return stage_; }
  int selected() const { return stage_ == Stage::Selected ? move_.from : -2; }
  int destination() const { return stage_ == Stage::Moved ? move_.to : -2; }
  uint8_t dieA() const { return dieA_; }
  uint8_t dieB() const { return dieB_; }
  bool passed() const { return active() && passed_; }

  Step advance(Game& game, const uint8_t a, const uint8_t b, const Difficulty difficulty = Difficulty::Easy) {
    if (stage_ == Stage::Idle) {
      if (game.diceCount != 0) {
        dieA_ = game.dice[0];
        dieB_ = game.diceCount > 1 ? game.dice[1] : game.dice[0];
        passed_ = false;
      } else {
        dieA_ = a;
        dieB_ = b;
        const uint8_t side = game.turn;
        roll(game, a, b);
        passed_ = game.turn != side;
      }
      stage_ = Stage::Rolled;
      return Step::Advanced;
    }
    if (stage_ == Stage::Rolled && passed_) {
      reset();
      return Step::Finished;
    }
    if (stage_ == Stage::Selected) {
      if (!play(game, move_)) return Step::Error;
      stage_ = Stage::Moved;
      return Step::Advanced;
    }
    if (stage_ == Stage::Moved && (over(game) || game.diceCount == 0)) {
      reset();
      return Step::Finished;
    }
    if (!chooseComputerMove(game, difficulty, move_)) return Step::Error;
    stage_ = Stage::Selected;
    return Step::Advanced;
  }

 private:
  Stage stage_ = Stage::Idle;
  Move move_{};
  uint8_t dieA_ = 0;
  uint8_t dieB_ = 0;
  bool passed_ = false;
};

}  // namespace backgammon
