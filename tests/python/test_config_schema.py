import json

import pytest
from config_schema import DEFAULT_CONFIG, load_config, merge_with_defaults, save_config, validate_config

STATIONS_BY_ID = {
    "611": {"name": "Times Sq-42 St", "routes": ["1", "2", "3", "7", "A", "C", "E", "N", "Q", "R", "W"]},
    "294": {"name": "238 St", "routes": ["1"]},
}


def valid_config(**overrides):
    cfg = json.loads(json.dumps(DEFAULT_CONFIG))
    cfg["stations"] = [{"complex_id": "611", "routes": ["1", "2", "3"], "direction": "both"}]
    cfg.update(overrides)
    return cfg


def test_default_config_is_valid():
    cfg, errors = validate_config(valid_config(), STATIONS_BY_ID)
    assert errors == []


def test_unknown_station_rejected():
    cfg = valid_config()
    cfg["stations"] = [{"complex_id": "999", "routes": ["1"], "direction": "both"}]
    _, errors = validate_config(cfg, STATIONS_BY_ID)
    assert any("999" in e for e in errors)


def test_route_not_served_by_station_rejected():
    cfg = valid_config()
    cfg["stations"] = [{"complex_id": "294", "routes": ["Z"], "direction": "both"}]
    _, errors = validate_config(cfg, STATIONS_BY_ID)
    assert any("Z" in e for e in errors)


def test_invalid_direction_rejected():
    cfg = valid_config()
    cfg["stations"][0]["direction"] = "sideways"
    _, errors = validate_config(cfg, STATIONS_BY_ID)
    assert any("direction" in e for e in errors)


@pytest.mark.parametrize("bad_value", [-1, 101, "80", 50.5])
def test_brightness_out_of_range_rejected(bad_value):
    cfg = valid_config(brightness=bad_value)
    _, errors = validate_config(cfg, STATIONS_BY_ID)
    assert any("brightness" in e for e in errors)


@pytest.mark.parametrize("bad_value", [0, 4, "2", 2.5])
def test_num_arrivals_out_of_range_rejected(bad_value):
    cfg = valid_config(num_arrivals=bad_value)
    _, errors = validate_config(cfg, STATIONS_BY_ID)
    assert any("num_arrivals" in e for e in errors)


def test_invalid_display_mode_rejected():
    cfg = valid_config(display_mode="status")  # status is an error state, not user-selectable
    _, errors = validate_config(cfg, STATIONS_BY_ID)
    assert any("display_mode" in e for e in errors)


def test_invalid_destination_style_rejected():
    cfg = valid_config(destination_style="bogus")
    _, errors = validate_config(cfg, STATIONS_BY_ID)
    assert any("destination_style" in e for e in errors)


def test_destination_style_direction_accepted():
    cfg = valid_config(destination_style="direction")
    _, errors = validate_config(cfg, STATIONS_BY_ID)
    assert errors == []


@pytest.mark.parametrize("bad_value", ["white", "#FFF", "#GGGGGG", 123])
def test_invalid_text_color_rejected(bad_value):
    cfg = valid_config(text_color=bad_value)
    _, errors = validate_config(cfg, STATIONS_BY_ID)
    assert any("text_color" in e for e in errors)


def test_night_dimming_hour_out_of_range_rejected():
    cfg = valid_config()
    cfg["night_dimming"]["start_hour"] = 24
    _, errors = validate_config(cfg, STATIONS_BY_ID)
    assert any("start_hour" in e for e in errors)


def test_merge_with_defaults_preserves_unset_fields():
    merged = merge_with_defaults({"brightness": 50})
    assert merged["brightness"] == 50
    assert merged["display_mode"] == DEFAULT_CONFIG["display_mode"]
    assert merged["night_dimming"] == DEFAULT_CONFIG["night_dimming"]


def test_merge_with_defaults_partial_night_dimming():
    merged = merge_with_defaults({"night_dimming": {"enabled": True}})
    assert merged["night_dimming"]["enabled"] is True
    assert merged["night_dimming"]["start_hour"] == DEFAULT_CONFIG["night_dimming"]["start_hour"]


def test_load_config_returns_defaults_when_file_missing(tmp_path):
    cfg = load_config(tmp_path / "does_not_exist.json")
    assert cfg == DEFAULT_CONFIG


def test_save_then_load_roundtrip(tmp_path):
    path = tmp_path / "dev_config.json"
    cfg = valid_config(brightness=42)
    save_config(path, cfg)
    loaded = load_config(path)
    assert loaded["brightness"] == 42
    assert loaded["stations"] == cfg["stations"]
