// Audio analysis, MIDI input and media storage.

// EQ on what the visuals react to (not on the sound you hear): eight bands, deep bass to high treble, each -12..12 dB.
export const EQ_FREQS = [60, 150, 400, 1000, 2400, 5000, 9000, 14000];
export function eqCurve(eq, f) { // dB at a frequency: straight lines between the bands on a log scale
  if (f <= EQ_FREQS[0]) return eq[0]; if (f >= EQ_FREQS[7]) return eq[7];
  for (let k = 0; k < 7; k++) if (f < EQ_FREQS[k + 1]) return eq[k] + (eq[k + 1] - eq[k]) * Math.log(f / EQ_FREQS[k]) / Math.log(EQ_FREQS[k + 1] / EQ_FREQS[k]);
  return eq[7];
}
export class Audio {
  constructor() {
    this.on = false; this.mode = null; this.name = ''; this.bass = this.mid = this.treb = this.level = this.beat = 0;
    this.beats = 0; this.sens = 1; this.spec = new Uint8Array(128).fill(0);
    this.spec.fill(128, 64); this._avg = 0; this._last = 0; this._clock = 0; this._bt = 0; this._m = [.3, .3, .3, .3]; this._prev = new Uint8Array(16);
  }
  setEQ(g) { this.eq = g.slice(0, 8); this._eqOff = null; }
  // the frequency of one of the 64 spectrum bars
  barHz(i) { if (this.hosted) return 40 * Math.pow(400, i / 64);      // Lightshow's bars run evenly from 40 Hz to 16 kHz
    return (1 + Math.floor(Math.pow(i / 63, 1.6) * 150)) * ((this.ctx && this.ctx.sampleRate) || 44100) / 1024; }
  // Values sent by the Lightfold Link plugin running in a music app on the same device.
  link(d) { this.ext = { b: d.b || 0, m: d.m || 0, t: d.t || 0, l: d.l || 0, pos: d.pos, play: d.play, at: performance.now() }; }
  // Levels handed over by the Lightshow app when Lightfold runs inside it (already levelled, 0 to 1).
  host(d) { this.hx = { b: d.b || 0, m: d.m || 0, t: d.t || 0, l: d.l || 0, n: d.n | 0, s: d.s, at: performance.now() }; }
  get hosted() { return !!this.hx && performance.now() - this.hx.at < 600; }
  get linked() { return !!this.ext && performance.now() - this.ext.at < 600; }
  // each band is measured against its own recent average, so loud, dense music still moves things
  _rel(k, v, dt) { const m = this._m; m[k] += (v - m[k]) * Math.min(1, dt * .7); return Math.max(0, Math.min(1, (.45 + (v - m[k]) * 4.5) * Math.min(1, v * 12) * this.sens)); }
  async devices() {
    if (!navigator.mediaDevices) return [];
    return (await navigator.mediaDevices.enumerateDevices()).filter(d => d.kind === 'audioinput');
  }
  // Call this straight from a click or tap (before any file picker opens). The Mac and iPhone web
  // views only let sound start from a tap, and by the time a file has been chosen that moment has passed.
  prime() {
    if (!this.ctx || this.ctx.state === 'closed') {
      this.ctx = new (window.AudioContext || window.webkitAudioContext)();
      this.an = this.ctx.createAnalyser(); this.an.fftSize = 1024; this.an.smoothingTimeConstant = .55;
      this.f = new Uint8Array(512); this.w = new Uint8Array(1024);
    }
    if (this.ctx.state !== 'running') this.ctx.resume().catch(() => { });
  }
  // The sound Lightfold is hearing (music file or audio input), as a stream a recording can take.
  tap() { this.prime(); if (!this.out) { this.out = this.ctx.createMediaStreamDestination(); this.an.connect(this.out); } return this.out.stream; }
  untap() { if (this.out) { try { this.an.disconnect(this.out); } catch (e) { } this.out = null; } }
  async start(deviceId) { // microphone or any audio input
    if (!navigator.mediaDevices) throw new Error('this app has no audio input here');
    const st = await navigator.mediaDevices.getUserMedia({ audio: { deviceId: deviceId ? { exact: deviceId } : undefined, echoCancellation: false, noiseSuppression: false, autoGainControl: false } });
    this.stop(); this.prime(); this.node = this.ctx.createMediaStreamSource(st); this.node.connect(this.an);
    this.stream = st; this.on = true; this.mode = 'in';
  }
  // A music file, heard through the speakers and analysed. The whole file is decoded up front, which is
  // the most dependable way across browsers and web views. WAV and AIFF also have our own reader, for
  // the kinds a system decoder turns down (32-bit float, 24-bit, "extensible" WAV, AIFF in Chrome).
  async playFile(file) {
    this.stop(); this.prime();
    const bytes = await file.arrayBuffer(); let buf = null;
    try { buf = await new Promise((ok, no) => { const p = this.ctx.decodeAudioData(bytes.slice(0), ok, no); if (p && p.catch) p.catch(no); }); } catch (e) { }
    if (!buf) try { buf = readPcm(bytes, this.ctx); } catch (e) { }
    if (buf) {
      const src = this.ctx.createBufferSource(); src.buffer = buf; src.loop = true;
      src.connect(this.an); src.connect(this.ctx.destination); src.start(); this.node = src; this.how = buf.how || 'system';
    } else { // last resort: let the system's own player try
      const el = document.createElement('audio'); el.src = URL.createObjectURL(file); el.loop = true;
      try { await el.play(); } catch (e) { URL.revokeObjectURL(el.src); throw new Error('this ' + (file.name.split('.').pop() || 'audio').toUpperCase() + ' file is in a format this device cannot play'); }
      this.node = this.ctx.createMediaElementSource(el); this.node.connect(this.an); this.node.connect(this.ctx.destination); this.el = el; this.how = 'player';
    }
    this.name = file.name; this.on = true; this.mode = 'file';
    if (this.ctx.state !== 'running') await Promise.race([this.ctx.resume(), new Promise(r => setTimeout(r, 400))]);
    if (this.ctx.state !== 'running') this.blocked = true; // sound is waiting for a tap (see toggle)
  }
  get paused() { return this.mode === 'file' && (this.el ? this.el.paused : this.ctx.state !== 'running'); }
  toggle() { // pause or carry on; also what a tap does when the system held the sound back
    this.blocked = false;
    if (this.el) { this.el.paused ? this.el.play() : this.el.pause(); return; }
    this.ctx.state === 'running' ? this.ctx.suspend() : this.ctx.resume();
  }
  stop() {
    if (this.stream) this.stream.getTracks().forEach(t => t.stop());
    if (this.node) { try { this.node.stop && this.node.stop(); } catch (e) { } try { this.node.disconnect(); } catch (e) { } }
    if (this.el) { this.el.pause(); URL.revokeObjectURL(this.el.src); }
    this.stream = this.el = this.node = null; this.on = false; this.mode = null; this.blocked = false;
  }
  update(dt, bpm) {
    this._clock += dt; let hit = false;
    const live = this.on && !this.paused;
    if (live) {
      const f = this.f, w = this.w; this.an.getByteFrequencyData(f); this.an.getByteTimeDomainData(w);
      if (this.eq && this.eq.some(v => v)) { // the analyser's bytes run over 70 dB, so a dB is 255/70 of a step
        if (!this._eqOff) { this._eqOff = new Float32Array(256); for (let i = 0; i < 256; i++) this._eqOff[i] = eqCurve(this.eq, i * this.ctx.sampleRate / 1024) * 255 / 70; }
        for (let i = 1; i < 256; i++) if (f[i]) f[i] = Math.max(0, Math.min(255, f[i] + this._eqOff[i]));
      }
      const raw = (a, b) => { let s = 0; for (let i = a; i < b; i++) s += f[i]; return s / (b - a) / 255; };
      const rel = (k, v) => this._rel(k, v, dt);
      this.bass = rel(0, raw(1, 6)); this.mid = rel(1, raw(6, 45)); this.treb = rel(2, raw(45, 200)); this.level = rel(3, raw(1, 200));
      for (let i = 0; i < 64; i++) { const v = f[1 + Math.floor(Math.pow(i / 63, 1.6) * 150)] / 255; this.spec[i] = Math.min(255, 255 * v * v * this.sens); this.spec[64 + i] = w[i * 16]; }
      let flux = 0; for (let i = 1; i < 8; i++) { const d = f[i] - this._prev[i]; if (d > 0) flux += d; this._prev[i] = f[i]; }
      flux /= 7 * 255; this._avg += (flux - this._avg) * Math.min(1, dt * 1.2);
      if (flux > this._avg * 1.6 + .008 / this.sens && this._clock - this._last > .23) hit = true;
    } else if (this.hosted) {
      const e = this.hx, k = v => Math.max(0, Math.min(1, v * this.sens));
      this.bass = k(e.b); this.mid = k(e.m); this.treb = k(e.t); this.level = k(e.l);
      for (let i = 0; i < 64; i++) { this.spec[i] = 255 * k((e.s && e.s[i]) || 0); this.spec[64 + i] = 128; }
      if (e.n !== this._hn) { if (this._hn !== undefined) hit = true; this._hn = e.n; }
    } else if (this.linked) {
      const e = this.ext, g = v => Math.min(1, v * 3);
      this.bass = this._rel(0, g(e.b), dt); this.mid = this._rel(1, g(e.m), dt); this.treb = this._rel(2, g(e.t), dt); this.level = this._rel(3, g(e.l), dt);
      for (let i = 0; i < 64; i++) { this.spec[i] = 255 * (i < 10 ? this.bass : i < 36 ? this.mid : this.treb) * (1 - i / 90); this.spec[64 + i] = 128; }
      if (e.play && e.pos >= 0) { const whole = Math.floor(e.pos); if (whole !== this._whole) { this._whole = whole; hit = true; } } // the host's own beat
      else if (this.bass - (this._pb || 0) > .2 && this._clock - this._last > .23) hit = true;
      this._pb = this.bass;
    } else if (bpm > 0) {
      this._bt += dt * bpm / 60; if (this._bt >= 1) { this._bt -= 1; hit = true; }
    }
    if (hit) { this.beat = 1; this.beats++; this._last = this._clock; } else this.beat *= Math.exp(-dt * 7);
    if (!live && !this.linked && !this.hosted) {
      const k = bpm > 0 ? this.beat : 0; this.bass = k * .8; this.level = k * .5; this.mid = this.treb = k * .3;
      for (let i = 0; i < 64; i++) { this.spec[i] = k * 200 * Math.exp(-i / 14); this.spec[64 + i] = 128; }
    }
  }
}

