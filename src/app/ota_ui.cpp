// Firmware-update overlay. ArduinoOTA's callbacks run while its blocking
// receive loop holds the main loop, so progress is composed and flushed from
// here directly.

#include <Arduino.h>

#include "app/app.h"

namespace app {

namespace {

// ArduinoOTA's authentication error callback can run in the lwIP stack
// context, so it only records a request. The main loop owns all UI/display
// access and shows the error after Net::loop() returns.
volatile bool gOtaErrorPending = false;
volatile paint::OtaError gOtaErrorCode = paint::OtaError::None;

// Compose the OTA panel over the preserved canvas base, flush it, then put the
// underlying pixels back. This keeps the drawing intact if the update fails
// and also prevents the next progress callback from compositing stale panel
// pixels into the canvas framebuffer.
void drawOtaPanel() {
  presentOverlayRect(paint::ui_layout::kOtaPanel);
  gUi.clearDirty();
}

void onOtaStart(void*) {
  const uint32_t startMs = millis();
  Serial.println("[ota] update starting");
  abortGesture();
  const uint32_t autosaveMs = millis();
  if (gDocumentDirty && !writeAutosaveNow()) {
    Serial.println("[ota] warning: autosave failed; continuing with update");
  }
  Serial.printf("[ota] autosave prep %lu ms\n",
                static_cast<unsigned long>(millis() - autosaveMs));
  gUndo.clear();
  gUi.setUndoRedoAvailable(false, false);

  // Enter the OTA overlay state before repainting the top bar, so any button
  // press cancelled by beginOta() is not drawn as still held.
  gUi.beginOta();

  // Splash and boot recovery have no canvas layer to preserve. Keep their
  // screen visible under the overlay so a failed update does not discard the
  // recovery prompt.
  const paint::Screen current = gUi.screen();
  if (current != paint::Screen::Splash &&
      current != paint::Screen::Recovery) {
    showCanvasFromBase();
  }
  drawOtaPanel();
  Serial.printf("[ota] overlay ready in %lu ms, heap=%u bytes\n",
                static_cast<unsigned long>(millis() - startMs),
                static_cast<unsigned>(rp2040.getFreeHeap()));
}

void onOtaProgress(void*, uint8_t percent) {
  if (gUi.setOtaProgress(percent)) {
    drawOtaPanel();
  }
}

void onOtaEnd(void*) {
  Serial.println("[ota] update complete; rebooting");
  if (gUi.setOtaProgress(100)) {
    drawOtaPanel();
  }
}

void onOtaError(void*, paint::OtaError error) {
  // This callback may run in the TCP/IP stack context (authentication errors
  // are reported directly from the UDP receive handler). Do not touch the
  // display or UI state here; the main loop consumes the request below.
  // ArduinoOTA can report a follow-up END error after CONNECT/RECEIVE; keep
  // the first, more specific error.
  if (!gOtaErrorPending) {
    gOtaErrorCode = error;
    gOtaErrorPending = true;
  }
}

void handleOtaErrorUi(paint::OtaError error, uint32_t now) {
  const char* message = "OTA failed";
  switch (error) {
    case paint::OtaError::Auth:
      message = "OTA auth failed";
      break;
    case paint::OtaError::Begin:
      message = "OTA begin failed";
      break;
    case paint::OtaError::Connect:
      message = "OTA connect failed";
      break;
    case paint::OtaError::Receive:
      message = "OTA receive failed";
      break;
    case paint::OtaError::End:
      message = "OTA end failed";
      break;
    case paint::OtaError::None:
      message = "OTA failed";
      break;
  }
  Serial.printf("[ota] %s\n", message);

  // A failed transfer can leave a partial staging file behind. Refresh the
  // gauge/free-space value before returning to the canvas so a later attempt is
  // gated correctly.
  if (gFilesystemReady) {
    updateStorageStats();
  }
  const paint::Screen current = gUi.screen();
  gUi.endOta();
  if (current == paint::Screen::Splash ||
      current == paint::Screen::Recovery) {
    // The overlay was drawn over the boot screen; keep that prompt intact.
    // On Splash the toast becomes visible when the splash completes.
    gUi.notify(message, now);
    recomposeScreen();
    return;
  }

  showCanvasFromBase();
  gUi.notify(message, now);
  presentOverlayRect(paint::ui_layout::kToast);
  gUi.clearDirty();
}

}  // namespace

void registerOtaCallbacks(paint::Net& net) {
  net.setCallbacks(nullptr, onOtaStart, onOtaProgress, onOtaEnd, onOtaError);
}

void handlePendingOtaError(uint32_t now) {
  if (gOtaErrorPending) {
    gOtaErrorPending = false;
    handleOtaErrorUi(gOtaErrorCode, now);
  }
}

}  // namespace app
