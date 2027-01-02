
# Changelog

### 2027-01-xx: version beta-9.7 - "xxx"

A major update introducing MMC3 mapper support, configurable
custom iScript opcodes, expanded SRAM-backed scripting capabilities,
and new gameplay and performance enhancements.

#### New Features

##### MMC3 Mapper Support
- Support MMC3 as an alternative to MMC1/SUROM for expanded ROMs.

##### Custom iScript Opcode Configuration
- Introduce `custom_iscript_opcodes`, a simplified configuration
  format with automatic opcode numbering and installation parameters.
- Preserve compatibility with existing opcode configurations.
- Automatically install shared runtime dependencies for extended
  string opcodes, replacing the `BankedStrings` general hack.
- Add optional SRAM backing to the following opcodes:
  - `IfAnyEnemy`, `IfAnyBoss`, `IfAnyEnemyOrBoss`,
    and `IfAnySpriteOfType`.
  - `SpawnEntityWithIScript`.
  - `IfNotGetItem` and `IfNotGetItemSilent`.
  - `MsgEx`, `MsgNoskipEx`, `MsgPromptEx`, and `IfMsgPromptEx`.
- Move the shared sprite type detection helper out of bank 12,
  freeing space for additional custom opcodes.

##### New Script Capabilities
- **Hero movement:** `AtlasDevWalkTo` for scripted hero movement
  while the game continues running.
- **Entity movement:** `AtlasDevEntityWalkTo` for scripted movement
  of NPCs and monsters while the game continues running.

##### New General Hacks and Gameplay Extensions
- `ManaBurn`: Configure mana damage independently of HP damage
  for individual sprites and Sugata's flash attack.
- `MagicResistance`: Configure per-sprite Deluge resistance at 0%, 25%, 50%, or 100%, without changing resistance handling for the other spells. The optional `push` parameter allows spell-induced knockback to be disabled per sprite, independently of damage and resistance.
- `AtlasExpPlungeAttack`: Increase weapon damage when attacking
  while falling.
- `AtlasExpPlungePause`: Briefly pause the action when landing
  a falling attack.
- `AtlasExpPlungeGlint`: Make the tip of the hero's weapon glint
  while falling.
- `AtlasExpPlungeShake`: Make enemies shake when struck by
  a falling attack.
- `AtlasExpRoomPages`: Allow revisited rooms to skip tilemap
  decompression by caching up to four screen tilemaps in memory.

#### Improvements and Bug Fixes
- `BuildingScreenConfig`:
  - Add `exit_palettes` for per-spawn overworld palette overrides.
  - Add `exit_music` for per-spawn music overrides.
  - Add `pal2mus` for automatic music selection based on the
    effective exit palette.
  - Allow all features to be configured independently without
    requiring the `spawns` parameter.
  - Avoid allocating unused runtime code and tables.
- `Misc`:
  - Add nine parameters for overriding or disabling hardcoded
    music changes.
  - Add configurable HP damage for Sugata's flash attack.
- `OintmentFix`: Allow Sugata's flash attack and poison protection
  to be configured independently, and ensure compatibility with
  `ManaBurn` regardless of installation order.
- `PermaDoors`: Add the `sfx` parameter to select the sound effect
  played when reusing an already unlocked door.
- `AtlasDevShadowEuraControl`: Add `magic=off` and optional
  SRAM backing.
- `BugFixes`: Add option `edge_clip_fix` which keeps the hero out of the wall when a hit pushes them over the right edge of the screen.
- Display placeholder graphics for invisible sprites in the editor,
  making them easier to identify and select.
- Fix stale iScript runtime hooks by deferring their installation
  to the ROM patching stage.

#### Compatibility and Infrastructure
- Add combined iScript assembly and ROM patching to the CLI
  `build-project` command through the `--iscript` option.
- Share hack installation state, address tracking, and SRAM
  allocation across iScript assembly and ROM patching.
- Support cross-stage address fixups for custom opcode
  implementations and their runtime dependencies.
- Generalize SRAM-backed opcode installation, allowing more
  custom opcode implementations to be relocated to SRAM.
- Verify combined build requirements for features with
  cross-stage dependencies.
- Add CRC32 verification for reference ROMs to help identify previously modified base ROMs.

#### Breaking Changes and Migration

##### Removal of BankedStrings

The `BankedStrings` general hack has been removed. The shared
runtime for extended string opcodes is now installed automatically
when any of `MsgEx`, `MsgNoskipEx`, `MsgPromptEx`, or
`IfMsgPromptEx` is configured.

Existing projects using `BankedStrings` must remove it from their
`general_hacks` configuration. Its former `sram` and `copy`
parameters can now be specified directly on the extended string
opcode declarations.

These parameters are aggregated across all four extended string
opcodes: if any opcode specifies `sram=true` or `copy=true`,
the corresponding option is also enabled for the shared runtime.
There is no need to repeat these parameters on every opcode.

Extended string opcodes require a combined build. Enable automatic
iScript assembly in the GUI or use `--iscript` with the CLI
`build-project` command.

##### Custom iScript Opcode Configuration

