import { Renderer, evalWarp, resampleGrid, hex, primGeo, packGeo, unpackGeo, loadModelFile, project, startCam, affCam, fitFlat, solveCam, camCentre, hull, libGeo } from './gl.js';
import { MODELS } from './models.js';
import { VIS, visById } from './visuals.js';
import { Audio, Midi, Store, EQ_FREQS, eqCurve } from './io.js';
import { SHOWS, LOOKS } from './presets.js';

const KEY = 'lightfold.project.v1';
const uid = () => Math.random().toString(36).slice(2, 9);
const clone = o => JSON.parse(JSON.stringify(o));
const $ = id => document.getElementById(id);
const h = (tag, props = {}, ...kids) => {
  const e = document.createElement(tag);
  for (const k in props) {
    const v = props[k];
    if (k.startsWith('on')) e.addEventListener(k.slice(2), v);
    else if (k === 'class') e.className = v;
    else if (k in e) e[k] = v; else e.setAttribute(k, v);
  }
  for (const c of kids.flat(Infinity)) { if (c == null || c === false) continue; e.append(c.nodeType ? c : document.createTextNode(c)); }
  return e;
};

// ---------- running inside the Lightfold plugin (a web view in a DAW) ----------
// PLUGIN: this page is inside the plugin. OUTPUT: it is the plugin's projector window, which
// shows nothing but the picture and follows the state the editor page sends it.
const JUCE = window.__JUCE__ && window.__JUCE__.backend;
// Inside the Lightshow app, Lightfold is one of two sections: Lightshow hands over its sound levels and its visuals.
const HOST = !!window.lightshowHost;
const hostSay = m => { try { window.webkit.messageHandlers.lightshow.postMessage(m); } catch (e) { } };
const PLUGIN = !!JUCE, OUTPUT = PLUGIN && /[?&]output=1/.test(location.search);
const tell = (id, data) => { try { JUCE.emitEvent(id, data); } catch (e) { } };
let outOpen = false, outSize = null, lastPushed = '', lastPushAt = 0;
if (OUTPUT) document.body.classList.add('output');

// ---------- state ----------
const blank = () => ({ v: 1, out: { w: 1920, h: 1080 }, master: 1, test: false, bpm: 0, fade: 1, loop: true, surfaces: [], media: [], scenes: [], cues: [], midi: [], cur: null });
let state = blank();
let sel = null, selPt = null, fade = null, cue = null, cuePlaying = false, learn = null, outWin = null, outCtx = null;
const mediaRT = new Map(), streams = {}, maskRT = new Map(), clock = new Map(), trackers = new Map();
let frameNo = 0, T = 0;
const audio = new Audio();
const midi = new Midi(onMidi);
let R;

const SHAPES = {
  tri: () => [[.5, 0], [1, 1], [0, 1]],
  circle: () => Array.from({ length: 40 }, (_, i) => [.5 + .5 * Math.cos(i / 40 * 6.2832), .5 + .5 * Math.sin(i / 40 * 6.2832)]),
  free: () => [[.5, 0], [1, .38], [.8, 1], [.2, 1], [0, .38]],
};
const defFx = () => ({ kal: 0, mirror: 0, pix: 0, zoom: 1, rot: 0, spin: 0, wave: 0, split: 0, hue: 0, hueSpin: 0, invert: 0, edge: 0 });
const defMod = () => ({ src: 'none', target: 'zoom', amt: .5 });
const defFx3 = () => ({ hollow: 0, orb: .2, viewAt: 0, vAz: .6, vEl: .3, vDist: 4, light: .35, lightSpeed: .3, sweep: 0, sweepDir: 0, sweepSpeed: .4, sweepWidth: .15, edges: 0, fade: 0, rings: 0, ringSpeed: .5, color: '#ffffff', react: 0 });
const defGrid = () => ({ cols: 1, rows: 1, gap: .06, mode: 0 });
const defLine = () => ({ style: 'chase', width: 8, glow: .6, color: '#27e6ff', color2: '#ff2bb5', speed: 1, closed: true, react: 'none', amt: .7 });
const defFollow = () => ({ mode: 'none', size: .2, amt: .8, color: '#27e6ff' });
// fill in anything a project saved by an older version is missing
function norm(s) {
  s.fx = Object.assign(defFx(), s.fx); s.mods = s.mods && s.mods.length === 2 ? s.mods : [defMod(), defMod()];
  s.follow = Object.assign(defFollow(), s.follow); s.grid = Object.assign(defGrid(), s.grid); if (!s.src.p.drive) s.src.p.drive = 'audio';
  if (s.kind === 'model') s.fx3 = Object.assign(defFx3(), s.fx3);
  if (s.kind === 'outline') s.line = Object.assign(defLine(), s.line); return s;
}
function newSurface(kind = 'quad') {
  const n = state.surfaces.length, o = (n % 5) * .04;
  const v = visById.plasma;
  const s = {
    id: uid(), name: ({ quad: 'Surface', tri: 'Triangle', circle: 'Circle', free: 'Shape', outline: 'Outline' })[kind] + ' ' + (n + 1),
    visible: true, opacity: 1, blend: 'normal', cols: 1, rows: 1,
    pts: [[.3 + o, .25 + o], [.7 + o, .25 + o], [.3 + o, .75 + o], [.7 + o, .75 + o]],
    mask: SHAPES[kind] ? SHAPES[kind]() : null, feather: 0,
    edge: { l: 0, r: 0, t: 0, b: 0, gamma: 1 }, bri: 1, con: 1, sat: 1,
    src: { type: 'visual', visual: 'plasma', mediaId: null, fit: 'stretch', p: { speed: 1, react: .5, scale: 1, c1: v.c1, c2: v.c2, drive: 'audio' } },
    fx: defFx(), mods: [defMod(), defMod()], follow: defFollow(), grid: defGrid(),
  };
  // an outline is a line of light traced along the edges of a real object
  if (kind === 'outline') { s.kind = 'outline'; s.line = defLine(); s.pts = [[.3 + o, .75], [.3 + o, .42], [.5 + o, .24], [.7 + o, .42], [.7 + o, .75]]; }
  return s;
}
// ---------- 3D objects (a real 3D shape placed by a solved camera) ----------
// s.model = { type: box | cyl | sphere | file, dims, data (a loaded file's shape), view: starting turn/tilt/size,
//             aff: flat move/turn/resize done by dragging, pins: { point number: [x, y] where it sits on the real thing } }
const m3RT = new Map();
function newModel(type, data, name) {
  const s = newSurface('quad'); s.kind = 'model'; s.mask = null;
  s.name = (name || ({ box: 'Box', cyl: 'Cylinder', sphere: 'Sphere' })[type]) + ' 3D ' + (state.surfaces.filter(q => q.kind === 'model').length + 1);
  s.model = { type, dims: [1, 1, 1], data: data || null, view: { yaw: .65, pitch: .45, size: 1 }, aff: [1, 0, 0, 0, 1, 0], pins: {} };
  s.fx3 = defFx3(); m3(s); return s;
}
// This frame's 3D light for an object (see FX3 in gl.js). react lets the music push the strengths up and down.
function fx3(s) {
  const f = s.fx3 || defFx3(), k = 1 - f.react + f.react * Math.min(2, .2 + audio.level * 1.6 + audio.beat);
  return { a: [f.sweep * k, (T * f.sweepSpeed) % 1, Math.max(.02, f.sweepWidth), f.sweepDir], b: [f.light, T * f.lightSpeed * 3, f.edges * k, s.model.type === 'box' ? 1 : 0],
    c: [f.fade, f.rings * k, (T * f.ringSpeed) % 1, 28], col: hex(f.color), d: [f.hollow, T, f.orb, 0],
    // where the audience stands, in the object's own space (null = at the projector)
    view: f.viewAt ? [f.vDist * Math.sin(f.vAz) * Math.cos(f.vEl), f.vDist * Math.sin(f.vEl), f.vDist * Math.cos(f.vAz) * Math.cos(f.vEl)] : null,
    half: s.model.type === 'file' || s.model.type === 'lib' ? [.5, .5, .5] : (m => s.model.dims.map(v => v / m / 2))(Math.max(...s.model.dims) || 1) };
}
// Works out (and remembers) the shape and the camera of a 3D object, and where its pin points land in the picture.
function m3(s) {
  const M = s.model, asp = state.out.h / state.out.w; let r = m3RT.get(s.id); if (!r) { r = {}; m3RT.set(s.id, r); }
  const gk = M.type + ':' + M.dims.join() + ':' + (M.data ? M.data.v.length : 0) + ':' + (M.lib || '');
  if (r.gk !== gk) { const lib = M.type === 'lib' && MODELS.find(x => x.id === M.lib); r.geo = M.type === 'file' ? unpackGeo(M.data) : lib ? libGeo(lib) : primGeo(M.type === 'lib' ? 'box' : M.type, M.dims); r.gk = gk; r.key = s.id + gk; r.ck = null; }
  const ck = JSON.stringify([M.view, M.aff, M.pins, asp]);
  if (r.ck !== ck) {
    const keys = r.geo.keys, base = affCam(M.aff, startCam(M.view, asp)), ids = Object.keys(M.pins).map(Number).filter(i => keys[i]);
    let P = ids.length >= 6 ? solveCam(ids.map(i => keys[i]), ids.map(i => M.pins[i]), asp) : null;
    r.solved = !!P;
    if (!P) P = affCam(fitFlat(ids.map(i => project(base, keys[i])), ids.map(i => M.pins[i]), asp), base);   // fewer than 6 pins: slide, turn and resize the starting view to meet them
    r.P = P; r.ck = ck; r.pinned = ids.length;
    s.pts = keys.map((k, i) => M.pins[i] ? [M.pins[i][0], M.pins[i][1]] : project(P, k).slice(0, 2));
    const v = r.geo.v, n = v.length / 3, st = Math.max(1, Math.floor(n / 600)), flat = []; let lo = 1e9, hi = -1e9;
    for (let i = 0; i < n; i += st) { const q = project(P, [v[i * 3], v[i * 3 + 1], v[i * 3 + 2]]); if (q[2] < lo) lo = q[2]; if (q[2] > hi) hi = q[2]; if (q[2] > 0) flat.push([q[0], q[1]]); }
    r.near = lo > 1e-6 ? lo * .8 : Math.max(1e-4, hi * .01); r.far = Math.max(hi * 1.2, r.near * 2); r.hull = hull(flat);
    r.lo = lo; r.hi = hi; const c = camCentre(P); r.eye = c || [0, 0, 3]; r.where = r.solved && c ? c : null;
  }
  return r;
}
// A flat move, turn or resize of a whole 3D object: f takes a picture point to its new place.
function m3Shift(s, f) {
  const M = s.model, o = f([0, 0]), x = f([1, 0]), y = f([0, 1]), T = [x[0] - o[0], y[0] - o[0], o[0], x[1] - o[1], y[1] - o[1], o[1]], a = M.aff;
  M.aff = [T[0] * a[0] + T[1] * a[3], T[0] * a[1] + T[1] * a[4], T[0] * a[2] + T[1] * a[5] + T[2], T[3] * a[0] + T[4] * a[3], T[3] * a[1] + T[4] * a[4], T[3] * a[2] + T[4] * a[5] + T[5]];
  for (const k in M.pins) M.pins[k] = f(M.pins[k]);
  m3(s);
}
// Moves every point of a shape (and of the faces linked to it) by a picture offset.
function shiftAll(s, dx, dy) {
  if (s.kind === 'model') return m3Shift(s, p => [p[0] + dx, p[1] + dy]);
  for (const q of mates(s)) q.pts = q.pts.map(p => [p[0] + dx, p[1] + dy]);
}
// ---------- Models library: built-in models and every model file you have imported, kept for next time ----------
const MODEL_KEY = 'lightfold.models.v1';
const myModels = () => { try { return JSON.parse(localStorage.getItem(MODEL_KEY)) || []; } catch (e) { return []; } };
function putModel(s, quiet) { state.surfaces.push(s); sel = s.id; selPt = null; closePresets(); renderAll(); save(); if (!quiet) toast(s.name + ' added. Turn it to match, or pin its dots onto the real thing.'); }
function addLibModel(m) { const s = newModel('lib', null, m.name); s.model.lib = m.id; s.model.view = { yaw: .35, pitch: .1, size: 2 }; m3(s); putModel(s); }
async function addMyModel(e) {
  try { const rec = await Store.get('model:' + e.id); if (!rec) throw new Error('missing'); putModel(newModel('file', rec.data, e.name.slice(0, 18))); }
  catch (er) { toast(e.name + ' is no longer stored on this device. Import it again.'); }
}
function importModel() {
  const inp = h('input', { type: 'file', accept: '.obj,.glb' });
  inp.addEventListener('change', async () => {
    const f = inp.files[0]; if (!f) return;
    try {
      const g = await loadModelFile(f), data = packGeo(g), name = f.name.replace(/\.[^.]+$/, ''), id = uid();
      try { await Store.put('model:' + id, { name, data }); localStorage.setItem(MODEL_KEY, JSON.stringify([...myModels(), { id, name, n: g.v.length / 3 }])); } catch (e) { toast('Added, but it could not be kept in the library on this device.'); }
      putModel(newModel('file', data, name.slice(0, 18)), true); toast(f.name + ': ' + g.v.length / 3 + ' points. It is in your Models library now.');
    } catch (e) { toast(e.message || 'That file could not be read.'); }
  });
  inp.click();
}
function openModels() {
  closePresets();
  const mine = myModels();
  const card = (name, about, onclick, extra) => h('div', { class: 'card' }, h('div', { class: 'sw', style: 'background:linear-gradient(135deg,#35e0ff,#2a1466)' }),
    h('div', { class: 'ctext' }, h('b', {}, name), h('p', {}, about)), h('div', { class: 'cbtn' }, h('button', { class: 'primary', onclick }, 'Add'), extra));
  document.body.append(h('div', { id: 'presets', class: 'sheet', onclick: e => { if (e.target.id === 'presets') closePresets(); } },
    h('div', {}, h('div', { class: 'shead' }, h('b', {}, 'Models'), h('div', { class: 'tabs' }, h('button', { class: 'primary', onclick: importModel }, 'Import a model file (.obj, .glb)')), h('button', { onclick: closePresets, title: 'Close' }, '✕')),
      h('p', { class: 'hint' }, 'A model is a 3D shape to light up: Lightfold puts its own visuals, pictures or video on it, with the 3D light on top. Models stand still in their rest pose.'),
      h('h3', {}, 'Built in'),
      h('div', { class: 'cards' }, MODELS.map(m => card(m.name, 'From ' + m.from + '. ' + m.n.toLocaleString() + ' points.', () => addLibModel(m)))),
      h('h3', {}, 'Imported by you'),
      mine.length ? h('div', { class: 'cards' }, mine.map(e => card(e.name, e.n.toLocaleString() + ' points. Kept on this device.', () => addMyModel(e),
        h('button', { class: 'danger', onclick: async () => { if (!await ask('Remove "' + e.name + '" from the library? Projects that already use it keep their copy.')) return; try { await Store.del('model:' + e.id); } catch (er) { } localStorage.setItem(MODEL_KEY, JSON.stringify(myModels().filter(x => x.id !== e.id))); openModels(); } }, 'Delete'))))
        : h('p', { class: 'hint' }, 'Nothing imported yet. Use the Import button above; each model you import is kept here for next time.'))));
}

