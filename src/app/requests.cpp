// UI request handlers. The UI emits one UiRequest per user action; the main
// loop drains them through handleUiRequest().

#include <Arduino.h>
#include <LittleFS.h>

#include <cstdio>
#include <cstring>

#include "app/app.h"
#include "storage/boot_health.h"

namespace app {

namespace {

void handleUndoRedo(bool redo) {
  abortGesture();
  const bool changed = redo ? gUndo.redo(gCanvas) : gUndo.undo(gCanvas);
  if (!changed) {
    return;
  }
  markDocumentDirty();
  gUi.setUndoRedoAvailable(gUndo.canUndo(), gUndo.canRedo());
#ifdef PAINT_DIAG
  printUndoUsage(redo ? "redo" : "undo");
#endif
}

void handleNewCanvas(uint32_t now) {
  abortGesture();
  replaceDocument("", false, true);
  clearAutosave();
  gUi.notify("New canvas", now);
#ifdef PAINT_DIAG
  printUndoUsage("new");
#endif
}

void handleSaveAs(uint32_t now) {
  if (!gFilesystemReady) {
    gUi.notify("Storage unavailable", now);
    return;
  }
  char name[paint::kPaintFileNameSize];
  if (gPaintFiles.nextName(name, sizeof(name))) {
    gUi.promptSaveAs(name);
  } else {
    gUi.notify("Gallery full (9999 files)", now);
  }
}

void handleSave(const char* name, uint32_t now) {
  if (!gFilesystemReady) {
    gUi.notify("Storage unavailable", now);
    return;
  }
  char path[32];
  if (!paint::paintFilePath(name, path, sizeof(path)) || !saveCanvasTo(path)) {
    gUi.notify("Save failed", now);
    Serial.printf("[save] failed: %s\n", name);
    return;
  }
  setDocumentState(name, false);
  clearAutosave();
  rememberLastOpened(name);
  refreshGallery();
  updateStorageStats();
  char message[48];
  std::snprintf(message, sizeof(message), gUi.hasOtaHeadroom() ? "Saved %s" : "Saved %s - OTA low",
                name);
  gUi.notify(message, now);
  Serial.printf("[save] %s\n", path);
}

void handleLoad(const char* name, uint32_t now) {
  abortGesture();
  if (!gFilesystemReady) {
    gUi.notify("Storage unavailable", now);
    return;
  }
  char path[32];
  if (!paint::paintFilePath(name, path, sizeof(path)) || !loadCanvasFrom(path)) {
    gUi.notify("Load failed", now);
    Serial.printf("[load] failed: %s\n", name);
    return;
  }
  replaceDocument(name, false, false);
  clearAutosave();
  gUi.showCanvas();
  char message[48];
  std::snprintf(message, sizeof(message), "Loaded %s", name);
  gUi.notify(message, now);
  Serial.printf("[load] %s\n", path);
}

void handleDelete(const char* name, uint32_t now) {
  char path[32];
  if (!gFilesystemReady || !paint::paintFilePath(name, path, sizeof(path)) ||
      !LittleFS.remove(path)) {
    gUi.notify("Delete failed", now);
    Serial.printf("[delete] failed: %s\n", name);
    return;
  }
  if (std::strcmp(gDocumentName, name) == 0) {
    setDocumentState("", true);
  }
  if (std::strcmp(gSettings.lastOpened, name) == 0) {
    rememberLastOpened("");
  }
  refreshGallery();
  updateStorageStats();
  char message[48];
  std::snprintf(message, sizeof(message), "Deleted %s", name);
  gUi.notify(message, now);
  Serial.printf("[delete] %s\n", path);
}

void handleRecoveryRestore(uint32_t now) {
  abortGesture();
  if (gFilesystemReady && loadCanvasFrom(paint::kAutosavePath)) {
    // Restored as an unnamed dirty document; the autosave is kept until the
    // next clean save.
    replaceDocument("", true, false);
    gUi.showCanvas();
    gUi.notify("Recovered unsaved drawing", now);
    Serial.println("[autosave] recovered");
  } else {
    // Keep the autosave: a transient read error should still be recoverable
    // on the next boot.
    replaceDocument("", false, true);
    gUi.showCanvas();
    gUi.notify("Recovery failed", now);
    Serial.println("[autosave] recovery failed");
  }
}

void handleRecoveryDiscard(uint32_t now) {
  clearAutosave();
  replaceDocument("", false, true);
  gUi.showCanvas();
  gUi.notify("Autosave discarded", now);
  Serial.println("[autosave] discarded");
}

void handleCalibration(const paint::Calibration& calibration, uint32_t now) {
  gTouch.setCalibration(calibration);
  gSettings.calibration = calibration;
  const bool saved = paint::saveSettings(gSettings);
  gSettingsLoaded = gSettingsLoaded || saved;
  gUi.calibrationFinished(saved, now);
  if (saved) {
    updateStorageStats();
  }
  Serial.printf("[cal] a=%ld b=%ld c=%ld d=%ld e=%ld f=%ld saved=%d\n",
                static_cast<long>(calibration.a), static_cast<long>(calibration.b),
                static_cast<long>(calibration.c), static_cast<long>(calibration.d),
                static_cast<long>(calibration.e), static_cast<long>(calibration.f),
                saved ? 1 : 0);
}

void handleRotationToggle(uint32_t now) {
  gSettings.rotation =
      gSettings.rotation == 0 ? paint::config::kDisplayRotation : 0;
  gDisplay.setRotation(gSettings.rotation);
  gUi.setRotation(gSettings.rotation);
  const bool saved = saveAndApplySettings();
  gUi.notify(saved ? "Rotation flipped" : "Rotation unsaved", now);
  if (gUi.screen() == paint::Screen::Canvas) {
    // The canvas layer already holds the pixels; flushing the framebuffer is
    // enough and avoids repainting them with paper colour.
    flushDisplayRect(kScreenRect);
  } else {
    // Other screens draw entirely from UI state, so recompose them in
    // the new orientation instead of flushing a stale framebuffer.
    recomposeScreen();
  }
  Serial.printf("[disp] rotation %u%s\n",
                static_cast<unsigned>(gSettings.rotation),
                saved ? "" : " (not saved)");
}

void handleBrightnessStep(int8_t step, uint32_t now) {
  int next = static_cast<int>(brightnessIndex(gSettings.brightness)) + step;
  if (next < 0) {
    next = 0;
  } else if (next >= static_cast<int>(paint::config::kBrightnessLevelCount)) {
    next = static_cast<int>(paint::config::kBrightnessLevelCount) - 1;
  }
  gSettings.brightness = paint::config::kBrightnessLevels[next];
  gUi.setBrightness(gSettings.brightness);
  const bool saved = saveAndApplySettings();
  applyBacklight();
  char message[40];
  std::snprintf(message, sizeof(message), "Brightness %u%%",
                static_cast<unsigned>((gSettings.brightness * 100u) / 255u));
  gUi.notify(message, now);
  Serial.printf("[disp] brightness %u%s\n",
                static_cast<unsigned>(gSettings.brightness),
                saved ? "" : " (not saved)");
}

void handleNetworkToggle(uint32_t now) {
  const bool enable = !gNet.enabled();
  if (gNetworkSuppressed && enable) {
    gUi.notify("Restart to enable Wi-Fi", now);
    return;
  }
  if (enable && !gNet.configured()) {
    gUi.notify("Wi-Fi not configured", now);
    return;
  }
  if (enable && gStorageFreeBytes < paint::kOtaHeadroomBytes) {
    gUi.notify("Need 700 KB free for OTA", now);
    return;
  }
  gSettings.otaEnabled = enable;
  const bool saved = paint::saveSettings(gSettings);
  gSettingsLoaded = gSettingsLoaded || saved;
  if (!saved && gFilesystemReady) {
    Serial.println("[cfg] failed to persist Wi-Fi & OTA toggle");
  }
  gNet.setEnabled(enable, gStorageFreeBytes);
  gUi.setNetworkInfo(gNet.info());
  gUi.notify(enable ? "Wi-Fi & OTA enabled" : "Wi-Fi & OTA disabled", now);
  Serial.printf("[net] user %s Wi-Fi & OTA\n", enable ? "enabled" : "disabled");
}

void handleSafeModeContinue(uint32_t now) {
  if (gFilesystemReady) {
    paint::boot_health::clear();
  }
  gBootHealthClearTried = true;
  gBootHealthCleared = true;
  gSafeMode = false;
  gUi.setSafeMode(false, gDisplayOk, gTouchOk, gFilesystemReady);
  showCanvasFromBase();
  gUi.notify("Offline; autosave off", now);
  Serial.println("[boot] continuing from recovery mode");
}

void handleSafeModeReboot() {
  if (gFilesystemReady) {
    paint::boot_health::clear();
  }
  gBootHealthClearTried = true;
  Serial.println("[boot] restart requested from recovery mode");
  delay(50);
  rp2040.reboot();
}

}  // namespace

void handleUiRequest(const paint::UiRequest& request, uint32_t now) {
  using Kind = paint::UiRequestKind;
  switch (request.kind) {
    case Kind::Undo:
      handleUndoRedo(false);
      break;
    case Kind::Redo:
      handleUndoRedo(true);
      break;
    case Kind::NewCanvas:
      handleNewCanvas(now);
      break;
    case Kind::SaveAs:
      handleSaveAs(now);
      break;
    case Kind::Save:
      handleSave(request.name, now);
      break;
    case Kind::Load:
      handleLoad(request.name, now);
      break;
    case Kind::Delete:
      handleDelete(request.name, now);
      break;
    case Kind::RecoveryRestore:
      handleRecoveryRestore(now);
      break;
    case Kind::RecoveryDiscard:
      handleRecoveryDiscard(now);
      break;
    case Kind::RotationToggle:
      handleRotationToggle(now);
      break;
    case Kind::BrightnessStep:
      handleBrightnessStep(request.step, now);
      break;
    case Kind::NetworkToggle:
      handleNetworkToggle(now);
      break;
    case Kind::SafeModeContinue:
      handleSafeModeContinue(now);
      break;
    case Kind::SafeModeReboot:
      handleSafeModeReboot();
      break;
    case Kind::Calibration:
      handleCalibration(request.calibration, now);
      break;
  }
}

}  // namespace app
