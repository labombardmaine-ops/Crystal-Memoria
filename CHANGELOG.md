# Changelog

All notable changes to Crystal Memoria are documented here.
The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses
[Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

Polish for 0.8.0 (Matt's list).

### Added
- **Felix, a second pet (Matt):** the big dog from the Model Lab joins the puppy. Pick who comes
  along with the two arrows in the bottom-right corner of the character window: the pet beside Hiro
  walks off to its left and round to the back, and the next one walks forward. Each pet keeps its own
  level and needs (saved), the one in the world becomes the new pet where it stands, and D-pad down
  calls whichever pet is with you. Felix plays the puppy's moves (same bones), barks lower and gets
  the quick pet instead of being picked up (`cm.Pet.FelixScale` sets his size). The call button on the HUD shows his head while he is along.
- **Character window stage (Matt):** a full stone floor instead of the round pedestal; Hiro stands on
  the left turned toward the camera and his pet, the active pet beside him, the others sitting in the
  shade at the back (`cm.Menu.PetShade`). Everyone plays their idle. Pages flip with Z / C, LT / RT or
  the page dots.
- **Map zoom:** the Map tab has four levels, the area around you, your region, half the world and
  the whole world (W / S, the mouse wheel, + / -, or LT / RT). It eases between them and follows you.
- **Area intros:** the first time you walk into a region the bars slide in, the camera lifts up and
  off to one side, then pans slowly over the area while its name writes itself in large letters, one
  by one; as they fade the camera zips back and play carries on. Any button hurries it
  (`cm.Cine.AreaIntro 0` turns it off).
- **Sleep camera:** a few seconds after the hero dozes off the bars come in and the camera circles
  him slowly until he wakes (`cm.Cine.SleepAfter`, 0 = off).
- **The puppy goes for a swim:** back by a dock or a pond after a while away (`cm.Pup.SwimAfter`,
  150 s), it runs to the edge, leaps in, paddles about, climbs out and shakes off.
- **Fish in the rivers** (small schools along open water, as well as the ponds) and **fish leaping**
  out of the pools under the waterfalls now and then.
- **Brush-by plants:** blade tufts, ferns, reeds, cattails and flowers lean away as the hero, the
  puppy or a creature passes and stir in a light breeze (new material `M_VoxelSway`, made by
  `cm_setup.py`).

### Changed
- **Equipment tab slots (Matt):** the three worn-gear cards at the top are gone; in their place a
  strip of four bag-size slots, each labelled: Memoria (a glass box turned like a diamond, with a double-thick gold outline; nothing else on
  the tab is gold),
  Charm, Ring and Ring. They stay empty until accessories exist. Each sword, armor and shield box
  shows its bonus (+2) in the bottom-right corner (the gold E for worn gear is gone: an equipped box, worn gear or a tool or item on a
  button, has a slightly darker fill and a slow breathing cyan glow instead; and a box's
  button badge is drawn at the menu's normal button-prompt size), and the description panel shows the full bonus
  beside the item's name. The EQUIPMENT / ITEMS heading is bold with a line running on from it like
  TOOLS, and TOOLS / KEY ITEMS are bold too. The "Press ... to equip" note moves into the description box, in place of "Equipped" ("Now press ..." still
  shows while you pick a button).
- **The East Gate and the way to Brackenfold Meadow:** no more tunnel. The East Gate is a guarded
  stone gate with a tower each side, walls along the road and two guards; the road then crosses a
  small grassy hill between thick tree lines, with lower rock behind them.
- **Tiny flowers:** meadow flowers are small daisies, cups and bud clusters on thin stems, finer than
  a voxel, instead of single coloured blocks.
- **Lily pads** gather in loose clumps of 3 or 4 (with the odd loner), more in some stretches of
  water than others, and now and then a little frog sits on one.
- **Dirt paths** have meandering edges that grass grows over and spills past, soft worn patches and
  stones in clusters. **Dirt slopes** ease in and out, and the grass beside a slope or a dirt stair
  rises to meet it in a soft bank.
- **Signpost lanterns** sit on top of the post, above the sign.
- **Auto lock-on reaches further:** about 18 m instead of 13 (`cm.Lock.Range`), so it picks enemies
  up earlier; how it chooses is unchanged.
- **Pet the puppy = pick it up and snuggle:** the Pet action now has him kneel, scoop the puppy up
  to his chest, snuggle it (it rubs its head on him and licks, hearts float up) and set it down,
  where it gives a little hop. New PetaDog and puppy PickedUp clips; the puppy rides his hands.
- **Controls page pictures:** Options > Controls now shows a proper controller illustration (Xbox- or
  PlayStation-style, following the Button prompts option) with every button labelled, from
  Content/UI/Controllers (Pixabay drawings, no maker logos; credits in that folder). On keyboard and
  mouse it opens on the full key list instead. The old drawn pad stays as a fallback.
- **No more sky-blue slivers in the ground:** hairline cracks in the voxel ground (where the mesher's
  faces meet, more common now with the new path edges and berms) showed the pale sky under the world,
  which looked like water. A ground-coloured skin now sits one voxel under every land tile, so a
  crack shows earth (`cm.World.Underlay`, 0 = off).
- **Ground Ring Lock:** the lock-on marker is now a gold ring on the ground round the target's feet.
  It lands wide and snaps tight when the lock changes (with a brief chevron over the head), then
  slowly turns and breathes. Replaces the corner brackets.
- **Stagger gauge:** big enemies (Tuskboar, Crystal Snapper) fill a stagger gauge as you hit them,
  faster with charged waves and heavy blows. Full, they reel helplessly for 2-3 s and the gauge resets;
  it drains if you back off. An arc over their heads shows it, faint when empty and solid as it fills.
- **HUD drop shadow** much stronger (`cm.HUD.ShadowOpacity` 0.8, offset 3.5 px, three passes).
- **The hero's stance** is narrower again: legs turned about 5 degrees further in at the hip in Idle,
  Walk, Run and the 43 other moves that share the standing stance (feet kept flat, no sliding).

### Fixed
- Play in the editor no longer crashes on the hero's nocked arrow (its name clashed with an
  editor-only part).
- The editor starts with full ray tracing (`r.SkinCache.CompileShaders` is on).

## [0.7.9] - 2026-12-15

The open world: Tidewell and Brackenfold Meadow with no loading between them.

### Added
- **The open world.** Tidewell and Brackenfold Meadow are one seamless world: no loading wipe at the
  East Gate. Each region keeps its own map file and looks as it did; `Content/MapData/World.txt`
  places them on one grid and its new `[carve]` section opens the ways between them (the East Gate
  tunnel now runs through the rock to the Meadow's tunnel, with a short path between).
- Terrain is built around the hero as he walks (`cm.Stream.Radius`, 4 chunks of 16 m by default),
  on worker threads, and put into the world within a per-frame budget (`cm.Stream.BudgetMs`).
  The terrain build at start-up dropped from about 5.3 s to about 1.8 s. `cm.Stream.Log 1` logs totals.
- Walking into a region shows its name, crossfades its music and brings its defeated enemies back;
  resting at a Memory Crystal brings them back too.
- Characters far from the hero, where the ground is not built, are held still until he comes near.
- `cm.OpenWorld 0` goes back to one area per level, for comparisons. `CMWalkWorld` test walk.

### Changed
- Saves keep a world position. Saves from before the open world load beside the nearest Memory
  Crystal of their region.

## [0.7.8] - 2026-12-15

The puppy wheel, the Behemoth Crystal Snapper and a full options pass. Still to come on the way to
**0.8.0**: the open world (no more loading between town and meadow), the final town layout, Matt's
refined Snapper, more refinement of the hero's and the puppy's moves, cutscenes and the story.

### Added
- **Run (L3 / R):** a toggle, 1.45x the full-stick pace (`cm.Run.Speed`). Off again on a second
  press, when the stick rests for a moment, when he is hit, in a scene, dialogue, menu, shop or the
  boss card. Lock-on strafing and the shield keep the usual pace; a roll keeps running on. On both
  Controls pages.
- **Boss title cards** (Content/BossCards/BossCards.json, one entry per boss): *splash* (art with
  the creature, letterboxed whole over a dark veil, never stretched) or *overlay* (title-only art,
  its corner frames pinned to the screen corners). Fade-in, hold and exit times and the exit style
  (*fade*, *swipe* or *fold*) are data. Any key or button sends it off early and still reaches the
  game. The Behemoth uses Matt's beam art (keyed from his 5504x3008 upscale, shipped at 2752x1504):
  0.7 s in, 4.4 s hold, a 1 s swipe away to the lower right. It replaces the plain boss name.
- **HUD drop shadow:** the vials, counters, wheel, D-pad, minimap and clock get a soft dark shadow
  (`cm.HUD.ShadowOpacity` 0.4, 0 = off; `cm.HUD.ShadowOffset` 2 px at 1080p, scales with the HUD;
  `cm.HUD.ShadowBlur`).
- **Lock-on choice (Options):** *Off*, *Auto* (the default, as before) or *Hold L1 / Alt*: shots lock
  on only while the left bumper / L1, Left Alt or the second mouse thumb button is held, and the
  target marker shows only then. For arrows and fire. Older settings carry over (on is Auto, off is
  Off). Listed on the Controls screen.
- **Button prompts (Options): Xbox or PlayStation style.** Every prompt in the game switches at once:
  the four face shapes in the same pixel style, L1 / R1 / L2 / R2, Options and Share. The game can't
  tell which controller is plugged in (both come in the same way), so Xbox style stays the default.
- **Controller picture on the Controls screen**, in the chosen style, every button labelled with what
  it does; *Full list* shows the keyboard and mouse list as before.
- **Controller rumble (Options):** On / Off.
- **HUD display (Options): On, Off or Dynamic.** Off hides the vials, wheel, D-pad, counters, minimap
  and clock (prompts, messages, dialogue, shops and menus still show). Dynamic fades it all out after
  a few quiet seconds and brings it straight back on a change to HP, MP, ST, arrows, items or
  buttons, with an enemy near, the shield up, a charge or a lock-on.
- **The HUD stays on screen behind the menu** (not on the title screen), so you can see what is
  where. A newly put item **flies to its slot**: a quick zoom in from the box you picked it in, with
  after-images, a small overshoot, a flash ring and sparkles as it lands and a soft click; whatever
  was there drops out and fades. A swap flies both.
- **The puppy has a mouth.** Its snout's bottom row is now a Jaw that drops open (dark inside), with
  a Tongue that stays in unless a clip brings it out. The Studio's clips that use them (Panting,
  Yawn, BarkAlert, Eat, Growl and others) now open the mouth; clips without them look as before.
  After a long run (5 s or more) it stops and pants for a few seconds, then settles back to idle.
- **Houses open up only while you are inside.** Step through a door and the whole roof, the gable
  ends and the upper walls facing the camera fade away (about 0.3 s); they stay gone however the
  camera turns or zooms, and fade back when you walk out. Walking behind a house outside no longer
  lifts its roof. A New Game (or a load) inside a house starts already opened.
- **The camera keeps the hero in view.** When a cliff, rock wall, stone wall, building or the tunnel
  would come between the camera and the hero, the camera first tilts up over it (a more top-down
  look), and only pulls in closer if tilting is not enough; it eases back out when the way is clear.
  Grass, fences, posts, trees, villagers, enemies and the puppy never move it. Console:
  `cm.Camera.Collide 0` turns it off.
- **Waterfalls have a source now**, each to suit its spot:
  - Tidewell's north fall is a **cascade**: water wells out of a dark mouth in a set-back upper
    face, drops into a plunge pool on a ledge and spills over the ledge into the stream.
  - Tidewell's east fall is fed by a **small pond on the cliff top**, with reeds and a channel
    running to the lip.
  - The Meadow's river comes out of **three spring mouths** in the cliff, with wet dark stone,
    stone lips and moss around them.
  The falling-water look, mist and splash stay as they were; the cliffs still block as before.
- **Fire trail colours:** right behind the flame it burns white-yellow into orange and deep red, then
  breaks into sparse embers that darken and go out, with only a thin grey wisp of smoke at the end;
  the trail tapers and its blocks shrink as they age.
- **Items tab: three full lines of boxes for items and two for key items**, so there is room to grow.
- The options list scrolls (12 rows now), with little marks when there is more above or below.
- **The puppy wheel:** Interact by the puppy opens a ring of seven choices over the running game
  (mouse, keys or gamepad): Follow, Stay, Go Home, Feed, Give Bone, Pet and Play. Greyed choices
  say why ("No bones", "Not hungry", "Not now" in a fight), and the current order is marked.
  - **Stay** waits on the spot; **Go Home** trots to its own dog bed by the Hero's House (outside
    Tidewell it runs off home). Stay turns back into Follow after a map change or a load, so the
    puppy can never be lost; Go Home is kept in the save.
  - **Feed** (Puppy Food) and **Give Bone**: he holds the treat out (GiveTreat) and the puppy eats
    from its bowl, or first does a trick for the bone (never the same twice running), then chews it.
  - **Play** picks a game: fetch (he throws a ball, the puppy brings it back and drops it at his
    feet; Interact throws again, three times a game), a chase with zoomies, or a tail-chase show.
    The ball never lands in water, off a ledge or through a wall.
  - **Bones** (5 gold) and **Puppy Food** (3 gold) at the item shop, shown in the bag; old saves
    get 3 of each once, and meadow monsters sometimes drop a bone.
- **The puppy hides in fights:** it barks, then runs to cover behind a tree or rock away from the
  enemies (or waits 8-10 m behind him), peeks out, cowers or whimpers, and comes back once the
  fight is over.
- **Snuggling:** when he has been asleep 10 s the puppy comes over and curls up along his side,
  and gets up with him.
- **Two new options** (Options tab, both off at first, saved with your settings and in effect at
  once): **Controller in background** lets a gamepad keep playing the game while another window is
  in front (keyboard and mouse still only work when the game is in front), and **Sound in
  background** keeps the music and sounds playing behind other windows. The game keeps running at
  full speed behind other windows either way.
- **Falling asleep:** standing idle for about 30 s out of a fight, the hero dozes off and sleeps,
  with floating z's and a nose bubble, and the puppy naps beside him. Any key wakes him with a
  proper getting-up move (WakeUp). He only lies down where there is room: level ground about
  2 m by 1 m behind him with nothing in it (no wall, step, water, fence or villager).
- **Petting with a kneel:** with the new PetaDog move, petting the puppy kneels him beside it, with
  little hearts, and the puppy hops for joy afterwards.

### Changed
- The Snapper takes the Model Lab's corrected body parts (whole legs, the neck stalk, the tail root
  stopping at the shell, only real crystals in ShellCrystals): 434,090 voxels, body built in ~220 ms.