Custom iScript opcodes can now be declared using the
`custom_iscript_opcodes` string in `eoe_config_override.xml`,
rather than manually adding `Impl` entries to the `iscript_opcodes`
byte map.

The new format assigns opcode numbers automatically and supports
installation parameters using the same syntax as general hacks.

**Before (beta-9.6):**

```xml
<byte_to_string_maps>
    <byte_to_string_map name="iscript_opcodes">
        <entry byte="24" str="Impl=AtlasDevSetMusic" />
        <entry byte="25" str="Impl=ShowItem" />
        <entry byte="26" str="Impl=IfNotGetItem" />
        <entry byte="27" str="Impl=MsgEx" />
    </byte_to_string_map>
</byte_to_string_maps>

<strings>
    <string name="general_hacks">
        SRAM
        BankedStrings sram=true copy=false
    </string>
</strings>
```

**After (beta-9.7):**

```xml
<strings>
    <string name="custom_iscript_opcodes">
        AtlasDevSetMusic
        ShowItem
        IfNotGetItem
        MsgEx sram=true copy=false
    </string>

    <string name="general_hacks">
        SRAM
    </string>
</strings>
```

The new format also allows installation parameters to be specified
independently for supported opcodes. For example, to relocate
`IfNotGetItem` to SRAM:

```xml
<string name="custom_iscript_opcodes">
    AtlasDevSetMusic
    ShowItem
    IfNotGetItem sram=true
    MsgEx sram=true copy=false
</string>
```

The legacy opcode declaration format remains supported for
backward compatibility, but the new format is recommended for
all projects and is required when specifying opcode installation
parameters.

---

### 2026-12-18: version beta-9.6 - "Community"

A major update expanding the possibilities for custom sprites, programmable items, dynamic environments, and advanced scripting.

#### New Features

##### Sprite Graphics and Animation
- Edit sprite update handlers and animation start frames directly in the sprite metadata editor.
- Repurpose unused sprite IDs with custom graphics and animation sequences.
- Add new NPC animation frames, up to the 256-frame limit.
- Validate animation frame overlaps, CHR compatibility, and handler requirements.
- Add an optional dedicated shield-climbing animation frame, removing the dependency on the Hand Dagger's walking animation.

##### Dynamic Tilemap Changes
- Support multiple independently flag-controlled tilemap changes on the same screen.
- Add the `ApplyTilemapChanges` script opcode to trigger tilemap changes directly, regardless of flag state (while preserving compatibility with existing projects using the original tilemap change system)

##### New Script Capabilities

- **Sprite detection:** `IfAnyEnemy`, `IfAnyBoss`, `IfAnyEnemyOrBoss`, and `IfAnySpriteOfType`.
- **Sprite spawning:** `SpawnEntityWithIScript` for dynamically spawning sprites with individually assigned iScripts.
- **Location checks:** `IfWorldAndScreen`.
- **Music control:** `SetDefaultMusic`.
- **Dynamic dialogue:** `AtlasDevSayText`, `AtlasDevSayWord`, and `AtlasDevMsgWaitDismiss`.
- **Camera control:** `AtlasDevPanCamera` and `AtlasDevPanCameraEx`.
- **Inventory checks:** `AtlasDevIfInventoryFull`, supporting item-specific inventory checks.
- **Item acquisition:** `IfNotGetItem` and `IfNotGetItemSilent` for conditional item acquisition, branching if the item cannot be acquired, for example if the inventory is full.

##### New General Hacks and Gameplay Extensions
- **ItemPickupScripts:** Execute custom iScripts when collecting items, with different scripts assignable to individual instances.
- **ItemSpriteBehavior:** Control item sprite initialization, visibility, and removal through configurable conditions.
  - Support custom overworld items, including boss-locked rewards and ownership-dependent item visibility.
- **AtlasDevTriggerLayer:** Execute scripts when configured screen conditions are met.
- **AtlasDevItemTimers:** Display Hour Glass and Ointment countdowns through the HUD timer.
- **AtlasDevNewGameWarp:** Warp to a configured stage after completing the game.
- **AtlasDevDebugPages:** Display live game-state information on pause-screen pages.
- **AtlasDevGhostTrail:** A faint copy of the hero trails behind him as he walks.
- **AtlasDevTownsfolkPanic:** Townsfolk hurry about with a mark over their heads.
- **AtlasDevBloodcasting:** Allow spells to consume health when mana is insufficient.
- **AtlasDevShieldFront:** Keep the shield in front of the hero's body, with stock or redrawn hero frames.

#### Improvements and Bug Fixes
- Fix sprite processing corruption when enemy death scripts spawn or modify entities.
- Fix left/right Ctrl handling when selecting CHR tiles in the metatile editor.
- Improve `AtlasDevScreenTransition` left-blink positioning.
- Fix a rare hang in `AtlasDevFastBlink`.
- Make `AtlasDevSpawnEntity` and `AtlasDevDropItem` more robust when invoked from trigger scripts.
- `AtlasDevVerticalScroll`: Fix the scroll split, and add enemies=true to keep the sprites of both rooms on screen while a screen scrolls, horizontally or vertically.
- The GUI will remember the selected screen and renderer palette independently for each world (with a **Default** button to restore the original render palette)
- Add advanced fog CHR remapping for defining which chr-tiles will get the fog-effect for any tileset and metatile subset.
- Add options to disable the default XP rewards from Gloves and Ointment independently.
- Add Randumizer-compatible screen copy/paste:
  - `Ctrl+R`: Export screen data.
  - `Ctrl+Shift+R`: Import screen data.

