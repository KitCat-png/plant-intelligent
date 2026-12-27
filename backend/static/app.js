/**
 * Plant Intelligent — Frontend Dashboard Controller (Vanilla JS, zero frameworks).
 *
 * Responsibilities:
 *  - Polls the Flask REST API (/api/readings/latest, /history, /alerts) every 5 seconds.
 *  - Procedurally animates a 32x32 color pixel-art Tamagotchi on HTML5 Canvas (2 FPS).
 *  - Renders a custom HiDPI Canvas time-series chart with threshold guides & hover tooltips.
 *  - Tracks device freshness (Online / Stale / Offline) from the latest reading timestamp.
 */

// Visual palette and speech-bubble text for each mood string sent by the firmware
const MOOD_INFO = {
  FELIZ:      { color: '#246a44', border: '#58d68d', text: 'Estou feliz e confortável! Tudo nos valores certos.' },
  SEDE:       { color: '#8a5a10', border: '#ffd166', text: 'Tenho sede... dá-me um pouco de água por favor!' },
  ENCHARCADO: { color: '#15587a', border: '#4fc3f7', text: 'Glub glub... água a mais no vaso!' },
  CALOR:      { color: '#8f2424', border: '#ff6b6b', text: 'Ufa, está demasiado calor aqui!' },
  FRIO:       { color: '#264f7a', border: '#80d8ff', text: 'Brrr... está muito frio! Procura um sítio mais quente.' },
  NOITE:      { color: '#3c2d5e', border: '#b39ddb', text: 'Zzz... modo noite ativo. A descansar até haver luz.' },
};

// Chart configuration per metric; dashed `guides` mirror the exact firmware thresholds in config.h
const METRIC_META = {
  soil_pct: { label: 'Humidade do Solo', unit: '%',   color: '#58d68d', guides: [30, 85], minHint: 0, maxHint: 100 },
  temp:     { label: 'Temperatura',      unit: '°C',  color: '#ff6b6b', guides: [17, 27] },
  air_hum:  { label: 'Humidade do Ar',   unit: '%',   color: '#4fc3f7', guides: [], minHint: 0, maxHint: 100 },
  lux:      { label: 'Luminosidade',     unit: ' lx', color: '#ffd166', guides: [20] },
  pressure: { label: 'Pressão',          unit: ' hPa',color: '#b39ddb', guides: [] },
};

// Client-side UI state
let currentMood = 'FELIZ';
let lastTimestamp = null;   // Date object of the latest received packet (used for Online/Offline badge)
let animFrame = 0;          // Cyclic 0..7 frame counter driving the Tamagotchi animation
let activeMetric = 'soil_pct';
let activeHours = 24;
let historyData = [];       // Cached array from /api/readings/history
let plottedPoints = [];     // Screen-space {x, y, r, val} cache for mouse-hover tooltip hit testing

// --- SEGMENTED RETRO LED BARS ---

/** Populate a container element with 12 empty LED segment cells. */
function buildSegBar(elId) {
  const el = document.getElementById(elId);
  el.innerHTML = '';
  for (let i = 0; i < 12; i++) {
    const d = document.createElement('div');
    d.className = 'seg';
    el.appendChild(d);
  }
}

/** Light up a proportional number of segments (0..12) for `pct` (0..100) using `colorClass`. */
function updateSegBar(elId, pct, colorClass) {
  const segs = document.getElementById(elId).children;
  const lit = Math.max(0, Math.min(12, Math.round((pct / 100) * 12)));
  for (let i = 0; i < segs.length; i++) {
    segs[i].className = 'seg' + (i < lit ? ' ' + colorClass : '');
  }
}

// --- PROCEDURAL 32x32 PIXEL-ART TAMAGOTCHI RENDERER ---
// Drawn on a native 32x32 canvas and scaled up 6x in CSS (192x192) with `image-rendering: pixelated`.
const petCanvas = document.getElementById('petCanvas');
const pctx = petCanvas.getContext('2d');