- **The Behemoth Crystal Snapper** replaces the old Snapper's body: Matt's new model with finer
  voxels, knees that bend as each leg lifts, claws that curl, a five-piece tail the sway runs down,
  a four-piece neck, a jaw and a tongue. Same size, same moves, timings, damage and hitboxes; it
  builds in about a quarter of a second when the Meadow loads. Its sounds and the boss music now load with the
  Meadow rather than on first play.
- **The Snapper's joints no longer split open:** each bending part of the Behemoth (hips, knees, feet,
  tail, neck and head) carries a plug of its parent's body around its pivot, so a lifted leg or a
  raised neck shows solid body at the bend instead of an open cut (the Model Lab's close_joints).
  The plugs are sized to how far each joint really turns and slides in a fight (each step lifts a
  leg into the shell, the bite pushes the head out), measured in the game; the back hips' widest crack
  went from 10.7 to 6.2 voxels and the head's from 7.2 to 5; the widest left (9, the front hips when
  it rears up) is under the shell. Tools/model_workshop/joint_gaps.mjs
  measures it and fails if a new model makes any joint worse. The Snapper builds in about 0.25 s.
- **The hero's bangs sway:** his front fringe is three locks on bones of their own (BangL, BangC, BangR,
  from the Animation Studio's HeroBangs rig), swaying gently all the time under every other clip
  (BangsSway); a clip that keys the bangs takes them over.
