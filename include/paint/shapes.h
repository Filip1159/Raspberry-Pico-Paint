#pragma once

// Line, rectangle and ellipse outlines (1 px or thick), scanline flood fill,
// and a flush-time rubber-band preview for dragged shapes. Header-only and
// Arduino-free so the native tests exercise the same code that runs on the
// Pico.

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "config.h"
#include "paint/canvas.h"
#include "paint/geometry.h"
#include "paint/undo.h"

namespace paint {

enum class ShapeKind : uint8_t { Line, Rect, Ellipse };

namespace shape_detail {

inline Point pt(int x, int y) {
  return Point{static_cast<int16_t>(x), static_cast<int16_t>(y)};
}

template <typename Plot>
void rasterLine(Point a, Point b, Plot&& plot) {
  int x = a.x;
  int y = a.y;
  const int dx = std::abs(b.x - a.x);
  const int dy = -std::abs(b.y - a.y);
  const int sx = a.x < b.x ? 1 : -1;
  const int sy = a.y < b.y ? 1 : -1;
  int err = dx + dy;
  for (;;) {
    plot(x, y);
    if (x == b.x && y == b.y) {
      return;
    }
    const int e2 = 2 * err;
    if (e2 >= dy) {
      err += dy;
      x += sx;
    }
    if (e2 <= dx) {
      err += dx;
      y += sy;
    }
  }
}

template <typename Plot>
void rasterRect(Point a, Point b, Plot&& plot) {
  const int x0 = a.x < b.x ? a.x : b.x;
  const int x1 = a.x < b.x ? b.x : a.x;
  const int y0 = a.y < b.y ? a.y : b.y;
  const int y1 = a.y < b.y ? b.y : a.y;
  rasterLine(pt(x0, y0), pt(x1, y0), plot);
  rasterLine(pt(x0, y1), pt(x1, y1), plot);
  rasterLine(pt(x0, y0), pt(x0, y1), plot);
  rasterLine(pt(x1, y0), pt(x1, y1), plot);
}

// Midpoint ellipse inscribed in the box spanned by a and b. Tail pixels can
// fall one pixel outside the box, which the caller's bounds check handles.
template <typename Plot>
void rasterEllipse(Point a, Point b, Plot&& plot) {
  long x0 = a.x < b.x ? a.x : b.x;
  long x1 = a.x < b.x ? b.x : a.x;
  long y0 = a.y < b.y ? a.y : b.y;
  long y1 = a.y < b.y ? b.y : a.y;
  const auto put = [&plot](long x, long y) {
    plot(static_cast<int>(x), static_cast<int>(y));
  };

  long w = x1 - x0;
  long h = y1 - y0;
  long b1 = h & 1;
  long dx = 4 * (1 - w) * h * h;
  long dy = 4 * (b1 + 1) * w * w;
  long err = dx + dy + b1 * w * w;
  long e2;

  y0 += (h + 1) / 2;
  y1 = y0 - b1;
  w *= 8 * w;
  b1 = 8 * h * h;

  do {
    put(x1, y0);
    put(x0, y0);
    put(x0, y1);
    put(x1, y1);
    e2 = 2 * err;
    if (e2 <= dy) {
      y0++;
      y1--;
      err += dy += w;
    }
    if (e2 >= dx || 2 * err > dy) {
      x0++;
      x1--;
      err += dx += b1;
    }
  } while (x0 <= x1);

  while (y0 - y1 < h) {
    put(x0 - 1, y0);
    put(x1 + 1, y0++);
    put(x0 - 1, y1);
    put(x1 + 1, y1--);
  }
}

template <typename Plot>
void rasterShape(ShapeKind kind, Point a, Point b, Plot&& plot) {
  switch (kind) {
    case ShapeKind::Line:
      rasterLine(a, b, plot);
      break;
    case ShapeKind::Rect:
      rasterRect(a, b, plot);
      break;
    case ShapeKind::Ellipse:
      rasterEllipse(a, b, plot);
      break;
  }
}

// Rasterise a shape as horizontal spans rather than individual pixels. Filled
// rectangles and ellipses use one span per row; a line degenerates to 1 px
// spans. Spans keep flood-fill-style undo capture efficient because whole rows
// share the same tile set.
template <typename Span>
void rasterFilledSpans(ShapeKind kind, Point a, Point b, Span&& span) {
  const int x0 = a.x < b.x ? a.x : b.x;
  const int x1 = a.x < b.x ? b.x : a.x;
  const int y0 = a.y < b.y ? a.y : b.y;
  const int y1 = a.y < b.y ? b.y : a.y;

  if (kind == ShapeKind::Line) {
    rasterLine(a, b, [&](int x, int y) { span(x, y, 1); });
    return;
  }
  if (kind == ShapeKind::Rect) {
    for (int y = y0; y <= y1; ++y) {
      span(x0, y, x1 - x0 + 1);
    }
    return;
  }

  const float cx = (x0 + x1) * 0.5f;
  const float cy = (y0 + y1) * 0.5f;
  const float rx = (x1 - x0) * 0.5f;
  const float ry = (y1 - y0) * 0.5f;
  if (rx < 0.5f && ry < 0.5f) {
    span(x0, y0, 1);
    return;
  }
  if (ry < 0.5f) {
    for (int y = y0; y <= y1; ++y) {
      span(x0, y, x1 - x0 + 1);
    }
    return;
  }

  for (int y = y0; y <= y1; ++y) {
    const float t = (static_cast<float>(y) - cy) / ry;
    if (t < -1.0f || t > 1.0f) {
      continue;
    }
    const float inside = 1.0f - t * t;
    const float dx = inside <= 0.0f ? 0.0f : rx * std::sqrt(inside);
    int left = static_cast<int>(std::ceil(cx - dx - 0.001f));
    int right = static_cast<int>(std::floor(cx + dx + 0.001f));
    if (left < x0) {
      left = x0;
    }
    if (right > x1) {
      right = x1;
    }
    if (right >= left) {
      span(left, y, right - left + 1);
    }
  }
}

constexpr float kSpanEps = 1e-3f;

inline int ceilPx(float v) { return static_cast<int>(std::ceil(v - kSpanEps)); }
inline int floorPx(float v) { return static_cast<int>(std::floor(v + kSpanEps)); }

}  // namespace shape_detail

// A rasterised shape stored as at most two horizontal spans per screen row
// (left/right side of an outline, or one span for lines and filled shapes).
// The same table drives the live preview and the final commit, so what the
// user sees while dragging is exactly what gets painted.
//
// Width 1 uses the classic pixel rasterisers above. Wider strokes are centred
// on the shape path like the round brush (even widths extend one pixel further
// up/left, matching brushMaskForSize/stampBrush):
//   - rectangles: a square-cornered band `width` pixels thick,
//   - ellipses: the ring between the radii offset by +/- width/2,
//   - lines: a round-capped capsule of radius width/2.
class ShapeSpans {
 public:
  static constexpr int kRows = config::kScreenHeight;

