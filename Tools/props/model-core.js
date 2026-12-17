// Crystal Memoria Model Workshop: the model format, edits, animation formulas and .cmvox export.
// Shared by the viewer page (index.html) and the command-line export (../export_model.mjs).
// Coordinates are the game's: x forward, y right, z up. Rotations are Unreal rotators in degrees.
(function (root) {
  'use strict';

  // ---------------------------------------------------------------------------------------
  // Voxel grids
  // ---------------------------------------------------------------------------------------
  const B64 = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/';
  function b64decode(s) {
    if (typeof atob === 'function') { const b = atob(s); const u = new Uint8Array(b.length); for (let i = 0; i < b.length; i++) u[i] = b.charCodeAt(i); return u; }
    return new Uint8Array(Buffer.from(s, 'base64'));
  }
  function b64encode(u) {
    if (typeof btoa === 'function') { let s = ''; for (let i = 0; i < u.length; i += 8192) s += String.fromCharCode.apply(null, u.subarray(i, i + 8192)); return btoa(s); }
    return Buffer.from(u).toString('base64');
  }
  function rleDecode(s, n) {
    const b = b64decode(s), out = new Uint8Array(n);
    let k = 0;
    for (let i = 0; i + 1 < b.length; i += 2) { out.fill(b[i + 1], k, Math.min(n, k + b[i])); k += b[i]; }
    return out;
  }
  function rleEncode(d) {
    const out = [];
    for (let i = 0; i < d.length;) { const v = d[i]; let j = i; while (j < d.length && d[j] === v && j - i < 255) j++; out.push(j - i, v); i = j; }
    return b64encode(Uint8Array.from(out));
  }

  class Grid {
    constructor(sx, sy, sz, data) { this.sx = sx; this.sy = sy; this.sz = sz; this.d = data || new Uint8Array(sx * sy * sz); }
    i(x, y, z) { return (z * this.sy + y) * this.sx + x; }
    in(x, y, z) { return x >= 0 && y >= 0 && z >= 0 && x < this.sx && y < this.sy && z < this.sz; }
    get(x, y, z) { return this.in(x, y, z) ? this.d[this.i(x, y, z)] : 0; }
    set(x, y, z, v) { if (this.in(x, y, z)) this.d[this.i(x, y, z)] = v; }
    count() { let n = 0; for (const v of this.d) if (v) n++; return n; }
    clone() { return new Grid(this.sx, this.sy, this.sz, this.d.slice()); }
  }

  // A model in memory: parts carry a Grid in .grid instead of the encoded .voxels string.
  function decode(json) {
    const m = typeof json === 'string' ? JSON.parse(json) : JSON.parse(JSON.stringify(json));
    for (const p of m.parts) {
      const [sx, sy, sz] = p.size;
      p.grid = new Grid(sx, sy, sz, rleDecode(p.voxels || '', sx * sy * sz));
      delete p.voxels;
      p.scale = p.scale || [1, 1, 1];
    }
    m.joints = m.joints || [];
    m.animations = m.animations || {};
    m.colorNames = m.colorNames || m.palette.map((_, i) => i ? 'c' + i : '');
    return m;
  }
  function encode(m) {
    const out = Object.assign({}, m, { parts: m.parts.map(p => {
      const q = Object.assign({}, p, { size: [p.grid.sx, p.grid.sy, p.grid.sz], voxels: rleEncode(p.grid.d) });
      delete q.grid; return q;
    }) });
    return out;
  }
  function clone(m) { return decode(encode(m)); }
  function part(m, name) {
    const p = m.parts.find(q => q.name === name);
    if (!p) throw new Error('No part named "' + name + '". Parts: ' + m.parts.map(q => q.name).join(', '));
    return p;
  }

  // ---------------------------------------------------------------------------------------
  // Text views for Claude
  // ---------------------------------------------------------------------------------------
  const GLYPHS = '123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz@#$%&*+=?!<>^~';
  function glyph(v) { return v === 0 ? '.' : (v <= GLYPHS.length ? GLYPHS[v - 1] : '?'); }

  function bounds(p) {
    const g = p.grid; let lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9];
    for (let z = 0; z < g.sz; z++) for (let y = 0; y < g.sy; y++) for (let x = 0; x < g.sx; x++) if (g.d[g.i(x, y, z)]) {
      lo = [Math.min(lo[0], x), Math.min(lo[1], y), Math.min(lo[2], z)]; hi = [Math.max(hi[0], x), Math.max(hi[1], y), Math.max(hi[2], z)];
    }
    return lo[0] > hi[0] ? null : { lo, hi };
  }

  function overview(m) {
    const used = new Map();
    for (const p of m.parts) for (const v of p.grid.d) if (v) used.set(v, (used.get(v) || 0) + 1);
    return {
      id: m.id, name: m.name, kind: m.kind, voxelSizeCm: m.voxelSize, source: m.source,
      palette: m.palette.map((c, i) => i ? { index: i, glyph: glyph(i), name: m.colorNames[i], rgb: c, voxels: used.get(i) || 0 } : null).filter(Boolean),
      parts: m.parts.map(p => {
        const b = bounds(p);
        return { name: p.name, parent: p.parent, gridSize: [p.grid.sx, p.grid.sy, p.grid.sz], pivot: p.pivot, offset: p.offset,
          scale: p.scale, hidden: !!p.hidden, glow: !!p.glow, voxels: p.grid.count(), filledBox: b };
      }),
      joints: m.joints,
      animations: Object.fromEntries(Object.entries(m.animations).map(([k, a]) => [k, a])),
    };
  }

  // Slices of a part as text: one block per layer along the chosen axis.
  function viewPart(m, name, axis, from, to) {
    const p = part(m, name), g = p.grid;
    axis = axis || 'z';
    const n = axis === 'z' ? g.sz : axis === 'y' ? g.sy : g.sx;
    from = Math.max(0, from == null ? 0 : from | 0); to = Math.min(n - 1, to == null ? n - 1 : to | 0);
    const lines = [`Part ${p.name}: grid ${g.sx}x${g.sy}x${g.sz}, pivot ${p.pivot.join(',')}. "." empty; glyphs are palette entries (see palette.glyph).`];
    if (axis === 'z') lines.push('Each z layer: rows are y from 0 (left side, top row) to ' + (g.sy - 1) + ', columns are x from 0 (back) to ' + (g.sx - 1) + ' (front).');
    if (axis === 'y') lines.push('Each y layer: rows are z from top (' + (g.sz - 1) + ') down to 0, columns are x from 0 (back) to ' + (g.sx - 1) + ' (front).');
    if (axis === 'x') lines.push('Each x layer: rows are z from top (' + (g.sz - 1) + ') down to 0, columns are y from 0 (left) to ' + (g.sy - 1) + ' (right).');
    let budget = 30000;
    for (let k = from; k <= to; k++) {
      const rows = [];
      if (axis === 'z') for (let y = 0; y < g.sy; y++) { let r = ''; for (let x = 0; x < g.sx; x++) r += glyph(g.get(x, y, k)); rows.push(r); }
      else if (axis === 'y') for (let z = g.sz - 1; z >= 0; z--) { let r = ''; for (let x = 0; x < g.sx; x++) r += glyph(g.get(x, k, z)); rows.push(r); }
      else for (let z = g.sz - 1; z >= 0; z--) { let r = ''; for (let y = 0; y < g.sy; y++) r += glyph(g.get(k, y, z)); rows.push(r); }
      if (rows.every(r => /^\.*$/.test(r))) { lines.push(`${axis}=${k}: (empty)`); continue; }
      const block = `${axis}=${k}:\n` + rows.join('\n');
      budget -= block.length;
      if (budget < 0) { lines.push(`... stopped at ${axis}=${k} to stay small; ask again with from=${k}.`); break; }
      lines.push(block);
    }
    return lines.join('\n');
  }

  // ---------------------------------------------------------------------------------------
  // Edits. Every change to a model is one of these, so iterations can be replayed and reviewed.
  // ---------------------------------------------------------------------------------------
  // Grows a part's grid so that voxel range [lo, hi] fits; returns the shift applied to coords.
  function ensure(p, lo, hi) {
    const g = p.grid;
    const nlo = [Math.min(0, lo[0]), Math.min(0, lo[1]), Math.min(0, lo[2])];
    const nhi = [Math.max(g.sx - 1, hi[0]), Math.max(g.sy - 1, hi[1]), Math.max(g.sz - 1, hi[2])];
    if (nlo.every(v => v === 0) && nhi[0] === g.sx - 1 && nhi[1] === g.sy - 1 && nhi[2] === g.sz - 1) return [0, 0, 0];
    const s = [nhi[0] - nlo[0] + 1, nhi[1] - nlo[1] + 1, nhi[2] - nlo[2] + 1];
    if (s[0] * s[1] * s[2] > 4e6) throw new Error('That would make the part too large (' + s.join('x') + ' voxels).');
    const ng = new Grid(s[0], s[1], s[2]);
    for (let z = 0; z < g.sz; z++) for (let y = 0; y < g.sy; y++) for (let x = 0; x < g.sx; x++) ng.d[ng.i(x - nlo[0], y - nlo[1], z - nlo[2])] = g.d[g.i(x, y, z)];
    p.grid = ng;
    p.pivot = [p.pivot[0] - nlo[0], p.pivot[1] - nlo[1], p.pivot[2] - nlo[2]];
    return [-nlo[0], -nlo[1], -nlo[2]];
  }
  const iv = a => [Math.round(+a[0]), Math.round(+a[1]), Math.round(+a[2])];
  function colorIndex(m, c) {
    if (c === 0 || c === '0' || c === 'empty' || c == null) return 0;
    if (typeof c === 'number') { if (c < 0 || c >= m.palette.length) throw new Error('No palette entry ' + c); return c; }
    const i = m.colorNames.indexOf(String(c));
    if (i > 0) return i;
    const n = Number(c); if (Number.isInteger(n) && n > 0 && n < m.palette.length) return n;
    throw new Error('Unknown colour "' + c + '". Use a palette index or name, or add it with set_color first.');
  }
  function shapeVoxels(e) {
    // Returns [lo, hi, test(x,y,z)] for a voxel shape in part grid coordinates.
    if (e.op === 'box' || e.op === 'fill') {
      const a = iv(e.from), b = iv(e.to);
      const lo = [Math.min(a[0], b[0]), Math.min(a[1], b[1]), Math.min(a[2], b[2])], hi = [Math.max(a[0], b[0]), Math.max(a[1], b[1]), Math.max(a[2], b[2])];
      return [lo, hi, () => true];
    }
    if (e.op === 'ellipsoid') {
      const c = e.center.map(Number), r = e.radii.map(Number);
      const lo = [Math.floor(c[0] - r[0]), Math.floor(c[1] - r[1]), Math.floor(c[2] - r[2])], hi = [Math.ceil(c[0] + r[0]), Math.ceil(c[1] + r[1]), Math.ceil(c[2] + r[2])];
      // Same test as FCMVoxelGrid::Ellipsoid in the game (voxel centres at +0.5).
      return [lo, hi, (x, y, z) => ((x + 0.5 - c[0]) / r[0]) ** 2 + ((y + 0.5 - c[1]) / r[1]) ** 2 + ((z + 0.5 - c[2]) / r[2]) ** 2 <= 1];
    }
    if (e.op === 'cylinder') {
      // Along an axis (x, y or z) from 'from' to 'to' (inclusive) with the given radius.
      const a = e.axis || 'z', c = e.center.map(Number), r = Number(e.radius), f = Math.round(e.from), t = Math.round(e.to);
      const ax = 'xyz'.indexOf(a), o = [0, 1, 2].filter(i => i !== ax);
      const lo = [0, 0, 0], hi = [0, 0, 0];
      lo[ax] = Math.min(f, t); hi[ax] = Math.max(f, t);
      lo[o[0]] = Math.floor(c[0] - r); hi[o[0]] = Math.ceil(c[0] + r); lo[o[1]] = Math.floor(c[1] - r); hi[o[1]] = Math.ceil(c[1] + r);
      return [lo, hi, (x, y, z) => { const v = [x, y, z]; return (v[o[0]] + 0.5 - c[0]) ** 2 + (v[o[1]] + 0.5 - c[1]) ** 2 <= r * r; }];
    }
    if (e.op === 'line') {
      // A thick line (capsule) between two voxel positions.
      const a = e.from.map(Number), b = e.to.map(Number), r = Number(e.radius || 0.5);
      const lo = [0, 1, 2].map(i => Math.floor(Math.min(a[i], b[i]) - r)), hi = [0, 1, 2].map(i => Math.ceil(Math.max(a[i], b[i]) + r));
      const ab = [b[0] - a[0], b[1] - a[1], b[2] - a[2]], L = ab[0] ** 2 + ab[1] ** 2 + ab[2] ** 2 || 1;
      return [lo, hi, (x, y, z) => {
        const p = [x + 0.5 - (a[0] + 0.5), y + 0.5 - (a[1] + 0.5), z + 0.5 - (a[2] + 0.5)];
        const t = Math.max(0, Math.min(1, (p[0] * ab[0] + p[1] * ab[1] + p[2] * ab[2]) / L));
        return (p[0] - t * ab[0]) ** 2 + (p[1] - t * ab[1]) ** 2 + (p[2] - t * ab[2]) ** 2 <= r * r + 1e-6;
      }];
    }
    if (e.op === 'set' || e.op === 'clear_voxel') { const a = iv(e.at); return [a, a, () => true]; }
    return null;
  }

  function applyEdit(m, e) {
    switch (e.op) {
      case 'box': case 'fill': case 'ellipsoid': case 'cylinder': case 'line': case 'set': {
        const p = part(m, e.part);
        const col = colorIndex(m, e.color);
        const [lo, hi, test] = shapeVoxels(e);
        const mode = e.mode || 'paint'; // paint: set every voxel; empty_only: only fill gaps; recolor_only: only change filled voxels
        const sh = col && mode !== 'recolor_only' ? ensure(p, lo, hi) : [0, 0, 0];
        let n = 0;
        for (let z = lo[2]; z <= hi[2]; z++) for (let y = lo[1]; y <= hi[1]; y++) for (let x = lo[0]; x <= hi[0]; x++) {
          if (!test(x, y, z)) continue;
          const X = x + sh[0], Y = y + sh[1], Z = z + sh[2];
          if (!p.grid.in(X, Y, Z)) continue;
          const cur = p.grid.get(X, Y, Z);
          if (mode === 'empty_only' && cur) continue;
          if (mode === 'recolor_only' && !cur) continue;
          if (cur !== col) { p.grid.set(X, Y, Z, col); n++; }
        }
        return `${n} voxels changed in ${p.name}` + (sh.some(Boolean) ? ` (grid grew; old coordinates now shifted by ${sh.join(',')})` : '');
      }
      case 'recolor': {
        // Swap one colour for another across a part (or every part), optionally inside a box.
        const from = colorIndex(m, e.from_color), to = colorIndex(m, e.to_color);
        let n = 0;
        for (const p of e.part ? [part(m, e.part)] : m.parts) {
          const g = p.grid;
          const lo = e.box ? iv(e.box[0]) : [0, 0, 0], hi = e.box ? iv(e.box[1]) : [g.sx - 1, g.sy - 1, g.sz - 1];
          for (let z = Math.max(0, lo[2]); z <= Math.min(g.sz - 1, hi[2]); z++) for (let y = Math.max(0, lo[1]); y <= Math.min(g.sy - 1, hi[1]); y++)
            for (let x = Math.max(0, lo[0]); x <= Math.min(g.sx - 1, hi[0]); x++) { const k = g.i(x, y, z); if (g.d[k] === from) { g.d[k] = to; n++; } }
        }
        return `${n} voxels recoloured`;
      }
      case 'mirror': {
        // Copies one half of a part onto the other across the plane through 'at' (default: the pivot).
        const p = part(m, e.part), g = p.grid, ax = 'xyz'.indexOf(e.axis || 'y');
        const c = e.at != null ? Number(e.at) : p.pivot[ax];
        const fromHigh = (e.keep || 'high') === 'high';
        let n = 0;
        const src = g.clone();
        for (let z = 0; z < g.sz; z++) for (let y = 0; y < g.sy; y++) for (let x = 0; x < g.sx; x++) {
          const v = [x, y, z];
          const ctr = v[ax] + 0.5;
          if (fromHigh ? ctr >= c : ctr <= c) continue;
          const w = v.slice(); w[ax] = Math.round(2 * c - ctr - 0.5);
          const val = src.get(w[0], w[1], w[2]);
          if (g.get(x, y, z) !== val) { g.set(x, y, z, val); n++; }
        }
        return `${n} voxels mirrored in ${p.name}`;
      }
      case 'shift_voxels': {
        // Moves every voxel of a part by whole voxels without moving the pivot.
        const p = part(m, e.part), d = iv(e.by), g = p.grid;
        const b = bounds(p); if (!b) return 'part is empty';
        const sh = ensure(p, [b.lo[0] + d[0], b.lo[1] + d[1], b.lo[2] + d[2]], [b.hi[0] + d[0], b.hi[1] + d[1], b.hi[2] + d[2]]);
        const src = p.grid.clone(), ng = p.grid; ng.d.fill(0);
        for (let z = 0; z < src.sz; z++) for (let y = 0; y < src.sy; y++) for (let x = 0; x < src.sx; x++) { const v = src.d[src.i(x, y, z)]; if (v) ng.set(x + d[0], y + d[1], z + d[2], v); }
        return `moved ${p.name}'s voxels by ${d.join(',')}`;
      }
      case 'set_color': {
        const rgb = e.rgb.map(v => Math.max(0, Math.min(255, Math.round(v))));
        let i = e.index != null ? Number(e.index) : (e.name ? m.colorNames.indexOf(e.name) : -1);
        if (i > 0 && i < m.palette.length) { m.palette[i] = rgb; if (e.name) m.colorNames[i] = e.name; return `colour ${i} (${m.colorNames[i]}) is now ${rgb.join(',')}`; }
        if (m.palette.length >= 255) throw new Error('The palette is full (254 colours).');
        m.palette.push(rgb); m.colorNames.push(e.name || ('Color' + m.palette.length));
        return `added colour ${m.palette.length - 1} "${m.colorNames[m.palette.length - 1]}"`;
      }
      case 'close_joints': {
        // Joint plugs: each bending part gets a short plug of its parent's voxels around its pivot, shaped
        // like the part's own cross-section, so when it turns the plug fills the crack instead of a hole
        // opening. Its soft-skin joint is widened too, so the skin stretches over the bend.
        // v2 plugs also cover how far each joint slides (a leg lifting into the shell, a head lunging out).
        if (m.jointPlugs >= 2 && !e.parts && !e.force) return 'the joints already have plugs (use force to add more)';
        const abs = absPivots(m), vs = m.voxelSize || 1;
        // How each part moves at its joint: a list of poses {turn (3x3 rows: where its x, y, z axes go), off
        // (slide in voxels)}. From e.poses (the game's joint ranges: {Part: [{q: [x,y,z,w], off}]}), from
        // else the model's own animations plus e.travel / m.jointTravel (slides: a number along the limb, [x,y,z],
        // or a list of those, per part name or for every part).
        const qrows = q => { const [x, y, z, w] = q; return [[1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w)], [2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w)], [2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)]]; };
        const erows = (pi, ya, ro) => { const D = Math.PI / 180, SP = Math.sin(pi * D), CP = Math.cos(pi * D), SY = Math.sin(ya * D), CY = Math.cos(ya * D), SR = Math.sin(ro * D), CR = Math.cos(ro * D);
          return [[CP * CY, CP * SY, SP], [SR * SP * CY - CR * SY, SR * SP * SY + CR * CY, -SR * CP], [-(CR * SP * CY + SR * SY), CY * SR - CR * SP * SY, CR * CP]]; };
        const I3 = [[1, 0, 0], [0, 1, 0], [0, 0, 1]];
        const animPoses = (() => {
          const by = {};
          for (const clip of Object.keys(m.animations || {})) {
            const d = m.animations[clip].duration || 1;
            for (let i = 0; i < 48; i++) {
              let ps; try { ps = pose(m, clip, d * i / 48); } catch (err) { break; }
              for (const [n, r] of Object.entries(ps)) {
                const f = [r.pitch || 0, r.yaw || 0, r.roll || 0, (r.x || 0) / vs, (r.y || 0) / vs, (r.z || 0) / vs];
                if (!f.some(v => Math.abs(v) > 0.01)) continue;
                const b = by[n] || (by[n] = { keep: new Map() });
                // keep the extremes of each channel, and the largest turn and slide
                const score = [f[0], -f[0], f[1], -f[1], f[2], -f[2], f[3], -f[3], f[4], -f[4], f[5], -f[5], Math.hypot(f[0], f[1], f[2]), Math.hypot(f[3], f[4], f[5])];
                score.forEach((v, k) => { const cur = b.keep.get(k); if (v > 0.01 && (!cur || v > cur.v)) b.keep.set(k, { v, f }); });
              }
            }
          }
          const out = {};
          for (const [n, b] of Object.entries(by)) out[n] = [...new Set([...b.keep.values()].map(x => x.f))].map(f => ({ rows: erows(f[0], f[1], f[2]), off: [f[3], f[4], f[5]], deg: Math.hypot(f[0], f[1], f[2]) }));
          return out;
        })();
        const posesOf = name => {
          if (e.poses && e.poses[name]) return e.poses[name].map(q => ({ rows: q.q ? qrows(q.q) : I3, off: (q.off || [0, 0, 0]).map(Number), deg: q.deg != null ? q.deg : (q.q ? 2 * Math.acos(Math.min(1, Math.abs(q.q[3]))) * 180 / Math.PI : 0) }));
          // travel adds slides on top of the turns in the model's own clips (it can come from the edit, or be
          // stored on the model as m.jointTravel, e.g. the game's step lift and bite lunge that no clip shows)
          const tv = e.travel != null ? e.travel : m.jointTravel;
          const t = tv != null && typeof tv === 'object' && !Array.isArray(tv) ? tv[name] : tv;
          const extra = t == null ? [] : (Array.isArray(t) && Array.isArray(t[0]) ? t : [t]).map(o => ({ rows: I3, off: Array.isArray(o) ? o.map(Number) : Number(o), deg: 0 }));
          return (animPoses[name] || []).concat(extra);
        };
        const want = e.parts ? new Set(e.parts) : null;
        const out = [];
        for (const p of m.parts) {
          if (!p.parent || p.hidden) continue;
          if (want ? !want.has(p.name) : (/jaw|tongue|claw|crystal/i.test(p.name) || !m.joints.some(j => j.b === p.name))) continue;
          const q = part(m, p.parent), A = abs[p.name], B = abs[q.name], g = p.grid;
          // the part's voxels in model space, relative to its pivot (A is the pivot point)
          let cx = 0, cy = 0, cz = 0, n = 0; const near = [];
          for (let z = 0; z < g.sz; z++) for (let y = 0; y < g.sy; y++) for (let x = 0; x < g.sx; x++) {
            if (!g.d[g.i(x, y, z)]) continue;
            const v = [x + 0.5 - p.pivot[0], y + 0.5 - p.pivot[1], z + 0.5 - p.pivot[2]];
            cx += v[0]; cy += v[1]; cz += v[2]; n++; near.push(v);
          }
          if (!n) continue;
          let L = Math.hypot(cx, cy, cz) || 1; const ax = [cx / L, cy / L, cz / L];
          // cross-section radius at the joint: the part's voxels in a thin slice at the pivot, farthest from the axis
          const ds = []; for (const v of near) { const t = v[0] * ax[0] + v[1] * ax[1] + v[2] * ax[2]; if (t < -1 || t > 3) continue; ds.push(Math.hypot(v[0] - t * ax[0], v[1] - t * ax[1], v[2] - t * ax[2])); }
          if (!ds.length) continue;
          ds.sort((a, b) => a - b); let rc = ds[Math.floor(ds.length * 0.85)]; const rmax = ds[ds.length - 1]; // ignore stray bits at the edge
          rc = Math.min(rc + 0.5, 30);
          const P0 = posesOf(p.name).map(o => typeof o.off === 'number' ? [Object.assign({}, o, { off: ax.map(a => a * o.off) }), Object.assign({}, o, { off: ax.map(a => -a * o.off) })] : [o]).flat();
          let away = 0, into = 0, side = 0;
          for (const o of P0) { const al = o.off[0] * ax[0] + o.off[1] * ax[1] + o.off[2] * ax[2]; away = Math.max(away, al); into = Math.max(into, -al); side = Math.max(side, Math.hypot(o.off[0] - al * ax[0], o.off[1] - al * ax[1], o.off[2] - al * ax[2])); }
          const depth = Math.max(2, rc * (e.depth || 0.6)) + away + side * 0.5; // sliding away: a longer plug
          // parent voxels inside the plug: behind the pivot by up to depth, within rc of the axis
          const qg = q.grid, PQ = [A[0] - B[0] + q.pivot[0], A[1] - B[1] + q.pivot[1], A[2] - B[2] + q.pivot[2]];
          const lo = PQ.map(c => Math.floor(c - rc - depth - 1)), hi = PQ.map(c => Math.ceil(c + rc + depth + 1));
          const adds = [];
          for (let z = Math.max(0, lo[2]); z <= Math.min(qg.sz - 1, hi[2]); z++) for (let y = Math.max(0, lo[1]); y <= Math.min(qg.sy - 1, hi[1]); y++) for (let x = Math.max(0, lo[0]); x <= Math.min(qg.sx - 1, hi[0]); x++) {
            const c = qg.d[qg.i(x, y, z)]; if (!c) continue;
            const v = [x + 0.5 - PQ[0], y + 0.5 - PQ[1], z + 0.5 - PQ[2]];
            const t = v[0] * ax[0] + v[1] * ax[1] + v[2] * ax[2];
            if (t < -depth || t > 1.5) continue;
            if (Math.hypot(v[0] - t * ax[0], v[1] - t * ax[1], v[2] - t * ax[2]) > rc + side * 0.5) continue;
            adds.push([Math.round(v[0] - 0.5 + p.pivot[0]), Math.round(v[1] - 0.5 + p.pivot[1]), Math.round(v[2] - 0.5 + p.pivot[2]), c]);
          }
          if (!adds.length) continue;
          const alo = [0, 1, 2].map(i => adds.reduce((a, w) => Math.min(a, w[i]), Infinity)), ahi = [0, 1, 2].map(i => adds.reduce((a, w) => Math.max(a, w[i]), -Infinity));
          const sh = ensure(p, alo, ahi); let k = 0;
          for (const [x, y, z, c] of adds) { const X = x + sh[0], Y = y + sh[1], Z = z + sh[2]; if (!p.grid.get(X, Y, Z)) { p.grid.set(X, Y, Z, c); k++; } }
          // Sliding (a leg lifting into the shell, a head lunging out): the parent keeps a skirt, a copy of the
          // part's end next to the joint as deep as the slide, so the room the part leaves is not an open hole.
          // Skirt: where the part (and what hangs from it) leaves a hole when it slides, the parent keeps a copy
          // of the part there, as deep as the slide. Turning is covered by the plug above.
          const slide = Math.max(into, away, side);
          if (P0.length) {
            const kids = n => [n].concat(m.parts.filter(r => r.parent === n).flatMap(r => kids(r.name)));
            const mov = new Set(), K = (x, y, z) => ((x + 2048) * 4096 + (y + 2048)) * 4096 + (z + 2048);
            for (const nm of kids(p.name)) {
              const r = part(m, nm), Ar = abs[nm], rg = r.grid;
              for (let z = 0; z < rg.sz; z++) for (let y = 0; y < rg.sy; y++) for (let x = 0; x < rg.sx; x++)
                if (rg.d[rg.i(x, y, z)]) mov.add(K(Math.round(x + Ar[0] - r.pivot[0] - A[0]), Math.round(y + Ar[1] - r.pivot[1] - A[1]), Math.round(z + Ar[2] - r.pivot[2] - A[2])));
            }
            const sk = [], pg = p.grid, reach = rmax + slide + 2;
            for (let z = 0; z < pg.sz; z++) for (let y = 0; y < pg.sy; y++) for (let x = 0; x < pg.sx; x++) {
              const c = pg.d[pg.i(x, y, z)]; if (!c) continue;
              const v = [x + 0.5 - p.pivot[0], y + 0.5 - p.pivot[1], z + 0.5 - p.pivot[2]];
              const dist = Math.hypot(v[0], v[1], v[2]); if (dist > reach) continue;
              const t = v[0] * ax[0] + v[1] * ax[1] + v[2] * ax[2];
              let left = false;
              for (const o of P0) {
                const sl = Math.hypot(o.off[0], o.off[1], o.off[2]); if (sl < 0.5 || dist > rmax + sl + 2) continue;
                for (const f of [1, 0.5]) if (!mov.has(K(Math.floor(v[0] - o.off[0] * f), Math.floor(v[1] - o.off[1] * f), Math.floor(v[2] - o.off[2] * f)))) { left = true; break; }
                if (left) break;
              }
              if (left) sk.push([Math.round(v[0] - 0.5 + PQ[0]), Math.round(v[1] - 0.5 + PQ[1]), Math.round(v[2] - 0.5 + PQ[2]), c]);
            }
            if (sk.length) {
              const slo = [0, 1, 2].map(i => sk.reduce((a, w) => Math.min(a, w[i]), Infinity)), shi = [0, 1, 2].map(i => sk.reduce((a, w) => Math.max(a, w[i]), -Infinity));
              const s2 = ensure(q, slo, shi); let ks = 0;
              for (const [x, y, z, c] of sk) { const X = x + s2[0], Y = y + s2[1], Z = z + s2[2]; if (!q.grid.get(X, Y, Z)) { q.grid.set(X, Y, Z, c); ks++; } }
              if (ks) out.push(q.name + ' skirt for ' + p.name + ' +' + ks);
            }
          }
          const j = m.joints.find(j => j.a === q.name && j.b === p.name);
          const r = +(rc * vs * 1.1).toFixed(2);
          if (j) j.r = Math.max(j.r, r); else m.joints.push({ a: q.name, b: p.name, at: A.map(v => +(v * vs).toFixed(2)), r, mode: 'p' });
          if (k) out.push(p.name + ' +' + k);
        }
        if (out.length && !e.parts) m.jointPlugs = 2;
        if (e.travel != null && typeof e.travel === 'object' && !Array.isArray(e.travel)) m.jointTravel = Object.assign({}, m.jointTravel, e.travel);
        return out.length ? 'joint plugs added: ' + out.join(', ') : 'no joints needed plugs';
      }
      case 'add_part': {
        if (m.parts.some(p => p.name === e.name)) throw new Error('A part named ' + e.name + ' already exists');
        if (e.parent) part(m, e.parent);
        const s = e.size ? iv(e.size) : [1, 1, 1];
        m.parts.push({ name: e.name, parent: e.parent || null, size: s, pivot: (e.pivot || [0, 0, 0]).map(Number), offset: (e.offset || [0, 0, 0]).map(Number),
          scale: [1, 1, 1], hidden: false, glow: !!e.glow, grid: new Grid(s[0], s[1], s[2]) });
        return `added part ${e.name}`;
      }
      case 'copy_part': {
        // Duplicates a part (voxels and settings), optionally mirrored left/right (y).
        const src = part(m, e.from);
        if (m.parts.some(p => p.name === e.name)) throw new Error('A part named ' + e.name + ' already exists');
        const g = src.grid.clone();
        const q = Object.assign({}, src, { name: e.name, grid: g, pivot: src.pivot.slice(), offset: (e.offset || src.offset).map(Number), scale: src.scale.slice() });
        if (e.mirror_y) {
          const ng = new Grid(g.sx, g.sy, g.sz);
          for (let z = 0; z < g.sz; z++) for (let y = 0; y < g.sy; y++) for (let x = 0; x < g.sx; x++) ng.set(x, g.sy - 1 - y, z, g.get(x, y, z));
          q.grid = ng; q.pivot = [src.pivot[0], g.sy - src.pivot[1], src.pivot[2]];
          if (!e.offset) q.offset = [src.offset[0], -src.offset[1], src.offset[2]];
        }
        if (e.parent !== undefined) q.parent = e.parent || null;
        m.parts.push(q);
        return `copied ${src.name} to ${e.name}`;
      }
      case 'remove_part': {
        const p = part(m, e.part);
        for (const c of m.parts) if (c.parent === p.name) { c.parent = p.parent; c.offset = [c.offset[0] + p.offset[0], c.offset[1] + p.offset[1], c.offset[2] + p.offset[2]]; }
        m.parts.splice(m.parts.indexOf(p), 1);
        for (const a of Object.values(m.animations)) delete a.tracks[p.name];
        m.joints = m.joints.filter(j => j.a !== p.name && j.b !== p.name);
        return `removed ${p.name}`;
      }
      case 'set_part': {
        const p = part(m, e.part);
        if (e.offset) p.offset = e.offset.map(Number);
        if (e.pivot) p.pivot = e.pivot.map(Number);
        if (e.scale) p.scale = e.scale.map(Number);
        if (e.hidden != null) p.hidden = !!e.hidden;
        if (e.glow != null) p.glow = !!e.glow;
        if (e.parent !== undefined) { if (e.parent) part(m, e.parent); p.parent = e.parent || null; }
        if (e.rename && e.rename !== p.name) {
          if (m.parts.some(q => q.name === e.rename)) throw new Error('A part named ' + e.rename + ' already exists');
          for (const c of m.parts) if (c.parent === p.name) c.parent = e.rename;
          for (const a of Object.values(m.animations)) if (a.tracks[p.name]) { a.tracks[e.rename] = a.tracks[p.name]; delete a.tracks[p.name]; }
          for (const j of m.joints) { if (j.a === p.name) j.a = e.rename; if (j.b === p.name) j.b = e.rename; }
          p.name = e.rename;
        }
        return `updated ${p.name}`;
      }
      case 'set_animation': {
        // Creates or replaces a whole animation clip.
        const tracks = e.tracks || {};
        for (const [pn, ch] of Object.entries(tracks)) {
          if (pn !== '_root') part(m, pn);
          for (const [c, f] of Object.entries(ch)) { if (!CHANNELS.includes(c)) throw new Error('Unknown channel ' + c + ' (use ' + CHANNELS.join(', ') + ')'); compile(String(f)); }
        }
        m.animations[e.name] = { duration: Number(e.duration) || 1, loop: e.loop !== false, tracks };
        return `animation ${e.name} saved`;
      }
      case 'set_track': {
        const a = m.animations[e.animation];
        if (!a) throw new Error('No animation ' + e.animation);
        if (e.part !== '_root') part(m, e.part);
        if (!CHANNELS.includes(e.channel)) throw new Error('Unknown channel ' + e.channel);
        a.tracks[e.part] = a.tracks[e.part] || {};
        if (e.formula == null || e.formula === '') delete a.tracks[e.part][e.channel];
        else { compile(String(e.formula)); a.tracks[e.part][e.channel] = String(e.formula); }
        if (e.duration) a.duration = Number(e.duration);
        return `track ${e.part}.${e.channel} of ${e.animation} ${e.formula ? 'set' : 'removed'}`;
      }
      case 'rename_animation': {
        const a = m.animations[e.animation]; if (!a) throw new Error('No animation ' + e.animation);
        delete m.animations[e.animation]; m.animations[e.name] = a; return `renamed to ${e.name}`;
      }
      case 'delete_animation': delete m.animations[e.animation]; return `deleted animation ${e.animation}`;
      case 'set_joint': {
        // Soft skin blend between two parts (cm, model space). radius 0 removes it.
        part(m, e.a); part(m, e.b);
        m.joints = m.joints.filter(j => !((j.a === e.a && j.b === e.b) || (j.a === e.b && j.b === e.a)));
        if (Number(e.r) > 0) m.joints.push({ a: e.a, b: e.b, at: e.at.map(Number), r: Number(e.r), mode: e.mode === 'z' ? 'z' : 'p' });
        return 'joint updated';
      }
      case 'move_pivot': {
        // Moves a part's joint (its pivot) to model-space voxel point e.to (or by e.by) without moving any voxel:
        // the part's own voxels, its children and its soft-skin joint stay where they are in the model.
        const p = part(m, e.part), abs = absPivots(m), A = abs[p.name];
        const d = e.by ? e.by.map(Number) : e.to.map((v, i) => +v - A[i]);
        if (!d.every(Number.isFinite)) throw new Error('move_pivot needs to: [x,y,z] or by: [x,y,z]');
        if (!p.parent) throw new Error(p.name + ' is the root part; it has no joint to move');
        p.pivot = p.pivot.map((v, i) => v + d[i]);
        p.offset = p.offset.map((v, i) => v + d[i]);
        for (const c of m.parts) if (c.parent === p.name) c.offset = c.offset.map((v, i) => v - d[i]);
        const vs = m.voxelSize || 1;
        for (const j of m.joints) if (j.b === p.name && j.a === p.parent) j.at = A.map((v, i) => +((v + d[i]) * vs).toFixed(2));
        return `moved the ${p.name} joint by [${d.map(v => +v.toFixed(2)).join(', ')}] voxels`;
      }
      case 'assign_voxels': {
        // Moves voxels into another part without moving them in the model. e.voxels: [[part, x, y, z], ...]
        // in each part's own grid; e.dir (optional [x,y,z] model direction) also takes the voxels of the same
        // part behind each one, all the way through it, like a cookie cutter.
        const to = part(m, e.to), abs = absPivots(m), At = abs[to.name];
        const take = new Map(); // part -> Set of 'x,y,z'
        const add = (pn, x, y, z) => { const g = part(m, pn).grid; if (!g.get(x, y, z)) return; (take.get(pn) || take.set(pn, new Set()).get(pn)).add(x + ',' + y + ',' + z); };
        const dir = e.dir ? (() => { const L = Math.hypot(...e.dir) || 1; return e.dir.map(v => v / L); })() : null;
        for (const [pn, x, y, z] of e.voxels || []) {
          if (pn === to.name) continue;
          add(pn, x, y, z);
          if (dir) { const g = part(m, pn).grid; for (let k = 0.5; k < g.sx + g.sy + g.sz; k += 0.5) { const q = [x + dir[0] * k, y + dir[1] * k, z + dir[2] * k].map(Math.round); if (q[0] < 0 || q[1] < 0 || q[2] < 0 || q[0] >= g.sx || q[1] >= g.sy || q[2] >= g.sz) break; add(pn, ...q); } }
        }
        const moves = [];
        for (const [pn, set] of take) {
          const p = part(m, pn), As = abs[pn];
          for (const k of set) { const [x, y, z] = k.split(',').map(Number); moves.push([p, x, y, z, [As[0] + x - p.pivot[0] - At[0] + to.pivot[0], As[1] + y - p.pivot[1] - At[1] + to.pivot[1], As[2] + z - p.pivot[2] - At[2] + to.pivot[2]].map(Math.round)]); }
        }
        if (!moves.length) return 'no voxels to move';
        const lo = [Infinity, Infinity, Infinity], hi = [-Infinity, -Infinity, -Infinity];
        for (const mv of moves) for (let i = 0; i < 3; i++) { lo[i] = Math.min(lo[i], mv[4][i]); hi[i] = Math.max(hi[i], mv[4][i]); }
        const sh = ensure(to, lo, hi);
        const by = {};
        for (const [p, x, y, z, q] of moves) { const c = p.grid.get(x, y, z); p.grid.set(x, y, z, 0); to.grid.set(q[0] + sh[0], q[1] + sh[1], q[2] + sh[2], c); by[p.name] = (by[p.name] || 0) + 1; }
        return `moved ${moves.length} voxels into ${to.name} (from ${Object.entries(by).map(([k, v]) => k + ' ' + v).join(', ')})`;
      }
      case 'set_density': {
        // Re-cuts the whole model at a new voxel size (cm) without changing its size, joints or animations:
        // smaller voxels = more detail (and more voxels to draw). Each new voxel takes the old voxel at its centre;
        // when voxels get bigger, a new voxel is filled if enough of the old ones under it were, in their most common colour.
        const vs = m.voxelSize || 1, ns = Number(e.cm);
        if (!(ns > 0)) throw new Error('set_density needs cm > 0');
        const k = vs / ns;
        if (Math.abs(k - 1) < 1e-6) return 'the model is already at ' + ns + ' cm voxels';
        let count = 0; for (const p of m.parts) count += p.grid.count();
        const est = Math.round(count * k * k * k);
        if (est > (e.max || 3e6)) throw new Error('At ' + ns + ' cm this model would have about ' + est.toLocaleString('en-US') + ' voxels, too many to work with here (the limit is ' + (e.max || 3e6).toLocaleString('en-US') + ').');
        const abs = absPivots(m), n = Math.max(1, Math.ceil(1 / k)), need = Math.max(1, Math.round(n * n * n * 0.4));
        const out = {};
        for (const p of m.parts) {
          const g = p.grid, A = abs[p.name], O = [A[0] - p.pivot[0], A[1] - p.pivot[1], A[2] - p.pivot[2]];
          const O2 = O.map(v => Math.floor(v * k + 1e-6)), E2 = [g.sx, g.sy, g.sz].map((sz, i) => Math.ceil((O[i] + sz) * k - 1e-6));
          const S2 = E2.map((v, i) => Math.max(1, v - O2[i]));
          if (S2[0] * S2[1] * S2[2] > 4e6) throw new Error(p.name + ' would be too large at ' + ns + ' cm (' + S2.join('x') + ').');
          const ng = new Grid(S2[0], S2[1], S2[2]), tally = new Map();
          for (let Z = 0; Z < S2[2]; Z++) for (let Y = 0; Y < S2[1]; Y++) for (let X = 0; X < S2[0]; X++) {
            let filled = 0, best = 0, bestN = 0; tally.clear();
            for (let c = 0; c < n; c++) for (let b = 0; b < n; b++) for (let a = 0; a < n; a++) {
              const v = g.get(Math.floor((O2[0] + X + (a + 0.5) / n) / k - O[0] + 1e-6), Math.floor((O2[1] + Y + (b + 0.5) / n) / k - O[1] + 1e-6), Math.floor((O2[2] + Z + (c + 0.5) / n) / k - O[2] + 1e-6));
              if (!v) continue; filled++; const t = (tally.get(v) || 0) + 1; tally.set(v, t); if (t > bestN) { bestN = t; best = v; }
            }
            if (filled >= need) ng.d[ng.i(X, Y, Z)] = best;
          }
          out[p.name] = { grid: ng, pivot: [A[0] * k - O2[0], A[1] * k - O2[1], A[2] * k - O2[2]] };
        }
        for (const p of m.parts) { p.grid = out[p.name].grid; p.pivot = out[p.name].pivot; p.offset = p.offset.map(v => v * k); }
        if (m.jointTravel) for (const [kk, t] of Object.entries(m.jointTravel)) m.jointTravel[kk] = Array.isArray(t) ? t.map(v => Array.isArray(v) ? v.map(w => w * k) : v * k) : t * k;
        m.voxelSize = ns;
        let after = 0; for (const p of m.parts) after += p.grid.count();
        return `re-cut at ${ns} cm voxels (${count.toLocaleString('en-US')} -> ${after.toLocaleString('en-US')} voxels)`;
      }
      case 'set_voxel_size': m.voxelSize = Number(e.cm); return `voxel size is now ${m.voxelSize} cm`;
      default: throw new Error('Unknown edit op "' + e.op + '"');
    }
  }

  // ---------------------------------------------------------------------------------------
  // Animation formulas: a tiny safe expression language (no eval).
  // Variables: t (seconds into the clip), p (0..1 through the clip), PI.
  // Functions: sin cos tan abs min max clamp lerp ease smooth floor ceil round sqrt pow sign mod step
  // Operators: + - * / % ** ( ) ?: < > <= >= == != && || !
  // ---------------------------------------------------------------------------------------
  const CHANNELS = ['pitch', 'yaw', 'roll', 'x', 'y', 'z', 'sx', 'sy', 'sz', 'show'];
  const FN = {
    sin: Math.sin, cos: Math.cos, tan: Math.tan, abs: Math.abs, min: Math.min, max: Math.max, floor: Math.floor, ceil: Math.ceil,
    round: Math.round, sqrt: Math.sqrt, pow: Math.pow, sign: Math.sign, atan2: Math.atan2,
    clamp: (v, a, b) => Math.max(a, Math.min(b, v)), lerp: (a, b, k) => a + (b - a) * k,
    ease: k => { k = Math.max(0, Math.min(1, k)); return 1 - (1 - k) * (1 - k); },
    smooth: k => { k = Math.max(0, Math.min(1, k)); return k * k * (3 - 2 * k); },
    mod: (a, b) => ((a % b) + b) % b, step: (e, x) => (x >= e ? 1 : 0),
  };
  const cache = new Map();
  function compile(src) {
    if (cache.has(src)) return cache.get(src);
    const toks = [];
    const re = /\s*(?:(\d+\.?\d*(?:e[+-]?\d+)?|\.\d+)|([A-Za-z_]\w*)|(\*\*|<=|>=|==|!=|&&|\|\||[-+*/%()?:<>!,]))/gy;
    let m, pos = 0;
    const s = src.trim();
    while (pos < s.length) {
      re.lastIndex = pos;
      m = re.exec(s);
      if (!m) throw new Error('Formula "' + src + '": unexpected "' + s.slice(pos, pos + 8) + '"');
      pos = re.lastIndex;
      if (m[1] !== undefined) toks.push({ k: 'n', v: parseFloat(m[1]) });
      else if (m[2] !== undefined) toks.push({ k: 'id', v: m[2] });
      else toks.push({ k: 'op', v: m[3] });
    }
    let i = 0;
    const peek = () => toks[i], next = () => toks[i++];
    const expect = v => { const t = next(); if (!t || t.v !== v) throw new Error('Formula "' + src + '": expected "' + v + '"'); };
    const BIN = { '||': 1, '&&': 2, '==': 3, '!=': 3, '<': 4, '>': 4, '<=': 4, '>=': 4, '+': 5, '-': 5, '*': 6, '/': 6, '%': 6, '**': 8 };
    function primary() {
      const t = next();
      if (!t) throw new Error('Formula "' + src + '" ends early');
      if (t.k === 'n') return () => t.v;
      if (t.k === 'op' && t.v === '(') { const e = ternary(); expect(')'); return e; }
      if (t.k === 'op' && (t.v === '-' || t.v === '+' || t.v === '!')) { const e = unary(); return t.v === '-' ? s => -e(s) : t.v === '!' ? s => (e(s) ? 0 : 1) : e; }
      if (t.k === 'id') {
        if (peek() && peek().v === '(') {
          const f = FN[t.v]; if (!f) throw new Error('Formula "' + src + '": unknown function ' + t.v);
          next(); const args = [];
          if (peek() && peek().v !== ')') { args.push(ternary()); while (peek() && peek().v === ',') { next(); args.push(ternary()); } }
          expect(')');
          return s => f.apply(null, args.map(a => a(s)));
        }
        if (t.v === 't') return s => s.t;
        if (t.v === 'p') return s => s.p;
        if (t.v === 'PI') return () => Math.PI;
        throw new Error('Formula "' + src + '": unknown name ' + t.v + ' (use t, p or PI)');
      }
      throw new Error('Formula "' + src + '": unexpected "' + t.v + '"');
    }
    function unary() { return primary(); }
    function binary(minP) {
      let lhs = unary();
      for (;;) {
        const t = peek();
        if (!t || t.k !== 'op' || !(t.v in BIN) || BIN[t.v] < minP) return lhs;
        next();
        const pr = BIN[t.v];
        const rhs = binary(t.v === '**' ? pr : pr + 1);
        const a = lhs, op = t.v;
        lhs = ({
          '||': s => (a(s) || rhs(s)), '&&': s => (a(s) && rhs(s)), '==': s => +(a(s) === rhs(s)), '!=': s => +(a(s) !== rhs(s)),
          '<': s => +(a(s) < rhs(s)), '>': s => +(a(s) > rhs(s)), '<=': s => +(a(s) <= rhs(s)), '>=': s => +(a(s) >= rhs(s)),
          '+': s => a(s) + rhs(s), '-': s => a(s) - rhs(s), '*': s => a(s) * rhs(s), '/': s => a(s) / rhs(s), '%': s => a(s) % rhs(s), '**': s => a(s) ** rhs(s),
        })[op];
      }
    }
    function ternary() {
      const c = binary(1);
      if (peek() && peek().v === '?') { next(); const a = ternary(); expect(':'); const b = ternary(); return s => (c(s) ? a(s) : b(s)); }
      return c;
    }
    const fn = ternary();
    if (i < toks.length) throw new Error('Formula "' + src + '": unexpected "' + toks[i].v + '"');
    const safe = s => { const v = +fn(s); return Number.isFinite(v) ? v : 0; };
    cache.set(src, safe);
    return safe;
  }

  // Keyframe channels, as the Animation Studio exports them (cm-anim v1; same maths as its anim-core.js).
  function ease(name, u) {
    switch (name) {
      case 'linear': return u;
      case 'smooth': return u * u * (3 - 2 * u);
      case 'in': return u * u;
      case 'out': return 1 - (1 - u) * (1 - u);
      case 'back': { const c1 = 1.70158, c3 = c1 + 1, v = u - 1; return 1 + c3 * v * v * v + c1 * v * v; }
      case 'step': return 0;
      default: return u;
    }
  }
  // keys: [[t, v, ease?], ...] sorted by t. Returns the channel value at time t (already wrapped for loops).
  function evalKeys(keys, t, dur, loop) {
    const n = keys.length;
    if (!n) return 0;
    if (n === 1) return +keys[0][1];
    const T = i => +keys[i][0], Vv = i => +keys[i][1];
    let i = -1;
    for (let k = 0; k < n; k++) if (T(k) <= t) i = k;
    let a, b, ta, tb, ia, ib;
    if (i === -1) {
      if (!loop) return Vv(0);
      ia = n - 1; ib = 0; ta = T(n - 1) - dur; tb = T(0);
    } else if (i === n - 1) {
      if (!loop) return Vv(n - 1);
      ia = n - 1; ib = 0; ta = T(n - 1); tb = T(0) + dur;
    } else { ia = i; ib = i + 1; ta = T(ia); tb = T(ib); }
    a = Vv(ia); b = Vv(ib);
    const span = tb - ta;
    if (span <= 1e-6) return b;
    const u = Math.max(0, Math.min(1, (t - ta) / span));
    const e = keys[ia][2] || 'auto';
    if (e !== 'auto') return a + (b - a) * ease(e, u);
    // Catmull-Rom tangents (time-aware), wrapping for loops, one-sided at the ends otherwise.
    const tan = k => {
      let pk, nk, tp, tn;
      // A looping clip often repeats its first key at t = duration; skip that twin when wrapping.
      const dup = loop && n >= 3 && T(n - 1) >= dur - 1e-4 && T(0) <= 1e-4;
      if (k > 0) { pk = k - 1; tp = T(pk); } else if (loop) { pk = dup ? n - 2 : n - 1; tp = T(pk) - dur; } else { pk = k; tp = T(k); }
      if (k < n - 1) { nk = k + 1; tn = T(nk); } else if (loop) { nk = dup ? 1 : 0; tn = T(nk) + dur; } else { nk = k; tn = T(k); }
      if (tn - tp <= 1e-6) return 0;
      return (Vv(nk) - Vv(pk)) / (tn - tp);
    };
    const m0 = tan(ia) * span, m1 = tan(ib) * span;
    const u2 = u * u, u3 = u2 * u;
    return (2 * u3 - 3 * u2 + 1) * a + (u3 - 2 * u2 + u) * m0 + (-2 * u3 + 3 * u2) * b + (u3 - u2) * m1;
  }
  // Pose of every part (and _root) at time t of a clip: {pitch,yaw,roll,x,y,z,sx,sy,sz,show}.
  // clipName is one of the model's clips, or a clip object (e.g. a Studio .cmanim.json).
  function pose(m, clipName, t) {
    const a = clipName && (typeof clipName === 'object' ? clipName : m.animations[clipName]);
    const out = {};
    const names = ['_root'].concat(m.parts.map(p => p.name));
    const dur = a ? Math.max(0.01, a.duration || 1) : 1;
    const tt = a ? (a.loop === false ? Math.min(t, dur) : ((t % dur) + dur) % dur) : 0;
    const s = { t: tt, p: tt / dur };
    for (const n of names) {
      const p = n === '_root' ? null : m.parts.find(q => q.name === n);
      const base = p ? p.scale : [1, 1, 1];
      const r = { pitch: 0, yaw: 0, roll: 0, x: 0, y: 0, z: 0, sx: base[0], sy: base[1], sz: base[2], show: p && p.hidden ? 0 : 1 };
      const tr = a && a.tracks[n];
      if (tr) for (const [c, f] of Object.entries(tr)) { if (!(c in r)) continue; try { r[c] = Array.isArray(f) ? evalKeys(f, tt, dur, a.loop !== false) : typeof f === 'number' ? f : compile(String(f))(s); } catch (e) { /* bad formula: keep rest */ } }
      if (tr && tr.show !== undefined) r.show = r.show > 0.5 ? 1 : 0;
      out[n] = r;
    }
    return out;
  }

  // ---------------------------------------------------------------------------------------
  // .cmvox export (the file ACMCombatCharacter::LoadVoxelModel reads)
  // ---------------------------------------------------------------------------------------
  function absPivots(m) {
    const abs = {};
    const get = p => {
      if (abs[p.name]) return abs[p.name];
      const par = p.parent ? get(part(m, p.parent)) : [0, 0, 0];
      return (abs[p.name] = [par[0] + p.offset[0], par[1] + p.offset[1], par[2] + p.offset[2]]);
    };
    for (const p of m.parts) get(p);
    return abs;
  }
  function toCmvox(m) {
    const abs = absPivots(m);
    // Parents must come before children.
    const order = [], seen = new Set();
    const visit = p => { if (seen.has(p.name)) return; if (p.parent) visit(part(m, p.parent)); seen.add(p.name); order.push(p); };
    m.parts.forEach(visit);
    const used = new Set(); for (const p of m.parts) for (const v of p.grid.d) if (v) used.add(v);
    const cols = [...used].sort((a, b) => a - b), remap = new Map(cols.map((c, i) => [c, i]));
    const lines = ['CMVOX 1', 'origin 0 0 0', 'voxelsize ' + (m.voxelSize || 1), 'colors ' + cols.length];
    for (const c of cols) lines.push(m.palette[c].join(' '));
    const notes = [];
    for (const p of order) {
      const A = abs[p.name], g = p.grid;
      const o = [A[0] - p.pivot[0], A[1] - p.pivot[1], A[2] - p.pivot[2]];
      const off = o.map(v => Math.round(v));
      if (o.some((v, i) => Math.abs(v - off[i]) > 1e-3)) notes.push(`${p.name}: voxels snapped by ${o.map((v, i) => (off[i] - v).toFixed(2)).join(',')} to whole voxels`);
      if (p.scale.some(v => Math.abs(v - 1) > 1e-6)) notes.push(`${p.name}: rest scale ${p.scale.join(',')} is not stored in .cmvox; set it in C++`);
      if (p.hidden) notes.push(`${p.name}: starts hidden in the viewer; hide it in C++ after loading`);
      const vox = [];
      for (let z = 0; z < g.sz; z++) for (let y = 0; y < g.sy; y++) for (let x = 0; x < g.sx; x++) { const v = g.d[g.i(x, y, z)]; if (v) vox.push(`${x + off[0]} ${y + off[1]} ${z + off[2]} ${remap.get(v)}`); }
      lines.push(`part ${p.name} ${p.parent || '-'} ${A.map(v => +v.toFixed(4)).join(' ')} ${p.glow ? 1 : 0} ${vox.length}`);
      for (const v of vox) lines.push(v);
    }
    return { text: lines.join('\n') + '\n', notes };
  }

  const api = { Grid, decode, encode, clone, part, overview, viewPart, applyEdit, compile, pose, toCmvox, absPivots, bounds, CHANNELS, glyph, rleEncode, rleDecode };
  if (typeof module !== 'undefined' && module.exports) module.exports = api; else root.CMCore = api;
})(typeof self !== 'undefined' ? self : this);
