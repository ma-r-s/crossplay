#pragma once

#include <atomic>
#include <memory>

#include "../link/LinkActivity.h"
#include "../ui/ToyboxScreen.h"
#include "BackgammonCore.h"
#include "BackgammonFlow.h"
#include "BackgammonSave.h"
#include "BackgammonStats.h"

class BackgammonActivity final : public linkplay::LinkActivity {
 public:
  BackgammonActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : linkplay::LinkActivity("Backgammon", renderer, mappedInput) {}

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void prepareForSleep() override;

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
  void onLinkPhaseChanged() override;
  void beforeLinkScreenPaint(bool linkScreen) override;
  void gameLoop() override;
  void gameRender() override;

 private:
  void beginSoloGame();
  void goTo(backgammon::Screen next);
  void rollDice();
  void showPass(bool wasYours);
  void updatePass();
  void takeComputerTurn();
  void startOpening();
  void showOpening();
  bool updateOpening();
  void loadGame();
  void saveGame();
  void clearGame();
  void changedGame();
  bool sendState(backgammon::Exchange exchange);
  void continueGame();
  void loadHistory();
  bool saveHistory(const backgammon::Statistics& value);
  void recordResult();

  backgammon::Screen screen = backgammon::Screen::Menu;
  backgammon::PageRefresh pageRefresh;
  backgammon::Game game{};
  backgammon::SharedGame shared{};
  backgammon::SavedGame saved{};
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

  backgammon::Statistics stats{};
  bool statsSaveError = false;
  bool statsDirty = false;
  bool statsReadable = true;
  bool confirmingStatsReset = false;
  bool resultRecorded = false;
  bool hasSavedGame = false;
  bool activeGame = false;
  bool nearbyGame = false;
  bool resumeRequested = false;
  bool syncActive = false;
  backgammon::SyncStage syncStage = backgammon::SyncStage::Done;
  bool syncError = false;
  bool saveError = false;
  bool openingNotice = false;
  bool openingWaitingPaint = false;
  std::atomic<bool> openingPainted{false};
  uint32_t openingUntil = 0;

  linkplay::Play<backgammon::SharedGame> play;
};