- **You can always see the hero behind the Snapper:** while it hides him, his silhouette is drawn
  over it as a gold figure with a bright rim, and the Snapper itself stays fully solid. Works
  whatever the "Show hero behind objects" option is set to (`cm.SeeThrough.Outline`; `cm.SeeThrough`
  can also thin the covering parts, off by default).
- **The Animation Studio's clips are packed into the game again** (114: 77 hero, 37 puppy, 27 of
  them new since 0.7.7), so a Shipping build plays the new puppy tricks, games and naps, and the
  hero's sleeping, petting, treat, ball and whistle moves.
- A clip file whose name inside differs from its file name now warns in the log (the file name
  has always been the one that counts).

- **Fire magic reworked**: a clump of flame tongues streaming back from a hot heart, with a long
  flame trail and embers behind it, instead of an orange ball. Without a target it flies on until
  it hits something (an enemy, a wall, a tree, rising ground or the edge of the area; it fizzles
  out after 9 s at most) instead of bursting at 10 m. It bursts in a ring of flame.
- **Leafy trees rustle**: the round broadleaf trees' crowns are now their own meshes. They shiver
  in the wind (more in the gusts), drop a leaf now and then, and shake a few leaves loose when the
  hero, the puppy or an enemy pushes past (`cm.Tree.Crowns 0` builds them the old way).
- **Grass blade tufts**: little patches of 3 or 4 single blades, short ones a bit taller than the
  one-block tufts and tall ones a bit taller than the tall grass, along the edges of tall grass,
  trees, rocks, fences and paths, and now and then in the open (`cm.Grass.Tufts 0` turns them off).
- **Town Layout Editor hook** (development and test builds only): the game reads
  `<Region>.cmlayout.json` (format cm-layout v1) from `cm.Layout.ExchangeDir` (default
  `F:/Crystal Memoria Claude/layout`) when a map loads and applies it before anything is built:
  objects moved, turned or deleted (a building's footprint is lifted out, the ground round it filled
  in, and it is set down level at its new place, with the people inside), and the editor's
  suggestion boxes drawn as translucent coloured boxes with their labels (`cm.Layout.ShowSuggestions
  0` hides them). `CMLayoutReload` re-reads the file and rebuilds the area where you stand,
  `CMLayoutInfo` lists what was applied. The town map in the pause menu shows the layout too.

### Fixed
- The crown hair wobbled like jelly (a 3.2 Hz spring with 0.3 damping, up to 18 degrees, one step a
  frame). Now 4 Hz, damping 0.85, up to 7 degrees, in 1/240 s steps (`cm.Hair.*`); it settles in
  0.25-0.3 s after a dead stop.
- The puppy sits about 1.6 m away, but Interact only reached 1.35 m: the wheel could not be opened
  from where it sat. Reach 2.1 m.
- He no longer dozes off while the puppy plays a game, does a trick or eats.
- The menu followed the mouse pointer even when another window was in front, so a mouse moving
  over other windows (with *Controller in background* on) could move the menu's highlight. It now
  follows the mouse only while the game is the window in front.
- The last three compiler warnings in the build log are gone.
- Packaged builds logged yellow "SkipPackage" warnings about missing sound files (SFX_Block_3,
  SFX_AmbWater_1, SFX_UIMove_1 and others). No sound was missing: the sound loader asked for one
  numbered variant past the last one, and for "_1" of sounds that come as a single file. It now only
  loads sounds that exist, and names any sound the game asks for that was never made.
- After waking up he could stay lying flat (or tipped back) while walking and fighting: a clip that
  tilts his whole body (Sleeping, Slip, KnockDown, the rolls) left its last angle behind once it
  ended. The body now starts upright every frame and the clips tilt it from there.
- His right arm shook and looked half see-through while he slept (an angle past 90 degrees read
  back the other way round each frame).
- Any button while he sleeps (attack, roll, a tool, Interact, a hit) now wakes him instead of
  acting from the floor.
- In the meadow the puppy's reactions (barks, growls, cowering) were all off while the Snapper
  was alive; now only at its clearing.

## [0.7.7] - 2026-12-14

The new Tidewell, a bow, a puppy, and the hero's first full set of animations. A snapshot on the
way to 0.8.0.

### Added
- **A face for the hero:** eyes, brows, lids and mouths over his carved face, with an automatic
  blink, and expressions that come with his moves (a grimace when hurt, a grin at a fanfare, talking
  in a dialogue).
- **A full set of hero animations** made in the Animation Studio, each played at its own moment:
  hurt, drinking a potion, casting, falling, the dodge roll, six idle fidgets when he stands still,
  waving at villagers, talking, nodding or shaking his head in shops, rattling a locked door,
  picking things up, four victory fanfares when the Snapper falls, and a cheer on level up.
- **Opening chests:** a different animation for small and big chests and for opening from the
  front, the side or behind. The lid opens and the loot comes at the right moment of the
  animation, and the big chest spins round when opened from behind.
- **Slipping on slime:** the watery puddles slimes leave behind are slippery. Walking or running
  through one, he has a 1-in-4 chance to slip and land on his bottom, then gets back up (no
  damage, at most once every 6 seconds).
- **Puppy reactions:** it hops when a chest opens or you level up, celebrates when the Snapper
  falls, barks and growls in fights, cowers or whimpers when you're hurt, tilts its head when you
  talk, sniffs at chests and items, and chases its tail, stretches or yawns when idle.
- **A brand-new Tidewell, four times the size,** laid out from the new town map: a winding stream
  with two waterfalls off the cliffs, Observatory Ridge with the Town Sage's house, the North
  Watchtower, a stable with horses, market stalls, a harbor with a crane, boat slips and a
  multi-masted cargo ship, yards with gardens and fences, and houses with varied roofs.
- **Room to breathe:** shop keepers have space behind their counters, and the inn, the tavern
  and trading company, and the Hero's House have interiors. A new game starts at home.
- **The East Gate is the tunnel to Brackenfold Meadow;** a side gate leads to the Eastern Meadow
  Trail, with a signpost and lamps.
- **New townsfolk:** Pell the stablehand, Dockmaster Ondine and Corwick the Trader. The
  innkeeper now works behind the bar.