// A box (3D object): three ordinary surfaces, one per face the projector can see, that share their corners.
// Each face is a flat picture seen at an angle, which is exactly what a quad surface draws, so every face fits the real box.
const mates = s => s && s.box ? state.surfaces.filter(q => q.box && q.box.id === s.box.id) : s ? [s] : [];
const samePt = (a, b) => Math.abs(a[0] - b[0]) < 1e-6 && Math.abs(a[1] - b[1]) < 1e-6;
// Moves one corner; the faces next to it that share that corner follow.
function movePt(s, i, np) {
  if (s.kind === 'model') { s.model.pins[i] = [np[0], np[1]]; m3(s); return; }
  const old = s.pts[i];
  for (const q of mates(s)) q.pts.forEach((p, j) => { if (q !== s && samePt(p, old)) q.pts[j] = [np[0], np[1]]; });
  s.pts[i] = [np[0], np[1]];
}
function newBox() {
  const n = state.surfaces.filter(q => q.box && q.box.face === 0).length + 1, id = uid(), a = state.out.h / state.out.w;
  const r = .3, dx = r * .866 * a, o = ((n - 1) % 4) * .05, cx = .5 + o, cy = .5 + o;
  const T = [cx, cy - r], B = [cx, cy + r], C = [cx, cy], TL = [cx - dx, cy - r / 2], TR = [cx + dx, cy - r / 2], BL = [cx - dx, cy + r / 2], BR = [cx + dx, cy + r / 2];
  const faces = [['top', [T, TR, TL, C], 'plasma'], ['left', [TL, C, BL, B], 'tunnel'], ['right', [C, TR, B, BR], 'rainbow']];
  return faces.map(([name, pts, vis], face) => {
    const f = newSurface('quad'); f.name = 'Box ' + n + ' ' + name; f.pts = pts.map(p => [p[0], p[1]]); f.box = { id, face, n };
    const v = visById[vis] || visById.plasma; f.src.visual = v.id; f.src.p.c1 = v.c1; f.src.p.c2 = v.c2; return f;
  });
}
const fill = (el, ...kids) => el.replaceChildren(...kids.flat(Infinity).filter(c => c != null && c !== false));
const selS = () => state.surfaces.find(s => s.id === sel);
let saveT = 0;
function save() { if (OUTPUT) return; clearTimeout(saveT); saveT = setTimeout(() => { try { localStorage.setItem(KEY, JSON.stringify(state)); } catch (e) { } }, 400); }
function ask(msg) {
  return new Promise(done => {
    const close = v => { box.remove(); done(v); };
    const box = h('div', { class: 'ask' }, h('div', {}, h('p', {}, msg), h('div', { class: 'btns' }, h('button', { onclick: () => close(false) }, 'Cancel'), h('button', { class: 'primary', onclick: () => close(true) }, 'OK'))));
    document.body.append(box);
  });
}
function toast(msg) { if (OUTPUT) return; const t = $('toast'); t.textContent = msg; t.classList.add('show'); clearTimeout(toast.t); toast.t = setTimeout(() => t.classList.remove('show'), 3500); }

// ---------- media ----------
function loadMedia(m, blob) {
  const url = URL.createObjectURL(blob), rt = { kind: m.kind, tex: R.tex(), ready: false, w: 1, h: 1 };
  if (m.kind === 'image') {
    const img = new Image(); img.onload = () => { R.upload(rt.tex, img); rt.w = img.naturalWidth; rt.h = img.naturalHeight; rt.ready = true; }; img.src = url; rt.el = img;
  } else {
    const v = document.createElement('video'); v.src = url; v.loop = true; v.muted = true; v.playsInline = true;
    v.onloadeddata = () => { rt.w = v.videoWidth; rt.h = v.videoHeight; rt.ready = true; }; v.play().catch(() => { }); rt.el = v;
  }
  mediaRT.set(m.id, rt);
}
// What a file is. Some systems report no type at all (often for WAV, AIFF or FLAC), so the name's ending counts too.
const EXT = { audio: 'wav wave aif aiff aifc mp3 m4a aac flac ogg oga opus caf weba', video: 'mp4 m4v mov webm ogv mkv', image: 'png jpg jpeg gif webp bmp svg avif heic' };
function kindOf(f) {
  const t = f.type || '', e = (f.name.split('.').pop() || '').toLowerCase();
  for (const k of ['audio', 'video', 'image']) if (t.startsWith(k + '/')) return k;
  for (const k in EXT) if (EXT[k].split(' ').includes(e)) return k;
  return null;
}
async function addFiles(files) {
  let last = null;
  for (const f of files) {
    const kind = kindOf(f);
    if (kind === 'audio') { try { await audio.playFile(f); if (audio.blocked) toast('Tap ⏯ to start the sound'); } catch (e) { toast('Could not play ' + f.name + ': ' + e.message); } renderTop(); continue; }
    if (!kind) { toast(f.name + ' is not a video, image or music file'); continue; }
    const m = { id: uid(), name: f.name, kind }; state.media.push(m); loadMedia(m, f); last = m;
    try { await Store.put(m.id, { blob: f, name: f.name, kind }); } catch (e) { toast('Could not store ' + f.name + ' for next time'); }
  }
  return last;
}
async function restoreMedia() {
  for (const m of state.media) {
    if (mediaRT.has(m.id)) continue;
    try { const rec = await Store.get(m.id); if (rec) loadMedia(m, rec.blob); else m.missing = true; } catch (e) { m.missing = true; }
  }
  renderAll();
}
async function startStream(type) {
  try {
    const st = type === 'camera' ? await navigator.mediaDevices.getUserMedia({ video: { width: { ideal: 1920 } } }) : await navigator.mediaDevices.getDisplayMedia({ video: true });
    const v = document.createElement('video'); v.srcObject = st; v.muted = true; v.playsInline = true; await v.play();
    streams[type] = { v, tex: R.tex(), st };
    st.getVideoTracks()[0].onended = () => { delete streams[type]; renderRight(); };
  } catch (e) { toast((type === 'camera' ? 'Camera' : 'Screen capture') + ' was not started: ' + e.message); }
  renderRight();
}

// ---------- per-frame ----------
function surfAspect(s) {
  const W = state.out.w, H = state.out.h, a = evalWarp(s, 0, 0), b = evalWarp(s, 1, 0), c = evalWarp(s, 0, 1), d = evalWarp(s, 1, 1);
  const len = (p, q) => Math.hypot((p[0] - q[0]) * W, (p[1] - q[1]) * H);
  return (len(a, b) + len(c, d)) / Math.max(1, len(a, c) + len(b, d));
}
const NOFIT = { ts: [1, 1], to: [0, 0] };
function fitFor(s, w, h) {
  const mode = s.src.fit; if (mode === 'stretch' || !mode) return NOFIT;
  const sa = surfAspect(s), ma = w / h; let sx = 1, sy = 1;
  if (mode === 'cover') { if (ma > sa) sx = sa / ma; else sy = ma / sa; } else { if (ma > sa) sy = ma / sa; else sx = sa / ma; }
  return { ts: [sx, sy], to: [(1 - sx) / 2, (1 - sy) / 2] };
}
// Lightshow's own visuals arrive as a stream of pictures from the Lightshow app (only while a surface uses them).
const feed = { tex: null, ready: false, w: 640, h: 360, busy: false, want: '', last: 0 };
async function pullFeed() {
  while (performance.now() - feed.last < 1000) {
    try {
      const r = await fetch('/feed.jpg?v=' + encodeURIComponent(feed.want) + '&t=' + Date.now(), { cache: 'no-store' });
      if (r.status === 200) { const b = await createImageBitmap(await r.blob()); feed.w = b.width; feed.h = b.height; R.upload(feed.tex, b); b.close && b.close(); feed.ready = true; }
    } catch (e) { }
    await new Promise(ok => setTimeout(ok, 40));
  }
  feed.busy = false;
}
function hostFeed(v) {
  feed.want = v; feed.last = performance.now();
  if (!feed.tex) feed.tex = R.tex();
  if (!feed.busy) { feed.busy = true; pullFeed(); }
  return feed;
}
function sourceTex(s, dt) {
  const src = s.src;
  if (src.type === 'visual') {
    const t = (clock.get(s.id) || 0) + dt * src.p.speed; clock.set(s.id, t);
    const d = src.p.drive, e = d && d !== 'audio' ? midi.env[+d.slice(2) - 1] : -1;
    const drive = e < 0 ? audio : { bass: e, mid: e, treb: e, level: e, beat: e };
    const tex = R.visual(s.id, src.visual, { t, react: src.p.react, scale: src.p.scale, c1: src.p.c1, c2: src.p.c2, aspect: surfAspect(s), audio: drive, eye: [src.p.vx || 0, src.p.vy || 0, src.p.vd || 2.5] });
    return tex && { tex, fit: NOFIT };
  }
  if (src.type === 'media') {
    const m = mediaRT.get(src.mediaId); if (!m || !m.ready) return null;
    if (m.kind === 'video' && m.el.readyState >= 2) R.upload(m.tex, m.el);
    return { tex: m.tex, fit: fitFor(s, m.w, m.h), masp: m.w / m.h, trackEl: m.kind === 'video' ? m.el : null, trackKey: src.mediaId };
  }
  if (src.type === 'lightshow') { const f = hostFeed(src.lsv || ''); return f.ready ? { tex: f.tex, fit: fitFor(s, f.w, f.h), masp: f.w / f.h } : null; }
  const st = streams[src.type];
  if (!st) { if (OUTPUT && src.type === 'camera' && !startStream.tried) { startStream.tried = true; startStream('camera'); } return null; }
  if (st.v.readyState >= 2) R.upload(st.tex, st.v);
  return { tex: st.tex, fit: fitFor(s, st.v.videoWidth || 16, st.v.videoHeight || 9), masp: (st.v.videoWidth || 16) / (st.v.videoHeight || 9), trackEl: st.v, trackKey: src.type };
}
// Motion tracking: finds where the picture is changing most and follows it smoothly.
// It follows whatever is moving; it does not recognise what the object is.
function track(key, el) {
  let k = trackers.get(key);
  if (!k) { const c = document.createElement('canvas'); c.width = 64; c.height = 36; k = { x: c.getContext('2d', { willReadFrequently: true }), prev: null, px: .5, py: .5, amt: 0, frame: -1 }; trackers.set(key, k); }
  if (k.frame === frameNo || el.readyState < 2) return k; k.frame = frameNo;
  let d; try { k.x.drawImage(el, 0, 0, 64, 36); d = k.x.getImageData(0, 0, 64, 36).data; } catch (e) { return k; }
  const cur = new Uint8Array(2304); let sx = 0, sy = 0, sw = 0;
  for (let i = 0; i < 2304; i++) {
    const l = (d[i * 4] * 3 + d[i * 4 + 1] * 6 + d[i * 4 + 2]) / 10; cur[i] = l;
    if (k.prev) { const df = Math.abs(l - k.prev[i]); if (df > 18) { sx += (i % 64) * df; sy += ((i / 64) | 0) * df; sw += df; } }
  }
  if (!k.prev || frameNo % 4 === 0) k.prev = cur; // compare against a slightly older frame so slow movers still show
  k.amt += (Math.min(1, sw / 20000) - k.amt) * .2;
  if (sw > 250) { k.px += ((sx / sw + .5) / 64 - k.px) * .25; k.py += ((sy / sw + .5) / 36 - k.py) * .25; }
  return k;
}
function liveTrack() { // the first moving-picture source in use, for the "Video:" reaction sources
  for (const key of ['camera', 'screen']) if (streams[key]) return track(key, streams[key].v);
  for (const [id, m] of mediaRT) if (m.kind === 'video' && m.ready) return track(id, m.el);
  return null;
}
function modVal(src) {
  if (src === 'bass' || src === 'mid' || src === 'treb' || src === 'beat' || src === 'level') return audio[src];
  if (src.startsWith('ch')) return midi.env[+src.slice(2) - 1];
  const k = liveTrack(); if (!k) return 0;
  return src === 'motion' ? k.amt : src === 'objx' ? k.px : k.py;
}
const NOTRK = { trk: [.5, .5, .2, 0], trkMode: 0, trkCol: [0, 0, 0] };
function effects(s, t) {
  const f = Object.assign({}, s.fx); let op = s.opacity, bri = s.bri;
  for (const m of s.mods) {
    if (m.src === 'none') continue; const v = modVal(m.src) * m.amt;
    if (m.target === 'zoom') f.zoom *= 1 + v; else if (m.target === 'rot') f.rot += v * 90;
    else if (m.target === 'bri') bri *= 1 + v * 1.5; else if (m.target === 'op') op *= Math.min(1, 1 - m.amt + v);
    else f[m.target] = Math.min(1, f[m.target] + v);
  }
  const rot = (f.rot + f.spin * T * 40) * Math.PI / 180, hue = (f.hue + f.hueSpin * T * .2) % 1;
  const on = f.kal > 1 || f.mirror > 0 || f.pix > 0 || f.zoom !== 1 || rot !== 0 || f.wave > 0;
  const e = { op, bri, asp: surfAspect(s), time: T, masp: t.masp || 1, fa: [f.kal, f.mirror, f.pix, Math.max(.05, f.zoom)], fb: [rot, f.wave, f.split, hue], fc: [f.invert, f.edge, on ? 1 : 0, 0], grid: [s.grid.cols, s.grid.rows, s.grid.gap, s.grid.mode], ...NOTRK };
  if (s.follow.mode !== 'none' && t.trackEl) {
    const k = track(t.trackKey, t.trackEl); e.trk = [k.px, k.py, s.follow.size, s.follow.amt];
    e.trkMode = { spot: 1, glow: 2, zoom: 3, ring: 4 }[s.follow.mode]; e.trkCol = hex(s.follow.color);
  }
  return e;
}
const plain = s => ({ op: s.opacity, bri: s.bri, asp: 1, time: 0, masp: 1, fa: [0, 0, 0, 1], fb: [0, 0, 0, 0], fc: [0, 0, 0, 0], grid: [s.grid.cols, s.grid.rows, s.grid.gap, 0], ...NOTRK });
const outC = document.createElement('canvas');
function drawOutlines(list) {
  const W = state.out.w, H = state.out.h, x = outC.getContext('2d'), k = H / 1080;
  if (outC.width !== W || outC.height !== H) { outC.width = W; outC.height = H; }
  x.clearRect(0, 0, W, H); x.lineJoin = x.lineCap = 'round';
  for (const s of list) {
    const L = s.line, d = L.react === 'none' ? 0 : modVal(L.react) * L.amt, w = L.width * k * (1 + d * 1.5);
    let len = 0; const P = s.pts.map(p => [p[0] * W, p[1] * H]);
    P.forEach((p, i) => { const q = P[i + 1] || (L.closed ? P[0] : null); if (q) len += Math.hypot(p[0] - q[0], p[1] - q[1]); });
    const ph = T * L.speed; let col = L.color;
    if (L.style === 'rainbow') col = `hsl(${(ph * 60) % 360} 100% 60%)`;
    x.setLineDash([]); x.lineDashOffset = 0;
    if (L.style === 'dash') x.setLineDash([w * 4, w * 3]);
    else if (L.style === 'chase') { x.setLineDash([w * 7, w * 7]); x.lineDashOffset = -ph * 220 * k; }
    else if (L.style === 'draw') { const f = (ph * .25) % 1; x.setLineDash([len * Math.min(1, f * 1.4), len * 2]); }
    x.globalAlpha = s.opacity * (L.react === 'none' ? 1 : Math.min(1, 1 - L.amt + d + .15));
    x.beginPath(); P.forEach((p, i) => x[i ? 'lineTo' : 'moveTo'](p[0], p[1])); if (L.closed) x.closePath();
    x.shadowColor = col; x.shadowBlur = L.glow * 50 * k * (1 + d); x.strokeStyle = col; x.lineWidth = w; x.stroke();
    if (L.style === 'pulse') { x.globalAlpha *= .5 + .5 * Math.sin(ph * 4); x.strokeStyle = x.shadowColor = L.color2; x.stroke(); }
    x.shadowBlur = 0; x.globalAlpha *= .7; x.strokeStyle = '#fff'; x.lineWidth = Math.max(1, w * .3); x.stroke();
  }
  x.globalAlpha = 1; R.overlay(outC, state.master);
}
function maskFor(s) {
  if (!s.mask) return null;
  const key = s.mask.join() + '|' + s.feather; let m = maskRT.get(s.id);
  if (!m) { m = { canvas: document.createElement('canvas') }; m.canvas.width = m.canvas.height = 512; maskRT.set(s.id, m); }
  if (m.key !== key) {
    const x = m.canvas.getContext('2d'); x.filter = 'none'; x.fillStyle = '#000'; x.fillRect(0, 0, 512, 512);
    if (s.feather > 0) x.filter = `blur(${s.feather * 60}px)`;
    x.fillStyle = '#fff'; x.beginPath(); s.mask.forEach((p, i) => x[i ? 'lineTo' : 'moveTo'](p[0] * 512, p[1] * 512)); x.closePath(); x.fill();
    m.key = key;
  }
  return m;
}
let lastT = performance.now();
function frame(now) {
  requestAnimationFrame(frame);
  const dt = Math.min(.1, (now - lastT) / 1000); lastT = now;
  frameNo++; T += dt; audio.update(dt, state.bpm); midi.update(dt); R.setSpec(audio.spec);
  if (!OUTPUT) { stepFade(now); stepCues(now); }
  if (PLUGIN && !OUTPUT && now - lastPushAt > 100) { lastPushAt = now; const j = JSON.stringify(state); if (j !== lastPushed) { lastPushed = j; tell('lfState', j); } }
  R.begin(state.out.w, state.out.h);
  const lines = [];
  for (const s of state.surfaces) {
    if (!s.visible || s.opacity <= .001) continue;
    if (s.kind === 'outline') { lines.push(s); continue; }
    const t = state.test ? { tex: R.testTex(), fit: NOFIT } : sourceTex(s, dt);
    if (t) { const e = state.test ? plain(s) : effects(s, t); if (s.kind === 'model') { e.m3 = m3(s); if (!state.test) e.x3 = fx3(s); } R.drawSurface(s, t.tex, t.fit, state.master, s.kind === 'model' ? null : maskFor(s), e); }
  }
  if (lines.length) drawOutlines(lines);
  mirror(); if (!OUTPUT) drawOverlay();
  if (OUTPUT) return;
  const lk = $('link'), bt = $('beat'), lv = $('lvl'); if (lk) lk.hidden = !audio.linked;
  if (bt) bt.style.opacity = .25 + audio.beat * .75; if (lv) lv.style.width = Math.round(audio.level * 100) + '%';
}

