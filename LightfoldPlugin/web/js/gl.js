import { PRELUDE, POSTLUDE, visById } from './visuals.js';

const cr = (a, b, c, d, t) => .5 * ((2 * b) + (-a + c) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (-a + 3 * b - 3 * c + d) * t * t * t);

// Map (u,v) in the surface's own 0..1 space to output space, through its warp grid.
export function evalWarp(s, u, v) {
  const C = s.cols, R = s.rows, P = s.pts;
  if (C === 1 && R === 1) {
    const [x0, y0] = P[0], [x1, y1] = P[1], [x3, y3] = P[2], [x2, y2] = P[3];
    const dx1 = x1 - x2, dx2 = x3 - x2, sx = x0 - x1 + x2 - x3;
    const dy1 = y1 - y2, dy2 = y3 - y2, sy = y0 - y1 + y2 - y3;
    const den = dx1 * dy2 - dx2 * dy1;
    if (Math.abs(den) > 1e-9) {
      const g = (sx * dy2 - dx2 * sy) / den, h = (dx1 * sy - sx * dy1) / den;
      const w = g * u + h * v + 1;
      if (Math.abs(w) > 1e-6) return [((x1 - x0 + g * x1) * u + (x3 - x0 + h * x3) * v + x0) / w, ((y1 - y0 + g * y1) * u + (y3 - y0 + h * y3) * v + y0) / w];
    }
    const ax = x0 + (x1 - x0) * u, ay = y0 + (y1 - y0) * u, bx = x3 + (x2 - x3) * u, by = y3 + (y2 - y3) * u;
    return [ax + (bx - ax) * v, ay + (by - ay) * v];
  }
  const G = (r, c) => {
    const cc = Math.max(0, Math.min(C, c)), rr = Math.max(0, Math.min(R, r));
    const p = P[rr * (C + 1) + cc];
    if (c >= 0 && c <= C && r >= 0 && r <= R) return p;
    let x = p[0], y = p[1], q;
    if (c < 0) { q = P[rr * (C + 1) + 1]; x += p[0] - q[0]; y += p[1] - q[1]; }
    if (c > C) { q = P[rr * (C + 1) + C - 1]; x += p[0] - q[0]; y += p[1] - q[1]; }
    if (r < 0) { q = P[(C + 1) + cc]; x += p[0] - q[0]; y += p[1] - q[1]; }
    if (r > R) { q = P[(R - 1) * (C + 1) + cc]; x += p[0] - q[0]; y += p[1] - q[1]; }
    return [x, y];
  };
  const fu = u * C, i = Math.min(C - 1, Math.floor(fu)), tu = fu - i;
  const fv = v * R, j = Math.min(R - 1, Math.floor(fv)), tv = fv - j;
  const xs = [], ys = [];
  for (let k = -1; k <= 2; k++) {
    const a = G(j + k, i - 1), b = G(j + k, i), c = G(j + k, i + 1), d = G(j + k, i + 2);
    xs.push(cr(a[0], b[0], c[0], d[0], tu)); ys.push(cr(a[1], b[1], c[1], d[1], tu));
  }
  return [cr(xs[0], xs[1], xs[2], xs[3], tv), cr(ys[0], ys[1], ys[2], ys[3], tv)];
}

// Change the number of grid cells while keeping the current shape.
export function resampleGrid(s, cols, rows) {
  const pts = [];
  for (let r = 0; r <= rows; r++) for (let c = 0; c <= cols; c++) pts.push(evalWarp(s, c / cols, r / rows));
  s.cols = cols; s.rows = rows; s.pts = pts;
}

export const hex = h => { const n = parseInt(h.slice(1), 16); return [(n >> 16 & 255) / 255, (n >> 8 & 255) / 255, (n & 255) / 255]; };

// ---------- 3D objects ----------
// A 3D object is a mesh (corners in 3D, picture coordinates, triangles) plus a camera that says where each
// 3D point lands in the projector picture. The camera is worked out from points the user pins onto the real thing.
const enc = ta => { const b = new Uint8Array(ta.buffer, ta.byteOffset, ta.byteLength); let s = ''; for (let i = 0; i < b.length; i += 8192) s += String.fromCharCode.apply(null, b.subarray(i, i + 8192)); return btoa(s); };
const dec = (str, T) => { const s = atob(str), b = new Uint8Array(s.length); for (let i = 0; i < s.length; i++) b[i] = s.charCodeAt(i); return new T(b.buffer); };
export const packGeo = g => ({ v: enc(g.v), uv: enc(g.uv), i: enc(g.i), keys: g.keys });
export const unpackGeo = d => ({ v: dec(d.v, Float32Array), uv: dec(d.uv, Float32Array), i: dec(d.i, Uint16Array), keys: d.keys });

