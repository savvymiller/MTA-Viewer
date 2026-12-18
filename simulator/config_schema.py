"""The device configuration schema: defaults, validation, and persistence.

This mirrors what the ESP32 firmware will store in Preferences/NVS (Phase 6) -
keep the key names and value ranges here in sync with src/config/settings.cpp
once that exists, so POST /api/config behaves identically on both the
simulator and the real device.
"""
from __future__ import annotations

import json
import re
from pathlib import Path

VALID_DISPLAY_MODES = {"arrival_board", "single_train", "clock"}
VALID_DESTINATION_STYLES = {"terminal", "direction"}
VALID_DIRECTIONS = {"both", "N", "S"}
HEX_COLOR_RE = re.compile(r"^#[0-9A-Fa-f]{6}$")

DEFAULT_CONFIG = {
    "stations": [],
    "display_mode": "arrival_board",
    "destination_style": "terminal",
    "num_arrivals": 3,
    "brightness": 80,
    "text_color": "#FFFFFF",
    "scroll_speed": 20,
    "rotation_interval_sec": 10,
    "clock_enabled": True,
    "night_dimming": {
        "enabled": False,
        "start_hour": 23,
        "end_hour": 6,
        "dim_brightness": 20,
    },
}


class ConfigValidationError(Exception):
    def __init__(self, errors: list[str]):
        super().__init__("; ".join(errors))
        self.errors = errors


def _validate_station_entry(entry, index: int, stations_by_id: dict, errors: list[str]):
    if not isinstance(entry, dict):
        errors.append(f"stations[{index}] must be an object")
        return
    complex_id = entry.get("complex_id")
    if complex_id not in stations_by_id:
        errors.append(f"stations[{index}].complex_id {complex_id!r} is not a known station")
        return
    station = stations_by_id[complex_id]

    routes = entry.get("routes")
    if not isinstance(routes, list) or not routes:
        errors.append(f"stations[{index}].routes must be a non-empty list")
    else:
        unknown = set(routes) - set(station["routes"])
        if unknown:
            errors.append(f"stations[{index}].routes {sorted(unknown)} do not serve {station['name']!r}")

    direction = entry.get("direction", "both")
    if direction not in VALID_DIRECTIONS:
        errors.append(f"stations[{index}].direction must be one of {sorted(VALID_DIRECTIONS)}")


def validate_config(candidate: dict, stations_by_id: dict) -> tuple[dict, list[str]]:
    """Validates a full (already-merged-with-defaults) config dict.

    Returns (cleaned_config, errors). cleaned_config is only meaningful when
    errors is empty - callers must not persist a config with validation errors.
    """
    errors: list[str] = []

    stations = candidate.get("stations")
    if not isinstance(stations, list):
        errors.append("stations must be a list")
    else:
        for i, entry in enumerate(stations):
            _validate_station_entry(entry, i, stations_by_id, errors)

    if candidate.get("display_mode") not in VALID_DISPLAY_MODES:
        errors.append(f"display_mode must be one of {sorted(VALID_DISPLAY_MODES)}")

    if candidate.get("destination_style") not in VALID_DESTINATION_STYLES:
        errors.append(f"destination_style must be one of {sorted(VALID_DESTINATION_STYLES)}")

    num_arrivals = candidate.get("num_arrivals")
    if not isinstance(num_arrivals, int) or not (1 <= num_arrivals <= 3):
        errors.append("num_arrivals must be an integer between 1 and 3")

    brightness = candidate.get("brightness")
    if not isinstance(brightness, int) or not (0 <= brightness <= 100):
        errors.append("brightness must be an integer between 0 and 100")

    text_color = candidate.get("text_color")
    if not isinstance(text_color, str) or not HEX_COLOR_RE.match(text_color):
        errors.append("text_color must be a '#RRGGBB' hex string")

    scroll_speed = candidate.get("scroll_speed")
    if not isinstance(scroll_speed, (int, float)) or not (0 <= scroll_speed <= 60):
        errors.append("scroll_speed must be a number between 0 and 60")

    rotation_interval = candidate.get("rotation_interval_sec")
    if not isinstance(rotation_interval, int) or not (5 <= rotation_interval <= 300):
        errors.append("rotation_interval_sec must be an integer between 5 and 300")

    if not isinstance(candidate.get("clock_enabled"), bool):
        errors.append("clock_enabled must be a boolean")

    night = candidate.get("night_dimming")
    if not isinstance(night, dict):
        errors.append("night_dimming must be an object")
    else:
        if not isinstance(night.get("enabled"), bool):
            errors.append("night_dimming.enabled must be a boolean")
        for key in ("start_hour", "end_hour"):
            v = night.get(key)
            if not isinstance(v, int) or not (0 <= v <= 23):
                errors.append(f"night_dimming.{key} must be an integer between 0 and 23")
        dim_brightness = night.get("dim_brightness")
        if not isinstance(dim_brightness, int) or not (0 <= dim_brightness <= 100):
            errors.append("night_dimming.dim_brightness must be an integer between 0 and 100")

    return candidate, errors


def merge_with_defaults(partial: dict) -> dict:
    merged = json.loads(json.dumps(DEFAULT_CONFIG))  # deep copy
    for key, value in partial.items():
        if key == "night_dimming" and isinstance(value, dict):
            merged["night_dimming"].update(value)
        else:
            merged[key] = value
    return merged


def load_config(path: Path) -> dict:
    if not path.exists():
        return json.loads(json.dumps(DEFAULT_CONFIG))
    return merge_with_defaults(json.loads(path.read_text()))


def save_config(path: Path, config: dict) -> None:
    path.write_text(json.dumps(config, indent=2) + "\n")
