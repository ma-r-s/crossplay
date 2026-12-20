#include "TicTacToeScreens.h"

#include <cstdio>

#include "../link/LinkScreens.h"
#include "../ui/ToyboxFormat.h"

namespace tttui {

namespace {

namespace ttt = tictactoe;

void toyboxChrome(toybox::Screen& screen, const char* title, const char* rightLabel = nullptr) {
  fui::HeaderProps header;
  header.title = title;
  header.rightLabel = rightLabel;
  header.subtitleText = fui::TextStyle{};
  header.subtitleText.font = toybox::kUiFont;
  header.subtitleText.color = fui::Color::White;
  header.subtitleText.align = fui::TextAlign::Right;
  header.borderEdges = fui::EdgesNone;
  toybox::absoluteChrome(screen);
  toybox::headerBand(screen, header);
  screen.insetContent(fui::Insets{toybox::kGutter * 3, toybox::kMargin, toybox::kMargin, toybox::kMargin});
}

// Thick line drawn with a square brush so diagonals keep full e-ink weight
// (a 1px diagonal reads thin at 220 ppi).
void drawBrushLine(toybox::Screen& screen, const int16_t x0, const int16_t y0, const int16_t x1, const int16_t y1,
                   const int16_t weight, const fui::Paint paint) {
  const int dx = x1 > x0 ? x1 - x0 : x0 - x1;
  const int dy = y1 > y0 ? y1 - y0 : y0 - y1;
  const int steps = dx > dy ? dx : dy;
  const int denom = steps == 0 ? 1 : steps;
  for (int step = 0; step <= steps; ++step) {
    const int16_t x = static_cast<int16_t>(x0 + (x1 - x0) * step / denom);
    const int16_t y = static_cast<int16_t>(y0 + (y1 - y0) * step / denom);
    screen.target().fill(
        fui::makeRect(static_cast<int16_t>(x - weight / 2), static_cast<int16_t>(y - weight / 2), weight, weight),
        paint);
  }
}

void drawMarkX(toybox::Screen& screen, const int16_t cx, const int16_t cy, const int16_t half, const int16_t weight,
               const fui::Paint paint) {
  drawBrushLine(screen, static_cast<int16_t>(cx - half), static_cast<int16_t>(cy - half),
                static_cast<int16_t>(cx + half), static_cast<int16_t>(cy + half), weight, paint);
  drawBrushLine(screen, static_cast<int16_t>(cx + half), static_cast<int16_t>(cy - half),
                static_cast<int16_t>(cx - half), static_cast<int16_t>(cy + half), weight, paint);
}

void drawMarkO(toybox::Screen& screen, const int16_t cx, const int16_t cy, const int16_t radius, const int16_t weight,
               const fui::Paint paint, const fui::Paint fill) {
  toybox::disc(screen, cx, cy, radius, paint);
  if (radius > weight) {
    toybox::disc(screen, cx, cy, static_cast<int16_t>(radius - weight), fill);
  }
}

void drawMark(toybox::Screen& screen, const int16_t cx, const int16_t cy, const int16_t cellSize, const uint8_t side,
              const bool faded, const fui::Paint bgFill) {
  if (side != ttt::kX && side != ttt::kO) return;
  const fui::Paint ink = faded ? fui::Paint::dither(fui::Color::DarkGray) : fui::Paint::solid(fui::Color::Black);
  const int16_t pad = static_cast<int16_t>(cellSize >= 96 ? cellSize / 5 : (cellSize >= 36 ? cellSize / 4 : 4));
  const int16_t half = static_cast<int16_t>(cellSize / 2 - pad);
  if (half < 3) return;
  const int16_t weight =
      static_cast<int16_t>(cellSize >= 96 ? 11 : (cellSize >= 60 ? 7 : (cellSize >= 36 ? 5 : 3)));
  if (side == ttt::kX) {
    drawMarkX(screen, cx, cy, half, weight, ink);
  } else {
    drawMarkO(screen, cx, cy, half, weight, ink, bgFill);
  }
}

// Draws a 3x3 board (Classic or Bolt) inside `box`.
void drawSmallBoard(toybox::Screen& screen, const BoardBox& box, const uint8_t* cells, const int fadingIdx,
                    const int* winLine, const int16_t frameWeight) {
  const int16_t cell = static_cast<int16_t>(box.size / 3);
  const int16_t gridSize = static_cast<int16_t>(cell * 3);

  screen.target().stroke(fui::makeRect(static_cast<int16_t>(box.left - frameWeight),
                                       static_cast<int16_t>(box.top - frameWeight),
                                       static_cast<int16_t>(gridSize + frameWeight * 2),
                                       static_cast<int16_t>(gridSize + frameWeight * 2)),
                         fui::Paint::solid(fui::Color::Black), frameWeight);
  screen.target().fill(fui::makeRect(box.left, box.top, gridSize, gridSize), fui::Paint::solid(fui::Color::White));

  const int16_t lineW = static_cast<int16_t>(cell >= 96 ? 4 : 2);
  for (int i = 1; i < 3; ++i) {
    screen.target().fill(
        fui::makeRect(static_cast<int16_t>(box.left + i * cell - lineW / 2), box.top, lineW, gridSize),
        fui::Paint::solid(fui::Color::Black));
    screen.target().fill(
        fui::makeRect(box.left, static_cast<int16_t>(box.top + i * cell - lineW / 2), gridSize, lineW),
        fui::Paint::solid(fui::Color::Black));
  }

  for (int idx = 0; idx < ttt::kSmallCells; ++idx) {
    const int row = idx / 3;
    const int col = idx % 3;
    const int16_t x = static_cast<int16_t>(box.left + col * cell);
    const int16_t y = static_cast<int16_t>(box.top + row * cell);
    const int16_t cx = static_cast<int16_t>(x + cell / 2);
    const int16_t cy = static_cast<int16_t>(y + cell / 2);

    const uint8_t mark = cells != nullptr ? cells[idx] : ttt::kEmpty;
    const bool isFading = (idx == fadingIdx && mark != ttt::kEmpty);
    drawMark(screen, cx, cy, cell, mark, isFading, fui::Paint::solid(fui::Color::White));
  }

  if (winLine != nullptr && winLine[0] >= 0 && winLine[2] >= 0) {
    const int r0 = winLine[0] / 3;
    const int c0 = winLine[0] % 3;
    const int r2 = winLine[2] / 3;
    const int c2 = winLine[2] % 3;
    const int16_t x0 = static_cast<int16_t>(box.left + c0 * cell + cell / 2);
    const int16_t y0 = static_cast<int16_t>(box.top + r0 * cell + cell / 2);
    const int16_t x1 = static_cast<int16_t>(box.left + c2 * cell + cell / 2);
    const int16_t y1 = static_cast<int16_t>(box.top + r2 * cell + cell / 2);
    const int16_t strikeW = static_cast<int16_t>(cell >= 96 ? 9 : 5);
    // White halo + black core so the strike line reads cleanly over X and O.
    drawBrushLine(screen, x0, y0, x1, y1, static_cast<int16_t>(strikeW + 4), fui::Paint::solid(fui::Color::White));
    drawBrushLine(screen, x0, y0, x1, y1, strikeW, fui::Paint::solid(fui::Color::Black));
  }
}

// Draws a 9x9 Ultimate board inside `box`.
void drawUltimateBoard(toybox::Screen& screen, const BoardBox& box, const uint8_t* cells, const uint8_t* macro,
                       const int activeBoard, const bool highlightActive, const int lastCell, const int* winLine,
                       const int16_t frameWeight) {
  const int16_t subCell = static_cast<int16_t>(box.size / 9);
  const int16_t miniSize = static_cast<int16_t>(subCell * 3);
  const int16_t gridSize = static_cast<int16_t>(miniSize * 3);

  screen.target().stroke(fui::makeRect(static_cast<int16_t>(box.left - frameWeight),
                                       static_cast<int16_t>(box.top - frameWeight),
                                       static_cast<int16_t>(gridSize + frameWeight * 2),
                                       static_cast<int16_t>(gridSize + frameWeight * 2)),
                         fui::Paint::solid(fui::Color::Black), frameWeight);

  for (int b = 0; b < ttt::kMacroBoards; ++b) {
    const int bRow = b / 3;
    const int bCol = b % 3;
    const int16_t bx = static_cast<int16_t>(box.left + bCol * miniSize);
    const int16_t by = static_cast<int16_t>(box.top + bRow * miniSize);
    const uint8_t m = macro != nullptr ? macro[b] : ttt::kEmpty;
    const bool playable = highlightActive && m == ttt::kEmpty && (activeBoard == ttt::kAnyBoard || activeBoard == b);

    // Non-playable or finished mini-boards get a subtle dithered tint so the
    // active playable mini-board stands out immediately in pure white.
    const fui::Paint bg = (!highlightActive || playable) ? fui::Paint::solid(fui::Color::White)
                                                         : fui::Paint::dither(fui::Color::LightGray);
    screen.target().fill(fui::makeRect(bx, by, miniSize, miniSize), bg);

    // Draw sub-grid lines and small marks if open or drawn.
    if (m == ttt::kEmpty || m == ttt::kMacroDraw) {
      const int16_t pad = static_cast<int16_t>(subCell >= 36 ? 4 : 2);
      for (int i = 1; i < 3; ++i) {
        screen.target().fill(
            fui::makeRect(static_cast<int16_t>(bx + i * subCell), static_cast<int16_t>(by + pad), 1,
                          static_cast<int16_t>(miniSize - pad * 2)),
            fui::Paint::solid(fui::Color::Black));
        screen.target().fill(
            fui::makeRect(static_cast<int16_t>(bx + pad), static_cast<int16_t>(by + i * subCell),
                          static_cast<int16_t>(miniSize - pad * 2), 1),
            fui::Paint::solid(fui::Color::Black));
      }
      if (cells != nullptr) {
        for (int s = 0; s < ttt::kSmallCells; ++s) {
          const int flat = b * ttt::kSmallCells + s;
          const uint8_t mark = cells[flat];
          if (mark == ttt::kEmpty) continue;
          const int sr = s / 3;
          const int sc = s % 3;
          const int16_t sx = static_cast<int16_t>(bx + sc * subCell);
          const int16_t sy = static_cast<int16_t>(by + sr * subCell);
          drawMark(screen, static_cast<int16_t>(sx + subCell / 2), static_cast<int16_t>(sy + subCell / 2), subCell,
                   mark, false, bg);
          if (winLine == nullptr && flat == lastCell && subCell >= 36) {
            // Subtle frame inside the last played sub-cell.
            screen.target().stroke(fui::makeRect(static_cast<int16_t>(sx + 2), static_cast<int16_t>(sy + 2),
                                                 static_cast<int16_t>(subCell - 4), static_cast<int16_t>(subCell - 4)),
                                   fui::Paint::solid(fui::Color::Black), 2);
          }
        }
      }
    } else {
      // Claimed mini-board: large crisp X or O filling the entire mini-board.
      drawMark(screen, static_cast<int16_t>(bx + miniSize / 2), static_cast<int16_t>(by + miniSize / 2), miniSize, m,
               false, bg);
    }
  }

  // Heavy macro 3x3 dividers.
  const int16_t macroW = static_cast<int16_t>(subCell >= 36 ? 5 : 3);
  for (int i = 1; i < 3; ++i) {
    screen.target().fill(
        fui::makeRect(static_cast<int16_t>(box.left + i * miniSize - macroW / 2), box.top, macroW, gridSize),
        fui::Paint::solid(fui::Color::Black));
    screen.target().fill(
        fui::makeRect(box.left, static_cast<int16_t>(box.top + i * miniSize - macroW / 2), gridSize, macroW),
        fui::Paint::solid(fui::Color::Black));
  }

  // Extra inner accent border on a forced single active mini-board.
  if (highlightActive && activeBoard >= 0 && activeBoard < ttt::kMacroBoards && macro != nullptr &&
      macro[activeBoard] == ttt::kEmpty && subCell >= 36) {
    const int bRow = activeBoard / 3;
    const int bCol = activeBoard % 3;
    const int16_t bx = static_cast<int16_t>(box.left + bCol * miniSize);
    const int16_t by = static_cast<int16_t>(box.top + bRow * miniSize);
    screen.target().stroke(
        fui::makeRect(static_cast<int16_t>(bx + 3), static_cast<int16_t>(by + 3), static_cast<int16_t>(miniSize - 6),
                      static_cast<int16_t>(miniSize - 6)),
        fui::Paint::solid(fui::Color::Black), 3);
  }

  if (winLine != nullptr && winLine[0] >= 0 && winLine[2] >= 0) {
    const int r0 = winLine[0] / 3;
    const int c0 = winLine[0] % 3;
    const int r2 = winLine[2] / 3;
    const int c2 = winLine[2] % 3;
    const int16_t x0 = static_cast<int16_t>(box.left + c0 * miniSize + miniSize / 2);
    const int16_t y0 = static_cast<int16_t>(box.top + r0 * miniSize + miniSize / 2);
    const int16_t x1 = static_cast<int16_t>(box.left + c2 * miniSize + miniSize / 2);
    const int16_t y1 = static_cast<int16_t>(box.top + r2 * miniSize + miniSize / 2);
    const int16_t strikeW = static_cast<int16_t>(subCell >= 36 ? 9 : 5);
    drawBrushLine(screen, x0, y0, x1, y1, static_cast<int16_t>(strikeW + 4), fui::Paint::solid(fui::Color::White));
    drawBrushLine(screen, x0, y0, x1, y1, strikeW, fui::Paint::solid(fui::Color::Black));
  }
}

}  // namespace

BoardBox boardBox(const fui::DeviceContext& device) {
  // Choose the largest multiple of 9 that clears both horizontal margins and
  // leaves generous vertical room for the chrome, info strip, and capsule on
  // 480x800 (414px -> 46px/138px cells) and 552x768 EEGO A4 alike.
  const int16_t maxW = static_cast<int16_t>(device.width - (toybox::kMargin + toybox::kBoardFrame) * 2);
  const int16_t maxH = static_cast<int16_t>(device.height - toybox::kChromeHeight - toybox::kGutter * 2 -
                                            toybox::kBoardFrame * 2 - toybox::kMargin - toybox::kPillHeight - 56);
  const int16_t bound = maxW < maxH ? maxW : maxH;
  int16_t size = static_cast<int16_t>((bound / 9) * 9);
  if (size > 414) size = 414;
  if (size < 180) size = 180;

  BoardBox box;
  box.size = size;
  box.left = static_cast<int16_t>((device.width - size) / 2);
  box.top = static_cast<int16_t>(toybox::kChromeHeight + toybox::kGutter * 2 + toybox::kBoardFrame);
  return box;
}

int cellAt(const fui::DeviceContext& device, const ttt::Mode mode, const int x, const int y) {
  const BoardBox box = boardBox(device);
  if (x < box.left || x >= box.left + box.size || y < box.top || y >= box.top + box.size) return ttt::kNoCell;

  if (mode == ttt::Mode::Ultimate) {
    const int subCell = box.size / 9;
    const int col = (x - box.left) / subCell;
    const int row = (y - box.top) / subCell;
    if (col < 0 || col >= 9 || row < 0 || row >= 9) return ttt::kNoCell;
    const int bRow = row / 3;
    const int bCol = col / 3;
    const int sRow = row % 3;
    const int sCol = col % 3;
    return (bRow * 3 + bCol) * ttt::kSmallCells + (sRow * 3 + sCol);
  }

  const int cell = box.size / 3;
  const int col = (x - box.left) / cell;
  const int row = (y - box.top) / cell;
  if (col < 0 || col >= 3 || row < 0 || row >= 3) return ttt::kNoCell;
  return row * 3 + col;
}

int howToPages() { return 3; }

void buildMenu(toybox::Screen& screen, const MenuModel& model) {
  toyboxChrome(screen, "TIC-TAC-TOE", ttt::modeLabel(model.mode));

  char record[48];
  std::snprintf(record, sizeof(record), "%d PLAYED   %d WON", model.wins + model.losses + model.draws, model.wins);
  const fui::Rect line = screen.takeTop(26);
  fui::TextStyle small;
  small.font = toybox::kTileFont;
  small.align = fui::TextAlign::Left;
  screen.target().text(line, record, small);
  screen.target().fill(fui::makeRect(line.x, static_cast<int16_t>(line.bottom() + 6), line.width, toybox::kRule),
                       fui::Paint::solid(fui::Color::Black));

  // Keep row 0 strictly single-line (value instead of subtitle) so every row
  // above PLAY NEARBY stays exactly kRowHeight tall and iconAtRowRight lands
  // centered inside the PLAY NEARBY row.
  fui::ListItem rows[static_cast<int>(MenuRow::Count)] = {};
  rows[static_cast<int>(MenuRow::Play)].label = model.inProgress ? "RESUME" : "PLAY";
  rows[static_cast<int>(MenuRow::Play)].value =
      model.opponent == ttt::Opponent::Computer ? ttt::levelLabel(model.level) : "2 PLAYERS";
  rows[static_cast<int>(MenuRow::Play)].actionValue = static_cast<int16_t>(MenuRow::Play);

  rows[static_cast<int>(MenuRow::PlayNearby)].label = "PLAY NEARBY";
  rows[static_cast<int>(MenuRow::PlayNearby)].subtitle = model.nearbyName;
  rows[static_cast<int>(MenuRow::PlayNearby)].actionValue = static_cast<int16_t>(MenuRow::PlayNearby);

  rows[static_cast<int>(MenuRow::Settings)].label = "SETTINGS";
  rows[static_cast<int>(MenuRow::Settings)].value = ttt::modeLabel(model.mode);
  rows[static_cast<int>(MenuRow::Settings)].actionValue = static_cast<int16_t>(MenuRow::Settings);

  rows[static_cast<int>(MenuRow::HowTo)].label = "HOW TO PLAY";
  rows[static_cast<int>(MenuRow::HowTo)].actionValue = static_cast<int16_t>(MenuRow::HowTo);

  const int selected = model.selected < 0 ? 0 : model.selected;
  fui::ListProps list;
  list.items = rows;
  list.count = static_cast<uint16_t>(MenuRow::Count);
  list.selectedIndex = static_cast<int16_t>(selected);
  list.action = ActionMenuRow;
  const int count = static_cast<int>(MenuRow::Count);
  const int16_t listHeight =
      static_cast<int16_t>(count * toybox::kRowHeight + (count - 1) * toybox::kGutter / 2 + toybox::kGutter);
  const fui::Rect content = screen.contentRect();
  const fui::Rect listBand =
      fui::makeRect(content.x, static_cast<int16_t>(content.bottom() - listHeight), content.width, listHeight);
  screen.list(list, listHeight, fui::LayoutAnchor::Bottom);
  toybox::iconAtRowRight(screen, listBand, static_cast<int>(MenuRow::PlayNearby), 0, linkui::nearbyMark(),
                         selected == static_cast<int>(MenuRow::PlayNearby));

  // Center ornament: active board, last finished board, or clean preview.
  const int16_t areaTop = static_cast<int16_t>(line.bottom() + 6 + toybox::kRule);
  const int16_t room = static_cast<int16_t>(listBand.y - areaTop);
  constexpr int16_t kMiniFrame = 4;
  constexpr int16_t kCaptionH = 24;
  constexpr int16_t kGap = 12;
  int16_t miniSize = static_cast<int16_t>(((room - kMiniFrame * 2 - kGap - kCaptionH - 16) / 9) * 9);
  if (miniSize > 216) miniSize = 216;
  if (miniSize < 108) miniSize = 108;

  const int16_t blockH = static_cast<int16_t>(miniSize + kMiniFrame * 2 + kGap + kCaptionH);
  const int16_t top = static_cast<int16_t>(areaTop + (room > blockH ? (room - blockH) / 2 : 8) + kMiniFrame);
  const BoardBox mini{static_cast<int16_t>((screen.device().width - miniSize) / 2), top, miniSize};

  if (model.inProgress || model.hasHistory) {
    const int* markLine = model.inProgress ? nullptr : model.lastLine;
    if (model.boardMode == ttt::Mode::Ultimate) {
      drawUltimateBoard(screen, mini, model.boardCells, model.boardMacro, ttt::kAnyBoard, false, ttt::kNoCell, markLine,
                        kMiniFrame);
    } else {
      drawSmallBoard(screen, mini, model.boardCells, ttt::kNoCell, markLine, kMiniFrame);
    }
  } else {
    // Decorative starter preview showing the shape of the selected mode.
    uint8_t sampleCells[ttt::kUltimateCells] = {};
    if (model.mode == ttt::Mode::Ultimate) {
      uint8_t sampleMacro[ttt::kMacroBoards] = {};
      sampleMacro[4] = ttt::kX;
      sampleMacro[0] = ttt::kO;
      sampleCells[2 * 9 + 4] = ttt::kX;
      sampleCells[2 * 9 + 0] = ttt::kO;
      drawUltimateBoard(screen, mini, sampleCells, sampleMacro, 8, true, ttt::kNoCell, nullptr, kMiniFrame);
    } else {
      sampleCells[0] = ttt::kX;
      sampleCells[4] = ttt::kO;
      sampleCells[8] = ttt::kX;
      const int fade = model.mode == ttt::Mode::Bolt ? 0 : ttt::kNoCell;
      if (model.mode == ttt::Mode::Bolt) {
        sampleCells[2] = ttt::kX;
        sampleCells[6] = ttt::kO;
      }
      drawSmallBoard(screen, mini, sampleCells, fade, nullptr, kMiniFrame);
    }
  }

  const char* caption = ttt::modeSettingsLabel(model.mode);
  if (model.inProgress) {
    caption = "GAME IN PROGRESS";
  } else if (model.hasHistory) {
    if (model.lastOutcome == 0) {
      caption = "LAST GAME: YOU WON";
    } else if (model.lastOutcome == 1) {
      caption = "LAST GAME: THEY WON";
    } else if (model.lastOutcome == 3) {
      caption = "LAST GAME: X WON";
    } else if (model.lastOutcome == 4) {
      caption = "LAST GAME: O WON";
    } else if (model.lastLine != nullptr && model.lastLine[0] >= 0 && model.lastLine[0] < ttt::kSmallCells) {
      const uint8_t* grid = model.boardMode == ttt::Mode::Ultimate ? model.boardMacro : model.boardCells;
      const uint8_t winner = grid != nullptr ? grid[model.lastLine[0]] : ttt::kEmpty;
      caption = winner == ttt::kX ? "LAST GAME: X WON" : (winner == ttt::kO ? "LAST GAME: O WON" : "LAST GAME: A DRAW");
    } else {
      caption = "LAST GAME: A DRAW";
    }
  }
  fui::TextStyle cap;
  cap.font = toybox::kTileFont;
  cap.align = fui::TextAlign::Center;
  screen.target().text(
      fui::makeRect(content.x, static_cast<int16_t>(top + miniSize + kMiniFrame + kGap), content.width, kCaptionH),
      caption, cap);
}

void buildSettings(toybox::Screen& screen, const SettingsModel& model) {
  toyboxChrome(screen, "SETTINGS");

  const bool vsCpu = model.opponent == ttt::Opponent::Computer;

  fui::ListItem rows[static_cast<int>(SettingsRow::Count)] = {};
  rows[static_cast<int>(SettingsRow::Mode)].label = "MODE";
  rows[static_cast<int>(SettingsRow::Mode)].value = ttt::modeSettingsLabel(model.mode);
  rows[static_cast<int>(SettingsRow::Mode)].actionValue = static_cast<int16_t>(SettingsRow::Mode);

  rows[static_cast<int>(SettingsRow::Opponent)].label = "OPPONENT";
  rows[static_cast<int>(SettingsRow::Opponent)].value = vsCpu ? "COMPUTER" : "2 PLAYERS";
  rows[static_cast<int>(SettingsRow::Opponent)].actionValue = static_cast<int16_t>(SettingsRow::Opponent);

  rows[static_cast<int>(SettingsRow::Level)].label = "LEVEL";
  rows[static_cast<int>(SettingsRow::Level)].value = vsCpu ? ttt::levelLabel(model.level) : "--";
  rows[static_cast<int>(SettingsRow::Level)].enabled = vsCpu;
  rows[static_cast<int>(SettingsRow::Level)].actionValue = static_cast<int16_t>(SettingsRow::Level);

  rows[static_cast<int>(SettingsRow::PlayAs)].label = "YOU PLAY";
  rows[static_cast<int>(SettingsRow::PlayAs)].value = !vsCpu ? "--" : (model.playAs == ttt::kX ? "X (FIRST)" : "O");
  rows[static_cast<int>(SettingsRow::PlayAs)].enabled = vsCpu;
  rows[static_cast<int>(SettingsRow::PlayAs)].actionValue = static_cast<int16_t>(SettingsRow::PlayAs);

  fui::ButtonProps done;
  done.label = "DONE";
  done.action = ActionDone;
  screen.button(done, screen.takeBottom(toybox::kPillHeight, toybox::kGutter));

  if (model.inProgress) {
    fui::ButtonProps fresh;
    fresh.label = "START NEW GAME";
    fresh.action = ActionNewGame;
    screen.button(fresh, screen.takeBottom(toybox::kPillHeight, toybox::kGutter));
  }

  const int count = static_cast<int>(SettingsRow::Count);
  fui::ListProps list;
  list.items = rows;
  list.count = static_cast<uint16_t>(count);
  list.selectedIndex = static_cast<int16_t>(model.selected < 0 ? 0 : model.selected);
  list.action = ActionSettingsRow;
  const int16_t listHeight =
      static_cast<int16_t>(count * toybox::kRowHeight + (count - 1) * toybox::kGutter / 2 + toybox::kGutter);
  screen.list(list, listHeight, fui::LayoutAnchor::Top);

  // Short one-line description of the selected mode below the list.
  const char* desc = "CLASSIC 3X3. THREE IN A ROW WINS.";
  if (model.mode == ttt::Mode::Bolt) desc = "MAX 3 MARKS EACH. 4TH REMOVES YOUR OLDEST.";
  if (model.mode == ttt::Mode::Ultimate) desc = "YOUR CELL PICKS THEIR BOARD. WIN 3 BOARDS.";
  fui::TextStyle note;
  note.font = toybox::kTileFont;
  note.align = fui::TextAlign::Center;
  const fui::Rect noteRect = screen.takeTop(32, toybox::kGutter * 2);
  screen.target().text(noteRect, desc, note);
}

void buildHowTo(toybox::Screen& screen, const HowToModel& model) {
  const int page = model.page < 0 ? 0 : (model.page >= howToPages() ? howToPages() - 1 : model.page);
  char counter[32];
  std::snprintf(counter, sizeof(counter), "%d / %d", page + 1, howToPages());
  toyboxChrome(screen, "HOW TO PLAY", counter);

  fui::ButtonProps next;
  next.label = page + 1 < howToPages() ? "NEXT" : "DONE";
  next.action = ActionHowToNext;
  screen.button(next, screen.takeBottom(toybox::kPillHeight, toybox::kGutter));

  const fui::Rect area = screen.body();
  const int16_t diagramSize = 270;
  const BoardBox diagram{static_cast<int16_t>((screen.device().width - diagramSize) / 2),
                         static_cast<int16_t>(area.y + 12), diagramSize};

  const char* heading = "CLASSIC (3X3)";
  const char* line1 = "TAP ANY EMPTY SQUARE TO PLACE YOUR MARK.";
  const char* line2 = "FIRST TO THREE IN A ROW WINS THE GAME.";

  if (page == 0) {
    const uint8_t cells[ttt::kSmallCells] = {ttt::kX, ttt::kO, ttt::kEmpty, ttt::kEmpty, ttt::kX,
                                             ttt::kO, ttt::kEmpty, ttt::kEmpty, ttt::kX};
    const int win[3] = {0, 4, 8};
    drawSmallBoard(screen, diagram, cells, ttt::kNoCell, win, 6);
  } else if (page == 1) {
    heading = "BOLT (3-PIECE)";
    line1 = "EACH PLAYER KEEPS AT MOST 3 MARKS ON BOARD.";
    line2 = "YOUR 4TH MOVE REMOVES THE FADED OLDEST MARK.";
    const uint8_t cells[ttt::kSmallCells] = {ttt::kX, ttt::kO, ttt::kX, ttt::kEmpty, ttt::kO,
                                             ttt::kEmpty, ttt::kX, ttt::kO, ttt::kEmpty};
    drawSmallBoard(screen, diagram, cells, 0, nullptr, 6);
  } else {
    heading = "ULTIMATE (9X9)";
    line1 = "YOUR CELL SENDS THEM TO THAT MINI-BOARD.";
    line2 = "WIN 3 MINI-BOARDS IN A ROW TO WIN THE MATCH.";
    uint8_t cells[ttt::kUltimateCells] = {};
    uint8_t macro[ttt::kMacroBoards] = {};
    macro[0] = ttt::kX;
    macro[4] = ttt::kO;
    cells[1 * 9 + 8] = ttt::kX;
    cells[8 * 9 + 4] = ttt::kO;
    drawUltimateBoard(screen, diagram, cells, macro, 8, true, 1 * 9 + 8, nullptr, 6);
  }

  fui::TextStyle titleStyle;
  titleStyle.font = toybox::kUiFont;
  titleStyle.align = fui::TextAlign::Center;
  const int16_t textTop = static_cast<int16_t>(diagram.top + diagramSize + 28);
  screen.target().text(fui::makeRect(area.x, textTop, area.width, 32), heading, titleStyle);

  fui::TextStyle bodyStyle;
  bodyStyle.font = toybox::kTileFont;
  bodyStyle.align = fui::TextAlign::Center;
  screen.target().text(fui::makeRect(area.x, static_cast<int16_t>(textTop + 42), area.width, 26), line1, bodyStyle);
  screen.target().text(fui::makeRect(area.x, static_cast<int16_t>(textTop + 72), area.width, 26), line2, bodyStyle);
}

void buildBoard(toybox::Screen& screen, const BoardModel& model) {
  fui::HeaderProps header;
  header.title = "TIC-TAC-TOE";
  header.rightLabel = ttt::modeLabel(model.game.mode);
  header.subtitleText = fui::TextStyle{};
  header.subtitleText.font = toybox::kUiFont;
  header.subtitleText.color = fui::Color::White;
  header.subtitleText.align = fui::TextAlign::Right;
  header.borderEdges = fui::EdgesNone;
  toybox::absoluteChrome(screen);
  toybox::headerBand(screen, header);
  screen.insetContent(fui::Insets{toybox::kGutter * 2, toybox::kMargin, toybox::kMargin, toybox::kMargin});

  char statusLabel[32];
  if (model.thinking) {
    std::snprintf(statusLabel, sizeof(statusLabel), "THINKING...");
  } else if (model.sharedDevice) {
    std::snprintf(statusLabel, sizeof(statusLabel), "%s TO MOVE", model.game.turn == ttt::kX ? "X" : "O");
  } else if (model.yourTurn) {
    std::snprintf(statusLabel, sizeof(statusLabel), "YOUR MOVE (%s)", model.seat == ttt::kX ? "X" : "O");
  } else {
    std::snprintf(statusLabel, sizeof(statusLabel), "THEIR MOVE");
  }

  fui::ButtonProps status;
  status.label = statusLabel;
  status.action = fui::NO_ACTION;
  status.borderEdges = fui::EdgesNone;
  const fui::Rect capsule = screen.takeBottom(toybox::kPillHeight, toybox::kGutter);
  screen.button(
      status, model.opponentName != nullptr ? linkui::withOpponentFace(screen, capsule, model.opponentName) : capsule);

  // Context strip above the capsule.
  const fui::Rect infoRect = screen.takeBottom(28, toybox::kGutter);
  const char* infoText = nullptr;
  if (model.game.mode == ttt::Mode::Bolt && ttt::fadingCell(model.game, model.game.turn) != ttt::kNoCell) {
    infoText = "FADED MARK MOVES ON NEXT PLAY";
  } else if (model.game.mode == ttt::Mode::Ultimate) {
    infoText = model.game.activeBoard == ttt::kAnyBoard ? "PLAY IN ANY OPEN BOARD" : "PLAY IN THE WHITE BOARD";
  } else if (!model.sharedDevice) {
    infoText = model.seat == ttt::kX ? "YOU ARE X (FIRST)" : "YOU ARE O (SECOND)";
  } else {
    infoText = "2 PLAYERS  -  PASS & PLAY";
  }
  fui::TextStyle infoStyle;
  infoStyle.font = toybox::kTileFont;
  infoStyle.align = fui::TextAlign::Center;
  screen.target().text(infoRect, infoText, infoStyle);

  const BoardBox box = boardBox(screen.device());
  if (model.game.mode == ttt::Mode::Ultimate) {
    drawUltimateBoard(screen, box, model.game.cells, model.game.macro, model.game.activeBoard, true,
                      model.game.lastCell, nullptr, toybox::kBoardFrame);
  } else {
    const int fading = ttt::fadingCell(model.game, model.game.turn);
    drawSmallBoard(screen, box, model.game.cells, fading, nullptr, toybox::kBoardFrame);
  }
}

void buildResult(toybox::Screen& screen, const ResultModel& model) {
  const bool won = (model.seat == ttt::kX && model.game.outcome == ttt::Outcome::XWins) ||
                   (model.seat == ttt::kO && model.game.outcome == ttt::Outcome::OWins);

  char headline[40];
  if (model.game.outcome == ttt::Outcome::Draw) {
    std::snprintf(headline, sizeof(headline), "A DRAW");
  } else if (model.sharedDevice) {
    std::snprintf(headline, sizeof(headline), "%s WINS", model.game.outcome == ttt::Outcome::XWins ? "X" : "O");
  } else if (!won && model.opponentName != nullptr) {
    std::snprintf(headline, sizeof(headline), "%s WINS", model.opponentName);
  } else {
    std::snprintf(headline, sizeof(headline), "%s", won ? "YOU WIN" : "THEY WIN");
  }

  fui::HeaderProps header;
  header.title = headline;
  header.rightLabel = ttt::modeLabel(model.game.mode);
  header.subtitleText = fui::TextStyle{};
  header.subtitleText.font = toybox::kUiFont;
  header.subtitleText.color = fui::Color::White;
  header.subtitleText.align = fui::TextAlign::Right;
  header.borderEdges = fui::EdgesNone;
  toybox::absoluteChrome(screen);
  toybox::headerBand(screen, header);
  screen.insetContent(fui::Insets{toybox::kGutter, toybox::kMargin, toybox::kMargin, toybox::kMargin});

  fui::ButtonProps done;
  done.label = "DONE";
  done.action = ActionDone;
  screen.button(done, screen.takeBottom(toybox::kPillHeight, toybox::kGutter));

  fui::ButtonProps again;
  again.label = "PLAY AGAIN";
  again.action = ActionAgain;
  screen.button(again, screen.takeBottom(toybox::kPillHeight, toybox::kGutter));

  const fui::Rect area = screen.body();
  const BoardBox base = boardBox(screen.device());
  int16_t size = base.size;
  const int16_t maxH = static_cast<int16_t>(area.height - toybox::kBoardFrame * 2 - 8);
  if (size > maxH) size = static_cast<int16_t>((maxH / 9) * 9);
  if (size < 180) size = 180;

  const int16_t slack = static_cast<int16_t>(area.height - size - toybox::kBoardFrame * 2);
  const BoardBox centered{static_cast<int16_t>((screen.device().width - size) / 2),
                          static_cast<int16_t>(area.y + (slack > 0 ? slack / 2 : 0) + toybox::kBoardFrame), size};

  const int* winLine = model.game.outcome == ttt::Outcome::Draw ? nullptr : model.line;
  if (model.game.mode == ttt::Mode::Ultimate) {
    drawUltimateBoard(screen, centered, model.game.cells, model.game.macro, ttt::kAnyBoard, false, ttt::kNoCell,
                      winLine, toybox::kBoardFrame);
  } else {
    drawSmallBoard(screen, centered, model.game.cells, ttt::kNoCell, winLine, toybox::kBoardFrame);
  }
}

}  // namespace tttui
