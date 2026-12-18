// Crystal Memoria tool pipeline: fingerprints that link the model tools.
// Shared, unchanged, by the Model Refinement Lab and the Animation Studio (and the command line).
//
// A model goes model -> parts and joints -> animations. Each later stage records the fingerprint of
// what it was made from; when an earlier stage changes, the fingerprints stop matching and the tools
// show that stage as needing a recheck.
//   shapeHash(m): every voxel of every part (colour and place). Changes with any voxel edit.
//   rigHash(m):   the joints: each part's name, parent and pivot in the model. Animations depend on it.
// Both work on a decoded model (parts with .grid) and on the file form (parts with .voxels).
(function (root) {
  'use strict';
  function fnv(h, s) { for (let i = 0; i < s.length; i++) { h ^= s.charCodeAt(i); h = Math.imul(h, 16777619); } return h >>> 0; }
  function fnvBytes(h, b) { for (let i = 0; i < b.length; i++) { h ^= b[i]; h = Math.imul(h, 16777619); } return h >>> 0; }
  const hex = h => ('0000000' + (h >>> 0).toString(16)).slice(-8);
  function absPivots(m) {
    const by = new Map(m.parts.map(p => [p.name, p])), abs = {};
    const get = p => abs[p.name] || (abs[p.name] = (p.parent && by.get(p.parent) ? get(by.get(p.parent)) : [0, 0, 0]).map((v, i) => v + (+(p.offset || [0, 0, 0])[i] || 0)));
    m.parts.forEach(get); return abs;
  }
  function rigHash(m) {
    if (!m || !m.parts) return null;
    const abs = absPivots(m);
    const rows = m.parts.map(p => p.name + '|' + (p.parent || '') + '|' + abs[p.name].map(v => (Math.round(v * 100) / 100).toFixed(2)).join(',')).sort();
    return hex(fnv(2166136261, (m.voxelSize || 1) + ';' + rows.join(';')));
  }
  function shapeHash(m) {
    if (!m || !m.parts) return null;
    const abs = absPivots(m);
    let h = 2166136261;
    for (const p of m.parts.slice().sort((a, b) => a.name < b.name ? -1 : 1)) {
      // Voxels in model cells, so re-cutting a part's box without moving any voxel keeps the hash.
      const A = abs[p.name], piv = p.pivot || [0, 0, 0], o = [0, 1, 2].map(i => Math.round(A[i] - piv[i]));
      h = fnv(h, p.name + '@' + o.join(','));
      if (p.grid) {
        const g = p.grid, run = [];
        for (let z = 0; z < g.sz; z++) for (let y = 0; y < g.sy; y++) for (let x = 0; x < g.sx; x++) { const v = g.d[(z * g.sy + y) * g.sx + x]; if (v) run.push(x, y, z, v); }
        h = fnvBytes(h, Uint16Array.from(run).reduce((a, v, i) => (a[i * 2] = v & 255, a[i * 2 + 1] = v >> 8, a), new Uint8Array(run.length * 2)));
      } else h = fnv(h, (p.size || []).join('x') + ':' + (p.voxels || ''));
    }
    return hex(h);
  }
  // Fingerprints are compared only within one form, so the file form's hash is used for a file and the
  // decoded form's for a model in memory. To compare across forms use rigHash (it ignores voxels).

  // The pipeline strip: a row of stages, each { name, state: 'ok'|'stale'|'none'|'info', text, title, action: {label, onClick | href} }.
  function strip(el, stages) {
    el.replaceChildren();
    const ICON = { ok: '✓', stale: '⚠', none: '○', info: '·' };
    stages.forEach((s, i) => {
      if (i) { const a = document.createElement('span'); a.className = 'pp-arrow'; a.textContent = '→'; el.append(a); }
      const d = document.createElement('span'); d.className = 'pp-stage pp-' + s.state; if (s.title) d.title = s.title;
      const b = document.createElement('b'); b.textContent = ICON[s.state] + ' ' + s.name;
      const t = document.createElement('span'); t.textContent = s.text ? ' ' + s.text : '';
      d.append(b, t);
      if (s.action) {
        const x = s.action.href ? document.createElement('a') : document.createElement('button');
        x.className = 'pp-act'; x.textContent = s.action.label;
        if (s.action.href) { x.href = s.action.href; x.target = '_blank'; x.rel = 'noopener'; } else { x.type = 'button'; x.onclick = s.action.onClick; }
        d.append(x);
      }
      el.append(d);
    });
    el.hidden = !stages.length;
  }
  const CSS = '.pp{display:flex;flex-wrap:wrap;gap:4px 6px;align-items:center;font-size:12px;padding:6px 10px;border-bottom:1px solid var(--line,#333)}' +
    '.pp-stage{display:inline-flex;gap:4px;align-items:center;padding:2px 8px;border-radius:10px;background:var(--panel2,#222)}' +
    '.pp-ok b{color:#7be38a}.pp-stale b{color:#ffc44d}.pp-none b{color:var(--dim,#999)}.pp-arrow{color:var(--dim,#999)}' +
    '.pp-act{margin-left:4px;font-size:11px;padding:1px 7px;border-radius:8px;border:1px solid var(--line,#444);background:transparent;color:inherit;cursor:pointer;text-decoration:none}';
  function style() { if (typeof document === 'undefined' || document.getElementById('pp-css')) return; const s = document.createElement('style'); s.id = 'pp-css'; s.textContent = CSS; document.head.append(s); }
  // Links between the tools (the person's own artifact pages).
  const LINKS = {
    extractor: 'https://claude.ai/artifact/9wfsWdi5c68daDwhmu44Xo',
    lab: 'https://claude.ai/artifact/6bHtnuac5DTaUyu86dQQTS',
    studio: 'https://claude.ai/artifact/7cYAqovSH31w89rUtRc3Uq',
  };
  const api = { rigHash, shapeHash, strip, style, LINKS };
  if (typeof module !== 'undefined' && module.exports) module.exports = api; else root.CMPipe = api;
})(typeof window !== 'undefined' ? window : globalThis);