// MIDI in. Knobs and keys go to onMsg; every note also lights up its channel (env), so each
// channel (drums, bass, vocals...) can drive its own effects. Native apps feed it through window.lightfoldMidi.
export class Midi {
  constructor(onMsg) { this.onMsg = onMsg; this.on = false; this.names = []; this.env = new Float32Array(16); this.pitch = new Float32Array(16); }
  get native() { return !!(window.webkit && window.webkit.messageHandlers && window.webkit.messageHandlers.lightfold); }
  get supported() { return !!navigator.requestMIDIAccess || this.native; }
  feed(st, d1, d2) {
    const type = st & 0xf0, ch = st & 15;
    if (type === 0xb0) this.onMsg({ type: 'cc', ch, num: d1, val: d2 / 127 });
    else if (type === 0x90 && d2 > 0) { this.env[ch] = Math.max(this.env[ch], d2 / 127); this.pitch[ch] = d1 / 127; this.onMsg({ type: 'note', ch, num: d1, val: d2 / 127 }); }
  }
  update(dt) { const k = Math.exp(-dt * 4.5); for (let i = 0; i < 16; i++) this.env[i] *= k; }
  async start() {
    window.lightfoldMidi = (st, d1, d2) => this.feed(st, d1, d2);
    if (this.native) { window.webkit.messageHandlers.lightfold.postMessage({ cmd: 'midiStart' }); this.on = true; return; }
    const acc = await navigator.requestMIDIAccess();
    const hook = () => { this.names = []; for (const inp of acc.inputs.values()) { this.names.push(inp.name); inp.onmidimessage = e => this.feed(e.data[0], e.data[1], e.data[2]); } };
    hook(); acc.onstatechange = hook; this.on = true;
  }
}

