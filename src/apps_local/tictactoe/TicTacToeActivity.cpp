#include "TicTacToeActivity.h"

#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <PaintClock.h>

#include <cstring>

#include "../Shelf.h"
#include "../ui/Toybox.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxTheme.h"
#include "TicTacToeBrain.h"
#include "TicTacToeSave.h"
#include "TicTacToeScreens.h"

namespace ttt = tictactoe;

std::unique_ptr<Activity> TicTacToeActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<TicTacToeActivity>(renderer, mappedInput);
}

#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
constexpr char kSavePath[] = "/.crosspoint/tictactoe.sav";
constexpr char kSaveTempPath[] = "/.crosspoint/tictactoe.sav.tmp";
#endif

void TicTacToeActivity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);
  screen = ttt::Screen::Menu;
  menuSelected = -1;
  settingsSelected = -1;
  thinking = false;
  ttt::start(game, mode);
  loadSave();
  seed ^= static_cast<uint32_t>(millis()) * 2654435761u;
  if (seed == 0) seed = 0x9E3779B9u;
  requestUpdate();
}

void TicTacToeActivity::onExit() {
  writeSave();
  Activity::onExit();
}

void TicTacToeActivity::loadSave() {
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  if (!Storage.exists(kSavePath)) return;
  char buffer[tttsave::kMaxLineBytes] = {};
  if (Storage.readFileToBuffer(kSavePath, buffer, sizeof(buffer)) == 0) return;

  tttsave::Save save{};
  if (!tttsave::unpack(buffer, save)) return;

  wins = save.wins;
  losses = save.losses;
  draws = save.draws;
  mode = save.mode;
  opponent = save.opponent;
  level = save.level;
  playAs = save.playAs;
  hasHistory = save.hasHistory;
  lastOutcome = save.lastOutcome;
  lastMode = save.lastMode;
  for (int i = 0; i < ttt::kUltimateCells; ++i) lastCells[i] = save.lastCells[i];
  for (int i = 0; i < ttt::kMacroBoards; ++i) lastMacro[i] = save.lastMacro[i];
  for (int i = 0; i < ttt::kLine; ++i) lastLine[i] = save.lastLine[i];
  inProgress = save.inProgress;
  if (inProgress) {
    game = save.game;
    seat = save.seat;
    resultRecorded = false;
  } else {
    ttt::start(game, mode);
    seat = playAs;
  }
#endif
}

void TicTacToeActivity::writeSave() {
  if (inMatch()) return;

#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  tttsave::Save save{};
  save.wins = wins;
  save.losses = losses;
  save.draws = draws;
  save.mode = mode;
  save.opponent = opponent;
  save.level = level;
  save.playAs = playAs;
  save.hasHistory = hasHistory;
  save.lastOutcome = lastOutcome;
  save.lastMode = lastMode;
  for (int i = 0; i < ttt::kUltimateCells; ++i) save.lastCells[i] = lastCells[i];
  for (int i = 0; i < ttt::kMacroBoards; ++i) save.lastMacro[i] = lastMacro[i];
  for (int i = 0; i < ttt::kLine; ++i) save.lastLine[i] = lastLine[i];
  save.inProgress = inProgress && !ttt::over(game) && ttt::hasMovesPlayed(game);
  save.seat = seat;
  save.game = game;

  char line[tttsave::kMaxLineBytes];
  const int bytes = tttsave::pack(save, line, sizeof(line));
  if (bytes <= 0) {
    LOG_ERR("TTT", "Save line did not fit %d bytes", static_cast<int>(sizeof(line)));
    return;
  }
  if (!Storage.writeFile(kSaveTempPath, String(line))) {
    LOG_ERR("TTT", "Save temp write failed");
    Storage.remove(kSaveTempPath);
    return;
  }
  Storage.remove(kSavePath);
  if (!Storage.rename(kSaveTempPath, kSavePath)) {
    LOG_ERR("TTT", "Save rename failed");
    Storage.remove(kSaveTempPath);
  }
#endif
}

void TicTacToeActivity::goTo(const ttt::Screen next) {
  screen = next;
  requestUpdate();
}

bool TicTacToeActivity::myMove() const {
  if (inMatch()) return linkYourTurn();
  if (opponent == ttt::Opponent::Human) return true;
  return game.turn == seat;
}

