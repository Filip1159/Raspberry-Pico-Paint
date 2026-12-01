#pragma once

// Read-only web gallery: while Wi-Fi is connected, http://<device-ip>/ lists
// the saved drawings with thumbnails and serves each one as a PNG (converted
// on the fly) or as the original .pnt file. Driven by Net; Arduino types stay
// in the .cpp so this header is safe for the native build.

#include <cstdint>

namespace paint {

class GalleryServer {
 public:
  // Both are idempotent.
  void start();
  void stop();

  // Serves at most one pending request. A drawing download blocks for the
  // time it takes to send it (about a second for a full canvas).
  void handle(uint32_t nowMs);

  bool running() const { return running_; }

 private:
  bool running_ = false;
  uint32_t nextPoll_ = 0;
};

}  // namespace paint
