#pragma once

// Private interface between the firmware's application modules. main.cpp
// runs setup()/loop(); each src/app/*.cpp file owns one area and the state
// listed under it below. Other modules may read that state, but changes go
// through the owning module's functions where one exists.
//
// Not part of the native (host) build: everything here touches Arduino,
// LittleFS or the hardware drivers.

#include <cstddef>
#include <cstdint>

#include "config.h"
#include "display/ili9488.h"
#include "input/calibration.h"
#include "input/touch.h"
#include "input/touch_state.h"
#include "net/net.h"
#include "paint/canvas.h"
#include "paint/geometry.h"
#include "paint/shapes.h"
#include "paint/stroke.h"
#include "paint/undo.h"
#include "storage/autosave.h"
#include "storage/paint_files.h"
#include "storage/settings.h"
#include "storage/storage.h"
#include "ui/idle.h"
#include "ui/ui.h"

namespace app {

constexpr int kFbWidth = paint::config::kScreenWidth;
constexpr int kFbHeight = paint::config::kScreenHeight;
constexpr paint::Rect kScreenRect = {0, 0, kFbWidth, kFbHeight};

// --- main.cpp: the loop and the objects it drives ----------------------------

extern paint::Ui gUi;
extern paint::Net gNet;

// --- system.cpp: hardware bring-up, persistent settings, boot health ---------

extern paint::Ili9488 gDisplay;
extern paint::Xpt2046Touch gTouch;
extern paint::TouchStateMachine gTouchState;
extern paint::Storage gStorage;
extern paint::Settings gSettings;
extern paint::IdleController gIdle;
extern bool gFilesystemReady;
extern bool gSettingsLoaded;
extern bool gDisplayOk;
extern bool gTouchOk;
// Recovery mode: entered from the boot-health counter or a touch held at
// power-on. Wi-Fi and autosave stay off for the whole session.
extern bool gSafeMode;
extern bool gNetworkSuppressed;
extern bool gAutosaveSuppressed;
extern bool gBootHealthCleared;
extern bool gBootHealthClearTried;
extern uint32_t gBootMs;

void loadSettingsAndBootHealth();
void initDisplay();
// Returns whether the saved settings hold a plausible touch calibration.
bool initTouch();
uint8_t brightnessIndex(uint8_t value);
void applyBacklight();
bool saveAndApplySettings();
paint::Point mapTouchForDisplay(paint::Point point);
void clearBootHealthWhenStable(uint32_t now);
void updateIdleBacklight(uint32_t now);

// --- presenter.cpp: framebuffer composition and panel flushes ----------------

extern uint16_t* gFramebuffer;
// True once the canvas layer has been painted into the framebuffer.
extern bool gBaseReady;

bool allocateBuffers();
void flushDisplayRect(const paint::Rect& rect);
void presentOverlayRect(const paint::Rect& rect);
// Composes the whole UI into the framebuffer and flushes it.
void recomposeScreen();
void initializeCanvasBase();
void showCanvasFromBase();
void showSplash();
void presentSplash();
void presentCanvas();
void presentUiDirty();

// --- drawing.cpp: canvas, brush strokes, shapes, undo ------------------------

extern paint::Canvas gCanvas;
extern paint::StrokeController gStroke;
extern paint::UndoStack gUndo;
extern paint::ShapePreview gShape;

void handleCanvasInput(const paint::TouchFrame& frame, uint32_t now);
bool gestureActive();
bool abortGesture();
void finishUndoAction(uint32_t nowMs);

// --- document.cpp: the open document, files, autosave, gallery ---------------

extern char gDocumentName[paint::kPaintFileNameSize];
extern bool gDocumentDirty;
extern paint::PaintFileIndex gPaintFiles;
extern size_t gStorageFreeBytes;

bool saveCanvasTo(const char* path);
bool loadCanvasFrom(const char* path);
void updateStorageStats();
void clearAutosave();
void setDocumentState(const char* name, bool dirty);
void rememberLastOpened(const char* name);
void markDocumentDirty();
bool writeAutosaveNow();
void autosaveIfDue(uint32_t now);
void refreshGallery();
bool renderPntThumbnail(void*, uint16_t* fb, int fbWidth, const paint::Rect& clip,
                        const paint::Rect& dest, const char* name);
void replaceDocument(const char* name, bool dirty, bool clearPixels);
void checkAutosaveRecovery();

// --- requests.cpp: actions the UI asks for -----------------------------------

void handleUiRequest(const paint::UiRequest& request, uint32_t now);

// --- ota_ui.cpp: firmware-update overlay and errors --------------------------

void registerOtaCallbacks(paint::Net& net);
// Shows an OTA error recorded by the network callback, if any.
void handlePendingOtaError(uint32_t now);

// --- diag.cpp: PAINT_DIAG builds only ----------------------------------------

#ifdef PAINT_DIAG
extern uint32_t gStrokeDownUs;
void printUndoUsage(const char* tag);
void runBenchmarks();
#endif

}  // namespace app
