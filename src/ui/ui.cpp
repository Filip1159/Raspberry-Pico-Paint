// UI core: shared state, the request queue, screen/sheet transitions, toasts,
// the OTA overlay, and the update()/compose() dispatchers. Each screen's own
// input handling and drawing lives in ui_<screen>.cpp.

#include "ui/ui.h"

#include <cstdio>
#include <cstring>

#include "display/gfx.h"
#include "paint/color.h"
#include "ui_draw.h"

namespace paint {
namespace ui_layout {

const uint16_t kPalette[kPaletteCount] = {
    rgb565(0, 0, 0),       rgb565(64, 64, 64),    rgb565(128, 128, 128),
    rgb565(192, 192, 192), rgb565(255, 255, 255), rgb565(128, 64, 0),
    rgb565(255, 0, 0),     rgb565(255, 128, 0),   rgb565(255, 255, 0),
    rgb565(128, 255, 0),   rgb565(0, 255, 0),     rgb565(0, 255, 128),
    rgb565(0, 255, 255),   rgb565(0, 128, 255),   rgb565(0, 0, 255),
    rgb565(128, 0, 255),   rgb565(255, 0, 255),   rgb565(255, 0, 128),
    rgb565(128, 0, 0),     rgb565(0, 128, 128),   rgb565(0, 128, 0),
    rgb565(0, 64, 128),    rgb565(64, 0, 128),    rgb565(128, 0, 64),
};

const uint8_t kBrushSizes[kBrushSizeCount] = {1, 2, 4, 8, 16, 24, 32};

}  // namespace ui_layout

using namespace ui_draw;

void Ui::begin(uint32_t nowMs) {
  screen_ = Screen::Splash;
  sheet_ = Sheet::None;
  tool_ = Tool::Brush;
  brushSize_ = config::kDefaultBrushSize;
  color_ = 0x0000;
  shapeFilled_ = false;
  press_.reset();
  backPress_.reset();
  requestHead_ = 0;
  requestCount_ = 0;
  networkInfo_ = NetInfo{};
  displayRotation_ = config::kDisplayRotation;
  brightness_ = config::kDefaultBrightness;
  safeMode_ = false;
  safeDisplayOk_ = true;
  safeTouchOk_ = true;
  safeStorageOk_ = true;
  touchTestSeen_ = false;
  touchTestX_ = config::kScreenWidth / 2;
  touchTestY_ = config::kScreenHeight / 2;
  touchTestRawX_ = 0;
  touchTestRawY_ = 0;
  otaActive_ = false;
  otaProgress_ = 0;
  touchCalibrated_ = false;
  calibrationStep_ = 0;
  toastActive_ = false;
  undoAvailable_ = false;
  redoAvailable_ = false;
  galleryCount_ = 0;
  galleryPage_ = 0;
  gallerySelected_ = -1;
  galleryDialog_ = GalleryDialog::None;
  saveName_[0] = '\0';
  documentName_[0] = '\0';
  documentDirty_ = false;
  storageStats_ = StorageStats{};
  storageFileCount_ = 0;
  recoveryAvailable_ = false;
  hsvH_ = 0;
  hsvS_ = 0;
  hsvV_ = 0;
  recentCount_ = 0;
  for (int i = 0; i < ui_layout::kRecentColorCount; ++i) {
    recentColors_[i] = 0;
  }
  toastUntil_ = 0;
  splashUntil_ = nowMs + 800;
  toast_[0] = '\0';
  dirty_.reset();
  dirty_.add(ui_layout::kScreen);
}

void Ui::setDocument(const char* name, bool dirty) {
  std::snprintf(documentName_, sizeof(documentName_), "%s", name ? name : "");
  documentDirty_ = dirty;
}

void Ui::setStorageStats(const StorageStats& stats) {
  storageStats_ = stats;
  if (screen_ == Screen::Settings) {
    dirty_.add(ui_layout::kStorageGaugeArea);
  } else if (screen_ == Screen::Storage) {
    dirty_.add(ui_layout::kScreen);
  } else if (screen_ == Screen::Network) {
    dirty_.add(ui_layout::kNetworkStorageArea);
  }
}

void Ui::setStorageFileCount(int count) {
  storageFileCount_ = count < 0 ? 0 : count;
  if (screen_ == Screen::Storage) {
    dirty_.add(ui_layout::kScreen);
  }
}

void Ui::beginOta() {
  if (sheet_ != Sheet::None) {
    setSheet(Sheet::None);
  }
  if (toastActive_) {
    toastActive_ = false;
    dirty_.add(ui_layout::kToast);
  }
  // Drop any button press that was in progress when the upload arrived. The
  // release may only be observed after a failed update, when it must not
  // re-activate the old control.
  press_.reset();
  backPress_.reset();
  otaActive_ = true;
  otaProgress_ = 0;
  dirty_.add(ui_layout::kScreen);
}

bool Ui::setOtaProgress(uint8_t percent) {
  if (percent > 100) {
    percent = 100;
  }
  if (otaProgress_ == percent) {
    return false;
  }
  otaProgress_ = percent;
  if (!otaActive_) {
    return false;
  }
  dirty_.add(ui_layout::kOtaPanel);
  return true;
}

void Ui::endOta() {
  if (!otaActive_) {
    return;
  }
  otaActive_ = false;
  dirty_.add(ui_layout::kOtaPanel);
}

bool Ui::takeRequest(UiRequest& out) {
  if (requestCount_ == 0) {
    return false;
  }
  out = requests_[requestHead_];
  requestHead_ = static_cast<uint8_t>((requestHead_ + 1) % kMaxRequests);
  --requestCount_;
  return true;
}

void Ui::pushRequest(const UiRequest& request) {
  if (requestCount_ >= kMaxRequests) {
    return;  // unreachable in practice: main drains the queue every loop
  }
  requests_[(requestHead_ + requestCount_) % kMaxRequests] = request;
  ++requestCount_;
}

void Ui::pushRequest(UiRequestKind kind, const char* name, int8_t step) {
  UiRequest request;
  request.kind = kind;
  request.step = step;
  std::snprintf(request.name, sizeof(request.name), "%s", name ? name : "");
  pushRequest(request);
}

bool Ui::requestPending(UiRequestKind kind) const {
  for (int i = 0; i < requestCount_; ++i) {
    if (requests_[(requestHead_ + i) % kMaxRequests].kind == kind) {
      return true;
    }
  }
  return false;
}

void Ui::setScreen(Screen next) {
  if (next == screen_) {
    return;
  }
  screen_ = next;
  sheet_ = Sheet::None;
  press_.reset();
  backPress_.reset();
  galleryDialog_ = GalleryDialog::None;
  gallerySelected_ = -1;
  // Do not carry a toast from the canvas over a placeholder screen.
  toastActive_ = false;
  dirty_.add(ui_layout::kScreen);
}

void Ui::setSheet(Sheet next) {
  if (next == sheet_) {
    return;
  }
  if (toastActive_) {
    toastActive_ = false;
    dirty_.add(ui_layout::kToast);
  }
  // Only the button(s) whose active state changes need repainting. Marking the
  // whole 320x48 top bar costs ~14 ms on hardware; a 44x44 button is ~1.9 ms.
  const int oldButton = ui_layout::sheetButton(sheet_);
  const int newButton = ui_layout::sheetButton(next);
  if (oldButton >= 0) {
    dirty_.add(ui_layout::kButtons[oldButton]);
  }
  if (newButton >= 0) {
    dirty_.add(ui_layout::kButtons[newButton]);
  }
  const Rect oldRect = ui_layout::sheetRect(sheet_);
  const Rect newRect = ui_layout::sheetRect(next);
  sheet_ = next;
  if (oldRect == newRect) {
    if (!newRect.empty()) {
      dirty_.add(newRect);
    }
  } else {
    // When one sheet fully covers the other, repainting only the larger rect is
    // enough. This avoids a redundant second pass when Palette opens HSV (the
    // HSV sheet contains the palette) and when HSV returns to Palette.
    const bool oldInsideNew = rectContains(newRect, oldRect);
    const bool newInsideOld = rectContains(oldRect, newRect);
    if (!oldRect.empty() && !oldInsideNew) {
      dirty_.add(oldRect);
    }
    if (!newRect.empty() && !newInsideOld) {
      dirty_.add(newRect);
    }
  }
}

void Ui::showToast(const char* text, uint32_t nowMs) {
  std::snprintf(toast_, sizeof(toast_), "%s", text ? text : "");
  toastActive_ = true;
  toastUntil_ = nowMs + 2000;
  dirty_.add(ui_layout::kToast);
}

void Ui::update(const TouchFrame& frame, uint32_t nowMs) {
  if (screen_ == Screen::Splash) {
    // A tap no longer skips the splash; holding the touch shows intent. The
    // timeout still guarantees boot even if the panel is noisy.
    if (frame.longPress || static_cast<int32_t>(nowMs - splashUntil_) >= 0) {
      if (safeMode_) {
        screen_ = Screen::SafeMode;
      } else {
        screen_ = recoveryAvailable_ ? Screen::Recovery : Screen::Canvas;
      }
      sheet_ = Sheet::None;
      press_.reset();
      backPress_.reset();
      dirty_.add(ui_layout::kScreen);
    }
    return;
  }

  if (toastActive_ && static_cast<int32_t>(nowMs - toastUntil_) >= 0) {
    toastActive_ = false;
    dirty_.add(ui_layout::kToast);
  }

  // Sub-screens with a back button handle it first; a completed back press
  // leaves the screen, so the screen's own handler is skipped.
  switch (screen_) {
    case Screen::Splash:
      break;  // handled above
    case Screen::Canvas:
      updateCanvas(frame, nowMs);
      break;
    case Screen::Gallery:
      if (!updateBackButton(frame)) {
        updateGallery(frame);
      }
      break;
    case Screen::Settings:
      if (!updateBackButton(frame)) {
        updateSettings(frame, nowMs);
      }
      break;
    case Screen::Network:
      if (!updateBackButton(frame)) {
        updateNetwork(frame);
      }
      break;
    case Screen::Storage:
    case Screen::About:
      updateBackButton(frame);
      break;
    case Screen::Recovery:
      updateRecovery(frame);
      break;
    case Screen::SafeMode:
      updateSafeMode(frame);
      break;
    case Screen::Calibrate:
      updateCalibration(frame, nowMs);
      break;
    case Screen::DisplayTest:
      updateDisplayTest(frame);
      break;
    case Screen::TouchTest:
      updateTouchTest(frame);
      break;
  }
}

bool Ui::updateBackButton(const TouchFrame& frame) {
  if (backPress_.update(frame, &ui_layout::kBackButton, 1, dirty_) ==
      PressTracker::kNone) {
    return false;
  }
  switch (screen_) {
    case Screen::Storage:
      setScreen(safeMode_ ? Screen::SafeMode : backScreen_);
      break;
    case Screen::Network:
    case Screen::About:
      setScreen(backScreen_);
      break;
    default:
      setScreen(Screen::Canvas);
      break;
  }
  return true;
}

void Ui::drawScreenHeader(uint16_t* fb, int fbWidth, const Rect& clip,
                          const char* title, bool backButton) {
  gfx::fillRect(fb, fbWidth, clip, ui_layout::kScreen, kSplashBg);
  gfx::fillRect(fb, fbWidth, clip, ui_layout::kTopBar, kChrome);
  gfx::hline(fb, fbWidth, clip, 0, config::kTopBarHeight - 1, config::kScreenWidth,
             kChromeLine);
  if (backButton) {
    drawButtonFrame(fb, fbWidth, clip, ui_layout::kBackButton,
                    backPress_.isPressed(0), false, false);
    drawArrowIcon(fb, fbWidth, clip, ui_layout::kBackButton, false, kText);
    gfx::drawText(fb, fbWidth, clip, {80, 12}, title, kText, 3);
  } else {
    drawTextCentered(fb, fbWidth, clip, {0, 0, 320, config::kTopBarHeight},
                     title, kText, 3);
  }
}

void Ui::render(uint16_t* fb, int fbWidth, const Rect& clip) {
  if (!fb || dirty_.empty()) {
    return;
  }
  compose(fb, fbWidth, clip);
}

void Ui::compose(uint16_t* fb, int fbWidth, const Rect& clip) {
  if (!fb) {
    return;
  }

  switch (screen_) {
    case Screen::Splash:
      drawSplash(fb, fbWidth, clip);
      break;
    case Screen::Canvas:
      drawCanvasScreen(fb, fbWidth, clip);
      break;
    case Screen::Gallery:
      drawScreenHeader(fb, fbWidth, clip, "Gallery", true);
      drawGallery(fb, fbWidth, clip);
      drawGalleryDialog(fb, fbWidth, clip);
      break;
    case Screen::Settings:
      drawScreenHeader(fb, fbWidth, clip, "Settings", true);
      drawSettings(fb, fbWidth, clip);
      break;
    case Screen::Storage:
      drawScreenHeader(fb, fbWidth, clip, "Storage", true);
      drawStorage(fb, fbWidth, clip);
      break;
    case Screen::Network:
      drawScreenHeader(fb, fbWidth, clip, "Wi-Fi & OTA", true);
      drawNetwork(fb, fbWidth, clip);
      break;
    case Screen::About:
      drawScreenHeader(fb, fbWidth, clip, "About", true);
      drawAbout(fb, fbWidth, clip);
      break;
    case Screen::Recovery:
      drawScreenHeader(fb, fbWidth, clip, "Recovery", false);
      drawRecovery(fb, fbWidth, clip);
      break;
    case Screen::Calibrate:
      drawCalibration(fb, fbWidth, clip);
      break;
    case Screen::SafeMode:
      drawSafeMode(fb, fbWidth, clip);
      break;
    case Screen::DisplayTest:
      drawDisplayTest(fb, fbWidth, clip);
      break;
    case Screen::TouchTest:
      drawTouchTest(fb, fbWidth, clip);
      break;
  }

  if (toastActive_ && screen_ != Screen::Splash) {
    drawToast(fb, fbWidth, clip);
  }
  if (otaActive_) {
    drawOtaOverlay(fb, fbWidth, clip);
  }
}

void Ui::drawOtaOverlay(uint16_t* fb, int fbWidth, const Rect& clip) {
  const Rect panel = ui_layout::kOtaPanel;
  gfx::fillRect(fb, fbWidth, clip, panel, kToastBg);
  gfx::drawRect(fb, fbWidth, clip, panel, kAccent);
  gfx::fillRect(fb, fbWidth, clip, {panel.x, panel.y, panel.w, 3}, kAccent);

  drawTextCentered(fb, fbWidth, clip,
                   {panel.x, static_cast<int16_t>(panel.y + 14), panel.w, 24},
                   "Firmware update", kWhite, 2);
  drawTextCentered(fb, fbWidth, clip,
                   {panel.x, static_cast<int16_t>(panel.y + 42), panel.w, 20},
                   "Do not power off", kTextDim, 2);

  const Rect bar = ui_layout::kOtaProgressBar;
  gfx::fillRect(fb, fbWidth, clip, bar, kSheetItem);
  int filled = (bar.w * static_cast<int>(otaProgress_)) / 100;
  if (filled > 0) {
    gfx::fillRect(fb, fbWidth, clip,
                  {bar.x, bar.y, static_cast<int16_t>(filled), bar.h}, kAccent);
  }
  gfx::drawRect(fb, fbWidth, clip, bar, kButtonBorder);

  char buffer[16];
  std::snprintf(buffer, sizeof(buffer), "%u%%",
                static_cast<unsigned>(otaProgress_));
  drawTextCentered(fb, fbWidth, clip,
                   {panel.x, static_cast<int16_t>(panel.y + 108), panel.w, 24},
                   buffer, kText, 2);
}

void Ui::drawToast(uint16_t* fb, int fbWidth, const Rect& clip) {
  if (!toastActive_) {
    return;
  }
  gfx::fillRect(fb, fbWidth, clip, ui_layout::kToast, kToastBg);
  gfx::drawRect(fb, fbWidth, clip, ui_layout::kToast, kAccent);
  drawTextCentered(fb, fbWidth, clip, ui_layout::kToast, toast_, kWhite, 2);
}

}  // namespace paint