// ---------- output window ----------
async function openOutput() {
  if (PLUGIN) { tell('lfOutput', { toggle: true }); return; } // the plugin opens its own window on the projector
  if (outWin && !outWin.closed) { outWin.focus(); return; }
  outWin = window.open('output.html', 'lightfold-output', 'popup,width=960,height=540'); outCtx = null;
  if (!outWin) { toast('The browser blocked the output window. Allow pop-ups for this page.'); return; }
  try {
    if ('getScreenDetails' in window) {
      const sd = await window.getScreenDetails(), ext = sd.screens.find(s => !s.isPrimary);
      if (ext && outWin && !outWin.closed) { outWin.moveTo(ext.availLeft, ext.availTop); outWin.resizeTo(ext.availWidth, ext.availHeight); }
    }
  } catch (e) { }
}
function mirror() {
  if (!outWin || outWin.closed) return;
  try {
    const c = outWin.document.getElementById('c'); if (!c) return;
    if (c.width !== state.out.w || c.height !== state.out.h) { c.width = state.out.w; c.height = state.out.h; outCtx = null; }
    outCtx = outCtx || c.getContext('2d'); outCtx.drawImage(R.canvas, 0, 0);
  } catch (e) { }
}
function matchOutput() {
  if (PLUGIN) {
    if (!outSize) { toast('Open the output window first.'); return; }
    state.out.w = outSize.w; state.out.h = outSize.h; layoutStage(); renderTop(); save(); toast(`Output set to ${state.out.w} × ${state.out.h}`); return;
  }
  if (!outWin || outWin.closed) { toast('Open the output window on the projector first.'); return; }
  const d = outWin.devicePixelRatio || 1; state.out.w = Math.round(outWin.innerWidth * d); state.out.h = Math.round(outWin.innerHeight * d);
  layoutStage(); renderTop(); save(); toast(`Output set to ${state.out.w} × ${state.out.h}`);
}

// ---------- scenes and cues ----------
function snapshot() { const surf = {}; for (const s of state.surfaces) surf[s.id] = { visible: s.visible, opacity: s.opacity, fx3: s.fx3 && clone(s.fx3), src: clone(s.src), fx: clone(s.fx), mods: clone(s.mods), follow: clone(s.follow), grid: clone(s.grid), line: s.line && clone(s.line) }; return surf; }
const lookOf = (s, t) => { s.src = clone(t.src); if (t.fx3 && s.kind === 'model') s.fx3 = clone(t.fx3); if (t.fx) { s.fx = clone(t.fx); s.mods = clone(t.mods); s.follow = clone(t.follow); } if (t.grid) s.grid = clone(t.grid); if (t.line && s.kind === 'outline') s.line = clone(t.line); norm(s); };
function applyScene(sc, sec) {
  const items = [];
  for (const s of state.surfaces) {
    const t = sc.surf[s.id]; if (!t) continue;
    items.push({ s, t, op0: s.visible ? s.opacity : 0, op1: t.visible ? t.opacity : 0, swap: JSON.stringify([s.src, s.fx, s.line]) !== JSON.stringify([t.src, t.fx || s.fx, t.line || s.line]), done: false });
  }
  state.cur = sc.id;
  const finish = () => { for (const it of items) { lookOf(it.s, it.t); it.s.visible = it.t.visible; it.s.opacity = it.t.opacity; } fade = null; renderAll(); save(); };
  if (!(sec > 0)) return finish();
  for (const it of items) { it.s.visible = true; it.s.opacity = it.op0; }
  fade = { t0: performance.now(), dur: sec * 1000, items, finish }; renderLeft();
}
function stepFade(now) {
  if (!fade) return; const k = Math.min(1, (now - fade.t0) / fade.dur);
  for (const it of fade.items) {
    if (!it.swap) it.s.opacity = it.op0 + (it.op1 - it.op0) * k;
    else if (k < .5) it.s.opacity = it.op0 * (1 - 2 * k);
    else { if (!it.done) { lookOf(it.s, it.t); it.done = true; } it.s.opacity = it.op1 * (2 * k - 1); }
  }
  if (k >= 1) fade.finish();
}
function cueGo(i) {
  const c = state.cues[i]; if (!c) return;
  const sc = state.scenes.find(x => x.id === c.sceneId); if (sc) applyScene(sc, c.fade);
  cue = { i, t0: performance.now(), b0: audio.beats }; renderLeft();
}
function stepCues(now) {
  if (!cue || !cuePlaying) return; const c = state.cues[cue.i]; if (!c) { cuePlaying = false; return; }
  const done = c.beats > 0 ? audio.beats - cue.b0 >= c.beats : now - cue.t0 >= c.dur * 1000;
  if (!done) return;
  let n = cue.i + 1;
  if (n >= state.cues.length) { if (state.loop) n = 0; else { cuePlaying = false; renderLeft(); return; } }
  cueGo(n);
}

// ---------- MIDI ----------
const same = (a, b) => JSON.stringify(a) === JSON.stringify(b);
const P_RANGE = { speed: [0, 4], react: [0, 1], scale: [.25, 4] };
function onMidi(m) {
  if (learn) {
    state.midi = state.midi.filter(x => !same(x.target, learn) && !(x.type === m.type && x.ch === m.ch && x.num === m.num));
    state.midi.push({ type: m.type, ch: m.ch, num: m.num, target: learn }); learn = null; renderAll(); save(); toast('MIDI control linked'); return;
  }
  for (const x of state.midi) {
    if (x.type !== m.type || x.ch !== m.ch || x.num !== m.num) continue;
    const t = x.target, s = t.id && state.surfaces.find(q => q.id === t.id);
    if (t.k === 'master') state.master = m.val;
    else if (t.k === 'op' && s) s.opacity = m.val;
    else if (t.k === 'p' && s) { const [a, b] = P_RANGE[t.key]; s.src.p[t.key] = a + (b - a) * m.val; }
    else if (t.k === 'scene') { const sc = state.scenes.find(q => q.id === t.id); if (sc && m.val > 0) applyScene(sc, state.fade); }
    else if (t.k === 'next') { if (m.val > 0) cueGo(cue ? (cue.i + 1) % Math.max(1, state.cues.length) : 0); }
    clearTimeout(onMidi.t); onMidi.t = setTimeout(() => { renderRight(); renderTop(); save(); }, 150);
  }
}
function targetName(t) {
  const s = t.id && state.surfaces.find(q => q.id === t.id);
  if (t.k === 'master') return 'Master brightness'; if (t.k === 'next') return 'Next cue';
  if (t.k === 'scene') { const sc = state.scenes.find(q => q.id === t.id); return 'Scene: ' + (sc ? sc.name : 'deleted'); }
  if (!s) return 'deleted surface';
  return s.name + ': ' + (t.k === 'op' ? 'opacity' : t.key);
}
function learnBtn(target) {
  if (!midi.on) return null;
  const linked = state.midi.some(x => same(x.target, target)), active = learn && same(learn, target);
  return h('button', { class: 'mini' + (active ? ' hot' : linked ? ' on' : ''), title: 'Link a MIDI knob or key', onclick: () => { learn = active ? null : target; renderAll(); if (learn) toast('Move a knob or press a key on your MIDI controller'); } }, 'M');
}

const CHANS = Array.from({ length: 16 }, (_, i) => ['ch' + (i + 1), 'MIDI channel ' + (i + 1) + (i === 9 ? ' (drums)' : '')]);
const MOD_SRC = [['none', 'Nothing'], ['bass', 'Audio: bass'], ['mid', 'Audio: mids'], ['treb', 'Audio: highs'], ['beat', 'Audio: beat'], ['level', 'Audio: loudness'],
  ['motion', 'Video: amount of movement'], ['objx', 'Video: object left to right'], ['objy', 'Video: object top to bottom'], ...CHANS];