bool TicTacToeActivity::computerToMove() const {
  if (inMatch()) return false;
  if (opponent != ttt::Opponent::Computer) return false;
  return !ttt::over(game) && game.turn != seat;
}

uint32_t TicTacToeActivity::surfaceMeaning() const {
  const uint32_t s1 = paintclock::mixMeaning(paintclock::kMeaningSeed, static_cast<uint32_t>(screen));
  const uint32_t s2 = paintclock::mixMeaning(s1, static_cast<uint32_t>(game.mode));
  const uint32_t s3 = paintclock::mixMeaning(s2, seat);
  return paintclock::mixMeaning(s3, myMove() && !ttt::over(game) ? 1u : 0u);
}

void TicTacToeActivity::beginSoloGame() {
  ttt::start(game, mode);
  seat = opponent == ttt::Opponent::Computer ? playAs : ttt::kX;
  resultRecorded = false;
  inProgress = true;
  thinking = false;
  writeSave();
  goTo(ttt::Screen::Board);
}

void TicTacToeActivity::takeComputerTurn() {
  if (!computerToMove()) return;
  const int cell = ttt::chooseMove(game, level, seed);
  if (cell == ttt::kNoCell) return;
  ttt::play(game, cell);
  thinking = false;
  if (!ttt::over(game)) writeSave();
  requestUpdate();
}

void TicTacToeActivity::recordResult() {
  if (resultRecorded) return;
  resultRecorded = true;
  inProgress = false;

  const bool shared = !inMatch() && opponent == ttt::Opponent::Human;
  const bool won = (seat == ttt::kX && game.outcome == ttt::Outcome::XWins) ||
                   (seat == ttt::kO && game.outcome == ttt::Outcome::OWins);
  if (shared) {
    if (game.outcome == ttt::Outcome::XWins)
      lastOutcome = 3;
    else if (game.outcome == ttt::Outcome::OWins)
      lastOutcome = 4;
    else
      lastOutcome = 2;
  } else {
    lastOutcome = 2;
    if (game.outcome != ttt::Outcome::Draw) lastOutcome = won ? 0 : 1;
    if (game.outcome == ttt::Outcome::Draw)
      ++draws;
    else if (won)
      ++wins;
    else
      ++losses;
  }

  lastMode = game.mode;
  for (int i = 0; i < ttt::kUltimateCells; ++i) lastCells[i] = game.cells[i];
  for (int i = 0; i < ttt::kMacroBoards; ++i) lastMacro[i] = game.macro[i];
  for (int i = 0; i < ttt::kLine; ++i) lastLine[i] = -1;
  ttt::winningLine(game, lastLine);
  hasHistory = true;

  writeSave();
}

namespace {

linkplay::GameId gameIdForMode(const ttt::Mode mode) {
  return static_cast<linkplay::GameId>(static_cast<uint16_t>(linkplay::GameId::TicTacToe) + ttt::modeWireOffset(mode));
}

}  // namespace

const char* TicTacToeActivity::linkGameTitle() const { return ttt::modeLinkTitle(mode); }

const char* TicTacToeActivity::linkHeadline() const {
  if (linkPhase() == linkplay::PlayBase::Phase::Searching) return ttt::modeSearchingHeadline(mode);
  if (game.outcome == ttt::Outcome::Running) return ttt::modeLinkTitle(mode);
  if (game.outcome == ttt::Outcome::Draw) return "A DRAW";
  const bool won = (seat == ttt::kX && game.outcome == ttt::Outcome::XWins) ||
                   (seat == ttt::kO && game.outcome == ttt::Outcome::OWins);
  return won ? "YOU WIN" : "THEY WIN";
}

void TicTacToeActivity::onMatchStart(const bool goesFirst) {
  // X moves first, so whoever wins the link coin toss is X. Both devices
  // paired on the same mode-specific wire id, so they start identical boards.
  seat = goesFirst ? ttt::kX : ttt::kO;
  resultRecorded = false;
  thinking = false;
  ttt::start(game, mode);
  goTo(ttt::Screen::Board);
}

