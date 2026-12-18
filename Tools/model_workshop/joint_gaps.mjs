// Joint-gap check for a jointed voxel model (the Behemoth Snapper).
//
//   node Tools/model_workshop/joint_gaps.mjs <model.cmmodel.json> <joint_ranges.json> [--max 1.5] [--json out.json] [--baseline base.json]
//
// The Snapper's saved fight ranges and today's results: Tools/model_workshop/snapper_joint_ranges.json and
// snapper_joint_gaps_baseline.json. With --baseline, the check fails only when a joint gets worse than
// the baseline by more than half a voxel (a regression test for a new model or new animation).
//
// The crack measure lives in app/lab-rig.js (sweep), shared with the Model Lab's Bend test.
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

// The check itself is the Model Lab's bend test (app/lab-rig.js), run with the game's measured ranges, so
// the Lab, rig_tool.mjs and this regression test all measure cracks the same way.
const R = require(path.join(here, 'app', 'lab-rig.js'));
const rows = R.sweep(m, C, { ranges }).joints;
rows.sort((a, b) => b.worstGap - a.worstGap);
console.log(`joint gaps for ${path.basename(modelPath)} (${rows.length} joints, poses from ${path.basename(rangesPath)}; gap in voxels, 0 = still touching)`);
for (const r of rows) console.log(`  ${r.joint.padEnd(7)} on ${r.parent.padEnd(7)} widest open crack ${String(r.worstGap).padStart(2)} vox, ${String(r.openCells).padStart(5)} body voxels opened to the air, at ${r.pose} (${r.deg} deg, shift ${r.shift} vox)`);
const base = opt('--baseline') ? JSON.parse(fs.readFileSync(opt('--baseline'), 'utf8')) : null;
const limit = r => { const b = base && base.find(q => q.joint === r.joint); return b ? Math.max(MAX, b.worstGap + 0.5) : MAX; };
const bad = rows.filter(r => r.worstGap > limit(r));
console.log(bad.length ? `FAIL: ${bad.length} joint(s) open wider than ${base ? 'the baseline' : MAX + ' voxels'}: ${bad.map(r => r.joint).join(', ')}` : `PASS: no joint opens wider than ${base ? 'the baseline' : MAX + ' voxels'}`);
if (opt('--json')) fs.writeFileSync(opt('--json'), JSON.stringify(rows, null, 1));
process.exit(bad.length ? 1 : 0);