// Media files live in the browser's own storage so a project reopens with its videos and images.
export const Store = {
  _db: null,
  db() {
    if (this._db) return this._db;
    return this._db = new Promise((res, rej) => {
      const r = indexedDB.open('lightfold', 1);
      r.onupgradeneeded = () => r.result.createObjectStore('media');
      r.onsuccess = () => res(r.result); r.onerror = () => rej(r.error);
    });
  },
  async tx(mode, fn) {
    const db = await this.db();
    return new Promise((res, rej) => { const t = db.transaction('media', mode); const q = fn(t.objectStore('media')); t.oncomplete = () => res(q.result); t.onerror = () => rej(t.error); });
  },
  put(id, rec) { return this.tx('readwrite', s => s.put(rec, id)); },
  get(id) { return this.tx('readonly', s => s.get(id)); },
  del(id) { return this.tx('readwrite', s => s.delete(id)); },
};

// ---- our own reader for plain (uncompressed) WAV and AIFF ----
const tag = (v, o) => String.fromCharCode(v.getUint8(o), v.getUint8(o + 1), v.getUint8(o + 2), v.getUint8(o + 3));
function ext80(v, o) { // the 80-bit number AIFF keeps its sample rate in
  const e = ((v.getUint8(o) & 0x7f) << 8) | v.getUint8(o + 1), hi = v.getUint32(o + 2), lo = v.getUint32(o + 6);
  return (hi * Math.pow(2, e - 16383 - 31)) + (lo * Math.pow(2, e - 16383 - 63));
}
export function readPcm(bytes, ctx) {
  const v = new DataView(bytes), head = tag(v, 0);
  let ch = 0, rate = 0, bits = 0, float = false, little = true, at = -1, len = 0, frames = 0;
  if (head === 'RIFF' && tag(v, 8) === 'WAVE') {
    for (let o = 12; o + 8 <= v.byteLength;) {
      const id = tag(v, o), size = v.getUint32(o + 4, true);
      if (id === 'fmt ') {
        let fmt = v.getUint16(o + 8, true); ch = v.getUint16(o + 10, true); rate = v.getUint32(o + 12, true); bits = v.getUint16(o + 22, true);
        if (fmt === 0xfffe && size >= 26) fmt = v.getUint16(o + 32, true); // "extensible": the real kind is further in
        if (fmt !== 1 && fmt !== 3) throw new Error('compressed WAV');
        float = fmt === 3;
      } else if (id === 'data') { at = o + 8; len = Math.min(size, v.byteLength - at); }
      o += 8 + size + (size & 1);
    }
  } else if (head === 'FORM' && (tag(v, 8) === 'AIFF' || tag(v, 8) === 'AIFC')) {
    little = false; const aifc = tag(v, 8) === 'AIFC';
    for (let o = 12; o + 8 <= v.byteLength;) {
      const id = tag(v, o), size = v.getUint32(o + 4);
      if (id === 'COMM') {
        ch = v.getUint16(o + 8); frames = v.getUint32(o + 10); bits = v.getUint16(o + 14); rate = ext80(v, o + 16);
        if (aifc) { const c = tag(v, o + 26); if (c === 'sowt') little = true; else if (c === 'fl32' || c === 'FL32') float = true; else if (c === 'fl64' || c === 'FL64') { float = true; bits = 64; } else if (c !== 'NONE') throw new Error('compressed AIFF'); }
      } else if (id === 'SSND') { const off = v.getUint32(o + 8); at = o + 16 + off; len = Math.min(size - 8 - off, v.byteLength - at); }
      o += 8 + size + (size & 1);
    }
  } else throw new Error('not WAV or AIFF');
  const bps = bits / 8;
  if (at < 0 || !ch || !rate || ![1, 2, 3, 4, 8].includes(bps)) throw new Error('unreadable header');
  const n = Math.floor(len / (bps * ch)); if (frames) frames = Math.min(frames, n); else frames = n;
  if (!frames) throw new Error('no sound in file');
  const out = ctx.createBuffer(Math.min(ch, 2), frames, Math.max(8000, Math.min(192000, Math.round(rate))));
  for (let c = 0; c < out.numberOfChannels; c++) {
    const d = out.getChannelData(c);
    for (let i = 0, o = at + c * bps; i < frames; i++, o += bps * ch) {
      d[i] = float ? (bps === 8 ? v.getFloat64(o, little) : v.getFloat32(o, little))
        : bps === 1 ? (head === 'RIFF' ? (v.getUint8(o) - 128) / 128 : v.getInt8(o) / 128)
        : bps === 2 ? v.getInt16(o, little) / 32768
        : bps === 3 ? ((little ? (v.getUint8(o) | v.getUint8(o + 1) << 8 | v.getInt8(o + 2) << 16) : (v.getInt8(o) << 16 | v.getUint8(o + 1) << 8 | v.getUint8(o + 2))) / 8388608)
        : v.getInt32(o, little) / 2147483648;
    }
  }
  out.how = 'own reader';
  return out;
}
