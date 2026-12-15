// Glue: Wi-Fi station connection with saved credentials, first-time AP-mode
// setup, auto-reconnect, mDNS, and NTP sync. Arduino/ESP32-specific - never
// compiled into [env:native].
#pragma once

namespace net {

enum class WifiState {
  kConnecting,
  kConnected,
  kApSetupMode,
};

// Loads saved Wi-Fi credentials from NVS and starts connecting. If none are
// saved (first boot) or the saved credentials fail to connect within a
// timeout, starts a temporary access point ("SubwayDisplay-Setup", open,
// 192.168.4.1) serving a minimal credential-entry page - see
// net/webserver.cpp's handling of kApSetupMode.
void begin();

// Call every loop() iteration: drives the connecting/AP timeout state
// machine and reconnects automatically if an established STA connection
// drops.
void poll();

WifiState state();
bool isConnected();

// Saves new STA credentials to NVS and switches from AP setup mode back to
// attempting an STA connection. Returns immediately; connection result is
// reflected by state()/isConnected() shortly after, polled by poll().
void saveCredentialsAndConnect(const char* ssid, const char* password);

// Starts mDNS ("subway.local") and syncs the system clock via NTP. Called
// once STA connection succeeds.
void startMdnsAndNtp();

}  // namespace net
