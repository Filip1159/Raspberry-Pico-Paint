// Hardware bring-up, persistent settings, backlight and boot health.

#include <Arduino.h>

#include "app/app.h"
#include "input/orientation.h"
#include "storage/boot_health.h"

namespace app {

namespace {

void normalizeSettings() {
  gSettings.rotation = paint::normalizeRotation(gSettings.rotation);

  // Older configs may hold an arbitrary duty value. Snap to the four exposed
  // levels so the label and the +/- steps stay consistent.
  uint8_t best = paint::config::kBrightnessLevels[0];
  uint16_t bestDistance = 0xFFFF;
  for (uint8_t i = 0; i < paint::config::kBrightnessLevelCount; ++i) {
    const uint8_t level = paint::config::kBrightnessLevels[i];
    const uint16_t distance = gSettings.brightness > level
                                  ? gSettings.brightness - level
                                  : level - gSettings.brightness;
    if (distance < bestDistance) {
      best = level;
      bestDistance = distance;
    }
  }
  gSettings.brightness = best;
}

bool mountFilesystem() {
  if (gStorage.begin()) {
    return true;
  }

  Serial.println("[fs] mount failed; formatting LittleFS once");
  if (!gStorage.format()) {
    Serial.println("[fs] format failed");
    return false;
  }
  if (!gStorage.begin()) {
    Serial.println("[fs] mount failed after format");
    return false;
  }
  return true;
}

void printFilesystemStats() {
  const paint::StorageStats stats = gStorage.stats();
  if (stats.totalBytes == 0) {
    Serial.println("[fs] info unavailable");
    return;
  }
  Serial.printf("[fs] total=%lu used=%lu free=%lu bytes\n",
                static_cast<unsigned long>(stats.totalBytes),
                static_cast<unsigned long>(stats.usedBytes),
                static_cast<unsigned long>(stats.freeBytes));
  Serial.printf("[fs] OTA reserve %s (need %lu bytes)\n",
                stats.otaHeadroom() ? "OK" : "LOW",
                static_cast<unsigned long>(paint::kOtaHeadroomBytes));
}

// Recovery entry point: a touch held through power-on chooses safe mode.
// Requires three positive samples out of five to reject a noisy first
// conversion.
bool detectBootTouchHold() {
  int held = 0;
  for (int i = 0; i < 5; ++i) {
    paint::TouchPoint bootPoint;
    if (gTouch.read(bootPoint) && bootPoint.pressed) {
      ++held;
    }
    delay(10);
  }
  return held >= 3;
}

}  // namespace

paint::Ili9488 gDisplay;
paint::Xpt2046Touch gTouch;
paint::TouchStateMachine gTouchState;
paint::Storage gStorage;
paint::Settings gSettings;
paint::IdleController gIdle;
bool gFilesystemReady = false;
bool gSettingsLoaded = false;
bool gDisplayOk = false;
bool gTouchOk = false;
bool gSafeMode = false;
bool gNetworkSuppressed = false;
bool gAutosaveSuppressed = false;
bool gBootHealthCleared = false;
bool gBootHealthClearTried = false;
uint32_t gBootMs = 0;

// Mounts LittleFS, loads /config.bin and counts this boot for the
// boot-health check, which can put the device into recovery mode.
void loadSettingsAndBootHealth() {
  // Settings defaults must match the panel's native portrait orientation even
  // when /config.bin does not exist or the filesystem cannot be mounted.
  gSettings.rotation = paint::config::kDisplayRotation;
  gSettings.brightness = paint::config::kDefaultBrightness;
  gSettings.otaEnabled = true;

  if (!mountFilesystem()) {
    Serial.println("[fs] unavailable; saving will be disabled");
    return;
  }
  gFilesystemReady = true;
  printFilesystemStats();
  gSettingsLoaded = paint::loadSettings(gSettings);
  if (gSettingsLoaded) {
    normalizeSettings();
  }
  Serial.printf("[cfg] %s\n",
                gSettingsLoaded ? "loaded /config.bin" : "no saved settings");

  // Count this boot before any long-running subsystem starts. A normal boot
  // is marked healthy in the main loop after kBootHealthyMs.
  const paint::boot_health::State boot = paint::boot_health::begin();
  gSafeMode = boot.recoveryRequired();
  Serial.printf("[boot] health count=%u%s\n",
                static_cast<unsigned>(boot.badBoots),
                gSafeMode ? " (recovery mode)" : "");
}

void initDisplay() {
  Serial.println("[disp] initialising ILI9488");
  gDisplayOk = gDisplay.begin();
  if (!gDisplayOk) {
    Serial.println("[disp] init failed");
  }
  if (gSettingsLoaded) {
    gDisplay.setRotation(gSettings.rotation);
    gDisplay.setBacklight(gSettings.brightness);
  }
  Serial.printf("[disp] %dx%d, rotation %u, SPI %lu Hz\n",
                gDisplay.width(), gDisplay.height(),
                static_cast<unsigned>(gDisplay.rotation()),
                static_cast<unsigned long>(paint::config::kDisplaySpiHz));
}

// Starts the touch controller and applies the saved calibration. Returns
// whether the saved settings hold a plausible calibration.
bool initTouch() {
  Serial.println("[touch] initialising HR2046/XPT2046 on SPI1");
  const bool touchCalibrated =
      gSettingsLoaded && paint::isCalibrationPlausible(gSettings.calibration);
  gTouchOk = gTouch.begin();
  if (!gTouchOk) {
    Serial.println("[touch] init failed");
    return touchCalibrated;
  }

  Serial.printf("[touch] ready, SPI1 %lu Hz\n",
                static_cast<unsigned long>(paint::config::kTouchSpiHz));
  if (touchCalibrated) {
    gTouch.setCalibration(gSettings.calibration);
    Serial.println("[cfg] touch calibration applied");
  } else if (gSettingsLoaded) {
    Serial.println("[cfg] saved settings have no valid calibration");
  }

  if (detectBootTouchHold()) {
    gSafeMode = true;
    Serial.println("[boot] touch held: recovery mode");
  }
  gTouchState.reset();
  return touchCalibrated;
}

uint8_t brightnessIndex(uint8_t value) {
  uint8_t best = 0;
  uint32_t bestDistance = 0xFFFFFFFFu;
  for (uint8_t i = 0; i < paint::config::kBrightnessLevelCount; ++i) {
    const int32_t diff =
        static_cast<int32_t>(value) - paint::config::kBrightnessLevels[i];
    const uint32_t distance =
        static_cast<uint32_t>(diff < 0 ? -diff : diff);
    if (distance < bestDistance) {
      best = i;
      bestDistance = distance;
    }
  }
  return best;
}

void applyBacklight() {
  uint8_t duty = gSettings.brightness;
  if (gIdle.level() == paint::IdleLevel::Dimmed) {
    duty = paint::config::kIdleDimDuty;
  } else if (gIdle.level() == paint::IdleLevel::Off) {
    duty = 0;
  }
  gDisplay.setBacklight(duty);
}

bool saveAndApplySettings() {
  if (!gFilesystemReady) {
    return false;
  }
  const bool saved = paint::saveSettings(gSettings);
  if (!saved) {
    Serial.println("[cfg] settings save failed");
  }
  return saved;
}

paint::Point mapTouchForDisplay(paint::Point point) {
  return paint::mapCanonicalToDisplay(point, gSettings.rotation);
}

// A boot that stays up for kBootHealthyMs resets the bad-boot counter.
void clearBootHealthWhenStable(uint32_t now) {
  if (gBootHealthClearTried || gSafeMode || !gFilesystemReady ||
      now - gBootMs < paint::config::kBootHealthyMs) {
    return;
  }
  gBootHealthClearTried = true;
  gBootHealthCleared = paint::boot_health::clear();
  Serial.printf("[boot] health counter %s\n",
                gBootHealthCleared ? "cleared" : "clear failed");
}

void updateIdleBacklight(uint32_t now) {
  const paint::IdleLevel idleBefore = gIdle.level();
  // Keep the panel awake while an OTA is in progress or the user is in a
  // self-test/calibration screen; dimming those would be confusing. Capture
  // the previous level first so an OTA that starts while the display is off
  // restores the backlight in this same loop.
  if (gUi.otaActive() || gUi.screen() == paint::Screen::Calibrate ||
      gUi.screen() == paint::Screen::SafeMode ||
      gUi.screen() == paint::Screen::DisplayTest ||
      gUi.screen() == paint::Screen::TouchTest) {
    gIdle.noteTouch(now);
  }

  gIdle.update(now);
  if (gIdle.level() != idleBefore) {
    applyBacklight();
  }
}

}  // namespace app
