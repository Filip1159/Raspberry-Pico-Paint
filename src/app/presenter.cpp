// Puts pixels on the panel. The framebuffer holds the persistent base layer
// (top bar + canvas pixels); opaque UI overlays are composed into it band by
// band, flushed, and the canvas pixels underneath restored.

#include <Arduino.h>

#include <cstring>
#include <new>

#include "app/app.h"
#include "paint/color.h"

namespace app {

namespace {

constexpr int kOverlayBandHeight = 32;

uint16_t* gOverlayScratch = nullptr;

void shapePreviewRowFilter(void*, int y, int x, int w, uint16_t* row) {
  gShape.overlayRow(y, x, w, row);
}

// Flushes a band that already has an opaque UI overlay composed into it, so
// the shape preview must not be drawn on top.
void flushComposedRect(const paint::Rect& rect) {
  if (!rect.empty()) {
    gDisplay.flush(rect, gFramebuffer, kFbWidth);
  }
}

// Compose a dirty rectangle that belongs to the persistent base layer. The
// top bar is live UI state and is composed before flushing; canvas pixels are
// already in the framebuffer and are flushed as-is.
void composeBaseRect(const paint::Rect& rect) {
  if (rect.empty()) {
    return;
  }

  const paint::Rect top = rect.intersect(paint::ui_layout::kTopBar);
  if (!top.empty()) {
    gUi.compose(gFramebuffer, kFbWidth, top);
    flushDisplayRect(top);
  }

  const paint::Rect bottom = rect.intersect(paint::ui_layout::kCanvas);
  if (!bottom.empty()) {
    flushDisplayRect(bottom);
  }
}

void presentDirtyRect(const paint::Rect& rect) {
  if (rect.empty()) {
    return;
  }

  paint::Rect cover;
  if (gUi.screen() == paint::Screen::Splash) {
    gUi.compose(gFramebuffer, kFbWidth, rect);
    flushDisplayRect(rect);
    return;
  }
  if (gUi.screen() != paint::Screen::Canvas) {
    cover = kScreenRect;
  } else if (gUi.sheet() != paint::Sheet::None) {
    cover = paint::ui_layout::sheetRect(gUi.sheet());
  } else if (gUi.toastVisible()) {
    cover = paint::ui_layout::kToast;
  }

  if (cover.empty()) {
    composeBaseRect(rect);
    return;
  }

  const paint::Rect inside = rect.intersect(cover);
  if (inside.empty()) {
    composeBaseRect(rect);
    return;
  }
  if (inside == rect) {
    presentOverlayRect(rect);
    return;
  }

  // Flush the parts outside the opaque overlay from the base framebuffer,
  // then compose the covered part.
  if (inside.y > rect.y) {
    composeBaseRect({rect.x, rect.y, rect.w,
                     static_cast<int16_t>(inside.y - rect.y)});
  }
  if (inside.bottom() < rect.bottom()) {
    composeBaseRect({rect.x, inside.bottom(), rect.w,
                     static_cast<int16_t>(rect.bottom() - inside.bottom())});
  }
  if (inside.x > rect.x) {
    composeBaseRect({rect.x, inside.y,
                     static_cast<int16_t>(inside.x - rect.x), inside.h});
  }
  if (inside.right() < rect.right()) {
    composeBaseRect({inside.right(), inside.y,
                     static_cast<int16_t>(rect.right() - inside.right()),
                     inside.h});
  }
  presentOverlayRect(inside);
}

void flushCanvasDirty() {
#ifdef PAINT_DIAG
  const uint32_t start = micros();
#endif
  paint::Rect avoid;
  if (gUi.screen() == paint::Screen::Canvas && gUi.toastVisible()) {
    avoid = paint::ui_layout::kToast;
  }

  const int count = gCanvas.dirtyCount();
  for (int i = 0; i < count; ++i) {
    const paint::Rect rect = gCanvas.dirtyRect(i);
    const paint::Rect inside = avoid.empty() ? paint::Rect{} : rect.intersect(avoid);
    if (inside.empty()) {
      flushDisplayRect(rect);
      continue;
    }
    if (inside.y > rect.y) {
      flushDisplayRect({rect.x, rect.y, rect.w,
                        static_cast<int16_t>(inside.y - rect.y)});
    }
    if (inside.bottom() < rect.bottom()) {
      flushDisplayRect({rect.x, inside.bottom(), rect.w,
                        static_cast<int16_t>(rect.bottom() - inside.bottom())});
    }
    if (inside.x > rect.x) {
      flushDisplayRect({rect.x, inside.y,
                        static_cast<int16_t>(inside.x - rect.x), inside.h});
    }
    if (inside.right() < rect.right()) {
      flushDisplayRect({inside.right(), inside.y,
                        static_cast<int16_t>(rect.right() - inside.right()),
                        inside.h});
    }
  }
#ifdef PAINT_DIAG
  static uint32_t lastReportMs = 0;
  static uint32_t flushes = 0;
  static uint32_t totalUs = 0;
  static uint32_t maxUs = 0;
  static uint32_t rectCount = 0;
  if (count > 0) {
    const uint32_t elapsed = micros() - start;
    ++flushes;
    totalUs += elapsed;
    if (elapsed > maxUs) {
      maxUs = elapsed;
    }
    rectCount += static_cast<uint32_t>(count);
  }
  const uint32_t nowMs = millis();
  if (nowMs - lastReportMs >= 1000) {
    if (flushes > 0) {
      Serial.printf("[paint] %lu flushes/s avg=%lu us max=%lu us rects=%lu\n",
                    static_cast<unsigned long>(flushes),
                    static_cast<unsigned long>(totalUs / flushes),
                    static_cast<unsigned long>(maxUs),
                    static_cast<unsigned long>(rectCount));
    }
    lastReportMs = nowMs;
    flushes = 0;
    totalUs = 0;
    maxUs = 0;
    rectCount = 0;
  }
#endif
  gCanvas.clearDirty();
}

}  // namespace

uint16_t* gFramebuffer = nullptr;
bool gBaseReady = false;

// Allocates the framebuffer and the overlay scratch band, then points the
// canvas and stroke engine at them. On failure the panel is painted red and
// false is returned; setup() then stops.
bool allocateBuffers() {
  gFramebuffer = new (std::nothrow) uint16_t[kFbWidth * kFbHeight];
  if (!gFramebuffer) {
    Serial.println("[fb] allocation failed");
    gDisplay.fillScreen(paint::kRed);
    return false;
  }
  Serial.printf("[fb] %dx%d RGB565 = %lu bytes, free heap %lu\n",
                kFbWidth, kFbHeight,
                static_cast<unsigned long>(sizeof(uint16_t) * kFbWidth * kFbHeight),
                static_cast<unsigned long>(rp2040.getFreeHeap()));

  gOverlayScratch = new (std::nothrow) uint16_t[kFbWidth * kOverlayBandHeight];
  if (!gOverlayScratch) {
    Serial.println("[ui] overlay scratch allocation failed");
    gDisplay.fillScreen(paint::kRed);
    return false;
  }
  Serial.printf("[ui] overlay scratch %dx%d = %lu bytes, free heap %lu\n",
                kFbWidth, kOverlayBandHeight,
                static_cast<unsigned long>(sizeof(uint16_t) * kFbWidth *
                                           kOverlayBandHeight),
                static_cast<unsigned long>(rp2040.getFreeHeap()));

  gCanvas.setTarget(gFramebuffer, kFbWidth, paint::ui_layout::kCanvas);
  gStroke.setCanvas(&gCanvas);
  gStroke.setUndo(&gUndo);
  return true;
}

// Flushes framebuffer pixels to the panel. While a shape is being dragged its
// preview is painted over the outgoing rows here; it is clipped to the canvas
// and never stored in the framebuffer.
void flushDisplayRect(const paint::Rect& rect) {
  if (!rect.empty()) {
    gDisplay.flush(rect, gFramebuffer, kFbWidth,
                   gShape.active() ? shapePreviewRowFilter : nullptr);
  }
}

// Show an opaque UI overlay (sheet, full-screen screen, or toast) without
// losing the canvas pixels underneath. Each horizontal band is composed,
// flushed, and then restored from a small scratch buffer.
void presentOverlayRect(const paint::Rect& rect) {
  if (rect.empty() || !gOverlayScratch) {
    return;
  }

  for (int y = rect.y; y < rect.bottom(); y += kOverlayBandHeight) {
    int h = rect.bottom() - y;
    if (h > kOverlayBandHeight) {
      h = kOverlayBandHeight;
    }
    if (h <= 0) {
      break;
    }

    for (int row = 0; row < h; ++row) {
      std::memcpy(gOverlayScratch + row * rect.w,
                  gFramebuffer + (y + row) * kFbWidth + rect.x,
                  static_cast<size_t>(rect.w) * sizeof(uint16_t));
    }

    const paint::Rect band{rect.x, static_cast<int16_t>(y), rect.w,
                           static_cast<int16_t>(h)};
    const uint32_t start = micros();
    gUi.compose(gFramebuffer, kFbWidth, band);
    flushComposedRect(band);
    const uint32_t elapsed = micros() - start;

    for (int row = 0; row < h; ++row) {
      std::memcpy(gFramebuffer + (y + row) * kFbWidth + rect.x,
                  gOverlayScratch + row * rect.w,
                  static_cast<size_t>(rect.w) * sizeof(uint16_t));
    }

#ifdef PAINT_DIAG
    Serial.printf("[ui] overlay band %d,%d %dx%d: %lu us\n", band.x, band.y,
                  band.w, band.h, static_cast<unsigned long>(elapsed));
#endif
  }
}

void recomposeScreen() {
  gUi.compose(gFramebuffer, kFbWidth, kScreenRect);
  flushDisplayRect(kScreenRect);
  gUi.clearDirty();
}

void initializeCanvasBase() {
  gCanvas.setTarget(gFramebuffer, kFbWidth, paint::ui_layout::kCanvas);
  gCanvas.clear(paint::config::kPaperColor);
  gCanvas.clearDirty();

  recomposeScreen();
  gUndo.clear();
  gUi.setUndoRedoAvailable(false, false);
  gBaseReady = true;
  Serial.println("[paint] canvas layer ready");
}

// Return to a valid canvas layer without composing drawCanvasScreen() over
// the framebuffer. The canvas pixels live in the framebuffer itself, so a full
// compose would replace them with paper and lose the current drawing. Normally
// the base layer is already present; only the live top bar needs composing.
// Splash and boot-recovery have not established a canvas layer yet, so those
// paths still need the full initialize.
void showCanvasFromBase() {
  const paint::Screen previous = gUi.screen();
  gUi.showCanvas();

  if (!gBaseReady || previous == paint::Screen::Splash ||
      previous == paint::Screen::Recovery) {
    initializeCanvasBase();
    return;
  }

  const paint::Rect& top = paint::ui_layout::kTopBar;
  gUi.compose(gFramebuffer, kFbWidth, top);
  flushDisplayRect(top);
  flushDisplayRect(paint::ui_layout::kCanvas);
  gCanvas.clearDirty();
  gUi.clearDirty();
}

void showSplash() {
  gUi.render(gFramebuffer, kFbWidth, kScreenRect);
  const paint::Rect initialDirty = gUi.takeDirty();
  const uint32_t start = micros();
  gDisplay.flush(initialDirty, gFramebuffer, kFbWidth);
  const uint32_t elapsed = micros() - start;
  Serial.printf("[disp] splash flush: %lu us\n", static_cast<unsigned long>(elapsed));
}

void presentSplash() {
  if (gUi.dirty()) {
    recomposeScreen();
  }
}

void presentCanvas() {
  flushCanvasDirty();
#ifdef PAINT_DIAG
  if (gStrokeDownUs != 0) {
    Serial.printf("[paint] first flush after %lu us\n",
                  static_cast<unsigned long>(micros() - gStrokeDownUs));
    gStrokeDownUs = 0;
  }
#endif
}

void presentUiDirty() {
  if (!gUi.dirty()) {
    return;
  }
  const int count = gUi.dirtyCount();
  for (int i = 0; i < count; ++i) {
    const paint::Rect dirty = gUi.dirtyRect(i);
#ifdef PAINT_DIAG
    const uint32_t start = micros();
#endif
    presentDirtyRect(dirty);
#ifdef PAINT_DIAG
    const uint32_t elapsed = micros() - start;
    Serial.printf("[ui] present %d/%d %d,%d %dx%d: %lu us\n",
                  i + 1, count, dirty.x, dirty.y, dirty.w, dirty.h,
                  static_cast<unsigned long>(elapsed));
#endif
  }
  gUi.clearDirty();
}

}  // namespace app
