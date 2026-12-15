# Hardware Bring-Up Checklist

Everything in this repository has been developed and tested without physical hardware -
simulated in the browser (Phase 1-4) or compiled/unit-tested on the Mac (Phase 5-6). Nothing
below has been verified on real hardware yet. Work through this list in order once the
board and panel arrive; each section assumes the previous one passed.

## 1. Power and Boot

- [ ] Board powers on via USB-C with no visible damage/smoke/smell.
- [ ] `pio device monitor` shows boot log output at 115200 baud.
- [ ] Boot log reports PSRAM detected (`ESP.getPsramSize()` > 0 - add a one-line log if not
      already present by this point) - confirms the ESP32-S3-N32R16 octal PSRAM wiring and
      `memory_type: qio_opi` board config are correct.
- [ ] Boot log reports the generated admin password (see `docs/FLASHING.md`).
- [ ] No boot loop / repeated resets (would indicate a brownout from insufficient power
      supply current, or a DMA allocation failure in `Hub75Driver::begin()`).

## 2. Panel Rendering (`docs/WIRING.md` pin mapping + FM6126A driver assumption)

- [ ] Panel lights up at all (confirms HUB75 connector wiring and GPIO mapping).
- [ ] Colors are correct (red renders red, not green/blue) - a wrong color would indicate a
      swapped R/G/B pin or chain-order issue.
- [ ] No visible flicker, tearing, or ghosting at the default brightness.
- [ ] No visible flicker/garbled pixels specifically - this is the FM6126A-specific
      "shift register not pre-initialized" symptom if the driver assumption in
      `include/pin_map.h` turns out to be wrong for the actual panel shipped.
- [ ] Text renders right-side-up and left-to-right (confirms panel orientation /
      chain-order assumptions in `PANEL_WIDTH`/`PANEL_HEIGHT`/`PANEL_CHAIN_LENGTH`).
- [ ] Brightness slider in the config website visibly dims/brightens the real panel.
- [ ] The physical panel's visual appearance (pixel pitch, color temperature) roughly
      matches what the browser simulator implied - sanity check only, not a hard pass/fail.

## 3. Wi-Fi and Networking

- [ ] First-boot AP setup mode (`SubwayDisplay-Setup`) is joinable from a phone/laptop.
- [ ] Submitting real Wi-Fi credentials via the setup page successfully connects.
- [ ] Device is reachable afterward at `http://subway.local` (mDNS) from the same network.
- [ ] Device is reachable via its raw IP (check your router's client list) as a fallback if
      mDNS resolution doesn't work from your particular client OS.
- [ ] Config website loads fully (HTML/CSS/JS/station search) - confirms the LittleFS image
      flashed correctly and `board_build.filesystem = littlefs` was the right setting.
- [ ] Saving a configuration via the website persists across a manual power cycle (confirms
      NVS/Preferences write-through).
- [ ] Device automatically reconnects to Wi-Fi after a router reboot/temporary outage,
      without needing a manual power cycle.
- [ ] HTTPS fetch to the real MTA feed succeeds (check `last_mta_update` in `GET
      /api/status`) - confirms the embedded root CA (`include/net/mta_root_ca.h`) is still
      valid and the feed endpoint hasn't moved.

## 4. Live Data on Real Glass

- [ ] Configure a real station via the website; live arrivals appear on the physical panel
      within one network-task poll interval (~15s).
- [ ] Countdown numbers visibly tick down in roughly real time across multiple refreshes.
- [ ] Switching configured stations/routes/direction changes what's displayed.
- [ ] Station rotation (multiple configured stations) actually rotates at the configured
      interval.
- [ ] Each of the three display modes (Arrival Board, Single Train, Clock) renders
      correctly on real hardware, not just in the simulator.
- [ ] Disconnecting Wi-Fi (or blocking the MTA feed) makes the panel show the "LIVE DATA /
      UNAVAILABLE" status screen, not stale or blank data.
- [ ] Nighttime dimming actually changes the physical brightness at the configured hours
      (can be tested by temporarily setting a near-future start hour).

## 5. Timing / Clock

- [ ] Clock mode shows the correct current Eastern Time.
- [ ] NTP sync succeeds on boot (check boot log / `GET /api/status` uptime makes sense).
- [ ] Time stays correct across a DST boundary if hardware happens to be running across
      one - otherwise, this can only be checked by manually inspecting
      `net::wifi_manager`'s `EST5EDT,M3.2.0,M11.1.0` TZ string logic, not physically tested.

## 6. Longevity (run for at least a few hours, ideally overnight)

- [ ] No memory leak - `GET /api/status` uptime keeps climbing without a crash/reboot.
- [ ] No visible panel degradation (stuck pixels, color drift) from sustained operation.
- [ ] Restart button (config website) actually reboots the device and it comes back up
      correctly, rejoining Wi-Fi and resuming the previous configuration.

## Known Limitations to Keep in Mind While Testing

- NYCT extension fields (train_id, assignment status) are not decoded on-device (see
  `docs/ARCHITECTURE.md`, Phase 6) - don't expect to see them in any on-device debug output.
- The AP setup page has no captive-portal DNS redirect - the user must manually navigate to
  `192.168.4.1`.
- Safe brightness is capped at 220/255 in firmware (`src/display/hub75_driver.cpp`) even if
  a higher value is somehow requested - this is intentional, not a bug.
