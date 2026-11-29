#include "paint/undo.h"

#include <cstring>

namespace paint {

namespace {

constexpr int kTilePixels = UndoStack::kTilePixels;

// Tile RLE: (run length, colour) pairs as four little-endian bytes. Returns
// the encoded size, or -1 if it does not fit in `capacity`.
int encodeRle(const uint16_t* pixels, uint8_t* out, int capacity) {
  int input = 0;
  int output = 0;
  while (input < kTilePixels) {
    const uint16_t color = pixels[input];
    int run = 1;
    while (input + run < kTilePixels && pixels[input + run] == color) {
      ++run;
    }
    if (output + 4 > capacity) {
      return -1;
    }
    out[output++] = static_cast<uint8_t>(run & 0xFF);
    out[output++] = static_cast<uint8_t>((run >> 8) & 0xFF);
    out[output++] = static_cast<uint8_t>(color & 0xFF);
    out[output++] = static_cast<uint8_t>((color >> 8) & 0xFF);
    input += run;
  }
  return output;
}

void decodeRle(const uint8_t* in, int length, uint16_t* pixels) {
  int input = 0;
  int output = 0;
  while (input + 4 <= length && output < kTilePixels) {
    const int run = static_cast<int>(in[input]) |
                    (static_cast<int>(in[input + 1]) << 8);
    const uint16_t color = static_cast<uint16_t>(
        static_cast<uint16_t>(in[input + 2]) |
        (static_cast<uint16_t>(in[input + 3]) << 8));
    input += 4;
    if (run <= 0) {
      break;
    }
    for (int i = 0; i < run && output < kTilePixels; ++i) {
      pixels[output++] = color;
    }
  }
  while (output < kTilePixels) {
    pixels[output++] = 0;
  }
}

}  // namespace

bool UndoStack::beginAction() {
  if (currentActive_) {
    discardCurrent();
  }
  discardUndoneTail();
  currentActive_ = true;
  currentCount_ = 0;
  currentValid_ = true;
  overflow_ = false;
  activeCanvas_ = nullptr;
  return true;
}

void UndoStack::captureRect(Canvas& canvas, const Rect& rect) {
  if (!currentActive_ || !currentValid_ || !canvas.ready()) {
    return;
  }
  const Rect r = rect.intersect(canvas.bounds());
  if (r.empty()) {
    return;
  }
  if (!activeCanvas_) {
    activeCanvas_ = &canvas;
  }

  const int tx0 = (r.x - canvas.bounds().x) / config::kTileSize;
  const int tx1 = (r.right() - 1 - canvas.bounds().x) / config::kTileSize;
  const int ty0 = (r.y - canvas.bounds().y) / config::kTileSize;
  const int ty1 = (r.bottom() - 1 - canvas.bounds().y) / config::kTileSize;

  for (int ty = ty0; ty <= ty1; ++ty) {
    for (int tx = tx0; tx <= tx1; ++tx) {
      captureTile(canvas, ty * kTilesX + tx);
      if (!currentValid_) {
        return;
      }
    }
  }
}

bool UndoStack::commit() {
  if (!currentActive_) {
    return false;
  }
  if (!currentValid_ || currentCount_ == 0 || !activeCanvas_ ||
      !activeCanvas_->ready()) {
    discardCurrent();
    return false;
  }

  Ref committed[kMaxTilesPerAction] = {};
  int committedCount = 0;

  for (int i = 0; i < currentCount_; ++i) {
    TileRecord& record = records_[current_[i].record];
    if (!record.used) {
      continue;
    }
    // A tile the action captured but left unchanged needs no history.
    if (!diffTileAgainstCanvas(record)) {
      releaseRecord(record);
      continue;
    }
    if (!storeDelta(record)) {
      discardCurrent();
      return false;
    }
    committed[committedCount++] = current_[i];
  }

  if (committedCount == 0) {
    discardCurrent();
    return false;
  }
  publishAction(committed, committedCount);
  return true;
}

// Leaves the XOR of the captured "before" tile and the live canvas in
// scratch_. Returns false when the tile is off-canvas or did not change.
bool UndoStack::diffTileAgainstCanvas(const TileRecord& record) {
  decodeRecord(record, scratch_);
  const Rect tileBox = tileRect(record.tile, activeCanvas_->bounds());
  const Rect r = tileBox.intersect(activeCanvas_->bounds());
  if (r.empty()) {
    return false;
  }

  bool changed = false;
  for (int y = r.y; y < r.bottom(); ++y) {
    const uint16_t* row =
        activeCanvas_->pixels() + y * activeCanvas_->stride() + r.x;
    for (int x = 0; x < r.w; ++x) {
      const int index = (y - tileBox.y) * config::kTileSize +
                        (r.x - tileBox.x) + x;
      scratch_[index] ^= row[x];
      if (scratch_[index] != 0) {
        changed = true;
      }
    }
  }
  return changed;
}

// Replaces the record's "before" pixels with the delta in scratch_. Returns
// false (and sets overflow_) if a delta too complex for RLE finds no raw slot.
bool UndoStack::storeDelta(TileRecord& record) {
  if (!record.compressed) {
    std::memcpy(raw_[record.slot], scratch_, sizeof(scratch_));
    record.length = 0;
    return true;
  }

  uint8_t encoded[kRleMaxBytes];
  const int length = encodeRle(scratch_, encoded, kRleMaxBytes);
  if (length >= 0) {
    std::memcpy(rle_[record.slot], encoded, static_cast<size_t>(length));
    record.length = static_cast<uint16_t>(length);
    return true;
  }

  // The delta is too complex for an RLE slot; move this record to a raw slot.
  // This is rare (smooth brush strokes stay compressible).
  const int rawSlot = allocateRawSlot();
  if (rawSlot < 0) {
    overflow_ = true;
    return false;
  }
  rleUsed_[record.slot] = false;
  record.compressed = 0;
  record.slot = static_cast<uint8_t>(rawSlot);
  record.length = 0;
  std::memcpy(raw_[rawSlot], scratch_, sizeof(scratch_));
  return true;
}

// Appends the committed tiles as the newest action, evicting the oldest one
// when the history is full, and closes the current action.
void UndoStack::publishAction(const Ref* refs, int count) {
  if (actionCount_ >= kMaxActions) {
    freeAction(0);
  }
  Action& action = actions_[actionCount_];
  action.count = static_cast<uint8_t>(count);
  action.undone = false;
  for (int i = 0; i < count; ++i) {
    action.refs[i] = refs[i];
  }
  ++actionCount_;

  currentActive_ = false;
  currentCount_ = 0;
  currentValid_ = true;
  activeCanvas_ = nullptr;
}

bool UndoStack::undo(Canvas& canvas) {
  if (!canvas.ready()) {
    return false;
  }
  int index = -1;
  for (int i = 0; i < actionCount_; ++i) {
    if (!actions_[i].undone) {
      index = i;
    }
  }
  if (index < 0) {
    return false;
  }

  Action& action = actions_[index];
  for (int i = action.count - 1; i >= 0; --i) {
    applyRecord(canvas, records_[action.refs[i].record]);
  }
  action.undone = true;
  return true;
}

bool UndoStack::redo(Canvas& canvas) {
  if (!canvas.ready()) {
    return false;
  }
  int index = -1;
  for (int i = 0; i < actionCount_; ++i) {
    if (actions_[i].undone) {
      index = i;
      break;
    }
  }
  if (index < 0) {
    return false;
  }

  Action& action = actions_[index];
  for (int i = 0; i < action.count; ++i) {
    applyRecord(canvas, records_[action.refs[i].record]);
  }
  action.undone = false;
  return true;
}

void UndoStack::clear() {
  discardCurrent();
  for (int i = 0; i < actionCount_; ++i) {
    releaseAction(actions_[i]);
  }
  actionCount_ = 0;
  currentActive_ = false;
  currentCount_ = 0;
  currentValid_ = true;
  overflow_ = false;
  activeCanvas_ = nullptr;
  std::memset(rleUsed_, 0, sizeof(rleUsed_));
  std::memset(rawUsed_, 0, sizeof(rawUsed_));
  for (int i = 0; i < kMaxTileRecords; ++i) {
    records_[i].used = 0;
    records_[i].tile = -1;
    records_[i].length = 0;
  }
}

UndoStack::Usage UndoStack::usage() const {
  Usage result;
  result.actions = actionCount_;
  for (int i = 0; i < kMaxTileRecords; ++i) {
    if (records_[i].used) {
      ++result.records;
      result.bytes += records_[i].length;
    }
  }
  return result;
}

Rect UndoStack::tileRect(int tile, const Rect& canvasBounds) const {
  const int col = tile % kTilesX;
  const int row = tile / kTilesX;
  return Rect{static_cast<int16_t>(canvasBounds.x + col * config::kTileSize),
              static_cast<int16_t>(canvasBounds.y + row * config::kTileSize),
              static_cast<int16_t>(config::kTileSize),
              static_cast<int16_t>(config::kTileSize)};
}

void UndoStack::captureTile(Canvas& canvas, int tile) {
  if (tile < 0 || tile >= kTilesX * kTilesY) {
    return;
  }
  for (int i = 0; i < currentCount_; ++i) {
    if (current_[i].tile == tile) {
      return;
    }
  }
  if (currentCount_ >= kMaxTilesPerAction) {
    currentValid_ = false;
    overflow_ = true;
    return;
  }

  const Rect tileBox = tileRect(tile, canvas.bounds());
  const Rect r = tileBox.intersect(canvas.bounds());
  std::memset(scratch_, 0, sizeof(scratch_));
  if (!r.empty()) {
    for (int y = r.y; y < r.bottom(); ++y) {
      std::memcpy(&scratch_[(y - tileBox.y) * config::kTileSize +
                            (r.x - tileBox.x)],
                  canvas.pixels() + y * canvas.stride() + r.x,
                  static_cast<size_t>(r.w) * sizeof(uint16_t));
    }
  }

  uint8_t encoded[kRleMaxBytes];
  const int length = encodeRle(scratch_, encoded, kRleMaxBytes);

  int record = -1;
  if (length >= 0) {
    record = allocateRecord(true);
    if (record >= 0) {
      TileRecord& dst = records_[record];
      std::memcpy(rle_[dst.slot], encoded, static_cast<size_t>(length));
      dst.length = static_cast<uint16_t>(length);
    }
  }
  if (record < 0) {
    record = allocateRecord(false);
    if (record < 0) {
      currentValid_ = false;
      overflow_ = true;
      return;
    }
    TileRecord& dst = records_[record];
    std::memcpy(raw_[dst.slot], scratch_, sizeof(scratch_));
    dst.length = 0;
  }

  TileRecord& dst = records_[record];
  dst.tile = static_cast<int16_t>(tile);
  current_[currentCount_].record = static_cast<uint8_t>(record);
  current_[currentCount_].tile = static_cast<int16_t>(tile);
  ++currentCount_;
}

void UndoStack::decodeRecord(const TileRecord& record, uint16_t* pixels) const {
  if (record.compressed) {
    decodeRle(rle_[record.slot], record.length, pixels);
  } else {
    std::memcpy(pixels, raw_[record.slot], sizeof(scratch_));
  }
}

void UndoStack::applyRecord(Canvas& canvas, TileRecord& record) {
  if (!record.used || record.tile < 0) {
    return;
  }
  const Rect tileBox = tileRect(record.tile, canvas.bounds());
  const Rect r = tileBox.intersect(canvas.bounds());
  if (r.empty()) {
    return;
  }

  if (record.compressed) {
    decodeRle(rle_[record.slot], record.length, scratch_);
  }
  const uint16_t* delta =
      record.compressed ? scratch_ : raw_[record.slot];

  for (int y = r.y; y < r.bottom(); ++y) {
    uint16_t* row = canvas.pixels() + y * canvas.stride() + r.x;
    for (int x = 0; x < r.w; ++x) {
      const int index = (y - tileBox.y) * config::kTileSize +
                        (r.x - tileBox.x) + x;
      row[x] ^= delta[index];
    }
  }
  canvas.markDirty(r);
}

int UndoStack::findFreeRecord() const {
  for (int i = 0; i < kMaxTileRecords; ++i) {
    if (!records_[i].used) {
      return i;
    }
  }
  return -1;
}

int UndoStack::findFreeRleSlot() const {
  for (int i = 0; i < kRleRecords; ++i) {
    if (!rleUsed_[i]) {
      return i;
    }
  }
  return -1;
}

int UndoStack::findFreeRawSlot() const {
  for (int i = 0; i < kRawRecords; ++i) {
    if (!rawUsed_[i]) {
      return i;
    }
  }
  return -1;
}

int UndoStack::allocateRecord(bool compressed) {
  while (true) {
    const int slot = compressed ? findFreeRleSlot() : findFreeRawSlot();
    if (slot >= 0) {
      const int record = findFreeRecord();
      if (record < 0) {
        if (compressed) {
          rleUsed_[slot] = false;
        } else {
          rawUsed_[slot] = false;
        }
        return -1;
      }
      if (compressed) {
        rleUsed_[slot] = true;
      } else {
        rawUsed_[slot] = true;
      }
      TileRecord& dst = records_[record];
      dst.used = true;
      dst.tile = -1;
      dst.length = 0;
      dst.slot = static_cast<uint8_t>(slot);
      dst.compressed = compressed ? 1 : 0;
      return record;
    }
    if (actionCount_ > 0) {
      freeAction(0);
      continue;
    }
    return -1;
  }
}

int UndoStack::allocateRawSlot() {
  while (true) {
    const int slot = findFreeRawSlot();
    if (slot >= 0) {
      rawUsed_[slot] = true;
      return slot;
    }
    if (actionCount_ > 0) {
      freeAction(0);
      continue;
    }
    return -1;
  }
}

void UndoStack::releaseRecord(TileRecord& record) {
  if (!record.used) {
    return;
  }
  if (record.compressed) {
    if (record.slot < kRleRecords) {
      rleUsed_[record.slot] = false;
    }
  } else if (record.slot < kRawRecords) {
    rawUsed_[record.slot] = false;
  }
  record.used = 0;
  record.tile = -1;
  record.length = 0;
}

void UndoStack::releaseAction(Action& action) {
  for (int i = 0; i < action.count; ++i) {
    const int record = action.refs[i].record;
    if (record >= 0 && record < kMaxTileRecords) {
      releaseRecord(records_[record]);
    }
  }
  action.count = 0;
  action.undone = false;
}

void UndoStack::freeAction(int index) {
  if (index < 0 || index >= actionCount_) {
    return;
  }
  releaseAction(actions_[index]);
  for (int i = index; i < actionCount_ - 1; ++i) {
    actions_[i] = actions_[i + 1];
  }
  --actionCount_;
  actions_[actionCount_].count = 0;
  actions_[actionCount_].undone = false;
}

void UndoStack::discardCurrent() {
  for (int i = 0; i < currentCount_; ++i) {
    const int record = current_[i].record;
    if (record >= 0 && record < kMaxTileRecords) {
      releaseRecord(records_[record]);
    }
  }
  currentCount_ = 0;
  currentActive_ = false;
  currentValid_ = true;
  activeCanvas_ = nullptr;
}

void UndoStack::discardUndoneTail() {
  while (actionCount_ > 0 && actions_[actionCount_ - 1].undone) {
    freeAction(actionCount_ - 1);
  }
}

}  // namespace paint