/** Draw a crisp integer-aligned pixel rectangle on the 32x32 Tamagotchi canvas. */
function px(x, y, w, h, color) {
  pctx.fillStyle = color;
  pctx.fillRect(Math.round(x), Math.round(y), Math.round(w), Math.round(h));
}

/**
 * Render one frame `f` (0..7) of the animated potted-plant companion for `mood`.
 * Mirrors the 6 moods rendered on the hardware SSD1306 OLED, enhanced with color palettes.
 */
function drawTamagotchi(mood, f) {
  pctx.clearRect(0, 0, 32, 32);
  const bob = (mood === 'FELIZ' && f % 2 === 1) ? -1 : 0;           // Happy bounce
  const shiver = (mood === 'FRIO') ? (f % 2 === 0 ? -1 : 1) : 0;    // Cold horizontal shake
  const ox = shiver;
  const oy = bob;

  // Dynamic leaf color palette reflecting plant health and lighting
  let leafMain = '#58d68d';
  let leafDark = '#239b56';
  if (mood === 'SEDE')  { leafMain = '#c9b458'; leafDark = '#8a7424'; }
  if (mood === 'CALOR') { leafMain = '#9bd658'; leafDark = '#5b8a23'; }
  if (mood === 'FRIO')  { leafMain = '#7be3f5'; leafDark = '#3a9eb5'; }
  if (mood === 'NOITE') { leafMain = '#3ca370'; leafDark = '#1c5c3d'; }

  // Ground drop shadow
  px(8, 29, 16, 2, 'rgba(0,0,0,0.45)');

  // Stem and leaves (droop down by 1 px when thirsty or sleeping)
  const droop = (mood === 'SEDE' || mood === 'NOITE') ? 1 : 0;
  px(15 + ox, 9 + oy, 2, 5, leafDark);

  // Left leaf
  px(9 + ox, 6 + oy + droop, 5, 3, leafMain);
  px(10 + ox, 5 + oy + droop, 3, 1, leafMain);
  px(11 + ox, 8 + oy + droop, 4, 1, leafDark);

  // Right leaf
  px(18 + ox, 6 + oy + droop, 5, 3, leafMain);
  px(19 + ox, 5 + oy + droop, 3, 1, leafMain);
  px(17 + ox, 8 + oy + droop, 4, 1, leafDark);

  // Terracotta pot (shifts warmer/redder when overheating)
  const potRim = (mood === 'CALOR') ? '#e86f51' : '#d97742';
  const potBody = (mood === 'CALOR') ? '#d65a40' : '#c86432';
  const potShade = '#8c3d19';
  const outline = '#09120e';

  // Upper pot rim
  px(6 + ox, 13 + oy, 20, 4, outline);
  px(7 + ox, 14 + oy, 18, 2, potRim);

  // Main pot body + shading bands
  px(8 + ox, 17 + oy, 16, 11, outline);
  px(9 + ox, 17 + oy, 14, 10, potBody);
  px(9 + ox, 17 + oy, 14, 1, potShade);
  px(9 + ox, 25 + oy, 14, 2, potShade);

  // Mood-specific facial expressions and ambient particle animations
  const eyeY = 20 + oy;
  if (mood === 'FELIZ') {
    if (f % 4 === 3) {
      // Periodic blink
      px(11 + ox, eyeY, 3, 1, outline);
      px(18 + ox, eyeY, 3, 1, outline);
    } else {
      // Open glossy eyes with white specular dot
      px(12 + ox, eyeY, 2, 2, outline);
      px(18 + ox, eyeY, 2, 2, outline);
      px(12 + ox, eyeY, 1, 1, '#fff');
      px(18 + ox, eyeY, 1, 1, '#fff');
    }
    // Rosy cheeks + smile + floating yellow sparkles
    px(10 + ox, eyeY + 2, 2, 1, '#ff8fa3');
    px(20 + ox, eyeY + 2, 2, 1, '#ff8fa3');
    px(14 + ox, eyeY + 3, 4, 1, outline);
    px(13 + ox, eyeY + 2, 1, 1, outline);
    px(18 + ox, eyeY + 2, 1, 1, outline);

    const sp = f % 2;
    px(4, 6 + sp, 1, 3, '#ffd166'); px(3, 7 + sp, 3, 1, '#ffd166');
    px(27, 9 - sp, 1, 3, '#ffd166'); px(26, 10 - sp, 3, 1, '#ffd166');
  } else if (mood === 'SEDE') {
    // Open mouth + blinking water droplet request
    px(11 + ox, eyeY, 2, 2, outline);
    px(19 + ox, eyeY, 2, 2, outline);
    px(15 + ox, eyeY + 3, 2, 2, outline);
    if (f % 2 === 0) {
      px(26, 4, 1, 1, '#4fc3f7');
      px(25, 5, 3, 3, '#4fc3f7');
      px(26, 6, 1, 1, '#ffffff');
    }
  } else if (mood === 'ENCHARCADO') {
    // Distressed face + scrolling water waves at base + rising bubbles
    px(11 + ox, eyeY, 2, 1, outline); px(12 + ox, eyeY + 1, 1, 1, outline);
    px(19 + ox, eyeY, 2, 1, outline); px(19 + ox, eyeY + 1, 1, 1, outline);
    px(14 + ox, eyeY + 3, 4, 1, outline);
    const wave = f % 2;
    for (let x = 2; x < 30; x += 4) {
      px(x + wave, 27, 3, 3, '#4fc3f7');
      px(x + 2 - wave, 28, 2, 2, '#1e88e5');
    }
    px(5, 8 - wave * 2, 2, 2, '#81d4fa');
    px(25, 6 + wave * 2, 3, 3, '#4fc3f7');
    px(26, 7 + wave * 2, 1, 1, '#fff');
  } else if (mood === 'CALOR') {
    // Squinting eyes, panting tongue, falling sweat drop, and pulsing sun
    px(11 + ox, eyeY + 1, 3, 1, outline);
    px(18 + ox, eyeY + 1, 3, 1, outline);
    px(14 + ox, eyeY + 3, 4, 2, outline);
    px(15 + ox, eyeY + 4, 2, 1, '#ff8fa3');
    const dropY = 15 + (f % 3) * 2;
    px(23 + ox, dropY, 2, 3, '#4fc3f7');
    px(25, 3, 4, 4, '#ffd166');
    if (f % 2 === 0) {
      px(24, 4, 1, 2, '#ff6b6b');
      px(26, 8, 2, 1, '#ff6b6b');
    }
  } else if (mood === 'FRIO') {
    // Chattering teeth + alternating falling snowflakes
    px(12 + ox, eyeY, 2, 2, outline);
    px(18 + ox, eyeY, 2, 2, outline);
    px(13 + ox, eyeY + 3, 6, 1, outline);
    px(14 + ox, eyeY + 4, 1, 1, '#fff');
    px(17 + ox, eyeY + 4, 1, 1, '#fff');
    const fl = f % 2;
    px(4, 5 + fl * 2, 3, 1, '#e1f5fe'); px(5, 4 + fl * 2, 1, 3, '#e1f5fe');
    px(25, 8 - fl * 2, 3, 1, '#80d8ff'); px(26, 7 - fl * 2, 1, 3, '#80d8ff');
  } else {
    // NOITE: closed eyes, crescent moon, and bobbing purple "Z"
    px(11 + ox, eyeY + 1, 3, 1, outline);
    px(18 + ox, eyeY + 1, 3, 1, outline);
    px(15 + ox, eyeY + 3, 2, 1, outline);
    px(4, 4, 3, 4, '#ffd166');
    px(6, 5, 2, 2, '#0f1f18');
    const zy = 4 + (f % 2);
    px(24, zy, 4, 1, '#b39ddb');
    px(26, zy + 1, 1, 1, '#b39ddb');
    px(25, zy + 2, 1, 1, '#b39ddb');
    px(24, zy + 3, 4, 1, '#b39ddb');
  }
}

