#pragma once

#include <cstdint>

#include "paint/canvas.h"
#include "paint/geometry.h"
#include "paint/undo.h"

namespace paint {

// Scanline flood fill with exact RGB565 matching, clipped to the canvas. Every
// span is captured in undo before it is written when undo is non-null. Returns
// false if the seed stack overflowed; the part already filled stays painted.
constexpr int kFloodStackSize = 1024;

bool floodFill(Canvas& canvas, UndoStack* undo, Point seed, uint16_t color);

}  // namespace paint
