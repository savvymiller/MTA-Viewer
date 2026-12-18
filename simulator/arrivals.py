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

# Short direction word + borough abbreviation for destination_style="direction"
# - kept to <= 6 characters combined (direction + space + borough) so the
# destination column never needs to scroll, even in the worst case (the
# countdown column showing "DUE"/"99+", which leaves the least room) - see
# src/gtfs/arrivals_service.cpp's directionShortWord()/boroughShortName() for
# the exact pixel-budget math this mirrors.
SHORT_DIRECTION_WORDS = {"N": "UP", "S": "DN", "?": ""}
SHORT_BOROUGH_NAMES = {"M": "MAN", "Bx": "BX", "Bk": "BKN", "Q": "QNS", "SI": "SI"}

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


def load_stop_boroughs(stations_json_path: Path) -> dict[str, str]:
    """parent_stop_id -> borough code, flattened out of data/stations.json."""
    data = json.loads(stations_json_path.read_text())
    boroughs: dict[str, str] = {}
    for station in data["stations"]:
        for stop in station["stops"]:
            boroughs[stop["parent_stop_id"]] = station.get("borough") or ""
    return boroughs


def _destination_name(
    destination_stop_id: str | None,
    stop_names: dict[str, str],
    stop_boroughs: dict[str, str] | None = None,
    destination_style: str = "terminal",
    direction: str = "?",
) -> str:
    if not destination_stop_id:
        return "Unknown"
    parent_id = destination_stop_id[:-1] if destination_stop_id[-1] in "NS" else destination_stop_id
    if destination_style == "direction":
        # The direction word is baked directly into this one string (not left
        # for the display layer to combine with direction_label, as the
        # "terminal" style relies on) to stay under the no-scroll character
        # budget - build_arrivals() blanks direction_label for this style so
        # it isn't shown a second time.
        borough = (stop_boroughs or {}).get(parent_id, "")
        borough_short = SHORT_BOROUGH_NAMES.get(borough, "???")
        dir_word = SHORT_DIRECTION_WORDS.get(direction, "")
        return f"{dir_word} {borough_short}" if dir_word else borough_short
    return stop_names.get(parent_id, "Unknown")


def build_arrivals(
    events: list[RawStopTimeEvent],
    stop_names: dict[str, str],
    now_epoch: float | None = None,
    route_filter: set[str] | None = None,
    direction_filter: str | None = None,  # "N", "S", or None for both
    stop_boroughs: dict[str, str] | None = None,
    destination_style: str = "terminal",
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
        direction_baked_into_destination = destination_style == "direction"
        out.append({
            "route": ev.route_id,
            "direction": ev.direction,
            "direction_label": "" if direction_baked_into_destination else DIRECTION_LABELS.get(ev.direction, ""),
            "destination": _destination_name(
                ev.destination_stop_id, stop_names, stop_boroughs, destination_style, ev.direction,
            ),
            "minutes": minutes,
            "arrival_epoch": int(predicted_epoch),
            "trip_id": ev.trip_id,
            "train_id": ev.train_id,
            "is_assigned": ev.is_assigned,
        })

    out.sort(key=lambda a: a["arrival_epoch"])
    return out