// Ready-made shapes. dims = width, height, depth (any units; only the proportions matter).
export function primGeo(type, dims) {
  const m = Math.max(dims[0], dims[1], dims[2]) || 1, w = dims[0] / m / 2, hh = dims[1] / m / 2, d = dims[2] / m / 2;
  const v = [], uv = [], ix = [], keys = [];
  if (type === 'cyl' || type === 'sphere') {
    const N = 40, M = type === 'sphere' ? 20 : 1;
    for (let j = 0; j <= M; j++) for (let i = 0; i <= N; i++) {
      const a = i / N * Math.PI * 2, t = j / M;
      if (type === 'sphere') { const ph = t * Math.PI; v.push(-Math.sin(a) * Math.sin(ph) * w, Math.cos(ph) * hh, Math.cos(a) * Math.sin(ph) * d); }
      else v.push(-Math.sin(a) * w, hh - t * 2 * hh, Math.cos(a) * d);
      uv.push(1 - i / N, t);
    }
    for (let j = 0; j < M; j++) for (let i = 0; i < N; i++) { const a = j * (N + 1) + i, b = a + 1, c = a + N + 1, e = c + 1; ix.push(a, c, b, b, c, e); }
    if (type === 'cyl') {
      for (const top of [1, -1]) { // the flat ends show the picture as a disc
        const c0 = v.length / 3; v.push(0, top * hh, 0); uv.push(.5, .5);
        for (let i = 0; i <= N; i++) { const a = i / N * Math.PI * 2; v.push(-Math.sin(a) * w, top * hh, Math.cos(a) * d); uv.push(.5 - Math.sin(a) * .5, .5 - Math.cos(a) * .5 * top); }
        for (let i = 0; i < N; i++) ix.push(c0, c0 + 1 + i, c0 + 2 + i);
      }
      for (const y of [hh, -hh]) for (const a of [0, 1, 2, 3]) keys.push([-Math.sin(a * Math.PI / 2) * w, y, Math.cos(a * Math.PI / 2) * d]);
    } else keys.push([0, hh, 0], [0, -hh, 0], [w, 0, 0], [-w, 0, 0], [0, 0, d], [0, 0, -d], [w * .707, 0, d * .707], [-w * .707, 0, d * .707]);
  } else {
    // box: every side shows the whole picture
    const F = [[[-1, 1, 1], [1, 1, 1], [-1, -1, 1], [1, -1, 1]], [[1, 1, 1], [1, 1, -1], [1, -1, 1], [1, -1, -1]], [[1, 1, -1], [-1, 1, -1], [1, -1, -1], [-1, -1, -1]],
    [[-1, 1, -1], [-1, 1, 1], [-1, -1, -1], [-1, -1, 1]], [[-1, 1, -1], [1, 1, -1], [-1, 1, 1], [1, 1, 1]], [[-1, -1, 1], [1, -1, 1], [-1, -1, -1], [1, -1, -1]]];
    F.forEach((f, n) => { f.forEach((c, k) => { v.push(c[0] * w, c[1] * hh, c[2] * d); uv.push(k % 2, k < 2 ? 0 : 1); }); const a = n * 4; ix.push(a, a + 2, a + 1, a + 1, a + 2, a + 3); });
    for (const x of [-1, 1]) for (const y of [1, -1]) for (const z of [1, -1]) keys.push([x * w, y * hh, z * d]);
  }
  return { v: new Float32Array(v), uv: new Float32Array(uv), i: new Uint16Array(ix), keys };
}

// Centres a loaded model, scales it to fit a unit cube, gives it picture coordinates if it has none,
// and picks well-spread corners to use as pin points.
function finishGeo(pos, uvIn, idx) {
  if (!uvIn && idx.length <= 65535) {
    // no picture coordinates in the file: give every triangle its own corners and lay the picture on it from the side it faces most
    const lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9];
    for (let i = 0; i < pos.length; i++) { const k = i % 3; if (pos[i] < lo[k]) lo[k] = pos[i]; if (pos[i] > hi[k]) hi[k] = pos[i]; }
    const np = [], nu = [], ni = [], rel = (p, k) => (p[k] - lo[k]) / ((hi[k] - lo[k]) || 1);
    for (let t = 0; t < idx.length; t += 3) {
      const c = [0, 1, 2].map(j => [pos[idx[t + j] * 3], pos[idx[t + j] * 3 + 1], pos[idx[t + j] * 3 + 2]]), e1 = c[1].map((v, k) => v - c[0][k]), e2 = c[2].map((v, k) => v - c[0][k]);
      const nx = Math.abs(e1[1] * e2[2] - e1[2] * e2[1]), ny = Math.abs(e1[2] * e2[0] - e1[0] * e2[2]), nz = Math.abs(e1[0] * e2[1] - e1[1] * e2[0]);
      for (const p of c) { np.push(p[0], p[1], p[2]); if (ny >= nx && ny >= nz) nu.push(rel(p, 0), rel(p, 2)); else if (nx >= nz) nu.push(rel(p, 2), 1 - rel(p, 1)); else nu.push(rel(p, 0), 1 - rel(p, 1)); ni.push(ni.length); }
    }
    pos = np; uvIn = new Float32Array(nu); idx = ni;
  }
  const n = pos.length / 3; if (!n || !idx.length) throw new Error('No shape found in that file.');
  if (n > 65535) throw new Error('That model has ' + n + ' points; the limit is 65,000. Simplify it first.');
  const lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9];
  for (let i = 0; i < n; i++) for (let k = 0; k < 3; k++) { const x = pos[i * 3 + k]; if (x < lo[k]) lo[k] = x; if (x > hi[k]) hi[k] = x; }
  const sz = Math.max(hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]) || 1, v = new Float32Array(n * 3), uv = new Float32Array(n * 2);
  for (let i = 0; i < n; i++) for (let k = 0; k < 3; k++) v[i * 3 + k] = (pos[i * 3 + k] - (lo[k] + hi[k]) / 2) / sz;
  if (uvIn && uvIn.length >= n * 2) uv.set(uvIn.subarray ? uvIn.subarray(0, n * 2) : uvIn.slice(0, n * 2));
  else for (let i = 0; i < n; i++) { uv[i * 2] = v[i * 3] * sz / ((hi[0] - lo[0]) || 1) + .5; uv[i * 2 + 1] = .5 - v[i * 3 + 1] * sz / ((hi[1] - lo[1]) || 1); } // seen from the front
  // spread-out pin points: start at one extreme corner, then keep taking the point farthest from all taken so far
  const step = Math.max(1, Math.floor(n / 4000)), keys = [], dist = new Float32Array(n).fill(1e9);
  let best = 0, bv = -1e9; for (let i = 0; i < n; i += step) { const q = v[i * 3] + v[i * 3 + 1] + v[i * 3 + 2]; if (q > bv) { bv = q; best = i; } }
  for (let k = 0; k < 10; k++) {
    const c = [v[best * 3], v[best * 3 + 1], v[best * 3 + 2]]; keys.push(c); let far = -1, nb = best;
    for (let i = 0; i < n; i += step) { const dd = (v[i * 3] - c[0]) ** 2 + (v[i * 3 + 1] - c[1]) ** 2 + (v[i * 3 + 2] - c[2]) ** 2; if (dd < dist[i]) dist[i] = dd; if (dist[i] > far) { far = dist[i]; nb = i; } }
    if (far < 1e-6) break; best = nb;
  }
  return { v, uv, i: idx instanceof Uint16Array ? idx : new Uint16Array(idx), keys };
}
function parseOBJ(text) {
  const P = [], T = [], pos = [], uv = [], idx = [], seen = new Map(); let hasUV = false;
  for (const line of text.split('\n')) {
    const t = line.trim().split(/\s+/);
    if (t[0] === 'v') P.push([+t[1], +t[2], +t[3]]);
    else if (t[0] === 'vt') T.push([+t[1], 1 - (+t[2] || 0)]);
    else if (t[0] === 'f') {
      const c = t.slice(1).map(k => {
        let j = seen.get(k); if (j != null) return j;
        const a = k.split('/'), pi = +a[0], ti = +a[1], p = P[pi < 0 ? P.length + pi : pi - 1] || [0, 0, 0], q = ti ? T[ti < 0 ? T.length + ti : ti - 1] : null;
        j = pos.length / 3; pos.push(p[0], p[1], p[2]); if (q) { uv.push(q[0], q[1]); hasUV = true; } else uv.push(0, 0); seen.set(k, j); return j;
      });
      for (let k = 1; k + 1 < c.length; k++) idx.push(c[0], c[k], c[k + 1]);
    }
  }
  return finishGeo(pos, hasUV ? new Float32Array(uv) : null, idx);
}
function parseGLB(buf) {
  const dv = new DataView(buf); if (dv.getUint32(0, true) !== 0x46546C67) throw new Error('Not a GLB file.');
  let off = 12, json = null, bin = null;
  while (off < buf.byteLength) { const len = dv.getUint32(off, true), type = dv.getUint32(off + 4, true); if (type === 0x4E4F534A) json = JSON.parse(new TextDecoder().decode(new Uint8Array(buf, off + 8, len))); else if (type === 0x004E4942) bin = buf.slice(off + 8, off + 8 + len); off += 8 + len; }
  if (!json || !bin) throw new Error('This GLB keeps its data in other files; export it as one self-contained .glb.');
  const read = k => {
    const a = json.accessors[k], bv = json.bufferViews[a.bufferView], n = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4 }[a.type], T = { 5120: Int8Array, 5121: Uint8Array, 5122: Int16Array, 5123: Uint16Array, 5125: Uint32Array, 5126: Float32Array }[a.componentType];
    const base = (bv.byteOffset || 0) + (a.byteOffset || 0), stride = bv.byteStride || T.BYTES_PER_ELEMENT * n, out = new (a.componentType === 5126 ? Float32Array : Uint32Array)(a.count * n), d = new DataView(bin);
    const get = { 5120: 'getInt8', 5121: 'getUint8', 5122: 'getInt16', 5123: 'getUint16', 5125: 'getUint32', 5126: 'getFloat32' }[a.componentType];
    for (let i = 0; i < a.count; i++) for (let c = 0; c < n; c++) out[i * n + c] = d[get](base + i * stride + c * T.BYTES_PER_ELEMENT, true);
    return out;
  };
  const pos = [], uv = [], idx = []; let hasUV = true;
  for (const m of json.meshes || []) for (const pr of m.primitives || []) {
    if (pr.mode != null && pr.mode !== 4) continue;
    const p = read(pr.attributes.POSITION), base = pos.length / 3, t = pr.attributes.TEXCOORD_0 != null ? read(pr.attributes.TEXCOORD_0) : null, n = p.length / 3;
    for (let i = 0; i < p.length; i++) pos.push(p[i]);
    if (t) for (let i = 0; i < n * 2; i++) uv.push(t[i]); else { hasUV = false; for (let i = 0; i < n * 2; i++) uv.push(0); }
    if (pr.indices != null) { const ii = read(pr.indices); for (let i = 0; i < ii.length; i++) idx.push(base + ii[i]); } else for (let i = 0; i < n; i++) idx.push(base + i);
  }
  return finishGeo(pos, hasUV ? new Float32Array(uv) : null, idx);
}
// A built-in model (see models.js): unpack it and lay the picture on it from the front.
export function libGeo(m) {
  const q = dec(m.v, Int16Array), pos = new Float32Array(q.length), uv = new Float32Array(q.length / 3 * 2);
  for (let i = 0; i < q.length; i++) pos[i] = q[i] / 65534;
  for (let i = 0; i < q.length / 3; i++) { uv[i * 2] = pos[i * 3] / m.size[0] + .5; uv[i * 2 + 1] = .5 - pos[i * 3 + 1] / m.size[1]; }
  return finishGeo(pos, uv, dec(m.i, Uint16Array));
}
export async function loadModelFile(file) {
  const name = file.name.toLowerCase();
  if (name.endsWith('.obj')) return parseOBJ(await file.text());
  if (name.endsWith('.glb')) return parseGLB(await file.arrayBuffer());
  throw new Error('Use an .obj or .glb file.');
}

