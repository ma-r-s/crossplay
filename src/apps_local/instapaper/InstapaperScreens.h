#pragma once

// The read-later screens. Freestanding builders in the HackerNewsScreens
// mould: a model in, a drawn frame out, no renderer and no Activity, so
// host-tests/ui/ can assert what they drew and what they made tappable.
//
// ---------------------------------------------------------------------------
// Five screens, and two decisions worth stating.
//
// There is no stage ladder. Study's sync draws a four-stage band because a
// first Anki sync moves gigabytes and takes minutes, and a wait that long
// needs to say which part of it you are in. This one moves a few hundred
// kilobytes and takes seconds, so it gets a caption and then a verdict.
// Copying the ladder would have bought a second copy of a component to keep in
// step, in exchange for animating a wait that is not there.
//
// And the reader is a textArea rather than the Hacker News reader's own
// surface. That surface exists for threaded comments -- one vertical rule per
// ancestor beside every line -- and an article has no thread. Where the panel
// is just laying out prose, the SDK's component already does it and does it
// the same way everywhere else in the firmware.
// ---------------------------------------------------------------------------

#include <cstdint>
#include <string>

#include "../ui/ToyboxScreen.h"
#include "../ui/ToyboxWrappedText.h"

namespace instapaperui {

namespace fui = freeink::ui;

// Chess uses 1-4, the link layer owns the 200s, Hacker News the 300s. These
// sit in the 320s, which is inside that block on purpose: the two apps never
// share a screen, and one range per family is easier to keep track of than one
// per app.
enum : fui::ActionId {
  ActionOpenArticle = 320,
  ActionSync = 321,
  ActionPagePrev = 322,
  ActionPageNext = 323,
  ActionArchive = 324,
  ActionNotice = 325,
  ActionPairConfirm = 326,
  ActionUndoArchive = 327,
  // The account icon on the queue footer, and the two answers to the confirm it
  // opens. ActionDisconnect is the only one that destroys anything; it is
  // deliberately not the confirm screen's prominent button, and its pixels sit
  // nowhere a queue control did, so no remembered tap can reach it.
  ActionAccount = 328,
  ActionDisconnect = 329,
  ActionDisconnectCancel = 330,
  ActionArchiveRow = 331,
  ActionCloseReader = 332,
  ActionArchiveNext = 333,
  ActionToggleSort = 334,
};

// --- The queue -----------------------------------------------------------

struct QueueModel {
  // Built by the Activity, the way shelfui::MenuModel carries its rows: label
  // is the title, subtitle is "6 min . example.com", value is the reading
  // position when there is one.
  const fui::ListItem* items = nullptr;
  int count = 0;
  int selected = 0;
  int topIndex = 0;
  // Drawn on the band, right-aligned: "SYNCED 14:32" or "NEVER SYNCED". The
  // one fact a reader wants before deciding whether to pull again.
  const char* lastSync = "";
  // An archive is on the card and has not gone up yet, so it can still be
  // taken back. The footer splits to offer it; see buildQueue.
  bool canUndoArchive = false;
  // The account control, shown only when there is an account to manage. Set to
  // the icon (by the Activity, which owns which glyph) whenever this reader is
  // paired: SYNC then gives up a little width and this square button appears at
  // the right end of the footer, opening the disconnect confirm. Left null on
  // an unpaired reader, whose footer is exactly what it always was.
  const freeink::Icon* accountIcon = nullptr;
  // When non-null, a compact right-hand column of archive buttons is drawn
  // beside each visible queue row (emitting ActionArchiveRow with the row
  // index), leaving the rest of the row for opening the article.
  const freeink::Icon* archiveIcon = nullptr;
  // When non-null (and not showing PUT BACK), an outlined sort toggle button
  // ("NEW" / "OLD") sits beside SYNC on the footer bar and emits ActionToggleSort.
  const char* sortLabel = nullptr;
};

void buildQueue(toybox::Screen& screen, const QueueModel& model);

// The band the list draws into, and the height of a row, both shared with the
// Activity so its scroll arithmetic and the drawn rows come from one function
// rather than two that are only ever wrong together.
fui::Rect queueBand(const fui::DeviceContext& device);
int16_t queueRowHeight(const fui::DrawTarget& target, const fui::ThemeTokens& tokens);

// The width a title is actually drawn into, so the Activity can fit it to the
// same space the component will give it rather than to a second guess at it.
int16_t queueTitleWidth(const fui::DrawTarget& target, const fui::DeviceContext& device, const fui::ThemeTokens& tokens,
                        bool hasArchiveColumn = false, bool hasValue = true);

// --- The reader ----------------------------------------------------------

// The reader's body: the words, the cut they are set in, and the wrap that
// counts AND draws them. One object rather than three arguments, because two
// arguments that must agree are two arguments that can disagree -- and a style
// handed to the counting but not to the drawing makes the two fingerprints
// differ, so the article is re-wrapped twice on every paint. That is exactly
// the bug this mechanism exists to remove, restored silently, and no test in
// this fork could catch it: a fake draw target answers every font the same.
struct ReaderBody {
  const char* text = "";
  fui::TextStyle style{};
  toybox::WrappedText* wrap = nullptr;
};

struct ReaderModel {
  const char* title = "";
  uint32_t topLine = 0;
  const char* pageLabel = "";  // "3 / 12", built by the Activity
  const char* metaLabel = nullptr;
  const char* clockLabel = nullptr;
  bool showBattery = false;
  uint8_t batteryPercent = 0;
  bool batteryCharging = false;
  const char* batteryLabel = nullptr;
  bool canPagePrev = false;
  bool canPageNext = false;
  bool hasNextArticle = false;
  bool showOverlay = false;
  int16_t margin = toybox::kMargin;
};

// The body is passed rather than kept, and by reference, so a caller cannot
// build this screen without one. The alternative was a nullable pointer with a
// fall-back to wrapping the whole article again, which would have brought the
// bug back the first time somebody wrote a new call site.
// RETURNS THE LINE COUNT THE PANEL WAS ACTUALLY DRAWN FROM, which is not
// necessarily the one readerLineCount() gave a moment ago: drawing is where a
// wrap that no longer describes this panel is caught and rebuilt. Returned
// rather than left for the caller to ask again, because the caller that
// forgets to ask sends a reading position computed against an article this
// screen is not showing -- and that is a wrong number on somebody's phone with
// nothing on screen to say so. Take this value; do not keep the earlier one.
uint32_t buildReader(toybox::Screen& screen, const ReaderModel& model, ReaderBody& body);

// Draws just the reader's chrome (slim status strip, last-page ARCHIVE pill,
// or center-tap overlay) without re-wrapping or drawing the body text. Used
// when the Activity renders the body from its own cached line index.
void buildReaderChrome(toybox::Screen& screen, const ReaderModel& model);

// The article's length in lines, wrapped to the width the reader will really
// draw it at. The Activity needs it before it can say which page it is on and
// what reading position to send back to Instapaper. Same object, same rect and
// same style as the drawing, so the two cannot disagree about where a line
// ends -- which is the whole reason readerBody() is exported.
uint32_t readerLineCount(const fui::DrawTarget& target, const fui::DeviceContext& device, ReaderBody& body,
                         int16_t margin = toybox::kMargin);

// Where the reader's text goes. Exported for the same reason as queueBand():
// the Activity pages by counting the lines that fit in this exact rect, and a
// second copy of the geometry is how a page turn starts skipping a line.
fui::Rect readerBody(const fui::DeviceContext& device, int16_t margin = toybox::kMargin);

// --- Notices: loading, failure, an empty queue, an unreadable article -----

struct NoticeModel {
  const char* headline = "";
  const char* message = "";
  const freeink::Icon* mark = nullptr;
  // nullptr draws no button, which is what a loading notice wants: there is
  // nothing to decide yet and Back already works.
  const char* actionLabel = nullptr;
};

void buildNotice(toybox::Screen& screen, const NoticeModel& model);

// --- Disconnect confirm --------------------------------------------------

// The gate in front of a wipe. Disconnecting an account here is destructive by
// Mario's decision -- it deletes the reading list off the card, not just the
// pairing -- so it can never be a single tap. This screen states in words
// exactly what is about to be destroyed, with the real article count, and it
// makes the SAFE answer the prominent one: KEEP IT sits on the primary action
// band where a reader's thumb expects "the button", and DISCONNECT is a smaller
// outlined control set apart from it. So a stray or remembered tap keeps the
// data; only a deliberate press on the marked control destroys it.
struct DisconnectModel {
  // The paired username, or "" on a reader paired before it was persisted. When
  // present it names whose list is being erased; when absent the screen still
  // says plainly what happens.
  const char* account = "";
  // How many articles the wipe deletes. Drawn into the sentence so the number a
  // reader is agreeing to lose is on the screen before the tap, not after it.
  int articleCount = 0;
};

void buildDisconnectConfirm(toybox::Screen& screen, const DisconnectModel& model);

// --- Pairing -------------------------------------------------------------

// The QR's rect, so the Activity can draw the code into it with the encoder.
fui::Rect buildPairQr(toybox::Screen& screen, const char* code);

// The confirm screen's two rects: where the account name goes, and the pill
// that accepts. Returned rather than drawn because the name is fitted by the
// Activity and the pill has to be registered as a hit target by whoever knows
// the action.
struct PairConfirmLayout {
  fui::Rect username{};
  fui::Rect pill{};
};
PairConfirmLayout buildPairConfirm(toybox::Screen& screen);

}  // namespace instapaperui