const MOD_TGT = [['zoom', 'Zoom'], ['rot', 'Rotate'], ['wave', 'Wave'], ['split', 'Glitch split'], ['hue', 'Colour shift'], ['pix', 'Pixelate'], ['edge', 'Edge glow'], ['invert', 'Invert'], ['bri', 'Brightness'], ['op', 'Opacity (gate)']];

// ---------- UI helpers ----------
function slider(label, obj, key, min, max, step, opt = {}) {
  const fmt = v => Math.abs(max) >= 100 ? String(Math.round(v)) : (+v).toFixed(2);
  const val = h('span', { class: 'val' }, fmt(obj[key]));
  return h('label', { class: 'row' }, h('span', { class: 'lab' }, label),
    h('input', { type: 'range', min, max, step, value: obj[key], oninput: e => { obj[key] = +e.target.value; val.textContent = fmt(obj[key]); opt.on && opt.on(); save(); } }),
    val, opt.midi ? learnBtn(opt.midi) : null);
}
function select(label, value, options, on) {
  return h('label', { class: 'row' }, h('span', { class: 'lab' }, label),
    h('select', { onchange: e => on(e.target.value) }, options.map(o => { const [v, n] = Array.isArray(o) ? o : [o, o]; return h('option', { value: v, selected: String(v) === String(value) }, n); })));
}
const btn = (label, onclick, cls = '') => h('button', { class: cls, onclick }, label);
const num = (value, on, attrs = {}) => h('input', { type: 'number', value, class: 'num', ...attrs, onchange: e => on(+e.target.value || 0) });

// ---------- presets ----------
// Shows and looks are described in presets.js; these turn a description into real surfaces.
const PRESET_KEY = 'lightfold.presets.v1';
const box4 = b => [[b[0], b[1]], [b[2], b[1]], [b[0], b[3]], [b[2], b[3]]];
function dress(s, d) { // put a look (source, effects, reactions...) on a surface
  if (d.src) {
    const { speed, react, scale, c1, c2, drive, vx, vy, vd, ...rest } = d.src, v = d.src.visual && visById[d.src.visual];
    Object.assign(s.src, rest); if (d.src.visual) s.src.type = 'visual';
    const given = Object.fromEntries(Object.entries({ speed, react, scale, c1, c2, drive, vx, vy, vd }).filter(([, x]) => x !== undefined));
    s.src.p = Object.assign({}, s.src.p, d.src.visual ? { speed: 1, react: .5, scale: 1, drive: 'audio', c1: v.c1, c2: v.c2 } : {}, given);
  }
  if (d.fx) s.fx = Object.assign(defFx(), d.fx);
  if (d.fx3 && s.kind === 'model') s.fx3 = Object.assign(defFx3(), d.fx3);
  if (d.mods) s.mods = [0, 1].map(i => Object.assign(defMod(), d.mods[i]));
  for (const k of ['grid', 'edge', 'follow', 'line']) if (d[k] && s[k]) Object.assign(s[k], d[k]);
  for (const k of ['blend', 'opacity']) if (d[k] !== undefined) s[k] = d[k];
}
function buildSurface(d) {
  if (d.model) { // a 3D object: { type, lib, dims, yaw, pitch, size, at: [x, y] in the output }
    const o = d.model, s = newModel(o.type || 'box', null, d.name); s.name = d.name || s.name; if (o.lib) s.model.lib = o.lib; if (o.dims) s.model.dims = o.dims;
    s.model.view = { yaw: o.yaw ?? .65, pitch: o.pitch ?? .45, size: o.size ?? 1 }; const at = o.at || [.5, .5]; s.model.aff = [1, 0, at[0] - .5, 0, 1, at[1] - .5];
    dress(s, d); m3(s); return norm(s);
  }
  const s = newSurface(d.kind || 'quad'); s.name = d.name || s.name;
  if (d.pts) s.pts = clone(d.pts); else if (d.box) s.pts = box4(d.box);
  if (d.bend) { resampleGrid(s, 4, 2); s.pts = s.pts.map((q, i) => [q[0], q[1] - Math.sin(Math.PI * (i % 5) / 4) * d.bend]); } // bow it like a curved screen
  dress(s, d); return norm(s);
}
// A linked-face box in a show: { cube: { at: [x, y], r: size, faces: [top, left, right] } } becomes its three faces.
function buildCube(d) {
  const o = d.cube, f = newBox(), a = state.out.h / state.out.w, r = o.r || .3, dx = r * .866 * a, [cx, cy] = o.at || [.5, .5];
  const T = [cx, cy - r], B = [cx, cy + r], C = [cx, cy], TL = [cx - dx, cy - r / 2], TR = [cx + dx, cy - r / 2], BL = [cx - dx, cy + r / 2], BR = [cx + dx, cy + r / 2];
  [[T, TR, TL, C], [TL, C, BL, B], [C, TR, B, BR]].forEach((pts, i) => { f[i].pts = pts.map(p => [p[0], p[1]]); f[i].name = (d.name || 'Box') + ' ' + ['top', 'left', 'right'][i]; dress(f[i], { fx: {}, mods: [], ...(o.faces[i] || o.faces[0]) }); norm(f[i]); });
  return f;
}
function buildShow(def) {
  const surfaces = def.surfaces.flatMap(d => d.cube ? buildCube(d) : [buildSurface(d)]);
  const scenes = (def.scenes || []).map(sc => {
    const surf = {};
    surfaces.forEach((x, i) => { const c = clone(x); dress(c, { fx: {}, mods: [], ...(sc.looks[i] || {}) }); surf[x.id] = { visible: c.visible, opacity: c.opacity, src: c.src, fx: c.fx, mods: c.mods, follow: c.follow, grid: c.grid, line: c.line }; });
    return { id: uid(), name: sc.name, surf };
  });
  const cues = (def.cues || []).map(c => ({ id: uid(), sceneId: scenes[c.scene].id, dur: c.dur || 8, beats: c.beats || 0, fade: c.fade === undefined ? 1 : c.fade }));
  return { surfaces, scenes, cues, bpm: def.bpm || 0 };
}
async function loadShow(pr) {
  if (state.surfaces.length && !await ask(`Load "${pr.name}"? It replaces the surfaces, scenes and cues you have now.`)) return;
  state.surfaces.forEach(x => R.drop(x.id)); cuePlaying = false; cue = null; fade = null;
  Object.assign(state, pr.state ? clone(pr.state) : buildShow(pr)); state.surfaces.forEach(norm);
  state.cur = null; state.test = false; sel = null; selPt = null; closePresets(); layoutStage(); renderAll(); save();
  if (state.surfaces.some(x => x.src.type === 'camera') && !streams.camera) startStream('camera');
  if (pr.play && state.cues.length) { cuePlaying = true; cueGo(0); }
  toast(pr.name + ' loaded' + (state.bpm && !audio.on ? `. It is ticking at ${state.bpm} BPM until you turn on audio.` : ''));
}
function loadLook(l) {
  const s = selS(); if (!s || s.kind === 'outline') { toast('Select a surface first. A look changes what that surface shows.'); return; }
  if (l.needs3D && s.kind !== 'model') { toast('This look is for 3D objects. Add one with + 3D object or Models, then select it.'); return; }
  const d = { fx: {}, mods: [], ...l }; if (l.keepSource) delete d.src;
  dress(s, d); closePresets(); renderAll(); save(); toast(l.name + ' is on ' + s.name);
}
const myPresets = () => { try { return JSON.parse(localStorage.getItem(PRESET_KEY)) || []; } catch (e) { return []; } };
function saveMyPresets(list) { try { localStorage.setItem(PRESET_KEY, JSON.stringify(list)); return true; } catch (e) { toast('This preset could not be saved here.'); return false; } }
function swatch(pr) { // two colours that hint at what the preset looks like
  const d = pr.state ? pr.state.surfaces[0] : pr.surfaces ? pr.surfaces[0] : pr, src = d && d.src || {}, pp = src.p || src, v = visById[src.visual];
  const a = pp.c1 || (v && v.c1) || (d && d.line && d.line.color) || '#5fd4ff', b = pp.c2 || (v && v.c2) || '#12151d';
  return `linear-gradient(135deg, ${a}, ${b})`;
}
let presetTab = 'shows';
function closePresets() { const el = $('presets'); if (el) el.remove(); }
function openPresets() {
  closePresets();
  const tab = (id, label) => h('button', { class: presetTab === id ? 'on' : '', onclick: () => { presetTab = id; openPresets(); } }, label);
  const card = (pr, onclick, extra) => h('div', { class: 'card' }, h('div', { class: 'sw', style: 'background:' + swatch(pr) }),
    h('div', { class: 'ctext' }, h('b', {}, pr.name), h('p', {}, pr.about || ''), pr.tags ? h('div', { class: 'tags' }, pr.tags.map(t => h('span', {}, t))) : null),
    h('div', { class: 'cbtn' }, h('button', { class: 'primary', onclick }, presetTab === 'looks' ? 'Use' : 'Load'), extra));
  let body;
  if (presetTab === 'shows') body = [h('p', { class: 'hint' }, 'Ready-made setups that show what Lightfold can do. Loading one replaces your current surfaces, then you drag its corners onto your own objects.'), h('div', { class: 'cards' }, SHOWS.map(pr => card(pr, () => loadShow(pr))))];
  else if (presetTab === 'looks') { const s = selS(), ok = s && s.kind !== 'outline'; body = [h('p', { class: 'hint' }, ok ? `These change what "${s.name}" shows: its picture, effects and reactions. Its position and shape stay as they are.` : 'Select a surface first. A look changes what that surface shows, not where it sits.'), h('div', { class: 'cards' + (ok ? '' : ' off') }, LOOKS.map(l => card(l, () => loadLook(l))))]; }
  else {
    const mine = myPresets(), name = h('input', { placeholder: 'Name for this setup', value: '' });
    const keep = () => { const n = name.value.trim(); if (!n) { toast('Give it a name first.'); return; } const { surfaces, scenes, cues, bpm, fade, loop } = state; if (saveMyPresets([...mine, { id: uid(), name: n, about: 'Saved ' + new Date().toLocaleDateString(), state: clone({ surfaces, scenes, cues, bpm, fade, loop }) }])) openPresets(); };
    body = [h('p', { class: 'hint' }, 'Keep the setup you have now as your own preset. Videos and pictures stay on this device, so a preset that uses them only works here.'),
      h('div', { class: 'row' }, name, h('button', { class: 'primary', onclick: keep }, 'Save current setup')),
      mine.length ? h('div', { class: 'cards' }, mine.map(pr => card(pr, () => loadShow(pr), h('button', { class: 'danger', onclick: async () => { if (await ask('Delete your preset "' + pr.name + '"?')) { saveMyPresets(myPresets().filter(x => x.id !== pr.id)); openPresets(); } } }, 'Delete')))) : h('p', { class: 'hint' }, 'Nothing saved yet.')];
  }
  document.body.append(h('div', { id: 'presets', class: 'sheet', onclick: e => { if (e.target.id === 'presets') closePresets(); } },
    h('div', {}, h('div', { class: 'shead' }, h('b', {}, 'Presets'), h('div', { class: 'tabs' }, tab('shows', 'Shows'), tab('looks', 'Looks'), tab('mine', 'Yours')), h('button', { onclick: closePresets, title: 'Close' }, '✕')), body)));
}

// ---------- EQ: shapes what the visuals react to, with the live frequencies behind the curve ----------
const EQ_KEY = 'lightfold.eq.v1';
const EQ_SETS = [['Flat', [0, 0, 0, 0, 0, 0, 0, 0]], ['Bass boost', [9, 7, 2, 0, 0, 0, 0, 0]], ['Kick focus', [11, 5, -4, -6, -6, -7, -8, -8]], ['Vocal', [-7, -4, 2, 6, 6, 2, -2, -4]],
  ['Treble sparkle', [-2, -2, 0, 0, 2, 5, 8, 10]], ['Smile', [8, 4, 0, -4, -4, 0, 4, 8]], ['Mids only', [-10, -5, 3, 6, 6, 3, -5, -10]], ['Less bass', [-11, -8, -2, 0, 0, 0, 0, 0]], ['Quiet room', [4, 4, 4, 5, 6, 7, 8, 8]]];
