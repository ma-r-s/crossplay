// Freestanding host tests for EenkScreens (no GfxRenderer, no Activity, no SD).
// Built with ONLY FreeInkUI + Icons on the include path so any accidental
// hardware dependency fails to compile.
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../../src/apps_local/eenk/EenkScreens.h"

namespace fui = freeink::ui;

namespace {

int checks = 0;
int failures = 0;

void check(const bool cond, const char* expr, const int line) {
  ++checks;
  if (!cond) {
    ++failures;
    std::printf("FAIL test_eenk_screens.cpp:%d: %s\n", line, expr);
  }
}

#define CHECK(c) check((c), #c, __LINE__)

class FakeTarget final : public fui::DrawTarget {
 public:
  struct DrawnText {
    fui::Rect rect;
    std::string text;
    fui::Color color;
  };
  std::vector<DrawnText> texts;
  std::vector<fui::Rect> fills;
  std::vector<fui::Rect> bitmaps;

  fui::Size measureText(fui::FontId, const char* text, fui::TextStyle) const override {
    if (!text) return fui::Size{0, 20};
    return fui::Size{static_cast<int16_t>(std::strlen(text) * 10), 20};
  }
  int16_t lineHeight(fui::FontId) const override { return 20; }
  void fill(const fui::Rect r, fui::Paint, uint8_t = 0, uint8_t = 0xFF) override { fills.push_back(r); }
  void stroke(fui::Rect, fui::Paint, uint8_t, uint8_t = 0, uint8_t = 0xFF) override {}
  void line(fui::Point, fui::Point, uint8_t, fui::Paint) override {}
  void triangle(fui::Point, fui::Point, fui::Point, fui::Paint) override {}
  void text(const fui::Rect rect, const char* s, const fui::TextStyle style) override {
    if (s) texts.push_back(DrawnText{rect, s, style.color});
  }
  void bitmap(const fui::Rect rect, fui::BitmapRef, fui::BitmapMode, fui::Paint = {},
              fui::Rotation = fui::Rotation::None) override {
    bitmaps.push_back(rect);
  }

