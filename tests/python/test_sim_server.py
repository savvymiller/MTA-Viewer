"""Integration tests: spins up the real sim_server.py HTTP server on an
ephemeral port and exercises it exactly as a browser/firmware client would.
"""
import json
import threading
import urllib.error
import urllib.request

import pytest
import sim_server
from http.server import ThreadingHTTPServer


@pytest.fixture
def server(tmp_path, monkeypatch):
    monkeypatch.setattr(sim_server, "CONFIG_PATH", tmp_path / "dev_config.json")
    # Each test gets an isolated config file; station/stop caches are read-only
    # shared data (data/stations.json) so reusing the module-level cache is fine.
    httpd = ThreadingHTTPServer(("127.0.0.1", 0), sim_server.Handler)
    port = httpd.server_address[1]
    thread = threading.Thread(target=httpd.serve_forever, daemon=True)
    thread.start()
    try:
        yield f"http://127.0.0.1:{port}"
    finally:
        httpd.shutdown()
        thread.join(timeout=5)


def _get(base, path):
    try:
        with urllib.request.urlopen(f"{base}{path}", timeout=10) as resp:
            return resp.status, json.loads(resp.read())
    except urllib.error.HTTPError as e:
        return e.code, json.loads(e.read())


def _get_raw(base, path):
    with urllib.request.urlopen(f"{base}{path}", timeout=10) as resp:
        return resp.status, resp.read(), resp.headers.get("Content-Type")


def _post(base, path, body):
    data = json.dumps(body).encode("utf-8")
    req = urllib.request.Request(f"{base}{path}", data=data, method="POST",
                                  headers={"Content-Type": "application/json"})
    try:
        with urllib.request.urlopen(req, timeout=10) as resp:
            return resp.status, json.loads(resp.read())
    except urllib.error.HTTPError as e:
        return e.code, json.loads(e.read())


def test_get_config_returns_defaults(server):
    status, body = _get(server, "/api/config")
    assert status == 200
    assert body["display_mode"] == "arrival_board"
    assert body["stations"] == []


def test_post_config_valid_update_persists(server):
    status, body = _post(server, "/api/config", {
        "stations": [{"complex_id": "611", "routes": ["1", "2", "3"], "direction": "both"}],
        "brightness": 55,
    })
    assert status == 200
    assert body["brightness"] == 55

    status2, body2 = _get(server, "/api/config")
    assert status2 == 200
    assert body2["brightness"] == 55
    assert body2["stations"][0]["complex_id"] == "611"


def test_post_config_invalid_returns_400_with_errors(server):
    status, body = _post(server, "/api/config", {"brightness": 500})
    assert status == 400
    assert any("brightness" in e for e in body["errors"])


def test_post_config_unknown_station_rejected(server):
    status, body = _post(server, "/api/config", {
        "stations": [{"complex_id": "not-a-real-station", "routes": ["1"], "direction": "both"}],
    })
    assert status == 400


def test_get_stations_returns_full_list(server):
    status, body = _get(server, "/api/stations")
    assert status == 200
    assert len(body["stations"]) > 400


def test_get_stations_search_filters_by_name(server):
    status, body = _get(server, "/api/stations?q=times+sq")
    assert status == 200
    assert len(body["stations"]) >= 1
    assert all("times sq" in s["name"].lower() for s in body["stations"])


def test_get_arrivals_without_station_param_or_config_returns_400(server):
    status, body = _get(server, "/api/arrivals")
    assert status == 400
    assert "error" in body


def test_get_arrivals_for_real_station_returns_well_formed_response(server):
    # Network-dependent (hits the live MTA feed) but must never 500 regardless
    # of whether the feed call itself succeeds - a feed outage is a normal
    # runtime condition (source: "error"), not a server bug.
    status, body = _get(server, "/api/arrivals?station=294&routes=1&direction=both")
    assert status == 200
    assert body["source"] in ("live", "error")
    assert "arrivals" in body
    assert "generated_at" in body
    if body["source"] == "live":
        assert body["station"]["complex_id"] == "294"
        for a in body["arrivals"]:
            assert a["route"] == "1"
            assert a["minutes"] >= 0


def test_get_arrivals_unknown_station_404(server):
    status, body = _get(server, "/api/arrivals?station=nope&routes=1")
    assert status == 404


def test_get_status_shape(server):
    status, body = _get(server, "/api/status")
    assert status == 200
    assert body["firmware_version"] == "dev-simulator"
    assert "uptime_sec" in body
    assert "wifi" in body


def test_post_restart_acknowledges_without_crashing(server):
    status, body = _post(server, "/api/restart", {})
    assert status == 202
    assert body["restarting"] is True


def test_unknown_api_endpoint_404(server):
    status, body = _get(server, "/api/not-a-real-endpoint")
    assert status == 404


def test_static_index_html_served(server):
    status, raw, content_type = _get_raw(server, "/")
    assert status == 200
    assert content_type == "text/html"
    assert b"NYC Subway" in raw


def test_static_path_traversal_blocked(server):
    with pytest.raises(urllib.error.HTTPError) as exc_info:
        _get_raw(server, "/../README.md")
    assert exc_info.value.code in (403, 404)
