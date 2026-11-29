// PAINT_DIAG builds only: display benchmarks and undo/stroke timing.

#ifdef PAINT_DIAG

#include <Arduino.h>

#include "app/app.h"
#include "display/dirty.h"
#include "display/gfx.h"
#include "paint/color.h"

namespace app {

namespace {

paint::DirtyRegion gDirty;

void flushScreen() {
  gDirty.add(kScreenRect);
  gDisplay.flush(gDirty.take(), gFramebuffer, kFbWidth);
}

}  // namespace

uint32_t gStrokeDownUs = 0;

void printUndoUsage(const char* tag) {
  const paint::UndoStack::Usage usage = gUndo.usage();
  Serial.printf("[undo] %s actions=%d records=%d bytes=%d\n", tag,
                usage.actions, usage.records, usage.bytes);
}

void runBenchmarks() {
  paint::gfx::fillRect(gFramebuffer, kFbWidth, kScreenRect, kScreenRect, paint::kBlack);

  uint32_t start = micros();
  gDisplay.fillScreen(paint::kBlack);
  uint32_t elapsed = micros() - start;
  Serial.printf("[bench] fillScreen 320x480: %lu us\n", static_cast<unsigned long>(elapsed));

  const paint::Rect rect = {64, 64, 64, 64};
  paint::gfx::fillRect(gFramebuffer, kFbWidth, kScreenRect, rect, paint::kRed);
  start = micros();
  gDisplay.flush(rect, gFramebuffer, kFbWidth);
  elapsed = micros() - start;
  Serial.printf("[bench] 64x64 rect flush: %lu us\n", static_cast<unsigned long>(elapsed));

  paint::gfx::drawLine(gFramebuffer, kFbWidth, kScreenRect, {20, 432}, {300, 432}, paint::kGreen);
  const paint::Rect lineBox = {20, 432, 281, 1};
  start = micros();
  gDisplay.flush(lineBox, gFramebuffer, kFbWidth);
  elapsed = micros() - start;
  Serial.printf("[bench] 432px line flush: %lu us\n", static_cast<unsigned long>(elapsed));

  start = micros();
  flushScreen();
  elapsed = micros() - start;
  Serial.printf("[bench] full-screen flush: %lu us\n", static_cast<unsigned long>(elapsed));
}

}  // namespace app

#endif  // PAINT_DIAG
