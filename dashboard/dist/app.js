"use strict";

const el = id => document.getElementById(id);
const numberFormat = new Intl.NumberFormat("pt-BR", {maximumFractionDigits: 1});
const clock = new Intl.DateTimeFormat("pt-BR", {hour: "2-digit", minute: "2-digit"});
const dayFormat = new Intl.DateTimeFormat("pt-BR", {day: "2-digit", month: "2-digit"});
const fullTime = new Intl.DateTimeFormat("pt-BR", {day: "2-digit", month: "2-digit", hour: "2-digit", minute: "2-digit", second: "2-digit"});
const csvTime = new Intl.DateTimeFormat("pt-BR", {day: "2-digit", month: "2-digit", year: "numeric", hour: "2-digit", minute: "2-digit", second: "2-digit"});
const storeName = "mudacontrol.channel.v1";
const adjustStoreName = "mudacontrol.ajustes.v1";
const SNR_LIMIT_SF9 = -12.5;
const HISTORY_MAX_AGE_MS = 5 * 60000;

// Periodos do grafico. Os curtos usam as 100 leituras recentes; os longos fazem uma consulta propria.
const PERIODS = {
  "10m": {minutes: 10, label: "10 min", recent: true, gapMs: 75000},
  "30m": {minutes: 30, label: "30 min", recent: true, gapMs: 75000},
  "6h": {minutes: 360, label: "6 h", query: {minutes: 360}, gapMs: 75000, demoStep: 60000},
  "24h": {minutes: 1440, label: "24 h", query: {minutes: 1440}, gapMs: 75000, demoStep: 120000},
  "7d": {minutes: 10080, label: "7 dias", query: {days: 7, average: 10}, averaged: true, gapMs: 25 * 60000, demoStep: 600000}
};

// Faixas sugeridas no índice do painel (0% = substrato seco, 100% = encharcado e escorrido).
const SPECIES = {
  imbuia: {name: "Imbuia", min: 55, max: 85,
    hint: "Vem de região sem estação seca: mantenha o substrato sempre úmido, sem encharcar, e com sombra no viveiro."},
  araucaria: {name: "Araucária", min: 50, max: 80,
    hint: "Consome bastante água, mas a plântula sofre com substrato saturado nos primeiros meses. Regue perto do mínimo e deixe drenar."},
  pinus: {name: "Pinus", min: 45, max: 80,
    hint: "Tolera secar mais que as nativas e cresce menos se ficar encharcado. Regue perto do mínimo."},
  pinusRust: {name: "Pinus (rustificação)", min: 35, max: 60,
    hint: "Na rustificação o substrato fica mais seco para endurecer a muda antes do plantio. Observe sinais de murcha."}
};
const SPECIES_GENERAL_HINT = "Logo após a rega a leitura passa do máximo por algumas horas; preocupe-se se ficar acima por mais de um dia.";

// Canal padrão (config.js): o site já abre conectado a ele, sem chave, se o canal for público.
const defaultChannel = /^[1-9]\d{0,11}$/.test(String(window.MUDACONTROL_CONFIG?.canal ?? ""))
  ? {id: String(window.MUDACONTROL_CONFIG.canal), key: ""} : null;
let config = defaultChannel;
try {
  const saved = JSON.parse(sessionStorage.getItem(storeName));
  if (saved && /^[1-9]\d{0,11}$/.test(saved.id) && typeof saved.key === "string") config = saved;
} catch { /* O painel também funciona sem armazenamento do navegador. */ }
const isDefaultChannel = () => Boolean(defaultChannel && config && config.id === defaultChannel.id && !config.key);

function integer(value, min, max) {
  if (value == null || String(value).trim() === "") return null;
  const n = Number(value);
  return Number.isInteger(n) && n >= min && n <= max ? n : null;
}
function sanitizeAdjustments(raw) {
  const result = {dry: null, wet: null, min: 40, max: 70, species: null};
  if (!raw || typeof raw !== "object") return result;
  const dry = integer(raw.dry, 0, 1023), wet = integer(raw.wet, 0, 1023);
  if (dry !== null && wet !== null && dry !== wet) Object.assign(result, {dry, wet});
  const min = integer(raw.min, 0, 100), max = integer(raw.max, 0, 100);
  if (min !== null && max !== null && min < max) Object.assign(result, {min, max});
  if (Object.hasOwn(SPECIES, raw.species ?? "")) result.species = raw.species;
  return result;
}
let adjustments = sanitizeAdjustments(null);
try {
  adjustments = sanitizeAdjustments(JSON.parse(localStorage.getItem(adjustStoreName)));
} catch { /* Sem armazenamento: vale a calibração do firmware e a faixa padrão. */ }

let samples = [], periodKey = "30m", request = null, message = "";
let missingFields = [];
let history = {}, historyRequest = null, historyMessage = "";

function numeric(value, min, max) {
  if (value == null || String(value).trim() === "") return null;
  const n = Number(value);
  return Number.isFinite(n) && n >= min && n <= max ? n : null;
}
function decode(feed, averaged = false) {
  return {time: Date.parse(feed.created_at), moisture: numeric(feed.field1, 0, 100),
    adc: numeric(feed.field2, 0, 1023), rssi: numeric(feed.field3, -200, 10),
    snr: numeric(feed.field4, -40, 30), link: numeric(feed.field5, 0, 1),
    temperature: numeric(feed.field8, -40, 80),
    sequence: averaged ? null : numeric(feed.field6, 0, 4294967295),
    age: averaged ? null : numeric(feed.field7, 0, 4294967295)};
}
const panelCalibrated = () => adjustments.dry !== null && adjustments.wet !== null;
// Umidade exibida: recalculada do ADC quando há calibração no painel, senão a do firmware (Field 1).
function moistureOf(s) {
  if (!s) return null;
  if (!panelCalibrated()) return s.moisture;
  if (s.adc === null) return null;
  const value = (s.adc - adjustments.dry) * 100 / (adjustments.wet - adjustments.dry);
  return Math.round(Math.min(100, Math.max(0, value)));
}
function moistureState(value) {
  if (value === null) return {label: "—", tone: ""};
  if (value < adjustments.min) return {label: "Seco", tone: "warn"};
  if (value > adjustments.max) return {label: "Encharcado", tone: "wet"};
  return {label: "Ideal", tone: "good"};
}
const sampleTime = s => s.time - (s.age ?? 0) * 1000;
const TEMP_COLOR = "#d9822b";
// Referências gerais de viveiro para o ar junto às mudas.
function temperatureState(value) {
  if (value === null) return {label: "—", tone: ""};
  if (value <= 4) return {label: "Risco de geada", tone: "wet"};
  if (value >= 35) return {label: "Calor excessivo", tone: "warn"};
  return {label: "Adequada", tone: "good"};
}

