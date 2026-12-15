#include "net/wifi_manager.h"

#include <ESPmDNS.h>
#include <Preferences.h>
#include <WiFi.h>
#include <time.h>

namespace net {

namespace {

constexpr const char* kApSsid = "SubwayDisplay-Setup";
constexpr uint32_t kStaConnectTimeoutMs = 15000;
constexpr uint32_t kReconnectCheckIntervalMs = 5000;

// Eastern Time, handled via POSIX TZ string (not a fixed UTC offset) so DST
// transitions are automatic rather than a seasonal firmware update.
constexpr const char* kTimezone = "EST5EDT,M3.2.0,M11.1.0";
constexpr const char* kNtpServer1 = "pool.ntp.org";
constexpr const char* kNtpServer2 = "time.nist.gov";

Preferences g_wifiPrefs;
WifiState g_state = WifiState::kConnecting;
uint32_t g_staAttemptStartMs = 0;
uint32_t g_lastReconnectCheckMs = 0;

void startStaConnection(const String& ssid, const String& password) {
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid.c_str(), password.c_str());
  g_staAttemptStartMs = millis();
  g_state = WifiState::kConnecting;
}

void startApSetupMode() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(kApSsid);  // open network - setup-only, see docs/WIRING.md for physical access assumptions
  g_state = WifiState::kApSetupMode;
}

}  // namespace

void begin() {
  g_wifiPrefs.begin("subway-wifi", /*readOnly=*/false);
  String ssid = g_wifiPrefs.getString("ssid", "");
  String password = g_wifiPrefs.getString("password", "");

  if (ssid.isEmpty()) {
    startApSetupMode();
    return;
  }
  startStaConnection(ssid, password);
}

void poll() {
  if (g_state == WifiState::kConnecting) {
    if (WiFi.status() == WL_CONNECTED) {
      g_state = WifiState::kConnected;
      startMdnsAndNtp();
      return;
    }
    if (millis() - g_staAttemptStartMs > kStaConnectTimeoutMs) {
      startApSetupMode();
    }
    return;
  }

  if (g_state == WifiState::kConnected) {
    if (millis() - g_lastReconnectCheckMs < kReconnectCheckIntervalMs) return;
    g_lastReconnectCheckMs = millis();
    if (WiFi.status() != WL_CONNECTED) {
      // Auto-reconnect: WiFi.begin() again with the saved credentials rather
      // than dropping into AP mode - a saved network that previously worked
      // is far more likely to be a transient outage than wrong credentials.
      WiFi.reconnect();
    }
  }
  // kApSetupMode: nothing to poll - waiting on saveCredentialsAndConnect()
  // via the setup web page.
}

WifiState state() { return g_state; }

bool isConnected() { return g_state == WifiState::kConnected; }

void saveCredentialsAndConnect(const char* ssid, const char* password) {
  g_wifiPrefs.putString("ssid", ssid);
  g_wifiPrefs.putString("password", password);
  startStaConnection(ssid, password);
}

void startMdnsAndNtp() {
  MDNS.begin("subway");  // -> http://subway.local
  configTzTime(kTimezone, kNtpServer1, kNtpServer2);
}

}  // namespace net
