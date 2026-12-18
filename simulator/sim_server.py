#!/usr/bin/env python3
"""Local development server: serves data/ as static assets and implements the
same /api/* contract the ESP32 firmware's web server will implement in
Phase 6 (see docs/API.md). This is the CORS-avoiding proxy mentioned in the
project spec - the browser only ever talks to this single origin.

Usage:
    python3 simulator/sim_server.py [--port 8765]
"""
from __future__ import annotations

import argparse
import json
import socket
import sys
import time
from functools import partial
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlparse

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(Path(__file__).resolve().parent))

from arrivals import build_arrivals, load_stop_boroughs, load_stop_names  # noqa: E402
from config_schema import load_config, merge_with_defaults, save_config, validate_config  # noqa: E402
from gtfs_client import FeedFetchError, decode_feed, extract_stop_events, fetch_feed_bytes  # noqa: E402
from gtfs_feeds import feed_for_route  # noqa: E402

DATA_DIR = ROOT / "data"
STATIONS_PATH = DATA_DIR / "stations.json"
CONFIG_PATH = Path(__file__).resolve().parent / "dev_config.json"

FIRMWARE_VERSION = "dev-simulator"
SERVER_START_EPOCH = time.time()

_stations_cache = None
_stop_names_cache = None
_stop_boroughs_cache = None
_last_mta_update_epoch: float | None = None


def _stations():
    global _stations_cache
    if _stations_cache is None:
        data = json.loads(STATIONS_PATH.read_text())
        _stations_cache = {s["complex_id"]: s for s in data["stations"]}
    return _stations_cache


def _stop_names():
    global _stop_names_cache
    if _stop_names_cache is None:
        _stop_names_cache = load_stop_names(STATIONS_PATH)
    return _stop_names_cache


def _stop_boroughs():
    global _stop_boroughs_cache
    if _stop_boroughs_cache is None:
        _stop_boroughs_cache = load_stop_boroughs(STATIONS_PATH)
    return _stop_boroughs_cache


def _target_stop_ids(station: dict, routes: set[str], direction: str) -> set[str]:
    ids = set()
    for stop in station["stops"]:
        if not (set(stop["routes"]) & routes):
            continue
        if direction in ("both", "N") and stop["north_stop_id"]:
            ids.add(stop["north_stop_id"])
        if direction in ("both", "S") and stop["south_stop_id"]:
            ids.add(stop["south_stop_id"])
    return ids


def _fetch_arrivals(station: dict, routes: set[str], direction: str, limit: int, destination_style: str = "terminal") -> dict:
    global _last_mta_update_epoch

    feeds_needed = sorted({feed_for_route(r) for r in routes if feed_for_route(r)})
    target_stop_ids = _target_stop_ids(station, routes, direction)

    events = []
    feed_errors = []
    for feed_name in feeds_needed:
        try:
            raw = fetch_feed_bytes(feed_name)
            msg = decode_feed(raw)
        except FeedFetchError as e:
            feed_errors.append(str(e))
            continue
        events.extend(extract_stop_events(msg, target_stop_ids))

    if not feeds_needed:
        return {"source": "error", "station": None, "arrivals": [], "generated_at": int(time.time()),
                "error": "no routes resolved to a known feed"}

    if not events and feed_errors and len(feed_errors) == len(feeds_needed):
        return {"source": "error", "station": {"complex_id": station["complex_id"], "name": station["name"]},
                "arrivals": [], "generated_at": int(time.time()), "error": "; ".join(feed_errors)}

    _last_mta_update_epoch = time.time()
    direction_filter = None if direction == "both" else direction
    arrivals = build_arrivals(events, _stop_names(), route_filter=routes, direction_filter=direction_filter,
                               stop_boroughs=_stop_boroughs(), destination_style=destination_style)
    return {
        "source": "live",
        "station": {"complex_id": station["complex_id"], "name": station["name"]},
        "arrivals": arrivals[:limit],
        "generated_at": int(time.time()),
        "error": "; ".join(feed_errors) if feed_errors else None,
    }


