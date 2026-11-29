#pragma once

// Immediate-mode UI shell: screens, bottom sheets and toasts. The class owns
// only UI state; rendering is a pure composition into the caller's RGB565
// framebuffer. Geometry lives in ui/ui_layout.h.

#include <cstddef>
#include <cstdint>

#include "config.h"
#include "display/dirty.h"
#include "input/calibration.h"
#include "input/touch_state.h"
#include "net/net.h"
#include "paint/geometry.h"
#include "storage/paint_files.h"
#include "storage/storage.h"
#include "ui/press_tracker.h"
#include "ui/ui_layout.h"
#include "ui/ui_types.h"

namespace paint {

// One-shot actions the UI asks the main loop to perform. The UI owns
// presentation only; main owns the hardware, files and persistence and drains
// pending requests with Ui::takeRequest() once per loop, oldest first.
enum class UiRequestKind : uint8_t {
  Undo,
  Redo,
  NewCanvas,
  SaveAs,  // main replies with a free name through Ui::promptSaveAs()
  Save,    // `name`: bare file name to write
  Load,    // `name`: bare file name to open
  Delete,  // `name`: bare file name to remove
  RecoveryRestore,
  RecoveryDiscard,
  RotationToggle,
  BrightnessStep,  // `step`: -1 or +1 brightness level
  NetworkToggle,
  SafeModeContinue,
  SafeModeReboot,
  Calibration,  // `calibration`: the validated four-point fit
};

struct UiRequest {
  UiRequestKind kind = UiRequestKind::Undo;
  int8_t step = 0;
  char name[kPaintFileNameSize] = {};
  Calibration calibration{};
};

class Ui {
 public:
  void begin(uint32_t nowMs);
  void update(const TouchFrame& frame, uint32_t nowMs);
  void render(uint16_t* fb, int fbWidth, const Rect& clip);
  void compose(uint16_t* fb, int fbWidth, const Rect& clip);

  bool dirty() const { return !dirty_.empty(); }
  int dirtyCount() const { return dirty_.count(); }
  Rect dirtyRect(int index) const { return dirty_.rect(index); }
  void clearDirty() { dirty_.reset(); }
  Rect takeDirty() { return dirty_.take(); }

  Screen screen() const { return screen_; }
  Sheet sheet() const { return sheet_; }
  Tool tool() const { return tool_; }
  uint8_t brushSize() const { return brushSize_; }
  uint16_t color() const { return color_; }
  bool shapeFilled() const { return shapeFilled_; }
  bool toastVisible() const { return toastActive_; }

  // Pops the oldest pending request into `out`; false when none is pending.
  bool takeRequest(UiRequest& out);

  // Gallery and document state. The UI owns presentation only; the main loop
  // scans LittleFS, saves/loads/deletes files and supplies thumbnail pixels.
  using ThumbnailRenderer = bool (*)(void* context, uint16_t* fb, int fbWidth,
                                     const Rect& clip, const Rect& dest,
                                     const char* fileName);
  void setThumbnailRenderer(ThumbnailRenderer renderer, void* context) {
    thumbnailRenderer_ = renderer;
    thumbnailContext_ = context;
  }
  void setGalleryFiles(const char* const* names, int count);
  void setDocument(const char* name, bool dirty);
  const char* documentName() const { return documentName_; }
  bool documentDirty() const { return documentDirty_; }
  void setStorageStats(const StorageStats& stats);
  void setStorageFileCount(int count);
  bool hasOtaHeadroom() const { return storageStats_.otaHeadroom(); }

  // Wi-Fi / OTA status is supplied by the main loop. Changes only dirty the
  // Network content area, so the one-second RSSI refresh does not repaint the
  // top bar. The toggle emits UiRequestKind::NetworkToggle: main persists the
  // setting and applies it to Net.
  void setNetworkInfo(const NetInfo& info);
  const NetInfo& networkInfo() const { return networkInfo_; }