// Dados simulados: o solo seca devagar e é regado a cada 12 h; o ADC segue a escala 800 (seco) a 400 (úmido).
function demoSample(t, averaged = false) {
  const phase = (t % 43200000) / 43200000;
  let moisture = Math.round(Math.max(0, Math.min(100, 80 - 47 * phase + 1.5 * Math.sin(t / 420000))));
  // Na demonstração, o assistente de calibração simula a haste no seco e depois no úmido.
  if (!averaged && typeof wizard !== "undefined" && wizard && wizard.step !== "review" && t >= wizard.startedAt) {
    const elapsed = t - wizard.startedAt, target = wizard.step === "dry" ? 812 : 398;
    const adc = Math.round(target + 45 * Math.exp(-elapsed / 40000) * (wizard.step === "dry" ? -1 : 1) + 3 * Math.sin(t / 50000));
    return {time: t, moisture: Math.max(0, Math.min(100, Math.round((800 - adc) / 4))), adc, rssi: -84, snr: 7.5, link: 1,
      sequence: Math.floor(t / 10000) % 100000, age: 2, temperature: 22};
  }
  const lost = Math.floor(t / 3600000) % 37 === 0;
  const temperature = Math.round((19 + 7 * Math.sin((t / 86400000 - .375) * 2 * Math.PI) + .4 * Math.sin(t / 700000)) * 10) / 10;
  if (lost) return {time: t, moisture: null, adc: null, rssi: null, snr: null, link: 0, sequence: null, age: averaged ? null : 0, temperature: null};
  return {time: t, moisture, adc: 800 - 4 * moisture, rssi: -84 + Math.round(4 * Math.sin(t / 900000)),
    snr: Math.round((7 + 2.5 * Math.sin(t / 1300000)) * 10) / 10, link: 1,
    sequence: averaged ? null : Math.floor(t / 10000) % 100000, age: averaged ? null : 2, temperature};
}
function demo() {
  const end = Math.floor(Date.now() / 30000) * 30000;
  return Array.from({length: 100}, (_, i) => demoSample(end - (99 - i) * 30000));
}
function demoHistory(period) {
  const end = Math.floor(Date.now() / period.demoStep) * period.demoStep;
  const count = Math.floor(period.minutes * 60000 / period.demoStep);
  return Array.from({length: count}, (_, i) => demoSample(end - (count - 1 - i) * period.demoStep, period.averaged));
}

const fmt = (n, suffix = "") => n == null ? "—" : numberFormat.format(n) + suffix;
function status(id, label, tone) {
  el(id).textContent = label;
  el(id).dataset.tone = tone;
}
function svgNode(tag, attrs, text) {
  const node = document.createElementNS("http://www.w3.org/2000/svg", tag);
  for (const [key, value] of Object.entries(attrs)) node.setAttribute(key, value);
  if (text !== undefined) node.textContent = text;
  return node;
}
// Escala com 5 marcas inteiras que cobre os dados com folga.
function niceAxis(values, minSpan, step, fallback) {
  if (!values.length) return fallback;
  let lo = Math.floor((Math.min(...values) - step / 2) / step) * step;
  let hi = Math.ceil((Math.max(...values) + step / 2) / step) * step;
  if (hi - lo < minSpan) { const extra = minSpan - (hi - lo); lo -= Math.ceil(extra / 2 / step) * step; hi = lo + minSpan; }
  const span = Math.ceil((hi - lo) / (4 * step)) * 4 * step;
  return {min: lo, max: lo + span};
}

// Gráfico de linhas genérico: eixo 0 à esquerda (com grade), eixo 1 opcional à direita.
function drawChart(svg, {start, end, gapMs, left = 38, right = 18, axes, series, band, limit}) {
  const width = Math.max(230, Math.round(svg.getBoundingClientRect().width));
  const height = Math.max(130, Math.round(svg.getBoundingClientRect().height));
  const top = 10, bottom = height - 26, xr = width - right;
  const x = t => left + (xr - left) * (t - start) / (end - start);
  const y = (axis, v) => {
    const a = axes[axis], clamped = Math.min(a.max, Math.max(a.min, v));
    return bottom - (bottom - top) * (clamped - a.min) / (a.max - a.min);
  };
  svg.replaceChildren();
  svg.setAttribute("viewBox", `0 0 ${width} ${height}`);
  const areaId = `${svg.id}-area`;
  const areaSerie = series.find(sr => sr.area);
  if (areaSerie) {
    const grad = svgNode("linearGradient", {id: areaId, x1: 0, y1: 0, x2: 0, y2: 1});
    grad.append(svgNode("stop", {offset: "0", "stop-color": areaSerie.color, "stop-opacity": ".28"}),
      svgNode("stop", {offset: "1", "stop-color": areaSerie.color, "stop-opacity": "0"}));
    const defs = svgNode("defs", {});
    defs.append(grad);
    svg.append(defs);
  }
  if (band) {
    svg.append(svgNode("rect", {x: left, width: xr - left, y: y(band.axis, band.to), height: y(band.axis, band.from) - y(band.axis, band.to), fill: "#e4f3d4"}));
    for (const v of [band.from, band.to]) svg.append(svgNode("line", {x1: left, x2: xr, y1: y(band.axis, v), y2: y(band.axis, v), stroke: "#8fbd5c", "stroke-width": 1}));
  }
  for (let i = 0; i <= 4; i++) {
    const ry = bottom - (bottom - top) * i / 4;
    svg.append(svgNode("line", {x1: left, x2: xr, y1: ry, y2: ry, stroke: "#dbe4db", "stroke-dasharray": "3 5"}));
    axes.forEach((a, n) => {
      const value = a.min + (a.max - a.min) * i / 4;
      const attrs = {x: n === 0 ? left - 7 : xr + 7, y: ry + 4, "text-anchor": n === 0 ? "end" : "start"};
      if (a.color) attrs.fill = a.color;
      svg.append(svgNode("text", attrs, numberFormat.format(value)));
    });
  }
  if (limit) {
    const ly = y(limit.axis, limit.value);
    svg.append(svgNode("line", {x1: left, x2: xr, y1: ly, y2: ly, stroke: limit.color, "stroke-width": 1.4, "stroke-dasharray": "6 4"}),
      svgNode("text", {x: left + 6, y: ly - 5, "text-anchor": "start", fill: limit.color}, limit.label));
  }
  const ticks = width < 550 ? 3 : 6, longRange = end - start > 86400000;
  for (let i = 0; i <= ticks; i++) {
    const t = start + (end - start) * i / ticks;
    svg.append(svgNode("text", {x: x(t), y: height - 4, "text-anchor": i === 0 ? "start" : i === ticks ? "end" : "middle"},
      longRange ? dayFormat.format(t) : clock.format(t)));
  }
  let count = 0;
  for (const serie of series) {
    let segment = [], lastTime = -Infinity;
    const finish = () => {
      if (!segment.length) return;
      const points = segment.map(p => p.join(",")).join(" ");
      if (serie.area) svg.append(svgNode("polygon", {points: `${segment[0][0]},${bottom} ${points} ${segment.at(-1)[0]},${bottom}`, fill: `url(#${areaId})`}));
      svg.append(svgNode("polyline", {points, fill: "none", stroke: serie.color, "stroke-width": serie.width ?? 2.4, "stroke-linejoin": "round"}));
      const [cx, cy] = segment.at(-1);
      svg.append(svgNode("circle", {cx, cy, r: 3, fill: serie.color}));
      segment = [];
    };
    for (const s of serie.samples) {
      const t = sampleTime(s);
      if (t < start || t > end) continue;
      const value = serie.value(s);
      if (value === null || s.link === 0 || t - lastTime > gapMs) finish();
      if (value !== null && s.link !== 0) {
        segment.push([Math.round(x(t) * 10) / 10, Math.round(y(serie.axis ?? 0, value) * 10) / 10]);
        lastTime = t;
        count++;
      }
    }
    finish();
  }
  return count;
}

