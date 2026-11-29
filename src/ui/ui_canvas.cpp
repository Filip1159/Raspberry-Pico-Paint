// Canvas screen: splash, top bar and taps on the canvas.

#include "ui/ui.h"

#include <cstdio>
#include <cstring>

#include "display/gfx.h"
#include "ui_draw.h"
#include "version.h"

namespace paint {

using namespace ui_draw;

// Top-bar buttons activate on release over the same button; any other tap on
// the canvas only matters while a sheet is open (strokes are main's job).
void Ui::updateCanvas(const TouchFrame& frame, uint32_t nowMs) {
  const int fired = press_.update(frame, ui_layout::kButtons, 6, dirty_);
  if (fired != PressTracker::kNone) {
    activateTopBar(fired, nowMs);
    return;
  }
  // A release that ended a top-bar press is consumed even when it slid off.
  if (frame.up && !press_.ended() && frame.tap) {
    handleCanvasTap({frame.x, frame.y}, nowMs);
  }
}

void Ui::pickColor(uint16_t color, uint32_t nowMs) {
  color_ = color;
  rememberColor(color_);
  dirty_.add(ui_layout::kButtons[2]);
  showToast("Colour picked", nowMs);
}

void Ui::activateTopBar(int index, uint32_t nowMs) {
  switch (index) {
    case 0:
      setSheet(sheet_ == Sheet::Tools ? Sheet::None : Sheet::Tools);
      break;
    case 1:
      setSheet(sheet_ == Sheet::Size ? Sheet::None : Sheet::Size);
      break;
    case 2:
      setSheet(sheet_ == Sheet::Palette ? Sheet::None : Sheet::Palette);
      break;
    case 3:
      if (undoAvailable_) {
        setSheet(Sheet::None);
        pushRequest(UiRequestKind::Undo);
      } else {
        showToast("Nothing to undo", nowMs);
      }
      break;
    case 4:
      if (redoAvailable_) {
        setSheet(Sheet::None);
        pushRequest(UiRequestKind::Redo);
      } else {
        showToast("Nothing to redo", nowMs);
      }
      break;
    case 5:
      setSheet(sheet_ == Sheet::Menu ? Sheet::None : Sheet::Menu);
      break;
    default:
      break;
  }
}

void Ui::handleCanvasTap(Point p, uint32_t nowMs) {
  if (sheet_ == Sheet::None) {
    return;
  }

  if (ui_layout::sheetRect(sheet_).contains(p)) {
    activateSheetItem(p, nowMs);
  } else {
    setSheet(Sheet::None);
  }
}

void Ui::drawSplash(uint16_t* fb, int fbWidth, const Rect& clip) {
  gfx::fillRect(fb, fbWidth, clip, ui_layout::kScreen, kSplashBg);

  // Simple painted-palette mark: a ring with three colour dots and a brush.
  const Point mark{160, 94};
  gfx::drawCircle(fb, fbWidth, clip, mark, 40, kAccent);
  gfx::drawCircle(fb, fbWidth, clip, mark, 39, kChromeLine);
  gfx::fillCircle(fb, fbWidth, clip, {133, 82}, 7, kRed);
  gfx::fillCircle(fb, fbWidth, clip, {160, 73}, 7, kGreen);
  gfx::fillCircle(fb, fbWidth, clip, {187, 82}, 7, kBlue);
  drawToolIcon(fb, fbWidth, clip, {136, 92, 48, 48}, Tool::Brush, kWhite);

  drawTextCentered(fb, fbWidth, clip, {0, 150, 320, 90}, "Pico Paint", kWhite,
                   4);
  drawTextCentered(fb, fbWidth, clip, {0, 228, 320, 30},
                   "Draw. Save. Update.", kAccent, 2);

  char buffer[32];
  std::snprintf(buffer, sizeof(buffer), "v%s", PAINT_VERSION);
  drawTextCentered(fb, fbWidth, clip, {0, 264, 320, 24}, buffer, kTextDim, 2);
  drawTextCentered(fb, fbWidth, clip, {0, 304, 320, 24},
                   "Hold to skip", kTextDim, 2);

  constexpr int swatch = 12;
  const int startX = (config::kScreenWidth - ui_layout::kPaletteCount * swatch) / 2;
  for (int i = 0; i < ui_layout::kPaletteCount; ++i) {
    gfx::fillRect(fb, fbWidth, clip,
                  {static_cast<int16_t>(startX + i * swatch), 360, swatch, 10},
                  ui_layout::kPalette[i]);
  }
}

void Ui::drawCanvasScreen(uint16_t* fb, int fbWidth, const Rect& clip) {
  gfx::fillRect(fb, fbWidth, clip, ui_layout::kScreen, kChrome);
  gfx::fillRect(fb, fbWidth, clip, ui_layout::kCanvas, config::kPaperColor);
  drawTopBar(fb, fbWidth, clip);
  if (sheet_ != Sheet::None) {
    drawSheet(fb, fbWidth, clip);
  }
}

void Ui::drawTopBar(uint16_t* fb, int fbWidth, const Rect& clip) {
  gfx::fillRect(fb, fbWidth, clip, ui_layout::kTopBar, kChrome);
  gfx::hline(fb, fbWidth, clip, 0, config::kTopBarHeight - 1, config::kScreenWidth,
             kChromeLine);

  for (int i = 0; i < 6; ++i) {
    const Rect r = ui_layout::kButtons[i];
    const bool active = (i == 0 && sheet_ == Sheet::Tools) ||
                        (i == 1 && sheet_ == Sheet::Size) ||
                        (i == 2 &&
                         (sheet_ == Sheet::Palette || sheet_ == Sheet::Hsv)) ||
                        (i == 5 && sheet_ == Sheet::Menu);
    const bool pressed = press_.isPressed(i);
    const bool disabled = (i == 3 && !undoAvailable_) ||
                          (i == 4 && !redoAvailable_);

    drawButtonFrame(fb, fbWidth, clip, r, pressed, active, disabled);

    switch (i) {
      case 0:
        drawToolIcon(fb, fbWidth, clip, r, tool_, kText);
        break;
      case 1:
        drawSizeIcon(fb, fbWidth, clip, r, brushSize_, kText);
        break;
      case 2:
        drawColorIcon(fb, fbWidth, clip, r, color_);
        break;
      case 3:
        drawArrowIcon(fb, fbWidth, clip, r, false, disabled ? kDisabled : kText);
        break;
      case 4:
        drawArrowIcon(fb, fbWidth, clip, r, true, disabled ? kDisabled : kText);
        break;
      case 5:
        drawMenuIcon(fb, fbWidth, clip, r, kText);
        break;
      default:
        break;
    }
  }
}

}  // namespace paint