  // Persisted display settings shown on the Settings screen. Main owns the
  // actual hardware/persistence; the UI only renders and emits
  // RotationToggle / BrightnessStep requests.
  void setRotation(uint8_t rotation) {
    displayRotation_ = rotation == 0 ? 0 : config::kDisplayRotation;
    if (screen_ == Screen::Settings) {
      dirty_.add(ui_layout::kRotationButton);
    }
  }
  uint8_t rotation() const { return displayRotation_; }

  void setBrightness(uint8_t brightness) {
    brightness_ = brightness;
    if (screen_ == Screen::Settings) {
      dirty_.add(ui_layout::kBrightnessRow);
    }
  }
  uint8_t brightness() const { return brightness_; }

  // Recovery / safe mode. Main decides whether the device is in recovery from
  // the boot-health counter or a touch held at power-on, then feeds the
  // self-test results back here. Continue/Restart emit SafeModeContinue /
  // SafeModeReboot requests.
  void setSafeMode(bool safeMode, bool displayOk, bool touchOk, bool storageOk) {
    safeMode_ = safeMode;
    safeDisplayOk_ = displayOk;
    safeTouchOk_ = touchOk;
    safeStorageOk_ = storageOk;
    if (safeMode_ && screen_ == Screen::Splash) {
      dirty_.add(ui_layout::kScreen);
    }
  }
  bool safeMode() const { return safeMode_; }

  // OTA progress is drawn from ArduinoOTA's callbacks, not from the normal
  // loop. beginOta() enters the overlay state; setOtaProgress() dirties the
  // panel, and the main callback composes/flushes it over the preserved canvas
  // synchronously.
  void beginOta();
  bool setOtaProgress(uint8_t percent);
  void endOta();
  bool otaActive() const { return otaActive_; }
  int galleryCount() const { return galleryCount_; }
  int galleryPage() const { return galleryPage_; }
  int galleryPageCount() const {
    return ui_layout::galleryPageCount(galleryCount_);
  }
  bool galleryDialogOpen() const { return galleryDialog_ != GalleryDialog::None; }

  // Save-as is a two-step flow: the UI emits SaveAs, main finds a free name,
  // then promptSaveAs() opens the confirmation sheet with that exact name and
  // confirming it emits Save.
  void promptSaveAs(const char* name);

  // Boot recovery: main validates /paint/autosave.pnt and enables the prompt
  // before the splash ends. Either action emits a RecoveryRestore /
  // RecoveryDiscard request.
  void setRecoveryAvailable(bool available) { recoveryAvailable_ = available; }

  // Return to the canvas after a successful load, recovery, discard or a
  // failed OTA. If the canvas is already current, close any open sheet rather
  // than leaving it over the restored drawing.
  void showCanvas() {
    recoveryAvailable_ = false;
    if (screen_ == Screen::Canvas) {
      setSheet(Sheet::None);
    } else {
      setScreen(Screen::Canvas);
    }
  }

  // Eyedropper: the canvas pixel becomes the current colour.
  void pickColor(uint16_t color, uint32_t nowMs);

  void setUndoRedoAvailable(bool canUndo, bool canRedo) {
    if (undoAvailable_ != canUndo) {
      undoAvailable_ = canUndo;
      dirty_.add(ui_layout::kButtons[3]);
    }
    if (redoAvailable_ != canRedo) {
      redoAvailable_ = canRedo;
      dirty_.add(ui_layout::kButtons[4]);
    }
  }

  void notify(const char* text, uint32_t nowMs) { showToast(text, nowMs); }

  // The main loop applies and persists a Calibration request, then calls
  // calibrationFinished() so the UI can show the result.
  void setTouchCalibrated(bool calibrated) { touchCalibrated_ = calibrated; }
  void calibrationFinished(bool saved, uint32_t nowMs);

 private:
  enum class GalleryDialog : uint8_t { None, Load, Delete };

