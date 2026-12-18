import {
  createFrameBuffer,
  renderFrame,
  applyBrightness,
  ROUTE_COLORS,
  MATRIX_WIDTH,
  MATRIX_HEIGHT,
} from "./render_core.js";
import { DEMO_SCENARIOS } from "./simulated_data.js";

const canvas = document.getElementById("matrix-canvas");
const ctx = canvas.getContext("2d");

// Mirrors simulator/config_schema.py's DEFAULT_CONFIG - keep in sync.
const CLIENT_DEFAULT_CONFIG = {
  stations: [],
  display_mode: "arrival_board",
  num_arrivals: 3,
  brightness: 80,
  text_color: "#FFFFFF",
  scroll_speed: 20,
  rotation_interval_sec: 10,
  clock_enabled: true,
  night_dimming: { enabled: false, start_hour: 23, end_hour: 6, dim_brightness: 20 },
};

const ui = {
  dataSource: "simulated",
  scenarioIndex: 0,
  scrollOffset: 0,
  activeStationIndex: 0,
  rotationElapsedSec: 0,
  config: structuredClone(CLIENT_DEFAULT_CONFIG),
  backendReachable: false,
};

let layouts = null;
let allStations = [];
let allStationsById = new Map();
let lastFrameTime = performance.now();
let lastLiveFetch = 0;
let lastStatusFetch = 0;
const LIVE_POLL_INTERVAL_MS = 5000;
const STATUS_POLL_INTERVAL_MS = 10000;

let liveState = { ok: false, arrivals: [], station: null, error: null };

async function loadLayouts() {
  const res = await fetch("layouts.json");
  layouts = await res.json();
}

async function loadAllStations() {
  try {
    const res = await fetch("/api/stations");
    if (!res.ok) throw new Error(`HTTP ${res.status}`);
    const body = await res.json();
    allStations = body.stations;
    allStationsById = new Map(allStations.map((s) => [s.complex_id, s]));
  } catch {
    allStations = [];
    allStationsById = new Map();
    const input = document.getElementById("station-search-input");
    input.placeholder = "Backend unreachable - start simulator/sim_server.py";
    input.disabled = true;
  }
}

async function loadConfig() {
  try {
    const res = await fetch("/api/config");
    if (!res.ok) throw new Error(`HTTP ${res.status}`);
    const body = await res.json();
    ui.config = { ...structuredClone(CLIENT_DEFAULT_CONFIG), ...body };
    ui.backendReachable = true;
  } catch {
    ui.config = structuredClone(CLIENT_DEFAULT_CONFIG);
    ui.backendReachable = false;
    document.getElementById("save-status").textContent =
      "No backend reachable - changes will preview but won't be saved.";
  }
  syncControlsFromConfig();
}

async function saveConfig() {
  const statusEl = document.getElementById("save-status");
  try {
    const res = await fetch("/api/config", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify(ui.config),
    });
    const body = await res.json();
    if (!res.ok) {
      statusEl.textContent = `Not saved: ${(body.errors ?? ["unknown error"]).join("; ")}`;
      statusEl.style.color = "var(--error)";
      return;
    }
    ui.config = { ...structuredClone(CLIENT_DEFAULT_CONFIG), ...body };
    syncControlsFromConfig();
    statusEl.textContent = `Saved at ${new Date().toLocaleTimeString()}`;
    statusEl.style.color = "var(--ok)";
  } catch {
    statusEl.textContent = "Could not reach the backend to save.";
    statusEl.style.color = "var(--error)";
  }
}

function syncControlsFromConfig() {
  const c = ui.config;
  document.getElementById("layout-select").value = c.display_mode;
  document.getElementById("brightness-slider").value = c.brightness;
  document.getElementById("brightness-out").textContent = `${c.brightness}%`;
  document.getElementById("scroll-speed-slider").value = c.scroll_speed;
  document.getElementById("scroll-speed-out").textContent = `${c.scroll_speed} px/s`;
  document.getElementById("num-arrivals-select").value = String(c.num_arrivals);
  document.getElementById("text-color-input").value = c.text_color;
  document.getElementById("rotation-interval-input").value = c.rotation_interval_sec;
  document.getElementById("clock-enabled-input").checked = c.clock_enabled;
  document.getElementById("night-dimming-enabled-input").checked = c.night_dimming.enabled;
  document.getElementById("night-start-hour-select").value = String(c.night_dimming.start_hour);
  document.getElementById("night-end-hour-select").value = String(c.night_dimming.end_hour);
  document.getElementById("night-brightness-input").value = c.night_dimming.dim_brightness;
  document.getElementById("night-brightness-out").textContent = `${c.night_dimming.dim_brightness}%`;

  updateClockOptionVisibility();
  renderConfiguredStationsList();
}