let eqState = { gains: [0, 0, 0, 0, 0, 0, 0, 0], mine: [] };
try { const e = JSON.parse(localStorage.getItem(EQ_KEY)); if (e && e.gains && e.gains.length === 8) eqState = { gains: e.gains, mine: e.mine || [] }; } catch (e) { }
audio.setEQ(eqState.gains);
const eqKeep = () => { audio.setEQ(eqState.gains); try { localStorage.setItem(EQ_KEY, JSON.stringify(eqState)); } catch (e) { } };
function openEQ() {
  closePresets();
  const cv = h('canvas', { class: 'eqv' }), LO = 40, HI = 16000, X = f => Math.log(f / LO) / Math.log(HI / LO), same = g => g.every((v, i) => v === eqState.gains[i]);
  const Y = (db, H) => (.5 - db / 30) * (H - 18);
  const draw = () => {
    if (!cv.isConnected) return; requestAnimationFrame(draw);
    const d = window.devicePixelRatio || 1, r = cv.getBoundingClientRect(), W = cv.width = Math.round(r.width * d), H = cv.height = Math.round(r.height * d), x = cv.getContext('2d'), P = H - 18 * d;
    x.fillStyle = '#05070c'; x.fillRect(0, 0, W, P);
    for (let i = 0; i < 64; i++) { // the music, right now, each bar at its own pitch
      const a = Math.max(0, X(audio.barHz(i))), b = Math.min(1, X(audio.barHz(i + 1))), v = audio.spec[i] / 255; if (b <= 0 || a >= 1) continue;
      x.fillStyle = `hsla(${200 + i * 2},85%,60%,.6)`; x.fillRect(a * W + 1, P - v * P, Math.max(1, (b - a) * W - 2), v * P);
    }
    x.strokeStyle = '#ffffff40'; x.setLineDash([4 * d, 4 * d]); x.beginPath(); x.moveTo(0, Y(0, H / d) * d); x.lineTo(W, Y(0, H / d) * d); x.stroke(); x.setLineDash([]);
    x.strokeStyle = '#ffd23f'; x.lineWidth = 2.5 * d; x.beginPath();
    for (let k = 0; k <= 60; k++) { const f = LO * Math.pow(HI / LO, k / 60), px = k / 60 * W, py = Y(eqCurve(eqState.gains, f), H / d) * d; k ? x.lineTo(px, py) : x.moveTo(px, py); } x.stroke();
    x.font = 10 * d + 'px sans-serif'; x.textAlign = 'center';
    EQ_FREQS.forEach((f, k) => { const px = X(f) * W, py = Y(eqState.gains[k], H / d) * d; x.fillStyle = '#ffd23f'; x.strokeStyle = '#000'; x.lineWidth = 1.5 * d; x.beginPath(); x.arc(px, py, 9 * d, 0, 7); x.fill(); x.stroke();
      x.fillStyle = '#9aa3b5'; x.fillText(f >= 1000 ? f / 1000 + 'k' : f, px, H - 5 * d); });
  };
  let band = -1;
  const drag = e => { const r = cv.getBoundingClientRect(), db = (.5 - (e.clientY - r.top) / (r.height - 18)) * 30; eqState.gains[band] = Math.max(-12, Math.min(12, Math.round(db * 2) / 2)); eqKeep(); };
  cv.addEventListener('pointerdown', e => { const r = cv.getBoundingClientRect(), px = (e.clientX - r.left) / r.width; let bd = 9; EQ_FREQS.forEach((f, k) => { const dd = Math.abs(X(f) - px); if (dd < bd) { bd = dd; band = k; } }); try { cv.setPointerCapture(e.pointerId); } catch (er) { } drag(e); });
  cv.addEventListener('pointermove', e => { if (band >= 0 && (e.buttons || e.pointerType === 'touch')) drag(e); });
  const up = () => { if (band >= 0) { band = -1; openEQ(); } }; cv.addEventListener('pointerup', up); cv.addEventListener('pointercancel', up);
  const use = g => { eqState.gains = [...g]; eqKeep(); openEQ(); };
  const custom = !EQ_SETS.some(p => same(p[1])) && !eqState.mine.some(p => same(p.gains));
  document.body.append(h('div', { id: 'presets', class: 'sheet', onclick: e => { if (e.target.id === 'presets') closePresets(); } },
    h('div', {}, h('div', { class: 'shead' }, h('b', {}, 'Sound EQ'), h('div', { class: 'tabs' }), h('button', { onclick: closePresets, title: 'Close' }, '✕')),
      h('p', { class: 'hint' }, HOST ? 'Inside Lightshow the sound comes from Lightshow, already shaped by its own Sound EQ (hold the screen there). This EQ is for Lightfold on its own.'
        : 'Shapes what the visuals react to, not the sound you hear. Drag the dots up for more reaction to that part of the sound, down for less. The bars are the music right now' + (audio.on ? '.' : ' (turn on Listen to audio or play a music file to see them move).')),
      cv,
      h('h3', {}, 'Sound presets'),
      h('div', { class: 'btns' }, EQ_SETS.map(p => btn(p[0], () => use(p[1]), same(p[1]) ? 'on' : ''))),
      h('h3', {}, 'Yours'),
      h('div', { class: 'btns' }, eqState.mine.map(p => [btn(p.name, () => use(p.gains), same(p.gains) ? 'on' : ''), btn('✕', () => { eqState.mine = eqState.mine.filter(q => q !== p); eqKeep(); openEQ(); }, 'mini')]),
        custom ? btn('Save this EQ as mine', () => { eqState.mine.push({ name: 'My EQ ' + (eqState.mine.length + 1), gains: [...eqState.gains] }); eqKeep(); openEQ(); }, 'primary') : null,
        !eqState.mine.length && !custom ? h('span', { class: 'hint' }, 'Drag the dots to make your own, then save it here.') : null))));
  requestAnimationFrame(draw);
}

// ---------- top bar ----------
async function renderTop() {
  const devs = audio.mode === 'in' ? await audio.devices() : [];
  const top = $('top'); fill(top,
    h('div', { class: 'brand' }, 'Lightfold'),
    h('div', { class: 'grp' }, btn('Presets', openPresets)),
    h('div', { class: 'grp' }, ...(HOST ? [btn('← Lightshow', () => hostSay('back'), 'primary')] : [btn(PLUGIN && outOpen ? 'Close output window' : 'Open output window', openOutput, 'primary'), btn('Match projector', matchOutput)]),
      num(state.out.w, v => { state.out.w = Math.max(16, v); layoutStage(); save(); }, { title: 'Output width' }), '×',
      num(state.out.h, v => { state.out.h = Math.max(16, v); layoutStage(); save(); }, { title: 'Output height' })),
    h('div', { class: 'grp' }, btn('Test grid', () => { state.test = !state.test; renderTop(); save(); }, state.test ? 'on' : ''),
      h('label', { class: 'row tight' }, 'Master', h('input', { type: 'range', min: 0, max: 1, step: .01, value: state.master, oninput: e => { state.master = +e.target.value; save(); } }), learnBtn({ k: 'master' }))),
    h('div', { class: 'grp' },
      btn(audio.mode === 'in' ? 'Listening' : 'Listen to audio', async () => { if (audio.mode === 'in') audio.stop(); else { audio.prime(); try { await audio.start(); } catch (e) { toast('No audio input: ' + e.message); } } renderTop(); }, audio.mode === 'in' ? 'on' : ''),
      btn(audio.mode === 'file' ? '■ ' + audio.name.slice(0, 18) : 'Play music file', () => { if (audio.mode === 'file') { audio.stop(); renderTop(); } else { audio.prime(); addFiles.target = null; $('musicFile').click(); } }, audio.mode === 'file' ? 'on' : ''),
      audio.mode === 'file' ? btn('⏯', () => audio.toggle(), 'mini') : null,
      btn('EQ', openEQ, eqState.gains.some(v => v) ? 'on' : ''),
      audio.mode === 'in' && devs.length > 1 ? h('select', { onchange: async e => { try { await audio.start(e.target.value); } catch (er) { toast(er.message); } } }, devs.map(d => h('option', { value: d.deviceId }, d.label || 'Input'))) : null,
      audio.on ? h('label', { class: 'row tight' }, 'Sens', h('input', { type: 'range', min: .3, max: 3, step: .05, value: audio.sens, oninput: e => { audio.sens = +e.target.value; } })) : h('label', { class: 'row tight', title: 'Used when audio is off. 0 turns it off.' }, 'BPM', num(state.bpm, v => { state.bpm = Math.max(0, v); save(); })),
      h('span', { class: 'meter' }, h('i', { id: 'lvl' })), h('span', { id: 'beat', class: 'beat' }), h('span', { id: 'link', class: 'linkon', hidden: true }, 'Link')),
    h('div', { class: 'grp' },
      midi.supported ? btn(midi.on ? 'MIDI on' : 'Turn on MIDI', async () => { if (!midi.on) { try { await midi.start(); toast(midi.names.length ? 'MIDI: ' + midi.names.join(', ') : midi.native ? 'MIDI is on.' : 'MIDI is on. No controller found yet.'); } catch (e) { toast('MIDI was not allowed'); } } renderAll(); }, midi.on ? 'on' : '') : null,
      PLUGIN ? null : Object.assign(btn(recLabel(), toggleRecord, rec ? 'rec' : ''), { id: 'recBtn', title: 'Record the output as a video file' }),
      btn('Export', exportProject), btn('Import', () => $('importFile').click()),
      btn('New', async () => { if (await ask('Start a new empty project? The current one will be cleared.')) { state.surfaces.forEach(s => R.drop(s.id)); state = blank(); sel = null; layoutStage(); renderAll(); save(); } })));
}
// Record what the output shows (with the sound Lightfold hears) into a video file.
let rec = null;
function recType() {
  if (!window.MediaRecorder || !view.captureStream) return null;
  for (const t of ['video/mp4;codecs=avc1.640028,mp4a.40.2', 'video/mp4;codecs=avc1.42E01E,mp4a.40.2', 'video/mp4;codecs=avc1.42E01E', 'video/webm;codecs=vp9,opus', 'video/webm;codecs=vp8,opus', 'video/webm', 'video/mp4'])
    if (MediaRecorder.isTypeSupported(t)) return t;
  return '';
}
function recLabel() { if (!rec) return '● Record'; const t = Math.floor((performance.now() - rec.at) / 1000); return '■ ' + Math.floor(t / 60) + ':' + String(t % 60).padStart(2, '0'); }
function toggleRecord() {
  if (rec) { try { rec.mr.stop(); } catch (e) { } return; }
  const type = recType(); if (type === null) { toast('Recording is not available in this browser.'); return; }
  let mr, sound = false;
  try {
    const st = view.captureStream(30);
    try { audio.tap().getAudioTracks().forEach(t => { st.addTrack(t); sound = true; }); } catch (e) { }
    const bits = Math.max(4e6, Math.min(40e6, state.out.w * state.out.h * 6));
    mr = new MediaRecorder(st, Object.assign({ videoBitsPerSecond: bits, audioBitsPerSecond: 192000 }, type ? { mimeType: type } : {}));
  } catch (e) { audio.untap(); toast('Recording could not start: ' + e.message); return; }
  const r = rec = { mr, chunks: [], at: performance.now(), size: 0 };
  mr.ondataavailable = e => { if (e.data && e.data.size) { r.chunks.push(e.data); r.size += e.data.size; } };
  mr.onerror = e => { toast('Recording stopped: ' + ((e.error && e.error.message) || 'error')); };
  mr.onstop = () => {
    clearInterval(r.tick); audio.untap(); mr.stream.getVideoTracks().forEach(t => t.stop()); rec = null; renderTop();
    if (!r.size) { toast('Nothing was recorded.'); return; }
    const mt = (mr.mimeType || type || 'video/webm').split(';')[0], ext = mt.includes('mp4') ? 'mp4' : 'webm';
    const d = new Date(), p2 = n => String(n).padStart(2, '0');
    const name = 'lightfold-' + d.getFullYear() + p2(d.getMonth() + 1) + p2(d.getDate()) + '-' + p2(d.getHours()) + p2(d.getMinutes()) + p2(d.getSeconds()) + '.' + ext;
    const url = URL.createObjectURL(new Blob(r.chunks, { type: mt }));
    h('a', { href: url, download: name }).click(); setTimeout(() => URL.revokeObjectURL(url), 60000);
    toast('Saved ' + name + ' (' + (r.size / 1048576).toFixed(1) + ' MB) to your downloads.');
  };
  mr.start(1000);
  r.tick = setInterval(() => { const b = $('recBtn'); if (b) b.textContent = recLabel(); }, 500);
  toast(sound && audio.on ? 'Recording the output with sound. Tap the timer to stop.' : 'Recording the output. No sound is playing in Lightfold, so the video will be silent unless you start some.');
  renderTop();
}
window.addEventListener('beforeunload', () => { if (rec) try { rec.mr.stop(); } catch (e) { } });
function exportProject() {
  const a = h('a', { href: URL.createObjectURL(new Blob([JSON.stringify(state, null, 1)], { type: 'application/json' })), download: 'lightfold-project.json' });
  a.click(); toast('Project exported. Videos and images stay in this browser and are not inside the file.');
}
async function importProject(file) {
  try {
    const s = JSON.parse(await file.text()); if (!s || !Array.isArray(s.surfaces)) throw new Error('not a Lightfold project');
    state.surfaces.forEach(x => R.drop(x.id)); state = Object.assign(blank(), s); state.surfaces.forEach(norm); sel = null; layoutStage(); renderAll(); save(); restoreMedia();
  } catch (e) { toast('Could not open that file: ' + e.message); }
}