class Handler(BaseHTTPRequestHandler):
    server_version = "SubwayDisplaySim/0.1"

    def log_message(self, fmt, *args):  # quieter default logging
        sys.stderr.write(f"{self.address_string()} - {fmt % args}\n")

    def _send_json(self, status: int, obj) -> None:
        body = json.dumps(obj).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def _read_json_body(self) -> dict:
        length = int(self.headers.get("Content-Length", 0))
        if length == 0:
            return {}
        raw = self.rfile.read(length)
        return json.loads(raw)

    def _serve_static(self) -> None:
        rel_path = urlparse(self.path).path
        if rel_path == "/":
            rel_path = "/index.html"
        file_path = (DATA_DIR / rel_path.lstrip("/")).resolve()
        if DATA_DIR not in file_path.parents and file_path != DATA_DIR:
            self._send_json(403, {"error": "forbidden"})
            return
        if not file_path.is_file():
            self._send_json(404, {"error": "not found"})
            return

        content_types = {
            ".html": "text/html", ".css": "text/css", ".js": "application/javascript",
            ".json": "application/json",
        }
        content_type = content_types.get(file_path.suffix, "application/octet-stream")
        body = file_path.read_bytes()
        self.send_response(200)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        parsed = urlparse(self.path)
        if parsed.path == "/api/config":
            return self._send_json(200, load_config(CONFIG_PATH))

        if parsed.path == "/api/stations":
            q = parse_qs(parsed.query).get("q", [None])[0]
            stations = list(_stations().values())
            if q:
                q_lower = q.lower()
                stations = [s for s in stations if q_lower in s["name"].lower()]
            return self._send_json(200, {"stations": stations})

        if parsed.path == "/api/arrivals":
            return self._handle_arrivals(parse_qs(parsed.query))

        if parsed.path == "/api/status":
            return self._send_json(200, {
                "wifi": {"connected": True, "ssid": "subway-display-simulator"},
                "ip": "127.0.0.1",
                "last_mta_update": int(_last_mta_update_epoch) if _last_mta_update_epoch else None,
                "firmware_version": FIRMWARE_VERSION,
                "uptime_sec": int(time.time() - SERVER_START_EPOCH),
            })

        if parsed.path.startswith("/api/"):
            return self._send_json(404, {"error": "unknown endpoint"})

        self._serve_static()

    def _handle_arrivals(self, query: dict) -> None:
        config = load_config(CONFIG_PATH)
        station_id = query.get("station", [None])[0]

        if station_id is None:
            if not config["stations"]:
                return self._send_json(400, {"error": "no station specified and none configured"})
            station_entry = config["stations"][0]
            station_id = station_entry["complex_id"]
            routes = set(station_entry["routes"])
            direction = station_entry.get("direction", "both")
        else:
            station_entry = next((s for s in config["stations"] if s["complex_id"] == station_id), None)
            routes_param = query.get("routes", [None])[0]
            if routes_param:
                routes = set(routes_param.split(","))
            elif station_entry:
                routes = set(station_entry["routes"])
            else:
                station = _stations().get(station_id)
                routes = set(station["routes"]) if station else set()
            direction = query.get("direction", [station_entry["direction"] if station_entry else "both"])[0]

        limit = int(query.get("limit", [config["num_arrivals"]])[0])

        station = _stations().get(station_id)
        if not station:
            return self._send_json(404, {"error": f"unknown station {station_id!r}"})

        result = _fetch_arrivals(station, routes, direction, limit, config["destination_style"])
        self._send_json(200, result)

    def do_POST(self):
        parsed = urlparse(self.path)

        if parsed.path == "/api/config":
            try:
                partial_body = self._read_json_body()
            except json.JSONDecodeError:
                return self._send_json(400, {"error": "invalid JSON body"})
            merged = merge_with_defaults({**load_config(CONFIG_PATH), **partial_body})
            cleaned, errors = validate_config(merged, _stations())
            if errors:
                return self._send_json(400, {"errors": errors})
            save_config(CONFIG_PATH, cleaned)
            return self._send_json(200, cleaned)

        if parsed.path == "/api/restart":
            print("Restart requested (no-op: this is the local simulator, not a device)")
            return self._send_json(202, {"restarting": True, "note": "simulator: no-op"})

        self._send_json(404, {"error": "unknown endpoint"})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=8765)
    args = parser.parse_args()

    handler = Handler
    server = ThreadingHTTPServer(("0.0.0.0", args.port), handler)
    local_ip = socket.gethostbyname(socket.gethostname())
    print(f"Serving on http://localhost:{args.port} (also http://{local_ip}:{args.port} on your LAN)")
    print(f"Static root: {DATA_DIR}")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nShutting down.")


if __name__ == "__main__":
    main()