// Cameras are 3 rows of 4 numbers: picture x = row0·X / row2·X, y = row1·X / row2·X (0..1 across the output).
export const project = (P, X) => { const w = P[8] * X[0] + P[9] * X[1] + P[10] * X[2] + P[11]; return [(P[0] * X[0] + P[1] * X[1] + P[2] * X[2] + P[3]) / w, (P[4] * X[0] + P[5] * X[1] + P[6] * X[2] + P[7]) / w, w]; };
// The starting view before anything is pinned: turn and tilt the object, set its size. asp = output height / width.
export function startCam(view, asp) {
  const cy = Math.cos(view.yaw), sy = Math.sin(view.yaw), cp = Math.cos(view.pitch), sp = Math.sin(view.pitch), f = 1.1 * view.size, D = 3;
  // right-handed, like model files: x right, y up, the camera looks down -z at the object 3 units away
  const R = [[cy, 0, sy], [sp * sy, cp, -sp * cy], [-cp * sy, sp, cp * cy]], t = [0, 0, -D], P = [];
  const K = [[asp * f, 0, -.5], [0, -f, -.5], [0, 0, -1]];
  for (let r = 0; r < 3; r++) for (let c = 0; c < 4; c++) { let x = 0; for (let k = 0; k < 3; k++) x += K[r][k] * (c < 3 ? R[k][c] : t[k]); P.push(x); }
  return P;
}
// Applies a flat move/turn/resize of the picture (a = [a,b,tx, c,d,ty]) on top of a camera.
export const affCam = (a, P) => [...[0, 1, 2, 3].map(c => a[0] * P[c] + a[1] * P[4 + c] + a[2] * P[8 + c]), ...[0, 1, 2, 3].map(c => a[3] * P[c] + a[4] * P[4 + c] + a[5] * P[8 + c]), P[8], P[9], P[10], P[11]];
// Best flat move + turn + resize taking points src onto dst (worked out in square pixels; asp = height / width).
export function fitFlat(src, dst, asp) {
  const n = src.length; if (!n) return [1, 0, 0, 0, 1, 0];
  const S = src.map(p => [p[0] / asp, p[1]]), Dd = dst.map(p => [p[0] / asp, p[1]]), mean = a => [a.reduce((t, p) => t + p[0], 0) / n, a.reduce((t, p) => t + p[1], 0) / n], sc = mean(S), dc = mean(Dd);
  let re = 1, im = 0;
  if (n > 1) { let a = 0, b = 0, q = 0; for (let i = 0; i < n; i++) { const x = S[i][0] - sc[0], y = S[i][1] - sc[1], u = Dd[i][0] - dc[0], v = Dd[i][1] - dc[1]; a += x * u + y * v; b += x * v - y * u; q += x * x + y * y; } if (q > 1e-12) { re = a / q; im = b / q; } }
  // in square pixels: p -> dc + (re + i·im)(p - sc); converted back to 0..1 coordinates
  const tx = dc[0] - (re * sc[0] - im * sc[1]), ty = dc[1] - (im * sc[0] + re * sc[1]);
  return [re, -im * asp, tx * asp, im / asp, re, ty];
}
// Smallest eigenvector of a symmetric matrix (Jacobi rotations).
function smallestEig(A, n) {
  const V = Array.from({ length: n }, (_, i) => Array.from({ length: n }, (_, j) => +(i === j)));
  for (let sweep = 0; sweep < 60; sweep++) {
    let off = 0; for (let i = 0; i < n; i++) for (let j = i + 1; j < n; j++) off += A[i][j] * A[i][j]; if (off < 1e-22) break;
    for (let p = 0; p < n; p++) for (let q = p + 1; q < n; q++) {
      if (Math.abs(A[p][q]) < 1e-300) continue;
      const th = (A[q][q] - A[p][p]) / (2 * A[p][q]), t = Math.sign(th || 1) / (Math.abs(th) + Math.sqrt(th * th + 1)), c = 1 / Math.sqrt(t * t + 1), s = t * c;
      for (let k = 0; k < n; k++) { const a = A[k][p], b = A[k][q]; A[k][p] = c * a - s * b; A[k][q] = s * a + c * b; }
      for (let k = 0; k < n; k++) { const a = A[p][k], b = A[q][k]; A[p][k] = c * a - s * b; A[q][k] = s * a + c * b; }
      for (let k = 0; k < n; k++) { const a = V[k][p], b = V[k][q]; V[k][p] = c * a - s * b; V[k][q] = s * a + c * b; }
    }
  }
  let m = 0; for (let i = 1; i < n; i++) if (A[i][i] < A[m][m]) m = i;
  return V.map(r => r[m]);
}
// Works out the projector's camera from 6 or more pinned points (3D point -> spot in the picture). Returns null if it can't.
export function solveCam(X3, x2, asp) {
  const n = X3.length; if (n < 6) return null;
  const c3 = [0, 0, 0], c2 = [0, 0]; for (let i = 0; i < n; i++) { for (let k = 0; k < 3; k++) c3[k] += X3[i][k] / n; c2[0] += x2[i][0] / asp / n; c2[1] += x2[i][1] / n; }
  let d3 = 0, d2 = 0; for (let i = 0; i < n; i++) { d3 += Math.hypot(X3[i][0] - c3[0], X3[i][1] - c3[1], X3[i][2] - c3[2]) / n; d2 += Math.hypot(x2[i][0] / asp - c2[0], x2[i][1] - c2[1]) / n; }
  if (d3 < 1e-9 || d2 < 1e-9) return null; const s3 = Math.sqrt(3) / d3, s2 = Math.SQRT2 / d2;
  const M = Array.from({ length: 12 }, () => new Array(12).fill(0));
  for (let i = 0; i < n; i++) {
    const X = [(X3[i][0] - c3[0]) * s3, (X3[i][1] - c3[1]) * s3, (X3[i][2] - c3[2]) * s3, 1], x = (x2[i][0] / asp - c2[0]) * s2, y = (x2[i][1] - c2[1]) * s2;
    const r1 = [...X, 0, 0, 0, 0, ...X.map(v => -x * v)], r2 = [0, 0, 0, 0, ...X, ...X.map(v => -y * v)];
    for (const r of [r1, r2]) for (let a = 0; a < 12; a++) for (let b = 0; b < 12; b++) M[a][b] += r[a] * r[b];
  }
  const p = smallestEig(M, 12);
  // undo the scaling: P = T2inv · Pn · T3
  const Pn = [p.slice(0, 4), p.slice(4, 8), p.slice(8, 12)].map(r => [r[0] * s3, r[1] * s3, r[2] * s3, r[3] - s3 * (r[0] * c3[0] + r[1] * c3[1] + r[2] * c3[2])]);
  const P = [...Pn[0].map((v, k) => (v / s2 + c2[0] * Pn[2][k]) * asp), ...Pn[1].map((v, k) => v / s2 + c2[1] * Pn[2][k]), ...Pn[2]];
  let pos = 0, err = 0; for (let i = 0; i < n; i++) { const q = project(P, X3[i]); pos += q[2] > 0 ? 1 : -1; err += Math.hypot((q[0] - x2[i][0]) / asp, q[1] - x2[i][1]) / n; }
  if (Math.abs(pos) !== n || !(err < .05)) return null;          // points behind the projector, or a bad fit
  return pos < 0 ? P.map(v => -v) : P;
}
// Where the projector sits, in the object's own units (the object is about 1 across).
export function camCentre(P) {
  const m = [[P[0], P[1], P[2]], [P[4], P[5], P[6]], [P[8], P[9], P[10]]], b = [-P[3], -P[7], -P[11]];
  const det = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
  if (Math.abs(det) < 1e-12) return null;
  const col = k => { const t = m.map((r, i) => r.map((v, j) => j === k ? b[i] : v)); return (t[0][0] * (t[1][1] * t[2][2] - t[1][2] * t[2][1]) - t[0][1] * (t[1][0] * t[2][2] - t[1][2] * t[2][0]) + t[0][2] * (t[1][0] * t[2][1] - t[1][1] * t[2][0])) / det; };
  return [col(0), col(1), col(2)];
}
// The outline around a set of points (for showing and tapping a 3D object in the preview).
export function hull(pts) {
  const p = [...pts].sort((a, b) => a[0] - b[0] || a[1] - b[1]); if (p.length < 3) return p;
  const cr = (o, a, b) => (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]), lo = [], up = [];
  for (const q of p) { while (lo.length > 1 && cr(lo.at(-2), lo.at(-1), q) <= 0) lo.pop(); lo.push(q); }
  for (const q of p.reverse()) { while (up.length > 1 && cr(up.at(-2), up.at(-1), q) <= 0) up.pop(); up.push(q); }
  return lo.slice(0, -1).concat(up.slice(0, -1));
}

