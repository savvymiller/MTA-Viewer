# NYC Subway Arrival Display

A standalone, Wi-Fi-enabled NYC subway arrival sign for a Waveshare ESP32-S3-RGB-Matrix
controller + 64×32 P2.5 HUB75 RGB LED matrix, with real-time MTA GTFS-Realtime data and a
self-hosted configuration website. Developed, simulated, and tested entirely on a Mac ahead
of physical hardware arrival - **nothing in this repo has been verified on real hardware
yet**. See `docs/HARDWARE_CHECKLIST.md` for the checklist to run through once it arrives.

## Status

All seven phases of the original project plan are complete and automatically tested, short
of physical hardware verification:

| Phase | Description | Status |
|---|---|---|
| 1 | Browser LED matrix simulator | Done |
| 2 | MTA GTFS-Realtime integration (Python) | Done |
| 3 | Local REST API / dev server | Done |
| 4 | Configuration website | Done |
| 5 | Firmware skeleton (PlatformIO, both environments compiling) | Done |
| 6 | Firmware integration (GTFS, network, config, webserver) | Done |
| 7 | Docs + hardware checklist | Done |

## Hardware

- Waveshare ESP32-S3-RGB-Matrix (ESP32-S3-N32R16: 32MB flash, 16MB PSRAM, both octal/OPI)
- Waveshare 64×32 P2.5 HUB75 RGB LED matrix (160×80mm)
- 5V power supply

See `docs/WIRING.md` for the GPIO pin table (confirmed from the manufacturer's bundled
library source, not docs prose) and `docs/FLASHING.md` for build/upload instructions.

## Repository Layout

See `docs/ARCHITECTURE.md` for the rationale behind every non-obvious choice below.

```
data/            Static web assets served by both the simulator and the device (LittleFS image)
design/          Hand-authored source-of-truth for the pixel font and display layouts
scripts/         Code generators and data-prep tooling (Python + shell)
simulator/       Local dev server + GTFS client/arrivals logic (Python)
proto/           Vendored GTFS-Realtime + NYCT protobuf schemas and Nanopb .options
lib/             Vendored third-party libraries (HUB75 driver, doctest) + generated Nanopb C code
boards/          Custom PlatformIO board definition (32MB flash / 16MB octal PSRAM)
src/, include/   Firmware source: pure-logic modules (host-testable) + ESP32 glue
tests/           JS, Python, and native C++ test suites
docs/            Wiring, flashing, API, architecture, and hardware-checklist documentation
```

## Quick Start

```sh
# Phase 1-4: browser simulator + config site, backed by the local dev server
pip install --user -r requirements-dev.txt
scripts/gen_proto_python.sh          # compile proto/*.proto -> simulator/_pb/ (gitignored)
python3 scripts/gen_stations.py      # data/stations.json (downloads static GTFS + complexes dataset)
python3 simulator/sim_server.py --port 8765
# open http://localhost:8765/ - search for a station, select routes, Save, then toggle "Live"
```

No API key is required for the MTA subway GTFS-Realtime feeds (see
`simulator/gtfs_feeds.py` for the endpoint list and route-to-feed mapping, or
`docs/API.md` for the full local REST API contract).

```sh
# Phase 5-6: firmware (compiles and unit-tests without hardware)
pip install --user platformio
export PATH="$HOME/Library/Python/3.11/bin:$PATH"   # or wherever pip --user installs scripts

pio run -e esp32-s3             # must compile cleanly
pio run -e esp32-s3 -t buildfs  # builds the LittleFS image from data/
scripts/run_native_tests.sh     # host-native unit tests for the pure-logic + GTFS decode modules
```

See `docs/FLASHING.md` for actual upload instructions once hardware is available.

## Running All Tests

```sh
node --test tests/js/**/*.test.js   # or: npm test
python3 -m pytest tests/python/
scripts/run_native_tests.sh
scripts/check_no_arduino_includes.sh   # lint: pure-logic modules must stay host-compilable
```

## Regenerating Derived Files

These are committed to the repo but regenerated from their sources when those sources change:

```sh
python3 scripts/gen_display_assets.py   # design/*.json -> data/font.js, include/font_data.h, data/layouts.json
python3 scripts/gen_stations.py         # static GTFS + complexes dataset -> data/stations.json
scripts/gen_proto_cpp.sh                # proto/*.proto + *.options -> lib/pb_generated/*.pb.{h,c}
scripts/gen_proto_python.sh             # proto/*.proto -> simulator/_pb/ (gitignored, Python-only)
```

## Development Tooling

- Python 3.11+ (`pip install --user -r requirements-dev.txt`)
- PlatformIO Core (`pip install --user platformio`)
- Node.js 18+ (used only for `node --test`, zero npm dependencies)

## Known Limitations

- Never tested on physical hardware (see `docs/HARDWARE_CHECKLIST.md`).
- NYCT GTFS-Realtime extension fields (train ID, assignment status) are decoded by the
  Python simulator but not by the firmware - a deliberate scope cut, see `docs/ARCHITECTURE.md`.
- The AP-mode Wi-Fi setup page has no captive-portal DNS redirect; the user must manually
  navigate to `192.168.4.1`.
