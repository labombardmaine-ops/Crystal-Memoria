# Seamless overworld and UE 5.9 performance: assessment (no rebuild yet)

Written 2026-12-15 on branch v080. Every number here was measured on Matt's PC (RTX 5070 Ti) with
`CMPerf` (4-second averages). The fps numbers come from the editor's `-game` run, and memory from
the packaged dev build, unless a line says otherwise.

## 1. How the game works today

- **One UE level per area.** `L_Tidewell` and `L_Meadow` are nearly empty levels. Each one holds an
  `ACMArea` actor that reads a tile map (`Content/MapData/<Area>.txt`; the town is 100x100 tiles and
  the Meadow 140x80) and builds the whole area when the level starts.
- **What the build makes:** 16x16-tile chunks (81 in the town, 77 in the Meadow), each a
  `UProceduralMeshComponent` (PMC) with box collision. Houses are separate PMCs with sections that
  can fade. On top come grass, a sea, a deep-water blocker, props, villagers, enemies and the puppy.
- **Build time:**

  | Area | Chunks | Houses | Build time |
  |---|---|---|---|
  | Tidewell | 81 | 15 | 5.30 s |
  | Meadow | 77 | 0 | 6.09 s (5.36 s packaged) |

  The voxel grids and meshes are already built in parallel (`ParallelFor`). The slow, single-threaded
  part is creating the components and collision on the game thread, at roughly 65–80 ms per chunk.
- **The wipe between areas** is `OpenLevel`: everything is destroyed and the next area is built from
  scratch. A save records the area by name (`S->Area` → `L_<Area>`).

## 2. What the renderer does today (measured)

- **Geometry:** PMCs only. There is no Nanite, and no instanced meshes apart from one grass ISM
  (63–120 instances).
- **Lighting:** Lumen GI and reflections, virtual shadow maps and hardware ray tracing are all on
  (`r.DynamicGlobalIlluminationMethod=1`, `r.ReflectionMethod=1`, `r.Shadow.Virtual.Enable=1`,
  `r.Lumen.HardwareRayTracing=True`).
- **Measured** at the normal zoom:

  | Where | fps | Frame | GPU | Game thread | Draws | Primitives | Lights |
  |---|---|---|---|---|---|---|---|
  | Town, day | 119.0 | 8.40 ms | 2.66 ms | 3.94 ms | 721 | 3.24 M | 3 |
  | Town, night | 118.9 | 8.41 ms | 2.46 ms | 3.62 ms | 545 | 1.69 M | 25 |
  | Town, night, Lumen off | 119.0 | 8.40 ms | 2.38 ms | 3.36 ms | 537 | 1.69 M | 25 |
  | Town, night, far zoom | 119.0 | 8.41 ms | 2.43 ms | 3.41 ms | 776 | 3.02 M | 25 |
  | Meadow, day | 119.0 | 8.40 ms | 2.43 ms | 4.00 ms | 478 | 2.74 M | 15 |
  | Meadow, night | 118.2 | 8.46 ms | 2.27 ms | 3.68 ms | 448 | 1.97 M | 19 |
  | Meadow, night, Lumen off | 119.0 | 8.40 ms | 2.28 ms | 3.69 ms | 442 | 1.98 M | 19 |
  | Waterfalls, closest zoom | 107–119 | 8.4–9.3 ms | 2.2–2.6 ms | 3.3–4.1 ms | 304–577 | 1.5–3.2 M | — |

  Whole-area triangle count in PMC sections: 4.1 M in the town and 5.0 M in the Meadow.
- **Every view is limited by the 119 fps cap, not by the hardware.** The GPU needs only
  2.2–2.7 ms of each 8.4 ms frame, and the game thread 3.3–4.0 ms. The cap held even with
  `r.VSync 0` / `t.MaxFPS 0`. The true ceiling is therefore about 2x the cap, and the game thread
  is the limit, not the GPU.
- **Lumen costs almost nothing here:** turning it off saved 0.0–0.1 ms of GPU time. It is not worth
  giving up for speed.
- **Memory** in the packaged build, after 30 s: town 3.2 GB working set (4.2 GB private), Meadow
  3.5 GB (4.6 GB private). The editor's `-game` run used 5.2 GB, which includes the editor itself.
  - Estimate for both areas loaded at once, with no streaming: about 5–5.5 GB. With chunk streaming,
    memory would stay near one area's footprint.

## 3. Nanite (checked in the 5.9 engine source, not from memory)

- **Nanite can't be built at runtime in a packaged game.**
  - `UStaticMesh::BuildFromMeshDescriptions` contains `#if !WITH_EDITOR check(Params.bFastBuild)`.
    Outside the editor, only the "fast build" path exists, and it has no Nanite.
  - `Engine/Source/Developer/NaniteBuilder` is described as "an editor module", so it isn't shipped
    with the game.
  - So the chunks the game builds as it runs can't be Nanite.
