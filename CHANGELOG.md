# Changelog

All notable changes to Crystal Memoria are documented here.
The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses
[Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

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

[Unreleased]: https://github.com/labombardmaine-ops/Crystal-Memoria/compare/v0.2.0...HEAD
[0.2.0]: https://github.com/labombardmaine-ops/Crystal-Memoria/compare/v0.1.0...v0.2.0
[0.1.0]: https://github.com/labombardmaine-ops/Crystal-Memoria/releases/tag/v0.1.0
