# Map Painter

A claude.ai artifact ("Crystal Memoria Map Painter") for painting Tidewell and Brackenfold Meadow.
`painter.html` is its source; `python Tools/map_painter/build.py` embeds the current map files.
It reads and writes the normal `Content/MapData/<Region>.txt` format, so an untouched map
round-trips byte for byte, and adds two things the game reads from v0.8:

## `[paint <layer>]` sections

One row per map row, one character per tile, like `[height]`: `0`..`9` is a painted density
(0 none, 9 lots) and `.` keeps the game's own rule. Maps without these sections build as before.

| Layer | On | What 9 means |
|---|---|---|
| flowers | G g | about 11% of grass voxels flower (a `g` tile is about 3) |
| grass | G g | a blade tuft on 95% of tiles, tall blades from 6 up |
| bushes | G g | a bush on about a third of tiles |
| ferns | G g | a fern on about a third of tiles |
| rocks | G g T S E | up to three small stones a tile (40% each), bigger ones from 7 up |
| reeds | G g T S at height 0 | thick reeds up to about 5.6 voxels from the water |
| lilies | W w (fresh water) | a lily pad on 81% of tiles, also in shallows and nearer the bank |
| treekind | E | 1 broadleaf, 2 pine, `.` the old 2-in-5 mix |

## `L` tile: low stone wall

A dry-stone field wall about 75 cm tall on grass, mossy on top, joining neighbouring `L` and `Q`
tiles. It blocks movement like the town wall.

Read by `FCMTileMap::PaintAt` and used in `CMArea.cpp` (`BuildChunkGrids`, `SpawnSwayTrees`).

## Spawn wander radius

A spawn line may end with `r=<tiles>`, e.g. `Capling 12 34 r=6`: how far that enemy wanders from
where it is placed (otherwise its type's default: Capling 3.5, Slime 2.6, Tuskboar 3).

## Custom walls

The painter's "Custom wall" brush paints a wall from any model in `Content/Models/Props`. It exports
ordinary PR 14 model lines, one per tile, turned to join neighbours (a corner or crossing gets both
turns): `Model x y x y name=<model> yaw=0|90 collision=box wall=1`. Build the model east-west, 1 m long.

## World grid (v0.8 plan)

The painter edits Matt's 16 x 9 grid of 128 x 128 blocks, one block at a time. It writes
`Content/MapData/Blocks/B_<col>_<row>.txt` (col from the west, row from the south), the same format
plus `[name]` (the block's id: letters, digits, `_`, unique) and an optional `[label]` (display name).
Heights may use `a`..`z` for levels 10..35. Tidewell is block 0,0: the old 100 x 100 map shifted 28
tiles east, with sea in the 28 west columns and 28 south rows.
