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

Display and Graphics changes now wait for **Apply**, then ask "Keep these settings?" and go back
to the old ones after 15 seconds without an answer (Revert drops unapplied changes; leaving Options
with some asks first). Resolution offers a fixed list of standard sizes (16:9, 16:10, 21:9, 32:9,
4:3) up to the desktop's size. Settings with three or more choices open a pop-up list on Enter / (A)
or a click; Left / Right still step through them.

**Dev** (development builds only; never in Shipping, and `cm.DevMenu 0` hides it): Invincible,
Infinite MP, Infinite stamina, No-clip, Stats overlay (FPS, frame times, GPU), Time of day,
Game speed, Free camera (the engine's debug camera; `;` comes back), Take screenshot (no HUD),
Full heal, Give 1000 gold, Give 500 XP and Defeat nearby enemies. Nothing in it is saved.
