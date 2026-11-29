// Boot recovery prompt, safe mode and its display/touch self-tests.

#include "ui/ui.h"

#include <cstdio>
#include <cstring>

#include "display/gfx.h"
#include "ui_draw.h"

namespace paint {

using namespace ui_draw;

namespace {

// Safe-mode actions, indexed by the press tracker.
enum SafeAction : int {
  kDisplayTestAction,
  kTouchTestAction,
  kStorageTestAction,
  kContinueAction,
  kRebootAction,
  kSafeActionCount,
};

constexpr Rect kSafeActions[kSafeActionCount] = {
    ui_layout::kSafeDisplayTest, ui_layout::kSafeTouchTest,
    ui_layout::kSafeStorageTest, ui_layout::kSafeContinue,
    ui_layout::kSafeReboot,
};

}  // namespace

void Ui::updateRecovery(const TouchFrame& frame) {
  // Ignore further taps until main has acted on the first choice.
  if (!frame.tap || requestPending(UiRequestKind::RecoveryRestore) ||
      requestPending(UiRequestKind::RecoveryDiscard)) {
    return;
  }
  const Point p{frame.x, frame.y};
  if (ui_layout::kRecoveryRestore.contains(p)) {
    recoveryAvailable_ = false;
    pushRequest(UiRequestKind::RecoveryRestore);
    dirty_.add(ui_layout::kScreen);
  } else if (ui_layout::kRecoveryDiscard.contains(p)) {
    recoveryAvailable_ = false;
    pushRequest(UiRequestKind::RecoveryDiscard);
    dirty_.add(ui_layout::kScreen);
  }
}

void Ui::updateSafeMode(const TouchFrame& frame) {
  switch (press_.update(frame, kSafeActions, kSafeActionCount, dirty_)) {
    case kDisplayTestAction:
      setScreen(Screen::DisplayTest);
      break;
    case kTouchTestAction:
      touchTestSeen_ = false;
      touchTestX_ = config::kScreenWidth / 2;
      touchTestY_ = config::kScreenHeight / 2;
      touchTestRawX_ = 0;
      touchTestRawY_ = 0;
      setScreen(Screen::TouchTest);
      break;
    case kStorageTestAction:
      setScreen(Screen::Storage);
      break;
    case kContinueAction:
      pushRequest(UiRequestKind::SafeModeContinue);
      dirty_.add(ui_layout::kScreen);
      break;
    case kRebootAction:
      pushRequest(UiRequestKind::SafeModeReboot);
      dirty_.add(ui_layout::kScreen);
      break;
    default:
      break;
  }
}

void Ui::updateDisplayTest(const TouchFrame& frame) {
  if (frame.down && ui_layout::kDisplayTestBack.contains({frame.x, frame.y})) {
    setScreen(Screen::SafeMode);
  }
}

void Ui::updateTouchTest(const TouchFrame& frame) {
  if (frame.pressed || frame.down) {
    touchTestSeen_ = true;
    touchTestX_ = frame.x;
    touchTestY_ = frame.y;
    touchTestRawX_ = frame.rawX;
    touchTestRawY_ = frame.rawY;
    dirty_.add(ui_layout::kTouchTestArea);
  }

  if (frame.up && ui_layout::kTouchTestBack.contains({frame.x, frame.y})) {
    setScreen(Screen::SafeMode);
  }
}

void Ui::drawSafeMode(uint16_t* fb, int fbWidth, const Rect& clip) {
  gfx::fillRect(fb, fbWidth, clip, ui_layout::kScreen, kSplashBg);
  gfx::fillRect(fb, fbWidth, clip, ui_layout::kTopBar, kChrome);
  gfx::hline(fb, fbWidth, clip, 0, config::kTopBarHeight - 1,
             config::kScreenWidth, kChromeLine);
  drawTextCentered(fb, fbWidth, clip, ui_layout::kTopBar, "Recovery mode",
                   kText, 3);

  const Rect panel = ui_layout::kSafePanel;
  gfx::fillRect(fb, fbWidth, clip, panel, kSheet);
  gfx::drawRect(fb, fbWidth, clip, panel, kAccent);

  drawTextCentered(fb, fbWidth, clip, {32, 76, 256, 24}, "Safe mode", kText, 2);
  drawTextCentered(fb, fbWidth, clip, {32, 104, 256, 20},
                   "Wi-Fi and autosave are off", kTextDim, 1);

  const struct {
    const char* label;
    bool ok;
  } status[3] = {
      {"Display", safeDisplayOk_},
      {"Touch", safeTouchOk_},
      {"Storage", safeStorageOk_},
  };
  for (int i = 0; i < 3; ++i) {
    char line[40];
    std::snprintf(line, sizeof(line), "%s: %s", status[i].label,
                  status[i].ok ? "OK" : "FAIL");
    drawTextLeftCentered(fb, fbWidth, clip,
                         {32, static_cast<int16_t>(124 + i * 22), 256, 20},
                         line, status[i].ok ? kText : kDanger, 2, 0);
  }

  drawButtonFrame(fb, fbWidth, clip, ui_layout::kSafeDisplayTest,
                  press_.isPressed(kDisplayTestAction), false, false);
  drawTextCentered(fb, fbWidth, clip, ui_layout::kSafeDisplayTest,
                   "Display test", kText, 2);
  drawButtonFrame(fb, fbWidth, clip, ui_layout::kSafeTouchTest,
                  press_.isPressed(kTouchTestAction), false, false);
  drawTextCentered(fb, fbWidth, clip, ui_layout::kSafeTouchTest, "Touch test",
                   kText, 2);
  drawButtonFrame(fb, fbWidth, clip, ui_layout::kSafeStorageTest,
                  press_.isPressed(kStorageTestAction), false, false);
  drawTextCentered(fb, fbWidth, clip, ui_layout::kSafeStorageTest,
                   "Storage test", kText, 2);

  drawButtonFrame(fb, fbWidth, clip, ui_layout::kSafeContinue,
                  press_.isPressed(kContinueAction), false, false);
  drawTextCentered(fb, fbWidth, clip, ui_layout::kSafeContinue, "Continue",
                   kText, 2);
  drawButtonFrame(fb, fbWidth, clip, ui_layout::kSafeReboot,
                  press_.isPressed(kRebootAction), false, false);
  drawTextCentered(fb, fbWidth, clip, ui_layout::kSafeReboot, "Restart",
                   kText, 2);
}

void Ui::drawDisplayTest(uint16_t* fb, int fbWidth, const Rect& clip) {
  gfx::fillRect(fb, fbWidth, clip, ui_layout::kScreen, kBlack);
  const uint16_t colors[6] = {kRed, kGreen, kBlue, kYellow, kWhite, kBlack};
  for (int i = 0; i < 6; ++i) {
    gfx::fillRect(fb, fbWidth, clip,
                  {0, static_cast<int16_t>(48 + i * 60), 320, 60}, colors[i]);
  }
  gfx::drawText(fb, fbWidth, clip, {12, 12}, "Display test", kWhite, 2);
  drawButtonFrame(fb, fbWidth, clip, ui_layout::kDisplayTestBack, false, false,
                  false);
  drawTextCentered(fb, fbWidth, clip, ui_layout::kDisplayTestBack, "Back",
                   kText, 2);
}

void Ui::drawTouchTest(uint16_t* fb, int fbWidth, const Rect& clip) {
  gfx::fillRect(fb, fbWidth, clip, ui_layout::kScreen, kSplashBg);
  gfx::fillRect(fb, fbWidth, clip, ui_layout::kTopBar, kChrome);
  gfx::hline(fb, fbWidth, clip, 0, config::kTopBarHeight - 1,
             config::kScreenWidth, kChromeLine);
  drawTextCentered(fb, fbWidth, clip, ui_layout::kTopBar, "Touch test", kText,
                   3);

  const Rect area = ui_layout::kTouchTestArea;
  gfx::drawRect(fb, fbWidth, clip, area, kButtonBorder);
  if (touchTestSeen_) {
    constexpr int arm = 18;
    gfx::hline(fb, fbWidth, clip, touchTestX_ - arm, touchTestY_, arm * 2 + 1,
               kAccent);
    gfx::vline(fb, fbWidth, clip, touchTestX_, touchTestY_ - arm, arm * 2 + 1,
               kAccent);
    gfx::drawCircle(fb, fbWidth, clip, {touchTestX_, touchTestY_}, 10, kWhite);

    char line[48];
    std::snprintf(line, sizeof(line), "x=%d  y=%d", touchTestX_, touchTestY_);
    gfx::drawText(fb, fbWidth, clip, {20, 372}, line, kText, 2);
    std::snprintf(line, sizeof(line), "raw %u,%u",
                  static_cast<unsigned>(touchTestRawX_),
                  static_cast<unsigned>(touchTestRawY_));
    gfx::drawText(fb, fbWidth, clip, {20, 394}, line, kTextDim, 2);
  } else {
    drawTextCentered(fb, fbWidth, clip, area, "Touch anywhere", kTextDim, 2);
  }

  drawButtonFrame(fb, fbWidth, clip, ui_layout::kTouchTestBack, false, false,
                  false);
  drawTextCentered(fb, fbWidth, clip, ui_layout::kTouchTestBack, "Back", kText,
                   2);
}

void Ui::drawRecovery(uint16_t* fb, int fbWidth, const Rect& clip) {
  const Rect panel = ui_layout::kRecoveryPanel;
  gfx::fillRect(fb, fbWidth, clip, panel, kSheet);
  gfx::drawRect(fb, fbWidth, clip, panel, kAccent);

  drawTextCentered(
      fb, fbWidth, clip,
      {static_cast<int16_t>(panel.x + 8), static_cast<int16_t>(panel.y + 28),
       static_cast<int16_t>(panel.w - 16), 30},
      "Unsaved drawing", kText, 3);
  drawTextCentered(
      fb, fbWidth, clip,
      {static_cast<int16_t>(panel.x + 8), static_cast<int16_t>(panel.y + 70),
       static_cast<int16_t>(panel.w - 16), 24},
      "found in autosave", kTextDim, 2);
  drawTextCentered(
      fb, fbWidth, clip,
      {static_cast<int16_t>(panel.x + 8), static_cast<int16_t>(panel.y + 116),
       static_cast<int16_t>(panel.w - 16), 24},
      "Restore it or discard it.", kText, 2);
  drawTextCentered(
      fb, fbWidth, clip,
      {static_cast<int16_t>(panel.x + 8), static_cast<int16_t>(panel.y + 150),
       static_cast<int16_t>(panel.w - 16), 24},
      "The autosave is kept until", kTextDim, 2);
  drawTextCentered(
      fb, fbWidth, clip,
      {static_cast<int16_t>(panel.x + 8), static_cast<int16_t>(panel.y + 174),
       static_cast<int16_t>(panel.w - 16), 24},
      "you save or discard.", kTextDim, 2);

  gfx::fillRect(fb, fbWidth, clip, ui_layout::kRecoveryRestore, kButtonActive);
  gfx::drawRect(fb, fbWidth, clip, ui_layout::kRecoveryRestore, kAccent);
  drawTextCentered(fb, fbWidth, clip, ui_layout::kRecoveryRestore, "Restore",
                   kText, 2);

  gfx::fillRect(fb, fbWidth, clip, ui_layout::kRecoveryDiscard,
                rgb565(128, 32, 32));
  gfx::drawRect(fb, fbWidth, clip, ui_layout::kRecoveryDiscard, kWhite);
  drawTextCentered(fb, fbWidth, clip, ui_layout::kRecoveryDiscard, "Discard",
                   kText, 2);
}

}  // namespace paint
