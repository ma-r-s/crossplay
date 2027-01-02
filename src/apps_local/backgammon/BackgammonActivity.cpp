#include "BackgammonActivity.h"

#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdlib>
#include <cstring>

#if defined(SIMULATOR)
#include <chrono>
#endif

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

uint8_t randomByte() {
#if defined(ARDUINO_ARCH_ESP32)
  return static_cast<uint8_t>(random(256));
#else
  return static_cast<uint8_t>(std::rand() % 256);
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
  pageRefresh = {};
  computer.reset();
  computerError = false;
  computerWaitingPaint = false;
  passActive = false;
  menuSelected = -1;
  loadHistory();
  loadGame();
  requestUpdate();
}

void BackgammonActivity::onExit() {
  saveGame();
  if (statsDirty && statsReadable && saveHistory(stats)) statsDirty = false;
  renderer.promoteNextRefresh(HalDisplay::FULL_REFRESH);
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  Activity::onExit();
}

void BackgammonActivity::prepareForSleep() { saveGame(); }

#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
constexpr char kHistoryPath[] = "/.crosspoint/backgammon.sav";
constexpr char kHistoryTmpPath[] = "/.crosspoint/backgammon-stats.tmp";
constexpr char kGamePath[] = "/.crosspoint/backgammon-game.bin";
constexpr char kGameTmpPath[] = "/.crosspoint/backgammon-game.tmp";
#endif

void BackgammonActivity::loadGame() {
  hasSavedGame = false;
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  if (!Storage.exists(kGamePath)) return;
  HalFile file;
  bg::SavedGame candidate{};
  if (!Storage.openFileForRead("BACK", kGamePath, file) || file.size() != sizeof(candidate) ||
      file.read(&candidate, sizeof(candidate)) != static_cast<int>(sizeof(candidate)) || !bg::validSave(candidate)) {
    LOG_ERR("BACK", "invalid or unreadable saved game");
    return;
  }
  saved = candidate;
  hasSavedGame = true;
#endif
}

void BackgammonActivity::saveGame() {
  if (!activeGame || bg::over(game)) return;
  bg::SavedGame candidate{};
  candidate.shared = shared;
  candidate.shared.game = game;
  candidate.shared.senderSeat = seat;
  candidate.shared.exchange = bg::Exchange::Live;
  candidate.seat = seat;
  candidate.difficulty = difficulty;
  candidate.nearby = nearbyGame ? 1 : 0;
  if (!bg::validSave(candidate)) {
    LOG_ERR("BACK", "refusing to save invalid game");
    saveError = true;
    return;
  }
  if (hasSavedGame && !saveError && std::memcmp(&candidate, &saved, sizeof(candidate)) == 0) return;
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  HalFile file;
  if (!Storage.openFileForWrite("BACK", kGameTmpPath, file)) {
    LOG_ERR("BACK", "cannot open game save");
    saveError = true;
    return;
  }
  const bool written = file.write(&candidate, sizeof(candidate)) == sizeof(candidate);
  file.flush();
  file = HalFile{};
  if (!written || !Storage.replaceFile(kGameTmpPath, kGamePath)) {
    LOG_ERR("BACK", "cannot write game save");
    saveError = true;
    return;
  }
#endif
  saved = candidate;
  hasSavedGame = true;
  saveError = false;
}

void BackgammonActivity::clearGame() {
  activeGame = false;
  hasSavedGame = false;
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  if (Storage.exists(kGamePath) && !Storage.remove(kGamePath)) {
    LOG_ERR("BACK", "cannot remove finished game save");
    saveError = true;
  }
#endif
}

void BackgammonActivity::changedGame() {
  shared.game = game;
  bg::advanceRevision(shared);
  saveGame();
}

