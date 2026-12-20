#include "InstapaperScreens.h"

#include <FreeInkUIIcon.h>

#include <cstdio>
#include <string>

#include "../ui/ToyboxText.h"

namespace instapaperui {
namespace {

// The top of any body: below the header band AND the rule Toybox draws under
// it, which is what kChromeHeight names. Shared by every screen here so they
// line up with each other and with the shelf the reader just came from. See
// toybox::kBodyTop for why it is derived rather than re-summed.
constexpr int kBodyTop = toybox::kBodyTop;

constexpr int kFooterHeight = toybox::kPillHeight;
constexpr int16_t kQueueArchiveSide = 48;
constexpr int16_t kQueueArchiveGap = toybox::kGutter;
constexpr int16_t kQueueArchiveCol = kQueueArchiveSide + kQueueArchiveGap;
constexpr int16_t kReaderStripHeight = 44;
constexpr int16_t kReaderStripGap = 8;

const char* fitButtonLabel(const fui::DrawTarget& target, const fui::TextStyle& style, const int16_t buttonWidth,
                           const char* fullLabel, const char* shortLabel) {
  constexpr int16_t kHorizontalPad = 16;
  const int16_t fullW = target.measureText(style.font, fullLabel, style).width;
  return fullW + kHorizontalPad <= buttonWidth ? fullLabel : shortLabel;
}

// Header band, rule, and the page margin.
//
// `rightLabel` is drawn in paper, not ink. The band is solid black and the
// header component draws rightLabel with `subtitleText`, whose default colour
// is Black -- so a label left at the default is painted black on black and
// simply is not there. Styling `trailingText` instead does nothing: the
// component only consults that for its trailing BUTTON. Study and Hacker News
// each paid for this once.
void chrome(toybox::Screen& screen, const char* title, const char* rightLabel,
            const fui::TextStyle* titleText = nullptr) {
  fui::HeaderProps header;
  header.title = title;
  header.rightLabel = rightLabel;
  header.borderEdges = fui::EdgesNone;
  if (titleText != nullptr) header.titleText = *titleText;
  if (rightLabel != nullptr) {
    header.subtitleText = screen.theme().smallText;
    header.subtitleText.color = fui::Color::White;
    header.subtitleText.align = fui::TextAlign::Right;
  }
  toybox::absoluteChrome(screen);
  toybox::headerBand(screen, header);
  screen.insetContent(fui::Insets{toybox::kGutter * 3, toybox::kMargin, toybox::kMargin, toybox::kMargin});
}

// Plain text into a rect, with the defaults every line on these screens wants.
fui::TextStyle plain(const fui::FontId font, const fui::TextAlign align = fui::TextAlign::Left,
                     const fui::Color color = fui::Color::Black, const uint8_t maxLines = 1) {
  fui::TextStyle style;
  style.font = font;
  style.align = align;
  style.color = color;
  style.maxLines = maxLines;
  return style;
}

fui::TextStyle rowSubtitleStyle(const fui::ThemeTokens& tokens) {
  fui::TextStyle subtitle = tokens.smallText;
  subtitle.font = toybox::kTileFont;
  // FONT_SLOT_SMALL is 0, and textStyleUnset() treats (font=0, align=Left,
  // color=Black, maxLines=1, bold=false) as "caller did not set this" and
  // replaces it with theme.smallText (which is bodyText at 40px!). Setting
  // DarkGray marks this style as explicitly owned AND keeps subtitles visually
  // secondary at 21px.
  subtitle.align = fui::TextAlign::Left;
  subtitle.color = fui::Color::DarkGray;
  subtitle.maxLines = 1;
  return subtitle;
}

fui::TextStyle rowValueStyle(const fui::ThemeTokens& tokens) {
  fui::TextStyle value = tokens.smallText;
  value.font = toybox::kTileFont;
  value.align = fui::TextAlign::Right;
  return value;
}

}  // namespace

// --- The queue -----------------------------------------------------------

fui::Rect queueBand(const fui::DeviceContext& device) {
  const int bottom = toybox::kMargin + kFooterHeight + toybox::kGutter;
  return fui::makeRect(toybox::kMargin, kBodyTop, static_cast<int16_t>(device.width - 2 * toybox::kMargin),
                       static_cast<int16_t>(device.height - bottom - kBodyTop));
}

int16_t queueRowHeight(const fui::DrawTarget& target, const fui::ThemeTokens& tokens) {
  // One line of title and one of subtitle, plus air, floored to Toybox's
  // standard row height so listVisibleRows() matches what Screen::list()
  // actually lays out and never exceeds kMaxInteractions with row actions.
  const int16_t natural = static_cast<int16_t>(target.lineHeight(tokens.bodyText.font) +
                                               target.lineHeight(toybox::kTileFont) + toybox::kGutter);
  return natural > toybox::kRowHeight ? natural : toybox::kRowHeight;
}

int16_t queueTitleWidth(const fui::DrawTarget& target, const fui::DeviceContext& device, const fui::ThemeTokens& tokens,
                        const bool hasArchiveColumn, const bool hasValue) {
  // What the label actually gets: the row less its side padding on both edges,
  // less the widest value a row can show and the gap before it. A row without a
  // value gives that room to its title.
  // Derived from the numbers buildQueue hands the component, so a title is
  // measured against the space it is really drawn into.
  const fui::TextStyle value = rowValueStyle(tokens);
  const int16_t valueReserve =
      hasValue ? static_cast<int16_t>(target.measureText(value.font, "100%", value).width + toybox::kGutter) : 0;
  const int16_t archiveReserve = hasArchiveColumn ? kQueueArchiveCol : 0;
  return static_cast<int16_t>(queueBand(device).width - archiveReserve - 2 * tokens.listSidePadding - valueReserve);
}

void buildQueue(toybox::Screen& screen, const QueueModel& model) {
  // An empty lastSync passes nullptr, not "": the header styles its right
  // label only when there is one, and an empty string would still reserve the
  // room that pushed the title off the band.
  chrome(screen, "INSTAPAPER", model.lastSync != nullptr && model.lastSync[0] != '\0' ? model.lastSync : nullptr);

  const fui::DeviceContext& device = screen.device();
  const int16_t width = static_cast<int16_t>(device.width - 2 * toybox::kMargin);
  const int16_t footerY = static_cast<int16_t>(device.height - toybox::kMargin - kFooterHeight);

  // The account control, when this reader is paired, is a square at the FAR
  // RIGHT of the footer, and SYNC gives up exactly its width and gutter. SYNC
  // keeps its left edge -- the fork-wide primary-action home a thumb learns --
  // so what moves is the far end of a wide button, never the pixels a remembered
  // tap lands on. The icon opens a confirm, not a wipe, so even a tap that finds
  // it costs a glance, not the reading list. See same-pixel-different-action.
  const int16_t accountSide = model.accountIcon != nullptr ? kFooterHeight : 0;
  const int16_t accountGap = model.accountIcon != nullptr ? toybox::kGutter : 0;
  const int16_t barWidth = static_cast<int16_t>(width - accountSide - accountGap);

  // Taken first so the list can never grow into it. The door is always here,
  // including on an empty queue -- an empty queue is precisely when a reader
  // wants to pull, and a screen whose only control appears once there is
  // something to do teaches nobody where it lives.
  //
  // PUT BACK shares the bar only while there is something to undo, and it is both
  // halves of what an archive was missing: the acknowledgement that one
  // happened, and the way back from one nobody meant. It sits on the left, so
  // SYNC keeps the side of the bar a thumb reaches for, and it is outlined
  // rather than filled so the two are not one control with two labels.
  if (model.canUndoArchive) {
    // "PUT BACK", not "UNDO", and not "UNDO ARCHIVE". The long one does not fit
    // half this bar at the reading cut and drew "UNDO A..." -- this cut does
    // carry an ellipsis, unlike the Toybox cuts, so it was at least visibly
    // cut rather than silently short. The short one sits
    // beside SYNC where it can be read as undoing the sync. This says what it
    // does to the row that just vanished, in the words the app already uses for
    // archiving ("puts the article away").
    //
    // The LABEL gives way, not the box. A cap only decides which way an
    // overflow goes, it does not stop one, and no host test can see it happen:
    // the suite's target has its own font metrics and thinks every one of these
    // fits. So the short label is there for the cut where the first does not,
    // and whatever is drawn, the box holds it.
    const fui::TextStyle& buttonLabel = screen.theme().bodyText;
    const int16_t undoRoom = static_cast<int16_t>((barWidth - toybox::kGutter) / 2);
    const char* undoLabel = "PUT BACK";
    int16_t undoWidth = static_cast<int16_t>(
        screen.target().measureText(buttonLabel.font, undoLabel, buttonLabel).width + toybox::kMargin * 2);
    if (undoWidth > undoRoom) {
      undoLabel = "BACK";
      undoWidth = static_cast<int16_t>(screen.target().measureText(buttonLabel.font, undoLabel, buttonLabel).width +
                                       toybox::kMargin * 2);
    }
    if (undoWidth > undoRoom) undoWidth = undoRoom;
    fui::ButtonProps undo;
    undo.label = undoLabel;
    undo.action = ActionUndoArchive;
    undo.styles = toybox::rowStyles();
    screen.button(undo, fui::makeRect(toybox::kMargin, footerY, undoWidth, kFooterHeight));

    fui::ButtonProps sync;
    sync.label = "SYNC";
    sync.action = ActionSync;
    screen.button(sync, fui::makeRect(static_cast<int16_t>(toybox::kMargin + undoWidth + toybox::kGutter), footerY,
                                      static_cast<int16_t>(barWidth - undoWidth - toybox::kGutter), kFooterHeight));
  } else if (model.sortLabel != nullptr && model.sortLabel[0] != '\0') {
    // SYNC keeps its left edge (the primary-action home a thumb learns); the
    // compact sort toggle ("NEW" / "OLD") sits immediately to its right, next
    // to the account button.
    const fui::TextStyle& buttonLabel = screen.theme().bodyText;
    const int16_t sortMax = static_cast<int16_t>((barWidth - toybox::kGutter) / 3);
    int16_t sortWidth = static_cast<int16_t>(
        screen.target().measureText(buttonLabel.font, model.sortLabel, buttonLabel).width + toybox::kMargin * 2);
    if (sortWidth < kFooterHeight) sortWidth = kFooterHeight;
    if (sortWidth > sortMax) sortWidth = sortMax;
    const int16_t syncWidth = static_cast<int16_t>(barWidth - sortWidth - toybox::kGutter);

    fui::ButtonProps sync;
    sync.label = "SYNC";
    sync.action = ActionSync;
    screen.button(sync, fui::makeRect(toybox::kMargin, footerY, syncWidth, kFooterHeight));

    fui::ButtonProps sortBtn;
    sortBtn.label = model.sortLabel;
    sortBtn.action = ActionToggleSort;
    sortBtn.styles = toybox::rowStyles();
    screen.button(sortBtn, fui::makeRect(static_cast<int16_t>(toybox::kMargin + syncWidth + toybox::kGutter), footerY,
                                         sortWidth, kFooterHeight));
  } else {
    fui::ButtonProps sync;
    sync.label = "SYNC";
    sync.action = ActionSync;
    screen.button(sync, fui::makeRect(toybox::kMargin, footerY, barWidth, kFooterHeight));
  }

  // The account door, drawn last so it sits on top of nothing and answers taps
  // in its own square. Outlined (rowStyles), so it reads as secondary to the
  // filled SYNC rather than as a second primary control.
  if (model.accountIcon != nullptr) {
    fui::ButtonProps account;
    account.icon = fui::bitmapFromIcon(*model.accountIcon);
    account.iconSize = toybox::kIconSize;
    account.action = ActionAccount;
    account.styles = toybox::rowStyles();
    const int16_t accountX = static_cast<int16_t>(toybox::kMargin + barWidth + accountGap);
    screen.button(account, fui::makeRect(accountX, footerY, accountSide, kFooterHeight));
  }

  if (model.count <= 0) {
    // Both boxes ASK the target for their line height rather than carrying a
    // number. The first version hardcoded a 40px box and put the sentence 48px
    // below it; the display cut's advanceY is 63, so the headline overflowed
    // its box by 23px and the sentence began 15px INSIDE its glyphs. On the
    // panel the two lines touched. The simulator never showed it because this
    // screen -- the one a new user meets first -- had never been rendered:
    // the host test asserts the words are present, not where they land.
    const int16_t headlineH = screen.target().lineHeight(toybox::kDisplayFont);
    const int16_t bodyH = screen.target().lineHeight(toybox::kUiFont);
    const int16_t top = static_cast<int16_t>(kBodyTop + toybox::kMargin * 2);
    screen.target().text(fui::makeRect(toybox::kMargin, top, width, headlineH), "NOTHING TO READ",
                         plain(toybox::kDisplayFont, fui::TextAlign::Center));
    screen.target().text(fui::makeRect(toybox::kMargin, static_cast<int16_t>(top + headlineH + toybox::kGutter), width,
                                       static_cast<int16_t>(bodyH * 2)),
                         "Save something to Instapaper, then sync.",
                         plain(toybox::kUiFont, fui::TextAlign::Center, fui::Color::DarkGray, 2));
    return;
  }

  const fui::Rect band = queueBand(device);
  const int16_t rowH = queueRowHeight(screen.target(), screen.theme());
  if (model.archiveIcon != nullptr) {
    screen.insetContent(fui::Insets{0, kQueueArchiveCol, 0, 0});
  }

  fui::ListProps list;
  list.items = model.items;
  list.count = static_cast<uint16_t>(model.count);
  list.topIndex = static_cast<uint16_t>(model.topIndex);
  list.selectedIndex = static_cast<int16_t>(model.selected);
  list.action = ActionOpenArticle;
  list.rowHeight = rowH;
  list.rowGap = screen.theme().listRowGap;
  list.sidePadding = screen.theme().listSidePadding;
  list.labelText = screen.theme().bodyText;
  list.labelText.maxLines = 1;
  list.subtitleText = rowSubtitleStyle(screen.theme());
  list.valueText = rowValueStyle(screen.theme());
  // Off, or a title is capped at 60% of the row so it sits prettily beside its
  // value. That balance is right for a settings row with a short value; here
  // the title is the content and the position is a footnote.
  list.balanceWrappedLabelWithValue = false;
  const fui::Rect listOrigin = screen.body();
  screen.list(list, static_cast<int16_t>(band.height), fui::LayoutAnchor::Top);

  if (model.archiveIcon != nullptr) {
    const int16_t rowGap = list.rowGap;
    const int16_t btnX = static_cast<int16_t>(band.x + band.width - kQueueArchiveSide);
    const int16_t listWidth = static_cast<int16_t>(band.width - kQueueArchiveCol);
    int16_t cursorY = listOrigin.y;
    const int16_t limitY = static_cast<int16_t>(listOrigin.y + band.height);
    for (int idx = model.topIndex; idx < model.count; ++idx) {
      const fui::ListRowLayout layout =
          fui::measureListRow(screen.target(), screen.frame().assets(), listWidth, list, model.items[idx]);
      const int16_t itemH = layout.height;
      if (cursorY + itemH > limitY) break;
      fui::ButtonProps archive;
      archive.icon = fui::bitmapFromIcon(*model.archiveIcon);
      archive.iconSize = 24;
      archive.action = ActionArchiveRow;
      archive.value = static_cast<int16_t>(idx);
      archive.styles = toybox::rowStyles();
      screen.button(archive, fui::makeRect(btnX, cursorY, kQueueArchiveSide, itemH));
      cursorY = static_cast<int16_t>(cursorY + itemH + rowGap);
    }
  }
}

// --- The reader ----------------------------------------------------------

fui::Rect readerBody(const fui::DeviceContext& device, const int16_t margin) {
  const int16_t left = static_cast<int16_t>(device.safeArea.left + margin);
  const int16_t right = static_cast<int16_t>(device.safeArea.right + margin);
  const int16_t top = static_cast<int16_t>(device.safeArea.top + margin);
  const int16_t bottom = static_cast<int16_t>(device.safeArea.bottom + kReaderStripHeight + kReaderStripGap);
  const int16_t width = static_cast<int16_t>(device.width - left - right);
  const int16_t height = static_cast<int16_t>(device.height - bottom - top);
  return fui::makeRect(left, top, width > 0 ? width : 0, height > 0 ? height : 0);
}

uint32_t readerLineCount(const fui::DrawTarget& target, const fui::DeviceContext& device, ReaderBody& body,
                         const int16_t margin) {
  if (body.wrap == nullptr) return 0;
  return body.wrap->lineCount(target, readerBody(device, margin).width, body.text, body.style);
}

void buildReaderChrome(toybox::Screen& screen, const ReaderModel& model) {
  const fui::DeviceContext& device = screen.device();
  const fui::Rect rect = readerBody(device, model.margin);

  // Use the small slot for reader chrome so labels stay crisp regardless of
  // how large the user's ebook reader font size is.
  fui::TextStyle statusStyle = plain(fui::FONT_SLOT_SMALL, fui::TextAlign::Left, fui::Color::DarkGray, 1);
  fui::TextStyle statusRight = plain(fui::FONT_SLOT_SMALL, fui::TextAlign::Right, fui::Color::DarkGray, 1);
  fui::TextStyle buttonStyle = plain(fui::FONT_SLOT_SMALL, fui::TextAlign::Center, fui::Color::Black, 1);

  const int16_t stripY = static_cast<int16_t>(device.height - device.safeArea.bottom - kReaderStripHeight);
  const int16_t statusH = screen.target().lineHeight(fui::FONT_SLOT_SMALL);
  const int16_t statusY = static_cast<int16_t>(stripY + (kReaderStripHeight - statusH) / 2);

  const int16_t barX = static_cast<int16_t>(device.safeArea.left + toybox::kMargin);
  const int16_t barW =
      static_cast<int16_t>(device.width - device.safeArea.left - device.safeArea.right - toybox::kMargin * 2);

  if (model.showOverlay) {
    // Center-tap overlay: title + page/progress row, plus an optional second
    // row with article source/saved date on the left and reader-configured
    // clock/battery on the right. Bottom bar offers Back/Archive without
    // moving pagination.
    const bool hasMeta = model.metaLabel != nullptr && model.metaLabel[0] != '\0';
    const bool hasClock = model.clockLabel != nullptr && model.clockLabel[0] != '\0';
    const bool hasSecondRow = hasMeta || hasClock || model.showBattery;
    const int16_t rowGap = 4;
    const int16_t topBarH = hasSecondRow ? static_cast<int16_t>(statusH * 2 + rowGap + toybox::kGutter * 2)
                                         : static_cast<int16_t>(statusH + toybox::kGutter * 2);
    const int16_t topBarY = device.safeArea.top;
    screen.target().fill(fui::makeRect(0, topBarY, device.width, topBarH), fui::Paint::solid(fui::Color::White));
    screen.target().fill(
        fui::makeRect(0, static_cast<int16_t>(topBarY + topBarH - toybox::kHairline), device.width, toybox::kHairline),
        fui::Paint::solid(fui::Color::Black));

    const int16_t row1Y = static_cast<int16_t>(topBarY + toybox::kGutter);
    const int16_t pageW =
        model.pageLabel != nullptr && model.pageLabel[0] != '\0'
            ? static_cast<int16_t>(screen.target().measureText(statusRight.font, model.pageLabel, statusRight).width +
                                   toybox::kGutter)
            : 0;
    const int16_t titleRoom = static_cast<int16_t>(barW - pageW);
    if (titleRoom > 0 && model.title != nullptr && model.title[0] != '\0') {
      fui::TextStyle titleStyle = plain(fui::FONT_SLOT_SMALL, fui::TextAlign::Left, fui::Color::Black, 1);
      const std::string fitted = toybox::fitLines(screen.target(), model.title, titleRoom, 1, titleStyle);
      screen.target().text(fui::makeRect(barX, row1Y, titleRoom, statusH), fitted.c_str(), titleStyle);
    }
    if (pageW > 0) {
      screen.target().text(fui::makeRect(static_cast<int16_t>(barX + barW - pageW), row1Y, pageW, statusH),
                           model.pageLabel, statusRight);
    }

    if (hasSecondRow) {
      const int16_t row2Y = static_cast<int16_t>(row1Y + statusH + rowGap);
      int16_t rightUsed = 0;

      if (model.showBattery) {
        fui::BatteryIndicatorProps batt;
        batt.percent = model.batteryPercent;
        batt.charging = model.batteryCharging;
        batt.label = (model.batteryLabel != nullptr && model.batteryLabel[0] != '\0') ? model.batteryLabel : nullptr;
        batt.text = plain(fui::FONT_SLOT_SMALL, fui::TextAlign::Right, fui::Color::Black, 1);
        batt.color = fui::Color::Black;
        batt.glyphWidth = 22;
        batt.glyphHeight = 11;
        batt.gap = 4;
        int16_t battW = static_cast<int16_t>(batt.glyphWidth + 2);
        if (batt.label != nullptr) {
          battW = static_cast<int16_t>(battW + batt.gap +
                                       screen.target().measureText(batt.text.font, batt.label, batt.text).width);
        }
        fui::batteryIndicator(screen.frame(),
                              fui::makeRect(static_cast<int16_t>(barX + barW - battW), row2Y, battW, statusH), batt);
        rightUsed = battW;
      }

      if (hasClock) {
        fui::TextStyle clockStyle = plain(fui::FONT_SLOT_SMALL, fui::TextAlign::Right, fui::Color::Black, 1);
        const int16_t clockW = screen.target().measureText(clockStyle.font, model.clockLabel, clockStyle).width;
        const int16_t gap = rightUsed > 0 ? 10 : 0;
        const int16_t clockX = static_cast<int16_t>(barX + barW - rightUsed - gap - clockW);
        screen.target().text(fui::makeRect(clockX, row2Y, clockW, statusH), model.clockLabel, clockStyle);
        rightUsed = static_cast<int16_t>(rightUsed + gap + clockW);
      }

      if (hasMeta) {
        const int16_t gap = rightUsed > 0 ? toybox::kGutter : 0;
        const int16_t metaRoom = static_cast<int16_t>(barW - rightUsed - gap);
        if (metaRoom > 0) {
          // The source alone, whole, rather than both parts cut short.
          std::string meta = model.metaLabel;
          if (screen.target().measureText(statusStyle.font, meta.c_str(), statusStyle).width > metaRoom) {
            const size_t divider = meta.find(" | ");
            if (divider != std::string::npos) meta.resize(divider);
          }
          const std::string fittedMeta = toybox::fitLines(screen.target(), meta.c_str(), metaRoom, 1, statusStyle);
          screen.target().text(fui::makeRect(barX, row2Y, metaRoom, statusH), fittedMeta.c_str(), statusStyle);
        }
      }
    }

    const int16_t barH = static_cast<int16_t>(kFooterHeight + toybox::kGutter * 2);
    const int16_t barY = static_cast<int16_t>(device.height - device.safeArea.bottom - barH);
    screen.target().fill(fui::makeRect(0, barY, device.width, static_cast<int16_t>(device.height - barY)),
                         fui::Paint::solid(fui::Color::White));
    screen.target().fill(fui::makeRect(0, barY, device.width, toybox::kHairline), fui::Paint::solid(fui::Color::Black));

    const int16_t btnY = static_cast<int16_t>(barY + toybox::kGutter);
    const int16_t halfW = static_cast<int16_t>((barW - toybox::kGutter) / 2);
    const int16_t rightW = static_cast<int16_t>(barW - halfW - toybox::kGutter);
    const int16_t bottomPad = static_cast<int16_t>(toybox::kGutter + device.safeArea.bottom);
    const int16_t rightPad = static_cast<int16_t>(device.width - (barX + barW));
    const int16_t midLeftPad = static_cast<int16_t>(toybox::kGutter / 2);
    const int16_t midRightPad = static_cast<int16_t>(toybox::kGutter - midLeftPad);

    // Extend both hit rects to the outer edges of the bottom overlay bar (all
    // the way to device.height and up to barY) so a thumb near the bezel in
    // landscape never falls through the safe-area margin and dismisses the bar.
    fui::ButtonProps back;
    back.label = fitButtonLabel(screen.target(), buttonStyle, halfW, "BACK TO LIST", "LIST");
    back.action = ActionCloseReader;
    back.text = buttonStyle;
    back.hitPadding = fui::Insets{toybox::kGutter, midLeftPad, bottomPad, barX};
    screen.button(back, fui::makeRect(barX, btnY, halfW, kFooterHeight));

    fui::ButtonProps archive;
    archive.label = "ARCHIVE";
    archive.action = ActionArchive;
    archive.text = buttonStyle;
    archive.styles = toybox::rowStyles();
    archive.hitPadding = fui::Insets{toybox::kGutter, rightPad, bottomPad, midRightPad};
    screen.button(archive,
                  fui::makeRect(static_cast<int16_t>(barX + halfW + toybox::kGutter), btnY, rightW, kFooterHeight));
    return;
  }

  if (!model.canPageNext) {
    // Last page: render an end-of-article action bar strictly inside the
    // reserved bottom strip (kReaderStripHeight below readerBody + gap) so it
    // can never obscure the last line of text at any font size or orientation.
    screen.target().fill(fui::makeRect(0, stripY, device.width, toybox::kHairline),
                         fui::Paint::solid(fui::Color::Black));

    const int16_t btnTopGap = 5;
    const int16_t btnBottomGap = 3;
    const int16_t btnY = static_cast<int16_t>(stripY + btnTopGap);
    const int16_t btnH = static_cast<int16_t>(kReaderStripHeight - btnTopGap - btnBottomGap);
    const int16_t topPad = static_cast<int16_t>(btnTopGap + kReaderStripGap / 2);
    const int16_t bottomPad = static_cast<int16_t>(device.height - (btnY + btnH));
    const int16_t rightPad = static_cast<int16_t>(device.width - (barX + barW));

    if (model.hasNextArticle) {
      const int16_t gap = device.width >= 600 ? toybox::kGutter : 8;
      const int16_t gapLeft = static_cast<int16_t>(gap / 2);
      const int16_t gapRight = static_cast<int16_t>(gap - gapLeft);
      // Sized by their words, not in thirds: the last button archives, and its
      // label has to say so at every width.
      const char* const nextLabel = "ARCHIVE & NEXT";
      constexpr int16_t kPad = 16;
      const auto wanted = [&](const char* label) {
        return static_cast<int16_t>(screen.target().measureText(buttonStyle.font, label, buttonStyle).width + kPad);
      };
      const int16_t room = static_cast<int16_t>(barW - gap * 2 - wanted("ARCHIVE") - wanted(nextLabel));
      const char* const backLabel = wanted("BACK TO LIST") <= room ? "BACK TO LIST" : "LIST";
      const int16_t spare = static_cast<int16_t>((room - wanted(backLabel)) / 3);
      const int16_t backW = static_cast<int16_t>(wanted(backLabel) + spare);
      const int16_t archiveW = static_cast<int16_t>(wanted("ARCHIVE") + spare);
      const int16_t lastW = static_cast<int16_t>(barW - gap * 2 - backW - archiveW);

      fui::ButtonProps back;
      back.label = backLabel;
      back.action = ActionCloseReader;
      back.text = buttonStyle;
      back.styles = toybox::rowStyles();
      back.hitPadding = fui::Insets{topPad, gapLeft, bottomPad, barX};
      screen.button(back, fui::makeRect(barX, btnY, backW, btnH));

      const int16_t midX = static_cast<int16_t>(barX + backW + gap);
      fui::ButtonProps archive;
      archive.label = "ARCHIVE";
      archive.action = ActionArchive;
      archive.text = buttonStyle;
      archive.styles = toybox::rowStyles();
      archive.hitPadding = fui::Insets{topPad, gapLeft, bottomPad, gapRight};
      screen.button(archive, fui::makeRect(midX, btnY, archiveW, btnH));

      const int16_t nextX = static_cast<int16_t>(midX + archiveW + gap);
      fui::ButtonProps next;
      next.label = nextLabel;
      next.action = ActionArchiveNext;
      next.text = buttonStyle;
      next.hitPadding = fui::Insets{topPad, rightPad, bottomPad, gapRight};
      screen.button(next, fui::makeRect(nextX, btnY, lastW, btnH));
    } else {
      const int16_t gap = toybox::kGutter;
      const int16_t gapLeft = static_cast<int16_t>(gap / 2);
      const int16_t gapRight = static_cast<int16_t>(gap - gapLeft);
      const int16_t halfW = static_cast<int16_t>((barW - gap) / 2);
      const int16_t rightW = static_cast<int16_t>(barW - halfW - gap);

      fui::ButtonProps back;
      back.label = fitButtonLabel(screen.target(), buttonStyle, halfW, "BACK TO LIST", "LIST");
      back.action = ActionCloseReader;
      back.text = buttonStyle;
      back.styles = toybox::rowStyles();
      back.hitPadding = fui::Insets{topPad, gapLeft, bottomPad, barX};
      screen.button(back, fui::makeRect(barX, btnY, halfW, btnH));

      fui::ButtonProps archive;
      archive.label = "ARCHIVE";
      archive.action = ActionArchive;
      archive.text = buttonStyle;
      archive.hitPadding = fui::Insets{topPad, rightPad, bottomPad, gapRight};
      screen.button(archive, fui::makeRect(static_cast<int16_t>(barX + halfW + gap), btnY, rightW, btnH));
    }
    return;
  }

  // Normal reading page: slim single-line status strip (title left, page right)
  // for maximum reading space and zero visual clutter.
  const int16_t pageW =
      model.pageLabel != nullptr && model.pageLabel[0] != '\0'
          ? static_cast<int16_t>(screen.target().measureText(statusRight.font, model.pageLabel, statusRight).width +
                                 toybox::kGutter)
          : 0;
  const int16_t titleRoom = static_cast<int16_t>(rect.width - pageW);
  if (titleRoom > 0 && model.title != nullptr && model.title[0] != '\0') {
    const std::string fitted = toybox::fitLines(screen.target(), model.title, titleRoom, 1, statusStyle);
    screen.target().text(fui::makeRect(rect.x, statusY, titleRoom, statusH), fitted.c_str(), statusStyle);
  }
  if (pageW > 0) {
    screen.target().text(fui::makeRect(static_cast<int16_t>(rect.x + rect.width - pageW), statusY, pageW, statusH),
                         model.pageLabel, statusRight);
  }
}

uint32_t buildReader(toybox::Screen& screen, const ReaderModel& model, ReaderBody& body) {
  if (body.wrap == nullptr) return 0;
  const fui::DeviceContext& device = screen.device();
  const fui::Rect rect = readerBody(device, model.margin);
  body.wrap->draw(screen.target(), rect, body.text, body.style, model.topLine);
  const uint32_t totalLines = body.wrap->lineCount(screen.target(), rect.width, body.text, body.style);
  buildReaderChrome(screen, model);
  return totalLines;
}

// --- Notices -------------------------------------------------------------

void buildNotice(toybox::Screen& screen, const NoticeModel& model) {
  // The band says the app, always, and never repaints between notices. What a
  // particular notice is about goes in the headline below it, where a sentence
  // has room to be one: at the display cut the band holds about fourteen
  // characters.
  chrome(screen, "INSTAPAPER", nullptr);

  const fui::DeviceContext& device = screen.device();
  const int16_t width = static_cast<int16_t>(device.width - 2 * toybox::kMargin);

  // Bottom-anchored, and taken first so the body can never grow into it.
  if (model.actionLabel != nullptr) {
    fui::ButtonProps action;
    action.label = model.actionLabel;
    action.action = ActionNotice;
    screen.button(action, fui::makeRect(toybox::kMargin,
                                        static_cast<int16_t>(device.height - toybox::kMargin - toybox::kPillHeight),
                                        width, toybox::kPillHeight));
  }

  int16_t y = kBodyTop;

  if (model.mark != nullptr) {
    const int16_t markSize = toybox::kIconSize * 2;
    // Black on paper: a 1-bpp mask painted in one colour is invisible on a
    // background of that colour, so it has to stay off the header band, which
    // is why it starts at kBodyTop.
    screen.target().bitmap(fui::makeRect(toybox::kMargin, y, markSize, markSize), fui::bitmapFromIcon(*model.mark),
                           fui::BitmapMode::Contain, fui::Paint::solid(fui::Color::Black));
    y = static_cast<int16_t>(y + markSize + toybox::kGutter);
  }

  if (model.headline != nullptr && model.headline[0] != '\0') {
    fui::TextStyle headline = screen.theme().titleText;
    headline.color = fui::Color::Black;  // off the band now, so it has to be ink
    headline.align = fui::TextAlign::Left;
    headline.maxLines = 2;
    const int16_t headlineHeight = static_cast<int16_t>(2 * screen.target().lineHeight(headline.font));
    screen.target().text(fui::makeRect(toybox::kMargin, y, width, headlineHeight), model.headline, headline);
    y = static_cast<int16_t>(y + headlineHeight + toybox::kGutter);

    screen.target().fill(fui::makeRect(toybox::kMargin, y, width, toybox::kRule), fui::Paint::solid(fui::Color::Black));
    y = static_cast<int16_t>(y + toybox::kRule + toybox::kGutter * 2);
  }

  if (model.message != nullptr && model.message[0] != '\0') {
    // Through textArea because it wraps and centeredText does not.
    const int16_t reserved =
        model.actionLabel != nullptr ? static_cast<int16_t>(toybox::kPillHeight + toybox::kGutter) : 0;
    const int16_t bottom = static_cast<int16_t>(device.height - toybox::kMargin - reserved);
    fui::TextAreaProps message;
    message.text = model.message;
    message.showCaret = false;
    message.style = screen.theme().bodyText;
    fui::textArea(screen.frame(), fui::makeRect(toybox::kMargin, y, width, static_cast<int16_t>(bottom - y)), message);
  }
}

// --- Disconnect confirm --------------------------------------------------

void buildDisconnectConfirm(toybox::Screen& screen, const DisconnectModel& model) {
  chrome(screen, "INSTAPAPER", nullptr);

  const fui::DeviceContext& device = screen.device();
  const int16_t width = static_cast<int16_t>(device.width - 2 * toybox::kMargin);

  // The two answers, bottom-anchored and taken first so the words can never
  // grow into them. KEEP IT is the SAFE choice and it takes the primary-action
  // band -- the full-width bottom pill twenty screens put "the button" on -- so
  // a thumb, and any tap carried across the phase change from the queue, lands
  // on keeping the reading list. DISCONNECT is a narrower outlined control a
  // clear gap above, sitting where no queue control ever did: destroying the
  // data takes a deliberate press on the one control that is not where habit
  // reaches. This is the whole safety of the wipe.
  const int16_t keepY = static_cast<int16_t>(device.height - toybox::kMargin - toybox::kPillHeight);
  fui::ButtonProps keep;
  keep.label = "KEEP IT";
  keep.action = ActionDisconnectCancel;
  screen.button(keep, fui::makeRect(toybox::kMargin, keepY, width, toybox::kPillHeight));

  const int16_t disconnectY = static_cast<int16_t>(keepY - toybox::kPillHeight - toybox::kGutter * 3);
  const fui::TextStyle& buttonLabel = screen.theme().bodyText;
  const int16_t disconnectWidth = static_cast<int16_t>(
      screen.target().measureText(buttonLabel.font, "DISCONNECT", buttonLabel).width + toybox::kMargin * 4);
  fui::ButtonProps disconnect;
  disconnect.label = "DISCONNECT";
  disconnect.action = ActionDisconnect;
  disconnect.styles = toybox::rowStyles();
  screen.button(disconnect, fui::makeRect(static_cast<int16_t>(toybox::kMargin + (width - disconnectWidth) / 2),
                                          disconnectY, disconnectWidth, toybox::kPillHeight));

  // The words, from the top of the body down toward the DISCONNECT control.
  int16_t y = kBodyTop;

  fui::TextStyle headline = screen.theme().titleText;
  headline.color = fui::Color::Black;  // off the band, so it has to be ink
  headline.align = fui::TextAlign::Left;
  headline.maxLines = 1;
  const int16_t headlineHeight = screen.target().lineHeight(headline.font);
  screen.target().text(fui::makeRect(toybox::kMargin, y, width, headlineHeight), "DISCONNECT?", headline);
  y = static_cast<int16_t>(y + headlineHeight + toybox::kGutter);

  screen.target().fill(fui::makeRect(toybox::kMargin, y, width, toybox::kRule), fui::Paint::solid(fui::Color::Black));
  y = static_cast<int16_t>(y + toybox::kRule + toybox::kGutter * 2);

  // Whose list this is, on its own line. An Instapaper username is an email --
  // one unbreakable token -- so it is bounded by fitLines (which cuts mid-token
  // and can, because the reading cut carries an ellipsis) rather than dropped
  // into the wrapped sentence below where an over-long one would run past the
  // edge and, at these cuts, simply vanish. Omitted entirely on a reader paired
  // before the username was persisted; the sentence still says plainly what
  // happens.
  if (model.account != nullptr && model.account[0] != '\0') {
    const int16_t captionHeight = screen.target().lineHeight(toybox::kTileFont);
    screen.target().text(fui::makeRect(toybox::kMargin, y, width, captionHeight), "SIGNED IN AS",
                         plain(toybox::kTileFont, fui::TextAlign::Left, fui::Color::DarkGray));
    y = static_cast<int16_t>(y + captionHeight + toybox::kGutter);

    fui::TextStyle who = screen.theme().bodyText;
    who.color = fui::Color::Black;
    who.maxLines = 1;
    const int16_t whoHeight = screen.target().lineHeight(who.font);
    const std::string account = toybox::fitLines(screen.target(), model.account, width, 1, who);
    screen.target().text(fui::makeRect(toybox::kMargin, y, width, whoHeight), account.c_str(), who);
    y = static_cast<int16_t>(y + whoHeight + toybox::kGutter * 2);
  }

  // The sentence that has to be true before the tap: how many articles are
  // erased, and that the sign-out is reversible by pairing again. Built here so
  // the count and its noun agree ("1 article" / "3 articles"), and so a reader
  // with nothing downloaded is not told it is deleting zero of them. No username
  // in it -- that is the bounded line above -- so nothing here can overflow.
  char body[220];
  if (model.articleCount > 0) {
    std::snprintf(body, sizeof(body),
                  "This deletes the %d article%s saved on this reader and signs it out of Instapaper. You can pair "
                  "again afterwards.",
                  model.articleCount, model.articleCount == 1 ? "" : "s");
  } else {
    std::snprintf(body, sizeof(body),
                  "This signs this reader out of Instapaper. Nothing is downloaded to it yet. You can pair again "
                  "afterwards.");
  }
  const int16_t bottom = static_cast<int16_t>(disconnectY - toybox::kGutter * 2);
  fui::TextAreaProps message;
  message.text = body;
  message.showCaret = false;
  message.style = screen.theme().bodyText;
  fui::textArea(screen.frame(), fui::makeRect(toybox::kMargin, y, width, static_cast<int16_t>(bottom - y)), message);
}

// --- Pairing -------------------------------------------------------------

fui::Rect buildPairQr(toybox::Screen& screen, const char* code) {
  chrome(screen, "INSTAPAPER", nullptr);
  const fui::Rect body = screen.body();

  screen.target().text(fui::makeRect(body.x, body.y, body.width, 48), "PAIR THIS READER",
                       plain(toybox::kDisplayFont, fui::TextAlign::Center));

  constexpr int16_t kQrSide = 232;
  const fui::Rect qr = fui::makeRect(static_cast<int16_t>(body.x + (body.width - kQrSide) / 2),
                                     static_cast<int16_t>(body.y + 48 + toybox::kMargin * 2), kQrSide, kQrSide);

  // The code, said twice on purpose: the QR for phones, the letters for the
  // person typing it into the pair page by hand.
  const int codeY = qr.bottom() + toybox::kMargin;
  screen.target().text(fui::makeRect(body.x, codeY, body.width, 48), code,
                       plain(toybox::kDisplayFont, fui::TextAlign::Center));

  // FULL body width, not inset by a margin on each side, and that is not
  // tidiness: the host is the longest unbreakable token on this screen and at
  // the inset width the longer name this line used to carry wrapped one
  // character short, drawing "read.crossplay.ma-r-s.com/pai" with the
  // renderer's U+2026 invisible because this cut has no glyph for it. A reader
  // would have typed an address that does not exist and had no way to see why.
  // The name is shorter now and would probably fit inset; the full width stays
  // because the failure it prevents is silent, and a host that grows by two
  // characters would bring it straight back.
  screen.target().text(fui::makeRect(body.x, codeY + 48 + toybox::kMargin, body.width, 116),
                       "Sign in at read.ma-r-s.com/pair, then scan this code.",
                       plain(toybox::kUiFont, fui::TextAlign::Center, fui::Color::DarkGray, 3));
  // Overflow is invisible in these cuts: the renderer appends U+2026 and the
  // face has no glyph for it, so a line too long simply stops mid-word rather
  // than showing it was cut. Every string on this screen is short for that
  // reason and not for taste.
  screen.target().text(fui::makeRect(body.x, body.bottom() - 30, body.width, 24), "CODE LASTS 5 MIN, BACK STOPS",
                       plain(toybox::kTileFont, fui::TextAlign::Center, fui::Color::DarkGray));
  return qr;
}

PairConfirmLayout buildPairConfirm(toybox::Screen& screen) {
  chrome(screen, "INSTAPAPER", nullptr);
  const fui::Rect body = screen.body();
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);

