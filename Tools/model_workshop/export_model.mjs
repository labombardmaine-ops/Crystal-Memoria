// Writes a Model Workshop version into the game's Content/Models folder.
//
//   node Tools/model_workshop/export_model.mjs <version.json> [--chunk c0.json --chunk c1.json ...] [--name Snapper] [--no-cmvox]
//
// Big models (over about 200 KB, like the Behemoth) are stored by the Lab gzipped in pieces: the
// version document has model: null, modelChunks: N, modelEnc: "gz64", and the pieces are the
// documents models/<id>/versions/<vNNNN>/chunks/c0..c<N-1>. Pass each piece with --chunk.
//
// <version.json> is either a model file (.cmmodel.json) or a saved workshop version (the db
// document, whose "model" field holds the model as a JSON string). Writes:
//   Content/Models/<Name>.cmmodel.json  the exact model, animations included
//   Content/Models/<Name>.cmvox         the voxel parts, read by ACMCombatCharacter::LoadVoxelModel
// and prints what .cmvox cannot carry (rest scales, hidden parts, half-voxel offsets) so the
// C++ side can be adjusted. Animations are formulas in the .cmmodel.json; the game's animation
// code is C++, so porting a changed animation is done by hand from those formulas.
import fs from 'node:fs';
import path from 'node:path';
import { createRequire } from 'node:module';
import { fileURLToPath } from 'node:url';

const require = createRequire(import.meta.url);
const here = path.dirname(fileURLToPath(import.meta.url));
const C = require(path.join(here, 'app', 'model-core.js'));

const args = process.argv.slice(2);
if (!args[0]) { console.error('usage: node export_model.mjs <version.json> [--chunk piece.json ...] [--name Name] [--no-cmvox]'); process.exit(1); }
let doc = JSON.parse(fs.readFileSync(args[0], 'utf8'));
if (doc.modelChunks) {
  const parts = args.flatMap((a, i) => a === '--chunk' ? [JSON.parse(fs.readFileSync(args[i + 1], 'utf8'))] : []).sort((a, b) => a.k - b.k);
  if (parts.length !== doc.modelChunks) { console.error(`this version is stored in ${doc.modelChunks} pieces; pass each with --chunk (got ${parts.length})`); process.exit(1); }
  const s = parts.map(c => c.s).join('');
  doc.model = doc.modelEnc === 'gz64' ? (await import('node:zlib')).gunzipSync(Buffer.from(s, 'base64')).toString('utf8') : s;
}
if (typeof doc.model === 'string') doc = JSON.parse(doc.model);
const m = C.decode(doc);
const ni = args.indexOf('--name');
const name = ni >= 0 ? args[ni + 1] : (m.id === 'snapper' ? 'Snapper' : m.id.split('-').map(s => s[0].toUpperCase() + s.slice(1)).join(''));
const out = path.join(here, '..', '..', 'Content', 'Models');
fs.mkdirSync(out, { recursive: true });
fs.writeFileSync(path.join(out, name + '.cmmodel.json'), JSON.stringify(C.encode(m)));
console.log('wrote', path.join('Content/Models', name + '.cmmodel.json'));
if (!args.includes('--no-cmvox')) {
  const { text, notes } = C.toCmvox(m);
  fs.writeFileSync(path.join(out, name + '.cmvox'), text);
  console.log('wrote', path.join('Content/Models', name + '.cmvox'));
  for (const n of notes) console.log('  note:', n);
}
