# Changelog

## [1.2.0] - 2026-12-12

Built against ZHM Mod SDK v4.2.1, for game versions 3.290.1.0, 3.300.0.0 and 3.300.1.0.

### Added

- Support for game version 3.300.1.0, from Steam and from Epic Games. With 1.1.0 the HUD corrections, the minimap, the map in the pause menu, the shoulder swap and the end of the loading screen were off there.
- In a build of the game the mod does not know, such as the one from Epic Games or in a new version, it searches for the byte patterns in the code it needs instead of switching the affected parts off right away.
- The log and the About section name the launcher the game belongs to.
- The verbose log lists how each address inside the game was found: by its known place, by the search, or not at all.

### Changed

- The maps no longer depend on the same check as the other HUD corrections. If only the code of the maps is not found, prompts, markers and arrows are still corrected.

### Fixed

- The picture-in-picture was on the wrong side if the mirror was switched on for the first time in the middle of a level.

### Credits

Great Thanks to [Iw23J](https://www.nexusmods.com/profile/Iw23J) for testing on the epic games launcher!


## [1.1.0] - 2026-12-02

Built against ZHM Mod SDK v4.2.1, for game versions 3.290.1.0 and 3.300.0.0.

### Added

- Support for game version 3.300.0.0. The HUD corrections, the minimap, the map in the pause menu, the shoulder swap and the end of the loading screen work again there, after the update had switched them off.
- One build of the mod supports several game versions. Each part recognises the version by the game's code and uses the matching addresses.

## [1.0.0] - 2026-11-25

First release, built against ZHM Mod SDK v4.2.1 for game version 3.290.1.0.

### Added

- Every level is shown horizontally flipped, including 47, who becomes left-handed.
- UI, menus and subtitles stay readable.
- Prompts, world markers, off-screen indicators, detection arrows and hit markers are placed and pointed the mirrored way.
- The minimap is mirrored as a whole, the map in the pause menu horizontally or vertically, with readable labels and icons.
- Mouse, sticks, strafing and the SDK's FreeCam are reversed horizontally.
- Left and right audio channels are swapped, including surround pairs.
- The third person camera moves to the other shoulder.
- Toggle key (default `F7`), a settings window in the SDK overlay and `mirrormod.ini`.
- A log file and developer tools for tracing frames, input and the UI.


### Notes
All notable changes to MirrorMod are listed here. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and versions follow [Semantic Versioning](https://semver.org/).

The section of a version is used as the notes of its GitHub release, so every version needs one before it is released.