#pragma once

#include "BackgammonCore.h"

namespace backgammon {

enum class Screen : uint8_t { Menu, HowTo, Board, Result };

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
    for (int j = 0; j < found; ++j) if (out[j] == list[i].to) duplicate = true;
    if (!duplicate) out[found++] = list[i].to;
  }
  return found;
}

inline bool canPick(const Game& game, const int point) {
  Move list[kMaxMoves];
  const int count = moves(game, list);
  for (int i = 0; i < count; ++i) if (list[i].from == point) return true;
  return false;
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

  Step advance(Game& game, const uint8_t a, const uint8_t b) {
    if (stage_ == Stage::Idle) {
      dieA_ = a;
      dieB_ = b;
      const uint8_t side = game.turn;
      roll(game, a, b);
      passed_ = game.turn != side;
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
    Move choices[kMaxMoves];
    if (moves(game, choices) == 0) return Step::Error;
    move_ = choices[0];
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
