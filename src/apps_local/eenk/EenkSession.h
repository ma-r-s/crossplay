#pragma once

// Freestanding session state pack/unpack for the eenk CrossPlay app.
// Tracks which story was open so both sleep/wake (shelf::resumeFromWake) and
// re-opening EENK from the shelf resume mid-story.
//
// No Arduino, no HalStorage, no GfxRenderer: round-trip and corrupt-input tests
// run directly in host-tests/eenk/.

#include <cstddef>
#include <string>

namespace eenksession {

constexpr int kFormatVersion = 1;
constexpr size_t kMaxPathLen = 256;

struct SessionState {
  // Empty path means the user left cleanly to the Story Library.
  std::string openStoryPath;
};

// Serialize session state to a small text payload.
std::string pack(const SessionState& state);

// Parse session state from a payload. Unknown lines are ignored and unknown/
// malformed inputs fail closed (empty openStoryPath, returns false).
bool unpack(const char* data, size_t len, SessionState& out);

}  // namespace eenksession
