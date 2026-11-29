#include "ui_draw.h"

#include "display/gfx.h"

namespace paint {
namespace ui_draw {

void drawTextCentered(uint16_t* fb, int fbWidth, const Rect& clip, const Rect& area,
                      const char* text, uint16_t color, uint8_t scale) {
  if (!text) {
    return;
  }
  const int textW = gfx::textWidth(text, scale);
  const int textH = 8 * scale;
  const int x = area.x + (area.w - textW) / 2;
  const int y = area.y + (area.h - textH) / 2;
  gfx::drawText(fb, fbWidth, clip, {static_cast<int16_t>(x), static_cast<int16_t>(y)},
                text, color, scale);
}

void drawTextLeftCentered(uint16_t* fb, int fbWidth, const Rect& clip, const Rect& area,
                          const char* text, uint16_t color, uint8_t scale, int inset) {
  if (!text) {
    return;
  }
  const int textH = 8 * scale;
  const int x = area.x + inset;
  const int y = area.y + (area.h - textH) / 2;
  gfx::drawText(fb, fbWidth, clip, {static_cast<int16_t>(x), static_cast<int16_t>(y)},
                text, color, scale);
}

void drawTextRightCentered(uint16_t* fb, int fbWidth, const Rect& clip,
                           const Rect& area, const char* text, uint16_t color,
                           uint8_t scale, int inset) {
  if (!text) {
    return;
  }
  const int textW = gfx::textWidth(text, scale);
  const int textH = 8 * scale;
  const int x = area.right() - inset - textW;
  const int y = area.y + (area.h - textH) / 2;
  gfx::drawText(fb, fbWidth, clip, {static_cast<int16_t>(x), static_cast<int16_t>(y)},
                text, color, scale);
}

void drawButtonFrame(uint16_t* fb, int fbWidth, const Rect& clip, const Rect& r,
                     bool pressed, bool active, bool disabled) {
  const uint16_t fill = pressed ? kButtonPressed : (active ? kButtonActive : kButton);
  const uint16_t border = active ? kAccent : (disabled ? kDisabled : kButtonBorder);
  gfx::fillRect(fb, fbWidth, clip, r, fill);
  gfx::drawRect(fb, fbWidth, clip, r, border);
}

void drawDialogButtons(uint16_t* fb, int fbWidth, const Rect& clip,
                       const Rect& cancel, const Rect& ok, const char* okLabel) {
  gfx::fillRect(fb, fbWidth, clip, cancel, kButton);
  gfx::drawRect(fb, fbWidth, clip, cancel, kButtonBorder);
  drawTextCentered(fb, fbWidth, clip, cancel, "Cancel", kText, 2);
  gfx::fillRect(fb, fbWidth, clip, ok, kButtonActive);
  gfx::drawRect(fb, fbWidth, clip, ok, kAccent);
  drawTextCentered(fb, fbWidth, clip, ok, okLabel, kText, 2);
}

void drawArrowIcon(uint16_t* fb, int fbWidth, const Rect& clip, const Rect& r,
                   bool right, uint16_t color) {
  const int cx = r.x + r.w / 2;
  const int cy = r.y + r.h / 2;
  const int dir = right ? 1 : -1;
  const int headX = cx + dir * 8;
  const int tailX = cx - dir * 8;

  gfx::drawLine(fb, fbWidth, clip, {static_cast<int16_t>(tailX), static_cast<int16_t>(cy - 6)},
                {static_cast<int16_t>(headX), static_cast<int16_t>(cy - 6)}, color);
  gfx::drawLine(fb, fbWidth, clip, {static_cast<int16_t>(headX), static_cast<int16_t>(cy - 6)},
                {static_cast<int16_t>(headX - dir * 6), static_cast<int16_t>(cy - 12)}, color);
  gfx::drawLine(fb, fbWidth, clip, {static_cast<int16_t>(headX), static_cast<int16_t>(cy - 6)},
                {static_cast<int16_t>(headX - dir * 6), static_cast<int16_t>(cy)}, color);
  gfx::drawLine(fb, fbWidth, clip, {static_cast<int16_t>(tailX), static_cast<int16_t>(cy - 6)},
                {static_cast<int16_t>(tailX), static_cast<int16_t>(cy + 4)}, color);
}

void drawMenuIcon(uint16_t* fb, int fbWidth, const Rect& clip, const Rect& r, uint16_t color) {
  const int cx = r.x + r.w / 2;
  const int cy = r.y + r.h / 2;
  for (int i = -1; i <= 1; ++i) {
    gfx::fillRect(fb, fbWidth, clip,
                  {static_cast<int16_t>(cx - 8), static_cast<int16_t>(cy + i * 6 - 1), 16, 2},
                  color);
  }
}

void drawSizeIcon(uint16_t* fb, int fbWidth, const Rect& clip, const Rect& r,
                  uint8_t size, uint16_t color) {
  const int cx = r.x + r.w / 2;
  const int cy = r.y + r.h / 2;
  gfx::drawCircle(fb, fbWidth, clip, {static_cast<int16_t>(cx), static_cast<int16_t>(cy)}, 10, color);
  const int inner = 2 + size / 8;
  gfx::fillCircle(fb, fbWidth, clip, {static_cast<int16_t>(cx), static_cast<int16_t>(cy)}, inner, color);
}

void drawColorIcon(uint16_t* fb, int fbWidth, const Rect& clip, const Rect& r, uint16_t color) {
  const int cx = r.x + r.w / 2;
  const int cy = r.y + r.h / 2;
  gfx::fillCircle(fb, fbWidth, clip, {static_cast<int16_t>(cx), static_cast<int16_t>(cy)}, 9, color);
  gfx::drawCircle(fb, fbWidth, clip, {static_cast<int16_t>(cx), static_cast<int16_t>(cy)}, 10, kWhite);
}

void drawToolIcon(uint16_t* fb, int fbWidth, const Rect& clip, const Rect& r,
                  Tool tool, uint16_t color) {
  const int cx = r.x + r.w / 2;
  const int cy = r.y + r.h / 2;

  switch (tool) {
    case Tool::Brush:
      for (int offset = -1; offset <= 1; ++offset) {
        gfx::drawLine(fb, fbWidth, clip,
                      {static_cast<int16_t>(cx - 8), static_cast<int16_t>(cy + 8 + offset)},
                      {static_cast<int16_t>(cx + 8), static_cast<int16_t>(cy - 8 + offset)}, color);
      }
      gfx::drawLine(fb, fbWidth, clip, {static_cast<int16_t>(cx + 8), static_cast<int16_t>(cy - 8)},
                    {static_cast<int16_t>(cx + 12), static_cast<int16_t>(cy - 4)}, color);
      gfx::drawLine(fb, fbWidth, clip, {static_cast<int16_t>(cx + 8), static_cast<int16_t>(cy - 8)},
                    {static_cast<int16_t>(cx + 4), static_cast<int16_t>(cy - 12)}, color);
      gfx::fillRect(fb, fbWidth, clip,
                    {static_cast<int16_t>(cx - 10), static_cast<int16_t>(cy + 10), 3, 3}, color);
      break;
    case Tool::Eraser:
      gfx::drawRect(fb, fbWidth, clip,
                    {static_cast<int16_t>(cx - 9), static_cast<int16_t>(cy - 6), 18, 12}, color);
      gfx::drawLine(fb, fbWidth, clip, {static_cast<int16_t>(cx - 9), static_cast<int16_t>(cy + 6)},
                    {static_cast<int16_t>(cx + 9), static_cast<int16_t>(cy - 6)}, color);
      break;
    case Tool::Line:
      gfx::drawLine(fb, fbWidth, clip, {static_cast<int16_t>(cx - 9), static_cast<int16_t>(cy + 9)},
                    {static_cast<int16_t>(cx + 9), static_cast<int16_t>(cy - 9)}, color);
      break;
    case Tool::Rect:
      gfx::drawRect(fb, fbWidth, clip,
                    {static_cast<int16_t>(cx - 9), static_cast<int16_t>(cy - 7), 18, 14}, color);
      break;
    case Tool::Ellipse:
      gfx::drawCircle(fb, fbWidth, clip, {static_cast<int16_t>(cx), static_cast<int16_t>(cy)}, 9, color);
      break;
    case Tool::Fill:
      gfx::fillRect(fb, fbWidth, clip,
                    {static_cast<int16_t>(cx - 8), static_cast<int16_t>(cy + 2), 12, 6}, color);
      gfx::drawLine(fb, fbWidth, clip, {static_cast<int16_t>(cx - 4), static_cast<int16_t>(cy + 2)},
                    {static_cast<int16_t>(cx + 6), static_cast<int16_t>(cy - 8)}, color);
      gfx::fillCircle(fb, fbWidth, clip,
                      {static_cast<int16_t>(cx + 9), static_cast<int16_t>(cy + 9)}, 2, color);
      break;
    case Tool::Picker:
      gfx::drawLine(fb, fbWidth, clip, {static_cast<int16_t>(cx - 8), static_cast<int16_t>(cy + 8)},
                    {static_cast<int16_t>(cx + 6), static_cast<int16_t>(cy - 6)}, color);
      gfx::drawCircle(fb, fbWidth, clip,
                      {static_cast<int16_t>(cx + 8), static_cast<int16_t>(cy - 8)}, 3, color);
      gfx::fillCircle(fb, fbWidth, clip,
                      {static_cast<int16_t>(cx + 8), static_cast<int16_t>(cy - 8)}, 1, color);
      break;
  }
}

}  // namespace ui_draw
}  // namespace paint