  const DrawnText* findText(const char* needle) const {
    for (const auto& t : texts) {
      if (t.text == needle) return &t;
    }
    return nullptr;
  }
};

fui::DeviceContext x4ProDevice() {
  fui::DeviceContext dev;
  dev.width = 480;
  dev.height = 800;
  dev.hasTouch = true;
  return dev;
}

fui::ThemeTokens sampleUiTheme() {
  fui::ThemeTokens tokens = fui::themeTokensForLineHeight(20);
  tokens.headerHeight = 56;
  tokens.headerUnderline = 1;
  tokens.sheetRadius = 12;
  tokens.controlRadius = 8;
  return tokens;
}

fui::ActionEvent tap(toybox::Interactions& interactions, const int16_t x, const int16_t y) {
  paintclock::notePainted();
  fui::InputSnapshot in;
  in.touchReleased = true;
  in.touchX = x;
  in.touchY = y;
  return interactions.route(in);
}

void testEmptyLibrary() {
  FakeTarget target;
  toybox::Interactions interactions;
  const fui::InputSnapshot noInput;
  const fui::ThemeTokens tokens = sampleUiTheme();
  toybox::Frame frame(target, x4ProDevice(), noInput, interactions);
  toybox::Screen screen(frame, tokens);

  eenkui::LibraryModel model;
  eenkui::buildLibrary(screen, model);

  CHECK(!interactions.overflowed());
  const auto* hdr = target.findText("eenk");
  CHECK(hdr != nullptr && hdr->color == fui::Color::Black);
  // 32x32 eenk logo sits in the header to the left of the title.
  CHECK(target.bitmaps.size() == 1);
  CHECK(!target.bitmaps.empty() && target.bitmaps[0].width == 32 && target.bitmaps[0].height == 32 && hdr != nullptr &&
        target.bitmaps[0].right() <= hdr->rect.x);
  const auto* empty = target.findText("No stories");
  CHECK(empty != nullptr && empty->color == fui::Color::Black);
  CHECK(target.findText("eenk is an interactive fiction reader.") != nullptr);
  CHECK(target.findText("Learn more at t0mg.github.io/eenk") != nullptr);
}

void testPagedLibraryAndHitRouting() {
  FakeTarget target;
  const fui::DeviceContext dev = x4ProDevice();
  const fui::ThemeTokens tokens = sampleUiTheme();
  const auto paging = eenkui::libraryPagingFor(dev, target, tokens, 20);
  CHECK(paging.rowsPerPage == 4);
  CHECK(paging.pageCount == 5);

  std::vector<eenkui::LibraryItem> slice;
  for (int i = 0; i < 3; ++i) {
    eenkui::LibraryItem item;
    item.title = (i == 0) ? "Story A" : ((i == 1) ? "Story B" : "Story C");
    item.author = "Author";
    item.storyIndex = static_cast<int16_t>(paging.rowsPerPage + i);
    item.hasThumb = (i != 1);
    slice.push_back(item);
  }
  std::vector<fui::Rect> thumbRects(slice.size(), fui::Rect{0, 0, 0, 0});

  toybox::Interactions interactions;
  const fui::InputSnapshot noInput;
  toybox::Frame frame(target, dev, noInput, interactions);
  toybox::Screen screen(frame, tokens);

  eenkui::LibraryModel model;
  model.items = slice.data();
  model.count = static_cast<int>(slice.size());
  model.page = 1;
  model.pageCount = paging.pageCount;
  model.outThumbRects = thumbRects.data();
  eenkui::buildLibrary(screen, model);

  CHECK(!interactions.overflowed());
  char expectedPage[16];
  std::snprintf(expectedPage, sizeof(expectedPage), "2/%d", paging.pageCount);
  const auto* pageLbl = target.findText(expectedPage);
  CHECK(pageLbl != nullptr && pageLbl->color == fui::Color::Black);

  CHECK(thumbRects[0].width == eenkui::kLibraryThumbSize && thumbRects[0].height == eenkui::kLibraryThumbSize);
  CHECK(thumbRects[1].width == 0 && thumbRects[1].height == 0);
  CHECK(thumbRects[2].width == eenkui::kLibraryThumbSize && thumbRects[2].height == eenkui::kLibraryThumbSize);

  // Tapping directly on Story A's thumbnail still opens Story A.
  {
    const auto ev = tap(interactions, static_cast<int16_t>(thumbRects[0].x + thumbRects[0].width / 2),
                        static_cast<int16_t>(thumbRects[0].y + thumbRects[0].height / 2));
    CHECK(ev.action == eenkui::ActionOpenStory);
    CHECK(ev.value == paging.rowsPerPage);
  }

  const auto* rowB = target.findText("Story B");
  CHECK(rowB != nullptr);
  if (rowB) {
    const auto ev = tap(interactions, static_cast<int16_t>(rowB->rect.x + 20),
                        static_cast<int16_t>(rowB->rect.y + rowB->rect.height / 2));
    CHECK(ev.action == eenkui::ActionOpenStory);
    CHECK(ev.value == paging.rowsPerPage + 1);
  }

  const auto* page1 = target.findText("1");
  CHECK(page1 != nullptr);
  if (page1) {
    const auto ev = tap(interactions, static_cast<int16_t>(page1->rect.x + page1->rect.width / 2),
                        static_cast<int16_t>(page1->rect.y + page1->rect.height / 2));
    CHECK(ev.action == eenkui::ActionGoToPage);
    CHECK(ev.value == 0);
  }
}

void testStoryMenuBottomDrawer() {
  const fui::InputSnapshot noInput;
  const fui::ThemeTokens tokens = sampleUiTheme();

  // >1 checkpoints -> "Rewind to..." submenu row.
  {
    FakeTarget target;
    toybox::Interactions interactions;
    toybox::Frame frame(target, x4ProDevice(), noInput, interactions);
    toybox::Screen screen(frame, tokens);

    eenkui::StoryMenuModel model;
    model.storyTitle = "The Intercept";
    model.checkpointCount = 3;
    model.storyEnded = false;
    eenkui::buildStoryMenu(screen, model);

    CHECK(!interactions.overflowed());
    const auto* title = target.findText("The Intercept");
    const auto* rewindList = target.findText("Rewind to...");
    const auto* settings = target.findText("Settings");
    const auto* restart = target.findText("Restart Story");
    const auto* lib = target.findText("Story Library");
    CHECK(title != nullptr && rewindList != nullptr && settings != nullptr && restart != nullptr && lib != nullptr);
    CHECK(target.findText("Rewind to last checkpoint") == nullptr);
    // Bottom drawer sits in the lower half of the 800px screen.
    CHECK(title != nullptr && title->rect.y > 300);

    // Tapping the live story above the bottom drawer dispatches ActionDismissDrawer.
    CHECK(tap(interactions, 240, 100).action == eenkui::ActionDismissDrawer);

    if (settings) {
      const auto ev = tap(interactions, static_cast<int16_t>(settings->rect.x + 20),
                          static_cast<int16_t>(settings->rect.y + settings->rect.height / 2));
      CHECK(ev.action == eenkui::ActionStoryMenu);
      CHECK(ev.value == eenkui::MenuRowSettings);
    }
    if (rewindList) {
      const auto ev = tap(interactions, static_cast<int16_t>(rewindList->rect.x + 20),
                          static_cast<int16_t>(rewindList->rect.y + rewindList->rect.height / 2));
      CHECK(ev.action == eenkui::ActionStoryMenu);
      CHECK(ev.value == eenkui::MenuRowRewindList);
    }
    if (lib) {
      const auto ev = tap(interactions, static_cast<int16_t>(lib->rect.x + 20),
                          static_cast<int16_t>(lib->rect.y + lib->rect.height / 2));
      CHECK(ev.action == eenkui::ActionStoryMenu);
      CHECK(ev.value == eenkui::MenuRowLibrary);
    }
  }

  // Exactly 1 checkpoint (e.g. autosave only) -> "Rewind to last checkpoint".
  {
    FakeTarget target;
    toybox::Interactions interactions;
    toybox::Frame frame(target, x4ProDevice(), noInput, interactions);
    toybox::Screen screen(frame, tokens);

    eenkui::StoryMenuModel model;
    model.storyTitle = "The Intercept";
    model.checkpointCount = 1;
    eenkui::buildStoryMenu(screen, model);

    CHECK(!interactions.overflowed());
    const auto* rewindLast = target.findText("Rewind to last checkpoint");
    CHECK(rewindLast != nullptr);
    CHECK(target.findText("Rewind to...") == nullptr);
    if (rewindLast) {
      const auto ev = tap(interactions, static_cast<int16_t>(rewindLast->rect.x + 20),
                          static_cast<int16_t>(rewindLast->rect.y + rewindLast->rect.height / 2));
      CHECK(ev.action == eenkui::ActionStoryMenu);
      CHECK(ev.value == eenkui::MenuRowRewindLast);
    }
  }

  // 0 checkpoints -> rewind row omitted.
  {
    FakeTarget targetNoCp;
    toybox::Interactions interNoCp;
    toybox::Frame frameNoCp(targetNoCp, x4ProDevice(), noInput, interNoCp);
    toybox::Screen screenNoCp(frameNoCp, tokens);

    eenkui::StoryMenuModel model;
    model.storyTitle = "The Intercept";
    model.checkpointCount = 0;
    eenkui::buildStoryMenu(screenNoCp, model);
    CHECK(targetNoCp.findText("Rewind to...") == nullptr);
    CHECK(targetNoCp.findText("Rewind to last checkpoint") == nullptr);
  }
}

void testCheckpointsDrawer() {
  const fui::ThemeTokens tokens = sampleUiTheme();
  {
    FakeTarget target;
    toybox::Interactions interactions;
    const fui::InputSnapshot noInput;
    toybox::Frame frame(target, x4ProDevice(), noInput, interactions);
    toybox::Screen screen(frame, tokens);

    eenkui::CheckpointsModel model;
    eenkui::buildCheckpoints(screen, model);

    CHECK(!interactions.overflowed());
    CHECK(target.findText("Rewind to...") != nullptr);
    CHECK(target.findText("No checkpoints saved yet.") != nullptr);
    CHECK(tap(interactions, 240, 100).action == eenkui::ActionDismissDrawer);
  }

  {
    FakeTarget target;
    const fui::DeviceContext dev = x4ProDevice();
    const int visibleRows = eenkui::checkpointsVisibleRowsFor(dev, target, tokens);
    CHECK(visibleRows >= 4);

    std::vector<std::string> labels;
    std::vector<fui::ListItem> items;
    labels.reserve(18);
    items.reserve(18);
    for (int i = 0; i < 18; ++i) {
      labels.push_back(i == 0 ? "Last Checkpoint" : ("Chapter " + std::to_string(i)));
      fui::ListItem item;
      item.label = labels.back().c_str();
      item.actionValue = static_cast<int16_t>(100 + i);
      items.push_back(item);
    }

    toybox::Interactions interactions;
    const fui::InputSnapshot noInput;
    toybox::Frame frame(target, dev, noInput, interactions);
    toybox::Screen screen(frame, tokens);

    eenkui::CheckpointsModel model;
    model.items = items.data();
    model.count = static_cast<int>(items.size());
    model.topIndex = 0;
    eenkui::buildCheckpoints(screen, model);

    CHECK(!interactions.overflowed());
    CHECK(target.findText("Rewind to...") != nullptr);
    // Right-aligned page counter shown when list overflows; no bottom page buttons.
    char expectedPage[16];
    const int totalPages = (18 + visibleRows - 1) / visibleRows;
    std::snprintf(expectedPage, sizeof(expectedPage), "1/%d", totalPages);
    CHECK(target.findText(expectedPage) != nullptr);
    CHECK(target.findText("2") == nullptr);

    // Native vertical scrollbar thumb/track drawn along the right edge.
    bool sawRightScrollbar = false;
    for (const auto& f : target.fills) {
      if (f.x >= dev.width - 20 && f.width <= 10 && f.height >= 20) {
        sawRightScrollbar = true;
        break;
      }
    }
    CHECK(sawRightScrollbar);

    const auto* cp2 = target.findText("Chapter 2");
    CHECK(cp2 != nullptr);
    if (cp2) {
      const auto ev = tap(interactions, static_cast<int16_t>(cp2->rect.x + 20),
                          static_cast<int16_t>(cp2->rect.y + cp2->rect.height / 2));
      CHECK(ev.action == eenkui::ActionRewindCheckpoint);
      CHECK(ev.value == 102);
    }

    // Advancing topIndex scrolls to later chapters and updates page counter.
    FakeTarget scrolledTarget;
    toybox::Interactions scrolledInter;
    toybox::Frame scrolledFrame(scrolledTarget, dev, noInput, scrolledInter);
    toybox::Screen scrolledScreen(scrolledFrame, tokens);
    model.topIndex = visibleRows;
    eenkui::buildCheckpoints(scrolledScreen, model);
    std::snprintf(expectedPage, sizeof(expectedPage), "2/%d", totalPages);
    CHECK(scrolledTarget.findText(expectedPage) != nullptr);
    CHECK(scrolledTarget.findText("Last Checkpoint") == nullptr);
  }
}

void testSettingsDrawer() {
  FakeTarget target;
  toybox::Interactions interactions;
  const fui::InputSnapshot noInput;
  const fui::ThemeTokens tokens = sampleUiTheme();
  toybox::Frame frame(target, x4ProDevice(), noInput, interactions);
  toybox::Screen screen(frame, tokens);

  eenkui::SettingsModel model;
  model.fontSizeValue = "Large";
  model.marginsValue = "Wide";
  model.storyFontValue = "Device";
  eenkui::buildSettings(screen, model);

  CHECK(!interactions.overflowed());
  CHECK(target.findText("Settings") != nullptr);
  const auto* fontRow = target.findText("Font Size");
  const auto* marginsRow = target.findText("Margins");
  const auto* storyFontRow = target.findText("Story Font");
  CHECK(fontRow != nullptr && marginsRow != nullptr && storyFontRow != nullptr);

  if (marginsRow) {
    const auto ev = tap(interactions, static_cast<int16_t>(marginsRow->rect.x + 20),
                        static_cast<int16_t>(marginsRow->rect.y + marginsRow->rect.height / 2));
    CHECK(ev.action == eenkui::ActionToggleSetting);
    CHECK(ev.value == eenkui::SettingMargins);
  }
  CHECK(tap(interactions, 240, 100).action == eenkui::ActionDismissDrawer);
}

void testConfirmRestartDrawer() {
  FakeTarget target;
  toybox::Interactions interactions;
  const fui::InputSnapshot noInput;
  const fui::ThemeTokens tokens = sampleUiTheme();
  toybox::Frame frame(target, x4ProDevice(), noInput, interactions);
  toybox::Screen screen(frame, tokens);

  eenkui::ConfirmModel model;
  eenkui::buildConfirmRestart(screen, model);

  CHECK(!interactions.overflowed());
  const auto* restart = target.findText("Restart");
  const auto* cancel = target.findText("Cancel");
  CHECK(restart != nullptr && cancel != nullptr);
  if (restart) {
    const auto ev = tap(interactions, static_cast<int16_t>(restart->rect.x + restart->rect.width / 2),
                        static_cast<int16_t>(restart->rect.y + restart->rect.height / 2));
    CHECK(ev.action == eenkui::ActionConfirmRestart);
  }
  if (cancel) {
    const auto ev = tap(interactions, static_cast<int16_t>(cancel->rect.x + cancel->rect.width / 2),
                        static_cast<int16_t>(cancel->rect.y + cancel->rect.height / 2));
    CHECK(ev.action == eenkui::ActionCancelRestart);
  }
  CHECK(tap(interactions, 240, 100).action == eenkui::ActionDismissDrawer);
}

void testConfirmRewindDrawer() {
  FakeTarget target;
  toybox::Interactions interactions;
  const fui::InputSnapshot noInput;
  const fui::ThemeTokens tokens = sampleUiTheme();
  toybox::Frame frame(target, x4ProDevice(), noInput, interactions);
  toybox::Screen screen(frame, tokens);

  eenkui::ConfirmModel model;
  model.title = "Confirm Rewind";
  model.message = "Are you sure you want to rewind to the last checkpoint?";
  model.submessage = "Current progress will be lost.";
  model.confirmLabel = "Rewind";
  model.cancelLabel = "Cancel";
  model.confirmAction = eenkui::ActionConfirmRewind;
  model.cancelAction = eenkui::ActionCancelRewind;
  eenkui::buildConfirmDrawer(screen, model);

  CHECK(!interactions.overflowed());
  CHECK(target.findText("Confirm Rewind") != nullptr);
  CHECK(target.findText("Current progress will be lost.") != nullptr);
  const auto* rewindBtn = target.findText("Rewind");
  const auto* cancelBtn = target.findText("Cancel");
  CHECK(rewindBtn != nullptr && cancelBtn != nullptr);
  if (rewindBtn) {
    const auto ev = tap(interactions, static_cast<int16_t>(rewindBtn->rect.x + rewindBtn->rect.width / 2),
                        static_cast<int16_t>(rewindBtn->rect.y + rewindBtn->rect.height / 2));
    CHECK(ev.action == eenkui::ActionConfirmRewind);
  }
  if (cancelBtn) {
    const auto ev = tap(interactions, static_cast<int16_t>(cancelBtn->rect.x + cancelBtn->rect.width / 2),
                        static_cast<int16_t>(cancelBtn->rect.y + cancelBtn->rect.height / 2));
    CHECK(ev.action == eenkui::ActionCancelRewind);
  }
  CHECK(tap(interactions, 240, 100).action == eenkui::ActionDismissDrawer);
}

}  // namespace

int main() {
  testEmptyLibrary();
  testPagedLibraryAndHitRouting();
  testStoryMenuBottomDrawer();
  testSettingsDrawer();
  testCheckpointsDrawer();
  testConfirmRestartDrawer();
  testConfirmRewindDrawer();

  if (failures > 0) {
    std::printf("%d of %d screen check(s) failed\n", failures, checks);
    return 1;
  }
  std::printf("eenk screens: %d checks passed\n", checks);
  return 0;
}
