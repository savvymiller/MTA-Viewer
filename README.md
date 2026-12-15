# NYC Subway Arrival Display

A standalone, Wi-Fi-enabled NYC subway arrival sign for a Waveshare ESP32-S3-RGB-Matrix
controller + 64×32 P2.5 HUB75 RGB LED matrix, with real-time MTA GTFS-Realtime data and a
self-hosted configuration website. Developed, simulated, and tested on a Mac ahead of
physical hardware arrival; see `docs/HARDWARE_CHECKLIST.md` for what's still untested.

## Status

| Phase | Description | Status |
|---|---|---|
| 1 | Browser LED matrix simulator | Done |
| 2 | MTA GTFS-Realtime integration (Python) | Not started |
| 3 | Local REST API / dev server | Not started |
| 4 | Configuration website | Not started |
| 5 | Firmware skeleton (PlatformIO) | Not started |
| 6 | Firmware integration | Not started |
| 7 | Docs + hardware checklist | Not started |

## Hardware

- Waveshare ESP32-S3-RGB-Matrix (ESP32-S3-N32R16: 32MB flash, 16MB PSRAM, both octal/OPI)
- Waveshare 64×32 P2.5 HUB75 RGB LED matrix (160×80mm)
- 5V power supply

HUB75 GPIO pin mapping, confirmed directly from the manufacturer's bundled example library
source (not docs prose, which omits it) — see `include/pin_map.h` once Phase 5 lands, and
`docs/WIRING.md` for the full table and rationale.

## Repository Layout

See `docs/ARCHITECTURE.md` for the full rationale behind this structure.

```
data/            Static web assets served by both the simulator and the device (LittleFS image)
design/          Hand-authored source-of-truth for the pixel font and display layouts
scripts/         Code generators and data-prep tooling (Python)
simulator/       Local dev server (Phase 3+)
proto/           GTFS-Realtime + NYCT protobuf schemas (Phase 2+)
src/, include/   Firmware source (Phase 5+)
tests/           JS, Python, and native C++ test suites
docs/            Wiring, flashing, API, and architecture documentation
```

## Running the Phase 1 Simulator

```sh
cd data
python3 -m http.server 8765
# open http://localhost:8765/index.html
```

Select "Simulated" to see built-in demo data, or "Live" once `simulator/sim_server.py`
exists (Phase 3) to proxy real MTA arrivals.

## Running Tests

```sh
node --test tests/js/**/*.test.js   # or: npm test
```

Python and native C++ test commands will be added here as Phases 2 and 5 land.

## Development Tooling

- Python 3.11+
- PlatformIO Core (`pip install --user platformio`) — added to `PATH` via `~/.zshrc`
- Node.js 18+ (used only for `node --test`, zero npm dependencies)
