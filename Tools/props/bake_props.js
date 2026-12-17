// Bakes the Asset Extractor's models into game files: Content/Models/Props/<name>.cmmodel.json.
// Run:  node Tools/props/bake_props.js            (every model in Tools/props/source)
// The game can't evaluate the Extractor's animation formulas, so each clip is sampled here into
// keyframes ("baked"): per animated part, frames of [pitch, yaw, roll, x, y, z] (degrees, cm).
// Also stores the model's bounds in cm and, for walkable structures, the height of the deck.
const fs = require('fs');
const path = require('path');
const C = require('./model-core.js');

const SRC = path.join(__dirname, 'source');
const OUT = path.join(__dirname, '..', '..', 'Content', 'Models', 'Props');
const FPS = 30;

function bounds(m) {
  const abs = C.absPivots(m), lo = [Infinity, Infinity, Infinity], hi = [-Infinity, -Infinity, -Infinity];
  for (const p of m.parts) {
    const b = C.bounds(p); if (!b || p.hidden) continue;
    const A = abs[p.name];
    for (let k = 0; k < 3; k++) { lo[k] = Math.min(lo[k], A[k] + b.lo[k] - p.pivot[k]); hi[k] = Math.max(hi[k], A[k] + b.hi[k] + 1 - p.pivot[k]); }
  }
  return { min: lo.map(v => +(v * m.voxelSize).toFixed(2)), max: hi.map(v => +(v * m.voxelSize).toFixed(2)) };
}

// The deck of a bridge or jetty: the lowest model-space height (voxels) with the widest walkable layer,
// counted as the top of a run of filled voxels covering at least 30% of the footprint.
function deckTop(m) {
  const abs = C.absPivots(m), cols = new Map();
  for (const p of m.parts) {
    const g = p.grid, A = abs[p.name];
    for (let z = 0; z < g.sz; z++) for (let y = 0; y < g.sy; y++) for (let x = 0; x < g.sx; x++) {
      if (!g.d[g.i(x, y, z)] || g.get(x, y, z + 1)) continue; // a top face
      const X = Math.round(A[0] + x - p.pivot[0]), Y = Math.round(A[1] + y - p.pivot[1]), Z = Math.round(A[2] + z + 1 - p.pivot[2]);
      cols.set(Z, (cols.get(Z) || 0) + 1);
    }
  }
  let best = null, bestN = 0;
  for (const [z, n] of cols) if (n > bestN) { best = z; bestN = n; }
  return best == null ? null : +(best * m.voxelSize).toFixed(2);
}

function bake(m) {
  const baked = {};
  for (const [name, clip] of Object.entries(m.animations || {})) {
    const dur = Math.max(0.05, clip.duration || 1), n = Math.max(2, Math.round(dur * FPS));
    const parts = Object.keys(clip.tracks || {}).filter(p => p === '_root' || m.parts.some(q => q.name === p));
    const tracks = {};
    for (const pn of parts) tracks[pn] = [];
    for (let f = 0; f < n; f++) {
      const t = clip.loop === false ? (f / (n - 1)) * dur : (f / n) * dur;
      const ps = C.pose(m, clip, t);
      for (const pn of parts) { const r = ps[pn]; tracks[pn].push(...[r.pitch, r.yaw, r.roll, r.x, r.y, r.z].map(v => +v.toFixed(3))); }
    }
    baked[name] = { fps: FPS, frames: n, loop: clip.loop !== false, tracks };
  }
  return baked;
}

fs.mkdirSync(OUT, { recursive: true });
for (const f of fs.readdirSync(SRC).filter(f => f.endsWith('.json')).sort()) {
  const raw = JSON.parse(fs.readFileSync(path.join(SRC, f), 'utf8'));
  const m = C.decode(raw);
  const out = Object.assign({}, raw);
  out.source = 'Asset Extractor (Tools/props/source/' + f + ')';
  out.bounds = bounds(m);
  if (raw.kind === 'structure') out.deckTop = deckTop(m);
  out.baked = bake(m);
  const name = f.replace(/\.json$/, '');
  fs.writeFileSync(path.join(OUT, name + '.cmmodel.json'), JSON.stringify(out));
  console.log(name.padEnd(24), raw.kind.padEnd(10), 'voxel', raw.voxelSize, 'cm, parts', m.parts.length, 'bounds', JSON.stringify(out.bounds), out.deckTop != null ? 'deck ' + out.deckTop : '', Object.keys(out.baked).join(','));
}
