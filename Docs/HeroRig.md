# The hero's rig and animation (as of v0.7.7, branch v080)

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

## Face rig (v0.8.0)

- Source: `Tools/hero/FaceRig.json` (cm-face v1, from the Animation Studio). The game reads its copy, `Content/Models/HeroFace.cmface.json`.
- `Tools/gen_hero_rigid.py` recolours the painted eyes, brows and mouth on the Head (`headCarve.cells`) to skin before it builds SK_Hero and SK_Hero_Leather. It exports the 21 face parts into `HeroRig.cmmodel.json` with `"face": true`. The palette gains 58 (blush) and 59 (tear).
- In the game each face part is a voxel part, 1 voxel thick, attached to the Head part. Offsets are in 3 cm rig voxels from the Head pivot, so the face turns with the head.
- At rest EyeL, EyeR, BrowL, BrowR and MouthNeutral are shown; the rest are hidden.
- A clip can key any face part like any other part: `show`, `x y z`, `pitch yaw roll` and `sx sy sz`. A show key overrides the rest visibility while the clip drives the part.
- Auto-blink: every 3 to 6 s EyeL and EyeR hide and EyeClosedL and EyeClosedR show for 0.1 s. There's no blink while any playing clip has a track on an `Eye*` or `Lid*` part, or while he is down.
- The face only shows over the skinned body. With `cm.SkelBodies 0` the classic voxel head keeps its own painted face.
- Pictures: `Docs/Images/v0.8.0/face_before_after.png` (the Stage, old painted face on the left), `face_game_camera.png`, `face_headturn.png` (head yaw ±45, pitch ±15) and `face_clips_smile_pain.png`.

## Layers (v0.8.0)

Later layers write over earlier ones, so for a face part the order is: face clip > overlay > base > blink and rest.

- **base**: Idle, Walk or Run by speed. It plays Talk while a dialogue line shows. Dodge plays during the roll, stretched to the roll's time; the roll keeps its own movement and stamina cost. Death plays when he falls. It crossfades by the clip's `blendIn`.
- **once** (on the base): a requested clip plays once and then goes back to where it came from. Moving cancels it.
  - Fanfares hold their last pose until the boss chest comes, then moving cancels them.
  - A roll, a swing or a fall ends it.
- **overlay**: masked by the clip's own `mask`.
  - It carries BowShot, Slash, SlashBack, ChargeUp and ChargeHold.
  - It also carries the requested clips (Wave, PickUp, Nod, HeadShake, Hurt, Potion, Cast).
  - It fades in, then fades out when the clip ends.
- **face**: only the face parts, over everything. FaceTalk plays in a dialogue, FaceDetermined while charging, and FacePain with a hurt. Other face clips play only when asked.

`CMAnimPlay <Clip>` plays a clip alone, as before. `CMAnimPlay <Rig> <Clip> base|overlay|face` plays it on that layer over the live game. `CMAnimPlay Hero None face` stops the face layer. `CMAnimPlay Puppy <Clip>` plays it on the puppy. In the Hero Animation Stage, **L** picks the layer and **Enter** plays the clip again.

## Clip names come from the file name

`Hero/Wave.cmanim.json` plays as the clip `Wave`, whatever `"name"` says inside the file. If the two differ, the log warns once: `cm-anim: <file> says its name is "<inside>"; it plays as Hero/<file name>`. To rename a move, rename its file.

## Clips the game plays at its own moments (each only if the clip exists)

If a clip doesn't exist, the moment behaves exactly as before. The log says `Clip trigger: <Clip> played|absent (<why>)` and `Puppy reaction: <Clip> played|absent (<why>)`.

**Hero**

- **Combat:**
  - Hurt (overlay, with FacePain on the face), Potion and Cast (overlay). Each replaces the procedural move.
  - Death (base): the fall.
  - Dodge (base): the roll.
- **Idle:** after 8 to 12 s standing out of a fight, one of IdleStretch, IdleYawn, IdleScratchHead, IdleKickDirt, IdleShiftWeight or LookAround plays, never the same twice in a row.
- **Villagers:**
  - Wave (overlay) when a villager is within 6 m in front of him. There's a 40% chance, once a minute per villager, at most every 15 s. Not in a fight, and not with the sword out or charging.
  - Talk and FaceTalk in a dialogue.
  - Nod or HeadShake (overlay) on the shop's Buy or Leave.
- **Chests:** ChestOpenSmall, ChestOpenSmallSide, ChestOpenBig, ChestOpenBigSide and ChestOpenBigBack (base). The pick is by the side he stands on relative to the chest's lock (+X). It falls back Back → Side → front.
- **Other moments:**
  - DoorLocked (base): rattling a locked door at night.
  - PickUp (overlay, masked clips only): gold, hearts, potions and stuck arrows.
  - Fanfare1–4 (base, held): when the Snapper falls.
  - Cheer (base): on level up.