  struct Span {
    int16_t x0;
    int16_t x1;
    bool empty() const { return x0 > x1; }
  };

  const Rect& bounds() const { return bounds_; }

  void build(const Rect& clip, ShapeKind kind, Point a, Point b, int width,
             bool filled) {
    clear();
    clip_ = clip;
    if (width < 1) {
      width = 1;
    }
    if (width == 1) {
      buildThin(kind, a, b, filled);
      return;
    }
    switch (kind) {
      case ShapeKind::Line:
        buildThickLine(a, b, width);
        break;
      case ShapeKind::Rect:
        buildThickRect(a, b, width, filled);
        break;
      case ShapeKind::Ellipse:
        buildThickEllipse(a, b, width, filled);
        break;
    }
  }

  bool contains(int x, int y) const {
    if (y < 0 || y >= kRows) {
      return false;
    }
    for (const Span& s : rows_[y]) {
      if (!s.empty() && x >= s.x0 && x <= s.x1) {
        return true;
      }
    }
    return false;
  }

  // Calls fn(y, x0, x1) for every non-empty span (inclusive, already clipped).
  template <typename Fn>
  void forEach(Fn&& fn) const {
    if (bounds_.empty()) {
      return;
    }
    for (int y = bounds_.y; y < bounds_.bottom(); ++y) {
      for (const Span& s : rows_[y]) {
        if (!s.empty()) {
          fn(y, s.x0, s.x1);
        }
      }
    }
  }

