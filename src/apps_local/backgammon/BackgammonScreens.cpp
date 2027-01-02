#include "BackgammonScreens.h"

#include <cstdio>

namespace bgui {

namespace {

void chrome(toybox::Screen& screen, const char* title, const int16_t topInset = toybox::kGutter * 3) {
  fui::HeaderProps header;
  header.title = title;
  header.borderEdges = fui::EdgesNone;
  toybox::absoluteChrome(screen);
  toybox::headerBand(screen, header);
  screen.insetContent(fui::Insets{topInset, toybox::kMargin, toybox::kMargin, toybox::kMargin});
}

constexpr int16_t kBoardLeft = 54;
constexpr int16_t kBoardTop = 82;
constexpr int16_t kBoardWidth = 692;
constexpr int16_t kBoardHeight = 344;
constexpr int16_t kBarWidth = 44;
constexpr int16_t kPointWidth = (kBoardWidth - kBarWidth) / 12;

fui::Rect pointRectImpl(int point) {
  const int half = point < 12 ? 0 : 1;
  const int column = half == 0 ? 11 - point : point - 12;
  const int16_t x = static_cast<int16_t>(kBoardLeft + column * kPointWidth + (column >= 6 ? kBarWidth : 0));
  const int16_t y = half == 0 ? kBoardTop : kBoardTop + kBoardHeight / 2;
  const int16_t h = kBoardHeight / 2;
  return fui::makeRect(x, y, kPointWidth, h);
}

void checker(toybox::Screen& screen, int16_t x, int16_t y, bool white) {
  toybox::disc(screen, x, y, 14, fui::Color::White);
  toybox::disc(screen, x, y, 12, fui::Color::Black);
  if (white) toybox::disc(screen, x, y, 10, fui::Color::White);
}

}  // namespace

fui::Rect pointRect(const fui::DeviceContext& device, int point) {
  (void)device;
  return pointRectImpl(point);
}

bool pointAt(const fui::DeviceContext& device, int x, int y, int& point) {
  (void)device;
  if (x >= kBoardLeft + kBoardWidth / 2 - kBarWidth / 2 && x < kBoardLeft + kBoardWidth / 2 + kBarWidth / 2 &&
      y >= kBoardTop && y < kBoardTop + kBoardHeight) {
    point = backgammon::kFromBar;
    return true;
  }
  if (x >= kBoardLeft + kBoardWidth && x < 800 && y >= kBoardTop && y < kBoardTop + kBoardHeight) {
    point = backgammon::kBearOff;
    return true;
  }
  for (int i = 0; i < backgammon::kPoints; ++i) {
    const fui::Rect r = pointRectImpl(i);
    if (x >= r.x && x < r.right() && y >= r.y && y < r.bottom()) {
      point = i;
      return true;
    }
  }
  return false;
}

void buildMenu(toybox::Screen& screen, const MenuModel& model) {
  chrome(screen, "BACKGAMMON");
  fui::ListItem rows[static_cast<int>(MenuRow::Count)] = {};
  int count = 0;
  if (model.canContinue) {
    rows[count].label = "CONTINUE GAME";
    rows[count++].actionValue = static_cast<int16_t>(MenuRow::Continue);
  }
  rows[count].label = "PLAY";
  rows[count++].actionValue = static_cast<int16_t>(MenuRow::Play);
  rows[count].label = "PLAY NEARBY";
  rows[count++].actionValue = static_cast<int16_t>(MenuRow::PlayNearby);
  rows[count].label = "HOW TO PLAY";
  rows[count++].actionValue = static_cast<int16_t>(MenuRow::HowTo);
  rows[count].label = "STATS";
  rows[count++].actionValue = static_cast<int16_t>(MenuRow::Stats);
  fui::ListProps list;
  list.items = rows;
  list.count = static_cast<uint16_t>(count);
  list.selectedIndex = model.selected < 0 ? 0 : static_cast<int16_t>(model.selected);
  list.action = ActionMenuRow;
  screen.list(list);
}

void buildDifficulty(toybox::Screen& screen) {
  chrome(screen, "DIFFICULTY");
  fui::ListItem rows[3] = {};
  rows[0].label = "EASY";
  rows[1].label = "MEDIUM";
  rows[2].label = "HARD";
  for (int i = 0; i < 3; ++i) rows[i].actionValue = static_cast<int16_t>(i);
  fui::ListProps list;
  list.items = rows;
  list.count = 3;
  list.action = ActionDifficulty;
  screen.list(list);
}

int howToPages() { return 1; }

namespace {

void addActionButton(toybox::Screen& screen, const char* label, fui::ActionId action, const fui::Rect& rect) {
  fui::ButtonProps button;
  button.label = label;
  button.action = action;
  screen.button(button, rect);
}

}  // namespace

void buildStats(toybox::Screen& screen, const StatsModel& model) {
  chrome(screen, "STATISTICS");
  addActionButton(screen, "DONE", ActionStatsDone, screen.takeBottom(toybox::kPillHeight, toybox::kGutter));
  addActionButton(screen, model.confirmingReset ? "CONFIRM RESET" : "RESET", ActionResetStats,
                  screen.takeBottom(toybox::kPillHeight, toybox::kGutter));
  fui::TextStyle style;
  style.font = toybox::kUiFont;
  style.align = fui::TextAlign::Left;
  char line[64];
  const auto drawValue = [&](const fui::Rect& row, const int column, const char* label, const uint32_t value) {
    const int16_t width = static_cast<int16_t>(row.width / 3);
    const fui::Rect cell =
        fui::makeRect(static_cast<int16_t>(row.x + column * width), row.y, width, row.height);
    std::snprintf(line, sizeof(line), "%s: %lu", label, static_cast<unsigned long>(value));
    fui::TextStyle cellStyle = style;
    if (screen.target().measureText(cellStyle.font, line, cellStyle).width > cell.width)
      cellStyle.font = toybox::kSmallFont;
    screen.target().text(cell, line, cellStyle);
  };
  const fui::Rect results = screen.takeTop(screen.target().lineHeight(style.font));
  drawValue(results, 0, "WON", model.stats.wins);
  drawValue(results, 1, "LOST", model.stats.losses);
  screen.takeTop(toybox::kGutter);
  fui::TextStyle heading = style;
  heading.font = toybox::kDisplayFont;
  screen.target().text(screen.takeTop(screen.target().lineHeight(heading.font)), "POINTS", heading);
  screen.takeTop(toybox::kGutter);
  const fui::Rect points = screen.takeTop(screen.target().lineHeight(style.font));
  drawValue(points, 0, "YOU", model.stats.yourPoints);
  drawValue(points, 1, "COMPUTER", model.stats.computerPoints);
  drawValue(points, 2, "NEARBY", model.stats.nearbyPoints);
  if (model.saveError)
    screen.target().text(screen.takeTop(screen.target().lineHeight(style.font)), "STATISTICS STORAGE ERROR", style);
}

void buildHowTo(toybox::Screen& screen, const HowToModel& model) {
  (void)model;
  chrome(screen, "HOW TO PLAY", toybox::kGutter * 2);
  fui::TextStyle titleStyle;
  titleStyle.font = toybox::kUiFont;
  titleStyle.align = fui::TextAlign::Left;
  fui::TextStyle bodyStyle;
  bodyStyle.font = toybox::kUiFont;
  bodyStyle.align = fui::TextAlign::Left;
  addActionButton(screen, "DONE", ActionHowToNext, screen.takeBottom(toybox::kPillHeight, toybox::kGutter));
  const fui::Rect area = screen.contentRect();
  int16_t y = area.y;
  const int16_t headingHeight = screen.target().lineHeight(titleStyle.font);
  const int16_t bodyHeight = screen.target().lineHeight(bodyStyle.font);
  const auto line = [&](const char* text, const fui::TextStyle& style, const int16_t height) {
    screen.target().text(fui::makeRect(area.x, y, area.width, height), text, style);
    y = static_cast<int16_t>(y + height);
  };
  line("MOVE:", titleStyle, headingHeight);
  line("Roll, then tap a checker and a marked point.", bodyStyle, bodyHeight);
  line("White moves lower right; black upper right.", bodyStyle, bodyHeight);
  line("HIT:", titleStyle, headingHeight);
  line("Hit a lone enemy onto the bar; re-enter first.", bodyStyle, bodyHeight);
  line("BEAR OFF:", titleStyle, headingHeight);
  line("Bring all checkers home, then tap OFF.", bodyStyle, bodyHeight);
}

void buildBoard(toybox::Screen& screen, const BoardModel& model) {
  chrome(screen, "BACKGAMMON");
  fui::Rect board = fui::makeRect(kBoardLeft, kBoardTop, kBoardWidth, kBoardHeight);
  screen.target().fill(fui::makeRect(kBoardLeft + kBoardWidth / 2 - kBarWidth / 2, kBoardTop, kBarWidth, kBoardHeight),
                       fui::Paint::dither(fui::Color::LightGray));

  for (int i = 0; i < backgammon::kPoints; ++i) {
    fui::Rect r = pointRectImpl(i);
    const bool top = r.y == kBoardTop;
    const int cx = r.x + r.width / 2;
    const int tipY = top ? r.bottom() - 1 : r.y;
    const int baseY = top ? r.y : r.bottom() - 1;
    const fui::Paint paint = fui::Paint::solid((i & 1) == 0 ? fui::Color::Black : fui::Color::White);
    screen.target().triangle(fui::Point{static_cast<int16_t>(cx), static_cast<int16_t>(tipY)},
                             fui::Point{static_cast<int16_t>(r.x), static_cast<int16_t>(baseY)},
                             fui::Point{static_cast<int16_t>(r.right() - 1), static_cast<int16_t>(baseY)}, paint);
  }

  for (int i = 1; i < backgammon::kPoints; i += 2) {
    const fui::Rect r = pointRectImpl(i);
    const bool top = r.y == kBoardTop;
    const fui::Point tip{static_cast<int16_t>(r.x + r.width / 2), static_cast<int16_t>(top ? r.bottom() - 1 : r.y)};
    const int16_t baseY = static_cast<int16_t>(top ? r.y : r.bottom() - 1);
    const fui::Point left{r.x, baseY};
    const fui::Point right{static_cast<int16_t>(r.right() - 1), baseY};
    const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
    screen.target().line(tip, left, toybox::kHairline, ink);
    screen.target().line(tip, right, toybox::kHairline, ink);
    screen.target().line(left, right, toybox::kHairline, ink);
  }
  screen.target().stroke(board, fui::Paint::solid(fui::Color::Black), toybox::kRule);

  for (int i = 0; i < backgammon::kPoints; ++i) {
    const fui::Rect r = pointRectImpl(i);
    const int count =
        backgammon::onPoint(model.game, i, backgammon::kWhite) + backgammon::onPoint(model.game, i, backgammon::kBlack);
    const bool white = model.game.point[i] > 0;
    const int spacing = count > 5 ? 136 / (count - 1) : 30;
    for (int n = 0; n < count; ++n) {
      const int cy = r.y == kBoardTop ? r.y + 18 + n * spacing : r.bottom() - 18 - n * spacing;
      checker(screen, static_cast<int16_t>(r.x + r.width / 2), static_cast<int16_t>(cy), white);
    }
  }

  const int16_t barX = kBoardLeft + kBoardWidth / 2;
  const int whiteBar = backgammon::barCount(model.game, backgammon::kWhite);
  const int blackBar = backgammon::barCount(model.game, backgammon::kBlack);
  const int whiteSpacing = whiteBar > 5 ? 136 / (whiteBar - 1) : 30;
  const int blackSpacing = blackBar > 5 ? 136 / (blackBar - 1) : 30;
  for (int n = 0; n < whiteBar; ++n) {
    checker(screen, barX, static_cast<int16_t>(kBoardTop + kBoardHeight / 2 - 18 - n * whiteSpacing), true);
  }
  for (int n = 0; n < blackBar; ++n) {
    checker(screen, barX, static_cast<int16_t>(kBoardTop + kBoardHeight / 2 + 18 + n * blackSpacing), false);
  }

  if (model.picked >= backgammon::kFromBar) {
    const fui::Rect selected = model.picked == backgammon::kFromBar
                                   ? fui::makeRect(barX - kBarWidth / 2, kBoardTop, kBarWidth, kBoardHeight)
                                   : pointRectImpl(model.picked);
    screen.target().stroke(selected, fui::Paint::solid(fui::Color::White), 5);
    screen.target().stroke(selected, fui::Paint::solid(fui::Color::Black), 2);
    int points[backgammon::kMaxMoves];
    const int count = backgammon::destinations(model.game, model.picked, points, backgammon::kMaxMoves);
    for (int i = 0; i < count; ++i) {
      if (points[i] == backgammon::kBearOff) {
        fui::TextStyle offTarget;
        offTarget.font = toybox::kTileFont;
        offTarget.align = fui::TextAlign::Center;
        screen.target().text(fui::makeRect(746, 238, 54, 28), "OFF", offTarget);
      } else {
        const fui::Rect r = pointRectImpl(points[i]);
        const int y = r.y == kBoardTop ? r.bottom() - 18 : r.y + 18;
        toybox::disc(screen, static_cast<int16_t>(r.x + r.width / 2), static_cast<int16_t>(y), 9, fui::Color::White);
        toybox::disc(screen, static_cast<int16_t>(r.x + r.width / 2), static_cast<int16_t>(y), 6, fui::Color::Black);
      }
    }
  }

  if (model.computerTurn && model.computerDestination >= 0 && model.computerDestination < backgammon::kPoints) {
    const fui::Rect destination = pointRectImpl(model.computerDestination);
    screen.target().stroke(destination, fui::Paint::solid(fui::Color::White), 5);
    screen.target().stroke(destination, fui::Paint::solid(fui::Color::Black), 2);
  } else if (model.computerTurn && model.computerDestination == backgammon::kBearOff) {
    const fui::Rect destination = fui::makeRect(746, 238, 54, 28);
    screen.target().stroke(destination, fui::Paint::solid(fui::Color::Black), 2);
    fui::TextStyle offTarget;
    offTarget.font = toybox::kTileFont;
    offTarget.align = fui::TextAlign::Center;
    screen.target().text(destination, "OFF", offTarget);
  }

  char off[32];
  std::snprintf(off, sizeof(off), "OFF %d / %d", model.game.whiteOff, model.game.blackOff);
  fui::TextStyle offStyle;
  offStyle.font = toybox::kUiFont;
  offStyle.align = fui::TextAlign::Left;
  screen.target().text(fui::makeRect(kBoardLeft, 430, 180, 28), off, offStyle);

  char status[80];
  if (model.syncError) {
    std::snprintf(status, sizeof(status), "GAME SYNC FAILED - BACK");
  } else if (model.saveError) {
    std::snprintf(status, sizeof(status), "SAVE FAILED - CHECK SD CARD");
  } else if (model.syncing) {
    std::snprintf(status, sizeof(status), "SYNCHRONIZING GAME");
  } else if (model.openingNotice) {
    std::snprintf(status, sizeof(status), "OPENING: WHITE %d  BLACK %d", model.openingWhite, model.openingBlack);
  } else if (model.computerError) {
    std::snprintf(status, sizeof(status), "COMPUTER ERROR - BACK");
  } else if (model.passNotice || (model.computerTurn && model.computerPassed)) {
    const uint8_t a = model.computerPassed ? model.computerDieA : model.game.dice[0];
    const uint8_t b = model.computerPassed ? model.computerDieB : model.game.dice[1];
    const char* message = model.computerPassed ? "CPU PASSES" : (model.passWasYours ? "YOU PASS" : "OPPONENT PASSES");
    if (a == b) {
      std::snprintf(status, sizeof(status), "%s: %d %d %d %d", message, a, b, a, b);
    } else {
      std::snprintf(status, sizeof(status), "%s: %d %d", message, a, b);
    }
  } else if (model.computerTurn) {
    if (model.game.diceCount > 0) {
      int used = std::snprintf(status, sizeof(status), "CPU DICE");
      for (int i = 0; i < model.game.diceCount && used > 0 && used < static_cast<int>(sizeof(status)); ++i) {
        used += std::snprintf(status + used, sizeof(status) - used, " %d", model.game.dice[i]);
      }
    } else if (model.computerDestination == -2) {
      std::snprintf(status, sizeof(status),
                    model.computerDieA == model.computerDieB ? "CPU DICE %d %d %d %d" : "CPU DICE %d %d",
                    model.computerDieA, model.computerDieB, model.computerDieA, model.computerDieB);
    } else {
      std::snprintf(status, sizeof(status), "CPU TURN DONE");
    }
  } else if (model.game.diceCount == 0) {
    std::snprintf(status, sizeof(status), model.yourTurn ? "YOUR TURN: ROLL" : "OPPONENT'S TURN");
  } else {
    int used = std::snprintf(status, sizeof(status), "DICE");
    for (int i = 0; i < model.game.diceCount && used > 0 && used < static_cast<int>(sizeof(status)); ++i) {
      used += std::snprintf(status + used, sizeof(status) - used, " %d", model.game.dice[i]);
    }
  }
  fui::TextStyle style;
  style.font = model.game.diceCount > 0 || model.computerTurn || model.passNotice || model.syncError || model.syncing ||
                       model.saveError || model.openingNotice
                   ? toybox::kUiFont
                   : toybox::kTileFont;
  const bool canRoll = !model.syncing && !model.syncError && !model.passNotice && !model.computerTurn &&
                       !model.computerError && model.game.diceCount == 0 && model.yourTurn;
  style.align = canRoll ? fui::TextAlign::Center : fui::TextAlign::Right;
  screen.target().text(fui::makeRect(230, 430, canRoll ? 400 : 500, 28), status, style);
  if (canRoll) addActionButton(screen, "ROLL", ActionRoll, fui::makeRect(660, 426, 120, 40));
}

void buildResult(toybox::Screen& screen, const ResultModel& model) {
  chrome(screen, "BACKGAMMON");
  const bool won = (model.seat == backgammon::kWhite && model.outcome == backgammon::Outcome::WhiteWins) ||
                   (model.seat == backgammon::kBlack && model.outcome == backgammon::Outcome::BlackWins);
  addActionButton(screen, "DONE", ActionDone, screen.takeBottom(toybox::kPillHeight, toybox::kGutter));
  addActionButton(screen, "AGAIN", ActionAgain, screen.takeBottom(toybox::kPillHeight, toybox::kGutter));
  fui::TextStyle style;
  style.font = toybox::kDisplayFont;
  style.align = fui::TextAlign::Center;
  screen.target().text(screen.contentRect(), won ? "YOU WIN" : "THEY WIN", style);
}

}  // namespace bgui
