#pragma once

#include <cstring>

#include "BackgammonFlow.h"

namespace backgammon {

enum class Exchange : uint8_t { Offer, Answer, Live, Ready };

struct SharedGame {
  Game game{};
  uint8_t id[8]{};
  uint8_t revision[4]{};
  uint8_t whiteDie = 0;
  uint8_t blackDie = 0;
  uint8_t senderSeat = kWhite;
  Exchange exchange = Exchange::Offer;
};

struct SavedGame {
  uint8_t version = 1;
  SharedGame shared{};
  uint8_t seat = kWhite;
  Difficulty difficulty = Difficulty::Easy;
  uint8_t nearby = 0;
};

inline uint32_t revision(const SharedGame& state) {
  return static_cast<uint32_t>(state.revision[0]) | (static_cast<uint32_t>(state.revision[1]) << 8) |
         (static_cast<uint32_t>(state.revision[2]) << 16) | (static_cast<uint32_t>(state.revision[3]) << 24);
}

inline void advanceRevision(SharedGame& state) {
  uint32_t next = revision(state) + 1;
  for (int i = 0; i < 4; ++i) {
    state.revision[i] = static_cast<uint8_t>(next);
    next >>= 8;
  }
}

inline bool validShared(const SharedGame& state) {
  if (!plausible(state.game) || state.senderSeat > kBlack || state.whiteDie < 1 || state.whiteDie > 6 ||
      state.blackDie < 1 || state.blackDie > 6 || state.whiteDie == state.blackDie || state.exchange > Exchange::Ready)
    return false;
  for (uint8_t byte : state.id)
    if (byte != 0) return true;
  return false;
}

inline bool validSave(const SavedGame& saved) {
  return saved.version == 1 && validShared(saved.shared) && !over(saved.shared.game) && saved.seat <= kBlack &&
         saved.nearby <= 1 && saved.difficulty <= Difficulty::Hard && (saved.nearby != 0 || saved.seat == kWhite);
}

// Equal revisions must describe the same position; never guess between diverged games.
inline bool reconcile(SharedGame& local, const SharedGame& incoming) {
  if (!validShared(local) || !validShared(incoming) || std::memcmp(local.id, incoming.id, sizeof(local.id)) != 0)
    return false;
  const uint32_t ours = revision(local);
  const uint32_t theirs = revision(incoming);
  if (ours == theirs && (std::memcmp(&local.game, &incoming.game, sizeof(Game)) != 0 ||
                         local.whiteDie != incoming.whiteDie || local.blackDie != incoming.blackDie))
    return false;
  if (theirs > ours) local = incoming;
  return true;
}

enum class SyncStage : uint8_t { Offer, Answer, Live, Ready, Done };
enum class SyncAction : uint8_t { Reject, SendAnswer, SendLive, SendReady, Finish };

inline SyncAction synchronize(SharedGame& local, const SharedGame& incoming, const uint8_t seat, const bool resume,
                              SyncStage& stage) {
  if (!validShared(incoming) || over(incoming.game) || seat > kBlack || incoming.senderSeat != other(seat))
    return SyncAction::Reject;
  if (stage == SyncStage::Offer && incoming.exchange == Exchange::Offer) {
    if (resume) {
      if (!reconcile(local, incoming)) return SyncAction::Reject;
    } else {
      local = incoming;
    }
    stage = SyncStage::Live;
    return SyncAction::SendAnswer;
  }
  if (stage == SyncStage::Answer && incoming.exchange == Exchange::Answer) {
    if (!reconcile(local, incoming)) return SyncAction::Reject;
    stage = local.game.turn == seat ? SyncStage::Ready : SyncStage::Done;
    return SyncAction::SendLive;
  }
  if (stage == SyncStage::Live && incoming.exchange == Exchange::Live) {
    if (!reconcile(local, incoming)) return SyncAction::Reject;
    stage = SyncStage::Done;
    return local.game.turn == seat ? SyncAction::Finish : SyncAction::SendReady;
  }
  if (stage == SyncStage::Ready && incoming.exchange == Exchange::Ready) {
    if (!reconcile(local, incoming)) return SyncAction::Reject;
    stage = SyncStage::Done;
    return SyncAction::Finish;
  }
  return SyncAction::Reject;
}

}  // namespace backgammon