- **Falling asleep:** after `cm.Sleep.After` seconds (default 30) of standing idle with no input, out of a fight (no enemy within 12 m), not in a dialogue, FallAsleep (base) plays and then Sleeping loops. Idle fidgets still play before that. Any input wakes him. Only Sleeping is needed; FallAsleep is skipped if it's missing. The puppy lies down for a nap beside him. Events: `Zzz` floats a little voxel "z" up from his face, `BubbleStart` grows a nose bubble that lasts until the clip's next `BubblePop`, which pops it.
- **Petting the puppy:** with PetaDog (base), "Pet" kneels him facing the puppy, about 45 cm away (the clip's reach), and the puppy sits and stays for the clip's length. `Heart` events float a small voxel heart from the puppy's head. `StandUp` gives the puppy's HappyHop. Without the clip, petting is the quick reach it always was.

**Puppy** (on its reaction layer, one at a time, each with a cooldown; never while it waits outside the Snapper's clearing)

- **Celebrations:** HappyHop when a chest opens or on level up. Celebrate when the Snapper falls.
- **Near the hero:** PlayBow when he idles nearby or waves. HeadTilt when he talks or rattles a locked door. WatchArrow when he shoots. Sniff near a closed chest or an item.
- **Long idle:** TailChase, Stretch or Yawn. Yawn or Stretch also play before it lies down.
- **Fights:** BarkAlert when a fight starts. Growl at an enemy within 5 m, turning to face it.
- **The hero hurt:** Cower when he takes a big hit, Whimper when he is low on HP or down.

Stand-in clips for testing: `python Tools/anim/make_trigger_test_clips.py <dir>`, then point `cm.Anim.ExchangeDir` at `<dir>`. `CMTest071 8` (Tidewell) checks every hook with and without clips.

## How the game plays the Studio clips (v0.8.0 polish)

- **Full turns:** angle channels blend the short way between clips and layers. A clip that ends at −360 (Dodge, DodgeBack, Fanfare2, the puppy's Celebrate) doesn't unwind when it fades out. Inside one clip, 0 → 360 plays as authored.
- **Root motion:** a base clip played at a moment (chests, Slip, SlipGetUp, the fanfares) moves him by its `_root` x, y and yaw.
  - The movement is turned to the way he faces and scaled with him (0.85).
  - It's committed to the actor: walls stop it, and a step with no floor under it is skipped.
  - The yaw is committed to his facing, so he doesn't pop back when the clip ends.
  - The roll (Dodge) is the exception: the game's dash moves him 350 cm, and the clip's root x is fitted to that. He ends exactly where the dash puts him.
- **Torso and leg translations** (Dodge, DodgeBack) play as authored on top of the root.
- **Upper-body clips:** an act clip with no mask (Hurt, Potion, Cast) plays on the upper body only while he moves faster than 30 cm/s. Standing still, it plays on the whole body.
- **Chests:** he's turned to the clip's start pose first. Side clips start with the chest on his left; Back and front clips start facing it.
  - `LidOpen` (an event in every chest clip) opens the lid and gives the loot. If no LidOpen arrives within 0.6 s after where the clip has it, the chest opens anyway and logs `no LidOpen from the clip`.
  - `ChestSpin` (ChestOpenBigBack) turns the chest 180° over 0.45 s.
  - A big chest's clip can't be cancelled by moving.
- **Slip and SlipGetUp:** see the next section.

## Tilting the whole body (_root pitch and roll)

A clip may lay the hero down or tip him over with `_root` pitch or roll (Sleeping and WakeUp at 84,
Slip, KnockDown, Death, the rolls). The game starts the body upright every frame and the clip tilts
it from there, so when the clip fades out he always comes back upright; no clip has to key a
"back to 0" at its end. Angles past 90 degrees (Sleeping's arms at 188) are fine: the game never
reads a part's angle back to ease from it.

A nap only starts where he has room to lie down: level ground about 2 m by 1 m behind him with
nothing standing in it. Any button wakes him (WakeUp plays if it exists); a move held past the
first 0.9 s of WakeUp cuts straight to walking.

## Slippery patches (v0.8.0)

`UCMSlipperyComponent` (World/CMSlippery.h) is a round patch: Radius 40, HalfHeight 30, SlipChance 0.25, Cooldown 6 s. Add it to anything that should be slippery.

- **Slime residue** has one sized to the puddle. It stops being slippery when the puddle is mostly faded.
- **Rules:** when he steps into a patch, he has SlipChance to slip. He must be on the ground, at walk speed or faster (≥ 150 cm/s), and past the cooldown. Never while dodging, airborne, in a dialogue or a cutscene, swinging, or already acting.
- **What happens:** Slip plays, he holds seated for 0.6 s (any input skips the hold), then SlipGetUp plays. Neither can be cancelled by moving. The root motion is committed (walls and ledges stop it). No damage; enemies can still hit him. The puppy tilts its head and never slips.
- **Only if both Slip and SlipGetUp exist.** Otherwise the log says `Slip absent`.
- **Dev:** `CMSlip` slips him now. `cm.Slip.Always 1` makes every patch slip. `CMSpawn Residue` puts a 30 s puddle in front of him.

## Tests and previews

- `CMTest071 9` (Tidewell) checks every hook with the Studio's clips in the exchange folder: no unwind after the roll, the roll ending on him, a slip on a puddle, and a side chest.
- `CMTest071 10` (Tidewell) is a play pass. It plays every hooked moment once and saves screenshots to `Saved/Screenshots/T10`.
- `CMAnimSheetAll [Filter]` renders a contact sheet of every Hero clip into `Saved/AnimPreview/Sheets` (not the Studio's `_preview` folder).
- `CMAnimTest` covers the evaluator, including the full-turn blends.
