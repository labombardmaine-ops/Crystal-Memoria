# Tidewell v2: plan (phase 1 of the town rebuild)

Matt wants Tidewell about four times its v0.7 area: the shopkeepers felt cramped and so did the town.
Phase 1 is the tile layout and an overhead draft. No C++ has changed yet.

- **Main layout reference:** `screenshots/v0.8.0 OverHaul/Maps/Tidewell.jpg`. It is 100 x 100 tiles at
  10.24 px per tile, with north up. The layout matches it one to one.
- **Secondary context:** `Demo Map.jpg`, the town plus the Field.
- **Generator:** `Tools/gen_tidewell_v2.py` writes `Content/MapData/Tidewell.txt`. The map is now
  100 x 100 tiles; v0.7 was 48 x 52.
  - The v0.7 generator `Tools/gen_tidewell.py` is kept.
  - The v0.7 map is copied to `Content/MapData/Tidewell_v07.txt`.
- **Overhead renderer:** `Tools/render_tidewell_v2.py` draws any map file with its labels and can put a
  reference picture beside it.
- **Draft picture:** `Docs/Images/v0.8.0/tidewell_v2_layout_draft.jpg`. The same file is also at
  `F:\Crystal Memoria Claude\screenshots\v0.8.0\tidewell_v2_layout_draft.jpg`.

![draft](Images/v0.8.0/tidewell_v2_layout_draft.jpg)

The generator checks its own output:
- Every spawn sits on a legal tile.
- The tunnel floor is intact.
- The CargoDeck's 4 x 5 tiles are all planks.
- A walk (BFS) from Start reaches every house door, every NPC, lamp and sign, both stairs, both closed
  north exits, the south-east beach and the end of the pier. With the current map it reaches 3918 tiles.

## 1. The layout at a glance (tile coords, x east, y south)

| Place | Tiles | Notes |
|---|---|---|
| Observatory Ridge, Town Sage's House | ridge top x 12-37, y 0-12 at height 4 with a rock rim; manor footprint M x 23-35, y 2-10 | stairs (Z) x 27-29, y 13-16; locked scenery |
| North Watchtower | plateau x 52-75, y 0-13 at height 4; tower M x 66-70, y 3-7 | stairs x 60-62, y 14-17; locked scenery |
| Stream | waterfall at (46-48, 0) -> Footbridge (B x 41-46, y 18-20) -> Arch Bridge (B x 36-37, y 22-24) -> west coast at about (9, 28) | all wadeable shallows |
| Paths (D) | junction about (33-38, 17-21); to the Sage stairs; north along the stream's west bank to (40, 0); east over the Footbridge to the NE junction (79, 22); north trail to (81, 0); Eastern Meadow Trail south to the beach about (80, 95) | |
| Pond | about (86, 20) | |
| East plateau (scenery) | x 84-99, y 23-30 | |
| Hero's bluff | x 15-34, y 34-42 at height 2 | stairs x 29-31, y 43-44 |
| Fence and wall | fence F along y 34 (x 39-73); wall Q at x 74, y 34-56 and 66-76; fence on south to y 90 | |
| East Gate | gatehouse towers M x 74-76, y 57-59 and 63-65; open arch on the road, y 60-62 | |
| Main road (P cobbles) | y 60-62, x 26-76 | |
| Other streets | N-S x 36-38, y 35-77; street A y 42-44; street B y 52-53; x 47-49; x 61-63 | |
| Crystal Plaza | P x 39-47, y 54-65; Memory Crystal Y at (43, 59) | |
| Market | P x 48-55, y 63-66 | |
| Harbor | West dock K x about 14-21, y 60-62; Cargo Deck K x 31-53, y 78-82; L pier: south leg x 31-35, y 83-92, east leg x 31-49, y 88-92 | ship prop x 33-49, y 93-97 |
| Tunnel to the Meadow | final (Matt): the East Gate is the tunnel. Mouth between the gate towers, floor N x 75-78, exit X x 79, y 60-62, running into a rock knoll (x 77-81); lamps either side of the gate (73, 59) and (73, 63) | v0.7 size kept: 5 x 3 tiles, same mid-tunnel wipe; arrival at (76, 61) facing west ([props] `Arrival`) |
| Way onto the Eastern Meadow Trail | a small side gate in the town wall at (74, 42-43): street A runs on east through it to the trail; signpost at (71, 41) (Tidewell / Eastern Meadow Trail / Brackenfold Meadow) | the trail stays open from the north junction to the south-east beach |