function updateClockOptionVisibility() {
  const select = document.getElementById("layout-select");
  const clockOption = select.querySelector('option[value="clock"]');
  clockOption.hidden = !ui.config.clock_enabled;
  if (!ui.config.clock_enabled && ui.config.display_mode === "clock") {
    ui.config.display_mode = "arrival_board";
    select.value = "arrival_board";
  }
}

function renderConfiguredStationsList() {
  const container = document.getElementById("configured-stations-list");
  container.innerHTML = "";
  ui.config.stations.forEach((entry, index) => {
    const station = allStationsById.get(entry.complex_id);
    const row = document.createElement("div");
    row.className = "station-row";

    const header = document.createElement("div");
    header.className = "station-row-header";
    header.innerHTML = `<span>${station ? station.name : entry.complex_id}</span>`;
    const removeBtn = document.createElement("button");
    removeBtn.className = "icon-btn";
    removeBtn.textContent = "Remove";
    removeBtn.addEventListener("click", () => {
      ui.config.stations.splice(index, 1);
      renderConfiguredStationsList();
    });
    header.appendChild(removeBtn);
    row.appendChild(header);

    if (station) {
      const routesDiv = document.createElement("div");
      routesDiv.className = "station-row-routes";
      for (const route of station.routes) {
        const chip = document.createElement("span");
        chip.className = "route-chip" + (entry.routes.includes(route) ? " selected" : "");
        chip.textContent = route;
        chip.style.background = ROUTE_COLORS[route] ?? "#8E8E93";
        chip.addEventListener("click", () => {
          const i = entry.routes.indexOf(route);
          if (i >= 0) {
            if (entry.routes.length > 1) entry.routes.splice(i, 1); // keep at least one route selected
          } else {
            entry.routes.push(route);
          }
          renderConfiguredStationsList();
        });
        routesDiv.appendChild(chip);
      }
      row.appendChild(routesDiv);
    }

    const footer = document.createElement("div");
    footer.className = "station-row-footer";
    const directionSelect = document.createElement("select");
    for (const [value, label] of [["both", "Both directions"], ["N", "Uptown/Northbound"], ["S", "Downtown/Southbound"]]) {
      const opt = document.createElement("option");
      opt.value = value;
      opt.textContent = label;
      if (entry.direction === value) opt.selected = true;
      directionSelect.appendChild(opt);
    }
    directionSelect.addEventListener("change", (e) => {
      entry.direction = e.target.value;
    });
    footer.appendChild(directionSelect);
    row.appendChild(footer);

    container.appendChild(row);
  });
}

function addStation(complexId) {
  if (ui.config.stations.some((s) => s.complex_id === complexId)) return;
  const station = allStationsById.get(complexId);
  if (!station) return;
  ui.config.stations.push({ complex_id: complexId, routes: [...station.routes], direction: "both" });
  renderConfiguredStationsList();
  document.getElementById("station-search-input").value = "";
  document.getElementById("station-search-results").hidden = true;
}

function wireStationSearch() {
  const input = document.getElementById("station-search-input");
  const resultsEl = document.getElementById("station-search-results");
  input.addEventListener("input", () => {
    const q = input.value.trim().toLowerCase();
    if (!q) {
      resultsEl.hidden = true;
      resultsEl.innerHTML = "";
      return;
    }
    const matches = allStations.filter((s) => s.name.toLowerCase().includes(q)).slice(0, 8);
    resultsEl.innerHTML = "";
    for (const s of matches) {
      const item = document.createElement("div");
      item.className = "search-result-item";
      item.textContent = `${s.name} (${s.routes.join(" ")})`;
      item.addEventListener("click", () => addStation(s.complex_id));
      resultsEl.appendChild(item);
    }
    resultsEl.hidden = matches.length === 0;
  });
}