const currentPeriod = () => PERIODS[periodKey];
function periodSamples() {
  const period = currentPeriod();
  if (period.recent) return samples;
  return history[periodKey]?.samples ?? null;
}
function drawCharts(now) {
  const period = currentPeriod(), data = periodSamples(), start = now - period.minutes * 60000;
  const loading = data === null;
  const list = data ?? [];
  el("plotSubtitle").textContent = "Umidade relativa do solo (%) e temperatura do ar (°C)" + (period.averaged ? " · médias de 10 min" : "");
  const temps = list.filter(s => s.link !== 0 && sampleTime(s) >= start).map(s => s.temperature).filter(v => v !== null);
  const tempAxis = niceAxis(temps, 20, 5, {min: 0, max: 40});
  const moistureCount = drawChart(el("chart"), {start, end: now, gapMs: period.gapMs, left: 34, right: 34,
    axes: [{min: 0, max: 100}, {...tempAxis, color: TEMP_COLOR}], band: {axis: 0, from: adjustments.min, to: adjustments.max},
    series: [{samples: list, value: moistureOf, color: "#2f7a4f", width: 2.8, area: true},
             {samples: list, value: s => s.temperature, color: TEMP_COLOR, axis: 1, width: 2}]});
  el("plotEmpty").hidden = moistureCount > 0;
  el("plotEmpty").textContent = loading ? "Carregando histórico…"
    : list.some(s => s.adc !== null) && !panelCalibrated() && !list.some(s => s.moisture !== null)
      ? "Há leituras de ADC, mas nenhuma calibração. Use “Ajustar umidade”."
      : "Sem leituras de umidade neste intervalo.";
  el("chart").setAttribute("aria-label", `Umidade do solo e temperatura do ar nos últimos ${period.label}, ${moistureCount} pontos.`);

  const inWindow = list.filter(s => s.link !== 0 && sampleTime(s) >= start);
  const rssiAxis = niceAxis(inWindow.map(s => s.rssi).filter(v => v !== null), 40, 5, {min: -120, max: -40});
  const snrAxis = niceAxis([...inWindow.map(s => s.snr).filter(v => v !== null), SNR_LIMIT_SF9 - 2.5, 10], 20, 5, {min: -20, max: 20});
  const signalCount = drawChart(el("signalChart"), {start, end: now, gapMs: period.gapMs, left: 42, right: 34,
    axes: [{...rssiAxis, color: "#245c3b"}, {...snrAxis, color: "#2f78b7"}],
    limit: {axis: 1, value: SNR_LIMIT_SF9, color: "#be7c2a", label: "limite SF9 (−12,5 dB)"},
    series: [{samples: list, value: s => s.rssi, color: "#245c3b", axis: 0, width: 2},
             {samples: list, value: s => s.snr, color: "#2f78b7", axis: 1, width: 2}]});
  el("signalEmpty").hidden = signalCount > 0;
  el("signalEmpty").textContent = loading ? "Carregando histórico…" : "Sem pacotes LoRa neste intervalo.";
  el("signalChart").setAttribute("aria-label", `Sinal LoRa nos últimos ${period.label}: RSSI e SNR, ${signalCount} pontos.`);
}

