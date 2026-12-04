"use strict";

const el = id => document.getElementById(id);
const numberFormat = new Intl.NumberFormat("pt-BR", {maximumFractionDigits: 1});
const clock = new Intl.DateTimeFormat("pt-BR", {hour: "2-digit", minute: "2-digit"});
const fullTime = new Intl.DateTimeFormat("pt-BR", {day: "2-digit", month: "2-digit", hour: "2-digit", minute: "2-digit", second: "2-digit"});
const storeName = "mudacontrol.channel.v1";
let config = null;
try {
  const saved = JSON.parse(sessionStorage.getItem(storeName));
  if (saved && /^[1-9]\d{0,11}$/.test(saved.id) && typeof saved.key === "string") config = saved;
} catch { /* O painel também funciona sem armazenamento do navegador. */ }

let samples = [], intervalMinutes = 30, request = null, message = "";
let missingFields = [];
function numeric(value, min, max) {
  if (value == null || String(value).trim() === "") return null;
  const n = Number(value);
  return Number.isFinite(n) && n >= min && n <= max ? n : null;
}
function decode(feed) {
  return {time: Date.parse(feed.created_at), moisture: numeric(feed.field1, 0, 100),
    adc: numeric(feed.field2, 0, 1023), rssi: numeric(feed.field3, -200, 10),
    snr: numeric(feed.field4, -40, 30), link: numeric(feed.field5, 0, 1),
    sequence: numeric(feed.field6, 0, 4294967295), age: numeric(feed.field7, 0, 4294967295)};
}
function demo() {
  const end = Math.floor(Date.now() / 30000) * 30000;
  return Array.from({length: 100}, (_, i) => {
    const moisture = Math.round(50 + i / 9 + 5 * Math.sin(i / 14) + 1.4 * Math.sin(i / 3));
    return {time: end - (99 - i) * 30000, moisture, adc: 850 - moisture * 5,
      rssi: -82 + Math.round(3 * Math.sin(i)), snr: 8.5, link: 1, age: 2, sequence: 315 + 3 * i};
  });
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
function drawChart(now) {
  const svg = el("chart"), width = Math.max(230, Math.round(svg.getBoundingClientRect().width));
  const height = Math.max(130, Math.round(svg.getBoundingClientRect().height));
  const start = now - intervalMinutes * 60000, left = 34, right = width - 18, bottom = height - 26;
  const x = t => left + (right - left) * (t - start) / (now - start);
  const y = v => bottom - (bottom - 10) * v / 100;
  svg.replaceChildren();
  svg.setAttribute("viewBox", `0 0 ${width} ${height}`);
  for (const value of [0, 25, 50, 75, 100]) {
    svg.append(svgNode("line", {x1: left, x2: right, y1: y(value), y2: y(value), stroke: "#dbe4db", "stroke-dasharray": "3 5"}),
      svgNode("text", {x: left - 7, y: y(value) + 4, "text-anchor": "end"}, value));
  }
  const ticks = width < 550 ? 3 : 6;
  for (let i = 0; i <= ticks; i++) {
    const t = start + (now - start) * i / ticks;
    svg.append(svgNode("text", {x: x(t), y: height - 4, "text-anchor": i === 0 ? "start" : i === ticks ? "end" : "middle"}, clock.format(t)));
  }
  let segment = [], lastTime = 0, count = 0;
  function finish() {
    if (!segment.length) return;
    const points = segment.map(p => p.join(",")).join(" ");
    svg.append(svgNode("polygon", {points: `${segment[0][0]},${bottom} ${points} ${segment.at(-1)[0]},${bottom}`, fill: "#d8edcd", opacity: ".78"}),
      svgNode("polyline", {points, fill: "none", stroke: "#348055", "stroke-width": "2.8"}));
    const [cx,cy] = segment.at(-1);
    svg.append(svgNode("circle", {cx,cy,r:3.5,fill:"#245c3b"}));
    segment = [];
  }
  for (const s of samples) {
    const t = s.time - (s.age ?? 0) * 1000;
    if (t < start || t > now) continue;
    if (s.link === 0 || s.moisture === null || t - lastTime > 75000) finish();
    if (s.link !== 0 && s.moisture !== null) {
      segment.push([x(t), y(s.moisture)]);
      lastTime = t;
      count++;
    }
  }
  finish();
  el("plotEmpty").hidden = count > 0;
  el("plotEmpty").textContent = "Sem leituras de umidade calibradas neste intervalo.";
  svg.setAttribute("aria-label", `Umidade do solo nos últimos ${intervalMinutes} minutos, ${count} leituras.`);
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
  el("notice").textContent = message;
  el("notice").hidden = !message;
  const moisture = fresh ? latest.moisture : null;
  el("moisture").textContent = fmt(moisture);
  if (moisture !== null) {
    const unit = document.createElement("small");
    unit.textContent = "%";
    el("moisture").append(unit);
  }
  el("fill").style.width = (moisture ?? 0) + "%";
  const adcDetails = [];
  if (fresh && latest.adc !== null) adcDetails.push(`ADC ${fmt(latest.adc)}`);
  if (moisture !== null) adcDetails.push("Escala relativa calibrada");
  else if (adcDetails.length) adcDetails.push(missingFields.includes(1) ? "Field 1 desabilitado" : "Aguardando calibração");
  el("adc").textContent = adcDetails.join(" · ") || "Aguardando leitura atual";
  status("gateway", !latest ? "Aguardando" : recent ? "Online" : "Sem atualização", recent ? "good" : latest ? "warn" : "");
  el("published").textContent = latest ? "Publicação em " + fullTime.format(latest.time) : "Aguardando publicação";
  status("linkState", recent && linkKnown ? (latest.link ? "Conectado" : "Sem sinal") : "Desconhecido", recent && linkKnown ? (latest.link ? "good" : "warn") : "");
  if (recent && !linkKnown) el("signal").textContent = "Estado ausente no Field 5";
  else if (fresh) el("signal").textContent = `RSSI ${fmt(latest.rssi, " dBm")} · SNR ${fmt(latest.snr, " dB")}`;
  else el("signal").textContent = "ESP8266 ⇄ ESP32";
  el("rows").replaceChildren();
  for (const s of samples.slice(-6).reverse()) {
    const row = document.createElement("tr");
    for (const value of [fullTime.format(s.time), fmt(s.moisture, "%"), fmt(s.adc), fmt(s.rssi, " dBm"), fmt(s.sequence)]) row.insertCell().textContent = value;
    const tag = document.createElement("span");
    tag.className = "state";
    tag.dataset.tone = s.link === 1 ? "good" : s.link === 0 ? "warn" : "";
    tag.textContent = s.link === 1 ? "Conectado" : s.link === 0 ? "Sem sinal" : "Desconhecido";
    row.insertCell().append(tag);
    el("rows").append(row);
  }
  if (!samples.length) {
    const row = el("rows").insertRow(), cell = row.insertCell();
    cell.colSpan = 6;
    cell.textContent = "Aguardando transmissões do gateway.";
  }
  drawChart(now);
}
async function refresh() {
  if (!config) { samples = demo(); render(); return; }
  if (request) return;
  const controller = new AbortController();
  request = controller;
  const timer = setTimeout(() => controller.abort(), 12000);
  const url = new URL(`https://api.thingspeak.com/channels/${config.id}/feeds.json`);
  url.searchParams.set("results", "100");
  if (config.key) url.searchParams.set("api_key", config.key);
  try {
    const response = await fetch(url, {signal: controller.signal, cache: "no-store", referrerPolicy: "no-referrer", credentials: "omit"});
    if (!response.ok) throw new Error();
    const data = await response.json();
    if (!Array.isArray(data?.feeds)) throw new Error();
    if (request !== controller) return;
    samples = data.feeds.map(decode).filter(s => Number.isFinite(s.time)).sort((a,b) => a.time-b.time);
    missingFields = data.channel ? [1,2,3,4,5,6,7].filter(n => !Object.hasOwn(data.channel, "field" + n)) : [];
    message = samples.length ? "" : "Canal conectado. Aguardando a primeira publicação do ESP32.";
    if (missingFields.length) {
      message = `O canal não informa os campos ${missingFields.join(", ")}. Habilite-os em Channel Settings no ThingSpeak e salve para receber a telemetria completa nas próximas publicações.`;
    }
  } catch {
    if (request !== controller) return;
    message = "Falha ao consultar o ThingSpeak. Confira a internet, o ID do canal e a chave de leitura. Nova tentativa automática em até 30 s.";
  } finally {
    clearTimeout(timer);
    if (request === controller) { request = null; render(); }
  }
}
function changeChannel(next) {
  if (request) request.abort();
  request = null;
  config = next;
  samples = [];
  missingFields = [];
  message = next ? "Consultando o canal…" : "";
  try {
    if (next) sessionStorage.setItem(storeName, JSON.stringify(next));
    else sessionStorage.removeItem(storeName);
  } catch { /* Sessão apenas em memória. */ }
  el("readKey").value = "";
  el("settings").close();
  render();
  refresh();
}
el("configure").onclick = () => {
  el("channel").value = config?.id ?? "";
  el("readKey").value = config?.key ?? "";
  el("disconnect").hidden = !config;
  el("settings").showModal();
};
el("cancel").onclick = () => el("settings").close();
el("disconnect").onclick = () => changeChannel(null);
el("channelForm").onsubmit = e => {
  e.preventDefault();
  changeChannel({id: el("channel").value.trim(), key: el("readKey").value.trim()});
};
for (const button of document.querySelectorAll("[data-min]")) button.onclick = () => {
  intervalMinutes = Number(button.dataset.min);
  for (const b of document.querySelectorAll("[data-min]")) b.setAttribute("aria-pressed", String(b === button));
  drawChart(Date.now());
};
window.addEventListener("resize", () => drawChart(Date.now()));
render();
refresh();
setInterval(refresh, 30000);
setInterval(render, 5000);