void BackgammonActivity::startOpening() {
  bg::start(game);
  shared = {};
  for (uint8_t& byte : shared.id) byte = randomByte();
#if defined(SIMULATOR)
  // std::rand starts from the same seed after each simulator restart.
  uint64_t stamp = static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
  for (uint8_t& byte : shared.id) {
    byte ^= static_cast<uint8_t>(stamp);
    stamp >>= 8;
  }
#endif
  shared.id[0] |= 1;
  do {
    shared.whiteDie = randomDie();
    shared.blackDie = randomDie();
  } while (!bg::openingRoll(game, shared.whiteDie, shared.blackDie));
  shared.game = game;
}

void BackgammonActivity::showOpening() {
  openingNotice = true;
  openingWaitingPaint = true;
  openingPainted.store(false);
  requestUpdate();
}

bool BackgammonActivity::updateOpening() {
  if (!openingNotice) return false;
  if (openingWaitingPaint) {
    if (!openingPainted.load()) return true;
    openingWaitingPaint = false;
    openingUntil = millis() + 2200;
    return true;
  }
  if (static_cast<int32_t>(millis() - openingUntil) < 0) return true;
  openingNotice = false;
  requestUpdate();
  return false;
}

void BackgammonActivity::continueGame() {
  if (!hasSavedGame) return;
  shared = saved.shared;
  game = shared.game;
  seat = saved.seat;
  difficulty = saved.difficulty;
  nearbyGame = saved.nearby != 0;
  activeGame = true;
  resultRecorded = false;
  picked = -2;
  passActive = false;
  computer.reset();
  computerError = false;
  computerWaitingPaint = false;
  openingNotice = false;
  if (nearbyGame) {
    resumeRequested = true;
    enterLink(linkplay::GameId::BackgammonResume);
  } else {
    goTo(bg::Screen::Board);
  }
}

void BackgammonActivity::loadHistory() {
  stats = {};
  statsSaveError = false;
  statsDirty = false;
  statsReadable = true;
  confirmingStatsReset = false;
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  if (!Storage.exists(kHistoryPath)) return;
  char buffer[96] = {};
  HalFile file;
  if (!Storage.openFileForRead("BACK", kHistoryPath, file) || file.size() >= sizeof(buffer) ||
      file.read(buffer, file.size()) != static_cast<int>(file.size())) {
    LOG_ERR("BACK", "cannot read statistics");
    statsSaveError = true;
    statsReadable = false;
    return;
  }
  file = HalFile{};
  if (bg::isLegacyStatistics(buffer)) {
    statsDirty = !saveHistory(stats);
    return;
  }
  if (!bg::parseStatistics(buffer, stats)) {
    LOG_ERR("BACK", "invalid statistics");
    statsSaveError = true;
    statsReadable = false;
  }
#endif
}

bool BackgammonActivity::saveHistory(const bg::Statistics& value) {
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  char line[96];
  const int length = bg::formatStatistics(line, sizeof(line), value);
  HalFile file;
  if (length < 0 || static_cast<size_t>(length) >= sizeof(line) ||
      !Storage.openFileForWrite("BACK", kHistoryTmpPath, file)) {
    LOG_ERR("BACK", "cannot open statistics save");
    statsSaveError = true;
    return false;
  }
  const bool written = file.write(line, static_cast<size_t>(length)) == static_cast<size_t>(length);
  file.flush();
  file = HalFile{};
  if (!written || !Storage.replaceFile(kHistoryTmpPath, kHistoryPath)) {
    LOG_ERR("BACK", "cannot write statistics");
    statsSaveError = true;
    return false;
  }
#else
  (void)value;
#endif
  statsSaveError = false;
  return true;
}

void BackgammonActivity::recordResult() {
  if (resultRecorded) return;
  if (!bg::recordStatistics(stats, game, seat, nearbyGame)) {
    LOG_ERR("BACK", "cannot record an unfinished game");
    return;
  }
  resultRecorded = true;
  statsDirty = true;
  if (statsReadable) statsDirty = !saveHistory(stats);
  clearGame();
}

