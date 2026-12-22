#include "BackgammonActivity.h"

#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdlib>

#include "../Shelf.h"
#include "../ui/Toybox.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxTheme.h"
#include "BackgammonScreens.h"

namespace bg = backgammon;

namespace {

uint8_t randomDie() {
#if defined(ARDUINO_ARCH_ESP32)
  return static_cast<uint8_t>(random(1, 7));
#else
  return static_cast<uint8_t>(std::rand() % 6 + 1);
#endif
}

}  // namespace

std::unique_ptr<Activity> BackgammonActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<BackgammonActivity>(renderer, mappedInput);
}

void BackgammonActivity::onEnter() {
  Activity::onEnter();
  renderer.setOrientation(GfxRenderer::Orientation::LandscapeCounterClockwise);
  toybox::ensureFonts(renderer);
  screen = bg::Screen::Menu;
  computer.reset();
  computerError = false;
  computerWaitingPaint = false;
  passActive = false;
  menuSelected = -1;
  loadHistory();
  requestUpdate();
}

void BackgammonActivity::onExit() { renderer.setOrientation(GfxRenderer::Orientation::Portrait); }

#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
constexpr char kHistoryPath[] = "/.crosspoint/backgammon.sav";
#endif

void BackgammonActivity::loadHistory() {
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  if (!Storage.exists(kHistoryPath)) return;
  char buffer[32] = {};
  if (Storage.readFileToBuffer(kHistoryPath, buffer, sizeof(buffer)) == 0) return;
  char* next = nullptr;
  const long w = strtol(buffer, &next, 10);
  if (next == buffer) return;
  const long l = strtol(next, &next, 10);
  if (next == buffer) return;
  wins = static_cast<int>(w);
  losses = static_cast<int>(l);
  hasHistory = true;
#endif
}

void BackgammonActivity::recordResult() {
  if (resultRecorded) return;
  resultRecorded = true;
  const bool won = (seat == bg::kWhite && game.outcome == bg::Outcome::WhiteWins) ||
                   (seat == bg::kBlack && game.outcome == bg::Outcome::BlackWins);
  if (won) ++wins; else ++losses;
  hasHistory = true;
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  char line[32];
  std::snprintf(line, sizeof(line), "%d %d\n", wins, losses);
  Storage.writeFile(kHistoryPath, String(line));
#endif
}

void BackgammonActivity::goTo(const bg::Screen next) {
  screen = next;
  requestUpdate();
}

void BackgammonActivity::beginSoloGame() {
  bg::start(game);
  computer.reset();
  computerError = false;
  computerWaitingPaint = false;
  passActive = false;
  seat = bg::kWhite;
  picked = -2;
  resultRecorded = false;
  goTo(bg::Screen::Board);
}

void BackgammonActivity::rollDice() {
  if (game.diceCount != 0) return;
  bg::roll(game, randomDie(), randomDie());
  picked = -2;
  if (bg::blockedRoll(game)) showPass(true);
  requestUpdate();
}

void BackgammonActivity::showPass(const bool wasYours) {
  passWasYours = wasYours;
  passActive = true;
  passWaitingPaint = true;
  ++passGeneration;
}

void BackgammonActivity::updatePass() {
  if (passWaitingPaint) {
    if (passPainted.load() != passGeneration) return;
    passWaitingPaint = false;
    passUntil = millis() + 1800;
    return;
  }
  if (static_cast<int32_t>(millis() - passUntil) < 0) return;
  const bool send = passWasYours && inMatch();
  passActive = false;
  if (send && !play.play(game)) LOG_ERR("BACK", "could not send blocked turn");
  requestUpdate();
}