// --- TIMESTAMP FORMATTING & DEVICE FRESHNESS ---

/** Format an ISO-8601 timestamp into short `HH:MM` (used for chart X-axis ticks). */
function formatTimeShort(iso) {
  if (!iso) return '--:--';
  const d = new Date(iso);
  if (isNaN(d.getTime())) return iso;
  return d.toLocaleTimeString('pt-PT', { hour: '2-digit', minute: '2-digit' });
}

/** Format an ISO-8601 timestamp into `DD/MM, HH:MM:SS` (used in cards, tooltips, and alerts). */
function formatDateTime(iso) {
  if (!iso) return '--';
  const d = new Date(iso);
  if (isNaN(d.getTime())) return iso;
  return d.toLocaleString('pt-PT', { day: '2-digit', month: '2-digit', hour: '2-digit', minute: '2-digit', second: '2-digit' });
}

/**
 * Update the header connectivity LED and "last seen" pill based on elapsed seconds
 * since the last packet arrived: < 60 s = ONLINE, 60-299 s = STALE, >= 300 s = OFFLINE.
 */
function updateStatusBadge() {
  const led = document.getElementById('statusLed');
  const txt = document.getElementById('statusText');
  const seen = document.getElementById('lastSeen');

  if (!lastTimestamp) {
    led.className = 'led offline';
    txt.textContent = 'SEM DADOS';
    seen.textContent = 'AGUARDAR ESP-01S';
    return;
  }

  const diffSec = Math.max(0, Math.floor((Date.now() - lastTimestamp.getTime()) / 1000));
  if (diffSec < 60) {
    led.className = 'led online';
    txt.textContent = 'ONLINE';
    seen.textContent = `HÁ ${diffSec}S`;
  } else if (diffSec < 300) {
    led.className = 'led stale';
    txt.textContent = 'LENTO';
    seen.textContent = `HÁ ${Math.floor(diffSec / 60)}M`;
  } else {
    led.className = 'led offline';
    txt.textContent = 'OFFLINE';
    const mins = Math.floor(diffSec / 60);
    seen.textContent = mins < 60 ? `HÁ ${mins}M` : `HÁ ${Math.floor(mins / 60)}H`;
  }
}

