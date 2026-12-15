// Joint-gap check for a jointed voxel model (the Behemoth Snapper).
//
//   node Tools/model_workshop/joint_gaps.mjs <model.cmmodel.json> <joint_ranges.json> [--max 1.5] [--json out.json] [--baseline base.json]
//
// The Snapper's saved fight ranges and today's results: Tools/model_workshop/snapper_joint_ranges.json and
// snapper_joint_gaps_baseline.json. With --baseline, the check fails only when a joint gets worse than
// the baseline by more than half a voxel (a regression test for a new model or new animation).
//
// joint_ranges.json comes from the game (test 27, CMTest071 27, written to Saved*/snapper_joint_ranges.json):
// for each bending part, the poses it reached in a real fight (turn as a quaternion in its parent's frame,
// pivot shift in voxels): the extremes of each turn axis, the largest turn and the largest shift.
//
// For each joint and each pose, the part and everything hanging from it (with its joint plug) is turned
// about its pivot and shifted, the rest of the body stays. Around the joint, every cell that was body at
// rest and is now empty AND open to the air (reachable from outside through empty cells, so the camera can
// look into it) is an opened cell; the crack width there is twice its distance to the nearest body, so a
// crack one cell wide between two faces is 1. The widest crack per joint and its pose are reported.
// Exit code 1 when any joint's worst gap is over --max (default 1.5 voxels), or with --baseline, worse than it.
import fs from 'fs';
import path from 'path';
import { createRequire } from 'module';
import { fileURLToPath } from 'url';

const require = createRequire(import.meta.url);
const here = path.dirname(fileURLToPath(import.meta.url));
const C = require(path.join(here, 'app', 'model-core.js'));

const args = process.argv.slice(2);
const opt = (k, d) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : d; };
const [modelPath, rangesPath] = args.filter((a, i) => !a.startsWith('--') && !(i > 0 && args[i - 1].startsWith('--')));
if (!modelPath || !rangesPath) { console.error('usage: joint_gaps.mjs <model.cmmodel.json> <joint_ranges.json> [--max 1.5] [--json out.json]'); process.exit(2); }
const MAX = parseFloat(opt('--max', '1.5'));

const m = C.decode(JSON.parse(fs.readFileSync(modelPath, 'utf8')));
const ranges = JSON.parse(fs.readFileSync(rangesPath, 'utf8'));

// Absolute pivots and each part's voxels in model cells (as the .cmvox export snaps them).
const abs = {};
const getAbs = p => abs[p.name] || (abs[p.name] = (p.parent ? getAbs(m.parts.find(q => q.name === p.parent)) : [0, 0, 0]).map((v, i) => v + p.offset[i]));
m.parts.forEach(getAbs);
const key = (x, y, z) => (x + 2048) * 16777216 + (y + 2048) * 4096 + (z + 2048);
const cells = {};
const all = new Set();
for (const p of m.parts) {
  const A = abs[p.name], g = p.grid, o = [0, 1, 2].map(i => Math.round(A[i] - p.pivot[i]));
  const list = [];
  for (let z = 0; z < g.sz; z++) for (let y = 0; y < g.sy; y++) for (let x = 0; x < g.sx; x++) {
    if (!g.d[g.i(x, y, z)]) continue;
    const c = [x + o[0], y + o[1], z + o[2]];
    list.push(c); all.add(key(...c));
  }
  cells[p.name] = list;
}
const N6 = [[1, 0, 0], [-1, 0, 0], [0, 1, 0], [0, -1, 0], [0, 0, 1], [0, 0, -1]];
const outer = c => N6.some(d => !all.has(key(c[0] + d[0], c[1] + d[1], c[2] + d[2])));

// Nearest-point lookup in a bucketed set of float points (bucket = 1 voxel).
function bucketed(points) {
  const b = new Map();
  for (const p of points) { const k = key(Math.floor(p[0]), Math.floor(p[1]), Math.floor(p[2])); let a = b.get(k); if (!a) b.set(k, a = []); a.push(p); }
  return (q, rmax = 24) => {
    const fx = Math.floor(q[0]), fy = Math.floor(q[1]), fz = Math.floor(q[2]);
    let best = Infinity;
    for (let r = 0; r <= rmax; r++) {
      for (let dx = -r; dx <= r; dx++) for (let dy = -r; dy <= r; dy++) for (let dz = -r; dz <= r; dz++) {
        if (Math.max(Math.abs(dx), Math.abs(dy), Math.abs(dz)) !== r) continue;
        const a = b.get(key(fx + dx, fy + dy, fz + dz)); if (!a) continue;
        for (const p of a) { const d = Math.hypot(p[0] - q[0], p[1] - q[1], p[2] - q[2]); if (d < best) best = d; }
      }
      if (best <= r) return best; // nothing in a farther ring can beat it
    }
    return best;
  };
}
function rotate(q, v) { // quaternion [x, y, z, w] applied to v
  const [x, y, z, w] = q, [vx, vy, vz] = v;
  const tx = 2 * (y * vz - z * vy), ty = 2 * (z * vx - x * vz), tz = 2 * (x * vy - y * vx);
  return [vx + w * tx + (y * tz - z * ty), vy + w * ty + (z * tx - x * tz), vz + w * tz + (x * ty - y * tx)];
}

