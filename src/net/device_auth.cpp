#include "net/device_auth.h"

#include <Preferences.h>
#include <esp_mac.h>

#include <stdio.h>

namespace net {

namespace {
Preferences g_authPrefs;
char g_password[24] = "";
}  // namespace

void beginDeviceAuth() {
  g_authPrefs.begin("subway-auth", /*readOnly=*/false);
  String saved = g_authPrefs.getString("password", "");
  if (saved.isEmpty()) {
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    char generated[24];
    snprintf(generated, sizeof(generated), "subway-%02x%02x%02x", mac[3], mac[4], mac[5]);
    g_authPrefs.putString("password", generated);
    saved = generated;
  }
  strncpy(g_password, saved.c_str(), sizeof(g_password) - 1);
  g_password[sizeof(g_password) - 1] = '\0';

  Serial.println("==================================================");
  Serial.printf("Device admin password: %s\n", g_password);
  Serial.println("Required for the config website's Save/Restart actions.");
  Serial.println("==================================================");
}

const char* devicePassword() { return g_password; }

}  // namespace net