#### Compatibility and Infrastructure
- Add support for the new randumizer SUROM region (`randum-512`)
- Expand SRAM backing and expanded-ROM compatibility across several AtlasDev hacks.
- Improve compatibility between the frame scheduler and other installed hacks.
- Improve cross-bank hack dependency management.

---

### 2026-11-23: version beta-9.5 - "Post-Mortem"

**Sprite Metadata Editor** (`Game Metadata > Sprites`)
- Added per-sprite editing of sprite types, collision box assignments, weapon hitboxes and interaction boxes.

**Graphics and Fonts**
- HUD graphics and 1 bit per pixel script fonts are now stored in the project XML.
- Added CHR import/export support for these CHR-banks under `Bg Gfx > Bg CHR`.

**New and Updated General Hacks**
- `EnemyScripts`: Allows enemies and bosses to execute iScripts when defeated.
- `ExtraTitleScreenChr`: Upload up to five custom CHR tiles for use on the title screen, either from a file or inline data.
- `ItemScripts`: Added option `clear=false`, allowing the item-use scripts themselves to decide if and when an item should be consumed.
- `Misc`: Added options for keeping vanilla items after use, configuring intro footstep sounds and fixing brief intro music playback when SRAM saves are enabled.
- `BugFixes`: Added an option to remove the stray pixel from the HUD digit `5`.

**New Managed Hacks** (`Settings > Advanced`)
- **Expanded Palettes**: Expands the palette pool from 31 to 256 palettes.
- **Expanded Cinematic CHR**: Adds separate intro and outro cinematic CHR banks in expanded ROMs, quadrupling available cinematic background graphics space.

**New Script opcodes**
- Added `ShowItem`, `GetItemSilent` and `ClearSelectedItem` opcodes.
- Added `AtlasDevShowMessageTimed`, a message command that waits for a configurable number of frames instead of player input.
- Added `AtlasDevItemBonus`, allowing equipment to grant attack and defense bonuses.
- Added `AtlasDevLargeGolds` for larger gold rewards and costs.
- Added `AtlasDevFlickerShare` to distribute sprite flicker among large enemies.

---

### 2026-10-15: version beta-9.4 - "Bank Heist"

**SRAM-Backed Hacks**
- Added support for storing hack code in ROM and copying it to SRAM at startup, allowing routines to execute without consuming precious ROM space, and without bank switching.
- Added optional `sram=true` support to numerous general hacks.
- Bank 15 overhead for SRAM initialization is as little as 9 bytes, and SRAM usage is reported.

**Extended Strings and Scripting**
- Added `MsgEx`, `MsgNoskipEx`, `MsgPromptEx` and `IfMsgPromptEx` script opcodes, allowing strings to be stored in additional banks in expanded ROMs.
- Added automatic allocation and deduplication of extended strings across configurable banks.
- Added assembly and disassembly support for extended strings.

**New General Hacks**
- `AtlasDevVerticalScroll`: Add vertical screen scrolling, with configurable bank and SRAM placement.
- `AtlasDevWindowFrame`: Configure window frames using custom color bands, corner shapes or one of eight predefined styles, without additional graphics, code or RAM.
- `AtlasDevFaxOptions`: Add a pause-screen menu for enabling and disabling supported AtlasDev hacks, with optional persistent settings in SRAM.
- `BuildingScreenConfig`: Configure building entry/exit directions, temple spawn rooms and the endgame room.
- `StageDoorDirection`: Preserve or override player facing direction during stage transitions via doors.
- `PushBlockScript`: Execute an iScript after pushing against a block for a configurable number of frames, with optional sound effects at an earlier threshold. Replaces vanilla push-block behavior, enabling dynamic tilemap changes and scripted events.
- `OtherWorldTransPal2Mus`: Apply palette-to-music rules during transitions between worlds.
- `Misc`: Added options for opening the inventory on the starting screen, removing the Hour Glass HP penalty and configuring invisible dialogue trigger dimensions.

**General Hack Improvements and Fixes**
- `AtlasDevLadderControl`: Fixed ladder bottom exits.
- `AtlasDevCombatFeel`: Fixed fast-walk centering.
- `AtlasDevLadderCrown`: Added expanded ROM compatibility, support for flush ladder tops and alignment values up to 8.
- `AtlasDevSetMusic` and `AtlasDevIfMusic` now automatically recognize the ROM's song count, with an optional override.
- `PermaDoors`: Added optional unlock sound and iScript execution when entering previously unlocked doors.
- `OintmentFix`: Added optional protection against poison damage.
- `FastStart`: Fixed starting mana initialization and the initial HUD display.
- `KillSwitch`: Added optional iScript execution when pressing A or B while paused, providing two programmable debug buttons.
- `BugFixes`: Added `silent_note_fix` to restore very low square-wave notes that can be incorrectly muted by the NES APU sweep unit.

