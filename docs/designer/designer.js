// The PS menu theme designer. The engine (data.js, from designer/engine.c) is
// the plugin's own code: it reads theme.ini, says what each setting is and
// draws the menu. This page keeps the settings, writes theme.ini and shows
// the result. No server and no libraries.
"use strict";
(() => {
const W = 960, H = 544, D = window.DATA;
const $ = id => document.getElementById(id);
const LANG_NAMES = ["Japanese", "English (US)", "French", "Spanish", "German", "Italian", "Dutch", "Portuguese", "Russian",
  "Korean", "Chinese (traditional)", "Chinese (simplified)", "Finnish", "Swedish", "Danish", "Norwegian", "Polish",
  "Portuguese (Brazil)", "English (UK)", "Turkish"];
const ICONS = ["resume", "quit", "livearea"];
const NONE = 0x01000000;
const INT = 0, DEC = 1, BOOL = 2, COLOR = 3, STR = 4, ENUM = 5; // theme.c's TK_

// ---------------------------------------------------------------- the engine
let E, mem;
const enc = new TextEncoder(), dec = new TextDecoder();
const str = p => { const u = new Uint8Array(mem.buffer); let q = p; while (u[q]) q++; return dec.decode(u.slice(p, q)); };
const put = (p, s, max) => { // UTF-8 and a 0
  let b = enc.encode(s);
  if (b.length > max - 1) b = enc.encode(dec.decode(b.slice(0, max - 1)).replace(/\uFFFD+$/, ""));
  const u = new Uint8Array(mem.buffer);
  u.set(b, p);
  u[p + b.length] = 0;
  return b.length;
};

// Text as the plugin asks for it (menu_draw.c, MdTextFn): s centred in an
// aw x ah strip of 8-bit alpha, cut with an ellipsis at maxw; its width.
const tc = document.createElement("canvas"), tx = tc.getContext("2d", { willReadFrequently: true });
function drawText(sp, size, bold, a, aw, ah, base, maxw) {
  let s = str(sp);
  const u = new Uint8Array(mem.buffer, a, aw * ah);
  u.fill(0);
  if (!s) return -1;
  if (tc.width !== aw || tc.height !== ah) { tc.width = aw; tc.height = ah; }
  tx.clearRect(0, 0, aw, ah);
  tx.font = `${bold ? "bold " : ""}${(size * 0.109).toFixed(1)}px "Helvetica Neue", Arial, "Hiragino Sans", "Apple SD Gothic Neo", "PingFang SC", "Noto Sans CJK JP", "Yu Gothic", "Malgun Gothic", "Microsoft YaHei", sans-serif`;
  const width = t => Math.round(tx.measureText(t).width);
  let w = width(s);
  if (maxw > 0 && w > maxw) {
    const c = [...s];
    while (c.length && width(c.join("").trimEnd() + "…") > maxw) c.pop();
    s = c.join("").trimEnd() + "…";
    w = width(s);
  }
  tx.fillStyle = "#fff";
  tx.fillText(s, (aw - w) >> 1, base);
  const px = tx.getImageData(0, 0, aw, ah).data;
  for (let i = 0; i < u.length; i++) { // steeper edges, as the plugin makes them
    const v = px[i * 4 + 3];
    if (v) u[i] = Math.max(0, Math.min(255, Math.trunc((v - 40) * 255 / 175)));
  }
  return w;
}

// ---------------------------------------------------------------- the settings
const keys = []; // {id, sec, key, type, lo, hi, names, def}, from theme.c's table
const byId = {};
const TEXT_SECS = ["heading", "button.resume", "button.quit", "button.livearea"];
// set: only what differs from the usual menu, as theme.ini text, by "section|key"
let state = { folder: "My theme", set: {}, icons: {} }; // icons: name -> {png, w, h, rgba}

const hex = v => "#" + (v & 0xFFFFFF).toString(16).padStart(6, "0").toUpperCase();
function shown(k, v) { // the engine's number as theme.ini text
  switch (k.type) {
    case DEC: return String(v / 10);
    case COLOR: return v === NONE ? "none" : hex(v);
    case STR: return str(v);
    case ENUM: return k.names.split("|")[v];
    default: return String(v);
  }
}
const get = id => id in state.set ? state.set[id] : byId[id] ? byId[id].def : id === "heading|text" ? "game" : "";
const num = id => Number(get(id));
function set(id, v) {
  v = String(v);
  const def = byId[id] ? byId[id].def : id === "heading|text" ? "game" : "";
  if (v === def) delete state.set[id];
  else state.set[id] = v;
}
const clean = s => { // " ;" would start a comment in theme.ini
  const t = s.replace(/[\r\n\t]+/g, " ");
  if (/\s;/.test(t)) setTimeout(() => say("A ; after a space starts a comment in theme.ini, so it is saved as a comma.", true), 0);
  return t.replace(/\s;/g, ",").trim();
};

function writeIni() {
  const out = ["format=1"], done = new Set();
  const line = (id, key) => { if (state.set[id] !== undefined && state.set[id] !== "") out.push(`${key}=${state.set[id]}`); };
  out.push(`version=${get("|version")}`);
  line("|name", "name");
  line("|author", "author");
  for (const k of keys) {
    if (!k.sec || done.has(k.sec)) continue;
    done.add(k.sec);
    const at = out.length;
    if (TEXT_SECS.includes(k.sec))
      for (const t of ["text", ...D.codes.map(c => "text_" + c)]) line(`${k.sec}|${t}`, t);
    for (const j of keys) if (j.sec === k.sec) line(j.id, j.key);
    if (k.sec === "heading" && state.set["heading|text"] === "") out.splice(at, 0, "text=none");
    if (out.length > at) out.splice(at, 0, "", `[${k.sec}]`);
  }
  return out.join("\n") + "\n";
}

// theme.ini into settings. The engine reads it, so what it takes, limits or
// leaves out is as on the Vita; only the texts in other languages are read here.
function readIni(ini) {
  const bad = E.e_read(put(E.e_ini(), ini, 65536), -1, 0), line = E.e_bad_line(), s = {};
  for (const k of keys) {
    const v = shown(k, E.e_value(k.i));
    if (v !== k.def && k.id !== "|format") s[k.id] = v;
  }
  if (!/^\s*name\s*=/im.test(ini)) delete s["|name"]; // else the usual menu's, Full
  let sec = "";
  for (let l of ini.replace(/^\uFEFF/, "").split("\n")) {
    l = l.trim();
    if (!l || l[0] === ";" || l[0] === "#") continue;
    l = l.replace(/\s;.*$/, "").trim();
    const m = /^\[(.*)\]$/.exec(l);
    if (m) { sec = m[1].toLowerCase(); continue; }
    const q = l.indexOf("=");
    if (q < 0 || !TEXT_SECS.includes(sec)) continue;
    const key = l.slice(0, q).trim().toLowerCase(), v = l.slice(q + 1).trim();
    if (key === "text" || (key.startsWith("text_") && D.codes.includes(key.slice(5)))) {
      const id = `${sec}|${key}`;
      delete s[id];
      if (id === "heading|text") { if (v.toLowerCase() !== "game") s[id] = /^(paused|none)$/i.test(v) ? v.toLowerCase() : v || "none"; }
      else if (v) s[id] = v;
    }
  }
  return { set: s, bad, line };
}

// ---------------------------------------------------------------- drawing
const screen = $("screen").getContext("2d");
let lang = 1, focus = 0, gameIcon, usable = false;

function feedIcon(k, ic) {
  if (ic) new Uint8Array(mem.buffer).set(ic.rgba, E.e_image());
  E.e_icon(k, ic ? ic.w : 0, ic ? ic.h : 0);
}
function layout(ini, l) { // reads and places the theme for a language: 0, or < 0
  E.e_read(put(E.e_ini(), ini, 65536), l, 0);
  put(E.e_string(0), $("title").value.trim() || "Game", 256);
  D.texts[l].forEach((t, i) => put(E.e_string(i + 1), t, 256));
  feedIcon(-1, gameIcon);
  ICONS.forEach((n, i) => feedIcon(i, state.icons[n]));
  return E.e_draw(l === 0 ? 1 : 0); // Japanese Vitas confirm with circle
}
// What the status box says: from the drawing (each frame) and from the 20
// languages (a moment later). Each note is [text, "bad" | "warn"].
const health = { draw: { usable: true, notes: [] }, langs: [], read: [] }; // read: from reading a theme.ini, until the next change
const FORMAT = 1, FORMAT_NEEDS = { 1: "1.3.0" }; // the theme format this designer writes, and the plugin it needs
function showHealth() {
  const d = health.draw, notes = [...health.read, ...d.notes, ...health.langs], box = $("health");
  const level = notes.some(n => n[1] === "bad") ? "bad" : notes.length ? "warn" : "ok";
  box.className = level;
  $("status").textContent = health.read.some(n => n[1] === "bad") ? "This theme needs a newer Return to Launcher" : !d.usable ? "The Vita can't use this theme" : d.long ? "The Vita can't read all of this theme"
    : level === "bad" ? "Not usable in every language" : level === "warn" ? "Works on the Vita, but check these" : "Ready for the Vita";
  const ul = $("notes");
  ul.replaceChildren(...(level === "ok"
    ? [el("li", { className: "plain", textContent: get("buttons|label") !== "none" ? "Text fits in all 20 languages" : "No problems found" })]
    : notes.map(([t, l]) => el("li", { className: l, textContent: t }))));
  for (const b of [$("save"), $("save2")]) {
    b.classList.toggle("warn", level !== "ok");
    b.title = level === "ok" ? "Download the theme as a .zip" : "Download the theme as a .zip (see the notes under the preview first)";
  }
}
function draw() {
  const ini = writeIni(), notes = [];
  usable = layout(ini, lang) === 0;
  const long = enc.encode(ini).length > E.e_ini_max();
  if (usable) {
    E.e_compose(focus);
    screen.putImageData(new ImageData(new Uint8ClampedArray(mem.buffer.slice(E.e_screen(), E.e_screen() + W * H * 4)), W, H), 0, 0);
    if (long) notes.push(["It reads only the first 8 KB of theme.ini: use fewer or shorter texts.", "bad"]);
    if (E.e_used() >= 85) notes.push([`It is near the most a menu can hold (${E.e_used()}%): fewer or smaller parts would leave room.`, "warn"]);
    if (num("panel|show")) { // a button half on the panel is likely a slip
      const P = rect(6), out = [0, 1, 2].map(rect).filter(b => b[2] > b[0]).filter(b => { const x = (b[0] + b[2]) / 2, y = (b[1] + b[3]) / 2, on = x >= P[0] && x <= P[2] && y >= P[1] && y <= P[3]; return on && (b[0] < P[0] || b[2] > P[2] || b[1] < P[1] || b[3] > P[3]); });
      if (out.length) notes.push([`${out.length === 1 ? "A button goes" : "Buttons go"} past the panel's edge.`, "warn"]);
    }
  } else {
    const why = str(E.e_why());
    notes.push([`${why[0].toUpperCase()}${why.slice(1)}. ${/neither text nor icon/.test(why) ? "Turn on Buttons' icons, or set Show text to Always. Until then the Vita" : "The Vita"} would show its built-in menu instead.`, "bad"]);
  }
  health.draw = { usable, long, notes };
  if (!usable) health.langs = health.langs.filter(n => n[0].startsWith("The Vita's font")); // those wait for a theme it can use
  showHealth();
  screen.canvas.style.opacity = usable ? 1 : 0.35;
  if (document.activeElement !== $("ini")) $("ini").value = ini;
  mark();
}
let queued = false;
function redraw() { // once a frame
  if (!queued) {
    queued = true;
    requestAnimationFrame(() => { queued = false; draw(); });
  }
  clearTimeout(redraw.check);
  redraw.check = setTimeout(checkLanguages, 500);
}
function checkLanguages() {
  const ini = writeIni(), want = num("buttons|text_size") * 10, small = [], bad = [];
  if (usable) {
    const labels = get("buttons|label") !== "none";
    for (let l = 0; l < 20; l++) {
      if (layout(ini, l) < 0) { bad.push(LANG_NAMES[l]); bad.why = bad.why || str(E.e_why()); }
      else if (labels && E.e_label_size() < want) small.push(`${LANG_NAMES[l]} (${E.e_label_size() / 10})`);
    }
    layout(ini, lang); // the one shown again, for clicks
  }
  const all = small.length === 20 && small.every(x => x.endsWith(small[0].slice(small[0].indexOf(" ("))));
  const emoji = [...new Set(Object.entries(state.set).filter(([k]) => /\|text/.test(k)).flatMap(([, v]) => v.match(/[\u{1F000}-\u{1FFFF}\u{2600}-\u{27BF}\u{FE0F}]/gu) || []))];
  const n = [];
  if (emoji.length) n.push([`The Vita's font has no ${emoji.join(" ")}: it would show a blank instead.`, "warn"]);
  if (usable && bad.length) n.push([`Can't be used in ${bad.join(", ")}: ${bad.why}. Vitas in those languages would show the built-in menu. Pick one as the language to see it.`, "bad"]);
  else if (usable && all) n.push([`The buttons' text is made smaller to fit, in every language (to ${small[0].slice(small[0].indexOf("(") + 1, -1)}). Make the buttons wider, their text smaller, or let them fit their text (Width type).`, "warn"]);
  else if (usable && small.length) n.push([`The buttons' text is made smaller to fit in: ${small.join(", ")}. Wider buttons would give it room.`, "warn"]);
  health.langs = n;
  showHealth();
}

// made-up game pictures
const pic = document.createElement("canvas");
pic.width = W;
pic.height = H;
const px = pic.getContext("2d", { willReadFrequently: true });
let ownPicture = null;
// The made-up game, Sunset Ridge, in a paused game's colours: cold blues, a
// near-black front and a few warm lights. Its icon has the same evening sky.
const fade = (g, y0, y1, ...c) => { const f = g.createLinearGradient(0, y0, 0, y1); c.forEach(([a, v]) => f.addColorStop(a, v)); return f; };
const glow = (g, x, y, r, c) => { const f = g.createRadialGradient(x, y, 0, x, y, r); f.addColorStop(0, c); f.addColorStop(1, c.slice(0, 7) + "00"); g.fillStyle = f; g.fillRect(x - r, y - r, 2 * r, 2 * r); };
const shape = (g, c, p) => { g.fillStyle = c; g.fill(new Path2D(p)); };
function street(g,c){ // the platform in front: roof, dark room, floor, lamps
  g.fillStyle = c.room; g.fillRect(0, 316, 640, 150);
  g.fillStyle = c.roof; g.fillRect(0, 300, 660, 18); g.fillStyle = c.edge; g.fillRect(0, 300, 660, 3);
  g.fillStyle = c.roof; g.fillRect(622, 316, 20, 150);
  g.fillStyle = c.floor; g.fillRect(0, 464, W, 80); g.fillStyle = c.edge; g.fillRect(0, 464, W, 3);
  g.fillStyle = c.door; g.fillRect(150, 372, 84, 92);
  g.strokeStyle = c.edge; g.lineWidth = 3; g.beginPath(); g.moveTo(560, 286); g.lineTo(560, 464); g.moveTo(590, 286); g.lineTo(590, 464); for(let y = 300; y<460; y+=18){g.moveTo(560, y); g.lineTo(590, y)}g.stroke();
  for(const [x, y, b] of [[330, 346, 464], [760, 250, 464], [470, 214, 300]]){glow(g, x, y+8, 95, c.lamp); g.fillStyle = "#0b1118"; g.fillRect(x+16, y, 5, b-y); g.fillRect(x-16, y-6, 40, 7); g.fillStyle = "#ffe3a6"; g.fillRect(x-12, y+1, 24, 4)}
  g.fillStyle = "#b23a2c"; g.fillRect(440, 418, 30, 46); g.fillStyle = "#e0a040"; g.fillRect(440, 434, 30, 8);
}
function pass(g, c) { // the mountain pass
  g.fillStyle = fade(g, 0, 330, ...c.sky); g.fillRect(0, 0, W, H);
  for (const [x, y, w, h, k] of [[120, 60, 260, 34, c.cloud], [420, 40, 300, 40, c.cloud], [760, 80, 260, 36, c.cloud], [250, 120, 240, 22, c.lit], [600, 130, 300, 20, c.lit], [60, 150, 220, 18, c.wisp], [860, 165, 240, 20, c.wisp]]){g.fillStyle = k; for(let i = -3; i<4; i++){g.beginPath(); g.ellipse(x+i*w/7, y+(i%2)*h/5, w/6, h*(1-Math.abs(i)/6), 0, 0, 7); g.fill()}}
  shape(g, c.far, "M0 230 90 150 170 210 260 165 380 235 500 175 600 160 700 225 800 170 890 110 960 180V544H0Z");
  shape(g, c.near, "M0 280 110 215 230 270 350 225 470 280 620 230 740 275 860 205 960 250V544H0Z");
  g.strokeStyle = c.bridge; g.lineWidth = 4; g.beginPath(); g.moveTo(0, 252); g.lineTo(W, 262); g.moveTo(0, 284); g.lineTo(W, 294); for(let x = 0; x<W; x+=32){g.moveTo(x, 252+x/96); g.lineTo(x+32, 285+x/96); g.moveTo(x+32, 252+x/96); g.lineTo(x, 285+x/96)}g.stroke();
  g.fillStyle = c.bridge; g.fillRect(836, 290, 44, 180);
  street(g, c);
}
const EVENING = { sky: [[0, "#2c3a50"], [.45, "#5d6f8a"], [.8, "#c9a9a0"], [1, "#7f8da6"]], cloud: "#33425ab0", wisp: "#46587299", lit: "#d9b3a478",
  far: "#5f7390", near: "#3f5270", bridge: "#22304a", room:"#0d141d", roof:"#24404a", edge:"#5d8288", floor:"#16252d", door:"#5e6f7c", lamp:"#ffc977aa"};
const DAY = { sky: [[0, "#5aa9e6"], [.5, "#a8d8f5"], [1, "#eef8fc"]], cloud: "#ffffffd0", wisp: "#ffffffa0", lit: "#ffffffe0",
  far: "#a9c4da", near: "#7fa3bd", bridge: "#5b7a92", room:"#54697a", roof:"#8fb0b8", edge:"#e4f1f2", floor:"#b9c7c4", door:"#dfe8ec", lamp:"#fff4d000"};
function foundry(g){
  g.fillStyle = fade(g, 0, H, [0, "#141d27"], [.5, "#2b3d4b"], [1, "#1a2028"]); g.fillRect(0, 0, W, H);
  glow(g, 90, 190, 190, "#e8702fcc"); glow(g, 790, 390, 230, "#f08a35dd"); glow(g, 890, 230, 120, "#d8652aaa");
  shape(g, "#3a4f5d", "M560 544V150Q560 70 680 70T800 150V544Z"); shape(g, "#2c3e4b", "M590 544V190Q590 120 680 120T770 190V544Z");
  g.fillStyle = "#1c2833"; for(const [x, w, y] of [[30, 26, 40], [190, 34, 0], [300, 18, 60], [420, 40, 20], [840, 30, 60], [920, 40, 0]])g.fillRect(x, y, w, H);
  g.fillRect(0, 96, W, 9); g.fillRect(380, 150, W, 7);
  g.fillStyle = "#ffb25a"; for(const [x, y, w, h] of [[660, 360, 40, 60], [776, 250, 14, 20], [776, 300, 14, 20], [60, 170, 12, 26], [100, 186, 16, 16]])g.fillRect(x, y, w, h);
  street(g, {room:"#0a0f15", roof:"#263b46", edge:"#58777f", floor:"#121c23", door:"#56646e", lamp:"#ffb35caa"});
}
function ridge(g) { // the icon, 128 x 128
  g.fillStyle = fade(g, 0, 100, [0, "#33476b"], [0.45, "#7384a6"], [0.85, "#f2b79c"]);
  g.fillRect(0, 0, 128, 128);
  g.fillStyle = "#ffe9c4";
  g.beginPath();
  g.arc(64, 60, 19, 0, 7);
  g.fill();
  shape(g, fade(g, 60, 128, [0, "#5c7196"], [1, "#8d90ab"]), "M0 84Q18 60 34 72T62 76 96 62 128 80V128H0Z");
  shape(g, fade(g, 86, 128, [0, "#2b3f5e"], [1, "#101a2b"]), "M0 100Q28 84 60 98T128 92V128H0Z");
}
function gamePicture(kind) {
  if (kind === "own" && ownPicture) {
    const s = Math.max(W / ownPicture.width, H / ownPicture.height), w = ownPicture.width * s, h = ownPicture.height * s;
    px.fillStyle = "#000";
    px.fillRect(0, 0, W, H);
    px.drawImage(ownPicture, (W - w) / 2, (H - h) / 2, w, h);
  } else if (kind === "evening") pass(px, EVENING);
  else if (kind === "bright") pass(px, DAY);
  else if (kind === "dark") foundry(px);
  new Uint8Array(mem.buffer).set(px.getImageData(0, 0, W, H).data, E.e_game());
}

// ---------------------------------------------------------------- pictures
// createImageBitmap can't read an SVG: it is drawn with its longer side at
// `side`, so a 24 x 24 one is as sharp as a large one.
const isSvg = f => f.type === "image/svg+xml" || /\.svg$/i.test(f.name || "");
async function decode(blob, side) {
  if (!isSvg(blob)) return createImageBitmap(blob);
  const v = new DOMParser().parseFromString(await blob.text(), "image/svg+xml").documentElement;
  if (v.nodeName !== "svg") throw new Error("not an SVG");
  const len = a => { const t = v.getAttribute(a) || ""; return /%/.test(t) ? 0 : parseFloat(t) || 0; };
  const vb = (v.getAttribute("viewBox") || "").trim().split(/[\s,]+/).map(Number), boxed = vb.length === 4 && vb[2] > 0 && vb[3] > 0;
  const w = len("width") || (boxed ? vb[2] : 100), h = len("height") || (boxed ? vb[3] : 100), k = side / Math.max(w, h);
  if (!boxed) v.setAttribute("viewBox", `0 0 ${w} ${h}`);
  v.setAttribute("width", Math.max(1, Math.round(w * k)));
  v.setAttribute("height", Math.max(1, Math.round(h * k)));
  const i = new Image();
  i.src = "data:image/svg+xml;charset=utf-8," + encodeURIComponent(new XMLSerializer().serializeToString(v));
  await i.decode();
  return i;
}
// Whether the plugin's own decoder (png.c) reads this PNG as the browser
// does: 8 bits, see-through only from a palette or an alpha channel, and a
// file its buffer holds (menu_art.c ART_FILE). Others are saved anew.
function vitaReads(u) {
  if (u.length < 45 || u.length >= 0x18000 || u[0] !== 0x89 || u[1] !== 0x50 || u[24] !== 8) return false;
  const v = new DataView(u.buffer, u.byteOffset, u.length), type = u[25];
  if (type === 3 || type === 4 || type === 6) return true;
  for (let p = 8; p + 8 <= u.length; p += 12 + v.getUint32(p)) if (v.getUint32(p + 4) === 0x74524E53) return false; // tRNS
  return true;
}
async function pictureOf(blob, most) { // {png, w, h, rgba}, at most `most` a side
  const bm = await decode(blob, most), s = Math.min(1, most / Math.max(bm.width, bm.height));
  const c = document.createElement("canvas");
  c.width = Math.max(1, Math.round(bm.width * s));
  c.height = Math.max(1, Math.round(bm.height * s));
  const g = c.getContext("2d", { willReadFrequently: true });
  g.imageSmoothingQuality = "high";
  g.drawImage(bm, 0, 0, c.width, c.height);
  const own = s === 1 && !isSvg(blob) ? new Uint8Array(await blob.arrayBuffer()) : null;
  const out = own && vitaReads(own) ? own : new Uint8Array(await (await new Promise(r => c.toBlob(r, "image/png"))).arrayBuffer());
  return { png: out, w: c.width, h: c.height, rgba: g.getImageData(0, 0, c.width, c.height).data,
    url: c.toDataURL() };
}
const fromBase64 = s => Uint8Array.from(atob(s), c => c.charCodeAt(0));
const png = bytes => new Blob([bytes], { type: "image/png" });

// ---------------------------------------------------------------- the form
const LABEL = { // what the settings are called here; the rest: their own name
  "button|color_bottom": "End colour", "button:active|color_bottom": "End colour",
  "|version": "Version", "|name": "Name", "|author": "Author", "background|source": "Show", "background|color": "Colour",
  "overlay": "Tint", "overlay_opacity": "Tint opacity", "color": "Colour", "color_bottom": "Colour at bottom",
  "around": "Placed", "padding_top": "Extra at top", "padding_bottom": "Extra at bottom", "radius": "Round corners",
  "border": "Outline", "border_color": "Outline colour", "color_2": "Middle colour", "color_3": "2nd middle colour", "color_angle": "Angle",
  "border_color_bottom": "Outline end", "border_color_2": "Outline middle", "border_color_3": "Outline 2nd middle", "border_angle": "Outline angle", "border_opacity": "Outline opacity", "align": "Align",
  "x": "Left to right", "y": "Top to bottom", "anchor": "Position from", "width_mode": "Width type", "text_size": "Text size",
  "label": "Show text", "label_position": "Text position", "label_gap": "Gap to text", "text_offset_x": "Move text across",
  "text_offset_y": "Move text down", "offset_x": "Move across", "offset_y": "Move down", "text": "Text colour", "icon": "Icon colour",
  "text_opacity": "Text opacity", "position": "Placed", "tint": "Colours", "fade": "Fade the ends", "reach": "Reach past buttons",
  "gap": "Gap", "buttons|padding": "Side padding", "show": "Show",
};
const CHOICE = { "background|source": { game: "The paused game", color: "A colour" }, "panel|around": { none: "Anywhere", buttons: "Around the buttons" },
  "buttons|direction": { vertical: "Stacked", horizontal: "Side by side" }, "buttons|anchor": { left: "Its left edge", center: "Its middle", right: "Its right edge" },
  "buttons|width_mode": { fixed: "Fixed", equal: "Equal, fits widest text", fit: "Each fits its text" },
  "buttons|label": { always: "Always", active: "Only highlighted", none: "Never" }, "buttons|label_position": { inside: "Inside", below: "Below" },
  "icons|position": { left: "Left of text", right: "Right of text", above: "Above text" }, "icons|tint": { none: "The icon's own", color: "The theme's" } };
const is = (id, v) => get(id) === v;
const bordered = s => () => num(`${s}|border`) > 0;
const WHEN = id => { // is a setting of use now?
  const [s, k] = id.split("|");
  if (s === "background" && k !== "source") return is("background|source", k.startsWith("color") ? "color" : "game");
  if (s === "panel" && k !== "show") {
    if (!num("panel|show")) return false;
    if (["x", "y", "width", "height"].includes(k)) return is("panel|around", "none");
    if (k.startsWith("padding")) return is("panel|around", "buttons");
  }
  if (["game_icon", "icons", "hints"].includes(s) && k !== "show" && !num(`${s}|show`)) return false;
  if (s === "heading" && is("heading|text", "none") && !D.codes.some(c => get(`heading|text_${c}`))) return k.startsWith("text");
  if (s === "buttons") {
    if (["text_size", "bold", "text_offset_x", "text_offset_y", "label_position"].includes(k)) return !is("buttons|label", "none");
    if (k === "label_gap") return is("buttons|label_position", "below") && !is("buttons|label", "none");
  }
  if (s.startsWith("button.") && ["x", "y", "width", "height"].includes(k)) return ["x", "y", "width", "height"].some(q => num(`${s}|${q}`) >= 0);
  if (s.startsWith("button") && k === "icon") return num("icons|show") && is("icons|tint", "color");
  const g = /^((?:border_)?)(?:color_2|color_3|color_angle|angle)$/.exec(k); // a gradient's other settings, once it has an end colour
  if (g && (k !== "border_angle" && !k.startsWith("border_") || bordered(s)())) {
    const c = q => get(`${s}|${g[1]}color_${q}`) !== "none";
    return k.endsWith("_3") ? c("2") || c("3") : c("bottom") || c("2") || c("3");
  }
  if (k.startsWith("border_")) return bordered(s)();
  if (s.startsWith("line.")) return num(`${s}|width`) > 0 && num(`${s}|height`) > 0;
  return true;
};
const refreshers = [];
let uid = 0;
const el = (tag, props = {}, ...kids) => { const e = Object.assign(document.createElement(tag), props); e.append(...kids); return e; };
function row(name, ctl, when, tip) {
  const first = ctl.matches("input,select") ? ctl : ctl.querySelector("input,select");
  if (first) first.id = "c" + uid++;
  const r = el("div", { className: "row" }, first ? el("label", { htmlFor: first.id, textContent: name }) : el("span", { className: "name", textContent: name }), ctl);
  if (tip) r.title = tip;
  if (when) refreshers.push(() => { r.hidden = !when(); });
  return r;
}
const box = (...kids) => el("div", { className: "ctl" }, ...kids);
function change() { say(""); health.read = []; refresh(); redraw(); remember(); }

// A change to the buttons: a panel ("anywhere") that held them keeps holding
// them, with its gaps to them kept; the heading and the rest on it come along.
function withPanel(fn) {
  const row = () => { const b = [0, 1, 2].filter(k => moves(PARTS[3 + k]) === "buttons").map(rect).filter(q => q[2] > q[0]); return b.length ? [Math.min(...b.map(q => q[0])), Math.min(...b.map(q => q[1])), Math.max(...b.map(q => q[2])), Math.max(...b.map(q => q[3]))] : null; };
  if (!follow || !usable || !num("panel|show") || !is("panel|around", "none")) return fn();
  const P = rect(6), B = row();
  if (!B || B[0] < P[0] - 2 || B[1] < P[1] - 2 || B[2] > P[2] + 2 || B[3] > P[3] + 2) return fn();
  const pl = panelPlan();
  pl.ops = pl.ops.filter(o => o.sec !== "buttons");
  fn();
  if (layout(writeIni(), lang) < 0) return;
  const B2 = row();
  if (!B2 || B2.every((v, i) => v === B[i])) return;
  // a card that is bigger than its buttons stays as it is while they still fit; one centred on them follows them
  const centred = Math.abs((B[0] + B[2]) - (P[0] + P[2])) < 8;
  if (!centred && B2[0] >= P[0] + 4 && B2[2] <= P[2] - 4 && B2[1] >= P[1] + 4 && B2[3] <= P[3] - 4) return;
  pl.base = { ...state.set };
  const N = [B2[0] - (B[0] - P[0]), B2[1] - (B[1] - P[1]), B2[2] + (P[2] - B[2]), B2[3] + (P[3] - B[3])];
  N[0] = Math.max(0, N[0]); N[1] = Math.max(0, N[1]); N[2] = Math.min(W, N[2]); N[3] = Math.min(H, N[3]);
  applyPlan(pl, N);
}

function control(k) {
  const id = k.id, name = LABEL[id] || LABEL[k.key] || k.key[0].toUpperCase() + k.key.slice(1).replace(/_/g, " ");
  const when = () => WHEN(id), tip = k.sec ? `[${k.sec}] ${k.key}` : k.key;
  let ctl;
  if (k.type === BOOL) {
    const c = el("input", { type: "checkbox" });
    c.onchange = () => {
      if (id === "panel|show" && c.checked && is("panel|around", "none") && num("panel|x") === 0 && num("panel|y") === 0 && num("panel|width") === W) {
        const rs = [4, 0, 1, 2].map(rect).filter(b => b[2] > b[0]), hd = rect(3); // around what is shown; the heading's room is wider than its text
        if (hd[2] > hd[0]) rs.push([rs.length ? Math.min(...rs.map(q => q[0])) : hd[0], hd[1], rs.length ? Math.max(...rs.map(q => q[2])) : hd[2], hd[3]]);
        if (rs.length) {
          const b = [Math.min(...rs.map(q => q[0])) - 28, Math.min(...rs.map(q => q[1])) - 24, Math.max(...rs.map(q => q[2])) + 28, Math.max(...rs.map(q => q[3])) + 24].map((v, i) => Math.max(0, Math.min(i % 2 ? H : W, Math.round(v))));
          [["x", b[0]], ["y", b[1]], ["width", b[2] - b[0]], ["height", b[3] - b[1]]].forEach(([q, v]) => set(`panel|${q}`, v));
          set("panel|radius", 12);
        }
      }
      (["buttons", "icons"].includes(k.sec) ? withPanel : f => f())(() => {
        set(id, c.checked ? 1 : 0);
        if (id === "icons|show" && c.checked) standardIcons(false);
      });
      change();
    };
    refreshers.push(() => { c.checked = get(id) === "1"; });
    ctl = box(c);
  } else if (k.type === ENUM) {
    const c = el("select");
    for (const n of k.names.split("|")) if (n) c.append(new Option((CHOICE[id] || {})[n] || (n === "center" && "Centre") || n[0].toUpperCase() + n.slice(1), n));
    c.onchange = () => (["buttons", "icons"].includes(k.sec) ? withPanel : f => f())(() => {
      if (id === "buttons|direction") { // widths that suit the new direction
        const across = c.value === "horizontal", w = num("buttons|width"), gap = num("buttons|gap");
        if (across && w > 280) set("buttons|width", is("buttons|width_mode", "fixed") ? Math.floor((800 - 2 * gap) / 3) : 0);
        if (across && num("buttons|padding") > 24) set("buttons|padding", 24);
        if (!across && w < 200) set("buttons|width", 440);
      }
      if (id === "buttons|width_mode" && c.value === "fit") set("buttons|width", 0); // else the width stays as the least
      set(id, c.value);
    }) || change();
    refreshers.push(() => { c.value = get(id); });
    ctl = box(c);
  } else if (k.type === COLOR) {
    const c = el("input", { type: "color" }), t = el("input", { type: "text", className: "hex", maxLength: 7, spellcheck: false }), kids = [c, t];
    t.setAttribute("aria-label", name + ", as #RRGGBB");
    c.oninput = () => { set(id, c.value.toUpperCase()); change(); };
    const tryColour = final => {
      let v = t.value.trim();
      if (/^[0-9a-f]{3}([0-9a-f]{3})?$/i.test(v)) v = "#" + v;
      tx.fillStyle = "#010203"; // the browser knows colour names: "red", "teal"...
      tx.fillStyle = v;
      const ok = v && (tx.fillStyle !== "#010203" || v.toLowerCase() === "#010203") && /^#[0-9a-f]{6}$/i.test(tx.fillStyle);
      if (final) { t.classList.toggle("wrong", !ok); t.title = ok ? "" : "Not a colour: try #FF8800, or a name such as orange"; }
      if (ok) { set(id, tx.fillStyle.toUpperCase()); if (final) t.value = get(id); change(); }
      else if (final) say(`“${t.value.trim()}” isn't a colour: try #FF8800, or a name such as orange.`);
    };
    t.oninput = () => { t.classList.remove("wrong"); tryColour(false); };
    t.onchange = () => tryColour(true);
    t.onkeydown = e => { if (e.key === "Enter") { e.preventDefault(); tryColour(true); } };
    if (k.hi) {
      const n = el("input", { type: "checkbox" }), l = el("label", { className: "inline" }, n, k.key === "icon" ? "Own" : "Use");
      n.onchange = () => {
        let v = "none";
        if (n.checked && k.key === "icon") v = get(`${k.sec}|text`);
        else if (n.checked) { // a shade of the colour above, so the change shows
          const c = parseInt(get(`${k.sec}|${k.key.startsWith("border_") ? "border_color" : "color"}`).slice(1), 16), rgb = [c >> 16, (c >> 8) & 255, c & 255], light = rgb[0] * 0.3 + rgb[1] * 0.59 + rgb[2] * 0.11 > 128;
          v = "#" + rgb.map(x => Math.round(light ? x * 0.45 : x + (255 - x) * 0.35).toString(16).padStart(2, "0")).join("").toUpperCase();
        }
        set(id, v);
        const g = /^((?:border_)?)color_(bottom|2)$/.exec(k.key); // without its end colour a gradient is over; without the middle, no second one
        if (g && !n.checked) for (const q of g[2] === "2" ? ["color_3"] : ["color_2", "color_3", g[1] ? "angle" : "color_angle"]) delete state.set[`${k.sec}|${g[1]}${q}`];
        change();
      };
      refreshers.push(() => { const on = get(id) !== "none"; n.checked = on; c.hidden = t.hidden = !on; });
      kids.push(l);
    }
    t.onblur = () => { t.classList.remove("wrong"); t.value = get(id); };
    refreshers.push(() => { const v = get(id); if (v !== "none") { c.value = v.toLowerCase(); if (document.activeElement !== t && !t.classList.contains("wrong")) t.value = v; } });
    ctl = box(...kids);
  } else if (k.type === STR) {
    const c = el("input", { type: "text", maxLength: 47 });
    c.oninput = () => {
      const was = get(id);
      set(id, clean(c.value));
      if (id === "|name" && (state.folder === tidy(was || "My theme") || state.folder === "My theme")) state.folder = tidy(get(id) || "My theme"); // the folder follows the name until you change it
      change();
    };
    refreshers.push(() => { if (document.activeElement !== c) c.value = get(id); });
    ctl = box(c);
  } else {
    const own = k.def === "-1"; // -1: not given (or off)
    const d = k.type === DEC ? 10 : 1, n = el("input", { type: "number", min: k.lo / d, max: k.hi / d, step: k.type === DEC ? 0.5 : 1 });
    const put = ["panel|x", "panel|y", "panel|width", "panel|height"].includes(id) ? setPanel
      : ["buttons", "icons"].includes(k.sec) && !["buttons|x", "buttons|y"].includes(id) ? (i, v) => withPanel(() => set(i, v)) : set;
    const limit = v => Math.max(k.lo / d, Math.min(k.hi / d, d === 1 ? Math.round(v) : Math.round(v * 10) / 10));
    n.onchange = () => { n.value === "" ? own && delete state.set[id] : put(id, limit(Number(n.value))); change(); };
    const kids = [n];
    if (own) n.placeholder = k.key === "reach" ? "off" : "auto";
    else if (id !== "|version") {
      const r = el("input", { type: "range", min: n.min, max: n.max, step: n.step });
      r.setAttribute("aria-label", name);
      r.oninput = () => { put(id, limit(Number(r.value))); change(); };
      refreshers.push(() => { r.value = get(id); });
      kids.unshift(r);
    }
    refreshers.push(() => { if (document.activeElement !== n) n.value = own && get(id) === "-1" ? "" : get(id); });
    ctl = box(...kids);
  }
  const rw = row(name, ctl, when, id === "game_icon|x" ? `${tip}: where its left edge is. Dragged in the preview, it snaps to the middle of the screen.` : tip);
  if (id === "buttons|width") refreshers.push(() => { // in the fitting modes it is the least
    rw.firstChild.textContent = is("buttons|width_mode", "fixed") ? "Width" : "Minimum width";
    rw.title = is("buttons|width_mode", "fixed") ? tip : `${tip}: the least width; 0 lets the text decide`;
  });
  return rw;
}

// a text, and the same in other languages
const own = {}; // a button's text chosen as own words, before any are typed
function texts(sec, name, what) {
  const id = `${sec}|text`, out = [], t = el("input", { type: "text", maxLength: 95, placeholder: sec === "heading" ? "Your words" : "Empty: the Vita's text, except in the languages below" });
  if (sec === "heading") {
    const c = el("select");
    for (const [v, n] of [["game", "The game's name"], ["paused", "“Game paused”"], ["own", "Your own words"], ["none", "Nothing"]]) c.append(new Option(n, v));
    const kind = () => /^(game|paused|none)$/.test(get(id)) ? get(id) : "own";
    c.onchange = () => { set(id, c.value === "own" ? "Paused!" : c.value); change(); };
    refreshers.push(() => { c.value = kind(); });
    out.push(row("Show", box(c)), row("Words", box(t), () => kind() === "own"));
  } else {
    const c = el("select"), r = ["button.resume", "button.quit", "button.livearea"].indexOf(sec);
    c.append(new Option("The Vita's text", "vita"), new Option("Your own words", "own"));
    const has = () => !!get(id) || D.codes.some(x => `${sec}|text_${x}` in state.set);
    c.onchange = () => {
      for (const x of ["", ...D.codes.map(x => "_" + x)]) delete state.set[`${sec}|text${x}`];
      own[sec] = c.value === "own";
      if (own[sec]) set(id, D.texts[1][r]);
      change();
    };
    const mine = () => own[sec] || has();
    refreshers.push(() => { own[sec] = mine(); c.value = own[sec] ? "own" : "vita"; });
    out.push(row(name, box(c)), row("Words", box(t), mine));
    out.mine = mine;
  }
  t.oninput = () => { set(id, clean(t.value) || (sec === "heading" ? "none" : "")); change(); };
  refreshers.push(() => { if (document.activeElement !== t) t.value = get(id); });
  for (const code of D.codes) {
    const i = `${sec}|text_${code}`, n = LANG_NAMES[D.codes.indexOf(code)].replace(" (US)", ""), f = el("input", { type: "text", maxLength: 95 });
    f.oninput = () => { state.set[i] = clean(f.value); lang = D.codes.indexOf(code); $("lang").value = lang; change(); };
    const x = el("button", { type: "button", className: "small", textContent: "Remove" });
    x.onclick = () => { delete state.set[i]; change(); };
    refreshers.push(() => { if (document.activeElement !== f) f.value = get(i); });
    out.push(row(n, box(f, x), () => i in state.set && (!out.mine || out.mine()), `[${sec}] text_${code}`));
  }
  const add = el("select");
  add.append(new Option("Add a language…", ""));
  D.codes.forEach((c, i) => add.append(new Option(LANG_NAMES[i].replace(" (US)", ""), c)));
  add.onchange = () => { if (add.value) { state.set[`${sec}|text_${add.value}`] = ""; add.value = ""; change(); } };
  if (sec === "heading") out.mine = () => !/^(game|paused|none)$/.test(get(id)) || D.codes.some(x => `${sec}|text_${x}` in state.set);
  out.push(row("Languages", box(add), out.mine));
  if (what) out.push(el("p", { className: "note", textContent: what }));
  return out;
}

function iconRow(n, name) {
  const i = el("img", { className: "pic", alt: "" }), f = el("input", { type: "file", accept: "image/png,image/jpeg,image/webp,image/gif,image/svg+xml", hidden: true });
  const b = el("button", { type: "button", className: "small", textContent: "Choose…", title: "A square PNG with a see-through background works best" }), x = el("button", { type: "button", className: "small", textContent: "Remove" });
  const er = el("p", { className: "note bad", hidden: true, textContent: "That file isn't a picture this browser can open. Try a PNG." }); // where you are looking
  er.setAttribute("role", "alert");
  er.style.cssText = "flex-basis: 100%; margin: 4px 0 0";
  b.setAttribute("aria-label", `Choose the ${name} icon`);
  x.setAttribute("aria-label", `Remove the ${name} icon`);
  b.onclick = () => { er.hidden = true; f.click(); };
  f.onchange = async () => {
    try {
      if (f.files[0]) {
        const ic = await pictureOf(f.files[0], 128), big = isSvg(f.files[0]) ? ic : await createImageBitmap(f.files[0]);
        state.icons = { ...state.icons, [n]: ic };
        change();
        er.hidden = true;
        if (big.width > 128 || big.height > 128) say(`${name}'s icon was ${big.width} × ${big.height}: it is kept at ${ic.w} × ${ic.h}.`, true);
      }
    }
    catch { er.hidden = false; }
    f.value = "";
  };
  x.onclick = () => { const o = { ...state.icons }; delete o[n]; state.icons = o; change(); };
  refreshers.push(() => { const c = state.icons[n]; i.hidden = x.hidden = !c; if (c) i.src = c.url; });
  const r = el("div", { className: "row" }, el("span", { className: "name", textContent: name }), box(i, b, x, f, er));
  refreshers.push(() => { r.hidden = !num("icons|show"); });
  return r;
}
let standard = {}, shipped = {}; // the icons "Use the standard icons" gives; every example theme's, by button
const sameIcon = (a, b) => a === b || !!a && !!b && a.png.length === b.png.length && a.png.every((x, i) => x === b.png[i]);
const ownIcons = () => Object.fromEntries(ICONS.filter(n => state.icons[n] && !shipped[n].some(c => sameIcon(state.icons[n], c))).map(n => [n, state.icons[n]]));
function standardIcons(all) {
  const o = { ...state.icons };
  for (const n of ICONS) if (all || !o[n]) o[n] = standard[n];
  state.icons = o;
}

const sections = {};
function buildForm() {
  const form = $("settings"), of = sec => keys.filter(k => k.sec === sec && k.id !== "|format").map(control);
  const part = (id, title, ...kids) => {
    const d = el("details", {}, el("summary", { textContent: title }), el("div", { className: "rows" }, ...kids));
    sections[id] = d;
    form.append(d);
  };
  const h3 = t => el("h3", { textContent: t });
  const folder = el("input", { type: "text", maxLength: 31 }), fnote = el("p", { className: "note" });
  folder.oninput = () => { state.folder = folder.value; change(); };
  folder.onblur = () => { if (!folderOk(state.folder)) { state.folder = tidy(state.folder); change(); } };
  refreshers.push(() => {
    if (document.activeElement !== folder) folder.value = state.folder;
    const ok = folderOk(state.folder);
    fnote.className = ok ? "note" : "note bad";
    fnote.textContent = ok ? "The theme's folder on the Vita. It follows the name until you change it. For a launcher's own theme, use the launcher's title ID, such as MYLAUNCH1."
      : "The folder's name can have letters A to Z, digits, spaces, - _ and ., at most 31, and isn't Full or Minimal.";
  });
  const [version, ...named] = of("");
  part("theme", "Theme", ...named, row("Folder", box(folder)), fnote, version,
    note("Your theme's own version. Raise it each time you give out a change, as launchers replace an installed theme only with a higher one. Download offers to do it."));
  part("background", "Background", ...of("background"));
  const fo = el("input", { type: "checkbox", checked: true });
  fo.onchange = () => { follow = fo.checked; };
  part("panel", "Panel behind the menu", ...of("panel"), row("Take along", el("label", { className: "inline" }, fo, "What's on it moves and stretches with it"), () => num("panel|show") && is("panel|around", "none")),
    note("Drag the panel's edges in the preview to resize it; what's on it comes along.", () => num("panel|show") && is("panel|around", "none")));
  part("heading", "Heading", ...texts("heading"), ...of("heading"));
  part("game_icon", "Game's icon", ...of("game_icon"));
  const first = (rows, id, before) => { // how the width works, before the width itself
    const at = q => rows.findIndex(x => x.title.startsWith(`[buttons] ${q}`) && !/\w/.test(x.title[10 + q.length] || ""));
    const [m] = rows.splice(at(id), 1);
    rows.splice(at(before), 0, m);
    return rows;
  };
  part("buttons", "Buttons", ...first(of("buttons"), "width_mode", "width"));
  part("look", "Buttons' colours", h3("Highlighted"), ...of("button:active"), h3("Others"), ...of("button"));
  const again = el("button", { type: "button", className: "small", textContent: "Use the standard icons" });
  again.onclick = () => { standardIcons(true); change(); };
  const ar = el("div", { className: "row" }, el("span"), box(again));
  refreshers.push(() => { ar.hidden = !num("icons|show"); });
  part("icons", "Buttons' icons", ...of("icons"), iconRow("resume", "Resume"), iconRow("quit", "Quit"), iconRow("livearea", "LiveArea"), ar,
    note("Use square pictures with a see-through background. PNG is best; JPG, WebP, GIF and SVG open too, and are saved as PNG. A picture larger than 128 × 128 is made smaller, and is drawn at Size. SVG stays sharp whatever its size. A picture that isn't square keeps its shape.", () => num("icons|show")),
    note("With Colours set to the theme's, only the shape counts: white on see-through is ideal, and it takes the button's icon colour (under Buttons' colours). With the icon's own, its colours show as they are; big, many-coloured icons take more of the Vita's room: the box under the preview says so when it is nearly full.", () => num("icons|show")));
  const lines = [];
  for (let n = 1; n <= 4; n++) {
    const s = `line.${n}`, c = el("input", { type: "checkbox" }), on = () => num(`${s}|width`) > 0 && num(`${s}|height`) > 0;
    c.onchange = () => {
      let v = {};
      if (c.checked) { // in a free band below the buttons (or above the heading), as wide as them
        const rs = [0, 1, 2, 3, 4, 5, 7, 8, 9, 10].map(rect).filter(b => b[2] > b[0]), row = [0, 1, 2].map(rect).filter(b => b[2] > b[0]);
        const x0 = row.length ? Math.min(...row.map(b => b[0])) : 120, x1 = row.length ? Math.max(...row.map(b => b[2])) : 840;
        const free = y => y > 8 && y < H - 10 && rs.every(b => y + 2 < b[1] - 6 || y > b[3] + 6);
        const below = row.length ? Math.max(...row.map(b => b[3])) : H / 2;
        let y = [...Array(H).keys()].map(i => Math.round(below + 12 + i)).find(free);
        if (y === undefined) y = [...Array(H).keys()].map(i => Math.round(below - i)).find(free) ?? 100 + 80 * n;
        v = { x: x0, y, width: x1 - x0, height: 2 };
        chosen = PARTS.find(q => q[0] === s);
      }
      for (const k of keys) if (k.sec === s) delete state.set[k.id];
      for (const k in v) set(`${s}|${k}`, v[k]);
      change();
    };
    refreshers.push(() => { c.checked = on(); });
    lines.push(h3(`Line ${n}`), row("Show", box(c)), ...of(s));
  }
  part("lines", "Lines", ...lines);
  part("hints", "Button hints", ...of("hints"));
  const B = [["resume", "Resume"], ["quit", "Quit"], ["livearea", "LiveArea"]];
  part("words", "Buttons' text", ...B.flatMap(([s, n]) => [h3(n), ...texts(`button.${s}`, "Text")]),
    el("p", { className: "note", textContent: "The Vita's text is in all 20 of its languages. Your own words show in every language, except those you give their own." }));
  part("single", "Place a button on its own", ...B.flatMap(([s, n], k) => {
    const sec = `button.${s}`, c = el("input", { type: "checkbox" }), placed = () => ["x", "y", "width", "height"].some(q => num(`${sec}|${q}`) >= 0);
    c.onchange = () => {
      const r = rect(k);
      for (const q of ["x", "y", "width", "height"]) delete state.set[`${sec}|${q}`];
      if (c.checked && r[2] > r[0]) [["x", r[0]], ["y", r[1]], ["width", r[2] - r[0]], ["height", r[3] - r[1]]].forEach(([q, v]) => set(`${sec}|${q}`, v));
      change();
    };
    refreshers.push(() => { c.checked = placed(); });
    return [h3(n), row("On its own", box(c)), ...of(sec)];
  }), el("p", { className: "note", textContent: "A button on its own is taken out of the row and keeps its place and size: drag it anywhere in the preview. Untick to put it back." }));
  sections.theme.open = sections.buttons.open = true;
  form.onsubmit = e => e.preventDefault();
}
function note(text, when) { const n = el("p", { className: "note", textContent: text }); if (when) refreshers.push(() => { n.hidden = !when(); }); return n; }
const refresh = () => refreshers.forEach(f => f());
const tidy = s => { // a folder name the Vita can use
  s = s.normalize("NFKD").replace(/[^A-Za-z0-9 ._-]/g, "").replace(/\s+/g, " ").trim().slice(0, 31).replace(/[. ]+$/, "").replace(/^\./, "");
  return folderOk(s) ? s : s ? s + " theme" : "My theme";
};
const folderOk = s => /^[A-Za-z0-9 _-][A-Za-z0-9 ._-]{0,30}$/.test(s) && s === s.trim() && !/\.$/.test(s) && !/^(full|minimal)$/i.test(s);
let notice = "", noticeOk = false; // shown until the next change
function say(t, ok) { notice = t; noticeOk = !!ok; const p = $("notice"); p.hidden = !t; p.className = ok ? "" : "bad"; p.textContent = t; }

// ---------------------------------------------------------------- undo, and the last theme kept in this browser
const past = [], future = [];
let now;
const copy = () => ({ folder: state.folder, set: { ...state.set }, icons: state.icons, opened: state.opened, base: state.base });
const same = (a, b) => a.folder === b.folder && a.icons === b.icons && JSON.stringify(a.set) === JSON.stringify(b.set);
function tools() {
  $("undo").disabled = !past.length;
  $("redo").disabled = !future.length;
  $("reset").disabled = asBase();
}
function settle() { // one step for a whole drag of a slider
  clearTimeout(remember.timer);
  if (now && !same(now, state)) {
    past.push(now);
    if (past.length > 200) past.shift();
    future.length = 0;
    now = copy();
  } else if (now) { now.opened = state.opened; now.base = state.base; }
  tools();
  try {
    const icons = pack(state.icons);
    localStorage.setItem("rtl-theme", JSON.stringify({ folder: state.folder, ini: writeIni(), icons, base: keptBase() }));
  } catch { /* private window, or full: only not kept */ }
}
function remember() {
  clearTimeout(remember.timer);
  if (!drag) remember.timer = setTimeout(settle, 400);
}
function step(from, to) {
  settle();
  if (!from.length) return;
  say("");
  health.read = [];
  to.push(now);
  now = from.pop();
  state = { folder: now.folder, set: { ...now.set }, icons: now.icons, opened: now.opened, base: now.base };
  refresh();
  redraw();
  tools();
}

// ---------------------------------------------------------------- moving parts in the preview
let chosen = null, drag = null, group = null; // group: several parts chosen with a box, moved together
const PARTS = [["hints", 5, "hints"], ["heading", 3, "heading"], ["game_icon", 4, "game_icon"], ["button.resume", 0, "buttons"],
  ["button.quit", 1, "buttons"], ["button.livearea", 2, "buttons"], ["line.1", 7, "lines"], ["line.2", 8, "lines"],
  ["line.3", 9, "lines"], ["line.4", 10, "lines"], ["panel", 6, "panel"]];
const rect = k => [...new Int32Array(mem.buffer, E.e_rect(k), 4)];
const moves = p => { // the section whose x and y move it
  if (p[0].startsWith("button.")) return get(`${p[0]}|x`) !== "-1" || get(`${p[0]}|y`) !== "-1" ? p[0] : "buttons";
  return p[0] === "panel" && is("panel|around", "buttons") ? "buttons" : p[0];
};
const union = rs => [Math.min(...rs.map(a => a[0])), Math.min(...rs.map(a => a[1])), Math.max(...rs.map(a => a[2])), Math.max(...rs.map(a => a[3]))];
function groupRect() {
  const rs = (group || []).map(partRect).filter(b => b[2] > b[0]);
  return rs.length ? union(rs) : null;
}
function groupMoving() { // each section once
  const seen = new Map();
  for (const p of group) for (const m of moving(p)) seen.set(m[0], m);
  return [...seen.values()];
}
function partRect(p) { // all three buttons when they move together
  if (p[0] === "panel" || moves(p) !== "buttons") return rect(p[1]);
  const r = [0, 1, 2].filter(k => moves(PARTS[3 + k]) === "buttons").map(rect);
  return [Math.min(...r.map(a => a[0])), Math.min(...r.map(a => a[1])), Math.max(...r.map(a => a[2])), Math.max(...r.map(a => a[3]))];
}
function mark() {
  const m = $("mark"), r = !usable ? null : group ? groupRect() : chosen ? partRect(chosen) : null, z = group ? null : sizer(chosen);
  m.hidden = !r || r[0] >= r[2];
  if (!m.children.length) for (const h of ALL) m.append(el("i", { className: "h-" + h }));
  for (const h of m.children) h.hidden = !z || !z.handles.includes(h.className.slice(2));
  if (!m.hidden) Object.assign(m.style, { left: r[0] / W * 100 + "%", top: r[1] / H * 100 + "%", width: (r[2] - r[0]) / W * 100 + "%", height: (r[3] - r[1]) / H * 100 + "%" });
}
const at = e => { const b = screen.canvas.getBoundingClientRect(); return [(e.clientX - b.left) * W / b.width, (e.clientY - b.top) * H / b.height]; };
const partAt = (x, y) => usable ? PARTS.find(p => {
  const r = rect(p[1]), m = p[0].startsWith("line") ? 6 : 0; // lines are thin
  return r[2] > r[0] && x >= r[0] - m && x < r[2] + m && y >= r[1] - m && y < r[3] + m;
}) || null : null;
// Moving or resizing the panel ("anywhere") takes what is on it along: each
// part keeps its gaps to the panel's sides. Parts with a width stretch with
// it; others stay at the side they are near, or in the middle.
let plan = null, follow = true;
const A = { left: 0, center: 0.5, right: 1 };
function panelPlan() {
  const P = rect(6), ops = [], on = r => { const x = (r[0] + r[2]) / 2, y = (r[1] + r[3]) / 2; return r[2] > r[0] && x >= P[0] && x <= P[2] && y >= P[1] && y <= P[3]; };
  const add = (sec, r, a, width, per) => ops.push({ sec, l: r[0], w: r[2] - r[0], a, width, per: per || 1, side: Math.abs((r[0] + r[2]) / 2 - (P[0] + P[2]) / 2) < 4 ? "c" : (r[0] + r[2]) / 2 < (P[0] + P[2]) / 2 ? "l" : "r" });
  if (on(rect(3))) add("heading", rect(3), A[get("heading|align")], "heading|width");
  const row = [0, 1, 2].filter(k => moves(PARTS[3 + k]) === "buttons").map(rect).filter(on);
  if (row.length) {
    const box = [Math.min(...row.map(b => b[0])), 0, Math.max(...row.map(b => b[2])), 0], fixed = is("buttons|width_mode", "fixed");
    add("buttons", box, A[get("buttons|anchor")], fixed && "buttons|width", is("buttons|direction", "horizontal") ? row.length : 1);
  }
  for (let k = 0; k < 3; k++) if (moves(PARTS[3 + k]) !== "buttons" && on(rect(k))) add(PARTS[3 + k][0], rect(k), 0, num(`${PARTS[3 + k][0]}|width`) >= 0 && `${PARTS[3 + k][0]}|width`);
  for (let n = 1; n <= 4; n++) if (on(rect(6 + n))) { // only lines across most of the panel stretch with it
    const lw = num(`line.${n}|width`);
    add(`line.${n}`, [num(`line.${n}|x`), 0, num(`line.${n}|x`) + lw], 0, lw > (P[2] - P[0]) * 0.6 && `line.${n}|width`);
  }
  if (on(rect(4))) add("game_icon", rect(4), 0);
  if (on(rect(5))) add("hints", rect(5), A[get("hints|align")]);
  return { P, ops, base: { ...state.set }, made: null };
}
function applyPlan(pl, N) { // the panel to N (x0, y0, x1, y1): false if the Vita couldn't use that
  const was = state.set, P = pl.P, dl = N[0] - P[0], dr = N[2] - P[2], dy = N[1] - P[1];
  state.set = { ...pl.base };
  const put = (id, v) => { const k = byId[id]; if (get(id) !== "-1") set(id, Math.round(Math.max(k.lo, Math.min(k.hi, v)))); };
  for (const o of pl.ops) {
    let l = o.l, w = o.w;
    if (o.width) { // stretches
      const k = byId[o.width], old = num(o.width), nw = Math.max(k.lo, Math.min(k.hi, Math.round(old + (dr - dl) / o.per)));
      set(o.width, nw);
      l += dl;
      w += (nw - old) * o.per;
    } else l += o.side === "l" ? dl : o.side === "r" ? dr : (dl + dr) / 2;
    put(`${o.sec}|x`, num(`${o.sec}|x`) + (l + o.a * w) - (o.l + o.a * o.w));
    put(`${o.sec}|y`, num(`${o.sec}|y`) + dy);
  }
  [["x", N[0]], ["y", N[1]], ["width", N[2] - N[0]], ["height", N[3] - N[1]]].forEach(([k, v]) => put(`panel|${k}`, v));
  if (layout(writeIni(), lang) < 0 && pl.ok) { state.set = was; layout(writeIni(), lang); return false; }
  pl.made = JSON.stringify(state.set);
  return true;
}
// a panel setting from the form: through the plan while it lasts
function setPanel(id, v) {
  if (!follow || !num("panel|show") || !is("panel|around", "none") || !usable) return set(id, v);
  // the same plan while one slider moves (so parts don't drift); a new one for another setting
  if (!plan || plan.field !== id || plan.made !== JSON.stringify(state.set)) { plan = panelPlan(); plan.ok = true; plan.field = id; }
  const N = [...plan.P], k = id.split("|")[1];
  if (k === "x") { N[2] += v - N[0]; N[0] = v; }
  if (k === "y") { N[3] += v - N[1]; N[1] = v; }
  if (k === "width") N[2] = N[0] + v;
  if (k === "height") N[3] = N[1] + v;
  applyPlan(plan, N);
}

function moving(p) { // what moves with a part: [section, x, y]; a panel takes what is on it along
  const s = new Set([moves(p)]);
  if (p[0] === "panel") { // "around the buttons" too: the heading and the rest on it come along
    const a = rect(6);
    for (const q of PARTS) {
      const r = rect(q[1]), x = (r[0] + r[2]) / 2, y = (r[1] + r[3]) / 2;
      if (r[2] > r[0] && x >= a[0] && x <= a[2] && y >= a[1] && y <= a[3]) s.add(moves(q));
    }
  }
  return [...s].map(q => [q, num(`${q}|x`), num(`${q}|y`)]);
}
function moveBy(list, dx, dy) {
  const before = state.set, was = layout(writeIni(), lang) === 0;
  // where it would go off the screen, or onto another button, it stays; along one side it may go on
  for (const [ax, ay] of [[1, 1], [1, 0], [0, 1]]) {
    state.set = { ...before };
    for (const [s, x, y] of list)
      for (const [k, v, on] of [["x", x + dx, ax], ["y", y + dy, ay]]) {
        const key = byId[`${s}|${k}`];
        if (on && get(key.id) !== "-1") set(key.id, Math.round(Math.max(key.lo, Math.min(key.hi, v))));
      }
    if (!was || layout(writeIni(), lang) === 0) return change();
  }
  state.set = before;
  layout(writeIni(), lang);
}
let touch = false; // fingers get more room around the handles
const CURSOR = { n: "ns-resize", s: "ns-resize", e: "ew-resize", w: "ew-resize", ne: "nesw-resize", sw: "nesw-resize", nw: "nwse-resize", se: "nwse-resize" };
const ALL = ["n", "s", "e", "w", "ne", "nw", "se", "sw"];
// How a part can be resized: the handles it has and what a new box N (x0, y0, x1, y1) sets.
function sizer(p) {
  if (!p || !usable) return null;
  const sec = moves(p), put = (id, v) => { const k = byId[id]; set(id, Math.round(Math.max(k.lo, Math.min(k.hi, v)))); };
  if (p[0] === "panel") {
    if (!num("panel|show") || !is("panel|around", "none")) return null;
    return { handles: ALL, min: 40, start() { plan = panelPlan(); plan.ok = true; },
      apply(N) { if (follow) applyPlan(plan, N); else { const keep = plan.ops; plan.ops = []; applyPlan(plan, N); plan.ops = keep; } } };
  }
  if (sec === "heading") return { handles: ["e", "w"], apply(N, r) {
    const w = Math.max(byId["heading|width"].lo, N[2] - N[0]), a = A[get("heading|align")];
    const l = N[0] === r[0] ? N[0] : N[2] - w; // the side not dragged stays
    put("heading|width", w);
    put("heading|x", l + a * w);
  } };
  if (sec === "game_icon") return { handles: ["ne", "nw", "se", "sw"], square: true, apply(N, r, ed, bx, by) {
    const k = byId["game_icon|size"], sz = Math.max(k.lo, Math.min(k.hi, Math.max(N[2] - N[0], N[3] - N[1])));
    const x = bx ? (r[0] + r[2] - sz) / 2 : ed.includes("w") ? r[2] - sz : r[0];
    const y = by ? (r[1] + r[3] - sz) / 2 : ed.includes("n") ? r[3] - sz : r[1];
    put("game_icon|size", sz);
    put("game_icon|x", x);
    put("game_icon|y", y);
  } };
  if (sec.startsWith("line.")) return { handles: ["e", "w"], apply(N) { put(`${sec}|x`, N[0]); put(`${sec}|width`, N[2] - N[0]); } };
  if (sec.startsWith("button.")) return { handles: ALL, apply(N) {
    put(`${sec}|x`, N[0]); put(`${sec}|y`, N[1]); put(`${sec}|width`, N[2] - N[0]); put(`${sec}|height`, N[3] - N[1]);
  } };
  if (sec === "buttons") {
    const fixed = !is("buttons|width_mode", "fit"), across = is("buttons|direction", "horizontal");
    const row = [0, 1, 2].filter(k => moves(PARTS[3 + k]) === "buttons"), n = row.length || 1;
    const drawn = row.length ? rect(row[0])[2] - rect(row[0])[0] : num("buttons|width"); // equal: at least the setting
    return { handles: fixed ? ALL : ["n", "s"], apply(N, r) {
      const w0 = drawn, h0 = num("buttons|height"), a = A[get("buttons|anchor")];
      const dw = (N[2] - N[0]) - (r[2] - r[0]), dh = (N[3] - N[1]) - (r[3] - r[1]);
      if (fixed) put("buttons|width", w0 + dw / (across ? n : 1));
      put("buttons|height", h0 + dh / (across ? 1 : n));
      const bw = r[2] - r[0], nw = bw + (num("buttons|width") - w0) * (across ? n : 1);
      const l = N[0] === r[0] ? r[0] : N[2] === r[2] ? r[2] - nw : (r[0] + r[2] - nw) / 2; // the side not dragged stays
      put("buttons|x", num("buttons|x") + (l + a * nw) - (r[0] + a * bw));
      put("buttons|y", num("buttons|y") + N[1] - r[1]);
    } };
  }
  return null;
}
function edge(x, y) { // near a resize handle: [part, which ("n", "se", ...)]
  const m = (touch ? 14 : 6) * W / screen.canvas.getBoundingClientRect().width;
  for (const p of [chosen, PARTS[PARTS.length - 1]]) {
    const z = sizer(p);
    if (!z) continue;
    const r = partRect(p);
    if (r[2] <= r[0] || x < r[0] - m || x > r[2] + m || y < r[1] - m || y > r[3] + m) continue;
    const v = Math.abs(y - r[1]) <= m ? "n" : Math.abs(y - r[3]) <= m ? "s" : "", h = Math.abs(x - r[0]) <= m ? "w" : Math.abs(x - r[2]) <= m ? "e" : "";
    for (const ed of [v + h, v, h]) if (ed && z.handles.includes(ed)) return [p, ed];
  }
  return null;
}
function setUpStage() {
  const c = screen.canvas;
  c.onpointerdown = e => {
    touch = e.pointerType === "touch";
    if (queued) draw(); // the places as drawn now, before a frame has shown them
    const [x, y] = at(e), hit = edge(x, y);
    if (hit) {
      const [p, ed] = hit, z = sizer(p);
      chosen = p;
      if (z.start) z.start();
      drag = { ed, x, y, p, z, resize: true, r: partRect(p), base: state.set };
      c.setPointerCapture(e.pointerId);
      return mark();
    }
    const g = group && groupRect();
    if (g && x >= g[0] && x < g[2] && y >= g[1] && y < g[3]) { // the group moves together
      drag = { p: group[0], x, y, list: groupMoving(), r: g, many: true };
      c.setPointerCapture(e.pointerId);
      return;
    }
    const p = partAt(x, y);
    chosen = p;
    group = null;
    mark();
    if (!p) { // a box across empty space chooses the parts in it
      drag = { band: true, x, y };
      c.setPointerCapture(e.pointerId);
      return;
    }
    if (p[1] < 3) { focus = p[1]; $("focus").value = focus; redraw(); }
    drag = { p, x, y, list: moving(p), r: partRect(p) };
    c.setPointerCapture(e.pointerId);
  };
  c.onpointermove = e => {
    const [x, y] = at(e);
    if (!drag) { const hit = edge(x, y); c.style.cursor = hit ? CURSOR[hit[1]] : partAt(x, y) ? "move" : "default"; return; }
    if (drag.resize) { // Alt: both sides alike
      // a part in the middle of the screen stays there; Alt: both sides alike for any
      const P = drag.r, N = [...P], dx = Math.round(x - drag.x), dy = Math.round(y - drag.y), ed = drag.ed, min = drag.z.min || 16;
      const bx = e.altKey || Math.abs(P[0] + P[2] - W) <= 4, by = e.altKey;
      if (ed.includes("w")) { N[0] = Math.min(P[0] + dx, P[2] - min); if (bx) N[2] = P[2] - (N[0] - P[0]); }
      if (ed.includes("e")) { N[2] = Math.max(P[2] + dx, P[0] + min); if (bx) N[0] = P[0] - (N[2] - P[2]); }
      if (ed.includes("n")) { N[1] = Math.min(P[1] + dy, P[3] - min); if (by) N[3] = P[3] - (N[1] - P[1]); }
      if (ed.includes("s")) { N[3] = Math.max(P[3] + dy, P[1] + min); if (by) N[1] = P[1] - (N[3] - P[3]); }
      const was = state.set;
      if (drag.z.start) drag.z.apply(N, P, ed, bx, by); // the panel's plan starts from its own copy
      else { state.set = { ...drag.base }; drag.z.apply(N, P, ed, bx, by); }
      if (layout(writeIni(), lang) < 0) { state.set = was; layout(writeIni(), lang); return; } // as far as the Vita can draw it
      return change();
    }
    if (drag.band) {
      const b = [Math.min(x, drag.x), Math.min(y, drag.y), Math.max(x, drag.x), Math.max(y, drag.y)], m = $("band");
      drag.b = b;
      m.hidden = b[2] - b[0] < 4 && b[3] - b[1] < 4;
      Object.assign(m.style, { left: b[0] / W * 100 + "%", top: b[1] / H * 100 + "%", width: (b[2] - b[0]) / W * 100 + "%", height: (b[3] - b[1]) / H * 100 + "%" });
      return;
    }
    let dx = x - drag.x, dy = y - drag.y;
    if (!drag.on && Math.hypot(dx, dy) < 4) return; // a click, not a drag
    dx = Math.max(-drag.r[0], Math.min(W - drag.r[2], dx)); // on the screen
    dy = Math.max(-drag.r[1], Math.min(H - drag.r[3], dy));
    drag.on = true;
    const mx = (drag.r[0] + drag.r[2]) / 2, my = (drag.r[1] + drag.r[3]) / 2; // sticks to the middle of the screen
    const sx = Math.abs(mx + dx - W / 2) < 6, sy = Math.abs(my + dy - H / 2) < 6;
    if (sx) dx = W / 2 - mx;
    if (sy) dy = H / 2 - my;
    $("guide-x").hidden = !sx;
    $("guide-y").hidden = !sy;
    moveBy(drag.list, dx, dy);
  };
  c.onpointerup = c.onpointercancel = () => {
    if (!drag) return;
    if (drag.band) { // the parts whose middle is in the box
      const b = drag.b;
      drag = null;
      $("band").hidden = true;
      if (!b || !usable) return;
      const inside = PARTS.filter(p => p[0] !== "panel" || num("panel|show")).filter(p => {
        const q = rect(p[1]), x = (q[0] + q[2]) / 2, y = (q[1] + q[3]) / 2;
        return q[2] > q[0] && x >= b[0] && x <= b[2] && y >= b[1] && y <= b[3];
      });
      if (inside.length > 1) { group = inside; chosen = null; say(`${inside.length} parts chosen: drag one to move them together, or use the arrow keys.`, true); }
      else chosen = inside[0] || null;
      return mark();
    }
    if (drag.many) { drag = null; $("guide-x").hidden = $("guide-y").hidden = true; return settle(); }
    const d = sections[drag.p[2]];
    drag = null;
    $("guide-x").hidden = $("guide-y").hidden = true;
    d.open = true; // its settings; scrolled to only where they have their own column
    if (getComputedStyle($("settings")).overflowY === "auto") d.scrollIntoView({ block: "nearest" });
    settle();
  };
  c.onkeydown = e => {
    if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === "a" && usable) { // everything shown
      e.preventDefault();
      group = PARTS.filter(p => p[0] !== "panel" || num("panel|show")).filter(p => { const q = rect(p[1]); return q[2] > q[0]; });
      chosen = null;
      return mark();
    }
    if (e.key === "Escape") { group = chosen = null; return mark(); }
    const d = { ArrowLeft: [-1, 0], ArrowRight: [1, 0], ArrowUp: [0, -1], ArrowDown: [0, 1] }[e.key];
    if (!d || !(chosen || group)) return;
    e.preventDefault();
    const n = e.shiftKey ? 10 : 1, b = group ? groupRect() : partRect(chosen);
    if (!b) return;
    moveBy(group ? groupMoving() : moving(chosen), Math.max(-b[0], Math.min(W - b[2], d[0] * n)), Math.max(-b[1], Math.min(H - b[3], d[1] * n)));
  };
}

// ---------------------------------------------------------------- zip files
const crcTable = Array.from({ length: 256 }, (_, n) => { for (let k = 0; k < 8; k++) n = n & 1 ? 0xEDB88320 ^ (n >>> 1) : n >>> 1; return n >>> 0; });
const crc32 = b => { let c = 0xFFFFFFFF; for (const x of b) c = crcTable[(c ^ x) & 255] ^ (c >>> 8); return (c ^ 0xFFFFFFFF) >>> 0; };
function zip(files) { // [[path, bytes]], stored as they are
  const parts = [], list = [];
  let at = 0;
  for (const [path, b] of files) {
    const n = enc.encode(path), h = new DataView(new ArrayBuffer(30)), c = new DataView(new ArrayBuffer(46)), crc = crc32(b);
    h.setUint32(0, 0x04034B50, true);
    c.setUint32(0, 0x02014B50, true);
    c.setUint16(4, 20, true);
    for (const [v, o] of [[h, 4], [c, 6]]) { // the fields both have
      v.setUint16(o, 20, true);
      v.setUint16(o + 2, 0x800, true); // UTF-8 names
      v.setUint16(o + 8, 0x21, true); // 1 January 1980
      v.setUint32(o + 10, crc, true);
      v.setUint32(o + 14, b.length, true);
      v.setUint32(o + 18, b.length, true);
      v.setUint16(o + 22, n.length, true);
    }
    c.setUint32(42, at, true);
    parts.push(h, n, b);
    list.push(c, n);
    at += 30 + n.length + b.length;
  }
  const size = list.reduce((s, x) => s + x.byteLength, 0), e = new DataView(new ArrayBuffer(22));
  e.setUint32(0, 0x06054B50, true);
  e.setUint16(8, files.length, true);
  e.setUint16(10, files.length, true);
  e.setUint32(12, size, true);
  e.setUint32(16, at, true);
  return new Blob([...parts, ...list, e], { type: "application/zip" });
}
async function unzip(buf) { // [[path, bytes]]
  const v = new DataView(buf), u = new Uint8Array(buf), out = [];
  let e = buf.byteLength - 22;
  while (e >= 0 && v.getUint32(e, true) !== 0x06054B50) e--;
  if (e < 0) throw new Error("That isn't a zip file.");
  let p = v.getUint32(e + 16, true);
  for (let n = v.getUint16(e + 10, true); n > 0 && out.length < 200; n--) {
    const how = v.getUint16(p + 10, true), size = v.getUint32(p + 20, true), full = v.getUint32(p + 24, true), nl = v.getUint16(p + 28, true);
    const at = v.getUint32(p + 42, true), path = dec.decode(u.slice(p + 46, p + 46 + nl));
    p += 46 + nl + v.getUint16(p + 30, true) + v.getUint16(p + 32, true);
    if (path.endsWith("/") || path.startsWith("__MACOSX/") || full > 4 << 20 || !/\.(ini|png)$/i.test(path)) continue;
    const from = at + 30 + v.getUint16(at + 26, true) + v.getUint16(at + 28, true), b = u.slice(from, from + size);
    if (how === 0) out.push([path, b]);
    else if (how === 8) out.push([path, new Uint8Array(await new Response(new Blob([b]).stream().pipeThrough(new DecompressionStream("deflate-raw"))).arrayBuffer())]);
  }
  return out;
}
const newer = t => { const m = /^\s*format\s*=\s*(\d+)/im.exec(t); return m && Number(m[1]) > FORMAT ? Number(m[1]) : 0; };
const tooNew = n => `This theme is written for theme format ${n}, newer than this designer knows (${FORMAT}). It needs a newer Return to Launcher and a newer designer: opening it here would lose what it adds.`;
const leftOut = r => { if (r.bad) health.read = [[r.bad === 1 ? `Line ${r.line} of theme.ini isn't understood, so it is left out.` : `${r.bad} lines of theme.ini aren't understood, so they are left out: the first is line ${r.line}.`, "warn"]]; };
// state.opened: the theme as opened from a file (or last downloaded). A
// changed one is offered a higher version. Undo and redo keep it with its theme.
const asOpened = () => ({ v: num("|version"), set: JSON.stringify(state.set), icons: state.icons });
const changed = o => JSON.stringify(state.set) !== o.set || ICONS.some(n => state.icons[n] !== o.icons[n]);
async function download() {
  const o = state.opened;
  if (o && changed(o) && num("|version") <= o.v) {
    const v = o.v + 1, d = $("bump");
    $("bump-text").textContent = `You changed this theme since you opened it. Raise its version from ${o.v} to ${v}? Launchers replace an installed theme only with a higher version, so without it your change may not reach anyone.`;
    $("bump-raise").textContent = `Raise to ${v} and download`;
    $("bump-keep").textContent = `Keep ${num("|version")}`;
    d.returnValue = "";
    d.showModal();
    await new Promise(r => d.addEventListener("close", r, { once: true }));
    if (!d.returnValue) return;
    if (d.returnValue === "raise") { set("|version", v); change(); }
  }
  if (o) state.opened = asOpened();
  if (!folderOk(state.folder)) { state.folder = tidy(state.folder); change(); }
  const f = [[`${state.folder}/theme.ini`, enc.encode(writeIni())]];
  if (num("icons|show")) for (const n of ICONS) if (state.icons[n]) f.push([`${state.folder}/icon_${n}.png`, state.icons[n].png]);
  const a = el("a", { href: URL.createObjectURL(zip(f)), download: state.folder + ".zip" });
  a.click();
  setTimeout(() => URL.revokeObjectURL(a.href), 10000);
}
async function open(list) {
  try {
    let files = [], folder = "";
    for (const f of list) {
      if (/\.zip$/i.test(f.name)) { files.push(...await unzip(await f.arrayBuffer())); folder = f.name.replace(/\.zip$/i, ""); }
      else if (/\.(ini|png)$/i.test(f.name)) files.push([f.name, new Uint8Array(await f.arrayBuffer())]);
    }
    const ini = files.find(([p]) => /(^|\/)theme\.ini$/i.test(p)) || files.find(([p]) => /\.ini$/i.test(p)); // "theme (1).ini" too
    const dir = ini ? ini[0].slice(0, ini[0].lastIndexOf("/") + 1) : "", icons = ini ? {} : { ...state.icons };
    for (const n of ICONS) {
      const i = files.find(([p]) => p.toLowerCase().startsWith(dir.toLowerCase()) && new RegExp(`icon_${n}[^/]*\\.png$`, "i").test(p));
      if (i) icons[n] = await pictureOf(png(i[1]), 128);
    }
    if (!ini && !files.some(([p]) => /icon_(resume|quit|livearea)/i.test(p)))
      throw new Error([...list].some(f => /^image\//.test(f.type) || /\.(png|svg)$/i.test(f.name)) ? "That's a picture, not a theme: to use it as a button's icon, choose it under Buttons' icons." : "There is no theme.ini in there. Open a theme's zip, or its theme.ini and icons together.");
    if (ini && newer(dec.decode(ini[1]))) throw new Error(tooNew(newer(dec.decode(ini[1]))));
    settle();
    state.icons = icons;
    if (ini) {
      const r = readIni(dec.decode(ini[1]));
      state.set = r.set;
      state.opened = asOpened();
      state.base = { preset: "", name: "the theme you opened", ini: dec.decode(ini[1]), set: { ...r.set }, icons };
      folder = dir.split("/").filter(Boolean).pop() || folder;
      if (folderOk(folder)) state.folder = folder;
      change();
      leftOut(r);
      draw();
    } else change();
  } catch (e) { say(e.message || "That file can't be opened."); }
}

// ---------------------------------------------------------------- start
const MINE = ["|author", "|version", "|name"]; // what you typed about your theme: another theme or Reset leaves it
function withMine(from) {
  const o = { ...from };
  for (const k of MINE) { delete o[k]; if (state.set[k] !== undefined) o[k] = state.set[k]; }
  if (!o["|name"]) o["|name"] = "My theme";
  return o;
}
// state.base: the theme you started from, which Reset puts back
async function presetBase(n) {
  const t = D.themes[n - 2], icons = {};
  if (t) for (const i in t.icons) { const c = await pictureOf(png(fromBase64(t.icons[i])), 128); icons[i] = shipped[i].find(x => sameIcon(c, x)) || c; }
  return { preset: String(n), name: t ? t.name : n === 1 ? "Minimal" : "Full", set: readIni(t ? t.ini : n === 1 ? str(E.e_builtin_ini(1)) : "").set, icons };
}
async function usePreset(n) { // your own icons come along; hidden if the theme shows none
  const base = await presetBase(n);
  state = { folder: state.folder || "My theme", set: withMine(base.set), icons: { ...base.icons, ...ownIcons() }, base };
  chosen = group = null;
}
const pack = icons => Object.fromEntries(Object.entries(icons).map(([n, c]) => [n, btoa(String.fromCharCode(...c.png))]));
async function unpack(kept) {
  const o = {};
  for (const n of ICONS) if (kept && kept[n]) o[n] = await pictureOf(png(fromBase64(kept[n])), 128);
  return o;
}
const keptBase = () => state.base.preset ? { preset: state.base.preset } : { name: state.base.name, ini: state.base.ini, icons: pack(state.base.icons) };
const design = o => JSON.stringify(Object.keys(o).filter(k => !MINE.includes(k)).sort().map(k => [k, o[k]]));
const asBase = () => design(state.set) === design(state.base.set) && (!num("icons|show") || ICONS.every(n => sameIcon(state.icons[n], state.base.icons[n])));
function reset() {
  settle();
  state.set = withMine(state.base.set);
  if (num("icons|show")) state.icons = state.base.icons; // else hidden: yours stay for when you show them
  chosen = group = null;
  change();
  settle();
  say(`This is ${state.base.name}, as it was. Undo brings your changes back.`, true);
}
async function start() {
  const r = await WebAssembly.instantiate(fromBase64(D.engine), { page: { text: drawText } });
  E = r.instance.exports;
  mem = E.memory;
  E.e_read(0, -1, 0);
  for (let i = 0; i < E.e_keys(); i++) {
    const k = { i, sec: str(E.e_key_section(i)), key: str(E.e_key_name(i)), type: E.e_key_type(i), lo: E.e_key_lo(i), hi: E.e_key_hi(i),
      names: E.e_key_names(i) ? str(E.e_key_names(i)) : "" };
    k.id = `${k.sec}|${k.key}`;
    k.def = k.id === "|name" ? "" : k.id === "|version" ? "1" : shown(k, E.e_value(i));
    keys.push(k);
    byId[k.id] = k;
  }
  for (const n of ICONS) {
    shipped[n] = await Promise.all([...new Set(D.themes.map(t => t.icons[n]).filter(Boolean))].map(i => pictureOf(png(fromBase64(i)), 128)));
    standard[n] = shipped[n][0]; // Blackout Row's
  }
  // a made-up game's icon
  const ic = document.createElement("canvas"), g = ic.getContext("2d");
  ic.width = ic.height = 128;
  ridge(g);
  gameIcon = { w: 128, h: 128, rgba: g.getImageData(0, 0, 128, 128).data };
  gamePicture("evening");

  const pre = $("preset");
  pre.append(new Option("Choose…", ""), new Option("Full (built in)", "0"), new Option("Minimal (built in)", "1"), ...D.themes.map((t, i) => new Option(t.name, i + 2)));
  pre.onchange = async () => { if (pre.value === "") { pre.value = state.base.preset; return; } settle(); await usePreset(Number(pre.value)); change(); };
  refreshers.push(() => { pre.value = state.base.preset; });
  LANG_NAMES.forEach((n, i) => $("lang").append(new Option(n, i)));
  $("lang").value = lang;
  $("lang").onchange = () => { lang = Number($("lang").value); redraw(); };
  $("focus").onchange = () => { focus = Number($("focus").value); redraw(); };
  $("title").oninput = redraw;
  $("game").onchange = () => { if ($("game").value === "own") $("picture").click(); gamePicture($("game").value); redraw(); };
  $("picture").onchange = async () => {
    try { if ($("picture").files[0]) ownPicture = await decode($("picture").files[0], W); } catch { return say("That file isn't a picture this browser can open."); }
    gamePicture("own");
    redraw();
  };
  $("open").onclick = () => $("file").click();
  $("file").onchange = () => { open([...$("file").files]); $("file").value = ""; };
  $("save").onclick = $("save2").onclick = download; // the second: at the end of the settings on phones
  $("needs").textContent = `Needs Return to Launcher ${FORMAT_NEEDS[FORMAT]} or newer on the Vita (theme format ${FORMAT}).`;
  $("engine").textContent = `Return to Launcher ${D.version}'s own code`;
  $("undo").onclick = () => step(past, future);
  $("redo").onclick = () => step(future, past);
  $("reset").onclick = reset;
  addEventListener("keydown", e => {
    if (!(e.ctrlKey || e.metaKey) || e.key.toLowerCase() !== "z" || e.target.matches("input[type=text],input[type=number],textarea")) return;
    e.preventDefault();
    e.shiftKey ? step(future, past) : step(past, future);
  });
  $("ini").oninput = () => {
    if (newer($("ini").value)) { health.read = [[tooNew(newer($("ini").value)), "bad"]]; return showHealth(); }
    const r = readIni($("ini").value); state.set = r.set; change(); leftOut(r); draw(); };
  $("ini").onblur = () => redraw();
  let inside = 0;
  addEventListener("dragenter", e => { if (e.dataTransfer.types.includes("Files")) { inside++; $("drop").hidden = false; } });
  addEventListener("dragleave", () => { if (inside && !--inside) $("drop").hidden = true; });
  addEventListener("dragover", e => e.preventDefault());
  addEventListener("drop", e => { e.preventDefault(); inside = 0; $("drop").hidden = true; open([...e.dataTransfer.files]); });
  addEventListener("pagehide", settle);

  buildForm();
  setUpStage();
  let kept = null;
  try { kept = JSON.parse(localStorage.getItem("rtl-theme")); } catch { /* none */ }
  try {
    if (!kept) throw 0;
    const b = kept.base || { name: "the theme", ini: kept.ini, icons: kept.icons }; // kept before there was a Reset
    const base = b.preset ? await presetBase(Number(b.preset)) : { preset: "", name: String(b.name), ini: String(b.ini), set: readIni(String(b.ini)).set, icons: await unpack(b.icons) };
    state = { folder: String(kept.folder), set: readIni(String(kept.ini)).set, icons: await unpack(kept.icons), base };
  } catch {
    await usePreset(0);
  }
  now = copy();
  refresh();
  redraw();
  tools();
}
start().catch(e => say("The designer can't start in this browser: " + e.message));
})();
