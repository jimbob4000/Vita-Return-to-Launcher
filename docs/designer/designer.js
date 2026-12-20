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
const clean = s => s.replace(/[\r\n\t]+/g, " ").replace(/\s;/g, ",").trim(); // " ;" would start a comment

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
function draw() {
  const ini = writeIni(), st = $("status");
  usable = layout(ini, lang) === 0;
  const long = enc.encode(ini).length > E.e_ini_max();
  st.className = usable && !long ? "" : "bad";
  if (usable) {
    E.e_compose(focus);
    screen.putImageData(new ImageData(new Uint8ClampedArray(mem.buffer.slice(E.e_screen(), E.e_screen() + W * H * 4)), W, H), 0, 0);
    st.textContent = long ? "The Vita reads only the first 8 KB of theme.ini: use fewer or shorter texts."
      : `This theme can be used. It takes ${E.e_used()}% of the room the Vita has for a menu.`;
  } else {
    st.textContent = `The Vita can't use this theme: ${str(E.e_why())}. It would show its built-in menu.`;
  }
  if (notice && usable) say(notice);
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
  const ini = writeIni(), p = $("languages"), want = num("buttons|text_size") * 10, small = [], bad = [];
  if (usable) {
    const labels = get("buttons|label") !== "none";
    for (let l = 0; l < 20; l++) {
      if (layout(ini, l) < 0) bad.push(LANG_NAMES[l]);
      else if (labels && E.e_label_size() < want) small.push(`${LANG_NAMES[l]} (${E.e_label_size() / 10})`);
    }
    layout(ini, lang); // the one shown again, for clicks
  }
  p.className = bad.length || small.length ? "warn" : "";
  p.textContent = !usable ? "" : bad.length ? `Can't be used in: ${bad.join(", ")}.`
    : small.length ? `The buttons' text is made smaller to fit in: ${small.join(", ")}.`
    : "The buttons' text fits in all 20 languages.";
}

// made-up game pictures
const pic = document.createElement("canvas");
pic.width = W;
pic.height = H;
const px = pic.getContext("2d", { willReadFrequently: true });
let ownPicture = null;
function gamePicture(kind) {
  const sky = { sunset: ["#3c46aa", "#fa9678"], bright: ["#58b7ff", "#e9f7ff"], dark: ["#05060c", "#1b1f38"] }[kind];
  if (kind === "own" && ownPicture) {
    const s = Math.max(W / ownPicture.width, H / ownPicture.height), w = ownPicture.width * s, h = ownPicture.height * s;
    px.fillStyle = "#000";
    px.fillRect(0, 0, W, H);
    px.drawImage(ownPicture, (W - w) / 2, (H - h) / 2, w, h);
  } else if (sky) {
    const c = { sunset: ["#ffe182", "#5f3c82", "#1e6e50", "#28508c"], bright: ["#fff6c8", "#7ec46a", "#3f9a4c", "#39a9d8"], dark: ["#cfd6ff", "#151a30", "#0d2420", "#0a1226"] }[kind];
    const g = px.createLinearGradient(0, 0, 0, 400);
    g.addColorStop(0, sky[0]);
    g.addColorStop(1, sky[1]);
    px.fillStyle = g;
    px.fillRect(0, 0, W, H);
    px.fillStyle = c[0];
    px.beginPath();
    px.arc(690, 170, 75, 0, 7);
    px.fill();
    const hills = (color, y, step, at) => {
      px.fillStyle = color;
      px.beginPath();
      px.moveTo(-step, H);
      for (let x = -step + at; x < W + 2 * step; x += step) { px.lineTo(x, y); px.lineTo(x + step / 2, y - step / 4); }
      px.lineTo(W + step, H);
      px.fill();
    };
    hills(c[1], 310, 520, 130);
    hills(c[2], 355, 380, 60);
    px.fillStyle = c[3];
    px.fillRect(0, 400, W, 144);
  }
  new Uint8Array(mem.buffer).set(px.getImageData(0, 0, W, H).data, E.e_game());
}