// --- LIVE TELEMETRY FETCH ---

/**
 * Fetch the newest sensor reading from /api/readings/latest and synchronize the
 * Tamagotchi mood, OLED clock, telemetry cards, and both segmented LED bars.
 */
async function loadLatest() {
  const res = await fetch('/api/readings/latest');
  const d = await res.json();
  if (!d || !d.id) {
    lastTimestamp = null;
    updateStatusBadge();
    return;
  }

  currentMood = (d.mood || 'FELIZ').toUpperCase();
  lastTimestamp = new Date(d.created_at);
  updateStatusBadge();

  // Update mood badge styling and speech bubble text
  const info = MOOD_INFO[currentMood] || MOOD_INFO.FELIZ;
  const badge = document.getElementById('moodBadge');
  badge.textContent = currentMood;
  badge.style.background = info.color;
  badge.style.borderColor = info.border;
  document.getElementById('speechBox').textContent = info.text;

  // Prefer the hardware DS3231 clock time (last 8 chars = "HH:MM:SS") when available
  const clockStr = d.rtc_time ? d.rtc_time.slice(-8) : formatTimeShort(d.created_at);
  document.getElementById('oledClock').textContent = clockStr;

  // Populate all 6 real-time telemetry cards
  document.getElementById('valTemp').textContent = `${Number(d.temp).toFixed(1)}°C`;
  document.getElementById('subTemp').textContent =
    d.temp >= 27 ? 'Acima do limiar (27°C)' :
    d.temp <= 17 ? 'Abaixo do limiar (17°C)' : 'Ideal: 18–26 °C';

  document.getElementById('valAirHum').textContent = `${d.air_hum}%`;
  document.getElementById('valSoil').textContent = `${d.soil_pct}%`;
  document.getElementById('subSoil').textContent = `ADC raw: ${d.soil_raw}`;
  document.getElementById('valLux').textContent = `${d.lux} lx`;
  document.getElementById('subLux').textContent = d.lux < 20 ? 'Ambiente escuro (NOITE)' : 'Luz detetada (DIA)';
  document.getElementById('valPress').textContent = `${d.pressure} hPa`;
  document.getElementById('valId').textContent = `#${d.id}`;
  document.getElementById('subTime').textContent = formatDateTime(d.created_at);

  // Update segmented soil moisture bar (red <= 30%, blue >= 85%, green = ideal)
  document.getElementById('soilBarText').textContent = `${d.soil_pct}%`;
  const soilColor = d.soil_pct <= 30 ? 'on-red' : d.soil_pct >= 85 ? 'on-blue' : 'on-green';
  updateSegBar('soilBar', d.soil_pct, soilColor);

  // Update segmented light bar (0..800 lx mapped to 0..100%)
  document.getElementById('luxBarText').textContent = `${d.lux} lx`;
  const luxPct = Math.min(100, Math.round((d.lux / 800) * 100));
  updateSegBar('luxBar', luxPct, d.lux < 20 ? 'on-blue' : 'on-amber');
}

