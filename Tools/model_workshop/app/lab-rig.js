// Crystal Memoria Model Refinement Lab: rig profiles, the part splitter and the bend test.
// Shared by the page (index.html) and the command line (Tools/model_workshop/rig_tool.mjs, joint_gaps.mjs).
// Needs model-core.js (CMCore), passed in as C. Coordinates are the game's: x forward, y right, z up.
//
// split(m, C, profile):  re-splits a model's body voxels into the profile's parts. Seeds come from the
//   model's current parts when they already carry the profile's names (guided), else from the profile's
//   regions (fresh). Labels then grow through face-touching voxels only (a hand resting on a hip never
//   takes hip voxels), crossing a colour edge costs extra (belts, boots and plates stay whole), left and
//   right are made to match, and small stray islands go to the part they touch most.
// sweep(m, C, opts):  the bend test. Each joint is turned to the extremes of its range (the game's
//   measured ranges when given, else the profile's maxDeg); every body cell that opens to the air in a
//   crack is flagged, plus voxels that cling to the wrong side of a seam, stray islands and colour slivers.
//   The flags are stored on the model (m.qaFlags) so the Lab opens with them highlighted.
(function (root) {
  'use strict';

  // ---------------------------------------------------------------------------------------------
  // Rig profiles. seed: [u0,u1, v0,v1, w0,w1] box in the body's bounds, 0..1 (u back->front, v left->right,
  // w feet->top). A group with mirror: true is copied for the right side (L->R in names, v -> 1 - v).
  // split: 'geo' splits a chain by distance walked through the body from where it meets its parent,
  // 'down' by height from the top of the chain; at: where each next bone starts (0..1).
  // maxDeg: [pitch, yaw, roll] the bend test turns each joint to (+ and -).
  // ---------------------------------------------------------------------------------------------
  const PROFILES = {
    humanoid: {
      label: 'Humanoid (hero: upper arm, forearm, hand, thigh, shin, foot)',
      bones: {
        Torso: { maxDeg: [20, 30, 15], minVox: 40 }, Head: { maxDeg: [30, 60, 20] },
        ArmL: { maxDeg: [90, 60, 90] }, ForearmL: { maxDeg: [120, 20, 20] }, HandL: { maxDeg: [45, 30, 30], minVox: 6 },
        LegL: { maxDeg: [70, 25, 30] }, ShinL: { maxDeg: [110, 10, 10] }, FootL: { maxDeg: [25, 15, 15], minVox: 6 },
      },
      groups: [
        { bones: ['Torso'], parent: null, seed: [0.3, 0.7, 0.35, 0.65, 0.36, 0.55] },
        { bones: ['Head'], parent: 'Torso', seed: [0.2, 0.8, 0.3, 0.7, 0.75, 0.97] },
        { bones: ['ArmL', 'ForearmL', 'HandL'], parent: 'Torso', seed: [0, 1, 0, 0.14, 0.34, 0.6], split: 'geo', at: [0.4, 0.75], mirror: true },
        { bones: ['LegL', 'ShinL', 'FootL'], parent: null, attach: 'Torso', seed: [0, 1, 0.2, 0.45, 0, 0.22], split: 'down', at: [0.37, 0.77], mirror: true },
      ],
    },
    'humanoid-npc': {
      label: 'Humanoid NPC (one-piece arms and legs)',
      bones: { Torso: { maxDeg: [20, 30, 15], minVox: 30 }, Head: { maxDeg: [30, 60, 20] }, ArmL: { maxDeg: [90, 60, 90] }, LegL: { maxDeg: [70, 25, 30] } },
      groups: [
        { bones: ['Torso'], parent: null, seed: [0.3, 0.7, 0.35, 0.65, 0.3, 0.48] },
        { bones: ['Head'], parent: 'Torso', seed: [0.2, 0.8, 0.3, 0.7, 0.72, 0.97] },
        { bones: ['ArmL'], parent: 'Torso', seed: [0, 1, 0, 0.12, 0.28, 0.5], mirror: true },
        { bones: ['LegL'], parent: 'Torso', seed: [0, 1, 0.26, 0.47, 0, 0.15], mirror: true },
      ],
    },
    quadruped: {
      label: 'Quadruped (deer: neck, upper and lower legs)',
      bones: { Body: { maxDeg: [10, 10, 10], minVox: 40 }, Neck: { maxDeg: [40, 40, 15] }, Head: { maxDeg: [35, 45, 20] }, Tail: { maxDeg: [45, 45, 20], minVox: 4 },
        LegFL: { maxDeg: [60, 15, 15] }, ShinFL: { maxDeg: [90, 5, 5] }, LegBL: { maxDeg: [60, 15, 15] }, ShinBL: { maxDeg: [90, 5, 5] } },
      groups: [
        { bones: ['Body'], parent: null, seed: [0.15, 0.7, 0.15, 0.85, 0.4, 0.55] },
        { bones: ['Neck'], parent: 'Body', seed: [0.6, 0.8, 0.35, 0.65, 0.62, 0.82] },
        { bones: ['Head'], parent: 'Neck', seed: [0.65, 1, 0.3, 0.7, 0.9, 1] },
        { bones: ['Tail'], parent: 'Body', seed: [0, 0.04, 0.35, 0.65, 0.5, 0.65] },
        { bones: ['LegFL', 'ShinFL'], parent: 'Body', seed: [0.55, 0.8, 0, 0.42, 0, 0.3], split: 'down', at: [0.45], mirror: true },
        { bones: ['LegBL', 'ShinBL'], parent: 'Body', seed: [0, 0.3, 0, 0.42, 0, 0.3], split: 'down', at: [0.45], mirror: true },
      ],
    },
    'quadruped-small': {
      label: 'Small quadruped (puppy, Felix: one-piece legs)',
      bones: { Body: { maxDeg: [10, 10, 10], minVox: 30 }, Head: { maxDeg: [35, 45, 20] }, Tail: { maxDeg: [45, 60, 20], minVox: 4 }, LegFL: { maxDeg: [60, 15, 15], minVox: 6 }, LegBL: { maxDeg: [60, 15, 15], minVox: 6 } },
      groups: [
        { bones: ['Body'], parent: null, seed: [0.3, 0.65, 0.2, 0.8, 0.45, 0.65] },
        { bones: ['Head'], parent: 'Body', seed: [0.8, 1, 0.3, 0.7, 0.7, 0.97] },
        { bones: ['Tail'], parent: 'Body', seed: [0, 0.06, 0.35, 0.65, 0.6, 0.9] },
        { bones: ['LegFL'], parent: 'Body', seed: [0.5, 0.8, 0, 0.45, 0, 0.12], mirror: true },
        { bones: ['LegBL'], parent: 'Body', seed: [0.1, 0.42, 0, 0.45, 0, 0.12], mirror: true },
      ],
    },
    boss: {
      label: 'Boss (Snapper: long neck and tail chains, hip, knee, foot)',
      bones: { Body: { maxDeg: [8, 8, 8], minVox: 100, rigid: true },
        Neck1: { maxDeg: [20, 25, 10] }, Neck2: { maxDeg: [20, 25, 10] }, Neck3: { maxDeg: [20, 25, 10] }, Neck4: { maxDeg: [20, 25, 10] }, Head: { maxDeg: [30, 35, 15] },
        Tail1: { maxDeg: [15, 25, 10] }, Tail2: { maxDeg: [15, 25, 10] }, Tail3: { maxDeg: [15, 25, 10] }, Tail4: { maxDeg: [15, 25, 10] }, Tail5: { maxDeg: [15, 25, 10] },
        HipFL: { maxDeg: [35, 20, 15] }, KneeFL: { maxDeg: [50, 10, 10] }, FootFL: { maxDeg: [25, 10, 10] },
        HipBL: { maxDeg: [35, 20, 15] }, KneeBL: { maxDeg: [50, 10, 10] }, FootBL: { maxDeg: [25, 10, 10] } },
      groups: [
        { bones: ['Body'], parent: null, seed: [0.4, 0.7, 0.2, 0.8, 0.5, 0.9] },
        { bones: ['Neck1', 'Neck2', 'Neck3', 'Neck4'], parent: 'Body', seed: [0.74, 0.82, 0.3, 0.6, 0.35, 0.7], split: 'geo', at: [0.2, 0.4, 0.6] },
        { bones: ['Head'], parent: 'Neck4', seed: [0.9, 1, 0.25, 0.5, 0.55, 0.75] },
        { bones: ['Tail1', 'Tail2', 'Tail3', 'Tail4', 'Tail5'], parent: 'Body', seed: [0, 0.2, 0.45, 0.7, 0.2, 0.5], split: 'geo', at: [0.2, 0.4, 0.6, 0.8] },
        { bones: ['HipFL', 'KneeFL', 'FootFL'], parent: 'Body', seed: [0.65, 0.77, 0, 0.27, 0, 0.35], split: 'down', at: [0.32, 0.68], mirror: true },
        { bones: ['HipBL', 'KneeBL', 'FootBL'], parent: 'Body', seed: [0.3, 0.44, 0, 0.29, 0, 0.35], split: 'down', at: [0.3, 0.62], mirror: true },
      ],
    },
  };
  const DEFAULT_DEG = [45, 45, 30];
  const swapLR = n => n.replace(/L(\d*)$/, '\u0000$1').replace(/R(\d*)$/, 'L$1').replace('\u0000', 'R');
  const isLeft = n => /L\d*$/.test(n) && !/^(Tail|Neck)/.test(n);

  // The profile with its mirrored groups and bones filled in.
  function expand(name) {
    const P = typeof name === 'object' ? name : PROFILES[name];
    if (!P) throw new Error('No rig profile "' + name + '". Profiles: ' + Object.keys(PROFILES).join(', '));
    const bones = {}, groups = [], order = [];
    for (const g of P.groups) {
      const sides = g.mirror ? [g, Object.assign({}, g, { bones: g.bones.map(swapLR), seed: [g.seed[0], g.seed[1], 1 - g.seed[3], 1 - g.seed[2], g.seed[4], g.seed[5]], mirrorOf: g.bones[0] })] : [g];
      for (const s of sides) {
        groups.push(s);
        s.bones.forEach((b, i) => {
          const src = P.bones[g.bones[i]] || {};
          bones[b] = Object.assign({ maxDeg: DEFAULT_DEG, minVox: 8, cap: true, rigid: false }, src, { name: b, parent: i ? s.bones[i - 1] : s.parent, attach: i ? s.bones[i - 1] : (s.attach || s.parent), sym: g.mirror ? (s === g ? swapLR(b) : g.bones[i]) : null });
          order.push(b);
        });
      }
    }
    return { label: P.label, bones, groups, order };
  }
  // Which profile fits a model best: the one whose bone names it has most of.
  function guessProfile(m) {
    const names = new Set(m.parts.map(p => p.name));
    let best = 'humanoid', bestS = -1;
    for (const k of Object.keys(PROFILES)) {
      const E = expand(k), hit = E.order.filter(b => names.has(b)).length, s = hit / E.order.length + hit * 0.01;
      if (s > bestS) { bestS = s; best = k; }
    }
    if (bestS < 0.2) { // no names to go by: guess from its shape
      const b = boundsOf(m); if (b) { const [dx, dy, dz] = b; best = dz > Math.max(dx, dy) * 1.3 ? 'humanoid' : dx > dz * 2.2 ? 'boss' : 'quadruped'; }
    }
    return best;
  }
  function boundsOf(m) {
    let lo = [Infinity, Infinity, Infinity], hi = [-Infinity, -Infinity, -Infinity], any = false;
    for (const p of m.parts) { if (!p.grid.count()) continue; any = true; }
    if (!any) return null;
    const abs = absOf(m);
    for (const p of m.parts) { const g = p.grid, A = abs[p.name]; if (!g.count()) continue;
      const o = [A[0] - p.pivot[0], A[1] - p.pivot[1], A[2] - p.pivot[2]];
      for (let i = 0; i < 3; i++) { lo[i] = Math.min(lo[i], o[i]); hi[i] = Math.max(hi[i], o[i] + [g.sx, g.sy, g.sz][i]); } }
    return hi.map((v, i) => v - lo[i]);
  }
  function absOf(m) {
    const abs = {}, by = new Map(m.parts.map(p => [p.name, p]));
    const get = p => abs[p.name] || (abs[p.name] = (p.parent && by.get(p.parent) ? get(by.get(p.parent)) : [0, 0, 0]).map((v, i) => v + p.offset[i]));
    m.parts.forEach(get); return abs;
  }

  // ---------------------------------------------------------------------------------------------
  // Voxels of a set of parts in model cells, with their face neighbours.
  // ---------------------------------------------------------------------------------------------
  const KEY = (x, y, z) => ((x + 2048) * 4096 + (y + 2048)) * 4096 + (z + 2048);
  const N6 = [[1, 0, 0], [-1, 0, 0], [0, 1, 0], [0, -1, 0], [0, 0, 1], [0, 0, -1]];
  function collect(m, partNames) {
    const abs = absOf(m), P = [], X = [], Y = [], Z = [], LX = [], LY = [], LZ = [], COL = [];
    const at = new Map(), dups = [];
    partNames.forEach((pn, pi) => {
      const p = m.parts.find(q => q.name === pn), g = p.grid, A = abs[pn];
      const o = [0, 1, 2].map(i => Math.round(A[i] - p.pivot[i]));
      for (let z = 0; z < g.sz; z++) for (let y = 0; y < g.sy; y++) for (let x = 0; x < g.sx; x++) {
        const v = g.d[g.i(x, y, z)]; if (!v) continue;
        const cx = x + o[0], cy = y + o[1], cz = z + o[2], k = KEY(cx, cy, cz);
        if (at.has(k)) { dups.push([pi, x, y, z, at.get(k)]); continue; } // a second voxel in the same cell (a joint plug)
        at.set(k, P.length); P.push(pi); X.push(cx); Y.push(cy); Z.push(cz); LX.push(x); LY.push(y); LZ.push(z); COL.push(v);
      }
    });
    const n = P.length, nb = new Int32Array(n * 6).fill(-1);
    for (let i = 0; i < n; i++) for (let d = 0; d < 6; d++) { const j = at.get(KEY(X[i] + N6[d][0], Y[i] + N6[d][1], Z[i] + N6[d][2])); if (j !== undefined) nb[i * 6 + d] = j; }
    return { n, P, X, Y, Z, LX, LY, LZ, COL, at, nb, dups, names: partNames };
  }

  // Binary heap Dijkstra from labelled seeds: lab[i] = label of the cheapest seed path.
  function grow(V, seeds, edgeCost) {
    const n = V.n, cost = new Float64Array(n).fill(Infinity), lab = new Int32Array(n).fill(-1);
    const heapI = [], heapC = [];
    const push = (i, c) => { let k = heapI.length; heapI.push(i); heapC.push(c); while (k) { const p = (k - 1) >> 1; if (heapC[p] <= c) break; heapI[k] = heapI[p]; heapC[k] = heapC[p]; k = p; } heapI[k] = i; heapC[k] = c; };
    const pop = () => { const top = heapI[0], tc = heapC[0], li = heapI.pop(), lc = heapC.pop(); if (heapI.length) { let k = 0; const L = heapI.length; for (;;) { let c = 2 * k + 1; if (c >= L) break; if (c + 1 < L && heapC[c + 1] < heapC[c]) c++; if (heapC[c] >= lc) break; heapI[k] = heapI[c]; heapC[k] = heapC[c]; k = c; } heapI[k] = li; heapC[k] = lc; } return [top, tc]; };
    for (const [i, l] of seeds) { if (cost[i] === 0) continue; cost[i] = 0; lab[i] = l; push(i, 0); }
    while (heapI.length) {
      const [i, c] = pop(); if (c > cost[i]) continue;
      for (let d = 0; d < 6; d++) { const j = V.nb[i * 6 + d]; if (j < 0) continue; const nc = c + edgeCost(i, j); if (nc < cost[j]) { cost[j] = nc; lab[j] = lab[i]; push(j, nc); } }
    }
    return { cost, lab };
  }
  // 6-connected pieces of the voxels with label l (or all labels): arrays of voxel indices.
  function pieces(V, lab, only) {
    const seen = new Uint8Array(V.n), out = [];
    for (let s = 0; s < V.n; s++) {
      if (seen[s] || lab[s] < 0 || (only !== undefined && lab[s] !== only)) continue;
      const comp = [s], l = lab[s]; seen[s] = 1;
      for (let h = 0; h < comp.length; h++) { const i = comp[h]; for (let d = 0; d < 6; d++) { const j = V.nb[i * 6 + d]; if (j >= 0 && !seen[j] && lab[j] === l) { seen[j] = 1; comp.push(j); } } }
      out.push(comp);
    }
    return out;
  }

  // ---------------------------------------------------------------------------------------------
  // The splitter.
  // opts: { profile, mode: 'auto'|'guided'|'fresh', parts: [names to re-split], colour: 3 (extra cost of a
  //         colour edge), dryRun }
  // Returns { summary, edits } and, unless dryRun, changes m in place (through C.applyEdit).
  // ---------------------------------------------------------------------------------------------
  function split(m, C, opts) {
    opts = opts || {};
    const profName = opts.profile || guessProfile(m), E = expand(profName);
    const has = new Set(m.parts.map(p => p.name));
    const present = E.order.filter(b => has.has(b) && C.part(m, b).grid.count());
    const mode = opts.mode && opts.mode !== 'auto' ? opts.mode : (present.length >= Math.ceil(E.order.length * 0.6) ? 'guided' : 'fresh');
    // Which parts' voxels are re-split: the profile's parts, plus (fresh) top-level parts it doesn't know.
    const inputs = opts.parts || m.parts.filter(p => p.grid.count() && (E.bones[p.name] || (mode === 'fresh' && (!p.parent || !m.parts.some(q => q.name === p.parent && q.grid.count()) && !p.hidden)))).map(p => p.name);
    if (!inputs.length) throw new Error('No body voxels to split: none of the parts match the ' + profName + ' profile.');
    const V = collect(m, inputs);
    const labels = mode === 'guided' ? present.slice() : E.groups.map(g => g.bones[0]);
    const L = new Map(labels.map((b, i) => [b, i]));
    // Bounds of the body, for the seed boxes and the mirror plane.
    const lo = [Infinity, Infinity, Infinity], hi = [-Infinity, -Infinity, -Infinity];
    let sy = 0; for (let i = 0; i < V.n; i++) { const c = [V.X[i], V.Y[i], V.Z[i]]; for (let k = 0; k < 3; k++) { if (c[k] < lo[k]) lo[k] = c[k]; if (c[k] + 1 > hi[k]) hi[k] = c[k] + 1; } sy += V.Y[i] + 0.5; }
    const nrm = i => [(V.X[i] + 0.5 - lo[0]) / (hi[0] - lo[0]), (V.Y[i] + 0.5 - lo[1]) / (hi[1] - lo[1]), (V.Z[i] + 0.5 - lo[2]) / (hi[2] - lo[2])];
    // Seeds.
    const seeds = [];
    if (mode === 'guided') {
      // Each part's core: its voxels whose six neighbours are all the same part (all its voxels if it has no core).
      const pi = new Map(inputs.map((n, i) => [n, i]));
      for (const b of present) {
        const want = pi.get(b), core = [], all = [];
        for (let i = 0; i < V.n; i++) { if (V.P[i] !== want) continue; all.push(i); let ok = true; for (let d = 0; d < 6 && ok; d++) { const j = V.nb[i * 6 + d]; if (j < 0 || V.P[j] !== want) ok = false; } if (ok) core.push(i); }
        for (const i of (core.length >= Math.max(3, all.length * 0.15) ? core : all)) seeds.push([i, L.get(b)]);
      }
    } else {
      E.groups.forEach((g, gi) => {
        const s = g.seed; let got = 0;
        for (let i = 0; i < V.n; i++) { const [u, v, w] = nrm(i); if (u >= s[0] && u <= s[1] && v >= s[2] && v <= s[3] && w >= s[4] && w <= s[5]) { seeds.push([i, gi]); got++; } }
        if (!got) { // nothing in the box: the voxel nearest its centre
          const c = [(s[0] + s[1]) / 2, (s[2] + s[3]) / 2, (s[4] + s[5]) / 2]; let best = -1, bd = Infinity;
          for (let i = 0; i < V.n; i++) { const q = nrm(i), d = (q[0] - c[0]) ** 2 + (q[1] - c[1]) ** 2 + (q[2] - c[2]) ** 2; if (d < bd) { bd = d; best = i; } }
          if (best >= 0) seeds.push([best, gi]);
        }
      });
    }
    // Grow: a step costs 1, a step across a colour edge costs more.
    const pal = m.palette, cw = opts.colour == null ? 3 : +opts.colour;
    const cdist = (a, b) => { if (a === b) return 0; const p = pal[a] || [0, 0, 0], q = pal[b] || [0, 0, 0]; return Math.min(1, Math.hypot(p[0] - q[0], p[1] - q[1], p[2] - q[2]) / 120); };
    const { cost, lab } = grow(V, seeds, (i, j) => 1 + cw * cdist(V.COL[i], V.COL[j]));
    // Fresh: split each chain group into its bones.
    let lab2 = lab, names = labels;
    if (mode === 'fresh') {
      names = E.order.slice(); const B = new Map(names.map((b, i) => [b, i]));
      lab2 = new Int32Array(V.n).fill(-1);
      E.groups.forEach((g, gi) => {
        const mine = []; for (let i = 0; i < V.n; i++) if (lab[i] === gi) mine.push(i);
        if (!mine.length) return;
        if (g.bones.length === 1 || !g.split) { for (const i of mine) lab2[i] = B.get(g.bones[0]); return; }
        const attachG = E.groups.findIndex(q => q.bones.includes(g.attach || g.parent));
        let f;
        if (g.split === 'down') {
          let top = -Infinity, bot = Infinity; for (const i of mine) { top = Math.max(top, V.Z[i] + 1); bot = Math.min(bot, V.Z[i]); }
          // The top of the chain: where it meets its parent, if it does.
          let iTop = -Infinity; for (const i of mine) for (let d = 0; d < 6; d++) { const j = V.nb[i * 6 + d]; if (j >= 0 && lab[j] === attachG) iTop = Math.max(iTop, V.Z[i] + 1); }
          if (iTop > -Infinity) top = iTop;
          f = i => (top - (V.Z[i] + 0.5)) / Math.max(1, top - bot);
        } else {
          const dist = new Float64Array(V.n).fill(Infinity), q = [];
          for (const i of mine) for (let d = 0; d < 6; d++) { const j = V.nb[i * 6 + d]; if (j >= 0 && lab[j] === attachG) { dist[i] = 0; q.push(i); break; } }
          if (!q.length) { // not touching its parent: start from the voxel nearest the parent's seed box
            const s = (E.groups[attachG] || g).seed, c = [(s[0] + s[1]) / 2, (s[2] + s[3]) / 2, (s[4] + s[5]) / 2]; let best = mine[0], bd = Infinity;
            for (const i of mine) { const p = nrm(i), d = (p[0] - c[0]) ** 2 + (p[1] - c[1]) ** 2 + (p[2] - c[2]) ** 2; if (d < bd) { bd = d; best = i; } }
            dist[best] = 0; q.push(best);
          }
          for (let h = 0; h < q.length; h++) { const i = q[h]; for (let d = 0; d < 6; d++) { const j = V.nb[i * 6 + d]; if (j >= 0 && lab[j] === gi && dist[j] === Infinity) { dist[j] = dist[i] + 1; q.push(j); } } }
          let D = 1; for (const i of mine) if (dist[i] < Infinity) D = Math.max(D, dist[i]);
          f = i => dist[i] === Infinity ? 1 : dist[i] / D;
        }
        for (const i of mine) { const t = f(i); let k = 0; while (k < g.at.length && t >= g.at[k]) k++; lab2[i] = B.get(g.bones[k]); }
      });
    }
    const L2 = new Map(names.map((b, i) => [b, i]));
    const stats = { mirrored: 0, slivers: 0, islands: 0, islandVoxels: 0, plates: 0 };
    // Left and right: a voxel and its mirror image get mirrored parts.
    {
      let s2 = Math.round(2 * sy / V.n); // twice the mirror plane (in cell-edge units)
      const mir = i => V.at.get(KEY(V.X[i], s2 - 1 - V.Y[i], V.Z[i]));
      for (let i = 0; i < V.n; i++) {
        const a = names[lab2[i]]; if (!a) continue;
        const j = mir(i); if (j === undefined || j === i) continue;
        const b = names[lab2[j]]; if (!b) continue;
        const ba = E.bones[a], bb = E.bones[b];
        if (!(ba && ba.sym) && !(bb && bb.sym)) continue;
        const wantB = ba && ba.sym ? ba.sym : a; if (b === wantB) continue;
        if (!L2.has(wantB)) continue;
        const wantA = bb && bb.sym ? bb.sym : b; if (!L2.has(wantA)) continue;
        if (cost[i] <= cost[j]) lab2[j] = L2.get(wantB); else lab2[i] = L2.get(wantA);
        stats.mirrored++;
      }
    }
    const counts = () => { const c = new Int32Array(names.length); for (let i = 0; i < V.n; i++) if (lab2[i] >= 0) c[lab2[i]]++; return c; };
    // Colour slivers: a small piece of a part inside one colour patch that is mostly another part goes to
    // that part (a belt edge on the thigh); rigid bones take every colour patch they hold most of.
    {
      const cnt = counts(), byCol = pieces(V, V.COL.map ? Int32Array.from(V.COL) : V.COL);
      for (const comp of byCol) {
        const t = new Map(); for (const i of comp) t.set(lab2[i], (t.get(lab2[i]) || 0) + 1);
        if (t.size < 2) continue;
        let maj = -1, mn = 0; for (const [l, c] of t) if (c > mn) { mn = c; maj = l; }
        const rig = names[maj] && E.bones[names[maj]] && E.bones[names[maj]].rigid;
        for (const [l, c] of t) {
          if (l === maj) continue;
          if (rig && comp.length < 4000 ? c / comp.length < 0.5 : (c / comp.length < 0.15 && c < 0.25 * cnt[l])) {
            for (const i of comp) if (lab2[i] === l) lab2[i] = maj;
            stats[rig ? 'plates' : 'slivers'] += c;
          }
        }
      }
    }
    // Stray islands: every piece of a part but its biggest goes to the part it touches most (if it is small).
    for (let pass = 0; pass < 2; pass++) {
      for (let l = 0; l < names.length; l++) {
        const ps = pieces(V, lab2, l); if (ps.length < 2) continue;
        ps.sort((a, b) => b.length - a.length);
        const minV = (E.bones[names[l]] || {}).minVox || 8;
        for (const comp of ps.slice(1)) {
          if (comp.length > Math.max(minV, ps[0].length * 0.5)) continue;
          const touch = new Map(); for (const i of comp) for (let d = 0; d < 6; d++) { const j = V.nb[i * 6 + d]; if (j >= 0 && lab2[j] !== l && lab2[j] >= 0) touch.set(lab2[j], (touch.get(lab2[j]) || 0) + 1); }
          let to = -1, tn = 0; for (const [k, c] of touch) if (c > tn) { tn = c; to = k; }
          if (to < 0) continue;
          for (const i of comp) lab2[i] = to; stats.islands++; stats.islandVoxels += comp.length;
        }
      }
    }
    // Summary and the moves.
    const cnt = counts(), before = new Map();
    for (let i = 0; i < V.n; i++) { const from = inputs[V.P[i]]; if (names[lab2[i]] !== from) before.set(from, (before.get(from) || 0) + 1); }
    let moved = 0; for (let i = 0; i < V.n; i++) if (names[lab2[i]] !== inputs[V.P[i]]) moved++;
    const summary = { profile: profName, mode, voxels: V.n, moved, parts: Object.fromEntries(names.map((b, i) => [b, cnt[i]])), inputs, kept: m.parts.filter(p => !inputs.includes(p.name) && !E.bones[p.name]).map(p => p.name),
      mirrored: stats.mirrored, colourSlivers: stats.slivers, platesKept: stats.plates, islands: stats.islands, islandVoxels: stats.islandVoxels, missing: names.filter((b, i) => !cnt[i]) };
    if (opts.debug) summary.debug = { V, names, lab: lab2 };
    if (opts.dryRun) return { summary };

    if (mode === 'guided') {
      // Move voxels between the parts that already exist; pivots and offsets stay as they are.
      const byTo = new Map();
      for (let i = 0; i < V.n; i++) { const to = names[lab2[i]], from = inputs[V.P[i]]; if (!to || to === from) continue; (byTo.get(to) || byTo.set(to, []).get(to)).push([from, V.LX[i], V.LY[i], V.LZ[i]]); }
      for (const [to, vox] of byTo) C.applyEdit(m, { op: 'assign_voxels', to, voxels: vox });
      return { summary };
    }
    // Fresh: build the profile's parts, pivots where each part meets its parent.
    const absBefore = absOf(m);
    const keepAnims = JSON.parse(JSON.stringify(m.animations || {})), keepJoints = JSON.parse(JSON.stringify(m.joints || []));
    const inputsSet = new Set(inputs), keptParents = new Map();
    for (const p of m.parts) if (!inputsSet.has(p.name) && p.parent && inputsSet.has(p.parent)) keptParents.set(p.name, p.parent);
    // Out of the way: old parts that share a name with a new one.
    const tmp = n => '_old_' + n;
    for (const n of inputs) C.applyEdit(m, { op: 'set_part', part: n, rename: tmp(n) });
    const piv = {};
    const centroid = list => { if (!list.length) return null; const s = [0, 0, 0]; for (const c of list) for (let k = 0; k < 3; k++) s[k] += c[k]; return s.map(v => Math.round(2 * v / list.length) / 2); };
    for (const b of names) {
      const l = L2.get(b), bone = E.bones[b], par = bone.attach, pl = par != null ? L2.get(par) : -1, faces = [], own = [];
      for (let i = 0; i < V.n; i++) {
        if (lab2[i] !== l) continue; own.push([V.X[i] + 0.5, V.Y[i] + 0.5, V.Z[i] + 0.5]);
        if (pl >= 0) for (let d = 0; d < 6; d++) { const j = V.nb[i * 6 + d]; if (j >= 0 && lab2[j] === pl) faces.push([V.X[i] + 0.5 + N6[d][0] / 2, V.Y[i] + 0.5 + N6[d][1] / 2, V.Z[i] + 0.5 + N6[d][2] / 2]); }
      }
      let p = centroid(faces);
      if (!p) { p = centroid(own) || [0, 0, 0]; if (!bone.parent) { // the root: under its middle, at the height its 'down' children hang from
        const hang = names.filter(c => E.bones[c].attach === b && E.groups.find(g => g.bones[0] === c && g.split === 'down'));
        const fz = []; for (const c of hang) { const cl = L2.get(c); for (let i = 0; i < V.n; i++) if (lab2[i] === cl) for (let d = 0; d < 6; d++) { const j = V.nb[i * 6 + d]; if (j >= 0 && lab2[j] === l) fz.push(V.Z[i] + 0.5 + N6[d][2] / 2); } }
        if (fz.length) p[2] = Math.round(2 * fz.reduce((a, v) => a + v, 0) / fz.length) / 2;
        else { let mz = Infinity; for (const c of own) mz = Math.min(mz, c[2] - 0.5); p[2] = mz; } } }
      piv[b] = p;
    }
    for (const b of names) {
      const bone = E.bones[b], pa = bone.parent;
      const off = pa ? piv[b].map((v, i) => v - piv[pa][i]) : piv[b].slice();
      C.applyEdit(m, { op: 'add_part', name: b, parent: pa || null, offset: off, pivot: [0, 0, 0], size: [1, 1, 1] });
    }
    const byTo = new Map();
    for (let i = 0; i < V.n; i++) { const to = names[lab2[i]]; if (!to) continue; (byTo.get(to) || byTo.set(to, []).get(to)).push([tmp(inputs[V.P[i]]), V.LX[i], V.LY[i], V.LZ[i]]); }
    // Plug voxels sharing a cell go with the voxel they sit on.
    for (const [pi, x, y, z, j] of V.dups) { const to = names[lab2[j]]; if (to) byTo.get(to).push([tmp(inputs[pi]), x, y, z]); }
    for (const [to, vox] of byTo) C.applyEdit(m, { op: 'assign_voxels', to, voxels: vox });
    // The empty bones (nothing grew there) go again; kept parts hang from the new part of the same name, else the nearest.
    for (const b of names) { const p = C.part(m, b); if (!p.grid.count() && !m.parts.some(q => q.parent === b)) C.applyEdit(m, { op: 'remove_part', part: b }); }
    const absNow = absOf(m);
    for (const [kn, pn] of keptParents) {
      const k = C.part(m, kn); let to = m.parts.some(q => q.name === pn) ? pn : null;
      if (!to) { const A = absBefore[kn]; let bd = Infinity; for (const b of names) { if (!m.parts.some(q => q.name === b)) continue; const P = absNow[b], d = Math.hypot(P[0] - A[0], P[1] - A[1], P[2] - A[2]); if (d < bd) { bd = d; to = b; } } }
      const A = absBefore[kn], T = absOf(m)[to];
      k.parent = to; k.offset = A.map((v, i) => v - T[i]);
    }
    for (const n of inputs) { const q = m.parts.find(p => p.name === tmp(n)); if (q) { for (const c of m.parts) if (c.parent === q.name) { const A = absOf(m)[c.name]; c.parent = null; c.offset = A; } m.parts.splice(m.parts.indexOf(q), 1); } }
    m.animations = keepAnims;
    const live = new Set(m.parts.map(p => p.name));
    m.joints = keepJoints.filter(j => live.has(j.a) && live.has(j.b));
    m.jointPlugs = 0; // the plugs went with the old parts' seams: close the joints again
    summary.pivots = Object.fromEntries(Object.entries(piv).filter(([b]) => live.has(b)));
    return { summary };
  }

  // ---------------------------------------------------------------------------------------------
  // The bend test.
  // opts: { profile, ranges: {Part: [{q:[x,y,z,w], off:[x,y,z], deg, why}]} (the game's measured poses),
  //         joints: [names] (default: the profile's bones and every part in ranges), maxFlags }
  // Returns { joints: [{joint, parent, worstGap, openCells, pose, deg, shift, at, sides, R}], flags, summary }.
  // flags: { part, v: [x,y,z] in the part's grid, xyz (model cell), reason, joint, suggested, gap }.
  // ---------------------------------------------------------------------------------------------
  function qAxis(ax, deg) { const h = deg * Math.PI / 360, s = Math.sin(h); return [ax[0] * s, ax[1] * s, ax[2] * s, Math.cos(h)]; }
  function rotate(q, v) {
    const [x, y, z, w] = q, [vx, vy, vz] = v;
    const tx = 2 * (y * vz - z * vy), ty = 2 * (z * vx - x * vz), tz = 2 * (x * vy - y * vx);
    return [vx + w * tx + (y * tz - z * ty), vy + w * ty + (z * tx - x * tz), vz + w * tz + (x * ty - y * tx)];
  }
  function boneInfo(name, profile) {
    const list = profile ? [profile] : Object.keys(PROFILES);
    for (const k of list) { const E = expand(k); if (E.bones[name]) return E.bones[name]; }
    return null;
  }
  function sweep(m, C, opts) {
    opts = opts || {};
    const ranges = opts.ranges || null, profile = opts.profile || null;
    const abs = absOf(m);
    const cells = {}, all = new Set(), owner = new Map();
    for (const p of m.parts) {
      const A = abs[p.name], g = p.grid, o = [0, 1, 2].map(i => Math.round(A[i] - p.pivot[i]));
      const list = [];
      if (!p.hidden) for (let z = 0; z < g.sz; z++) for (let y = 0; y < g.sy; y++) for (let x = 0; x < g.sx; x++) {
        if (!g.d[g.i(x, y, z)]) continue;
        const c = [x + o[0], y + o[1], z + o[2]], k = KEY(c[0], c[1], c[2]);
        list.push(c); all.add(k); if (!owner.has(k)) owner.set(k, [p.name, x, y, z]);
      }
      cells[p.name] = list;
    }
    const kids = {}; for (const p of m.parts) if (p.parent) (kids[p.parent] = kids[p.parent] || []).push(p.name);
    const subtree = n => [n, ...(kids[n] || []).flatMap(subtree)];
    const which = opts.joints || m.parts.filter(p => p.parent && cells[p.name].length >= 4 && cells[p.parent] && cells[p.parent].length && ((ranges && ranges[p.name]) || (!ranges && boneInfo(p.name, profile)))).map(p => p.name);
    const posesFor = name => {
      if (ranges && ranges[name]) return ranges[name];
      const b = boneInfo(name, profile), deg = (b && b.maxDeg) || DEFAULT_DEG, out = [];
      const axes = [['pitch', [0, 1, 0]], ['yaw', [0, 0, 1]], ['roll', [1, 0, 0]]];
      axes.forEach(([nm, ax], k) => { if (deg[k] > 0) for (const s of [1, -1]) out.push({ q: qAxis(ax, s * deg[k]), off: [0, 0, 0], deg: deg[k], why: nm + ' ' + (s > 0 ? '+' : '-') + deg[k] }); });
      return out;
    };
    const flags = [], flagged = new Map(), maxFlags = opts.maxFlags || 4000;
    const flag = (k, reason, joint, suggested, gap) => {
      const o = owner.get(k); if (!o) return;
      const id = o.join(',') + '|' + reason, prev = flagged.get(id);
      if (prev) { if (gap > (prev.gap || 0)) prev.gap = gap; return; }
      if (flags.length >= maxFlags) return;
      const f = { part: o[0], v: [o[1], o[2], o[3]], reason, joint, suggested: suggested || null }; if (gap != null) f.gap = gap;
      flags.push(f); flagged.set(id, f);
    };
    const rows = [];
    for (const name of which) {
      const p = m.parts.find(q => q.name === name); if (!p || !p.parent) continue;
      const poses = posesFor(name);
      const moving = new Set(subtree(name));
      const movSet = new Set(), stat = new Set();
      for (const q of m.parts) for (const c of cells[q.name]) (moving.has(q.name) ? movSet : stat).add(KEY(c[0], c[1], c[2]));
      const A = abs[name];
      const par = new Set(cells[p.parent].map(c => KEY(c[0], c[1], c[2])));
      const own0 = new Set(cells[name].map(c => KEY(c[0], c[1], c[2])));
      const seam = cells[name].filter(c => N6.some(d => par.has(KEY(c[0] + d[0], c[1] + d[1], c[2] + d[2]))));
      const parSeam = cells[p.parent].filter(c => N6.some(d => own0.has(KEY(c[0] + d[0], c[1] + d[1], c[2] + d[2]))));
      // Voxels on the wrong side of the seam: on the outside, touching the other side more than their own.
      for (const [list, mine, other, otherName] of [[seam, own0, par, p.parent], [parSeam, par, own0, name]]) {
        for (const c of list) {
          let o = 0, s = 0, air = 0; for (const d of N6) { const k = KEY(c[0] + d[0], c[1] + d[1], c[2] + d[2]); if (other.has(k)) o++; else if (mine.has(k)) s++; else if (!all.has(k)) air++; }
          if (air && o >= 2 && o > s + 1) flag(KEY(c[0], c[1], c[2]), 'excess_stretch', name, otherName);
        }
      }
      if (!seam.length) { rows.push({ joint: name, parent: p.parent, worstGap: 0, openCells: 0, pose: 'not touching its parent', deg: 0, shift: 0, at: null, sides: null, R: 0 }); continue; }
      let R = 4; for (const c of seam) R = Math.max(R, Math.hypot(c[0] + 0.5 - A[0], c[1] + 0.5 - A[1], c[2] + 0.5 - A[2]));
      R = Math.ceil(R + 4);
      const lo = A.map(v => Math.floor(v - R)), n = 2 * R + 1, idx = (x, y, z) => (x * n + y) * n + z;
      const NEAR = 3, near = new Uint8Array(n * n * n);
      for (const c of [...seam, ...parSeam]) {
        for (let a = -NEAR; a <= NEAR; a++) for (let b = -NEAR; b <= NEAR; b++) for (let e = -NEAR; e <= NEAR; e++) {
          const x = c[0] + a - lo[0], y = c[1] + b - lo[1], z = c[2] + e - lo[2];
          if (x >= 0 && y >= 0 && z >= 0 && x < n && y < n && z < n) near[idx(x, y, z)] = 1;
        }
      }
      let worst = { gap: 0, cells: 0, why: '-', deg: 0, shift: 0 };
      for (const pose of poses) {
        const off = pose.off || [0, 0, 0], shift = Math.hypot(off[0], off[1], off[2]);
        if (!(pose.deg > 0.05 || shift > 0.05)) continue;
        const qi = [-pose.q[0], -pose.q[1], -pose.q[2], pose.q[3]];
        const rest = new Uint8Array(n * n * n), now = new Uint8Array(n * n * n);
        for (let x = 0; x < n; x++) for (let y = 0; y < n; y++) for (let z = 0; z < n; z++) {
          const X = lo[0] + x, Y = lo[1] + y, Z = lo[2] + z, k = KEY(X, Y, Z), i = idx(x, y, z);
          rest[i] = all.has(k) ? 1 : 0;
          if (stat.has(k)) { now[i] = 1; continue; }
          const r = rotate(qi, [X + 0.5 - A[0] - off[0], Y + 0.5 - A[1] - off[1], Z + 0.5 - A[2] - off[2]]);
          if (movSet.has(KEY(Math.floor(A[0] + r[0]), Math.floor(A[1] + r[1]), Math.floor(A[2] + r[2])))) now[i] = 2;
        }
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
        let gap = 0, count = 0, gapAt = null, gapSides = null; const opened = [];
        for (let x = 1; x < n - 1; x++) for (let y = 1; y < n - 1; y++) for (let z = 1; z < n - 1; z++) {
          const i = idx(x, y, z); if (!rest[i] || now[i] || !seen[i] || !near[i]) continue;
          const s1 = nearest(x, y, z, 1, 12), s2 = s1 && nearest(x, y, z, 2, 12);
          if (!s1 || !s2) continue;
          const cos = (s1.v[0] * s2.v[0] + s1.v[1] * s2.v[1] + s1.v[2] * s2.v[2]) / (s1.d * s2.d);
          if (cos > -0.5) continue;
          count++;
          const w = Math.round((2 * Math.min(s1.d, s2.d) - 1) * 10) / 10;
          opened.push([KEY(lo[0] + x, lo[1] + y, lo[2] + z), w]);
          if (w > gap) { gap = w; gapAt = [lo[0] + x + 0.5 - A[0], lo[1] + y + 0.5 - A[1], lo[2] + z + 0.5 - A[2]].map(v => +v.toFixed(1)); gapSides = [+s1.d.toFixed(1), +s2.d.toFixed(1)]; }
        }
        const minGap = opts.minGap == null ? 1.5 : opts.minGap;
        for (const [k, w] of opened) if (w >= minGap) flag(k, 'gap_exposed', name, null, w);
        if (gap > worst.gap || (gap === worst.gap && count > worst.cells)) worst = { gap, cells: count, why: pose.why, deg: pose.deg, shift, at: gapAt, sides: gapSides };
      }
      rows.push({ joint: name, parent: p.parent, worstGap: worst.gap, openCells: worst.cells, pose: worst.why, deg: +(+worst.deg).toFixed(1), shift: +worst.shift.toFixed(2), at: worst.at, sides: worst.sides, R });
    }
    // Stray islands and colour slivers, over the tested parts.
    const tested = new Set(which.flatMap(nm => { const p = m.parts.find(q => q.name === nm); return p ? [nm, p.parent] : [nm]; }));
    const Vn = collect(m, m.parts.filter(p => tested.has(p.name) && !p.hidden).map(p => p.name));
    const plab = Int32Array.from(Vn.P);
    for (let l = 0; l < Vn.names.length; l++) {
      const ps = pieces(Vn, plab, l); if (ps.length < 2) continue;
      ps.sort((a, b) => b.length - a.length);
      for (const comp of ps.slice(1)) {
        if (comp.length > Math.max(8, ps[0].length * 0.05)) continue;
        const touch = new Map(); for (const i of comp) for (let d = 0; d < 6; d++) { const j = Vn.nb[i * 6 + d]; if (j >= 0 && plab[j] !== l) touch.set(plab[j], (touch.get(plab[j]) || 0) + 1); }
        let to = -1, tn = 0; for (const [k, c] of touch) if (c > tn) { tn = c; to = k; }
        if (to < 0) continue; // floating on its own: the Lab's own checks report those
        for (const i of comp) flag(KEY(Vn.X[i], Vn.Y[i], Vn.Z[i]), 'orphan_island', Vn.names[l], Vn.names[to]);
      }
    }
    {
      const cnt = new Int32Array(Vn.names.length); for (let i = 0; i < Vn.n; i++) cnt[plab[i]]++;
      for (const comp of pieces(Vn, Int32Array.from(Vn.COL))) {
        const t = new Map(); for (const i of comp) t.set(plab[i], (t.get(plab[i]) || 0) + 1);
        if (t.size < 2) continue;
        let maj = -1, mn = 0; for (const [l, c] of t) if (c > mn) { mn = c; maj = l; }
        for (const [l, c] of t) if (l !== maj && c / comp.length < 0.15 && c < 0.25 * cnt[l] && c <= 60) for (const i of comp) if (plab[i] === l) flag(KEY(Vn.X[i], Vn.Y[i], Vn.Z[i]), 'color_split', Vn.names[l], Vn.names[maj]);
      }
    }
    rows.sort((a, b) => b.worstGap - a.worstGap);
    const by = {}; for (const f of flags) by[f.reason] = (by[f.reason] || 0) + 1;
    return { joints: rows, flags, summary: { joints: rows.length, flags: flags.length, byReason: by, capped: flags.length >= maxFlags } };
  }

  // Moves every flagged voxel that has a suggested part into it. Returns how many moved.
  function acceptFlags(m, C, flags) {
    const by = new Map(); let n = 0;
    for (const f of flags) { if (!f.suggested || f.suggested === f.part) continue; if (!m.parts.some(p => p.name === f.suggested)) continue; (by.get(f.suggested) || by.set(f.suggested, []).get(f.suggested)).push([f.part, f.v[0], f.v[1], f.v[2]]); }
    for (const [to, vox] of by) { const r = C.applyEdit(m, { op: 'assign_voxels', to, voxels: vox }); const k = /^moved (\d+)/.exec(r); if (k) n += +k[1]; }
    return n;
  }

  const REASONS = {
    gap_exposed: ['Opens a crack when it bends', 'These body voxels open to the air when the {joint} joint bends ({pose}). Close joint gaps adds a plug there.'],
    excess_stretch: ['Clinging to the wrong side of a seam', 'These voxels touch {suggested} more than their own part, so they tear away when the {joint} joint bends. Accept moves them into {suggested}.'],
    orphan_island: ['Stray pieces', 'Small pieces of {part} cut off from the rest of it, touching {suggested}. Accept moves them into {suggested}.'],
    color_split: ['Colour patch split between parts', 'A sliver of a colour patch that is mostly {suggested}. Accept moves it into {suggested} so the patch stays whole.'],
  };
  // The stored bend-test flags as Checks issues (one per joint and reason), with highlight keys.
  function flagIssues(m) {
    const q = m.qaFlags; if (!q || !q.flags || !q.flags.length) return [];
    const groups = new Map();
    const live = f => { const p = m.parts.find(x => x.name === f.part); return p && p.grid && p.grid.get(f.v[0], f.v[1], f.v[2]); };
    for (const f of q.flags) { if (!live(f)) continue; const k = f.reason + '|' + f.joint + '|' + (f.suggested || ''); (groups.get(k) || groups.set(k, []).get(k)).push(f); }
    const out = [];
    for (const list of groups.values()) {
      const f = list[0], R = REASONS[f.reason] || [f.reason, ''], row = (q.joints || []).find(j => j.joint === f.joint);
      const fill = s => s.replace(/\{joint\}/g, f.joint).replace(/\{suggested\}/g, f.suggested || '').replace(/\{part\}/g, f.part).replace(/\{pose\}/g, row ? row.pose : 'its widest bend');
      const worst = list.reduce((a, x) => Math.max(a, x.gap || 0), 0);
      out.push({ sev: f.reason === 'gap_exposed' && worst < 2.5 ? 'info' : 'warn', title: 'Bend test: ' + R[0].toLowerCase() + ' (' + f.joint + ')', detail: list.length + ' voxel' + (list.length > 1 ? 's' : '') + (worst ? ', widest crack ' + worst + ' voxels' : '') + '. ' + fill(R[1]), keys: list.map(x => x.part + ',' + x.v.join(',')), penalty: 0, rig: true });
    }
    return out.sort((a, b) => b.keys.length - a.keys.length);
  }

  const api = { PROFILES, expand, guessProfile, split, sweep, acceptFlags, flagIssues, collect };
  if (typeof module !== 'undefined' && module.exports) module.exports = api; else root.CMRig = api;
})(typeof window !== 'undefined' ? window : globalThis);
