#include <cstdio>
#include <initializer_list>
#include <type_traits>

#include "BackgammonCore.h"
#include "BackgammonFlow.h"
#include "BackgammonSave.h"

using namespace backgammon;

static int checks = 0;
static int failures = 0;

#define CHECK(cond)                                                                      \
  do {                                                                                   \
    ++checks;                                                                            \
    if (!(cond)) std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond), ++failures; \
  } while (0)

static_assert(std::has_unique_object_representations<SharedGame>::value, "shared state must not contain padding");
static_assert(std::has_unique_object_representations<SavedGame>::value, "saved state must not contain padding");

static void testSynchronization(const uint8_t hostSeat, const uint8_t firstTurn, const bool resume,
                                const bool guestHasNewerState) {
  SharedGame host{};
  start(host.game);
  CHECK(openingRoll(host.game, 6, 2));
  host.game.turn = firstTurn;
  host.id[0] = 9;
  host.whiteDie = 6;
  host.blackDie = 2;
  SharedGame guest = host;
  if (resume && guestHasNewerState) {
    advanceRevision(guest);
    guest.game.point[0]--;
    guest.game.point[1]++;
  }
  SyncStage hostStage = SyncStage::Answer;
  SyncStage guestStage = SyncStage::Offer;
  SharedGame packet = host;
  packet.senderSeat = hostSeat;
  packet.exchange = Exchange::Offer;
  CHECK(synchronize(guest, packet, other(hostSeat), resume, guestStage) == SyncAction::SendAnswer);
  packet = guest;
  packet.senderSeat = other(hostSeat);
  packet.exchange = Exchange::Answer;
  CHECK(synchronize(host, packet, hostSeat, resume, hostStage) == SyncAction::SendLive);
  CHECK(revision(host) == revision(guest));
  CHECK(std::memcmp(&host.game, &guest.game, sizeof(Game)) == 0);
  packet = host;
  packet.senderSeat = hostSeat;
  packet.exchange = Exchange::Live;
  const SyncAction guestAction = synchronize(guest, packet, other(hostSeat), resume, guestStage);
  if (firstTurn == hostSeat) {
    CHECK(guestAction == SyncAction::SendReady);
    packet = guest;
    packet.senderSeat = other(hostSeat);
    packet.exchange = Exchange::Ready;
    CHECK(synchronize(host, packet, hostSeat, resume, hostStage) == SyncAction::Finish);
  } else {
    CHECK(guestAction == SyncAction::Finish);
  }
  CHECK(hostStage == SyncStage::Done && guestStage == SyncStage::Done);
}

