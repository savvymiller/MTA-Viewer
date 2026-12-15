"""MTA GTFS-Realtime subway feed endpoints and the route -> feed mapping.

Confirmed against https://www.mta.info/developers (no API key currently required).
If any of these return 404/403 in the future, re-check that page - MTA has moved
this endpoint before (it used to require an x-api-key header, no longer does as
of this writing).
"""

FEED_BASE_URL = "https://api-endpoint.mta.info/Dataservice/mtagtfsfeeds"

# feed name -> (url suffix, routes carried by that feed)
FEEDS = {
    "ace": ("nyct%2Fgtfs-ace", ["A", "C", "E", "H"]),
    "bdfm": ("nyct%2Fgtfs-bdfm", ["B", "D", "F", "M"]),
    "g": ("nyct%2Fgtfs-g", ["G"]),
    "jz": ("nyct%2Fgtfs-jz", ["J", "Z"]),
    "l": ("nyct%2Fgtfs-l", ["L"]),
    "nqrw": ("nyct%2Fgtfs-nqrw", ["N", "Q", "R", "W"]),
    "numbered": ("nyct%2Fgtfs", ["1", "2", "3", "4", "5", "6", "6X", "GS", "FS"]),
    "7": ("nyct%2Fgtfs-7", ["7", "7X"]),
    "si": ("nyct%2Fgtfs-si", ["SI"]),
}

ROUTE_TO_FEED = {route: feed_name for feed_name, (_, routes) in FEEDS.items() for route in routes}


def feed_url(feed_name: str) -> str:
    suffix, _ = FEEDS[feed_name]
    return f"{FEED_BASE_URL}/{suffix}"


def feed_for_route(route_id: str) -> str | None:
    return ROUTE_TO_FEED.get(route_id.upper())
