// Crystal Memoria Model Refinement Lab: automatic quality checks for a model at rest.
// Shared by the page (index.html) and node tests. Needs model-core.js (CMCore).
// Every issue carries the voxels it is about as "Part,x,y,z" keys, so the page can highlight them.
(function (root) {
  'use strict';
  const N6 = [[1, 0, 0], [-1, 0, 0], [0, 1, 0], [0, -1, 0], [0, 0, 1], [0, 0, -1]];

  function check(m, C) {
    const abs = C.absPivots(m);
    const issues = [], metrics = {};
    // Every filled voxel, with its centre in model space (voxels, from the feet), in half-voxel keys.
    const all = [];
    const at = new Map(); // half-unit key -> voxel
    const hn = (X, Y, Z) => ((X + 4096) * 8192 + (Y + 4096)) * 8192 + (Z + 4096); // numeric keys: fast on big models
    const hk = (x, y, z) => hn(Math.round(x * 2), Math.round(y * 2), Math.round(z * 2));
    let total = 0, interior = 0, surface = 0;
    const cell = new Map(), gridOf = new Map(m.parts.map(p => [p.name, p.grid])); // part -> voxel entries by grid index
    for (const p of m.parts) {
      const g = p.grid, A = abs[p.name], cl = new Array(g.sx * g.sy * g.sz); cell.set(p.name, cl);
      for (let z = 0; z < g.sz; z++) for (let y = 0; y < g.sy; y++) for (let x = 0; x < g.sx; x++) {
        const v = g.d[g.i(x, y, z)]; if (!v) continue;
        const c = [A[0] + x + 0.5 - p.pivot[0], A[1] + y + 0.5 - p.pivot[1], A[2] + z + 0.5 - p.pivot[2]];
        const e = { part: p.name, x, y, z, v, c, key: p.name + ',' + x + ',' + y + ',' + z, hidden: !!p.hidden, seen: false };
        cl[g.i(x, y, z)] = e; all.push(e); { const k = hk(c[0], c[1], c[2]), l = at.get(k); if (l) l.push(e); else at.set(k, [e]); } total++;
        let open = 0; for (const d of N6) if (!g.get(x + d[0], y + d[1], z + d[2])) open++;
        if (open) surface++; else interior++;
        e.open = open;
      }
    }
    metrics.voxels = total; metrics.surface = surface; metrics.parts = m.parts.length;
    if (!total) { issues.push({ sev: 'fail', title: 'The model is empty', detail: 'It has no voxels at all.', keys: [], penalty: 100 }); return finish(issues, metrics); }
    const vis = all.filter(e => !e.hidden);

    // 1. Floating bits: pieces of a part that touch nothing else in the model.
    {
      const comps = [];
      // Each part's box in half voxels, grown by the touching distance: only voxels inside another part's box can touch it.
      const boxes = [];
      for (const e of vis) {
        let b = boxes[boxes.length - 1];
        if (!b || b.part !== e.part) { b = boxes.find(q => q.part === e.part); if (!b) { b = { part: e.part, lo: [Infinity, Infinity, Infinity], hi: [-Infinity, -Infinity, -Infinity] }; boxes.push(b); } }
        for (let k = 0; k < 3; k++) { const h = Math.round(e.c[k] * 2); if (h - 2 < b.lo[k]) b.lo[k] = h - 2; if (h + 2 > b.hi[k]) b.hi[k] = h + 2; }
      }
      for (const e of vis) {
        if (e.seen) continue;
        const comp = [], q = [e]; e.seen = true;
        while (q.length) {
          const a = q.pop(); comp.push(a);
          // Touching includes edges and corners, and voxels of other parts half a voxel off.
          // Same part: the 26 voxels around it. Other parts: looked up only from surface voxels.
          const g = gridOf.get(a.part), cl = cell.get(a.part);
          for (let dx = -1; dx <= 1; dx++) for (let dy = -1; dy <= 1; dy++) for (let dz = -1; dz <= 1; dz++) {
            const x = a.x + dx, y = a.y + dy, z = a.z + dz;
            if (x < 0 || y < 0 || z < 0 || x >= g.sx || y >= g.sy || z >= g.sz) continue;
            const b = cl[g.i(x, y, z)]; if (b && !b.hidden && !b.seen) { b.seen = true; q.push(b); }
          }
          if (!a.open) continue;
          const ax = Math.round(a.c[0] * 2), ay = Math.round(a.c[1] * 2), az = Math.round(a.c[2] * 2);
          if (!boxes.some(b => b.part !== a.part && ax >= b.lo[0] && ax <= b.hi[0] && ay >= b.lo[1] && ay <= b.hi[1] && az >= b.lo[2] && az <= b.hi[2])) continue;
          for (let dx = -2; dx <= 2; dx++) for (let dy = -2; dy <= 2; dy++) for (let dz = -2; dz <= 2; dz++) {
            const l = at.get(hn(ax + dx, ay + dy, az + dz));
            if (l) for (const b of l) if (b.part !== a.part && !b.hidden && !b.seen) { b.seen = true; q.push(b); }
          }
        }
        comps.push(comp);
      }
      comps.sort((a, b) => b.length - a.length);
      metrics.pieces = comps.length;
      const loose = comps.slice(1);
      const specks = loose.filter(c => c.length < Math.max(12, total * 0.004));
      const chunks = loose.filter(c => c.length >= Math.max(12, total * 0.004));
      if (specks.length) {
        const n = specks.reduce((a, c) => a + c.length, 0);
        issues.push({ sev: 'fail', title: specks.length + ' floating speck' + (specks.length > 1 ? 's' : ''), detail: n + ' voxel' + (n > 1 ? 's' : '') + ' hang in the air, touching nothing. ' + where(specks.flat()) + '.', keys: specks.flat().map(e => e.key), penalty: Math.min(25, 4 * specks.length), fix: 'remove the floating specks of voxels that touch nothing' });
      }
      if (chunks.length) {
        const n = chunks.reduce((a, c) => a + c.length, 0);
        issues.push({ sev: 'warn', title: chunks.length + ' separate piece' + (chunks.length > 1 ? 's' : ''), detail: 'A piece of ' + n + ' voxels is not joined to the main body (' + where(chunks.flat()) + '). Fine for a held weapon; otherwise it will look detached.', keys: chunks.flat().map(e => e.key), penalty: Math.min(16, 6 * chunks.length), fix: 'join the separate pieces to the body, unless they are meant to be apart' });
      }
    }

    // 2. Gaps between a part and its parent at rest (what shows as a crack when it moves).
    const byPart = new Map(); for (const e of vis) { const l = byPart.get(e.part); if (l) l.push(e); else byPart.set(e.part, [e]); }
    for (const p of m.parts) {
      if (!p.parent || p.hidden) continue;
      const mine = byPart.get(p.name); if (!mine) continue;
      const par0 = byPart.get(p.parent); if (!par0) continue;
      let best = Infinity;
      // Quick test: a parent voxel within one voxel of any of this part's surface voxels.
      touch: for (const a of mine) {
        if (!a.open) continue;
        const ax = Math.round(a.c[0] * 2), ay = Math.round(a.c[1] * 2), az = Math.round(a.c[2] * 2);
        for (let dx = -2; dx <= 2; dx++) for (let dy = -2; dy <= 2; dy++) for (let dz = -2; dz <= 2; dz++) {
          const l = at.get(hn(ax + dx, ay + dy, az + dz));
          if (l) for (const b of l) if (b.part === p.parent && !b.hidden) {
            const d = Math.max(Math.abs(a.c[0] - b.c[0]), Math.abs(a.c[1] - b.c[1]), Math.abs(a.c[2] - b.c[2]));
            if (d <= 1) { best = d; break touch; }
          }
        }
      }
      // Otherwise measure the gap; the nearest parent voxel to an outside point is on its surface.
      const par = best <= 1 ? [] : par0.filter(e => e.open);
      for (const a of best <= 1 ? [] : mine) {
        if (!a.open) continue;
        for (const b of par) {
          const d = Math.max(Math.abs(a.c[0] - b.c[0]), Math.abs(a.c[1] - b.c[1]), Math.abs(a.c[2] - b.c[2]));
          if (d < best) best = d;
          if (best <= 1) break;
        }
        if (best <= 1) break;
      }
      if (best > 1.6) {
        issues.push({ sev: 'warn', title: p.name + ' does not touch ' + p.parent, detail: 'There is a gap of about ' + Math.round(best - 1) + ' voxel' + (Math.round(best - 1) === 1 ? '' : 's') + ' between them, which shows as a crack when ' + p.name + ' moves.', keys: mine.filter(e => e.open).map(e => e.key), penalty: 8, fix: 'close the gap between ' + p.name + ' and ' + p.parent });
      }
    }

    // 3. Standing on the floor.
    {
      let lo = Infinity; for (const e of vis) lo = Math.min(lo, e.c[2] - 0.5);
      metrics.floor = lo;
      if (lo > 0.75) issues.push({ sev: 'warn', title: 'Floats above the floor', detail: 'The lowest voxel is ' + lo.toFixed(1) + ' voxels above the feet point, so it will hover in the game.', keys: vis.filter(e => e.c[2] - 0.5 < lo + 0.6).map(e => e.key), penalty: 10, fix: 'lower the model so the feet stand on the floor' });
      else if (lo < -0.75) issues.push({ sev: 'warn', title: 'Sinks into the floor', detail: 'The lowest voxel is ' + (-lo).toFixed(1) + ' voxels below the feet point, so it will sink into the ground in the game.', keys: vis.filter(e => e.c[2] - 0.5 < lo + 0.6).map(e => e.key), penalty: 10, fix: 'raise the model so the feet stand on the floor, not in it' });
    }

    // 4. Stray colours: a single voxel whose colour differs from all of its filled neighbours.
    {
      const stray = [];
      for (const e of vis) {
        if (!e.open) continue;
        const nb = [];
        for (const d of N6) { const l = at.get(hk(e.c[0] + d[0], e.c[1] + d[1], e.c[2] + d[2])); const b = l && l.find(b => b.part === e.part); if (b) nb.push(b.v); }
        if (nb.length < 4 || nb.some(v => v === e.v)) continue;
        const cnt = {}; for (const v of nb) cnt[v] = (cnt[v] || 0) + 1;
        if (Math.max(...Object.values(cnt)) >= nb.length - 1) stray.push(e);
      }
      metrics.strayColours = stray.length;
      const rate = stray.length / Math.max(1, surface);
      if (stray.length >= 3) issues.push({ sev: rate > 0.01 ? 'warn' : 'info', title: stray.length + ' stray colour voxels', detail: 'Single voxels in a colour none of their neighbours share. A few are fine for eyes or studs; many read as noise from the game camera. ' + where(stray) + '.', keys: stray.map(e => e.key), penalty: Math.min(12, Math.round(rate * 600)), fix: 'clean up the single stray-colour voxels so each area reads as one material' });
    }

    // 5. Loose tips: voxels hanging on by a single face.
    {
      const tips = vis.filter(e => {
        let n = 0; for (const d of N6) if (at.get(hk(e.c[0] + d[0], e.c[1] + d[1], e.c[2] + d[2]))) n++;
        return n === 1;
      });
      metrics.looseTips = tips.length;
      if (tips.length >= 4) issues.push({ sev: tips.length > surface * 0.01 ? 'warn' : 'info', title: tips.length + ' one-voxel tips', detail: 'Voxels joined by only one face. They flicker and look like stray pixels from a distance. ' + where(tips) + '.', keys: tips.map(e => e.key), penalty: Math.min(10, Math.round(tips.length / 4)), fix: 'remove or thicken the one-voxel tips that stick out' });
    }

    // 6. Left and right symmetry (mirror across y = 0).
    {
      let same = 0, shape = 0;
      for (const e of vis) {
        const l = at.get(hk(e.c[0], -e.c[1], e.c[2]));
        if (l) { shape++; if (l.some(b => b.v === e.v)) same++; }
      }
      metrics.symmetryShape = Math.round(100 * shape / vis.length);
      metrics.symmetryColour = Math.round(100 * same / vis.length);
      if (metrics.symmetryShape < 80) {
        const off = vis.filter(e => e.open && !at.get(hk(e.c[0], -e.c[1], e.c[2])));
        issues.push({ sev: 'info', title: 'Left and right differ (' + metrics.symmetryShape + '% match)', detail: 'Expected for a sheathed sword, a shield arm or a pose; otherwise one side may be lopsided or off-centre. The highlighted voxels have no partner on the other side.', keys: off.map(e => e.key), penalty: Math.min(8, Math.round((80 - metrics.symmetryShape) / 3)), fix: 'make the left and right sides match, except for things that belong on one side' });
      }
    }

    // 7. Palette: unused and near-identical colours.
    {
      const used = new Set(all.map(e => e.v));
      const unused = m.palette.map((_, i) => i).filter(i => i && !used.has(i));
      const dup = [];
      for (let i = 1; i < m.palette.length; i++) for (let j = i + 1; j < m.palette.length; j++) {
        if (!used.has(i) || !used.has(j)) continue;
        const a = m.palette[i], b = m.palette[j];
        if (Math.hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]) < 9) dup.push([i, j]);
      }
      metrics.colours = used.size; metrics.unusedColours = unused.length;
      if (dup.length) issues.push({ sev: 'info', title: dup.length + ' pair' + (dup.length > 1 ? 's' : '') + ' of near-identical colours', detail: 'Colours too close to tell apart: ' + dup.slice(0, 6).map(([i, j]) => name(m, i) + ' and ' + name(m, j)).join(', ') + '. Merging them keeps the palette tidy.', keys: all.filter(e => dup.some(([i, j]) => e.v === j)).map(e => e.key), penalty: Math.min(4, dup.length), fix: 'merge the near-identical colours' });
      if (used.size > 32) issues.push({ sev: 'info', title: used.size + ' colours in use', detail: 'Hand-made voxel art usually reads best with two or three shades per material. A big palette can look noisy, like a scanned texture.', keys: [], penalty: Math.min(6, Math.round((used.size - 32) / 4)), fix: 'simplify the colours to two or three shades per material' });
    }

    // 8. Size.
    {
      const lo = [Infinity, Infinity, Infinity], hi = [-Infinity, -Infinity, -Infinity];
      for (const e of vis) for (let k = 0; k < 3; k++) { if (e.c[k] - 0.5 < lo[k]) lo[k] = e.c[k] - 0.5; if (e.c[k] + 0.5 > hi[k]) hi[k] = e.c[k] + 0.5; }
      metrics.sizeCm = [0, 1, 2].map(k => Math.round((hi[k] - lo[k]) * m.voxelSize));
      metrics.interior = interior;
      if (total > 60000) issues.push({ sev: 'info', title: 'Heavy model', detail: total.toLocaleString() + ' voxels. Fine for the hero or a boss; many of these on screen at once will cost frame rate.', keys: [], penalty: 0 });
    }
    return finish(issues, metrics);
  }

  function name(m, i) { const n = (m.colorNames || [])[i]; return n && !/^c?\d+$/.test(n) ? n + ' (' + i + ')' : 'colour ' + i; }
  // Where a set of voxels sits on the body, in words.
  function where(list) {
    const by = {}; for (const e of list) by[e.part] = (by[e.part] || 0) + 1;
    const parts = Object.entries(by).sort((a, b) => b[1] - a[1]).slice(0, 3).map(([p, n]) => p + (Object.keys(by).length > 1 ? ' (' + n + ')' : ''));
    const zs = list.map(e => e.c[2]), z = zs.reduce((a, b) => a + b, 0) / zs.length;
    return 'Mostly on ' + parts.join(', ') + ', around ' + Math.round(z) + ' voxels up';
  }
  function finish(issues, metrics) {
    const order = { fail: 0, warn: 1, info: 2 };
    issues.sort((a, b) => order[a.sev] - order[b.sev] || b.penalty - a.penalty);
    const score = Math.max(0, Math.round(100 - issues.reduce((a, i) => a + (i.penalty || 0), 0)));
    return { score, issues, metrics };
  }

  const api = { check };
  if (typeof module === 'object' && module.exports) module.exports = api; else root.CMChecks = api;
})(typeof self !== 'undefined' ? self : this);