Buildings (H = enterable, door from the same rule the C++ uses):

| Building | Footprint | Size | Door | Roof (Matt's map) |
|---|---|---|---|---|
| Hero's House | 18-25, 35-40 (height 2) | 8x6 | S | blue |
| Home 1 | 40-46, 36-40 | 7x5 | S | red, trough beside it |
| Home 2 | 27-34, 47-51 | 8x5 | S | blue |
| Home 3 | 52-59, 46-51 | 8x6 | S | dark slate |
| Home 4 | 26-34, 64-70 | 9x7 | W | slate; hidden chest |
| Home 5 (big, printed "Home 1") | 39-46, 45-51 | 8x7 | S | red, front steps |
| Home 6 (unlabelled) | 28-33, 35-40 (height 2) | 6x6 | S | orange |
| Home 7 | 41-48, 27-31 | 8x5 | S | slate |
| Home 8 (unlabelled) | 51-59, 35-40 | 9x6 | S | dark |
| Home 9 | 65-72, 35-40 | 8x6 | S | thatch, vegetable plot |
| Northern Homestead | 52-61, 26-31 | 10x6 | S | wood |
| Item Shop | 27-35, 54-59 | 9x6 | S | red, striped awning |
| Weapon Shop | 50-59, 54-59 | 10x6 | S | dark, forge on the north wall |
| Tavern & Trading Company | 40-52, 67-73 | 13x7 | S | wood |
| Tidewell Inn & Tavern | 58-71, 64-73 | 14x10 | S | wood (biggest) |

- I numbered the homes as follows:
  - Matt's unique numbers 2, 3, 4, 7 and 9 are kept.
  - The small red house printed "Home 1" stays Home 1.
  - The big red house also printed "Home 1" becomes Home 5.
  - The unlabelled orange house is Home 6, and the unlabelled dark house is Home 8.
- Scenery (M, never a house): the manor, the watchtower, the stable and the two gatehouse towers.

## 2. Every current town feature and the code that places it

| Feature | Placed by | What changes at the new size |
|---|---|---|
| Terrain, heights, cliffs, water, docks, bridges, stairs | `CMArea.cpp` `BuildChunkGrids` (tile letters) | Draw new tiles Q, V and M (section 3). The `IsWalkableGround` and `Walkable` lists (CMArea, CMLife) need V. Everything else is data. |
| Houses: footprint, door side, roof colour | `ACMArea::FindHouses`, `BuildHouse`, `MeshHouse` | Roof colour is `Houses.Num() % 3` (scan order), so it would scramble with 15 houses. Read `[props] Building roof=` instead and add orange, dark, thatch and wood palettes. Doors already come out right (table above). |
| House interiors | `DecorateInterior` / `DecorateInteriorPieces` | Homes scale with the footprint already. They need inn and tavern layouts (`kind=inn/tavern`) and a Hero's House layout (own bed, chest of drawers, his things). |
| Shop counters | `DecorateInteriorPieces` (counter at `IY0 + 8` voxels; keeper at `IY0 + 4/5`); `FindHouses` sets `KeeperVoxel` | **Fails "2 clear tiles behind"**: today there is 1 tile. Move the counter to `IY0 + 18` and the keeper to `IY0 + 9`. Widen the shelves and wares to the larger rooms, and move the reach goal in `DecorateInterior` (`IY0 + 14`) to match. The shops are now 6 deep (44 voxels inside), which leaves about 3 tiles on the customer side. |
| Shopkeeper and Smith placement | `SpawnTownFolk`: an NPC_ spawn inside a shop H moves to `KeeperVoxel` | Nothing to change: the spawns sit inside the new shops. |
| Lantern quest | `ACMHero::LanternTalk` / `TryLanternTurnIn`: talking to the Item shopkeeper (role `Shopkeeper`) | Nothing to change while there is exactly one `NPC_Shopkeeper` inside the Item Shop. |
| Forge and chimney | `SpawnTownFolk`: an `ACMForge` on the north wall of the `Shop == 2` house, at the room's middle X; chimney from `Hs.TopZ` | Matt draws the forge at the east end of the north wall (about x 58-59), so add an offset (`forge=north` and an X). The rack rails in `DecorateInteriorPieces` follow `KX`. |
| Hidden chest | `FindHouses` (`ChestHidden` spawn inside a non-shop house) + `SpawnTownFolk` (id forced to `Tidewell_36_34`) | Now in Home 4, so opened saves stay opened. Nothing to change. |
| Fishing kids | `NPC_Fisher` spawns (variant by order: boy first, girl second); `CMNPC.cpp` lines | They are at the east leg's end (49, 90) and the south leg (35, 85). The rod always points +X: check the girl's bobber lands in the slips, not on the pier. |
| Villagers (4), Elder, Guard, Innkeeper | `NPC_` spawns; `CMNPC.cpp` looks, lines and night owls by role and variant | Order is kept, so the looks and lines are the same. The Elder moves to the plaza. The lines still say "east gate", which is still true. New roles in `[props] NPCPlanned` are Stablehand, Dockmaster and Trader. |
| Street lamps | `Lamp` spawns -> `ACMLampPost` | 12 now (7 before). |
| House lamps, window glow, doors that lock at night, shop signs | `SpawnTownFolk` loops over `Houses` | Automatic. Check the shop-sign offset (`C - 9`) on the wider walls. |
| Signposts | `Sign` spawns; the text comes from a hardcoded table keyed by (map, x, y) in `SpawnTownFolk` | **The v0.7 key (Tidewell, 40, 18) no longer matches.** Read `[props] SignText` (yaw and text, with `|` between pages) or add the 5 new keys to the table. |
| Tunnel and its wipe | `Tunnel` corner spawns -> `ACMTunnel` (`LenTiles` 5, `WidthTiles` 3, `MouthSide` from `A.X == 0`); the exit X tile -> `TravelToArea` -> menu wipe | The size is unchanged (5 x 3, the far end on the east map edge), so the wipe is untouched. To make the gate itself the tunnel later, move the N/X tiles and the two `Tunnel` spawns into the gatehouse; `MouthSide` still reads -1. |
| Entry and Start | `Entry_Meadow` (97, 61) inside the tunnel; `Start` (71, 61) inside the gate | Phase 2: New Game starts inside the Hero's House (Start at about (21, 38)). The title-screen flow uses `Start` with no CameFromArea. |
| Memory Crystal | Y tile -> `ACMMemoryCrystal` in `SpawnTownFolk`; plaza pattern `PlazaColor` (rings within 4 tiles) | (43, 59). Plaza paving beyond 4 tiles draws as plain slabs: these are the cobbled streets. |
| Waterfalls | `Waterfall` spawns, `IsWaterfallSource` (only the listed tiles), `BuildWaterfalls` | A 3-wide fall at the stream head (46-48, 0) and a 2-wide fall into the sea at the NW corner (1-2, 0). |
| Sea, swell, boats, foam | `BuildSea` / `BuildFarSea` / `SpawnFoam` (only when the map is Tidewell); `Boat*` spawns | Automatic. The signed-distance pass is O(tiles x 29^2), about 4x the old cost (around 0.1 s); measure it. 5 boats. |
| Cargo deck and dock clutter | `CargoDeck` spawn (4 x 5 raised deck), `Dock*` spawns | Kept. |
| Animals, birds, gulls, fish | `Cat`/`Dog`/`Chicken`, `Birds`/`Gulls`, `Fish` spawns -> `CMLife.cpp` | Kept, and Horses are added (`[props] Horse`: a new animal kind or a prop). |
| Minimap (HUD) and world map (menu) | `CMHUD.cpp` `TileColor` / `CMMapTileColor`; `CMMenu.cpp` `DrawMap` reads `Content/MapData/World.txt` | Add colours for Q, V and M. **World.txt:** move Tidewell from (70, 70) to **(22, 26)** so the gate row (61) meets the Meadow's row 40 at world y 90, as before. |
| Music | `CMMusic.cpp`: `Tidewell` -> Town track | None. |
| Weapon description, fisher line | `CMItems.cpp`, `CMNPC.cpp` mention Tidewell | Text only. None. |
| Footstep sounds | `CMHero.cpp` (`StepStone` for P, `StepDirt` for D/S, ...) | Add V -> dirt and Q/M -> stone. |
| Deep-water blocker, drowning | `BuildDeepWaterBlocker`, `CMHero.cpp` | The stream is all shallows by design. The sea keeps its deep water. |
| Day/night sky ring | `CMDayNight.cpp` (map centre and radius) | Automatic. |
| Debug overhead | `ACMPlayerController::CMOverhead` | Automatic. Use it in phase 2 for a real overhead of the town. |
| Enemies | `EnemyClasses` spawns | None in Tidewell (none before, none now). |

## 3. New tile and prop types

**Tiles.** These are the smallest additions. Each needs a case in `BuildChunkGrids`, a minimap colour and
a footstep. Until phase 2 the game draws them as grass you can walk through.

- `Q` stone town wall: one tile wide, about 2.5 m of coursed stone with a cap, blocking.
- `V` vegetable plot: tilled rows with crop voxels, walkable.
- `M` prop-building footprint: ground underneath, blocking (collision box). The building itself is the
  prop named in `[props]`.

**Not new.** These use existing tiles:
- The stream is W/w.
- Bridges are B; the Arch Bridge is a restyle prop over B.
- Cliffs are R plus heights; stairs are Z (stone look via the `[props] Stairs style=stone` prop).
- Cobbled streets are P.
- Paths are D and beaches S.

**`[props]` section** (new; the v0.7 loader skips unknown sections). Format:
`Type x0 y0 x1 y1 key=value ...`. The C++ should add `TArray<FCMPropEntry> Props` to `FCMTileMap`.

| Type | Count | Phase 2 work |
|---|---|---|
| `Building` | 15 | Name, `kind` (home / shop_item / shop_weapon / inn / tavern), `roof`, flags (`start`, `steps`, `awning`, `forge`, `hidden_chest`) |
| `Manor` | 1 | Domed observatory house, voxel prop, locked door |
| `Watchtower` | 1 | Round stone tower, locked door |
| `Stable` | 1 | Open-front timber stable |
| `GatehouseTower` + `GateArch` | 2 + 1 | Two stone towers and a walk-through arch |
| `Wall` | 2 | Documents the Q runs |
| `Stairs style=stone` | 2 | Stone treads over the Z run |
| `ArchBridge`, `Footbridge` | 1, 1 | Stone arch restyle, wooden rails |
| `Well`, `Trough`, `MarketStall` x2, `Awning`, `Crane`, `Crates`, `OutdoorTables`, `BarrelsCart`, `Hedge` | | Small voxel props (the dock-prop builder is a good base) |
| `Ship` | 1 | Static three-masted cargo ship riding the swell (`ACMSea::AddRider`), with a blocking box |
| `Horse` | 2 | New animal kind in `CMLife` (or a static prop) |
| `FallenTree`, `Rockslide` | 1, 1 | Close the north exits; a `reason` line is given for each |
| `SignText` | 5 | Signpost text per tile (replaces the hardcoded table) |
| `NPCPlanned` | 3 | Stablehand, Dockmaster, Trader: new roles with lines (optional) |
| `LegacySave` | 1 | Marks the crystal that old saves snap to |

The north exits are closed naturally:
- The stream path ends at a storm-felled oak: "The woodcutters are on it."
- The north road is buried under a rockslide "until the miners clear it".
- The map edge is rock (N margin R), so nothing leads off the map.

## 4. Old saves

- A save stores `Area` and `CrystalRespawn`, an absolute world position next to the v0.7 crystal at tile
  (23, 20). In the new town that spot is on the grass below Observatory Ridge, away from any crystal.
- Plan:
  1. Bump `UCMSaveGame::Version` to 2 in `SaveToSlot`.
  2. In `LoadFromSlot`, when `S->Version < 2 && S->Area == "Tidewell"`, set a transient
     `bRemapCrystal` flag.
  3. In `ACMGameMode::SpawnDefaultPawnFor` and `GetRespawnLocation`, when the flag is set, find the
     area's `ACMMemoryCrystal`, take its `GetRespawnLocation()`, write it to `CrystalRespawn` and clear
     the flag. The next save then writes version 2.
- Safety net: if a Tidewell respawn point is more than about 3 m from every Memory Crystal in the
  area, snap it to the nearest one.
- Other saved state:
  - Opened chests: the hidden chest keeps id `Tidewell_36_34`, and the town has no other chests.
  - Secrets and statues: there are no `Secret_Tidewell_*` or `Statue_Tidewell_*` flags.
  - `RevealedRegions` stays name-based.
  - Hero stats, lantern stage, shards and arrows don't depend on tiles.
- Saves made in the Meadow are unaffected (`Entry_Tidewell` and the Meadow don't change).

## 5. Phase 2 estimate

Roughly in order, with sizes for one person-agent:

1. **Loader and props** (small): parse `[props]`; read the building roof and kind; new palettes.
2. **Tiles Q / V / M** (small): chunk drawing, collision for M, minimap and world-map colours,
   footsteps, walkability lists.
3. **Shop interiors** (small-medium): counter 2+ tiles from the back wall; keeper, shelves, the reach
   test and the forge offset to the east end of the north wall.
4. **Inn, tavern and Hero's House interiors** (medium): bar counter, tables, kegs, rooms; the Hero's
   bed and things; New Game spawns inside (Start tile and facing).
5. **Scenery props** (medium-large, the bulk):
   - manor with dome, watchtower, stable, gatehouse towers and arch;
   - ship on the swell, crane, stalls, well, trough, arch bridge, stone stairs;
   - fallen tree, rockslide, horses.
6. **Signs** (small): text from `[props] SignText`.
7. **Old-save remap** (small): Version 2, snap to the crystal, plus the 3 m safety net.
8. **World.txt** (trivial): Tidewell at (22, 26).
9. **Verify in game** (medium):
   - build and run with `-NoLiveCoding`, with the save folder backed up;
   - use the `CMOverhead` shot;
   - walk every door, check every "clear path" log line, and check the frame time with 15 houses and
     the larger sea;
   - load a v0.7 save, take the tunnel both ways, and do a night pass (door locks, lamps).

All told this is about 2-3 sessions; the props are about half of it.

### Risks
- **Performance.** The map is about 4x larger: 81 chunk meshes with the margin ring, instead of 30, 15 house meshes and the sea's
  distance pass. Shadows from many tall props add to this. Measure the build time and the frame time.
- **Interim state.** Until the phase 2 C++ lands, Q, V and M draw as grass:
  - the wall has a hole and the scenery buildings are missing;
  - the sign text is "worn away";
  - roof colours cycle;
  - the shop counters still sit 1 tile from the back wall.

  The branch is playable but unfinished, so don't merge before phase 2.
- **Camera.** The camera looks north, so tall rock rims south of walkable ground can hide the hero. The
  Hero's bluff rim, the gate towers and the ridge south of the tunnel are low (or lowered); check
  them in game.
- **Many houses with the same furniture rules** may look repetitive; vary them via `kind` and the seed.
- **Ramp detection.** The 3-wide, 4-deep stair blocks (`Z`) rely on `RampAt`'s block logic. The v0.7
  stairs were 2 deep, so check them in game.
- **Layout may still move.** Matt may decide the gate itself is the tunnel (see section 2), and his two
  "Home 1" labels were renumbered here. Confirm the numbering with him.

## 6. The Field: Matt's Demo Map vs the current Meadow (no change made)

Things that already match:
- west tunnel at mid height;
- N-S river from a waterfall in a northern rock gully;
- Bridge 1 on the E-W path, with the ramp up to Thornwood Rise / Plateau Path to its east;
- Bridge 2 south, and the pond with the chest behind bushes;
- the secret coin chest NW near the falls and the guardian statue SW;
- the diagonal plateau path NE, the forest path to the Snapper arena, the cave mouth NE and the boss
  chest.

Real differences:
1. **Shape.** Matt's Field is close to square (about 1.4:1). The Meadow is 140 x 80 (1.75:1).
2. **South-east.** Matt fills it with forest and a rocky clearing. The Meadow has a large empty grass
   area (about x 85-140, y 30-80).
3. **Second route to the arena.** Matt draws a dirt trail from the pond area east and south-east into
   the rocky clearing, plus stone stairs up the east cliff (lower right). In the Meadow the arena is
   reached only by the forest path from the plateau.
4. **Cliff band.** Matt's is one continuous stepped band: across the north, then south-east down the
   middle to the arena terrace. The Meadow's cliff tops are separate blocks, including a large block
   along the south edge.
5. **Edges.** Matt rings the west, south and east edges with forest. The Meadow uses rock margins and
   rock blocks.
6. **Small details.** A small stair up to a northern ledge near the waterfall, and rubble and ruins in
   slightly different spots.

## 7. Phase 2 status (built)

Steps 1-9 are in: the [props] loader, Q/V/M tiles, the scenery props and the cargo ship
(`World/CMTownProps.*`), shop counters with a two-tile aisle behind them, inn/tavern/Hero's House
interiors, sign texts from [props], New Game in the Hero's House, old saves snapped beside the Memory
Crystal (`ACMArea::SnapToCrystal`), and Tidewell at (18, 29) on the world map. The building table
(names, kinds, roofs) is `BUILDING_TABLE` in `Tools/gen_tidewell_v2.py`; the tunnel's first column is
`TUNNEL_X0` just below the map size.