// ---- Ilustração da muda (SVG desenhado no código, sem arquivos externos) ----
const r1 = n => Math.round(n * 10) / 10;
function leafPath(x, y, angle, len, fill, rib = "#ffffff40") {
  const w = len * 0.24;
  return `<g transform="translate(${x} ${y}) rotate(${angle})"><path d="M0 0C${r1(len * .3)} ${r1(-w)} ${r1(len * .75)} ${r1(-w * .9)} ${len} 0C${r1(len * .75)} ${r1(w * .9)} ${r1(len * .3)} ${r1(w)} 0 0Z" fill="${fill}"/>` +
    `<path d="M2 0H${r1(len * .88)}" stroke="${rib}" stroke-width=".9"/></g>`;
}
function needles(x, y, from, to, count, len, color, width = 1.3) {
  let out = "";
  for (let i = 0; i < count; i++) {
    const a = (from + (to - from) * (count === 1 ? .5 : i / (count - 1))) * Math.PI / 180;
    out += `<path d="M${x} ${y}l${r1(Math.cos(a) * len)} ${r1(Math.sin(a) * len)}" stroke="${color}" stroke-width="${width}"/>`;
  }
  return out;
}
const PLANTS = {
  generic: () => `<path d="M60 105C60 92 61 82 60 72" stroke="#5f8a3c" stroke-width="3" fill="none"/>` +
    `<path d="M60 73C51 60 37 61 31 70C40 77 52 78 60 73Z" fill="#7dbb52"/><path d="M60 73C69 60 83 61 89 70C80 77 68 78 60 73Z" fill="#69a845"/>` +
    `<path d="M60 73C54 67 45 66 37 69M60 73C66 67 75 66 83 69" stroke="#ffffff55" stroke-width=".9" fill="none"/>`,
  imbuia: () => {
    let out = `<path d="M60 105C58 88 63 66 60 30" stroke="#5b4332" stroke-width="3" fill="none"/>`;
    const leaves = [[59.5, 93, -158, 31], [60.5, 83, -24, 33], [60, 71, -150, 30], [61, 60, -32, 29], [61, 49, -142, 25], [60.5, 40, -40, 22], [60, 31, -98, 17]];
    leaves.forEach(([x, y, a, l], i) => { out += leafPath(x, y, a, l, i % 2 ? "#2f6d3b" : "#3d8448"); });
    return out;
  },
  araucaria: () => {
    let out = `<path d="M58.4 105L59.3 24H60.7L61.6 105Z" fill="#6a4b35"/>`;
    const tiers = [[90, 36], [73, 30], [58, 24], [45, 17], [35, 11]];
    for (const [i, [y, len]] of tiers.entries()) {
      for (const dir of [-1, 1]) {
        const ex = 60 + dir * len, ey = y - 7;
        out += `<path d="M60 ${y}Q${60 + dir * len * .55} ${y + 1} ${ex} ${ey}" stroke="#6f8f4a" stroke-width="2" fill="none"/>`;
        for (let t = .2; t <= 1.001; t += .16) {
          const px = r1(60 + dir * len * t), py = r1(y + (ey - y) * t * t + (1 - t) * t * 2);
          out += needles(px, py, dir > 0 ? -70 : -110, dir > 0 ? 60 : 240, 3, 5.5, i % 2 ? "#4f9a6c" : "#5aa877", 1.7);
        }
      }
    }
    out += needles(60, 25, -160, -20, 7, 8, "#69b585", 1.8);
    return out;
  },
  pinus: () => {
    let out = `<path d="M60 105C60.5 82 59 58 60 22" stroke="#7a5a3c" stroke-width="2.6" fill="none"/>`;
    const tufts = [[94, 32], [85, 30], [76, 28], [67, 26], [58, 23], [49, 20], [40, 17], [31, 13]];
    tufts.forEach(([y, len], i) => {
      const droop = 25 * (1 - i / tufts.length);
      out += needles(60, y, -175 + droop, -5 - droop, 9, len, i % 2 ? "#5d9440" : "#6aa34a", 1.2);
    });
    out += needles(60, 23, -150, -30, 6, 10, "#7cb554", 1.2) + `<ellipse cx="60" cy="20.5" rx="2.2" ry="3.4" fill="#b98a52"/>`;
    return out;
  }
};
PLANTS.pinusRust = PLANTS.pinus;
const SOIL = {warn: "#c9a36b", good: "#6b4a2b", wet: "#3a2618", "": "#86603b"};
function seedlingMarkup(species, tone) {
  const plant = (PLANTS[species] ?? PLANTS.generic)();
  const wet = tone === "wet";
  return `<svg viewBox="0 0 120 152" xmlns="http://www.w3.org/2000/svg">` +
    (wet ? `<ellipse class="puddle" cx="60" cy="147" rx="48" ry="4.5" fill="#8cc4ea" opacity=".75"/>` : `<ellipse cx="60" cy="148" rx="34" ry="3" fill="#00000026"/>`) +
    `<g class="plant" stroke-linecap="round">${plant}</g>` +
    `<path d="M33 113H87L81 146H39Z" fill="#b9673b"/><path d="M33 113H45L42 146H39Z" fill="#ffffff22"/>` +
    `<rect x="29" y="103" width="62" height="11" rx="3" fill="#cf7c4c"/>` +
    `<ellipse cx="60" cy="104.5" rx="28" ry="4" fill="${SOIL[tone] ?? SOIL[""]}"/>` +
    (tone === "warn" ? `<path d="M47 104l4 1.5 3-1M64 103.5l3 1.6 4-.8" stroke="#a88352" stroke-width=".8" fill="none"/>` : "") +
    (wet ? `<path class="drop" d="M97 120c0 3-4 3-4 0 0-2 2-4 2-5 0 1 2 3 2 5Z" fill="#8cc4ea"/><path class="drop d2" d="M24 128c0 3-4 3-4 0 0-2 2-4 2-5 0 1 2 3 2 5Z" fill="#8cc4ea"/>` +
      `<ellipse cx="52" cy="103.8" rx="9" ry="1.2" fill="#ffffff40"/>` : "") +
    `</svg>`;
}
const SEEDLING_STATE = {warn: "solo seco", good: "solo na faixa ideal", wet: "solo encharcado", "": "sem leitura atual"};
function showSeedling(target, species, tone) {
  const key = `${species ?? ""}|${tone}`;
  if (target.dataset.key === key) return;
  target.dataset.key = key;
  target.dataset.tone = tone;
  target.innerHTML = seedlingMarkup(species, tone);
  target.setAttribute("aria-label", `Ilustração: muda de ${SPECIES[species]?.name.toLowerCase() ?? "planta"}, ${SEEDLING_STATE[tone] ?? ""}`);
}

function render() {
  const now = Date.now(), latest = samples.at(-1), connected = Boolean(config);
  const recent = latest && now - latest.time < 90000;
  const linkKnown = latest && (latest.link === 0 || latest.link === 1);
  // Sem o Field 7, o horario conhecido e o da publicacao no ThingSpeak.
  const fresh = recent && latest.link !== 0 && now - latest.time + (latest.age ?? 0) * 1000 < 90000;
  el("source").textContent = connected ? "ThingSpeak" : "Demonstração";
  el("configure").querySelector("span").textContent = connected ? "Configurar canal" : "Conectar canal";
  el("subtitle").textContent = connected ? `Canal ${config.id} · Atualização automática a cada 30 s` : "Prévia da estação com leituras simuladas.";
  const notice = [message, historyMessage].filter(Boolean).join(" ");
  el("notice").textContent = notice;
  el("notice").hidden = !notice;

  const moisture = fresh ? moistureOf(latest) : null;
  el("moisture").textContent = fmt(moisture);
  if (moisture !== null) {
    const unit = document.createElement("small");
    unit.textContent = "%";
    el("moisture").append(unit);
  }
  el("fill").style.width = (moisture ?? 0) + "%";
  el("band").style.left = adjustments.min + "%";
  el("band").style.width = (adjustments.max - adjustments.min) + "%";
  const state = moistureState(moisture);
  el("moistureState").textContent = state.label;
  el("moistureState").dataset.tone = state.tone;
  el("moistureState").hidden = moisture === null;
  showSeedling(el("seedling"), adjustments.species, state.tone);
  const species = SPECIES[adjustments.species];
  el("range").textContent = `Faixa ideal ${adjustments.min}–${adjustments.max}%` + (species ? ` · ${species.name}` : "");
  const adcDetails = [];
  if (fresh && latest.adc !== null) adcDetails.push(`ADC ${fmt(latest.adc)}`);
  if (moisture !== null) adcDetails.push(panelCalibrated() ? "Calibração do painel" : "Calibração do sensor");
  else if (adcDetails.length) adcDetails.push(missingFields.includes(1) && !panelCalibrated() ? "Field 1 desabilitado" : "Aguardando calibração");
  el("adc").textContent = adcDetails.join(" · ") || "Aguardando leitura atual";

  const temperature = fresh ? latest.temperature : null;
  el("temperature").textContent = temperature === null ? "—" : fmt(temperature, " °C");
  el("temperature").dataset.tone = temperatureState(temperature).tone;
  el("tempInfo").textContent = temperature !== null ? `${temperatureState(temperature).label} · DHT11 junto às mudas`
    : fresh && missingFields.includes(8) ? "Field 8 desabilitado no canal"
    : fresh ? "Sem leitura do DHT11" : "DHT11 junto às mudas";
  status("gateway", !latest ? "Aguardando" : recent ? "Online" : "Sem atualização", recent ? "good" : latest ? "warn" : "");
  el("published").textContent = latest ? "Publicação em " + fullTime.format(latest.time) : "Aguardando publicação";
  status("linkState", recent && linkKnown ? (latest.link ? "Conectado" : "Sem sinal") : "Desconhecido", recent && linkKnown ? (latest.link ? "good" : "warn") : "");
  if (recent && !linkKnown) el("signal").textContent = "Estado ausente no Field 5";
  else if (fresh) el("signal").textContent = `RSSI ${fmt(latest.rssi, " dBm")} · SNR ${fmt(latest.snr, " dB")}`;
  else el("signal").textContent = "ESP8266 ⇄ ESP32";

  el("rows").replaceChildren();
  for (const s of samples.slice(-6).reverse()) {
    const row = document.createElement("tr");
    for (const value of [fullTime.format(s.time), fmt(moistureOf(s), "%"), fmt(s.temperature, " °C"), fmt(s.adc), fmt(s.rssi, " dBm"), fmt(s.snr, " dB"), fmt(s.sequence)]) row.insertCell().textContent = value;
    const tag = document.createElement("span");
    tag.className = "state";
    tag.dataset.tone = s.link === 1 ? "good" : s.link === 0 ? "warn" : "";
    tag.textContent = s.link === 1 ? "Conectado" : s.link === 0 ? "Sem sinal" : "Desconhecido";
    row.insertCell().append(tag);
    el("rows").append(row);
  }
  if (!samples.length) {
    const row = el("rows").insertRow(), cell = row.insertCell();
    cell.colSpan = 8;
    cell.textContent = "Aguardando transmissões do gateway.";
  }
  el("exportCsv").disabled = !(periodSamples() ?? []).length;
  drawCharts(now);
  if (el("adjustDialog").open) updateAdjustDialog();
  renderCalibration();
}

