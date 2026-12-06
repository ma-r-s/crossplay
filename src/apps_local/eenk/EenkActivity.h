#pragma once

#include <eenk/EenkSave.h>
#include <eenk/EenkStory.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "../../activities/Activity.h"
#include "../ui/ToyboxScreen.h"
#include "EenkFontLoader.h"
#include "EenkLayout.h"
#include "EenkSerialServer.h"
#include "EenkSettings.h"

class EenkActivity final : public Activity {
 public:
  EenkActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  ~EenkActivity() override;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  uint32_t surfaceMeaning() const override;
  bool ownsSerialStream() const override;
  bool preventAutoSleep() override;

 private:
  enum class View : uint8_t {
    Library,
    Installing,
    Connected,
    Loading,
    Playing,
    StoryMenu,
    Settings,
    Checkpoints,
    ConfirmRestart,
    ConfirmRewind,
    Error,
  };

  struct LibraryEntry {
    std::string path;
    std::string title;   // folded for Toybox cuts
    std::string author;  // folded for Toybox cuts
    std::string mediaPath;
    eenk::ImageMeta thumb{};
    bool hasThumb = false;
  };

  struct CheckpointRow {
    size_t storeIndex = 0;
    std::string label;
    bool isUnnamed = false;
  };

  void scanLibrary();
  void queuePendingPackagesOrShowLibrary();
  void setLibraryPage(int page);
  void scrollCheckpointsBy(int deltaRows);
  void rebuildCheckpointsList();
  void openConfirmRewind(size_t storeIndex, const std::string& title, bool isUnnamed, bool fromList);
  void beginOpenStory(int storyIndex);
  bool loadStoryIntoPsram(const LibraryEntry& entry);
  void restoreSavedOrStartFresh();
  void startFreshStory();
  void executeTurn();
  void activateChoice(int choiceIndex);
  bool rewindToCheckpoint(size_t checkpointIndex);
  void saveMainProgressNow();
  void stageCheckpoint(const std::string& title, const std::vector<eenk::Paragraph>& history);
  void stageCheckpoint(const std::string& title, const std::deque<eenk::Paragraph>& history);
  int totalCheckpointCount() const;
  void writeSessionPath(const std::string& path);
  std::string readSessionPath();
  void loadSettings();
  void saveSettings();
  void applySettingsToOpenStory();
  void releaseStory();
  void returnToLibrary();
  int readerFontId() const;

  void routeToyboxInput();
  void routePlayerInput();

  View view_ = View::Library;
  std::vector<LibraryEntry> library_;
  int libraryPage_ = 0;
  int libraryRowsPerPage_ = 1;
  int libraryPageCount_ = 1;

  std::vector<CheckpointRow> checkpointRows_;
  int checkpointsTop_ = 0;
  int checkpointsVisibleRows_ = 1;
  int checkpointsSheetH_ = 0;

  size_t pendingRewindIndex_ = 0;
  std::string pendingRewindTitle_;
  std::string confirmRewindMessage_;
  std::string confirmRewindSubmessage_;
  bool pendingRewindIsUnnamed_ = false;
  bool confirmRewindFromList_ = false;

  int pendingStoryIndex_ = -1;
  int currentStoryIndex_ = -1;
  std::string currentStoryPath_;
  std::string currentTitle_;
  std::string errorMessage_;

  uint8_t* storyBuffer_ = nullptr;
  size_t storyBufferSize_ = 0;
  eenk::StoryMetadata currentMeta_{};
  std::string mediaPath_;
  eenk::MediaIndex mediaIndex_;
  eenkfont::StoryFontLoader storyFont_;
  eenksettings::Settings settings_;
  eenk::StoryRunner runner_;
  eenk::SaveStore saveStore_;
  eenklayout::StoryLayout layout_;

  std::vector<std::string> pendingPackages_;
  std::string installingLabel_;
  eenkserial::EenkSerialServer serialServer_;
  bool serialConnected_ = false;
  bool keepAwakeOneTick_ = false;
  bool saveDirty_ = false;
  bool hasStagedCheckpoint_ = false;

  toybox::Interactions interactions_;
  bool interactionsReady_ = false;
};
