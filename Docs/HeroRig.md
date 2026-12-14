# The hero's rig and animation (as of v0.7.5, branch v080)

This describes how the hero is built and animated now, for the Animation Studio and the
`cm-anim v1` clip player that will replace the procedural poses.

## Files

| What | Where |
|---|---|
| Source model (Model Workshop "Hero Test 3" v0062, 26 x 48 x 83 voxels at 3 cm) | `Tools/hero/HeroTest3.cmmodel.json` |
| Skinned-mesh generator: part split (`part_of()`), bone pivots (`BONES`), skin weights (`JOINTS`), leather look | `Tools/gen_hero3_skel.py` (uses `write_glb` from `Tools/gen_hero_skel.py`) |
| Imported meshes (tunic and leather looks) | `Content/Characters/Hero/SK_Hero`, `SK_Hero_Leather` |
| The part rig (invisible scene components the mesh follows) | `ACMHero::BuildBody()` in `Source/CrystalMemoria/Characters/CMHero.cpp` |
| Copies each part's pose onto the bone of the same name, every tick | `UCMSkelBody` in `Source/CrystalMemoria/Characters/CMSkelBody.cpp` (`Bind(bone, part)`) |
| All posing (procedural, no clips yet) | `ACMHero::Animate`, `AnimateFollowThrough`, `PoseRoll`, `AnimateDeath` in `CMHero.cpp` |

## Space and units

- Everything is in **BodyRoot space**, in cm: X forward, Y right, Z up. BodyRoot sits at the bottom
  of the capsule (feet on the ground at Z = 0) and turns with the hero's facing (`BodyYaw`).
- Capsule: radius 32, half height 111. The model is 83 voxels x 3 cm = 249 cm tall at 100 %.
  Matt finds it too big: the v0.8.0 rescale (working default 85 %) multiplies every pivot below.
- A part's rotation is its relative rotation, `FRotator(pitch, yaw, roll)` in degrees, in its parent's space.
  Signs, checked in game (v0.8.0): pitch + swings an arm or leg forward; ArmL roll + raises the left arm
  out to the side and ArmR roll - the right one (the opposite sign swings the arm in across the chest).
- v0.8.0: the skinned body is built by `Tools/gen_hero_rigid.py` (every voxel on one bone, capped cuts,
  ball joints; the hip skirt layer belongs to Torso). Rig export for the Animation Studio:
  `Tools/hero/HeroRig.cmmodel.json`; gap test: `Tools/hero/gap_report.md`.
- Gear is built from 3 cm grids at `GearScale` 0.5 on top of the 6 cm body-voxel units.

## How a clip combines with a part's rest (v0.8.0)

Code: `ACMHero::ApplyClipPose` in `Source/CrystalMemoria/Characters/CMHeroAnim.cpp`.

- **Rotation is composed**: final relative rotation = `quat(restRot) * quat(clip pitch, yaw, roll)`
  (`ACMHero::ComposeRest`). A clip value of 0, 0, 0 leaves the part at rest, and keys turn it
  about its own rested local axes. This matters for gear with a rest rotation: the Bow rests at
  pitch -90 in the left hand, the Sword at pitch -10. Body parts rest at 0, 0, 0, so for them the
  clip value is the rotation.
- **Location is added**: final relative location = `restLoc + (clip x, y, z)`, in cm on the 100%
  rig, in the parent part's space (not turned by the part's own rest rotation). The body scale
  (0.85) applies on its own because every part hangs under the scaled body root.
- **Scale multiplies** the rest scale. **Show** sets visibility while the clip keys it.
- `CMAnimTest` checks the rotation rule on the live Bow part (4 key sets) on top of the clip
  test vectors.

## Bones (names are stable; please don't rename them)

Joint positions are the **rest pivots in BodyRoot space** (cm), at 100 % scale.

| Bone | Parent | Rest pivot (x, y, z) | Notes |
|---|---|---|---|
| Root | - | (0, 0, 0) | = BodyRoot; the clip track is `_root` |
| Torso | Root | (-1, 2, 78) | waist pivot; the whole upper body |
| Head | Torso | (-2, 1.5, 162) | neck pivot |
| ArmL | Torso | (-4, -40, 147) | left shoulder |
| ForearmL | ArmL | (-3, -47, 118) | left elbow; the shield rides this |
| HandL | ForearmL | (4, -53, 96) | left wrist |
| ArmR | Torso | (-4, 43, 147) | right shoulder |
| ForearmR | ArmR | (-2, 50, 118) | right elbow |
| HandR | ForearmR | (5, 56, 96) | right wrist; the sword rides this |
| LegL | Root | (-1, -18.5, 76) | left hip (legs hang from Root, not Torso) |
| ShinL | LegL | (-2, -25.5, 45) | left knee |
| FootL | ShinL | (-4, -30, 15) | left ankle |
| LegR | Root | (-2, 22.5, 76) | right hip |
| ShinR | LegR | (-1, 28.5, 45) | right knee |
| FootR | ShinR | (-3, 33, 15) | right ankle |
| Hair | Head | (-2, 1.5, 200) | spring bone: sways after moves; not keyed |
| Hem | Torso | (-1, 2, 92) | spring bone: the tunic hem; not keyed |

Gear parts (scene components, not mesh bones; they can be keyed and shown or hidden):
`Sword` (on HandR), `Scabbard` (on Torso, across the back), `Shield` (on ForearmL), the hip `Lantern`.
v0.8.0 adds a `Bow` (on HandL when drawn, on the back otherwise).

## How a pose is made today

Every tick `Animate()` computes each part's relative rotation (and a few offsets) from the game
state: speed and gait phase for walk and run, swing time for slashes, charge time, block weight,
the dodge roll (`PoseRoll` turns the whole body about a point 72 cm up), short "acts" (bow, cast,
potion, interact, hurt) blended in and out by `ActWeight`, and death (`AnimateDeath`).
`AnimateFollowThrough` adds springy torso and head lag on top. `UCMSkelBody` then copies the parts
onto the skeleton. Nothing is stored as clips: all motion is formulas in C++.

## Previewing a pose now

Editor `-game` run with `-ExecCmds`:
- `CMWatch Self <yaw> <pitch> <dist>`: a fixed camera on the hero.
- `CMAct <1 bow | 2 cast | 3 potion | 4 interact | 5 hurt> <seconds>`, `CMHoldAttack <s>`,
  `CMBlock <s>`, `CMDodge`, `CMJump`, `CMDie`, `slomo 0.2`, and `HighResShot 1` for a frame.
- `CMAfter <s> <cmd>` schedules any of these.

## Easiest format for an external tool

The agreed `cm-anim v1` JSON clips in `Content/Anim/<Rig>/<Clip>.cmanim.json`, loaded at start and
hot-reloaded in dev builds. It maps one-to-one onto the rig above: one track per bone name (plus
`_root`), rotations as pitch/yaw/roll degrees relative to rest, offsets in cm in the parent's space.
Two notes from the game side:
- `show` works on the gear parts. The body is one skinned mesh, so a body bone can't be hidden on
  its own; it can be scaled to 0 if ever needed.
- `Hair` and `Hem` stay spring-driven. A track on them would be added on top of the spring.