function feedsUrl(params) {
  const url = new URL(`https://api.thingspeak.com/channels/${config.id}/feeds.json`);
  for (const [key, value] of Object.entries(params)) url.searchParams.set(key, String(value));
  if (config.key) url.searchParams.set("api_key", config.key);
  return url;
}
async function getFeeds(url, controller, timeoutMs) {
  const timer = setTimeout(() => controller.abort(), timeoutMs);
  try {
    const response = await fetch(url, {signal: controller.signal, cache: "no-store", referrerPolicy: "no-referrer", credentials: "omit"});
    if (!response.ok) throw new Error();
    const data = await response.json();
    if (!Array.isArray(data?.feeds)) throw new Error();
    return data;
  } finally {
    clearTimeout(timer);
  }
}
const parseFeeds = (feeds, averaged) => feeds.map(f => decode(f, averaged)).filter(s => Number.isFinite(s.time)).sort((a, b) => a.time - b.time);

async function refresh() {
  if (!config) { samples = demo(); render(); return; }
  if (request) return;
  const controller = new AbortController();
  request = controller;
  try {
    const data = await getFeeds(feedsUrl({results: 100}), controller, 12000);
    if (request !== controller) return;
    samples = parseFeeds(data.feeds, false);
    missingFields = data.channel ? [1,2,3,4,5,6,7,8].filter(n => !Object.hasOwn(data.channel, "field" + n)) : [];
    message = samples.length ? "" : "Canal conectado. Aguardando a primeira publicação do ESP32.";
    if (missingFields.length) {
      message = `O canal não informa os campos ${missingFields.join(", ")}. Habilite-os em Channel Settings no ThingSpeak e salve para receber a telemetria completa nas próximas publicações.`;
    }
  } catch {
    if (request !== controller) return;
    message = config.key
      ? "Falha ao consultar o ThingSpeak. Confira a internet, o ID do canal e a chave de leitura. Nova tentativa automática em até 30 s."
      : `Não foi possível ler o canal ${config.id}. Confira a internet e se o canal está como Public em Sharing no ThingSpeak, ou informe a chave de leitura em Configurar canal. Nova tentativa automática em até 30 s.`;
  } finally {
    if (request === controller) { request = null; render(); }
  }
}

// Histórico dos períodos longos: consulta própria, guardada por 5 min.
async function loadHistory(force = false) {
  const key = periodKey, period = PERIODS[key];
  if (period.recent) return;
  const cached = history[key];
  if (!force && cached && Date.now() - cached.at < HISTORY_MAX_AGE_MS) return;
  if (!config) {
    history[key] = {samples: demoHistory(period), at: Date.now()};
    render();
    return;
  }
  if (historyRequest?.key === key) return;
  historyRequest?.controller.abort();
  const controller = new AbortController(), job = {key, controller};
  historyRequest = job;
  try {
    const data = await getFeeds(feedsUrl(period.query), controller, 20000);
    if (historyRequest !== job) return;
    history[key] = {samples: parseFeeds(data.feeds, period.averaged), at: Date.now()};
    historyMessage = "";
  } catch {
    if (historyRequest !== job) return;
    historyMessage = `Falha ao carregar o histórico de ${period.label}. Nova tentativa em 1 min.`;
    if (!history[key]) history[key] = {samples: [], at: 0};
  } finally {
    if (historyRequest === job) { historyRequest = null; render(); }
  }
}

function changeChannel(next) {
  if (!next) next = defaultChannel;
  if (request) request.abort();
  request = null;
  historyRequest?.controller.abort();
  historyRequest = null;
  history = {};
  historyMessage = "";
  config = next;
  samples = [];
  missingFields = [];
  message = next ? "Consultando o canal…" : "";
  try {
    if (next && !isDefaultChannel()) sessionStorage.setItem(storeName, JSON.stringify(next));
    else sessionStorage.removeItem(storeName);
  } catch { /* Sessão apenas em memória. */ }
  el("readKey").value = "";
  el("settings").close();
  render();
  refresh();
  loadHistory();
}
el("configure").onclick = () => {
  el("channel").value = config?.id ?? "";
  el("readKey").value = config?.key ?? "";
  el("disconnect").hidden = !config || isDefaultChannel();
  el("disconnect").textContent = defaultChannel ? `Voltar ao canal padrão (${defaultChannel.id})` : "Desconectar e voltar à demonstração";
  el("settings").showModal();
};
el("cancel").onclick = () => el("settings").close();
el("disconnect").onclick = () => changeChannel(null);
el("channelForm").onsubmit = e => {
  e.preventDefault();
  changeChannel({id: el("channel").value.trim(), key: el("readKey").value.trim()});
};