function setBadge(kind, text) {
  const badge = document.getElementById("source-badge");
  badge.className = `badge badge-${kind}`;
  badge.textContent = text;
}

function nycParts() {
  const now = new Date();
  const hourStr = new Intl.DateTimeFormat("en-US", {
    timeZone: "America/New_York", hour: "2-digit", hour12: false,
  }).format(now);
  const time = new Intl.DateTimeFormat("en-US", {
    timeZone: "America/New_York", hour: "2-digit", minute: "2-digit", hour12: false,
  }).format(now);
  const date = new Intl.DateTimeFormat("en-US", {
    timeZone: "America/New_York", weekday: "short", month: "short", day: "numeric",
  }).format(now).toUpperCase().replace(",", "");
  return { hour: parseInt(hourStr, 10) % 24, time, date };
}

function isNightNow(hour) {
  const { enabled, start_hour, end_hour } = ui.config.night_dimming;
  if (!enabled) return false;
  if (start_hour === end_hour) return false;
  if (start_hour < end_hour) return hour >= start_hour && hour < end_hour;
  return hour >= start_hour || hour < end_hour; // wraps past midnight
}

function effectiveBrightness(hour) {
  if (isNightNow(hour)) return ui.config.night_dimming.dim_brightness / 100;
  return ui.config.brightness / 100;
}

async function pollLiveData(timestampMs) {
  if (timestampMs - lastLiveFetch < LIVE_POLL_INTERVAL_MS) return;
  lastLiveFetch = timestampMs;

  if (ui.config.stations.length === 0) {
    liveState = { ok: false, arrivals: [], station: null, error: "no stations configured" };
    return;
  }
  const entry = ui.config.stations[ui.activeStationIndex % ui.config.stations.length];
  const params = new URLSearchParams({
    station: entry.complex_id,
    routes: entry.routes.join(","),
    direction: entry.direction,
    limit: String(ui.config.num_arrivals),
  });
  try {
    const res = await fetch(`/api/arrivals?${params}`);
    if (!res.ok) throw new Error(`HTTP ${res.status}`);
    const body = await res.json();
    if (body.source !== "live") throw new Error(body.error ?? "backend did not tag response as live");
    liveState = { ok: true, arrivals: body.arrivals ?? [], station: body.station ?? null, error: null };
    document.getElementById("last-update").textContent = `Updated ${new Date().toLocaleTimeString()}`;
  } catch (err) {
    liveState = { ok: false, arrivals: [], station: null, error: err.message };
  }
}

async function pollDeviceStatus(timestampMs) {
  if (timestampMs - lastStatusFetch < STATUS_POLL_INTERVAL_MS) return;
  lastStatusFetch = timestampMs;
  const el = document.getElementById("device-status");
  try {
    const res = await fetch("/api/status");
    if (!res.ok) throw new Error(`HTTP ${res.status}`);
    const s = await res.json();
    const lastUpdate = s.last_mta_update ? new Date(s.last_mta_update * 1000).toLocaleTimeString() : "never";
    const uptimeMin = Math.floor(s.uptime_sec / 60);
    el.innerHTML = `<dl class="device-status">
      <dt>Wi-Fi</dt><dd>${s.wifi.connected ? `Connected (${s.wifi.ssid})` : "Disconnected"}</dd>
      <dt>IP address</dt><dd>${s.ip}</dd>
      <dt>Last MTA update</dt><dd>${lastUpdate}</dd>
      <dt>Firmware</dt><dd>${s.firmware_version}</dd>
      <dt>Uptime</dt><dd>${uptimeMin} min</dd>
    </dl>`;
  } catch {
    el.textContent = "Backend unreachable - start simulator/sim_server.py to see device status.";
  }
}