// Inverse of a quaternion turn.
const inv = q => [-q[0], -q[1], -q[2], q[3]];
const kids = {}; for (const p of m.parts) if (p.parent) (kids[p.parent] = kids[p.parent] || []).push(p.name);
const subtree = n => [n, ...(kids[n] || []).flatMap(subtree)];

const rows = [];
for (const p of m.parts) {
  const poses = ranges[p.name];
  if (!p.parent || !poses) continue;
  const moving = new Set(subtree(p.name));
  const movSet = new Set(), stat = new Set();
  for (const q of m.parts) for (const c of cells[q.name]) (moving.has(q.name) ? movSet : stat).add(key(...c));
  const A = abs[p.name];
  // The joint's neighbourhood: a box around the pivot as big as the seam between the part and its parent.
  const par = new Set(cells[p.parent].map(c => key(...c)));
  const own0 = new Set(cells[p.name].map(c => key(...c)));
  const seam = cells[p.name].filter(c => N6.some(d => par.has(key(c[0] + d[0], c[1] + d[1], c[2] + d[2]))));
  let R = 4; for (const c of seam) R = Math.max(R, Math.hypot(c[0] + 0.5 - A[0], c[1] + 0.5 - A[1], c[2] + 0.5 - A[2]));
  R = Math.ceil(R + 4);
  const lo = A.map(v => Math.floor(v - R)), n = 2 * R + 1, idx = (x, y, z) => (x * n + y) * n + z;
  // Near the seam: cells within NEAR voxels of where the part and its parent touch at rest. A crack is
  // only looked for there (farther off, empty space is just the room the part swung out of).
  const NEAR = 3, near = new Uint8Array(n * n * n);
  const parSeam = cells[p.parent].filter(c => N6.some(d => own0.has(key(c[0] + d[0], c[1] + d[1], c[2] + d[2]))));
  for (const c of [...seam, ...parSeam]) {
    for (let a = -NEAR; a <= NEAR; a++) for (let b = -NEAR; b <= NEAR; b++) for (let e = -NEAR; e <= NEAR; e++) {
      const x = c[0] + a - lo[0], y = c[1] + b - lo[1], z = c[2] + e - lo[2];
      if (x >= 0 && y >= 0 && z >= 0 && x < n && y < n && z < n) near[idx(x, y, z)] = 1;
    }
  }
  let worst = { gap: 0, cells: 0, why: '-', deg: 0, shift: 0 };
  for (const pose of poses) {
    const shift = Math.hypot(...pose.off);
    if (!(pose.deg > 0.05 || shift > 0.05)) continue;
    const qi = inv(pose.q);
    const rest = new Uint8Array(n * n * n), now = new Uint8Array(n * n * n); // now: 1 static body, 2 moving part
    for (let x = 0; x < n; x++) for (let y = 0; y < n; y++) for (let z = 0; z < n; z++) {
      const X = lo[0] + x, Y = lo[1] + y, Z = lo[2] + z, k = key(X, Y, Z), i = idx(x, y, z);
      rest[i] = all.has(k) ? 1 : 0;
      if (stat.has(k)) { now[i] = 1; continue; }
      // Where in the moving parts' rest frame does this cell's centre come from?
      const r = rotate(qi, [X + 0.5 - A[0] - pose.off[0], Y + 0.5 - A[1] - pose.off[1], Z + 0.5 - A[2] - pose.off[2]]);
      if (movSet.has(key(Math.floor(A[0] + r[0]), Math.floor(A[1] + r[1]), Math.floor(A[2] + r[2])))) now[i] = 2;
    }
    // Empty now and reachable from the open air through empty cells: what the camera can see into.
    const seen = new Uint8Array(n * n * n), queue = [];
    for (let i = 0; i < n * n * n; i++) if (!now[i] && !rest[i]) { seen[i] = 1; queue.push(i); }
    for (let h = 0; h < queue.length; h++) {
      const i = queue[h], z = i % n, y = ((i - z) / n) % n, x = (i - z - y * n) / (n * n);
      for (const d of N6) {
        const a = x + d[0], b = y + d[1], c = z + d[2];
        if (a < 0 || b < 0 || c < 0 || a >= n || b >= n || c >= n) continue;
        const j = idx(a, b, c); if (seen[j] || now[j]) continue; seen[j] = 1; queue.push(j);
      }
    }
    // The nearest cell of a kind (1 static, 2 moving) from (x, y, z): its offset, or null.
    const nearest = (x, y, z, kind, dmax) => {
      let best = null, bd = Infinity;
      for (let d = 1; d <= dmax; d++) {
        for (let a = -d; a <= d; a++) for (let b = -d; b <= d; b++) for (let c = -d; c <= d; c++) {
          if (Math.max(Math.abs(a), Math.abs(b), Math.abs(c)) !== d) continue;
          const xx = x + a, yy = y + b, zz = z + c; if (xx < 0 || yy < 0 || zz < 0 || xx >= n || yy >= n || zz >= n) continue;
          if (now[idx(xx, yy, zz)] !== kind) continue;
          const e = Math.hypot(a, b, c); if (e < bd) { bd = e; best = [a, b, c]; }
        }
        if (best && bd <= d) break;
      }
      return best ? { v: best, d: bd } : null;
    };
    // A crack cell: body at rest, open air now, with the joint's two sides on opposite sides of it (not
    // the room a part simply swung out of). Its width: twice the distance to the nearer side, less one
    // (a crack is widest in its middle; a sliver along one side, with the other side far off, counts 1).
    let gap = 0, count = 0, gapAt = null, gapSides = null;
    for (let x = 1; x < n - 1; x++) for (let y = 1; y < n - 1; y++) for (let z = 1; z < n - 1; z++) {
      const i = idx(x, y, z); if (!rest[i] || now[i] || !seen[i] || !near[i]) continue;
      const s1 = nearest(x, y, z, 1, 12), s2 = s1 && nearest(x, y, z, 2, 12);
      if (!s1 || !s2) continue;
      const cos = (s1.v[0] * s2.v[0] + s1.v[1] * s2.v[1] + s1.v[2] * s2.v[2]) / (s1.d * s2.d);
      if (cos > -0.5) continue;
      count++;
      const w = Math.round((2 * Math.min(s1.d, s2.d) - 1) * 10) / 10;
      if (w > gap) { gap = w; gapAt = [lo[0] + x + 0.5 - A[0], lo[1] + y + 0.5 - A[1], lo[2] + z + 0.5 - A[2]].map(v => +v.toFixed(1)); gapSides = [+s1.d.toFixed(1), +s2.d.toFixed(1)]; }
    }
    if (gap > worst.gap || (gap === worst.gap && count > worst.cells)) worst = { gap, cells: count, why: pose.why, deg: pose.deg, shift, at: gapAt, sides: gapSides };
  }
  rows.push({ joint: p.name, parent: p.parent, worstGap: worst.gap, openCells: worst.cells, pose: worst.why, deg: +worst.deg.toFixed(1), shift: +worst.shift.toFixed(2), at: worst.at, sides: worst.sides, R });
}
rows.sort((a, b) => b.worstGap - a.worstGap);
console.log(`joint gaps for ${path.basename(modelPath)} (${rows.length} joints, poses from ${path.basename(rangesPath)}; gap in voxels, 0 = still touching)`);
for (const r of rows) console.log(`  ${r.joint.padEnd(7)} on ${r.parent.padEnd(7)} widest open crack ${String(r.worstGap).padStart(2)} vox, ${String(r.openCells).padStart(5)} body voxels opened to the air, at ${r.pose} (${r.deg} deg, shift ${r.shift} vox)`);
const base = opt('--baseline') ? JSON.parse(fs.readFileSync(opt('--baseline'), 'utf8')) : null;
const limit = r => { const b = base && base.find(q => q.joint === r.joint); return b ? Math.max(MAX, b.worstGap + 0.5) : MAX; };
const bad = rows.filter(r => r.worstGap > limit(r));
console.log(bad.length ? `FAIL: ${bad.length} joint(s) open wider than ${base ? 'the baseline' : MAX + ' voxels'}: ${bad.map(r => r.joint).join(', ')}` : `PASS: no joint opens wider than ${base ? 'the baseline' : MAX + ' voxels'}`);
if (opt('--json')) fs.writeFileSync(opt('--json'), JSON.stringify(rows, null, 1));
process.exit(bad.length ? 1 : 0);
