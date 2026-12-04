// Audio analysis, MIDI input and media storage.

export class Audio {
  constructor() {
    this.on = false; this.mode = null; this.name = ''; this.bass = this.mid = this.treb = this.level = this.beat = 0;
    this.beats = 0; this.sens = 1; this.spec = new Uint8Array(128).fill(0);
    this.spec.fill(128, 64); this._avg = 0; this._last = 0; this._clock = 0; this._bt = 0; this._m = [.3, .3, .3, .3]; this._prev = new Uint8Array(16);
  }
  // Values sent by the Lightfold Link plugin running in a music app on the same device.
  link(d) { this.ext = { b: d.b || 0, m: d.m || 0, t: d.t || 0, l: d.l || 0, pos: d.pos, play: d.play, at: performance.now() }; }
  get linked() { return !!this.ext && performance.now() - this.ext.at < 600; }
  // each band is measured against its own recent average, so loud, dense music still moves things
  _rel(k, v, dt) { const m = this._m; m[k] += (v - m[k]) * Math.min(1, dt * .7); return Math.max(0, Math.min(1, (.45 + (v - m[k]) * 4.5) * Math.min(1, v * 12) * this.sens)); }
  async devices() {
    if (!navigator.mediaDevices) return [];
    return (await navigator.mediaDevices.enumerateDevices()).filter(d => d.kind === 'audioinput');
  }
  _open() {
    this.stop(); this.ctx = new (window.AudioContext || window.webkitAudioContext)();
    this.an = this.ctx.createAnalyser(); this.an.fftSize = 1024; this.an.smoothingTimeConstant = .55;
    this.f = new Uint8Array(512); this.w = new Uint8Array(1024);
  }
  async start(deviceId) { // microphone or any audio input
    if (!navigator.mediaDevices) throw new Error('this browser gives no audio input here');
    const st = await navigator.mediaDevices.getUserMedia({ audio: { deviceId: deviceId ? { exact: deviceId } : undefined, echoCancellation: false, noiseSuppression: false, autoGainControl: false } });
    this._open(); this.ctx.createMediaStreamSource(st).connect(this.an); this.stream = st; this.on = true; this.mode = 'in';
  }
  async playFile(file) { // a music file, heard through the speakers and analysed
    this._open(); const el = document.createElement('audio'); el.src = URL.createObjectURL(file); el.loop = true;
    this.ctx.createMediaElementSource(el).connect(this.an); this.an.connect(this.ctx.destination);
    this.el = el; this.name = file.name; this.on = true; this.mode = 'file'; await this.ctx.resume(); await el.play();
  }
  stop() {
    if (this.stream) this.stream.getTracks().forEach(t => t.stop());
    if (this.el) { this.el.pause(); URL.revokeObjectURL(this.el.src); }
    if (this.ctx) this.ctx.close();
    this.stream = this.ctx = this.el = null; this.on = false; this.mode = null;
  }
  update(dt, bpm) {
    this._clock += dt; let hit = false;
    const live = this.on && !(this.el && this.el.paused);
    if (live) {
      const f = this.f, w = this.w; this.an.getByteFrequencyData(f); this.an.getByteTimeDomainData(w);
      const raw = (a, b) => { let s = 0; for (let i = a; i < b; i++) s += f[i]; return s / (b - a) / 255; };
      const rel = (k, v) => this._rel(k, v, dt);
      this.bass = rel(0, raw(1, 6)); this.mid = rel(1, raw(6, 45)); this.treb = rel(2, raw(45, 200)); this.level = rel(3, raw(1, 200));
      for (let i = 0; i < 64; i++) { const v = f[1 + Math.floor(Math.pow(i / 63, 1.6) * 150)] / 255; this.spec[i] = Math.min(255, 255 * v * v * this.sens); this.spec[64 + i] = w[i * 16]; }
      let flux = 0; for (let i = 1; i < 8; i++) { const d = f[i] - this._prev[i]; if (d > 0) flux += d; this._prev[i] = f[i]; }
      flux /= 7 * 255; this._avg += (flux - this._avg) * Math.min(1, dt * 1.2);
      if (flux > this._avg * 1.6 + .008 / this.sens && this._clock - this._last > .23) hit = true;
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
    if (!live && !this.linked) {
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
