"""Structural validation of the generated data/stations.json. Does not
re-download GTFS data; assumes scripts/gen_stations.py has already been run
(the file is committed, see README for regeneration instructions)."""
import json
from pathlib import Path

STATIONS_PATH = Path(__file__).resolve().parent.parent.parent / "data" / "stations.json"

VALID_BOROUGHS = {"M", "Bx", "Bk", "Q", "SI", None}


def _load():
    return json.loads(STATIONS_PATH.read_text())["stations"]


def test_file_exists_and_parses():
    assert STATIONS_PATH.exists(), "run scripts/gen_stations.py first"
    stations = _load()
    assert len(stations) > 400  # NYC subway has ~472 stations / ~425 complexes


def test_every_station_has_required_fields():
    for s in _load():
        assert s["complex_id"]
        assert s["name"]
        assert s["borough"] in VALID_BOROUGHS
        assert isinstance(s["routes"], list) and len(s["routes"]) > 0
        assert isinstance(s["stops"], list) and len(s["stops"]) > 0


def test_complex_ids_are_unique():
    ids = [s["complex_id"] for s in _load()]
    assert len(ids) == len(set(ids))


def test_direction_stop_ids_have_correct_suffix():
    for s in _load():
        for stop in s["stops"]:
            if stop["north_stop_id"] is not None:
                assert stop["north_stop_id"].endswith("N")
                assert stop["north_stop_id"][:-1] == stop["parent_stop_id"]
            if stop["south_stop_id"] is not None:
                assert stop["south_stop_id"].endswith("S")
                assert stop["south_stop_id"][:-1] == stop["parent_stop_id"]


def test_every_stop_route_is_a_subset_of_station_routes():
    for s in _load():
        station_routes = set(s["routes"])
        for stop in s["stops"]:
            assert set(stop["routes"]) <= station_routes, s["name"]


def test_times_square_complex_spans_multiple_divisions():
    stations = _load()
    times_sq = next(s for s in stations if s["name"].startswith("Times Sq-42 St"))
    assert times_sq["is_complex"] is True
    assert len(times_sq["stops"]) >= 4
    assert {"1", "7", "A", "N"}.issubset(set(times_sq["routes"]))


def test_no_station_has_empty_name():
    for s in _load():
        assert s["name"].strip() != ""
