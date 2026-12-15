#!/usr/bin/env python3
"""Generates data/stations.json, the compact station database used by both the
simulator/config site and (eventually) the ESP32 firmware's station search.

Combines two sources (see scripts/fetch_gtfs_static.py):
  - The official static GTFS subway feed (stops.txt/routes.txt/trips.txt/stop_times.txt)
    for authoritative direction-specific stop IDs (child stops ending in N/S) and the
    true route-to-stop mapping (derived via trips.txt -> stop_times.txt, not guessed).
  - NY State's "MTA Subway Stations and Complexes" dataset for station complex
    grouping (e.g. Times Sq-42 St spans 5 separate GTFS parent stop IDs across
    divisions) and borough, neither of which the bare GTFS feed provides.

Output schema: see data/stations.json after running, or docs/API.md once written.
"""
import csv
import json
import sys
from collections import defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from fetch_gtfs_static import ensure_complexes_csv, ensure_gtfs_static  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
OUT_PATH = ROOT / "data" / "stations.json"


def load_parent_stops(stops_path: Path):
    """Returns {parent_stop_id: {"name":..., "lat":..., "lon":..., "north": id|None, "south": id|None}}"""
    parents = {}
    children = []
    with stops_path.open(newline="", encoding="utf-8") as f:
        for row in csv.DictReader(f):
            if row["location_type"] == "1":
                parents[row["stop_id"]] = {
                    "name": row["stop_name"],
                    "lat": float(row["stop_lat"]),
                    "lon": float(row["stop_lon"]),
                    "north": None,
                    "south": None,
                }
            elif row["parent_station"]:
                children.append(row)

    for row in children:
        parent_id = row["parent_station"]
        if parent_id not in parents:
            continue
        stop_id = row["stop_id"]
        if stop_id.endswith("N"):
            parents[parent_id]["north"] = stop_id
        elif stop_id.endswith("S"):
            parents[parent_id]["south"] = stop_id
    return parents


def load_trip_routes(trips_path: Path):
    """Returns {trip_id: route_id}"""
    trip_routes = {}
    with trips_path.open(newline="", encoding="utf-8") as f:
        for row in csv.DictReader(f):
            trip_routes[row["trip_id"]] = row["route_id"]
    return trip_routes


def load_stop_routes(stop_times_path: Path, trip_routes: dict):
    """Returns {parent_stop_id: set(route_id)} by stripping the N/S suffix off
    each stop_times.txt stop_id and joining through trip_id -> route_id."""
    stop_routes = defaultdict(set)
    with stop_times_path.open(newline="", encoding="utf-8") as f:
        reader = csv.DictReader(f)
        for row in reader:
            route_id = trip_routes.get(row["trip_id"])
            if not route_id:
                continue
            stop_id = row["stop_id"]
            parent_id = stop_id[:-1] if stop_id and stop_id[-1] in "NS" else stop_id
            stop_routes[parent_id].add(route_id)
    return stop_routes


def load_complexes(complexes_csv_path: Path):
    complexes = []
    with complexes_csv_path.open(newline="", encoding="utf-8") as f:
        for row in csv.DictReader(f):
            gtfs_stop_ids = [s.strip() for s in row["GTFS Stop IDs"].split(";") if s.strip()]
            daytime_routes = [r.strip() for r in row["Daytime Routes"].split(" ") if r.strip()]
            complexes.append({
                "complex_id": row["Complex ID"],
                "name": row["Stop Name"],
                "is_complex": row["Is Complex"].lower() == "true",
                "borough": row["Borough"] or None,
                "gtfs_stop_ids": gtfs_stop_ids,
                "daytime_routes": daytime_routes,
            })
    return complexes


def build_stations(complexes, parent_stops, stop_routes):
    stations = []
    seen_parent_ids = set()
    for complex_row in complexes:
        stops = []
        route_union = set()
        for parent_id in complex_row["gtfs_stop_ids"]:
            parent = parent_stops.get(parent_id)
            if not parent:
                continue
            seen_parent_ids.add(parent_id)
            routes = sorted(stop_routes.get(parent_id, set())) or complex_row["daytime_routes"]
            route_union.update(routes)
            stops.append({
                "parent_stop_id": parent_id,
                "routes": routes,
                "north_stop_id": parent["north"],
                "south_stop_id": parent["south"],
            })
        if not stops:
            continue
        stations.append({
            "complex_id": complex_row["complex_id"],
            "name": complex_row["name"],
            "borough": complex_row["borough"],
            "is_complex": complex_row["is_complex"],
            "routes": sorted(route_union),
            "stops": stops,
        })

    # Any GTFS parent station not covered by the complexes dataset (e.g. dataset
    # lag vs. the live GTFS feed) still gets a standalone entry so it's searchable.
    for parent_id, parent in parent_stops.items():
        if parent_id in seen_parent_ids:
            continue
        routes = sorted(stop_routes.get(parent_id, set()))
        if not routes:
            continue
        stations.append({
            "complex_id": f"gtfs-{parent_id}",
            "name": parent["name"],
            "borough": None,
            "is_complex": False,
            "routes": routes,
            "stops": [{
                "parent_stop_id": parent_id,
                "routes": routes,
                "north_stop_id": parent["north"],
                "south_stop_id": parent["south"],
            }],
        })

    stations.sort(key=lambda s: s["name"])
    return stations


def main():
    gtfs_dir = ensure_gtfs_static()
    complexes_csv_path = ensure_complexes_csv()

    parent_stops = load_parent_stops(gtfs_dir / "stops.txt")
    trip_routes = load_trip_routes(gtfs_dir / "trips.txt")
    stop_routes = load_stop_routes(gtfs_dir / "stop_times.txt", trip_routes)
    complexes = load_complexes(complexes_csv_path)

    stations = build_stations(complexes, parent_stops, stop_routes)

    OUT_PATH.write_text(json.dumps({"stations": stations}, indent=None, separators=(",", ":")))
    size_kb = OUT_PATH.stat().st_size / 1024
    print(f"wrote {OUT_PATH} - {len(stations)} stations, {size_kb:.0f} KB")


if __name__ == "__main__":
    main()
