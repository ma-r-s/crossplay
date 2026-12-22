#pragma once

#include <atomic>
#include <memory>

#include "../link/LinkActivity.h"
#include "../ui/ToyboxScreen.h"
#include "BackgammonCore.h"
#include "BackgammonFlow.h"

class BackgammonActivity final : public linkplay::LinkActivity {
 public:
  BackgammonActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : linkplay::LinkActivity("Backgammon", renderer, mappedInput) {}

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;

 protected:
  linkplay::PlayBase& linkState() override { return play; }
  const linkplay::PlayBase& linkState() const override { return play; }
  const char* linkGameTitle() const override { return "BACKGAMMON"; }
  const char* linkHeadline() const override;
  void onMatchStart(bool goesFirst) override;
  bool takeOpponentState() override;
  void onRematch() override;
  void onLinkEnded() override;
  bool matchGameOver() const override { return backgammon::over(game); }
  void onMatchEnded() override;
  void gameLoop() override;
  void gameRender() override;

 private:
  void beginSoloGame();
  void goTo(backgammon::Screen next);
  void rollDice();
  void showPass(bool wasYours);
  void updatePass();
  void takeComputerTurn();
  void loadHistory();
  void recordResult();

  backgammon::Screen screen = backgammon::Screen::Menu;
  backgammon::Game game{};
  backgammon::Difficulty difficulty = backgammon::Difficulty::Easy;
  backgammon::ComputerTurn computer;
  uint32_t computerGeneration = 0;
  std::atomic<uint32_t> computerPainted{0};
  uint32_t computerNextAt = 0;
  bool computerWaitingPaint = false;
  bool computerError = false;
  uint32_t passGeneration = 0;
  std::atomic<uint32_t> passPainted{0};
  uint32_t passUntil = 0;
  bool passActive = false;
  bool passWaitingPaint = false;
  bool passWasYours = false;
  int picked = -2;
  int howToPage = 0;
  int menuSelected = -1;
  uint8_t seat = backgammon::kWhite;

  bool hasHistory = false;
  int wins = 0;
  int losses = 0;
  bool resultRecorded = false;

  linkplay::Play<backgammon::Game> play;
  toybox::Interactions interactions;
  bool interactionsReady = false;
};