// ---------- left panel ----------
// Asks which 3D object to add.
function add3D() {
  const put = type => { close(); const s = newModel(type); state.surfaces.push(s); sel = s.id; selPt = null; renderAll(); save(); toast('Turn it to match the real thing, then drag its dots onto the same spots there'); };
  const box = h('div', { class: 'ask' }, h('div', { class: 'box' }, h('p', {}, 'Which 3D object?'),
    h('div', { class: 'btns' }, btn('Box', () => put('box')), btn('Cylinder', () => put('cyl')), btn('Sphere', () => put('sphere')), btn('Cancel', () => close()))));
  const close = () => box.remove(); document.body.appendChild(box);
}
function renderLeft() {
  const L = $('left'), list = [...state.surfaces].reverse();
  const move = (s, d) => { const i = state.surfaces.indexOf(s), j = i + d; if (j < 0 || j >= state.surfaces.length) return; state.surfaces.splice(i, 1); state.surfaces.splice(j, 0, s); renderLeft(); save(); };
  const add = kind => { const s = newSurface(kind); state.surfaces.push(s); sel = s.id; selPt = null; renderAll(); save(); };
  fill(L,
    h('h3', {}, 'Surfaces'),
    h('div', { class: 'btns' }, btn('+ Quad', () => add('quad')), btn('+ Triangle', () => add('tri')), btn('+ Circle', () => add('circle')), btn('+ Shape', () => add('free')), btn('+ Outline', () => add('outline')), btn('+ 3D object', add3D), btn('Models', openModels), btn('+ Box (3D)', () => { const f = newBox(); state.surfaces.push(...f); sel = f[0].id; selPt = null; renderAll(); save(); toast('Box added: drag its 7 corners onto the corners of the real box'); })),
    list.length ? list.map(s => h('div', { class: 'item' + (s.id === sel ? ' sel' : ''), onclick: () => { sel = s.id; selPt = null; renderAll(); } },
      h('input', { type: 'checkbox', checked: s.visible, title: 'Show or hide', onclick: e => e.stopPropagation(), onchange: e => { s.visible = e.target.checked; save(); } }),
      h('span', { class: 'grow' }, s.name),
      btn('▲', e => { e.stopPropagation(); move(s, 1); }, 'mini'), btn('▼', e => { e.stopPropagation(); move(s, -1); }, 'mini'))) : h('p', { class: 'hint' }, 'Add a surface, then drag its corners onto the real object.'),
    h('h3', {}, 'Scenes'),
    h('div', { class: 'btns' }, btn('Save scene', () => { state.scenes.push({ id: uid(), name: 'Scene ' + (state.scenes.length + 1), surf: snapshot() }); state.cur = state.scenes.at(-1).id; renderLeft(); save(); }),
      h('label', { class: 'row tight' }, 'Fade', num(state.fade, v => { state.fade = Math.max(0, v); save(); }, { step: .5 }), 's')),
    state.scenes.map(sc => h('div', { class: 'item' + (sc.id === state.cur ? ' sel' : '') },
      h('input', { class: 'grow name', value: sc.name, onchange: e => { sc.name = e.target.value; renderLeft(); save(); } }),
      btn('Go', () => applyScene(sc, state.fade), 'mini'), learnBtn({ k: 'scene', id: sc.id }),
      btn('⟳', () => { sc.surf = snapshot(); save(); toast(sc.name + ' updated to the current look'); }, 'mini'),
      btn('✕', () => { state.scenes = state.scenes.filter(x => x !== sc); state.cues = state.cues.filter(c => c.sceneId !== sc.id); renderLeft(); save(); }, 'mini'))),
    h('h3', {}, 'Cue list'),
    state.scenes.length ? [
      h('div', { class: 'btns' }, btn(cuePlaying ? 'Stop' : 'Play', () => { cuePlaying = !cuePlaying; if (cuePlaying) cueGo(0); else renderLeft(); }, cuePlaying ? 'on' : 'primary'),
        btn('Next', () => cueGo(cue ? (cue.i + 1) % Math.max(1, state.cues.length) : 0)), learnBtn({ k: 'next' }),
        h('label', { class: 'row tight' }, h('input', { type: 'checkbox', checked: state.loop, onchange: e => { state.loop = e.target.checked; save(); } }), 'Loop'),
        btn('+ Cue', () => { state.cues.push({ id: uid(), sceneId: state.scenes[0].id, dur: 8, beats: 0, fade: 1 }); renderLeft(); save(); })),
      state.cues.map((c, i) => h('div', { class: 'item cue' + (cue && cue.i === i ? ' sel' : '') },
        h('select', { onchange: e => { c.sceneId = e.target.value; save(); } }, state.scenes.map(sc => h('option', { value: sc.id, selected: sc.id === c.sceneId }, sc.name))),
        num(c.dur, v => { c.dur = Math.max(.1, v); save(); }, { title: 'Seconds to hold' }), 's',
        num(c.beats, v => { c.beats = Math.max(0, Math.round(v)); save(); }, { title: 'Or advance after this many beats (0 = use seconds)' }), '♪',
        num(c.fade, v => { c.fade = Math.max(0, v); save(); }, { title: 'Fade seconds', step: .5 }), 'f',
        btn('✕', () => { state.cues.splice(i, 1); renderLeft(); save(); }, 'mini')))
    ] : h('p', { class: 'hint' }, 'Save a scene first, then line scenes up here to run a show.'),
    state.midi.length ? [h('h3', {}, 'MIDI links'), state.midi.map(m => h('div', { class: 'item' }, h('span', { class: 'grow' }, `${m.type === 'cc' ? 'Knob' : 'Key'} ${m.num} → ${targetName(m.target)}`),
      btn('✕', () => { state.midi = state.midi.filter(x => x !== m); renderAll(); save(); }, 'mini')))] : null);
}

