// Web Tap: runs inside every page (and frame) before the page's own scripts.
// It takes the page's sound before it reaches the speaker and hands it to the plugin.
// Three kinds of sound are covered:
//   1. Web Audio (web synths, games, many players)      -> tapped at the speaker connection
//   2. Plain <audio>/<video> files                       -> routed through Web Audio, then as 1
//   3. Streamed players fed through Media Source (YouTube) -> the audio data is copied on its way
//      into the player, decoded here (WebCodecs), sent to the plugin in step with the player,
//      and the player itself is silenced. iOS will not route these through Web Audio.
// In Broadcast mode (window.__webtapMode === 'broadcast') nothing is tapped: the page plays out
// loud and the phone's broadcast capture picks it up instead.
(function () {
  if (window.__webtap) return;
  window.__webtap = true;
  var handler = window.webkit && window.webkit.messageHandlers && window.webkit.messageHandlers.tap;
  var TESTING = typeof module !== 'undefined' && module.exports;
  if (!handler && !TESTING) return;
  function post(m) { try { if (m.t === 'pcm') { window.__webtapSent = (window.__webtapSent || 0) + 1; window.__webtapSentAt = Date.now(); } handler.postMessage(m); } catch (e) {} }
  function log(s) { post({ t: 'log', m: String(s) }); }

  // ---------- fragmented MP4 reading (used for streamed players) ----------
  function u32(b, o) { return ((b[o] << 24) | (b[o + 1] << 16) | (b[o + 2] << 8) | b[o + 3]) >>> 0; }
  function u16(b, o) { return (b[o] << 8) | b[o + 1]; }
  function typeAt(b, o) { return String.fromCharCode(b[o + 4], b[o + 5], b[o + 6], b[o + 7]); }
  function boxAt(b, o, end) {            // -> {type, start, body, end} or null if the header is incomplete
    if (o + 8 > end) return null;
    var size = u32(b, o), hdr = 8;
    if (size === 1) { if (o + 16 > end) return null; size = u32(b, o + 8) * 4294967296 + u32(b, o + 12); hdr = 16; }
    else if (size === 0) size = end - o;
    return { type: typeAt(b, o), start: o, body: o + hdr, end: o + size, size: size };
  }
  function children(b, start, end, fn) {
    var o = start;
    while (o + 8 <= end) {
      var x = boxAt(b, o, end);
      if (!x || x.size < 8 || x.end > end) break;
      fn(x);
      o = x.end;
    }
  }
  function find(b, start, end, type) {
    var hit = null;
    children(b, start, end, function (x) { if (!hit && x.type === type) hit = x; });
    return hit;
  }
  function descr(b, o) {                 // MPEG-4 descriptor header: tag + variable length
    var tag = b[o++], len = 0, n = 0, c;
    do { c = b[o++]; len = (len << 7) | (c & 0x7f); n++; } while ((c & 0x80) && n < 4);
    return { tag: tag, len: len, body: o };
  }
  // Reads the stream's description (the "init segment"). Returns null if there is no AAC audio track.
  function parseInit(b, moov) {
    var info = null;
    var defaults = {};
    var mvex = find(b, moov.body, moov.end, 'mvex');
    if (mvex) children(b, mvex.body, mvex.end, function (x) {
      if (x.type === 'trex') defaults[u32(b, x.body + 4)] = { dur: u32(b, x.body + 12), size: u32(b, x.body + 16) };
    });
    children(b, moov.body, moov.end, function (trak) {
      if (info || trak.type !== 'trak') return;
      var tkhd = find(b, trak.body, trak.end, 'tkhd');
      var mdia = find(b, trak.body, trak.end, 'mdia'); if (!mdia) return;
      var mdhd = find(b, mdia.body, mdia.end, 'mdhd'); if (!mdhd) return;
      var timescale = b[mdhd.body] === 1 ? u32(b, mdhd.body + 20) : u32(b, mdhd.body + 12);
      var minf = find(b, mdia.body, mdia.end, 'minf'); if (!minf) return;
      var stbl = find(b, minf.body, minf.end, 'stbl'); if (!stbl) return;
      var stsd = find(b, stbl.body, stbl.end, 'stsd'); if (!stsd) return;
      var entry = boxAt(b, stsd.body + 8, stsd.end);
      if (!entry || (entry.type !== 'mp4a' && entry.type !== 'enca')) return;
      var channels = u16(b, entry.body + 16), rate = u16(b, entry.body + 24);
      var esds = find(b, entry.body + 28, entry.end, 'esds'); if (!esds) return;
      var o = esds.body + 4, asc = null, objectType = 0x40;
      var es = descr(b, o);
      if (es.tag !== 3) return;
      o = es.body + 2; var fl = b[o++];
      if (fl & 0x80) o += 2;
      if (fl & 0x40) o += 1 + b[o];
      if (fl & 0x20) o += 2;
      var dc = descr(b, o);
      if (dc.tag !== 4) return;
      objectType = b[dc.body];
      var ds = descr(b, dc.body + 13);
      if (ds.tag === 5) asc = b.slice(ds.body, ds.body + ds.len);
      if (!asc || objectType !== 0x40) return;
      var trackId = tkhd ? (b[tkhd.body] === 1 ? u32(b, tkhd.body + 20) : u32(b, tkhd.body + 12)) : 1;
      info = { timescale: timescale || 44100, channels: channels || 2, rate: rate || 44100, asc: asc,
               audioObject: asc[0] >> 3, defaults: defaults[trackId] || { dur: 0, size: 0 } };
    });
    return info;
  }
  // Reads one piece of the stream (a "moof" and the "mdat" after it). Calls out(time, duration, bytes) per audio frame.
  function parseFragment(b, moof, mdat, info, offsetSeconds, out) {
    children(b, moof.body, moof.end, function (traf) {
      if (traf.type !== 'traf') return;
      var defDur = info.defaults.dur, defSize = info.defaults.size, base = moof.start, dts = 0;
      var tfhd = find(b, traf.body, traf.end, 'tfhd');
      if (tfhd) {
        var f = u32(b, tfhd.body) & 0xffffff, o = tfhd.body + 8;
        if (f & 1) o += 8;                 // absolute file position: not usable here, pieces are self-contained
        if (f & 2) o += 4;
        if (f & 8) { defDur = u32(b, o); o += 4; }
        if (f & 0x10) { defSize = u32(b, o); o += 4; }
      }
      var tfdt = find(b, traf.body, traf.end, 'tfdt');
      if (tfdt) dts = b[tfdt.body] === 1 ? u32(b, tfdt.body + 4) * 4294967296 + u32(b, tfdt.body + 8) : u32(b, tfdt.body + 4);
      var pos = mdat ? mdat.body : moof.end;
      children(b, traf.body, traf.end, function (trun) {
        if (trun.type !== 'trun') return;
        var f = u32(b, trun.body) & 0xffffff, count = u32(b, trun.body + 4), o = trun.body + 8;
        if (f & 1) { pos = base + (u32(b, o) | 0); o += 4; }
        if (f & 4) o += 4;
        for (var i = 0; i < count; i++) {
          var dur = defDur, size = defSize;
          if (f & 0x100) { dur = u32(b, o); o += 4; }
          if (f & 0x200) { size = u32(b, o); o += 4; }
          if (f & 0x400) o += 4;
          if (f & 0x800) o += 4;
          if (size > 0 && pos + size <= b.length) out(dts / info.timescale + offsetSeconds, dur / info.timescale, b.slice(pos, pos + size));
          pos += size; dts += dur;
        }
      });
    });
  }
  // Takes the stream in whatever pieces the page hands over and emits whole audio frames.
  function Demuxer(onInfo, onSample) {
    this.acc = new Uint8Array(0); this.info = null; this.onInfo = onInfo; this.onSample = onSample;
  }
  Demuxer.prototype.reset = function () { this.acc = new Uint8Array(0); };
  Demuxer.prototype.push = function (bytes, offsetSeconds) {
    var a = new Uint8Array(this.acc.length + bytes.length);
    a.set(this.acc, 0); a.set(bytes, this.acc.length);
    var o = 0, end = a.length;
    for (;;) {
      var x = boxAt(a, o, end);
      if (!x) break;
      if (x.size < 8 || x.size > 268435456 || !/^[a-zA-Z0-9 ]{4}$/.test(x.type)) { o = end; break; }   // not at a box edge: drop
      if (x.end > end) break;                                    // wait for the rest
      if (x.type === 'moov') {
        var info = parseInit(a, x);
        if (info) { this.info = info; this.onInfo(info); }
      } else if (x.type === 'moof') {
        var next = boxAt(a, x.end, end);
        if (!next || next.end > end) break;                      // wait for its data
        if (this.info) parseFragment(a, x, next.type === 'mdat' ? next : null, this.info, offsetSeconds, this.onSample);
        o = next.type === 'mdat' ? next.end : x.end;
        continue;
      }
      o = x.end;
    }
    this.acc = a.slice(o);
  };
  if (TESTING) { module.exports = { Demuxer: Demuxer }; return; }

  // Ask iOS to let this page's audio mix with the DAW instead of interrupting it.
  try { if (navigator.audioSession) navigator.audioSession.type = 'ambient'; } catch (e) {}

  // Keep playing when the plugin window is closed: the page is told it is always on screen,
  // and a player that iOS pauses for being out of sight is started again.
  var nativePlay = HTMLMediaElement.prototype.play;
  var lastGesture = 0;
  ['touchend', 'click', 'keydown'].forEach(function (ev) {
    document.addEventListener(ev, function () { lastGesture = Date.now(); }, true);
  });
  (function stayAwake() {
    var realHidden = null;
    try {
      realHidden = Object.getOwnPropertyDescriptor(Document.prototype, 'hidden');
      Object.defineProperty(document, 'hidden', { configurable: true, get: function () { return false; } });
      Object.defineProperty(document, 'visibilityState', { configurable: true, get: function () { return 'visible'; } });
      Object.defineProperty(document, 'webkitHidden', { configurable: true, get: function () { return false; } });
      Object.defineProperty(document, 'webkitVisibilityState', { configurable: true, get: function () { return 'visible'; } });
      document.hasFocus = function () { return true; };
    } catch (e) {}
    function swallow(e) { e.stopImmediatePropagation(); }
    // The page is never told it went out of sight, but the plugin's own bookkeeping is.
    function sight(e) {
      swallow(e);
      try { if (realHidden && window.__webtapWindowMoved) window.__webtapWindowMoved(!!realHidden.get.call(document), true); } catch (x) {}
    }
    ['visibilitychange', 'webkitvisibilitychange'].forEach(function (ev) {
      document.addEventListener(ev, sight, true);
      window.addEventListener(ev, swallow, true);
    });
    window.addEventListener('blur', function (e) { if (e.target === window || e.target === document) swallow(e); }, true);
    // What the plugin last said about its window, and a record of what happened while it was closed
    // (shown in the status line when the window comes back, so problems can be read off the phone).
    var closed = false, movedAt = 0, lastPause = null, stuck = [], lastBeat = Date.now();
    var rep = null;
    function restart(el) {
      try {
        if (el.paused && !el.ended) {
          if (rep) rep.tries++;
          var r = nativePlay.call(el);
          if (r && r.catch) r.catch(function (e) { if (rep) rep.refused = (e && e.name) || 'refused'; });
        }
      } catch (x) {}
    }
    function hold(el) { if (stuck.indexOf(el) < 0) stuck.push(el); }
    // The plugin calls this when its window opens (false) or closes (true). iOS may pause a video player whose
    // page is off screen; anything paused that way (not by a touch) is started again, and kept going while closed.
    var sceneClosed = false, pageHidden = false;
    window.__webtapWindowMoved = function (flag, fromPage) {
      if (fromPage) pageHidden = !!flag; else sceneClosed = !!flag;
      var isClosed = sceneClosed || pageHidden;
      var now = Date.now();
      if (isClosed && !closed) rep = { t0: now, stall: 0, pauses: 0, tries: 0, refused: '', sent0: window.__webtapSent || 0, hid: false, ctx: '' };
      if (!isClosed && closed && rep) {
        var secs = Math.round((now - rep.t0) / 1000), sent = (window.__webtapSent || 0) - rep.sent0;
        var last = (window.__webtapSentAt || 0) - rep.t0;
        post({ t: 'rep', m: 'While closed ' + secs + ' s: longest stall ' + (rep.stall / 1000).toFixed(1) + ' s, last sound sent at ' +
          (last > 0 ? (last / 1000).toFixed(1) + ' s' : 'none') + ', blocks ' + sent + ', pauses ' + rep.pauses + ', restarts ' + rep.tries +
          (rep.refused ? ' (refused: ' + rep.refused + ')' : '') + ', page ' + (rep.hid ? 'hidden' : 'not hidden') +
          (rep.ctx ? ', audio ' + rep.ctx : '') });
        rep = null;
      }
      closed = !!isClosed;
      if (rep && pageHidden) rep.hid = true;
      movedAt = now;
      if (lastPause && now - lastPause.t < (lastPause.touched ? 1000 : 2500)) { hold(lastPause.el); restart(lastPause.el); }
      try { if (window.__webtapResumeAudio) window.__webtapResumeAudio(); } catch (x) {}
    };
    document.addEventListener('pause', function (e) {
      var el = e.target;
      if (!el || el.ended) return;
      var now = Date.now();
      var touched = now - lastGesture < 1500;
      var moving = now - movedAt < 2500;
      lastPause = { el: el, t: now, touched: touched };
      if (closed) {                       // nobody can touch the page while the window is closed
        if (rep) rep.pauses++;
        hold(el);
        setTimeout(function () { restart(el); }, 150);
        return;
      }
      // Window open: a touch means the user paused it, unless the window has only just come back.
      if (touched && !(moving && lastGesture < movedAt)) return;
      if (!moving) return;
      hold(el);
      setTimeout(function () { restart(el); }, 150);
    }, true);
    document.addEventListener('play', function (e) { var i = stuck.indexOf(e.target); if (i >= 0 && !closed) stuck.splice(i, 1); }, true);
    // Four times a second: note how long the page stalls and what the audio is doing; once a second, keep trying to
    // restart players iOS paused.
    var beats = 0;
    setInterval(function () {
      var now = Date.now(), gap = now - lastBeat;
      lastBeat = now;
      if (rep) {
        if (gap > rep.stall) rep.stall = gap;
        try { var st = window.__webtapCtxState && window.__webtapCtxState(); if (st && st !== 'running' && st !== 'none') rep.ctx = st; } catch (x) {}
      }
      if (++beats % 4) return;
      if (!closed && now - movedAt > 3000) { stuck.length = 0; return; }
      for (var i = stuck.length - 1; i >= 0; i--) {
        var el = stuck[i];
        if (!el.isConnected || el.ended) { stuck.splice(i, 1); continue; }
        if (el.paused) restart(el);
      }
    }, 250);
  })();

  // YouTube's own video ads cannot be blocked like ordinary ads (they come from the same place as the video),
  // so when one is showing: keep it out of the DAW, press Skip as soon as it appears, and hurry it along.
  if (window.__webtapAds && /(^|\.)youtube\.com$/.test(location.hostname)) {
    var wasAd = false;
    setInterval(function () {
      try {
        var player = document.querySelector('.html5-video-player, #movie_player');
        var video = document.querySelector('video');
        var ad = !!(player && player.classList.contains('ad-showing'));
        window.__webtapAdNow = ad;
        if (ad) {
          var skip = document.querySelector('.ytp-ad-skip-button, .ytp-ad-skip-button-modern, .ytp-skip-ad-button, .ytp-ad-skip-button-container button');
          if (skip) skip.click();
          if (video && isFinite(video.duration) && video.duration > 0 && video.playbackRate < 8) video.playbackRate = 16;
        } else if (wasAd && video && video.playbackRate > 2) {
          video.playbackRate = 1;
        }
        wasAd = ad;
      } catch (e) {}
    }, 400);
  }
  if (window.__webtapMode === 'broadcast') return;

  var AC = window.AudioContext || window.webkitAudioContext;
  if (!AC) { log('no AudioContext in this page'); return; }
  var HOST_SR = window.__webtapSR || 48000;
  var BLOCK = 2048;

  var origConnect = AudioNode.prototype.connect;
  var origDisconnect = AudioNode.prototype.disconnect;
  var taps = new WeakMap();
  var pulse = function () {};            // set by the streamed-player part; called on every audio block

  function toBase64(f32) {
    var u8 = new Uint8Array(f32.buffer, f32.byteOffset, f32.byteLength);
    var s = '', CH = 0x8000;
    for (var i = 0; i < u8.length; i += CH) s += String.fromCharCode.apply(null, u8.subarray(i, i + CH));
    return btoa(s);
  }

  // One tap per AudioContext: everything headed for the speaker goes through it instead.
  function tapFor(ctx) {
    var t = taps.get(ctx);
    if (t) return t;
    var node = ctx.createScriptProcessor(BLOCK, 2, 2);
    t = { node: node, id: Math.random().toString(36).slice(2), quiet: 99 };
    node.onaudioprocess = function (e) {
      pulse();
      var ib = e.inputBuffer;
      var L = ib.getChannelData(0);
      var R = ib.numberOfChannels > 1 ? ib.getChannelData(1) : L;
      var n = L.length, out = new Float32Array(n * 2), peak = 0;
      for (var i = 0; i < n; i++) {
        var l = L[i], r = R[i];
        var a = l < 0 ? -l : l, b = r < 0 ? -r : r;
        if (a > peak) peak = a;
        if (b > peak) peak = b;
        out[2 * i] = l; out[2 * i + 1] = r;
      }
      // The output buffer is left untouched (silence), so nothing reaches the speaker.
      if (peak > 0.00001) t.quiet = 0; else t.quiet++;
      if (t.quiet < 8) post({ t: 'pcm', id: t.id, sr: ctx.sampleRate, d: toBase64(out) });
    };
    origConnect.call(node, ctx.destination);
    // iOS freezes a page that is off screen unless it is playing sound out loud. The tapped sound never reaches the
    // speaker, so a tone far too quiet and too low to hear is played instead; it keeps the page running with the
    // plugin window closed.
    try {
      var hum = ctx.createOscillator(), level = ctx.createGain();
      hum.frequency.value = 20; level.gain.value = 0.00003;
      origConnect.call(hum, level); origConnect.call(level, ctx.destination);
      hum.start();
    } catch (x) {}
    taps.set(ctx, t);
    return t;
  }

  // 1. Pages that make sound with Web Audio.
  AudioNode.prototype.connect = function (dest) {
    if (dest instanceof AudioDestinationNode) {
      var args = Array.prototype.slice.call(arguments);
      args[0] = tapFor(dest.context).node;
      origConnect.apply(this, args);
      return dest;
    }
    return origConnect.apply(this, arguments);
  };
  AudioNode.prototype.disconnect = function (dest) {
    if (dest instanceof AudioDestinationNode) {
      var args = Array.prototype.slice.call(arguments);
      args[0] = tapFor(dest.context).node;
      return origDisconnect.apply(this, args);
    }
    return origDisconnect.apply(this, arguments);
  };

  // 2. Ordinary <audio> and <video> files.
  var mediaCtx = null;
  function ensureMediaCtx() {
    if (!mediaCtx) {
      try { mediaCtx = new AC({ sampleRate: HOST_SR }); } catch (e) { mediaCtx = new AC(); }
      tapFor(mediaCtx);
    }
    return mediaCtx;
  }
  function resumeMedia() {
    if (mediaCtx && mediaCtx.state !== 'running') { try { mediaCtx.resume(); } catch (e) {} }
  }
  window.__webtapResumeAudio = resumeMedia;
  window.__webtapCtxState = function () { return mediaCtx ? mediaCtx.state : 'none'; };
  var streamUrls = {};                   // blob: address -> the Media Source behind it
  function streamOf(el) {
    try {
      if (el.srcObject && el.srcObject.__webtapStream) return el.srcObject;
      var u = el.currentSrc || el.src || '';
      if (streamUrls[u]) return streamUrls[u];
      var kids = el.querySelectorAll ? el.querySelectorAll('source') : [];
      for (var i = 0; i < kids.length; i++) if (streamUrls[kids[i].src]) return streamUrls[kids[i].src];
    } catch (e) {}
    return null;
  }
  function kindOf(el) {                  // 'none' (nothing loaded yet), 'stream', 'hls' or 'file'
    if (streamOf(el)) return 'stream';
    var u = el.currentSrc || el.src || '';
    if (!u && !el.srcObject) {
      var s = el.querySelector && el.querySelector('source');
      if (!s) return 'none';
      u = s.src || '';
    }
    if (el.srcObject) return 'other';
    if (/\.m3u8(\?|#|$)/i.test(u) || /mpegurl/i.test((el.querySelector && el.querySelector('source') || {}).type || '')) return 'hls';
    return 'file';
  }
  var hlsWarned = false;
  function hook(el) {
    if (!el || el.__webtapHooked) return;
    var kind = kindOf(el);
    if (kind === 'none') return;         // look again when it starts playing
    if (kind === 'stream') { el.__webtapHooked = true; return; }   // handled by part 3
    if (kind === 'hls' || kind === 'other') {
      el.__webtapHooked = true;
      if (!hlsWarned) { hlsWarned = true; log('This player is a live stream type iOS will not hand over. Switch to Broadcast to capture it.'); }
      return;
    }
    el.__webtapHooked = true;
    try {
      var ctx = ensureMediaCtx();
      var src = ctx.createMediaElementSource(el);
      origConnect.call(src, tapFor(ctx).node);
      el.addEventListener('play', resumeMedia);
      el.addEventListener('playing', resumeMedia);
      resumeMedia();
      log('Player found: file');
    } catch (e) { log('could not hook player: ' + e); }
  }
  function scan(root) {
    try {
      var list = (root || document).querySelectorAll('audio,video');
      for (var i = 0; i < list.length; i++) hook(list[i]);
    } catch (e) {}
  }
  var origPlay = HTMLMediaElement.prototype.play;
  HTMLMediaElement.prototype.play = function () {
    hook(this);
    resumeMedia();
    return origPlay.apply(this, arguments);
  };
  document.addEventListener('playing', function (e) { hook(e.target); }, true);
  document.addEventListener('loadedmetadata', function (e) { hook(e.target); }, true);
  try {
    new MutationObserver(function (muts) {
      for (var i = 0; i < muts.length; i++) {
        var added = muts[i].addedNodes;
        for (var j = 0; j < added.length; j++) {
          var nd = added[j];
          if (nd.nodeType !== 1) continue;
          if (nd.tagName === 'AUDIO' || nd.tagName === 'VIDEO') hook(nd);
          else if (nd.querySelectorAll) scan(nd);
        }
      }
    }).observe(document, { childList: true, subtree: true });
  } catch (e) {}
  document.addEventListener('DOMContentLoaded', function () { scan(); });
  // A touch anywhere lets a paused audio engine start (iOS wants a touch first).
  ['touchend', 'click', 'keydown'].forEach(function (ev) {
    document.addEventListener(ev, resumeMedia, true);
  });

  // 3. Streamed players (Media Source), e.g. YouTube.
  var canDecode = typeof AudioDecoder === 'function' && typeof EncodedAudioChunk === 'function';
  var players = [];                      // one per Media Source that carries AAC audio
  var mutedGet = null, mutedSet = null;
  (function shadowMute() {
    // While a player is tapped its real output is muted, but the page still sees its own mute setting.
    var d = Object.getOwnPropertyDescriptor(HTMLMediaElement.prototype, 'muted');
    if (!d || !d.get || !d.set) return;
    mutedGet = d.get; mutedSet = d.set;
    Object.defineProperty(HTMLMediaElement.prototype, 'muted', {
      configurable: true, enumerable: d.enumerable,
      get: function () { return this.__webtapTapped ? !!this.__webtapMuted : mutedGet.call(this); },
      set: function (v) { if (this.__webtapTapped) this.__webtapMuted = !!v; else mutedSet.call(this, v); }
    });
  })();
  // Test aid: an address ending in #webtap-unmute keeps the page's players unmuted (YouTube starts muted when nobody taps).
  if (/webtap-unmute/.test(location.hash)) setInterval(function () {
    var v = document.querySelectorAll('video,audio');
    for (var i = 0; i < v.length; i++) { try { v[i].muted = false; } catch (x) {} }
  }, 500);
  function silence(el) {
    if (el.__webtapTapped || !mutedSet) return;
    el.__webtapMuted = mutedGet.call(el);
    el.__webtapTapped = true;
    mutedSet.call(el, true);
  }
  function unsilence(el) {
    if (!el || !el.__webtapTapped) return;
    el.__webtapTapped = false;
    mutedSet.call(el, !!el.__webtapMuted);
  }

  function Player(ms) {
    var P = this;
    P.ms = ms; P.id = 'ms' + Math.random().toString(36).slice(2);
    P.samples = [];                      // encoded audio frames in time order: {t, d, data}
    P.info = null; P.el = null; P.decoder = null; P.failed = false;
    P.fed = 0;                           // index of the next frame to give the decoder
    P.pcm = [];                          // decoded sound waiting to be sent: {t, sr, n, L, R}
    P.pos = null;                        // media time (seconds) up to which sound has been sent
    P.announced = false;
  }
  Player.prototype.addSample = function (t, d, data) {
    var s = this.samples, n = s.length, item = { t: t, d: d, data: data };
    if (!n || t > s[n - 1].t + 0.0005) { s.push(item); }
    else {
      var lo = 0, hi = n;
      while (lo < hi) { var mid = (lo + hi) >> 1; if (s[mid].t < t - 0.0005) lo = mid + 1; else hi = mid; }
      if (lo < n && Math.abs(s[lo].t - t) <= 0.0005) s[lo] = item; else { s.splice(lo, 0, item); if (lo < this.fed) this.fed++; }
    }
    if (s.length > 40000) { var cut = Math.min(8000, Math.max(0, this.fed - 200)); s.splice(0, cut); this.fed -= cut; }
  };
  Player.prototype.startDecoder = function () {
    var P = this;
    try { if (P.decoder && P.decoder.state !== 'closed') P.decoder.close(); } catch (e) {}
    P.decoder = new AudioDecoder({
      output: function (ad) {
        try {
          var n = ad.numberOfFrames, ch = ad.numberOfChannels;
          var L = new Float32Array(n), R = L;
          ad.copyTo(L, { planeIndex: 0, format: 'f32-planar' });
          if (ch > 1) { R = new Float32Array(n); ad.copyTo(R, { planeIndex: 1, format: 'f32-planar' }); }
          P.pcm.push({ t: ad.timestamp / 1e6, sr: ad.sampleRate, n: n, L: L, R: R });
        } catch (e) { P.fail('could not read decoded sound: ' + e); }
        try { ad.close(); } catch (e) {}
      },
      error: function (e) { P.fail('decoder stopped: ' + e); }
    });
    var name = 'mp4a.40.' + (P.info.audioObject || 2);
    P.decoder.configure({ codec: name, sampleRate: P.info.rate, numberOfChannels: P.info.channels, description: P.info.asc });
  };
  Player.prototype.fail = function (why) {
    if (this.failed) return;
    this.failed = true;
    unsilence(this.el);
    log('Stream tap failed (' + why + '). Switch to Broadcast to capture this page.');
  };
  Player.prototype.seekTo = function (now) {
    var P = this, s = P.samples;
    P.pcm = []; P.pos = now;
    P.startDecoder();
    var lo = 0, hi = s.length;
    while (lo < hi) { var mid = (lo + hi) >> 1; if (s[mid].t + s[mid].d <= now) lo = mid + 1; else hi = mid; }
    P.fed = Math.max(0, lo - 2);         // start a little early so the decoder is warmed up
  };
  Player.prototype.tick = function () {
    var P = this;
    if (P.failed || !P.info) return;
    if (!P.el || !P.el.isConnected || streamOf(P.el) !== P.ms) {
      P.el = null;
      var list = document.querySelectorAll('audio,video');
      for (var i = 0; i < list.length; i++) if (streamOf(list[i]) === P.ms) { P.el = list[i]; break; }
      if (!P.el && P.detached && streamOf(P.detached) === P.ms) P.el = P.detached;
      if (!P.el) return;
    }
    var el = P.el;
    silence(el);
    if (!P.announced) { P.announced = true; log('Player found: stream (decoding it for the DAW)'); }
    if (el.paused || el.seeking || el.readyState < 3) return;
    if (window.__webtapAdNow || el.playbackRate > 2) { P.pos = null; return; }   // an ad is being hurried past: send nothing
    var now = el.currentTime, target = now + 0.15;
    if (P.pos === null || P.pos < now - 0.12 || P.pos > now + 0.8) P.seekTo(now);
    // Keep about a second decoded ahead.
    var s = P.samples;
    try {
      while (P.fed < s.length && s[P.fed].t < target + 1.0 && P.decoder.decodeQueueSize < 24) {
        var f = s[P.fed++];
        P.decoder.decode(new EncodedAudioChunk({ type: 'key', timestamp: Math.round(f.t * 1e6), duration: Math.round(f.d * 1e6), data: f.data }));
      }
    } catch (e) { P.fail('could not decode: ' + e); return; }
    var gain = el.__webtapMuted ? 0 : el.volume;
    while (P.pcm.length) {
      var c = P.pcm[0], cEnd = c.t + c.n / c.sr;
      if (cEnd <= P.pos + 0.0001) { P.pcm.shift(); continue; }
      if (c.t > target) break;
      if (c.t > P.pos + 0.02) P.pos = c.t;                     // a hole in the stream: skip over it
      var i0 = Math.max(0, Math.round((P.pos - c.t) * c.sr));
      var i1 = Math.min(c.n, Math.round((target - c.t) * c.sr));
      if (i1 <= i0) break;
      var out = new Float32Array((i1 - i0) * 2);
      for (var k = i0, j = 0; k < i1; k++) { out[j++] = c.L[k] * gain; out[j++] = c.R[k] * gain; }
      post({ t: 'pcm', id: P.id, sr: c.sr, d: toBase64(out) });
      P.lastSent = performance.now();
      P.pos = c.t + i1 / c.sr;
      if (i1 >= c.n) P.pcm.shift(); else break;
    }
  };

  var lastPulse = 0;
  pulse = function () {
    if (!players.length) return;
    var t = performance.now();
    if (t - lastPulse < 12) return;
    lastPulse = t;
    for (var i = 0; i < players.length; i++) { try { players[i].tick(); } catch (e) { players[i].fail(e); } }
    // If a streamed player is not sending anything, say where it is stuck (helps when reporting a problem).
    if (t - lastReport > 2500) {
      lastReport = t;
      var P = players[players.length - 1];
      if (P && !P.failed && t - (P.lastSent || 0) > 2500) {
        var el = P.el;
        log('stream: ' + (P.info ? 'format ok' : 'no format yet') + ', frames ' + P.samples.length + ', decoded ' + P.pcm.length +
            (el ? ', player ' + (el.paused ? 'paused' : 'playing') + ' ready ' + el.readyState + ' at ' + el.currentTime.toFixed(1) + 's' : ', player not found') +
            (P.decoder ? ', decoder ' + P.decoder.state : ''));
      }
    }
  };
  var lastReport = 0;
  setInterval(function () { pulse(); }, 25);

  // Replaces a method wherever it really lives. On iPhone only the "Managed" kinds are visible to pages,
  // but their methods sit on a hidden parent, so walk up until the owner is found. Each owner is patched once.
  function patchOwn(Ctor, name, make) {
    try {
      var proto = Ctor && Ctor.prototype;
      while (proto && !Object.prototype.hasOwnProperty.call(proto, name)) proto = Object.getPrototypeOf(proto);
      if (!proto) return;
      var mark = '__webtapPatched_' + name;
      if (Object.prototype.hasOwnProperty.call(proto, mark)) return;
      Object.defineProperty(proto, mark, { value: true });
      var orig = proto[name];
      proto[name] = make(orig);
    } catch (e) {}
  }
  var streamWarned = false;
  [window.MediaSource, window.ManagedMediaSource].forEach(function (MS) {
    if (!MS) return;
    // Ask sites for AAC rather than Opus, so there is one format to decode.
    try {
      var its = MS.isTypeSupported;
      if (its) MS.isTypeSupported = function (type) {
        if (/opus|vorbis|audio\/webm/i.test(String(type))) return false;
        return its.apply(this, arguments);
      };
    } catch (e) {}
    patchOwn(MS, 'addSourceBuffer', function (orig) {
      return function (type) {
        var sb = orig.apply(this, arguments);
        try {
          this.__webtapStream = true;
          var mime = String(type);
          if (/mp4a/i.test(mime) && !/avc|hvc|hev|vp0|av01/i.test(mime)) {
            if (!canDecode) { if (!streamWarned) { streamWarned = true; log('This player is a stream and this iOS cannot decode it in the page. Switch to Broadcast.'); } }
            else {
              var P = new Player(this);
              players.push(P);
              if (players.length > 6) players.shift();
              ensureMediaCtx(); resumeMedia();     // keeps a steady beat going for sending the sound
              sb.__webtapDemux = new Demuxer(function (info) { P.info = info; P.pos = null; }, function (t, d, data) { P.addSample(t, d, data); });
            }
          } else if (/mp4a|opus|vorbis/i.test(mime) && !streamWarned) {
            streamWarned = true;
            log('This player mixes sound and picture in one stream, which Web Tap cannot split yet. Switch to Broadcast.');
          }
        } catch (e) {}
        return sb;
      };
    });
  });
  [window.SourceBuffer, window.ManagedSourceBuffer].forEach(function (SB) {
    patchOwn(SB, 'appendBuffer', function (orig) {
      return function (data) {
        var d = this.__webtapDemux;
        if (d) {
          try {
            var bytes = data instanceof ArrayBuffer ? new Uint8Array(data) : new Uint8Array(data.buffer, data.byteOffset, data.byteLength);
            d.push(bytes, this.timestampOffset || 0);
          } catch (e) { log('stream read problem: ' + e); }
        }
        return orig.apply(this, arguments);
      };
    });
    patchOwn(SB, 'abort', function (orig) {
      return function () { if (this.__webtapDemux) this.__webtapDemux.reset(); return orig.apply(this, arguments); };
    });
  });
  try {
    var origCreate = URL.createObjectURL;
    URL.createObjectURL = function (obj) {
      var u = origCreate.apply(this, arguments);
      try { if (obj && obj.__webtapStream !== undefined || (window.MediaSource && obj instanceof window.MediaSource) || (window.ManagedMediaSource && obj instanceof window.ManagedMediaSource)) { obj.__webtapStream = true; streamUrls[u] = obj; } } catch (e) {}
      return u;
    };
  } catch (e) {}
  // Players made in script and never added to the page (new Audio()) are remembered when they play.
  document.addEventListener('playing', function (e) {
    for (var i = 0; i < players.length; i++) if (streamOf(e.target) === players[i].ms) players[i].detached = e.target;
  }, true);
  var origPlay2 = HTMLMediaElement.prototype.play;
  HTMLMediaElement.prototype.play = function () {
    var ms = streamOf(this);
    if (ms) for (var i = 0; i < players.length; i++) if (players[i].ms === ms) players[i].detached = this;
    return origPlay2.apply(this, arguments);
  };
})();