void BackgammonActivity::takeComputerTurn() {
  if (computerError) return;
  if (computer.active() && computerWaitingPaint) {
    if (computerPainted.load() != computerGeneration) return;
    computerWaitingPaint = false;
    computerNextAt = millis() + 1200;
    return;
  }
  if (computer.active() && static_cast<int32_t>(millis() - computerNextAt) < 0) return;
  const bool starting = !computer.active();
  bg::ComputerTurn::Step step;
  {
    RenderLock lock(*this);
    step = computer.advance(game, starting ? randomDie() : 0, starting ? randomDie() : 0, difficulty);
    picked = computer.selected();
    if (step == bg::ComputerTurn::Step::Advanced) {
      ++computerGeneration;
      computerWaitingPaint = true;
    }
  }
  if (step == bg::ComputerTurn::Step::Error) {
    computerError = true;
    LOG_ERR("BACK", "computer could not play its selected move");
    requestUpdate();
    return;
  }
  requestUpdate();
}

const char* BackgammonActivity::linkHeadline() const {
  if (linkPhase() == linkplay::PlayBase::Phase::Searching) return "LOOKING FOR A PLAYER";
  if (bg::over(game)) {
    const bool won = (seat == bg::kWhite && game.outcome == bg::Outcome::WhiteWins) ||
                     (seat == bg::kBlack && game.outcome == bg::Outcome::BlackWins);
    return won ? "YOU WIN" : "THEY WIN";
  }
  return "BACKGAMMON";
}

void BackgammonActivity::onMatchStart(const bool goesFirst) {
  seat = goesFirst ? bg::kWhite : bg::kBlack;
  resultRecorded = false;
  bg::start(game);
  passActive = false;
  picked = -2;
  goTo(bg::Screen::Board);
}

bool BackgammonActivity::takeOpponentState() {
  bg::Game arriving{};
  if (!play.takeOpponent(arriving)) return false;
  if (!bg::plausible(arriving)) {
    LOG_ERR("BACK", "rejected implausible state");
    return false;
  }
  game = arriving;
  picked = -2;
  if (bg::blockedRoll(game)) showPass(false);
  return true;
}

void BackgammonActivity::onRematch() { onMatchStart(play.goesFirst()); }

void BackgammonActivity::onLinkEnded() {
  seat = bg::kWhite;
  passActive = false;
  goTo(bg::Screen::Menu);
}

void BackgammonActivity::onMatchEnded() {
  recordResult();
  goTo(bg::Screen::Result);
}