int main() {
  for (const uint8_t host : {kWhite, kBlack}) {
    for (const uint8_t turn : {kWhite, kBlack}) {
      testSynchronization(host, turn, false, false);
      testSynchronization(host, turn, true, false);
      testSynchronization(host, turn, true, true);
    }
  }
  Game game{};
  start(game);
  const int8_t opening[kPoints] = {2, 0, 0, 0, 0, -5, 0, -3, 0, 0, 0, 5, -5, 0, 0, 0, 3, 0, 5, 0, 0, 0, 0, -2};
  for (int i = 0; i < kPoints; ++i) CHECK(game.point[i] == opening[i]);
  CHECK(game.turn == kWhite && plausible(game));

  CHECK(!openingRoll(game, 4, 4));
  CHECK(game.turn == kWhite && game.diceCount == 0);
  CHECK(openingRoll(game, 2, 6));
  CHECK(game.turn == kBlack && game.diceCount == 2 && game.dice[0] == 2 && game.dice[1] == 6);
  ComputerTurn openingComputer;
  CHECK(openingComputer.advance(game, 1, 1) == ComputerTurn::Step::Advanced);
  CHECK(game.turn == kBlack && game.diceCount == 2 && game.dice[0] == 2 && game.dice[1] == 6);

  SavedGame saved;
  saved.shared.game = game;
  saved.shared.id[0] = 1;
  saved.shared.whiteDie = 2;
  saved.shared.blackDie = 6;
  CHECK(validSave(saved));
  saved.nearby = 1;
  saved.seat = kBlack;
  saved.difficulty = Difficulty::Hard;
  SavedGame restored{};
  std::memcpy(&restored, &saved, sizeof(saved));
  CHECK(validSave(restored) && restored.nearby == 1 && restored.seat == kBlack &&
        restored.difficulty == Difficulty::Hard && restored.shared.game.diceCount == 2);
  restored.version++;
  CHECK(!validSave(restored));
  saved.nearby = 0;
  saved.seat = kWhite;
  SharedGame peer = saved.shared;
  advanceRevision(peer);
  peer.game.point[23] = -1;
  peer.game.point[17] = -1;
  CHECK(reconcile(saved.shared, peer) && revision(saved.shared) == 1 && saved.shared.game.point[17] == -1);
  peer.game.point[17] = 0;
  CHECK(!reconcile(saved.shared, peer));
  peer = saved.shared;
  peer.id[0] = 2;
  CHECK(!reconcile(saved.shared, peer));
  SyncStage stage = SyncStage::Offer;
  peer.senderSeat = kBlack;
  peer.exchange = Exchange::Offer;
  CHECK(synchronize(saved.shared, peer, kWhite, true, stage) == SyncAction::Reject);
  CHECK(stage == SyncStage::Offer);
  peer = saved.shared;
  peer.senderSeat = kBlack;
  peer.exchange = Exchange::Ready;
  CHECK(synchronize(saved.shared, peer, kWhite, true, stage) == SyncAction::Reject);
  CHECK(stage == SyncStage::Offer);
  saved.shared.game.dice[0] = 0;
  CHECK(!validSave(saved));

  for (int a = 1; a <= 6; ++a) {
    for (int b = 1; b <= 6; ++b) {
      start(game);
      roll(game, a, b);
      CHECK(game.turn == kWhite);
      CHECK(game.diceCount == (a == b ? 4 : 2));
      Move list[kMaxMoves];
      CHECK(moves(game, list) > 0);
      CHECK(canPick(game, list[0].from));
      Move selected{};
      CHECK(moveBetween(game, list[0].from, list[0].to, selected));
      CHECK(play(game, selected));
      CHECK(plausible(game));
    }
  }

  start(game);
  roll(game, 3, 5);
  Move selected{};
  CHECK(moveBetween(game, 0, 3, selected) && play(game, selected));
  CHECK(game.point[0] == 1 && game.point[3] == 1);
  CHECK(game.turn == kWhite && game.diceCount == 1 && game.dice[0] == 5);
  CHECK(moveBetween(game, 11, 16, selected) && play(game, selected));
  CHECK(game.turn == kBlack && game.diceCount == 0);

  game = {};
  game.turn = kWhite;
  game.whiteBar = 1;
  game.point[0] = -2;
  game.point[1] = -2;
  roll(game, 1, 2);
  CHECK(game.turn == kBlack && game.diceCount == 0);
  CHECK(blockedRoll(game) && game.dice[0] == 1 && game.dice[1] == 2);
  roll(game, 3, 4);
  CHECK(!blockedRoll(game));

  game = {};
  game.turn = kWhite;
  game.whiteBar = 1;
  game.point[1] = -2;
  roll(game, 2, 2);
  CHECK(blockedRoll(game) && game.dice[0] == 2 && game.dice[1] == 2);

  game = {};
  game.turn = kWhite;
  game.whiteBar = 2;
  game.point[1] = -2;
  roll(game, 1, 2);
  CHECK(moveBetween(game, kFromBar, 0, selected) && play(game, selected));
  CHECK(game.whiteBar == 1 && game.turn == kBlack && game.diceCount == 0);

  game = {};
  game.turn = kWhite;
  game.point[18] = 1;
  game.point[22] = 1;
  roll(game, 5, 6);
  CHECK(!moveBetween(game, 22, kBearOff, selected));
  game.point[18] = 0;
  CHECK(moveBetween(game, 22, kBearOff, selected) && play(game, selected));
  CHECK(game.whiteOff == 1);

  game = {};
  game.turn = kBlack;
  game.point[5] = -1;
  game.point[1] = -1;
  roll(game, 5, 6);
  CHECK(!moveBetween(game, 1, kBearOff, selected));
  game.point[5] = 0;
  CHECK(moveBetween(game, 1, kBearOff, selected) && play(game, selected));
  CHECK(game.blackOff == 1);

  game = {};
  game.point[4] = 15;
  game.point[19] = -15;
  CHECK(plausible(game));

  game = {};
  game.turn = kBlack;
  game.point[5] = -2;
  game.point[10] = -2;
  game.point[8] = 1;
  roll(game, 2, 3);
  Move easy{};
  Move medium{};
  Move hard{};
  CHECK(chooseComputerMove(game, Difficulty::Easy, easy));
  CHECK(chooseComputerMove(game, Difficulty::Medium, medium));
  CHECK(chooseComputerMove(game, Difficulty::Hard, hard));
  CHECK(easy.from == 5 && easy.to == 3);
  CHECK(medium.from == 10 && medium.to == 8);
  CHECK(hard.from == 10 && hard.to == 8);
  CHECK(backgammon::back(Screen::Difficulty) == Screen::Menu);

  game = {};
  game.turn = kBlack;
  game.blackOff = 11;
  game.whiteOff = 14;
  game.point[2] = -2;
  game.point[3] = -2;
  game.point[0] = 1;
  CHECK(plausible(game));
  roll(game, 1, 3);
  CHECK(chooseComputerMove(game, Difficulty::Medium, medium));
  CHECK(chooseComputerMove(game, Difficulty::Hard, hard));
  CHECK(medium.from == 2 && medium.to == kBearOff);
  CHECK(hard.from == 3 && hard.to == 0);

  start(game);
  game.turn = kBlack;
  ComputerTurn computer;
  using Stage = ComputerTurn::Stage;
  using Step = ComputerTurn::Step;
  CHECK(computer.advance(game, 3, 5) == Step::Advanced);
  CHECK(computer.stage() == Stage::Rolled && computer.dieA() == 3 && computer.dieB() == 5);
  const Game rolled = game;
  CHECK(computer.advance(game, 0, 0) == Step::Advanced);
  CHECK(computer.stage() == Stage::Selected && canPick(game, computer.selected()));
  CHECK(game.point[5] == rolled.point[5] && game.diceCount == 2);
  int options[kMaxMoves];
  CHECK(destinations(game, computer.selected(), options, kMaxMoves) > 0);
  CHECK(computer.advance(game, 0, 0) == Step::Advanced);
  CHECK(computer.stage() == Stage::Moved && computer.destination() >= 0);
  CHECK(game.diceCount == 1 && game.turn == kBlack);
  CHECK(computer.advance(game, 0, 0) == Step::Advanced);
  CHECK(computer.stage() == Stage::Selected);
  CHECK(computer.advance(game, 0, 0) == Step::Advanced);
  CHECK(computer.stage() == Stage::Moved && game.turn == kWhite);
  CHECK(computer.advance(game, 0, 0) == Step::Finished && !computer.active());

  start(game);
  game.turn = kBlack;
  roll(game, 3, 5);
  Move remainingMoves[kMaxMoves];
  CHECK(moves(game, remainingMoves) > 0);
  CHECK(play(game, remainingMoves[0]));
  CHECK(game.turn == kBlack && game.diceCount == 1);
  const uint8_t remainingDie = game.dice[0];
  computer.reset();
  CHECK(computer.advance(game, 1, 1) == Step::Advanced);
  CHECK(game.turn == kBlack && game.diceCount == 1 && game.dice[0] == remainingDie);
  computer.reset();

  start(game);
  game.turn = kBlack;
  CHECK(computer.advance(game, 3, 3) == Step::Advanced);
  int shownMoves = 0;
  while (computer.active() && shownMoves < 4) {
    CHECK(computer.advance(game, 0, 0) == Step::Advanced && computer.stage() == Stage::Selected);
    CHECK(computer.advance(game, 0, 0) == Step::Advanced && computer.stage() == Stage::Moved);
    ++shownMoves;
  }
  CHECK(shownMoves == 4 && game.turn == kWhite);
  CHECK(computer.advance(game, 0, 0) == Step::Finished && !computer.active());

  game = {};
  game.turn = kBlack;
  game.blackBar = 1;
  game.point[23] = 2;
  game.point[22] = 2;
  CHECK(computer.advance(game, 1, 2) == Step::Advanced);
  CHECK(computer.active() && computer.stage() == Stage::Rolled && game.turn == kWhite);
  CHECK(computer.passed());
  CHECK(computer.dieA() == 1 && computer.dieB() == 2);
  CHECK(computer.advance(game, 0, 0) == Step::Finished && !computer.active());
  CHECK(!computer.passed());

  game = {};
  game.turn = kBlack;
  game.point[0] = -1;
  game.blackOff = 14;
  CHECK(computer.advance(game, 1, 2) == Step::Advanced);
  CHECK(computer.advance(game, 0, 0) == Step::Advanced);
  CHECK(computer.selected() == 0);
  CHECK(computer.advance(game, 0, 0) == Step::Advanced);
  CHECK(over(game) && computer.destination() == kBearOff && computer.active());
  CHECK(computer.advance(game, 0, 0) == Step::Finished && !computer.active());

  if (failures != 0) {
    std::printf("%d failures in %d checks\n", failures, checks);
    return 1;
  }
  std::printf("Backgammon core: %d checks passed\n", checks);
  return 0;
}