**Documentation**
- Expanded general hack documentation, including SRAM-backed hack configuration and examples.
- Added a ROM layout reference covering vanilla and expanded ROMs, bank organization and address calculations.

---

### 2026-10-01: version beta-9.3 - "More of the Same"

#### General hacks

- Added `PermaDoors`, allowing key-locked doors to remain permanently unlocked after being opened.
- Added `FlagDoorRequirements`, extending door requirements with values 9-15 backed by extended flags, with optional failure iScripts.
- Added `OintmentFix`, fixing magic damage bypassing Ointment invincibility when a shield is equipped, with optional protection against Sugata's flash attack.
- Added `Respawn` script opcode for respawning at the current temple spawn point through the game's normal respawn path.
- Improved compatibility between `PermaDoors`, `AtlasDevSmartKeys`, and `FlagDoorRequirements`.
- Improved configurable bank placement and automatic trailing free-space detection for several hacks.

#### AtlasDev

- Added a large collection of configurable enemy behavior hacks.
- Added `AtlasDevPreventTextbox`, allowing scripts to run without opening a dialogue window.
- Added `AtlasDevLandingTuck`, providing a configurable landing pose after jumps using existing player graphics.
- Added `AtlasDevScreenTransition`, allowing scroll/blink screen transitions to be configured independently by direction.
- Added `AtlasDevFastBlink`.
- Added `AtlasDevStatusWard`, with configurable force and field graphics.
- Added a dialogue-safe `ShowInventoryMenu` script opcode.
- Added runtime flag control to `AtlasDevSmartKeys`.
- Improved `AtlasDevRunControl` behavior.
- Hardened scheduler and visual-effect patch validation and ownership checks.

#### Editor and workflow

- Added options to automatically rebuild existing iScript, bScript, mScript, misc and MML sources before creating ROM or IPS output.
- Config overrides beside the loaded ROM are now preferred over the application-directory override.
- Door requirement labels can now be extended through project config overrides, allowing custom requirements such as those provided by `FlagDoorRequirements` to appear in the editor.
- Restored `Apply External ROM Changes` as a debug option.

#### Other

- Fixed SRAM support for NES 2.0 ROMs by configuring PRG-NVRAM when enabling battery-backed saves.
- Added configurable enemy HUD behavior.
- Added configurable sprite construction speed and PPU drain behavior.
- Avoid duplicate room sprite uploads.
- Expanded the script opcode documentation with missing script-register opcodes and additional examples.
- Fixed and clarified several documentation entries and examples.

---

* 2026-09-13: version beta-9.2 - "Crowning Achievement"

> AtlasDev gameplay hacks

A large new set of gameplay hacks expands what can be changed in the running game, including movement, combat and enemy behavior. Several behaviors can be controlled at runtime through extended flags or scripts, allowing abilities and movement characteristics to be gained, lost or changed during play.

* `AtlasDevFallControl` replaces the fixed vanilla fall with configurable fall curves and air steering, with optional runtime switching.
* `AtlasDevJumpControl` adds coyote time, jump buffering, short hops and air jumps. The behavior can be enabled during play, allowing scripts to grant or remove advanced jumping abilities.
* `AtlasDevLadderControl` controls climbing speeds and allows attacking on ladders. Speed and attack behavior can be switched independently through extended flags.
* `AtlasDevLadderCrown` adds configurable behavior for exiting from the top of ladders, including crown/floor handling, room policies, alignment and down-hold behavior.
* `AtlasDevRunControl` adds configurable running behavior.
* `AtlasDevCombatFeel` controls walking acceleration and speed, damage invincibility, knockback, attack timing and movement while attacking.
* `AtlasDevEnemyStats` scales enemy HP, damage, XP, Gold drops and stagger, with ready-made difficulty profiles.
* `AtlasDevSmartKeys` automatically uses a matching carried key when opening a locked door without changing the selected item.
* `AtlasDevSmartMattock` lets the player dig with a carried Mattock without selecting it first, including optional walk-into-rock digging.
* `AtlasDevSirGawaineControl` and `AtlasDevWolfmanControl` replace the sword dwarves' broad vanilla attack behavior with configurable step-back, lunge, sword reach and timing behavior.
* Shared gameplay profiles allow the movement and combat hacks to be combined into consistent styles inspired by other action games.

Together these solve a number of movement and combat limitations that previously required much more invasive game-specific code, while also making them available as reusable, configurable hacks.

> Other general hacks

* `TextSpeed` makes dialogue speed configurable and adjusts text sounds appropriately at higher speeds.
* `ItemScripts` routes configured item use to custom iScripts, including item IDs outside the vanilla usable-item table.
* `ConditionalScript` makes NPC interactions and invisible triggers conditional on extended flags, allowing one-time events and scripts that appear or disappear as game state changes.
* ...and more

> SRAM saves

