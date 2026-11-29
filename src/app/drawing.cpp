// Canvas input: brush and eraser strokes, shapes, flood fill and the colour
// picker, plus the undo bookkeeping around them.

#include <Arduino.h>

#include "app/app.h"
#include "paint/brush.h"
#include "paint/fill.h"

namespace app {

namespace {

paint::ShapeKind gShapeKind = paint::ShapeKind::Line;
paint::Point gShapeStart;

paint::Point clampToCanvas(paint::Point p) {
  return paint::ui_layout::clampCanvasPoint(p);
}

paint::ShapeKind shapeKindFor(paint::Tool tool) {
  switch (tool) {
    case paint::Tool::Rect:
      return paint::ShapeKind::Rect;
    case paint::Tool::Ellipse:
      return paint::ShapeKind::Ellipse;
    default:
      return paint::ShapeKind::Line;
  }
}

void cancelShape() {
  if (gShape.active()) {
    gShape.cancel(gCanvas);
  }
}

bool startsOnCanvas(const paint::TouchFrame& frame) {
  return frame.down && frame.y >= paint::config::kTopBarHeight;
}

void handleBrushInput(const paint::TouchFrame& frame, uint32_t now) {
  if (startsOnCanvas(frame)) {
#ifdef PAINT_DIAG
    gStrokeDownUs = micros();
#endif
    const bool eraser = gUi.tool() == paint::Tool::Eraser;
    const uint16_t color = eraser ? paint::config::kPaperColor : gUi.color();
    gUndo.beginAction();
    gStroke.begin(paint::brushMaskForSize(gUi.brushSize()), color,
                  clampToCanvas({frame.x, frame.y}));
  } else if (gStroke.active() && frame.move) {
    gStroke.move(clampToCanvas({frame.x, frame.y}));
  } else if (gStroke.active() && frame.up) {
    gStroke.end(clampToCanvas({frame.x, frame.y}));
    gUndo.commit();
    markDocumentDirty();
#ifdef PAINT_DIAG
    printUndoUsage("commit");
#endif
    if (gUndo.takeOverflow()) {
      gUi.notify("Stroke too large to undo", now);
    }
    gUi.setUndoRedoAvailable(gUndo.canUndo(), gUndo.canRedo());
  }
}

void handleShapeInput(const paint::TouchFrame& frame, uint32_t now) {
  if (startsOnCanvas(frame)) {
    gShapeKind = shapeKindFor(gUi.tool());
    gShapeStart = clampToCanvas({frame.x, frame.y});
    gShape.update(gCanvas, gShapeKind, gShapeStart, gShapeStart, gUi.color(),
                  gUi.shapeFilled(), gUi.brushSize());
  } else if (gShape.active() && frame.move) {
    gShape.update(gCanvas, gShapeKind, gShapeStart,
                  clampToCanvas({frame.x, frame.y}), gUi.color(),
                  gUi.shapeFilled(), gUi.brushSize());
  } else if (gShape.active() && frame.up) {
    // Releasing over the toolbar cancels, matching the "drag off-canvas to
    // cancel" rule; a release inside the canvas clamps to the edge.
    if (!paint::ui_layout::kCanvas.contains(
            {static_cast<int16_t>(frame.x), static_cast<int16_t>(frame.y)})) {
      gShape.cancel(gCanvas);
    } else {
      gShape.commit(gCanvas, gUndo, gShapeKind, gShapeStart,
                    clampToCanvas({frame.x, frame.y}), gUi.color(),
                    gUi.shapeFilled(), gUi.brushSize());
      gUndo.commit();
      markDocumentDirty();
      finishUndoAction(now);
    }
  }
}

void handleFillInput(const paint::TouchFrame& frame, uint32_t now) {
  if (!startsOnCanvas(frame)) {
    return;
  }
  gUndo.beginAction();
  const bool filled = paint::floodFill(
      gCanvas, &gUndo, clampToCanvas({frame.x, frame.y}), gUi.color());
  gUndo.commit();
  if (filled) {
    markDocumentDirty();
  }
  finishUndoAction(now);
  if (!filled) {
    gUi.notify("Fill area too complex", now);
  }
}

void handlePickerInput(const paint::TouchFrame& frame, uint32_t now) {
  if (!startsOnCanvas(frame)) {
    return;
  }
  const paint::Point p = clampToCanvas({frame.x, frame.y});
  gUi.pickColor(gCanvas.pixel(p.x, p.y), now);
}

}  // namespace

paint::Canvas gCanvas;
paint::StrokeController gStroke;
paint::UndoStack gUndo;
paint::ShapePreview gShape;

void handleCanvasInput(const paint::TouchFrame& frame, uint32_t now) {
  switch (gUi.tool()) {
    case paint::Tool::Brush:
    case paint::Tool::Eraser:
      handleBrushInput(frame, now);
      break;
    case paint::Tool::Line:
    case paint::Tool::Rect:
    case paint::Tool::Ellipse:
      handleShapeInput(frame, now);
      break;
    case paint::Tool::Fill:
      handleFillInput(frame, now);
      break;
    case paint::Tool::Picker:
      handlePickerInput(frame, now);
      break;
  }
}

// A brush stroke or shape drag is in progress.
bool gestureActive() { return gShape.active() || gStroke.active(); }

// Ends any gesture in progress: drops the shape preview and closes an active
// brush stroke's undo action (its dabs are already on the canvas). Returns
// true if a stroke was closed, so the caller can refresh undo state.
bool abortGesture() {
  cancelShape();
  if (!gStroke.active()) {
    return false;
  }
  gStroke.cancel();
  gUndo.commit();
  return true;
}

void finishUndoAction(uint32_t nowMs) {
  if (gUndo.takeOverflow()) {
    gUi.notify("Stroke too large to undo", nowMs);
  }
  gUi.setUndoRedoAvailable(gUndo.canUndo(), gUndo.canRedo());
}

}  // namespace app
