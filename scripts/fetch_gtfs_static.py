#!/usr/bin/env python3
"""Downloads and caches the static GTFS subway data used by scripts/gen_stations.py.

Two sources:
  - MTA's official static GTFS zip (stops, routes, trips, stop_times)
  - NY State's "MTA Subway Stations and Complexes" reference dataset (station
    complex grouping + borough, which the bare GTFS feed doesn't include)

Caches to scripts/.gtfs_cache/ (gitignored). Re-run with --force to refresh.
"""
import argparse
import io
import urllib.request
import zipfile
from pathlib import Path

GTFS_STATIC_URL = "https://rrgtfsfeeds.s3.amazonaws.com/gtfs_subway.zip"
COMPLEXES_CSV_URL = "https://data.ny.gov/api/v3/views/5f5g-n3cz/export.csv?accessType=DOWNLOAD"

CACHE_DIR = Path(__file__).resolve().parent / ".gtfs_cache"
GTFS_FILES_NEEDED = ["stops.txt", "routes.txt", "trips.txt", "stop_times.txt"]


def _download(url: str, dest: Path, timeout: int = 60) -> None:
    req = urllib.request.Request(url, headers={"User-Agent": "subway-display-dev/1.0"})
    with urllib.request.urlopen(req, timeout=timeout) as resp:
        dest.write_bytes(resp.read())


def ensure_gtfs_static(force: bool = False) -> Path:
    CACHE_DIR.mkdir(parents=True, exist_ok=True)
    extract_dir = CACHE_DIR / "gtfs_subway"
    if not force and all((extract_dir / f).exists() for f in GTFS_FILES_NEEDED):
        return extract_dir

    print(f"Downloading static GTFS from {GTFS_STATIC_URL} ...")
    zip_path = CACHE_DIR / "gtfs_subway.zip"
    _download(GTFS_STATIC_URL, zip_path)
    extract_dir.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(zip_path) as zf:
        for name in GTFS_FILES_NEEDED:
            zf.extract(name, extract_dir)
    print(f"Extracted to {extract_dir}")
    return extract_dir


def ensure_complexes_csv(force: bool = False) -> Path:
    CACHE_DIR.mkdir(parents=True, exist_ok=True)
    dest = CACHE_DIR / "stations_and_complexes.csv"
    if not force and dest.exists():
        return dest
    print(f"Downloading station complexes dataset from {COMPLEXES_CSV_URL} ...")
    _download(COMPLEXES_CSV_URL, dest)
    return dest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--force", action="store_true", help="re-download even if cached")
    args = parser.parse_args()

    gtfs_dir = ensure_gtfs_static(force=args.force)
    complexes_csv = ensure_complexes_csv(force=args.force)
    print(f"GTFS static data: {gtfs_dir}")
    print(f"Complexes CSV:    {complexes_csv}")


if __name__ == "__main__":
    main()
