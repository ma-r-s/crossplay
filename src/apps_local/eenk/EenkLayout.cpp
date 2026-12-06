#include "EenkLayout.h"

#include <Epub/ParsedText.h>
#include <Epub/blocks/BlockStyle.h>
#include <Epub/blocks/TextBlock.h>
#include <HalStorage.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "fontIds.h"

namespace eenklayout {

LaidOutLine::LaidOutLine() = default;
LaidOutLine::~LaidOutLine() = default;
LaidOutLine::LaidOutLine(LaidOutLine&&) noexcept = default;
LaidOutLine& LaidOutLine::operator=(LaidOutLine&&) noexcept = default;

LaidOutChoice::LaidOutChoice() = default;
LaidOutChoice::~LaidOutChoice() = default;
LaidOutChoice::LaidOutChoice(LaidOutChoice&&) noexcept = default;
LaidOutChoice& LaidOutChoice::operator=(LaidOutChoice&&) noexcept = default;

namespace {

EpdFontFamily::Style toEpdStyle(const eenk::TextStyle style) {
  switch (style) {
    case eenk::TextStyle::Bold:
      return EpdFontFamily::BOLD;
    case eenk::TextStyle::Italic:
      return EpdFontFamily::ITALIC;
    case eenk::TextStyle::BoldItalic:
      return EpdFontFamily::BOLD_ITALIC;
    default:
      return EpdFontFamily::REGULAR;
  }
}

// Feed a styled run list into CrossPoint's ParsedText, splitting on explicit
// '\n' (<br>) breaks into separate logical sub-paragraphs so each break starts
// a fresh line while preserving inline bold/italic runs across word boundaries.
void wrapStyledRuns(const GfxRenderer& renderer, const int fontId, const int maxWidth,
                    const std::vector<eenk::StyledRun>& runs,
                    const std::function<void(std::unique_ptr<TextBlock>)>& emitLine) {
  BlockStyle blockStyle;
  blockStyle.alignment = CssTextAlign::Left;
  // Leave textAlignDefined=false so ParsedText auto-right-aligns RTL paragraphs
  // (Arabic/Hebrew) while keeping LTR paragraphs left-aligned.
  blockStyle.textAlignDefined = false;

  auto makeParsed = [&]() {
    auto p = makeUniqueNoThrow<ParsedText>(/*hyphenationEnabled=*/false, /*focusReadingEnabled=*/false, blockStyle,
                                           /*paragraphIndentSpaces=*/0);
    if (p) p->suppressFirstLineIndent();
    return p;
  };

  auto parsed = makeParsed();
  if (!parsed) return;

  auto flushSegment = [&]() {
    if (!parsed || parsed->isEmpty()) return;
    parsed->layoutAndExtractLines(
        renderer, fontId, static_cast<uint16_t>(maxWidth > 0 ? maxWidth : 1),
        [&](std::unique_ptr<TextBlock> tb, uint32_t) { emitLine(std::move(tb)); },
        /*includeLastLine=*/true);
    parsed = makeParsed();
  };

  bool attachNext = false;
  for (const auto& run : runs) {
    const EpdFontFamily::Style epdStyle = toEpdStyle(run.style);
    const std::string& text = run.text;
    size_t i = 0;
    while (i < text.size()) {
      if (text[i] == '\n') {
        flushSegment();
        if (!parsed) return;
        attachNext = false;
        ++i;
        continue;
      }
      if (text[i] == ' ' || text[i] == '\t' || text[i] == '\r') {
        attachNext = false;
        while (i < text.size() && (text[i] == ' ' || text[i] == '\t' || text[i] == '\r')) ++i;
        continue;
      }
      size_t start = i;
      while (i < text.size() && text[i] != ' ' && text[i] != '\t' && text[i] != '\r' && text[i] != '\n') {
        ++i;
      }
      std::string token = text.substr(start, i - start);
      const bool attach = attachNext && !parsed->isEmpty();
      parsed->addWord(std::move(token), epdStyle, /*underline=*/false, /*attachToPrevious=*/attach,
                      /*visibleTextOffset=*/0, /*linkId=*/0, /*sizeSlot=*/0, /*noSpaceBefore=*/attach);
      attachNext = true;  // if the next run starts without whitespace, glue it to this word
    }
  }
  flushSegment();
}

// Very light 1-in-8 dot tint (12.5% ink) for borderless muted choice boxes on
// monochrome e-ink: reads as a quiet light-gray block without heavy chrome.
// Operates byte-wise directly on the Portrait framebuffer (0 = black, 1 = white)
// to avoid tens of thousands of per-pixel drawPixel calls per frame.
void fillMutedSquare(const GfxRenderer& renderer, const int x, const int y, const int w, const int h) {
  const int sw = renderer.getScreenWidth();
  const int sh = renderer.getScreenHeight();
  const int x0 = std::max(0, x);
  const int y0 = std::max(0, y);
  const int x1 = std::min(sw, x + w);
  const int y1 = std::min(sh, y + h);
  if (x0 >= x1 || y0 >= y1) return;

  uint8_t* fb = renderer.getFrameBuffer();
  const int panelH = renderer.getDisplayHeight();
  const int panelStride = renderer.getDisplayWidthBytes();
  if (fb != nullptr && renderer.getOrientation() == GfxRenderer::Portrait && panelH >= sw && panelStride > 0 &&
      renderer.getBufferSize() >= static_cast<size_t>(panelH) * static_cast<size_t>(panelStride)) {
    const int phyX0 = y0;
    const int phyX1 = y1 - 1;
    const int phyY0 = panelH - x1;
    const int phyY1 = panelH - 1 - x0;
    const int byteStart = phyX0 >> 3;
    const int byteEnd = phyX1 >> 3;
    const uint8_t headMask = static_cast<uint8_t>(0xFFu >> (phyX0 & 7));
    const uint8_t tailMask = static_cast<uint8_t>(0xFFu << (7 - (phyX1 & 7)));

    for (int phyY = phyY0; phyY <= phyY1; ++phyY) {
      const int lx = panelH - 1 - phyY;
      const int mx = lx & 3;
      if (mx != 0 && mx != 2) continue;
      // Dots at (lx%4==0, ly%4==0) -> bits 0,4 (0x88) and (lx%4==2, ly%4==2) -> bits 2,6 (0x22).
      const uint8_t dotMask = (mx == 0) ? 0x88u : 0x22u;
      uint8_t* row = fb + static_cast<size_t>(phyY) * static_cast<size_t>(panelStride);
      if (byteStart == byteEnd) {
        row[byteStart] &= static_cast<uint8_t>(~(dotMask & headMask & tailMask));
      } else {
        row[byteStart] &= static_cast<uint8_t>(~(dotMask & headMask));
        const uint8_t invMask = static_cast<uint8_t>(~dotMask);
        for (int b = byteStart + 1; b < byteEnd; ++b) {
          row[b] &= invMask;
        }
        row[byteEnd] &= static_cast<uint8_t>(~(dotMask & tailMask));
      }
    }
    return;
  }

  for (int py = y0; py < y1; ++py) {
    const int my = py & 3;
    if (my != 0 && my != 2) continue;
    const int phase = my;  // (0,0) and (2,2) on a 4x4 tile -> 2/16 = 12.5%
    for (int px = x0; px < x1; ++px) {
      if ((px & 3) == phase) {
        renderer.drawPixel(px, py, true);
      }
    }
  }
}

// Quiet centered downward chevron at the bottom when more content lies below.
void drawBottomChevron(const GfxRenderer& renderer, const int cx, const int topY) {
  constexpr int kHalfW = 8;
  constexpr int kDepth = 6;
  renderer.drawLine(cx - kHalfW, topY, cx, topY + kDepth, true);
  renderer.drawLine(cx, topY + kDepth, cx + kHalfW, topY, true);
  renderer.drawLine(cx - kHalfW, topY + 1, cx, topY + kDepth + 1, true);
  renderer.drawLine(cx, topY + kDepth + 1, cx + kHalfW, topY + 1, true);
}

// Light 2x2 checkerboard knock-out over a drawn rect so previous-turn text
// looks visibly recessed on monochrome e-ink without modifying GfxRenderer.
// Operates byte-wise directly on the Portrait framebuffer (setting bits to 1 = white).
void dimRegionHalftone(const GfxRenderer& renderer, const int x, const int y, const int w, const int h) {
  const int sw = renderer.getScreenWidth();
  const int sh = renderer.getScreenHeight();
  const int x0 = std::max(0, x);
  const int y0 = std::max(0, y);
  const int x1 = std::min(sw, x + w);
  const int y1 = std::min(sh, y + h);
  if (x0 >= x1 || y0 >= y1) return;

  uint8_t* fb = renderer.getFrameBuffer();
  const int panelH = renderer.getDisplayHeight();
  const int panelStride = renderer.getDisplayWidthBytes();
  if (fb != nullptr && renderer.getOrientation() == GfxRenderer::Portrait && panelH >= sw && panelStride > 0 &&
      renderer.getBufferSize() >= static_cast<size_t>(panelH) * static_cast<size_t>(panelStride)) {
    const int phyX0 = y0;
    const int phyX1 = y1 - 1;
    const int phyY0 = panelH - x1;
    const int phyY1 = panelH - 1 - x0;
    const int byteStart = phyX0 >> 3;
    const int byteEnd = phyX1 >> 3;
    const uint8_t headMask = static_cast<uint8_t>(0xFFu >> (phyX0 & 7));
    const uint8_t tailMask = static_cast<uint8_t>(0xFFu << (7 - (phyX1 & 7)));

    for (int phyY = phyY0; phyY <= phyY1; ++phyY) {
      const int lx = panelH - 1 - phyY;
      // Knock out 2x2 cells where (((lx >> 1) + (ly >> 1)) & 1) != 0:
      // lxBit==0 -> ly bits 2,3,6,7 (0x33); lxBit==1 -> ly bits 0,1,4,5 (0xCC).
      const uint8_t whiteMask = ((lx >> 1) & 1) ? 0xCCu : 0x33u;
      uint8_t* row = fb + static_cast<size_t>(phyY) * static_cast<size_t>(panelStride);
      if (byteStart == byteEnd) {
        row[byteStart] |= static_cast<uint8_t>(whiteMask & headMask & tailMask);
      } else {
        row[byteStart] |= static_cast<uint8_t>(whiteMask & headMask);
        for (int b = byteStart + 1; b < byteEnd; ++b) {
          row[b] |= whiteMask;
        }
        row[byteEnd] |= static_cast<uint8_t>(whiteMask & tailMask);
      }
    }
    return;
  }

  for (int py = y0; py < y1; ++py) {
    const int rowBit = (py >> 1) & 1;
    for (int px = x0; px < x1; ++px) {
      if ((((px >> 1) + rowBit) & 1) != 0) {
        renderer.drawPixel(px, py, false);
      }
    }
  }
}

// Stream a 1-bpp MSB-first image (bit==0 = black ink, bit==1 = white paper)
// from an ENKM .media sidecar file and plot pixels via GfxRenderer::drawPixel
// so every panel orientation and optional downscaling work identically.
bool drawMediaBitmap(const GfxRenderer& renderer, const std::string& mediaPath, const uint32_t offset,
                     const uint32_t imgW, const uint32_t imgH, const int drawX, const int drawY, const int drawW,
                     const int drawH, const bool dimOld) {
  if (mediaPath.empty() || imgW == 0 || imgH == 0 || drawW <= 0 || drawH <= 0) return false;
  HalFile file;
  if (!Storage.openFileForRead("EENKIMG", mediaPath.c_str(), file)) return false;

  const size_t rowBytes = (static_cast<size_t>(imgW) + 7u) / 8u;
  if (rowBytes == 0 || rowBytes > 512) {
    file.close();
    return false;
  }

  constexpr size_t kChunkBytes = 2048;
  const int rowsPerChunk = std::max(1, static_cast<int>(kChunkBytes / rowBytes));
  std::unique_ptr<uint8_t[]> buf(new (std::nothrow) uint8_t[static_cast<size_t>(rowsPerChunk) * rowBytes]);
  if (!buf) {
    file.close();
    return false;
  }

  const bool unscaled = (static_cast<int>(imgW) == drawW && static_cast<int>(imgH) == drawH);
  if (unscaled) {
    if (!file.seek(offset)) {
      file.close();
      return false;
    }
    int row = 0;
    while (row < drawH) {
      const int batch = std::min(rowsPerChunk, drawH - row);
      const size_t want = static_cast<size_t>(batch) * rowBytes;
      if (file.read(buf.get(), want) != static_cast<int>(want)) break;
      for (int r = 0; r < batch; ++r) {
        const uint8_t* srcRow = buf.get() + static_cast<size_t>(r) * rowBytes;
        const int py = drawY + row + r;
        const int rowBit = (py >> 1) & 1;
        for (int c = 0; c < drawW; ++c) {
          const bool isInk = ((srcRow[c >> 3] >> (7 - (c & 7))) & 1u) == 0u;
          if (!isInk) continue;
          const int px = drawX + c;
          if (dimOld && ((((px >> 1) + rowBit) & 1) != 0)) continue;
          renderer.drawPixel(px, py, true);
        }
      }
      row += batch;
    }
  } else {
    // Downscaled: read each needed source row once.
    int lastSrcRow = -1;
    for (int dy = 0; dy < drawH; ++dy) {
      const int sy = static_cast<int>((static_cast<uint64_t>(dy) * imgH) / static_cast<uint64_t>(drawH));
      if (sy != lastSrcRow) {
        const uint32_t rowOff = offset + static_cast<uint32_t>(sy) * static_cast<uint32_t>(rowBytes);
        if (!file.seek(rowOff) || file.read(buf.get(), rowBytes) != static_cast<int>(rowBytes)) break;
        lastSrcRow = sy;
      }
      const int py = drawY + dy;
      const int rowBit = (py >> 1) & 1;
      for (int dx = 0; dx < drawW; ++dx) {
        const int sx = static_cast<int>((static_cast<uint64_t>(dx) * imgW) / static_cast<uint64_t>(drawW));
        const bool isInk = ((buf[static_cast<size_t>(sx) >> 3] >> (7 - (sx & 7))) & 1u) == 0u;
        if (!isInk) continue;
        const int px = drawX + dx;
        if (dimOld && ((((px >> 1) + rowBit) & 1) != 0)) continue;
        renderer.drawPixel(px, py, true);
      }
    }
  }

  file.close();
  return true;
}

}  // namespace

StoryLayout::~StoryLayout() = default;

void StoryLayout::clear() {
  paragraphs_.clear();
  paragraphLineCounts_.clear();
  lines_.clear();
  rawChoices_.clear();
  choices_.clear();
  storyEnded_ = false;
  choicesRevealed_ = true;
  scrollY_ = 0;
  maxScrollY_ = 0;
  pageHistory_.clear();
}

void StoryLayout::markHistoryOld() {
  for (auto& p : paragraphs_) p.isOld = true;
  for (auto& l : lines_) l.isOld = true;
}

StoryLayout::Viewport StoryLayout::computeViewport(const GfxRenderer& renderer) const {
  int viewTop = 0, viewRight = 0, viewBottom = 0, viewLeft = 0;
  renderer.getOrientedViewableTRBL(&viewTop, &viewRight, &viewBottom, &viewLeft);

  const int sw = renderer.getScreenWidth();
  const int sh = renderer.getScreenHeight();

  Viewport vp;
  vp.marginX = baseMarginX_ + std::max(viewLeft, viewRight);
  vp.contentWidth = std::max(120, sw - 2 * vp.marginX);
  vp.bodyTop = viewTop + kTopMargin;
  vp.bottomBarY = sh - viewBottom - kIndicatorBarHeight;
  vp.bodyHeight = std::max(120, vp.bottomBarY - vp.bodyTop);
  return vp;
}

void StoryLayout::layoutParagraph(const GfxRenderer& renderer, const int fontId, const Viewport& vp,
                                  const eenk::Paragraph& p) {
  if (p.isImage) {
    LaidOutLine line;
    line.isOld = p.isOld;
    line.isImage = true;
    line.imagePath = p.imagePath;
    line.endOfParagraph = true;

    eenk::ImageMeta meta{};
    if (mediaIndex_ != nullptr && !mediaPath_.empty() && mediaIndex_->lookup(p.imagePath.c_str(), meta) &&
        meta.width > 0 && meta.height > 0) {
      int dw = static_cast<int>(meta.width);
      int dh = static_cast<int>(meta.height);
      const int maxW = vp.contentWidth;
      const int maxH = std::max(80, vp.bodyHeight - 16);
      if (dw > maxW) {
        dh = std::max(1, static_cast<int>((static_cast<int64_t>(dh) * maxW) / dw));
        dw = maxW;
      }
      if (dh > maxH) {
        dw = std::max(1, static_cast<int>((static_cast<int64_t>(dw) * maxH) / dh));
        dh = maxH;
      }
      line.hasMediaBitmap = true;
      line.imgOffset = meta.offset;
      line.imgW = meta.width;
      line.imgH = meta.height;
      line.drawW = dw;
      line.drawH = dh;
      line.imageHeight = dh + 8;
    } else {
      line.imageHeight = 44;
    }
    lines_.push_back(std::move(line));
    paragraphLineCounts_.push_back(1);
    return;
  }

  if (p.runs.empty()) {
    LaidOutLine line;
    line.isOld = p.isOld;
    line.endOfParagraph = true;
    lines_.push_back(std::move(line));
    paragraphLineCounts_.push_back(1);
    return;
  }

  const size_t before = lines_.size();
  wrapStyledRuns(renderer, fontId, vp.contentWidth, p.runs, [&](std::unique_ptr<TextBlock> tb) {
    LaidOutLine line;
    line.block = std::move(tb);
    line.isOld = p.isOld;
    line.endOfParagraph = false;
    lines_.push_back(std::move(line));
  });
  const size_t produced = lines_.size() - before;
  if (produced > 0) {
    lines_.back().endOfParagraph = true;
  }
  paragraphLineCounts_.push_back(produced);
}

void StoryLayout::trimOldParagraphs(const GfxRenderer& renderer, const int fontId) {
  if (paragraphs_.size() <= kMaxParagraphs) return;
  const int lineH = std::max(16, renderer.getLineHeight(fontId));
  int removedHeight = 0;
  while (paragraphs_.size() > kMaxParagraphs && paragraphs_.front().isOld) {
    paragraphs_.pop_front();
    if (!paragraphLineCounts_.empty()) {
      size_t count = paragraphLineCounts_.front();
      paragraphLineCounts_.pop_front();
      while (count > 0 && !lines_.empty()) {
        const auto& l = lines_.front();
        const int drawH = l.isImage ? l.imageHeight : lineH;
        removedHeight += drawH + (l.endOfParagraph ? kParagraphGap : 0);
        lines_.pop_front();
        --count;
      }
    }
  }
  if (removedHeight > 0) {
    scrollY_ = std::max(0, scrollY_ - removedHeight);
    pageHistory_.clear();
  }
}

int StoryLayout::appendParagraphs(const GfxRenderer& renderer, const int fontId,
                                  const std::vector<eenk::Paragraph>& incoming) {
  const Viewport vp = computeViewport(renderer);
  const size_t beforeLines = lines_.size();
  for (const auto& p : incoming) {
    paragraphs_.push_back(p);
    layoutParagraph(renderer, fontId, vp, p);
  }
  const int added = static_cast<int>(lines_.size() - beforeLines);
  trimOldParagraphs(renderer, fontId);
  updateMaxScrollY(renderer, fontId);
  return added;
}

int StoryLayout::restoreParagraphs(const GfxRenderer& renderer, const int fontId,
                                   const std::vector<eenk::Paragraph>& restored) {
  clear();
  const Viewport vp = computeViewport(renderer);
  int newTurnLines = 0;
  for (const auto& p : restored) {
    paragraphs_.push_back(p);
    const size_t before = lines_.size();
    layoutParagraph(renderer, fontId, vp, p);
    if (!p.isOld) {
      newTurnLines += static_cast<int>(lines_.size() - before);
    }
  }
  trimOldParagraphs(renderer, fontId);
  updateMaxScrollY(renderer, fontId);
  return newTurnLines;
}

void StoryLayout::setChoices(const GfxRenderer& renderer, const int fontId,
                             const std::vector<eenk::ChoiceInfo>& choices) {
  storyEnded_ = false;
  rawChoices_ = choices;
  choices_.clear();

  const Viewport vp = computeViewport(renderer);
  const int lineH = std::max(16, renderer.getLineHeight(fontId));
  const int textW = std::max(80, vp.contentWidth - 2 * kChoicePadX);

  choices_.reserve(choices.size());
  for (const auto& c : choices) {
    LaidOutChoice lc;
    lc.plainText = c.rawText;
    wrapStyledRuns(renderer, fontId, textW, c.runs,
                   [&](std::unique_ptr<TextBlock> tb) { lc.lines.push_back(std::move(tb)); });
    const int numLines = std::max(1, static_cast<int>(lc.lines.size()));
    lc.blockHeight = std::max(kMinChoiceHeight, numLines * lineH + 2 * kChoicePadY);
    choices_.push_back(std::move(lc));
  }
  updateMaxScrollY(renderer, fontId);
}

void StoryLayout::setStoryEndedChoices(const GfxRenderer& renderer, const int fontId) {
  std::vector<eenk::ChoiceInfo> endChoices;
  auto makeChoice = [](const char* label) {
    eenk::ChoiceInfo ci;
    ci.rawText = label;
    ci.runs.emplace_back(label, eenk::TextStyle::Bold);
    return ci;
  };
  endChoices.push_back(makeChoice("PLAY AGAIN"));
  endChoices.push_back(makeChoice("STORY LIBRARY"));
  setChoices(renderer, fontId, endChoices);
  storyEnded_ = true;
}

void StoryLayout::clearChoices() {
  storyEnded_ = false;
  rawChoices_.clear();
  choices_.clear();
  choicesRevealed_ = false;
}

void StoryLayout::relayoutAll(const GfxRenderer& renderer, const int fontId) {
  const Viewport vp = computeViewport(renderer);
  lines_.clear();
  paragraphLineCounts_.clear();
  for (const auto& p : paragraphs_) {
    layoutParagraph(renderer, fontId, vp, p);
  }
  const bool wasEnded = storyEnded_;
  const auto savedRaw = rawChoices_;
  if (wasEnded) {
    setStoryEndedChoices(renderer, fontId);
  } else if (!savedRaw.empty()) {
    setChoices(renderer, fontId, savedRaw);
  } else {
    updateMaxScrollY(renderer, fontId);
  }
  pageHistory_.clear();
  if (scrollY_ > maxScrollY_) scrollY_ = maxScrollY_;
  if (scrollY_ < 0) scrollY_ = 0;
}

void StoryLayout::buildMetrics(const GfxRenderer& renderer, const int fontId, std::vector<eenk::LineMetric>& outLines,
                               std::vector<int>& outOffsets, eenk::ChoiceListMetrics& outChoices) const {
  const int lineH = std::max(16, renderer.getLineHeight(fontId));
  outLines.clear();
  outLines.reserve(lines_.size());
  for (const auto& l : lines_) {
    int drawH = l.isImage ? l.imageHeight : lineH;
    int totalH = drawH + (l.endOfParagraph ? kParagraphGap : 0);
    outLines.push_back({totalH, drawH});
  }
  outOffsets = eenk::buildLineStartOffsets(outLines);

  outChoices = eenk::ChoiceListMetrics{};
  if (!choices_.empty()) {
    outChoices.marginY = kChoiceMarginY + (storyEnded_ ? 32 : 0);
    outChoices.choicePadding = kChoicePadding;
    outChoices.blockHeights.reserve(choices_.size());
    int h = outChoices.marginY;
    for (size_t i = 0; i < choices_.size(); ++i) {
      if (i > 0) h += kChoicePadding;
      outChoices.blockHeights.push_back(choices_[i].blockHeight);
      h += choices_[i].blockHeight;
    }
    h += kChoicePadding;
    outChoices.totalHeight = h;
  }
}

void StoryLayout::updateMaxScrollY(const GfxRenderer& renderer, const int fontId) {
  const Viewport vp = computeViewport(renderer);
  std::vector<eenk::LineMetric> metrics;
  std::vector<int> offsets;
  eenk::ChoiceListMetrics choiceMetrics;
  buildMetrics(renderer, fontId, metrics, offsets, choiceMetrics);

  const int narrativeH = offsets.empty() ? 0 : offsets.back();
  const int totalH = narrativeH + (choicesRevealed_ ? choiceMetrics.totalHeight : 0);
  maxScrollY_ = std::max(0, totalH - vp.bodyHeight);
  if (scrollY_ > maxScrollY_) scrollY_ = maxScrollY_;
}

bool StoryLayout::isNarrativeEndReached(const GfxRenderer& renderer, const int fontId) const {
  const Viewport vp = computeViewport(renderer);
  std::vector<eenk::LineMetric> metrics;
  std::vector<int> offsets;
  eenk::ChoiceListMetrics choiceMetrics;
  buildMetrics(renderer, fontId, metrics, offsets, choiceMetrics);
  const int narrativeEnd = offsets.empty() ? 0 : offsets.back();
  return scrollY_ + vp.bodyHeight >= narrativeEnd - kParagraphGap;
}

bool StoryLayout::isAllChoicesVisible(const GfxRenderer& renderer, const int fontId) const {
  if (!choicesRevealed_ || choices_.empty()) return false;
  return scrollY_ >= maxScrollY_;
}

void StoryLayout::positionAfterTurn(const GfxRenderer& renderer, const int fontId, const int newVisualLines,
                                    const bool hasNewChoices) {
  pageHistory_.clear();
  const Viewport vp = computeViewport(renderer);
  std::vector<eenk::LineMetric> metrics;
  std::vector<int> offsets;
  eenk::ChoiceListMetrics choiceMetrics;
  buildMetrics(renderer, fontId, metrics, offsets, choiceMetrics);

  const int narrativeEnd = offsets.empty() ? 0 : offsets.back();
  // Start of the newly added turn lines (or 0 if this is the first turn).
  const size_t firstNewIdx = (newVisualLines > 0 && static_cast<size_t>(newVisualLines) <= lines_.size())
                                 ? lines_.size() - static_cast<size_t>(newVisualLines)
                                 : 0;
  const int newTurnStart = (firstNewIdx < offsets.size()) ? offsets[firstNewIdx] : 0;
  const int newTurnHeight = narrativeEnd - newTurnStart;

  if (hasNewChoices && newTurnHeight + choiceMetrics.totalHeight <= vp.bodyHeight) {
    // Whole new turn + choices fit together in one viewport: show them together!
    choicesRevealed_ = true;
    updateMaxScrollY(renderer, fontId);
    const int idealBottom = narrativeEnd + choiceMetrics.totalHeight - vp.bodyHeight;
    scrollY_ = std::clamp(std::max(0, idealBottom), 0, maxScrollY_);
    // Never push the start of the new turn off the top of the screen.
    if (scrollY_ > newTurnStart) {
      scrollY_ = std::max(0, newTurnStart);
    }
  } else if (newVisualLines > 0) {
    // Long turn: start cleanly at the first new line and hide choices until the
    // reader reaches the end of the narrative.
    choicesRevealed_ = false;
    updateMaxScrollY(renderer, fontId);
    scrollY_ = std::clamp(newTurnStart, 0, maxScrollY_);
  } else {
    choicesRevealed_ = true;
    updateMaxScrollY(renderer, fontId);
    scrollY_ = maxScrollY_;
  }
}

bool StoryLayout::pageDown(const GfxRenderer& renderer, const int fontId) {
  const Viewport vp = computeViewport(renderer);
  if (!choicesRevealed_) {
    if (isNarrativeEndReached(renderer, fontId)) {
      choicesRevealed_ = true;
      updateMaxScrollY(renderer, fontId);
      // Reveal choices cleanly: advance into choices if needed.
      std::vector<eenk::LineMetric> metrics;
      std::vector<int> offsets;
      eenk::ChoiceListMetrics choiceMetrics;
      buildMetrics(renderer, fontId, metrics, offsets, choiceMetrics);
      const int next =
          eenk::computeNextPageTop(scrollY_, maxScrollY_, vp.bodyHeight, true, metrics, offsets, choiceMetrics);
      if (next != scrollY_) {
        pageHistory_.push(scrollY_);
        scrollY_ = std::clamp(next, 0, maxScrollY_);
      }
      return true;
    }
  } else if (isAllChoicesVisible(renderer, fontId)) {
    return false;
  }

  if (scrollY_ >= maxScrollY_) return false;

  std::vector<eenk::LineMetric> metrics;
  std::vector<int> offsets;
  eenk::ChoiceListMetrics choiceMetrics;
  buildMetrics(renderer, fontId, metrics, offsets, choiceMetrics);
  const int next =
      eenk::computeNextPageTop(scrollY_, maxScrollY_, vp.bodyHeight, choicesRevealed_, metrics, offsets, choiceMetrics);
  const int clamped = std::clamp(next, 0, maxScrollY_);
  if (clamped == scrollY_) return false;
  pageHistory_.push(scrollY_);
  scrollY_ = clamped;
  return true;
}

bool StoryLayout::pageUp(const GfxRenderer& renderer, const int fontId) {
  int prev = 0;
  while (pageHistory_.pop(prev)) {
    prev = std::clamp(prev, 0, maxScrollY_);
    if (prev != scrollY_) {
      scrollY_ = prev;
      return true;
    }
  }
  if (scrollY_ <= 0) return false;

  const Viewport vp = computeViewport(renderer);
  std::vector<eenk::LineMetric> metrics;
  std::vector<int> offsets;
  eenk::ChoiceListMetrics choiceMetrics;
  buildMetrics(renderer, fontId, metrics, offsets, choiceMetrics);
  const int computed =
      eenk::computePrevPageTop(scrollY_, vp.bodyHeight, choicesRevealed_, metrics, offsets, choiceMetrics);
  const int clamped = std::clamp(computed, 0, maxScrollY_);
  if (clamped >= scrollY_) return false;
  scrollY_ = clamped;
  return true;
}

std::vector<HitRect> StoryLayout::visibleChoiceRectsFromMetrics(const Viewport& vp, const std::vector<int>& offsets,
                                                                const eenk::ChoiceListMetrics& choiceMetrics) const {
  std::vector<HitRect> out;
  if (!choicesRevealed_ || choices_.empty()) return out;

  const int narrativeEnd = offsets.empty() ? 0 : offsets.back();
  int cy = narrativeEnd + choiceMetrics.marginY;

  for (size_t i = 0; i < choices_.size(); ++i) {
    if (i > 0) cy += kChoicePadding;
    const int screenY = vp.bodyTop + (cy - scrollY_);
    const int h = choices_[i].blockHeight;
    if (screenY >= vp.bodyTop && screenY + h <= vp.bottomBarY) {
      out.push_back(HitRect{static_cast<int>(i), vp.marginX, screenY, vp.contentWidth, h});
    }
    cy += h;
  }
  return out;
}

std::vector<HitRect> StoryLayout::visibleChoiceRects(const GfxRenderer& renderer, const int fontId) const {
  if (!choicesRevealed_ || choices_.empty()) return {};

  const Viewport vp = computeViewport(renderer);
  std::vector<eenk::LineMetric> metrics;
  std::vector<int> offsets;
  eenk::ChoiceListMetrics choiceMetrics;
  buildMetrics(renderer, fontId, metrics, offsets, choiceMetrics);
  return visibleChoiceRectsFromMetrics(vp, offsets, choiceMetrics);
}

void StoryLayout::render(const GfxRenderer& renderer, const int fontId, const int activeChoice) const {
  const Viewport vp = computeViewport(renderer);
  const int sw = renderer.getScreenWidth();
  const int lineH = std::max(16, renderer.getLineHeight(fontId));
  const int uiLineH = renderer.getLineHeight(UI_10_FONT_ID);

  renderer.clearScreen();

  // Build line offsets once for this paint.
  std::vector<eenk::LineMetric> metrics;
  std::vector<int> offsets;
  eenk::ChoiceListMetrics choiceMetrics;
  buildMetrics(renderer, fontId, metrics, offsets, choiceMetrics);

  // 1. Render visible narrative lines (whole lines only, zero clipped halves).
  for (size_t i = 0; i < lines_.size(); ++i) {
    const int lineY = vp.bodyTop + (offsets[i] - scrollY_);
    const int drawH = metrics[i].drawHeight;
    if (lineY + drawH <= vp.bodyTop) continue;
    if (lineY >= vp.bottomBarY) break;
    if (lineY < vp.bodyTop || lineY + drawH > vp.bottomBarY) continue;

    const auto& l = lines_[i];
    if (l.isImage) {
      bool drewBitmap = false;
      if (l.hasMediaBitmap && !mediaPath_.empty()) {
        const int drawX = vp.marginX + std::max(0, (vp.contentWidth - l.drawW) / 2);
        const int drawY = lineY + std::max(0, (drawH - l.drawH) / 2);
        drewBitmap =
            drawMediaBitmap(renderer, mediaPath_, l.imgOffset, l.imgW, l.imgH, drawX, drawY, l.drawW, l.drawH, l.isOld);
      }
      if (!drewBitmap) {
        renderer.drawRect(vp.marginX, lineY + 4, vp.contentWidth, drawH - 8, true);
        char buf[64];
        std::snprintf(buf, sizeof(buf), "[Image: %.48s]", l.imagePath.c_str());
        renderer.drawText(UI_10_FONT_ID, vp.marginX + 12, lineY + (drawH - uiLineH) / 2, buf);
      }
    } else if (l.block) {
      l.block->render(renderer, fontId, vp.marginX, lineY);
      if (l.isOld) {
        dimRegionHalftone(renderer, vp.marginX, lineY, vp.contentWidth, drawH);
      }
    }
  }

  // 2. Render "THE END" separator if story ended and visible.
  const int narrativeEnd = offsets.empty() ? 0 : offsets.back();
  if (choicesRevealed_ && storyEnded_) {
    const int endY = vp.bodyTop + (narrativeEnd + kChoiceMarginY - scrollY_);
    if (endY >= vp.bodyTop && endY + uiLineH <= vp.bottomBarY) {
      const char* endTxt = "- THE END -";
      const int tw = renderer.getTextWidth(UI_10_FONT_ID, endTxt, EpdFontFamily::BOLD);
      renderer.drawText(UI_10_FONT_ID, (sw - tw) / 2, endY, endTxt, true, EpdFontFamily::BOLD);
    }
  }

  // 3. Render muted borderless square choice boxes from the EXACT same rects
  // loop() hit-tests against (reusing the metrics computed above).
  const auto rects = visibleChoiceRectsFromMetrics(vp, offsets, choiceMetrics);
  for (const auto& r : rects) {
    if (r.index < 0 || static_cast<size_t>(r.index) >= choices_.size()) continue;
    const auto& c = choices_[static_cast<size_t>(r.index)];
    const bool active = (r.index == activeChoice);

    if (active) {
      renderer.fillRect(r.x, r.y, r.w, r.h, true);
    } else {
      fillMutedSquare(renderer, r.x, r.y, r.w, r.h);
    }

    const int textBlockH = static_cast<int>(c.lines.size()) * lineH;
    int ty = r.y + std::max(kChoicePadY, (r.h - textBlockH) / 2);
    for (const auto& tb : c.lines) {
      if (tb && tb->valid()) {
        if (active) {
          for (uint16_t i = 0; i < tb->wordCount(); ++i) {
            renderer.drawText(fontId, r.x + kChoicePadX + tb->wordXpos(i), ty, tb->wordText(i), false,
                              tb->wordStyle(i));
          }
        } else {
          tb->render(renderer, fontId, r.x + kChoicePadX, ty);
        }
      }
      ty += lineH;
    }
  }

  // 4. Bottom continuation arrow only when more content lies below.
  const bool hasMoreBelow = (scrollY_ < maxScrollY_) || (!choicesRevealed_ && !choices_.empty());
  if (hasMoreBelow) {
    drawBottomChevron(renderer, sw / 2, vp.bottomBarY + 8);
  }
}

bool StoryLayout::drawChoiceSelected(const GfxRenderer& renderer, const int fontId, const int choiceIndex) const {
  if (choiceIndex < 0 || static_cast<size_t>(choiceIndex) >= choices_.size()) return false;
  const auto rects = visibleChoiceRects(renderer, fontId);
  for (const auto& r : rects) {
    if (r.index != choiceIndex) continue;
    const auto& c = choices_[static_cast<size_t>(choiceIndex)];
    const int lineH = std::max(16, renderer.getLineHeight(fontId));

    // Solid inverted choice box (matches standalone eenk). Night mode flips
    // output polarity inside HalDisplay, so black fill + white text renders as
    // white fill + black text automatically.
    renderer.fillRect(r.x, r.y, r.w, r.h, true);
    const int textBlockH = static_cast<int>(c.lines.size()) * lineH;
    int ty = r.y + std::max(kChoicePadY, (r.h - textBlockH) / 2);
    for (const auto& tb : c.lines) {
      if (tb && tb->valid()) {
        for (uint16_t i = 0; i < tb->wordCount(); ++i) {
          renderer.drawText(fontId, r.x + kChoicePadX + tb->wordXpos(i), ty, tb->wordText(i), false, tb->wordStyle(i));
        }
      }
      ty += lineH;
    }
    return true;
  }
  return false;
}

}  // namespace eenklayout