- **Nanite would also do little here.** The voxel surfaces are already merged faces (greedy
  meshing): large flat quads, not dense small triangles. The GPU spends 2.5 ms on them now. Nanite's
  gains come with dense geometry, and it also costs overdraw on tiny voxel details like grass tufts.
- **The one route to Nanite:** bake the overworld chunks into static-mesh assets inside the editor
  (the tile maps are fixed data, so this is possible) and cook them with Nanite turned on.
  - That would remove the 5–6 s build at load, and would add a "rebuild the world assets" step every
    time a map changes.
  - I did not try it, because it is a pipeline change and the brief says no rebuild. I'd only
    revisit it if load time ever becomes the problem.
- **Foliage and trees** are voxel geometry inside the chunks, plus one grass ISM.
  - Moving trees to an instanced mesh per tree type would cut draws a little.
  - Sway and rustle are done in the material (vertex offset), so they cost the same either way.
  - Nanite foliage has the same runtime limit as above.

## 4. Streaming: World Partition or our own

- **World Partition / level streaming** stream actors that already exist in saved levels. Our world
  is generated when the game runs, so there is nothing for it to stream.
- **Recommendation: our own chunk streaming.** One overworld grid, made by stitching the region tile
  maps together at fixed offsets. Chunks are built and shown by distance from the hero:
  - **Chunk size:** keep 16x16 tiles (16 m).
  - **View radius:** 3 chunks (48 m) around the hero covers the far zoom. Keep 4 loaded, and show
    the 4th as a low-detail skirt.
  - **Hitches:** meshing already runs off the main thread. The game-thread step (about 70 ms per
    chunk) has to be split up: create the mesh one section per frame, and add collision a frame
    later, only for chunks within 2 of the hero. That keeps any hitch under about 2 ms a frame.
  - Chunks ahead of the hero are built while he walks, so no loading screen is needed.
- **Cheap wins, whatever we decide on the open world:**
  - Cull shadows for small décor chunks at distance.
  - Update villagers, enemies and sounds less often when they are more than 30 m away.
  - Make lantern lights shadowless beyond 25 m at night (25 lights are on in the town at night).
  - Hide waterfall mist and particles beyond 40 m.
  - These lower the game-thread time, which is the real limit.

## 5. What assumes separate maps today (all would need changes)

- **Saves:** they store an area name plus a position. New saves would store a world position plus
  the region. Old saves convert by adding the region's offset.
- **Respawn:** the Memory Crystal respawn becomes a world position.
- **Enemies:** they spawn and reset on map load. That would become per-region tables, reset when
  you rest or after a set time.
- **Villagers:** their day/night schedules are per town; they would only run inside the town region.
- **Music, ambience and area name banners:** these switch on level load. They would become crossfades
  and banners triggered when you cross a region border.
- **Snapper clearing:** it stays in the Meadow region, and the puppy's waiting spot becomes a world
  position.
- **Lantern quest, puppy Stay / Go Home:** these use positions inside one area; they need region
  offsets.
- **Minimap and overhead tools:** they would draw from the world grid, windowed around the hero.
- **Automated trip test:** it walks across the border instead of waiting for a map load.
- **Joining the two areas:** the Meadow (140x80) sits east of the town (100x100). The East Gate
  becomes the tunnel through the rock wall, which is plain terrain. The leftover corners get cliffs
  and forest to fill them, generated as their own small "filler" tile map.

## 6. Interiors

Caves, temples and dungeons keep a loading screen (`OpenLevel` into their own level, as now) and
return to a door spot in the overworld. The Snapper clearing can stay in the open world, since it's
an outdoor arena.

## 7. Staged plan

| Stage | Rough effort | Matt would notice |
|---|---|---|
| 1. World grid and stitched map, region lookup, saves by world position with migration | 1–2 days | Nothing yet (loads the same) |
| 2. Chunk streaming, building spread over frames, collision near the hero only | 2–3 days | No 5–6 s build at start; walking into the Meadow without a wipe |
| 3. Region-driven systems: music, banners, enemies, villagers, puppy, quests, minimap | 2–3 days | Crossfaded music, a banner when crossing |
| 4. East Gate tunnel, filler corners, trip test | 1 day | The tunnel to the fields |
| 5. Distance culling and throttling (the cheap wins) | 0.5–1 day | Nothing visible (headroom) |

- **Riskiest parts:** hitches while chunks build as you walk, and converting old saves.
- **Recommendation:** do it right after v0.8.0, not before. The game runs at the cap today, so
  nothing is urgent, and stage 2 touches everything that loads the world. Stage 5 can go in now,
  on its own.
- **Look:** none of the recommended setup changes how the game looks. Lumen, virtual shadows and
  the voxel art all stay as they are.