- **A puppy companion.** A little corgi follows you everywhere, keeps out of fights, sits when
  you stop and after a minute scratches or curls up to sleep. It yips now and then, and you can
  pet it.
- **A real bow.** The hero draws a curved wooden bow, about half his height, from his left hand
  and stands side-on like an archer; the string pulls back with the arrow nocked, and the arrow
  leaves the bow instead of his chest.
- **Wooden arrows** with a metal tip and fletching, in place of the white ones. They stay where
  they land for 15 to 30 seconds (three times as long), and you can walk over one to pick it up.
- **A quiver:** you start with 20 arrows and carry up to 30; the item shop sells bundles of 10
  for 10 gold, and arrows you pick up go back in the quiver.
- **Projectile auto lock-on:** arrows and fire magic aim at the closest target, which gets a gold
  reticle. Turn it off with Options > Projectile auto lock-on.
- **Real waterfalls:** falling water that you can see the rock wall through, with foam where it
  lands. Tidewell's falls are separate falls now instead of one wide sheet.
- **Hero Animation Stage** (development test build only, `Hero Animation Stage.bat`): the hero on
  a plain floor with keys to play, pause, step and slow down every clip. Clips sent from the
  Animation Studio show up within a second, with a contact sheet of each.

### Changed
- **The hero is smaller:** 85% of his old size, about as tall as the villagers.
- **The hero's body is solid:** every part is a closed piece with ball joints, so nothing comes
  apart or shows through as he moves. His moves now come from clips that can be refined in the
  Animation Studio (idle, walk, run, charge-up and charge hold so far).
- **Moves that turn or travel** (the roll, the chest openings, slipping) move and turn him in the
  world, stopped by walls and ledges, so he ends exactly where the move takes him.

### Removed
- **The little enemies hiding in the tall grass** are gone.

### Fixed
- **Old saves** made in the old Tidewell load beside the Memory Crystal in the new town.
- A rare crash when a forge's delayed clang sound played after the forge was gone.
- **No more shimmering in the tunnel to town.** The lamp lights there flickered and made the
  walls, ground and shadows pulse; the lights are steady now (the flames still flicker).

## [0.7.5] - 2026-12-14

A new hero, new moves, and R2 is now the dodge.

### Added
- **The new hero** from the Model Workshop (Hero Test 3): a 3 cm voxel model, rigged on a new
  skeleton with wrists and ankles, and smooth skin at the neck, shoulders, elbows, wrists, hips,
  knees and ankles. His hair and tunic hem sway with springs. The Leather Armor shows as a laced
  vest over the tunic. Built by `Tools/gen_hero3_skel.py` from `Tools/hero/HeroTest3.cmmodel.json`.
- **New moves:** a forward **roll** when you dodge (you roll the way you move); a **fall** when
  you're beaten, instead of shrinking away; **bow** draw, two-handed **spell cast**, drinking a
  **potion** or herb, reaching out to **open, read or look**, and a **flinch** away from each hit.
  Sword cuts step into a lunge, the wrist snaps through the cut, and the feet stay flat through
  each stride.
- **Leather Armor has its own icon**, a laced vest; the tunic icon matches the new tunic.

### Changed
- **R2 / RT dodges** (Shift on the keyboard). It used to swing the sword, which Y / J / left
  mouse still do. **RB no longer dodges**: in play it does nothing now, and in the menu it still
  switches tabs. The Controls page and the README show the new buttons. The dodge still costs
  stamina.
- **The pause menu has tabs**: Equipment, Items, Map, Files and Options. The Items tab holds your
  usable items and ten Key Item boxes; Equipment lists tools on their own line.
- **Sword, scabbard and shield redesign** at 3 cm detail: dagger, short sword and crystal blade;
  the iron-rimmed wooden shield, the steel heater with a crystal emblem and the driftwood buckler.
  The sheathed sword crosses the back with the hilt over the left shoulder. All of it, and the
  lantern, now sits on the new hero; a raised kite shield stands upright instead of lying across
  the chest.
- **The Crystal Snapper's legs** no longer come apart from its shell: they are solid, tucked under
  the shell, and the feet tip as it walks.
- **Lilytoads are harmless pond animals now**, not enemies. They hop about the Meadow's ponds and
  river banks, puff their throats and croak, and flick their tongues at passing flies. Come too
  close and they hop away or plop into the water, then surface again a little later. Nothing can
  hurt them (no HP, XP, drops or lock-on), and you can **Look** at one for a croak. Old maps and
  saves need nothing: Lilytoad spawns simply become the animal.

## [0.7.1] - 2026-12-13

A polish pass from play-testing feedback.

### Added
- **A real forge** on the north wall of the weapon shop: a stone hearth with glowing coals that
  light up the shop, bellows, a quench barrel, tongs and hammer, and a chimney that puffs voxel
  smoke. It crackles and the hammer clinks while the shop is open, and it's banked low at night.
- **A raised cargo deck** on the big pier, two steps up, stacked with barrels, crates and sacks;
  some crates are open with fish, apples, cloth, ore, bottles and grain.
- **Option: "Show hero behind objects"** (Options menu, off by default) for the outline that shows
  your hero through walls and roofs.

### Changed
- **The sea swells.** The Tidewell sea rises and falls in slow, uneven swells that grow, tighten
  and steepen near the shore, wash up the beach, leave foam that lingers and fades, then draw
  back. Boats bob and rock on it and the fishing float rides it. This replaces the particle waves.
- **Higher mountains** close in the north, east and west edges of Tidewell, so you can't see past
  the edge of the world at the closest camera. The sea side stays open.
- **The town tunnels stay solid**: no more fading roof and walls; you walk through in the dark.
  The "MEADOW" / "TIDEWELL" boards are gone.
- **Crystal Shards are rare.** Only 10 crystal clusters, tucked away around the meadow (two of them
  need the boots), each giving 1 shard. They grow back when you come back to the meadow. The item
  shop only mentions the lantern deal once you've found its Lantern sold out; if you already
  carry 15 shards by then, the shopkeeper makes it on the spot.
- **Hidden secrets**: the guardian statue is tucked behind big trees and glows more softly, and
  the chest by the pond is hidden in bushes. The leaves turn see-through when you're close.
- **The big pier** is wider and the barrels no longer block the way.
- **Bag rows** hold 10 items each (weapons, armor, shields, tools and items). Moving right past
  the end of a row wraps back to its first box.
- **Indoor lamps** hang higher, and the shop lamps no longer hit the shopkeepers' heads.

### Fixed
- **Shimmering** around the town tunnels and the crystals: the tunnel is one mesh now (no
  overlapping faces with the cliffs), its stone, moss and vines use larger, calmer patterns, the
  crystal spikes are thicker, and the crystal glow pulses gently instead of flickering.

## [0.7.0] - 2026-12-13

A big look-and-feel update: rounder, more detailed characters, a living coast, stone tunnels at
the town gates, a proper arena for the Giant Crystal Snapper, and a lantern quest.

### Added
- **Stone tunnels at both town gates.** Rock walls, mine-style timber frames and a plank ceiling,
  vines over the mouth and a carved name board ("MEADOW" / "TIDEWELL"). Two hanging lanterns light
  up at night. The roof and the near wall fade when you're inside or behind them, the trip to the
  next area happens in the dark middle, footsteps echo, and enemies can't follow you in. The
  tunnels show on the minimap and the full map.
- **Lantern quest.** Ask at the item shop about a lantern and the shopkeeper will make you one for
  15 Crystal Shards, gathered from the small crystal clusters in the meadow. The lantern hangs on
  your belt, swings as you move, and lights itself at night and in the tunnels.
