// Crystal Memoria Model Lab: turns a .glb file into a cm-model (voxels coloured from the texture).
// Each mesh node becomes a part when the file has a few separate pieces; otherwise it is one "Body" part.
// glTF axes (y up, z forward, x left) become the game's (x forward, y right, z up).
(function (root) {
  'use strict';
  const C = root.CMCore;

  function parseGlb(buf) {
    const dv = new DataView(buf);
    if (dv.getUint32(0, true) !== 0x46546c67) throw new Error('This is not a .glb file.');
    let off = 12, json = null, bin = null;
    while (off < buf.byteLength) {
      const len = dv.getUint32(off, true), type = dv.getUint32(off + 4, true);
      const chunk = buf.slice(off + 8, off + 8 + len);
      if (type === 0x4e4f534a) json = JSON.parse(new TextDecoder().decode(chunk));
      else if (type === 0x004e4942) bin = chunk;
      off += 8 + len;
    }
    if (!json) throw new Error('The .glb file has no scene data.');
    return { j: json, bin };
  }
  const NC = { 5120: 1, 5121: 1, 5122: 2, 5123: 2, 5125: 4, 5126: 4 }, NN = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4, MAT4: 16 };
  function accessor(g, i) {
    const a = g.j.accessors[i], bv = g.j.bufferViews[a.bufferView], n = NN[a.type], cs = NC[a.componentType];
    const stride = bv.byteStride || n * cs, base = (bv.byteOffset || 0) + (a.byteOffset || 0), dv = new DataView(g.bin);
    const out = new Float32Array(a.count * n);
    const rd = { 5120: o => dv.getInt8(o), 5121: o => dv.getUint8(o), 5122: o => dv.getInt16(o, true), 5123: o => dv.getUint16(o, true), 5125: o => dv.getUint32(o, true), 5126: o => dv.getFloat32(o, true) }[a.componentType];
    const norm = a.normalized ? { 5121: 255, 5123: 65535, 5120: 127, 5122: 32767 }[a.componentType] || 1 : 1;
    for (let k = 0; k < a.count; k++) for (let c = 0; c < n; c++) out[k * n + c] = rd(base + k * stride + c * cs) / norm;
    return out;
  }
  // Node world matrices (column-major 4x4).
  function mul(a, b) { const o = new Array(16); for (let r = 0; r < 4; r++) for (let c = 0; c < 4; c++) { let s = 0; for (let k = 0; k < 4; k++) s += a[k * 4 + r] * b[c * 4 + k]; o[c * 4 + r] = s; } return o; }
  function local(n) {
    if (n.matrix) return n.matrix.slice();
    const [x, y, z, w] = n.rotation || [0, 0, 0, 1], [sx, sy, sz] = n.scale || [1, 1, 1], [tx, ty, tz] = n.translation || [0, 0, 0];
    return [(1 - 2 * (y * y + z * z)) * sx, 2 * (x * y + z * w) * sx, 2 * (x * z - y * w) * sx, 0,
      2 * (x * y - z * w) * sy, (1 - 2 * (x * x + z * z)) * sy, 2 * (y * z + x * w) * sy, 0,
      2 * (x * z + y * w) * sz, 2 * (y * z - x * w) * sz, (1 - 2 * (x * x + y * y)) * sz, 0, tx, ty, tz, 1];
  }
  async function textureOf(g, mat) {
    const pbr = mat && mat.pbrMetallicRoughness || {}, f = pbr.baseColorFactor || [1, 1, 1, 1];
    const t = pbr.baseColorTexture; if (!t) return { f };
    const img = g.j.images[g.j.textures[t.index].source], bv = g.j.bufferViews[img.bufferView];
    const blob = new Blob([g.bin.slice(bv.byteOffset || 0, (bv.byteOffset || 0) + bv.byteLength)], { type: img.mimeType || 'image/png' });
    const bmp = await createImageBitmap(blob);
    const W = Math.min(bmp.width, 1024), H = Math.min(bmp.height, 1024);
    const cv = typeof OffscreenCanvas !== 'undefined' ? new OffscreenCanvas(W, H) : Object.assign(document.createElement('canvas'), { width: W, height: H });
    const cx = cv.getContext('2d'); cx.drawImage(bmp, 0, 0, W, H);
    return { f, W, H, px: cx.getImageData(0, 0, W, H).data };
  }
  // All triangles in game space (raw units), grouped by mesh node.
  async function triangles(g) {
    const scene = g.j.scenes ? g.j.scenes[g.j.scene || 0] : { nodes: g.j.nodes.map((_, i) => i).filter(i => !g.j.nodes.some(n => (n.children || []).includes(i))) };
    const groups = [], tex = new Map();
    const walk = async (i, M) => {
      const n = g.j.nodes[i], W = mul(M, local(n));
      if (n.mesh != null) {
        const tris = [];
        for (const pr of g.j.meshes[n.mesh].primitives) {
          if (pr.mode != null && pr.mode !== 4) continue;
          const P = accessor(g, pr.attributes.POSITION), UV = pr.attributes.TEXCOORD_0 != null ? accessor(g, pr.attributes.TEXCOORD_0) : null;
          const COL = pr.attributes.COLOR_0 != null ? accessor(g, pr.attributes.COLOR_0) : null, cn = COL ? NN[g.j.accessors[pr.attributes.COLOR_0].type] : 0;
          const I = pr.indices != null ? accessor(g, pr.indices) : Float32Array.from({ length: P.length / 3 }, (_, k) => k);
          const mi = pr.material != null ? pr.material : -1;
          if (!tex.has(mi)) tex.set(mi, await textureOf(g, g.j.materials && g.j.materials[mi]));
          const tx = tex.get(mi);
          const vert = k => { const x = P[k * 3], y = P[k * 3 + 1], z = P[k * 3 + 2]; const wx = W[0] * x + W[4] * y + W[8] * z + W[12], wy = W[1] * x + W[5] * y + W[9] * z + W[13], wz = W[2] * x + W[6] * y + W[10] * z + W[14]; return [wz, -wx, wy]; };
          for (let t = 0; t + 2 < I.length; t += 3) {
            const a = I[t], b = I[t + 1], c = I[t + 2];
            tris.push({ p: [vert(a), vert(b), vert(c)], uv: UV ? [[UV[a * 2], UV[a * 2 + 1]], [UV[b * 2], UV[b * 2 + 1]], [UV[c * 2], UV[c * 2 + 1]]] : null, col: COL ? [a, b, c].map(k => [COL[k * cn], COL[k * cn + 1], COL[k * cn + 2]]) : null, tx });
          }
        }
        if (tris.length) groups.push({ name: n.name || g.j.meshes[n.mesh].name || 'Part' + groups.length, tris, origin: [W[14], -W[12], W[13]] });
      }
      for (const c of n.children || []) await walk(c, W);
    };
    const I4 = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1];
    for (const i of scene.nodes) await walk(i, I4);
    return groups;
  }
  function bounds(groups) {
    const lo = [Infinity, Infinity, Infinity], hi = [-Infinity, -Infinity, -Infinity];
    for (const gr of groups) for (const t of gr.tris) for (const p of t.p) for (let i = 0; i < 3; i++) { lo[i] = Math.min(lo[i], p[i]); hi[i] = Math.max(hi[i], p[i]); }
    return { lo, hi };
  }
  // Reads the file and says how big it is (raw units), so the page can suggest a height.
  async function inspect(buf) {
    const g = parseGlb(buf), groups = await triangles(g), b = bounds(groups);
    return { g, groups, size: b.hi.map((v, i) => v - b.lo[i]), parts: groups.length, tris: groups.reduce((a, x) => a + x.tris.length, 0) };
  }
  function colourAt(t, w) {
    let r, g, b;
    if (t.tx && t.tx.px && t.uv) {
      let u = w[0] * t.uv[0][0] + w[1] * t.uv[1][0] + w[2] * t.uv[2][0], v = w[0] * t.uv[0][1] + w[1] * t.uv[1][1] + w[2] * t.uv[2][1];
      u -= Math.floor(u); v -= Math.floor(v);
      const x = Math.min(t.tx.W - 1, Math.floor(u * t.tx.W)), y = Math.min(t.tx.H - 1, Math.floor(v * t.tx.H)), o = (y * t.tx.W + x) * 4;
      r = t.tx.px[o]; g = t.tx.px[o + 1]; b = t.tx.px[o + 2];
    } else if (t.col) { r = 255 * (w[0] * t.col[0][0] + w[1] * t.col[1][0] + w[2] * t.col[2][0]); g = 255 * (w[0] * t.col[0][1] + w[1] * t.col[1][1] + w[2] * t.col[2][1]); b = 255 * (w[0] * t.col[0][2] + w[1] * t.col[1][2] + w[2] * t.col[2][2]); }
    else { r = g = b = 200; }
    const f = (t.tx && t.tx.f) || [1, 1, 1];
    return [r * f[0], g * f[1], b * f[2]];
  }
  // A small palette: average colours in 4-bit buckets, then merge the closest until maxColors are left.
  function palette(cols, maxColors) {
    const B = new Map();
    for (const c of cols) { const k = (c[0] >> 4) << 8 | (c[1] >> 4) << 4 | (c[2] >> 4); const e = B.get(k) || B.set(k, [0, 0, 0, 0]).get(k); e[0] += c[0]; e[1] += c[1]; e[2] += c[2]; e[3]++; }
    let cl = [...B.values()].map(e => ({ c: [e[0] / e[3], e[1] / e[3], e[2] / e[3]], n: e[3] }));
    cl.sort((a, b) => b.n - a.n); cl = cl.slice(0, 400);
    const d2 = (a, b) => (a[0] - b[0]) ** 2 * 0.3 + (a[1] - b[1]) ** 2 * 0.59 + (a[2] - b[2]) ** 2 * 0.11;
    while (cl.length > maxColors) {
      let bi = 0, bj = 1, bd = Infinity;
      for (let i = 0; i < cl.length; i++) for (let j = i + 1; j < cl.length; j++) { const d = d2(cl[i].c, cl[j].c) * Math.min(cl[i].n, cl[j].n); if (d < bd) { bd = d; bi = i; bj = j; } }
      const a = cl[bi], b = cl[bj], n = a.n + b.n;
      a.c = [0, 1, 2].map(k => (a.c[k] * a.n + b.c[k] * b.n) / n); a.n = n; cl.splice(bj, 1);
    }
    const pal = cl.map(e => e.c.map(v => Math.max(0, Math.min(255, Math.round(v)))));
    const near = c => { let bi = 0, bd = Infinity; for (let i = 0; i < pal.length; i++) { const d = d2(c, pal[i]); if (d < bd) { bd = d; bi = i; } } return bi + 1; };
    return { pal, near };
  }
  // Builds the model. opts: {name, id, kind, voxelCm, heightCm, onePart, maxColors}
  async function voxelize(info, opts) {
    const { groups } = info, b = bounds(groups), vs = opts.voxelCm, H = opts.heightCm;
    const raw = b.hi[2] - b.lo[2]; if (!(raw > 0)) throw new Error('The model in this file has no height.');
    const s = H / raw / vs;                // raw units -> voxels
    const dims = [0, 1, 2].map(i => Math.ceil((b.hi[i] - b.lo[i]) * s) + 1);
    const est = dims[0] * dims[1] * dims[2];
    if (est > 2.5e7) throw new Error('At ' + vs + ' cm voxels this would be ' + dims.join(' x ') + ' voxels across. Pick bigger voxels or a smaller height.');
    const parts = opts.onePart || groups.length < 2 || groups.length > 64 ? [{ name: 'Body', tris: groups.flatMap(gr => gr.tris) }] : groups.map(gr => ({ name: gr.name.replace(/[^A-Za-z0-9_]/g, '') || 'Part', tris: gr.tris }));
    const seen = new Set(); for (const p of parts) { let n = p.name, k = 2; while (seen.has(n)) n = p.name + k++; p.name = n; seen.add(n); }
    const [sx, sy, sz] = dims, N = sx * sy * sz, idx = (x, y, z) => x + sx * (y + sy * z);
    const owner = new Int16Array(N).fill(-1), sumR = new Float32Array(N), sumG = new Float32Array(N), sumB = new Float32Array(N), cnt = new Uint16Array(N);
    const tv = p => [(p[0] - b.lo[0]) * s, (p[1] - b.lo[1]) * s, (p[2] - b.lo[2]) * s];
    parts.forEach((part, pi) => {
      for (const t of part.tris) {
        const A = tv(t.p[0]), Bv = tv(t.p[1]), Cv = tv(t.p[2]);
        const e = Math.max(Math.hypot(Bv[0] - A[0], Bv[1] - A[1], Bv[2] - A[2]), Math.hypot(Cv[0] - A[0], Cv[1] - A[1], Cv[2] - A[2]), Math.hypot(Cv[0] - Bv[0], Cv[1] - Bv[1], Cv[2] - Bv[2]));
        const n = Math.max(1, Math.min(200, Math.ceil(e / 0.4)));
        for (let i = 0; i <= n; i++) for (let j = 0; j <= n - i; j++) {
          const u = i / n, v = j / n, w = 1 - u - v;
          const x = Math.floor(w * A[0] + u * Bv[0] + v * Cv[0]), y = Math.floor(w * A[1] + u * Bv[1] + v * Cv[1]), z = Math.floor(w * A[2] + u * Bv[2] + v * Cv[2]);
          if (x < 0 || y < 0 || z < 0 || x >= sx || y >= sy || z >= sz) continue;
          const k = idx(x, y, z), c = colourAt(t, [w, u, v]);
          if (owner[k] < 0) owner[k] = pi;
          sumR[k] += c[0]; sumG[k] += c[1]; sumB[k] += c[2]; if (cnt[k] < 65535) cnt[k]++;
        }
      }
    });
    // Fill the inside: everything the outside air can't reach, coloured like the nearest surface voxel.
    const out = new Uint8Array(N), q = new Int32Array(N); let qh = 0, qt = 0;
    const push = k => { if (!out[k] && owner[k] < 0) { out[k] = 1; q[qt++] = k; } };
    for (let z = 0; z < sz; z++) for (let y = 0; y < sy; y++) for (let x = 0; x < sx; x++) if (x === 0 || y === 0 || z === 0 || x === sx - 1 || y === sy - 1 || z === sz - 1) push(idx(x, y, z));
    while (qh < qt) { const k = q[qh++], x = k % sx, y = ((k / sx) | 0) % sy, z = (k / (sx * sy)) | 0;
      if (x > 0) push(k - 1); if (x < sx - 1) push(k + 1); if (y > 0) push(k - sx); if (y < sy - 1) push(k + sx); if (z > 0) push(k - sx * sy); if (z < sz - 1) push(k + sx * sy); }
    qh = qt = 0;
    for (let k = 0; k < N; k++) if (owner[k] >= 0) q[qt++] = k;
    while (qh < qt) { const k = q[qh++], x = k % sx, y = ((k / sx) | 0) % sy, z = (k / (sx * sy)) | 0;
      const nb = [x > 0 ? k - 1 : -1, x < sx - 1 ? k + 1 : -1, y > 0 ? k - sx : -1, y < sy - 1 ? k + sx : -1, z > 0 ? k - sx * sy : -1, z < sz - 1 ? k + sx * sy : -1];
      for (const m of nb) if (m >= 0 && !out[m] && owner[m] < 0) { owner[m] = owner[k]; sumR[m] = sumR[k]; sumG[m] = sumG[k]; sumB[m] = sumB[k]; cnt[m] = cnt[k]; q[qt++] = m; } }
    const cols = []; for (let k = 0; k < N; k++) if (owner[k] >= 0 && cnt[k]) cols.push([sumR[k] / cnt[k], sumG[k] / cnt[k], sumB[k] / cnt[k]]);
    if (!cols.length) throw new Error('No voxels came out. Try smaller voxels.');
    const { pal, near } = palette(cols.filter((_, i) => i % Math.max(1, Math.floor(cols.length / 200000)) === 0), opts.maxColors || 32);
    // One grid per part, cropped to its voxels; the pivot sits at the centre bottom of each part, parts hang off the first.
    const model = { format: 'cm-model', version: 1, id: opts.id, name: opts.name, kind: opts.kind || 'enemy', source: opts.source || 'imported .glb', voxelSize: vs,
      palette: [[0, 0, 0]].concat(pal), colorNames: [''].concat(pal.map(c => '#' + c.map(v => v.toString(16).padStart(2, '0')).join(''))), parts: [], joints: [], animations: {} };
    const cx = Math.round(-b.lo[0] * s), cy = Math.round(-b.lo[1] * s);   // file origin, in voxels: becomes the model's origin (the feet point)
    let rootAbs = null;
    parts.forEach((part, pi) => {
      const lo = [Infinity, Infinity, Infinity], hi = [-1, -1, -1];
      for (let z = 0; z < sz; z++) for (let y = 0; y < sy; y++) for (let x = 0; x < sx; x++) if (owner[idx(x, y, z)] === pi) { if (x < lo[0]) lo[0] = x; if (y < lo[1]) lo[1] = y; if (z < lo[2]) lo[2] = z; if (x > hi[0]) hi[0] = x; if (y > hi[1]) hi[1] = y; if (z > hi[2]) hi[2] = z; }
      if (hi[0] < 0) return;
      const size = [hi[0] - lo[0] + 1, hi[1] - lo[1] + 1, hi[2] - lo[2] + 1];
      const grid = new C.Grid(size[0], size[1], size[2]);
      for (let z = lo[2]; z <= hi[2]; z++) for (let y = lo[1]; y <= hi[1]; y++) for (let x = lo[0]; x <= hi[0]; x++) { const k = idx(x, y, z); if (owner[k] === pi) grid.d[grid.i(x - lo[0], y - lo[1], z - lo[2])] = near([sumR[k] / cnt[k], sumG[k] / cnt[k], sumB[k] / cnt[k]]); }
      const pivot = [Math.round(size[0] / 2), Math.round(size[1] / 2), 0];
      const abs = [lo[0] + pivot[0] - cx, lo[1] + pivot[1] - cy, lo[2]];   // model-space position of the pivot
      const p = { name: part.name, parent: rootAbs ? model.parts[0].name : null, size, pivot, offset: rootAbs ? abs.map((v, i) => v - rootAbs[i]) : abs, scale: [1, 1, 1], grid };
      if (!rootAbs) rootAbs = abs;
      model.parts.push(p);
    });
    return C.encode(model);
  }
  root.CMGlb = { parseGlb, inspect, voxelize };
})(typeof self !== 'undefined' ? self : this);