// --- CUSTOM RETRO CANVAS HISTORY CHART ---
const histCanvas = document.getElementById('historyCanvas');
const hctx = histCanvas.getContext('2d');
const tooltip = document.getElementById('chartTooltip');

/**
 * Draw the active metric's historical series on `#historyCanvas` without any charting library.
 * Handles HiDPI (Retina) scaling via devicePixelRatio, dynamic Y-axis padding, firmware
 * threshold guide lines, area shading, pixel point markers, and summary statistics.
 */
function renderChart() {
  const meta = METRIC_META[activeMetric];
  const dpr = window.devicePixelRatio || 1;
  const rect = histCanvas.getBoundingClientRect();
  histCanvas.width = Math.max(300, Math.floor(rect.width * dpr));
  histCanvas.height = Math.floor(250 * dpr);
  hctx.setTransform(dpr, 0, 0, dpr, 0, 0);

  const W = rect.width;
  const H = 250;
  const pad = { top: 18, right: 18, bottom: 32, left: 54 };
  const plotW = W - pad.left - pad.right;
  const plotH = H - pad.top - pad.bottom;

  hctx.clearRect(0, 0, W, H);
  plottedPoints = [];

  if (!historyData.length) {
    hctx.fillStyle = '#8ca89a';
    hctx.font = '20px VT323, monospace';
    hctx.textAlign = 'center';
    hctx.fillText('Sem leituras neste intervalo de tempo.', W / 2, H / 2);
    document.getElementById('chartSummary').textContent = 'Sem dados no período selecionado.';
    document.getElementById('chartCount').textContent = '0 pontos';
    return;
  }

  // Compute Y-axis bounds with 8% headroom (or fixed min/max hints for percentage metrics)
  const vals = historyData.map(r => Number(r[activeMetric]));
  let minV = Math.min(...vals);
  let maxV = Math.max(...vals);
  if (meta.minHint !== undefined) minV = Math.min(minV, meta.minHint);
  if (meta.maxHint !== undefined) maxV = Math.max(maxV, meta.maxHint);
  if (minV === maxV) { minV -= 1; maxV += 1; }
  else {
    const span = maxV - minV;
    minV = Math.floor(minV - span * 0.08);
    maxV = Math.ceil(maxV + span * 0.08);
  }

  // Coordinate projection helpers (data index/value -> canvas CSS pixels)
  const mapX = (i) => historyData.length === 1
    ? pad.left + plotW / 2
    : pad.left + (i / (historyData.length - 1)) * plotW;
  const mapY = (v) => pad.top + plotH - ((v - minV) / (maxV - minV)) * plotH;

  // Draw 5 horizontal grid lines and Y-axis numeric labels
  hctx.strokeStyle = 'rgba(88, 214, 141, 0.14)';
  hctx.lineWidth = 1;
  hctx.fillStyle = '#8ca89a';
  hctx.font = '17px VT323, monospace';
  hctx.textAlign = 'right';
  hctx.textBaseline = 'middle';

  for (let s = 0; s <= 4; s++) {
    const v = minV + ((maxV - minV) * s) / 4;
    const y = Math.round(mapY(v)) + 0.5; // +0.5 aligns 1 px stroke sharply on pixel grid
    hctx.beginPath();
    hctx.moveTo(pad.left, y);
    hctx.lineTo(W - pad.right, y);
    hctx.stroke();
    hctx.fillText(Math.round(v), pad.left - 8, y);
  }

  // Draw dashed amber reference lines for the firmware's alert thresholds
  meta.guides.forEach(g => {
    if (g > minV && g < maxV) {
      const y = Math.round(mapY(g)) + 0.5;
      hctx.save();
      hctx.setLineDash([5, 5]);
      hctx.strokeStyle = 'rgba(255, 209, 102, 0.45)';
      hctx.beginPath();
      hctx.moveTo(pad.left, y);
      hctx.lineTo(W - pad.right, y);
      hctx.stroke();
      hctx.restore();
    }
  });

  // Draw translucent area fill underneath the data curve
  hctx.beginPath();
  historyData.forEach((r, i) => {
    const x = mapX(i);
    const y = mapY(Number(r[activeMetric]));
    if (i === 0) hctx.moveTo(x, y);
    else hctx.lineTo(x, y);
  });
  hctx.lineTo(mapX(historyData.length - 1), pad.top + plotH);
  hctx.lineTo(mapX(0), pad.top + plotH);
  hctx.closePath();
  hctx.fillStyle = meta.color + '22';
  hctx.fill();

  // Stroke the primary data polyline and record screen positions for hover hit testing
  hctx.beginPath();
  historyData.forEach((r, i) => {
    const x = mapX(i);
    const y = mapY(Number(r[activeMetric]));
    plottedPoints.push({ x, y, r, val: Number(r[activeMetric]) });
    if (i === 0) hctx.moveTo(x, y);
    else hctx.lineTo(x, y);
  });
  hctx.strokeStyle = meta.color;
  hctx.lineWidth = 3;
  hctx.stroke();

  // Draw retro square point markers when density is low enough to remain legible
  if (plottedPoints.length <= 60) {
    hctx.fillStyle = meta.color;
    plottedPoints.forEach(pt => {
      hctx.fillRect(Math.round(pt.x - 3), Math.round(pt.y - 3), 6, 6);
    });
  }

  // Draw start, midpoint, and end timestamps along the X-axis
  hctx.fillStyle = '#8ca89a';
  hctx.textBaseline = 'top';
  const indices = historyData.length === 1
    ? [0]
    : [0, Math.floor((historyData.length - 1) / 2), historyData.length - 1];
  indices.forEach((idx, k) => {
    hctx.textAlign = k === 0 ? 'left' : k === indices.length - 1 ? 'right' : 'center';
    hctx.fillText(formatTimeShort(historyData[idx].created_at), mapX(idx), pad.top + plotH + 8);
  });

  // Display min, average, max, and point count below the chart
  const realMin = Math.min(...vals);
  const realMax = Math.max(...vals);
  const avg = vals.reduce((a, b) => a + b, 0) / vals.length;
  document.getElementById('chartSummary').textContent =
    `${meta.label} — Mín: ${realMin}${meta.unit} | Média: ${avg.toFixed(1)}${meta.unit} | Máx: ${realMax}${meta.unit}`;
  document.getElementById('chartCount').textContent = `${vals.length} leituras`;
}