- **Blue Herb**, sold at the item shop: restores 40% of your MP.
- **Night music.** "Open Field Night 05" plays in the meadow from 7 PM until 5:30 AM.
- **Shore waves.** Slow, uneven swells roll in along the Tidewell coast and break in white foam.
- **A long L-shaped pier** with the fishing boy and his sister. The boy holds his rod out with a
  reel, the line sags out to a bobber far off, and he lights a lantern at night.
- **Indoor lamps.** Homes and shops have a hanging lamp that's lit in the evening, and the windows
  glow warm after dark.
- **The Snapper's arena** is bigger and has three boulders. A lunge, bite or shard line that hits a
  boulder smashes it, and smashing one leaves the Snapper dizzy for a moment. After its roar, a dead
  pine falls across the path behind you, and it splinters once the Snapper is beaten. The Snapper
  stays in its clearing, and if you fall the whole fight resets: rocks, tree and boss.
- **Your silhouette shows through** houses, cliffs and trees that hide you.
- **Spin attack swoosh:** a see-through ribbon follows the blade.

### Changed
- **Rounder, more detailed hero and villagers.** Both are now smooth skinned models with layered
  hair, clothing that sticks out, and hair and hems that sway. The hero has been matched to the
  reference art and leans, banks and twists as they move. 18 villager looks.
- **The ocean** is deeper and darker, shelves away from the beach and runs out to the horizon in
  haze. Lakes are deeper too.
- **Springier enemies.** They squash when they land or get hit, stretch on take-off, bounce with
  each step and lean into their moves.
- **Fireballs** now burn, with flames, a trail, smoke and a flickering light.
- **Roofs** are made of staggered shingles with open seams.
- **Evergreens** sway in the wind, and bend when you brush past.
- **Cliffs** slope and break up into ledges instead of standing as flat walls.
- **The Iron-Banded Shield is now the Steel Shield**, a polished steel kite shield.
- **The beach chest** is now hidden inside a home.
- **Defeated enemies** stay gone until you leave the area and come back.

## [0.6.1] - 2026-12-13

A patch for the fullscreen crash and the first round of feedback on 0.6.0, plus a much bigger
Giant Crystal Snapper.

### Fixed
- **Crash when switching to fullscreen from the title screen's Options.** The game applied the new
  window mode in the middle of drawing the menu, so going to exclusive fullscreen rebuilt the
  screen while the menu was still drawing into it. Window mode and resolution changes now wait
  until the frame is finished. Tested by switching modes and resolutions over and over from both
  the title and pause Options.
- **The fishing boy's rod shadow no longer blinks.** His rod arm is held steady, the rod is a little
  thicker and the fishing line casts no shadow. He now has a red-and-white bobber that rides the
  swell, spreads little ripples and dips under now and then when something nibbles.
- **The Jumping Boots are no longer put on a button for you.** They now have their own box in
  Equipment (Tools row) with an icon and description; equip them to any button and press that
  button again to take them off. With a keyboard, Space jumps whenever you own the boots. Saves
  where the boots were already on D-pad Right keep that button.
- **The weapon you equip is the one you wield.** Putting a sword on a button now makes it your
  equipped weapon everywhere (on the hero, in the Weapon panel and in the stats), and only one
  blade is equipped at a time.