void BackgammonActivity::goTo(const bg::Screen next) {
  confirmingStatsReset = false;
  screen = next;
  requestUpdate();
}

void BackgammonActivity::beginSoloGame() {
  startOpening();
  computer.reset();
  computerError = false;
  computerWaitingPaint = false;
  passActive = false;
  seat = bg::kWhite;
  nearbyGame = false;
  activeGame = true;
  resumeRequested = false;
  syncError = false;
  picked = -2;
  resultRecorded = false;
  saveGame();
  goTo(bg::Screen::Board);
  showOpening();
}

void BackgammonActivity::rollDice() {
  if (game.diceCount != 0) return;
  bg::roll(game, randomDie(), randomDie());
  changedGame();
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
  if (send) sendState(bg::Exchange::Live);
  requestUpdate();
}

void BackgammonActivity::takeComputerTurn() {
  if (computerError) return;
  if (computer.active() && computerWaitingPaint) {
    if (computerPainted.load() != computerGeneration) return;
    computerWaitingPaint = false;
    computerNextAt = millis() + 900;
    return;
  }
  if (computer.active() && static_cast<int32_t>(millis() - computerNextAt) < 0) return;
  const bool starting = !computer.active();
  const bg::Game before = game;
  bg::ComputerTurn::Step step;
  {
    RenderLock lock(*this);
    step = computer.advance(game, starting ? randomDie() : 0, starting ? randomDie() : 0, difficulty);
    picked = computer.selected();
    if (step == bg::ComputerTurn::Step::Advanced) {
      ++computerGeneration;
      computerWaitingPaint = true;
    }
    if (std::memcmp(&before, &game, sizeof(game)) != 0) {
      if (bg::over(game))
        recordResult();
      else
        changedGame();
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

bool BackgammonActivity::sendState(const bg::Exchange exchange) {
  shared.game = game;
  shared.senderSeat = seat;
  shared.exchange = exchange;
  if (play.play(shared)) return true;
  LOG_ERR("BACK", "could not send game state");
  syncError = true;
  requestUpdate();
  return false;
}

void BackgammonActivity::onMatchStart(const bool goesFirst) {
  syncStage = goesFirst ? bg::SyncStage::Answer : bg::SyncStage::Offer;
  syncActive = true;
  syncError = false;
  openingNotice = false;
  nearbyGame = true;
  if (!resumeRequested) {
    seat = goesFirst ? bg::kWhite : bg::kBlack;
    activeGame = false;
    bg::start(game);
    if (goesFirst) {
      startOpening();
      activeGame = true;
      saveGame();
    }
  }
  resultRecorded = false;
  passActive = false;
  picked = -2;
  goTo(bg::Screen::Board);
  if (goesFirst) sendState(bg::Exchange::Offer);
}

bool BackgammonActivity::takeOpponentState() {
  // A rematch offer can overtake the acceptance note. Leave it queued until
  // LinkActivity has started the new match.
  if (bg::over(game) && !syncActive) return false;
  bg::SharedGame arriving{};
  if (!play.takeOpponent(arriving)) return false;
  if (!bg::validShared(arriving) || arriving.senderSeat != bg::other(seat)) {
    LOG_ERR("BACK", "rejected invalid or mismatched game state");
    syncError = true;
    return false;
  }
  if (syncActive) {
    shared.game = game;
    const bg::SyncAction action = bg::synchronize(shared, arriving, seat, resumeRequested, syncStage);
    if (action == bg::SyncAction::Reject) {
      LOG_ERR("BACK", "saved games do not match or synchronization is out of order");
      syncError = true;
      return true;
    }
    game = shared.game;
    activeGame = true;
    saveGame();
    if (action == bg::SyncAction::SendAnswer && !sendState(bg::Exchange::Answer)) return true;
    if (action == bg::SyncAction::SendLive && !sendState(bg::Exchange::Live)) return true;
    if (action == bg::SyncAction::SendReady && !sendState(bg::Exchange::Ready)) return true;
    if (syncStage == bg::SyncStage::Done) {
      syncActive = false;
      if (!resumeRequested) showOpening();
    }
    return true;
  }
  if (arriving.exchange != bg::Exchange::Live || std::memcmp(shared.id, arriving.id, sizeof(shared.id)) != 0 ||
      bg::revision(arriving) <= bg::revision(shared) || (!bg::over(arriving.game) && arriving.game.turn != seat)) {
    LOG_ERR("BACK", "rejected out-of-order game state");
    syncError = true;
    return true;
  }
  shared = arriving;
  game = shared.game;
  if (!bg::over(game)) saveGame();
  picked = -2;
  if (bg::blockedRoll(game)) showPass(false);
  return true;
}

void BackgammonActivity::onRematch() {
  resumeRequested = false;
  onMatchStart(linkYourTurn());
}

void BackgammonActivity::onLinkEnded() {
  saveGame();
  activeGame = false;
  syncActive = false;
  openingNotice = false;
  seat = bg::kWhite;
  passActive = false;
  goTo(bg::Screen::Menu);
}

void BackgammonActivity::onLinkPhaseChanged() {
  if (linkPhase() == Phase::Over) saveGame();
}

void BackgammonActivity::beforeLinkScreenPaint(const bool linkScreen) {
  if (pageRefresh.changed(screen, linkScreen)) renderer.promoteNextRefresh(HalDisplay::FULL_REFRESH);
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
    if (screen == bg::Screen::Board) {
      saveGame();
      activeGame = false;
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
    if (syncError || syncActive || updateOpening()) return;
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
          changedGame();
          if (inMatch() && (game.turn != seat || bg::over(game))) sendState(bg::Exchange::Live);
          if (bg::over(game)) recordResult();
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
        case bgui::MenuRow::Continue:
          continueGame();
          return;
        case bgui::MenuRow::Play:
          goTo(bg::Screen::Difficulty);
          return;
        case bgui::MenuRow::PlayNearby:
          resumeRequested = false;
          enterLink(linkplay::GameId::Backgammon);
          return;
        case bgui::MenuRow::HowTo:
          howToPage = 0;
          goTo(bg::Screen::HowTo);
          return;
        case bgui::MenuRow::Stats:
          goTo(bg::Screen::Stats);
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
    case bgui::ActionResetStats:
      if (!confirmingStatsReset) {
        confirmingStatsReset = true;
      } else {
        const bg::Statistics cleared{};
        if (saveHistory(cleared)) {
          stats = cleared;
          statsDirty = false;
          statsReadable = true;
          confirmingStatsReset = false;
        }
      }
      requestUpdate();
      return;
    case bgui::ActionStatsDone:
      goTo(bg::Screen::Menu);
      return;
    case bgui::ActionRoll:
      rollDice();
      return;
    case bgui::ActionAgain:
      if (inMatch())
        proposeRematch();
      else
        goTo(bg::Screen::Difficulty);
      return;
    case bgui::ActionDone:
      if (inMatch())
        leaveLink();
      else
        goTo(bg::Screen::Menu);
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
  const bool openingFrame = screen == bg::Screen::Board && openingNotice;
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
      model.canContinue = hasSavedGame;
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
    case bg::Screen::Stats: {
      bgui::StatsModel model;
      model.stats = stats;
      model.confirmingReset = confirmingStatsReset;
      model.saveError = statsSaveError;
      bgui::buildStats(surface, model);
      break;
    }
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
      model.openingWhite = shared.whiteDie;
      model.openingBlack = shared.blackDie;
      model.openingNotice = openingNotice;
      model.syncing = syncActive;
      model.syncError = syncError;
      model.saveError = saveError;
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
  if (openingFrame) openingPainted.store(true);
}
