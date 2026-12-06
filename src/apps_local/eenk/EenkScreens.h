#pragma once

// Freestanding FreeInkUI screen builders for the eenk interactive fiction app:
//   - Full-screen Story Library & status screens wearing CrossPoint's active
//     UITheme (passed via ThemeTokens into toybox::Screen).
//   - In-game Story Menu, Settings, Checkpoints, and Confirm Restart rendered
//     as CrossPoint UITheme bottom drawers directly over the live story page.
//
// No GfxRenderer, no Activity, no HalStorage, no inkcpp: compiled directly by
// host-tests/eenk/ against a fake DrawTarget to assert layout and hit-testing.

#include "../ui/ToyboxScreen.h"

namespace eenkui {

namespace fui = freeink::ui;

enum : fui::ActionId {
  ActionOpenStory = 1,  // value = absolute index in library
  ActionGoToPage = 2,   // value = 0-based page (library)
  ActionStoryMenu = 3,  // value = StoryMenuRow
  ActionConfirmRestart = 4,
  ActionCancelRestart = 5,
  ActionNoticeBack = 6,
  ActionRewindCheckpoint = 7,  // value = checkpoint index in SaveStore
  ActionToggleSetting = 8,     // value = SettingRowId
  ActionDismissDrawer = 9,     // tap on the story above the bottom drawer
  ActionConfirmRewind = 10,
  ActionCancelRewind = 11,
};

enum StoryMenuRow : int16_t {
  MenuRowRewindLast = 1,
  MenuRowRewindList = 2,
  MenuRowSettings = 3,
  MenuRowRestart = 4,
  MenuRowLibrary = 5,
};

enum SettingRowId : int16_t {
  SettingFontSize = 1,
  SettingMargins = 2,
  SettingOverrideFont = 3,
};

constexpr int16_t kLibraryThumbSize = 152;
constexpr int16_t kLibraryCardHeight = 154;  // 1px border + 152px 1:1 thumbnail + 1px border
constexpr int16_t kLibraryCardGap = 6;

struct LibraryPaging {
  int rowsPerPage = 1;
  int pageCount = 1;
};

struct LibraryItem {
  const char* title = nullptr;
  const char* author = nullptr;
  int16_t storyIndex = 0;
  bool hasThumb = false;
};

// Shared geometry for the paged story library. Exported so the Activity slices
// the exact number of rows buildLibrary() will render.
int16_t libraryRowHeight(const fui::DrawTarget& target, const fui::ThemeTokens& tokens);
fui::Rect libraryListBand(const fui::DeviceContext& device, const fui::ThemeTokens& tokens, bool hasPages);
LibraryPaging libraryPagingFor(const fui::DeviceContext& device, const fui::DrawTarget& target,
                               const fui::ThemeTokens& tokens, int totalStories);

// Scrollable list geometry for the "Rewind to..." bottom drawer.
int checkpointsVisibleRowsFor(const fui::DeviceContext& device, const fui::DrawTarget& target,
                              const fui::ThemeTokens& tokens);
int16_t checkpointsSheetHeight(const fui::DeviceContext& device, const fui::DrawTarget& target,
                               const fui::ThemeTokens& tokens, int totalCheckpoints);

struct LibraryModel {
  const char* title = "eenk";
  // Sliced to the current page only; item.storyIndex carries the absolute index.
  const LibraryItem* items = nullptr;
  int count = 0;
  int page = 0;
  int pageCount = 1;
  // Optional output buffer of length `count`: filled with each row's 1:1
  // thumbnail target rect (or an empty rect when `!items[i].hasThumb`).
  fui::Rect* outThumbRects = nullptr;
};

struct StoryMenuModel {
  const char* storyTitle = "Story";
  // 0 = omit rewind row, 1 = "Rewind to last checkpoint", >1 = "Rewind to..."
  int checkpointCount = 0;
  bool storyEnded = false;
};

struct ConfirmModel {
  const char* title = "Restart Story";
  const char* message = "All progress in this story will be lost.";
  const char* submessage = nullptr;
  const char* confirmLabel = "Restart";
  const char* cancelLabel = "Cancel";
  fui::ActionId confirmAction = ActionConfirmRestart;
  fui::ActionId cancelAction = ActionCancelRestart;
};

struct StatusModel {
  const char* title = "eenk";
  const char* headline = "Loading";
  const char* message = nullptr;
  const char* actionLabel = nullptr;
  fui::ActionId action = fui::NO_ACTION;
};

struct CheckpointsModel {
  const char* title = "Rewind to...";
  // Full list of checkpoints; item.actionValue carries checkpoint index in SaveStore.
  const fui::ListItem* items = nullptr;
  int count = 0;
  int topIndex = 0;
};

struct SettingsModel {
  const char* title = "Settings";
  const char* fontSizeValue = "System";
  const char* marginsValue = "Normal";
  const char* storyFontValue = "Story";
};

void buildLibrary(toybox::Screen& screen, const LibraryModel& model);
void buildStoryMenu(toybox::Screen& screen, const StoryMenuModel& model);
void buildSettings(toybox::Screen& screen, const SettingsModel& model);
void buildCheckpoints(toybox::Screen& screen, const CheckpointsModel& model);
void buildConfirmDrawer(toybox::Screen& screen, const ConfirmModel& model);
void buildConfirmRestart(toybox::Screen& screen, const ConfirmModel& model);
void buildStatus(toybox::Screen& screen, const StatusModel& model);

}  // namespace eenkui