// ---------- right panel ----------
// The panel part for a 3D object: its shape, its starting view, and the pins that line it up.
function model3UI(s) {
  const M = s.model, r = m3(s), re = () => { m3(s); save(); }, n = r.pinned;
  const dim = (label, k) => h('label', { class: 'row tight' }, label, num(M.dims[k], v => { M.dims[k] = Math.max(.01, v); re(); renderRight(); }, { step: .1, min: .01 }));
  let where = '';
  if (r.where) { const c = r.where, d = Math.hypot(c[0], c[1], c[2]); where = 'Projector worked out: about ' + d.toFixed(1) + ' object-widths away, ' + (Math.abs(c[1]) < d * .15 ? 'level with it' : c[1] > 0 ? 'above it' : 'below it') + '.'; }
  return [h('h3', {}, '3D object'),
    h('p', { class: 'hint' }, n >= 6 ? (r.solved ? 'Lined up from ' + n + ' pinned dots. ' + where + ' Pin more dots, or nudge them, to tighten the fit.' : n + ' dots pinned, but they do not agree with each other yet. Check each orange dot sits on the right spot of the real thing.')
      : 'Step 1: turn and tilt it until you see the same sides the projector sees. Step 2: drag its dots onto the same spots on the real thing (orange = pinned). ' + n + ' of 6 pinned; from 6 on, Lightfold works out where the projector is and the fit becomes exact.'),
    M.type === 'file' || M.type === 'lib' ? null : h('div', { class: 'btns' }, dim('Wide', 0), dim('High', 1), dim('Deep', 2)),
    slider('Turn', M.view, 'yaw', -3.15, 3.15, .01, { on: re }), slider('Tilt', M.view, 'pitch', -1.57, 1.57, .01, { on: re }), slider('Start size', M.view, 'size', .2, 3, .01, { on: re }),
    h('div', { class: 'btns' },
      btn('Unpin this dot', () => { if (selPt == null || !M.pins[selPt]) return toast('Tap an orange dot first'); delete M.pins[selPt]; re(); renderRight(); }),
      btn('Unpin all', () => { M.pins = {}; re(); renderRight(); }),
      btn('Reset view', () => { M.pins = {}; M.aff = [1, 0, 0, 0, 1, 0]; M.view = { yaw: .65, pitch: .45, size: 1 }; re(); renderRight(); })),
    h('h3', {}, '3D light'),
    h('p', { class: 'hint' }, 'Light that follows the real shape of the object, on top of whatever it shows.'),
    slider('Moving lamp', s.fx3, 'light', 0, 1, .01), slider('Lamp speed', s.fx3, 'lightSpeed', 0, 2, .01),
    slider('Light sweep', s.fx3, 'sweep', 0, 2, .01),
    select('Sweep goes', s.fx3.sweepDir, [[0, 'Side to side'], [1, 'Bottom to top'], [2, 'Back to front'], [3, 'Around it']], v => { s.fx3.sweepDir = +v; save(); }),
    slider('Sweep speed', s.fx3, 'sweepSpeed', 0, 2, .01), slider('Sweep width', s.fx3, 'sweepWidth', .02, .6, .01),
    slider('Edge glow', s.fx3, 'edges', 0, 2, .01),
    slider('Depth fade', s.fx3, 'fade', 0, 1, .01),
    slider('Depth rings', s.fx3, 'rings', 0, 2, .01), slider('Ring speed', s.fx3, 'ringSpeed', 0, 2, .01),
    h('label', { class: 'row' }, h('span', { class: 'lab' }, 'Light colour'), h('input', { type: 'color', value: s.fx3.color, oninput: e => { s.fx3.color = e.target.value; save(); } })),
    slider('Follow music', s.fx3, 'react', 0, 1, .01),
    h('h3', {}, 'Depth illusion'),
    h('p', { class: 'hint' }, 'Makes the object look hollow, with a glowing ball floating inside. It is drawn for one viewing spot and looks right from there. Best on boxes.'),
    slider('Hollow', s.fx3, 'hollow', 0, 1, .01), slider('Ball size', s.fx3, 'orb', 0, .45, .01),
    select('Viewer stands', s.fx3.viewAt, [[0, 'At the projector'], [1, 'Somewhere else (set below)']], v => { s.fx3.viewAt = +v; renderRight(); save(); }),
    s.fx3.viewAt ? [slider('Around', s.fx3, 'vAz', -3.15, 3.15, .01), slider('Height', s.fx3, 'vEl', -1.2, 1.2, .01), slider('Distance', s.fx3, 'vDist', 1, 12, .1)] : null];
}
function renderRight() {
  const Rp = $('right'), s = selS();
  if (!s) { Rp.replaceChildren(h('p', { class: 'hint' }, 'Select a surface to change what it shows and how it is warped.')); return; }
  if (s.kind === 'outline') return outlinePanel(Rp, s);
  const src = s.src, groups = [...new Set(VIS.map(v => v.group))];
  if (src.p.vd == null) { src.p.vx = 0; src.p.vy = 0; src.p.vd = 2.5; }
  const setType = t => { src.type = t; if ((t === 'camera' || t === 'screen') && !streams[t]) startStream(t); renderRight(); save(); };
  const shape = k => { s.mask = k ? SHAPES[k]() : null; renderRight(); save(); };
  const srcUI = [];
  if (src.type === 'visual') srcUI.push(
    h('label', { class: 'row' }, h('span', { class: 'lab' }, 'Visual'), h('select', { onchange: e => { src.visual = e.target.value; const d = visById[src.visual]; src.p.c1 = d.c1; src.p.c2 = d.c2; renderRight(); save(); } },
      groups.map(g => h('optgroup', { label: g }, VIS.filter(v => v.group === g).map(v => h('option', { value: v.id, selected: v.id === src.visual }, v.name)))))),
    select('Driven by', src.p.drive || 'audio', [['audio', 'Audio (mic or music file)'], ...CHANS], v => { src.p.drive = v; save(); }),
    slider('Speed', src.p, 'speed', 0, 4, .01, { midi: { k: 'p', id: s.id, key: 'speed' } }),
    visById[src.visual] && visById[src.visual].depth ? [h('p', { class: 'hint' }, 'A depth illusion: it looks right from one viewing spot. Set where the viewer is, measured from the middle of this surface (distance in surface heights).'),
      slider('Viewer left/right', src.p, 'vx', -3, 3, .01), slider('Viewer up/down', src.p, 'vy', -3, 3, .01), slider('Viewer distance', src.p, 'vd', .4, 10, .05)] : null,
    slider('Music', src.p, 'react', 0, 1, .01, { midi: { k: 'p', id: s.id, key: 'react' } }),
    slider('Size', src.p, 'scale', .25, 4, .01, { midi: { k: 'p', id: s.id, key: 'scale' } }),
    h('label', { class: 'row' }, h('span', { class: 'lab' }, 'Colours'), h('input', { type: 'color', value: src.p.c1, oninput: e => { src.p.c1 = e.target.value; save(); } }), h('input', { type: 'color', value: src.p.c2, oninput: e => { src.p.c2 = e.target.value; save(); } })));
  if (src.type === 'lightshow') srcUI.push(select('Visual', src.lsv || '', [['', 'Whatever Lightshow is showing'], ...(window.lightshowVisuals || [])], v => { src.lsv = v; save(); }));
  if (src.type === 'media') srcUI.push(
    state.media.length ? select('File', src.mediaId || '', [['', 'Choose…'], ...state.media.map(m => [m.id, m.name + (m.missing ? ' (missing)' : '')])], v => { src.mediaId = v || null; save(); }) : null,
    h('div', { class: 'btns' }, btn('Add videos or images…', () => { addFiles.target = s; $('mediaFile').click(); })));
  if ((src.type === 'camera' || src.type === 'screen') && !streams[src.type]) srcUI.push(h('div', { class: 'btns' }, btn(src.type === 'camera' ? 'Start camera' : 'Choose screen or window', () => startStream(src.type), 'primary')));
  if (src.type !== 'visual' && src.type !== 'none') srcUI.push(select('Fit', src.fit, [['stretch', 'Stretch to surface'], ['cover', 'Fill and crop'], ['contain', 'Fit inside']], v => { src.fit = v; save(); }));
  const isVid = src.type === 'camera' || src.type === 'screen' || (src.type === 'media' && (state.media.find(m => m.id === src.mediaId) || {}).kind === 'video');
  const fx = s.fx, fo = s.follow;
  const fxUI = [h('h3', {}, 'Effects'),
    select('Kaleidoscope', fx.kal, [[0, 'Off'], [3, '3 slices'], [4, '4 slices'], [6, '6 slices'], [8, '8 slices'], [12, '12 slices'], [16, '16 slices']], v => { fx.kal = +v; save(); }),
    select('Mirror', fx.mirror, [[0, 'Off'], [1, 'Left and right'], [2, 'Top and bottom'], [3, 'All four ways']], v => { fx.mirror = +v; save(); }),
    slider('Zoom', fx, 'zoom', .25, 4, .01), slider('Rotate', fx, 'rot', -180, 180, 1), slider('Spin', fx, 'spin', -2, 2, .01),
    slider('Wave', fx, 'wave', 0, 1, .01), slider('Pixelate', fx, 'pix', 0, 1, .01), slider('Glitch split', fx, 'split', 0, 1, .01),
    slider('Colour shift', fx, 'hue', 0, 1, .01), slider('Colour cycle', fx, 'hueSpin', 0, 2, .01), slider('Edge glow', fx, 'edge', 0, 1, .01), slider('Invert', fx, 'invert', 0, 1, .01),
    h('div', { class: 'btns' }, btn('Reset effects', () => { s.fx = defFx(); renderRight(); save(); })),
    h('h3', {}, 'React'),
    h('p', { class: 'hint' }, 'Let sound, a MIDI channel or movement push an effect. Send drums, bass and vocals on their own MIDI channels to drive different surfaces.'),
    s.mods.map((m, i) => [select('When', m.src, MOD_SRC, v => { m.src = v; save(); }), select('Push', m.target, MOD_TGT, v => { m.target = v; save(); }), slider('How much', m, 'amt', 0, 1, .01), i === 0 ? h('hr') : null]),
    isVid ? [h('h3', {}, 'Follow moving object'),
      h('p', { class: 'hint' }, 'Follows whatever is moving most in the picture.'),
      select('Effect', fo.mode, [['none', 'Off'], ['spot', 'Spotlight on it'], ['glow', 'Glow on it'], ['ring', 'Ring around it'], ['zoom', 'Zoom in on it']], v => { fo.mode = v; save(); }),
      slider('Size', fo, 'size', .03, .6, .01), slider('Strength', fo, 'amt', 0, 1.5, .01),
      h('label', { class: 'row' }, h('span', { class: 'lab' }, 'Colour'), h('input', { type: 'color', value: fo.color, oninput: e => { fo.color = e.target.value; save(); } }))] : null];
  const dims = [1, 2, 3, 4, 5, 6, 8];
  fill(Rp,
    h('input', { class: 'title', value: s.name, onchange: e => { s.name = e.target.value; renderLeft(); save(); } }),
    s.kind === 'model' ? model3UI(s) : null,
    s.box ? [h('h3', {}, 'Box (3D object)'),
      h('p', { class: 'hint' }, 'This is one face of a box. Drag the corners onto the real box: corners shared with the next face move together. Tap another face in the preview to set what it shows.'),
      h('div', { class: 'btns' },
        btn('Same look on all faces', () => { for (const q of mates(s)) if (q !== s) lookOf(q, s); save(); toast('All faces of the box now show this') }),
        btn('Unlink this face', () => { delete s.box; renderAll(); save(); }),
        btn('Delete whole box', async () => { if (!await ask('Delete all faces of this box?')) return; const m = mates(s); state.surfaces = state.surfaces.filter(x => !m.includes(x)); m.forEach(x => { R.drop(x.id); maskRT.delete(x.id); state.midi = state.midi.filter(k => k.target.id !== x.id); }); sel = null; renderAll(); save(); }, 'danger'))] : null,
    h('h3', {}, 'Shows'),
    select('Source', src.type, [['visual', 'Built-in visual'], ['media', 'Video or image'], ...(HOST ? [['lightshow', 'Lightshow visual']] : []), ['camera', 'Live camera'], ['screen', 'Screen or window'], ['none', 'Nothing']], setType),
    srcUI,
    h('h3', {}, 'Layer'),
    slider('Opacity', s, 'opacity', 0, 1, .01, { midi: { k: 'op', id: s.id } }),
    select('Blend', s.blend, [['normal', 'Normal'], ['add', 'Add (brighten)'], ['screen', 'Screen'], ['multiply', 'Multiply']], v => { s.blend = v; save(); }),
    fxUI,
    s.kind === 'model' ? null : [h('h3', {}, 'Warp'),
    h('p', { class: 'hint' }, 'Drag the dots on the stage. Arrow keys nudge the selected dot. More points bend it around curves.'),
    h('div', { class: 'row' }, h('span', { class: 'lab' }, 'Points'),
      h('select', { onchange: e => { resampleGrid(s, +e.target.value, s.rows); selPt = null; save(); } }, dims.map(n => h('option', { value: n, selected: n === s.cols }, n + 1 + ' across'))),
      h('select', { onchange: e => { resampleGrid(s, s.cols, +e.target.value); selPt = null; save(); } }, dims.map(n => h('option', { value: n, selected: n === s.rows }, n + 1 + ' down')))),
    h('div', { class: 'btns' }, btn('Reset shape', () => { s.cols = s.rows = 1; s.pts = [[.3, .25], [.7, .25], [.3, .75], [.7, .75]]; selPt = null; renderRight(); save(); }),
      btn('Fill output', () => { s.cols = s.rows = 1; s.pts = [[0, 0], [1, 0], [0, 1], [1, 1]]; selPt = null; renderRight(); save(); })),
    h('h3', {}, 'Grid'),
    h('p', { class: 'hint' }, 'Splits this surface into panels with gaps, for window panes, tiles or rows of boxes.'),
    h('div', { class: 'row' }, h('span', { class: 'lab' }, 'Panels'), num(s.grid.cols, v => { s.grid.cols = Math.max(1, Math.min(24, Math.round(v))); save(); }, { title: 'Panels across', min: 1, max: 24 }), '×', num(s.grid.rows, v => { s.grid.rows = Math.max(1, Math.min(24, Math.round(v))); save(); }, { title: 'Panels down', min: 1, max: 24 })),
    slider('Gap', s.grid, 'gap', 0, .6, .005),
    select('Picture', s.grid.mode, [[0, 'One picture across all panels'], [1, 'Repeat in every panel']], v => { s.grid.mode = +v; save(); }),
    h('div', { class: 'btns' }, btn('Warp point on every panel corner', () => { resampleGrid(s, Math.min(8, s.grid.cols), Math.min(8, s.grid.rows)); selPt = null; renderRight(); save(); })),
    h('h3', {}, 'Mask'),
    h('div', { class: 'btns' }, btn('None', () => shape(null), s.mask ? '' : 'on'), btn('Triangle', () => shape('tri')), btn('Circle', () => shape('circle')), btn('Free shape', () => shape('free'))),
    s.mask ? [maskEditor(s), slider('Soft edge', s, 'feather', 0, 1, .01)] : null],
    h('h3', {}, 'Edge blend'),
    h('p', { class: 'hint' }, 'Fades an edge out where two projectors overlap.'),
    slider('Left', s.edge, 'l', 0, .5, .005), slider('Right', s.edge, 'r', 0, .5, .005), slider('Top', s.edge, 't', 0, .5, .005), slider('Bottom', s.edge, 'b', 0, .5, .005), slider('Curve', s.edge, 'gamma', .4, 3, .05),
    h('h3', {}, 'Colour'),
    slider('Brightness', s, 'bri', 0, 2, .01), slider('Contrast', s, 'con', 0, 2, .01), slider('Saturation', s, 'sat', 0, 2, .01),
    h('div', { class: 'btns' }, btn('Duplicate', () => { const d = clone(s); d.id = uid(); delete d.box; d.name = s.name + ' copy'; if (d.kind === 'model') { state.surfaces.push(d); m3Shift(d, p => [p[0] + .03, p[1] + .03]); } else { d.pts = d.pts.map(p => [p[0] + .03, p[1] + .03]); state.surfaces.push(d); } sel = d.id; renderAll(); save(); }),
      btn('Delete surface', async () => { if (!await ask('Delete ' + s.name + '?')) return; state.surfaces = state.surfaces.filter(x => x !== s); state.midi = state.midi.filter(m => m.target.id !== s.id); R.drop(s.id); maskRT.delete(s.id); sel = null; renderAll(); save(); }, 'danger')));
}
function outlinePanel(Rp, s) {
  const L = s.line;
  const addPt = () => { let b = 0, bd = 0; const n = s.pts.length, lim = L.closed ? n : n - 1; for (let i = 0; i < lim; i++) { const p = s.pts[i], q = s.pts[(i + 1) % n], d = Math.hypot(p[0] - q[0], p[1] - q[1]); if (d > bd) { bd = d; b = i; } } const p = s.pts[b], q = s.pts[(b + 1) % n]; s.pts.splice(b + 1, 0, [(p[0] + q[0]) / 2, (p[1] + q[1]) / 2]); selPt = b + 1; save(); };
  const endPt = () => { const a = s.pts.at(-1), b = s.pts.at(-2) || [a[0] - .05, a[1]]; s.pts.push([a[0] + (a[0] - b[0]) * .5, a[1] + (a[1] - b[1]) * .5]); selPt = s.pts.length - 1; save(); };
  fill(Rp,
    h('input', { class: 'title', value: s.name, onchange: e => { s.name = e.target.value; renderLeft(); save(); } }),
    h('h3', {}, 'Outline'),
    h('p', { class: 'hint' }, 'Drag the dots along the edges of the real object: a roofline, a window, a doorway, a drum kit.'),
    h('div', { class: 'btns' }, btn('+ Point in the middle', addPt), btn('+ Point at the end', endPt), btn('− Point', () => { if (s.pts.length > 2) { s.pts.splice(selPt != null ? selPt : s.pts.length - 1, 1); selPt = null; save(); } })),
    h('label', { class: 'row' }, h('span', { class: 'lab' }, 'Closed loop'), h('input', { type: 'checkbox', checked: L.closed, onchange: e => { L.closed = e.target.checked; save(); } })),
    h('h3', {}, 'Line'),
    select('Style', L.style, [['solid', 'Solid'], ['dash', 'Dashes'], ['chase', 'Chasing lights'], ['draw', 'Draws itself'], ['pulse', 'Two-colour pulse'], ['rainbow', 'Rainbow']], v => { L.style = v; save(); }),
    slider('Width', L, 'width', 1, 40, .5), slider('Glow', L, 'glow', 0, 1, .01), slider('Speed', L, 'speed', 0, 4, .01),
    h('label', { class: 'row' }, h('span', { class: 'lab' }, 'Colours'), h('input', { type: 'color', value: L.color, oninput: e => { L.color = e.target.value; save(); } }), h('input', { type: 'color', value: L.color2, oninput: e => { L.color2 = e.target.value; save(); } })),
    slider('Opacity', s, 'opacity', 0, 1, .01, { midi: { k: 'op', id: s.id } }),
    h('h3', {}, 'React'),
    select('When', L.react, MOD_SRC, v => { L.react = v; save(); }), slider('How much', L, 'amt', 0, 1, .01),
    h('div', { class: 'btns' }, btn('Duplicate', () => { const d = clone(s); d.id = uid(); d.name = s.name + ' copy'; d.pts = d.pts.map(p => [p[0] + .03, p[1] + .03]); state.surfaces.push(d); sel = d.id; renderAll(); save(); }),
      btn('Delete outline', async () => { if (!await ask('Delete ' + s.name + '?')) return; state.surfaces = state.surfaces.filter(x => x !== s); state.midi = state.midi.filter(m => m.target.id !== s.id); sel = null; renderAll(); save(); }, 'danger')));
}
function maskEditor(s) {
  const c = h('canvas', { class: 'mask', width: 480, height: 480 }), x = c.getContext('2d'); let drag = -1;
  const draw = () => {
    x.fillStyle = '#0b0d12'; x.fillRect(0, 0, 480, 480); x.strokeStyle = '#2b3140'; x.strokeRect(40, 40, 400, 400);
    x.fillStyle = 'rgba(95,212,255,.25)'; x.strokeStyle = '#5fd4ff'; x.lineWidth = 2; x.beginPath();
    s.mask.forEach((p, i) => x[i ? 'lineTo' : 'moveTo'](40 + p[0] * 400, 40 + p[1] * 400)); x.closePath(); x.fill(); x.stroke();
    if (s.mask.length <= 16) s.mask.forEach((p, i) => { x.fillStyle = i === drag ? '#ffd23f' : '#fff'; x.beginPath(); x.arc(40 + p[0] * 400, 40 + p[1] * 400, 9, 0, 7); x.fill(); });
  };
  const pos = e => { const r = c.getBoundingClientRect(); return [((e.clientX - r.left) / r.width * 480 - 40) / 400, ((e.clientY - r.top) / r.height * 480 - 40) / 400]; };
  const near = p => { let b = -1, bd = .06; s.mask.forEach((q, i) => { const d = Math.hypot(q[0] - p[0], q[1] - p[1]); if (d < bd) { bd = d; b = i; } }); return b; };
  c.addEventListener('pointerdown', e => { if (s.mask.length > 16) return; drag = near(pos(e)); if (drag >= 0) c.setPointerCapture(e.pointerId); draw(); });
  c.addEventListener('pointermove', e => { if (drag < 0 || !e.buttons) return; const p = pos(e); s.mask[drag] = [Math.max(0, Math.min(1, p[0])), Math.max(0, Math.min(1, p[1]))]; draw(); });
  c.addEventListener('pointerup', () => save());
  const addPt = () => { let b = 0, bd = 0; s.mask.forEach((p, i) => { const q = s.mask[(i + 1) % s.mask.length], d = Math.hypot(p[0] - q[0], p[1] - q[1]); if (d > bd) { bd = d; b = i; } }); const p = s.mask[b], q = s.mask[(b + 1) % s.mask.length]; s.mask.splice(b + 1, 0, [(p[0] + q[0]) / 2, (p[1] + q[1]) / 2]); drag = b + 1; draw(); save(); };
  const delPt = () => { if (s.mask.length <= 3) return; s.mask.splice(drag >= 0 ? drag : s.mask.length - 1, 1); drag = -1; draw(); save(); };
  draw();
  return h('div', {}, c, s.mask.length <= 16 ? h('div', { class: 'btns' }, btn('+ Point', addPt), btn('− Point', delPt)) : null);
}
function renderAll() { if (OUTPUT) return; renderTop(); renderLeft(); renderRight(); }

