// Rig tools from the command line: the same code as the Model Lab's Parts and joints panel (app/lab-rig.js).
//
//   node Tools/model_workshop/rig_tool.mjs profiles [outDir]           print (or write rig_profiles/*.json) the body-type profiles
//   node Tools/model_workshop/rig_tool.mjs split <model.cmmodel.json> [--profile humanoid] [--mode auto|guided|fresh] [--dry-run] [--out file]
//   node Tools/model_workshop/rig_tool.mjs sweep <model.cmmodel.json> [--profile humanoid] [--ranges ranges.json] [--write] [--json out.json]
//   node Tools/model_workshop/rig_tool.mjs hash <model.cmmodel.json>   the pipeline fingerprints (joints, shape)
//
// split re-splits the body voxels into the profile's parts (see app/lab-rig.js); --dry-run prints the summary
// (voxels per part, how many changed part, mirrored, colour slivers, stray islands) without writing.
// sweep is the bend test; --write stores its flags in the model (qaFlags) so the Lab opens with them.
import fs from 'fs';
import path from 'path';
import { createRequire } from 'module';
import { fileURLToPath } from 'url';

const require = createRequire(import.meta.url);
const here = path.dirname(fileURLToPath(import.meta.url));
const C = require(path.join(here, 'app', 'model-core.js'));
const R = require(path.join(here, 'app', 'lab-rig.js'));
const P = require(path.join(here, 'app', 'pipeline.js'));

const args = process.argv.slice(2);
const opt = (k, d) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : d; };
const flag = k => args.includes(k);
const pos = args.filter((a, i) => !a.startsWith('--') && !(i > 0 && args[i - 1].startsWith('--') && !['--dry-run', '--write'].includes(args[i - 1])));
const [cmd, file] = pos;
const load = f => C.decode(JSON.parse(fs.readFileSync(f, 'utf8')));
const save = (m, f) => fs.writeFileSync(f, JSON.stringify(C.encode(m)));

if (cmd === 'profiles') {
  if (file) { fs.mkdirSync(file, { recursive: true }); for (const [k, v] of Object.entries(R.PROFILES)) fs.writeFileSync(path.join(file, k + '.json'), JSON.stringify(v, null, 1) + '\n'); console.log('wrote', Object.keys(R.PROFILES).length, 'profiles to', file); }
  else console.log(JSON.stringify(R.PROFILES, null, 1));
} else if (cmd === 'split' && file) {
  const m = load(file), t = Date.now();
  const { summary } = R.split(m, C, { profile: opt('--profile'), mode: opt('--mode', 'auto'), dryRun: flag('--dry-run') });
  console.log(`${path.basename(file)}: ${summary.profile} profile, ${summary.mode} split, ${summary.moved} of ${summary.voxels} voxels change part (${Date.now() - t} ms)`);
  console.log('  per part:', Object.entries(summary.parts).map(([k, v]) => k + ' ' + v).join(', '));
  console.log(`  mirrored ${summary.mirrored}, kept with their colour patch ${summary.colourSlivers}, stray islands ${summary.islands} (${summary.islandVoxels} voxels)` + (summary.missing.length ? `, nothing grew for ${summary.missing.join(', ')}` : ''));
  if (!flag('--dry-run')) { const out = opt('--out', file); save(m, out); console.log('  wrote', out); }
} else if (cmd === 'sweep' && file) {
  const m = load(file), t = Date.now();
  const ranges = opt('--ranges') ? JSON.parse(fs.readFileSync(opt('--ranges'), 'utf8')) : null;
  const r = R.sweep(m, C, { profile: opt('--profile') || (ranges ? null : R.guessProfile(m)), ranges });
  console.log(`${path.basename(file)}: bend test, ${r.joints.length} joints, ${r.flags.length} voxels flagged (${Date.now() - t} ms)`, JSON.stringify(r.summary.byReason));
  for (const j of r.joints) console.log(`  ${j.joint.padEnd(9)} on ${String(j.parent).padEnd(9)} widest crack ${String(j.worstGap).padStart(4)} vox at ${j.pose}`);
  if (opt('--json')) fs.writeFileSync(opt('--json'), JSON.stringify(r, null, 1));
  if (flag('--write')) { m.qaFlags = { at: new Date().toISOString(), profile: opt('--profile') || null, joints: r.joints, flags: r.flags, summary: r.summary, shape: P.shapeHash(m), rig: P.rigHash(m) }; save(m, file); console.log('  flags written into', file); }
} else if (cmd === 'hash' && file) {
  const j = JSON.parse(fs.readFileSync(file, 'utf8')), m = C.decode(j);
  console.log(JSON.stringify({ rig: P.rigHash(j), shape: P.shapeHash(m) }));
} else {
  console.error('usage: rig_tool.mjs profiles [outDir] | split <model> [--profile p] [--mode auto|guided|fresh] [--dry-run] [--out f] | sweep <model> [--profile p] [--ranges f] [--write] [--json f] | hash <model>');
  process.exit(2);
}
