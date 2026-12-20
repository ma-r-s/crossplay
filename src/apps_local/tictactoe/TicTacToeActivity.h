#pragma once

// Tic-Tac-Toe on the device. Thin layer: renderer, input, shelf, link, save.
//
// Derives from LinkActivity so Play Nearby shares the exact discovery, turn
// sync, disconnect, and rematch flow of Connect Four, Chess, Go, and Hex.

#include <memory>

#include "../link/LinkActivity.h"
#include "../ui/ToyboxScreen.h"
#include "TicTacToeCore.h"
#include "TicTacToeFlow.h"

class TicTacToeActivity final : public linkplay::LinkActivity {
 public:
  TicTacToeActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : linkplay::LinkActivity("TicTacToe", renderer, mappedInput) {}
  ~TicTacToeActivity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;

 protected:
  linkplay::PlayBase& linkState() override { return play; }
  const linkplay::PlayBase& linkState() const override { return play; }
  const char* linkGameTitle() const override { return "TIC-TAC-TOE"; }
  const char* linkHeadline() const override;
  void onMatchStart(bool goesFirst) override;
  bool takeOpponentState() override;
  void onRematch() override;
  void onLinkEnded() override;
  bool matchGameOver() const override { return tictactoe::over(game); }
  void onMatchEnded() override;
  void gameLoop() override;
  void gameRender() override;

 private:
  void beginSoloGame();
  void takeComputerTurn();
  void goTo(tictactoe::Screen next);
  void recordResult();
  void loadSave();
  void writeSave();
  bool myMove() const;
  bool computerToMove() const;

  uint32_t surfaceMeaning() const override;

  tictactoe::Screen screen = tictactoe::Screen::Menu;
  tictactoe::Game game{};
  int howToPage = 0;
  int menuSelected = -1;
  int settingsSelected = -1;

  tictactoe::Mode mode = tictactoe::Mode::Classic;
  tictactoe::Opponent opponent = tictactoe::Opponent::Computer;
  tictactoe::Level level = tictactoe::Level::Normal;
  uint8_t playAs = tictactoe::kX;
  uint8_t seat = tictactoe::kX;
  bool inProgress = false;
  bool thinking = false;
  bool resultRecorded = false;
  uint32_t seed = 0x9E3779B9u;

  bool hasHistory = false;
  int lastOutcome = 2;
  tictactoe::Mode lastMode = tictactoe::Mode::Classic;
  uint8_t lastCells[tictactoe::kUltimateCells] = {};
  uint8_t lastMacro[tictactoe::kMacroBoards] = {};
  int lastLine[tictactoe::kLine] = {-1, -1, -1};
  int wins = 0;
  int losses = 0;
  int draws = 0;

  linkplay::Play<tictactoe::Game> play;

  toybox::Interactions boardInteractions;
  bool boardInteractionsReady = false;
};
