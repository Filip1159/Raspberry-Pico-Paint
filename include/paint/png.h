#pragma once

// Streaming PNG writer for RGB565 images. The image data is stored without
// compression ("stored" deflate blocks, one per row), so the writer needs no
// zlib and only a small output buffer, and the file size is known before the
// first byte is sent. Arduino-free so the native tests can check the output.

#include <cstddef>
#include <cstdint>

namespace paint::png {

// Exact size of the PNG that Writer produces for this image.
size_t encodedSize(uint16_t width, uint16_t height);

class Writer {
 public:
  // Receives the encoded bytes in order. Returning false aborts the image.
  using WriteFn = bool (*)(void* context, const uint8_t* data, size_t length);

  // Starts a new image: signature, IHDR and the start of the image data. A
  // Writer can be reused for any number of images, one at a time.
  bool begin(uint16_t width, uint16_t height, WriteFn write, void* context);
  // One row of `width` RGB565 pixels, top to bottom.
  bool writeRow(const uint16_t* row);
  // Closes the image data and writes IEND. Fails if rows are missing.
  bool finish();

 private:
  bool put(const uint8_t* data, size_t length);  // buffered, updates the IDAT CRC
  bool putRaw(const uint8_t* data, size_t length);  // buffered, no CRC
  bool flush();

  uint16_t width_ = 0;
  uint16_t height_ = 0;
  WriteFn write_ = nullptr;
  void* context_ = nullptr;
  uint16_t rowsWritten_ = 0;
  uint32_t crc_ = 0;
  uint32_t adlerA_ = 1;
  uint32_t adlerB_ = 0;
  bool failed_ = false;
  size_t used_ = 0;
  uint8_t buffer_[1024];
};

}  // namespace paint::png