  // Each request comes from one tap and main drains the queue every loop, so
  // more than one or two are never pending; the capacity is a safety margin.
  static constexpr int kMaxRequests = 8;

  void pushRequest(UiRequestKind kind, const char* name = nullptr,
                   int8_t step = 0);
  void pushRequest(const UiRequest& request);
  bool requestPending(UiRequestKind kind) const;

  // Each screen has an update*() for input and a draw*() for composition;
  // update() and compose() in ui.cpp dispatch on screen_.

  // ui.cpp: core state, transitions, toast, OTA overlay, sub-screen chrome.
  void setScreen(Screen next);
  void setSheet(Sheet next);
  void showToast(const char* text, uint32_t nowMs);
  // Back button shared by Gallery/Settings/Storage/Network/About. Returns
  // true when a completed press left the screen.
  bool updateBackButton(const TouchFrame& frame);
  void drawScreenHeader(uint16_t* fb, int fbWidth, const Rect& clip,
                        const char* title, bool backButton);
  void drawOtaOverlay(uint16_t* fb, int fbWidth, const Rect& clip);
  void drawToast(uint16_t* fb, int fbWidth, const Rect& clip);

  // ui_canvas.cpp: splash, top bar and canvas taps.
  void updateCanvas(const TouchFrame& frame, uint32_t nowMs);
  void activateTopBar(int index, uint32_t nowMs);
  void handleCanvasTap(Point p, uint32_t nowMs);
  void drawSplash(uint16_t* fb, int fbWidth, const Rect& clip);
  void drawCanvasScreen(uint16_t* fb, int fbWidth, const Rect& clip);
  void drawTopBar(uint16_t* fb, int fbWidth, const Rect& clip);

  // ui_sheets.cpp: bottom sheets and the HSV picker.
  void activateSheetItem(Point p, uint32_t nowMs);
  void activateToolsSheet(Point p, int item, uint32_t nowMs);
  void activatePaletteSheet(Point p, int item, uint32_t nowMs);
  void activateSizeSheet(int item, uint32_t nowMs);
  void activateMenuSheet(int item);
  void activateConfirmSheet(Point p);
  void activateHsvSheet(Point p, uint32_t nowMs);
  void setHsvHue(int hue);
  void setHsvSaturationValue(int saturation, int value);
  void selectColor(uint16_t color, uint32_t nowMs);
  void openHsv();
  void rememberColor(uint16_t color);
  void drawSheet(uint16_t* fb, int fbWidth, const Rect& clip);
  void drawToolsSheet(uint16_t* fb, int fbWidth, const Rect& clip, const Rect& sheet);
  void drawPaletteSheet(uint16_t* fb, int fbWidth, const Rect& clip, const Rect& sheet);
  void drawSizeSheet(uint16_t* fb, int fbWidth, const Rect& clip, const Rect& sheet);
  void drawMenuSheet(uint16_t* fb, int fbWidth, const Rect& clip, const Rect& sheet);
  void drawSaveAsSheet(uint16_t* fb, int fbWidth, const Rect& clip, const Rect& sheet);
  void drawConfirmNewSheet(uint16_t* fb, int fbWidth, const Rect& clip,
                           const Rect& sheet);
  void drawHsvSheet(uint16_t* fb, int fbWidth, const Rect& clip, const Rect& sheet);

  // ui_settings.cpp: Settings, Storage details, About.
  void updateSettings(const TouchFrame& frame, uint32_t nowMs);
  void drawSettings(uint16_t* fb, int fbWidth, const Rect& clip);
  void drawStorage(uint16_t* fb, int fbWidth, const Rect& clip);
  void drawAbout(uint16_t* fb, int fbWidth, const Rect& clip);

  // ui_gallery.cpp
  void updateGallery(const TouchFrame& frame);
  void setGalleryDialog(GalleryDialog next);
  const char* selectedGalleryName() const;
  void drawGallery(uint16_t* fb, int fbWidth, const Rect& clip);
  void drawGalleryDialog(uint16_t* fb, int fbWidth, const Rect& clip);

