# NYC Subway Arrival Display

A standalone, Wi-Fi-enabled NYC subway arrival sign for a Waveshare ESP32-S3-RGB-Matrix
controller + 64×32 P2.5 HUB75 RGB LED matrix, with real-time MTA GTFS-Realtime data and a
self-hosted configuration website. Developed, simulated, and tested on a Mac ahead of
physical hardware arrival; see `docs/HARDWARE_CHECKLIST.md` for what's still untested.

## Status

| Phase | Description | Status |
|---|---|---|
| 1 | Browser LED matrix simulator | Done |
| 2 | MTA GTFS-Realtime integration (Python) | Done |
| 3 | Local REST API / dev server | Done |
| 4 | Configuration website | Done |
| 5 | Firmware skeleton (PlatformIO) | Done |
| 6 | Firmware integration | Done |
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

## MTA GTFS-Realtime Integration (Phase 2)

```sh
pip install --user -r requirements-dev.txt

# One-time: compile proto/*.proto into simulator/_pb/ (gitignored)
scripts/gen_proto_python.sh

# One-time (or whenever you want fresh station data): downloads the static
# GTFS feed + the NY State station-complexes dataset, writes data/stations.json
python3 scripts/gen_stations.py

# Record a live feed snapshot as a test fixture
python3 scripts/record_fixture.py ace
```

No API key is required for the MTA subway GTFS-Realtime feeds (see
`simulator/gtfs_feeds.py` for the endpoint list and route-to-feed mapping).

## Running the Local Dev Server (Phase 3+)

```sh
python3 simulator/sim_server.py --port 8765
# open http://localhost:8765/ , then configure a station via POST /api/config
# (the Phase 4 config website does this through the UI; until then, curl works):
curl -X POST http://localhost:8765/api/config -H 'Content-Type: application/json' \
  -d '{"stations":[{"complex_id":"611","routes":["1","2","3"],"direction":"both"}]}'
```

See `docs/API.md` for the full endpoint contract.

## Firmware (Phase 5+)

```sh
pio run -e esp32-s3          # must compile cleanly (no hardware/upload needed to verify this)
pio run -e esp32-s3 -t buildfs  # builds the LittleFS image from data/ (uploadfs needs the real device)
scripts/run_native_tests.sh  # host-native unit tests for the pure-logic modules

scripts/gen_proto_cpp.sh     # regenerate lib/pb_generated/*.pb.{h,c} after editing proto/*.proto or *.options
```

See `docs/WIRING.md` (Phase 7) for the physical pin table and
`docs/ARCHITECTURE.md` for why `platform = espressif32@8.0.0` is pinned
(the vendored HUB75 library needs an Arduino-ESP32 core in the 3.3.x line).

## Running Tests

```sh
node --test tests/js/**/*.test.js   # or: npm test
python3 -m pytest tests/python/
scripts/run_native_tests.sh
```

## Development Tooling

- Python 3.11+ (`pip install --user -r requirements-dev.txt`)
- PlatformIO Core (`pip install --user platformio`) — added to `PATH` via `~/.zshrc`
- Node.js 18+ (used only for `node --test`, zero npm dependencies)