  // Paints the spans of row y that fall inside [x, x + w) into `row`, where
  // row[0] is screen pixel x.
  void paintRow(int y, int x, int w, uint16_t* row, uint16_t color) const {
    if (y < bounds_.y || y >= bounds_.bottom()) {
      return;
    }
    for (const Span& s : rows_[y]) {
      const int from = s.x0 > x ? s.x0 : x;
      const int to = s.x1 < x + w - 1 ? s.x1 : x + w - 1;
      for (int px = from; px <= to; ++px) {
        row[px - x] = color;
      }
    }
  }

 private:
  void clear() {
    for (auto& row : rows_) {
      row[0] = row[1] = Span{INT16_MAX, INT16_MIN};
    }
    bounds_ = Rect{};
    minX_ = minY_ = INT16_MAX;
    maxX_ = maxY_ = INT16_MIN;
  }

  void addSpan(int side, int y, int x0, int x1) {
    if (y < clip_.y || y >= clip_.bottom() || y < 0 || y >= kRows) {
      return;
    }
    if (x0 < clip_.x) {
      x0 = clip_.x;
    }
    if (x1 > clip_.right() - 1) {
      x1 = clip_.right() - 1;
    }
    if (x0 > x1) {
      return;
    }
    Span& s = rows_[y][side];
    if (x0 < s.x0) {
      s.x0 = static_cast<int16_t>(x0);
    }
    if (x1 > s.x1) {
      s.x1 = static_cast<int16_t>(x1);
    }
    if (x0 < minX_) minX_ = x0;
    if (x1 > maxX_) maxX_ = x1;
    if (y < minY_) minY_ = y;
    if (y > maxY_) maxY_ = y;
    bounds_ = Rect{static_cast<int16_t>(minX_), static_cast<int16_t>(minY_),
                   static_cast<int16_t>(maxX_ - minX_ + 1),
                   static_cast<int16_t>(maxY_ - minY_ + 1)};
  }

  void buildThin(ShapeKind kind, Point a, Point b, bool filled) {
    if (filled && kind != ShapeKind::Line) {
      shape_detail::rasterFilledSpans(kind, a, b, [&](int x, int y, int w) {
        addSpan(0, y, x, x + w - 1);
      });
      return;
    }
    // Outline pixels left of the centre go to span 0 and the rest to span 1;
    // each half of a rectangle/ellipse outline is contiguous within a row.
    // A Bresenham line is contiguous within a row, so it uses span 0 only.
    const int mid2 = a.x + b.x;
    const bool line = kind == ShapeKind::Line;
    shape_detail::rasterShape(kind, a, b, [&](int x, int y) {
      addSpan(line || 2 * x < mid2 ? 0 : 1, y, x, x);
    });
  }

  void buildThickRect(Point a, Point b, int width, bool filled) {
    const int lo = width / 2;
    const int hi = width - 1 - lo;
    const int ox0 = (a.x < b.x ? a.x : b.x) - lo;
    const int ox1 = (a.x < b.x ? b.x : a.x) + hi;
    const int oy0 = (a.y < b.y ? a.y : b.y) - lo;
    const int oy1 = (a.y < b.y ? b.y : a.y) + hi;
    const int hx0 = ox0 + width;
    const int hx1 = ox1 - width;
    const int hy0 = oy0 + width;
    const int hy1 = oy1 - width;
    for (int y = oy0; y <= oy1; ++y) {
      if (!filled && hx0 <= hx1 && y >= hy0 && y <= hy1) {
        addSpan(0, y, ox0, hx0 - 1);
        addSpan(1, y, hx1 + 1, ox1);
      } else {
        addSpan(0, y, ox0, ox1);
      }
    }
  }

