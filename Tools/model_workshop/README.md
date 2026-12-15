# Model Workshop

A standalone viewer for Crystal Memoria's characters and enemies, outside Unreal. Pick a model
from the side list, turn it around, play its animations, and type what should change into the
prompt box under the viewer: Claude looks at the model (it gets four rendered views) and edits it
with page tools. Every change is saved as a version you can go back to, and a version can be
sent back to the game.

The app is a claude.ai artifact (`app/index.html` + `app/model-core.js`), published at
https://claude.ai/artifact/6bHtnuac5DTaUyu86dQQTS. It keeps models and versions in the artifact's
database, reads the game library from the project files, and asks Claude on the viewer's own
account, so there is nothing to install and no API key.

## The pieces
| File | What it does |
| --- | --- |
| `import_models.py` | Builds `<id>.cmmodel.json` for every model from the game's own definitions: C++ enemies by compiling their real `BuildBody()` against `harness_mock.h`, the Snapper from `Content/Models/Snapper.cmvox`, the hero and villagers from `gen_hero_skel.py` / `gen_npc_skel.py` (each voxel goes to its main bone, with the same soft joints). |
| `behemoth.py` | Builds the Behemoth Crystal Snapper (`models/behemoth-snapper.cmmodel.json`) from its Tripo `.glb`: 200-voxel-long textured voxelization, filled solid, then split into a 40-part rig (Hip/Knee/Foot per leg, one part per claw, Tail1-5, Neck1-4, Head, Jaw, Tongue, glowing ShellCrystals) with soft joints and Walk, Roar, Idle and Joint test clips. |
| `anims.json` | The animations the viewer plays, as small formulas approximating each model's procedural animation code. |
| `app/model-core.js` | The model format, the edit operations Claude uses, the formula language, and `.cmvox` export. Shared by the app and the export script. |
| `app/index.html` | The app. |
| `export_model.mjs` | Writes a workshop version into `Content/Models/` as `.cmmodel.json` (exact) and `.cmvox` (what `LoadVoxelModel` reads today). |

## Refreshing the library after the game's models change
```
python Tools/model_workshop/import_models.py /mnt/project-files/crystal-memoria/model-workshop/library
```
Needs numpy and a C++ compiler (g++ or clang). Then use "Pull in again" in the app.

## Sending a version to the game
"Send to game" marks the version in the artifact database (`models/<id>`: `exportRequested`).
Claude reads `models/<id>/versions/v000N` (its `model` field) with the artifact db tools, saves it
to a file and runs `node Tools/model_workshop/export_model.mjs <file>`, then sets
`exportedVersion` once the change is merged. The Snapper already loads from `.cmvox`; other
C++ enemies need a `LoadVoxelModel` call in their `BuildBody()` (like the Snapper's) to use an
exported body, and the hero and villagers are skinned meshes made by the Python generators, so
their changes are ported into those scripts. Changed animations are ported into the C++
animation code from the formulas.
