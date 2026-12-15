// Glue: local HTTP Basic Auth for configuration-changing endpoints
// (POST /api/config, POST /api/restart). The device is never exposed to the
// internet (LAN-only, no port forwarding instructions given anywhere in
// docs/), but the local network itself isn't assumed trusted either.
#pragma once

namespace net {

constexpr const char* DEVICE_AUTH_USER = "admin";

// Loads (or generates, on first boot) the admin password from NVS and logs
// it once via Serial so the user can read it during initial setup - there's
// no display-based input method for entering/discovering it otherwise.
// Default password is device-specific (derived from the chip's MAC), not a
// shared hardcoded constant.
void beginDeviceAuth();

const char* devicePassword();

}  // namespace net
