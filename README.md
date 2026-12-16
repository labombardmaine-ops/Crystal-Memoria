<p align="center"><img src="Docs/Images/logo.jpg" alt="Crystal Memoria" width="720"></p>

# Crystal Memoria

![A lily pond in Brackenfold Meadow](Docs/Images/water_pond.jpg)

**Crystal Memoria** is an action RPG built in Unreal Engine 5.9 with a handcrafted voxel look. It is inspired by the fast, real-time adventure games of the 8-bit and 16-bit era, rebuilt as a sunlit 3D diorama.

You play a young swordsman who wakes in the seaside village of Tidewell with no memory of his past, only a blade of living crystal. Fragments of his memories are bound to crystals across the land, and the monsters stirring beyond the village gate seem drawn to them.

- **Real-time combat** from a 3/4 top-down camera you can turn: swing, jump, dodge and read enemy patterns.
- **Memory Charge:** hold the attack button to charge the crystal blade through three stages and release a slash wave that can break guards and stagger brutes.
- **A bow, a fire spell, a shield and potions** alongside the sword, mapped to a diamond action wheel like a gamepad's face buttons, with A as a dedicated Interact button.
- **Towns to explore:** walk into houses (the roof fades away), shop for a shield and a better sword, read signposts, and wade in the shallows (but don't go out too deep).
- **Classic RPG growth:** earn XP, level up, collect gold and potions dropped by monsters.
- **Voxels all the way down:** defeated monsters burst into their own voxels, and feet, hooves and shells kick up voxel dust.
- **A voxel world built from data:** every area is a plain-text tile map turned into greedy-meshed voxel terrain with clear stepped rivers, ponds and a waterfall, tall grass, stepped cliffs, forests, ruins and treasure chests.

![The Meadow river and its bridge](Docs/Images/water_river.jpg)

![Inside a Tidewell home: the roof fades away as you walk in](Docs/Images/home_interior.jpg)

![A signpost with its green A prompt](Docs/Images/interact_prompt.jpg)

![Tidewell plaza](Docs/Images/tidewell.jpg)

![The new HUD in Brackenfold Meadow](Docs/Images/hud.jpg)

![The Equipment tab of the pause menu](Docs/Images/menu_equipment.jpg)

*Status: early prototype (v0.7.9). Tidewell and Brackenfold Meadow are playable: the game starts at a title screen, then in Tidewell, a fishing village with houses to walk into, an item shop, a weapon shop, villagers to talk to and a Memory Crystal that restores you and saves your journey to one of 3 files. A stone tunnel through the east gate leads to Brackenfold Meadow, the first combat area, where the Giant Crystal Snapper waits in its arena.*

## First-time setup (Windows)
1. Right-click `CrystalMemoria.uproject` > Generate Visual Studio project files.
2. Build: open `CrystalMemoria.sln` and build *Development Editor | Win64*, or run
   `"<UE>\Engine\Build\BatchFiles\Build.bat" CrystalMemoriaEditor Win64 Development -Project="<path>\CrystalMemoria.uproject" -WaitMutex`
3. Open the project in the editor, then Tools > Execute Python Script > `Content/Python/cm_setup.py`.
   This creates the voxel materials (`/Game/Voxel/M_Voxel`, `/Game/Voxel/M_VoxelDebris`), the menu blur (`/Game/UI/M_MenuBlur`),
   the volume sound classes (`/Game/Audio`) and the levels `/Game/Maps/L_Tidewell` and `/Game/Maps/L_Meadow`.
   It imports the start screen painting `Docs/Images/title_screen.jpg` as `/Game/UI/T_TitleArt`.
   If `Docs/Images/logo_title.png` (made from the logo by `Tools/make_title_logo.py`) or `Content/Movies/title_loop.mp4` exist it also imports the title logo and the looping title video.
4. Press Play.

## Controls
| Action | Keyboard / mouse | Gamepad |
| --- | --- | --- |
| Move | WASD / arrows | Left stick |
| Sword (tap to swing, hold to charge) | J / Left mouse | Y |
| Bow | K / Right mouse | X |
| Fire spell (8 MP) | L | B |
| Interact: talk, buy, open, read, next line | E | A |
| Block with the shield (hold) | Left Ctrl / mouse thumb button | LT (L2) |
| Potion (restores half your HP) | Q | D-pad up |
| Jump | Space | LB |
| Dodge | Shift | RT (R2) |
| Turn the camera | Z / C, or hold the middle mouse button and drag | Right stick (left/right turns, up/down tilts) |
| Zoom out a little (toggle) | V | R3 (click the right stick) |
| Zoom | Mouse wheel | |
| Menu (Equipment, Map, Files, Options) | Esc / Tab | Start |
| World map | M | Back / View |
| Switch menu tabs | Q / E | LB / RB |
| Menu: choose / select / back | Arrows or WASD / Enter / Esc, or the mouse | D-pad or left stick / A / B |

The action wheel in the top right shows the four face-button abilities. A slot turns gray when you
can't use it and fills back up as its cooldown ends. The potion slot shows how many you carry (up to 5).

Touch a Memory Crystal to rest and save your journey to File 1, 2 or 3. Load a file from the title
screen or from the Files tab of the menu. Settings (depth of field, music and sound volume, window
mode and resolution) apply right away and are kept between sessions.

## How the world is built
- Areas are plain-text tile maps in `Content/MapData/*.txt` (terrain, height and spawns).
  `Content/MapData/World.txt` places the areas on the world map and says which start uncovered.
  `Tools/gen_meadow.py` generates Brackenfold Meadow; the output can be hand-edited.
- `ACMArea` turns a map into greedy-meshed voxel chunks (1 m tiles, 8 voxels per tile, 12.5 cm voxels).
- Characters and enemies are built from voxel parts in C++ and animated procedurally.

## Code layout
| Folder | Contents |
| --- | --- |
| `Source/CrystalMemoria/Voxel` | Palette, voxel grid, greedy mesher |
| `Source/CrystalMemoria/World` | Tile map loader, `ACMArea` |
| `Source/CrystalMemoria/Characters` | Hero, enemy base, enemy types |
| `Source/CrystalMemoria/Combat` | Slash wave, arrows and fireballs, pickups |
| `Source/CrystalMemoria/Effects` | Pooled voxel debris and dust |
| `Source/CrystalMemoria/Game` | Game mode, game instance and saves, HUD, menus (`CMMenu`, drawn with `CMUIKit` and an original 5x8 pixel font made by `Tools/gen_pixel_font.py`), items |

## Credits
- Music: "Town A 02", "Open Field 03", "Open Field Night 05" and "Boss Music A 04", provided by Matt.
- Sound effects: synthesized for this project by `Tools/gen_sfx.py` (no third-party samples).
  See `Content/Audio/SFX/CREDITS.txt`.
