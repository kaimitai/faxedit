<hr>

# General Hacks

<hr>

[Echoes of Eolis](https://github.com/kaimitai/faxedit) ships a library of optional general hacks: self-contained gameplay and engine modifications that are enabled from the configuration and injected into the ROM at build time. Unlike the extended script opcodes, a general hack needs no script changes at all — enabling it is the whole integration.

General hacks are completely optional. A project that enables none of them produces behavior identical to the original game. Installers validate their parameters and available output capacity, and newer engine-level installers also verify their hook preimages. Some legacy installers do not yet verify every overwritten byte, so use a ROM compatible with the selected configuration region and do not assume arbitrary pre-patched ROMs can safely compose with every hack.

This document describes the hacks in the current library and their parameters. It assumes you are familiar with the configuration override system described in the [advanced modding documentation](advanced-modding.md).

> **Warning:** Treat patched ROMs as build outputs and always rebuild from a clean base ROM.

> General hacks are not automatically removed when a ROM is patched again. If you build a ROM with hacks A, B and C, then load that ROM and rebuild it with only hacks D, E and F, hooks, injected code and other changes from A, B and C may remain in the ROM.

> Repatching can also consume additional free space even when installing the same hacks. Some hacks that support bank switching can automatically locate free space when no explicit address is configured. When run against an already patched ROM, previously injected code is no longer considered free, so another copy may be installed elsewhere. Repeating this can progressively consume the available space until the bank runs out.

> Keep a clean base ROM and generate patched ROMs from it. Your project XML, config overrides, ASM/music sources and other source files should be considered the authoritative project state rather than changes made directly to a generated ROM.

<hr>

## Table of Contents

- [Enabling General Hacks](#enabling-general-hacks)
- [SRAM-Backed Hacks](#sram-backed-hacks)
  - [Requirements](#requirements)
  - [Backing ROM configuration](#backing-rom-configuration)
  - [Choosing which hacks to install in SRAM](#choosing-which-hacks-to-install-in-sram)
- [Hacks by Purpose](#hacks-by-purpose)
- [The Library](#the-library)
  - [KillSwitch](#killswitch)
  - [SameWorldTransPal2Mus](#sameworldtranspal2mus)
  - [OtherWorldTransPal2Mus](#otherworldtranspal2mus)
  - [FastStart](#faststart)
  - [QuestFlagItemDrops](#questflagitemdrops)
  - [BossLockedItems](#bosslockeditems)
  - [FlexibleItems](#flexibleitems)
  - [FogRules](#fogrules)
  - [DynamicTilesets](#dynamictilesets)
  - [PoisonPickup](#poisonpickup)
  - [SRAM](#sram)
  - [TextSpeed](#textspeed)
  - [BugFixes](#bugfixes)
  - [ConditionalScript](#conditionalscript)
  - [ItemScripts](#itemscripts)
    - [Item List](#item-list)
  - [ItemPickupScripts](#itempickupscripts)
  - [ItemSpriteBehavior](#itemspritebehavior)
    - [Item IDs](#item-ids)
  - [EnemyScripts](#enemyscripts)
  - [PermaDoors](#permadoors)
  - [FlagDoorRequirements](#flagdoorrequirements)
  - [OintmentFix](#ointmentfix)
  - [ManaBurn](#manaburn)
  - [MagicResistance](#magicresistance)
  - [BuildingScreenConfig](#buildingscreenconfig)
  - [StageDoorDirection](#stagedoordirection)
  - [PushBlockScript](#pushblockscript)
  - [ExtraTitleScreenChr](#extratitlescreenchr)
  - [Misc](#misc)
  - [AtlasDevFrameScheduler](#atlasdevframescheduler)
  - [AtlasDevDayNightCycle](#atlasdevdaynightcycle)
  - [AtlasDevInfectedTint](#atlasdevinfectedtint)
  - [AtlasDevTimeOfDay](#atlasdevtimeofday)
  - [AtlasDevStatusWard](#atlasdevstatusward)
  - [AtlasDevJumpControl](#atlasdevjumpcontrol)
  - [AtlasDevFallControl](#atlasdevfallcontrol)
  - [AtlasDevLadderControl](#atlasdevladdercontrol)
  - [AtlasDevLadderCrown](#atlasdevladdercrown)
    - [Flush ladder tops](#flush-ladder-tops)
  - [AtlasDevSmartKeys](#atlasdevsmartkeys)
  - [AtlasDevEnemyStats](#atlasdevenemystats)
  - [AtlasDevEnemyHud](#atlasdevenemyhud)
  - [AtlasDevCombatFeel](#atlasdevcombatfeel)
  - [AtlasDevRunControl](#atlasdevruncontrol)
  - [AtlasDevSmartMattock](#atlasdevsmartmattock)
  - [AtlasDevSirGawaineControl](#atlasdevsirgawainecontrol)
  - [AtlasDevWolfmanControl](#atlasdevwolfmancontrol)
  - [AtlasDevScreenTransition](#atlasdevscreentransition)
  - [AtlasDevFastBlink](#atlasdevfastblink)
  - [AtlasDevLandingTuck](#atlasdevlandingtuck)
  - [AtlasDevSpriteSpeed](#atlasdevspritespeed)
  - [AtlasDevPpuDrainUnroll](#atlasdevppudrainunroll)
  - [AtlasDevQueueLess](#atlasdevqueueless)
  - [AtlasDevPreventTextbox](#atlasdevpreventtextbox)
  - [AtlasDevMaskmanControl](#atlasdevmaskmancontrol)
  - [AtlasDevHornetControl](#atlasdevhornetcontrol)
  - [AtlasDevYuinaruControl](#atlasdevyuinarucontrol)
  - [AtlasDevBihorudaControl](#atlasdevbihorudacontrol)
  - [AtlasDevYareekaControl](#atlasdevyareekacontrol)
  - [AtlasDevRipasheikuControl](#atlasdevripasheikucontrol)
  - [AtlasDevNagaControl](#atlasdevnagacontrol)
  - [AtlasDevPakukameControl](#atlasdevpakukamecontrol)
  - [AtlasDevSugataControl](#atlasdevsugatacontrol)
  - [AtlasDevGiantBeesControl](#atlasdevgiantbeescontrol)
  - [AtlasDevZorugeriruControl](#atlasdevzorugerirucontrol)
  - [AtlasDevNecronAidesControl](#atlasdevnecronaidescontrol)
  - [AtlasDevIshiisuControl](#atlasdevishiisucontrol)
  - [AtlasDevTamazutsuControl](#atlasdevtamazutsucontrol)
  - [AtlasDevBorabohraControl](#atlasdevborabohracontrol)
  - [AtlasDevMagmanControl](#atlasdevmagmancontrol)
  - [AtlasDevKingGrieveControl](#atlasdevkinggrievecontrol)
  - [AtlasDevNashControl](#atlasdevnashcontrol)
  - [AtlasDevExecutionHoodControl](#atlasdevexecutionhoodcontrol)
  - [AtlasDevShadowEuraControl](#atlasdevshadoweuracontrol)
  - [AtlasDevVerticalScroll](#atlasdevverticalscroll)
  - [AtlasDevFaxOptions](#atlasdevfaxoptions)
  - [AtlasDevWindowFrame](#atlasdevwindowframe)
  - [AtlasDevItemBonus](#atlasdevitembonus)
  - [AtlasDevItemTimers](#atlasdevitemtimers)
  - [AtlasDevFlickerShare](#atlasdevflickershare)
  - [AtlasDevShieldFront](#atlasdevshieldfront)
  - [AtlasDevLargeGolds](#atlasdevlargegolds)
  - [AtlasDevTriggerLayer](#atlasdevtriggerlayer)
  - [AtlasDevNewGameWarp](#atlasdevnewgamewarp)
  - [AtlasDevDebugPages](#atlasdevdebugpages)
  - [AtlasDevGhostTrail](#atlasdevghosttrail)
  - [AtlasDevTownsfolkPanic](#atlasdevtownsfolkpanic)
  - [AtlasDevBloodcasting](#atlasdevbloodcasting)

<hr>

## Enabling General Hacks

General hacks are listed in a `general_hacks` string in the configuration, one hack per line, with optional `key=value` parameters after the name. The entry can be scoped to a region with the `region` attribute.

```xml
<strings>
	<string name="general_hacks" region="us">
		KillSwitch
		FastStart gold=2000 ring_of_elf=false
		FlexibleItems price=250
		FogRules rules=0:1+0:3+7
	</string>
</strings>
```

Hacks are installed in the order listed. An unknown hack name or an invalid parameter stops the build with an error. Numeric parameters accept decimal, `$` or `0x` hexadecimal, and `%` binary.

<hr>

## SRAM-Backed Hacks

Many general hacks support installation in SRAM instead of ROM. This provides approximately 6 KB of additional space for custom code without requiring bank switching when executing it.

| parameter | default | meaning |
| --- | --- | --- |
| `sram` | `false` | Install the hack in SRAM instead of its normal ROM location. |

For example:

```xml
  <string name="general_hacks">
      SRAM
      FogRules rules=0:1+1:6+2+5:7+5:8+5:9+7 sram=true
      PermaDoors sound=true sram=true
      ConditionalScript npc=false trigger=false sram=true
      FastStart gold=56667 ring_of_elf=true sram=true
      OintmentFix sugata=true sram=true
      BossLockedItems enemies=false sram=true
      FlexibleItems price=5000 wep_indoors=true sram=true
  </string>
```

SRAM-backed code is stored in a designated ROM bank and copied into SRAM during game initialization. The hooks can then call it directly, without switching banks.

The SRAM code area starts at `$6806`, immediately after the savefile, and extends to `$7FFF`. All SRAM-backed hacks share this space and are installed contiguously.

If any SRAM-backed hacks are installed, a 9-byte trampoline is added to the fixed ROM bank 15. The loader itself resides in the backing ROM bank, keeping the fixed-bank overhead minimal.

### Requirements

SRAM-backed hacks require a ROM with SRAM support. This can be a ROM that already supports SRAM, or one where the `SRAM` hack is included in the installation list.

Installation fails if SRAM backing is requested without SRAM support. For this reason, `sram=false` is the default for all hacks.

### Backing ROM configuration

The ROM bank and starting CPU address used to store SRAM-backed code are configurable through these constants:

```xml
<!-- sram code backing ROM -->
<const name="sram_code_bank" region="en-transl,512" value="27" />
<const name="sram_code_bank" value="9" />
<const name="sram_code_addr" region="en-transl,512" value="$8000" />
<const name="sram_code_addr" value="$a700" />
```

| ROM type | Default bank | Starting address |
| --- | --- | --- |
| Standard ROMs | 9 | `$A700` |
| Expanded ROMs (`en-transl`, `512`) | 27 | `$8000` |

Standard ROMs use approximately the last third of bank 9 for SRAM backing. Expanded ROMs have a dedicated backing bank, making space management considerably easier.

**Important:** When using SRAM-backed hacks on standard ROMs, do not select bank 9 with automatic address allocation for other hacks. The normal ROM allocation mechanism can conflict with the SRAM backing cursor, causing overlapping code and corrupting the ROM.

If bank 9 must also be used for other hacks, addresses must be managed explicitly to avoid overlapping the SRAM backing area.

### Choosing which hacks to install in SRAM

In general, enabling `sram=true` wherever supported is recommended. The installer manages the SRAM allocation automatically, placing code contiguously without requiring users to choose individual addresses.

SRAM-backed hacks have several advantages:

- They do not consume the normal free ROM space used by other hacks, apart from the shared 9-byte trampoline in bank 15.
- They execute without bank switching.
- Multiple hacks share the same automatically managed SRAM allocation.
- They relieve pressure on the limited free space in the fixed bank 15.

The available SRAM space is limited to approximately 6 KB. If this becomes exhausted, some hacks must be installed normally instead. ROM banks 12, 14 and the fixed bank 15 can still be used for hacks, subject to their available space.

Expanded ROMs are particularly convenient because they provide additional free banks. Standard ROMs have much tighter constraints, with several features competing for the available space in bank 9.

<hr>

## Hacks by Purpose

Every hack in the library, grouped by what it changes.

### Saving and starting

| hack | what it does |
| --- | --- |
| [SRAM](#sram) | battery saves instead of passwords |
| [FastStart](#faststart) | more health, mana and gold at the start, and the Ring of Elf |
| [KillSwitch](#killswitch) | Select while paused kills the hero, a way out of softlocks |
| [BuildingScreenConfig](#buildingscreenconfig) | building screens for spawn points and the ending, and the way the hero faces at building doors |

### The hero

| hack | what it does |
| --- | --- |
| [AtlasDevJumpControl](#atlasdevjumpcontrol) | coyote time, a jump buffer, a short hop and air jumps |
| [AtlasDevFallControl](#atlasdevfallcontrol) | a fall curve, and steering in the air |
| [AtlasDevRunControl](#atlasdevruncontrol) | double tap a direction to run |
| [AtlasDevCombatFeel](#atlasdevcombatfeel) | walk speed, mercy time after a hit, the shove and the swing |
| [AtlasDevLadderControl](#atlasdevladdercontrol) | climb speed, and attacking on ladders |
| [AtlasDevLadderCrown](#atlasdevladdercrown) | stand on a ladder top and walk off it |
| [AtlasDevLandingTuck](#atlasdevlandingtuck) | a short crouch pose on landing |
| [AtlasDevBloodcasting](#atlasdevbloodcasting) | spells cast with health when the mana runs short |
| [AtlasDevShieldFront](#atlasdevshieldfront) | the shield stays in front of a redrawn hero |

### Items

| hack | what it does |
| --- | --- |
| [FlexibleItems](#flexibleitems) | use items indoors, and sell any item in shops |
| [ItemScripts](#itemscripts) | items that run an iScript when used |
| [ItemSpriteBehavior](#itemspritebehavior) | how item sprites behave when placed on screens |
| [ItemPickupScripts](#itempickupscripts) | items run an iScript when picked up |
| [PoisonPickup](#poisonpickup) | poison gives an item instead of hurting |
| [QuestFlagItemDrops](#questflagitemdrops) | the mattock and Wing Boots drops can be earned again |
| [BossLockedItems](#bosslockeditems) | any boss can guard any locked item |
| [AtlasDevSmartMattock](#atlasdevsmartmattock) | dig with a carried mattock, without selecting it |
| [AtlasDevItemBonus](#atlasdevitembonus) | equipment that adds attack or defense |
| [AtlasDevItemTimers](#atlasdevitemtimers) | the HUD time also counts down the Hour Glass and Ointment |

### Doors

| hack | what it does |
| --- | --- |
| [PermaDoors](#permadoors) | doors stay open once unlocked |
| [FlagDoorRequirements](#flagdoorrequirements) | doors that need extended flags |
| [AtlasDevSmartKeys](#atlasdevsmartkeys) | open doors with a carried key, without selecting it |
| [StageDoorDirection](#stagedoordirection) | the way the hero faces after a stage door |

### Enemies

| hack | what it does |
| --- | --- |
| [AtlasDevEnemyStats](#atlasdevenemystats) | scale enemy hit points, damage, experience and gold |
| [AtlasDevEnemyHud](#atlasdevenemyhud) | a health bar for the last enemy hit |
| [AtlasDevStatusWard](#atlasdevstatusward) | a timed status effect pushes monsters away, or pulls them in |
| [AtlasDevFlickerShare](#atlasdevflickershare) | two big monsters take turns when they run out of sprites |
| [ManaBurn](#manaburn) | enemies deal mana damage in addition to damage to health |
| [MagicResistance](#magicresistance) | give enemies resistance to Deluge magic |

### Monsters

| hack | what it does |
| --- | --- |
| [AtlasDevSirGawaineControl](#atlasdevsirgawainecontrol) | Sir Gawaine announces his sword attack |
| [AtlasDevWolfmanControl](#atlasdevwolfmancontrol) | the same for Wolfman |
| [AtlasDevMaskmanControl](#atlasdevmaskmancontrol) | Maskman's spear hurts where it is drawn |
| [AtlasDevHornetControl](#atlasdevhornetcontrol) | the Hornet's speed and bob |
| [AtlasDevYuinaruControl](#atlasdevyuinarucontrol) | how Yuinaru swoops |
| [AtlasDevBihorudaControl](#atlasdevbihorudacontrol) | how Bihoruda swoops |
| [AtlasDevYareekaControl](#atlasdevyareekacontrol) | Yareeka's dash |
| [AtlasDevRipasheikuControl](#atlasdevripasheikucontrol) | Ripasheiku's drift, rest and shots |
| [AtlasDevNagaControl](#atlasdevnagacontrol) | how Naga chases your height |
| [AtlasDevPakukameControl](#atlasdevpakukamecontrol) | how Pakukame spawns Liliths |
| [AtlasDevSugataControl](#atlasdevsugatacontrol) | Sugata's curse |
| [AtlasDevGiantBeesControl](#atlasdevgiantbeescontrol) | the Giant Bees' climb, dive and hover |
| [AtlasDevZorugeriruControl](#atlasdevzorugerirucontrol) | Zorugeriru's rock drops |
| [AtlasDevNecronAidesControl](#atlasdevnecronaidescontrol) | the Necron Aides' climb and walk |
| [AtlasDevIshiisuControl](#atlasdevishiisucontrol) | Ishiisu's walk, reach and throw |
| [AtlasDevTamazutsuControl](#atlasdevtamazutsucontrol) | how long Tamazutsu hides, stays up and warns |
| [AtlasDevBorabohraControl](#atlasdevborabohracontrol) | Borabohra's glide |
| [AtlasDevMagmanControl](#atlasdevmagmancontrol) | how long Magman hides and stays out |
| [AtlasDevKingGrieveControl](#atlasdevkinggrievecontrol) | King Grieve's shots, hover and rest |
| [AtlasDevNashControl](#atlasdevnashcontrol) | Nash's hide, attack and throw |
| [AtlasDevExecutionHoodControl](#atlasdevexecutionhoodcontrol) | Execution Hood's walk and throw |
| [AtlasDevShadowEuraControl](#atlasdevshadoweuracontrol) | Shadow Eura's steps, rests, throws and magic |

### Screens, palettes and music

| hack | what it does |
| --- | --- |
| [AtlasDevScreenTransition](#atlasdevscreentransition) | slide or blink, for each direction of a screen change |
| [AtlasDevFastBlink](#atlasdevfastblink) | shorter blinking screen changes |
| [AtlasDevVerticalScroll](#atlasdevverticalscroll) | vertical room changes scroll instead of cutting to black |
| [SameWorldTransPal2Mus](#sameworldtranspal2mus) | palette-to-music rules on screen changes inside a world |
| [OtherWorldTransPal2Mus](#otherworldtranspal2mus) | palette-to-music rules on screen changes between worlds |
| [FogRules](#fogrules) | fog on any world and palette |
| [DynamicTilesets](#dynamictilesets) | a tileset per screen |
| [ExtraTitleScreenChr](#extratitlescreenchr) | additional chr-tiles on the Title screen |
| [AtlasDevDayNightCycle](#atlasdevdaynightcycle) | the background dims and returns over a day |
| [AtlasDevInfectedTint](#atlasdevinfectedtint) | a pulsing tint on the hero |
| [AtlasDevTimeOfDay](#atlasdevtimeofday) | an in-game clock in the HUD |
| [AtlasDevGhostTrail](#atlasdevghosttrail) | an afterimage that follows the hero |
| [AtlasDevTownsfolkPanic](#atlasdevtownsfolkpanic) | townsfolk hurry about with a mark over their heads |

### Scripts and text

| hack | what it does |
| --- | --- |
| [ConditionalScript](#conditionalscript) | sprite iScripts that depend on extended flags |
| [EnemyScripts](#enemyscripts) | iScripts can be invoked when an enemy or boss is killed |
| [PushBlockScript](#pushblockscript) | pushing a block runs an iScript |
| [AtlasDevPreventTextbox](#atlasdevpreventtextbox) | scripts that run without a textbox |
| [AtlasDevTriggerLayer](#atlasdevtriggerlayer) | scripts that run when a condition holds on a screen |
| [TextSpeed](#textspeed) | text speed |
| [AtlasDevWindowFrame](#atlasdevwindowframe) | the frame around dialogue boxes, shops and menus |

### Speed

| hack | what it does |
| --- | --- |
| [AtlasDevSpriteSpeed](#atlasdevspritespeed) | less CPU time building sprites |
| [AtlasDevPpuDrainUnroll](#atlasdevppudrainunroll) | faster tile uploads |
| [AtlasDevQueueLess](#atlasdevqueueless) | no repeated entity graphics uploads when a room loads |

### Menus, switches and fixes

| hack | what it does |
| --- | --- |
| [AtlasDevFaxOptions](#atlasdevfaxoptions) | a pause menu that switches hacks on and off |
| [AtlasDevDebugPages](#atlasdevdebugpages) | pages of live game state on the pause screen |
| [AtlasDevFrameScheduler](#atlasdevframescheduler) | the shared frame tick DayNightCycle, InfectedTint, TimeOfDay, StatusWard, TriggerLayer and GhostTrail run on |
| [BugFixes](#bugfixes) | fixes for known bugs of the original game |
| [OintmentFix](#ointmentfix) | the Ointment makes the hero fully invincible |
| [AtlasDevLargeGolds](#atlasdevlargegolds) | payments and rewards of 32,768 gold or more |
| [AtlasDevNewGameWarp](#atlasdevnewgamewarp) | step to the next or previous stage, for a new game plus |
| [Misc](#misc) | small gameplay and quality of life tweaks |

<hr>

## The Library

### KillSwitch

> based on a hack by [Notlob](https://github.com/Notlobb/Randumizer)

Pressing Select while the game is paused kills the player when the game is unpaused. This gives players a way out of softlocks without resetting the console and losing progress since the last save or password.

Optionally, pressing A or B while paused can execute configurable iScripts. This is particularly useful for debugging, allowing custom actions such as granting items, setting quest flags, or teleporting to specific locations.

| parameter | default | meaning |
| --- | --- | --- |
| `script_a` | `0xff` (disabled) | iScript to execute when pressing A while paused |
| `script_b` | `0xff` (disabled) | iScript to execute when pressing B while paused |
| `sram` | `false` | Add SRAM backing |

```text
KillSwitch
```

```text
KillSwitch script_a=12 script_b=15
```

In the second example, pressing A while paused executes iScript 12, while pressing B executes iScript 15. If both buttons are pressed simultaneously, A takes priority and only its script executes.

**Select always retains its original kill-switch behavior**, regardless of the configured scripts. If neither script is specified, the hack generates no additional code beyond the original kill switch.

**Note:** Scripts using portraits will hide all sprites until the game is unpaused.

---

### SameWorldTransPal2Mus

Screen transitions inside the same world apply the palette-to-music rules that normally only run when passing through a door. A transition that changes the area palette can then also change the music, which makes large single-world maps feel like distinct areas.

| parameter | default | meaning |
| --- | --- | --- |
| `sram` | `false` | Add SRAM backing |

```text
SameWorldTransPal2Mus
```

---

### OtherWorldTransPal2Mus

Screen transitions between different worlds apply the palette-to-music rules that normally only run when passing through a door. A transition that changes the area palette can then also change the music, which makes world-to-world transitions feel consistent with normal area transitions.

Normally otherworld transitions will invoke the default music for the destination world, but if the transition's palette has an entry in the palette-to-music map, that music will take precedence.

| parameter | default | meaning |
| --- | --- | --- |
| `sram` | `false` | Add SRAM backing |

```text
OtherWorldTransPal2Mus
```

---

### FastStart

> by [Notlob](https://github.com/Notlobb/Randumizer)

Starts a new game with more resources: health and mana start at 80, starting gold is configurable, and the Ring of Elf can be granted from the beginning so the Eolis gate content is open immediately.

| parameter | default | meaning |
| --- | --- | --- |
| `gold` | `1500` | starting gold |
| `ring_of_elf` | `true` | start with the Ring of Elf |
| `sram` | `false` | Add SRAM backing |

```text
FastStart gold=2000 ring_of_elf=false
```

---

### QuestFlagItemDrops

Changes the behavior of two bScript behaviors responsible for quest-related item drops:

- `Behavior_ItemMattockQuest` (entrypoint 91)
- `Behavior_ItemWingBootsQuest` (entrypoint 92)

By default, these behaviors check quest flags to determine whether the corresponding item should drop. Since quest flags remain set after an item is obtained, the drops cannot normally be repeated, even if the player subsequently loses the item. (for the Mattock, the corresponding quest flag is cleared on player death, **unless this hack is installed**)

This hack patches the underlying implementations of these behaviors to check whether the player currently owns the corresponding item (in inventory or selected item) instead of consulting the quest flag. Consequently, lost items can be obtained again.

The original BScript definitions remain unchanged:

```text
.entrypoint 91 ; Mattock (for quest)
  Behavior_ItemMattockQuest
  End

.entrypoint 92 ; Wing Boots (for quest)
  Behavior_ItemWingBootsQuest
  End
```

| parameter | default | meaning |
| --- | --- | --- |
| `type` | `both` | Behaviors to patch: `both`, `mattock` or `wing_boots` |
| `sram` | `false` | Add SRAM backing |

```text
QuestFlagItemDrops type=mattock
```

Because the patched behaviors no longer consult their original quest flags, those flags become available for other purposes.

---

### BossLockedItems

Changes the behavior of several BScript semi-opcodes responsible for boss-locked item sprites:

- `Behavior_ItemBattleSuit` (entrypoint 88)
- `Behavior_ItemBattleHelmet` (entrypoint 89)
- `Behavior_ItemDragonSlayer` (entrypoint 90)
- `Behavior_ItemBlackOnyx` (entrypoint 73)
- `Behavior_ItemPendant` (entrypoint 74)
- `Behavior_ItemMattockQuest` (entrypoint 91)
- `Behavior_ItemWingBootsQuest` (entrypoint 92)

By default, these behaviors check for the presence of specific, hardcoded boss sprite IDs to determine whether the corresponding item should be visible. This restricts which bosses can guard particular items.

This hack replaces those checks with a generic test for the presence of **any boss sprite** on the current screen. The item remains hidden while a boss is present and becomes visible once no bosses remain.

Unlike initialization checks, this visibility condition is evaluated continuously, allowing the item to appear as soon as the boss is defeated.

Optionally, the visibility condition can be extended to include ordinary enemies, requiring all enemy and boss sprites to be cleared before the item becomes visible.

The original BScript definitions remain unchanged. Only the underlying behavior implementations are patched.

| parameter | default | meaning |
| --- | --- | --- |
| `enemies` | `true` | Also require all ordinary enemies to be cleared before revealing the item |
| `sram` | `false` | Add SRAM backing |

```text
BossLockedItems enemies=false
```

#### Compatibility with [QuestFlagItemDrops](#questflagitemdrops)

`BossLockedItems` and `QuestFlagItemDrops` both modify `Behavior_ItemMattockQuest` and `Behavior_ItemWingBootsQuest`, but affect different checks:

1. **Initialization (QuestFlagItemDrops):** When entering a screen, determine whether the item sprite should be removed entirely. By default, this checks a quest flag; with `QuestFlagItemDrops`, it checks whether the player currently owns the item.
2. **Continuous visibility (BossLockedItems):** While the sprite exists, determine whether it should remain hidden. By default, this checks for a specific boss; with `BossLockedItems`, it checks for any boss, optionally including ordinary enemies.

The two hacks are independent and can be installed together. For example, a quest Mattock can be configured to reappear when the player no longer owns one, while remaining hidden until the screen's enemies and bosses have been defeated.

---

### FlexibleItems

> by [Notlob](https://github.com/Notlobb/Randumizer) and [Songbirder](https://github.com/rgeraldporter)

Loosens the vanilla item restrictions in four independent ways: items can be used inside buildings, the player-state gate on item use is removed, and shops will buy any item — items without a sell-table entry sell for a configurable price.

| parameter | default | meaning |
| --- | --- | --- |
| `buildings` | `true` | allow item use inside buildings |
| `wep_indoors` | `false` | allow weapon use inside buildings |
| `state` | `true` | ignore the player-state gate on item use |
| `selling` | `true` | shops buy any item |
| `price` | `100` | sell price for items without a sell-table entry |
| `sram` | `false` | Add SRAM backing |

```text
FlexibleItems buildings=true state=false price=250
```

**Compatibility with SRAM saves:** To preserve the active weapon when
loading a saved game, include the active weapon byte (`$03c8`) in the
`ranges` parameter of the `SRAM` hack. This byte is not included in the
default save ranges.

The following example extends the default save ranges to include it:

```text
SRAM ranges=$039d:42+$042c:2+$0437:1+$0439:1+$04c2:4+$0101:31+$0390:5+$03c8:1
```

---

### FogRules

Enables the fog effect on arbitrary world and palette combinations while reusing the vanilla fog update routine. Rules are `world:palette` pairs separated by `+`; a bare world number enables fog on every palette in that world. At least one rule is required.

| parameter | default | meaning |
| --- | --- | --- |
| `rules` | none, required | `world:palette` pairs, `+`-separated; a bare world covers the whole world |
| `sram` | `false` | Add SRAM backing |

```text
FogRules rules=0:1+0:3+0:5+6:3+7
```

---

### DynamicTilesets

Allows individual screens to override their world's normal tileset. Overrides are given as `world:screen:tileset` entries separated by `+`. Screens without an entry continue to use the tileset selected by the normal game logic.

The lookup code and data are placed with the rest of the hack by default. For ROMs where fixed-bank space is limited, `bank` can place them in another PRG bank instead. The address can either be specified explicitly with `addr`, or automatically deduced from trailing free space in that bank.

The transition hooks are individually configurable. Hooks which are disabled are not installed and their trampolines do not consume ROM space. Entering buildings is disabled by default because buildings already have their own per-screen tileset selection mechanism via the Building Scene objects.

The tileset does not change during normal scrolling transitions, since reloading CHR while the transition is visible would not be seamless.

| parameter        | default          | meaning                                                    |
| ---------------- | ---------------- | ---------------------------------------------------------- |
| `data`           | none, required   | `world:screen:tileset` entries separated by `+`            |
| `bank`           | `15`             | PRG bank containing the lookup code and data table         |
| `addr`           | none, calculated | CPU address of the lookup code when using another bank     |
| `enter_building` | `false`          | apply overrides when entering buildings                    |
| `exit_building`  | `true`           | apply overrides when exiting buildings                     |
| `sameworld`      | `true`           | apply overrides to same-world doors and screen transitions |
| `start_screen`   | `true`           | apply an override when loading the starting screen         |
| `otherworld`     | `true`           | apply overrides to otherworld-transitions                  |
| `stage_doors`    | `true`           | apply overrides to stage-door transitions                  |
| `sram` | `false` | Add SRAM backing |

For normal use, no placement parameters are necessary:

```text
DynamicTilesets data=0:1:6+2:2:5+2:3:5+7:0:5
```

To keep the lookup code and data in another bank:

```text
DynamicTilesets bank=28 data=0:1:6+2:2:5+2:3:5+7:0:5
```

Free space in the selected bank is automatically deduced when `addr` is omitted. An explicit address can still be given when needed:

```text
DynamicTilesets bank=28 addr=0x8000 data=0:1:6+2:2:5+2:3:5+7:0:5
```

For expanded ROMs, bank 28 is a reasonable choice unless something else was deliberately put there. By default bank 29 is used for the doubled tileset collection, and bank 30 for dynamic tilemap changes.

Hooks can be disabled when a project does not need those transition types:

```text
DynamicTilesets start_screen=false enter_building=false exit_building=false data=0:1:6+2:2:5
```

DynamicTilesets changes which CHR tileset is loaded; it does not change a world's metatile definitions. Alternate tilesets should therefore use a compatible tile layout for the screens and metatiles that use them. In the vanilla game, the buildings world uses a shared set of metatile definitions, but 3 different tilesets. They partitioned 256 metatiles across the tilesets, and such an approach can be taken when using this feature. Use the advanced **Custom Import Definition** in the GUI to import graphics into specific metatile and tileset CHR ranges.

See the document [Tileset Graphics and Metatiles](./tileset-gfx.md) for an example of how to use this hack in practice.

---

### PoisonPickup

> by [Notlob](https://github.com/Notlobb/Randumizer)

Changes poison pickups so that they add an item to the player's inventory instead of damaging the player. By default, poison becomes the Red Potion (`0x10`).

The original "touched poison" script is still run by default. Set `script=false` to skip it entirely.

| parameter | default | meaning                                             |
| --------- | ------- | --------------------------------------------------- |
| `item`    | `0x10`  | Item ID to add to the inventory                     |
| `sound`   | `0x08`  | Sound effect played when the item is picked up      |
| `script`  | `true`  | Whether to run the original "touched poison" script |

```text
PoisonPickup item=16 script=false
```

See the [Item List](#item-list) for valid item values.

---

### SRAM

Adds battery-backed SRAM saving. Progress is saved via iScript opcode `ShowMantra`, replacing the original password-based save system. On the start screen, `CONTINUE` is only available when a valid SRAM save is present.

By default, the saved state matches the progress preserved by the vanilla password system, with additional state needed for a complete SRAM save. The saved RAM ranges can be overridden to preserve additional game state if modders want to preserve other RAM ranges.

| parameter | default                                                     | meaning                                                                                             |
| --------- | ----------------------------------------------------------- | --------------------------------------------------------------------------------------------------- |
| `ranges`  | `$039d:42+$042c:2+$0437:1+$0439:1+$04c2:4+$0101:31+$0390:5` | RAM ranges copied to SRAM. Each entry is written as `address:length`, with entries separated by `+` |
| `save_gold` | `true` | Restore Gold and XP when loading from SRAM |
| `keep_gold` | `false` | Keep Gold and XP on death |
| `absolute_spawn` | `true` | iScript opcode `SetSpawn` always updates your spawn point |
| `color` | `true` | Color `CONTINUE` according to whether a valid save is available |
| `fix_intro_music` | `false` | Prevent a brief burst of music when starting a new game (non-JP ROMs only) |

Custom save ranges can be supplied if needed, but the default value should be a sensible choice for most:

```text
SRAM
```

In the original game, iScript opcode `SetSpawn` only updates the spawn point if it is higher than your current spawn point. That means you can potentially save in one location, but spawn in another. When `absolute_spawn=true` your spawn point is always updated via `SetSpawn`.

With `color=true`, `CONTINUE` on the start screen is colored gray when no valid save is present and green-ish when a save is available, at least with the default start screen palette.

The attribute data is configured by `sram_start_screen_attrs` in `eoe_config.xml`. Override this config item if you want to change the presentation. It specifies a PPU address followed by the attribute bytes written from that address onward for the valid and invalid save states.

Use `color=false` to disable the attribute changes entirely.

> **Note:** The default save ranges do not include the active weapon (`$03c8`). When using the weapons indoors option of [`FlexibleItems`](#flexibleitems), append `+$03c8:1` to the save ranges to preserve the active weapon when loading a saved game. The `ranges` parameter replaces the default ranges rather than extending them, so the full range list must be specified explicitly.

---

### TextSpeed

> by [Songbirder](https://github.com/rgeraldporter)

Changes the text display speed. Lower masks make text display faster. For regular timing, use `%0` or binary masks consisting only of consecutive `1` bits, such as `%1`, `%11`, `%111`, etc. Other values are valid but may produce uneven text timing.

> Note: Only supported for US, US Rev A and EU ROMs.

| parameter | default | meaning |
| --- | --- | --- |
| `mask` | `%0` | Text speed mask. `%0` is fastest; `%11` is vanilla speed. Higher masks such as `%111` and `%1111` are progressively slower |
| `sram` | `false` | Add SRAM backing |

```text
TextSpeed mask=%1
```

### BugFixes

> Param `silent_note_fix` thanks to [JessicaRobot](https://www.romhacking.net/community/9037/)

Fixes several known bugs in the original game:

* The Pendant increases weapon strength by 25% when equipped, instead of when it is not equipped.
* Picking up the Battle Suit uses the armor inventory count instead of the weapon inventory count.
* Picking up the Dragon Slayer uses the weapon inventory count instead of the armor inventory count.

| parameter | default | meaning |
| --- | --- | --- |
| `silent_note_fix` | `false` | Prevents very low notes from being muted by an NES APU sweep hardware quirk |
| `hud_five_fix` | `false` | Removes the stray pixel from the HUD's 5. Requires the original tile |
| `edge_clip_fix` | `false` | Keeps the hero out of the wall when a hit pushes them over the right edge of the screen |

```text
BugFixes
```

---

### ConditionalScript

Makes sprite iScripts conditional based on extended flags.

When a configured sprite interaction is activated, its iScript index is also used as an extended flag index. If the corresponding extended flag is set, the iScript is not executed. For example, an interaction using iScript 10 will be disabled while extended flag 10 is set.

By default, this applies to sprite #79 - The invisible dialogue trigger. It can also be enabled for NPC interactions, preventing an NPC's iScript from running when pressing UP if its corresponding extended flag is set.

This can be used to create one-time or conditional events and NPC interactions. Scripts can set or clear their corresponding extended flag as needed.

| parameter | default | meaning |
| --- | --- | --- |
| `trigger` | `true` | Enables conditional scripts for invisible triggers |
| `npc` | `false` | Enables conditional scripts for NPC interactions |
| `sram` | `false` | Add SRAM backing |

A script might look like this, if extended opcode `SetFlag` is available:

```asm
.entrypoint 10
.textbox GENERIC
  Msg "one time text"
  SetFlag 10 ; makes sure this script can't fire again
  End
```

By default the behavior is applied to triggers, but not NPCs.

```text
ConditionalScript
```

---

### ItemScripts

Makes configured items execute iScripts when used.

Each configured item ID is mapped to an iScript ID. When the item is used, the corresponding iScript is executed and the item is removed from the player's inventory by default.

Items 0-16 normally use the game's item-use handlers. Configured items replace their normal behavior, while unconfigured items are left unchanged. Item IDs above 16 can also be configured, allowing normally unusable item slots to execute scripts.

This can be used to implement custom consumables and other scripted item effects. Extended script opcodes can provide the actual item behavior without requiring additional item-specific code.

| parameter | default  | meaning                     |
| --------- | -------- | --------------------------- |
| `data`    | required | List of `item:script` pairs |
| `clear`   | `true`   | Remove the used item automatically |
| `sram` | `false` | Add SRAM backing |

For example, this makes item 14 execute iScript 90 and item 17 execute iScript 91:

```text
ItemScripts data=14:90+17:91
```

The scripts might look like this:

```asm
.entrypoint 90
.textbox GENERIC
  ; custom behavior for item 14
  End

.entrypoint 91
.textbox GENERIC
  ; custom behavior for item 17
  End
```

Setting `clear=false` disables automatic item removal. This is useful for item scripts that do not return to the item script handler (such as `AtlasDevWarpAreaScreenPos` and `Respawn`) or when the script wants full control over when the item is consumed.

When automatic clearing is disabled, the script can consume the item at any point by using the `ClearSelectedItem` opcode.

```asm
.entrypoint 90
.textbox GENERIC
  ClearSelectedItem
  Respawn
```

Instead of `ClearSelectedItem` you can use `SetAddr` to set the RAM value for selected item directly.

```asm
  SetAddr $3c1 $ff ; clear selected item in memory
```

This will not update the selected item graphic in the UI automatically however.

#### Item List

| ID            | item          | notes                                  |
| ------------- | ------------- | -------------------------------------- |
| `0x00`        | Ring of Elf   | Not a normal selectable inventory item |
| `0x01`        | Ruby Ring     | Not a normal selectable inventory item |
| `0x02`        | Ring of Dworf | Not a normal selectable inventory item |
| `0x03`        | Demon's Ring  | Not a normal selectable inventory item |
| `0x04`        | Key A         |                                        |
| `0x05`        | Key K         |                                        |
| `0x06`        | Key Q         |                                        |
| `0x07`        | Key J         |                                        |
| `0x08`        | Key Jo        |                                        |
| `0x09`        | Mattock       |                                        |
| `0x0a`        | Rod           |                                        |
| `0x0b`        | Crystal       |                                        |
| `0x0c`        | Lamp          | Unused in the vanilla game             |
| `0x0d`        | Hour Glass    |                                        |
| `0x0e`        | Book          | Unused in the vanilla game             |
| `0x0f`        | Wing Boots    |                                        |
| `0x10`        | Red Potion    |                                        |
| `0x11`        | Black Potion  | Unused in the vanilla game             |
| `0x12`        | Elixir        | Not a normal selectable inventory item |
| `0x13`        | Pendant       | Not a normal selectable inventory item |
| `0x14`        | Black Onix    | Not a normal selectable inventory item |
| `0x15`        | Fire Crystal  | Unused in the vanilla game             |
| `0x16`-`0x1f` | Glitched      | Not valid normal items                 |

Items from index 0x16 and up can be stored and displayed in the inventory, but has no effect in the vanilla game. They can be given a purpose with a hack that adds or overrides item-use behavior.

---

### ItemPickupScripts

Makes item sprites execute assigned iScripts when picked up.

When the player touches an item sprite with an assigned iScript, that script is executed instead of the item's normal pickup logic.

This can be used to override the pickup behavior of vanilla items or implement entirely new collectible items using custom sprites.

| parameter | default | meaning |
| --------- | ------- | ------- |
| `sram` | `false` | Add SRAM backing |

```text
ItemPickupScripts
```

The hack does not assign scripts to sprites. It uses the script IDs already configured for them. (assign these in the Echoes of Eolis GUI)

If no script is assigned to an item sprite, the game's vanilla pickup logic is used. If the sprite ID is not recognized by the vanilla pickup handler, the item simply disappears without any effect.

Pickup scripts are assigned per sprite instance, meaning that multiple items with the same sprite ID can have different pickup behaviors.

Combined with the sprite metadata and sprite graphics editors, this hack allows modders to create entirely new collectible items with custom graphics and pickup logic.

Scripts execute before the collected sprite is removed from the screen. The game will remove the sprite as usual after the script returns. Scripts that change live sprite data should be used with care.

---

### ItemSpriteBehavior

Adds a configurable behavior for item sprites. Each sprite can
have an initialization condition, an action to perform if initialization
fails, and a condition determining its visibility.

The initialization condition is evaluated when the sprite is initialized as the player enters the screen.
If initialization succeeds, the continuous condition determines whether
the sprite is visible. Unlike the initialization condition, the continuous
condition is evaluated repeatedly.

| parameter | default | meaning |
| --------- | ------- | ------- |
| `data` | required | Sprite behavior configurations, separated by `+` |
| `behavior_id` | `5` | Behavior ID to replace (ID 5 is unused in the original game) |
| `assign_scripts` | `true` | Automatically assign a shared bScript to the configured sprites |
| `sram` | `false` | Add SRAM backing |

#### Data Format

Each sprite configuration consists of four or five colon-separated fields,
depending on whether the initialization condition takes a parameter.

```text
sprite:init_condition:init_failure:continuous_condition
sprite:init_condition:init_parameter:init_failure:continuous_condition
```

Multiple sprite configurations can be specified by separating them with `+`.
Each sprite ID may only be specified once.

Condition and failure action names are case-insensitive.

#### Initialization Conditions

| condition | parameter | meaning |
| --------- | --------- | ------- |
| `Always` | none | Always initialize the sprite |
| `CanAcquire` | Item ID | Initialize if the player can acquire the specified item, taking ownership and inventory capacity into account |
| `NotOwned` | Item ID | Initialize if the player does not own the specified item |
| `FlagClear` | Flag ID | Initialize if the specified extended flag is clear |
| `Random` | none | Initialize according to the vanilla visit-based item spawn logic |

Item IDs use the same values as the iScript engine, and can be specified
either numerically or using the item defines.

The item specified in an initialization condition does not have to
correspond to the item represented by the sprite.

`Random` uses the game's existing screen visit logic rather than a random
number generator.

#### Initialization Failure Actions

| action | meaning |
| ------ | ------- |
| `RemoveSelf` | Remove the sprite |
| `RemoveAllSprites` | Remove all sprites on the screen |

#### Continuous Conditions

| condition | meaning |
| --------- | ------- |
| `Always` | Always show the sprite |
| `NoEnemies` | Show the sprite only when no enemies are present |
| `NoBosses` | Show the sprite only when no bosses are present |
| `NoEnemiesOrBosses` | Show the sprite only when neither enemies nor bosses are present |

A sprite hidden by a continuous condition is not removed. Its visibility
is updated as the condition changes.

#### Examples

Make the hourglass, sprite 86, always appear:

```text
ItemSpriteBehavior data=86:Always:RemoveSelf:Always
```

Make the hourglass appear only if the player does not already own one:

```text
ItemSpriteBehavior data=86:NotOwned:ITEM_HOUR_GLASS:RemoveSelf:Always
```

Make the hourglass appear only after all enemies and bosses on the screen
have been defeated, provided the player does not already own one:

```text
ItemSpriteBehavior data=86:NotOwned:ITEM_HOUR_GLASS:RemoveSelf:NoEnemiesOrBosses
```

Make the hourglass appear only if extended flag `25` is clear:

```text
ItemSpriteBehavior data=86:FlagClear:25:RemoveSelf:Always
```

Configure multiple sprites independently (sprite 74 is the pendant):

```text
ItemSpriteBehavior data=86:NotOwned:ITEM_HOUR_GLASS:RemoveSelf:NoEnemies+74:NotOwned:SPECIAL_PENDANT:RemoveAllSprites:NoBosses
```

In these examples `ITEM_HOUR_GLASS` is defined to be `$8d`, which is the item ID of the hourglass.
In the same manner `SPECIAL_PENDANT` is defined to be `$93`.
The numeric values could be used directly. All item IDs follow below.

#### Notes

By default, the hack generates a shared bScript invoking the new behavior
and assigns it to all sprites specified in `data`. This replaces their
existing bScript assignments.

If `assign_scripts` is set to `false`, the bScript assignments are left
unchanged, allowing the behavior to be invoked from custom bScripts.
Only sprites configured in `data` should invoke the new behavior.

The hack only changes sprite behavior. It does not change sprite graphics,
sprite types or what happens when an item is picked up. Custom item pickup
logic can be implemented using [ItemPickupScripts](#itempickupscripts).

#### Repurposing Unused Sprites

Sprite IDs **0, 22, 37 and 41** are particularly good candidates for
custom items. In the vanilla game, these are unused, glitched sprites
without usable graphics.

The sprite metadata editor allows these IDs to be assigned new update
handlers and animation frames, while the graphics editor can provide
their appearance.

Combined with `ItemSpriteBehavior` and `ItemPickupScripts`, these unused
IDs can become fully functional custom overworld items.

**bScript integration**

This hack replaces the implementation of a bScript behavior semi-opcode,
rather than introducing a separate sprite scripting mechanism.

By default, it replaces `Behavior_NOP` (ID 5), an unused vanilla behavior.
The replacement handler is shared by all configured sprites and selects
the appropriate conditions based on the current sprite ID.

With `assign_scripts=true` (default), the hack also redirects the bScript
entrypoints of all configured sprites to a single shared script:

```text
.entrypoint XX ; Any configured sprite
  Behavior_NOP
  End
```

This replaces their existing bScript assignments.

With `assign_scripts=false`, existing bScripts remain unchanged, allowing
the replacement behavior to be invoked manually. Only sprite IDs listed
in `data` should invoke it.

The `behavior_id` parameter selects which behavior implementation to
replace. Choosing an existing, actively used behavior will affect every
bScript that invokes it.

Unlike `QuestFlagItemDrops` and `BossLockedItems`, which patch existing
behavior implementations without changing bScript assignments,
`ItemSpriteBehavior` can also perform this reassignment automatically.

**Scope and compatibility**

The hack controls sprite initialization and visibility only. It does not
modify sprite graphics, sprite types or item pickup effects.

Custom pickup logic can be implemented separately using `ItemPickupScripts`.

The hack installs code in PRG banks 12 and 14 unless SRAM backing is enabled.

#### Item IDs

The following item IDs are the same as those used by the iScript engine.
The symbolic defines and their corresponding numeric values can be used
interchangeably. Define names are case-insensitive.

For example, the following three configurations are equivalent:

```text
ItemSpriteBehavior data=86:NotOwned:ITEM_HOUR_GLASS:RemoveSelf:Always
ItemSpriteBehavior data=86:NotOwned:$8d:RemoveSelf:Always
ItemSpriteBehavior data=86:NotOwned:141:RemoveSelf:Always
```

| Define | Item ID |
| ------ | ------- |
| `WEAPON_HAND_DAGGER` | `$00` |
| `WEAPON_LONG_SWORD` | `$01` |
| `WEAPON_GIANT_BLADE` | `$02` |
| `WEAPON_DRAGON_SLAYER` | `$03` |
| `ARMOR_LEATHER` | `$20` |
| `ARMOR_STUDDED_MAIL` | `$21` |
| `ARMOR_FULL_PLATE` | `$22` |
| `ARMOR_BATTLE_SUIT` | `$23` |
| `SHIELD_SMALL` | `$40` |
| `SHIELD_LARGE` | `$41` |
| `SHIELD_MAGIC` | `$42` |
| `SHIELD_BATTLE_HELMET` | `$43` |
| `MAGIC_DELUGE` | `$60` |
| `MAGIC_THUNDER` | `$61` |
| `MAGIC_FIRE` | `$62` |
| `MAGIC_DEATH` | `$63` |
| `MAGIC_TILTE` | `$64` |
| `SPECIAL_RING_OF_ELF` | `$80` |
| `SPECIAL_RING_OF_RUBY` | `$81` |
| `SPECIAL_RING_OF_DWORF` | `$82` |
| `SPECIAL_DEMONS_RING` | `$83` |
| `KEY_A` | `$84` |
| `KEY_K` | `$85` |
| `KEY_Q` | `$86` |
| `KEY_J` | `$87` |
| `KEY_JO` | `$88` |
| `MATTOCK` | `$89` |
| `SPECIAL_MAGICAL_ROD` | `$8a` |
| `UNUSED_CRYSTAL` | `$8b` |
| `UNUSED_LAMP` | `$8c` |
| `ITEM_HOUR_GLASS` | `$8d` |
| `UNUSED_BOOK` | `$8e` |
| `ITEM_WING_BOOTS` | `$8f` |
| `ITEM_RED_POTION` | `$90` |
| `ITEM_POISON` | `$91` |
| `SPECIAL_ELIXIR` | `$92` |
| `SPECIAL_PENDANT` | `$93` |
| `SPECIAL_BLACK_ONYX` | `$94` |
| `SPECIAL_FIRE_CRYSTAL` | `$95` |

Note that item IDs are distinct from sprite IDs and item icon indices.

---

### EnemyScripts

Makes enemies and bosses execute assigned iScripts when killed.

When an enemy or boss is defeated by a weapon or magic, the iScript assigned to that sprite is executed before the game's normal death handling continues.

This can be used to implement scripted events triggered by defeating enemies.

| parameter | default | meaning |
| --------- | ------- | ------- |
| `sram` | `false` | Add SRAM backing |

```text
EnemyScripts
```

The hack does not assign scripts to sprites. It uses the script IDs already configured for them. (assign these in the Echoes of Eolis GUI)

If no script is assigned to a sprite, no script is invoked when that sprite is killed of course.

Scripts execute at the moment the sprite dies, before it is replaced with its "explosion". The game will perform its usual enemy or boss death handling after the script returns. Scripts that change live sprite data should be used with care.

---

### PermaDoors

Keeps doors unlocked after they have been opened with a key. An alternative to the script-based approach described in [Advanced Modding](./advanced-modding.md).

| parameter | default          | meaning                                               |
| --------- | ---------------- | ----------------------------------------------------- |
| `bank`    | 15               | Which bank to install the majority of the hack in     |
| `addr`    | none, calculated | Which CPU address in that bank to install the hack in |
| `sound`   | `false`          | Play the vanilla unlock sound when reusing an already unlocked door |
| `sfx`     | `none`           | Sound effect ID to play when reusing an already unlocked door. Overrides `sound` |
| `script`  | `$ff (disabled)` | iScript to run when entering an already unlocked door |
| `sram`    | `false`          | Add SRAM backing |

If `bank` is omitted, the entire hack is installed in the normal free-space range in bank 15. Bank 15 space is limited, however, so using another bank may be preferable if space is available.

Bank 9 is a good choice for vanilla ROMs, while expanded ROMs can use one of their additional banks, for example bank 28.

If `addr` is not given for another bank, free space will be automatically deduced, if possible. `addr` is ignored when using bank 15.

By default, no sound effect is played when entering a previously unlocked door. Setting `sound=true` plays the vanilla unlock sound (SFX 6). Alternatively, the `sfx` parameter can be used to specify a custom sound effect ID. Specifying `sfx` implicitly enables sound playback, regardless of the value of `sound`. The sound played when first unlocking a door is unaffected.

The optional `script` parameter runs an iScript when entering a previously unlocked door. This allows custom dialogue or events to occur when revisiting a door, without requiring the player to unlock it again. The script does not run when the door is first unlocked.

```text
PermaDoors bank=28 sound=true
```

To play sound effect 9 (coin pickup) instead of the vanilla unlock sound when reusing an already unlocked door while also enabling SRAM-backing:

`PermaDoors sfx=9 sram=true`

Works with [AtlasDevSmartKeys](#atlasdevsmartkeys) when PermaDoors is listed first: a door opened with a carried key is then remembered like any other.

#### Extended Flag Allocation

Each door managed by PermaDoors is assigned an extended flag (one bit
in the extended flag memory range), which keeps track of whether the
door has been unlocked. PermaDoors allocates these flags automatically,
starting at flag 247 and working backwards.

Permanent doors can also be implemented using the script engine instead
of PermaDoors. The "Generate asm" button under `Settings > Advanced`
generates assembly code for this purpose based on the current door data
and copies it to the clipboard.

Although generating this code is not necessary when using PermaDoors,
it provides a convenient way to check which extended flags the hack
will use. Near the beginning of the generated code is a comment such as:

    ; Uses extended flags 234-247 (14 flags)

These flags should be considered reserved for PermaDoors and must not
be modified by other scripts or hacks, as doing so may cause doors to
become locked or unlocked unintentionally.

Keep in mind that the allocated flag range may change when editing
door data.

---

### FlagDoorRequirements

Adds extended-flag-based door requirements.

In the original game, door requirement values range from 0-8, where 0 means no requirement and 1-8 use the game's normal key and ring requirements.

This hack extends the available requirements with values 9-15. Each extended requirement is associated with an extended flag. The door can be entered when its flag is set; otherwise, entry is blocked.

Each requirement can also specify an optional iScript to run when the required flag is not set. This can be used to display dialogue or perform other scripted behavior when the player attempts to enter the door.

The `data` parameter is a `+`-separated list of flag and optional iScript pairs. Entries are assigned sequentially starting at requirement 9: the first entry defines requirement 9, the second requirement 10, and so on, up to requirement 15.

By default, the hack is installed in bank 15. The `bank` parameter can be used to move most of the hack to another bank, reducing its bank 15 space usage. When another bank is selected, the hack automatically uses trailing free space in that bank. An explicit installation address can instead be specified with `addr`.

| parameter | default | meaning |
| --------- | ------- | ------- |
| `data` | required | `+`-separated extended flag and optional failure iScript entries |
| `bank` | `15` | Bank used for the relocatable portion of the hack |
| `addr` | auto | Installation address when using a bank other than 15; if omitted, trailing free space is used |
| `sram` | `false` | Add SRAM backing |

For example:

```text
FlagDoorRequirements data=9:152+11+10:153
```

This defines:

* requirement 9: requires extended flag 9; runs iScript 152 if not set
* requirement 10: requires extended flag 11; no failure iScript
* requirement 11: requires extended flag 10; runs iScript 153 if not set

To install the relocatable portion in another bank:

```text
FlagDoorRequirements data=9:152+11+10:153 bank=9
```

An explicit address can also be supplied:

```text
FlagDoorRequirements data=9:152+11+10:153 bank=9 addr=$8000
```

Between 1 and 7 `data` entries must be provided. Do not assign an extended requirement to a door unless the corresponding entry is configured.

The door requirements available for selection in the editor are defined by the `door_requirement_labels` byte map. To make extended requirements available in the editor, add labels for them under the `byte_to_string_maps` section of the project configuration.

For example, to add requirements 9 and 10:

```xml
<!-- byte map overrides -->
<byte_to_string_maps>

	<byte_to_string_map name="door_requirement_labels">
		<entry byte="9" str="My Requirement" />
		<entry byte="10" str="Another Requirement" />
	</byte_to_string_map>

</byte_to_string_maps>
```

The configured entries are merged with the standard door requirement labels. The `str` values are the labels shown for these requirements in the editor and can be named to describe their purpose in the project.

Add an entry for each extended requirement used by `FlagDoorRequirements`. For example, if the hack defines requirements 9-11, the override should contain labels for requirements 9, 10 and 11.

---

### OintmentFix

Fixes cases where the Ointment fails to make the player fully invincible.

In the original game, the Ointment is intended to prevent the player from taking damage. However, when a shield is equipped, magic damage can bypass the Ointment's invincibility due to the order of checks in the game's damage handling.

This hack fixes the damage handling so the player remains invincible while the Ointment is active, including when a shield is equipped.

By default, the hack also prevents damage from Sugata's screen-wide flash attack while the Ointment is active. This can be disabled with the `sugata` parameter.

| parameter | default | meaning                                                              |
| --------- | ------- | -------------------------------------------------------------------- |
| `sugata`  | `true`  | Makes the Ointment protect against Sugata's screen-wide flash damage |
| `poison`  | `true`  | Makes the Ointment protect against poison damage |
| `sram` | `false` | Add SRAM backing |

```text
OintmentFix
```

To retain Sugata's original behavior:

```text
OintmentFix sugata=false
```

---

### ManaBurn

Allows enemies, bosses and enemy magic to drain the player's mana in addition to dealing normal HP damage.

Mana damage is configured per sprite and is independent of the sprite's normal damage value. Armor and the Black Onyx do not reduce mana damage. Mana cannot be reduced below zero.

Sugata's screen-wide flash attack can be assigned a separate mana damage value, independent of his contact damage.

The hack is compatible with `OintmentFix`, regardless of the order in which the two hacks are installed. If OintmentFix is configured to protect against Sugata's flash attack, it also prevents the associated mana damage.

| parameter | default | meaning |
| --------- | ------- | ------- |
| `data` | none | Pairs of sprite IDs and their associated mana damage values |
| `sugata` | `0` | Mana damage dealt by Sugata's screen-wide flash attack |
| `sram` | `false` | Add SRAM backing |

Both `data` and `sugata` are optional. Only the code required for the configured damage sources is installed.

The format of the `data` parameter is `sprite_id:mana_damage`, with multiple entries separated by `+`. Sprites not listed in `data` deal no mana damage.

```text
ManaBurn data=42:5+10:10
```

This makes Monodron (sprite 42) deal 5 MP damage and the Wyvern's (and King Grieve's) projectile (sprite 10) deal 10 MP damage, in addition to their normal HP damage.

To also make Sugata's flash attack drain 20 MP:

```text
ManaBurn data=42:5+10:10 sugata=20
```

To configure both HP and MP damage for Sugata's flash attack, and make the Ointment protect against both:

```text
Misc sugata_damage=15
ManaBurn sugata=20
OintmentFix
```

To make Sugata's flash attack deal only mana damage:

```text
Misc sugata_damage=0
ManaBurn sugata=20
```

The `sugata_damage` parameter of the `Misc` hack controls HP damage, while the `sugata` parameter of ManaBurn controls MP damage.

---

### MagicResistance

Extends the game's magic resistance system to support resistance to Deluge.

In the original game, enemies can have 0%, 50% or 100% resistance to Thunder, Fire, Death and Tilte. Deluge is excluded from the resistance calculation and always deals full damage.

This hack allows Deluge resistance to be configured per sprite, with four possible resistance levels: 0%, 25%, 50% and 100%. The resistance calculation for the other four spells remains unchanged.

| parameter | default | meaning |
| --------- | ------- | ------- |
| `deluge` | required | Deluge resistance mappings in the form `sprite_id:percentage`. Separate multiple mappings with `+` |
| `push` | none | `sprite_id:0` = no spell pushes the sprite back, `sprite_id:1` = as in the original game. Separate multiple mappings with `+` |
| `sram` | `false` | Add SRAM backing |

The supported resistance values are:

| value | resistance |
| ----- | ---------- |
| `0` | No resistance |
| `25` | Reduce damage by 25% |
| `50` | Reduce damage by 50% |
| `100` | Full immunity |

Sprites not listed in `deluge` retain their original behavior (no Deluge resistance).

The resistance values for Thunder, Fire, Death and Tilte can be edited per sprite via the [Misc interface](./scripting-guide.md#miscellaneous-data), without installing this hack.

```text
MagicResistance deluge=42:50+71:100
```

This gives sprite 42 (Monodron) 50% resistance to Deluge and sprite 71 (Zozura) full immunity.

Deluge, Thunder and Fire push a sprite back even when it is immune to them. `push` turns that off, and doesn't change the damage:

```text
MagicResistance deluge=51:100 push=51:0
```

Resistance is applied after the Magical Rod damage bonus. The hack stores the resistance values in a packed lookup table using two bits per sprite.

---

### BuildingScreenConfig

Configures which building screens are used for spawn points, the palette and music used when exiting a building after spawning, the direction the player faces when entering or exiting buildings, and the building screen used for the endgame sequence.

Spawn points can be redirected to arbitrary building screens. The palette, music, tileset, and starting position are loaded from the selected building scene's existing data.

| parameter | default | meaning |
| --- | --- | --- |
| `spawns` | `none` | Spawn point mappings in the form `spawn:screen`. Separate multiple mappings with `+` |
| `exit_palettes` | `none` | Spawn point exit palette mappings in the form `spawn:palette`. Separate multiple mappings with `+` |
| `exit_music` | `none` | Spawn point exit music mappings in the form `spawn:music`. Separate multiple mappings with `+` |
| `pal2mus` | `false` | Automatically determine exit music from the exit palette using the game's palette-to-music mappings |
| `right` | `none` | Building screen indices that should be entered facing right instead of left. Separate indices with `+` |
| `end_screen` | `none` | Building screen index to use for the endgame return to the King's room |
| `sram` | `false` | Add SRAM backing |

If `spawns` is specified, spawn points not listed in the mappings use building screen 1 (Guru Temple/Church).

When entering a building normally, the game stores the current overworld palette and restores it when exiting. When spawning in a building, however, the default palette of the destination world is used instead. The `exit_palettes` parameter allows this palette to be overridden per spawn point. Spawn points not listed in `exit_palettes` use their respective world's default palette.

Similarly, `exit_music` allows the music played when exiting a building after spawning to be overridden per spawn point.

If `pal2mus=true`, the exit music is automatically determined using the game's palette-to-music mappings. This takes into account any palette overrides specified in `exit_palettes`. If a palette has multiple music mappings, the first matching entry is used. If no mapping exists for the palette, the default music of the spawn point's destination is used instead.

The exit music is determined in the following order of precedence:

1. An explicit mapping in `exit_music`
2. The first matching palette-to-music mapping, if `pal2mus=true`
3. The default music of the spawn point's destination world and screen

The `pal2mus` parameter can be used without specifying either `exit_palettes` or `exit_music`. The palette-to-music mappings are resolved when patching the ROM, rather than at runtime.

The exit palette and music overrides only apply when spawning in a building, whether after death or when loading a saved game. Normal building entry and exit behavior is unaffected.

By default, the player faces left when entering buildings and right when exiting. Screens listed in `right` reverse this behavior: the player enters facing right and exits facing left. The same rules apply when spawning in a temple.

If `end_screen` is specified, the endgame sequence uses the selected building screen's palette, music, tileset, and starting position instead of the hardcoded values. The facing direction also follows `right`, although the scripted movement during the endgame may override it.

The `spawns`, `exit_palettes`, `exit_music`, `pal2mus`, `right`, and `end_screen` parameters can be used independently. If neither `exit_music` nor `pal2mus=true` is specified, the vanilla exit music behavior is preserved. Similarly, omitting the other overrides preserves their corresponding vanilla behavior.

`BuildingScreenConfig spawns=0:5+1:6+2:0 exit_palettes=1:12+2:15 exit_music=2:5 pal2mus=true right=0+6 end_screen=0 sram=true`

In this example:

- Spawn point 0 uses building screen 5
- Spawn point 1 uses building screen 6
- Spawn point 2 uses building screen 0
- All other spawn points use screen 1
- When exiting a building after spawning at spawn point 1 or 2, palette 12 or 15 is used, respectively
- All other spawn points use their respective world's default exit palette
- Spawn point 2 uses music 5 when exiting the building
- All other spawn points use music determined by their exit palette, falling back to the default music if no mapping exists
- Building screens 0 and 6 are entered facing right and exited facing left
- The endgame sequence uses building screen 0
- The hack's runtime code and tables are stored in SRAM

To override exit palettes without changing any other building or spawn behavior:

`BuildingScreenConfig exit_palettes=2:15+4:0`

In this example, spawn point 2 uses exit palette 15 and spawn point 4 uses exit palette 0. All other behavior is unchanged.

To automatically select exit music based on the exit palettes:

`BuildingScreenConfig exit_palettes=2:15+4:0 pal2mus=true`

This applies the same palette overrides as the previous example, but also determines the exit music for all spawn points using the game's palette-to-music mappings.

To override exit music without changing exit palettes or any other building or spawn behavior:

`BuildingScreenConfig exit_music=2:5+4:3`

In this example, spawn point 2 uses exit music 5 and spawn point 4 uses exit music 3. All other spawn points use their default music.

---

### StageDoorDirection

Controls which direction the player faces when entering a screen through a stage door.

Normally, the game forces the player to face right. This hack instead preserves the player's current facing direction, with optional overrides for specific destination screens.

| parameter | default | meaning |
| --------- | ------- | ------- |
| `left` | `none` | World/screen pairs that force the player to face left, in the form world:screen. Multiple pairs are separated with + |
| `right` | `none` | World/screen pairs that force the player to face right, in the form world:screen. Multiple pairs are separated with + |
| `start_left` | `false` | Make the player face left when starting a new game |
| `bank` | `15` | ROM bank used for the stage door direction routine |
| `addr` | `auto` | CPU address for the routine |
| `sram` | `false` | Add SRAM backing |

For most purposes, installing `StageDoorDirection` without any parameters is sufficient. This simply preserves the player's facing direction instead of forcing them to face right.

`StageDoorDirection start_left=true left=0:3+0:7+2:12 right=1:5+3:9`

In this example:

- The player faces left when starting a new game.
- World 0, screens 3 and 7 force the player to face left.
- World 2, screen 12 forces the player to face left.
- World 1, screen 5 and world 3, screen 9 force the player to face right.
- All other stage door transitions preserve the player's current facing direction.

The `left` and `right` parameters refer to the destination screen, not the screen the player is leaving. Left overrides take priority if a screen appears in both lists.

**The hack also applies to the starting screen.** The `start_left` parameter controls the player's initial direction when starting a new game, while `left` and `right` control the direction when arriving at that same screen through a door. These can be configured independently.

If the **SameWorld-to-StageDoor** hack is installed, these direction rules also apply to same-world doors that use the stage door transition mechanism.

This is a specialized hack, primarily useful for custom stage layouts and door transitions. Most users will not need to configure individual screens.

The routine can be installed in bank 15, another ROM bank using the vanilla far-call mechanism, or SRAM. When `sram=true`, `bank` and `addr` cannot be specified.

---

### PushBlockScript

Executes an iScript when the player pushes against a pushable block (metatile property 6) for a specified number of frames. Optionally plays a sound effect before executing the script.

Normally, pushing blocks requires a specific item and quest progression, plays a sound after 63 frames, and opens the path to Mascon after 96 frames. This hack replaces that behavior with a configurable script and sound effect, allowing custom interactions with pushable blocks.

| parameter | default | meaning |
| --------- | ------- | ------- |
| `frames` | `96` | Number of consecutive frames required to execute the script (1–255) |
| `script` | none, required | Index of the iScript to execute |
| `sound` | `true` | Play a sound effect while pushing |
| `sound_id` | `15` | ID of the sound effect to play |
| `sound_frames` | `63` | Number of frames before playing the sound effect (must be less than `frames`) |

`PushBlockScript frames=90 script=154 sound=true sound_frames=25 sound_id=6`

In this example, pushing against a block for 25 consecutive frames plays sound effect 6. Continuing to push for 90 frames executes iScript 154.

The push counter resets when the player stops pushing or is no longer facing a pushable block. Both the sound effect and script execute when the counter reaches their respective thresholds. Setting `sound=false` disables the sound effect entirely.

The default timing and sound match vanilla behavior. The hack does not check the vanilla item or quest requirements, allowing pushable blocks to be used anywhere in the game.

**PushBlockScript completely replaces the vanilla push-block behavior**, including the event that opens the path to Mascon. If pushing a block should still trigger a tilemap change on the same screen, use **screen event handler 3 (custom dynamic tilemap changes)** instead of **handler 1 (vanilla push-block final spring opening)**. The script can then set the appropriate flag and call `RunScreenHandler` to apply the tilemap changes.

Although only one script can be configured, **the script can use `IfWorld` and `IfScreen` to execute different logic depending on the current location**. This allows the same hack to support independent push-block behavior across multiple worlds and screens.

**PushBlockScript works particularly well with dynamic tilemap changes and `AtlasDevPreventTextBox`.** Together, these allow scripts to modify the screen directly when a block is pushed, without displaying a textbox or interrupting gameplay. This makes it possible to seamlessly open passages and trigger environmental changes.

For scripts that only need to display text under certain conditions, **`AtlasDevOpenTextbox` and `AtlasDevHideTextbox`** can be used to show and hide the textbox explicitly. For example, a script could open a passage the first time a block is pushed, but display a message on subsequent attempts. This allows most interactions to run without a textbox while still providing feedback when needed.

**Note:** The push counter is an 8-bit value and wraps around after 255 frames. Holding against a block long enough may therefore play the sound or execute the script again. Scripts should use flags or other conditions to prevent unwanted repeated effects. It is also possible to have the script execute a tilemap change which removes or replaces the push-blocks, like in the vanilla game.

---

### ExtraTitleScreenChr

Adds up to five custom CHR tiles to the title screen, optionally loaded from an external binary file.

The original game does not populate CHR tiles `$FB`–`$FF` on the title screen, leaving these slots available for custom graphics. This hack loads 1–5 tiles (16 bytes per tile) into these slots when the title screen is initialized.

The new tiles can be used in the [Misc interface](./cli-guide.md#miscellaneous-data), where characters can be referenced using `<N>` or `<$N>` syntax (decimal or hexadecimal tile indices).

For example, the original title screen string:

```text
TitleString0.Text "START"
```

Can be changed to:

```text
TitleString0.Text "<$fb><$fc><$fd><$fe><$ff>"
```

This displays all five custom tiles in place of the original text.

The CHR data must contain exactly one to five CHR tiles (16, 32, 48, 64 or 80 bytes total).

| parameter | default | meaning |
| --------- | ------- | ------- |
| `file` | optional | Path to a binary file containing 1–5 CHR tiles |
| `data` | optional | Binary data containing 1–5 CHR tiles, byte values separated by + |
| `sram` | `false` | Add SRAM backing |

To read from file:

```text
ExtraTitleScreenChr file=title.chr
```

To inline binary data directly (this example adds one chr-tile, an exclamation mark, to PPU index $fb):

```text
ExtraTitleScreenChr data=$08+$18+$18+$10+$10+$00+$30+$00+$08+$18+$18+$10+$10+$00+$30+$00
```

To use SRAM backing:

```text
ExtraTitleScreenChr file=title.chr sram=true
```

---

### Misc

A collection of small gameplay and quality-of-life tweaks that do not warrant their own dedicated hack.

| parameter | default | meaning |
| --------- | ------- | ------- |
| `start_menu` | `false` | Allow the player menu to be opened immediately when starting a new game |
| `safe_hourglass` | `false` | Prevent the Hourglass from reducing the player's HP |
| `trigger_size` | `none` | Set the invisible dialogue trigger sprite's bounding box width and height in pixels, in the form `w:h` |
| `intro_steps` | `none` | Change the intro footstep sound effect ID, or use `$ff` to disable the footsteps entirely |
| `preserve_mattock` | `false` | Keep the Mattock after use |
| `preserve_hourglass` | `false` | Keep the Hour Glass after use |
| `preserve_wingboots` | `false` | Keep the Wing Boots after use |
| `preserve_red_potion` | `false` | Keep the Red Potion after use |
| `preserve_elixir` | `false` | Keep the Elixir after (automatic) use |
| `glove_xp` | `true` | Award 100 XP when picking up a Glove |
| `ointment_xp` | `true` | Award 100 XP when picking up an Ointment |
| `sugata_damage` | `none` | HP damage (0-255) dealt by Sugata's screen-wide flash attack (vanilla: 10) |
| `music_title` | `none` | Music played on the title screen |
| `music_intro` | `none` | Music played during the intro |
| `music_outro` | `none` | Music played during the outro |
| `music_shadow_eura` | `none` | Music played when Shadow Eura's sprite behavior is initialized |
| `music_hourglass` | `none` | Music played when using the Hour Glass |
| `music_death` | `none` | Music played when the player dies |
| `music_boss` | `none` | Music played by the boss screen event handler |
| `music_end` | `none` | Music played by the final boss killed screen event handler |
| `music_mantra` | `none` | Music played on the mantra entry screen |

Any parameter may be omitted to leave the corresponding game behavior unchanged.

```text
Misc start_menu=true safe_hourglass=true trigger_size=16:32
```

#### Invisible Dialogue Trigger

The invisible dialogue trigger (sprite 79) has an unusually large hitbox by default. This can be inconvenient when using it for scripted events, since the player may activate the trigger from much farther away than intended. The `trigger_size` parameter lets you specify a smaller hitbox, such as `16:16` or `16:32`, depending on the intended interaction area.

**Note:** The invisible dialogue trigger is also affected by gravity by default. Its behavior script is:

```text
.entrypoint 79 ; Invisible Dialogue
  Behavior_Fall ticks=0
  End
```

To make the trigger remain stationary, remove the falling behavior:

```text
.entrypoint 79 ; Invisible Dialogue
  End
```

For scripted events, a smaller hitbox combined with disabled gravity generally makes the trigger easier to position and control.

#### Item Preservation

The parameters allowing you to keep items after using them only apply to the vanilla use-logic. If you override any of these via general hack `ItemScripts`, you need to handle preservation logic yourself by using parameter `clear=false` and deciding when to consume the items in the use-scripts themselves.

#### Music Overrides

The `music_*` parameters allow you to override hardcoded music changes that are not controlled by the normal screen music configuration.

Each parameter accepts a music track ID, or `$ff` to disable the corresponding music change entirely. Disabling a music change leaves the currently playing music unaffected by that particular music change, rather than explicitly selecting a different track.

For example, to prevent Shadow Eura from overriding the music configured for the screen:

```text
Misc music_shadow_eura=$ff
```

To disable the music change when using the Hour Glass and select a different track for boss encounters:

```text
Misc music_hourglass=$ff music_boss=$05
```

Note that `music_shadow_eura` is tied to Shadow Eura's sprite behavior, not to a particular screen. The override therefore also applies if Shadow Eura is placed elsewhere in the game.

Music overrides for spawning in a temple and entering the final King's room are handled by the `BuildingScreenConfig` general hack instead.

> **SRAM compatibility:** The `music_mantra` parameter patches the same instructions as the `fix_intro_music` option of the `SRAM` general hack. Setting `music_mantra=$00` is equivalent to enabling `fix_intro_music`. If both options are used, the last installed hack takes precedence. It is recommended to use only one of these options.

The `Misc` hack acts as a home for minor gameplay and quality-of-life changes which do not justify a dedicated hack of their own. New parameters may be added in future versions.

---

### AtlasDevFrameScheduler

A neutral frame scheduler other hacks build on: an NMI tick with three role slots and one physical post-deadline vector for work that must run after the frame's last critical PPU write. PRE roles run only when both the PPU queue and nametable-strip work are idle. On its own it changes nothing visible — it exists so per-frame hacks can share one hook instead of each patching the NMI.

| | |
| --- | --- |
| space | 156 bytes of bank 15 |
| ram | $04D8-$04DE |
| roms | US, US rev A, EU, JP |
| switch | none |
| order | before its roles: DayNightCycle, InfectedTint, TimeOfDay, StatusWard, TriggerLayer, GhostTrail, and JumpControl, FallControl or RunControl when they use the scheduler |
| refused with | none |

The three slots are RAM, so scripts can switch roles on and off at runtime with the AtlasDevArmRole and AtlasDevDayNight opcodes. At build time, a boot slot is unclaimed only when its arm byte is zero and its PRE vector still points to the scheduler's default stub. A role installer reuses only a compatible existing kind or claims the first unclaimed slot, refusing without modifying the ROM when none is available. The first POST role requires marker 0 and the default stub. A later compatible role takes the vector and ends with `JMP` to the previous bank 9 handler, so both run in order. Before chaining, the installer checks for marker 1 and an occupied address in bank 9. Those checks catch malformed lane state; each role still has to be compatible with the handler it follows. On a 256 KiB ROM the bank 9 handlers stay below $A000, where tilemap changes and the SRAM code backing are written.

Kinds `$80` to `$ff` are gate only: a slot holding one is armed, cleared and tested exactly like any other kind, but the tick never calls its vector, so a hack that only needs a runtime switch costs the tick nothing beyond the slot test. AtlasDevJumpControl with `switchable=1` is such a client, on kind `$86`.

The current runtime opcodes do not retain persistent kind-to-slot affinity: when arming an inactive kind, they select the first zero RAM slot. Runtime composition is therefore safe only while candidate slots use stub PRE vectors. A future scheduler ABI extension is required before boot-off non-stub PRE roles can reserve a lane across runtime disarm/rearm operations.

No parameters.

```text
AtlasDevFrameScheduler
```

### AtlasDevDayNightCycle

A day and night cycle: the three background palette rows dim from the engine's own palette shadow and return on a configurable day length, with the HUD row untouched. Scripts can stop and start the cycle with AtlasDevDayNight or AtlasDevArmRole 2; stopping always completes an eight-call full-daylight sweep before going quiet, even when stopped during dawn.

| | |
| --- | --- |
| space | about 160 bytes of bank 9 |
| ram | $04E2-$04E6 |
| roms | US, US rev A, EU, JP |
| switch | AtlasDevArmRole 2 |
| order | after FrameScheduler; before InfectedTint, TimeOfDay, StatusWard, TriggerLayer, EnemyHud and FaxOptions |
| refused with | VerticalScroll |

| parameter | default | meaning |
| --- | --- | --- |
| `length` | `2048` | frames per full day cycle, multiple of 8 |

```text
AtlasDevDayNightCycle length=7200
```

### AtlasDevInfectedTint

Tints sprite palette 0 with three configurable colors and a pulse, for a
poisoned or cursed look on the hero.
Runs beside other roles on the same scheduler; scripts switch it with
AtlasDevArmRole 3, and switching off restores the palette from the
engine's shadow.

| | |
| --- | --- |
| space | about 125 bytes of bank 9 |
| ram | $04E7-$04E8 |
| roms | US, US rev A, EU, JP |
| switch | AtlasDevArmRole 3 |
| order | after FrameScheduler and DayNightCycle; before StatusWard |
| refused with | VerticalScroll |

| parameter | default | meaning |
| --- | --- | --- |
| `colors` | `$09+$19+$29` | three palette values, plus separated |
| `pulse` | `$20` | one-bit pulse mask; `0` for steady. Each color plus `pulse >> 1` must stay at or below `$3F` |
| `armed` | `1` | `0` installs it dormant, for scripts to switch on |

```text
AtlasDevInfectedTint colors=$0C+$1C+$2C pulse=0
```

### AtlasDevTimeOfDay

An in-game clock with a two-digit hour readout in the HUD, running as a
role on the AtlasDevFrameScheduler. The readout uses the engine's own
digit convention, so it inherits the HUD font and palette automatically.
Like the tint, it chains onto a post
lane another role already holds, so the day cycle, the tint and the
clock can all run in the same frame. Scripts switch it with
AtlasDevArmRole 4; switching off blanks the readout and resets the
clock, so re-arming starts the day at the start hour again.

| | |
| --- | --- |
| space | about 211 bytes of bank 9 |
| ram | $04E9-$04EC |
| roms | US, US rev A, EU, JP |
| switch | AtlasDevArmRole 4 |
| order | after FrameScheduler and DayNightCycle; before StatusWard |
| refused with | VerticalScroll |

| parameter | default | meaning |
| --- | --- | --- |
| `hourlength` | `300` | frames per in-game hour |
| `start` | `12` | the hour the clock boots at, `0` to `23` |
| `cell` | `$2038` | nametable address of the two readout cells |

```text
AtlasDevTimeOfDay hourlength=600 start=6 cell=$2038
```


### AtlasDevStatusWard

Turns a timed status effect into a configurable forcefield. While the
selected timer is active, living monsters inside the field radius are pushed
away from the player; pull mode turns the same rule into a magnet with an
eight-pixel dead zone. The trigger is the game's own status counter, so any
ordinary item, shop or script that grants that effect also grants the ward.
Scripts switch the role
with AtlasDevArmRole 5.

| | |
| --- | --- |
| space | about 94 bytes of bank 9; with `fieldfx`, 116 to 511 bytes of bank 15 depending on its options, and up to about 180 of bank 9 |
| ram | none; with `fieldfx`, sprite slots $07F0-$07FF |
| roms | US, US rev A, EU, JP; settings over about 370 bytes are refused on JP |
| switch | AtlasDevArmRole 5 |
| order | after FrameScheduler, DayNightCycle, InfectedTint and TimeOfDay; before PpuDrainUnroll |
| refused with | VerticalScroll; GhostTrail with `fieldfx` |

The role body uses no additional RAM and joins the existing POST chain. If
all three scheduler kinds are occupied, it installs dormant without
displacing them so a script can swap kind 5 in later. Multiple StatusWard
entries can share kind 5—for example, one entry per status trigger—but only
one entry may enable `fieldfx`; that entry owns all three PRE vectors. A PRE
vector already claimed by another hack is refused without modifying the ROM.

| parameter | default | meaning |
| --- | --- | --- |
| `trigger` | `ointment` | status that carries the field: `ointment`, `glove`, `wingboots`, `hourglass`, `any`, or `always` |
| `radius` | `40` | field radius in pixels, 4 to 120 |
| `push` | `2` | pixels moved per active frame, 1 to 4 |
| `exempt` | `$33` | one entity id the field never moves |
| `pull` | `false` | pull monsters inward instead of pushing them outward; requires `radius` above 12 |
| `arc` | `both` | active side of the player: `both`, `front`, or `back` |
| `fieldpulse` | `0` | rest mask; the field sleeps while the scheduler counter masked by this byte is zero (`$18` rests 8 of every 32 frames) |
| `aura` | `false` | conduct an installed AtlasDevInfectedTint through slot 2 while active; cannot be combined with `trigger=always` and owns slot 2 during the effect |
| `fieldfx` | `false` | draw the field sprites in OAM entries 60 to 63; claims all three PRE vectors |
| `fieldtile` | `$40` | first existing sprite tile used by the field orbs |
| `fieldattr` | `0` | OAM attribute used by the orbs; 0 uses sprite palette 0 |
| `fieldspeed` | `3` | pattern speed, 0 (static) through 5; each angle/radius stage lasts `1 << (6-speed)` scheduler ticks when nonzero |
| `fieldcount` | `4` | number of orbs: 1, 2, or 4 |
| `fielddir` | `cw` | orbit direction: `cw` or `ccw`; for radial patterns, `ccw` mirrors fixed compass indices (`angle XOR 7`), rather than reversing the radius sequence |
| `edgepark` | `false` | park an orb outside X 0–255 or Y 0–239, including signed offsets that would wrap onto the opposite edge |
| `fieldpattern` | `orbit` | `orbit`, `expand` or `contract`; radial modes keep fixed compass angles and cycle through quarter, half, three-quarter and full radius, forward or backward |
| `fieldblink` | `0` | visual-only rest mask: hide the field when the scheduler counter AND this mask is zero; 0 disables this extra gate |
| `fieldframes` | `1` | 1, 2 or 4 consecutive existing sprite tiles starting at `fieldtile`; the interval must end at or before tile 256 |
| `fieldanimspeed` | `3` | tile animation speed, 0 through 5; 0 freezes the first tile, otherwise each tile lasts `1 << (6-speed)` scheduler ticks |

These options change the graphic only: `radius`, `push`, `pull` and the
existing `fieldpulse` still control the force. In radial modes, each stage's
radius is rounded to the nearest integer (half upward), then its compass
offsets are rounded; `fieldspeed=0` holds the full radius for both expansion
and contraction. Animation selects `(counter >> (6-fieldanimspeed)) AND
(fieldframes-1)`. All options share the existing scheduler counter, so a
blink or pulse mask can hide entire radius stages or animation frames. For
example, `fieldpulse=$18` with `fieldspeed=3` hides stage 0: quarter radius
for expansion, full radius for contraction. Set both rest masks to 0 when
every phase should be visible.

No new RAM, OAM entries or graphics are allocated. Tiles must already be
loaded in sprite CHR RAM; this is not a custom-art importer. Cleanup preserves
tiles outside the configured interval, but another sprite using a tile
inside that same interval is indistinguishable from a field sprite. With
`fieldfx=false`, visual options emit no code. Omitted new options retain the
previous byte-for-byte emission. Larger visual configurations consume more
fixed-bank space and are rejected transactionally if they do not fit.

Use at most one `aura=true` entry. Multiple aura-enabled wards currently
compete for the tint slot: an inactive entry can clear another entry's glow.
For one glow shared by the four status effects, use `trigger=any`.

```text
AtlasDevStatusWard trigger=wingboots radius=48 push=1 fieldpulse=$18 aura=true fieldfx=true edgepark=true
```

```text
AtlasDevStatusWard trigger=wingboots fieldfx=true edgepark=true fieldpattern=expand fieldspeed=3 fieldframes=4 fieldanimspeed=4
```

The default role uses 96 bytes in bank 9 and no fixed-bank bytes beyond
its scheduler. The scheduler uses 156 bytes and seven RAM bytes; the ward
adds zero RAM. A basic four-orb field adds 236 fixed-bank bytes. A tested
expanded, clipped, four-tile field adds 461 bytes (617 including scheduler).
Byte checks at build time decide whether a configuration fits.
Tested in play on US revision 0 only.

The force tests horizontal distance only; the circular graphic does not add
a vertical collision test. Entries with zero HP and the configured exempt ID
are skipped. `aura=true` can displace another role in slot 2; reserve that
slot for tint and use a single aura owner. The graphic shares the engine's
sprite limit and costs up to four additional sprites on a scanline.

### AtlasDevJumpControl

Coyote time, a jump buffer, a short hop on early release and optional
extra jumps in the air, for the hero's jump. Step off a ledge and A still
jumps for `coyote` frames. Press A up to `buffer` frames before landing
and the jump fires on the first grounded frame. Release A after
`shorthop` ascent phases and the arc comes down along the same curve it
went up, so a tap is a one-tile hop and a hold is the full jump.
`airjumps` extra jumps are allowed in the air, reloaded on landing and
never while the Wing Boots are flying. Each parameter is 0 to 15 and 0
turns that feature off; with all four at 0 nothing is installed.

| | |
| --- | --- |
| space | 214 bytes of bank 15 (234 with `switchable=1`, 254 with `flag`); with `sram=true`, the same in SRAM |
| ram | $04DF |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, AtlasDevArmRole with `switchable=1` |
| order | with `switchable=1`, after FrameScheduler |
| refused with | none |

Three vanilla instructions in the bank 15 jump code are retargeted to
stubs placed with the other general hacks, 152 bytes with the defaults
and 214 with every feature on. The stubs run in the main loop and cost
nothing in vblank. One RAM byte at $04df holds the buffer countdown and
the air jumps left; the fall grace counter at $b1 and bit 1 of $a4 are
used with their vanilla meaning. Jumps made with A held are unchanged frame for frame.

With `sram=true` the stubs run from the SRAM code area instead, and bank 15
keeps only the three retargeted instructions.

With `switchable=1` the hack becomes a script controlled client of
AtlasDevFrameScheduler, which must then appear earlier in the list. It
claims kind `$86` in the next free boot slot, every stub runs only while
some slot holds that kind, and `AtlasDevArmRole $86, 0` switches jump
control off mid game while `AtlasDevArmRole $86, 1` switches it back on;
switching off also clears its RAM byte. `armed=0` installs it off until a
script arms it. The kind is gate only, so the tick never calls the slot;
the cost is 82 bytes of gates in the stubs.

`flag=n` is the lighter runtime switch: every stub runs only while extended
flag `n` is set, so a script switches jump control with `SetFlag n` and
`ClearFlag n`, no scheduler needed. The flag page is cleared at reset, so a
`flag` install is off until a script sets the flag; a clear flag is
indistinguishable from stock. `flag` and `switchable` are two forms of the
same switch and cannot be combined; `armed` belongs to `switchable`.

| parameter | default | meaning |
| --- | --- | --- |
| `coyote` | `5` | frames after leaving a ledge during which A still jumps, 0 to 15 |
| `buffer` | `5` | frames before landing during which an A press is remembered, 0 to 15 |
| `shorthop` | `3` | ascent phases before releasing A shortens the jump, 0 to 15; 3 is 16 pixels, one tile |
| `airjumps` | `0` | extra jumps allowed in the air, 0 to 15 |
| `switchable` | `0` | `1` gates the hack on scheduler kind `$86` so AtlasDevArmRole can switch it; requires AtlasDevFrameScheduler |
| `armed` | `1` | with `switchable=1`, whether the hack is on at boot |
| `flag` | none | extended flag 0 to 247 that switches the hack on at runtime; cannot be combined with `switchable` |
| `sram` | `false` | Add SRAM backing |


`profile` sets all four at once, in the spirit of the game named, and any
knob given explicitly overrides it. With no profile the defaults above apply.

| profile | coyote | buffer | shorthop | airjumps |
|---|---|---|---|---|
| `vanilla` | 0 | 0 | 0 | 0 |
| `zelda2` | 3 | 3 | 1 | 0 |
| `metroid` | 5 | 5 | 3 | 0 |
| `megaman` | 0 | 2 | 1 | 0 |
| `castlevania` | 0 | 0 | 0 | 0 |
| `ninjagaiden` | 2 | 3 | 0 | 0 |
| `ghostsngoblins` | 0 | 0 | 0 | 0 |
| `kidicarus` | 4 | 4 | 2 | 0 |
| `contra` | 2 | 3 | 0 | 0 |
| `arcade` | 5 | 5 | 3 | 1 |

```text
AtlasDevJumpControl coyote=5 buffer=5 shorthop=3 airjumps=1
AtlasDevJumpControl switchable=1 armed=0
AtlasDevJumpControl flag=20
```

### AtlasDevFallControl

Replaces the constant 8 px-per-frame drop with a fall curve, and reads Left/Right while the hero is in the air. Profiles expand to both knobs; an explicit `curve=` or `steer=` overrides one of them. `profile=vanilla` installs nothing. No RAM is used: the fall phase lives in the jump-phase byte, which is idle during free fall.

| | |
| --- | --- |
| space | 60 to 80 bytes of bank 15 depending on the curve (105 with `flag`, 139 with `kind`); with `sram=true`, the same in SRAM |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, AtlasDevArmRole with `kind` |
| order | with `kind`, after FrameScheduler |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `profile` | `arc` | `vanilla`, `arc`, `zelda2`, `floaty`, `moon`, or a shared feel name from the table below |
| `curve` | from the profile | px per fall frame, `+`-separated, 1 to 16 entries of 0 to 8; the last entry repeats as the terminal speed |
| `steer` | from the profile | `0` vanilla, `1` steer only while a direction is held (momentum kept otherwise), `2` full air control |
| `kind` | `0` | `0` always on; `1` to `255` makes the hack script controllable: every stub runs the vanilla bytes unless an AtlasDevFrameScheduler slot holds this kind, so `AtlasDevArmRole kind, 1` and `AtlasDevArmRole kind, 0` switch it at runtime. Requires AtlasDevFrameScheduler earlier in the list. Kind `6` is the registered number for this hack |
| `boot` | `true` | with `kind`, seed a scheduler boot slot so the hack is on from power on; `false` leaves arming to a script |
| `flag` | none | extended flag 0 to 247 that switches the hack on at runtime: every stub runs the vanilla bytes while the flag is clear, so `SetFlag n` and `ClearFlag n` switch it with no scheduler. Cannot be combined with `kind`; `boot` belongs to `kind` |
| `sram` | `false` | Add SRAM backing |

| profile | curve | steer |
| --- | --- | --- |
| `vanilla` | none | 0 |
| `arc` | `1+1+1+1+2+2+4+4+4+4+8` | 1 |
| `zelda2` | `1+2+3+4+5+6+7+8` | 2 |
| `floaty` | `1+1+2+2+3+3+4+4+5+5+6` | 2 |
| `moon` | `0+0+1+1+1+2+2+2+3+3+4` | 2 |
| `metroid` | `1+1+2+2+3+3+4+4+5+5+6` | 2 |
| `megaman` | `1+2+3+4+5+6+7+8` | 2 |
| `castlevania` | vanilla | 0 |
| `ninjagaiden` | `1+2+3+4+5+6+7+8` | 2 |
| `ghostsngoblins` | vanilla | 0 |
| `kidicarus` | `1+1+2+2+3+3+4+4+5+5+6` | 1 |
| `contra` | `1+2+3+4+5+6+7+8` | 2 |
| `arcade` | `1+2+3+4+5+6+7+8` | 2 |

The names from `metroid` down are shared with `AtlasDevJumpControl`,
`AtlasDevLadderControl` and `AtlasDevCombatFeel`, so the same profile on
each composes into one feel. Each is a first pick in the spirit of the game
named, not a port of its numbers; several share a curve for now, and the
values will be tuned by play.

Steering changes which gaps can be crossed; mode 1 keeps every vanilla jump as it was until a direction is pressed. A jump that runs out over a pit keeps its speed, and a phase left over from a longer curve is clamped before use, so switching the hack on mid fall is safe. Knockback in the air restarts the curve. The Wing Boots slow fall is untouched. With `kind` set, the installer reuses a slot already holding the kind or claims the first free boot slot, and refuses without modifying the ROM when none is available. With `flag` set the same gated stubs test the extended flag instead of the slots; the flag page is cleared at reset, so a `flag` install is off until a script sets the flag, and a clear flag is indistinguishable from stock.

```text
AtlasDevFallControl profile=zelda2
AtlasDevFallControl curve=1+1+2+2+4+8 steer=1
AtlasDevFrameScheduler
AtlasDevFallControl profile=arc kind=6
AtlasDevFallControl profile=zelda2 flag=21
```

### AtlasDevLadderControl

How fast the hero climbs, and whether he may attack while on a ladder.
Climb speed is four numbers the vanilla ROM already holds as constants, so
with default parameters this hack writes nothing at all and the patched ROM
is byte identical to the source.

| | |
| --- | --- |
| space | none when only `up` or the Wing Boots speeds change; 14 bytes of bank 15 for `attackflag`, 37 for a `down` above 256, up to 93 with `flag`; with `sram=true`, the same in SRAM |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `attackflag=n` |
| order | any |
| refused with | none |

Stock climbs up at 160 subpixels per frame and down at 192, so descent is a
fifth faster than ascent, and the two are separate numbers rather than one
speed with a sign. `up` and `down` set them, and `wingdown` sets the Wing
Boots descent, all in subpixels per frame where 256 is one pixel. `wingup`
is the odd one out and is whole pixels per frame, because vanilla subtracts
only from the whole pixel byte there and widening it would need more space
than the instruction has.

`down` above 256 uses a 37-byte floor cap so a fast step cannot leave the
hero stuck inside the floor at a ladder's bottom. The speed is unchanged in
an open shaft. Slower descent and Wing Boots keep the original movement code.

`attack=1` lets the hero swing while on a ladder, which vanilla refuses with
a single branch. The refusal outlasts the input: the game counts the hero as
climbing until his body leaves the rung, not only while he is moving, so one
tap of Up keeps it in force.

`attackpose=1` fixes the animation that goes with it. Two frame selectors
choose the hero's appearance, one for the weapon and shield overlays and one
for the body, and both ask whether he is climbing before they ask whether he
is attacking, because vanilla never needed the second question. Fixing only
one gives the hero three arms, the overlays drawing the swing while the body
still holds the rungs. Both are reordered to test the attack bit first, in
place, and the result is smaller than what it replaces.

`attackflag=n` gates the attack on extended flag `n` at runtime instead of
enabling it outright, so a script can allow ladder attacks after an item or
an event with `SetFlag` and take them away again with `ClearFlag`. Only the
operand of the existing call is retargeted, into a 14 byte stub, so the
the other users of the same climbing test keep vanilla behavior: jumping off
a ladder, casting magic and the body's own climb pose are untouched. A
clear flag is indistinguishable from stock, and the flag page is cleared at
reset, so a runtime build plays exactly like the original game until the
script sets the flag. `attackflag` and `attack=1` are mutually exclusive.

`flag=n` does the same for the climb speeds: every speed block whose value
differs from vanilla (`up`, `down`, `wingup`, `wingdown`) becomes a call into
a stub that runs the new constants while extended flag `n` is set and the
displaced vanilla bytes while it is clear. Blocks left at vanilla speed are
not touched. The stubs live in the free block, 35 bytes per 16 bit speed and
23 for the wing boots ascent. Fast `down` adds 23 bytes for the floor cap;
the clear-flag path still uses the displaced vanilla instructions.
`flag` alone, with every speed at vanilla, is refused because there is
nothing to switch. `flag` and `attackflag` are independent and may name the
same flag or different ones.

With `sram=true` the stubs run from the SRAM code area.

| parameter | default | meaning |
| --- | --- | --- |
| `up` | `160` | climb up speed in subpixels per frame, 1 to 2048 |
| `down` | `192` | climb down speed in subpixels per frame, 1 to 2048 |
| `wingup` | `1` | Wing Boots ascent in whole pixels per frame, 1 to 8 |
| `wingdown` | `384` | Wing Boots descent in subpixels per frame, 1 to 2048 |
| `attack` | `0` | 1 allows attacking while on a ladder |
| `attackpose` | `0` | 1 draws the attack frames while climbing instead of the climb pose |
| `attackflag` | none | extended flag 0 to 247 that allows the attack at runtime |
| `flag` | none | extended flag 0 to 247 that switches the changed climb speeds on at runtime; while it is clear the vanilla speeds run |
| `sram` | `false` | Add SRAM backing |


`profile` sets `up`, `down`, `attack` and `attackpose` at once, in the spirit
of the game named; Wing Boots are left as given, and any knob given
explicitly overrides the profile. `metroid` and `contra` have no ladders and
are refused here rather than invented: leave this hack out for those feels.

| profile | up | down | attack | attackpose |
|---|---|---|---|---|
| `vanilla` | 160 | 192 | 0 | 0 |
| `zelda2` | 224 | 224 | 1 | 1 |
| `megaman` | 255 | 255 | 0 | 0 |
| `castlevania` | 160 | 160 | 0 | 0 |
| `ninjagaiden` | 255 | 255 | 1 | 1 |
| `ghostsngoblins` | 160 | 192 | 0 | 0 |
| `kidicarus` | 224 | 224 | 1 | 1 |
| `arcade` | 255 | 255 | 1 | 1 |

```text
AtlasDevLadderControl up=384 down=448 attack=1 attackpose=1
AtlasDevLadderControl up=320 attackflag=4 attackpose=1
AtlasDevLadderControl up=384 down=448 flag=22
```

### AtlasDevLadderCrown

Gives ordinary ladder tops a stable exit. In `crown` mode, climbing onto a
supported top rung lets the hero stand with their feet on it, walk away,
jump, or press Down to climb back. Support is earned by climbing Up; falling
past a ladder or jumping back onto it does not create a platform. Wing Boots
flight and ordinary falls keep their usual behavior.

| | |
| --- | --- |
| space | 605 bytes of bank 15; with `sram=true`, 605 bytes of SRAM |
| ram | $04E0 |
| roms | US, US rev A, EU; JP only with `mode=floor` or `sram=true` |
| switch | `mode=vanilla` installs nothing |
| order | any |
| refused with | none |

`floor` mode stops ascent at the adjacent floor height without adding a
standing surface. `vanilla` installs nothing. Omitting the hack entirely also
leaves the original behavior unchanged. Neither option removes patches from
an already modified input ROM; always rebuild from your clean source ROM.

| parameter | default | meaning |
| --- | --- | --- |
| `mode` | `crown` | `crown`, `floor` or `vanilla` |
| `downhold` | `0` | eligible Down movement ticks to wait before leaving an earned crown, 0 to 8 |
| `align` | `0` | maximum horizontal correction toward the saved rung when descending from an earned crown, 0 to 8 pixels |
| `flush` | `false` | also support ladder tops that are level with the floor beside them |
| `roompolicy` | `all` | `all` rooms, only an `allow` list, or every room except a `deny` list |
| `rooms` | none | up to eight distinct `area:screen` byte pairs, separated by `+` |
| `sram` | `false` | Add SRAM backing |

Room policies apply to the ladder exit behavior, not to climb speed or
attacking. `allow` and `deny` require a nonempty list. `all` rejects a room
list. Mode and policy names are lowercase. Numeric values accept decimal,
`$` or `0x` hexadecimal, and `%` binary.

`downhold=3` waits three eligible Down ticks and begins descent on the fourth.
Releasing Down or pressing Up resets the wait. Alignment is limited to the
saved rung; it does not pull the hero toward other ladders. These options and
`flush` are exclusive to `crown` mode. `vanilla` rejects nondefault options
that would otherwise have no effect.

```text
AtlasDevLadderCrown
```

For a short pause before descending and a small alignment assist:

```text
AtlasDevLadderCrown downhold=3 align=2
```

To restrict the change to selected rooms:

```text
AtlasDevLadderCrown roompolicy=allow rooms=6:3+3:12
AtlasDevLadderCrown mode=floor roompolicy=deny rooms=1:2
```

These are alternatives; only one AtlasDevLadderCrown entry is allowed.

#### Flush ladder tops

A ladder whose top rung is level with the floor beside it has no rung above
the floor. The original game can't stand there: climbing up, the hero bobs at
the top and only Down works, and walking over the shaft he sinks 8 pixels and
gets stuck against the floor on the other side. The original maps have two
such tops, Branches screen 33 and Zenis screen 2, each with a crown floor on
its other side: climbing them already works with the default crown, but
walking over the shaft from the flush side still dips 8 pixels. `flush=true` supports them:

```text
AtlasDevLadderCrown flush=true align=8
```

Any impassable block beside the top rung counts as the floor, walls
included.

A flush top needs a ladder at least two blocks tall on its screen, the top
rung included. With a single block the hero climbs, slips back and grabs it
again forever, with or without this hack: the original game only climbs while
a ladder block is under him. This also applies to a ladder that continues on
the screen below, counting only the blocks on the top screen.

With it, climbing up stops with the hero's feet at floor level, and he can
walk off to either side, jump, or press Down to climb back. Walking onto the
top from the floor stands on it instead of sinking, and Down climbs from
there as from a climbed top. Two tops side by side are walked across the
same way. Falls and jumps still pass through the shaft. `downhold`,
`align` and the room policies apply to flush tops as they do to crowns, and
sticking-up tops behave as before. On the two original flush tops the dip
is gone.

Down climbs only when the hero is lined up with the ladder. A hero who walked
onto a top is rarely lined up, so `align=8` is recommended with `flush`: Down
anywhere over the ladder column lines him up and climbs. The column above the
top is clear, so the correction never moves him into a wall.

`flush=true` adds 58 to 63 bytes (663 by default, 776 for the largest
configuration) and no RAM. It does not fit next to AtlasDevJumpControl or
the scheduler in bank 15; use `sram=true` for those combinations. It costs
about 140 to 180 CPU cycles per frame while the hero stands on ordinary
ground.

Wing Boots turn the support off, as taking damage does: walking over a
flush top while flying sinks as in the original game.

The ladder top must have clear body space above it and an adjacent solid
floor beneath the top rung, or beside it with `flush=true`. Walking off,
taking damage, starting a jump or changing that geometry releases crown
support. This is not a general invisible floor over every ladder.

Supported input is an iNES or NES2 ROM with compatible movement code.
Compatibility is checked against the instructions and routines used by the
hack, not the region name. Mirroring and battery-backed RAM header flags are
accepted, as is unused iNES padding; the original header is preserved.
Trainer and CHR-ROM layouts are not supported. A ROM expanded to 512 KiB by
the editor is accepted, since the expanded regions copy bank 15 into bank 31;
it has 741 bytes of bank 15 space for general hacks instead of 785. The default
uses 605 bytes of bank 15 space. Crown reserves `$04e0` for support and `$04e1` for
the optional down-hold timer, separate from the scheduler, jump buffer and
palette roles. Script storage configured over either cell is rejected,
including mirrored addresses. Floor mode uses 315 bytes and no persistent RAM.
Room gates add code and tables; the largest crown configuration uses 713 bytes.
Code uses the bank 15 space assigned by FaxEdit's general-hack allocator,
including reclaimed space. Its location and capacity depend on the project.

With `sram=true` the body runs from the SRAM code area instead, and bank 15
keeps only the hooks Crown writes over the original movement code. This is
the way to fit Crown next to other hacks on an expanded ROM:

```text
SRAM
AtlasDevLadderCrown sram=true
```

AtlasDevJumpControl, AtlasDevFallControl and the scheduler's palette
roles can be listed together with this hack when their combined code fits.
Crown is installed first; other hacks keep their relative order, so place
AtlasDevFrameScheduler before its roles. A jump buffer adds ladder timer
handling: default crown plus default jump control uses 785 bytes;
default crown plus the scheduler uses 761. Both fit a 256 KiB ROM; on an
expanded one they need `sram=true`. Larger combinations can exceed the
available space and are rejected. No other hack is relocated or
given extra space by this feature.

Build these combinations from a compatible base ROM. Crown accepts an existing
scheduler only with unclaimed PRE and POST vectors; preinstalled
handlers and unknown NMI hooks are rejected. Hook checks also reject
incompatible movement patches. Script activation, climb speeds and ladder
attack settings are not part of this hack.


### AtlasDevSmartKeys

Opens a locked door with a matching key the hero is carrying, without
making the player select it first, and without disturbing whatever item is
currently selected. Keys are still spent one per door, still counted and
still bought in shops; only the trip to the item menu goes away.

| | |
| --- | --- |
| space | no free space, 79 stock bytes rewritten in bank 15 (84 with `flag`) |
| ram | none |
| roms | US, US rev A, EU |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | after PermaDoors |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `mode` | `carried` | `carried` opens a door with a key the hero is carrying; `vanilla` installs nothing |
| `flag` | none | extended flag 6, 7, 14, 15 and so on up to 247: the carried key works only while the flag is set |

The door gate checks a ring by asking whether the hero owns it, and a key
by asking whether it is the selected item. With this hack a carried key is
accepted the way a ring is, and it is still spent.

When the selected item is the right key, the door behaves exactly as it
always did and that key is the one spent. When it is not, one matching key
is taken from the item list instead, the list closes up around the gap, and
the selected item is left alone. A door the hero has no key for refuses with
its usual message.

The five key checks in vanilla are replaced by one shared check that lives in
the same bytes they occupied, so this hack uses no general hack space at all.
The unlocked case and the three ring checks are not touched. ROMs expanded to 512 KiB by the editor work too,
since the expanded regions copy bank 15 into bank 31.

`flag=n` gates the carried key on extended flag `n` at runtime, so a script
can switch the hack on with `SetFlag` and off with `ClearFlag`. A clear flag
is indistinguishable from stock, the flag page is cleared at reset, and
selecting the key still opens the door either way. The test runs in the five
spare bytes of the replaced checks, which fit one bit test, so `n` must be 6
or 7 modulo 8: 6, 7, 14, 15 and so on up to 247. Other flags are refused.

```
AtlasDevSmartKeys flag=7
```

With [PermaDoors](#permadoors) listed before it, a door opened with a
carried key is remembered too: the carried path calls PermaDoors' remember
routine through a 14-byte stub in general hack space, with the selected item
kept, since that routine assumes the selected key was spent.

```
PermaDoors
AtlasDevSmartKeys
```

[FlagDoorRequirements](#flagdoorrequirements) can be listed before or after
it. The requirements it adds stay with that hack, and keys and rings are
handled the same way as without it.

### AtlasExpPlungeAttack

`AtlasExpPlungeAttack damage=2` doubles weapon damage while falling.

| parameter | default | meaning |
| --- | --- | --- |
| `damage` | `3` | Multiply damage by 2 to 8, capped at 255. |
| `sram` | `false` | Run the code in SRAM to save space in bank 14. |

### AtlasExpPlungePause

`AtlasExpPlungePause holds=4` pauses the action for four frames when a weapon hits while falling.

| parameter | default | meaning |
| --- | --- | --- |
| `holds` | `8` | Pause for 1 to 30 frames per hit. |
| `sram` | `false` | Run the code in SRAM to save space in bank 14. |

### AtlasExpPlungeGlint

`AtlasExpPlungeGlint after=0` shows a glint at the weapon tip as soon as the hero falls.
It shares `$04F7` with AtlasDevGhostTrail, so use only one of them.

| parameter | default | meaning |
| --- | --- | --- |
| `after` | `3` | Wait 0 to 60 weapon draws during the fall. |
| `palette` | `1` | Sprite palette from 0 to 3. |
| `tile` | `$42` | First tile of an even/odd sprite pair. |
| `sram` | `false` | Run the code in SRAM to save space in bank 14. |

### AtlasExpPlungeShake

`AtlasExpPlungeShake pixels=2` gives an enemy a slight shake when you hit it while falling.
Only the sprite moves. The shake lasts until hit stun ends.

| parameter | default | meaning |
| --- | --- | --- |
| `pixels` | `4` | Shift the sprite 2 or 4 pixels to the right on alternate stun frames. |
| `sram` | `false` | Run the code in SRAM to save space in bank 14. |

### AtlasDevEnemyStats

Scales the enemy tables at build time. Every enemy's hit points, contact
damage, experience reward and coin drop are byte tables in the ROM, one entry
per enemy type, and this hack multiplies each table by a percent. The stun an
enemy takes when hit is a single byte and can be set directly.

| | |
| --- | --- |
| space | no free space, stock values rewritten in bank 14 |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | none |
| order | before EnemyHud |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `profile` | `normal` | `normal`, `easy`, `hard`, `nightmare` or `grind`, from the table below |
| `hp` | `100` | enemy hit points, percent of vanilla, 1 to 400 |
| `damage` | `100` | contact damage, percent of vanilla, 1 to 400 |
| `xp` | `100` | experience reward, percent of vanilla, 1 to 400 |
| `gold` | `100` | coin drops, percent of vanilla, 1 to 400 |
| `stagger` | `8` | the stun after a hit in frames, 1 to 255 |

Each percent applies to every entry of its table. Entries that are zero stay zero, since those
are the ids that are not monsters; everything else rounds to nearest, never
drops below one, and saturates at 255, so a boss already at 250 hit points
does not grow past that. `gold` scales the coin drops only; bread is left
alone. `stagger` is the stun in frames, vanilla 8, and it is also the length
of the hit flash, since one counter drives both.

`profile` sets all five at once, and any knob given explicitly overrides it:

| profile | hp | damage | xp | gold | stagger |
|---|---|---|---|---|---|
| `normal` | 100 | 100 | 100 | 100 | 8 |
| `easy` | 75 | 75 | 150 | 150 | 12 |
| `hard` | 150 | 150 | 100 | 100 | 6 |
| `nightmare` | 200 | 200 | 75 | 75 | 4 |
| `grind` | 100 | 100 | 200 | 200 | 8 |

The default is `normal` and writes nothing.

```
AtlasDevEnemyStats profile=hard
AtlasDevEnemyStats profile=nightmare xp=150
AtlasDevEnemyStats hp=150 damage=150 xp=75
```

### AtlasDevEnemyHud

Shows the health of the last enemy hit by a sword or spell. The bar sits
above the player meters, aligned with them, with an E on the left and the
enemy name on the right. Names use community names, shortened where needed
to fit fifteen characters.

| | |
| --- | --- |
| space | 95 bytes of bank 15 and 3,187 of bank 9 (1,577 with `names=false`); with `sram=true`, 3,279 bytes of SRAM (1,669 with `names=false`); `visibility=always` saves 5 |
| ram | $04EF-$04F5 |
| roms | US, US rev A, EU, JP |
| switch | `mode=vanilla` installs nothing |
| order | after EnemyStats and DayNightCycle; before Misc and FaxOptions |
| refused with | VerticalScroll |

| Parameter | Default | Meaning |
|---|---|---|
| `names` | `true` | Show enemy names. Set to `false` for just the bar and a smaller ROM footprint. |
| `visibility` | `timed` | Hide after 180 game-loop passes. Use `always` to keep the last living target visible. |
| `mode` | active | Set to `vanilla` to disable the hack. |
| `sram` | `false` | Add SRAM backing |

With `always`, you still need to hit an enemy first. The display clears when
the enemy dies, its slot is reused, you change rooms, or you die. In the
original game, an enemy at zero HP survives until the next hit; the bar
follows that behavior. Updates wait while the graphics queue is busy or the
screen is scrolling. The timeout counts game-loop passes, not seconds.

```text
AtlasDevEnemyHud
AtlasDevEnemyHud names=false visibility=always
```

Uses the existing graphics and does not change combat stats.

Names are English in all versions. Translations and randomizers are
not supported. The configuration must enable
`hack_enemy_hud_enabled`; required game code and free space are checked
before applying the hack.

Other hacks must leave the HUD
row and its RAM and ROM space free. Build from
the clean source ROM each time; the hack cannot be applied twice.

### AtlasDevCombatFeel

How the hero walks, how long he is safe after a hit, how far he is shoved,
and how fast he swings. Every knob is an operand byte the vanilla ROM already
holds, so with default parameters this hack writes nothing at all and the
patched ROM is byte identical to the source.

| | |
| --- | --- |
| space | none, or 57 bytes of bank 15 when the profile centres the hero on ladders; with `sram=true`, the same in SRAM |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | none |
| order | any |
| refused with | RunControl |

| parameter | default | meaning |
| --- | --- | --- |
| `profile` | `vanilla` | a profile from the table below |
| `walk` | `192` | the speed every walk starts at, subpixels per frame, 1 to `walkmax` |
| `walkmax` | `384` | the top walk speed, subpixels per frame, up to 2048 |
| `ramp` | `2+4+6+8` | the speed added every frame by title tier, four values 0 to 255 |
| `iframes` | `60` | the mercy time after a hit, 1 to 255 frames |
| `knockbackframes` | `3` | frames of the shove after a hit, 0 to `iframes` |
| `knockback` | `2048` | the shove speed, subpixels per frame, 1 to 2048 |
| `attack` | `8+3+8` | the three phases of a swing, 1 to 255 frames each |
| `moveattack` | `0` | `1` lets the hero walk during a swing |
| `sram` | `false` | Add SRAM backing |

The walk is not one speed. The hero starts every walk at 192 subpixels per
frame, three quarters of a pixel, and accelerates every frame by an amount
that depends on his title until he reaches 384, a pixel and a half. `walk`
and `walkmax` set those two speeds in subpixels per frame, where 256 is one
pixel, and `ramp` is the four per frame increments by title tier, vanilla
`2+4+6+8`; `ramp=0+0+0+0` gives a flat walk at the base speed. `walkmax` is
capped at 2048, eight pixels per frame, which is the speed the engine already
uses for the shove.

`walk` above 256 adds a 57-byte ladder-centering helper. It stops at the
alignment point instead of stepping past it repeatedly; ordinary walking
keeps the configured speed. `sram=true` runs the
helper from the SRAM code area instead, and bank 15 keeps only its hook.

`iframes` is the mercy time after a hit in frames, vanilla 60, written to all
three places the game sets it. The shove after a hit lasts while that counter
is above a threshold, so in vanilla it lasts three frames, and the threshold
is always written as `iframes` minus `knockbackframes`: raising the mercy
time never lengthens the shove by accident, and `knockbackframes=0` removes
the shove while keeping the mercy time. `knockback` is the shove speed in
subpixels per frame, vanilla 2048.

`attack` is the three phase lengths of a swing in frames, vanilla `8+3+8`,
of which the middle phase and the one after it are the frames the blade can
hit. `moveattack=1` lets the hero keep walking during a swing, which vanilla
refuses with a single branch; the pose is not changed, so he slides in the
swing pose, which is the honest cost of the option.

`profile` sets every knob at once. Each profile is a pick of numbers in this
game's units that plays in the spirit of the game it is named after, the way
`AtlasDevFallControl`'s `zelda2` is a curve shaped like that descent rather
than its bytes; none is a port of another engine's constants. A knob given
explicitly overrides the profile.

| profile | walk to walkmax | ramp | iframes | knockbackframes | knockback | attack | moveattack |
|---|---|---|---|---|---|---|---|
| `vanilla` | 192 to 384 | 2+4+6+8 | 60 | 3 | 2048 | 8+3+8 | 0 |
| `zelda2` | 320 flat | 0 | 60 | 4 | 1536 | 6+3+5 | 1 |
| `metroid` | 256 to 384 | 4+4+4+4 | 90 | 6 | 2048 | 8+3+8 | 1 |
| `megaman` | 352 flat | 0 | 60 | 2 | 1024 | 5+3+4 | 1 |
| `castlevania` | 192 flat | 0 | 45 | 8 | 2048 | 10+6+10 | 0 |
| `ninjagaiden` | 384 flat | 0 | 40 | 10 | 2048 | 4+3+4 | 1 |
| `ghostsngoblins` | 160 flat | 0 | 75 | 6 | 1536 | 7+4+7 | 1 |
| `kidicarus` | 288 flat | 0 | 60 | 3 | 1280 | 5+3+5 | 1 |
| `contra` | 384 to 448 | 8+8+8+8 | 30 | 2 | 1024 | 4+3+4 | 1 |
| `arcade` | 320 to 512 | 8+8+8+8 | 30 | 2 | 1024 | 6+3+6 | 1 |

```
AtlasDevCombatFeel profile=zelda2
AtlasDevCombatFeel profile=castlevania iframes=60
AtlasDevCombatFeel walk=256 walkmax=512 ramp=4+4+4+4
```

### AtlasDevRunControl

Double tap a direction to run. The second tap inside the window raises the walk speed cap from 1.5 px per frame to ```speed``` eighths and adds ```accel``` each running frame; letting go, turning on the ground, a hit or a ladder drop back to walking. A running jump keeps its speed in the air. One RAM byte at ```$04f6``` holds the state.

| | |
| --- | --- |
| space | 164 to 172 bytes of bank 15 (207 with `kind`); with `sram=true`, the same in SRAM |
| ram | $04F6 |
| roms | US, US rev A, EU, JP |
| switch | AtlasDevArmRole with `kind` |
| order | with `kind`, after FrameScheduler |
| refused with | CombatFeel |

With ```tap=hold``` there is no double tap: any held direction runs from its first frame, a turn keeps running, and only letting go ends it. A hit still takes over, as in the vanilla game, until the direction is released.

| parameter | default | meaning |
| --- | --- | --- |
| `speed` | `20` | run cap in eighths of a pixel per frame, 13 to 64 (20 is 2.5 px per frame; the walk cap is 12; 64 is the 8 px per frame the game's own knockback already moves) |
| `accel` | `16` | extra speed per running frame in 1/256 px, 0 to 255; 0 keeps the vanilla ramp only |
| `window` | `12` | frames after a release in which a second tap starts the run, 1 to 63 |
| `mode` | `ramp` | `ramp` starts the run from the vanilla 0.75 px per frame and ramps; `instant` starts at ```speed``` |
| `tap` | `double` | `double` runs on the second tap inside `window`; `hold` runs on any held direction, no tap, and `window` is unused |
| `walk_cycle` | `1` | walk animation steps per running frame, 1 to 4; 1 keeps the vanilla cadence |
| `kind` | `0` | `0` always on; `1` to `255` makes the hack script controllable: every stub runs the vanilla bytes unless an AtlasDevFrameScheduler slot holds this kind, so `AtlasDevArmRole kind, 1` and `AtlasDevArmRole kind, 0` switch it at runtime. Requires AtlasDevFrameScheduler earlier in the list. Kind `$87` is the registered number for this hack |
| `boot` | `true` | with `kind`, seed a scheduler boot slot so the hack is on from power on; `false` leaves arming to a script |
| `sram` | `false` | Add SRAM backing |

```text
AtlasDevRunControl
AtlasDevRunControl speed=24 mode=instant walk_cycle=2
AtlasDevFrameScheduler
AtlasDevRunControl kind=135
```

### AtlasDevSmartMattock

Digs a rock with a mattock the hero is carrying, without making the player
select it first, and without disturbing whatever item is selected. One
mattock is still spent per rock, and the dig is the vanilla dig: the same
message, sound and crumble.

| | |
| --- | --- |
| space | 144 bytes of bank 15 for `mode=press`, 167 for `push`, 181 for `both` (195 with `flag`); with `sram=true`, the same in SRAM |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | any |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `mode` | `both` | `press`, `push` or `both`; `vanilla` installs nothing |
| `push` | `48` | frames the hero walks into the rock before it gives, 1 to 255; only with `push` or `both` |
| `flag` | none | extended flag 0 to 247: the hack is on only while the flag is set |
| `sram` | `false` | Add SRAM backing |

`mode=press` digs on Down and B facing the rock. `mode=push` digs after the
hero has walked into the rock for `push` frames, and lets go of it the moment
he releases the direction, leaves the ground or turns. `mode=both`, the
default, does either. `mode=vanilla` installs nothing.

48 frames is about eight tenths of a second; the Mascon fountain takes 96
with the same counter.

When the selected item is the mattock it is spent as it always was. When it
is not, one mattock is taken from the item list, the list closes up around
the gap, and the selected item is left alone.

A rock is the area's rock id from the table the vanilla dig already reads, so
rocks placed by the mattock animation option work as they are. A zero id is
refused, which vanilla does not do: outside Trunk the stock game lets a
selected mattock dig an empty tile and spends it. While this hack is on that
cannot happen; with `mode=vanilla` or a clear `flag` the stock behavior is
kept.

`flag=n` gates the hack on extended flag `n` at runtime, so a script can
grant the ability with `SetFlag` and take it away with `ClearFlag`. A clear
flag is indistinguishable from stock.

`sram=true` runs the body from the SRAM code area instead, and bank 15 keeps
only the three retargeted instructions.

Three vanilla instructions in bank 15 are retargeted, at the Down and B
check, at the push check every non fountain frame reaches, and at the spend
inside the dig.

```
AtlasDevSmartMattock
AtlasDevSmartMattock mode=push push=30
AtlasDevSmartMattock flag=12
```

### AtlasDevSirGawaineControl

Makes Sir Gawaine announce his sword attack. In the stock game a sword dwarf
strikes without warning: its thrust pose uses a hitbox that covers almost
its whole row, so the hero is hurt well past the tip of the sword. With this
hack, inside its reach the dwarf holds its guard, steps back,
lunges with the sword out, then recovers. Only the thrust hurts, and only
within `sword` pixels, so stepping back when it steps back makes the lunge
miss, and the recovery is the moment to strike. Hitting it restarts its wind
up. While the hero is jumping it may still rush in, but a rush never hurts.

| | |
| --- | --- |
| space | 360 bytes of bank 14, shared with WolfmanControl when both are listed; with `sram=true`, 360 bytes of SRAM |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | any |
| refused with | none |

`AtlasDevWolfmanControl` takes the same parameters for Wolfman. Either name
alone changes one monster and leaves the other with the vanilla timing and
reach. The two names can be listed in any order, each with its own flag.

| parameter | default | meaning |
| --- | --- | --- |
| `windup` | `24` | frames of guard before the thrust, the tell included, 1 to 255 |
| `tell` | `12` | the last frames of the wind up, stepping back, 0 to `windup` (at most `windup` by default) |
| `back` | `1` | backstep speed in pixels per frame, 0 to 3; 0 stands still |
| `swing` | `12` | frames of thrust, 1 to 255 |
| `lunge` | `2` | pixels per frame toward the hero during the thrust, 0 to 3; 0 stands still |
| `sword` | `16` | the thrust hurts only this many pixels past the dwarf's body, 0 to 255; 0 keeps the vanilla row wide hitbox |
| `recover` | `24` | frames of guard after the thrust, 0 to 255 |
| `reach` | `24` | distance in pixels at which the dwarf stops and fights, 1 to 255 |
| `approach` | `1` | walking speed in pixels per frame, 0 to 3 |
| `chase` | `2` | rush speed while the hero is jumping, 0 to 3; 0 never rushes |
| `bodyhurt` | `0` | 1 makes contact hurt in every pose, as in vanilla |
| `flag` | none | extended flag `n`, 0 to 247: the hack is on only while the flag is set |
| `mode` | | `vanilla` installs nothing |
| `sram` | `false` | Add SRAM backing |

`windup`, `swing` and `recover` add up to at most 255 frames. The defaults
make a one second cycle.

`flag=n` lets a script grant or remove the behavior with `SetFlag` and
`ClearFlag`. A clear flag, like `mode=vanilla`, is the stock behavior.

Two vanilla instructions in bank 14 are retargeted: the distance call in the
behavior both dwarves share, and the start of the touch handler. The code and
one 14 byte row per monster take 360 bytes of bank 14 free space; the code is
installed once, whichever name comes first. With `sram=true` on the first
name, the code and both rows go to the SRAM code area instead and bank 14
keeps only the two retargeted instructions; the second name follows the first
name's placement. No RAM is claimed: the attack
timer is a per sprite behavior byte these two monsters never use.

```
AtlasDevSirGawaineControl
AtlasDevSirGawaineControl windup=40 tell=20 sword=12
AtlasDevSirGawaineControl flag=12
```

### AtlasDevWolfmanControl

The same as [AtlasDevSirGawaineControl](#atlasdevsirgawainecontrol), for
Wolfman: the same parameters, defaults and behavior. List both names to
change both dwarves.

| | |
| --- | --- |
| space | 360 bytes of bank 14, shared with SirGawaineControl when both are listed; with `sram=true`, 360 bytes of SRAM |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | any |
| refused with | none |

```
AtlasDevWolfmanControl
AtlasDevSirGawaineControl
AtlasDevWolfmanControl lunge=3 recover=12 flag=13
```

<hr>

### AtlasDevScreenTransition

Walking off the left or right side of a screen makes the stock game slide
the next screen in, which takes about a second with everything frozen.
Going up or down it blanks the screen and redraws it at once instead, which
takes about a quarter of a second. This hack picks one of the two for each
direction, so a horizontal screen change can blank as well.

| | |
| --- | --- |
| space | 26 bytes of bank 15, 7 more when `left` blinks and 7 more with `flag` |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | after VerticalScroll; before FastBlink |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `left` | `scroll` | `scroll` slides the next screen in, `blink` blanks and redraws it |
| `right` | `scroll` | the same, walking off the right side |
| `up` | `blink` | the same, going up |
| `down` | `blink` | the same, going down |
| `h` | | sets `left` and `right` together |
| `v` | | sets `up` and `down` together |
| `flag` | none | extended flag `n`, 0 to 247: the hack is on only while the flag is set |
| `mode` | | `vanilla` installs nothing |

A direction given by name wins over `h` or `v`, so `h=blink right=scroll`
blanks only to the left. A left blink puts the hero at the edge of the new
screen, as the slide does. `up=scroll` and `down=scroll` need
AtlasDevVerticalScroll, which supplies the vertical slide, listed before
this hack; without it they are refused. Every parameter is checked, even
with `mode=vanilla`.

`flag=n` lets a script grant or remove the behavior with `SetFlag` and
`ClearFlag`. A clear flag, like `mode=vanilla`, is the stock choice.

Uses 26 bytes of bank 15 free space, 7 more when `left` blinks and 7 more
with a flag, and rewrites the six bytes at $DB8B that choose between the
two, which become a call to the new code. When every direction keeps its
stock choice nothing is installed.

```
AtlasDevScreenTransition h=blink
AtlasDevScreenTransition h=blink flag=16
AtlasDevScreenTransition left=blink
```

<hr>

### AtlasDevFastBlink

A screen change that blanks and redraws the screen takes about a quarter
of a second in the stock game: going up or down, or wherever
AtlasDevScreenTransition picks `blink`. About half of it is waiting, a
frame at a time, for the enemy graphics to reach the video chip and for
the display to go dark. This hack turns the display off first and runs
the same steps back to back, so a change takes about half as long. The
screen that comes up is the same.

| | |
| --- | --- |
| space | 72 bytes of bank 15 (109 with `flag`); with `sram=true`, 72 bytes of SRAM |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | after ScreenTransition |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `flag` | none | extended flag `n`, 0 to 247: the hack is on only while the flag is set |
| `mode` | | `vanilla` installs nothing |
| `sram` | `false` | Add SRAM backing |

`flag=n` lets a script grant or remove the behavior with `SetFlag` and
`ClearFlag`. A clear flag, like `mode=vanilla`, is the stock change.

Uses 72 bytes of bank 15 free space, or 109 with a flag, and rewrites 43
bytes of stock code in place: the blank path at $DB91 and the two waits
of the video queue at $CFCA and $CFF4, which become jumps to the new
code. With the frame handlers on the two waits behave as before.

With `sram=true` the code runs from the SRAM code area, and bank 15
keeps no bytes of its own; the code takes 72 bytes of the SRAM code
area, or 109 with a flag. There is no `bank`: the video queue waits are
reached from text, HUD, password and graphics code in banks 12 and 15
with any bank mapped, so the code can only be in bank 15 or in SRAM.

```
AtlasDevFastBlink
AtlasDevScreenTransition h=blink flag=16
AtlasDevFastBlink flag=24
AtlasDevFastBlink sram=true
```

<hr>

### AtlasDevLandingTuck

A short pose when the hero comes down from a jump. Vanilla snaps him
upright on the first grounded frame; this holds a crouched frame for a
few frames and then lets go. It is only how he is drawn. Nothing about
movement, physics, damage or collision changes, and pressing jump or
attack drops the pose on the same frame.

| | |
| --- | --- |
| space | 315 bytes of bank 15 (322 with `flag`); with `sram=true`, 315 bytes of SRAM |
| ram | $04FE |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | any |
| refused with | VerticalScroll |

The pose is not new art. Every gear group's jump frame is already a
16x32 record, so the hack crops each one to its top 24 pixels and draws
it eight pixels lower. That is a hero with his knees up, built from
tiles the project already exports, so edited graphics follow
automatically and no CHR, no XML frame and no tile budget is touched.
Gear groups whose jump frames crop to the same bytes share one record.

| parameter | default | meaning |
| --- | --- | --- |
| `profile` | `medium` | `off`, `light`, `medium` or `heavy`: the pose is held 0, 3, 4 or 6 frames |
| `flag` | | extended flag 0 to 247 that switches the pose on at runtime |
| `mode` | | `vanilla` installs nothing |
| `sram` | `false` | Add SRAM backing |

`profile=off` installs nothing at all, so a hack listed that way leaves
the ROM byte identical. `flag=n` lets a script turn the pose on and off
with `SetFlag` and `ClearFlag`; while the flag is clear the hero lands
the way he always did.

Uses 315 bytes of bank 15 free space with vanilla art, 322 with a
flag. Roughly a third of that is the cropped records themselves, so a
project whose eight gear groups share more art uses less. It hooks
seven places: the per frame tick at $E0D3, the pose
picker at $EC43, the weapon and shield drawers at $B875 and $B9D1 in
bank 14, and the three places that end a life or a screen, $D127, $E0AA
and $D8F4. One RAM byte at $04FE holds the state: bit 7 says the hero
was in the air last frame, bit 6 says the pose is up, and the low three
bits count it down. $04FE and $04FF are the last two bytes of the free
tail and the only pair nothing else has taken. It reads the player frame directory the
project exported, so it must run after the sprite graphics are written,
which it does.

With `sram=true` the code, the table and the records run from the SRAM
code area, and bank 15 keeps no bytes of its own. There is no `bank`:
the drawer reads the records while bank 14 is still mapped, so they can
only be in bank 15 or in SRAM.

```
AtlasDevLandingTuck
AtlasDevLandingTuck profile=light
AtlasDevLandingTuck profile=heavy flag=24
AtlasDevLandingTuck sram=true
```

<hr>

### AtlasDevSpriteSpeed

Reduces the CPU time spent building sprites. It keeps every monster update,
collision check and draw request, including clipping, background priority,
sprite ordering and the HUD's sprite-zero split. It does not change the monster
limit or remove the NES eight-sprites-per-scanline limit.

| | |
| --- | --- |
| space | 204 bytes of bank 15; with `sram=true`, 204 bytes of SRAM |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | none |
| order | any |
| refused with | none |

```text
AtlasDevSpriteSpeed
```

| parameter | default | meaning |
| --- | --- | --- |
| `mode` | `both` | `clear` speeds up sprite-buffer clearing; `draw` speeds up visible tile emission; `both` enables both |
| `sram` | `false` | Add SRAM backing |

Clear mode uses 204 bytes from the normal bank 15 allocation cursor and replaces
three bytes at `$cb84`. Draw mode uses no extra code allocation: it replaces two
65-byte spans at `$f120` and `$f1d4`. Neither mode needs extra RAM or frame-scheduler
vectors. The allocator's capacity checks apply, and altered hook/continuation
instructions or an occupied helper range stop installation without changing the
ROM. Rebuild from your clean project source; installing a mode twice is rejected.

With `sram=true` the clear helper runs from the SRAM code area and takes nothing
from bank 15. Draw mode has nothing to move.

Other hacks still need room in the same bank. Default Ladder Crown uses 605
bytes, so adding the 204-byte clear helper exceeds a 786-byte allocation window.
Use `mode=draw` with default Crown, `AtlasDevLadderCrown mode=floor` with
`mode=both` when enough space remains, or `sram=true` on either hack. A hack
that changes the checked sprite instructions cannot be combined with the
affected mode.

The supported layout is 256 KiB PRG, CHR RAM and no trainer.
ROMs expanded to 512 KiB by the editor work too.
Mirroring, battery support and header padding are not compatibility tests.
Instruction checks determine whether the sprite code is compatible; tested in
play on US revision 0 only.

This is an experimental performance option. With six small monsters on screen,
slow frames fell from 73 to 1 over 1,800 frames. Eight small monsters or six
larger ones still slow the game down. Savings depend on the scene and the other
enabled hacks; this does not guarantee full speed in every crowded room.

<hr>

### AtlasExpRoomPages

`AtlasExpRoomPages pages=2` keeps two decoded rooms so going back can skip decompression.
Each page uses 256 bytes at the top of cartridge RAM, plus 16 bytes shared by all pages. Reset clears the cache.

| Parameter | Default | Meaning |
| --- | --- | --- |
| `pages` | `4` | Keep 1 to 4 rooms. Use a clean source ROM with 8 KiB of writable cartridge RAM. |
| `sram` | `false` | With the SRAM hack, run the code from SRAM too. |

### AtlasDevPpuDrainUnroll

Speeds up full-tile transfers from the graphics queue to the PPU. Short records
and records crossing the queue boundary use the original byte loop. This helps
graphics uploads; it does not reduce monster AI or remove sprite flicker.

| | |
| --- | --- |
| space | 175 bytes of bank 15; with `sram=true`, 131 to 261 bytes of SRAM |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | none |
| order | after StatusWard |
| refused with | none |

```text
AtlasDevPpuDrainUnroll
```

| parameter | default | meaning |
| --- | --- | --- |
| `budget` | `48` | Payload threshold per drain, 1..64; `64` lets a fourth 16-byte tile through instead of three |
| `sram` | `false` | Add SRAM backing |

The six-record limit stays unchanged. This is a post-record threshold, not a
hard byte ceiling: the last record can exceed it. Default 48 keeps the original
threshold. Higher values spend more vblank time and need testing with the other
graphics features in your project. Values above 64 are not supported.

The helper uses 131 bytes plus 0..255 bytes of page-alignment padding in bank 15.
It uses no extra RAM or scheduler vectors and can share the normal allocator
with Sprite Speed and the frame scheduler, provided space remains. Occupied
allocation space or changed queue instructions reject the build transactionally.
List this before unaligned helpers to reduce padding when practical.

With `sram=true` the helper runs from the SRAM code area and takes nothing from
bank 15. It still sits on one page: it is padded up to the next page only when
it would otherwise cross one.

The supported layout is 256 KiB PRG, CHR RAM and no trainer.
ROMs expanded to 512 KiB by the editor work too.
Mirroring, battery bits and header padding may vary. Instruction checks determine
source compatibility; runtime coverage is currently US revision 0 only.

For a non-wrapping 16-byte record the copier saves 76 CPU cycles. Short records
cost 11 extra cycles and wrapping records can cost 15 extra cycles. This is an
experimental workload-dependent optimization, not a guarantee of faster frames.

<hr>

### AtlasDevQueueLess

Avoids uploading the same entity graphics several times while loading a room.
When a higher, already-loaded slot has the same entity ID, the next slot reuses
its CHR tile base. The entities still update and draw independently. ID `$30`
keeps its normal upload because it also loads a companion graphics set.

| | |
| --- | --- |
| space | 32 bytes of bank 15; with `sram=true`, the same in SRAM |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | none |
| order | any |
| refused with | none |

```text
AtlasDevQueueLess
```

| parameter | default | meaning |
| --- | --- | --- |
| `dedup` | `1` | Reuse duplicate room-entry sprite uploads; `0` installs nothing |
| `sram` | `false` | Add SRAM backing |

Replaces the three-byte upload call at `$c2a6`. No extra RAM, scheduler vectors
or NMI work are needed. Hook, uploader and allocation checks reject altered
or occupied inputs without changing the ROM. Rebuild from a clean project
source; installing this hook twice is rejected.

This version only reduces duplicate room-entry uploads. It does not change
text-canvas clearing, cache graphics between rooms, speed up AI or remove
sprite flicker. Rooms with unique entity IDs do not benefit. Shared CHR tiles
must not be edited independently by per-instance custom graphics code.

The supported layout is 256 KiB PRG, CHR RAM and no trainer.
ROMs expanded to 512 KiB by the editor work too.
Mirroring, battery bits and header padding may vary. Instruction checks determine
compatibility; tested in play on US revision 0 only.

<hr>

### AtlasDevPreventTextbox

> idea by songbirder

Lets an interaction script run with no textbox. A script whose textbox value is `$7f` draws no window when it starts and erases none when it ends; everything else in the script runs as before. Useful for cutscenes and for scripts that only move entities, change tiles or play music, for example on an invisible trigger entity.

| | |
| --- | --- |
| space | 22 bytes of bank 15; with `sram=true`, 22 bytes of SRAM |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | none |
| order | any |
| refused with | none |

```text
AtlasDevPreventTextbox
```

```text
.textbox $7f
```

| parameter | default | meaning |
| --- | --- | --- |
| `textbox` | `$7f` | The textbox value that prevents the window, 1 to 127 |
| `sram` | `false` | Add SRAM backing |

The value must be 1 to 127: 0 is the plain box and 128 and up are the portraits. No stock script uses any value in that range, so the default changes nothing in an unmodified game.

Messages in such a script still run and still wait for a button, but they cannot be seen, so leave them out or open a window yourself. Item grants, the sell menu and the shops open their own window and still do.

Uses 22 bytes from the normal bank 15 allocation cursor, or from the SRAM code area with `sram=true`, and replaces the textbox open call at `$8267` and the textbox close jump at `$82c2`. An altered site or occupied space rejects the build without changing the ROM, and installing it twice is rejected.

<hr>

### AtlasDevMaskmanControl

Makes Maskman's spear hurt where it is drawn. In the stock game, while he
strides with his spear forward, his hitbox shrinks to a thin spot to his
right: his body does not hurt, the spear only hurts at one exact distance,
and when he faces left it does not hurt at all. With this hack, during that
stride his body hurts and so does his spear, `spear` pixels past his body on
the side he faces, never behind him. The default is the length of the spear
as drawn. The rest of his moves are unchanged.

| | |
| --- | --- |
| space | 34 bytes of bank 14 (52 with `flag`) |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | any |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `spear` | `16` | how far the spear reaches past his body, 0 to 64 pixels; 0 is his body only |
| `flag` | none | extended flag `n`, 0 to 247: the hack is on only while the flag is set |
| `mode` | | `vanilla` installs nothing |

`flag=n` lets a script grant or remove the behavior with `SetFlag` and
`ClearFlag`. A clear flag, like `mode=vanilla`, is the stock behavior.

One vanilla instruction sequence in bank 14 is retargeted, inside the
routine that picks each sprite's hitbox, and 34 bytes of bank 14 free space
are used (52 with a flag).

```
AtlasDevMaskmanControl
AtlasDevMaskmanControl spear=24
AtlasDevMaskmanControl flag=14
```

### AtlasDevHornetControl

Tunes how the Hornet flies. In the stock game it crosses the screen at 2
pixels per frame, faster than you walk, and bobs up and down in a wave that
repeats every 64 frames, turning at walls and blocks. With this hack you set
its sideways speed, how hard it bobs and how quickly the wave repeats. The
defaults are the stock numbers, so the hack changes nothing until you set a
value. Walls and blocks still turn it the stock way.

| | |
| --- | --- |
| space | none for most settings, up to 7 bytes of bank 14; with `flag`, up to 64 bytes of bank 14 |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | any |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `speed` | `16` | sideways speed in eighths of a pixel per frame, 0 to 64 (16 is the stock 2 pixels; you walk at up to 12) |
| `bob` | `16` | the peak up and down speed in eighths of a pixel per frame, 0 to 64, in the stock wave shape; 0 flies flat |
| `period` | `8` | frames per step of the eight step wave: 1, 2, 4, 8, 16 or 32 (8 is the stock 64 frame wave) |
| `flag` | none | extended flag `n`, 0 to 247: the hack is on only while the flag is set |
| `mode` | | `vanilla` installs nothing |

`flag=n` lets a script grant or remove the behavior with `SetFlag` and
`ClearFlag`. A clear flag, like `mode=vanilla`, is the stock behavior.

Without a flag, and with a period of 8 or less, the new numbers are written
straight into the stock routine in bank 14: its two speed loads, its timer
shifts and its two speed tables. No free space is used. A period of 16 is the
one shift that does not fit, and takes seven bytes of bank 14 free space. A
flag with a value changed retargets one instruction to a hook there, which
covers only the values that differ: 26 bytes for the speed alone, up to 64. At the default values nothing is written.

```
AtlasDevHornetControl speed=8
AtlasDevHornetControl speed=24 bob=32 period=4
AtlasDevHornetControl bob=0 flag=15
```

### AtlasDevYuinaruControl

Tunes how Yuinaru swoops. In the stock game its speed rises and falls in a
steady wave on each axis: sideways it builds up to about 4 pixels per frame
and back down over 256 frames, faster than you walk, and up and down it
reaches about 2 pixels per frame over 128 frames. It flies through walls and
turns at the screen edges. With this hack you set the peak speed and the
length of the swoop on each axis. The defaults are the stock numbers, so the
hack changes nothing until you set a value.

| | |
| --- | --- |
| space | none for most settings, up to 18 bytes of bank 14; with `flag`, up to 70 bytes of bank 14 |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | any |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `xspeed` | `32` | peak sideways speed in eighths of a pixel per frame: 4, 8, 16, 32 or 64 (32 is the stock 4 pixels) |
| `xloop` | `256` | frames per sideways swoop: 8, 16, 32, 64, 128 or 256 |
| `yspeed` | `16` | peak up and down speed in eighths of a pixel per frame: 4, 8, 16, 32 or 64 (16 is the stock 2 pixels) |
| `yloop` | `128` | frames per up and down swoop: 8, 16, 32, 64, 128 or 256 |
| `flag` | none | extended flag `n`, 0 to 247: the hack is on only while the flag is set |
| `mode` | | `vanilla` installs nothing |

The speeds and swoops come in powers of two because the hack reuses the
game's own wave routine. On short swoops the top speed is reached a little
under the peak (three quarters of it at 8 frames, almost all of it at 256).

`flag=n` lets a script grant or remove the behavior with `SetFlag` and
`ClearFlag`. A clear flag, like `mode=vanilla`, is the stock behavior.

Without a flag the new numbers are written straight into the stock movement
in bank 14, and no free space is used. A half-pixel peak on a 256-frame loop
(`xspeed=4 xloop=256`, or the same on y) cannot use the stock scaler, and
takes a nine byte routine in bank 14 free space, 18 for both axes. A flag
with a value changed retargets the load of the axis that differs to a hook
there, which covers only that axis: 26 bytes for a loop alone, up to 70. At the
default values nothing is written.

```
AtlasDevYuinaruControl xspeed=16
AtlasDevYuinaruControl xspeed=16 xloop=64 yspeed=32 yloop=32
AtlasDevYuinaruControl yspeed=4 flag=16
```

### AtlasDevBihorudaControl

Tunes how Bihoruda swoops. In the stock game its speed rises and falls in a
steady wave on both axes: it builds up to about 2 pixels per frame and back
down over 128 frames, sideways and up and down, and walls turn it around.
With this hack you set the peak speed and the length of the swoop on each
axis. The defaults are the stock numbers, so the hack changes nothing until
you set a value.

| | |
| --- | --- |
| space | none for most settings, up to 18 bytes of bank 14; with `flag`, up to 70 bytes of bank 14 |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | any |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `xspeed` | `16` | peak sideways speed in eighths of a pixel per frame: 4, 8, 16, 32 or 64 (16 is the stock 2 pixels) |
| `xloop` | `128` | frames per sideways swoop: 8, 16, 32, 64, 128 or 256 |
| `yspeed` | `16` | peak up and down speed in eighths of a pixel per frame: 4, 8, 16, 32 or 64 (16 is the stock 2 pixels) |
| `yloop` | `128` | frames per up and down swoop: 8, 16, 32, 64, 128 or 256 |
| `flag` | none | extended flag `n`, 0 to 247: the hack is on only while the flag is set |
| `mode` | | `vanilla` installs nothing |

The speeds and swoops come in powers of two because the hack reuses the
game's own wave routine. On short swoops the top speed is reached a little
under the peak (three quarters of it at 8 frames, almost all of it at 256).

`flag=n` lets a script grant or remove the behavior with `SetFlag` and
`ClearFlag`. A clear flag, like `mode=vanilla`, is the stock behavior.

Without a flag the new numbers are written straight into the stock movement
in bank 14, and no free space is used. A half-pixel peak on a 256-frame loop
(`xspeed=4 xloop=256`, or the same on y) cannot use the stock scaler, and
takes a nine byte routine in bank 14 free space, 18 for both axes. A flag
with a value changed retargets the load of the axis that differs to a hook
there, which covers only that axis: 26 bytes for a loop alone, up to 70. At the
default values nothing is written.

```
AtlasDevBihorudaControl xspeed=32
AtlasDevBihorudaControl xspeed=32 xloop=64 yspeed=8 yloop=32
AtlasDevBihorudaControl yloop=32 flag=16
```

### AtlasDevYareekaControl

Tunes Yareeka's dash. In the stock game Yareeka speeds up, dashes sideways
at about 2 pixels per frame for 64 frames, then slows down, over and over,
and walls turn it around. With this hack you set how fast the dash is and
how long it lasts. The defaults are the stock numbers, so the hack changes
nothing until you set a value. The speed-up and slow-down stay as they are,
because another routine uses the same code.

| | |
| --- | --- |
| space | no free space, stock instructions rewritten in bank 14; with `flag`, up to 37 bytes of bank 14 |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | any |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `dash` | `16` | dash speed in eighths of a pixel per frame, 1 to 64 (16 is the stock 2 pixels) |
| `dashlen` | `64` | frames the dash lasts, 1 to 255 |
| `flag` | none | extended flag `n`, 0 to 247: the hack is on only while the flag is set |
| `mode` | | `vanilla` installs nothing |

`flag=n` lets a script grant or remove the behavior with `SetFlag` and
`ClearFlag`. A clear flag, like `mode=vanilla`, is the stock behavior.

Without a flag the dash length and the dash speed are written straight into
the stock instructions in bank 14, and no free space is used. With a flag
and a value changed, only the instruction whose value differs is retargeted,
to 15 to 37 bytes of bank 14 free space. At the default values nothing is written.

```
AtlasDevYareekaControl dash=32
AtlasDevYareekaControl dash=32 dashlen=96
AtlasDevYareekaControl dashlen=128 flag=16
```

<hr>

### AtlasDevRipasheikuControl

Tunes Ripasheiku's rhythm. In the stock game Ripasheiku rises while it
drifts sideways about 1 pixel per frame, slams down, then sits for 256
frames and fires a shot every 64 frames before it rises again. With this
hack you set how fast it drifts, how long it sits and how often it fires.
The defaults are the stock numbers, so the hack changes nothing until you
set a value. The climb and the slam stay as they are.

| | |
| --- | --- |
| space | none for most settings, up to 10 bytes of bank 15; with `flag`, up to 65 bytes of bank 15 |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | any |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `drift` | `8` | sideways speed while rising and slamming, in eighths of a pixel per frame, 1 to 64 (8 is the stock 1 pixel) |
| `sit` | `256` | frames it sits before rising again, 1 to 256 |
| `fire` | `64` | frames between shots while it sits: 16, 32, 64 or 128 |
| `flag` | none | extended flag `n`, 0 to 247: the hack is on only while the flag is set |
| `mode` | | `vanilla` installs nothing |

The shots follow the game's frame counter, so a short `sit` can mean fewer
shots per landing.

`flag=n` lets a script grant or remove the behavior with `SetFlag` and
`ClearFlag`. A clear flag, like `mode=vanilla`, is the stock behavior.

Without a flag the shot timing and the drift speed are written straight into
the stock instructions in bank 14, and no free space is used; a changed sit
length retargets the instruction where it is set, to 10 bytes of bank 15
free space. With a flag, only the instructions whose values you change are
retargeted, to at most 65 bytes of bank 15 free space. At the default values
nothing is written.

```
AtlasDevRipasheikuControl drift=16
AtlasDevRipasheikuControl sit=96 fire=32
AtlasDevRipasheikuControl fire=128 flag=16
```

<hr>

### AtlasDevNagaControl

Tunes how Naga chases your height. In the stock game Naga faces you and bobs
up and down, and whenever you are 16 pixels or more above or below it, it
also creeps toward your height at 0.75 pixels per frame. With this hack you
set how fast it creeps and how big a height gap it ignores. The defaults are
the stock numbers, so the hack changes nothing until you set a value. The
bob stays as it is.

| | |
| --- | --- |
| space | no free space, stock instructions rewritten in bank 14; with `flag`, up to 44 bytes of bank 15 |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | any |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `chase` | `6` | creep speed in eighths of a pixel per frame, 1 to 64 (6 is the stock 0.75 pixels) |
| `zone` | `16` | height gap in pixels it ignores, 0 to 255; 0 means it always creeps |
| `flag` | none | extended flag `n`, 0 to 247: the hack is on only while the flag is set |
| `mode` | | `vanilla` installs nothing |

`flag=n` lets a script grant or remove the behavior with `SetFlag` and
`ClearFlag`. A clear flag, like `mode=vanilla`, is the stock behavior.

Without a flag the new height gap and creep speed are written straight into
the stock instructions in bank 14, and no free space is used. With a flag,
only the instructions whose values you change are retargeted, to at most 44
bytes of bank 15 free space. At the default values nothing is written.

```
AtlasDevNagaControl chase=16
AtlasDevNagaControl chase=12 zone=0
AtlasDevNagaControl zone=48 flag=16
```

<hr>

### AtlasDevPakukameControl

Tunes how Pakukame spawns Liliths. In the stock game Pakukame sits still,
waits 64 frames, winds up in steps of 8 frames and spawns a Lilith, with at
most 3 alive at once, over and over. With this hack you set how long it
waits, how many Liliths may be alive and how long each windup step takes.
The defaults are the stock numbers, so the hack changes nothing until you
set a value.

| | |
| --- | --- |
| space | no free space, stock instructions rewritten in bank 14; with `flag`, up to 63 bytes of bank 15 |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | any |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `delay` | `64` | frames it waits before each windup, 1 to 255 |
| `cap` | `3` | Liliths alive at once, 1 to 8; at the cap it waits |
| `windup` | `8` | frames per windup step: 2, 4, 8 or 16 |
| `flag` | none | extended flag `n`, 0 to 247: the hack is on only while the flag is set |
| `mode` | | `vanilla` installs nothing |

The spawn comes on the second windup step.

`flag=n` lets a script grant or remove the behavior with `SetFlag` and
`ClearFlag`. A clear flag, like `mode=vanilla`, is the stock behavior.

Without a flag the new wait, windup step and Lilith count are written
straight into the stock instructions in bank 14, and no free space is used.
With a flag, only the instructions whose values you change are retargeted,
to at most 63 bytes of bank 15 free space. At the default values nothing is
written.

```
AtlasDevPakukameControl delay=32
AtlasDevPakukameControl cap=1
AtlasDevPakukameControl delay=128 cap=5 windup=16 flag=16
```

<hr>

### AtlasDevSugataControl

Tunes Sugata's curse. In the stock game Sugata walks, and once a cycle it
turns the screen gray for a moment and then takes 10 HP from you wherever
you stand, with the usual knockback. With this hack you set how much HP the
curse takes and how many frames the screen stays gray before it lands. The
defaults are the stock numbers, so the hack changes nothing until you set a
value. Its walk stays as it is.

| | |
| --- | --- |
| space | no free space, stock instructions rewritten in bank 14; with `flag`, up to 38 bytes of bank 15 |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | any |
| refused with | OintmentFix |

| parameter | default | meaning |
| --- | --- | --- |
| `damage` | `10` | HP the curse takes, 0 to 255 |
| `flash` | `2` | frames the screen stays gray before the curse lands, 1 to 255 |
| `flag` | none | extended flag `n`, 0 to 247: the hack is on only while the flag is set |
| `mode` | | `vanilla` installs nothing |

`damage=0` still flashes the screen and knocks you back; only the HP loss is
gone.

`flag=n` lets a script grant or remove the behavior with `SetFlag` and
`ClearFlag`. A clear flag, like `mode=vanilla`, is the stock behavior.

Without a flag the new wait and damage of the curse are written straight
into the stock instructions in bank 14, and no free space is used. With a
flag, only the instructions whose values you change are retargeted, to at
most 38 bytes of bank 15 free space. At the default values nothing is
written.

```
AtlasDevSugataControl damage=4
AtlasDevSugataControl damage=0 flash=30
AtlasDevSugataControl flash=60 flag=16
```

<hr>

### AtlasDevGiantBeesControl

Tunes the Giant Bees. In the stock game a Giant Bee climbs to the top of the
screen, dives at you, hovers for a while and then climbs again. With this
hack you set how fast it climbs, how fast it moves sideways while it dives
and how long it hovers. The defaults are the stock numbers, so the hack
changes nothing until you set a value. The dive's fall, the bob while it
hovers and its hitbox stay as they are.

| | |
| --- | --- |
| space | no free space, stock instructions rewritten in bank 14; with `flag`, up to 59 bytes of bank 15 |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | any |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `rise` | `4` | pixels per frame it climbs, 1 to 8 |
| `dive` | `1` | pixels per frame it moves sideways while diving, 1 to 4 |
| `hover` | `128` | frames it hovers before climbing again: 32, 64, 128 or 256 |
| `flag` | none | extended flag `n`, 0 to 247: the hack is on only while the flag is set |
| `mode` | | `vanilla` installs nothing |

`flag=n` lets a script grant or remove the behavior with `SetFlag` and
`ClearFlag`. A clear flag, like `mode=vanilla`, is the stock behavior.

Without a flag the new climb speed, dive speed and hover length are written
straight into the stock instructions in bank 14, and no free space is used.
With a flag, only the instructions whose values you change are retargeted,
to at most 59 bytes of bank 15 free space. At the default values nothing is
written.

```
AtlasDevGiantBeesControl rise=8
AtlasDevGiantBeesControl dive=3 hover=64
AtlasDevGiantBeesControl hover=256 flag=16
```

<hr>

### AtlasDevZorugeriruControl

Tunes Zorugeriru. In the stock game Zorugeriru sits in place, rests a
moment, winds up, and drops a rock above your head, with at most four rocks
out at once. With this hack you set how long it rests and winds up between
drops, how many rocks may be out, and how fast the rocks speed up as they
fall. You can also give it a box that covers its whole body: the stock box
covers only the left half of what is drawn, so the right half can neither
touch you nor be hit. The defaults are the stock numbers, so the hack
changes nothing until you set a value.

| | |
| --- | --- |
| space | no free space, stock instructions rewritten in bank 14; with `flag`, up to 80 bytes of bank 15 |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | any |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `rest` | `12` | frames it rests after a drop before it tries again, 1 to 16 |
| `windup` | `32` | frames it winds up before each drop, 1 to 255 |
| `cap` | `4` | rocks that may be out at once, 1 to 7 |
| `fall` | `2` | how fast the rocks speed up: 1 is half the stock rate, 4 is double |
| `body` | `16` | box width: 32 covers the whole drawn body |
| `flag` | none | extended flag `n`, 0 to 247: the rock settings are on only while the flag is set |
| `mode` | | `vanilla` installs nothing |

`rest` stops at 16 because Zorugeriru only checks for room for a new rock
every 16 frames; use `windup` for longer pauses.

`flag=n` lets a script grant or remove the rock settings with `SetFlag` and
`ClearFlag`. A clear flag, like `mode=vanilla`, is the stock behavior.
`body` is set when you build and does not follow the flag.

Without a flag the new windup, rest, rock count and fall speed are written
straight into the stock instructions in bank 14, and no free space is used.
With a flag, only the instructions whose values you change are retargeted,
to at most 80 bytes of bank 15 free space. `body=32` changes one byte of
Zorugeriru's box. At the default values nothing is written.

```
AtlasDevZorugeriruControl rest=4 windup=16
AtlasDevZorugeriruControl cap=2 fall=4
AtlasDevZorugeriruControl body=32 flag=16
```

<hr>

### AtlasDevNecronAidesControl

Tunes the Necron Aides. In the stock game a Necron Aide climbs up and down a
ladder; when it touches you it lets go, drops to the floor and walks. With
this hack you set how fast it climbs, how fast it walks once it drops, and
whether it keeps climbing after it hits you. The defaults are the stock
numbers, so the hack changes nothing until you set a value. The way it
turns, its fall and its hitbox stay as they are.

| | |
| --- | --- |
| space | none for most settings, up to 19 bytes of bank 15; with `flag`, up to 67 bytes of bank 15 |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | any |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `climb` | `2` | ladder speed: 1 is half the stock speed, 4 is double |
| `walk` | `1` | pixels per frame it walks after it drops, 1 to 4 |
| `cling` | `0` | 1 keeps it on its ladder after it hits you instead of letting go |
| `flag` | none | extended flag `n`, 0 to 247: the hack is on only while the flag is set |
| `mode` | | `vanilla` installs nothing |

With `cling=1` a Necron Aide can touch you again once your invincibility
wears off.

`flag=n` lets a script grant or remove the behavior with `SetFlag` and
`ClearFlag`. A clear flag, like `mode=vanilla`, is the stock behavior.

Without a flag the walk speed is written straight into the stock instruction
in bank 14, and no free space is used; a slower or faster climb retargets
the instruction where the climb speed is read, to 19 bytes of bank 15 free
space. `cling=1` retargets the one instruction in the enemy touch code that
makes a Necron Aide let go; without a flag that needs no free space. With a
flag, only the instructions whose values you change are retargeted, to at
most 51 bytes of bank 15 free space, 16 more with `cling=1`. At the default
values nothing is written.

```
AtlasDevNecronAidesControl climb=4
AtlasDevNecronAidesControl walk=3
AtlasDevNecronAidesControl cling=1 flag=16
```

<hr>

### AtlasDevIshiisuControl

Tunes Ishiisu. In the stock game Ishiisu walks toward you; when you are
close and facing it, it winds up, throws at you and recovers before it walks
again. With this hack you set how fast it walks, how close you must be
before it attacks, how long it winds up and recovers, and whether it attacks
even when you are not facing it. The defaults are the stock numbers, so the
hack changes nothing until you set a value. The throw itself and what it
throws stay as they are, since other monsters use the same throw.

| | |
| --- | --- |
| space | no free space, stock instructions rewritten in bank 14; with `flag`, up to 132 bytes of bank 15 |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | any |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `walk` | `3` | walk speed in quarter pixels per frame, 1 to 8 |
| `range` | `32` | how close you must be before it attacks, in pixels, 8 to 128 |
| `windup` | `10` | frames from the start of an attack to the throw, 1 to 64 |
| `recover` | `20` | frames from the throw until it walks again, 1 to 64 |
| `face` | `0` | 1 makes it attack even when you are not facing it |
| `flag` | none | extended flag `n`, 0 to 247: the hack is on only while the flag is set |
| `mode` | | `vanilla` installs nothing |

`flag=n` lets a script grant or remove the behavior with `SetFlag` and
`ClearFlag`. A clear flag, like `mode=vanilla`, is the stock behavior.

Without a flag the walk speed, the distance, the attack length, the throw
moment and the throw pose are written straight into the stock instructions
in bank 14, and no free space is used. `face=1` retargets the start of the
facing test; without a flag that needs no free space. With a flag, only the
instructions whose values you change are retargeted, to at most 118 bytes of
bank 15 free space, 14 more with `face=1`. At the default values nothing is
written.

```
AtlasDevIshiisuControl walk=6
AtlasDevIshiisuControl range=48 windup=6 recover=30
AtlasDevIshiisuControl face=1 flag=16
```

<hr>

### AtlasDevTamazutsuControl

Tunes Tamazutsu. In the stock game Tamazutsu stays in one place: it waits
underground, blinks a warning, pops up, stays up for a while and sinks again.
With this hack you set how long it stays underground, how long it stays up
and how long the warning blinks before it rises. The defaults are the stock
numbers, so the hack changes nothing until you set a value. The rise and the
sink keep their stock length.

| | |
| --- | --- |
| space | no free space, stock instructions rewritten in bank 14; with `flag`, up to 74 bytes of bank 15 |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | any |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `hide` | `60` | frames underground, 16 to 255 |
| `up` | `60` | frames above ground, 16 to 255 |
| `warn` | `30` | frames of warning blink before it rises, 1 to 255; at `hide` or more it blinks the whole time it is underground |
| `flag` | none | extended flag `n`, 0 to 247: the hack is on only while the flag is set |
| `mode` | | `vanilla` installs nothing |

`flag=n` lets a script grant or remove the behavior with `SetFlag` and
`ClearFlag`. A clear flag, like `mode=vanilla`, is the stock behavior.

Without a flag the new times underground, time above ground and warning
blink are written straight into the stock instructions in bank 14, and no
free space is used. With a flag, only the instructions whose values you
change are retargeted, to at most 74 bytes of bank 15 free space. At the
default values nothing is written.

```
AtlasDevTamazutsuControl hide=30
AtlasDevTamazutsuControl up=120 warn=10
AtlasDevTamazutsuControl hide=90 flag=16
```

<hr>

### AtlasDevBorabohraControl

Tunes Borabohra. In the stock game Borabohra rises out of the ground and then
glides sideways at you forever. Its speed swells from nothing to about one
pixel a frame and back, and it turns toward you on every frame. With this
hack you set its top speed, how long each swell lasts, and how often it turns
toward you, so it can glide past you and give you an opening. `body=32` makes
its box as wide as its wings, so a hit on a wing tip counts, and so does a
wing tip touching you. The defaults are the stock numbers, so the hack
changes nothing until you set a value.

| | |
| --- | --- |
| space | none for most settings, up to 33 bytes of bank 15; with `flag`, up to 66 bytes of bank 15 |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | any |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `speed` | `8` | top glide speed in eighths of a pixel per frame: 2, 4, 8, 16 or 32 |
| `loop` | `128` | frames from one standstill to the next: 32, 64, 128 or 256 |
| `turn` | `1` | how often it turns toward you, in frames: 1, 2, 4, 8, 16, 32, 64 or 128 |
| `body` | `24` | box width; 32 covers its whole drawing |
| `flag` | none | extended flag `n`, 0 to 247: the hack is on only while the flag is set |
| `mode` | | `vanilla` installs nothing |

`speed=2` needs a `loop` of 128 or less. `flag=n` lets a script grant or
remove the behavior with `SetFlag` and `ClearFlag`. A clear flag, like
`mode=vanilla`, is the stock behavior; `body` is not switched by the flag.

Without a flag the glide's wave is written straight into the stock
instructions in bank 14, and no free space is used; `speed=2` (or `speed=4
loop=256`) needs a small rewrite of the glide, 20 bytes of bank 15 free
space, and `turn` above 1 retargets the turn test to 13 bytes. With a flag,
only the instructions whose values you change are retargeted, to at most 66
bytes of bank 15 free space. `body=32` changes two bytes of its box. At the
default values nothing is written.

```
AtlasDevBorabohraControl speed=16
AtlasDevBorabohraControl loop=64 turn=32
AtlasDevBorabohraControl body=32 flag=16
```

<hr>

### AtlasDevMagmanControl

Tunes Magman. In the stock game Magman hides off screen, then appears
right in front of you at your height, stays there facing you for a while and
hides again. Its only attack is its touch. With this hack you set how long it
stays hidden, how long it stays out, and how far in front of you it appears.
The defaults are the stock numbers, so the hack changes nothing until you set
a value.

| | |
| --- | --- |
| space | no free space, stock instructions rewritten in bank 14; with `flag`, up to 88 bytes of bank 15 |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | any |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `hide` | `60` | frames hidden, 16 to 255 |
| `stay` | `120` | frames it stays out, 16 to 255 |
| `distance` | `48` | how far in front of you it appears, in pixels, 8 to 112 |
| `flag` | none | extended flag `n`, 0 to 247: the hack is on only while the flag is set |
| `mode` | | `vanilla` installs nothing |

`flag=n` lets a script grant or remove the behavior with `SetFlag` and
`ClearFlag`. A clear flag, like `mode=vanilla`, is the stock behavior.

Without a flag the new times hidden, time out and distance are written
straight into the stock instructions in bank 14, and no free space is used.
With a flag, only the instructions whose values you change are retargeted,
to at most 88 bytes of bank 15 free space. At the default values nothing is
written.

```
AtlasDevMagmanControl hide=30
AtlasDevMagmanControl stay=60 distance=80
AtlasDevMagmanControl hide=90 flag=16
```

<hr>

### AtlasDevKingGrieveControl

Tunes King Grieve. In the stock game King Grieve swoops down, hovers and
fires at you, rises to the top of the room and rests before it swoops again.
With this hack you set how often it fires while it hovers, how long it hovers
and how long it rests. `body=1` makes its box cover its body: the stock box
covers only about half of what is drawn, so many hits that look like they
land go through it. The defaults are the stock numbers, so the hack changes
nothing until you set a value.

| | |
| --- | --- |
| space | no free space, stock instructions rewritten in bank 14; with `flag`, up to 71 bytes of bank 15 |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | any |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `shots` | `16` | frames between shots while it hovers: 4, 8, 16, 32, 64 or 128 |
| `hover` | `60` | frames it hovers, 16 to 255 |
| `rest` | `30` | frames it rests at the top, 16 to 255 |
| `body` | `0` | 1 makes its box cover its body |
| `flag` | none | extended flag `n`, 0 to 247: the hack is on only while the flag is set |
| `mode` | | `vanilla` installs nothing |

`flag=n` lets a script grant or remove the behavior with `SetFlag` and
`ClearFlag`. A clear flag, like `mode=vanilla`, is the stock behavior; `body`
is not switched by the flag.

Without a flag the new shot timing, time hovering and time resting are
written straight into the stock instructions in bank 14, and no free space
is used. With a flag, only the instructions whose values you change are
retargeted, to at most 71 bytes of bank 15 free space. `body=1` rewrites its
box, whose top stops just short of the top of the screen at its highest
point. At the default values nothing is written.

```
AtlasDevKingGrieveControl shots=8
AtlasDevKingGrieveControl hover=90 rest=60
AtlasDevKingGrieveControl body=1 flag=16
```

<hr>

### AtlasDevNashControl

Tunes Nash. In the stock game Nash hides, then appears near you, faces you
for a while, attacks, and throws at you partway through the attack before it
hides again. With this hack you set how long it stays hidden, how long it
faces you before the attack, how long the attack lasts, and when in the
attack it throws. The defaults are the stock numbers, so the hack changes
nothing until you set a value. What it throws stays as it is, since other
monsters throw the same thing.

| | |
| --- | --- |
| space | no free space, stock instructions rewritten in bank 14; with `flag`, up to 97 bytes of bank 15 |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | any |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `hide` | `120` | frames hidden, 16 to 255 |
| `windup` | `60` | frames it faces you before the attack, 16 to 255 |
| `attack` | `60` | frames the attack lasts, 16 to 255 |
| `throw` | `10` | when it throws: the attack counts down from `attack`, and it throws at this count, 1 to `attack` - 1 |
| `flag` | none | extended flag `n`, 0 to 247: the hack is on only while the flag is set |
| `mode` | | `vanilla` installs nothing |

`flag=n` lets a script grant or remove the behavior with `SetFlag` and
`ClearFlag`. A clear flag, like `mode=vanilla`, is the stock behavior.

Without a flag the new times hidden, throw moment, windup and attack length
are written straight into the stock instructions in bank 14, and no free
space is used. With a flag, only the instructions whose values you change
are retargeted, to at most 97 bytes of bank 15 free space. At the default
values nothing is written.

```
AtlasDevNashControl hide=60
AtlasDevNashControl windup=30 attack=90 throw=45
AtlasDevNashControl hide=200 flag=16
```

<hr>

### AtlasDevExecutionHoodControl

Tunes Execution Hood. In the stock game it walks for a while, stops and
faces you, then throws at you and walks again. With this hack you set how
fast it walks, how long it walks between throws, and how long it stands
before each throw. The defaults are the stock numbers, so the hack changes
nothing until you set a value. What it throws stays as it is, since other
monsters throw the same thing.

| | |
| --- | --- |
| space | no free space, stock instructions rewritten in bank 14; with `flag`, up to 85 bytes of bank 15 |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | any |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `walk` | `4` | walk speed in eighths of a pixel per frame, 1 to 16 (4 is half a pixel) |
| `length` | `48` | frames it walks between throws: 24, 48, 96 or 192 |
| `pause` | `15` | frames it stands facing you before it throws, 1 to 255 |
| `flag` | none | extended flag `n`, 0 to 247: the hack is on only while the flag is set |
| `mode` | | `vanilla` installs nothing |

`flag=n` lets a script grant or remove the behavior with `SetFlag` and
`ClearFlag`. A clear flag, like `mode=vanilla`, is the stock behavior.

Without a flag the new walk speed, walk length and pause are written
straight into the stock instructions in bank 14, and no free space is used.
With a flag, only the instructions whose values you change are retargeted,
to at most 85 bytes of bank 15 free space. At the default values nothing is
written.

```
AtlasDevExecutionHoodControl walk=8
AtlasDevExecutionHoodControl length=96 pause=30
AtlasDevExecutionHoodControl walk=2 flag=16
```

<hr>

### AtlasDevShadowEuraControl

Tunes Shadow Eura, the final boss. In the stock game it lurches toward you
one step at a time, throws at you on two of its steps, and stands still
between walks. With this hack you set how many steps it walks, how long it
stands, which two steps it throws on, and how far each moving step goes.
`body=1` makes its box cover its whole body; the stock box misses a strip
on the left and the top of its head. `magic=off` lets every spell pass
through it, so magic neither hurts it nor pushes it back. The defaults are
the stock numbers, so the hack changes nothing until you set a value. What
it throws stays as it is.

| | |
| --- | --- |
| space | no free space, stock instructions rewritten in bank 14; `magic=off` takes 11 bytes of bank 15; with `flag`, up to 106 bytes; with `sram=true`, the same in SRAM |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | any |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `walk` | `20` | steps per walk, 1 to 255; each step takes 8 frames |
| `pause` | `30` | frames it stands between walks, 16 to 255 |
| `fire1` | `3` | the first step it throws on, 1 to 9, or 0 for no throw |
| `fire2` | `8` | the second step it throws on, 1 to 9, or 0 for no throw |
| `step` | `8` | pixels per moving step, 1 to 16 |
| `body` | `0` | `1` = its box covers its whole body (x+0, y-8, 48x88) |
| `magic` | `on` | `off` = no spell hits it |
| `flag` | none | extended flag `n`, 0 to 247: the hack is on only while the flag is set |
| `mode` | | `vanilla` installs nothing |
| `sram` | `false` | Add SRAM backing |

`flag=n` lets a script grant or remove the behavior with `SetFlag` and
`ClearFlag`. A clear flag, like `mode=vanilla`, is the stock behavior.
`step` and `body` change data in the ROM, so they apply whatever the flag.

Without a flag the new walk lengths, throw steps and pause are written
straight into the stock instructions in bank 14.
With a flag, only the instructions whose values you change are retargeted,
to at most 90 bytes of bank 15 free space. `step` rewrites six bytes of its
step table and `body=1` its four box bytes. At the default values nothing is
written.

`MagicResistance` can stop Deluge and the push, but the spell still hits.

```
AtlasDevShadowEuraControl walk=10 pause=60
AtlasDevShadowEuraControl fire1=2 fire2=6 step=12
AtlasDevShadowEuraControl body=1 flag=16
AtlasDevShadowEuraControl magic=off
```

<hr>

### AtlasDevVerticalScroll

Vertical room changes scroll instead of cutting to black. The destination
room streams in below or above the current one at 4 px per frame with the
HUD fixed, in both directions. When the room you are leaving sits on the
wrong nametable page for the direction, it is first repainted onto the
other page (33 frames, nothing visible moves), so nearly every vertical
transition in the game scrolls. The weapon and shield follow the hero
during the slide.

| | |
| --- | --- |
| space | 434 bytes of bank 15 (451 with `flag`), about 530 bytes of bank 9; with `sram=true`, 964 bytes of SRAM and 32 of bank 15 |
| ram | $04E2-$04EC, zero page $9C |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | before ScreenTransition and TriggerLayer |
| refused with | DayNightCycle, InfectedTint, TimeOfDay, StatusWard, EnemyHud, LandingTuck |

| parameter | default | meaning |
| --- | --- | --- |
| `up` | `true` | scroll ascents |
| `down` | `true` | scroll descents |
| `flip` | `true` | repaint onto the other page when the room is on the wrong one; `false` scrolls only the transitions that are already aligned |
| `bias` | `32` | scroll calibration line, 0 to 255; lower it by 1 or 2 if the picture sits 2 px low during the slide |
| `flag` | none | extended flag `n`, 0 to 247: the hack is on only while the flag is set; while it is clear every hooked site behaves as stock |
| `enemies` | `false` | both rooms' enemies, townsfolk and bosses stay on screen while a screen scrolls, sideways or vertically; needs `sram=true` |
| `bank` | `9` | ROM bank for the banked part, not 12, 14 or a string bank; `15` puts it after the rest, which needs more free space than a stock ROM has |
| `addr` | `auto` | CPU address for the banked part; not with `bank=15` |
| `sram` | `false` | Add SRAM backing |
| `mode` | | `vanilla` installs nothing |

Uses 434 bytes of bank 15 (451 with `flag`) and 530 bytes of `bank`. With
`sram=true` both parts run from the SRAM code area and bank 15 keeps 32
bytes, the mirroring reset the boot code calls before SRAM is filled.
`sram` cannot be combined with `bank` or `addr`. In bank 9 the banked part
goes at the start of the free space at the end of the bank. On a 256 KiB
ROM that is below the SRAM backing area at $A700, unless another hack's
`sram=true` code already fills the start of that area; then the install is
refused, and `addr` or `sram=true` places it.

With `enemies=true` the sprites of both rooms stay on screen while a
screen scrolls, sideways or vertically. The destination room's sprites are
drawn once when the scroll starts and then moved with the room every
frame, so they are seen coming instead of appearing when the scroll ends;
its items and effects are left out. The source room's sprites slide out
with it. For that the destination room's sprite graphics are loaded beside
the source room's in tiles $90-$FF; when the two do not fit there, the
source room's sprites vanish as in the stock game. The two rooms share the
48 sprite entries the hero does not use, the source room first.

It applies to every smooth scroll, also the sideways ones and also while
`flag` is clear. It adds 848 bytes of SRAM, changes four calls in bank 15
($DBBE, $DBC7, $DBCA in the scroll loop and $C291 in the sprite graphics
loader) and one in bank 14 ($ACD4, the mattock drop, which reads the
room's first graphics tile instead of assuming $90). It is refused with
AtlasDevQueueLess, in either order, as the pair is untested. After
songbirder's "enemies while scrolling". Installs on the same ROMs as the
scroll itself; tested in play on US revision 0 only.

Uses 11 bytes of RAM at $04E2-$04EC and the unused zero page byte $9C,
which holds the mirroring in force. Tested in play on US
revision 0 only.

```
AtlasDevVerticalScroll
AtlasDevVerticalScroll flip=false flag=24
AtlasDevVerticalScroll sram=true
AtlasDevVerticalScroll sram=true enemies=true
```

<hr>

### AtlasDevFaxOptions

A menu on the pause screen that lets the player turn hacks on and off while
playing. Press Select on the pause screen to open it. There is one row for
every listed AtlasDev hack that has `flag=n`, in list order, with the hack
name as the label: `AtlasDevLandingTuck` becomes `LANDING TUCK`. A label is
at most 19 characters, so a trailing ` CONTROL` is dropped when the label
would be longer (`EXECUTION HOOD CONTROL` becomes `EXECUTION HOOD`). A row
reads `ON` while its flag is set and `OFF` while it is clear. Every row is
`ON` the first time. Only AtlasDev hacks get a row, and only their `flag`
counts; other hacks are ignored even if they take a flag. The hack can list
up to 64 rows.

| | |
| --- | --- |
| space | 105 bytes of bank 15 and about 872 of bank 9, plus 4 and about 21 per row; with `sram=true`, 1,056 bytes of SRAM plus 25 per row |
| ram | none; with the SRAM hack, $7FF0-$7FFF of SRAM |
| roms | US, US rev A, EU |
| switch | none |
| order | after DayNightCycle and EnemyHud |
| refused with | KillSwitch |

Controls: Up and Down move the cursor, and repeat when held. Left, Right or A
switch the row, and the change applies at once. The last row, `DEFAULTS`,
turns every row on. Select, B or Start close the menu and return to the pause
screen; the game stays paused. The bottom line reads `LR SET START OR B BACK`.
The list shows 10 rows at a time, scrolls, and wraps round; on `DEFAULTS` only
A acts.

| parameter | default | meaning |
| --- | --- | --- |
| `bank` | `9` | bank of the menu. The small part that hooks the game stays in bank 15. The bank must be switchable (below the last one) and not 12, 14 or a string bank |
| `addr` | free space | address of the menu in `bank` |
| `sram` | `false` | `true` puts the hack in SRAM; needs the SRAM hack. Cannot be combined with `bank` or `addr` |

A flag given to a row belongs to the menu. With an SRAM save the choices are
applied again at the start of a new game, after CONTINUE and after a respawn,
so a script `SetFlag` or `ClearFlag` on that flag is overridden at the next of
those; without one, the next title screen sets it again. Only
the row's own bit is ever written; other flags in the same byte stay as they
are. Do not use a row's flag for anything else.

Without an SRAM save, the flags themselves hold the choices. Every row is
turned back on whenever the title screen comes up: at power-on and after a
reset. A death does not pass there, so the choices stay through it.

With the SRAM hack in the project, the choices are kept in battery RAM and
survive power-off. They sit in a block at the top of SRAM, starting at
`$7FF0`, that is reserved: SRAM code stops below it. The block holds a
signature, a version, a value worked out from the rows' flags and their
order, and one bit per row. A block that
does not match, from a fresh cart or from another build with other rows, turns
every row on.

Refused, with the ROM left as it was:

- No listed AtlasDev hack has a `flag`, or more than 64 do.
- A label does not fit 19 characters, or two listed hacks have the same
  `flag`.
- A listed hack's `flag` is over 247.
- `bank` is 12, 14, 15, a string bank, or not below the last bank; or `sram`
  with `bank` or `addr`. Bank 15 is refused because the menu does not fit its
  free space.
- `sram=true` without the SRAM hack.
- A hook site in the game is not intact.

A ROM that keeps the flags in SRAM is refused. ROMs expanded to 512 KiB by the editor work too, and there
`sram=true` copies the image from bank 27.

The menu draws in the pause window. When it closes, the window and the
sprites are put back, and the pause screen is as it was.

FaxOptions' own bytes, measured from builds of the US ROM. Bank 15 is the
resident part (the hooks, the apply routine, the table of rows); it grows by
4 bytes per row. The menu in bank 9 grows by 21 bytes per row.

| listed | bank 15 | bank 9 (menu) | SRAM |
| --- | --- | --- | --- |
| `AtlasDevFaxOptions` with LandingTuck, one row | 109 | 893 | |
| `AtlasDevFaxOptions` with FastBlink, one row | 109 | 893 | |
| `AtlasDevFaxOptions` with both, two rows | 113 | 914 | |
| the same with `SRAM` listed | 218 | 914 | 0 |
| the same with `SRAM` listed and `sram=true` | 9 | 1149 | 1106 |

With `sram=true` the resident part and the menu are SRAM code. Bank 9 then
holds the 1106 bytes that are copied into SRAM at start, plus 43 bytes of the
routine that copies them. Bank 15 holds only the 9 bytes that call that
routine; the SRAM hack's other hacks share it. The reserved 16 bytes for the
state are above the SRAM code area.

```
AtlasDevLandingTuck flag=24
AtlasDevFastBlink flag=25
AtlasDevFaxOptions
```

```
SRAM
AtlasDevLandingTuck flag=24
AtlasDevFastBlink flag=25
AtlasDevFaxOptions
```

```
SRAM
AtlasDevLandingTuck flag=24
AtlasDevFastBlink flag=25
AtlasDevFaxOptions sram=true
```

<hr>

### AtlasDevWindowFrame

The frame around every window: dialogue boxes, shops, menus and the status
window. A band of colors and a corner shape, or one of eight styles, replace
the six tiles the frame is drawn with. It is only how the frame looks: the
window palette, the text and the box stay as they are.

| | |
| --- | --- |
| space | none: rewrites the frame's six tiles, 96 bytes at bank 10 $8150 |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | none: the frame is set when the ROM is built |
| order | any |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `style` | none | a ready frame from the list below |
| `band` | none | four colors from the outside of the frame in, each `0` to `3`; the inner half mirrors them |
| `corner` | `square` | how the band turns the corner: `square`, `rounded`, `cut` or `diamond` |
| `diamond` | `2` | the color of the ornament with `corner=diamond`, `1` to `3` |
| `tl`, `top`, `tr`, `side`, `bl`, `br` | none | one tile, drawn pixel by pixel |

Colors are the window palette's: `0` is transparent, `1` to `3` its three
colors. With no parameters the frame stays the original. The hack holds no
graphics of its own. A ROM whose frame tiles were already changed is refused.

A style is a name for a band and a corner, so it can be the start of your own.
Use `style`, or `band` with `corner` and `diamond`, not both.

| style | same as |
| --- | --- |
| `thin` | `band=0030` |
| `bevel` | `band=0123` |
| `inset` | `band=3210` |
| `rounded` | `band=0003 corner=rounded` |
| `double` | `band=0203` |
| `chamfer` | `band=0203 corner=cut` |
| `soft` | `band=0102 corner=rounded` |
| `ornate` | `band=0003 corner=diamond diamond=1` |

The tile parameters replace one tile each, over the original frame or the band:
`tl` the top-left corner, `top` the top and bottom edge, `tr` the top-right
corner, `side` both sides, `bl` and `br` the bottom corners. A tile is eight
rows of eight pixels, top to bottom, each `0` to `3` (or `.` for `0`), rows
optionally separated by `/`. The game draws the top and the bottom with the same
tile, and both sides with the same tile, so draw `top` and `side` symmetric.

```
AtlasDevWindowFrame style=rounded
AtlasDevWindowFrame band=0123
AtlasDevWindowFrame band=0302 corner=cut
AtlasDevWindowFrame band=0003 corner=diamond diamond=3
```

<hr>

### AtlasDevItemBonus

Gives equipment extra stats: a shield that adds attack power, a weapon that
adds defense. The equipped weapon, armor and shield each add to the damage
the hero's sword does, and take from the damage an enemy does by touching
him.

| | |
| --- | --- |
| space | 30 bytes of bank 14 for one attack table, 31 for one defense table, 17 more for each other table (7 more per side with `flag`); with `sram=true`, the same in SRAM |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | any |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `weapon_attack` | `0+0+0+0` | sword damage added by the Hand Dagger, Long Sword, Giant Blade and Dragon Slayer, 0 to 255 each |
| `armor_attack` | `0+0+0+0` | the same for the Leather Armor, Studded Mail, Full Plate and Battle Suit |
| `shield_attack` | `0+0+0+0` | the same for the Small Shield, Large Shield, Magic Shield and Battle Helmet |
| `weapon_defense` | `0+0+0+0` | contact damage taken off by each weapon, 0 to 255 each |
| `armor_defense` | `0+0+0+0` | the same for each armor |
| `shield_defense` | `0+0+0+0` | the same for each shield |
| `flag` | none | extended flag 0 to 247: the bonuses count only while the flag is set |
| `mode` | | `vanilla` installs nothing |
| `sram` | `false` | Add SRAM backing |

Bonuses from the three slots add up. Attack is added after the Pendant and
the Glove and stops at 255. Defense is taken off after the armor and the
Black Onyx and stops at zero, which is no damage at all; knockback and the
mercy time after a hit still happen. Magic and scripted damage are not
changed. With no table set, nothing is written.

```
AtlasDevItemBonus shield_attack=0+0+5+0 shield_defense=0+0+3+0
AtlasDevItemBonus weapon_defense=0+0+0+2 flag=40
```

The first line gives the Magic Shield 5 attack and 3 defense, in 61 bytes.

<hr>

### AtlasDevItemTimers

The HUD's time field only counts down the Wing Boots. This hack also
shows the Hour Glass, Ointment or Glove time there while the Wing Boots
are not running, in that order. The field counts down each second as the
item does, and keeps 00 when it runs out, as it does after the Wing Boots.

| | |
| --- | --- |
| space | 18 bytes of bank 15 and 5 for each item shown (28 by default), 7 more with `flag`; with `sram=true`, the same in SRAM |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | any |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `hourglass` | `true` | show the Hour Glass time |
| `ointment` | `true` | show the Ointment time |
| `glove` | `false` | show the Glove time |
| `flag` | none | extended flag `n`, 0 to 247: the time is shown only while the flag is set |
| `mode` | | `vanilla` installs nothing |
| `sram` | `false` | Add SRAM backing |

The jump at the end of the item countdown ($C898) goes to the new code,
which runs the Ointment countdown as before and then draws the time on the
frames the timers tick.

```
AtlasDevItemTimers
AtlasDevItemTimers glove=true
AtlasDevItemTimers hourglass=false flag=30
```

<hr>

### AtlasDevFlickerShare

Lets two big monsters share the sprites. The game draws its entities in the
same order every time, so when two big ones, such as two Shadow Euras, do not
fit in the 64 sprites together, the one drawn second is cut down every time.
With this hack, after a pass that ran out of sprites the next one goes the
other way round, so they take turns and both show, flickering. A screen that
fits keeps the stock order.

| | |
| --- | --- |
| space | 64 bytes of bank 14 (71 with `flag`); with `sram=true`, the same in SRAM |
| ram | $04FF |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | any |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `flag` | none | extended flag 0 to 247: the hack is on only while the flag is set |
| `mode` | | `vanilla` installs nothing |
| `sram` | `false` | Add SRAM backing |

Every entity is still updated on every pass; the order they are updated in
turns with the drawing order. Where two of them overlap, the one on top
changes too.

```
AtlasDevFlickerShare
AtlasDevFlickerShare flag=60
```

<hr>

### AtlasDevShieldFront

Keeps the shield in front of the hero's body. The game gives sprites to the
two halves of the sprite table by turns and swaps the halves every frame, so
the shield only stays in front of the body tiles that land in its own half.
The stock hero is laid out so that this mostly works. A redrawn hero with an
empty cell in the head row has one tile less before the torso, the torso
moves to the other half, and a few pixels flicker between shield and armor.
The stock game does the same on the lower shield tile with the larger shields.

With this hack the shield is drawn twice, one copy in each half, so it is in
front of every body tile whatever the frames look like. The hero's frames can
have any number of tiles and any empty cells. So can the shield's: the helper
looks at where the first copy ended and skips one sprite only when the second
copy would otherwise start in the same half.

| | |
| --- | --- |
| space | 21 bytes of bank 14 |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | none |
| order | any |
| refused with | none |

With the stock shields it costs three of the 64 sprites while a shield is
worn: two for the second copy and one that is skipped. Without a shield, and
during a dialogue, it costs nothing. The lines of the shield carry one more
sprite each.

```
AtlasDevShieldFront
```

<hr>

### AtlasDevLargeGolds

Allows payments and rewards from 32,768 through 65,279 gold, which the stock
game skips. Applies to shop purchases, `LoseGold` and `GetGold`.

Large amounts transfer in chunks of 20,480 immediately, then the remainder
counts normally. Use multiples of ten for exact amounts; other values round
up to the next ten. The largest exact amount is 65,270. Amounts of 65,280 or more do not work.

| | |
| --- | --- |
| space | 77 bytes of bank 12: 37 for payments, 40 for rewards; `flag` adds 7 per routine. With `sram=true`, the body uses SRAM instead |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | any |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `spend` | `true` | enable large payments |
| `add` | `true` | enable large rewards |
| `flag` | none | extended flag 0 to 247; when clear, use stock behavior |
| `mode` | | `vanilla` installs nothing |
| `sram` | `false` | Add SRAM backing |

At least one of `spend` and `add` must be enabled.

```
AtlasDevLargeGolds
AtlasDevLargeGolds add=false flag=40
```

<hr>

### AtlasDevTriggerLayer

Runs a script when a condition holds on a screen, with no npc, door or sign.
One line per trigger, up to 15. With `.textbox $7f` and AtlasDevPreventTextbox
the script runs without a window.

| | |
| --- | --- |
| space | 46 bytes of bank 15; 485 bytes of bank 9 (487 after another POST role), plus 8 per trigger and 4 per ram or flag test; `flag` adds 7; with `sram=true`, 35 of the 46 bytes in SRAM |
| ram | $04F8-$04FD |
| roms | US, US rev A, EU, JP |
| switch | `flag=n` |
| order | after FrameScheduler, DayNightCycle and VerticalScroll |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `world` | | world 0 to 254 |
| `screen` | | screen 0 to 254, or `any` for every screen of the world |
| `script` | | the `.entrypoint` to run, 1 to 255 |
| `hold` | `0` | frames the condition must hold, a multiple of 4 up to 988 |
| `repeat` | `false` | run again each time the condition holds for another `hold` |
| `test` | | a name from the table below, an address `$0000` to `$07FF`, `entities` or `chance` |
| `below` | | the byte is below n |
| `atleast` | | the byte is n or more |
| `any` | | the byte has any of the bits of n |
| `none` | | the byte has none of the bits of n |
| `not` | | the byte is not n |
| `atmost` | | with `test=entities`: at most n entity slots in use |
| `odds` | | with `test=chance`: n in 256, every 4 frames |
| `ifflag` | | extended flag 0 to 247 is set |
| `ifnotflag` | | extended flag 0 to 247 is clear |
| `flag` | none | extended flag 0 to 247 that switches every trigger; on one line only |
| `sram` | `false` | Add SRAM backing; on one line only |

A line takes one of `test`, `ifflag` and `ifnotflag`, or none: then being on
the screen is the condition. `test` takes one comparison.

```
AtlasDevTriggerLayer world=0 screen=1 script=152 hold=240
AtlasDevTriggerLayer world=0 screen=3 script=153 test=hp below=20
AtlasDevTriggerLayer world=0 screen=4 script=154 test=entities atmost=1
AtlasDevTriggerLayer world=0 screen=any script=155 test=buttons any=$04
AtlasDevTriggerLayer world=0 screen=5 script=156 ifnotflag=106
AtlasDevTriggerLayer world=2 screen=any script=157 test=chance odds=3 repeat=true flag=30
```

```
.entrypoint 156
.textbox $7f
    SetFlag 106
    End
```

| name | address | holds |
| --- | --- | --- |
| `x` | `$009E` | the hero's x on the screen, in pixels |
| `y` | `$00A1` | the hero's y, in pixels from the top |
| `hp` | `$0431` | hit points |
| `mp` | `$039A` | magic points |
| `items` | `$03C6` | items carried, up to 8 |
| `buttons` | `$0016` | buttons held: A `$80`, B `$40`, Select `$20`, Start `$10`, Up `$08`, Down `$04`, Left `$02`, Right `$01` |
| `invincible` | `$00AD` | the hurt countdown, nonzero for a while after a hit |
| `quest` | `$042D` | quest bits |
| `specials` | `$042C` | special item bits |
| `ointment` | `$0427` | Ointment counter |
| `glove` | `$0428` | Glove counter |
| `wingboots` | `$0429` | Wing Boots counter |
| `hourglass` | `$042A` | Hour Glass counter |
| `weapon` | `$03C8` | equipped weapon |

A trigger runs once per visit to its screen, and again after leaving and
coming back. A `screen=any` trigger arms again on every screen.

Each screen takes one trigger, and each world one `screen=any` trigger; the
two can run on the same screen. Two triggers due together run one after the
other.

Counting starts about half a second after a screen appears, and stops while
the screen changes and while hp is 0, on the title screen and as the hero
dies. Paused frames count.

`test=entities` counts every occupied slot, so a town screen with a resident
never reaches 0. `test=chance` is meant for `hold=0` and `repeat=true`.

The script runs from the main loop, like an npc's. A trigger that comes due as
the hero goes through a door runs on the other side. The scripts are assembled
after the general hacks, so the build cannot check that an entrypoint exists.

The layer takes screen event 4, so a screen or npc bundle with event 4 is
refused.

<hr>

### AtlasDevNewGameWarp

Steps the hero to the next or the previous stage, like the debug selector
left unused in the stock game. Meant as a reward once the game is beaten:
gate it with a flag or a quest flag that a script sets at the end.

By default it takes controller 1: press Select while holding Right or Left.
Right goes to the next stage, Left to the previous one, wrapping round the
six. Select alone still opens the menu. Up is not used, as it opens doors.
With `pad=2` it is the stock debug input: Up or Down on controller 2, Up for
the next stage, again on every load while held.

The hero lands in the first stage where a new game starts, and in the
others where a stage door brings him in: the next stage door of the stage
before, or if it has none, the previous stage door of the stage after. These
are read from the project when the ROM is built, so a stage that no stage
door leads into is refused. The warp fades out like a stage door. It does
nothing inside buildings.

| | |
| --- | --- |
| space | 77 bytes of bank 15 (71 with `pad=2`), `flag` and `quest` add 7 each; with `sram=true`, the same in SRAM |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `quest=n`, `mode=vanilla` installs nothing |
| order | any |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `pad` | `1` | `1`: Select with Right or Left on controller 1; `2`: Up or Down on controller 2 |
| `flag` | none | extended flag 0 to 247: the warp works only while the flag is set |
| `quest` | none | quest flag 0 to 7: the warp works only while it is set |
| `mode` | | `vanilla` installs nothing |
| `sram` | `false` | Add SRAM backing |

Without `flag` or `quest` the warp is always there. Given both, both must
hold. With AtlasDevFaxOptions the flag becomes a menu row like any other, and
the menu turns its rows on, so a reward gate should use `quest`.

Uses 77 bytes of bank 15 free space and rewrites the main loop's fog call at
$DB6B, which becomes a call to the new code. The fog still runs first.

```
AtlasDevNewGameWarp quest=6
AtlasDevNewGameWarp flag=60
AtlasDevNewGameWarp pad=2
```

<hr>

### AtlasDevDebugPages

Pages of live game state on the pause screen, for testing a project. Press
Select on the pause screen to open a window with the first page. Select
shows the next page, and after the last one closes the window; B or Start
close it at once. The game stays paused, and the screen and the sprites are
put back as they were.

| page | shows |
| --- | --- |
| `entities` | the eight entity slots: identity (`$02CC`, `FF` is free), x (`$00BA`), y (`$00C2`) and health (`$0344`) |
| `player` | world, screen, x, y, hp and its fraction, mp, gold, experience, and the state (`$00A4`) and status (`$00A5`) bits |
| `watch` | the bytes given with `watch`, two to a line |

Values are hex, and a value of more than one byte reads high byte first.
The lines with values are drawn again one a frame, so a page follows the
game every few frames.

| | |
| --- | --- |
| space | 36 bytes of bank 15 (43 with `flag`), and in bank 9 378 bytes plus 316 for `entities`, 225 for `player` and about 67 plus 14 per address for `watch`: 919 with the default pages; with `sram=true`, 929 bytes of SRAM (936 with `flag`) and no bank 15 bytes of its own |
| ram | none |
| roms | US, US rev A, EU |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | any |
| refused with | KillSwitch, FaxOptions |

| parameter | default | meaning |
| --- | --- | --- |
| `pages` | `entities+player`, then `watch` with `watch` | the pages and their order, joined by `+` |
| `watch` | none | up to 16 addresses for the watch page, joined by `+`: RAM `$0000` to `$07FF` or SRAM `$6000` to `$7FFF` |
| `flag` | none | extended flag `n`, 0 to 247: Select opens the pages only while the flag is set |
| `mode` | | `vanilla` installs nothing |
| `bank` | `9` | bank of the pages. The small part that hooks the pause loop stays in bank 15. The bank must be switchable (below the last one) and not 12, 14 or a string bank; bank 15 has room for one small page |
| `addr` | free space | address of the pages in `bank` |
| `sram` | `false` | `true` puts the hack in SRAM; needs the SRAM hack. Cannot be combined with `bank` or `addr` |

The pause loop's call at $E039 becomes a call to the hook, which makes the
same call and then checks for Select. The pages run their own frame loop
until they close, so nothing else runs meanwhile and no RAM is kept; they
use the window routines in bank 12, as FaxOptions does, and give back the
zero page, the window settings and the sprite positions they borrow. Play
costs nothing: the code runs only while the game is paused.

Refused, with the ROM left as it was:

- KillSwitch or FaxOptions is in the list: they use Select on the pause
  screen too.
- An unknown page, a page listed twice, `watch` without the watch page or
  the other way round, more than 16 addresses, or an address outside RAM and
  SRAM.
- `flag` over 247; `bank` is 12, 14, a string bank, or not below the last
  bank; `sram` with `bank` or `addr`, or without the SRAM hack.
- The hook site or the game code it uses is not as in the US, US rev A and EU
  ROMs. The JP ROM is refused: its window routines differ.

```
AtlasDevDebugPages
AtlasDevDebugPages pages=player+entities flag=20
AtlasDevDebugPages watch=$0101+$042d+$0184
```

<hr>

### AtlasDevGhostTrail

A faint copy of the hero that trails behind him as he walks and catches up
when he stops. It is drawn from the hero's own sprites in another palette, a
little behind where he was, and runs on the AtlasDevFrameScheduler tick.

| | |
| --- | --- |
| space | 224 bytes of bank 15 (202 to 234 depending on its options); with `sram=true`, 7 bytes of bank 15 and the rest in SRAM |
| ram | $04F7; sprite entries 56 to 63 |
| roms | US, US rev A, EU, JP |
| switch | AtlasDevArmRole 1; `flag=n`; `mode=vanilla` installs nothing |
| order | after FrameScheduler, DayNightCycle, InfectedTint, TimeOfDay and StatusWard; before TownsfolkPanic |
| refused with | StatusWard with `fieldfx` |

| parameter | default | meaning |
| --- | --- | --- |
| `armed` | `1` | `1` takes a scheduler slot at boot; `0` installs it off, for AtlasDevArmRole 1, 1 to switch on |
| `flag` | none | extended flag `n`, 0 to 247: the trail shows only while the flag is set |
| `palette` | `2` | sprite palette of the copy, 0 to 3 |
| `lag` | `3` | how slowly the copy follows, 1 to 4; each frame it closes 1/2 to 1/16 of the gap |
| `spread` | `2` | how far behind it is drawn, 0 to 3; the gap is doubled this many times |
| `mode` | | `vanilla` installs nothing |
| `sram` | `false` | Add SRAM backing |

The copy is made from the hero's body, the eight sprite entries the game
draws him in first; his weapon is not copied. Entries there in another
palette than his are skipped. It is drawn only while sprite
entries 56 to 63 are free, so the game's own sprites always win, and it is
left out on frames where it would wrap around a screen edge. A jump of more
than 64 pixels, such as a screen change, puts it straight under the hero.
On a busy frame, when the scheduler skips its roles, the copy is not drawn.

The trail takes all three PRE vectors of the scheduler and runs only on
scheduler kind 1, so it must come after the hacks that need a free PRE
vector. If all three slots are taken at boot it is refused unless
`armed=0`.

Costs up to about 590 cycles on frames the copy is drawn, in vblank before
the sprite upload; the tick skips busy frames.

```
AtlasDevFrameScheduler
AtlasDevGhostTrail
AtlasDevGhostTrail palette=1 lag=2 spread=3 flag=40
AtlasDevGhostTrail armed=0 sram=true
```

<hr>

### AtlasDevTownsfolkPanic

Townsfolk hurry about at a faster pace, with a mark over the heads of those
on screen. It runs inside AtlasDevGhostTrail, on the same frames, and the mark
is an existing sprite tile.

| | |
| --- | --- |
| space | 95 bytes of bank 15 (70 to 103 depending on its options); with `sram=true`, 95 bytes of SRAM and none of bank 15 |
| ram | sprite entries 52 to 55 |
| roms | US, US rev A, EU, JP |
| switch | with GhostTrail; `flag=n`; `mode=vanilla` installs nothing |
| order | after GhostTrail |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `flag` | none | extended flag `n`, 0 to 247: the panic is on only while the flag is set |
| `speed` | `$0180` | walking speed, whole pixels in the high byte, 0 to `$07FF`; `0` leaves the speed alone. Townsfolk in Eolis walk at `$0060` to `$00C0` |
| `tile` | `$75` | sprite tile of the mark; `$75` is the question mark the game keeps loaded |
| `palette` | `3` | sprite palette of the mark, 0 to 3 |
| `bounce` | `2` | how many pixels the mark bobs, 0 to 4 |
| `mode` | | `vanilla` installs nothing |
| `sram` | `false` | Add SRAM backing |

Townsfolk are the entities the game's own type table lists as npcs. Up to
four marks are drawn, in sprite entries 52 to 55, and only while those are
free. A townsperson the game does not draw gets no mark. The speed is set
again every frame the panic runs, so it holds as long as the trail is on;
with the trail switched off or the flag clear, townsfolk keep the last
speed until the screen reloads them.

Costs about 55 cycles per townsperson on screen, on top of the trail.

```
AtlasDevFrameScheduler
AtlasDevGhostTrail
AtlasDevTownsfolkPanic
AtlasDevTownsfolkPanic speed=$0240 tile=$73 palette=1 bounce=0 flag=30
AtlasDevTownsfolkPanic speed=0 sram=true
```

<hr>

### AtlasDevBloodcasting

A spell the hero lacks the mana for is paid with health instead, and the
screen flashes red for a moment. The last point of health is never spent:
with too little health the spell fails as it does in the stock game. Mana
is always used first.

| | |
| --- | --- |
| space | 55 bytes of bank 15 (32 with `flash=0`), 7 more with `flag`; with `sram=true`, the same in SRAM |
| ram | none |
| roms | US, US rev A, EU, JP |
| switch | `flag=n`, `mode=vanilla` installs nothing |
| order | any |
| refused with | none |

| parameter | default | meaning |
| --- | --- | --- |
| `cost` | | health cost of every spell, 1 to 79 |
| `deluge` | twice the mana cost | health cost of Deluge, 0 to 79; `0` never pays with health. Likewise `thunder`, `fire`, `death` and `tilte` |
| `flash` | `6` | frames of the red flash, 0 to 60; `0` has no flash |
| `emphasis` | `$20`, `$40` on EU | the color emphasis bits of the flash: `$20`, `$40`, `$80` or a mix |
| `flag` | none | extended flag `n`, 0 to 247: health is paid only while the flag is set |
| `mode` | | `vanilla` installs nothing |
| `sram` | `false` | Add SRAM backing |

By default a spell costs twice its mana cost in health: 4 for Deluge, 8
for Thunder, 12 for Fire, 20 for Death and 32 for Tilte. `cost` sets one
cost for all, and the spell parameters set their own. The fraction of a
point is left alone.

The call to the mana payment in the cast ($BA79, bank 14) goes to the new
code, which makes the same call first. The game holds still during the
flash, like a short pause. PAL consoles swap the red and green emphasis
bits, so EU uses `$40` for red. For a US or JP rom played on a console
that swaps them, give `emphasis=$40`.

There is no `bank`: the mana payment reads its costs from bank 14, so the
code can only be in bank 15 or in SRAM.

```
AtlasDevBloodcasting
AtlasDevBloodcasting cost=6 tilte=0
AtlasDevBloodcasting deluge=4 thunder=0 fire=0 death=0 tilte=0 flash=0
AtlasDevBloodcasting flag=40 sram=true
```
