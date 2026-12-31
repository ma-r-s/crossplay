#pragma once

#include <algorithm>
#include <cstdlib>
#include <utility>

#include "components/themes/BaseTheme.h"

namespace selectionGeometry {
// Consume press edges only: display refresh can outlast the input's held-state snapshot.
inline int horizontalIndex(const int selected, const int count, const bool leftPressed, const bool rightPressed,
                           const bool readingOrderRtl = false) {
  if (count <= 0) return -1;
  const int direction = static_cast<int>(rightPressed) - static_cast<int>(leftPressed);
  return std::clamp(selected + (readingOrderRtl ? -direction : direction), 0, count - 1);
}

inline int keepVisible(const int position, const int extent, const int start, const int size) {
  return position < start ? start - position : std::min(0, start + size - position - extent);
}

inline bool atBottomEdge(const Rect safe, const int lineHeight, const int x, const int y) {
  return x >= safe.x && x < safe.x + safe.width && y >= safe.y + safe.height - lineHeight;
}

inline bool nearerWord(const Rect candidate, const Rect current, const int x, const int y) {
  const auto distance = [x, y](const Rect word) {
    return std::pair{std::abs(word.y + word.height / 2 - y), std::max({word.x - x, 0, x - (word.x + word.width)})};
  };
  return distance(candidate) < distance(current);
}

struct ActionLayout {
  int row1Count = 0;
  int row2Count = 0;

  int totalCount() const { return std::max(0, row1Count) + std::max(0, row2Count); }
  int rowCount() const { return (row1Count > 0 ? 1 : 0) + (row2Count > 0 ? 1 : 0); }
  int maxCols() const { return std::max(std::max(0, row1Count), std::max(0, row2Count)); }
};

inline Rect actions(const Rect safe, const int textTop, const int height, const int gap, const int preferredWidth = 0,
                    const int anchorX = 0) {
  const int width = preferredWidth > 0 ? std::min(safe.width, preferredWidth) : safe.width;
  return Rect{std::clamp(anchorX, safe.x, safe.x + safe.width - width), std::max(safe.y, textTop - height - gap), width,
              height};
}

inline Rect button(const Rect actions, const int index, const int padding, const ActionLayout layout) {
  const int r1 = std::max(0, layout.row1Count);
  const int r2 = std::max(0, layout.row2Count);
  const int rows = (r1 > 0 ? 1 : 0) + (r2 > 0 ? 1 : 0);
  if (rows <= 0 || index < 0 || index >= r1 + r2) return Rect{};
  int row = 0;
  int col = index;
  int cols = r1;
  if (r1 == 0) {
    cols = r2;
  } else if (index >= r1) {
    row = 1;
    col = index - r1;
    cols = r2;
  }
  const int width = std::max(0, (actions.width - padding * (cols + 1)) / cols);
  const int height = std::max(0, (actions.height - padding * (rows + 1)) / rows);
  return Rect{actions.x + padding + col * (width + padding), actions.y + padding + row * (height + padding), width,
              height};
}

inline Rect button(const Rect actions, const int index, const int padding, const int count = 3) {
  return button(actions, index, padding, ActionLayout{count, 0});
}

inline bool contains(const Rect rect, const int x, const int y) {
  return x >= rect.x && x < rect.x + rect.width && y >= rect.y && y < rect.y + rect.height;
}

inline int actionAt(const Rect actions, const int padding, const int x, const int y, const ActionLayout layout) {
  const int count = layout.totalCount();
  for (int i = 0; i < count; ++i) {
    if (contains(button(actions, i, padding, layout), x, y)) return i;
  }
  return -1;
}

inline int actionAt(const Rect actions, const int padding, const int x, const int y, const int count = 3) {
  return actionAt(actions, padding, x, y, ActionLayout{count, 0});
}
}  // namespace selectionGeometry