// ---------------------------------------------------------------- pictures
async function pictureOf(blob, most) { // {png, w, h, rgba}, at most `most` a side
  const bm = await createImageBitmap(blob), s = Math.min(1, most / Math.max(bm.width, bm.height));
  const c = document.createElement("canvas");
  c.width = Math.max(1, Math.round(bm.width * s));
  c.height = Math.max(1, Math.round(bm.height * s));
  const g = c.getContext("2d", { willReadFrequently: true });
  g.imageSmoothingQuality = "high";
  g.drawImage(bm, 0, 0, c.width, c.height);
  const keep = s === 1 && blob.type === "image/png";
  const out = keep ? blob : await new Promise(r => c.toBlob(r, "image/png"));
  return { png: new Uint8Array(await out.arrayBuffer()), w: c.width, h: c.height, rgba: g.getImageData(0, 0, c.width, c.height).data,
    url: c.toDataURL() };
}
const fromBase64 = s => Uint8Array.from(atob(s), c => c.charCodeAt(0));
const png = bytes => new Blob([bytes], { type: "image/png" });

// ---------------------------------------------------------------- the form
const LABEL = { // what the settings are called here; the rest: their own name
  "|version": "Version", "|name": "Name", "|author": "Author", "background|source": "Show", "background|color": "Colour",
  "overlay": "Tint", "overlay_opacity": "Tint opacity", "color": "Colour", "color_bottom": "Colour at bottom",
  "around": "Placed", "padding_top": "Extra at top", "padding_bottom": "Extra at bottom", "radius": "Round corners",
  "border": "Outline", "border_color": "Outline colour", "border_opacity": "Outline opacity", "align": "Align",
  "x": "Left to right", "y": "Top to bottom", "anchor": "Grows from", "width_mode": "Width is", "text_size": "Text size",
  "label": "Show text", "label_position": "Text is", "label_gap": "Gap to text", "text_offset_x": "Move text across",
  "text_offset_y": "Move text down", "offset_x": "Move across", "offset_y": "Move down", "text": "Text colour", "icon": "Icon colour",
  "text_opacity": "Text opacity", "position": "Placed", "tint": "Colours", "fade": "Fade the ends", "reach": "Reach past buttons",
  "gap": "Gap", "buttons|padding": "Side padding", "show": "Show",
};
const CHOICE = { "background|source": { game: "The game, blurred", color: "A colour" }, "panel|around": { none: "Anywhere", buttons: "Around the buttons" },
  "buttons|direction": { vertical: "Stacked", horizontal: "Side by side" }, "buttons|anchor": { left: "Its left edge", center: "Its middle", right: "Its right edge" },
  "buttons|width_mode": { fixed: "Fixed", equal: "Equal, fits the widest text", fit: "Each fits its text" },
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
    if (k === "width") return !is("buttons|width_mode", "fit");
  }
  if (s.startsWith("button") && k === "icon") return num("icons|show") && is("icons|tint", "color");
  if (k === "border_color" || k === "border_opacity") return bordered(s)();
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
function change() { notice = ""; refresh(); redraw(); remember(); }

