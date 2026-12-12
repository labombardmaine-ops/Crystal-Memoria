# Crystal Memoria

An original 3D voxel action RPG for Unreal Engine 5.9: third-person 3/4 top-down camera,
real-time sword combat with a three-stage Memory Charge, and a diorama-style voxel world.

## First-time setup (Windows)
1. Right-click `CrystalMemoria.uproject` > Generate Visual Studio project files.
2. Build: open `CrystalMemoria.sln` and build *Development Editor | Win64*, or run
   `"<UE>\Engine\Build\BatchFiles\Build.bat" CrystalMemoriaEditor Win64 Development -Project="<path>\CrystalMemoria.uproject" -WaitMutex`
3. Open the project in the editor, then Tools > Execute Python Script > `Content/Python/cm_setup.py`.
   This creates the voxel material (`/Game/Voxel/M_Voxel`) and the level `/Game/Maps/L_Meadow`.
4. Press Play.

## Controls
| Action | Keyboard / mouse | Gamepad |
| --- | --- | --- |
| Move | WASD / arrows | Left stick |
| Attack (hold to charge) | J / Space / Left mouse | X (left face) / RT |
| Dodge | K / Shift / Right mouse | A (bottom face) |
| Heal spell (12 MP) | Q | Y (top face) |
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
