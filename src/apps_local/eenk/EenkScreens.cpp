#include "EenkScreens.h"

#include <FreeInkUIIcon.h>

#include <algorithm>
#include <cstdio>

#include "../ui/ToyboxFormat.h"
#include "../ui/ToyboxIcons.h"

namespace eenkui {

namespace {

constexpr int16_t kPageBarHeight = 36;
constexpr int16_t kPageBarGap = 8;
constexpr int16_t kLibrarySideMargin = 16;
constexpr int16_t kLibraryTopGap = 8;
constexpr int16_t kLibraryBottomMargin = 10;

int16_t pageBarSpace(const bool hasPages) { return hasPages ? static_cast<int16_t>(kPageBarHeight + kPageBarGap) : 0; }

int16_t effectiveRowGap(const fui::ThemeTokens& tokens) {
  return tokens.listTouchRowGap > tokens.listRowGap ? tokens.listTouchRowGap : tokens.listRowGap;
}

fui::SheetProps makeBottomSheetProps(const fui::ThemeTokens& tokens) {
  fui::SheetProps props;
  props.anchor = fui::SheetEdge::Bottom;
  props.dismissAction = ActionDismissDrawer;
  props.grabberMargin = tokens.spaceLg;
  props.grabberInset = static_cast<int16_t>(tokens.spaceLg + tokens.spaceMd);
  props.radius = fui::RADIUS_INHERIT;
  return props;
}

int16_t sheetGrabberBand(const fui::SheetProps& props) {
  return static_cast<int16_t>(props.grabberMargin + props.grabberHeight + props.grabberInset);
}

int16_t clampSheetHeight(const fui::DeviceContext& device, const int16_t wanted) {
  const fui::Rect safe = device.safeRect();
  // Keep at least 18% of the live story visible above the drawer so tap-to-dismiss
  // always has an obvious target.
  const int16_t maxH = static_cast<int16_t>((safe.height * 78) / 100);
  return wanted > maxH ? maxH : wanted;
}

void drawUiHeader(toybox::Screen& screen, const char* title, const char* rightLabel = nullptr) {
  constexpr int16_t kLogoSize = 32;
  constexpr int16_t kLogoGap = 8;
  const auto& tokens = screen.theme();

  fui::HeaderLayout layout;
  fui::HeaderProps props;
  props.title = title;
  props.rightLabel = rightLabel;
  props.borderEdges = fui::EdgeBottom;
  props.leftReserve = static_cast<int16_t>(kLogoSize + kLogoGap);
  props.layoutOut = &layout;
  if (rightLabel != nullptr) {
    props.subtitleText = tokens.smallText;
    props.subtitleText.align = fui::TextAlign::Right;
  }
  screen.header(props);

  int16_t iconX = static_cast<int16_t>(layout.title.x - kLogoSize - kLogoGap);
  if (tokens.headerTitleAlign == fui::TextAlign::Center && title != nullptr) {
    const int16_t tw = screen.target().measureText(tokens.titleText.font, title, tokens.titleText).width;
    iconX = static_cast<int16_t>(layout.title.x + (layout.title.width - tw) / 2 - kLogoSize - kLogoGap);
  }
  const int16_t iconY = static_cast<int16_t>(layout.title.y + (layout.title.height - kLogoSize) / 2);
  screen.target().bitmap(fui::makeRect(iconX, iconY, kLogoSize, kLogoSize), fui::bitmapFromIcon(icon_eenk_32),
                         fui::BitmapMode::Center, fui::Paint::solid(fui::Color::Black));
}

void drawDrawerTitle(toybox::Screen& screen, const char* title, const char* rightLabel = nullptr) {
  const auto& tokens = screen.theme();
  const int16_t titleH = screen.target().lineHeight(tokens.titleText.font);
  const fui::Rect band =
      screen.takeTop(titleH, tokens.spaceMd).inset(fui::Insets{0, tokens.spaceLg, 0, tokens.spaceLg});

  fui::TextStyle titleStyle = tokens.titleText;
  titleStyle.bold = true;
  titleStyle.align = fui::TextAlign::Left;
  titleStyle.maxLines = 1;

  if (rightLabel != nullptr && rightLabel[0] != '\0') {
    fui::TextStyle rightStyle = tokens.smallText;
    rightStyle.align = fui::TextAlign::Right;
    rightStyle.maxLines = 1;
    const int16_t rightW =
        static_cast<int16_t>(screen.target().measureText(rightStyle.font, rightLabel, rightStyle).width + 8);
    const int16_t titleW = band.width > rightW + 8 ? static_cast<int16_t>(band.width - rightW - 8) : band.width;
    screen.target().text(fui::makeRect(band.x, band.y, titleW, band.height), title, titleStyle);
    screen.target().text(band, rightLabel, rightStyle);
  } else {
    screen.target().text(band, title, titleStyle);
  }
}

void drawCenteredMessageBlock(toybox::Screen& screen, const char* headlineText, const char* messageText,
                              const char* actionLabel, const fui::ActionId action, const char* footerLine1 = nullptr,
                              const char* footerLine2 = nullptr) {
  const auto& tokens = screen.theme();
  const fui::Rect body = screen.body();

  fui::TextStyle headline = tokens.titleText;
  headline.bold = true;
  headline.align = fui::TextAlign::Center;
  headline.maxLines = 2;
  const int16_t headlineH = fui::measureWrappedText(screen.target(), headlineText, headline, body.width).height;

  fui::TextStyle message = tokens.bodyText;
  message.align = fui::TextAlign::Center;
  message.maxLines = 4;
  const bool hasMessage = messageText != nullptr && messageText[0] != '\0';
  const int16_t messageH =
      hasMessage ? fui::measureWrappedText(screen.target(), messageText, message, body.width).height : 0;
  const int16_t msgGap = hasMessage ? tokens.spaceMd : 0;

  fui::TextStyle footerStyle = tokens.smallText;
  footerStyle.align = fui::TextAlign::Center;
  footerStyle.maxLines = 2;
  const bool hasFooter1 = footerLine1 != nullptr && footerLine1[0] != '\0';
  const bool hasFooter2 = footerLine2 != nullptr && footerLine2[0] != '\0';
  const int16_t footer1H =
      hasFooter1 ? fui::measureWrappedText(screen.target(), footerLine1, footerStyle, body.width).height : 0;
  const int16_t footer2H =
      hasFooter2 ? fui::measureWrappedText(screen.target(), footerLine2, footerStyle, body.width).height : 0;
  const int16_t footerGap = (hasFooter1 || hasFooter2) ? static_cast<int16_t>(tokens.spaceLg * 2) : 0;
  const int16_t footerMidGap = (hasFooter1 && hasFooter2) ? static_cast<int16_t>(tokens.spaceSm / 2) : 0;
  const int16_t footerSpace = static_cast<int16_t>(footerGap + footer1H + footerMidGap + footer2H);

  const bool hasAction = actionLabel != nullptr && action != fui::NO_ACTION;
  const int16_t btnH = tokens.rowHeight > 48 ? tokens.rowHeight : static_cast<int16_t>(48);
  const int16_t actionSpace = hasAction ? static_cast<int16_t>(btnH + tokens.spaceLg * 2) : 0;

  const int16_t totalH = static_cast<int16_t>(headlineH + msgGap + messageH + footerSpace + actionSpace);
  int16_t y = static_cast<int16_t>(body.y + (body.height - totalH) / 2);
  if (y < body.y) y = body.y;

  screen.target().text(fui::makeRect(body.x, y, body.width, headlineH), headlineText, headline);
  y = static_cast<int16_t>(y + headlineH);

  if (hasMessage) {
    y = static_cast<int16_t>(y + msgGap);
    screen.target().text(fui::makeRect(body.x, y, body.width, messageH), messageText, message);
    y = static_cast<int16_t>(y + messageH);
  }

  if (hasFooter1 || hasFooter2) {
    y = static_cast<int16_t>(y + footerGap);
    if (hasFooter1) {
      screen.target().text(fui::makeRect(body.x, y, body.width, footer1H), footerLine1, footerStyle);
      y = static_cast<int16_t>(y + footer1H);
    }
    if (hasFooter2) {
      y = static_cast<int16_t>(y + footerMidGap);
      screen.target().text(fui::makeRect(body.x, y, body.width, footer2H), footerLine2, footerStyle);
      y = static_cast<int16_t>(y + footer2H);
    }
  }

  if (hasAction) {
    y = static_cast<int16_t>(y + tokens.spaceLg * 2);
    fui::ButtonProps btn;
    btn.label = actionLabel;
    btn.action = action;
    btn.styles = tokens.button;
    btn.radius = tokens.controlRadius;
    const int16_t btnW = static_cast<int16_t>(body.width * 2 / 3);
    const int16_t btnX = static_cast<int16_t>(body.x + (body.width - btnW) / 2);
    screen.button(btn, fui::makeRect(btnX, y, btnW, btnH));
  }
}

void drawPageMarks(toybox::Screen& screen, const int page, const int pageCount) {
  if (pageCount <= 1) return;

  const auto& tokens = screen.theme();
  const fui::Rect bar = screen.takeBottom(kPageBarHeight, kPageBarGap);
  constexpr int16_t kPitch = 44;
  const int16_t pitch = kPitch * pageCount <= bar.width ? kPitch : static_cast<int16_t>(bar.width / pageCount);
  const int16_t clusterX = static_cast<int16_t>(bar.x + (bar.width - pitch * pageCount) / 2);

  fui::StyleSet invisible;
  invisible.explicitlySet = true;

  constexpr int16_t kInset = 2;
  const int16_t cellH = static_cast<int16_t>(bar.height - 2 * kInset);
  const uint8_t radius = tokens.controlRadius;

  for (int p = 0; p < pageCount; ++p) {
    const fui::Rect target =
        fui::makeRect(static_cast<int16_t>(clusterX + p * pitch), bar.y, pitch, static_cast<int16_t>(bar.height));
    fui::ButtonProps jump;
    jump.action = ActionGoToPage;
    jump.value = static_cast<int16_t>(p);
    jump.styles = invisible;
    jump.minTouchSize = 0;
    screen.button(jump, target);

    const fui::Rect cell =
        fui::makeRect(static_cast<int16_t>(target.x + kInset), static_cast<int16_t>(target.y + kInset),
                      static_cast<int16_t>(pitch - 2 * kInset), cellH);
    const bool here = (p == page);
    if (here) {
      screen.target().fill(cell, fui::Paint::solid(fui::Color::Black), radius);
    } else {
      screen.target().stroke(cell, fui::Paint::solid(fui::Color::Black), 1, radius);
    }

    char number[toybox::kIntTextChars];
    std::snprintf(number, sizeof(number), "%d", p + 1);
    fui::TextStyle style = tokens.smallText;
    style.align = fui::TextAlign::Center;
    style.color = here ? fui::Color::White : fui::Color::Black;
    screen.target().text(cell, number, style);
  }
}

fui::ListProps makeDrawerListProps(const fui::ThemeTokens& tokens, const fui::ActionId action) {
  fui::ListProps list;
  list.selectedIndex = -1;
  list.topIndex = 0;
  list.action = action;
  list.rowHeight = tokens.rowHeight;
  list.rowGap = effectiveRowGap(tokens);
  list.labelText = tokens.bodyText;
  list.labelText.maxLines = 1;
  list.valueText = tokens.bodyText;
  list.valueText.bold = true;
  list.valueText.maxLines = 1;
  list.sidePadding = tokens.listSidePadding;
  list.rowInset = tokens.spaceLg;
  return list;
}

int16_t drawerListHeight(const fui::ThemeTokens& tokens, const int rowCount) {
  if (rowCount <= 0) return 0;
  const int16_t rowGap = effectiveRowGap(tokens);
  return static_cast<int16_t>(rowCount * tokens.rowHeight + (rowCount - 1) * rowGap);
}

}  // namespace

int16_t libraryRowHeight(const fui::DrawTarget& target, const fui::ThemeTokens& tokens) {
  (void)target;
  (void)tokens;
  return kLibraryCardHeight;
}

fui::Rect libraryListBand(const fui::DeviceContext& device, const fui::ThemeTokens& tokens, const bool hasPages) {
  const fui::Rect afterHeader = device.safeRect().inset(fui::Insets{tokens.headerHeight, 0, 0, 0});
  return afterHeader.inset(fui::Insets{kLibraryTopGap, kLibrarySideMargin,
                                       static_cast<int16_t>(kLibraryBottomMargin + pageBarSpace(hasPages)),
                                       kLibrarySideMargin});
}

LibraryPaging libraryPagingFor(const fui::DeviceContext& device, const fui::DrawTarget& target,
                               const fui::ThemeTokens& tokens, const int totalStories) {
  const int16_t rowH = libraryRowHeight(target, tokens);
  const int whole = fui::listVisibleRows(libraryListBand(device, tokens, false), rowH, kLibraryCardGap);
  if (totalStories <= whole) {
    return LibraryPaging{whole > 0 ? whole : 1, 1};
  }
  const int paged = fui::listVisibleRows(libraryListBand(device, tokens, true), rowH, kLibraryCardGap);
  if (paged <= 0) {
    return LibraryPaging{1, totalStories};
  }
  return LibraryPaging{paged, (totalStories + paged - 1) / paged};
}

void buildLibrary(toybox::Screen& screen, const LibraryModel& model) {
  char pageBuf[toybox::kIntTextChars * 2 + 1] = {};
  const char* rightLabel = nullptr;
  if (model.pageCount > 1) {
    std::snprintf(pageBuf, sizeof(pageBuf), "%d/%d", model.page + 1, model.pageCount);
    rightLabel = pageBuf;
  }

  drawUiHeader(screen, model.title, rightLabel);
  screen.insetContent(fui::Insets{kLibraryTopGap, kLibrarySideMargin, kLibraryBottomMargin, kLibrarySideMargin});

  drawPageMarks(screen, model.page, model.pageCount);

  if (model.count <= 0 || model.items == nullptr) {
    drawCenteredMessageBlock(
        screen, "No stories", "Copy stories to /stories on the SD card or via eenk's Device Manager.", nullptr,
        fui::NO_ACTION, "eenk is an interactive fiction reader.", "Learn more at t0mg.github.io/eenk");
    return;
  }

  const auto& tokens = screen.theme();
  const fui::Rect body = screen.body();
  fui::StyleSet invisible;
  invisible.explicitlySet = true;

  fui::TextStyle titleStyle = tokens.bodyText;
  titleStyle.bold = true;
  titleStyle.align = fui::TextAlign::Left;
  titleStyle.color = fui::Color::Black;
  titleStyle.maxLines = 3;

  fui::TextStyle authorStyle = tokens.smallText;
  authorStyle.align = fui::TextAlign::Left;
  authorStyle.color = fui::Color::Black;
  authorStyle.maxLines = 1;

  for (int i = 0; i < model.count; ++i) {
    const int16_t y = static_cast<int16_t>(body.y + i * (kLibraryCardHeight + kLibraryCardGap));
    if (y + kLibraryCardHeight > body.bottom()) {
      if (model.outThumbRects != nullptr) {
        model.outThumbRects[i] = fui::Rect{0, 0, 0, 0};
      }
      continue;
    }

    const LibraryItem& item = model.items[i];
    const fui::Rect card = fui::makeRect(body.x, y, body.width, kLibraryCardHeight);

    fui::ButtonProps hit;
    hit.action = ActionOpenStory;
    hit.value = item.storyIndex;
    hit.styles = invisible;
    hit.minTouchSize = 0;
    screen.button(hit, card);

    screen.target().stroke(card, fui::Paint::solid(fui::Color::Black), 1, 0);

    int16_t textX = static_cast<int16_t>(card.x + 16);
    int16_t textW = static_cast<int16_t>(card.width - 32);

    if (item.hasThumb) {
      const fui::Rect thumb = fui::makeRect(static_cast<int16_t>(card.x + 1), static_cast<int16_t>(card.y + 1),
                                            kLibraryThumbSize, kLibraryThumbSize);
      if (model.outThumbRects != nullptr) {
        model.outThumbRects[i] = thumb;
      }
      screen.target().fill(fui::makeRect(static_cast<int16_t>(thumb.x + kLibraryThumbSize), card.y, 1, card.height),
                           fui::Paint::solid(fui::Color::Black), 0);
      textX = static_cast<int16_t>(thumb.x + kLibraryThumbSize + 14);
      textW = static_cast<int16_t>(card.right() - textX - 12);
    } else if (model.outThumbRects != nullptr) {
      model.outThumbRects[i] = fui::Rect{0, 0, 0, 0};
    }

    const char* title = item.title != nullptr ? item.title : "";
    const bool hasAuthor = item.author != nullptr && item.author[0] != '\0';
    const int16_t titleH = fui::measureWrappedText(screen.target(), title, titleStyle, textW).height;
    const int16_t authorGap = hasAuthor ? 6 : 0;
    const int16_t authorH = hasAuthor ? screen.target().lineHeight(authorStyle.font) : 0;
    const int16_t totalTextH = static_cast<int16_t>(titleH + authorGap + authorH);

    int16_t textY = static_cast<int16_t>(card.y + (card.height - totalTextH) / 2);
    if (textY < card.y + 8) textY = static_cast<int16_t>(card.y + 8);

    screen.target().text(fui::makeRect(textX, textY, textW, titleH), title, titleStyle);
    if (hasAuthor) {
      const int16_t ay = static_cast<int16_t>(textY + titleH + authorGap);
      if (ay + authorH <= card.bottom() - 4) {
        screen.target().text(fui::makeRect(textX, ay, textW, authorH), item.author, authorStyle);
      }
    }
  }
}

void buildStoryMenu(toybox::Screen& screen, const StoryMenuModel& model) {
  const auto& tokens = screen.theme();

  fui::ListItem items[4];
  int count = 0;
  auto pushRow = [&](const char* label, StoryMenuRow rowId) {
    fui::ListItem item;
    item.label = label;
    item.actionValue = static_cast<int16_t>(rowId);
    items[count++] = item;
  };
  if (model.checkpointCount == 1) {
    pushRow("Rewind to last checkpoint", MenuRowRewindLast);
  } else if (model.checkpointCount > 1) {
    pushRow("Rewind to...", MenuRowRewindList);
  }
  pushRow("Settings", MenuRowSettings);
  pushRow("Restart Story", MenuRowRestart);
  pushRow("Story Library", MenuRowLibrary);

  const fui::SheetProps sheetProps = makeBottomSheetProps(tokens);
  const int16_t titleH = screen.target().lineHeight(tokens.titleText.font);
  const int16_t wantedH = static_cast<int16_t>(sheetGrabberBand(sheetProps) + titleH + tokens.spaceMd +
                                               drawerListHeight(tokens, count) + tokens.spaceLg);
  screen.sheet(sheetProps, clampSheetHeight(screen.frame().device(), wantedH));
  drawDrawerTitle(screen, model.storyTitle);

  fui::ListProps list = makeDrawerListProps(tokens, ActionStoryMenu);
  list.items = items;
  list.count = static_cast<uint16_t>(count);
  screen.list(list);
}

void buildSettings(toybox::Screen& screen, const SettingsModel& model) {
  const auto& tokens = screen.theme();

  fui::ListItem items[3];
  items[0].label = "Font Size";
  items[0].value = model.fontSizeValue;
  items[0].actionValue = SettingFontSize;

  items[1].label = "Margins";
  items[1].value = model.marginsValue;
  items[1].actionValue = SettingMargins;

  items[2].label = "Story Font";
  items[2].value = model.storyFontValue;
  items[2].actionValue = SettingOverrideFont;

  const fui::SheetProps sheetProps = makeBottomSheetProps(tokens);
  const int16_t titleH = screen.target().lineHeight(tokens.titleText.font);
  const int16_t wantedH = static_cast<int16_t>(sheetGrabberBand(sheetProps) + titleH + tokens.spaceMd +
                                               drawerListHeight(tokens, 3) + tokens.spaceLg);
  screen.sheet(sheetProps, clampSheetHeight(screen.frame().device(), wantedH));
  drawDrawerTitle(screen, model.title);

  fui::ListProps list = makeDrawerListProps(tokens, ActionToggleSetting);
  list.items = items;
  list.count = 3;
  screen.list(list);
}

int checkpointsVisibleRowsFor(const fui::DeviceContext& device, const fui::DrawTarget& target,
                              const fui::ThemeTokens& tokens) {
  const fui::SheetProps sheetProps = makeBottomSheetProps(tokens);
  const int16_t titleH = target.lineHeight(tokens.titleText.font);
  const int16_t maxSheetH = static_cast<int16_t>((device.safeRect().height * 66) / 100);
  const int16_t chromeH = static_cast<int16_t>(sheetGrabberBand(sheetProps) + titleH + tokens.spaceMd + tokens.spaceLg);
  const int16_t avail = maxSheetH > chromeH ? static_cast<int16_t>(maxSheetH - chromeH) : 0;
  const int rows = fui::listVisibleRows(fui::makeRect(0, 0, device.safeRect().width, avail), tokens.rowHeight,
                                        effectiveRowGap(tokens));
  return rows > 0 ? rows : 1;
}

int16_t checkpointsSheetHeight(const fui::DeviceContext& device, const fui::DrawTarget& target,
                               const fui::ThemeTokens& tokens, const int totalCheckpoints) {
  const fui::SheetProps sheetProps = makeBottomSheetProps(tokens);
  const int16_t titleH = target.lineHeight(tokens.titleText.font);
  const int visibleRows = checkpointsVisibleRowsFor(device, target, tokens);
  const int shownRows = std::min(std::max(1, totalCheckpoints), visibleRows);
  const int16_t wantedH = static_cast<int16_t>(sheetGrabberBand(sheetProps) + titleH + tokens.spaceMd +
                                               drawerListHeight(tokens, shownRows) + tokens.spaceLg);
  return clampSheetHeight(device, wantedH);
}

void buildCheckpoints(toybox::Screen& screen, const CheckpointsModel& model) {
  const auto& tokens = screen.theme();
  const int visibleRows = checkpointsVisibleRowsFor(screen.frame().device(), screen.target(), tokens);
  const int total = std::max(0, model.count);
  const int maxTop = std::max(0, total - visibleRows);
  const int top = std::clamp(model.topIndex, 0, maxTop);
  const int totalPages = (total > visibleRows && visibleRows > 0) ? (total + visibleRows - 1) / visibleRows : 1;

  char pageBuf[toybox::kIntTextChars * 2 + 1] = {};
  const char* rightLabel = nullptr;
  if (totalPages > 1) {
    const int page = std::min(totalPages, (top + visibleRows - 1) / visibleRows + 1);
    std::snprintf(pageBuf, sizeof(pageBuf), "%d/%d", page, totalPages);
    rightLabel = pageBuf;
  }

  const fui::SheetProps sheetProps = makeBottomSheetProps(tokens);
  const int16_t sheetH = checkpointsSheetHeight(screen.frame().device(), screen.target(), tokens, total);
  screen.sheet(sheetProps, sheetH);
  drawDrawerTitle(screen, model.title, rightLabel);

  if (total <= 0 || model.items == nullptr) {
    fui::TextStyle msg = tokens.bodyText;
    msg.align = fui::TextAlign::Center;
    const fui::Rect band = screen.body().inset(fui::Insets{0, tokens.spaceLg, 0, tokens.spaceLg});
    screen.target().text(band, "No checkpoints saved yet.", msg);
    return;
  }

  // Reserve a bottom spaceLg matching sheet sizing so the list band height holds
  // exactly `visibleRows` rows and Screen::list() draws the native right-edge
  // vertical scrollbar when `total > visibleRows`.
  screen.insetContent(fui::Insets{0, 0, tokens.spaceLg, 0});
  fui::ListProps list = makeDrawerListProps(tokens, ActionRewindCheckpoint);
  list.items = model.items;
  list.count = static_cast<uint16_t>(total);
  list.topIndex = static_cast<uint16_t>(top);
  list.scrollIndicator = true;
  screen.list(list);
}

void buildConfirmDrawer(toybox::Screen& screen, const ConfirmModel& model) {
  const auto& tokens = screen.theme();
  const fui::SheetProps sheetProps = makeBottomSheetProps(tokens);
  const int16_t titleH = screen.target().lineHeight(tokens.titleText.font);

  const int16_t contentW = static_cast<int16_t>(screen.frame().safeRect().width - 2 * tokens.spaceLg);
  fui::TextStyle msgStyle = tokens.bodyText;
  msgStyle.align = fui::TextAlign::Left;
  msgStyle.maxLines = 4;
  const int16_t msgH = fui::measureWrappedText(screen.target(), model.message, msgStyle, contentW).height;

  const bool hasSub = model.submessage != nullptr && model.submessage[0] != '\0';
  fui::TextStyle subStyle = tokens.bodyText;
  subStyle.align = fui::TextAlign::Left;
  subStyle.maxLines = 3;
  const int16_t subH =
      hasSub ? fui::measureWrappedText(screen.target(), model.submessage, subStyle, contentW).height : 0;
  const int16_t subBlockH = hasSub ? static_cast<int16_t>(tokens.spaceSm + subH) : 0;

  const int16_t btnH = tokens.rowHeight > 48 ? tokens.rowHeight : static_cast<int16_t>(48);
  const int16_t wantedH = static_cast<int16_t>(sheetGrabberBand(sheetProps) + titleH + tokens.spaceMd + msgH +
                                               subBlockH + tokens.spaceLg + btnH + tokens.spaceLg);
  screen.sheet(sheetProps, clampSheetHeight(screen.frame().device(), wantedH));
  drawDrawerTitle(screen, model.title);

  screen.insetContent(fui::Insets{0, tokens.spaceLg, tokens.spaceLg, tokens.spaceLg});
  const fui::Rect msgRect = screen.takeTop(msgH, hasSub ? tokens.spaceSm : tokens.spaceLg);
  screen.target().text(msgRect, model.message, msgStyle);
  if (hasSub) {
    const fui::Rect subRect = screen.takeTop(subH, tokens.spaceLg);
    screen.target().text(subRect, model.submessage, subStyle);
  }

  const fui::Rect row = screen.takeTop(btnH);
  const int16_t gap = tokens.spaceMd;
  const int16_t halfW = static_cast<int16_t>((row.width - gap) / 2);

  fui::ButtonProps cancelBtn;
  cancelBtn.label = model.cancelLabel;
  cancelBtn.action = model.cancelAction;
  cancelBtn.styles = tokens.button;
  cancelBtn.radius = tokens.controlRadius;
  screen.button(cancelBtn, fui::makeRect(row.x, row.y, halfW, btnH));

  fui::ButtonProps confirmBtn;
  confirmBtn.label = model.confirmLabel;
  confirmBtn.action = model.confirmAction;
  confirmBtn.styles = toybox::invertedStyles();
  confirmBtn.radius = tokens.controlRadius;
  screen.button(confirmBtn, fui::makeRect(static_cast<int16_t>(row.x + halfW + gap), row.y,
                                          static_cast<int16_t>(row.width - halfW - gap), btnH));
}

void buildConfirmRestart(toybox::Screen& screen, const ConfirmModel& model) { buildConfirmDrawer(screen, model); }

void buildStatus(toybox::Screen& screen, const StatusModel& model) {
  drawUiHeader(screen, model.title);
  const auto& tokens = screen.theme();
  screen.insetContent(fui::Insets{tokens.spaceLg, tokens.spaceLg, tokens.spaceLg, tokens.spaceLg});
  drawCenteredMessageBlock(screen, model.headline, model.message, model.actionLabel, model.action);
}

}  // namespace eenkui