  // ui_network.cpp
  void updateNetwork(const TouchFrame& frame);
  bool networkCanToggle() const;
  void drawNetwork(uint16_t* fb, int fbWidth, const Rect& clip);

  // ui_recovery.cpp: boot recovery prompt, safe mode and its self-tests.
  void updateRecovery(const TouchFrame& frame);
  void updateSafeMode(const TouchFrame& frame);
  void updateDisplayTest(const TouchFrame& frame);
  void updateTouchTest(const TouchFrame& frame);
  void drawRecovery(uint16_t* fb, int fbWidth, const Rect& clip);
  void drawSafeMode(uint16_t* fb, int fbWidth, const Rect& clip);
  void drawDisplayTest(uint16_t* fb, int fbWidth, const Rect& clip);
  void drawTouchTest(uint16_t* fb, int fbWidth, const Rect& clip);

  // ui_calibration.cpp
  void startCalibration();
  void updateCalibration(const TouchFrame& frame, uint32_t nowMs);
  void drawCalibration(uint16_t* fb, int fbWidth, const Rect& clip);

  Screen screen_ = Screen::Splash;
  Screen backScreen_ = Screen::Canvas;
  Sheet sheet_ = Sheet::None;
  Tool tool_ = Tool::Brush;
  uint8_t brushSize_ = config::kDefaultBrushSize;
  uint16_t color_ = 0x0000;
  bool shapeFilled_ = false;
  // The pressed screen button (top bar, Settings row, safe-mode action...)
  // and, separately, the sub-screen back button that sits beside them.
  PressTracker press_;
  PressTracker backPress_;
  UiRequest requests_[kMaxRequests] = {};
  uint8_t requestHead_ = 0;
  uint8_t requestCount_ = 0;
  NetInfo networkInfo_;
  uint8_t displayRotation_ = config::kDisplayRotation;
  uint8_t brightness_ = config::kDefaultBrightness;
  bool safeMode_ = false;
  bool safeDisplayOk_ = true;
  bool safeTouchOk_ = true;
  bool safeStorageOk_ = true;
  bool touchTestSeen_ = false;
  int16_t touchTestX_ = config::kScreenWidth / 2;
  int16_t touchTestY_ = config::kScreenHeight / 2;
  uint16_t touchTestRawX_ = 0;
  uint16_t touchTestRawY_ = 0;
  bool otaActive_ = false;
  uint8_t otaProgress_ = 0;
  bool touchCalibrated_ = false;
  bool toastActive_ = false;
  bool undoAvailable_ = false;
  bool redoAvailable_ = false;
  uint8_t hsvH_ = 0;
  uint8_t hsvS_ = 0;
  uint8_t hsvV_ = 0;
  uint16_t recentColors_[ui_layout::kRecentColorCount] = {};
  uint8_t recentCount_ = 0;
  uint32_t toastUntil_ = 0;
  uint32_t splashUntil_ = 0;
  uint8_t calibrationStep_ = 0;
  CalibrationPoint calibrationPoints_[4] = {};
  char toast_[40] = {};
  DirtyRegion dirty_;

  ThumbnailRenderer thumbnailRenderer_ = nullptr;
  void* thumbnailContext_ = nullptr;
  char galleryNames_[kMaxPaintFiles][kPaintFileNameSize] = {};
  int galleryCount_ = 0;
  int galleryPage_ = 0;
  int gallerySelected_ = -1;
  GalleryDialog galleryDialog_ = GalleryDialog::None;
  // Name shown on the Save-as confirmation sheet and sent with its Save.
  char saveName_[kPaintFileNameSize] = {};
  char documentName_[kPaintFileNameSize] = {};
  bool documentDirty_ = false;
  StorageStats storageStats_;
  int storageFileCount_ = 0;
  bool recoveryAvailable_ = false;
};

}  // namespace paint
