// Settings, Storage details and About screens. The back button and title bar
// are shared sub-screen chrome (Ui::updateBackButton / drawScreenHeader).

#include "ui/ui.h"

#include <cstdio>

#include "display/gfx.h"
#include "ui_draw.h"
#include "version.h"

namespace paint {

using namespace ui_draw;

namespace {

// Settings actions, indexed by the press tracker.
enum SettingsButton : int {
  kRotation,
  kBrightnessDown,
  kBrightnessUp,
  kWifi,
  kCalibrate,
  kStorage,
  kAbout,
  kNetwork,
  kSettingsButtonCount,
};

constexpr Rect kSettingsButtons[kSettingsButtonCount] = {
    ui_layout::kRotationButton,       ui_layout::kBrightnessDownButton,
    ui_layout::kBrightnessUpButton,   ui_layout::kSettingsWifiToggle,
    ui_layout::kCalibrateButton,      ui_layout::kStorageDetailsButton,
    ui_layout::kAboutButton,          ui_layout::kSettingsNetworkButton,
};

}  // namespace

// Settings rows act on release over the same row, like the top-bar buttons.
// Main owns persistence and hardware, so most rows emit a request.
void Ui::updateSettings(const TouchFrame& frame, uint32_t nowMs) {
  const int fired =
      press_.update(frame, kSettingsButtons, kSettingsButtonCount, dirty_);
  switch (fired) {
    case kRotation:
      pushRequest(UiRequestKind::RotationToggle);
      break;
    case kBrightnessDown:
      if (brightness_ > config::kBrightnessLevels[0]) {
        pushRequest(UiRequestKind::BrightnessStep, nullptr, -1);
      }
      break;
    case kBrightnessUp:
      if (brightness_ <
          config::kBrightnessLevels[config::kBrightnessLevelCount - 1]) {
        pushRequest(UiRequestKind::BrightnessStep, nullptr, 1);
      }
      break;
    case kWifi:
      if (networkCanToggle()) {
        pushRequest(UiRequestKind::NetworkToggle);
      } else if (!networkInfo_.configured) {
        showToast("Wi-Fi not configured", nowMs);
      } else if (networkInfo_.lowStorage) {
        showToast("Need 700 KB free for OTA", nowMs);
      }
      break;
    case kCalibrate:
      startCalibration();
      break;
    case kStorage:
      backScreen_ = Screen::Settings;
      setScreen(Screen::Storage);
      break;
    case kAbout:
      backScreen_ = Screen::Settings;
      setScreen(Screen::About);
      break;
    case kNetwork:
      backScreen_ = Screen::Settings;
      setScreen(Screen::Network);
      break;
    default:
      break;
  }
}

void Ui::drawSettings(uint16_t* fb, int fbWidth, const Rect& clip) {
  char buffer[48];

  // Rotation: both supported values are portrait; the whole row is one
  // large target.
  drawButtonFrame(fb, fbWidth, clip, ui_layout::kRotationButton,
                  press_.isPressed(kRotation), false, false);
  drawTextLeftCentered(fb, fbWidth, clip, ui_layout::kRotationButton,
                       "Rotation", kText, 2, 10);
  drawTextRightCentered(fb, fbWidth, clip, ui_layout::kRotationButton,
                        displayRotation_ == 0 ? "Flipped" : "Upright",
                        kAccent, 2, 10);

  // Brightness: minus / percentage / plus. The value is text as well as a
  // visual level so the setting is not colour-only.
  gfx::fillRect(fb, fbWidth, clip, ui_layout::kBrightnessRow, kButton);
  gfx::drawRect(fb, fbWidth, clip, ui_layout::kBrightnessRow,
                kButtonBorder);
  drawButtonFrame(fb, fbWidth, clip, ui_layout::kBrightnessDownButton,
                  press_.isPressed(kBrightnessDown), false,
                  brightness_ <= config::kBrightnessLevels[0]);
  drawTextCentered(fb, fbWidth, clip, ui_layout::kBrightnessDownButton,
                   "-", kText, 3);
  drawButtonFrame(fb, fbWidth, clip, ui_layout::kBrightnessUpButton,
                  press_.isPressed(kBrightnessUp), false,
                  brightness_ >= config::kBrightnessLevels[
                                    config::kBrightnessLevelCount - 1]);
  drawTextCentered(fb, fbWidth, clip, ui_layout::kBrightnessUpButton, "+",
                   kText, 3);
  std::snprintf(buffer, sizeof(buffer), "Brightness %u%%",
                static_cast<unsigned>((brightness_ * 100u) / 255u));
  drawTextCentered(fb, fbWidth, clip,
                   {72, ui_layout::kBrightnessRow.y, 176,
                    ui_layout::kBrightnessRow.h},
                   buffer, kText, 2);

  // Wi-Fi / OTA toggle. The label carries the state; the border and fill
  // provide a second cue.
  const bool wifiOn = networkInfo_.enabled;
  const bool wifiCanToggle = networkCanToggle();
  drawButtonFrame(fb, fbWidth, clip, ui_layout::kSettingsWifiToggle,
                  press_.isPressed(kWifi), wifiOn, !wifiCanToggle);
  drawTextLeftCentered(fb, fbWidth, clip,
                       ui_layout::kSettingsWifiToggle, "Wi-Fi & OTA",
                       wifiOn ? kText : kTextDim, 2, 10);
  drawTextRightCentered(fb, fbWidth, clip,
                        ui_layout::kSettingsWifiToggle,
                        wifiOn ? "On" : "Off",
                        wifiOn ? kAccent : kTextDim, 2, 10);

  drawButtonFrame(fb, fbWidth, clip, ui_layout::kCalibrateButton,
                  press_.isPressed(kCalibrate), false, false);
  drawTextCentered(fb, fbWidth, clip, ui_layout::kCalibrateButton,
                   "Calibrate", kText, 2);

  drawButtonFrame(fb, fbWidth, clip, ui_layout::kStorageDetailsButton,
                  press_.isPressed(kStorage), false, false);
  drawTextCentered(fb, fbWidth, clip, ui_layout::kStorageDetailsButton,
                   "Storage", kText, 2);

  drawButtonFrame(fb, fbWidth, clip, ui_layout::kAboutButton,
                  press_.isPressed(kAbout), false, false);
  drawTextCentered(fb, fbWidth, clip, ui_layout::kAboutButton, "About",
                   kText, 2);

  drawButtonFrame(fb, fbWidth, clip, ui_layout::kSettingsNetworkButton,
                  press_.isPressed(kNetwork), false, false);
  drawTextCentered(fb, fbWidth, clip, ui_layout::kSettingsNetworkButton,
                   "Wi-Fi info", kText, 2);

  // Compact storage gauge. Reserve status is always written out, never
  // encoded only as a colour.
  if (storageStats_.totalBytes == 0) {
    gfx::drawText(fb, fbWidth, clip, {20, 328}, "Storage unavailable",
                  kDanger, 2);
  } else {
    std::snprintf(buffer, sizeof(buffer), "Storage: %u KB free",
                  static_cast<unsigned>(storageStats_.freeBytes / 1024u));
    gfx::drawText(fb, fbWidth, clip, {20, 328}, buffer, kText, 2);

    const Rect bar = ui_layout::kStorageBar;
    gfx::fillRect(fb, fbWidth, clip, bar, kSheetItem);
    const int usedWidth =
        (bar.w * static_cast<int>(storageStats_.usedPercent())) / 100;
    if (usedWidth > 0) {
      gfx::fillRect(fb, fbWidth, clip,
                    {bar.x, bar.y, static_cast<int16_t>(usedWidth), bar.h},
                    storageStats_.otaHeadroom() ? kAccent : kDanger);
    }
    gfx::drawRect(fb, fbWidth, clip, bar, kButtonBorder);

    std::snprintf(buffer, sizeof(buffer), "Used %u%% of %u KB",
                  static_cast<unsigned>(storageStats_.usedPercent()),
                  static_cast<unsigned>(storageStats_.totalBytes / 1024u));
    gfx::drawText(fb, fbWidth, clip, {20, 384}, buffer, kTextDim, 2);
    gfx::drawText(fb, fbWidth, clip, {20, 408},
                  storageStats_.otaHeadroom() ? "OTA reserve: OK"
                                              : "OTA reserve: LOW",
                  storageStats_.otaHeadroom() ? kText : kDanger, 2);
  }

  std::snprintf(buffer, sizeof(buffer), "v%s", PAINT_VERSION);
  drawTextCentered(fb, fbWidth, clip, {0, 446, 320, 20}, buffer, kTextDim,
                   2);
}

void Ui::drawStorage(uint16_t* fb, int fbWidth, const Rect& clip) {
  char buffer[48];
  const bool mounted = storageStats_.totalBytes != 0;
  gfx::drawText(fb, fbWidth, clip, {20, 84},
                mounted ? "Mount: mounted (LittleFS)"
                        : "Mount: unavailable",
                mounted ? kText : kDanger, 2);
  if (!mounted) {
    gfx::drawText(fb, fbWidth, clip, {20, 120},
                  "Filesystem not mounted", kTextDim, 2);
    gfx::drawText(fb, fbWidth, clip, {20, 152},
                  "Saving and OTA disabled", kTextDim, 2);
    return;
  }

  std::snprintf(buffer, sizeof(buffer), "Total: %u KB",
                static_cast<unsigned>(storageStats_.totalBytes / 1024u));
  gfx::drawText(fb, fbWidth, clip, {20, 116}, buffer, kText, 2);
  std::snprintf(buffer, sizeof(buffer), "Used: %u KB (%u%%)",
                static_cast<unsigned>(storageStats_.usedBytes / 1024u),
                static_cast<unsigned>(storageStats_.usedPercent()));
  gfx::drawText(fb, fbWidth, clip, {20, 148}, buffer, kText, 2);
  std::snprintf(buffer, sizeof(buffer), "Free: %u KB",
                static_cast<unsigned>(storageStats_.freeBytes / 1024u));
  gfx::drawText(fb, fbWidth, clip, {20, 180}, buffer, kText, 2);
  std::snprintf(buffer, sizeof(buffer), "Pictures: %d", storageFileCount_);
  gfx::drawText(fb, fbWidth, clip, {20, 212}, buffer, kText, 2);
  gfx::drawText(fb, fbWidth, clip, {20, 244},
                storageStats_.otaHeadroom() ? "OTA reserve: OK"
                                            : "OTA reserve: LOW",
                storageStats_.otaHeadroom() ? kAccent : kDanger, 2);
  std::snprintf(buffer, sizeof(buffer), "Reserve: %u KB",
                static_cast<unsigned>(kOtaHeadroomBytes / 1024u));
  gfx::drawText(fb, fbWidth, clip, {20, 276}, buffer, kTextDim, 2);
}

void Ui::drawAbout(uint16_t* fb, int fbWidth, const Rect& clip) {
  gfx::drawText(fb, fbWidth, clip, {20, 80}, "Pico Paint", kWhite, 3);
  char buffer[48];
  std::snprintf(buffer, sizeof(buffer), "Version %s", PAINT_VERSION);
  gfx::drawText(fb, fbWidth, clip, {20, 120}, buffer, kText, 2);
  std::snprintf(buffer, sizeof(buffer), "Built %s", PAINT_BUILD_DATE);
  gfx::drawText(fb, fbWidth, clip, {20, 148}, buffer, kTextDim, 2);
  gfx::drawText(fb, fbWidth, clip, {20, 176}, PAINT_BUILD_TIME, kTextDim, 2);
  gfx::drawText(fb, fbWidth, clip, {20, 216}, "Pico 2 W (RP2350)", kText, 2);
  gfx::drawText(fb, fbWidth, clip, {20, 244}, "ILI9488 320x480", kText, 2);
  gfx::drawText(fb, fbWidth, clip, {20, 272}, "HR2046 touch", kText, 2);
  gfx::drawText(fb, fbWidth, clip, {20, 300}, "LittleFS 2 MB", kText, 2);
  gfx::drawText(fb, fbWidth, clip, {20, 340}, "M8 settings + recovery",
                kTextDim, 2);
}

}  // namespace paint
