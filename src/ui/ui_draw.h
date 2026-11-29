#pragma once

// Private drawing vocabulary shared by the UI translation units: the chrome
// colour scheme plus text, button and icon helpers. Not part of the public UI
// API; only src/ui/*.cpp include it.

#include <cstdint>

#include "paint/color.h"
#include "paint/geometry.h"
#include "ui/ui.h"

namespace paint {
namespace ui_draw {

constexpr uint16_t kChrome = rgb565(28, 28, 34);
constexpr uint16_t kChromeLine = rgb565(64, 64, 72);
constexpr uint16_t kButton = rgb565(48, 48, 58);
constexpr uint16_t kButtonPressed = rgb565(78, 78, 92);
constexpr uint16_t kButtonActive = rgb565(0, 78, 104);
constexpr uint16_t kButtonBorder = rgb565(80, 80, 90);
constexpr uint16_t kAccent = rgb565(0, 170, 220);
constexpr uint16_t kSheet = rgb565(38, 38, 46);
constexpr uint16_t kSheetItem = rgb565(54, 54, 64);
constexpr uint16_t kSheetItemActive = rgb565(0, 96, 128);
constexpr uint16_t kText = kWhite;
constexpr uint16_t kTextDim = rgb565(160, 160, 170);
constexpr uint16_t kDisabled = rgb565(105, 105, 115);
constexpr uint16_t kDanger = rgb565(220, 64, 64);
constexpr uint16_t kToastBg = rgb565(20, 20, 26);
constexpr uint16_t kSplashBg = rgb565(12, 12, 18);
constexpr uint16_t kModalDim = rgb565(8, 8, 12);

inline bool isShapeTool(Tool tool) {
  return tool == Tool::Line || tool == Tool::Rect || tool == Tool::Ellipse;
}

inline bool rectContains(const Rect& outer, const Rect& inner) {
  return !outer.empty() && !inner.empty() && inner.x >= outer.x &&
         inner.y >= outer.y && inner.right() <= outer.right() &&
         inner.bottom() <= outer.bottom();
}

// Text placed inside `area`: centred, or vertically centred and inset from the
// left/right edge.
void drawTextCentered(uint16_t* fb, int fbWidth, const Rect& clip, const Rect& area,
                      const char* text, uint16_t color, uint8_t scale);
void drawTextLeftCentered(uint16_t* fb, int fbWidth, const Rect& clip, const Rect& area,
                          const char* text, uint16_t color, uint8_t scale, int inset);
void drawTextRightCentered(uint16_t* fb, int fbWidth, const Rect& clip,
                           const Rect& area, const char* text, uint16_t color,
                           uint8_t scale, int inset);

void drawButtonFrame(uint16_t* fb, int fbWidth, const Rect& clip, const Rect& r,
                     bool pressed, bool active, bool disabled);

// A neutral "Cancel" button plus a highlighted confirm button, as used by the
// bottom-sheet confirmations and the HSV picker.
void drawDialogButtons(uint16_t* fb, int fbWidth, const Rect& clip,
                       const Rect& cancel, const Rect& ok, const char* okLabel);

void drawArrowIcon(uint16_t* fb, int fbWidth, const Rect& clip, const Rect& r,
                   bool right, uint16_t color);
void drawMenuIcon(uint16_t* fb, int fbWidth, const Rect& clip, const Rect& r,
                  uint16_t color);
void drawSizeIcon(uint16_t* fb, int fbWidth, const Rect& clip, const Rect& r,
                  uint8_t size, uint16_t color);
void drawColorIcon(uint16_t* fb, int fbWidth, const Rect& clip, const Rect& r,
                   uint16_t color);
void drawToolIcon(uint16_t* fb, int fbWidth, const Rect& clip, const Rect& r,
                  Tool tool, uint16_t color);

}  // namespace ui_draw
}  // namespace paint
