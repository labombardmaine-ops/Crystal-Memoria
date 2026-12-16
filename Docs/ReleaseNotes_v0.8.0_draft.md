# Crystal Memoria v0.8.0 (still to come)

Everything built so far shipped as v0.7.7 (see ReleaseNotes_v0.7.7.md). v0.8.0 is for refining
it: the hero's model and moves, the puppy's moves, cutscenes and the story.

## Options, rebuilt

Options now has its submenus down the left and the settings in a panel on the right: Game,
Display, Graphics, Audio, Controls, Accessibility, Save / Load and System. The pause menu's
Files tab moved into Options > Save / Load.

- **Graphics** (new): quality preset (Low, Medium, High, Epic, Cinematic, or Custom), and each
  part on its own: global illumination (Lumen), hardware ray tracing, reflections, shadows, view
  distance, foliage, textures, effects, post-processing, anti-aliasing quality and method (TSR,
  TAA, FXAA, off), voxel material detail, depth of field and motion blur. DLSS, FSR and frame
  generation are listed as coming once their plugins support UE 5.9.
- **Display**: window mode, resolution, VSync, frame rate limit, render resolution (50 to 100%),
  brightness and an FPS counter.
- **Game**: lock-on, HUD display and a new text speed (Slow, Normal, Fast, Instant).
- **Audio**: a master volume joins music, sound and sound in background.
- **Controls**: button prompts, rumble, controller in background, and the controls pictures.
- **Accessibility**: show hero behind objects, and camera shake (Full, Reduced, Off).
- **System**: Return to Title, Quit Game, Check for Updates and About / Credits (with links).

In menus: Up / Down on the left list opens each submenu, Right or Enter goes into its panel, and
Esc / (B) steps back to the list. On the title screen Q / E (LB / RB) flip between submenus.
Test 31 (`CMTest071 31`) walks through it.

## The puppy's page and its needs

The character card on the Equipment and Items tabs now has pages, flipped with the white arrows
either side of the portrait (or Z / C, LT / RT): Hiro, then the puppy. The puppy sits beside him
on the pedestal; on its own page the camera comes down close to it.

- **Puppy page**: its own level and EXP (it learns half of what he earns in a fight, plus a little
  from games, tricks and the coins it brings him), HP, Attack and Defense, then a coloured
  0-100 % bar for each need: **Hunger**, **Playfulness**, **Energy** and **Love**. A low need
  turns its bar red, and now and then the puppy lets him know (a whimper, a play bow, a yawn).
- **Keeping it happy**: food fills Hunger; fetch, chase, the tail-chase show, tricks and swims
  fill Playfulness but cost Energy; petting and snuggles fill Love; naps, snuggles and its bed at
  home bring Energy back. A bone helps a bit with all three.
- **Worn out**: under 15 % Energy it heads home to rest on its own. While it is home the puppy
  page shows **Call**; after going home worn out, Call waits until it is back to 40 % Energy.
- **Call Puppy button**: D-pad down (3 on the keyboard) shows the puppy's head on the HUD and
  whistles it back from home, from a Stay, or from wherever it has wandered. It can be moved to
  another button in Menu > Equipment like any tool.
- **After a fight**: once it stops hiding, it runs about bringing him the coins left lying around
  (and hearts, while he is hurt).
- Saved with the hero; older saves start with the defaults. Needs live in one table
  (`Game/CMPup.cpp`), so a new need is one more row and the page draws it.

Test 33 (`CMTest071 33`) walks through it.
