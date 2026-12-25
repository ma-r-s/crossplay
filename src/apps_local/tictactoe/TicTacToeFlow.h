#pragma once

// Screen transitions for Tic-Tac-Toe. Freestanding, so host tests can walk
// every Back path without a device or Activity.

namespace tictactoe {

enum class Screen {
  Menu,
  Settings,
  HowTo,
  Board,
  Result,
};

inline bool leavesApp(const Screen screen) { return screen == Screen::Menu; }

inline Screen back(const Screen screen) {
  switch (screen) {
    case Screen::Menu:
    case Screen::Settings:
    case Screen::HowTo:
    case Screen::Board:
    case Screen::Result:
      return Screen::Menu;
  }
  return Screen::Menu;
}

}  // namespace tictactoe