const VS_SURF3 = `attribute vec3 a_pos;attribute vec2 a_uv;varying vec2 v_uv;varying vec3 v_p;varying float v_d;uniform mat4 u_m;
void main(){v_uv=a_uv;v_p=a_pos;gl_Position=u_m*vec4(a_pos,1.);v_d=gl_Position.w;}`;
// Extra light for 3D objects, worked out from where each spot really is on the object: a moving lamp, a band of light
// sweeping through it, glowing edges, fading with distance from the projector, and rings travelling away from it.
const FX3 = `vec3 n=vec3(0.,0.,1.);vec3 ve=normalize(u_eye-v_p);
#ifdef DRV
n=normalize(cross(dFdx(v_p),dFdy(v_p)));
#endif
if(dot(n,ve)<0.)n=-n;
if(u_e3b.x>0.){vec3 L=normalize(vec3(sin(u_e3b.y),.55,cos(u_e3b.y)));col*=mix(1.,.15+1.6*max(dot(n,L),0.),u_e3b.x);}
if(u_e3c.x>0.){float t=clamp((v_d-u_nf.x)/max(1e-5,u_nf.y-u_nf.x),0.,1.);col*=mix(1.,1.-.92*t,u_e3c.x);}
if(u_e3d.x>0.){vec3 rd=normalize(v_p-u_view)+1e-5;vec3 tt=(sign(rd)*u_half-v_p)/rd;float tm=min(tt.x,min(tt.y,tt.z));vec3 hp=v_p+rd*tm;vec3 q=abs(hp)/u_half;
 vec2 g=q.x>q.y&&q.x>q.z?hp.yz:(q.y>q.z?hp.xz:hp.xy);vec2 gg=abs(fract(g*6.+.5)-.5);float line=smoothstep(.07,0.,min(gg.x,gg.y));
 vec3 in3=(u_e3col*.9*line+.1)*(1.-.75*clamp(tm/(2.*length(u_half)),0.,1.));
 vec3 oc=v_p-vec3(0.,.08*sin(u_e3d.y*2.),0.);float b=dot(oc,rd),h=b*b-dot(oc,oc)+u_e3d.z*u_e3d.z;
 if(h>0.){float ts=-b-sqrt(h);if(ts>0.&&ts<tm){vec3 nn=normalize(oc+rd*ts);in3=u_e3col*(.2+.8*max(dot(nn,normalize(vec3(.4,.8,.5))),0.))+.3*pow(max(dot(nn,-rd),0.),10.);}}
 col=mix(col,in3,u_e3d.x);}
vec3 ad=vec3(0.);
if(u_e3a.x>0.){float c=u_e3a.w<.5?v_p.x:u_e3a.w<1.5?v_p.y:u_e3a.w<2.5?v_p.z:atan(v_p.x,v_p.z)/6.2832;float d=c-(u_e3a.y*1.8-.9);if(u_e3a.w>2.5)d=fract(c-u_e3a.y+.5)-.5;ad+=u_e3col*u_e3a.x*exp(-d*d/(u_e3a.z*u_e3a.z));}
if(u_e3b.z>0.){float rim=pow(1.-abs(dot(n,ve)),2.5);float bd=0.;if(u_e3b.w>.5){vec2 q=min(v_uv,1.-v_uv);bd=smoothstep(.07,0.,min(q.x,q.y));}ad+=u_e3col*u_e3b.z*max(rim,bd);}
if(u_e3c.y>0.){float r=sin(length(u_eye-v_p)*u_e3c.w-u_e3c.z*6.2832);ad+=u_e3col*u_e3c.y*smoothstep(.8,1.,r);}
col+=ad;
`;

