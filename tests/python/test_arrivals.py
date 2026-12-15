from gtfs_client import RawStopTimeEvent
from arrivals import build_arrivals, _destination_name


def _ev(route="1", direction="N", arrival_epoch=1100, destination_stop_id="201N", trip_id="t1"):
    return RawStopTimeEvent(
        trip_id=trip_id,
        route_id=route,
        direction=direction,
        stop_id=f"127{direction}",
        arrival_epoch=arrival_epoch,
        departure_epoch=arrival_epoch,
        destination_stop_id=destination_stop_id,
    )


STOP_NAMES = {"201": "Van Cortlandt Park-242 St", "142": "Whitehall St-South Ferry"}


def test_sorts_chronologically():
    events = [_ev(arrival_epoch=1300, trip_id="late"), _ev(arrival_epoch=1100, trip_id="early")]
    arrivals = build_arrivals(events, STOP_NAMES, now_epoch=1000)
    assert [a["trip_id"] for a in arrivals] == ["early", "late"]


def test_filters_by_route():
    events = [_ev(route="1"), _ev(route="2")]
    arrivals = build_arrivals(events, STOP_NAMES, now_epoch=1000, route_filter={"2"})
    assert len(arrivals) == 1
    assert arrivals[0]["route"] == "2"


def test_filters_by_direction():
    events = [_ev(direction="N"), _ev(direction="S", destination_stop_id="142S")]
    arrivals = build_arrivals(events, STOP_NAMES, now_epoch=1000, direction_filter="S")
    assert len(arrivals) == 1
    assert arrivals[0]["direction"] == "S"
    assert arrivals[0]["direction_label"] == "DOWNTOWN"


def test_countdown_rounds_to_nearest_minute():
    # 1000 -> 1130 is 130s = 2.1667 min, should round to 2
    arrivals = build_arrivals([_ev(arrival_epoch=1130)], STOP_NAMES, now_epoch=1000)
    assert arrivals[0]["minutes"] == 2


def test_countdown_never_negative():
    # arrival 10s in the past (within the grace window) still reports 0, not -1
    arrivals = build_arrivals([_ev(arrival_epoch=995)], STOP_NAMES, now_epoch=1000)
    assert arrivals[0]["minutes"] == 0


def test_excludes_far_past_artifacts():
    arrivals = build_arrivals([_ev(arrival_epoch=100)], STOP_NAMES, now_epoch=1000)
    assert arrivals == []


def test_excludes_far_future_noise():
    arrivals = build_arrivals([_ev(arrival_epoch=1000 + 3 * 60 * 60)], STOP_NAMES, now_epoch=1000)
    assert arrivals == []


def test_destination_resolved_via_stop_names():
    arrivals = build_arrivals([_ev(destination_stop_id="201N")], STOP_NAMES, now_epoch=1000)
    assert arrivals[0]["destination"] == "Van Cortlandt Park-242 St"


def test_unknown_destination_falls_back_gracefully():
    arrivals = build_arrivals([_ev(destination_stop_id="999N")], STOP_NAMES, now_epoch=1000)
    assert arrivals[0]["destination"] == "Unknown"


def test_destination_name_handles_missing_stop_id():
    assert _destination_name(None, STOP_NAMES) == "Unknown"