// ---- Ajustes de umidade ----
// Mediana do ADC das últimas 5 leituras dos últimos 3 min com enlace ativo.
function currentAdc() {
  const limit = Date.now() - 180000;
  const values = samples.filter(s => s.adc !== null && s.link !== 0 && sampleTime(s) >= limit).slice(-5).map(s => s.adc).sort((a, b) => a - b);
  if (!values.length) return null;
  const mid = values.length >> 1;
  return {value: values.length % 2 ? values[mid] : Math.round((values[mid - 1] + values[mid]) / 2), count: values.length};
}
function readAdjustForm() {
  const raw = {dry: el("dry").value, wet: el("wet").value, min: el("rangeMin").value, max: el("rangeMax").value};
  const errors = [], warnings = [];
  const dryEmpty = raw.dry.trim() === "", wetEmpty = raw.wet.trim() === "";
  const dry = integer(raw.dry, 0, 1023), wet = integer(raw.wet, 0, 1023);
  if (dryEmpty !== wetEmpty) errors.push("Preencha o ADC seco e o úmido, ou deixe os dois vazios para usar a calibração do sensor.");
  else if (!dryEmpty && (dry === null || wet === null)) errors.push("Use valores inteiros de ADC entre 0 e 1023.");
  else if (!dryEmpty && dry === wet) errors.push("O ADC seco e o úmido precisam ser diferentes.");
  else if (!dryEmpty && Math.abs(dry - wet) < 30) warnings.push(`Diferença pequena entre seco e úmido (${Math.abs(dry - wet)}). Confira o contato da haste com o solo e os fios AO e GND.`);
  const min = integer(raw.min, 0, 100), max = integer(raw.max, 0, 100);
  if (min === null || max === null) errors.push("A faixa ideal usa inteiros de 0 a 100%.");
  else if (min >= max) errors.push("O mínimo da faixa ideal precisa ser menor que o máximo.");
  return {value: {dry: dryEmpty ? null : dry, wet: wetEmpty ? null : wet, min, max, species: el("species").value || null}, errors, warnings};
}
function updateAdjustDialog() {
  const current = currentAdc();
  el("adcNow").textContent = current ? `ADC ${current.value}` : "—";
  el("adcNowInfo").textContent = current ? `mediana de ${current.count} leitura${current.count > 1 ? "s" : ""} recentes` : "sem leitura nos últimos 3 min";
  for (const button of document.querySelectorAll("[data-capture]")) button.disabled = !current;
  const form = readAdjustForm();
  const lines = [...form.errors, ...form.warnings];
  if (!form.errors.length && current) {
    const {dry, wet} = form.value;
    if (dry !== null) {
      const preview = Math.round(Math.min(100, Math.max(0, (current.value - dry) * 100 / (wet - dry))));
      lines.push(`Com esta calibração, a leitura atual seria ${preview}%.`);
    } else {
      lines.push("Sem calibração no painel: vale o percentual calculado pelo ESP8266.");
    }
  }
  el("adjustMessage").textContent = lines.join(" ");
  el("adjustMessage").dataset.tone = form.errors.length ? "error" : form.warnings.length ? "warn" : "";
  el("adjustSave").disabled = form.errors.length > 0;
  const species = SPECIES[el("species").value];
  el("speciesHint").textContent = (species ? species.hint + " " : "") + SPECIES_GENERAL_HINT;
  showSeedling(el("speciesPreview"), el("species").value || null, "good");
}
el("adjust").onclick = () => {
  el("dry").value = adjustments.dry ?? "";
  el("wet").value = adjustments.wet ?? "";
  el("rangeMin").value = adjustments.min;
  el("rangeMax").value = adjustments.max;
  el("species").value = adjustments.species ?? "";
  el("adjustDialog").showModal();
  updateAdjustDialog();
};
el("adjustForm").oninput = e => {
  const species = SPECIES[el("species").value];
  if (e.target === el("species") && species) {
    el("rangeMin").value = species.min;
    el("rangeMax").value = species.max;
  } else if ((e.target === el("rangeMin") || e.target === el("rangeMax")) && species &&
             (Number(el("rangeMin").value) !== species.min || Number(el("rangeMax").value) !== species.max)) {
    el("species").value = "";
  }
  updateAdjustDialog();
};
for (const button of document.querySelectorAll("[data-capture]")) button.onclick = () => {
  const current = currentAdc();
  if (!current) return;
  el(button.dataset.capture).value = current.value;
  updateAdjustDialog();
};
el("useFirmware").onclick = () => {
  el("dry").value = "";
  el("wet").value = "";
  updateAdjustDialog();
};
el("adjustCancel").onclick = () => el("adjustDialog").close();
el("adjustForm").onsubmit = e => {
  e.preventDefault();
  const form = readAdjustForm();
  if (form.errors.length) return;
  el("adjustDialog").close();
  saveAdjustments(form.value);
};

// ---- Assistente de calibração ----
// Uma etapa só captura quando as 4 últimas leituras novas (sequências distintas) variam no máximo 12 pontos de ADC.
const CALIB_STABLE_COUNT = 4, CALIB_STABLE_RANGE = 12, CALIB_HISTORY_MAX = 8;
const calibStoreName = "mudacontrol.calibracoes.v1";
let calibHistory = [];
try {
  const saved = JSON.parse(localStorage.getItem(calibStoreName));
  if (Array.isArray(saved)) {
    calibHistory = saved.filter(c => c && Number.isFinite(c.at) && integer(c.dry, 0, 1023) !== null &&
      integer(c.wet, 0, 1023) !== null && c.dry !== c.wet).slice(-CALIB_HISTORY_MAX);
  }
} catch { /* Sem histórico salvo. */ }

const CALIB_STEPS = {
  dry: {title: "1. Substrato seco (0%)", button: "Capturar seco", items: [
    "Use o mesmo substrato das mudas, bem seco (deixe secar ao ar ou separe uma porção seca).",
    "Insira a haste na profundidade de trabalho, até a linha de limite, sem molhar a eletrônica.",
    "Não toque na haste e aguarde: o painel recebe uma leitura a cada 30 s.",
    "Quando a leitura estabilizar, clique em Capturar seco."]},
  wet: {title: "2. Substrato úmido (100%)", button: "Capturar úmido", items: [
    "Molhe o mesmo substrato até escorrer água pelo fundo do recipiente.",
    "Espere 10 a 15 minutos para o excesso drenar: é a umidade máxima que a muda terá após a rega.",
    "Recoloque a haste na mesma profundidade usada no seco.",
    "Quando a leitura estabilizar, clique em Capturar úmido."]},
  review: {title: "3. Conferir e salvar", button: "Salvar calibração", items: []}
};
let wizard = null;