// Interactive hover tooltip: snap to the nearest plotted X point within 30 px
histCanvas.addEventListener('mousemove', (e) => {
  if (!plottedPoints.length) return;
  const rect = histCanvas.getBoundingClientRect();
  const mx = e.clientX - rect.left;
  let closest = plottedPoints[0];
  let bestDist = Infinity;
  for (const pt of plottedPoints) {
    const d = Math.abs(pt.x - mx);
    if (d < bestDist) { bestDist = d; closest = pt; }
  }
  if (bestDist > 30) {
    tooltip.style.display = 'none';
    return;
  }
  const meta = METRIC_META[activeMetric];
  tooltip.textContent = `${formatDateTime(closest.r.created_at)} | ${closest.val}${meta.unit} (${closest.r.mood})`;
  tooltip.style.display = 'block';
  const left = Math.min(rect.width - tooltip.offsetWidth - 8, Math.max(8, closest.x - tooltip.offsetWidth / 2));
  tooltip.style.left = `${left}px`;
  tooltip.style.top = `${Math.max(8, closest.y - 34)}px`;
});

histCanvas.addEventListener('mouseleave', () => {
  tooltip.style.display = 'none';
});

/** Fetch historical readings for `activeHours` from Flask and redraw the chart. */
async function loadHistory() {
  const res = await fetch(`/api/readings/history?hours=${activeHours}`);
  historyData = await res.json();
  renderChart();
}