  void buildThickEllipse(Point a, Point b, int width, bool filled) {
    using shape_detail::ceilPx;
    using shape_detail::floorPx;
    const float shift = (width % 2 == 0) ? -0.5f : 0.0f;
    const int x0 = a.x < b.x ? a.x : b.x;
    const int x1 = a.x < b.x ? b.x : a.x;
    const int y0 = a.y < b.y ? a.y : b.y;
    const int y1 = a.y < b.y ? b.y : a.y;
    const float cx = (x0 + x1) * 0.5f + shift;
    const float cy = (y0 + y1) * 0.5f + shift;
    const float rx = (x1 - x0) * 0.5f;
    const float ry = (y1 - y0) * 0.5f;
    const float half = width * 0.5f;
    const float ox = rx + half;
    const float oy = ry + half;
    const float ix = rx - half;
    const float iy = ry - half;
    const bool hollow = !filled && ix > 0.0f && iy > 0.0f;

    const int yStart = ceilPx(cy - oy);
    const int yEnd = floorPx(cy + oy);
    for (int y = yStart; y <= yEnd; ++y) {
      const float ty = (static_cast<float>(y) - cy) / oy;
      const float outer = 1.0f - ty * ty;
      const float d = outer > 0.0f ? ox * std::sqrt(outer) : 0.0f;
      const int left = ceilPx(cx - d);
      const int right = floorPx(cx + d);
      if (left > right) {
        continue;
      }
      if (hollow) {
        const float ti = (static_cast<float>(y) - cy) / iy;
        const float inner = 1.0f - ti * ti;
        if (inner > 0.0f) {
          // Pixels strictly inside the inner ellipse form the hole.
          const float di = ix * std::sqrt(inner);
          const int holeL = static_cast<int>(std::floor(cx - di + shape_detail::kSpanEps)) + 1;
          const int holeR = static_cast<int>(std::ceil(cx + di - shape_detail::kSpanEps)) - 1;
          if (holeL <= holeR) {
            addSpan(0, y, left, holeL - 1);
            addSpan(1, y, holeR + 1, right);
            continue;
          }
        }
      }
      addSpan(0, y, left, right);
    }
  }

  void buildThickLine(Point a, Point b, int width) {
    using shape_detail::ceilPx;
    using shape_detail::floorPx;
    const float shift = (width % 2 == 0) ? -0.5f : 0.0f;
    const float ax = a.x + shift;
    const float ay = a.y + shift;
    const float bx = b.x + shift;
    const float by = b.y + shift;
    const float r = width * 0.5f;
    const float dx = bx - ax;
    const float dy = by - ay;
    const float len2 = dx * dx + dy * dy;
    const float len = std::sqrt(len2);
    constexpr float kInf = 1e30f;

    const int yStart = ceilPx((ay < by ? ay : by) - r);
    const int yEnd = floorPx((ay < by ? by : ay) + r);
    for (int y = yStart; y <= yEnd; ++y) {
      const float fy = static_cast<float>(y);
      float lo = kInf;
      float hi = -kInf;
      // The capsule is round cap A + band + round cap B. Its row cut is one
      // interval, the union of the three pieces' cuts.
      const auto cap = [&](float px, float py) {
        const float t = fy - py;
        const float in = r * r - t * t;
        if (in >= 0.0f) {
          const float s = std::sqrt(in);
          lo = px - s < lo ? px - s : lo;
          hi = px + s > hi ? px + s : hi;
        }
      };
      cap(ax, ay);
      cap(bx, by);

      if (len2 > 0.0f) {
        const float ry = fy - ay;
        float bandLo = -kInf;
        float bandHi = kInf;
        bool inBand = true;
        // Perpendicular distance |(p - a) x d| / |d| <= r.
        if (dy == 0.0f) {
          inBand = std::fabs(ry * dx) <= r * len;
        } else {
          float p = (ry * dx - r * len) / dy;
          float q = (ry * dx + r * len) / dy;
          if (p > q) {
            const float t = p;
            p = q;
            q = t;
          }
          bandLo = ax + p;
          bandHi = ax + q;
        }
        // Projection 0 <= (p - a) . d <= |d|^2.
        if (dx == 0.0f) {
          const float proj = ry * dy;
          inBand = inBand && proj >= 0.0f && proj <= len2;
        } else {
          float p = (-ry * dy) / dx;
          float q = (len2 - ry * dy) / dx;
          if (p > q) {
            const float t = p;
            p = q;
            q = t;
          }
          bandLo = ax + p > bandLo ? ax + p : bandLo;
          bandHi = ax + q < bandHi ? ax + q : bandHi;
        }
        if (inBand && bandLo <= bandHi) {
          lo = bandLo < lo ? bandLo : lo;
          hi = bandHi > hi ? bandHi : hi;
        }
      }
      if (lo <= hi) {
        addSpan(0, y, ceilPx(lo), floorPx(hi));
      }
    }
  }