function median(values) {
  const sorted = [...values].sort((a, b) => a - b), mid = sorted.length >> 1;
  return sorted.length % 2 ? sorted[mid] : Math.round((sorted[mid - 1] + sorted[mid]) / 2);
}
// Leituras válidas desde o início da etapa, uma por sequência (o gateway republica a mesma leitura).
function stepReadings() {
  const seen = new Set(), list = [];
  for (const s of samples) {
    if (s.adc === null || s.link === 0 || sampleTime(s) < wizard.startedAt) continue;
    const key = s.sequence ?? s.time;
    if (seen.has(key)) continue;
    seen.add(key);
    list.push(s);
  }
  return list;
}
function stability() {
  const last = stepReadings().slice(-CALIB_STABLE_COUNT).map(s => s.adc);
  if (last.length < CALIB_STABLE_COUNT) {
    const missing = CALIB_STABLE_COUNT - last.length;
    return {stable: false, count: last.length, progress: last.length / CALIB_STABLE_COUNT,
      text: `Aguardando leituras novas: ${last.length} de ${CALIB_STABLE_COUNT} (cerca de ${missing * 30} s).`};
  }
  const range = Math.max(...last) - Math.min(...last);
  if (range > CALIB_STABLE_RANGE) {
    return {stable: false, count: last.length, progress: .75, range,
      text: `A leitura ainda está variando (${range} pontos nas últimas ${CALIB_STABLE_COUNT}). Aguarde sem mexer na haste.`};
  }
  return {stable: true, count: last.length, progress: 1, range, value: median(last),
    text: `Estável: variação de ${range} ponto${range === 1 ? "" : "s"} nas últimas ${CALIB_STABLE_COUNT} leituras.`};
}
function drawSpark(svg) {
  const width = Math.max(200, Math.round(svg.getBoundingClientRect().width)), height = 70;
  svg.replaceChildren();
  svg.setAttribute("viewBox", `0 0 ${width} ${height}`);
  const end = Date.now(), start = end - 15 * 60000;
  const list = samples.filter(s => s.adc !== null && s.link !== 0 && sampleTime(s) >= start);
  if (list.length < 2) return;
  const values = list.map(s => s.adc);
  let lo = Math.min(...values), hi = Math.max(...values);
  if (hi - lo < 30) { const mid = (hi + lo) / 2; lo = mid - 15; hi = mid + 15; }
  const x = t => 4 + (width - 8) * (t - start) / (end - start);
  const y = v => height - 6 - (height - 12) * (v - lo) / (hi - lo);
  const startX = x(Math.max(start, wizard.startedAt));
  svg.append(svgNode("rect", {x: startX, y: 0, width: Math.max(0, width - startX), height, fill: "#eaf3e5", rx: 6}));
  const points = list.map(s => `${r1(x(sampleTime(s)))},${r1(y(s.adc))}`).join(" ");
  svg.append(svgNode("polyline", {points, fill: "none", stroke: "#2f7a4f", "stroke-width": 2, "stroke-linejoin": "round"}));
  const last = list.at(-1);
  svg.append(svgNode("circle", {cx: r1(x(sampleTime(last))), cy: r1(y(last.adc)), r: 3.5, fill: "#2f7a4f"}));
}
function calibrationWarnings(dry, wet) {
  const warnings = [], diff = Math.abs(dry - wet);
  if (diff < 30) warnings.push(`Diferença pequena entre seco e úmido (${diff}). Confira o contato da haste com o solo e os fios AO, GND e o divisor.`);
  if (wet > dry) warnings.push("O úmido ficou maior que o seco. No HW-390 o ADC normalmente cai com a água: confira se as etapas não foram invertidas.");
  const previous = calibHistory.at(-1);
  if (previous && (Math.abs(previous.dry - dry) > 60 || Math.abs(previous.wet - wet) > 60)) {
    warnings.push(`Valores bem diferentes da calibração anterior (seco ${previous.dry}, úmido ${previous.wet}). Pode ser outro substrato, outra profundidade ou desgaste do sensor.`);
  }
  return warnings;
}
function percentWith(adc, dry, wet) {
  return Math.round(Math.min(100, Math.max(0, (adc - dry) * 100 / (wet - dry))));
}
function tile(label, value, note = "") {
  return `<div class="tile"><span>${label}</span><strong>${value}</strong>${note ? `<small>${note}</small>` : ""}</div>`;
}

function renderCalibration() {
  const active = Boolean(wizard);
  el("calibWizard").hidden = !active;
  el("calibSummary").hidden = active;
  el("calibStart").hidden = active;
  if (!active) {
    const last = calibHistory.at(-1);
    const source = panelCalibrated() ? "Calibração do painel" : "Calibração do sensor (firmware)";
    let html = `<div class="tiles">` +
      tile("Em uso", source, panelCalibrated() ? "recalcula todo o histórico pelo ADC" : "percentual calculado pelo ESP8266") +
      tile("Seco (0%)", panelCalibrated() ? `ADC ${adjustments.dry}` : "—") +
      tile("Úmido (100%)", panelCalibrated() ? `ADC ${adjustments.wet}` : "—") +
      tile("Última calibração", last ? fullTime.format(last.at) : "Nunca feita") + `</div>`;
    if (calibHistory.length) {
      html += `<details class="calib-history"><summary>Histórico de calibrações (${calibHistory.length})</summary><ul>` +
        [...calibHistory].reverse().map((c, i) => {
          const index = calibHistory.length - 1 - i;
          const current = adjustments.dry === c.dry && adjustments.wet === c.wet;
          return `<li><span>${fullTime.format(c.at)}</span><span>seco ${c.dry} · úmido ${c.wet}</span>` +
            (current ? `<em>em uso</em>` : `<button type="button" class="ghost" data-restore="${index}">Usar</button>`) + `</li>`;
        }).join("") + `</ul></details>`;
    }
    el("calibSummary").innerHTML = html;
    for (const button of el("calibSummary").querySelectorAll("[data-restore]")) button.onclick = () => {
      const c = calibHistory[Number(button.dataset.restore)];
      if (c) saveAdjustments({...adjustments, dry: c.dry, wet: c.wet});
    };
    return;
  }
  const step = CALIB_STEPS[wizard.step], order = ["dry", "wet", "review"], index = order.indexOf(wizard.step);
  for (const li of el("calibWizard").querySelectorAll(".stepper li")) {
    const i = order.indexOf(li.dataset.step);
    li.dataset.state = i < index ? "done" : i === index ? "current" : "";
    if (i === index) li.setAttribute("aria-current", "step"); else li.removeAttribute("aria-current");
  }
  el("calibStepTitle").textContent = step.title;
  el("calibInstructions").replaceChildren(...step.items.map(text => {
    const li = document.createElement("li");
    li.textContent = text;
    return li;
  }));
  el("calibInstructions").hidden = !step.items.length;
  el("calibNext").querySelector("span").textContent = step.button;
  el("calibBack").hidden = wizard.step === "dry";
  const reviewing = wizard.step === "review";
  el("calibLive").hidden = reviewing;
  el("calibReview").hidden = !reviewing;
  if (reviewing) {
    const {dry, wet} = wizard, current = currentAdc();
    const warnings = calibrationWarnings(dry, wet);
    el("calibReview").innerHTML = `<div class="tiles">` +
      tile("Seco (0%)", `ADC ${dry}`) + tile("Úmido (100%)", `ADC ${wet}`) +
      tile("Sensibilidade", `${numberFormat.format(Math.abs(dry - wet) / 100)} ADC`, "por ponto percentual") +
      tile("Leitura atual", current ? `${percentWith(current.value, dry, wet)}%` : "—", current ? `ADC ${current.value}` : "sem leitura recente") + `</div>` +
      (warnings.length ? `<ul class="calib-warnings">${warnings.map(w => `<li>${w}</li>`).join("")}</ul>`
        : `<p class="calib-ok">Valores coerentes. Ao salvar, o painel recalcula todo o histórico com esta calibração.</p>`);
    el("calibNext").disabled = dry === wet;
    el("calibForce").hidden = true;
    el("calibSubtitle").textContent = "Confira os valores medidos e salve.";
    return;
  }
  const stab = stability(), readings = stepReadings();
  const latest = samples.filter(s => s.adc !== null && s.link !== 0).at(-1);
  el("calibAdc").textContent = latest ? latest.adc : "—";
  el("calibStabBar").style.width = Math.round(stab.progress * 100) + "%";
  el("calibStabBar").dataset.tone = stab.stable ? "good" : stab.range !== undefined ? "warn" : "";
  el("calibStabText").textContent = stab.text;
  el("calibNext").disabled = !stab.stable;
  el("calibForce").hidden = stab.stable || readings.length < 2;
  el("calibSubtitle").textContent = wizard.step === "dry" ? "Etapa 1 de 3 · referência de solo seco." : "Etapa 2 de 3 · referência de solo úmido.";
  drawSpark(el("calibSpark"));
}