function control(k) {
  const id = k.id, name = LABEL[id] || LABEL[k.key] || k.key[0].toUpperCase() + k.key.slice(1).replace(/_/g, " ");
  const when = () => WHEN(id), tip = k.sec ? `[${k.sec}] ${k.key}` : k.key;
  let ctl;
  if (k.type === BOOL) {
    const c = el("input", { type: "checkbox" });
    c.onchange = () => { set(id, c.checked ? 1 : 0); if (id === "icons|show" && c.checked) standardIcons(false); change(); };
    refreshers.push(() => { c.checked = get(id) === "1"; });
    ctl = box(c);
  } else if (k.type === ENUM) {
    const c = el("select");
    for (const n of k.names.split("|")) if (n) c.append(new Option((CHOICE[id] || {})[n] || n[0].toUpperCase() + n.slice(1), n));
    c.onchange = () => { set(id, c.value); change(); };
    refreshers.push(() => { c.value = get(id); });
    ctl = box(c);
  } else if (k.type === COLOR) {
    const c = el("input", { type: "color" }), t = el("input", { type: "text", className: "hex", maxLength: 7, spellcheck: false }), kids = [c, t];
    t.setAttribute("aria-label", name + ", as #RRGGBB");
    c.oninput = () => { set(id, c.value.toUpperCase()); change(); };
    t.onchange = () => {
      let v = t.value.trim().replace(/^#?/, "#");
      if (/^#[0-9a-f]{3}$/i.test(v)) v = "#" + [...v.slice(1)].map(x => x + x).join("");
      if (/^#[0-9a-f]{6}$/i.test(v)) set(id, v.toUpperCase());
      change();
    };
    if (k.hi) {
      const n = el("input", { type: "checkbox" }), l = el("label", { className: "inline" }, n, k.key === "icon" ? "Own" : "Use");
      n.onchange = () => { set(id, n.checked ? (k.key === "icon" ? get(`${k.sec}|text`) : get(`${k.sec}|color`)) : "none"); change(); };
      refreshers.push(() => { const on = get(id) !== "none"; n.checked = on; c.hidden = t.hidden = !on; });
      kids.push(l);
    }
    refreshers.push(() => { const v = get(id); if (v !== "none") { c.value = v.toLowerCase(); if (document.activeElement !== t) t.value = v; } });
    ctl = box(...kids);
  } else if (k.type === STR) {
    const c = el("input", { type: "text", maxLength: 47 });
    c.oninput = () => { set(id, clean(c.value)); change(); };
    refreshers.push(() => { if (document.activeElement !== c) c.value = get(id); });
    ctl = box(c);
  } else {
    const own = k.def === "-1" && k.lo >= 0; // -1: not given
    const d = k.type === DEC ? 10 : 1, n = el("input", { type: "number", min: k.lo / d, max: k.hi / d, step: k.type === DEC ? 0.5 : 1 });
    const limit = v => Math.max(k.lo / d, Math.min(k.hi / d, d === 1 ? Math.round(v) : Math.round(v * 10) / 10));
    n.onchange = () => { n.value === "" ? own && delete state.set[id] : set(id, limit(Number(n.value))); change(); };
    const kids = [n];
    if (own) n.placeholder = "auto";
    else if (id !== "|version") {
      const r = el("input", { type: "range", min: n.min, max: n.max, step: n.step });
      r.setAttribute("aria-label", name);
      r.oninput = () => { set(id, limit(Number(r.value))); change(); };
      refreshers.push(() => { r.value = get(id); });
      kids.unshift(r);
    }
    refreshers.push(() => { if (document.activeElement !== n) n.value = own && get(id) === "-1" ? "" : get(id); });
    ctl = box(...kids);
  }
  return row(name, ctl, when, tip);
}

// a text, and the same in other languages
function texts(sec, name, what) {
  const id = `${sec}|text`, out = [], t = el("input", { type: "text", maxLength: 95, placeholder: sec === "heading" ? "Your words" : "The usual text, in each language" });
  if (sec === "heading") {
    const c = el("select");
    for (const [v, n] of [["game", "The game's name"], ["paused", "“Game paused”"], ["own", "Your own words"], ["none", "Nothing"]]) c.append(new Option(n, v));
    const kind = () => /^(game|paused|none)$/.test(get(id)) ? get(id) : "own";
    c.onchange = () => { set(id, c.value === "own" ? "Paused!" : c.value); change(); };
    refreshers.push(() => { c.value = kind(); });
    out.push(row("Show", box(c)), row("Words", box(t), () => kind() === "own"));
  } else out.push(row(name, box(t)));
  t.oninput = () => { set(id, clean(t.value) || (sec === "heading" ? "none" : "")); change(); };
  refreshers.push(() => { if (document.activeElement !== t) t.value = get(id); });
  for (const code of D.codes) {
    const i = `${sec}|text_${code}`, n = LANG_NAMES[D.codes.indexOf(code)].replace(" (US)", ""), f = el("input", { type: "text", maxLength: 95 });
    f.oninput = () => { state.set[i] = clean(f.value); lang = D.codes.indexOf(code); $("lang").value = lang; change(); };
    const x = el("button", { type: "button", className: "small", textContent: "Remove" });
    x.onclick = () => { delete state.set[i]; change(); };
    refreshers.push(() => { if (document.activeElement !== f) f.value = get(i); });
    out.push(row(n, box(f, x), () => i in state.set, `[${sec}] text_${code}`));
  }
  const add = el("select");
  add.append(new Option("Add a language…", ""));
  D.codes.forEach((c, i) => add.append(new Option(LANG_NAMES[i].replace(" (US)", ""), c)));
  add.onchange = () => { if (add.value) { state.set[`${sec}|text_${add.value}`] = ""; add.value = ""; change(); } };
  out.push(row("Languages", box(add)));
  if (what) out.push(el("p", { className: "note", textContent: what }));
  return out;
}

function iconRow(n, name) {
  const i = el("img", { className: "pic", alt: "" }), f = el("input", { type: "file", accept: "image/*", hidden: true });
  const b = el("button", { type: "button", className: "small", textContent: "Choose…" }), x = el("button", { type: "button", className: "small", textContent: "Remove" });
  b.setAttribute("aria-label", `Choose the ${name} icon`);
  x.setAttribute("aria-label", `Remove the ${name} icon`);
  b.onclick = () => f.click();
  f.onchange = async () => {
    try { if (f.files[0]) state.icons = { ...state.icons, [n]: await pictureOf(f.files[0], 128) }; change(); }
    catch { say("That file isn't a picture this browser can open."); }
    f.value = "";
  };
  x.onclick = () => { const o = { ...state.icons }; delete o[n]; state.icons = o; change(); };
  refreshers.push(() => { const c = state.icons[n]; i.hidden = x.hidden = !c; if (c) i.src = c.url; });
  const r = el("div", { className: "row" }, el("span", { className: "name", textContent: name }), box(i, b, x, f));
  refreshers.push(() => { r.hidden = !num("icons|show"); });
  return r;
}
let standard = {};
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
  refreshers.push(() => {
    if (document.activeElement !== folder) folder.value = state.folder;
    const ok = folderOk(state.folder);
    fnote.className = ok ? "note" : "note bad";
    fnote.textContent = ok ? "For a launcher's own theme, use its title ID, such as RETROFLOW. Raise the version each time you give out a change."
      : "The folder's name can have letters A to Z, digits, spaces, - _ and ., at most 31, and isn't Full or Minimal.";
  });
  part("theme", "Theme", ...of(""), row("Folder", box(folder)), fnote);
  part("background", "Background", ...of("background"));
  part("panel", "Panel behind the menu", ...of("panel"));
  part("heading", "Heading", ...texts("heading"), ...of("heading"));
  part("game_icon", "Game's icon", ...of("game_icon"));
  part("buttons", "Buttons", ...of("buttons"));
  part("look", "Buttons' colours", h3("Highlighted"), ...of("button:active"), h3("Others"), ...of("button"));
  const again = el("button", { type: "button", className: "small", textContent: "Use the standard icons" });
  again.onclick = () => { standardIcons(true); change(); };
  const ar = el("div", { className: "row" }, el("span"), box(again));
  refreshers.push(() => { ar.hidden = !num("icons|show"); });
  part("icons", "Buttons' icons", ...of("icons"), iconRow("resume", "Resume"), iconRow("quit", "Quit"), iconRow("livearea", "LiveArea"), ar);
  const lines = [];
  for (let n = 1; n <= 4; n++) {
    const s = `line.${n}`, c = el("input", { type: "checkbox" }), on = () => num(`${s}|width`) > 0 && num(`${s}|height`) > 0;
    c.onchange = () => {
      const v = c.checked ? { x: 120, y: 100 + 80 * n, width: 720, height: 2 } : {};
      for (const k of keys) if (k.sec === s) delete state.set[k.id];
      for (const k in v) set(`${s}|${k}`, v[k]);
      change();
    };
    refreshers.push(() => { c.checked = on(); });
    lines.push(h3(`Line ${n}`), row("Show", box(c)), ...of(s));
  }
  part("lines", "Lines", ...lines);
  part("hints", "Button hints", ...of("hints"));
  part("single", "Single buttons", ...[["resume", "Resume"], ["quit", "Quit"], ["livearea", "LiveArea"]].flatMap(([s, n]) =>
    [h3(n), ...texts(`button.${s}`, "Text"), ...of(`button.${s}`)]),
    el("p", { className: "note", textContent: "Left empty, the text is the Vita's own in all 20 languages, and the place comes from Buttons." }));
  sections.theme.open = sections.buttons.open = true;
  form.onsubmit = e => e.preventDefault();
}
const refresh = () => refreshers.forEach(f => f());
const folderOk = s => /^[A-Za-z0-9 _-][A-Za-z0-9 ._-]{0,30}$/.test(s) && s === s.trim() && !/\.$/.test(s) && !/^(full|minimal)$/i.test(s);
let notice = ""; // shown until the next change
function say(t) { notice = t; $("status").className = "bad"; $("status").textContent = t; }

// ---------------------------------------------------------------- undo, and the last theme kept in this browser
const past = [], future = [];
let now;
const copy = () => ({ folder: state.folder, set: { ...state.set }, icons: state.icons });
const same = (a, b) => a.folder === b.folder && a.icons === b.icons && JSON.stringify(a.set) === JSON.stringify(b.set);
function settle() { // one step for a whole drag of a slider
  clearTimeout(remember.timer);
  if (now && !same(now, state)) {
    past.push(now);
    if (past.length > 200) past.shift();
    future.length = 0;
    now = copy();
  }
  $("undo").disabled = !past.length;
  $("redo").disabled = !future.length;
  try {
    const icons = {};
    for (const n in state.icons) icons[n] = btoa(String.fromCharCode(...state.icons[n].png));
    localStorage.setItem("rtl-theme", JSON.stringify({ folder: state.folder, ini: writeIni(), icons }));
  } catch { /* private window, or full: only not kept */ }
}
function remember() {
  clearTimeout(remember.timer);
  if (!drag) remember.timer = setTimeout(settle, 400);
}
function step(from, to) {
  settle();
  if (!from.length) return;
  to.push(now);
  now = from.pop();
  state = { folder: now.folder, set: { ...now.set }, icons: now.icons };
  refresh();
  redraw();
  $("undo").disabled = !past.length;
  $("redo").disabled = !future.length;
}

// ---------------------------------------------------------------- moving parts in the preview
let chosen = null, drag = null;
const PARTS = [["hints", 5, "hints"], ["heading", 3, "heading"], ["game_icon", 4, "game_icon"], ["button.resume", 0, "buttons"],
  ["button.quit", 1, "buttons"], ["button.livearea", 2, "buttons"], ["line.1", 7, "lines"], ["line.2", 8, "lines"],
  ["line.3", 9, "lines"], ["line.4", 10, "lines"], ["panel", 6, "panel"]];
const rect = k => [...new Int32Array(mem.buffer, E.e_rect(k), 4)];
const moves = p => { // the section whose x and y move it
  if (p[0].startsWith("button.")) return get(`${p[0]}|x`) !== "-1" || get(`${p[0]}|y`) !== "-1" ? p[0] : "buttons";
  return p[0] === "panel" && is("panel|around", "buttons") ? "buttons" : p[0];
};
function partRect(p) { // all three buttons when they move together
  if (moves(p) !== "buttons") return rect(p[1]);
  const r = [0, 1, 2].filter(k => moves(PARTS[3 + k]) === "buttons").map(rect);
  return [Math.min(...r.map(a => a[0])), Math.min(...r.map(a => a[1])), Math.max(...r.map(a => a[2])), Math.max(...r.map(a => a[3]))];
}
function mark() {
  const m = $("mark"), r = chosen && usable ? partRect(chosen) : null;
  m.hidden = !r || r[0] >= r[2];
  if (!m.hidden) Object.assign(m.style, { left: r[0] / W * 100 + "%", top: r[1] / H * 100 + "%", width: (r[2] - r[0]) / W * 100 + "%", height: (r[3] - r[1]) / H * 100 + "%" });
}
const at = e => { const b = screen.canvas.getBoundingClientRect(); return [(e.clientX - b.left) * W / b.width, (e.clientY - b.top) * H / b.height]; };
const partAt = (x, y) => usable ? PARTS.find(p => {
  const r = rect(p[1]), m = p[0].startsWith("line") ? 6 : 0; // lines are thin
  return r[2] > r[0] && x >= r[0] - m && x < r[2] + m && y >= r[1] - m && y < r[3] + m;
}) || null : null;
function moving(p) { // what moves with a part: [section, x, y]; a panel takes what is on it along
  const s = new Set([moves(p)]);
  if (p[0] === "panel" && !s.has("buttons")) {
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
function setUpStage() {
  const c = screen.canvas;
  c.onpointerdown = e => {
    const [x, y] = at(e), p = partAt(x, y);
    chosen = p;
    mark();
    if (!p) return;
    if (p[1] < 3) { focus = p[1]; $("focus").value = focus; redraw(); }
    drag = { p, x, y, list: moving(p), r: partRect(p) };
    c.setPointerCapture(e.pointerId);
  };
  c.onpointermove = e => {
    const [x, y] = at(e);
    if (!drag) { c.style.cursor = partAt(x, y) ? "move" : "default"; return; }
    let dx = x - drag.x, dy = y - drag.y;
    if (!drag.on && Math.hypot(dx, dy) < 4) return; // a click, not a drag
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
    const d = sections[drag.p[2]];
    drag = null;
    $("guide-x").hidden = $("guide-y").hidden = true;
    d.open = true; // its settings; scrolled to only where they have their own column
    if (getComputedStyle($("settings")).overflowY === "auto") d.scrollIntoView({ block: "nearest" });
    settle();
  };
  c.onkeydown = e => {
    const d = { ArrowLeft: [-1, 0], ArrowRight: [1, 0], ArrowUp: [0, -1], ArrowDown: [0, 1] }[e.key];
    if (!d || !chosen) return;
    e.preventDefault();
    const n = e.shiftKey ? 10 : 1;
    moveBy(moving(chosen), d[0] * n, d[1] * n);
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
    if (path.endsWith("/") || path.startsWith("__MACOSX/") || full > 4 << 20 || !/(^|\/)(theme\.ini|icon_\w+\.png)$/i.test(path)) continue;
    const from = at + 30 + v.getUint16(at + 26, true) + v.getUint16(at + 28, true), b = u.slice(from, from + size);
    if (how === 0) out.push([path, b]);
    else if (how === 8) out.push([path, new Uint8Array(await new Response(new Blob([b]).stream().pipeThrough(new DecompressionStream("deflate-raw"))).arrayBuffer())]);
  }
  return out;
}
function download() {
  if (!folderOk(state.folder)) {
    sections.theme.open = true;
    sections.theme.scrollIntoView({ block: "nearest" });
    return say("Give the theme's folder a name the Vita can use first (under Theme).");
  }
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
      else if (/^(theme\.ini|icon_\w+\.png)$/i.test(f.name)) files.push([f.name, new Uint8Array(await f.arrayBuffer())]);
    }
    const ini = files.find(([p]) => /(^|\/)theme\.ini$/i.test(p));
    const dir = ini ? ini[0].slice(0, -9) : "", icons = ini ? {} : { ...state.icons };
    for (const n of ICONS) {
      const i = files.find(([p]) => p.toLowerCase() === `${dir}icon_${n}.png`.toLowerCase());
      if (i) icons[n] = await pictureOf(png(i[1]), 128);
    }
    if (!ini && !files.length) throw new Error("There is no theme.ini in there. Open a theme's zip, or its theme.ini and icons together.");
    settle();
    state.icons = icons;
    if (ini) {
      const r = readIni(dec.decode(ini[1]));
      state.set = r.set;
      folder = dir.split("/").filter(Boolean).pop() || folder;
      if (folderOk(folder)) state.folder = folder;
      change();
      draw();
      if (r.bad) say(`${r.bad} setting(s) weren't understood and are left out, the first in line ${r.line}.`);
    } else change();
    $("preset").value = "";
  } catch (e) { say(e.message || "That file can't be opened."); }
}

// ---------------------------------------------------------------- start
async function usePreset(n) {
  const t = D.themes[n - 2], icons = {};
  if (t) for (const i in t.icons) icons[i] = await pictureOf(png(fromBase64(t.icons[i])), 128);
  state = { folder: "My theme", set: readIni(t ? t.ini : n === 1 ? str(E.e_builtin_ini(1)) : "").set, icons };
  for (const k of ["|author", "|version"]) delete state.set[k];
  state.set["|name"] = "My theme";
  chosen = null;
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
  const first = D.themes.find(t => t.icons.resume);
  for (const n of ICONS) standard[n] = await pictureOf(png(fromBase64(first.icons[n])), 128);
  // a made-up game's icon
  const ic = document.createElement("canvas"), g = ic.getContext("2d");
  ic.width = ic.height = 128;
  g.fillStyle = "#e2553d";
  g.fillRect(0, 0, 128, 128);
  g.fillStyle = "#ffd36b";
  g.beginPath();
  for (let i = 0; i < 10; i++) { const a = Math.PI * (i / 5 - 0.5), d = i % 2 ? 20 : 46; g.lineTo(64 + d * Math.cos(a), 66 + d * Math.sin(a)); }
  g.fill();
  gameIcon = { w: 128, h: 128, rgba: g.getImageData(0, 0, 128, 128).data };
  gamePicture("sunset");

  const pre = $("preset");
  pre.append(new Option("", ""), new Option("Full (built in)", "0"), new Option("Minimal (built in)", "1"), ...D.themes.map((t, i) => new Option(t.name, i + 2)));
  pre.onchange = async () => { if (pre.value === "") return; settle(); await usePreset(Number(pre.value)); change(); };
  LANG_NAMES.forEach((n, i) => $("lang").append(new Option(n, i)));
  $("lang").value = lang;
  $("lang").onchange = () => { lang = Number($("lang").value); redraw(); };
  $("focus").onchange = () => { focus = Number($("focus").value); redraw(); };
  $("title").oninput = redraw;
  $("game").onchange = () => { if ($("game").value === "own") $("picture").click(); gamePicture($("game").value); redraw(); };
  $("picture").onchange = async () => {
    try { if ($("picture").files[0]) ownPicture = await createImageBitmap($("picture").files[0]); } catch { return say("That file isn't a picture this browser can open."); }
    gamePicture("own");
    redraw();
  };
  $("open").onclick = () => $("file").click();
  $("file").onchange = () => { open([...$("file").files]); $("file").value = ""; };
  $("save").onclick = download;
  $("undo").onclick = () => step(past, future);
  $("redo").onclick = () => step(future, past);
  addEventListener("keydown", e => {
    if (!(e.ctrlKey || e.metaKey) || e.key.toLowerCase() !== "z" || e.target.matches("input[type=text],input[type=number],textarea")) return;
    e.preventDefault();
    e.shiftKey ? step(future, past) : step(past, future);
  });
  $("ini").oninput = () => { const r = readIni($("ini").value); state.set = r.set; change(); draw(); if (r.bad) say(`Line ${r.line} isn't understood.`); };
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
    const icons = {};
    for (const n of ICONS) if (kept.icons[n]) icons[n] = await pictureOf(png(fromBase64(kept.icons[n])), 128);
    state = { folder: String(kept.folder), set: readIni(String(kept.ini)).set, icons };
    pre.value = "";
  } catch {
    await usePreset(0);
    pre.value = "0";
  }
  now = copy();
  refresh();
  redraw();
}
start().catch(e => say("The designer can't start in this browser: " + e.message));
})();
