// The open document: .pnt save/load, the unsaved flag, autosave, the gallery
// list and the storage numbers shown in Settings.

#include <Arduino.h>
#include <LittleFS.h>

#include <cstdio>
#include <cstring>

#include "app/app.h"
#include "storage/pnt_file.h"

namespace app {

namespace {

paint::AutosaveTimer gAutosave;

uint16_t* canvasPixels() {
  const paint::Rect& bounds = gCanvas.bounds();
  return gCanvas.pixels() + static_cast<size_t>(bounds.y) * gCanvas.stride() +
         bounds.x;
}

}  // namespace

char gDocumentName[paint::kPaintFileNameSize] = {};
bool gDocumentDirty = false;
paint::PaintFileIndex gPaintFiles;
size_t gStorageFreeBytes = 0;

// Writes / reads the whole canvas as a .pnt file (atomic, CRC-verified).
bool saveCanvasTo(const char* path) {
  const paint::Rect& bounds = gCanvas.bounds();
  return paint::savePnt(path, canvasPixels(), gCanvas.stride(),
                        static_cast<uint16_t>(bounds.w),
                        static_cast<uint16_t>(bounds.h));
}

bool loadCanvasFrom(const char* path) {
  const paint::Rect& bounds = gCanvas.bounds();
  paint::DocumentInfo info;
  return paint::loadPnt(path, canvasPixels(), gCanvas.stride(),
                        static_cast<uint16_t>(bounds.w),
                        static_cast<uint16_t>(bounds.h), info);
}

void updateStorageStats() {
  if (!gFilesystemReady) {
    gStorageFreeBytes = 0;
    gUi.setStorageStats(paint::StorageStats{});
    return;
  }
  const paint::StorageStats stats = gStorage.stats();
  gStorageFreeBytes = stats.freeBytes;
  gUi.setStorageStats(stats);
}

void clearAutosave() {
  gAutosave.reset();
  if (!gFilesystemReady || !LittleFS.exists(paint::kAutosavePath)) {
    return;
  }
  if (!LittleFS.remove(paint::kAutosavePath)) {
    Serial.println("[autosave] could not remove old autosave");
  } else {
    updateStorageStats();
  }
}

void setDocumentState(const char* name, bool dirty) {
  const bool wasDirty = gDocumentDirty;
  std::snprintf(gDocumentName, sizeof(gDocumentName), "%s", name ? name : "");
  gDocumentDirty = dirty;
  if (!dirty) {
    gAutosave.reset();
  } else if (!wasDirty) {
    gAutosave.changed(millis());
  }
  gUi.setDocument(gDocumentName, dirty);
}

void rememberLastOpened(const char* name) {
  const char* next = name ? name : "";
  if (std::strcmp(gSettings.lastOpened, next) == 0) {
    return;
  }
  std::snprintf(gSettings.lastOpened, sizeof(gSettings.lastOpened), "%s", next);
  if (!gFilesystemReady) {
    return;
  }
  if (!paint::saveSettings(gSettings)) {
    Serial.println("[cfg] failed to persist last-opened file");
  } else {
    updateStorageStats();
  }
}

void markDocumentDirty() {
  if (!gDocumentDirty) {
    gDocumentDirty = true;
    gUi.setDocument(gDocumentName, true);
  }
  gAutosave.changed(millis());
}

bool writeAutosaveNow() {
  if (!gFilesystemReady || !saveCanvasTo(paint::kAutosavePath)) {
    return false;
  }
  gAutosave.saved();
  updateStorageStats();
  return true;
}

void autosaveIfDue(uint32_t now) {
  if (!gFilesystemReady || !gDocumentDirty || !gAutosave.pending()) {
    return;
  }
  // The shape preview lives outside the framebuffer, but writing the file
  // would stall an in-progress drag, so wait until the gesture ends.
  if (gestureActive() || !gAutosave.due(now)) {
    return;
  }

  if (writeAutosaveNow()) {
    Serial.println("[autosave] saved /paint/autosave.pnt");
  } else {
    gAutosave.retry(now);
    Serial.println("[autosave] failed");
  }
}

void refreshGallery() {
  if (!gFilesystemReady) {
    gUi.setGalleryFiles(nullptr, 0);
    gUi.setStorageFileCount(0);
    return;
  }

  const int count = gPaintFiles.refresh();
  const char* names[paint::kMaxPaintFiles];
  for (int i = 0; i < count; ++i) {
    names[i] = gPaintFiles.name(i);
  }
  gUi.setGalleryFiles(names, count);
  gUi.setStorageFileCount(gPaintFiles.totalCount());
}

bool renderPntThumbnail(void*, uint16_t* fb, int fbWidth, const paint::Rect& clip,
                        const paint::Rect& dest, const char* name) {
  char path[32];
  return paint::paintFilePath(name, path, sizeof(path)) &&
         paint::drawPntThumbnail(path, fb, fbWidth, clip, dest);
}

// The canvas now holds a different document: freshly loaded or recovered
// pixels (already in the framebuffer, so they only need flushing), or a blank
// sheet. Undo history from the previous document no longer applies.
void replaceDocument(const char* name, bool dirty, bool clearPixels) {
  gUndo.clear();
  if (clearPixels) {
    gCanvas.clear(paint::config::kPaperColor);
  } else {
    gCanvas.markDirty(gCanvas.bounds());
  }
  gUi.setUndoRedoAvailable(false, false);
  setDocumentState(name, dirty);
  rememberLastOpened(name);
}

// Offers the recovery prompt when a valid autosave survived the last session
// and removes an autosave that fails validation.
void checkAutosaveRecovery() {
  if (gSafeMode) {
    Serial.println("[boot] Wi-Fi and autosave skipped in recovery mode");
    return;
  }
  if (!gFilesystemReady) {
    return;
  }
  if (paint::isPntFileValid(paint::kAutosavePath)) {
    gUi.setRecoveryAvailable(true);
    Serial.println("[autosave] recovery prompt enabled");
  } else if (LittleFS.exists(paint::kAutosavePath)) {
    Serial.println("[autosave] invalid autosave removed");
    LittleFS.remove(paint::kAutosavePath);
    updateStorageStats();
  }
}

}  // namespace app