bool TicTacToeActivity::takeOpponentState() {
  ttt::Game arriving{};
  if (!play.takeOpponent(arriving)) return false;
  if (!ttt::plausible(arriving) || arriving.mode != mode) {
    LOG_ERR("TTT", "rejected an implausible or mismatched board from the wire");
    return false;
  }
  game = arriving;
  return true;
}

void TicTacToeActivity::onRematch() { onMatchStart(play.goesFirst()); }

void TicTacToeActivity::onLinkEnded() {
  seat = playAs;
  thinking = false;
  inProgress = false;
  ttt::start(game, mode);
  loadSave();
  goTo(ttt::Screen::Menu);
}

void TicTacToeActivity::onMatchEnded() {
  recordResult();
  goTo(ttt::Screen::Result);
}

void TicTacToeActivity::gameLoop() {
  namespace fui = freeink::ui;

  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (inMatch()) {
      leaveLink();
      return;
    }
    if (ttt::leavesApp(screen)) {
      shelf::leave(renderer, mappedInput);
      return;
    }
    if (screen == ttt::Screen::Board) writeSave();
    goTo(ttt::back(screen));
    return;
  }

  if (screen == ttt::Screen::HowTo) {
    const bool forward = mappedInput.wasReleased(MappedInputManager::Button::Down);
    const bool backward = mappedInput.wasReleased(MappedInputManager::Button::Up);
    if (forward || backward) {
      const int pages = tttui::howToPages();
      howToPage = (howToPage + (forward ? 1 : pages - 1)) % pages;
      requestUpdate();
      return;
    }
  }

  if (screen == ttt::Screen::Board) {
    if (inMatch()) {
      if (!linkYourTurn()) {
        if (takeOpponentState()) requestUpdate();
        return;
      }
    } else if (ttt::over(game)) {
      recordResult();
      goTo(ttt::Screen::Result);
      return;
    } else if (computerToMove()) {
      // Wait until the panel has finished painting the player's move (or the
      // opening board when playing as O) before taking the computer's turn.
      if (surfaceRevealed()) {
        takeComputerTurn();
      }
      return;
    }
  }

  fui::InputSnapshot input;
  int tapX = 0;
  int tapY = 0;
  if (mappedInput.wasScreenTapped(tapX, tapY)) {
    input.touchReleased = true;
    input.touchX = static_cast<int16_t>(tapX);
    input.touchY = static_cast<int16_t>(tapY);
  }
  if (!input.touchReleased || !boardInteractionsReady) return;

  if (screen == ttt::Screen::Board) {
    const fui::DeviceContext device = toybox::makeTarget(renderer).deviceContext();
    const int cell = tttui::cellAt(device, game.mode, tapX, tapY);
    if (cell != ttt::kNoCell) {
      if (!surfaceRevealed()) return;
      if (!myMove() || ttt::over(game)) return;
      if (!ttt::play(game, cell)) return;
      if (inMatch()) {
        play.play(game);
      } else if (!ttt::over(game)) {
        writeSave();
      }
      requestUpdate();
      return;
    }
  }

  const fui::ActionEvent event = boardInteractions.route(input);
  switch (event.action) {
    case tttui::ActionMenuRow:
      menuSelected = event.value;
      switch (static_cast<tttui::MenuRow>(event.value)) {
        case tttui::MenuRow::Play:
          if (inProgress && !ttt::over(game) && game.mode == mode) {
            goTo(ttt::Screen::Board);
          } else {
            beginSoloGame();
          }
          return;
        case tttui::MenuRow::PlayNearby:
          enterLink(gameIdForMode(mode));
          return;
        case tttui::MenuRow::Settings:
          settingsSelected = 0;
          goTo(ttt::Screen::Settings);
          return;
        case tttui::MenuRow::HowTo:
          howToPage = 0;
          goTo(ttt::Screen::HowTo);
          return;
        case tttui::MenuRow::Count:
          return;
      }
      return;

    case tttui::ActionSettingsRow:
      settingsSelected = event.value;
      switch (static_cast<tttui::SettingsRow>(event.value)) {
        case tttui::SettingsRow::Mode:
          mode = ttt::nextMode(mode);
          inProgress = false;
          ttt::start(game, mode);
          writeSave();
          requestUpdate();
          return;
        case tttui::SettingsRow::Opponent:
          opponent = opponent == ttt::Opponent::Computer ? ttt::Opponent::Human : ttt::Opponent::Computer;
          inProgress = false;
          ttt::start(game, mode);
          writeSave();
          requestUpdate();
          return;
        case tttui::SettingsRow::Level:
          if (opponent == ttt::Opponent::Computer) {
            level = ttt::nextLevel(level);
            writeSave();
            requestUpdate();
          }
          return;
        case tttui::SettingsRow::PlayAs:
          if (opponent == ttt::Opponent::Computer) {
            playAs = ttt::other(playAs);
            inProgress = false;
            ttt::start(game, mode);
            writeSave();
            requestUpdate();
          }
          return;
        case tttui::SettingsRow::Count:
          return;
      }
      return;

    case tttui::ActionNewGame:
      beginSoloGame();
      return;

    case tttui::ActionHowToNext:
      if (howToPage + 1 < tttui::howToPages()) {
        ++howToPage;
        requestUpdate();
        return;
      }
      goTo(ttt::Screen::Menu);
      return;

    case tttui::ActionAgain:
      if (inMatch()) {
        proposeRematch();
        return;
      }
      beginSoloGame();
      return;

    case tttui::ActionDone:
      if (inMatch()) {
        leaveLink();
        return;
      }
      goTo(ttt::Screen::Menu);
      return;

    default:
      return;
  }
}