* Added optional battery-backed SRAM saving as an alternative to the password system, via general hack `SRAM`.
* Gurus save the configured game state directly to SRAM, and CONTINUE loads it without entering the password screen.
* Saves use validation, checksums and incomplete-write protection.
* The persisted RAM ranges are configurable, allowing hacks and expanded game state to participate in saves.
* The start screen detects whether a valid save exists, prevents invalid CONTINUE attempts and can optionally indicate save availability through palette attributes.
* Gold and XP can optionally be restored exactly from the save and/or preserved across death.
* Added absolute spawn restoration for saves that need to restore location directly rather than through the vanilla temple spawn tables.
* SRAM installation and start-screen integration are region-aware.

> Scripting

The AtlasDev scripting extensions also grew substantially, giving scripts more control over gameplay state and making more complex runtime behavior possible without dedicated game code.

* Added inventory operations for equipping, testing, using and clearing carried items, plus inventory-full checks.
* Added player operations for damage, invincibility, knockback, forced jumps, velocity and attacks using the game's existing player systems.
* Added `AtlasDevRandomVar` and related random-event recipes for script-controlled random outcomes.
* Added additional register operations including copy, swap, flag reads, RAM reads and frame-counter access.
* Added control-flow operations for loops, switch-style dispatch and random-chance branches.
* Added variable-driven metatile writes.
* Added timed-effect script controls.
* Reduced the size of the variable opcode implementations through shared operand handling.

> Graphics importing

* Reworked world graphics importing around the core graphics library rather than GUI-specific SDL surfaces.
* Added advanced custom world graphics imports with explicit world, tileset, palette, metatile and CHR ranges.
* Added writable CHR ranges so part of a tileset can be rebuilt while preserving graphics outside the selected range.
* Added core RGB image and PNG loading/saving support.
* Added detailed documentation covering CHR, tilesets, metatiles, palettes, graphics importing and `DynamicTilesets`.
* Expanded ROMs now reserve unused tilemap banks for injected hacks and other data instead of unnecessarily consuming expansion space.

> Other

* Reorganized the project control window and simplified its common actions.
* Added `!=` support to ROM configuration conditions, including detection of dynamically installed randomizer hacks.
* Improved region handling and validation for general hack installation.
* Extended the internal 6502 pseudo-assembler with additional instructions and generalized absolute, low-byte and high-byte label references.

---

* 2026-08-30: version beta-9.1 - "Caution to the Wind"

⚠️ Breaking Change
> Same-world transition palette-to-music is no longer a front-end option. The previous toggle and fixed config injection points have been removed. To retain this behavior, enable the SameWorldTransPal2Mus general hack in eoe_config_override.xml.

* Scripting

  * Added many new `AtlasDev` opcodes for palette/PPU effects, maps, warps, entities, combat, magic, timed effects, transient variables and other advanced scripting.
  * Added script recipes and expanded scripting documentation.

* General Hacks

  * Added configurable general hacks with parameters and dynamic free-space allocation across PRG banks 12, 14 and 15.
  * Added **FastStart**, **FlexibleItems**, **QuestFlagItemDrops**, **BossLockedItems**, **FogRules**, **DynamicTilesets** and **SameWorldTransPal2Mus**.
  * Added **AtlasDevFrameScheduler**, an NMI-driven scheduler subsystem by **mal.exe** for frame-based runtime effects. New **DayNightCycle**, **InfectedTint** and **TimeOfDay** hacks build on the scheduler.
  * Added documentation and improved configuration examples for general hacks.

* ROM & Graphics

  * Added optional **Double Tileset** support.
  * Added per-screen **Dynamic Tilesets**.
  * Added fog CHR remapping and the `fogremap` CLI command.
  * Added CLI support for expanding vanilla ROMs to **32-bank SUROM**.

* CLI

  * Added `xproj` / `bproj` for extracting and rebuilding complete projects.
  * Added patch subsystem skipping and cinematic overflow options.
  * Improved CLI error handling, platform builds and runtime paths.

* Editor

  * Added vector font and a font scaling option in `Settings > Rendering`.
  * Added mergeable config maps and multiline configuration strings.
  * Moved ROM/XML loading, saving, validation and patching into `eoe_core`, shared by the GUI and CLI.
  * Hardened project validation, hack installation and script handling.

* Documentation

  * Added general hack documentation and a script recipes cookbook.
  * Expanded advanced modding and configuration examples.

Thanks to **mal.exe** for the extensive scripting, general hack, documentation and reliability contributions in this release.

---

