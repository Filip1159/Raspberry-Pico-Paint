// Pico Paint firmware entry point: setup() brings the device up and loop()
// runs one frame — background services, touch, UI, requests, canvas input and
// presenting. The work itself lives in src/app/ (see app/app.h).

#include <Arduino.h>

#include "app/app.h"
#include "version.h"

namespace app {

paint::Ui gUi;
paint::Net gNet;

}  // namespace app

using namespace app;

namespace {

constexpr uint32_t kHeartbeatMs = 5000;
constexpr uint32_t kLedBlinkMs = 500;

bool gSplashHandled = false;
bool gWakeConsume = false;

void printBanner() {
  Serial.println();
  Serial.println("========================================");
  Serial.println("  Pico Paint");
  Serial.printf("  version : %s\n", PAINT_VERSION);
  Serial.printf("  built   : %s %s\n", PAINT_BUILD_DATE, PAINT_BUILD_TIME);
  Serial.printf("  board   : Pico 2 W (RP2350) @ %lu MHz\n",
                static_cast<unsigned long>(F_CPU / 1000000UL));
  Serial.printf("  display : ILI9488 %dx%d (portrait)\n",
                paint::config::kScreenWidth, paint::config::kScreenHeight);
  Serial.println("  stage   : M7 Wi-Fi + OTA");
  Serial.println("========================================");
}

void initSerialAndLed() {
  Serial.begin(115200);

  const uint32_t serialStart = millis();
  while (!Serial && (millis() - serialStart) < 2000) {
    delay(10);
  }

  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, LOW);

  printBanner();
}

void initUi(bool touchCalibrated) {
  gUi.begin(millis());
  gUi.setTouchCalibrated(touchCalibrated);
  gUi.setRotation(gSettings.rotation);
  gUi.setBrightness(gSettings.brightness);
  gUi.setSafeMode(gSafeMode, gDisplayOk, gTouchOk, gFilesystemReady);
  gUi.setThumbnailRenderer(renderPntThumbnail, nullptr);
  gUi.setDocument("", false);
  refreshGallery();
  updateStorageStats();
}

void initNetwork() {
  Serial.printf("[mem] free heap before net: %u bytes\n",
                static_cast<unsigned>(rp2040.getFreeHeap()));
  registerOtaCallbacks(gNet);
  // In recovery, initialise the state as configured/disabled so the Wi-Fi
  // screen is accurate, but never start the radio. A normal boot applies the
  // persisted preference.
  gNet.begin(gSafeMode ? false : gSettings.otaEnabled, gStorageFreeBytes);
  Serial.printf("[mem] free heap: %u bytes\n",
                static_cast<unsigned>(rp2040.getFreeHeap()));
}

void serviceNetwork(uint32_t now) {
  // A recovery boot starts Net disabled. loop() is still safe to call; it only
  // refreshes the storage guard and leaves the radio off.
  gNet.loop(now, gStorageFreeBytes);
  handlePendingOtaError(now);
  gUi.setNetworkInfo(gNet.info());
}

void blinkLed(uint32_t now) {
  static uint32_t lastBlink = 0;
  static bool ledOn = false;
  if (now - lastBlink >= kLedBlinkMs) {
    lastBlink = now;
    ledOn = !ledOn;
    digitalWrite(LED_BUILTIN, ledOn ? HIGH : LOW);
  }
}

void printHeartbeat(uint32_t now) {
  static uint32_t lastHeartbeat = 0;
  if (now - lastHeartbeat >= kHeartbeatMs) {
    lastHeartbeat = now;
    Serial.printf("[hb] uptime=%lu s heap=%u bytes\n",
                  static_cast<unsigned long>(now / 1000),
                  static_cast<unsigned>(rp2040.getFreeHeap()));
  }
}

void serviceBackground(uint32_t now) {
  clearBootHealthWhenStable(now);
  updateIdleBacklight(now);
  serviceNetwork(now);
  blinkLed(now);
  printHeartbeat(now);
}

void logTouchFrame(const paint::TouchFrame& frame, const paint::TouchRaw& raw,
                   uint32_t now) {
  if (frame.down) {
    Serial.printf("[touch] down x=%d y=%d\n", frame.x, frame.y);
  }
  if (frame.longPress) {
    Serial.printf("[touch] long-press x=%d y=%d\n", frame.x, frame.y);
  }
  if (frame.up) {
    Serial.printf("[touch] up x=%d y=%d duration=%lu ms tap=%d\n",
                  frame.x, frame.y,
                  static_cast<unsigned long>(frame.durationMs),
                  frame.tap ? 1 : 0);
  }
  if (frame.tap) {
    Serial.printf("[touch] tap x=%d y=%d\n", frame.x, frame.y);
  }

#ifdef PAINT_DIAG
  static uint32_t lastMovePrint = 0;
  static uint32_t lastTouchPrint = 0;
  if (frame.move && now - lastMovePrint >= 100) {
    lastMovePrint = now;
    Serial.printf("[touch] move x=%d y=%d\n", frame.x, frame.y);
  }

  const uint32_t interval = frame.pressed ? 250 : 1000;
  if (now - lastTouchPrint >= interval) {
    lastTouchPrint = now;
    Serial.printf("[touch] raw=%u,%u z=%u mapped=%d,%d pressed=%d\n",
                  static_cast<unsigned>(raw.x),
                  static_cast<unsigned>(raw.y),
                  static_cast<unsigned>(raw.z),
                  static_cast<int>(frame.x),
                  static_cast<int>(frame.y),
                  raw.pressed ? 1 : 0);
  }
#else
  (void)raw;
  (void)now;
#endif
}

