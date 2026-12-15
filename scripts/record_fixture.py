#!/usr/bin/env python3
"""Records a live MTA GTFS-Realtime feed to tests/fixtures/gtfs/<name>.pb so
Python and (in Phase 5+) C++ decoder tests can both run against real,
previously-observed payloads without hitting the network.

Usage:
    python3 scripts/record_fixture.py ace
    python3 scripts/record_fixture.py numbered --out tests/fixtures/gtfs/numbered_rush_hour.pb
"""
import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "simulator"))
from gtfs_client import fetch_feed_bytes  # noqa: E402
from gtfs_feeds import FEEDS  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_OUT_DIR = ROOT / "tests" / "fixtures" / "gtfs"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("feed", choices=sorted(FEEDS.keys()), help="feed name, see simulator/gtfs_feeds.py")
    parser.add_argument("--out", type=Path, default=None, help="output .pb path (default: tests/fixtures/gtfs/<feed>.pb)")
    args = parser.parse_args()

    out_path = args.out or (DEFAULT_OUT_DIR / f"{args.feed}.pb")
    out_path.parent.mkdir(parents=True, exist_ok=True)

    print(f"Fetching live feed {args.feed!r} ...")
    raw = fetch_feed_bytes(args.feed)
    out_path.write_bytes(raw)
    print(f"Wrote {out_path} ({len(raw)} bytes)")


if __name__ == "__main__":
    main()