function advanceRotation(dtSec) {
  if (ui.config.stations.length <= 1) return;
  ui.rotationElapsedSec += dtSec;
  if (ui.rotationElapsedSec >= ui.config.rotation_interval_sec) {
    ui.rotationElapsedSec = 0;
    ui.activeStationIndex = (ui.activeStationIndex + 1) % ui.config.stations.length;
    lastLiveFetch = 0; // fetch the newly-active station immediately
  }
}

function buildState() {
  const { time, date } = nycParts();

  if (ui.dataSource === "live") {
    if (!liveState.ok) {
      setBadge("error", "SOURCE: UNAVAILABLE");
      document.getElementById("status-text").textContent = liveState.error
        ? `Live data unavailable (${liveState.error}).`
        : "Waiting for live data...";
      return {
        mode: "status",
        status: { severity: "error", icon: "!", message: "LIVE DATA", submessage: "UNAVAILABLE" },
        clock: { time, date },
        source: "error",
      };
    }
    setBadge("live", "SOURCE: LIVE");
    document.getElementById("status-text").textContent = `Live arrivals for ${liveState.station?.name ?? "selected station"}.`;
    return {
      station: liveState.station,
      arrivals: liveState.arrivals,
      clock: { time, date },
      scroll_offset: ui.scrollOffset,
      text_color: ui.config.text_color,
      source: "live",
    };
  }

  setBadge("simulated", "SOURCE: SIMULATED");
  const scenario = DEMO_SCENARIOS[ui.scenarioIndex % DEMO_SCENARIOS.length];
  document.getElementById("status-text").textContent = `Rendering simulated demo data for ${scenario.station}.`;
  document.getElementById("last-update").textContent = "";
  return {
    station: { name: scenario.station },
    arrivals: scenario.arrivals,
    clock: { time, date },
    scroll_offset: ui.scrollOffset,
    text_color: ui.config.text_color,
    source: "simulated",
  };
}

function drawMatrix(fb) {
  const dpr = window.devicePixelRatio || 1;
  const cssWidth = canvas.clientWidth || 640;
  canvas.style.height = `${cssWidth / 2}px`;
  const cellSize = cssWidth / MATRIX_WIDTH;
  const targetWidth = Math.round(cssWidth * dpr);
  const targetHeight = Math.round((cssWidth / 2) * dpr);
  if (canvas.width !== targetWidth || canvas.height !== targetHeight) {
    canvas.width = targetWidth;
    canvas.height = targetHeight;
  }
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  ctx.fillStyle = "#000";
  ctx.fillRect(0, 0, cssWidth, cssWidth / 2);

  const radius = cellSize * 0.38;
  for (let y = 0; y < MATRIX_HEIGHT; y++) {
    for (let x = 0; x < MATRIX_WIDTH; x++) {
      const i = (y * MATRIX_WIDTH + x) * 3;
      const r = fb[i], g = fb[i + 1], b = fb[i + 2];
      const cx = x * cellSize + cellSize / 2;
      const cy = y * cellSize + cellSize / 2;
      const lit = r > 2 || g > 2 || b > 2;
      ctx.beginPath();
      ctx.arc(cx, cy, radius, 0, Math.PI * 2);
      ctx.fillStyle = lit ? `rgb(${r},${g},${b})` : "rgba(255,255,255,0.045)";
      ctx.fill();
    }
  }
}

function tick(nowMs) {
  const dtSec = Math.min((nowMs - lastFrameTime) / 1000, 0.25);
  lastFrameTime = nowMs;
  ui.scrollOffset += ui.config.scroll_speed * dtSec;

  if (ui.dataSource === "live") {
    advanceRotation(dtSec);
    pollLiveData(nowMs);
  }
  pollDeviceStatus(nowMs); // device/backend health is independent of the arrival data-source toggle

  if (layouts) {
    const state = buildState();
    const effectiveLayout = state.mode === "status" ? layouts.status : layouts[ui.config.display_mode];
    const fb = createFrameBuffer();
    renderFrame(fb, state, effectiveLayout);
    const { hour } = nycParts();
    drawMatrix(applyBrightness(fb, effectiveBrightness(hour)));
  }

  requestAnimationFrame(tick);
}

