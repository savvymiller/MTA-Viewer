// Glue: Preferences/NVS-backed persistence for config::Config, wrapping the
// pure validateConfig() from settings_validation.h. Arduino/ESP32-specific
// (Preferences) - never compiled into [env:native].
#pragma once

#include "config/settings_validation.h"

namespace config {

// Opens the NVS namespace and loads any previously-saved config (falling
// back to Config{} defaults if nothing is saved yet, e.g. first boot).
void beginSettings();

const Config& currentConfig();

// Validates `candidate` against the real on-device station DB
// (stations::lookupRoutes). On success, persists to NVS - but ONLY if
// `candidate` actually differs from the currently-saved config (the
// "don't write persistent settings continuously when values have not
// changed" firmware requirement) - and updates currentConfig(). Returns true
// on success; on validation failure, writes to errorsOut/errorsOutSize (same
// contract as validateConfig()) and leaves the saved config untouched.
bool applyConfig(const Config& candidate, char* errorsOut, size_t errorsOutSize);

}  // namespace config
