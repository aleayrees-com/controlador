const find = (id) => document.getElementById(id);
const sessionKey = `padsToken:${location.pathname.split("/").slice(0, 3).join("/")}`;
let token = localStorage.getItem(sessionKey) || "";
let lastState = { connected: false };
const dragging = new Set();
const queued = new Map();
const sending = new Set();

async function request(path, body) {
  const response = await fetch(path.replace(/^\//, ""), {
    method: body === undefined ? "GET" : "POST",
    headers: { "Content-Type": "application/json", "X-Pads-Token": token },
    body: body === undefined ? undefined : JSON.stringify(body),
    cache: "no-store"
  });
  if (response.status === 401) {
    token = "";
    localStorage.removeItem(sessionKey);
    find("pairBox").style.display = "grid";
  }
  return response.json();
}

async function pair(event) {
  event.preventDefault();
  const answer = await request("/pair", { pin: find("pin").value });
  if (!answer.token) {
    find("pairError").textContent = "PIN inválido. Confira no notebook.";
    return;
  }
  acceptPairing(answer.token);
}

function acceptPairing(nextToken) {
  token = nextToken;
  localStorage.setItem(sessionKey, token);
  find("pairBox").style.display = "none";
  find("pairError").textContent = "";
  refresh();
}

async function pairFromQr() {
  const invitation = new URLSearchParams(location.hash.slice(1)).get("invite");
  if (!invitation) return false;
  history.replaceState(null, "", location.pathname + location.search);
  try {
    const answer = await request("/pair", { invite: invitation });
    if (answer.token) acceptPairing(answer.token);
    else find("pairError").textContent = "QR expirado. Digite o PIN mostrado no VST.";
  } catch { find("pairError").textContent = "Sem conexão. Digite o PIN quando voltar."; }
  return true;
}

async function command(cmd, slot, value) {
  if (!lastState.connected) return;
  const payload = { cmd };
  if (slot !== null) payload.slot = slot;
  if (value !== undefined) payload.value = value;
  try { await request("/command", payload); } catch { showOffline(); }
}

async function sendLatest(key) {
  if (sending.has(key)) return;
  sending.add(key);
  while (queued.has(key)) {
    const payload = queued.get(key);
    queued.delete(key);
    try { await request("/command", payload); } catch { showOffline(); break; }
  }
  sending.delete(key);
}

function queueControl(key, payload) {
  if (!lastState.connected) return;
  queued.set(key, payload);
  sendLatest(key);
}

function fillSelect(select, names, current) {
  const changed = select.options.length !== names.length
    || names.some((name, index) => select.options[index].text !== name);
  if (changed) select.replaceChildren(...names.map((name, index) => new Option(name, index)));
  if (document.activeElement !== select) select.value = String(current);
}

function paintFader(fader, value) {
  const clamped = Math.max(0, Math.min(1, value));
  const height = fader.clientHeight - 14;
  fader.querySelector(".fader-fill").style.height = `${clamped * height}px`;
  fader.querySelector(".fader-thumb").style.top = `${7 + (1 - clamped) * height - 10}px`;
  fader.setAttribute("aria-valuenow", String(Math.round(clamped * 100)));
  fader.parentElement.querySelector(".fader-value").textContent = `${Math.round(clamped * 100)}%`;
}

function moveFader(fader, slot, clientY) {
  const bounds = fader.getBoundingClientRect();
  const value = Math.max(0, Math.min(1,
    1 - (clientY - bounds.top - 7) / (bounds.height - 14)));
  paintFader(fader, value);
  queueControl(`gain${slot}`, { cmd: "gain", slot, value });
}

function attachPointerFader(fader, slot) {
  fader.addEventListener("pointerdown", (event) => {
    event.preventDefault();
    dragging.add(slot);
    fader.setPointerCapture(event.pointerId);
    moveFader(fader, slot, event.clientY);
  });
  fader.addEventListener("pointermove", (event) => {
    if (fader.hasPointerCapture(event.pointerId)) moveFader(fader, slot, event.clientY);
  });
  const finish = () => dragging.delete(slot);
  fader.addEventListener("pointerup", finish);
  fader.addEventListener("pointercancel", finish);
}

function attachKeyboardFader(fader, slot) {
  fader.addEventListener("keydown", (event) => {
    if (!["ArrowUp", "ArrowDown", "Home", "End"].includes(event.key)) return;
    event.preventDefault();
    const prior = Number(fader.getAttribute("aria-valuenow")) / 100;
    const value = event.key === "Home" ? 0 : event.key === "End" ? 1
      : Math.max(0, Math.min(1, prior + (event.key === "ArrowUp" ? .01 : -.01)));
    paintFader(fader, value);
    queueControl(`gain${slot}`, { cmd: "gain", slot, value });
  });
}

