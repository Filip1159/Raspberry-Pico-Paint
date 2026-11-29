// Four-point touch calibration screen.

#include "ui/ui.h"

#include <cstdio>
#include <cstring>

#include "display/gfx.h"
#include "input/orientation.h"
#include "ui_draw.h"

namespace paint {

using namespace ui_draw;

void Ui::startCalibration() {
  calibrationStep_ = 0;
  for (CalibrationPoint& point : calibrationPoints_) {
    point = CalibrationPoint{};
  }
  setScreen(Screen::Calibrate);
}

void Ui::updateCalibration(const TouchFrame& frame, uint32_t nowMs) {
  if (!frame.down) {
    return;
  }

  const Point p{frame.x, frame.y};
  if (ui_layout::kCalibrationCancel.contains(p)) {
    setScreen(Screen::Settings);
    return;
  }
  if (calibrationStep_ >= 4) {
    return;
  }

  const Point target = ui_layout::calibrationTarget(calibrationStep_);
  const int32_t dx = static_cast<int32_t>(p.x) - target.x;
  const int32_t dy = static_cast<int32_t>(p.y) - target.y;
  if (dx * dx + dy * dy >
      ui_layout::kCalibrationHitRadius * ui_layout::kCalibrationHitRadius) {
    showToast("Touch the crosshair", nowMs);
    return;
  }
  if (frame.rawX == 0 && frame.rawY == 0) {
    showToast("Touch not read; try again", nowMs);
    return;
  }

  // Calibration is always stored in the canonical rotation-2 space. If the
  // display is currently flipped, the crosshair's framebuffer coordinate is
  // flipped back before fitting.
  const Point canonicalTarget =
      mapDisplayToCanonical(target, displayRotation_);
  calibrationPoints_[calibrationStep_] = {
      static_cast<int32_t>(frame.rawX), static_cast<int32_t>(frame.rawY),
      canonicalTarget.x, canonicalTarget.y};
  ++calibrationStep_;

  if (calibrationStep_ == 4) {
    UiRequest request;
    request.kind = UiRequestKind::Calibration;
    request.calibration = makeFourPointCalibration(calibrationPoints_);
    if (isCalibrationPlausible(request.calibration) &&
        calibrationMatchesPoints(request.calibration, calibrationPoints_)) {
      pushRequest(request);
    } else {
      calibrationStep_ = 0;
      showToast("Calibration failed", nowMs);
    }
  }
  dirty_.add(ui_layout::kScreen);
}

void Ui::calibrationFinished(bool saved, uint32_t nowMs) {
  touchCalibrated_ = true;
  setScreen(Screen::Settings);
  showToast(saved ? "Calibration saved" : "Calibration unsaved", nowMs);
}

void Ui::drawCalibration(uint16_t* fb, int fbWidth, const Rect& clip) {
  gfx::fillRect(fb, fbWidth, clip, ui_layout::kScreen, kSplashBg);
  drawTextCentered(fb, fbWidth, clip, {0, 10, 320, 24}, "Touch calibration", kWhite, 2);

  char buffer[48];
  if (calibrationStep_ < 4) {
    static const char* const kCornerNames[4] = {
        "top-left", "top-right", "bottom-left", "bottom-right"};
    std::snprintf(buffer, sizeof(buffer), "Step %u of 4 - %s",
                  static_cast<unsigned>(calibrationStep_ + 1),
                  kCornerNames[calibrationStep_]);
  } else {
    std::snprintf(buffer, sizeof(buffer), "Applying...");
  }
  drawTextCentered(fb, fbWidth, clip, {0, 40, 320, 20}, buffer, kTextDim, 2);

  if (calibrationStep_ < 4) {
    const Point target = ui_layout::calibrationTarget(calibrationStep_);
    constexpr int arm = 16;
    gfx::hline(fb, fbWidth, clip, target.x - arm, target.y, arm * 2 + 1, kAccent);
    gfx::vline(fb, fbWidth, clip, target.x, target.y - arm, arm * 2 + 1, kAccent);
    gfx::drawCircle(fb, fbWidth, clip, target, 12, kWhite);
    gfx::fillCircle(fb, fbWidth, clip, target, 2, kAccent);
  } else {
    drawTextCentered(fb, fbWidth, clip, {0, 210, 320, 24}, "Calibration complete",
                     kAccent, 2);
  }

  drawButtonFrame(fb, fbWidth, clip, ui_layout::kCalibrationCancel, false, false, false);
  drawTextCentered(fb, fbWidth, clip, ui_layout::kCalibrationCancel, "Cancel", kText, 2);
}

}  // namespace paint