// ---------- stage ----------
const stage = $('stage'), view = $('view'), over = $('over');
function layoutStage() {
  if (OUTPUT) { tell('lfOutSize', { w: Math.round(innerWidth * (devicePixelRatio || 1)), h: Math.round(innerHeight * (devicePixelRatio || 1)) }); return; }
  const r = stage.getBoundingClientRect(), a = state.out.w / state.out.h; let w = r.width - 24, hh = w / a;
  if (hh > r.height - 24) { hh = r.height - 24; w = hh * a; }
  for (const c of [view, over]) { c.style.width = w + 'px'; c.style.height = hh + 'px'; }
  const d = window.devicePixelRatio || 1; over.width = Math.round(w * d); over.height = Math.round(hh * d);
}
function outline(s) {
  if (s.kind === 'outline') return s.pts;
  if (s.kind === 'model') return m3(s).hull;
  const pts = [], n = s.cols === 1 && s.rows === 1 ? 1 : 6, nx = s.cols * n, ny = s.rows * n;
  for (let i = 0; i < nx; i++) pts.push(evalWarp(s, i / nx, 0)); for (let j = 0; j < ny; j++) pts.push(evalWarp(s, 1, j / ny));
  for (let i = nx; i > 0; i--) pts.push(evalWarp(s, i / nx, 1)); for (let j = ny; j > 0; j--) pts.push(evalWarp(s, 0, j / ny));
  return pts;
}
function drawOverlay() {
  const x = over.getContext('2d'), W = over.width, H = over.height, d = window.devicePixelRatio || 1; x.clearRect(0, 0, W, H);
  const cur = selS(), boxSel = cur && cur.box ? cur.box.id : null;
  for (const s of state.surfaces) {
    const on = s.id === sel; if (!on && !s.visible) continue;
    const kin = !on && boxSel && s.box && s.box.id === boxSel;
    x.strokeStyle = on ? '#ffd23f' : kin ? 'rgba(255,210,63,.6)' : 'rgba(255,255,255,.35)'; x.lineWidth = (on ? 2 : 1) * d; x.beginPath();
    outline(s).forEach((p, i) => x[i ? 'lineTo' : 'moveTo'](p[0] * W, p[1] * H)); if (s.kind !== 'outline' || s.line.closed) x.closePath(); x.stroke();
    if (on) s.pts.forEach((p, i) => { x.fillStyle = i === selPt ? '#ffd23f' : s.kind === 'model' && s.model.pins[i] ? '#ff7a3d' : '#fff'; x.strokeStyle = '#000'; x.lineWidth = 1.5 * d; x.beginPath(); x.arc(p[0] * W, p[1] * H, (i === selPt ? 8 : 6) * d, 0, 7); x.fill(); x.stroke(); });
  }
}
const inside = (p, poly) => { let c = false; for (let i = 0, j = poly.length - 1; i < poly.length; j = i++) { const a = poly[i], b = poly[j]; if ((a[1] > p[1]) !== (b[1] > p[1]) && p[0] < (b[0] - a[0]) * (p[1] - a[1]) / (b[1] - a[1]) + a[0]) c = !c; } return c; };
const nearLine = (p, s) => s.pts.some((a, i) => { const b = s.pts[i + 1] || (s.line.closed ? s.pts[0] : null); if (!b) return false; const dx = b[0] - a[0], dy = b[1] - a[1], t = Math.max(0, Math.min(1, ((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / (dx * dx + dy * dy || 1))); return Math.hypot(p[0] - a[0] - dx * t, p[1] - a[1] - dy * t) < .025; });
const hitS = (p, q) => q.kind === 'outline' ? nearLine(p, q) : inside(p, outline(q));
let drag = null;
const spos = e => { const r = over.getBoundingClientRect(); return [(e.clientX - r.left) / r.width, (e.clientY - r.top) / r.height, r]; };
// Fingers on the preview: one drags a shape or a point; two on a shape pinch (resize) and twist (rotate) it.
const fingers = new Map();
let pinch = null;
function startPinch() {
  const [a, b] = [...fingers.values()], mid = [(a[0] + b[0]) / 2, (a[1] + b[1]) / 2];
  let s = selS();
  if (!s) { s = [...state.surfaces].reverse().find(q => q.visible && hitS(mid, q)); if (s) { sel = s.id; renderAll(); } }
  if (!s) return;
  selPt = null; drag = null; pinch = { a, b, all: mates(s).map(q => [q, q.pts.map(p => [p[0], p[1]])]), m3: s.kind === 'model' ? { aff: [...s.model.aff], pins: clone(s.model.pins) } : null };
}
function movePinch() {
  const s = selS(); if (!s || !pinch || fingers.size < 2) return;
  const [a, b] = [...fingers.values()], W = state.out.w, H = state.out.h;
  // worked out in output pixels so a twist keeps the shape's proportions
  const v0 = [(pinch.b[0] - pinch.a[0]) * W, (pinch.b[1] - pinch.a[1]) * H], v1 = [(b[0] - a[0]) * W, (b[1] - a[1]) * H];
  const l0 = Math.hypot(v0[0], v0[1]), l1 = Math.hypot(v1[0], v1[1]); if (l0 < 1 || l1 < 1) return;
  const k = l1 / l0, an = Math.atan2(v1[1], v1[0]) - Math.atan2(v0[1], v0[0]), co = Math.cos(an) * k, si = Math.sin(an) * k;
  const c0 = [(pinch.a[0] + pinch.b[0]) / 2 * W, (pinch.a[1] + pinch.b[1]) / 2 * H], c1 = [(a[0] + b[0]) / 2 * W, (a[1] + b[1]) / 2 * H];
  const turn = p => { const x = p[0] * W - c0[0], y = p[1] * H - c0[1]; return [(c1[0] + x * co - y * si) / W, (c1[1] + x * si + y * co) / H]; };
  if (pinch.m3) { s.model.aff = [...pinch.m3.aff]; s.model.pins = clone(pinch.m3.pins); m3Shift(s, turn); return; }
  for (const [q, pts] of pinch.all) q.pts = pts.map(turn);
}
over.addEventListener('pointerdown', e => {
  const [px, py, r] = spos(e), s = selS();
  try { over.setPointerCapture(e.pointerId); } catch (er) { }
  if (e.pointerType === 'touch') { fingers.set(e.pointerId, [px, py]); if (fingers.size === 2) { startPinch(); return; } if (fingers.size > 2) return; }
  if (s) {
    let b = -1, bd = e.pointerType === 'touch' ? 26 : 14;
    s.pts.forEach((p, i) => { const dd = Math.hypot((p[0] - px) * r.width, (p[1] - py) * r.height); if (dd < bd) { bd = dd; b = i; } });
    if (b >= 0) { selPt = b; drag = { pt: b }; return; }
  }
  const hit = [...state.surfaces].reverse().find(q => q.visible && hitS([px, py], q));
  if (hit) { if (hit.id !== sel) { sel = hit.id; renderAll(); } selPt = null; drag = { move: [px, py] }; }
  else if (sel) { sel = null; selPt = null; renderAll(); }
});
over.addEventListener('pointermove', e => {
  const [px, py] = spos(e);
  if (fingers.has(e.pointerId)) fingers.set(e.pointerId, [px, py]);
  if (pinch) { movePinch(); return; }
  if (!drag) return; const s = selS(); if (!s) return;
  if (drag.pt != null) movePt(s, drag.pt, [px, py]);
  else { shiftAll(s, px - drag.move[0], py - drag.move[1]); drag.move = [px, py]; }
});
const liftFinger = e => { fingers.delete(e.pointerId); if (pinch) { if (fingers.size < 2) { pinch = null; save(); } return; } if (drag) { save(); const s = selS(); if (s && s.kind === 'model') renderRight(); } drag = null; };
over.addEventListener('pointerup', liftFinger);
over.addEventListener('pointercancel', liftFinger);
// Moves the selected point, or the whole selected shape, by output pixels.
function nudge(dx, dy) {
  const s = selS(); if (!s) return false; dx /= state.out.w; dy /= state.out.h;
  if (selPt != null && s.pts[selPt]) movePt(s, selPt, [s.pts[selPt][0] + dx, s.pts[selPt][1] + dy]); else shiftAll(s, dx, dy);
  return true;
}
// Buttons on the preview: make it fill the screen, and nudge arrows (hold one to keep moving).
function stageTools() {
  if (OUTPUT || $('tools')) return;
  const hold = (label, dx, dy, title) => {
    const b = h('button', { class: 'tool', title }, label); let t = null, n = 0;
    const stop = () => { if (t) { clearTimeout(t); t = null; save(); } };
    const step = () => { n++; if (!nudge(dx * (n > 12 ? 5 : 1), dy * (n > 12 ? 5 : 1))) toast('Tap a shape first'); t = setTimeout(step, n === 1 ? 350 : 60); };
    b.addEventListener('pointerdown', e => { e.preventDefault(); stop(); n = 0; step(); });
    for (const ev of ['pointerup', 'pointerleave', 'pointercancel']) b.addEventListener(ev, stop);
    return b;
  };
  const big = h('button', { class: 'tool', title: 'Make the preview fill the screen', onclick: () => { const on = document.body.classList.toggle('big'); big.textContent = on ? '✕' : '⤢'; layoutStage(); } }, '⤢');
  stage.appendChild(h('div', { id: 'tools' }, hold('◀', -1, 0, 'Nudge left'), hold('▲', 0, -1, 'Nudge up'), hold('▼', 0, 1, 'Nudge down'), hold('▶', 1, 0, 'Nudge right'), big));
}
window.addEventListener('keydown', e => {
  if (/INPUT|SELECT|TEXTAREA/.test(e.target.tagName)) return;
  const s = selS(), k = { ArrowLeft: [-1, 0], ArrowRight: [1, 0], ArrowUp: [0, -1], ArrowDown: [0, 1] }[e.key];
  if (k && s) {
    e.preventDefault(); const m = e.shiftKey ? 10 : 1, dx = k[0] * m / state.out.w, dy = k[1] * m / state.out.h;
    if (selPt != null) movePt(s, selPt, [s.pts[selPt][0] + dx, s.pts[selPt][1] + dy]); else shiftAll(s, dx, dy); save();
  } else if (e.key === 'Escape') { closePresets();
  } else if (e.key === 't' || e.key === 'T') { state.test = !state.test; renderTop(); save(); }
});
window.addEventListener('resize', layoutStage);
$('mediaFile').addEventListener('change', async e => { const s = addFiles.target, m = await addFiles([...e.target.files]); e.target.value = ''; if (m && s) { s.src.type = 'media'; s.src.mediaId = m.id; } renderAll(); save(); });
$('musicFile').addEventListener('change', async e => { await addFiles([...e.target.files]); e.target.value = ''; });
// Drag pictures, videos or music anywhere onto the window.
window.addEventListener('dragover', e => { e.preventDefault(); stage.classList.add('drop'); });
window.addEventListener('dragleave', () => stage.classList.remove('drop'));
window.addEventListener('drop', async e => {
  e.preventDefault(); stage.classList.remove('drop'); audio.prime();
  const files = [...(e.dataTransfer ? e.dataTransfer.files : [])]; if (!files.length) return;
  const [px, py] = spos(e), under = [...state.surfaces].reverse().find(q => q.visible && q.kind !== 'outline' && inside([px, py], outline(q)));
  const m = await addFiles(files); if (!m) return;
  let s = under || selS();
  if (!s || s.kind === 'outline') { s = newSurface('quad'); s.name = m.name.replace(/\.[^.]+$/, ''); state.surfaces.push(s); }
  s.src.type = 'media'; s.src.mediaId = m.id; sel = s.id; renderAll(); save(); toast(m.name + ' is now on ' + s.name);
});
$('importFile').addEventListener('change', e => { if (e.target.files[0]) importProject(e.target.files[0]); e.target.value = ''; });

// ---------- start ----------
try {
  R = new Renderer(view);
  if (!PLUGIN) try { const s = JSON.parse(localStorage.getItem(KEY)); if (s && Array.isArray(s.surfaces)) { state = Object.assign(blank(), s); state.surfaces.forEach(norm); } } catch (e) { }
  // Take a whole project from outside: the DAW's saved copy, or (in the output window) the editor's live state.
  const adopt = s => {
    if (!s || !Array.isArray(s.surfaces)) return false;
    const keep = new Set(s.surfaces.map(x => x.id)); state.surfaces.forEach(x => { if (!keep.has(x.id)) R.drop(x.id); });
    state = Object.assign(blank(), s); state.surfaces.forEach(norm);
    if (state.media.some(m => !mediaRT.has(m.id))) restoreMedia();
    return true;
  };
  if (PLUGIN) {
    midi.on = true; // the DAW hands MIDI over with the audio
    window.lightfoldLoad = s => { if (adopt(s)) { sel = null; layoutStage(); renderAll(); } };          // saved with the DAW project
    window.lightfoldState = s => { if (OUTPUT) adopt(s); };                                             // editor -> output window
    window.lightfoldOutOpen = v => { outOpen = !!v; if (!v) outSize = null; renderTop(); };
    window.lightfoldOutSize = (w, h) => { outSize = { w, h }; };
    if (OUTPUT) setInterval(() => { if (state.media.some(m => !mediaRT.has(m.id))) restoreMedia(); }, 1500); // files the editor just added
  }
  if (!state.surfaces.length && !OUTPUT) { const s = newSurface('quad'); state.surfaces.push(s); sel = s.id; }
  stageTools(); layoutStage(); renderAll(); restoreMedia(); requestAnimationFrame(frame);
  if (PLUGIN) tell('lfReady', { from: OUTPUT ? 'output' : 'editor' });
  // the Lightfold Link plugin (AUv3) reports in through the app
  window.lightfoldLink = d => { audio.link(d); if (d.midi) for (const m of d.midi) midi.feed(m[0], m[1], m[2]); };
  // The Lightfold Link plugin in a DAW on this computer (VST3 / Audio Unit) answers on a local port.
  // Look for it every few seconds; once it answers, read it about 30 times a second.
  const pollLink = async () => {
    let wait = 4000;
    try { const r = await fetch('http://127.0.0.1:47801/link', { cache: 'no-store' }); if (r.ok) { window.lightfoldLink(await r.json()); wait = 33; } } catch (e) { }
    setTimeout(pollLink, wait);
  };
  // Inside Lightshow: its sound levels, and a clean full-window view when Lightfold is shown as one of Lightshow's visuals.
  window.lightshowLevels = d => audio.host(d);
  window.lightfoldPresent = on => { document.body.classList.toggle('present', !!on); if (!on) layoutStage(); };
  if (!(navigator.maxTouchPoints > 1) && !PLUGIN && !HOST) pollLink(); // phones and tablets use the AUv3 instead
  window.lightfold = { get state() { return state; }, R, audio, midi, trackers, mediaRT, SHOWS, LOOKS, buildShow };
} catch (e) { document.body.append(h('div', { class: 'fatal' }, 'Lightfold could not start: ' + e.message)); }