function populateHourSelects() {
  for (const id of ["night-start-hour-select", "night-end-hour-select"]) {
    const select = document.getElementById(id);
    for (let h = 0; h < 24; h++) {
      const opt = document.createElement("option");
      opt.value = String(h);
      opt.textContent = `${String(h).padStart(2, "0")}:00`;
      select.appendChild(opt);
    }
  }
}

function wireControls() {
  document.getElementById("layout-select").addEventListener("change", (e) => {
    ui.config.display_mode = e.target.value;
  });

  const brightnessSlider = document.getElementById("brightness-slider");
  const brightnessOut = document.getElementById("brightness-out");
  brightnessSlider.addEventListener("input", (e) => {
    ui.config.brightness = Number(e.target.value);
    brightnessOut.textContent = `${e.target.value}%`;
  });

  const scrollSlider = document.getElementById("scroll-speed-slider");
  const scrollOut = document.getElementById("scroll-speed-out");
  scrollSlider.addEventListener("input", (e) => {
    ui.config.scroll_speed = Number(e.target.value);
    scrollOut.textContent = `${e.target.value} px/s`;
  });

  document.getElementById("num-arrivals-select").addEventListener("change", (e) => {
    ui.config.num_arrivals = Number(e.target.value);
  });
  document.getElementById("text-color-input").addEventListener("input", (e) => {
    ui.config.text_color = e.target.value.toUpperCase();
  });
  document.getElementById("rotation-interval-input").addEventListener("change", (e) => {
    ui.config.rotation_interval_sec = Number(e.target.value);
  });
  document.getElementById("clock-enabled-input").addEventListener("change", (e) => {
    ui.config.clock_enabled = e.target.checked;
    updateClockOptionVisibility();
  });

  document.getElementById("night-dimming-enabled-input").addEventListener("change", (e) => {
    ui.config.night_dimming.enabled = e.target.checked;
  });
  document.getElementById("night-start-hour-select").addEventListener("change", (e) => {
    ui.config.night_dimming.start_hour = Number(e.target.value);
  });
  document.getElementById("night-end-hour-select").addEventListener("change", (e) => {
    ui.config.night_dimming.end_hour = Number(e.target.value);
  });
  const nightBrightnessSlider = document.getElementById("night-brightness-input");
  const nightBrightnessOut = document.getElementById("night-brightness-out");
  nightBrightnessSlider.addEventListener("input", (e) => {
    ui.config.night_dimming.dim_brightness = Number(e.target.value);
    nightBrightnessOut.textContent = `${e.target.value}%`;
  });

  document.getElementById("save-config-btn").addEventListener("click", saveConfig);

  document.getElementById("restart-btn").addEventListener("click", async () => {
    if (!window.confirm("Restart the device?")) return;
    try {
      await fetch("/api/restart", { method: "POST" });
      document.getElementById("device-status").textContent = "Restart requested.";
    } catch {
      document.getElementById("device-status").textContent = "Could not reach the backend to restart.";
    }
  });

  document.querySelectorAll('input[name="data-source"]').forEach((radio) => {
    radio.addEventListener("change", (e) => {
      if (e.target.checked) {
        ui.dataSource = e.target.value;
        lastLiveFetch = 0;
        document.getElementById("simulated-controls").style.display =
          ui.dataSource === "simulated" ? "flex" : "none";
      }
    });
  });

  document.getElementById("next-scenario-btn").addEventListener("click", () => {
    ui.scenarioIndex = (ui.scenarioIndex + 1) % DEMO_SCENARIOS.length;
  });

  wireStationSearch();
}

async function main() {
  populateHourSelects();
  await loadLayouts();
  // loadAllStations() (fetches the full station list, used to resolve names
  // and route chips) and loadConfig() (fetches saved config and renders the
  // configured-stations list immediately) run concurrently for speed, but
  // that's a race: if loadConfig's response lands first, that first render
  // happens before allStationsById is populated, falling back to raw
  // complex_id text with no route chips until something re-renders the list
  // later (e.g. clicking Save). Re-rendering once both are guaranteed done
  // fixes the initial display without giving up the parallel fetch.
  await Promise.all([loadAllStations(), loadConfig()]);
  renderConfiguredStationsList();
  wireControls();
  requestAnimationFrame(tick);
}

main();