* 2026-08-15: version beta-9 - "Unity"

  * **Unified FaxIScripts and Echoes of Eolis under the Echoes of Eolis name**, with the existing applications now distributed as `eoe` and `eoe-cli`
  * Added a **Scripting window** for iScripts, bScripts, mScripts, MML, miscellaneous data, MIDI, and LilyPond workflows
  * Greatly expanded configurable iScripts, with multi-argument opcodes, hot-reloaded definitions, improved validation and new generic RAM operations. Numerous opcode implementations for dialogue, sprites, audio, visual effects and more were contributed by [mal.exe](https://github.com/malexe3169)
  * bScript assembly no longer clears unused script space automatically, and clearing unused sprite graphics space (banks 6, 7 and 8) is now a configurable option
  * Reworked and expanded all **documentation** after unifying the core

* 2026-08-01: version beta-8.2 - "Game Changer"

  * Ensure the stage-world door hack is applied at ROM patching time when necessary
  * Renamed ```Command Byte``` to ```Event Handler```
  * Automatically detect spawn point count from ROM
  * Automatically detect screen event handler count from ROM
  * Various fixes and internal improvements

* To support the new [advanced scripting features](./advanced-modding.md):
  * Generate persistent door assembly directly from the editor (Settings > Advanced)
  * Copy tilemap changes directly from the editor for use with the advanced modding toolset (```Ctrl+Shift+C``` and ```Ctrl+Alt+C```)
  * Added support for parsing custom opcode implementation (```Impl```) definitions

* 2026-06-27: version beta-8.1 - "4D Pocket"

  * Same-World Transition Palette-to-Music (Advanced Settings)
    * Added an optional ROM hack enabling palette-to-music mapping for same-world transitions
    * Fully compatible with the native stage-door hack
  * Tilemap Rendering
    * Added optional rendering of two-step diagonal adjacent screens
    * Added optional handling of ambiguous diagonal screen connections
  * Stage Door Compatibility
    * Preserve same-world door format across xml load/save
    * Automatically apply the stage-door rom hack on xml load if the rom does not already have the patch applied
    * Warn when loading legacy projects with ambiguous door formats
  * ROM Hacking
    * The ROM hack injection points are now configurable through the configuration xml

* 2026-06-26: version beta-8 - "Anywhere Door"

  * Stage Door Hack
    * Added native support for the same-world to other-stage door hack, vastly increasing door flexibility
    * Existing same-world doors are migrated automatically when the hack is applied
    * ROMs using this hack are detected automatically when loaded
    * Other-stage doors are treated as first-class references throughout the editor, world visualizer and game reference graph
  * Settings
    * Added a centralized settings window for editor configuration
    * Added fine-grained control over ROM patching categories
    * Added rendering and editor options previously only available through the settings xml
  * Improved Expanded MMC1 ROM Support
    * Added support for placing tilemap data in all usable PRG banks of ROMs using submappers like SUROM and SXROM
    * Automatically duplicates bank 15 static data into bank 31 when required, ensuring expanded ROMs remain consistent after patching
  * Linux Support
    * Added CMake build support and Linux and macOS build instructions
    * Verified builds with both GCC and Clang

* 2026-06-11: version beta-7.21 - "Varnish"

  * Rendering
	* Fixed excessive SDL render-target switching during screen composition
	* Reduced memory usage and improved renderer stability on some systems
	* Impact may vary depending on graphics hardware and driver behavior
  * Internal
	* Replaced stb_image with lodepng for embedded icon-overlay png decoding
	* Reduced executable size and simplified dependency management
	* Prepared infrastructure for future data xml format migration

* 2026-06-07: version beta-7.2 - "Canvas"

  * Main Editor
	* Added zooming and panning support to the main editor window
	* Added optional border rendering of scroll-adjacent screens
	* Rendering now uses exact pixel colors without interpolation, improving sprite and tile inspection
	* Added support for inverting mouse-wheel zoom direction in ```eoe_settings.xml``` for systems that report wheel input differently

  * Camera Controls
	* Ctrl + Mouse Wheel: Zoom on cursor position
	* Ctrl + Plus / Minus: Zoom in or out centered on the current view
	* Middle Mouse Drag: Pan the view
	* Space + Left Mouse Drag: Alternative panning mode for systems without a middle mouse button
	* Escape: Reset camera and close all optional windows
	* B: Toggle display of adjacent screens
	* Arrow Buttons: Follow screen scrolling connections

  * World Visualization
	* PNG export can now display screen ID labels
	* PNG export can now display other-world destinations (other-world transitions and stage doors)
	* Holding Shift while exporting generates PNG exports for all worlds
	* Improved same-world transition deduction by selecting the most appropriate scroll connection instead of the first valid match

  * Configuration System
	* Configuration constants can now be conditionally enabled based on ROM data values, allowing fine-grained control within ROM regions (currently only used to separate randomizier ROMs with and without hacked sameworld doors)

* 2025-05-31: version beta-7.1 - "Atlas"

  * Added parameterized world visualization as PNG-image exports
  * Updated item graphics configuration to match the most common in-game palette
  * Added automatic selection of newly created sprites

* 2025-05-25: version beta-7 - "Absolute Cinema"

  * Cinematic Editor
	* Added a cinematic editor for the intro and outro sequences
	* Player traversal paths, positions, velocities, and depth thresholds can now be edited
	* Added editing support for decorative outro objects such as waterfall placement and ripple movement
	* Added BMP import/export support for all cinematic animation frames
	* Sprite palettes for cinematic sequences can now be edited directly in the frontend
	* The original engine’s outro cinematic logic appears sensitive to modifications of the first outro X-velocity entry. Certain altered trajectories may prevent the sequence from terminating correctly. This behavior reproduces on an unmodified original ROM and is considered an original engine quirk rather than an editor issue.
  * Same-World Doors in Towns
	* Added support for same-world doors in the Towns world
	* The editor now patches the original engine’s destination allocation logic, allowing same-world and building doors to coexist in Towns as long as the total number of unique destinations remains below 64
  * Configuration
	* Added support for sparse region configuration inheritance, reducing duplication between compatible ROM regions
	* Added configuration for [New Game+](https://github.com/UnsavoryMaggot/Faxanadu-Retranslation)

* 2025-05-02: version beta-6.3 - "First-Class Housing"

  * Full Buildings World Support
	* The buildings world now behaves like all other worlds; you can freely add and remove screens.
	* Note: Each added building screen consumes 4 bytes in bank 15.
  * Screen Reference Listing
	* Added functionality to list all incoming references to a selected screen.
  * Metatile Reference Listing
	* Added functionality to list all references to a selected metatile.
	* This is especially useful for identifying metatiles that are used across screens with different tilesets. During BMP import, metatiles associated with other tilesets will be left unchanged, which may lead to unwanted results. The data integrity analysis will warn when such cross-tileset usage is detected.

* 2025-04-09: version beta-6.2 - "The Guru's Revelation"

  * Dynamic palette to music mapping! You’re no longer limited to the original fixed table. Every palette used when passing through a same‑world door can now have its own music track. This opens the door to region‑specific ambience, thematic transitions, and custom world moods.
  * Spawn points are no longer capped at the original 0–7 range. You can now create additional spawn‑setting scripts using [eoe-cli](./scripting-guide.md) and assign them to new building NPCs. Echoes of Eolis automatically updates mantra encoding/decoding logic to support any number of spawn points you define.
  * Added undo/redo for manual metatile definitions

* 2025-04-02: version beta-6.1 - "A Better Frame of Reference"

  * Move tilemap and palette clipboards to OS-level (text-based, supports copy/paste across editor instances, and even text editors)
  * Add partial ROM reload (re-read loaded ROM from disk and set it as the new base ROM, and refresh iScript contents and music count) This makes it possible to keep a ROM open in the editor while applying changes to it from the outside.
  * Make NPC sprite gfx config handler-centric rather than being based on Sprite IDs; move GUI sprite rendering overrides into config and improve load robustness. This ensures no configuration changes are needed even if new npcs are re-defined with different handlers.
  * Deduplicate door destination data; replace door-count limits with the true constraints, which is the number of unique destinations
  * Replace fixed range transition allocation with free-range allocator in bank 15 (cross-range packing + deduplication) "Free space"-blocks can be arbitrarily defined in config, so no bytes are left unused. This also leaves more space for custom ROM hacks at the end of bank 15.
  * Add persistent editor settings (eoe_settings.xml)
  * Improve data integrity analysis:
    * Validate (0,0) door destinations
    * Add tilemap size tracking with 95% / 100% warnings
  * Preserve sprite-0 hit CHR tile during BMP import for the common sprite chr-bank (no longer hardcoded)
  * Bug fixes:
	* Fix decoding bug for next/previous-stage doors in the Towns world (no such doors exist in the original game)
	* Ensure that Other-World transitions are taken into account when determining if a screen has references

* 2025-03-22: version beta-6 - "Frames of Reference"

  * New sprite graphics pipeline (BMP import/export for frames: NPCs, items, UI, player, portraits)
  * Verified lossless round-trip on original data (all regions)
  * ~1800+ bytes saved on original data via improved deduplication and packing
  * Full rebuild of sprite data (banks 6, 7, 8)
  * CHR import/export support
  * Basic animation frame editor (manual editing)
  * Snapshot stack (undo for frames and CHR banks)
  * Updated sprite names and improved GUI rendering
  * The data integrity analysis will warn you if the total number of dynamic chr-tiles loaded into the ppu for any screen exceeds the limit of what the game can handle. (when having too many big sprites on the same screen, for example)
  * Can no longer add more than 8 sprites to a screen, which is the maximum allowed by the game engine
  * World Metadata: New metatiles are created as copies of the selected metatile

* 2025-03-05: version beta-5.31

  * Emergency bugfix: Adding more than 256 metatile definitions to any world would cause an unhandled error to occur in the renderer pipeline.

* 2025-02-22: version beta-5.3 - "Literally Miscellaneous"

  * Add tileset and image chr-bank views to the gfx editor - giving a visual overview of the various chr banks - showing which chr-tiles are editable, read-only, unusable and unrelocatable
	* Add support for exporting editable portions of chr-banks to chr-files that can be edited in external tools
	* Add support for importing chr-files to replace chr-banks
	* Add highly advanced option to canonicalize chr-banks for deterministic chr-ordering
  * EoE will now detect interaction script count and muisc track count from ROM data, instead of relying on configuration constants. The application will allow assigning music and scripts freely depending on these counts
  * Add cross-tileset metatile usage check for Building screens in the data integrity analysis (this should be avoided as it causes problems for chr bank re-ordering)
  * Generate door requirement overlay graphics from the Item Gfx tilemap, rather than relying on hard-coded chr-indexes - icons could be garbled after chr-banks were reordered by bmp imports
  * Add support for configuration file override (eoe_config_override.xml) so user overrides do not need to be merged for each new release
  * Bundled with version 0.7 of the [script assembler](./scripting-guide.md), which has the following important new features:
	* Miscellaneous data interface for modifying static data (strings, sprite parameters, weapon and magic parameters etc)
	* Supports dynamic sizing of the iScript entrypoint table - meaning more scripts can be added

* 2025-02-04: version beta-5.2

  * Added new keyboard shortcuts:
	* Ctrl+S: Save xml
	* Ctrl+Shift+L: Load xml
	* Ctrl+P: Patch ROM (generate out-file)
	* Ctrl+Shift+P: Patch ROM in place (patch loaded ROM directly)
  * Bundle release with version 0.6 of the [script assembler](./scripting-guide.md):
	* The assembler supports extracting and assembling behavior scripts
	* The [MML documentation](./mml-guide.md) was updated with instructive exampels graciously provided by [Jessica](https://www.romhacking.net/community/9037/)
  * Holding Alt when patching ROM enables semi-static patching mode, which generates ROMs compatible with the [Faxanadu Randomizer](https://github.com/Notlobb/Randumizer). Will not patch sprites, metadata or screen connections and transitions.
  * Fixed an oversight where only the left ctrl and shift buttons were considered in some contexts
  * Fixed a bug where the window position stored in ```eoe_os_window.cfg``` would not recover after a monitor setup change

* 2025-01-28: version beta-5.1 - "Tying Up Loose Ends"

  * Added undo/redo for screen tilemap edits (250-step history)
  * Added undo/redo for palette edits (250-step history)
  * Added a palette clipboard for copying and pasting entire palettes
  * World tileset chr-data is now stored in the data xml
  * Game gfx images are now stored in the data xml (tilemap, attribute table, chr-tiles and palettes)
  * Added full support for ROM region US revision A in the configuration xml (differs from EU version only in the music data)
  * The application now asks for confirmation before closing when a ROM is loaded

* 2025-12-21: version beta-5 - "Extreme Makeover"

  * Added BMP import/export for world graphics, title, intro, and outro screens, with automatic CHR and attribute-table reconstruction.
  * Added full palette editor for all world palettes and title/intro/outro palettes.
  * Expanded scene metadata: default music, tileset selection, and entry positions.
  * Added editor for palette-to-music mapping used for same‑world door transitions.
  * Added fog metadata editor for world/palette combinations.
  * Added HUD attribute-table editor with preview.
  * World tileset definitions are now loaded from ROM instead of being hard‑coded.
  * Metatiles can now reference any CHR tile index.
  * Window position and state are now saved at OS level.
  * Added palette override for rendering screens without modifying game data.
  * The metatile picker draws metatiles using their actual sub-palette

* 2025-11-29: version beta-4 - "Shifting Worlds"

  * Optimized tilemap placement: The editor now dynamically distributes the eight world tilemaps across available ROM banks, eliminating the rigid fixed layout of the original game. This includes support for placing tilemap data in previously unused banks, unlocking new storage capacity. We are now breaking an invariant that has existed for almost forty years.
  * Building Sprite Set editor: World 4 (Buildings) now supports direct visual editing of sprite sets. We also enabled the "Enter Door"-button for doors to buildings, in which case the door's screen and sprite set both will be selected.
  * Gridline toggle in tilemap window: Developers can enable or disable gridlines for clearer visual alignment when editing maps.
  * Default palette: The palette used to render screens will not go back to the world's default palette whenever you change screens via the slider. If you navigate to another world, however, it will revert to the default again.
  * Configurable NES palette: The palette definition has been moved into the configuration XML, allowing custom overrides and experimentation with color schemes.
  * Cursor tile coordinate tooltip: When not in tilemap editing mode, the mouse cursor tile coordinates on the tilemap will show as a tooltip to make it a little easier to set door destinations and such.

* 2025-11-22: version beta-3 - "Expanding Beyond"

  * We show iScript code directly in the editor, with syntax highlighting. To actually edit and assemble the code, however, you need to use a separate tool like [eoe-cli](./scripting-guide.md).
  * We introduce a configuration xml file with region definitions, and constants needed by the editor per region. We now support all major regions, and two ROM hacks, by default.
  * Block Property icon overlays - We can toggle icon overlay rendering for each block property. Currently I am using my own placeholder graphics, but if anyone wants to contribute graphics let me know
  * Door Requirement icon overlays - We can toggle overlays for door requirements too (keys and rings)
  * Sprite animations - Sprites can be rendered using all of their animation frames
  * Made some internal adjustments to sprites which have different positional offsets in the game data versus how they are actually rendered
  * Improved sprite descriptions and categories by verifying the animations in the editor versus actual in-game rendering and behavior
  * Screen tilemap rendering - Some screens in the Buildings world and Mist were rendering slightly incorrectly due to a NES tile mismatch between the editor and the actual game. This has been fixed.
  * We allow patching ROM files in-place by holding shift when using the patch ROM-button
  * Will not show message "clipboard data pasted" when only showing the selection rectangle

* 2025-11-14: version beta-2 - "Coming to Life"

  * The editor will extract sprite graphics and metadata when loading a ROM-file, and present them in the UI during sprite-editing
  * Added support for defining the game-wide "Jump-On" tile animation. This is a feature supported by the original game, but it was left unused.

* 2025-11-01: version beta-1 - "Opening the Gates"

  * Initial release
