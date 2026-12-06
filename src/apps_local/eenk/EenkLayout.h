#pragma once

// Single adapter over CrossPoint's lib/Epub ParsedText & TextBlock for the
// eenk story player surface. Kept in one file so upstream reader API changes
// only ever touch this adapter (crossplay_port_plan.md §6).

#include <GfxRenderer.h>
#include <eenk/EenkMarkup.h>
#include <eenk/EenkMeta.h>
#include <eenk/EenkPager.h>
#include <eenk/EenkStory.h>

#include <deque>
#include <memory>
#include <string>
#include <vector>

class TextBlock;

namespace eenklayout {

struct HitRect {
  int index = -1;
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;

  bool contains(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

struct LaidOutLine {
  std::unique_ptr<TextBlock> block;
  bool isOld = false;
  bool isImage = false;
  bool hasMediaBitmap = false;
  std::string imagePath;
  int imageHeight = 0;
  uint32_t imgOffset = 0;
  uint32_t imgW = 0;
  uint32_t imgH = 0;
  int drawW = 0;
  int drawH = 0;
  bool endOfParagraph = false;

  LaidOutLine();
  ~LaidOutLine();
  LaidOutLine(LaidOutLine&&) noexcept;
  LaidOutLine& operator=(LaidOutLine&&) noexcept;
};

struct LaidOutChoice {
  std::string plainText;
  std::vector<std::unique_ptr<TextBlock>> lines;
  int blockHeight = 0;

  LaidOutChoice();
  ~LaidOutChoice();
  LaidOutChoice(LaidOutChoice&&) noexcept;
  LaidOutChoice& operator=(LaidOutChoice&&) noexcept;
};

class StoryLayout {
 public:
  static constexpr size_t kMaxParagraphs = 120;
  static constexpr int kTopMargin = 20;
  static constexpr int kIndicatorBarHeight = 28;
  static constexpr int kParagraphGap = 10;
  static constexpr int kChoiceMarginY = 18;
  static constexpr int kChoicePadding = 10;
  static constexpr int kChoicePadX = 16;
  static constexpr int kChoicePadY = 14;
  static constexpr int kMinChoiceHeight = 50;

  StoryLayout() = default;
  ~StoryLayout();

  void clear();
  void markHistoryOld();
  void setMarginX(int marginPx) { baseMarginX_ = marginPx; }
  void setMediaSource(std::string mediaPath, const eenk::MediaIndex* mediaIndex) {
    mediaPath_ = std::move(mediaPath);
    mediaIndex_ = mediaIndex;
  }

  // Append newly produced turn paragraphs and lay them out incrementally.
  // Returns the number of laid-out visual lines added.
  int appendParagraphs(const GfxRenderer& renderer, int fontId, const std::vector<eenk::Paragraph>& incoming);

  // Replace stored history with restored logical paragraphs (from ENK3/ENK2 save)
  // and lay them out. Returns the number of non-old (latest turn) visual lines.
  int restoreParagraphs(const GfxRenderer& renderer, int fontId, const std::vector<eenk::Paragraph>& restored);

  // Replace current choice list (or set story-ended choices) and lay them out.
  void setChoices(const GfxRenderer& renderer, int fontId, const std::vector<eenk::ChoiceInfo>& choices);
  void setStoryEndedChoices(const GfxRenderer& renderer, int fontId);
  void clearChoices();

  // Re-layout all stored paragraphs & choices (e.g. after restoring a save or
  // changing font size).
  void relayoutAll(const GfxRenderer& renderer, int fontId);

  // Scroll / paging controls (delegated to eenk::EenkPager).
  void positionAfterTurn(const GfxRenderer& renderer, int fontId, int newVisualLines, bool hasNewChoices);
  bool pageDown(const GfxRenderer& renderer, int fontId);
  bool pageUp(const GfxRenderer& renderer, int fontId);

  int scrollY() const { return scrollY_; }
  int maxScrollY() const { return maxScrollY_; }
  bool choicesRevealed() const { return choicesRevealed_; }
  bool storyEnded() const { return storyEnded_; }
  size_t choiceCount() const { return choices_.size(); }
  const std::deque<eenk::Paragraph>& paragraphs() const { return paragraphs_; }

  // Shared geometry: called by BOTH render() and hit-testing in loop().
  std::vector<HitRect> visibleChoiceRects(const GfxRenderer& renderer, int fontId) const;

  // Render the full player surface (narrative lines, borderless square choice
  // boxes, and bottom continuation arrow when applicable). activeChoice >= 0
  // optionally renders that choice solid-inverted.
  void render(const GfxRenderer& renderer, int fontId, int activeChoice) const;

  // Draw just the tapped choice solid-inverted directly onto the existing
  // framebuffer (no full-page clear/redraw) for instant tap feedback.
  // Returns true if the choice was visible and drawn.
  bool drawChoiceSelected(const GfxRenderer& renderer, int fontId, int choiceIndex) const;

 private:
  struct Viewport {
    int marginX = 24;
    int contentWidth = 432;
    int bodyTop = kTopMargin;
    int bodyHeight = 752;
    int bottomBarY = 772;
  };

  Viewport computeViewport(const GfxRenderer& renderer) const;
  void layoutParagraph(const GfxRenderer& renderer, int fontId, const Viewport& vp, const eenk::Paragraph& p);
  void buildMetrics(const GfxRenderer& renderer, int fontId, std::vector<eenk::LineMetric>& outLines,
                    std::vector<int>& outOffsets, eenk::ChoiceListMetrics& outChoices) const;
  std::vector<HitRect> visibleChoiceRectsFromMetrics(const Viewport& vp, const std::vector<int>& offsets,
                                                     const eenk::ChoiceListMetrics& choiceMetrics) const;
  void updateMaxScrollY(const GfxRenderer& renderer, int fontId);
  bool isNarrativeEndReached(const GfxRenderer& renderer, int fontId) const;
  bool isAllChoicesVisible(const GfxRenderer& renderer, int fontId) const;
  void trimOldParagraphs(const GfxRenderer& renderer, int fontId);

  std::deque<eenk::Paragraph> paragraphs_;
  std::deque<size_t> paragraphLineCounts_;
  std::deque<LaidOutLine> lines_;
  std::vector<eenk::ChoiceInfo> rawChoices_;
  std::vector<LaidOutChoice> choices_;

  int baseMarginX_ = 24;
  std::string mediaPath_;
  const eenk::MediaIndex* mediaIndex_ = nullptr;

  bool storyEnded_ = false;
  bool choicesRevealed_ = true;
  int scrollY_ = 0;
  int maxScrollY_ = 0;
  eenk::PageHistory pageHistory_;
};

}  // namespace eenklayout
