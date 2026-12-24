#pragma once

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>

#include "BackgammonCore.h"

namespace backgammon {

struct Statistics {
  uint32_t wins = 0;
  uint32_t losses = 0;
  uint32_t yourPoints = 0;
  uint32_t computerPoints = 0;
  uint32_t nearbyPoints = 0;
};

inline uint8_t winningPoints(const Game& game) {
  if (!over(game)) return 0;
  const uint8_t winner = game.outcome == Outcome::WhiteWins ? kWhite : kBlack;
  const uint8_t loser = other(winner);
  if (offCount(game, loser) > 0) return 1;
  if (barCount(game, loser) > 0) return 3;
  const int begin = winner == kWhite ? 18 : 0;
  for (int i = begin; i < begin + 6; ++i)
    if (onPoint(game, i, loser) > 0) return 3;
  return 2;
}

inline void addPoints(uint32_t& value, uint32_t amount) {
  const uint32_t max = std::numeric_limits<uint32_t>::max();
  value = amount > max - value ? max : value + amount;
}

inline bool recordStatistics(Statistics& stats, const Game& game, const uint8_t seat, const bool nearby) {
  if (!over(game) || seat > kBlack) return false;
  const bool won = (seat == kWhite && game.outcome == Outcome::WhiteWins) ||
                   (seat == kBlack && game.outcome == Outcome::BlackWins);
  if (won) {
    addPoints(stats.wins, 1);
    addPoints(stats.yourPoints, winningPoints(game));
  } else {
    addPoints(stats.losses, 1);
    addPoints(nearby ? stats.nearbyPoints : stats.computerPoints, winningPoints(game));
  }
  return true;
}

inline int formatStatistics(char* buffer, size_t capacity, const Statistics& stats) {
  return std::snprintf(buffer, capacity, "BG2 %lu %lu %lu %lu %lu\n", static_cast<unsigned long>(stats.wins),
                       static_cast<unsigned long>(stats.losses), static_cast<unsigned long>(stats.yourPoints),
                       static_cast<unsigned long>(stats.computerPoints), static_cast<unsigned long>(stats.nearbyPoints));
}

inline bool parseStatistics(const char* text, Statistics& stats) {
  if (std::strncmp(text, "BG2 ", 4) != 0) return false;
  text += 4;
  Statistics parsed;
  uint32_t* values[] = {&parsed.wins, &parsed.losses, &parsed.yourPoints, &parsed.computerPoints, &parsed.nearbyPoints};
  for (uint32_t* value : values) {
    while (*text == ' ') ++text;
    if (!std::isdigit(static_cast<unsigned char>(*text))) return false;
    uint32_t number = 0;
    while (std::isdigit(static_cast<unsigned char>(*text))) {
      const uint32_t digit = static_cast<uint32_t>(*text++ - '0');
      if (number > (std::numeric_limits<uint32_t>::max() - digit) / 10) return false;
      number = number * 10 + digit;
    }
    if (*text != ' ' && *text != '\n' && *text != '\0') return false;
    *value = number;
  }
  while (*text == ' ' || *text == '\n' || *text == '\r') ++text;
  if (*text != '\0') return false;
  stats = parsed;
  return true;
}

inline bool isLegacyStatistics(const char* text) {
  for (int i = 0; i < 2; ++i) {
    while (*text == ' ') ++text;
    if (!std::isdigit(static_cast<unsigned char>(*text))) return false;
    while (std::isdigit(static_cast<unsigned char>(*text))) ++text;
    if (i == 0 && *text != ' ') return false;
  }
  while (*text == ' ' || *text == '\n' || *text == '\r') ++text;
  return *text == '\0';
}

}  // namespace backgammon
