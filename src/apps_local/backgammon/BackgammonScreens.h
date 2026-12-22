#pragma once

#include "../ui/ToyboxScreen.h"
#include "BackgammonCore.h"
#include "BackgammonFlow.h"

namespace bgui {

namespace fui = freeink::ui;

enum : fui::ActionId {
  ActionMenuRow = 1,
  ActionHowToNext = 2,
  ActionRoll = 3,
  ActionAgain = 4,
  ActionDone = 5,
  ActionDifficulty = 6,
};

enum class MenuRow : int { Play = 0, PlayNearby, HowTo, Count };

struct MenuModel {
  int wins = 0;
  int losses = 0;
  int selected = -1;
};

struct HowToModel { int page = 0; };

struct BoardModel {
  backgammon::Game game{};
  uint8_t seat = backgammon::kWhite;
  bool yourTurn = true;
  const char* opponentName = nullptr;
  int picked = -2;
  bool computerTurn = false;
  bool computerError = false;
  bool computerPassed = false;
  bool passNotice = false;
  bool passWasYours = false;
  uint8_t computerDieA = 0;
  uint8_t computerDieB = 0;
  int computerDestination = -2;
};

struct ResultModel {
  backgammon::Outcome outcome = backgammon::Outcome::Running;
  uint8_t seat = backgammon::kWhite;
  const char* opponentName = nullptr;
};

fui::Rect pointRect(const fui::DeviceContext& device, int point);
bool pointAt(const fui::DeviceContext& device, int x, int y, int& point);
void buildMenu(toybox::Screen& screen, const MenuModel& model);
void buildDifficulty(toybox::Screen& screen);
void buildHowTo(toybox::Screen& screen, const HowToModel& model);
void buildBoard(toybox::Screen& screen, const BoardModel& model);
void buildResult(toybox::Screen& screen, const ResultModel& model);
int howToPages();

}  // namespace bgui
