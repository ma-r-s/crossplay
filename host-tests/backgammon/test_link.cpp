#include <cstdio>
#include <cstring>

#include "../../src/apps_local/backgammon/BackgammonSave.h"
#include "../../src/apps_local/link/LinkPlay.h"
#include "../link/FakeLink.h"

using namespace backgammon;
using namespace linkplay;
using namespace linktest;

static int checks = 0;
static int failures = 0;
#define CHECK(condition)                                                                          \
  do {                                                                                            \
    ++checks;                                                                                     \
    if (!(condition)) std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #condition), ++failures; \
  } while (0)

struct Player {
  FakeTransport transport;
  Play<SharedGame> link;
  SharedGame state{};
  SyncStage stage = SyncStage::Done;
  uint8_t seat = kWhite;
  bool resume = false;
  bool started = false;
  bool failed = false;

  Player(Medium& medium, uint8_t address) : transport(medium, addressOf(address)), link(&transport) {}

  bool send(const Exchange exchange) {
    state.exchange = exchange;
    state.senderSeat = seat;
    return link.play(state);
  }

  void pump(uint32_t now) {
    link.update(now);
    if (link.takeMatchStart()) {
      started = true;
      const bool host = link.goesFirst();
      stage = host ? SyncStage::Answer : SyncStage::Offer;
      if (!resume) {
        seat = host ? kWhite : kBlack;
        if (host) {
          start(state.game);
          openingRoll(state.game, 2, 6);
          state.whiteDie = 2;
          state.blackDie = 6;
          state.id[0] = 9;
        }
      }
      if (host && !send(Exchange::Offer)) failed = true;
    }
    SharedGame incoming{};
    if (!link.takeOpponent(incoming)) return;
    const SyncAction action = synchronize(state, incoming, seat, resume, stage);
    if (action == SyncAction::Reject) failed = true;
    if (action == SyncAction::SendAnswer && !send(Exchange::Answer)) failed = true;
    if (action == SyncAction::SendLive && !send(Exchange::Live)) failed = true;
    if (action == SyncAction::SendReady && !send(Exchange::Ready)) failed = true;
  }
};

static void pump(Medium& medium, Player& a, Player& b, uint32_t duration) {
  const uint32_t end = medium.nowMs + duration;
  while (medium.nowMs < end) {
    a.pump(medium.nowMs);
    b.pump(medium.nowMs);
    medium.collect();
    medium.nowMs += 10;
  }
}

int main() {
  Medium medium;
  medium.lossPercent = 20;
  medium.duplicatePercent = 20;
  medium.maxJitterMs = 50;
  Player a(medium, 1);
  Player b(medium, 2);
  CHECK(a.link.start(GameId::Backgammon, "A"));
  CHECK(b.link.start(GameId::Backgammon, "B"));
  pump(medium, a, b, 10000);
  CHECK(a.started && b.started && !a.failed && !b.failed);
  CHECK(a.stage == SyncStage::Done && b.stage == SyncStage::Done);
  CHECK(a.state.game.turn == kBlack && b.state.game.turn == kBlack);
  CHECK(std::memcmp(&a.state.game, &b.state.game, sizeof(Game)) == 0);
  Player& first = a.seat == kBlack ? a : b;
  CHECK(first.link.phase() == PlayBase::Phase::YourTurn);

  Move movesAvailable[kMaxMoves];
  CHECK(moves(first.state.game, movesAvailable) > 0);
  CHECK(play(first.state.game, movesAvailable[0]));
  advanceRevision(first.state);
  // The other device has the earlier, last-transmitted position when both
  // players leave during a turn.
  a.link.stop();
  b.link.stop();
  medium.queue.clear();
  a.resume = b.resume = true;
  a.started = b.started = false;
  CHECK(a.link.start(GameId::BackgammonResume, "A"));
  CHECK(b.link.start(GameId::BackgammonResume, "B"));
  pump(medium, a, b, 10000);
  CHECK(a.started && b.started && !a.failed && !b.failed);
  CHECK(a.stage == SyncStage::Done && b.stage == SyncStage::Done);
  CHECK(revision(a.state) == 1 && revision(b.state) == 1);
  CHECK(std::memcmp(&a.state.game, &b.state.game, sizeof(Game)) == 0);
  CHECK(first.link.phase() == PlayBase::Phase::YourTurn);

  if (failures != 0) {
    std::printf("%d failures in %d checks\n", failures, checks);
    return 1;
  }
  std::printf("Backgammon link: %d checks passed\n", checks);
  return 0;
}
