// Wi-Fi & OTA status screen.

#include "ui/ui.h"

#include <cstdio>
#include <cstring>

#include "display/gfx.h"
#include "ui_draw.h"

namespace paint {

using namespace ui_draw;

namespace {

bool sameNetInfo(const NetInfo& a, const NetInfo& b) {
  return a.state == b.state && a.enabled == b.enabled &&
         a.configured == b.configured && a.server == b.server &&
         a.web == b.web && a.lowStorage == b.lowStorage && a.rssi == b.rssi &&
         a.progress == b.progress && a.error == b.error &&
         std::memcmp(a.ip, b.ip, sizeof(a.ip)) == 0;
}

bool sameNetworkStatus(const NetInfo& a, const NetInfo& b) {
  return a.state == b.state && a.enabled == b.enabled &&
         a.configured == b.configured && a.server == b.server &&
         a.web == b.web && a.lowStorage == b.lowStorage && a.error == b.error &&
         std::memcmp(a.ip, b.ip, sizeof(a.ip)) == 0;
}

}  // namespace

void Ui::setNetworkInfo(const NetInfo& info) {
  const bool changed = !sameNetInfo(networkInfo_, info);
  const bool statusChanged = !sameNetworkStatus(networkInfo_, info);
  const bool rssiChanged = networkInfo_.rssi != info.rssi;
  networkInfo_ = info;
  if (!changed) {
    return;
  }
  if (screen_ == Screen::Settings) {
    dirty_.add(ui_layout::kSettingsWifiToggle);
    return;
  }
  if (screen_ != Screen::Network) {
    return;
  }
  if (statusChanged) {
    dirty_.add(ui_layout::kNetworkInfoArea);
    dirty_.add(ui_layout::kNetworkToggleButton);
  } else if (rssiChanged) {
    // Updating a single 320x28 row keeps the once-per-second RSSI refresh
    // cheap; a full information-area repaint would take ~90 ms.
    dirty_.add(ui_layout::kNetworkSignalArea);
  }
}

bool Ui::networkCanToggle() const {
  // The toggle is meaningful only with a configured network. Enabling also
  // needs enough LittleFS space for an OTA staging image; disabling an already
  // enabled link must remain possible even when storage is low. This also keeps
  // an inconsistent "enabled but unconfigured" state from accepting a tap.
  return networkInfo_.configured &&
         (networkInfo_.enabled || !networkInfo_.lowStorage);
}

void Ui::updateNetwork(const TouchFrame& frame) {
  // A disabled toggle never arms; networkCanToggle() is checked again on
  // release because the link state can change while the finger is down.
  const int count = networkCanToggle() ? 1 : 0;
  const int fired =
      press_.update(frame, &ui_layout::kNetworkToggleButton, count, dirty_);
  if (fired == 0 && networkCanToggle()) {
    pushRequest(UiRequestKind::NetworkToggle);
  }
}

void Ui::drawNetwork(uint16_t* fb, int fbWidth, const Rect& clip) {
  const NetInfo& info = networkInfo_;
  char buffer[48];

  const char* status = "Wi-Fi: off";
  uint16_t statusColor = kTextDim;
  if (!info.configured) {
    status = "Wi-Fi: not configured";
    statusColor = kDanger;
  } else {
    switch (info.state) {
      case NetState::Disabled:
        status = "Wi-Fi: off";
        break;
      case NetState::Offline:
        status = info.lowStorage ? "Wi-Fi: paused (low storage)"
                                 : "Wi-Fi: offline";
        statusColor = kTextDim;
        break;
      case NetState::Connecting:
        status = "Wi-Fi: connecting";
        statusColor = kText;
        break;
      case NetState::Connected:
        status = "Wi-Fi: connected";
        statusColor = kAccent;
        break;
      case NetState::OtaActive:
        status = "Wi-Fi: OTA active";
        statusColor = kAccent;
        break;
    }
  }
  gfx::drawText(fb, fbWidth, clip, {20, 84}, status, statusColor, 2);

  gfx::drawText(fb, fbWidth, clip, {20, 112},
                info.configured ? "Credentials: configured"
                                : "Credentials: missing",
                info.configured ? kText : kDanger, 2);

  if (info.hasIp()) {
    std::snprintf(buffer, sizeof(buffer), "IP: %u.%u.%u.%u",
                  static_cast<unsigned>(info.ip[0]),
                  static_cast<unsigned>(info.ip[1]),
                  static_cast<unsigned>(info.ip[2]),
                  static_cast<unsigned>(info.ip[3]));
  } else {
    std::snprintf(buffer, sizeof(buffer), "IP: --");
  }
  gfx::drawText(fb, fbWidth, clip, {20, 140}, buffer,
                info.hasIp() ? kText : kTextDim, 2);

  std::snprintf(buffer, sizeof(buffer), "Host: %s:%u", config::kOtaHostname,
                static_cast<unsigned>(config::kOtaPort));
  gfx::drawText(fb, fbWidth, clip, {20, 168}, buffer, kText, 2);

  if (info.state == NetState::Connected ||
      info.state == NetState::OtaActive) {
    std::snprintf(buffer, sizeof(buffer), "Signal: %ld dBm",
                  static_cast<long>(info.rssi));
    gfx::drawText(fb, fbWidth, clip, {20, 196}, buffer, kText, 2);
  } else {
    gfx::drawText(fb, fbWidth, clip, {20, 196}, "Signal: --", kTextDim, 2);
  }

  const char* server = "OTA server: off";
  if (info.server) {
    server = "OTA server: listening";
  } else if (info.lowStorage) {
    server = "OTA server: paused";
  }
  gfx::drawText(fb, fbWidth, clip, {20, 224}, server,
                info.server ? kAccent : kTextDim, 2);

  const bool storageKnown = storageStats_.totalBytes != 0;
  const bool headroom = storageKnown && storageStats_.otaHeadroom();
  gfx::drawText(fb, fbWidth, clip, {20, 252},
                storageKnown
                    ? (headroom ? "OTA reserve: OK" : "OTA reserve: LOW")
                    : "OTA reserve: unknown",
                headroom ? kAccent : kDanger, 2);

  if (info.error != OtaError::None) {
    const char* error = "OTA error";
    switch (info.error) {
      case OtaError::Auth:
        error = "Last OTA: auth failed";
        break;
      case OtaError::Begin:
        error = "Last OTA: begin failed";
        break;
      case OtaError::Connect:
        error = "Last OTA: connect failed";
        break;
      case OtaError::Receive:
        error = "Last OTA: receive failed";
        break;
      case OtaError::End:
        error = "Last OTA: end failed";
        break;
      default:
        break;
    }
    gfx::drawText(fb, fbWidth, clip, {20, 284}, error, kDanger, 2);
  }

  if (info.web && info.hasIp()) {
    gfx::drawText(fb, fbWidth, clip, {20, 316}, "Drawings in a browser:", kTextDim, 2);
    std::snprintf(buffer, sizeof(buffer), "http://%u.%u.%u.%u",
                  static_cast<unsigned>(info.ip[0]), static_cast<unsigned>(info.ip[1]),
                  static_cast<unsigned>(info.ip[2]), static_cast<unsigned>(info.ip[3]));
    gfx::drawText(fb, fbWidth, clip, {20, 344}, buffer, kAccent, 2);
  }

  const bool canToggle = networkCanToggle();
  const bool pressed = press_.isPressed(0) && canToggle;
  drawButtonFrame(fb, fbWidth, clip, ui_layout::kNetworkToggleButton, pressed,
                  false, !canToggle);

  char label[32];
  if (!info.configured) {
    std::snprintf(label, sizeof(label), "Wi-Fi not configured");
  } else if (!info.enabled) {
    std::snprintf(label, sizeof(label), "Enable Wi-Fi & OTA");
  } else {
    std::snprintf(label, sizeof(label), "Disable Wi-Fi & OTA");
  }
  drawTextCentered(fb, fbWidth, clip, ui_layout::kNetworkToggleButton, label,
                   canToggle ? kText : kDisabled, 2);
}

}  // namespace paint
