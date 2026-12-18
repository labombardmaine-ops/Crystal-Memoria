# Model and tool pipeline

The model tools stay separate pages but are linked by fingerprints, so a change early on shows up as
"recheck" further along instead of being found after the animations are done.

    Asset Extractor -> Model Refinement Lab (shape, parts and joints, bend test) -> Animation Studio -> game

| Fingerprint | What it covers | Changes when |
|---|---|---|
| shape (`CMPipe.shapeHash`) | every voxel | any voxel edit |
| joints (`CMPipe.rigHash`) | part names, parents, pivots | a joint moves, a part is added, renamed or re-parented |

- **Model Lab.** A strip above the tabs shows Model, Parts and joints, Animations. *Parts and joints* is
  stale when the shape changed since the last bend test. *Animations* is stale when the joints here differ
  from the copy in `model-workshop/library/`, which the Animation Studio and the game use.
- **Animation Studio.** Each move remembers the joints it was made on (its rig fingerprint, saved with every
  version; moves from before this count as made on the joints the Studio first saw). Moves made on older
  joints get an "older joints" chip; the strip counts them and filters the list; "Rechecked, it's fine"
  clears one. Downloaded clips carry `madeOn.rig`.
- **Balance Editor.** Edits `Content/Data/EnemyBalance.csv` (the project copy is
  `crystal-memoria/balance/EnemyBalance.csv`). Send to game marks it; Claude copies it into the repo.

## Parts and joints (Model Lab, Checks tab)

- *Body type*: humanoid (hero), humanoid NPC, quadruped (deer), small quadruped (puppy, Felix), boss (Snapper).
  Profiles: `Tools/model_workshop/rig_profiles/*.json` (generated from `app/lab-rig.js`).
- *Split into parts*: **Tidy** keeps the current parts and pivots and only moves voxels at the seams
  (about 2% on the hand-made rigs); **from scratch** builds the profile's parts and pivots from one blob.
  From scratch matched the hand-made split on 93% (hero), 98% (guard), 98% (deer), 90% (puppy), 83% (Snapper)
  and 61% (Felix) of voxels: a first cut to refine, not a replacement for a finished rig.
- *Bend test*: turns every joint to the ends of its range (the profile's, or the game's measured ranges
  with `joint_gaps.mjs`) and flags voxels: cracks (fixed by Close joint gaps), voxels clinging to the
  other side of a seam, stray islands and colour slivers (Accept suggested parts moves those).
