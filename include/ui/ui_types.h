#pragma once

// UI vocabulary shared by the layout tables, the Ui class and the main loop.

#include <cstdint>

namespace paint {

enum class Screen : uint8_t {
  Splash,
  Canvas,
  Gallery,
  Settings,
  Storage,
  Network,
  Calibrate,
  About,
  Recovery,
  SafeMode,
  DisplayTest,
  TouchTest,
};

enum class Sheet : uint8_t {
  None,
  Tools,
  Palette,
  Size,
  Menu,
  ConfirmNew,
  SaveAs,
  Hsv,
};

enum class Tool : uint8_t {
  Brush,
  Eraser,
  Line,
  Rect,
  Ellipse,
  Fill,
  Picker,
};

}  // namespace paint