void BackgammonActivity::gameLoop() {
  namespace fui = freeink::ui;

  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (inMatch()) {
      leaveLink();
      return;
    }
    if (bg::leavesApp(screen)) {
      shelf::leave(renderer, mappedInput);
      return;
    }
    computer.reset();
    computerError = false;
    computerWaitingPaint = false;
    passActive = false;
    picked = -2;
    goTo(bg::back(screen));
    return;
  }

  if (screen == bg::Screen::HowTo) {
    if (mappedInput.wasReleased(MappedInputManager::Button::Down) ||
        mappedInput.wasReleased(MappedInputManager::Button::Up)) {
      const bool forward = mappedInput.wasReleased(MappedInputManager::Button::Down);
      howToPage = (howToPage + (forward ? 1 : 2)) % bgui::howToPages();
      requestUpdate();
      return;
    }
  }

  if (screen == bg::Screen::Board) {
    if (passActive) {
      updatePass();
      return;
    }
    if (inMatch()) {
      if (!linkYourTurn()) {
        if (takeOpponentState()) requestUpdate();
        return;
      }
    } else if (computer.active() || (!bg::over(game) && game.turn != seat)) {
      takeComputerTurn();
      return;
    } else if (bg::over(game)) {
      recordResult();
      goTo(bg::Screen::Result);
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
  if (!input.touchReleased || !interactionsReady) return;

  if (screen == bg::Screen::Board) {
    const fui::DeviceContext device = toybox::makeTarget(renderer).deviceContext();
    int point = -1;
    if (bgui::pointAt(device, tapX, tapY, point)) {
      const bool mine = inMatch() ? linkYourTurn() : game.turn == seat;
      if (!mine || bg::over(game) || game.diceCount == 0) return;
      if (picked < -1) {
        if (bg::canPick(game, point)) picked = point;
      } else {
        bg::Move move{};
        if (bg::moveBetween(game, picked, point, move) && bg::play(game, move)) {
          picked = -2;
          if (inMatch() && (game.turn != seat || bg::over(game)) && !play.play(game)) {
            LOG_ERR("BACK", "could not send turn");
          }
          requestUpdate();
        } else {
          picked = bg::canPick(game, point) ? point : -2;
        }
      }
      requestUpdate();
      return;
    }
  }

  const fui::ActionEvent event = interactions.route(input);
  switch (event.action) {
    case bgui::ActionMenuRow:
      switch (static_cast<bgui::MenuRow>(event.value)) {
        case bgui::MenuRow::Play:
          goTo(bg::Screen::Difficulty);
          return;
        case bgui::MenuRow::PlayNearby:
          enterLink(linkplay::GameId::Backgammon);
          return;
        case bgui::MenuRow::HowTo:
          howToPage = 0;
          goTo(bg::Screen::HowTo);
          return;
        case bgui::MenuRow::Count:
          return;
      }
      return;
    case bgui::ActionDifficulty:
      if (event.value >= static_cast<int>(bg::Difficulty::Easy) &&
          event.value <= static_cast<int>(bg::Difficulty::Hard)) {
        difficulty = static_cast<bg::Difficulty>(event.value);
        beginSoloGame();
      }
      return;
    case bgui::ActionHowToNext:
      if (howToPage + 1 < bgui::howToPages()) {
        ++howToPage;
        requestUpdate();
      } else {
        goTo(bg::Screen::Menu);
      }
      return;
    case bgui::ActionRoll:
      rollDice();
      return;
    case bgui::ActionAgain:
      if (inMatch()) proposeRematch();
      else goTo(bg::Screen::Difficulty);
      return;
    case bgui::ActionDone:
      if (inMatch()) leaveLink();
      else goTo(bg::Screen::Menu);
      return;
    default:
      return;
  }
}

void BackgammonActivity::gameRender() {
  namespace fui = freeink::ui;

  const bool computerFrame = screen == bg::Screen::Board && !inMatch() && computer.active();
  const uint32_t frameGeneration = computerGeneration;
  const bool passFrame = screen == bg::Screen::Board && passActive;
  const uint32_t passFrameGeneration = passGeneration;
  renderer.clearScreen();
  fui::GfxRendererTarget target = toybox::makeTarget(renderer);
  const fui::DeviceContext device = target.deviceContext();
  const fui::InputSnapshot noInput{};
  interactionsReady = false;
  toybox::Frame frame(target, device, noInput, interactions);
  toybox::Screen surface(frame);

  switch (screen) {
    case bg::Screen::Menu: {
      bgui::MenuModel model;
      model.selected = menuSelected;
      model.wins = wins;
      model.losses = losses;
      bgui::buildMenu(surface, model);
      break;
    }
    case bg::Screen::HowTo: {
      bgui::HowToModel model;
      model.page = howToPage;
      bgui::buildHowTo(surface, model);
      break;
    }
    case bg::Screen::Difficulty:
      bgui::buildDifficulty(surface);
      break;
    case bg::Screen::Board: {
      bgui::BoardModel model;
      model.game = game;
      model.seat = seat;
      model.yourTurn = inMatch() ? linkYourTurn() : game.turn == seat;
      model.opponentName = inMatch() ? opponentName() : nullptr;
      model.picked = picked;
      model.computerTurn = !inMatch() && computer.active();
      model.computerError = computerError;
      model.computerPassed = computer.passed();
      model.passNotice = passActive;
      model.passWasYours = passWasYours;
      model.computerDieA = computer.dieA();
      model.computerDieB = computer.dieB();
      model.computerDestination = computer.destination();
      bgui::buildBoard(surface, model);
      break;
    }
    case bg::Screen::Result: {
      bgui::ResultModel model;
      model.outcome = game.outcome;
      model.seat = seat;
      model.opponentName = inMatch() ? opponentName() : nullptr;
      bgui::buildResult(surface, model);
      break;
    }
  }

  interactionsReady = true;
  toybox::reportOverflow(interactions, "Backgammon");
  const auto labels = mappedInput.mapLabels("Back", "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
  if (computerFrame) computerPainted.store(frameGeneration);
  if (passFrame) passPainted.store(passFrameGeneration);
}