  screen.target().text(fui::makeRect(body.x, body.y + toybox::kMargin, body.width, 48), "IS THIS YOU?",
                       plain(toybox::kDisplayFont, fui::TextAlign::Center));

  PairConfirmLayout layout;
  layout.username =
      fui::makeRect(body.x, static_cast<int16_t>(body.y + toybox::kMargin + 48 + toybox::kMargin), body.width, 80);

  screen.target().text(fui::makeRect(body.x + toybox::kMargin, layout.username.bottom() + toybox::kMargin,
                                     body.width - toybox::kMargin * 2, 84),
                       "Nothing is stored yet.",
                       plain(toybox::kUiFont, fui::TextAlign::Center, fui::Color::DarkGray, 3));

  // The confirm target is a pill rather than a key press: on the Sticky the
  // Confirm button is the power button, and four of the X4 Pro's six logical
  // buttons are unassigned pins. A thumb has to be able to reach this.
  const int16_t pillH = 56;
  layout.pill = fui::makeRect(static_cast<int16_t>(body.x + 44), static_cast<int16_t>(body.bottom() - pillH - 48),
                              static_cast<int16_t>(body.width - 88), pillH);
  screen.target().stroke(layout.pill, ink, toybox::kRule, static_cast<uint8_t>(pillH / 2));
  screen.target().text(fui::makeRect(layout.pill.x, layout.pill.y + (pillH - 26) / 2, layout.pill.width, 26),
                       "YES, PAIR IT", plain(toybox::kUiFont, fui::TextAlign::Center));
  screen.target().text(fui::makeRect(body.x, layout.pill.y - 34, body.width, 24), "NOT ME? PRESS BACK",
                       plain(toybox::kTileFont, fui::TextAlign::Center, fui::Color::DarkGray));
  return layout;
}

}  // namespace instapaperui
