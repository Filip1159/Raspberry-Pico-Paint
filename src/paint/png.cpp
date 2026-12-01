#include "paint/png.h"

#include <cstring>

#include "paint/color.h"
#include "paint/crc32.h"

namespace paint::png {
namespace {

constexpr uint8_t kSignature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
constexpr uint32_t kAdlerModulus = 65521;

// One stored deflate block per row: BFINAL/BTYPE byte, LEN, NLEN.
constexpr size_t kBlockHeaderBytes = 5;

size_t rowBytes(uint16_t width) {
  return 1 + static_cast<size_t>(width) * 3;  // filter byte + RGB
}

size_t idatLength(uint16_t width, uint16_t height) {
  // zlib header + one block per row + Adler-32.
  return 2 + static_cast<size_t>(height) * (kBlockHeaderBytes + rowBytes(width)) + 4;
}

void putU32(uint8_t* out, uint32_t value) {
  out[0] = static_cast<uint8_t>(value >> 24);
  out[1] = static_cast<uint8_t>(value >> 16);
  out[2] = static_cast<uint8_t>(value >> 8);
  out[3] = static_cast<uint8_t>(value);
}

}  // namespace

size_t encodedSize(uint16_t width, uint16_t height) {
  if (width == 0 || height == 0) {
    return 0;
  }
  // Signature + IHDR chunk (12 + 13) + IDAT chunk (12 + data) + IEND (12).
  return sizeof(kSignature) + 25 + 12 + idatLength(width, height) + 12;
}

bool Writer::flush() {
  if (failed_) {
    return false;
  }
  if (used_ > 0 && !write_(context_, buffer_, used_)) {
    failed_ = true;
    return false;
  }
  used_ = 0;
  return true;
}

bool Writer::putRaw(const uint8_t* data, size_t length) {
  while (length > 0) {
    if (failed_) {
      return false;
    }
    if (used_ == sizeof(buffer_) && !flush()) {
      return false;
    }
    const size_t room = sizeof(buffer_) - used_;
    const size_t take = length < room ? length : room;
    std::memcpy(buffer_ + used_, data, take);
    used_ += take;
    data += take;
    length -= take;
  }
  return true;
}

bool Writer::put(const uint8_t* data, size_t length) {
  crc_ = crc32Update(crc_, data, length);
  return putRaw(data, length);
}

bool Writer::begin(uint16_t width, uint16_t height, WriteFn write, void* context) {
  width_ = width;
  height_ = height;
  write_ = write;
  context_ = context;
  rowsWritten_ = 0;
  crc_ = 0;
  adlerA_ = 1;
  adlerB_ = 0;
  used_ = 0;
  failed_ = !write_ || width_ == 0 || height_ == 0 || rowBytes(width_) > 0xFFFFu;
  if (failed_) {
    return false;
  }

  if (!putRaw(kSignature, sizeof(kSignature))) {
    return false;
  }

  // IHDR: 8-bit RGB, no interlace.
  uint8_t ihdr[4 + 4 + 13];
  putU32(ihdr, 13);
  std::memcpy(ihdr + 4, "IHDR", 4);
  putU32(ihdr + 8, width_);
  putU32(ihdr + 12, height_);
  ihdr[16] = 8;  // bit depth
  ihdr[17] = 2;  // colour type: RGB
  ihdr[18] = 0;  // compression
  ihdr[19] = 0;  // filter
  ihdr[20] = 0;  // interlace
  uint8_t crc[4];
  putU32(crc, crc32(ihdr + 4, 17));
  if (!putRaw(ihdr, sizeof(ihdr)) || !putRaw(crc, sizeof(crc))) {
    return false;
  }

  // A single IDAT chunk; its CRC covers the type and all the data.
  uint8_t idat[8];
  putU32(idat, static_cast<uint32_t>(idatLength(width_, height_)));
  std::memcpy(idat + 4, "IDAT", 4);
  crc_ = 0;
  if (!putRaw(idat, 4) || !put(idat + 4, 4)) {
    return false;
  }

  const uint8_t zlibHeader[2] = {0x78, 0x01};  // deflate, 32 KB window, no dictionary
  return put(zlibHeader, sizeof(zlibHeader));
}

bool Writer::writeRow(const uint16_t* row) {
  if (failed_ || !row || rowsWritten_ >= height_) {
    return false;
  }

  const uint16_t length = static_cast<uint16_t>(rowBytes(width_));
  const bool last = rowsWritten_ + 1 == height_;
  const uint8_t block[kBlockHeaderBytes] = {
      static_cast<uint8_t>(last ? 0x01 : 0x00),
      static_cast<uint8_t>(length), static_cast<uint8_t>(length >> 8),
      static_cast<uint8_t>(~length), static_cast<uint8_t>(~length >> 8)};
  if (!put(block, sizeof(block))) {
    return false;
  }

  // Filter byte 0 (none), then RGB888 expanded from RGB565, a few pixels at a
  // time so the CRC and Adler-32 run over small chunks.
  uint8_t chunk[1 + 3 * 32];
  size_t fill = 0;
  chunk[fill++] = 0;
  for (uint16_t x = 0; x < width_; ++x) {
    const uint16_t v = row[x];
    chunk[fill++] = expand5(red5(v));
    chunk[fill++] = expand6(green6(v));
    chunk[fill++] = expand5(blue5(v));
    if (fill + 3 > sizeof(chunk) || x + 1 == width_) {
      for (size_t i = 0; i < fill; ++i) {
        adlerA_ += chunk[i];
        adlerB_ += adlerA_;
      }
      adlerA_ %= kAdlerModulus;
      adlerB_ %= kAdlerModulus;
      if (!put(chunk, fill)) {
        return false;
      }
      fill = 0;
    }
  }

  ++rowsWritten_;
  return true;
}

bool Writer::finish() {
  if (failed_ || rowsWritten_ != height_) {
    return false;
  }

  uint8_t adler[4];
  putU32(adler, (adlerB_ << 16) | adlerA_);
  if (!put(adler, sizeof(adler))) {
    return false;
  }

  uint8_t crc[4];
  putU32(crc, crc_);
  static const uint8_t kIend[12] = {0, 0, 0, 0, 'I', 'E', 'N', 'D', 0xAE, 0x42, 0x60, 0x82};
  return putRaw(crc, sizeof(crc)) && putRaw(kIend, sizeof(kIend)) && flush();
}

}  // namespace paint::png
