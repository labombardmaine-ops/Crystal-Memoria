# Crystal Memoria

![Brackenfold Meadow](Docs/Images/polish_run.jpg)

**Crystal Memoria** is an action RPG built in Unreal Engine 5.9 with a handcrafted voxel look. It is inspired by the fast, real-time adventure games of the 8-bit and 16-bit era, rebuilt as a sunlit 3D diorama.

You play a young swordsman who wakes in the seaside village of Tidewell with no memory of his past, only a blade of living crystal. Fragments of his memories are bound to crystals across the land, and the monsters stirring beyond the village gate seem drawn to them.

- **Real-time combat** from a fixed 3/4 top-down camera: swing, dodge and read enemy patterns.
- **Memory Charge:** hold the attack button to charge the crystal blade through three stages and release a slash wave that can break guards and stagger brutes.
- **Classic RPG growth:** earn XP, level up, collect gold and recover with MP-powered spells.
- **A voxel world built from data:** every area is a plain-text tile map turned into greedy-meshed voxel terrain with rivers, tall grass, stepped cliffs and pine forests.

![Tidewell plaza](Docs/Images/tidewell.jpg)

*Status: early prototype (v0.2.0). Tidewell and Brackenfold Meadow are playable: the game starts in Tidewell, a fishing village with villagers to talk to and a Memory Crystal that restores you, and the east gate leads to Brackenfold Meadow, the first combat area.*

## First-time setup (Windows)
1. Right-click `CrystalMemoria.uproject` > Generate Visual Studio project files.
2. Build: open `CrystalMemoria.sln` and build *Development Editor | Win64*, or run
   `"<UE>\Engine\Build\BatchFiles\Build.bat" CrystalMemoriaEditor Win64 Development -Project="<path>\CrystalMemoria.uproject" -WaitMutex`
3. Open the project in the editor, then Tools > Execute Python Script > `Content/Python/cm_setup.py`.
   This creates the voxel material (`/Game/Voxel/M_Voxel`) and the levels `/Game/Maps/L_Tidewell` and `/Game/Maps/L_Meadow`.
4. Press Play.

## Controls
| Action | Keyboard / mouse | Gamepad |
| --- | --- | --- |
| Move | WASD / arrows | Left stick |
| Attack (hold to charge) | J / Space / Left mouse | X (left face) / RT |
| Dodge | K / Shift / Right mouse | A (bottom face) |
| Heal spell (12 MP) | Q | Y (top face) |
| Talk / next line | E | B (right face) |
| Zoom | Mouse wheel | |

## How the world is built
- Areas are plain-text tile maps in `Content/MapData/*.txt` (terrain, height and spawns).
  `Tools/gen_meadow.py` generates Brackenfold Meadow; the output can be hand-edited.
- `ACMArea` turns a map into greedy-meshed voxel chunks (1 m tiles, 8 voxels per tile, 12.5 cm voxels).
- Characters and enemies are built from voxel parts in C++ and animated procedurally.

## Code layout
| Folder | Contents |
| --- | --- |
| `Source/CrystalMemoria/Voxel` | Palette, voxel grid, greedy mesher |
| `Source/CrystalMemoria/World` | Tile map loader, `ACMArea` |
| `Source/CrystalMemoria/Characters` | Hero, enemy base, enemy types |
| `Source/CrystalMemoria/Combat` | Slash wave, pickups |
| `Source/CrystalMemoria/Game` | Game mode, HUD |
