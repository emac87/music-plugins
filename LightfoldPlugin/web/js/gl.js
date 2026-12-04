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
    for (const k of ['vbuf', 'ibuf']) if (r[k]) gl.deleteBuffer(r[k]);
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
    if (u.c1) gl.uniform3fv(u.c1, hex(o.c1)); if (u.c2) gl.uniform3fv(u.c2, hex(o.c2));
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
    const gl = this.gl, pr = this.surf, u = pr.u, r = this.mesh(s);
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
    gl.bindBuffer(gl.ARRAY_BUFFER, r.vbuf); gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, r.ibuf);
    gl.enableVertexAttribArray(pr.a_pos); gl.enableVertexAttribArray(pr.a_uv);
    gl.vertexAttribPointer(pr.a_pos, 2, gl.FLOAT, false, 16, 0); gl.vertexAttribPointer(pr.a_uv, 2, gl.FLOAT, false, 16, 8);
    gl.drawElements(gl.TRIANGLES, r.count, gl.UNSIGNED_SHORT, 0);
    gl.disableVertexAttribArray(pr.a_uv);
  }
}