// --- ALERT DIARY ---

/** Fetch the 20 latest logged alerts from /api/alerts and rebuild the list DOM safely via textContent. */
async function loadAlerts() {
  const res = await fetch('/api/alerts');
  const rows = await res.json();
  const ul = document.getElementById('alertsList');
  ul.innerHTML = '';

  if (!rows.length) {
    const li = document.createElement('li');
    li.className = 'empty-msg';
    li.textContent = 'Sem alertas registados. A tua planta tem estado tranquila!';
    ul.appendChild(li);
    return;
  }

  rows.forEach(a => {
    const li = document.createElement('li');
    li.className = 'alert-item';
    const info = MOOD_INFO[a.mood] || { color: '#444' };

    const tag = document.createElement('span');
    tag.className = 'alert-tag';
    tag.textContent = a.mood;
    tag.style.background = info.color;

    const time = document.createElement('span');
    time.className = 'alert-time';
    time.textContent = formatDateTime(a.created_at);

    const msg = document.createElement('span');
    msg.className = 'alert-msg';
    msg.textContent = a.message;

    li.append(tag, time, msg);
    ul.appendChild(li);
  });
}

/** Refresh live telemetry, historical series, and alerts concurrently via Promise.all. */
async function refreshAll() {
  try {
    await Promise.all([loadLatest(), loadHistory(), loadAlerts()]);
  } catch (err) {
    console.error('Erro ao atualizar dashboard:', err);
  }
}

// --- UI EVENT LISTENERS ---

// Metric selector tabs (re-renders cached historyData locally without an extra HTTP call)
document.querySelectorAll('#metricTabs .tab').forEach(btn => {
  btn.addEventListener('click', () => {
    document.querySelectorAll('#metricTabs .tab').forEach(b => b.classList.remove('active'));
    btn.classList.add('active');
    activeMetric = btn.dataset.metric;
    renderChart();
  });
});

// Time-window tabs (1H, 6H, 24H, 7D) -> triggers a new backend history query
document.querySelectorAll('#rangeTabs .tab').forEach(btn => {
  btn.addEventListener('click', () => {
    document.querySelectorAll('#rangeTabs .tab').forEach(b => b.classList.remove('active'));
    btn.classList.add('active');
    activeHours = Number(btn.dataset.hours);
    loadHistory();
  });
});

document.getElementById('refreshBtn').addEventListener('click', refreshAll);
window.addEventListener('resize', renderChart); // Keep HiDPI canvas crisp on window resize

// --- INITIALIZATION & TIMERS ---
buildSegBar('soilBar');
buildSegBar('luxBar');
drawTamagotchi(currentMood, 0);
refreshAll();

// Periodic loops: 2 FPS Tamagotchi sprite animation, 1 Hz "last seen" counter, 5 s backend polling
setInterval(() => {
  animFrame = (animFrame + 1) % 8;
  drawTamagotchi(currentMood, animFrame);
}, 500);

setInterval(updateStatusBadge, 1000);
setInterval(refreshAll, 5000);