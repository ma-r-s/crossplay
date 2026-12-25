#pragma once

// Tic-Tac-Toe on screen. Freestanding builders over plain models: no renderer,
// no storage, no Activity, so host tests can verify every screen and hit-test.

#include "../ui/ToyboxScreen.h"
#include "TicTacToeCore.h"
#include "TicTacToeFlow.h"

namespace tttui {

namespace fui = freeink::ui;

enum : fui::ActionId {
  ActionMenuRow = 1,
  ActionSettingsRow = 2,
  ActionHowToNext = 3,
  ActionAgain = 4,
  ActionDone = 5,
  ActionNewGame = 6,
};

enum class MenuRow : int { Play = 0, PlayNearby, Settings, HowTo, Count };
enum class SettingsRow : int { Mode = 0, Opponent, Level, PlayAs, Count };

struct MenuModel {
  const char* nearbyName = nullptr;
  int selected = -1;
  bool inProgress = false;
  tictactoe::Mode mode = tictactoe::Mode::Classic;
  tictactoe::Opponent opponent = tictactoe::Opponent::Computer;
  tictactoe::Level level = tictactoe::Level::Normal;

  // Ornament: active game if inProgress, otherwise last finished game if
  // hasHistory, otherwise an empty board in the currently selected mode.
  bool hasHistory = false;
  int lastOutcome = 2;
  tictactoe::Mode boardMode = tictactoe::Mode::Classic;
  const uint8_t* boardCells = nullptr;
  const uint8_t* boardMacro = nullptr;
  const int* lastLine = nullptr;

  int wins = 0;
  int losses = 0;
  int draws = 0;
};

struct SettingsModel {
  int selected = -1;
  tictactoe::Mode mode = tictactoe::Mode::Classic;
  tictactoe::Opponent opponent = tictactoe::Opponent::Computer;
  tictactoe::Level level = tictactoe::Level::Normal;
  uint8_t playAs = tictactoe::kX;
  bool inProgress = false;
};

struct HowToModel {
  int page = 0;
};

struct BoardModel {
  tictactoe::Game game{};
  uint8_t seat = tictactoe::kX;
  bool yourTurn = true;
  bool sharedDevice = false;
  bool thinking = false;
  const char* opponentName = nullptr;
};

struct ResultModel {
  tictactoe::Game game{};
  uint8_t seat = tictactoe::kX;
  bool sharedDevice = false;
  int line[tictactoe::kLine] = {-1, -1, -1};
  const char* opponentName = nullptr;
};

struct BoardBox {
  int16_t left = 0;
  int16_t top = 0;
  int16_t size = 0;
};

BoardBox boardBox(const fui::DeviceContext& device);
int cellAt(const fui::DeviceContext& device, tictactoe::Mode mode, int x, int y);

int howToPages();

void buildMenu(toybox::Screen& screen, const MenuModel& model);
void buildSettings(toybox::Screen& screen, const SettingsModel& model);
void buildHowTo(toybox::Screen& screen, const HowToModel& model);
void buildBoard(toybox::Screen& screen, const BoardModel& model);
void buildResult(toybox::Screen& screen, const ResultModel& model);

}  // namespace tttui