- **Picture frames no longer hang over doorways.** Wall decor keeps clear of the door wall around
  the doorway, a house with a north door now keeps its entrance clear too, and each house checks
  at build time that you can walk from the door into the room (or up to a shop's counter).
- **Roofs only lift when you go inside.** Panning the camera around outside no longer makes house
  roofs disappear; a roof (and the walls on the camera's side) fades only while you are inside.

### Changed
- **Equipment menu:** the bag is now one labeled row each for Swords, Armor, Shields, Tools (bow,
  fire, boots) and Items (potions with their count), with empty box outlines for slots still to
  fill, a gold E on what you wear and button badges on what is on a button. Status is shown in two
  compact columns.
- **Charge pose:** while powering up a swing the hero bends his elbow and holds the sword back
  behind his head, knees bent, off hand forward, with a tremble that grows as the charge builds.
- **Closest zoom** keeps a slight top-down angle (about 22 degrees) instead of looking from straight
  behind. The three zoom levels now step evenly (about 55, 40 and 22 degrees).
- **The Giant Crystal Snapper:**
  - Its wake-up scene now has a huge new 3.5 second roar: a growling inhale, then a layered bellow
    with a shrieking top that climbs and falls into a rattling tail (original, synthesized). The
    camera shakes hard for the whole roar, gamepads rumble, dust and leaves blow outward, the hero
    is pushed back a step, and cartoon speed lines and shock rings burst out of its mouth. Its
    name appears at the roar's peak and the boss music starts as the roar ends.
  - It swings round to face the camera before it roars, and it has glowing red eyes, shut while it
    sleeps.
  - Its charge is a little slower and stompier: heavy steps that lift and plant each leg, the body
    rocking from side to side, a thud and a dust puff at every footfall.
  - At half health it gives a shorter roar. At a third of its health its crystals flash and turn red
    (with red lights and red shards and shockwaves) and it gains a new attack: it pulls its head
    into its shell, then shoots its neck out across the clearing and snaps its jaws. Dodge to the
    side or block; while the neck is out, hits do extra damage.

## [0.6.0] - 2026-12-13

Day and night, a proper boss encounter with the Jumping Boots as its prize, two secret places the
boots open up, new cliffs, a livelier Tidewell, reworked combat and buttons, stamina, and a choice
of what to raise at each level.

### Added
- **Day and night.** A full day takes 24 real minutes and the hour is saved. The sun and a voxel
  moon cross the sky: gold dawns, orange dusks, and blue moonlit nights with stars. Voxel clouds
  drift overhead (some cast moving shadows) and a ring of purple snow-capped mountains sits on the
  horizon. Lamps and signpost lanterns come on one by one at dusk. A small clock with a sun or moon
  sits above the minimap.
- **Shops and homes close at night.** Shops lock from 10 PM to 6 AM and homes from 9 PM. The doors
  swing shut, a "Closed" board hangs on them and the prompt tells you. A door never shuts with you
  inside. Most villagers go to bed; the guard, the innkeeper and one villager stay up.
- **Three zoom levels.** R3 / V cycles between normal, close (a low view out toward the horizon
  and sky) and zoomed out.
- **Snapper's Hollow.** The Crystal Snapper has moved to the far east of the Meadow, at the end of
  a long winding forest path. The music fades as you get closer. The path opens into a clearing
  where the Snapper sleeps in front of a large rocky cave, snoring.
  - Waking it (get close or hit it) plays an intro: letterbox bars, the camera circles the boss,
    it roars, dust bursts out, the boss music starts and a title card spells out
    "Giant Crystal Snapper". You can skip it with Interact or Attack, and after the first time it
    is short.
  - The killing blow slows time. Then two glowing rings close in on the clearing, a flash goes
    off, and a large purple-and-gold chest appears.
  - Opening it: the lid rattles, bursts open with beams of light, and the **Jumping Boots** rise
    out of it to a fanfare. Then the field music returns, with a tip on how to use the boots.
    Saves that beat the Snapper before 0.6.0 find the chest waiting in the clearing.
- **Jumping Boots and two secret places.** You need the boots to jump, and with them you can hop
  up one level of ground. Two hidden ledges in the Meadow are only reachable by jumping:
  - one holds a chest with 50 gold;
  - one holds a mossy guardian statue of a kneeling knight. Pray to it once for an extra
    attribute raise.
  - Both stay hidden on the minimap and world map until you find them, with "You found a secret
    place!" when you do.
- **Town life in Tidewell.** Cats, chickens and a dog wander about. Talk to them or pet them for a
  speech bubble (meow, cluck, arf) and, for pets, hearts. The dog follows you for a while, and the
  chickens go in at night. Flocks of gulls and sparrows flutter off when you come close and return
  later. Fish dart away when you walk by. White foam froths along the shore and at the foot of
  waterfalls. The docks have barrels, crates and cleats with mooring ropes. A fishing boy in a
  straw hat sits on the pier with his line; the float gets tugged under now and then.
- **Stamina.** A green ST vial next to HP and MP. Dodging, blocking, spinning and jumping use it,
  and it refills after a short rest.
- **Level-up choice.** Each level you choose what to raise: Attack, Defense, HP, MP or ST. The
  panel waits for a calm moment, so it never pops up in the middle of a fight or a cutscene.
- **Put anything on any button.** Sword, Bow, Fire, Potion and Jumping Boots can go on Y, X, B or
  any direction of the D-pad (Menu > Equipment). The HUD shows the three face buttons and a D-pad
  with what is on each. Controller buttons are drawn as shiny pixel-art buttons everywhere.
- **Combat.**
  - The charged attack is now a full 360-degree spin that grows wider with more charge.
  - Sword swings slash diagonally.
  - Blocking makes a thud and a ring of particles.
  - Wooden arrows stick into walls, trees, the ground and monsters for a few seconds before
    fading.
- **Gear shows on the hero.** Every sword, armor and shield has its own look.
- **Drowning grace.** In deep water you flounder for about 1.8 seconds, with bubbles coming
  faster and faster, before you go under. Get out in time and you gasp for air.
- **Boss music** and 20 more synthesized sounds: the roar, the time slow, the magic rings, the big
  chest, the fanfare, the statue's chime, animal sounds, wing flaps and more.

### Changed
- **New cliffs.** The Meadow's cliffs are now terraced canyon rock: red-brown layers with cream
  caps that jump out a little at each step, dark crevices and a diagonal grain. Tidewell's cliffs,
  the forest by Snapper's Hollow and some outcrops are mossy grey-brown boulders with cracks
  between them, and grass curling over the top edge with tufts. Collision is the same plain block
  as before.
- **The Memory Crystal shines.** It now reflects the sky and the town, has a bright rim at its
  edges, glows from inside and sparkles. The reflections dim at night. The guardian statue's gems
  use the same material.
- **Water mirrors the sky** (strongest when you look across it) and its glow dims at night.
- **Tidewell.** Lamps are no longer in front of shop doors, beds don't block side doors, you can
  no longer talk to people through walls, the plaza around the Memory Crystal is a larger ornate
  square, and wooden stairs with rails lead up to the elder's ledge.
- **The Meadow.** The stairs are now a smooth dirt ramp, the sign was moved off the big bridge, and
  the bridges arch up over the water.
- **The HUD vials** keep their liquid inside the glass, grow with your maximum, and have heart
  bubbles in HP.
- **Gamepad LB no longer jumps.** Jumping is a bindable ability with the boots (Space on the
  keyboard).

### Saves
- Saves now also keep stamina, the defense bonus, waiting raises, button bindings, the boots,
  world flags (secrets, statue, intro seen) and the time of day. Older saves keep their stats and
  get the default buttons.

## [0.5.0] - 2026-12-13

Music and sound, towns you can walk into, shops, a shield, slimes and spitting mushrooms, water
you can wade (and drown) in, a new A = Interact button with on-screen prompts, a Star Wars style
area wipe, and Check for Updates on the title screen.

### Added
- **Music.** Two tracks provided by Matt: "Town A 02" plays in Tidewell and on the title screen, and "Open
  Field 03" plays in Brackenfold Meadow. They loop smoothly (the last notes ring out over the
  restart), crossfade over 1.5 s when you change area, keep playing through menus and level loads,
  dip a little while the pause menu is open, and follow the Music volume slider.
- **Sound effects** for almost everything:
  - The hero: footsteps that change on grass, dirt, wood, stone and in water; sword swings (a
    lighter whoosh for the dagger); hits; the shield clang; charge pings and the slash wave;
    the bow; the fire spell; potions; jumping, landing and dodging; getting hurt; a heartbeat
    at low health; level up; and defeat.
  - Monsters: slime hops and splats, Capling spore puffs, the Reedskitter's skitter, the
    Tuskboar's snort, crash and dizzy tweets, the Lilytoad's croak and tongue, and the Crystal
    Snapper's roar, ground slam, shockwave and shattering defeat; a pop when any monster bursts.
  - The world: chests, gold, hearts, cutting grass, reading signs, buying in shops, the Memory
    Crystal, splashing and drowning, doors and roofs, the area wipe, rippling water near rivers
    and ponds, and crackling lamp posts.
  - Menus: move, confirm, back, open and close, error buzz, and a soft blip as dialogue types out.
  - Every sound is made from scratch by Tools/gen_sfx.py (no recordings or third-party samples),
    with a little random pitch and volume on each play so repeats don't sound robotic. They follow
    the Sound volume slider, and the music ducks for a moment under big hits.
- **A is the Interact button.** Gamepad A / keyboard E talks to people, opens shops and chests,
  touches Memory Crystals and reads signs. When you are next to something you can use, a small
  button pops up above it (a green A on a gamepad, an E key on the keyboard) with the action beside
  it: Read, Open, Talk, Buy or Touch, in the pixel font with a drop shadow. It fades out when you
  walk away. Things like switches, levers and push blocks can plug into the same system later.
- **Signposts** are now carved posts with a pointed arrow board, a little hanging lantern, vines
  and flowers. Reading one shows its directions in a speech bubble. There is a new one by the
  Tidewell gate.
- **Houses you can enter.** The roof and upper walls fade away in 0.3 s as you step through the
  door, showing a furnished room: beds, tables, a kitchen corner, rugs, plants, pictures and food.
- **Shops.** Tidewell has an item shop and a weapons and armor shop, each with a wooden sign
  hanging outside. Talk to the keeper to open a buy menu.
  - The weapon shop sells the Wooden Shield and the Short Sword.
- **Shield block.** Hold LT (L2), Left Ctrl or the mouse thumb button to raise your shield.
  Blocked hits do 1/3 damage with the Wooden Shield, and less with better shields.
- **Slimes** replace the crabs. They are see-through blue jelly with a little face; they hop,
  then charge and leap at you, and leave wet puddles that fade after a few seconds.
- **Caplings** (mushrooms) now have eyes and a mouth. They puff up and spit a cloud of spores that
  drifts at you, hurts a little and slows you for a moment.
- **Water you can wade in.** The edges of rivers, ponds and the sea are shallow: you slow down and
  splash. Deep water drowns you: you sink, lose some HP and are put back on the bank. Swimming
  will come later. Enemies stay out of deep water.
- **Water reflections**: the water now reflects the world around it (Lumen, with screen-space
  reflections as a fallback). It costs well under a millisecond on the test machine.
- **Tall grass** sways as you walk through it, and your sword cuts it down to stubs. Cut grass
  sometimes drops a heart or gold.
- **Area transition**: instead of a fade to black, the screen blurs and a diagonal wipe sweeps
  across, then sweeps away on the other side.
- **Lamp posts** with a flickering fire light in Tidewell.
- **Check for Updates** in the bottom-left corner of the title screen. It asks GitHub for the
  newest release and tells you if a newer version is out, with buttons to read the changes in the
  game or open the release page to update. It says when you are up to date, and when there is no
  internet. No sign-in or account is needed.
- **Controls** button in Options with the full keyboard, mouse and gamepad list.
- Grass, pebbles and dirt now blend at the edges of paths instead of a hard line.

### Changed
- You start with a dagger and no shield. The Crystal Sword is saved for later.
- Potions moved to D-pad up (keyboard Q). The HUD shows a bottle and how many you have above
  your level; the A slot on the action wheel is now Interact.
- Dialogue is shown in speech bubbles above whoever is talking, with drop-shadowed text.
- The on-screen keyboard and gamepad hints were removed; they live in Options > Controls.
- Fences are taller, and the bridge railings are taller and arch up in the middle.

### Fixed
- A mouse cursor resting over a menu button (for example Quit on the title screen) no longer
  takes the keyboard / gamepad focus when a menu opens. Hover only counts once the mouse moves.

## [0.4.0] - 2026-12-13

Water and a livelier world: clear stepped rivers and ponds with lily pads and a waterfall, the
Lilytoad, treasure chests, new trees and props, a taller hero with knees, elbows and a back
scabbard, the Crystal Snapper and Tuskboar, and Return to Title.

### Added
- Stylized voxel water. Rivers and ponds are a translucent, shimmering water surface over a
  stepped bed you can see through: pale sand at the banks, pebbles, then deep mossy stone in the
  middle. Ripples and sun glints are drawn in voxel-sized steps so they match the world, and the
  surface turns from pale aqua at the banks to deep blue in the middle, with foam at the edge.
  - Lily pads drift in calm water, some with pink flowers.
  - Reeds and cattails grow along the banks, with mossy stones at the water's edge.
  - A waterfall pours from the northern cliffs where the Meadow river begins.
  - I tried the Unreal Water plugin first. Its water drew as a flat, opaque beige or dark teal
    surface that clashed with the voxel look, so this release uses the voxel water instead.
- The Lilytoad, a plump pond toad on the Meadow's river banks (14 HP). It hops toward you, puffs
  its throat, then lashes out a long sticky tongue that hits from about 2.5 m away.
- Treasure chests: two in Brackenfold Meadow and one on the Tidewell beach. Press E / (A) to
  open one: the lid swings up in a burst of golden sparkles and you find gold and a potion.
  Opened chests stay open and are kept in save files.
- A livelier world:
  - Round broadleaf trees among the pines.
  - Bushes (some with red berries), ferns and crystal clusters at the foot of cliffs.
  - Vines hanging down the cliff faces.
  - Old stone ruins in the Meadow, and signposts by the paths.
- Return to Title in the pause menu's Options tab, with a confirm box; fades out and reloads the
  title screen with a fresh journey.

- Tools/voxelize_model.py turns a textured 3D model (GLB) into a voxel model in Content/Models,
  split into animated parts (head, jaw, legs, tail, crystals). The game builds characters from
  these files.

### Changed
- The hero has knees and elbows: knees bend and shins trail when running, tuck in jumps, bend on
  landing and into the dodge roll; elbows bend with the arm swing and straighten through a slash.
- The camera only orbits now; its tilt is fixed at the 3/4 angle (R3 / V zoom unchanged).
- Stronger tilt-shift depth of field. It was on, but at the normal play distance the blur only
  barely reached the screen edges, so it looked like it was not working.
- New hero look from Matt's concept sheet, taller and slimmer (about 3.3 heads tall instead of a chibi 2): chestnut hair with a full fringe, silver circlet with a
  red gem, violet eyes, rose tunic with lavender trim, leather bandolier and belt, purple
  trousers, brown boots, a steel sword
  with a crystal fuller and gold guard worn in a leather scabbard across the back (drawn the
  instant you attack, put away after a few idle seconds), and a round wooden shield with a violet face.
- The Giant Crystal Snapper's crystals cast real cyan light onto its shell, the ground and you.
  The light pulses slowly, flares as it rears up, flashes on the slam, dims while it recovers and
  goes out when the crystals shatter.
- The Giant Crystal Snapper replaces the Mossback as the Brackenfold Meadow mini-boss: a huge
  snapping turtle with a spiked, mossy shell and three clusters of glowing crystals. Its body is
  voxelized from Matt's 3D model.
  - It stomps toward you and snaps with a short bite up close.
  - Signature attack: it rears up as its crystals flare, lunges at where you stood, then slams the
    ground. The slam cracks the earth, sends out a shockwave ring (jump over it) and a line of
    crystal shards. Below half health it rears faster and adds a second shard line.
  - Its raised claws and shell deflect hits from the front while it rears and lunges, and hits
    from behind do half damage. After the slam it pants with steam rising from its shell and
    takes extra damage, most of all from charged slashes and fire.
  - It bursts into voxels and its crystals shatter into glowing shards when defeated.
  - Saves that beat the Mossback count it as defeated.
- The Tuskboar replaces the Thornhorn: a stocky reddish-brown boar with a spiky dark mane,
  pink snout and curved ivory tusks.
  - It paws the dirt and snorts steam, charges at where you stood, then rears and gores upward
    with its tusks. A hit tosses you up and back. It stands panting for a moment afterward.
  - If it charges into a tree, rock, cliff or house it crashes: splinters and falling leaves
    (stone chips on rock), a scuff mark on the trunk, then it sits dazed under circling stars and
    takes double damage, shakes it off and backs away before charging again.

## [0.3.0] - 2026-12-13

A new crystal HUD, bow and fire magic, jumping, a free camera, monsters that burst into voxels,
a title screen, 3 save files and a frosted-glass pause menu that blurs the game.

### Added
- A new HUD:
  - HP and MP are crystal vials of translucent red and green liquid. The liquid sloshes, bubbles
    and drains smoothly.
  - A gold counter, a 6-digit EXP total and your level sit beside the vials.
  - A diamond action wheel in the top right matches the gamepad face buttons. Slots gray out when
    unusable, show cooldowns and the potion count, and three charge pips light up by the sword
    while you charge.
  - A round voxel minimap in the bottom right is drawn from the area's tile map, one block per
    tile with cliffs shaded by height. It shows enemies as red blocks and villagers as white
    blocks, has a gold arrow for the hero, and turns with the camera.
- A bow: fast arrows with unlimited ammo. A Shoalcrab's shell blocks them from the front.
- A fire spell (8 MP): a fireball that explodes on the first enemy or wall it touches. It breaks
  a Shoalcrab's guard and burns the Mossback's moss for extra damage.
- Potions replace the heal spell:
  - Each restores half your HP. You carry up to 5 and start with 3.
  - Monsters sometimes drop one, and the Mossback always does.
  - Your potion count carries over between areas.
- Jump (Space / LB): hop onto 50 cm steps and over fences. You can swing the sword in the air.
- Camera control:
  - The right stick, Z / C, or a middle-mouse drag turns the camera around the hero. The stick
    also tilts it.
  - R3 / V toggles a slightly wider view.
  - Movement and dodges follow the camera, and roofs still cut away from any angle.
- Voxel death bursts:
  - Defeated monsters blast apart into their own voxels, flying away from you, bouncing and
    fading.
  - The Mossback goes out with slow motion, a camera shake and a radial explosion, and its
    crystal shatters into glowing shards.
- Voxel dust in the color of the ground:
  - Footsteps when running, a ring when landing, and a streak when dodging.
  - Hopping Caplings, lunging Reedskitters, scuttling Shoalcrabs and the rolling Mossback.
  - A trail behind a charging Thornhorn.
- A title screen with the game logo (glowing, with drifting crystal sparkles) and New Game,
  Continue, Load Game, Options and Quit over the blurred town. It is ready for a looping title
  video: `cm_setup.py` sets it up when `Content/Movies/title_loop.mp4` exists.
- 3 save files. Touch a Memory Crystal, choose Yes to "Save your journey?", then pick a file.
  Saving over a used file asks first. Each file shows the area, level, play time, gold and date.
  A file keeps your stats, gear, potions, gold, the crystal you saved at, the uncovered map and
  defeated bosses; loading puts you back at that crystal.
- A pause menu (Esc / Tab / Start) with 4 tabs, switched with Q / E or LB / RB. The game pauses
  and blurs behind it.
  - **Equipment:** a live 3D view of the hero turning on a crystal pedestal, the equipped weapon,
    armor and shield, your status (HP, MP, Attack, Defense, gold, potions) and a bag. Choose an
    item in the bag to equip it.
  - **Map:** the whole world, covered by drifting voxel clouds except Tidewell and Brackenfold
    Meadow. It marks Memory Crystals and where you are. The layout is in
    `Content/MapData/World.txt` so new areas can be added and uncovered later. M opens it directly.
  - **Files:** load any of the 3 files. Unsaved progress is lost, so it asks first.
  - **Options:** depth of field on or off, music and sound volume, window mode (fullscreen,
    windowed, borderless) and resolution. Changes apply right away and are remembered.
- Equipment: the Crystal Blade (+2 Attack), the Traveler's Tunic (+1 Defense) and the Driftwood
  Buckler (+1 Defense), with a voxel shield on the hero's arm. Defense now reduces damage taken.
- An original 5x8 pixel font for all menus and text boxes, made by `Tools/gen_pixel_font.py`.
- The exe has the Crystal Memoria icon, and the title screen shows the Crystal Memoria logo.

### Changed
- Controls match the action wheel:
  - Gamepad: Y sword (hold to charge), X bow, B fire, A potion (or Talk next to a villager),
    LB jump, RB dodge.
  - Keyboard: J / LMB sword, K / RMB bow, L fire, Q potion, Space jump, Shift dodge, E talk.
- The HP and MP vials no longer have inner lines: just the glass outline, the liquid and bubbles.
- Villager and crystal text boxes use the same glass style, with a name tab, letters that type
  out, a bobbing arrow when the page is done, and Yes / No choices.
- The interaction prompt and on-screen messages sit on small glass panels.
- Base Attack is 4; the Crystal Blade brings it back to 6, so damage is unchanged.
- The Mossback stays defeated after you save and load.

### Fixed
- Characters and monsters no longer stand about a meter inside the ground. Terrain and house
  collision is now built from boxes instead of the render mesh, whose faces pointed inward for
  physics. You now see full bodies, and monsters on the raised plateau are no longer hidden
  underground.
- Arrows and fireballs fly over low ground and water and stop at cliffs, trees, rocks and walls.

## [0.2.0] - 2026-12-12

Adds the village of Tidewell: talk to villagers, rest at the Memory Crystal, and set out
through the east gate to Brackenfold Meadow.

### Added
- Tidewell, the first town: a walled fishing village between the cliffs and the sea, with a
  tiled plaza, timber-framed houses with gabled roofs, fenced yards, docks and moored boats.
  The game now starts here.
- Villagers you can talk to (E / B): the Elder, the Gate Guard, the Shopkeeper, the Smith, the
  Innkeeper and four villagers, shown in a dialogue box at the bottom of the screen.
- The Memory Crystal in the plaza fully restores HP and MP and becomes your respawn point.
- Travel between Tidewell and Brackenfold Meadow through the gates. Level, XP, gold, HP and MP
  carry over between areas.
- Roof cutaway: when a building stands between the camera and the hero, or the hero walks just
  north of it, its roof and upper walls are hidden so the hero stays in view.
- New tile types for town maps: house, plaza, fence, dock and crystal.

### Changed
- The cliff walls south and west of the Meadow's west gate are lower, so the gate stays visible.
- Larger HUD, dialogue and prompt text, readable at 1080p.

### Controls
| Action | Keyboard / mouse | Gamepad |
| --- | --- | --- |
| Talk / next line | E | B (right face) |

## [0.1.0] - 2026-12-12

First playable prototype.

### Added
- Voxel world built from plain-text tile maps: greedy-meshed terrain chunks with rivers, bridges,
  tall grass, flowers, stepped sandstone cliffs, pine trees and boulders, plus a cliff margin
  beyond the map edges.
- The hero: a chunky voxel swordsman with 8-way movement, a dodge roll with invulnerability frames,
  sword swings, a three-stage Memory Charge that releases a slash wave, and the Mending Light
  heal spell (12 MP).
- Brackenfold Meadow, the first combat area, with four enemy types (Capling, Reedskitter,
  Shoalcrab, Thornhorn) and the Mossback mini-boss by the north-east cave.
- RPG progression: XP and levels (more HP, attack, MP and charge speed per level), gold and
  heart pickups, MP regeneration.
- HUD: HP bar with damage trail, MP bar, Memory Charge crystals, level, XP and gold, area titles
  and messages.
- Fixed 3/4 top-down camera with mouse-wheel zoom.

### Controls
| Action | Keyboard / mouse | Gamepad |
| --- | --- | --- |
| Move | WASD / arrows | Left stick |
| Attack (hold to charge) | J / Space / Left mouse | X (left face) / RT |
| Dodge | K / Shift / Right mouse | A (bottom face) |
| Heal spell (12 MP) | Q | Y (top face) |
| Zoom | Mouse wheel | |

[Unreleased]: https://github.com/labombardmaine-ops/Crystal-Memoria/compare/v0.7.9...HEAD
[0.7.9]: https://github.com/labombardmaine-ops/Crystal-Memoria/compare/v0.7.8...v0.7.9
[0.7.7]: https://github.com/labombardmaine-ops/Crystal-Memoria/compare/v0.7.5...v0.7.7
[0.7.5]: https://github.com/labombardmaine-ops/Crystal-Memoria/compare/v0.7.1...v0.7.5
[0.7.1]: https://github.com/labombardmaine-ops/Crystal-Memoria/compare/v0.7.0...v0.7.1
[0.7.0]: https://github.com/labombardmaine-ops/Crystal-Memoria/compare/v0.6.1...v0.7.0
[0.6.1]: https://github.com/labombardmaine-ops/Crystal-Memoria/compare/v0.6.0...v0.6.1
[0.6.0]: https://github.com/labombardmaine-ops/Crystal-Memoria/compare/v0.5.0...v0.6.0
[0.5.0]: https://github.com/labombardmaine-ops/Crystal-Memoria/compare/v0.4.0...v0.5.0
[0.4.0]: https://github.com/labombardmaine-ops/Crystal-Memoria/compare/v0.3.0...v0.4.0
[0.3.0]: https://github.com/labombardmaine-ops/Crystal-Memoria/compare/v0.2.0...v0.3.0
[0.2.0]: https://github.com/labombardmaine-ops/Crystal-Memoria/compare/v0.1.0...v0.2.0
[0.1.0]: https://github.com/labombardmaine-ops/Crystal-Memoria/releases/tag/v0.1.0