  Span rows_[kRows][2];
  Rect clip_{};
  Rect bounds_{};
  int minX_ = INT16_MAX;
  int minY_ = INT16_MAX;
  int maxX_ = INT16_MIN;
  int maxY_ = INT16_MIN;
};

// Rubber-band preview. The preview is never written into the framebuffer:
// the shape is kept as a span table and painted over canvas rows on their way
// to the panel (see overlayRow(), used as the display flush row filter). An
// update only marks the previous and new bounds dirty, so nothing can be left
// behind and there is no per-pixel save buffer to overflow, whatever the
// stroke width. Filled shapes preview filled.
class ShapePreview {
 public:
  bool active() const { return active_; }

  void update(Canvas& canvas, ShapeKind kind, Point a, Point b, uint16_t color,
              bool filled = false, int width = 1) {
    if (!canvas.ready()) {
      return;
    }
    // The new shape can lie entirely on the other side of the anchor, so the
    // previous bounds must be re-flushed as well as the new ones.
    if (active_) {
      canvas.markDirty(spans_.bounds());
    }
    spans_.build(canvas.bounds(), kind, a, b, width, filled);
    color_ = color;
    canvas.markDirty(spans_.bounds());
    active_ = true;
  }

  void cancel(Canvas& canvas) {
    if (!active_) {
      return;
    }
    canvas.markDirty(spans_.bounds());
    active_ = false;
  }

  // Display row filter: paints the preview into one outgoing row, where row[0]
  // is screen pixel (x, y) and the row is w pixels wide.
  void overlayRow(int y, int x, int w, uint16_t* row) const {
    if (active_) {
      spans_.paintRow(y, x, w, row, color_);
    }
  }

  // True when the preview paints screen pixel (x, y). Used by tests.
  bool covers(int x, int y) const { return active_ && spans_.contains(x, y); }

  // Replaces any preview with the final shape and records it as one undo
  // action. The caller publishes the action with undo.commit().
  void commit(Canvas& canvas, UndoStack& undo, ShapeKind kind, Point a, Point b,
              uint16_t color, bool filled = false, int width = 1) {
    cancel(canvas);
    undo.beginAction();
    if (!canvas.ready()) {
      return;
    }
    spans_.build(canvas.bounds(), kind, a, b, width, filled);
    spans_.forEach([&](int y, int x0, int x1) {
      const Rect span{static_cast<int16_t>(x0), static_cast<int16_t>(y),
                      static_cast<int16_t>(x1 - x0 + 1), 1};
      undo.captureRect(canvas, span);
      canvas.fillRect(span, color);
    });
    canvas.markDirty(spans_.bounds());
  }

 private:
  ShapeSpans spans_;
  uint16_t color_ = 0;
  bool active_ = false;
};

// Scanline flood fill with exact RGB565 matching, clipped to the canvas. Every
// span is captured in undo before it is written when undo is non-null. Returns
// false if the seed stack overflowed; the part already filled stays painted.
constexpr int kFloodStackSize = 1024;

inline bool floodFill(Canvas& canvas, UndoStack* undo, Point seed, uint16_t color) {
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
          stack[top++] = shape_detail::pt(x, ny);
        }
        inRun = match;
      }
    }
  }
  return true;
}

}  // namespace paint
