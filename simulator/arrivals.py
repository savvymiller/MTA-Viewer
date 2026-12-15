"""Turns raw GTFS-Realtime stop time events into the arrival records the API
and display layers consume: filtered, deduped, chronologically sorted, with
countdowns and destination names resolved.
"""
from __future__ import annotations

import json
import time
from pathlib import Path

from gtfs_client import RawStopTimeEvent

DIRECTION_LABELS = {"N": "UPTOWN", "S": "DOWNTOWN", "?": ""}

# An arrival this far in the past is almost certainly a feed artifact (train
# already departed but the feed hasn't rolled it off yet), not a real upcoming
# train - drop it rather than show a negative or zero-then-wrong countdown.
MAX_PAST_SECONDS = 30
# Arrivals farther out than this aren't useful on a countdown display.
MAX_FUTURE_SECONDS = 2 * 60 * 60


def load_stop_names(stations_json_path: Path) -> dict[str, str]:
    """parent_stop_id -> station name, flattened out of data/stations.json."""
    data = json.loads(stations_json_path.read_text())
    names: dict[str, str] = {}
    for station in data["stations"]:
        for stop in station["stops"]:
            names[stop["parent_stop_id"]] = station["name"]
    return names


def _destination_name(destination_stop_id: str | None, stop_names: dict[str, str]) -> str:
    if not destination_stop_id:
        return "Unknown"
    parent_id = destination_stop_id[:-1] if destination_stop_id[-1] in "NS" else destination_stop_id
    return stop_names.get(parent_id, "Unknown")


def build_arrivals(
    events: list[RawStopTimeEvent],
    stop_names: dict[str, str],
    now_epoch: float | None = None,
    route_filter: set[str] | None = None,
    direction_filter: str | None = None,  # "N", "S", or None for both
) -> list[dict]:
    now_epoch = now_epoch if now_epoch is not None else time.time()
    out = []

    for ev in events:
        if route_filter and ev.route_id not in route_filter:
            continue
        if direction_filter and ev.direction != direction_filter:
            continue

        predicted_epoch = ev.arrival_epoch if ev.arrival_epoch is not None else ev.departure_epoch
        delta = predicted_epoch - now_epoch
        if delta < -MAX_PAST_SECONDS or delta > MAX_FUTURE_SECONDS:
            continue

        minutes = max(0, round(delta / 60))
        out.append({
            "route": ev.route_id,
            "direction": ev.direction,
            "direction_label": DIRECTION_LABELS.get(ev.direction, ""),
            "destination": _destination_name(ev.destination_stop_id, stop_names),
            "minutes": minutes,
            "arrival_epoch": int(predicted_epoch),
            "trip_id": ev.trip_id,
            "train_id": ev.train_id,
            "is_assigned": ev.is_assigned,
        })

    out.sort(key=lambda a: a["arrival_epoch"])
    return out
