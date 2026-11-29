#pragma once

// Press-and-release tracking for a row of on-screen buttons. A button arms on
// touch-down, disarms if the finger slides off it, and fires only when the
// finger is lifted over the same button. Every visual change of the pressed
// state dirties that button so the highlight is repainted.
//
// One finger means at most one pressed button, so a single index replaces a
// flag per button. Arduino-free for the native tests.

#include <cstdint>

#include "display/dirty.h"
#include "input/touch_state.h"
#include "paint/geometry.h"

namespace paint {

class PressTracker {
 public:
  static constexpr int kNone = -1;

  // Feeds one touch frame against `buttons[0..count)`. Returns the index of
  // the button that fired with this frame, or kNone. Pass count 0 to ignore
  // new presses (e.g. a disabled control); an armed press is still released.
  int update(const TouchFrame& frame, const Rect* buttons, int count,
             DirtyRegion& dirty) {
    const Point p{frame.x, frame.y};
    ended_ = false;

    if (frame.down) {
      pressed_ = kNone;
      for (int i = 0; i < count; ++i) {
        if (buttons[i].contains(p)) {
          pressed_ = static_cast<int8_t>(i);
          dirty.add(buttons[i]);
          break;
        }
      }
    }

    if (frame.move && pressed_ != kNone && !buttons[pressed_].contains(p)) {
      dirty.add(buttons[pressed_]);
      pressed_ = kNone;
    }

    if (!frame.up || pressed_ == kNone) {
      return kNone;
    }
    const int button = pressed_;
    pressed_ = kNone;
    ended_ = true;
    dirty.add(buttons[button]);
    return buttons[button].contains(p) ? button : kNone;
  }

  int pressed() const { return pressed_; }
  bool isPressed(int button) const { return pressed_ == button; }
  // True when the last update() released an armed press, whether or not it
  // fired. Lets a caller treat that release as consumed.
  bool ended() const { return ended_; }

  // Drops an in-progress press without firing, e.g. on a screen change.
  void reset() {
    pressed_ = kNone;
    ended_ = false;
  }

 private:
  int8_t pressed_ = kNone;
  bool ended_ = false;
};

}  // namespace paint
