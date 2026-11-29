// Bottom sheets: tools, size, palette, HSV picker, menu and confirmations.

#include "ui/ui.h"

#include <cstdio>
#include <cstring>

#include "display/gfx.h"
#include "ui_draw.h"

namespace paint {

using namespace ui_draw;

namespace {

const char* const kToolNames[7] = {"Brush", "Eraser", "Line", "Rect", "Ellipse", "Fill", "Picker"};

// Menu rows, top to bottom.
enum MenuItem : int {
  kMenuNew,
  kMenuSave,
  kMenuSaveAs,
  kMenuGallery,
  kMenuSettings,
  kMenuNetwork,
  kMenuAbout,
  kMenuItemCount,
};

const char* const kMenuNames[kMenuItemCount] = {
    "New canvas", "Save", "Save as", "Gallery", "Settings", "Wi-Fi & OTA", "About"};

// The sub-screen a menu row opens, or Canvas for rows that do not open one.
constexpr Screen menuScreen(int item) {
  switch (item) {
    case kMenuGallery:
      return Screen::Gallery;
    case kMenuSettings:
      return Screen::Settings;
    case kMenuNetwork:
      return Screen::Network;
    case kMenuAbout:
      return Screen::About;
    default:
      return Screen::Canvas;
  }
}

constexpr int clampByte(int value) {
  return value < 0 ? 0 : (value > 255 ? 255 : value);
}

void drawHsvHueBar(uint16_t* fb, int fbWidth, const Rect& clip, const Rect& bar,
                   uint8_t hue) {
  constexpr int segments = 32;
  for (int i = 0; i < segments; ++i) {
    const int x0 = bar.x + (i * bar.w) / segments;
    const int x1 = bar.x + ((i + 1) * bar.w) / segments;
    const Rect cell{static_cast<int16_t>(x0), bar.y,
                    static_cast<int16_t>(x1 - x0), bar.h};
    if (cell.intersect(clip).empty()) {
      continue;
    }
    const uint8_t h = static_cast<uint8_t>((i * 255) / (segments - 1));
    gfx::fillRect(fb, fbWidth, clip, cell, hsvToRgb565(h, 255, 255));
  }
  gfx::drawRect(fb, fbWidth, clip, bar, kButtonBorder);

  const int markerX = bar.x + (hue * (bar.w - 1)) / 255;
  gfx::vline(fb, fbWidth, clip, markerX, bar.y - 3, bar.h + 6, kWhite);
  gfx::vline(fb, fbWidth, clip, markerX + 1, bar.y - 3, bar.h + 6, kBlack);
}

void drawHsvSquare(uint16_t* fb, int fbWidth, const Rect& clip, const Rect& square,
                   uint8_t hue, uint8_t saturation, uint8_t value) {
  // 32x32 cells are visually smooth at 200x140 and halve the number of
  // fillRect calls compared with the previous 64x48 grid. This is the dominant
  // cost when a hue tap has to repaint every cell.
  constexpr int columns = 32;
  constexpr int rows = 32;
  for (int row = 0; row < rows; ++row) {
    const int y0 = square.y + (row * square.h) / rows;
    const int y1 = square.y + ((row + 1) * square.h) / rows;
    if (y1 <= clip.y || y0 >= clip.bottom()) {
      continue;
    }
    const uint8_t v = static_cast<uint8_t>(255 - (row * 255) / (rows - 1));
    for (int column = 0; column < columns; ++column) {
      const int x0 = square.x + (column * square.w) / columns;
      const int x1 = square.x + ((column + 1) * square.w) / columns;
      if (x1 <= clip.x || x0 >= clip.right()) {
        continue;
      }
      const Rect cell{static_cast<int16_t>(x0), static_cast<int16_t>(y0),
                      static_cast<int16_t>(x1 - x0),
                      static_cast<int16_t>(y1 - y0)};
      const uint8_t s =
          static_cast<uint8_t>((column * 255) / (columns - 1));
      gfx::fillRect(fb, fbWidth, clip, cell, hsvToRgb565(hue, s, v));
    }
  }
  gfx::drawRect(fb, fbWidth, clip, square, kButtonBorder);

  const int markerX = square.x + (saturation * (square.w - 1)) / 255;
  const int markerY = square.y + ((255 - value) * (square.h - 1)) / 255;
  gfx::drawCircle(fb, fbWidth, clip,
                  {static_cast<int16_t>(markerX), static_cast<int16_t>(markerY)}, 7,
                  kWhite);
  gfx::drawCircle(fb, fbWidth, clip,
                  {static_cast<int16_t>(markerX), static_cast<int16_t>(markerY)}, 8,
                  kBlack);
}

}  // namespace

void Ui::promptSaveAs(const char* name) {
  std::snprintf(saveName_, sizeof(saveName_), "%s", name ? name : "");
  setSheet(Sheet::SaveAs);
  dirty_.add(ui_layout::kSheetConfirmNew);
}

void Ui::activateSheetItem(Point p, uint32_t nowMs) {
  const int item = ui_layout::hitSheetItem(sheet_, p);
  switch (sheet_) {
    case Sheet::Tools:
      activateToolsSheet(p, item, nowMs);
      break;
    case Sheet::Palette:
      activatePaletteSheet(p, item, nowMs);
      break;
    case Sheet::Size:
      activateSizeSheet(item, nowMs);
      break;
    case Sheet::Menu:
      activateMenuSheet(item);
      break;
    case Sheet::ConfirmNew:
    case Sheet::SaveAs:
      activateConfirmSheet(p);
      break;
    case Sheet::Hsv:
      activateHsvSheet(p, nowMs);
      break;
    default:
      break;
  }
}

void Ui::activateToolsSheet(Point p, int item, uint32_t nowMs) {
  // The options row (size, outline, filled) sits below the tool cells.
  const int option = ui_layout::hitToolOption(p);
  if (option == 0) {
    setSheet(Sheet::Size);
    return;
  }
  if (option == 1 || option == 2) {
    if (!isShapeTool(tool_)) {
      showToast("Shape tools only", nowMs);
      return;
    }
    const bool filled = option == 2;
    if (shapeFilled_ != filled) {
      shapeFilled_ = filled;
      dirty_.add(ui_layout::kToolsOptionsRow);
    }
    return;
  }
  if (item >= 0 && item < 7) {
    tool_ = static_cast<Tool>(item);
    dirty_.add(ui_layout::kButtons[0]);
    setSheet(Sheet::None);
    showToast(kToolNames[item], nowMs);
  }
}

void Ui::activatePaletteSheet(Point p, int item, uint32_t nowMs) {
  const int recent = ui_layout::hitPaletteRecent(p);
  if (ui_layout::hitPaletteHsv(p)) {
    openHsv();
  } else if (recent >= 0 && recent < recentCount_) {
    selectColor(recentColors_[recent], nowMs);
  } else if (item >= 0 && item < ui_layout::kPaletteCount) {
    selectColor(ui_layout::kPalette[item], nowMs);
  }
}

void Ui::activateSizeSheet(int item, uint32_t nowMs) {
  if (item < 0 || item >= ui_layout::kBrushSizeCount) {
    return;
  }
  brushSize_ = ui_layout::kBrushSizes[item];
  dirty_.add(ui_layout::kButtons[1]);
  setSheet(Sheet::None);
  char buffer[24];
  std::snprintf(buffer, sizeof(buffer), "%s %u px",
                isShapeTool(tool_) ? "Line" : "Brush",
                static_cast<unsigned>(brushSize_));
  showToast(buffer, nowMs);
}

void Ui::activateMenuSheet(int item) {
  if (item < 0 || item >= kMenuItemCount) {
    return;
  }
  if (item == kMenuNew) {
    setSheet(Sheet::ConfirmNew);
    return;
  }
  setSheet(Sheet::None);
  switch (item) {
    case kMenuSave:
      if (documentName_[0] != '\0') {
        pushRequest(UiRequestKind::Save, documentName_);
      } else {
        pushRequest(UiRequestKind::SaveAs);
      }
      break;
    case kMenuSaveAs:
      pushRequest(UiRequestKind::SaveAs);
      break;
    default:
      backScreen_ = Screen::Canvas;
      setScreen(menuScreen(item));
      break;
  }
}

// New canvas and Save as share the Cancel/OK layout.
void Ui::activateConfirmSheet(Point p) {
  if (ui_layout::kConfirmNewCancel.contains(p)) {
    setSheet(Sheet::None);
    return;
  }
  if (!ui_layout::kConfirmNewOk.contains(p)) {
    return;
  }
  if (sheet_ == Sheet::ConfirmNew) {
    setSheet(Sheet::None);
    pushRequest(UiRequestKind::NewCanvas);
  } else if (saveName_[0] != '\0') {
    setSheet(Sheet::None);
    pushRequest(UiRequestKind::Save, saveName_);
  }
}

void Ui::activateHsvSheet(Point p, uint32_t nowMs) {
  if (ui_layout::kHsvCancel.contains(p)) {
    setSheet(Sheet::None);
  } else if (ui_layout::kHsvOk.contains(p)) {
    selectColor(hsvToRgb565(hsvH_, hsvS_, hsvV_), nowMs);
  } else if (ui_layout::kHsvHueBar.contains(p)) {
    const Rect& bar = ui_layout::kHsvHueBar;
    setHsvHue(clampByte(((p.x - bar.x) * 255) / (bar.w - 1)));
  } else if (ui_layout::kHsvSquare.contains(p)) {
    const Rect& square = ui_layout::kHsvSquare;
    setHsvSaturationValue(
        clampByte(((p.x - square.x) * 255) / (square.w - 1)),
        clampByte(255 - ((p.y - square.y) * 255) / (square.h - 1)));
  }
}

void Ui::setHsvHue(int hue) {
  const Rect oldMarker = ui_layout::hsvHueMarkerRect(hsvH_);
  hsvH_ = static_cast<uint8_t>(hue);
  dirty_.add(oldMarker);
  dirty_.add(ui_layout::hsvHueMarkerRect(hsvH_));
  dirty_.add(ui_layout::kHsvSquarePaint);
  dirty_.add(ui_layout::kHsvPreview);
  dirty_.add(ui_layout::kHsvReadout);
}

void Ui::setHsvSaturationValue(int saturation, int value) {
  const Rect oldMarker = ui_layout::hsvMarkerRect(hsvS_, hsvV_);
  hsvS_ = static_cast<uint8_t>(saturation);
  hsvV_ = static_cast<uint8_t>(value);
  // The square's colours depend only on hue. Repaint just the pixels under
  // the old and new markers, not the whole 216x156 control.
  dirty_.add(oldMarker);
  dirty_.add(ui_layout::hsvMarkerRect(hsvS_, hsvV_));
  dirty_.add(ui_layout::kHsvPreview);
  dirty_.add(ui_layout::kHsvReadout);
}

// Makes `color` current from a sheet: palette swatch, recent colour or HSV OK.
void Ui::selectColor(uint16_t color, uint32_t nowMs) {
  color_ = color;
  rememberColor(color_);
  dirty_.add(ui_layout::kButtons[2]);
  setSheet(Sheet::None);
  showToast("Colour selected", nowMs);
}

void Ui::openHsv() {
  const Hsv hsv = rgb565ToHsv(color_);
  hsvH_ = hsv.h;
  hsvS_ = hsv.s;
  hsvV_ = hsv.v;
  setSheet(Sheet::Hsv);
}

void Ui::rememberColor(uint16_t color) {
  int existing = -1;
  for (int i = 0; i < recentCount_; ++i) {
    if (recentColors_[i] == color) {
      existing = i;
      break;
    }
  }
  if (existing == 0) {
    return;
  }

  int last = recentCount_;
  if (existing > 0) {
    last = existing;
  } else if (recentCount_ < ui_layout::kRecentColorCount) {
    ++recentCount_;
    last = recentCount_ - 1;
  } else {
    last = ui_layout::kRecentColorCount - 1;
  }

  for (int i = last; i > 0; --i) {
    recentColors_[i] = recentColors_[i - 1];
  }
  recentColors_[0] = color;
}

void Ui::drawSheet(uint16_t* fb, int fbWidth, const Rect& clip) {
  const Rect sheet = ui_layout::sheetRect(sheet_);
  if (sheet.empty()) {
    return;
  }

  gfx::fillRect(fb, fbWidth, clip, sheet, kSheet);
  gfx::fillRect(fb, fbWidth, clip,
                {sheet.x, sheet.y, sheet.w, 3}, kAccent);
  gfx::hline(fb, fbWidth, clip, sheet.x, static_cast<int16_t>(sheet.y + 3), sheet.w,
             kChromeLine);

  switch (sheet_) {
    case Sheet::Tools:
      drawToolsSheet(fb, fbWidth, clip, sheet);
      break;
    case Sheet::Palette:
      drawPaletteSheet(fb, fbWidth, clip, sheet);
      break;
    case Sheet::Size:
      drawSizeSheet(fb, fbWidth, clip, sheet);
      break;
    case Sheet::Menu:
      drawMenuSheet(fb, fbWidth, clip, sheet);
      break;
    case Sheet::SaveAs:
      drawSaveAsSheet(fb, fbWidth, clip, sheet);
      break;
    case Sheet::ConfirmNew:
      drawConfirmNewSheet(fb, fbWidth, clip, sheet);
      break;
    case Sheet::Hsv:
      drawHsvSheet(fb, fbWidth, clip, sheet);
      break;
    case Sheet::None:
      break;
  }
}

void Ui::drawToolsSheet(uint16_t* fb, int fbWidth, const Rect& clip,
                        const Rect& sheet) {
  gfx::drawText(fb, fbWidth, clip, {16, static_cast<int16_t>(sheet.y + 8)},
                "Tools", kText, 2);
  for (int i = 0; i < 7; ++i) {
    const Rect r = ui_layout::toolItemRect(i);
    const bool active = tool_ == static_cast<Tool>(i);
    gfx::fillRect(fb, fbWidth, clip, r, active ? kSheetItemActive : kSheetItem);
    gfx::drawRect(fb, fbWidth, clip, r, active ? kAccent : kButtonBorder);
    drawTextLeftCentered(fb, fbWidth, clip, r, kToolNames[i], kText, 2, 8);
  }

  // Contextual options row: brush size / line width entry point plus the
  // shape fill mode. Shapes are stroked with the same size as the brush.
  // Outline/filled are disabled while a non-shape tool is active.
  const Rect size = ui_layout::kToolsSizeButton;
  gfx::fillRect(fb, fbWidth, clip, size, kButton);
  gfx::drawRect(fb, fbWidth, clip, size, kButtonBorder);
  char sizeLabel[16];
  std::snprintf(sizeLabel, sizeof(sizeLabel), "Size %u",
                static_cast<unsigned>(brushSize_));
  drawTextCentered(fb, fbWidth, clip, size, sizeLabel, kText, 2);

  const bool shapes = isShapeTool(tool_);
  const struct {
    Rect rect;
    const char* label;
    bool active;
  } options[2] = {
      {ui_layout::kToolsOutlineButton, "Outline", shapes && !shapeFilled_},
      {ui_layout::kToolsFilledButton, "Filled", shapes && shapeFilled_},
  };
  for (const auto& option : options) {
    const uint16_t fill = option.active ? kSheetItemActive : kButton;
    const uint16_t border =
        option.active ? kAccent : (shapes ? kButtonBorder : kDisabled);
    gfx::fillRect(fb, fbWidth, clip, option.rect, fill);
    gfx::drawRect(fb, fbWidth, clip, option.rect, border);
    drawTextCentered(fb, fbWidth, clip, option.rect, option.label,
                     shapes ? kText : kDisabled, 2);
  }
}

void Ui::drawPaletteSheet(uint16_t* fb, int fbWidth, const Rect& clip,
                          const Rect& sheet) {
  gfx::drawText(fb, fbWidth, clip, {16, static_cast<int16_t>(sheet.y + 8)},
                "Colour", kText, 2);
  const Rect hsv = ui_layout::kPaletteHsvButton;
  gfx::fillRect(fb, fbWidth, clip, hsv, kButton);
  gfx::drawRect(fb, fbWidth, clip, hsv, kButtonBorder);
  drawTextCentered(fb, fbWidth, clip, hsv, "HSV", kText, 2);

  for (int i = 0; i < recentCount_; ++i) {
    const Rect r = ui_layout::paletteRecentRect(i);
    gfx::fillRect(fb, fbWidth, clip, r, recentColors_[i]);
    gfx::drawRect(fb, fbWidth, clip, r,
                  color_ == recentColors_[i] ? kWhite : kButtonBorder);
  }
  for (int i = 0; i < ui_layout::kPaletteCount; ++i) {
    const Rect r = ui_layout::paletteSwatchRect(i);
    gfx::fillRect(fb, fbWidth, clip, r, ui_layout::kPalette[i]);
    gfx::drawRect(fb, fbWidth, clip, r, kButtonBorder);
    if (color_ == ui_layout::kPalette[i]) {
      gfx::drawRect(fb, fbWidth, clip,
                    {static_cast<int16_t>(r.x - 2), static_cast<int16_t>(r.y - 2),
                     static_cast<int16_t>(r.w + 4), static_cast<int16_t>(r.h + 4)},
                    kWhite);
    }
  }
}

void Ui::drawSizeSheet(uint16_t* fb, int fbWidth, const Rect& clip,
                       const Rect& sheet) {
  char title[32];
  std::snprintf(title, sizeof(title), "%s: %u px",
                isShapeTool(tool_) ? "Line width" : "Brush size",
                static_cast<unsigned>(brushSize_));
  gfx::drawText(fb, fbWidth, clip, {16, static_cast<int16_t>(sheet.y + 8)},
                title, kText, 2);
  for (int i = 0; i < ui_layout::kBrushSizeCount; ++i) {
    const Rect r = ui_layout::sizeItemRect(i);
    const uint8_t size = ui_layout::kBrushSizes[i];
    const bool active = brushSize_ == size;
    gfx::fillRect(fb, fbWidth, clip, r, active ? kSheetItemActive : kSheetItem);
    gfx::drawRect(fb, fbWidth, clip, r, active ? kAccent : kButtonBorder);
    gfx::fillCircle(fb, fbWidth, clip,
                    {static_cast<int16_t>(r.x + r.w / 2),
                     static_cast<int16_t>(r.y + r.h / 2)},
                    size / 2, kWhite);
  }
}

void Ui::drawMenuSheet(uint16_t* fb, int fbWidth, const Rect& clip,
                       const Rect& sheet) {
  gfx::drawText(fb, fbWidth, clip, {16, static_cast<int16_t>(sheet.y + 8)},
                "Menu", kText, 2);
  for (int i = 0; i < 7; ++i) {
    const Rect r = ui_layout::menuItemRect(i);
    gfx::fillRect(fb, fbWidth, clip, r, kSheetItem);
    gfx::drawRect(fb, fbWidth, clip, r, kButtonBorder);
    drawTextLeftCentered(fb, fbWidth, clip, r, kMenuNames[i], kText, 2, 10);
  }
}

void Ui::drawSaveAsSheet(uint16_t* fb, int fbWidth, const Rect& clip,
                         const Rect& sheet) {
  gfx::drawText(fb, fbWidth, clip, {16, static_cast<int16_t>(sheet.y + 12)},
                "Save as", kText, 2);
  gfx::drawText(fb, fbWidth, clip, {20, static_cast<int16_t>(sheet.y + 54)},
                "Create a new gallery file:", kTextDim, 2);
  drawTextCentered(fb, fbWidth, clip,
                   {20, static_cast<int16_t>(sheet.y + 82), 280, 24},
                   saveName_[0] ? saveName_ : "(no name)", kWhite, 2);
  gfx::drawText(fb, fbWidth, clip, {20, static_cast<int16_t>(sheet.y + 116)},
                "The current drawing stays open.", kTextDim, 2);
  drawDialogButtons(fb, fbWidth, clip, ui_layout::kConfirmNewCancel,
                    ui_layout::kConfirmNewOk, "Save");
}

void Ui::drawConfirmNewSheet(uint16_t* fb, int fbWidth, const Rect& clip,
                             const Rect& sheet) {
  gfx::drawText(fb, fbWidth, clip, {16, static_cast<int16_t>(sheet.y + 12)},
                "New canvas?", kText, 2);
  gfx::drawText(fb, fbWidth, clip, {20, static_cast<int16_t>(sheet.y + 54)},
                "Clear the drawing and", kTextDim, 2);
  gfx::drawText(fb, fbWidth, clip, {20, static_cast<int16_t>(sheet.y + 78)},
                "undo history?", kTextDim, 2);
  drawDialogButtons(fb, fbWidth, clip, ui_layout::kConfirmNewCancel,
                    ui_layout::kConfirmNewOk, "Clear");
}

void Ui::drawHsvSheet(uint16_t* fb, int fbWidth, const Rect& clip,
                      const Rect& sheet) {
  gfx::drawText(fb, fbWidth, clip, {16, static_cast<int16_t>(sheet.y + 8)},
                "HSV colour", kText, 2);

  gfx::fillRect(fb, fbWidth, clip, ui_layout::kHsvPreview,
                hsvToRgb565(hsvH_, hsvS_, hsvV_));
  gfx::drawRect(fb, fbWidth, clip, ui_layout::kHsvPreview, kWhite);

  // The readout is dirty separately from the rest of the sheet, so clear
  // its background before drawing the fixed-width values.
  gfx::fillRect(fb, fbWidth, clip, ui_layout::kHsvReadout, kSheet);
  char line[32];
  std::snprintf(line, sizeof(line), "H %3u",
                static_cast<unsigned>((hsvH_ * 360u) / 255u));
  gfx::drawText(fb, fbWidth, clip, {88, static_cast<int16_t>(sheet.y + 44)},
                line, kText, 2);
  std::snprintf(line, sizeof(line), "S %3u%%  V %3u%%",
                static_cast<unsigned>((hsvS_ * 100u) / 255u),
                static_cast<unsigned>((hsvV_ * 100u) / 255u));
  gfx::drawText(fb, fbWidth, clip, {88, static_cast<int16_t>(sheet.y + 68)},
                line, kText, 2);

  gfx::drawText(fb, fbWidth, clip, {20, static_cast<int16_t>(sheet.y + 94)},
                "Hue", kTextDim, 2);
  drawHsvHueBar(fb, fbWidth, clip, ui_layout::kHsvHueBar, hsvH_);

  gfx::drawText(fb, fbWidth, clip, {20, static_cast<int16_t>(sheet.y + 138)},
                "Sat / Val", kTextDim, 2);
  drawHsvSquare(fb, fbWidth, clip, ui_layout::kHsvSquare, hsvH_, hsvS_, hsvV_);

  gfx::drawText(fb, fbWidth, clip, {20, static_cast<int16_t>(sheet.y + 300)},
                "Tap a control to adjust", kTextDim, 2);

  drawDialogButtons(fb, fbWidth, clip, ui_layout::kHsvCancel, ui_layout::kHsvOk,
                    "Use");
}

}  // namespace paint