void TicTacToeActivity::gameRender() {
  namespace fui = freeink::ui;

  renderer.clearScreen();
  fui::GfxRendererTarget target = toybox::makeTarget(renderer);
  const fui::DeviceContext device = target.deviceContext();
  const fui::InputSnapshot noInput{};
  boardInteractionsReady = false;
  toybox::Frame frame(target, device, noInput, boardInteractions);
  toybox::Screen surface(frame);

  switch (screen) {
    case ttt::Screen::Menu: {
      tttui::MenuModel model;
      model.selected = menuSelected;
      model.inProgress = inProgress && !ttt::over(game) && ttt::hasMovesPlayed(game);
      model.mode = mode;
      model.opponent = opponent;
      model.level = level;
      model.hasHistory = hasHistory;
      model.lastOutcome = lastOutcome;
      model.wins = wins;
      model.losses = losses;
      model.draws = draws;
      if (model.inProgress) {
        model.boardMode = game.mode;
        model.boardCells = game.cells;
        model.boardMacro = game.macro;
        model.lastLine = nullptr;
      } else if (hasHistory) {
        model.boardMode = lastMode;
        model.boardCells = lastCells;
        model.boardMacro = lastMacro;
        model.lastLine = lastLine;
      }
      tttui::buildMenu(surface, model);
      break;
    }
    case ttt::Screen::Settings: {
      tttui::SettingsModel model;
      model.selected = settingsSelected;
      model.mode = mode;
      model.opponent = opponent;
      model.level = level;
      model.playAs = playAs;
      model.inProgress = inProgress && !ttt::over(game) && ttt::hasMovesPlayed(game);
      tttui::buildSettings(surface, model);
      break;
    }
    case ttt::Screen::HowTo: {
      tttui::HowToModel model;
      model.page = howToPage;
      tttui::buildHowTo(surface, model);
      break;
    }
    case ttt::Screen::Board: {
      tttui::BoardModel model;
      model.game = game;
      model.seat = seat;
      model.yourTurn = myMove();
      model.sharedDevice = !inMatch() && opponent == ttt::Opponent::Human;
      model.thinking = thinking;
      model.opponentName = inMatch() ? opponentName() : nullptr;
      tttui::buildBoard(surface, model);
      break;
    }
    case ttt::Screen::Result: {
      tttui::ResultModel model;
      model.game = game;
      model.seat = seat;
      model.sharedDevice = !inMatch() && opponent == ttt::Opponent::Human;
      ttt::winningLine(game, model.line);
      model.opponentName = inMatch() ? opponentName() : nullptr;
      tttui::buildResult(surface, model);
      break;
    }
  }

  boardInteractionsReady = true;
  toybox::reportOverflow(boardInteractions, "TicTacToe");

  const auto labels = mappedInput.mapLabels("Back", "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
