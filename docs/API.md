# API Contract

Implemented identically by `simulator/sim_server.py` (local dev) and the ESP32 firmware's
web server (Phase 6). The frontend (`data/app.js`) only ever calls relative `/api/...` URLs
so it doesn't change between the two.

All responses are `application/json` unless noted. All endpoints are same-origin with the
page that calls them - there is no CORS configuration because there's only one origin.

## `GET /api/config`

Returns the current device configuration, defaults filled in for anything unset.

```json
{
  "stations": [{"complex_id": "611", "routes": ["1", "2", "3"], "direction": "both"}],
  "display_mode": "arrival_board",
  "num_arrivals": 3,
  "brightness": 80,
  "text_color": "#FFFFFF",
  "scroll_speed": 20,
  "rotation_interval_sec": 10,
  "clock_enabled": true,
  "night_dimming": {"enabled": false, "start_hour": 23, "end_hour": 6, "dim_brightness": 20}
}
```

## `POST /api/config`

Body: a partial or full config object; merged onto the current saved config, then the
*merged result* is validated as a whole. On success, persists and returns the saved config
(`200`). On failure, returns `400` with `{"errors": ["human-readable reason", ...]}` and
does **not** persist anything.

Validation rules:
- `stations[].complex_id` must exist in `data/stations.json`
- `stations[].routes` must be non-empty and a subset of that station's actual routes
- `stations[].direction` ∈ `{"both", "N", "S"}`
- `display_mode` ∈ `{"arrival_board", "single_train", "clock"}` (`"status"` is an
  error/fallback state, never user-selectable)
- `num_arrivals` ∈ `[1, 3]`, `brightness` ∈ `[0, 100]`, `scroll_speed` ∈ `[0, 60]`,
  `rotation_interval_sec` ∈ `[5, 300]`
- `text_color` matches `#RRGGBB`
- `night_dimming.{start_hour,end_hour}` ∈ `[0, 23]`, `night_dimming.dim_brightness` ∈ `[0, 100]`

## `GET /api/stations?q=<substring>`

Returns `{"stations": [...]}` from `data/stations.json`. `q` is an optional case-insensitive
substring filter on station name, for the config site's search box.

## `GET /api/arrivals?station=<complex_id>&routes=<csv>&direction=<both|N|S>&limit=<n>`

All query params optional - defaults come from the first entry in the saved config's
`stations` list. Returns:

```json
{
  "source": "live",
  "station": {"complex_id": "611", "name": "Times Sq-42 St/Port Authority Bus Terminal"},
  "arrivals": [
    {"route": "1", "direction": "N", "direction_label": "UPTOWN", "destination": "Van Cortlandt Park-242 St",
     "minutes": 7, "arrival_epoch": 1765800000, "trip_id": "...", "train_id": "01 0204+ SFT/242", "is_assigned": true}
  ],
  "generated_at": 1765799880,
  "error": null
}
```

`source` is always exactly `"live"` or `"error"` - **never** `"simulated"` from this
endpoint (simulated demo data is generated entirely client-side in `data/app.js` and never
touches the network or this endpoint). An upstream MTA feed outage is a normal runtime
condition, not a server error: it returns `200` with `source: "error"` and `error` set to a
message, `arrivals: []` - so the client can render an honest status screen rather than
getting a request-level failure for something outside its control.

`400` if no station is specified and none is configured. `404` if the station ID isn't
found in `data/stations.json`.

## `GET /api/status`

```json
{
  "wifi": {"connected": true, "ssid": "..."},
  "ip": "192.168.1.42",
  "last_mta_update": 1765799880,
  "firmware_version": "dev-simulator",
  "uptime_sec": 3600
}
```

`last_mta_update` is `null` until the first successful `/api/arrivals` call. On the
simulator, `wifi`/`ip` are dev stand-ins (always "connected", loopback-ish); the firmware
reports real values.

## `POST /api/restart`

Returns `202 {"restarting": true}`. On the simulator this is a no-op (logged, not acted
on) - there is no process to actually restart. The firmware will perform a real
`ESP.restart()`.
