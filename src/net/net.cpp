#include "net/net.h"

#include <Arduino.h>
#include <ArduinoOTA.h>
#include <WiFi.h>
#include <lwip/apps/sntp.h>
#include <lwip/netif.h>
#include <lwip_wrap.h>
#include <pico/cyw43_arch.h>

#include <cstring>
#include <ctime>

#include "config.h"
#include "storage/storage.h"

// Defined by the arduino-pico CYW43 glue: the lwIP netif bound to a CYW43
// interface, or nullptr while that interface is not running.
extern struct netif* __getCYW43NetifByItf(int itf);

namespace paint {
namespace {

// At the edge of the router's range the WPA2 handshake can stall and be
// retried by the driver (~5 s each), and some routers ignore the first
// DISCOVERs after association. Connecting is non-blocking, so allow for both
// before tearing the attempt down.
constexpr uint32_t kConnectTimeoutMs = 30'000;
constexpr uint32_t kRetryIntervalMs = 30'000;
constexpr uint32_t kDetailsIntervalMs = 1'000;

// arduino-pico's CYW43 begin() returns as soon as the join has *started*
// and immediately starts DHCP with the netif link flagged up. The DISCOVERs
// sent before the WPA handshake completes are lost, and lwIP backs off
// (retries at ~2, 6, 14, 30 s), so a slow join could miss the connect
// timeout every time. Marking the link down here makes the driver's own
// "keyed" event (cyw43_cb_tcpip_set_link_up -> netif_set_link_up) restart
// DHCP with a fresh DISCOVER the moment the link can carry traffic.
void holdDhcpUntilLinkUp() {
  netif* sta = __getCYW43NetifByItf(CYW43_ITF_STA);
  if (sta == nullptr) {
    return;
  }
  uint8_t bssid[6] = {};
  cyw43_wifi_get_bssid(&cyw43_state, bssid);
  if (bssid[0] | bssid[1] | bssid[2] | bssid[3] | bssid[4] | bssid[5]) {
    return;  // already associated; the link-up event has been delivered
  }
  LWIPMutex lock;
  netif_set_link_down(sta);
}

// Sets the clock so LittleFS can stamp saved drawings with a real time (shown
// in the web gallery). lwIP resolves the names itself (SNTP_SERVER_DNS), so
// unlike NTP.begin(name) nothing blocks on DNS. SNTP then re-syncs hourly.
// arduino-pico's netif status callback already calls sntp_init() whenever
// the address changes, but with no servers set, so it never syncs on its
// own: always set the servers and restart it here.
void startTimeSync() {
  LWIPMutex lock;
  sntp_stop();
  sntp_setoperatingmode(SNTP_OPMODE_POLL);
  sntp_setservername(0, "pool.ntp.org");
  sntp_setservername(1, "time.google.com");
  sntp_init();
}

void stopTimeSync() {
  LWIPMutex lock;
  if (sntp_enabled()) {
    sntp_stop();
  }
}

const char* joinFailureReason() {
  switch (cyw43_wifi_link_status(&cyw43_state, CYW43_ITF_STA)) {
    case CYW43_LINK_NONET:
      return "network not found";
    case CYW43_LINK_BADAUTH:
      return "authentication failed (check password)";
    case CYW43_LINK_FAIL:
      return "join failed";
    case CYW43_LINK_JOIN:
      return "joined but no DHCP lease, or handshake still in progress";
    default:
      return "link down";
  }
}

bool isStaticIpConfigured() {
  return config::kStaticIp && config::kStaticIp[0] != '\0' &&
         std::strcmp(config::kStaticIp, "0.0.0.0") != 0;
}

void applyStaticIp() {
  if (!isStaticIpConfigured()) {
    return;
  }

  IPAddress local;
  IPAddress gateway;
  IPAddress subnet;
  if (!local.fromString(config::kStaticIp) ||
      !gateway.fromString(config::kGateway) ||
      !subnet.fromString(config::kSubnet)) {
    Serial.println("[net] invalid static IP configuration; using DHCP");
    return;
  }

  // The Arduino WiFi API wants (local, dns, gateway, subnet); using the
  // gateway as DNS is adequate for OTA (no hostname resolution is required).
  WiFi.config(local, gateway, gateway, subnet);
  Serial.printf("[net] static IP %s\n", config::kStaticIp);
}

OtaError mapOtaError(ota_error_t error) {
  switch (error) {
    case OTA_AUTH_ERROR:
      return OtaError::Auth;
    case OTA_BEGIN_ERROR:
      return OtaError::Begin;
    case OTA_CONNECT_ERROR:
      return OtaError::Connect;
    case OTA_RECEIVE_ERROR:
      return OtaError::Receive;
    case OTA_END_ERROR:
      return OtaError::End;
    default:
      return OtaError::End;
  }
}

}  // namespace

void Net::setCallbacks(void* context, StartCallback start,
                       ProgressCallback progress, EndCallback end,
                       ErrorCallback error) {
  context_ = context;
  start_ = start;
  progressCallback_ = progress;
  end_ = end;
  errorCallback_ = error;
}

void Net::begin(bool enabled, size_t freeBytes) {
  enabled_ = enabled;
  freeBytes_ = freeBytes;
  lowStorage_ = freeBytes < kOtaHeadroomBytes;
  configured_ = config::kWifiSsid && config::kWifiSsid[0] != '\0';
  error_ = OtaError::None;
  progress_ = 0;
  server_ = false;

  if (!configured_) {
    state_ = NetState::Disabled;
    Serial.println("[net] Wi-Fi not configured; offline mode");
    return;
  }
  if (!enabled_) {
    state_ = NetState::Disabled;
    Serial.println("[net] Wi-Fi & OTA disabled");
    return;
  }
  if (freeBytes_ < kOtaHeadroomBytes) {
    state_ = NetState::Offline;
    lowStorage_ = true;
    nextAttempt_ = millis() + kRetryIntervalMs;
    Serial.println("[net] OTA reserve low; Wi-Fi connection deferred");
    return;
  }

  startConnection(millis());
}

void Net::setEnabled(bool enabled, size_t freeBytes) {
  freeBytes_ = freeBytes;
  lowStorage_ = freeBytes < kOtaHeadroomBytes;

  if (!enabled) {
    enabled_ = false;
    stopServer();
    gallery_.stop();
    stopTimeSync();
    if (state_ != NetState::Disabled) {
      WiFi.disconnect();
      WiFi.mode(WIFI_OFF);
    }
    state_ = NetState::Disabled;
    error_ = OtaError::None;
    progress_ = 0;
    ip_[0] = ip_[1] = ip_[2] = ip_[3] = 0;
    rssi_ = 0;
    Serial.println("[net] Wi-Fi & OTA disabled");
    return;
  }

  enabled_ = true;
  if (!configured_) {
    state_ = NetState::Disabled;
    return;
  }
  if (lowStorage_) {
    state_ = NetState::Offline;
    nextAttempt_ = millis() + kRetryIntervalMs;
    Serial.println("[net] OTA reserve low; enable deferred");
    return;
  }

  error_ = OtaError::None;
  startConnection(millis());
}

void Net::registerCallbacks() {
  if (callbacksRegistered_) {
    return;
  }
  callbacksRegistered_ = true;

  ArduinoOTA.onStart([this]() {
    state_ = NetState::OtaActive;
    error_ = OtaError::None;
    progress_ = 0;
    lowStorage_ = false;
    if (start_) {
      start_(context_);
    }
  });

  ArduinoOTA.onProgress([this](unsigned int written, unsigned int total) {
    progress_ = total == 0
                    ? 0
                    : static_cast<uint8_t>(
                          (static_cast<uint64_t>(written) * 100u) / total);
    if (progressCallback_) {
      progressCallback_(context_, progress_);
    }
  });

  ArduinoOTA.onEnd([this]() {
    progress_ = 100;
    if (end_) {
      end_(context_);
    }
  });

  ArduinoOTA.onError([this](ota_error_t error) {
    const OtaError mapped = mapOtaError(error);
    if (error_ == OtaError::None) {
      error_ = mapped;
    }
    state_ = NetState::Connected;
    progress_ = 0;
    if (errorCallback_) {
      errorCallback_(context_, mapped);
    }
  });
}

void Net::startConnection(uint32_t nowMs) {
  if (!enabled_ || !configured_) {
    state_ = NetState::Disabled;
    return;
  }
  if (freeBytes_ < kOtaHeadroomBytes) {
    state_ = NetState::Offline;
    lowStorage_ = true;
    nextAttempt_ = nowMs + kRetryIntervalMs;
    return;
  }

  WiFi.mode(WIFI_STA);
  WiFi.setHostname(config::kOtaHostname);
  applyStaticIp();

  Serial.printf("[net] connecting to \"%s\"\n", config::kWifiSsid);
  WiFi.beginNoBlock(config::kWifiSsid, config::kWifiPassword);
  holdDhcpUntilLinkUp();

  state_ = NetState::Connecting;
  connectStarted_ = nowMs;
  nextAttempt_ = 0;
  error_ = OtaError::None;
  progress_ = 0;
  lowStorage_ = false;
}

void Net::startServer() {
  if (server_) {
    return;
  }

  registerCallbacks();
  ArduinoOTA.setHostname(config::kOtaHostname);
  ArduinoOTA.setPort(config::kOtaPort);
  if (config::kOtaPassword && config::kOtaPassword[0] != '\0') {
    ArduinoOTA.setPassword(config::kOtaPassword);
  } else {
    Serial.println("[ota] warning: PAINT_OTA_PASSWORD is empty");
  }
  ArduinoOTA.setRebootOnSuccess(true);
  ArduinoOTA.begin();
  server_ = true;

  Serial.printf("[ota] listening on %s.local:%u\n", config::kOtaHostname,
                static_cast<unsigned>(config::kOtaPort));
}

void Net::stopServer() {
  if (!server_) {
    return;
  }
  ArduinoOTA.end();
  server_ = false;
  Serial.println("[ota] server stopped");
}

void Net::handleDisconnect(uint32_t nowMs) {
  stopServer();
  gallery_.stop();
  state_ = NetState::Offline;
  nextAttempt_ = nowMs + kRetryIntervalMs;
  ip_[0] = ip_[1] = ip_[2] = ip_[3] = 0;
  rssi_ = 0;
  progress_ = 0;
  Serial.printf("[net] disconnected; retry in %lu s\n",
                static_cast<unsigned long>(kRetryIntervalMs / 1000));
}

void Net::updateDetails(uint32_t nowMs) {
  if (static_cast<int32_t>(nowMs - nextDetails_) < 0) {
    return;
  }
  nextDetails_ = nowMs + kDetailsIntervalMs;

  if (WiFi.status() != WL_CONNECTED) {
    return;
  }

  const IPAddress ip = WiFi.localIP();
  for (int i = 0; i < 4; ++i) {
    ip_[i] = ip[i];
  }
  rssi_ = WiFi.RSSI();

  if (!clockLogged_) {
    const time_t now = time(nullptr);
    if (now >= config::kMinValidUnixTime) {
      clockLogged_ = true;
      tm utc = {};
      gmtime_r(&now, &utc);
      Serial.printf("[net] clock set by SNTP: %04d-%02d-%02d %02d:%02d:%02d UTC\n",
                    utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday, utc.tm_hour,
                    utc.tm_min, utc.tm_sec);
    }
  }
}

void Net::loop(uint32_t nowMs, size_t freeBytes) {
  freeBytes_ = freeBytes;
  lowStorage_ = freeBytes_ < kOtaHeadroomBytes;

  if (!enabled_ || !configured_) {
    state_ = NetState::Disabled;
    return;
  }

  switch (state_) {
    case NetState::Disabled:
      if (freeBytes_ >= kOtaHeadroomBytes) {
        startConnection(nowMs);
      } else {
        state_ = NetState::Offline;
        nextAttempt_ = nowMs + kRetryIntervalMs;
      }
      break;

    case NetState::Offline:
      if (!lowStorage_ &&
          static_cast<int32_t>(nowMs - nextAttempt_) >= 0) {
        startConnection(nowMs);
      }
      break;

    case NetState::Connecting:
      if (WiFi.status() == WL_CONNECTED) {
        state_ = NetState::Connected;
        error_ = OtaError::None;
        nextDetails_ = 0;
        startTimeSync();
        updateDetails(nowMs);
        Serial.printf("[net] connected to \"%s\" in %lu ms\n",
                      config::kWifiSsid,
                      static_cast<unsigned long>(nowMs - connectStarted_));
      } else if (nowMs - connectStarted_ >= kConnectTimeoutMs) {
        Serial.printf("[net] connect timeout (%s); retry in %lu s\n",
                      joinFailureReason(),
                      static_cast<unsigned long>(kRetryIntervalMs / 1000));
        WiFi.disconnect();
        state_ = NetState::Offline;
        nextAttempt_ = nowMs + kRetryIntervalMs;
      }
      break;

    case NetState::Connected:
      if (WiFi.status() != WL_CONNECTED) {
        handleDisconnect(nowMs);
        break;
      }
      updateDetails(nowMs);
      // The gallery is read-only, so it keeps running when storage is low:
      // downloading drawings is how you make room again.
      gallery_.start();
      gallery_.handle(nowMs);
      if (lowStorage_) {
        stopServer();
        break;
      }
      if (!server_) {
        startServer();
      }
      // ArduinoOTA handles MDNS and, when a transfer has been negotiated,
      // runs the blocking receive loop. Its callbacks paint progress directly.
      if (server_) {
        ArduinoOTA.handle();
      }
      break;

    case NetState::OtaActive:
      // Normally the transfer runs inside ArduinoOTA.handle() and the state is
      // back to Connected before control returns. Keep servicing the server if
      // a callback left us here.
      if (server_) {
        ArduinoOTA.handle();
      }
      break;
  }

  if (state_ == NetState::Connected) {
    updateDetails(nowMs);
  }
}

NetInfo Net::info() const {
  NetInfo result;
  result.state = state_;
  result.enabled = enabled_;
  result.configured = configured_;
  result.server = server_;
  result.web = gallery_.running();
  result.lowStorage = lowStorage_ || freeBytes_ < kOtaHeadroomBytes;
  std::memcpy(result.ip, ip_, sizeof(result.ip));
  result.rssi = rssi_;
  result.progress = progress_;
  result.error = error_;
  return result;
}

}  // namespace paint