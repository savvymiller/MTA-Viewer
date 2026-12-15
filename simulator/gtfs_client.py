"""Fetches and decodes MTA GTFS-Realtime subway feeds.

This is the Python counterpart to the Nanopb-based C++ decoder written in
Phase 5+ (src/gtfs/gtfs_parser.cpp) - both are validated against the same
recorded feed bytes in tests/fixtures/gtfs/*.pb (see scripts/record_fixture.py).
"""
from __future__ import annotations

import sys
import time
import urllib.error
import urllib.request
from dataclasses import dataclass, field
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent / "_pb"))
import gtfs_realtime_pb2 as gtfs  # noqa: E402
import nyct_subway_pb2 as nyct  # noqa: E402

from gtfs_feeds import feed_url  # noqa: E402

REQUEST_TIMEOUT_SECONDS = 10
# If the feed header's own timestamp is older than this, treat it as stale
# rather than presenting it as live data.
STALE_THRESHOLD_SECONDS = 5 * 60


class FeedFetchError(Exception):
    pass


def fetch_feed_bytes(feed_name: str, timeout: int = REQUEST_TIMEOUT_SECONDS) -> bytes:
    url = feed_url(feed_name)
    req = urllib.request.Request(url, headers={"User-Agent": "subway-display-dev/1.0"})
    try:
        with urllib.request.urlopen(req, timeout=timeout) as resp:
            return resp.read()
    except (urllib.error.URLError, TimeoutError) as e:
        raise FeedFetchError(f"failed to fetch feed {feed_name!r} from {url}: {e}") from e


def decode_feed(raw_bytes: bytes) -> gtfs.FeedMessage:
    message = gtfs.FeedMessage()
    try:
        message.ParseFromString(raw_bytes)
    except Exception as e:  # google.protobuf.message.DecodeError, bad bytes, etc.
        raise FeedFetchError(f"failed to parse GTFS-Realtime payload: {e}") from e
    return message


@dataclass
class RawStopTimeEvent:
    trip_id: str
    route_id: str
    direction: str  # "N" or "S", from the stop_id suffix actually matched
    stop_id: str
    arrival_epoch: int | None
    departure_epoch: int | None
    destination_stop_id: str | None  # last stop_id in this trip's remaining stops
    train_id: str | None = None
    is_assigned: bool = False


def feed_age_seconds(message: gtfs.FeedMessage, now_epoch: float | None = None) -> float:
    now_epoch = now_epoch if now_epoch is not None else time.time()
    return now_epoch - message.header.timestamp


def is_feed_stale(message: gtfs.FeedMessage, now_epoch: float | None = None,
                   threshold: int = STALE_THRESHOLD_SECONDS) -> bool:
    return feed_age_seconds(message, now_epoch) > threshold


def extract_stop_events(message: gtfs.FeedMessage, target_stop_ids: set[str]) -> list[RawStopTimeEvent]:
    """Pulls every StopTimeUpdate matching target_stop_ids out of the feed.

    Handles: canceled trips (schedule_relationship CANCELED -> skipped entirely),
    missing predictions (stop_time_update with neither arrival nor departure ->
    skipped), and duplicate (trip_id, stop_id) pairs (keeps the first seen, which
    is also what dedup happens naturally against since a trip_id appears once
    per entity in a well-formed feed; guards against malformed feeds regardless).
    """
    events: list[RawStopTimeEvent] = []
    seen_trip_stop_pairs: set[tuple[str, str]] = set()

    for entity in message.entity:
        if not entity.HasField("trip_update"):
            continue
        tu = entity.trip_update
        trip = tu.trip

        if trip.schedule_relationship == gtfs.TripDescriptor.CANCELED:
            continue

        nyct_trip = trip.Extensions[nyct.nyct_trip_descriptor] if trip.HasExtension(nyct.nyct_trip_descriptor) else None
        train_id = nyct_trip.train_id if nyct_trip else None
        is_assigned = nyct_trip.is_assigned if nyct_trip else False

        stop_updates = list(tu.stop_time_update)
        if not stop_updates:
            continue
        destination_stop_id = stop_updates[-1].stop_id or None

        for stu in stop_updates:
            if stu.stop_id not in target_stop_ids:
                continue
            if stu.schedule_relationship == gtfs.TripUpdate.StopTimeUpdate.SKIPPED:
                continue

            arrival_epoch = stu.arrival.time if stu.HasField("arrival") and stu.arrival.time else None
            departure_epoch = stu.departure.time if stu.HasField("departure") and stu.departure.time else None
            if arrival_epoch is None and departure_epoch is None:
                continue  # no usable prediction at all

            key = (trip.trip_id, stu.stop_id)
            if key in seen_trip_stop_pairs:
                continue
            seen_trip_stop_pairs.add(key)

            direction = stu.stop_id[-1] if stu.stop_id and stu.stop_id[-1] in "NS" else "?"

            events.append(RawStopTimeEvent(
                trip_id=trip.trip_id,
                route_id=trip.route_id,
                direction=direction,
                stop_id=stu.stop_id,
                arrival_epoch=arrival_epoch,
                departure_epoch=departure_epoch,
                destination_stop_id=destination_stop_id,
                train_id=train_id,
                is_assigned=is_assigned,
            ))

    return events
