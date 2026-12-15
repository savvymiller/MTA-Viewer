#include "config/settings.h"

#include <Preferences.h>
#include <string.h>

#include "config/station_db.h"

namespace config {

namespace {
Preferences g_prefs;
Config g_current;  // zero-initialized to Config{}'s field defaults
bool g_started = false;
}  // namespace

void beginSettings() {
  g_prefs.begin("subway-cfg", /*readOnly=*/false);
  Config loaded;
  size_t n = g_prefs.getBytes("config", &loaded, sizeof(Config));
  if (n == sizeof(Config)) {
    g_current = loaded;
  }
  // else: nothing saved yet (or a size mismatch from an older firmware
  // version's struct layout) - keep the Config{} defaults.
  g_started = true;
}

const Config& currentConfig() { return g_current; }

bool applyConfig(const Config& candidate, char* errorsOut, size_t errorsOutSize) {
  if (!validateConfig(candidate, stations::lookupRoutes, errorsOut, errorsOutSize)) {
    return false;
  }

  if (g_started && memcmp(&candidate, &g_current, sizeof(Config)) == 0) {
    return true;  // identical to what's already saved - skip the NVS write
  }

  g_current = candidate;
  g_prefs.putBytes("config", &g_current, sizeof(Config));
  return true;
}

}  // namespace config