function saveAdjustments(next) {
  adjustments = sanitizeAdjustments(next);
  try {
    localStorage.setItem(adjustStoreName, JSON.stringify(adjustments));
  } catch { /* Ajuste vale só até fechar a página. */ }
  render();
}
function startWizard() {
  wizard = {step: "dry", startedAt: Date.now(), dry: null, wet: null};
  render();
  el("calibracao").scrollIntoView({behavior: "smooth", block: "start"});
  refresh();
}
function captureStep(force) {
  if (wizard.step === "review") {
    calibHistory = [...calibHistory, {at: Date.now(), dry: wizard.dry, wet: wizard.wet}].slice(-CALIB_HISTORY_MAX);
    try {
      localStorage.setItem(calibStoreName, JSON.stringify(calibHistory));
    } catch { /* Histórico só nesta página. */ }
    const {dry, wet} = wizard;
    wizard = null;
    el("calibSubtitle").textContent = "Calibração salva. A umidade de todo o histórico foi recalculada.";
    saveAdjustments({...adjustments, dry, wet});
    return;
  }
  const stab = stability();
  const value = stab.stable ? stab.value : force ? median(stepReadings().slice(-CALIB_STABLE_COUNT).map(s => s.adc)) : null;
  if (value === null) return;
  if (wizard.step === "dry") wizard = {...wizard, step: "wet", dry: value, startedAt: Date.now()};
  else wizard = {...wizard, step: "review", wet: value};
  render();
}
el("calibStart").onclick = startWizard;
el("calibNext").onclick = () => captureStep(false);
el("calibForce").onclick = () => captureStep(true);
el("calibBack").onclick = () => {
  if (wizard.step === "review") wizard = {...wizard, step: "wet", wet: null, startedAt: Date.now()};
  else wizard = {...wizard, step: "dry", dry: null, startedAt: Date.now()};
  render();
};
el("calibCancel").onclick = () => {
  wizard = null;
  el("calibSubtitle").textContent = "Assistente para medir as referências de solo seco (0%) e úmido (100%) do HW-390.";
  render();
};
el("openWizard").onclick = () => {
  el("adjustDialog").close();
  startWizard();
};

// ---- Exportação CSV ----
const csvNumber = n => n == null ? "" : String(n).replace(".", ",");
el("exportCsv").onclick = () => {
  const period = currentPeriod(), start = Date.now() - period.minutes * 60000;
  const list = (periodSamples() ?? []).filter(s => sampleTime(s) >= start && (s.adc !== null || s.moisture !== null || s.temperature !== null || s.link !== null));
  if (!list.length) return;
  const lines = ["data_hora;umidade_%;temperatura_c;adc;rssi_dbm;snr_db;enlace;sequencia"];
  for (const s of list) {
    lines.push([csvTime.format(sampleTime(s)).replace(",", ""), csvNumber(moistureOf(s)), csvNumber(s.temperature), csvNumber(s.adc), csvNumber(s.rssi),
      csvNumber(s.snr), csvNumber(s.link), csvNumber(s.sequence)].join(";"));
  }
  const now = new Date(), pad = n => String(n).padStart(2, "0");
  const stamp = `${now.getFullYear()}${pad(now.getMonth() + 1)}${pad(now.getDate())}-${pad(now.getHours())}${pad(now.getMinutes())}`;
  const blob = new Blob(["﻿" + lines.join("\r\n") + "\r\n"], {type: "text/csv;charset=utf-8"});
  const link = document.createElement("a");
  link.href = URL.createObjectURL(blob);
  link.download = `mudacontrol-${stamp}-${periodKey}.csv`;
  document.body.append(link);
  link.click();
  link.remove();
  setTimeout(() => URL.revokeObjectURL(link.href), 1000);
};

for (const button of document.querySelectorAll("[data-period]")) button.onclick = () => {
  periodKey = button.dataset.period;
  for (const b of document.querySelectorAll("[data-period]")) b.setAttribute("aria-pressed", String(b === button));
  historyMessage = "";
  render();
  loadHistory();
};
window.addEventListener("resize", () => drawCharts(Date.now()));

// ---- Atualização automática da página ----
// A publicação no GitHub Pages grava version.json; quando muda, a página recarrega sozinha.
let siteVersion = null;
async function checkVersion() {
  try {
    const response = await fetch("version.json", {cache: "no-store"});
    if (!response.ok) return;
    const {versao} = await response.json();
    if (typeof versao !== "string") return;
    if (siteVersion === null) siteVersion = versao;
    else if (versao !== siteVersion && !wizard && !el("adjustDialog").open && !el("settings").open) location.reload();
  } catch { /* Sem version.json (uso local): segue sem recarregar. */ }
}
// Celulares pausam os timers em segundo plano: ao voltar para a aba, atualiza na hora.
document.addEventListener("visibilitychange", () => {
  if (document.visibilityState !== "visible") return;
  refresh();
  loadHistory();
  checkVersion();
});

render();
refresh();
checkVersion();
setInterval(refresh, 30000);
setInterval(render, 5000);
setInterval(() => loadHistory(), 60000);
setInterval(checkVersion, 5 * 60000);