function attachFader(fader, slot) {
  attachPointerFader(fader, slot);
  attachKeyboardFader(fader, slot);
}

function createLayer(slot) {
  const card = document.createElement("div");
  card.className = "layer";
  card.innerHTML = `<strong>CAMADA 0${slot + 1}</strong><select aria-label="Tipo da camada ${slot + 1}"></select>
    <div class="fader" role="slider" tabindex="0" aria-label="Volume da camada ${slot + 1}"
      aria-valuemin="0" aria-valuemax="100"><div class="fader-track"></div>
      <div class="fader-fill"></div><div class="fader-thumb"></div></div>
    <span class="fader-value">75%</span><button class="play-button">TOCAR</button>`;
  card.querySelector("select").onchange = (event) => command("family", slot, +event.target.value);
  card.querySelector("button").onclick = () => command("play", slot, !lastState.layers[slot].play);
  attachFader(card.querySelector(".fader"), slot);
  return card;
}

function renderLayers(state) {
  const root = find("layers");
  if (root.children.length !== 4) root.replaceChildren(...[0, 1, 2, 3].map(createLayer));
  [...root.children].forEach((card, slot) => {
    const layer = state.layers[slot];
    fillSelect(card.querySelector("select"), state.families, layer.family);
    if (!dragging.has(slot)) paintFader(card.querySelector(".fader"), layer.gain);
    const button = card.querySelector("button");
    button.textContent = layer.play ? "PARAR" : "TOCAR";
    button.classList.toggle("active", layer.play);
  });
}

function createDrum(slot) {
  const button = document.createElement("button");
  button.className = "drum";
  button.innerHTML = `<strong>${"1234567890-="[slot]}</strong><small></small>`;
  button.onclick = () => command("drum", slot);
  return button;
}

function renderDrums(state) {
  const root = find("drums");
  if (root.children.length !== 12) root.replaceChildren(...Array.from({ length: 12 }, (_, i) => createDrum(i)));
  [...root.children].forEach((button, slot) => {
    const drum = state.drums[slot];
    button.querySelector("small").textContent = drum.label || "SEM SOM";
    button.classList.toggle("off", !state.armed);
    button.classList.toggle("playing", drum.playing);
    button.classList.toggle("loop", drum.loop);
  });
}

function render(state) {
  lastState = state;
  document.body.classList.toggle("offline", !state.connected);
  find("status").textContent = state.connected ? "VST CONECTADO" : "VST DESCONECTADO";
  find("status").classList.toggle("online", state.connected);
  if (!state.connected) return;
  fillSelect(find("tone"), state.tones, state.tone);
  find("bpm").textContent = state.bpm > 0 ? `${state.bpm.toFixed(1)} BPM` : "BPM —";
  renderLayers(state);
  renderDrums(state);
  find("arm").textContent = state.armed ? "BLOQUEAR DRUMS" : "ATIVAR DRUMS";
  find("arm").classList.toggle("active", state.armed);
  if (document.activeElement !== find("drumGain")) find("drumGain").value = state.drumGain;
  find("gainText").textContent = `${Math.round(state.drumGain * 100)}%`;
}

function showOffline() { render({ connected: false }); }

async function refresh() {
  if (!token) return;
  try { render(await request("/state")); } catch { showOffline(); }
}

function setView(view) {
  document.body.dataset.view = view;
  find("showMixer").classList.toggle("selected", view === "mixer");
  find("showDrums").classList.toggle("selected", view === "drums");
  if (lastState.connected) renderLayers(lastState);
}

async function toggleFullscreen() {
  try {
    if (document.fullscreenElement) await document.exitFullscreen();
    else if (document.documentElement.requestFullscreen) await document.documentElement.requestFullscreen();
  } catch { /* Some mobile browsers keep the same layout without Fullscreen API. */ }
}

find("pairForm").onsubmit = pair;
find("tone").onchange = (event) => command("tone", null, +event.target.value);
find("stop").onclick = () => command("stop", null);
find("arm").onclick = () => command("arm", null, !lastState.armed);
find("drumGain").oninput = (event) => {
  const value = +event.target.value;
  find("gainText").textContent = `${Math.round(value * 100)}%`;
  queueControl("drumGain", { cmd: "drumGain", value });
};
find("showMixer").onclick = () => setView("mixer");
find("showDrums").onclick = () => setView("drums");
find("fullscreen").onclick = toggleFullscreen;
if (!location.hash.startsWith("#invite=") && token) {
  find("pairBox").style.display = "none";
  refresh();
} else { pairFromQr(); }
setInterval(refresh, 250);