// Samples the touch controller every kTouchPollMs and turns the sample into a
// gesture frame in display coordinates. Between polls the frame is empty.
paint::TouchFrame pollTouch(uint32_t now) {
  static uint32_t lastTouchPoll = 0;
  paint::TouchFrame frame;
  if (now - lastTouchPoll < paint::config::kTouchPollMs) {
    return frame;
  }
  lastTouchPoll = now;

  paint::TouchRaw raw;
  paint::TouchPoint point;
  if (!gTouch.read(point, raw)) {
    return frame;
  }
  const paint::Point mapped = mapTouchForDisplay({point.x, point.y});
  point.x = mapped.x;
  point.y = mapped.y;
  frame = gTouchState.update(point, now);
  if (raw.pressed) {
    frame.rawX = raw.x;
    frame.rawY = raw.y;
  }
  logTouchFrame(frame, raw, now);
  return frame;
}

// Any touch keeps the display awake. The first press while the display is off
// only wakes it: the whole gesture is swallowed so its release cannot activate
// a control the user could not see.
void applyWakeGuard(paint::TouchFrame& frame, uint32_t now) {
  const paint::IdleLevel idleAtTouch = gIdle.level();
  if (frame.pressed || frame.down || frame.move || frame.up) {
    gIdle.noteTouch(now);
    if (idleAtTouch == paint::IdleLevel::Off) {
      gWakeConsume = true;
    }
    if (gIdle.level() != idleAtTouch) {
      applyBacklight();
    }
  }
  if (gWakeConsume) {
    if (frame.up) {
      gWakeConsume = false;
    }
    frame = paint::TouchFrame{};
  }
}

// Shown once, when the splash first gives way to the canvas.
void announceStartupProblems(uint32_t now) {
  if (gSplashHandled) {
    return;
  }
  gSplashHandled = true;
  if (gSafeMode || gUi.screen() != paint::Screen::Canvas) {
    return;
  }
  if (!gFilesystemReady) {
    gUi.notify("Storage unavailable", now);
  } else if (!gUi.hasOtaHeadroom()) {
    gUi.notify("OTA reserve low", now);
  } else if (!gDisplayOk) {
    gUi.notify("Display init failed", now);
  }
}

// Screens that show files or storage numbers get fresh data on entry.
void refreshOnScreenEntry(paint::Screen before) {
  const paint::Screen screen = gUi.screen();
  if (screen == before) {
    return;
  }
  if (screen == paint::Screen::Gallery) {
    refreshGallery();
  }
  if (screen == paint::Screen::Settings || screen == paint::Screen::Storage ||
      screen == paint::Screen::Network) {
    updateStorageStats();
  }
}

}  // namespace

void setup() {
  initSerialAndLed();
  loadSettingsAndBootHealth();
  initDisplay();
  if (!allocateBuffers()) {
    return;
  }
  const bool touchCalibrated = initTouch();

  gNetworkSuppressed = gSafeMode;
  gAutosaveSuppressed = gSafeMode;

#ifdef PAINT_DIAG
  runBenchmarks();
#endif

  initUi(touchCalibrated);
  checkAutosaveRecovery();
  showSplash();
  initNetwork();

  gBootMs = millis();
  gIdle.reset(gBootMs);
  applyBacklight();
  Serial.println("[boot] ready");
}

void loop() {
  const uint32_t now = millis();
  serviceBackground(now);

  paint::TouchFrame frame = pollTouch(now);
  applyWakeGuard(frame, now);

  // Drawing is decided by the state before this frame's UI update, so a tap
  // that closes a sheet does not also start a stroke.
  const paint::Screen screenBefore = gUi.screen();
  const bool canDraw = gBaseReady && screenBefore == paint::Screen::Canvas &&
                       gUi.sheet() == paint::Sheet::None;

  gUi.update(frame, now);

  if (gUi.screen() == paint::Screen::Splash) {
    presentSplash();
    delay(1);
    return;
  }

  announceStartupProblems(now);
  if (!gBaseReady) {
    initializeCanvasBase();
  }
  refreshOnScreenEntry(screenBefore);

  // Requests are handled after the canvas base exists: several of them load
  // into, clear or re-flush the canvas layer.
  paint::UiRequest request;
  while (gUi.takeRequest(request)) {
    handleUiRequest(request, now);
  }

  if (canDraw) {
    handleCanvasInput(frame, now);
  }
  if ((gUi.screen() != paint::Screen::Canvas ||
       gUi.sheet() != paint::Sheet::None) &&
      abortGesture()) {
    finishUndoAction(now);
  }

  if (!gAutosaveSuppressed) {
    autosaveIfDue(now);
  }
  if (gBaseReady) {
    presentCanvas();
  }
  presentUiDirty();

  delay(1);
}