const VS_SURF = `attribute vec2 a_pos;attribute vec2 a_uv;varying vec2 v_uv;
void main(){v_uv=a_uv;gl_Position=vec4(a_pos.x*2.-1.,1.-a_pos.y*2.,0.,1.);}`;
const VS_QUAD = `attribute vec2 a_pos;varying vec2 v_uv;void main(){v_uv=a_pos*.5+.5;gl_Position=vec4(a_pos,0.,1.);}`;
const FS_SURF = `precision highp float;varying vec2 v_uv;
uniform sampler2D u_tex,u_mask;uniform float u_op,u_useMask,u_gamma,u_time,u_asp,u_trkMode,u_masp;
uniform vec4 u_edge,u_fa,u_fb,u_fc,u_trk,u_grid;uniform vec3 u_adj,u_trkCol;uniform vec2 u_ts,u_to;
vec3 hueRot(vec3 c,float h){float a=h*6.2832;vec3 k=vec3(.57735);return c*cos(a)+cross(k,c)*sin(a)+k*dot(k,c)*(1.-cos(a));}
vec3 samp(vec2 uv){vec2 t=uv*u_ts+u_to;if(t.x<0.||t.x>1.||t.y<0.||t.y>1.)return vec3(0.);return texture2D(u_tex,t).rgb;}
void main(){vec2 uv=v_uv;float ga=1.;
if(u_grid.x*u_grid.y>1.5){vec2 cf=fract(v_uv*u_grid.xy);float g=u_grid.z*.5;ga=step(g,cf.x)*step(cf.x,1.-g)*step(g,cf.y)*step(cf.y,1.-g);if(u_grid.w>.5)uv=(cf-g)/max(.01,1.-2.*g);}
if(u_fc.z>.5){vec2 q=(uv-.5)*vec2(u_asp,1.);float c=cos(u_fb.x),s=sin(u_fb.x);q=mat2(c,-s,s,c)*q;q/=u_fa.w;
 if(u_fa.x>1.5){float a=atan(q.y,q.x),r=length(q),sg=6.2832/u_fa.x;a=abs(mod(a,sg)-sg*.5);q=r*vec2(cos(a),sin(a));}
 if(u_fa.y==1.||u_fa.y==3.)q.x=-abs(q.x);if(u_fa.y>=2.)q.y=-abs(q.y);
 q+=u_fb.y*.04*vec2(sin(q.y*18.+u_time*3.),cos(q.x*18.+u_time*2.3));
 uv=q/vec2(u_asp,1.)+.5;
 if(u_fa.z>0.){float n=mix(240.,6.,sqrt(u_fa.z));vec2 g=vec2(n*u_asp,n);uv=(floor(uv*g)+.5)/g;}
 uv=abs(mod(uv+1.,2.)-1.);}
if(u_trkMode==3.){vec2 tc=(u_trk.xy-u_to)/u_ts;uv=tc+(uv-tc)/(1.+u_trk.w*2.);}
vec3 col;
if(u_fb.z>0.){float d=u_fb.z*.03;col=vec3(samp(uv+vec2(d,0.)).r,samp(uv).g,samp(uv-vec2(d,0.)).b);}else col=samp(uv);
if(u_fc.y>0.){vec2 e=vec2(.0025,0.);float g=length(samp(uv+e.xy)-samp(uv-e.xy))+length(samp(uv+e.yx)-samp(uv-e.yx));
 col=mix(col,clamp(vec3(g*2.5),0.,1.)*(col+.35)*1.8,u_fc.y);}
if(u_fb.w!=0.)col=hueRot(col,u_fb.w);
col=mix(col,1.-col,u_fc.x);
col=(col-.5)*u_adj.y+.5;col*=u_adj.x;float l=dot(col,vec3(.299,.587,.114));col=mix(vec3(l),col,u_adj.z);
if(u_trkMode>0.){float d=length((uv*u_ts+u_to-u_trk.xy)*vec2(u_masp,1.));float sz=u_trk.z;
 if(u_trkMode==1.)col*=mix(1.,smoothstep(sz*1.5,sz*.6,d),u_trk.w);
 else if(u_trkMode==2.)col+=u_trkCol*u_trk.w*exp(-d*d/(sz*sz*.5));
 else if(u_trkMode==4.)col+=u_trkCol*u_trk.w*smoothstep(sz*.12+.004,0.,abs(d-sz));}
float a=u_op*ga;if(u_useMask>.5)a*=texture2D(u_mask,v_uv).r;
if(u_edge.x>0.)a*=pow(clamp(v_uv.x/u_edge.x,0.,1.),u_gamma);
if(u_edge.y>0.)a*=pow(clamp((1.-v_uv.x)/u_edge.y,0.,1.),u_gamma);
if(u_edge.z>0.)a*=pow(clamp(v_uv.y/u_edge.z,0.,1.),u_gamma);
if(u_edge.w>0.)a*=pow(clamp((1.-v_uv.y)/u_edge.w,0.,1.),u_gamma);
gl_FragColor=vec4(clamp(col,0.,1.)*a,a);}`;

