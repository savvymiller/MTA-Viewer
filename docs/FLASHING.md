# Firmware Upload Instructions

## Prerequisites

```sh
pip install --user platformio
export PATH="$HOME/Library/Python/3.11/bin:$PATH"   # or wherever pip --user installs scripts
```

## One-Time Setup Before First Flash

Generate the files PlatformIO/the firmware needs that aren't committed as source:

```sh
python3 scripts/gen_display_assets.py     # data/font.js, include/font_data.h, data/layouts.json
python3 scripts/gen_stations.py           # data/stations.json (downloads static GTFS + complexes dataset)
scripts/gen_proto_cpp.sh                  # lib/pb_generated/*.pb.{h,c} - only needed if proto/*.proto or *.options changed
```

(`lib/pb_generated/` is actually committed to the repo already, so this last step is only
necessary after editing the `.proto`/`.options` files - included here for completeness.)

## Connect the Board

Plug the ESP32-S3-RGB-Matrix into your Mac via USB-C. Find its serial port:

```sh
pio device list
```

Look for something like `/dev/cu.usbmodemXXXX` or `/dev/cu.wchusbserialXXXX`.

## Flash the Firmware

```sh
pio run -e esp32-s3 -t upload --upload-port /dev/cu.usbmodemXXXX
```

Omit `--upload-port` to let PlatformIO auto-detect (works if only one board is connected).

## Flash the Web Assets (LittleFS)

The config website (`data/*`) is served from a separate LittleFS filesystem image, flashed
independently from the firmware binary:

```sh
pio run -e esp32-s3 -t uploadfs --upload-port /dev/cu.usbmodemXXXX
```

Do this after **any** change to files under `data/`, including after re-running
`scripts/gen_display_assets.py` or `scripts/gen_stations.py`.

## Monitor Serial Output

```sh
pio device monitor --port /dev/cu.usbmodemXXXX --baud 115200
```

The first boot log includes the generated admin password (see
`src/net/device_auth.cpp`) - required for the config website's Save/Restart actions. Write
it down; there is no other way to retrieve it short of re-flashing.

## First-Time Wi-Fi Setup

On first boot (no saved Wi-Fi credentials), the device starts an open access point named
`SubwayDisplay-Setup`. Connect to it from a phone or laptop, then visit `http://192.168.4.1`
and submit your home network's SSID/password. The device will reboot into station mode and
join your network; find it afterward at `http://subway.local` (mDNS) or via its IP from
your router's client list.

## Re-flashing After Code Changes

```sh
pio run -e esp32-s3 -t upload    # firmware only
pio run -e esp32-s3 -t uploadfs  # web assets only, if data/ changed
```

Wi-Fi credentials, the device config (stations/display settings), and the admin password
all persist across firmware re-flashes (they live in NVS, a separate flash region from the
app partitions) - only `pio run -t erase` or a changed partition table would wipe them.
