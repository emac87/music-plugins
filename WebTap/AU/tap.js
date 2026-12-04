// Web Tap: runs inside every page (and frame) before the page's own scripts.
// It takes the page's sound before it reaches the speaker and hands it to the plugin.
(function () {
  if (window.__webtap) return;
  window.__webtap = true;
  var handler = window.webkit && window.webkit.messageHandlers && window.webkit.messageHandlers.tap;
  if (!handler) return;
  function post(m) { try { handler.postMessage(m); } catch (e) {} }
  function log(s) { post({ t: 'log', m: String(s) }); }

  // Ask iOS to let this page's (silent) audio mix with the DAW instead of interrupting it.
  try { if (navigator.audioSession) navigator.audioSession.type = 'ambient'; } catch (e) {}

  var AC = window.AudioContext || window.webkitAudioContext;
  if (!AC) { log('no AudioContext in this page'); return; }
  var HOST_SR = window.__webtapSR || 48000;
  var BLOCK = 2048;

  var origConnect = AudioNode.prototype.connect;
  var origDisconnect = AudioNode.prototype.disconnect;
  var taps = new WeakMap();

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
    taps.set(ctx, t);
    setTimeout(function () { if (t.quiet === 99) log('audio engine: ' + ctx.state + ', clock ' + ctx.currentTime.toFixed(2) + 's, no sound yet'); }, 2000);
    return t;
  }

  // Pages that make sound with Web Audio (web synths, games, many players).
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

  // Ordinary <audio> and <video> players.
  var mediaCtx = null;
  function resumeMedia() {
    if (mediaCtx && mediaCtx.state !== 'running') { try { mediaCtx.resume(); } catch (e) {} }
  }
  function hook(el) {
    if (!el || el.__webtapHooked) return;
    el.__webtapHooked = true;
    try {
      if (!mediaCtx) {
        try { mediaCtx = new AC({ sampleRate: HOST_SR }); } catch (e) { mediaCtx = new AC(); }
      }
      var src = mediaCtx.createMediaElementSource(el);
      origConnect.call(src, tapFor(mediaCtx).node);
      el.addEventListener('play', resumeMedia);
      el.addEventListener('playing', resumeMedia);
      resumeMedia();
      log('hooked <' + el.tagName.toLowerCase() + '> ' + (el.currentSrc || el.src || '').slice(0, 80));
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
})();
