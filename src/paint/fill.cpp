#include "paint/fill.h"

namespace paint {

bool floodFill(Canvas& canvas, UndoStack* undo, Point seed, uint16_t color) {
  if (!canvas.ready() || !canvas.bounds().contains(seed)) {
    return false;
  }
  const uint16_t target = canvas.pixel(seed.x, seed.y);
  if (target == color) {
    return true;
  }

  static Point stack[kFloodStackSize];
  const Rect bounds = canvas.bounds();
  int top = 0;
  stack[top++] = seed;

  while (top > 0) {
    const Point p = stack[--top];
    if (canvas.pixel(p.x, p.y) != target) {
      continue;
    }

    int left = p.x;
    while (left > bounds.x && canvas.pixel(left - 1, p.y) == target) {
      --left;
    }
    int right = p.x;
    while (right < bounds.right() - 1 && canvas.pixel(right + 1, p.y) == target) {
      ++right;
    }

    const Rect span{static_cast<int16_t>(left), p.y,
                    static_cast<int16_t>(right - left + 1), 1};
    if (undo) {
      undo->captureRect(canvas, span);
    }
    canvas.fillRect(span, color);

    for (int side = 0; side < 2; ++side) {
      const int ny = p.y + (side == 0 ? -1 : 1);
      if (ny < bounds.y || ny >= bounds.bottom()) {
        continue;
      }
      bool inRun = false;
      for (int x = left; x <= right; ++x) {
        const bool match = canvas.pixel(x, ny) == target;
        if (match && !inRun) {
          if (top >= kFloodStackSize) {
            return false;
          }
          stack[top++] = Point{static_cast<int16_t>(x), static_cast<int16_t>(ny)};
        }
        inRun = match;
      }
    }
  }
  return true;
}

}  // namespace paint