export class Renderer {
  constructor(canvas) {
    this.canvas = canvas;
    const gl = this.gl = canvas.getContext('webgl', { alpha: false, antialias: true, preserveDrawingBuffer: true });
    if (!gl) throw new Error('WebGL is not available in this browser.');
    this.surf = this.prog(VS_SURF, FS_SURF);
    const drv = !!gl.getExtension('OES_standard_derivatives');
    this.surf3 = this.prog(VS_SURF3, (drv ? '#extension GL_OES_standard_derivatives : enable\n#define DRV\n' : '') +
      FS_SURF.replace('varying vec2 v_uv;', 'varying vec2 v_uv;varying vec3 v_p;varying float v_d;uniform vec4 u_e3a,u_e3b,u_e3c,u_e3d;uniform vec3 u_eye,u_e3col,u_view,u_half;uniform vec2 u_nf;').replace('float a=u_op*ga;', FX3 + 'float a=u_op*ga;'));
    this.quad = gl.createBuffer();
    gl.bindBuffer(gl.ARRAY_BUFFER, this.quad);
    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 1, -1, -1, 1, 1, 1]), gl.STATIC_DRAW);
    this.vis = {}; this.per = new Map(); this.errors = [];
    this.spec = this.tex();
    gl.pixelStorei(gl.UNPACK_ALIGNMENT, 1);
  }
  prog(vs, fs) {
    const gl = this.gl, p = gl.createProgram();
    for (const [type, src] of [[gl.VERTEX_SHADER, vs], [gl.FRAGMENT_SHADER, fs]]) {
      const sh = gl.createShader(type); gl.shaderSource(sh, src); gl.compileShader(sh);
      if (!gl.getShaderParameter(sh, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(sh));
      gl.attachShader(p, sh);
    }
    gl.linkProgram(p);
    if (!gl.getProgramParameter(p, gl.LINK_STATUS)) throw new Error(gl.getProgramInfoLog(p));
    const u = {}; const n = gl.getProgramParameter(p, gl.ACTIVE_UNIFORMS);
    for (let i = 0; i < n; i++) { const name = gl.getActiveUniform(p, i).name; u[name] = gl.getUniformLocation(p, name); }
    return { p, u, a_pos: gl.getAttribLocation(p, 'a_pos'), a_uv: gl.getAttribLocation(p, 'a_uv') };
  }
  tex() {
    const gl = this.gl, t = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, t);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 1, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array([0, 0, 0, 255]));
    return t;
  }
  upload(t, el) {
    const gl = this.gl; gl.bindTexture(gl.TEXTURE_2D, t);
    try { gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, el); } catch (e) { /* frame not ready */ }
  }
  setSpec(bytes) { // 64 spectrum values then 64 waveform values
    const gl = this.gl; gl.bindTexture(gl.TEXTURE_2D, this.spec);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.LUMINANCE, 64, 2, 0, gl.LUMINANCE, gl.UNSIGNED_BYTE, bytes);
  }
  rt(id) { let r = this.per.get(id); if (!r) { r = {}; this.per.set(id, r); } return r; }
  drop(id) {
    const r = this.per.get(id), gl = this.gl; if (!r) return;
    for (const k of ['vbuf', 'ibuf', 'vbuf3', 'ibuf3']) if (r[k]) gl.deleteBuffer(r[k]);
    for (const k of ['ftex', 'mtex']) if (r[k]) gl.deleteTexture(r[k]);
    if (r.fbo) gl.deleteFramebuffer(r.fbo);
    this.per.delete(id);
  }
  testTex() {
    if (this._test) return this._test;
    const c = document.createElement('canvas'); c.width = c.height = 1024; const x = c.getContext('2d');
    x.fillStyle = '#10131a'; x.fillRect(0, 0, 1024, 1024);
    for (let i = 0; i <= 8; i++) {
      x.strokeStyle = i % 4 === 0 ? '#ffffff' : '#5fd4ff'; x.lineWidth = i % 4 === 0 ? 6 : 2;
      x.beginPath(); x.moveTo(i * 128, 0); x.lineTo(i * 128, 1024); x.moveTo(0, i * 128); x.lineTo(1024, i * 128); x.stroke();
    }
    x.strokeStyle = '#ffd23f'; x.lineWidth = 3;
    x.beginPath(); x.arc(512, 512, 384, 0, 7); x.moveTo(0, 0); x.lineTo(1024, 1024); x.moveTo(1024, 0); x.lineTo(0, 1024); x.stroke();
    x.fillStyle = '#ffffff'; x.font = 'bold 56px sans-serif'; x.textBaseline = 'middle';
    x.textAlign = 'left'; x.fillText('TOP LEFT', 24, 60); x.fillText('BOTTOM LEFT', 24, 964);
    x.textAlign = 'right'; x.fillText('TOP RIGHT', 1000, 60); x.fillText('BOTTOM RIGHT', 1000, 964);
    this._test = this.tex(); this.upload(this._test, c); return this._test;
  }
  // Render a built-in visual into this surface's own texture.
  visual(id, visId, o) {
    const gl = this.gl, def = visById[visId] || visById.plasma;
    let pr = this.vis[def.id];
    if (pr === undefined) {
      try { pr = this.prog(VS_QUAD, PRELUDE + POSTLUDE.replace('BODY', def.body)); }
      catch (e) { pr = null; this.errors.push(def.id + ': ' + e.message); console.error('Visual failed: ' + def.id, e.message); }
      this.vis[def.id] = pr;
    }
    if (!pr) return null;
    const r = this.rt(id), S = 768;
    if (!r.fbo) {
      r.ftex = this.tex(); gl.bindTexture(gl.TEXTURE_2D, r.ftex);
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, S, S, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
      r.fbo = gl.createFramebuffer(); gl.bindFramebuffer(gl.FRAMEBUFFER, r.fbo);
      gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, r.ftex, 0);
    }
    gl.bindFramebuffer(gl.FRAMEBUFFER, r.fbo); gl.viewport(0, 0, S, S); gl.disable(gl.BLEND);
    gl.useProgram(pr.p); const u = pr.u, a = o.audio;
    const f = (n, v) => { if (u[n]) gl.uniform1f(u[n], v); };
    f('t', o.t); f('bass', a.bass); f('mid', a.mid); f('treb', a.treb); f('level', a.level); f('beat', a.beat);
    f('react', o.react); f('scale', o.scale); f('aspect', o.aspect);
    if (u.c1) gl.uniform3fv(u.c1, hex(o.c1)); if (u.c2) gl.uniform3fv(u.c2, hex(o.c2)); if (u.eye) gl.uniform3fv(u.eye, o.eye || [0, 0, 2.5]);
    if (u.spec) { gl.activeTexture(gl.TEXTURE0); gl.bindTexture(gl.TEXTURE_2D, this.spec); gl.uniform1i(u.spec, 0); }
    gl.bindBuffer(gl.ARRAY_BUFFER, this.quad); gl.enableVertexAttribArray(pr.a_pos);
    gl.vertexAttribPointer(pr.a_pos, 2, gl.FLOAT, false, 0, 0);
    gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    return r.ftex;
  }
  // Draw a whole-output 2D canvas (the outline layer) on top of everything.
  overlay(canvas, alpha) {
    const gl = this.gl;
    if (!this.full) { this.full = this.prog(VS_QUAD, 'precision mediump float;varying vec2 v_uv;uniform sampler2D u;uniform float al;void main(){vec4 c=texture2D(u,vec2(v_uv.x,1.-v_uv.y));gl_FragColor=vec4(c.rgb*c.a,c.a)*al;}'); this.otex = this.tex(); }
    const pr = this.full; gl.bindFramebuffer(gl.FRAMEBUFFER, null); gl.viewport(0, 0, this.canvas.width, this.canvas.height);
    gl.useProgram(pr.p); gl.enable(gl.BLEND); gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
    gl.activeTexture(gl.TEXTURE0); this.upload(this.otex, canvas); gl.uniform1i(pr.u.u, 0); gl.uniform1f(pr.u.al, alpha);
    gl.bindBuffer(gl.ARRAY_BUFFER, this.quad); gl.enableVertexAttribArray(pr.a_pos); gl.vertexAttribPointer(pr.a_pos, 2, gl.FLOAT, false, 0, 0);
    gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  }
  begin(w, h) {
    const gl = this.gl, c = this.canvas;
    if (c.width !== w || c.height !== h) { c.width = w; c.height = h; }
    gl.bindFramebuffer(gl.FRAMEBUFFER, null); gl.viewport(0, 0, w, h);
    gl.clearColor(0, 0, 0, 1); gl.clear(gl.COLOR_BUFFER_BIT);
  }
  mesh(s) {
    const gl = this.gl, r = this.rt(s.id), key = s.cols + 'x' + s.rows + ':' + s.pts.join();
    if (r.key === key) return r;
    const nx = s.cols === 1 && s.rows === 1 ? 24 : Math.min(64, s.cols * 8), ny = s.cols === 1 && s.rows === 1 ? 24 : Math.min(64, s.rows * 8);
    const v = new Float32Array((nx + 1) * (ny + 1) * 4); let k = 0;
    for (let j = 0; j <= ny; j++) for (let i = 0; i <= nx; i++) {
      const p = evalWarp(s, i / nx, j / ny); v[k++] = p[0]; v[k++] = p[1]; v[k++] = i / nx; v[k++] = j / ny;
    }
    const ix = new Uint16Array(nx * ny * 6); k = 0;
    for (let j = 0; j < ny; j++) for (let i = 0; i < nx; i++) {
      const a = j * (nx + 1) + i, b = a + 1, c = a + nx + 1, d = c + 1;
      ix[k++] = a; ix[k++] = b; ix[k++] = c; ix[k++] = b; ix[k++] = d; ix[k++] = c;
    }
    r.vbuf = r.vbuf || gl.createBuffer(); r.ibuf = r.ibuf || gl.createBuffer();
    gl.bindBuffer(gl.ARRAY_BUFFER, r.vbuf); gl.bufferData(gl.ARRAY_BUFFER, v, gl.DYNAMIC_DRAW);
    gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, r.ibuf); gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, ix, gl.DYNAMIC_DRAW);
    r.count = ix.length; r.key = key; return r;
  }
  // mask: {canvas,key} or null. fit: {ts:[x,y],to:[x,y]}
  // e: effect values worked out for this frame (see effects() in app.js)
  drawSurface(s, tex, fit, master, mask, e) {
    const m3 = s.kind === 'model' ? e.m3 : null; if (s.kind === 'model' && !m3) return;
    const gl = this.gl, pr = m3 ? this.surf3 : this.surf, u = pr.u, r = m3 ? this.rt(s.id) : this.mesh(s);
    gl.bindFramebuffer(gl.FRAMEBUFFER, null); gl.viewport(0, 0, this.canvas.width, this.canvas.height);
    gl.useProgram(pr.p); gl.enable(gl.BLEND);
    if (s.blend === 'add') gl.blendFunc(gl.ONE, gl.ONE);
    else if (s.blend === 'screen') gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_COLOR);
    else if (s.blend === 'multiply') gl.blendFunc(gl.DST_COLOR, gl.ONE_MINUS_SRC_ALPHA);
    else gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
    gl.activeTexture(gl.TEXTURE0); gl.bindTexture(gl.TEXTURE_2D, tex); gl.uniform1i(u.u_tex, 0);
    if (mask) {
      if (!r.mtex) r.mtex = this.tex();
      if (r.mkey !== mask.key) { this.upload(r.mtex, mask.canvas); r.mkey = mask.key; }
      gl.activeTexture(gl.TEXTURE1); gl.bindTexture(gl.TEXTURE_2D, r.mtex); gl.uniform1i(u.u_mask, 1);
    }
    gl.uniform1f(u.u_useMask, mask ? 1 : 0);
    gl.uniform1f(u.u_op, e.op * master); gl.uniform1f(u.u_time, e.time); gl.uniform1f(u.u_asp, e.asp); gl.uniform1f(u.u_masp, e.masp);
    gl.uniform4fv(u.u_grid, e.grid); gl.uniform4fv(u.u_fa, e.fa); gl.uniform4fv(u.u_fb, e.fb); gl.uniform4fv(u.u_fc, e.fc);
    gl.uniform4fv(u.u_trk, e.trk); gl.uniform1f(u.u_trkMode, e.trkMode); gl.uniform3fv(u.u_trkCol, e.trkCol);
    gl.uniform4f(u.u_edge, s.edge.l, s.edge.r, s.edge.t, s.edge.b); gl.uniform1f(u.u_gamma, s.edge.gamma);
    gl.uniform3f(u.u_adj, e.bri, s.con, s.sat);
    gl.uniform2fv(u.u_ts, fit.ts); gl.uniform2fv(u.u_to, fit.to);
    if (m3) {
      // a 3D object: its own points and triangles, placed by the solved camera, nearer parts hiding farther ones
      const g = m3.geo;
      if (r.key3 !== m3.key) {
        const n = g.v.length / 3, buf = new Float32Array(n * 5);
        for (let i = 0; i < n; i++) { buf[i * 5] = g.v[i * 3]; buf[i * 5 + 1] = g.v[i * 3 + 1]; buf[i * 5 + 2] = g.v[i * 3 + 2]; buf[i * 5 + 3] = g.uv[i * 2]; buf[i * 5 + 4] = g.uv[i * 2 + 1]; }
        r.vbuf3 = r.vbuf3 || gl.createBuffer(); r.ibuf3 = r.ibuf3 || gl.createBuffer();
        gl.bindBuffer(gl.ARRAY_BUFFER, r.vbuf3); gl.bufferData(gl.ARRAY_BUFFER, buf, gl.STATIC_DRAW);
        gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, r.ibuf3); gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, g.i, gl.STATIC_DRAW);
        r.count3 = g.i.length; r.key3 = m3.key;
      }
      const P = m3.P, n = m3.near, f = m3.far, A = (f + n) / (f - n), B = -2 * f * n / (f - n);
      // rows: x, y, depth, w  (sent column by column)
      const rows = [[2 * P[0] - P[8], 2 * P[1] - P[9], 2 * P[2] - P[10], 2 * P[3] - P[11]], [P[8] - 2 * P[4], P[9] - 2 * P[5], P[10] - 2 * P[6], P[11] - 2 * P[7]],
      [A * P[8], A * P[9], A * P[10], A * P[11] + B], [P[8], P[9], P[10], P[11]]];
      const mat = new Float32Array(16); for (let c = 0; c < 4; c++) for (let rr = 0; rr < 4; rr++) mat[c * 4 + rr] = rows[rr][c];
      gl.uniformMatrix4fv(u.u_m, false, mat);
      const x = e.x3 || { a: [0, 0, 1, 0], b: [0, 0, 0, 0], c: [0, 0, 0, 1], d: [0, 0, .2, 0], col: [1, 1, 1], view: null, half: [.5, .5, .5] };
      gl.uniform4fv(u.u_e3a, x.a); gl.uniform4fv(u.u_e3b, x.b); gl.uniform4fv(u.u_e3c, x.c); gl.uniform3fv(u.u_e3col, x.col);
      gl.uniform3fv(u.u_eye, m3.eye); gl.uniform2f(u.u_nf, m3.lo, m3.hi);
      gl.uniform4fv(u.u_e3d, x.d); gl.uniform3fv(u.u_view, x.view || m3.eye); gl.uniform3fv(u.u_half, x.half);
      gl.bindBuffer(gl.ARRAY_BUFFER, r.vbuf3); gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, r.ibuf3);
      gl.enableVertexAttribArray(pr.a_pos); gl.enableVertexAttribArray(pr.a_uv);
      gl.vertexAttribPointer(pr.a_pos, 3, gl.FLOAT, false, 20, 0); gl.vertexAttribPointer(pr.a_uv, 2, gl.FLOAT, false, 20, 12);
      gl.enable(gl.DEPTH_TEST); gl.depthFunc(gl.LEQUAL); gl.clearDepth(1); gl.clear(gl.DEPTH_BUFFER_BIT);
      gl.drawElements(gl.TRIANGLES, r.count3, gl.UNSIGNED_SHORT, 0);
      gl.disable(gl.DEPTH_TEST); gl.disableVertexAttribArray(pr.a_uv);
      return;
    }
    gl.bindBuffer(gl.ARRAY_BUFFER, r.vbuf); gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, r.ibuf);
    gl.enableVertexAttribArray(pr.a_pos); gl.enableVertexAttribArray(pr.a_uv);
    gl.vertexAttribPointer(pr.a_pos, 2, gl.FLOAT, false, 16, 0); gl.vertexAttribPointer(pr.a_uv, 2, gl.FLOAT, false, 16, 8);
    gl.drawElements(gl.TRIANGLES, r.count, gl.UNSIGNED_SHORT, 0);
    gl.disableVertexAttribArray(pr.a_uv);
  }
}
