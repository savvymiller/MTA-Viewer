import {
  createFrameBuffer,
  renderFrame,
  applyBrightness,
  MATRIX_WIDTH,
  MATRIX_HEIGHT,
} from "./render_core.js";
import { DEMO_SCENARIOS } from "./simulated_data.js";

const canvas = document.getElementById("matrix-canvas");
const ctx = canvas.getContext("2d");

const ui = {
  layoutId: "arrival_board",
  brightness: 0.8,
  scrollSpeedPxPerSec: 20,
  dataSource: "simulated",
  scenarioIndex: 0,
  scrollOffset: 0,
};

let layouts = null;
let lastFrameTime = performance.now();
let lastLiveFetch = 0;
const LIVE_POLL_INTERVAL_MS = 5000;

let liveState = {
  ok: false,
  arrivals: [],
  station: null,
  error: null,
};

async function loadLayouts() {
  const res = await fetch("layouts.json");
  layouts = await res.json();
}

function setBadge(kind, text) {
  const badge = document.getElementById("source-badge");
  badge.className = `badge badge-${kind}`;
  badge.textContent = text;
}

function nycNow() {
  const now = new Date();
  const time = new Intl.DateTimeFormat("en-US", {
    timeZone: "America/New_York",
    hour: "2-digit",
    minute: "2-digit",
    hour12: false,
  }).format(now);
  const date = new Intl.DateTimeFormat("en-US", {
    timeZone: "America/New_York",
    weekday: "short",
    month: "short",
    day: "numeric",
  }).format(now).toUpperCase().replace(",", "");
  return { time, date };
}

async function pollLiveData(timestampMs) {
  if (timestampMs - lastLiveFetch < LIVE_POLL_INTERVAL_MS) return;
  lastLiveFetch = timestampMs;
  try {
    const res = await fetch("/api/arrivals");
    if (!res.ok) throw new Error(`HTTP ${res.status}`);
    const body = await res.json();
    if (body.source !== "live") {
      throw new Error("backend did not tag response as live");
    }
    liveState = { ok: true, arrivals: body.arrivals ?? [], station: body.station ?? null, error: null };
    document.getElementById("last-update").textContent = `Updated ${new Date().toLocaleTimeString()}`;
  } catch (err) {
    liveState = { ok: false, arrivals: [], station: null, error: err.message };
  }
}

function buildState() {
  const { time, date } = nycNow();

  if (ui.dataSource === "live") {
    if (!liveState.ok) {
      setBadge("error", "SOURCE: UNAVAILABLE");
      document.getElementById("status-text").textContent =
        liveState.error
          ? `Live data unavailable (${liveState.error}). Run simulator/sim_server.py to test live integration.`
          : "Waiting for live data...";
      return {
        mode: "status",
        status: {
          severity: "error",
          icon: "!",
          message: "LIVE DATA",
          submessage: "UNAVAILABLE",
        },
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
    source: "simulated",
  };
}

function drawMatrix(fb) {
  const dpr = window.devicePixelRatio || 1;
  const cssWidth = canvas.clientWidth || 640;
  // Don't rely on the CSS `aspect-ratio` box-sizing algorithm for a replaced
  // element like <canvas> - set the rendered height explicitly so the 2:1
  // physical panel ratio (64x32) is exact regardless of browser quirks.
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
  ui.scrollOffset += ui.scrollSpeedPxPerSec * dtSec;

  if (ui.dataSource === "live") {
    pollLiveData(nowMs);
  }

  if (layouts) {
    const state = buildState();
    // An API failure overrides whatever layout the user picked: never show a
    // half-populated arrival board or single-train view when there's no data.
    const effectiveLayout = state.mode === "status" ? layouts.status : layouts[ui.layoutId];
    const fb = createFrameBuffer();
    renderFrame(fb, state, effectiveLayout);
    drawMatrix(applyBrightness(fb, ui.brightness));
  }

  requestAnimationFrame(tick);
}

function wireControls() {
  document.getElementById("layout-select").addEventListener("change", (e) => {
    ui.layoutId = e.target.value;
  });

  const brightnessSlider = document.getElementById("brightness-slider");
  const brightnessOut = document.getElementById("brightness-out");
  brightnessSlider.addEventListener("input", (e) => {
    ui.brightness = Number(e.target.value) / 100;
    brightnessOut.textContent = `${e.target.value}%`;
  });

  const scrollSlider = document.getElementById("scroll-speed-slider");
  const scrollOut = document.getElementById("scroll-speed-out");
  scrollSlider.addEventListener("input", (e) => {
    ui.scrollSpeedPxPerSec = Number(e.target.value);
    scrollOut.textContent = `${e.target.value} px/s`;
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
}

async function main() {
  await loadLayouts();
  wireControls();
  requestAnimationFrame(tick);
}

main();
