"""Tests for simulator/gtfs_client.py: decoding real recorded feeds, plus
synthetic protobuf messages built in-test to exercise edge cases (canceled
trips, missing predictions, duplicates, stale feeds) that aren't guaranteed
to appear in any particular live recording.
"""
import time
from pathlib import Path

import gtfs_realtime_pb2 as gtfs
import nyct_subway_pb2 as nyct
from gtfs_client import decode_feed, extract_stop_events, feed_age_seconds, is_feed_stale

FIXTURES_DIR = Path(__file__).resolve().parent.parent / "fixtures" / "gtfs"


def _make_feed_message(timestamp: int) -> gtfs.FeedMessage:
    msg = gtfs.FeedMessage()
    msg.header.gtfs_realtime_version = "1.0"
    msg.header.timestamp = timestamp
    return msg


def _add_trip_update(msg, trip_id, route_id, stop_updates, schedule_relationship=None, train_id=None, is_assigned=False):
    entity = msg.entity.add()
    entity.id = trip_id
    tu = entity.trip_update
    tu.trip.trip_id = trip_id
    tu.trip.route_id = route_id
    if schedule_relationship is not None:
        tu.trip.schedule_relationship = schedule_relationship
    if train_id is not None:
        tu.trip.Extensions[nyct.nyct_trip_descriptor].train_id = train_id
        tu.trip.Extensions[nyct.nyct_trip_descriptor].is_assigned = is_assigned
    for stop_id, arrival_epoch, departure_epoch in stop_updates:
        stu = tu.stop_time_update.add()
        stu.stop_id = stop_id
        if arrival_epoch is not None:
            stu.arrival.time = arrival_epoch
        if departure_epoch is not None:
            stu.departure.time = departure_epoch
    return entity


class TestRealFixtures:
    def test_decodes_without_error(self):
        for fixture in FIXTURES_DIR.glob("*.pb"):
            raw = fixture.read_bytes()
            msg = decode_feed(raw)
            assert msg.header.gtfs_realtime_version
            assert msg.header.timestamp > 0

    def test_recorded_fixtures_were_fresh_when_captured(self):
        # Sanity check on the recording itself, not a live-data assertion:
        # confirms record_fixture.py captured a real, current feed (not a
        # zero'd-out or ancient payload) at the time it ran.
        for fixture in FIXTURES_DIR.glob("*.pb"):
            msg = decode_feed(fixture.read_bytes())
            age_at_capture = time.time() - msg.header.timestamp
            assert age_at_capture < 60 * 60 * 24 * 365 * 5, f"{fixture} timestamp looks implausible"

    def test_extract_stop_events_returns_well_formed_records(self):
        msg = decode_feed((FIXTURES_DIR / "numbered.pb").read_bytes())
        # 127 = Times Sq parent stop on the IRT Broadway-7th Ave line.
        events = extract_stop_events(msg, {"127N", "127S"})
        assert len(events) > 0
        for ev in events:
            assert ev.stop_id in ("127N", "127S")
            assert ev.direction in ("N", "S")
            assert ev.route_id
            assert ev.arrival_epoch is not None or ev.departure_epoch is not None


class TestSyntheticEdgeCases:
    def test_canceled_trip_is_excluded(self):
        msg = _make_feed_message(timestamp=1000)
        _add_trip_update(
            msg, "trip1", "1", [("127N", 1060, 1060)],
            schedule_relationship=gtfs.TripDescriptor.CANCELED,
        )
        events = extract_stop_events(msg, {"127N"})
        assert events == []

    def test_missing_prediction_is_excluded(self):
        msg = _make_feed_message(timestamp=1000)
        _add_trip_update(msg, "trip1", "1", [("127N", None, None)])
        events = extract_stop_events(msg, {"127N"})
        assert events == []

    def test_departure_only_is_still_usable(self):
        msg = _make_feed_message(timestamp=1000)
        _add_trip_update(msg, "trip1", "1", [("127N", None, 1090)])
        events = extract_stop_events(msg, {"127N"})
        assert len(events) == 1
        assert events[0].departure_epoch == 1090
        assert events[0].arrival_epoch is None

    def test_duplicate_trip_stop_pair_deduped(self):
        msg = _make_feed_message(timestamp=1000)
        _add_trip_update(msg, "trip1", "1", [("127N", 1060, 1060)])
        _add_trip_update(msg, "trip1", "1", [("127N", 1060, 1060)])  # malformed duplicate entity
        events = extract_stop_events(msg, {"127N"})
        assert len(events) == 1

    def test_filters_to_requested_stop_ids_only(self):
        msg = _make_feed_message(timestamp=1000)
        _add_trip_update(msg, "trip1", "1", [("999N", 1060, 1060)])
        events = extract_stop_events(msg, {"127N"})
        assert events == []

    def test_nyct_extension_fields_extracted(self):
        msg = _make_feed_message(timestamp=1000)
        _add_trip_update(
            msg, "trip1", "1", [("127N", 1060, 1060)],
            train_id="01 0100 242/SFT", is_assigned=True,
        )
        events = extract_stop_events(msg, {"127N"})
        assert events[0].train_id == "01 0100 242/SFT"
        assert events[0].is_assigned is True

    def test_destination_is_last_stop_in_remaining_trip(self):
        msg = _make_feed_message(timestamp=1000)
        _add_trip_update(msg, "trip1", "1", [
            ("127N", 1060, 1060),
            ("142N", 1200, 1200),
            ("201N", 1500, 1500),
        ])
        events = extract_stop_events(msg, {"127N"})
        assert events[0].destination_stop_id == "201N"

    def test_stale_feed_detected(self):
        old_msg = _make_feed_message(timestamp=1000)
        now = 1000 + 10 * 60  # 10 minutes later
        assert is_feed_stale(old_msg, now_epoch=now)
        assert feed_age_seconds(old_msg, now_epoch=now) == 600

    def test_fresh_feed_not_stale(self):
        msg = _make_feed_message(timestamp=1000)
        assert not is_feed_stale(msg, now_epoch=1030)
