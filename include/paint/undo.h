#pragma once

// Bounded, compressed undo/redo. Each action records the canvas tiles it
// touches. A tile is captured before the first write (RLE-compressed, or raw
// for noisy tiles); at commit time the captured "before" pixels are XORed with
// the live canvas to produce a compact delta. Undo and redo are the same
// operation: XOR the delta into the canvas.
//
// The pools are intentionally fixed-size and live in the object, so drawing
// never allocates. When the pools fill, the oldest action is evicted. RLE
// deltas make typical brush strokes small, so several long strokes fit in the
// same budget that used to hold only a few raw 32x32 tile snapshots.
//
// Implementation: src/paint/undo.cpp.

#include <cstdint>

#include "config.h"
#include "paint/canvas.h"
#include "paint/geometry.h"

namespace paint {

class UndoStack {
 public:
  static constexpr int kRleRecords = 44;
  static constexpr int kRawRecords = 7;
  static constexpr int kMaxTileRecords = kRleRecords + kRawRecords;
  static constexpr int kRleMaxBytes = 1024;
  static constexpr int kMaxActions = 16;
  // Long multi-second squiggles touch more than 32 tiles. Allow one action to
  // use the whole 51-record pool; older actions are evicted as needed, which is
  // preferable to refusing the newest stroke. A single action touching more
  // than every tile still overflows safely instead of corrupting history.
  static constexpr int kMaxTilesPerAction = kRleRecords + kRawRecords;
  static_assert(kMaxTilesPerAction <= kMaxTileRecords,
                "one action cannot reference more records than the pool holds");
  static constexpr int kTilesX =
      (config::kCanvasWidth + config::kTileSize - 1) / config::kTileSize;
  static constexpr int kTilesY =
      (config::kCanvasHeight + config::kTileSize - 1) / config::kTileSize;
  static constexpr int kTilePixels = config::kTileSize * config::kTileSize;

  // Starts a new action, dropping any uncommitted one and the redo history.
  bool beginAction();

  // Capture every tile touched by rect before the caller writes to it.
  void captureRect(Canvas& canvas, const Rect& rect);

  // Convert the captured "before" tiles into XOR deltas and publish the action.
  // Returns false (and drops the action) when nothing changed or the pools
  // overflowed.
  bool commit();

  bool undo(Canvas& canvas);
  bool redo(Canvas& canvas);
  void clear();

  bool canUndo() const { return undoDepth() > 0; }
  bool canRedo() const { return redoDepth() > 0; }

  int undoDepth() const {
    int depth = 0;
    for (int i = 0; i < actionCount_; ++i) {
      if (!actions_[i].undone) {
        ++depth;
      }
    }
    return depth;
  }

  int redoDepth() const { return actionCount_ - undoDepth(); }

  struct Usage {
    int actions = 0;  // published actions, including undone ones
    int records = 0;  // tile records currently allocated
    int bytes = 0;    // encoded bytes in the record pools
  };

  Usage usage() const;

  bool takeOverflow() {
    const bool value = overflow_;
    overflow_ = false;
    return value;
  }

 private:
  struct Ref {
    uint8_t record = 0;
    int16_t tile = -1;
  };

  struct TileRecord {
    int16_t tile = -1;
    uint16_t length = 0;
    uint8_t slot = 0;
    uint8_t used = 0;
    uint8_t compressed = 0;
  };

  struct Action {
    Ref refs[kMaxTilesPerAction] = {};
    uint8_t count = 0;
    bool undone = false;
  };

  Rect tileRect(int tile, const Rect& canvasBounds) const;
  void captureTile(Canvas& canvas, int tile);

  // commit() steps, applied to one captured tile at a time.
  bool diffTileAgainstCanvas(const TileRecord& record);
  bool storeDelta(TileRecord& record);
  void publishAction(const Ref* refs, int count);

  void decodeRecord(const TileRecord& record, uint16_t* pixels) const;
  void applyRecord(Canvas& canvas, TileRecord& record);

  int findFreeRecord() const;
  int findFreeRleSlot() const;
  int findFreeRawSlot() const;
  int allocateRecord(bool compressed);
  int allocateRawSlot();
  void releaseRecord(TileRecord& record);
  void releaseAction(Action& action);
  void freeAction(int index);
  void discardCurrent();
  void discardUndoneTail();

  // Storage is split so compressed records do not reserve a full 2 KB tile.
  uint8_t rle_[kRleRecords][kRleMaxBytes] = {};
  uint16_t raw_[kRawRecords][kTilePixels] = {};
  bool rleUsed_[kRleRecords] = {};
  bool rawUsed_[kRawRecords] = {};
  uint16_t scratch_[kTilePixels] = {};

  TileRecord records_[kMaxTileRecords];
  Action actions_[kMaxActions];
  Ref current_[kMaxTilesPerAction] = {};
  Canvas* activeCanvas_ = nullptr;
  int actionCount_ = 0;
  int currentCount_ = 0;
  bool currentActive_ = false;
  bool currentValid_ = true;
  bool overflow_ = false;
};

}  // namespace paint
