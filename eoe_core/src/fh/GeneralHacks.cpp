#include "HackManager.h"
#include "fe/Config.h"
#include "fe/Game.h"
#include "fe/ROM_Manager.h"
#include "common/klib/Asm6502.h"
#include "common/klib/Kstring.h"
#include "common/lodepng.h"
#include "AtlasDevFrameScheduler.h"
#include "fh_constants.h"
#include "fe/fe_constants.h"
#include "fe/nes_constants.h"
#include <algorithm>
#include <cctype>
#include <format>
#include <initializer_list>
#include <map>
#include <stdexcept>
#include <utility>

namespace {

	// helper which installs the bank 15 routine which copies code from backing bank to SRAM
	word install_SRAM_Init(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
		byte p_rom_bank, word p_rom_begin, word p_sram_begin, std::size_t p_size) {
		const word copy_routine_addr{ static_cast<word>(p_rom_begin + p_size) };

		klib::Asm6502 code;

		// new routine in the backing bank, following the actual code/data
		const std::size_t full_blocks{ p_size / 0x100 };
		const byte remainder{ static_cast<byte>(p_size % 0x100) };

		// copy all complete 256-byte blocks in one loop
		if (full_blocks != 0) {
			code.ldx_imm(0x00);

			code.label("@copy_full");
			for (std::size_t i{ 0 }; i < full_blocks; ++i) {
				const word offset{ static_cast<word>(i * 0x100) };

				code.lda_abs_x(static_cast<word>(p_rom_begin + offset));
				code.sta_abs_x(static_cast<word>(p_sram_begin + offset));
			}

			code.inx();
			code.bne("@copy_full");
		}

		// copy the remaining bytes
		if (remainder != 0) {
			const word offset{ static_cast<word>(full_blocks * 0x100) };

			code.ldx_imm(0x00);

			code.label("@copy_remainder");
			code.lda_abs_x(static_cast<word>(p_rom_begin + offset));
			code.sta_abs_x(static_cast<word>(p_sram_begin + offset));
			code.inx();
			code.cpx_imm(remainder);
			code.bne("@copy_remainder");
		}

		code.rts();
		code.apply_hack_and_clear(p_rom, p_rom_bank, copy_routine_addr);

		// hook: run once during game initialization, after MMC/bank initialization
		code.jsr(cpu_addr);
		code.apply_hack_and_clear(p_rom, 15, fh::ROM::Game_Init_JSR_Game_InitScreenAndMusic);

		// new bank 15 routine
		code.jsr(fh::HackManager::cfg_word(p_config, fh::c::ID_ROM_VANILLA_FAR_CALL));
		code.db(p_rom_bank);
		code.dw(copy_routine_addr - 1);
		code.jmp(fh::ROM::Game_InitScreenAndMusic);

		return code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 15, cpu_addr);
	}

}

// kill switch; while paused, Select kills the player; A and B optionally execute iScripts
word fh::HackManager::install_KillSwitch(const fe::Config& p_config, std::vector<byte>& p_rom, byte p_bank, word cpu_addr,
	const fh::GeneralHack& p_hack) {
	const byte script_a{ p_hack.byte_or("script_a", 0xff) };
	const byte script_b{ p_hack.byte_or("script_b", 0xff) };
	const bool sram_install{ p_hack.bool_or("sram", false) };

	klib::Asm6502 code;

	// call the routine vanilla would have called if we didn't install the hook
	code.jsr(ROM::Sprites_FlipRanges);
	code.lda_zp(RAM::ZP_Joy1_ChangedButtonMask);
	// test bit 5: select button
	code.and_imm(0b00100000);
	code.beq("@select_not_pressed");
	code.lda_imm(0x01);
	code.sta_abs(RAM::PlayerIsDead);
	code.label("@select_not_pressed");

	if (script_a != 0xff) {
		code.lda_zp(RAM::ZP_Joy1_ChangedButtonMask);
		// test bit 7: A button
		code.and_imm(0b10000000);
		code.beq("@a_not_pressed");

		code.lda_imm(script_a);
		code.jsr(cfg_word(p_config, c::ID_ROM_VANILLA_FAR_CALL));
		code.db(12);
		code.dw(ROM::IScripts_Begin - 1);
		code.rts();

		code.label("@a_not_pressed");
	}
	if (script_b != 0xff) {
		code.lda_zp(RAM::ZP_Joy1_ChangedButtonMask);
		// test bit 6: B button
		code.and_imm(0b01000000);
		code.beq("@b_not_pressed");

		code.lda_imm(script_b);
		code.jsr(cfg_word(p_config, c::ID_ROM_VANILLA_FAR_CALL));
		code.db(12);
		code.dw(ROM::IScripts_Begin - 1);
		code.rts();

		code.label("@b_not_pressed");
	}

	code.rts();

	word hack_addr{ cpu_addr };
	word next_cpu_addr{ cpu_addr };

	if (sram_install)
		hack_addr = install_sram_hack(p_rom, code);
	else
		next_cpu_addr = code.apply_hack_and_clear_get_next_cpu_addr(p_rom, p_bank, cpu_addr);

	// install the hook
	code.jsr(hack_addr);

	code.apply_hack_and_clear(p_rom, p_bank, ROM::GameLoop_CheckPauseGame_JSR_Sprites_FlipRanges);

	return next_cpu_addr;
}

word fh::HackManager::install_SameWorldTransPal2Mus(const fe::Config& p_config, std::vector<byte>& p_rom,
	byte p_bank, word cpu_addr, const fh::GeneralHack& p_hack, bool p_stage_door_hack_installed) {
	klib::Asm6502 code;

	// if the stage door hack is not installed, this becomes a static patch
	// where we jump to the door-pal2mus logic directly
	if (!p_stage_door_hack_installed) {
		code.jmp(ROM::Player_CheckHandleEnterDoor_LDX_pal2mus_slots);
		code.apply_hack_and_clear(p_rom, p_bank, ROM::SwTransJmpSetupEnterScreen);
		return cpu_addr;
	}

	const bool sram{ p_hack.bool_or("sram", false) };

	// constants from the rom
	const auto pal_ptr{ p_config.pointer(fe::c::ID_PAL2MUS_PALETTE_PTR) };
	const auto mus_ptr{ p_config.pointer(fe::c::ID_PAL2MUS_MUSIC_PTR) };

	byte pal2mus_slot_count{ p_rom.at(p_config.constant(fe::c::ID_PAL2MUS_ENTRY_COUNT_OFFSET)) };
	word pal2mus_pal_table_addr{ static_cast<word>(klib::Asm6502::read_word(p_rom, pal_ptr.first)) };
	word pal2mus_mus_table_addr{ static_cast<word>(klib::Asm6502::read_word(p_rom, mus_ptr.first)) };

	// add new routine which copies the vanilla logic for sw-door pal2mus
	code.ldx_imm(pal2mus_slot_count);
	code.label("@paletteCheckLoop");
	code.lda_zp(RAM::ZP_TransitionPalette);
	code.cmp_abs_x(pal2mus_pal_table_addr);
	code.beq("@setupArea");
	code.dex();
	code.bpl("@paletteCheckLoop");
	code.bmi("@enterScreen");

	code.label("@setupArea");
	code.lda_abs_x(pal2mus_mus_table_addr);
	code.cmp_abs(RAM::World_DefaultMusic);
	code.beq("@enterScreen");
	code.sta_zp(RAM::ZP_MusicCurrent);
	code.sta_abs(RAM::World_DefaultMusic);

	code.label("@enterScreen");
	code.jmp(ROM::Game_SetupEnterScreen);

	word hack_addr{ cpu_addr };
	word next_cpu_addr{ cpu_addr };

	if (sram)
		hack_addr = install_sram_hack(p_rom, code);
	else
		next_cpu_addr = code.apply_hack_and_clear_get_next_cpu_addr(p_rom, p_bank, cpu_addr);

	// from sw-transitions, jump into our new routine rather than Game_SetupEnterScreen
	code.jmp(hack_addr);
	code.apply_hack_and_clear(p_rom, p_bank, ROM::SwTransJmpSetupEnterScreen);

	return next_cpu_addr;
}

word fh::HackManager::install_OtherWorldTransPal2Mus(const fe::Config& p_config, std::vector<byte>& p_rom,
	word cpu_addr, const fh::GeneralHack& p_hack) {
	const bool sram{ p_hack.bool_or("sram", false) };

	const auto pal_ptr{ p_config.pointer(fe::c::ID_PAL2MUS_PALETTE_PTR) };
	const auto mus_ptr{ p_config.pointer(fe::c::ID_PAL2MUS_MUSIC_PTR) };

	const byte pal2mus_slot_count{ p_rom.at(p_config.constant(fe::c::ID_PAL2MUS_ENTRY_COUNT_OFFSET)) };
	const word pal2mus_pal_table_addr{ klib::Asm6502::read_word(p_rom, pal_ptr.first) };
	const word pal2mus_mus_table_addr{ klib::Asm6502::read_word(p_rom, mus_ptr.first) };

	klib::Asm6502 code;

	// reproduce the first part of Game_SetupNewArea
	code.jsr(ROM::PPU_WaitUntilFlushed);
	code.jsr(ROM::Game_EnterAreaHandler);

	// apply pal2mus using the destination palette still in $65
	code.ldx_imm(pal2mus_slot_count);
	code.label("@paletteCheckLoop");
	code.lda_zp(RAM::ZP_TransitionPalette);
	code.cmp_abs_x(pal2mus_pal_table_addr);
	code.beq("@setupArea");
	code.dex();
	code.bpl("@paletteCheckLoop");
	code.bmi("@enterScreen");

	code.label("@setupArea");
	code.lda_abs_x(pal2mus_mus_table_addr);
	code.cmp_abs(RAM::World_DefaultMusic);
	code.beq("@enterScreen");
	code.sta_zp(RAM::ZP_MusicCurrent);
	code.sta_abs(RAM::World_DefaultMusic);

	code.label("@enterScreen");

	// resume Game_SetupNewArea after Game_EnterAreaHandler
	code.jmp(ROM::Game_SetupNewArea_JSR_Screen_ResetForGamePlay);

	word hack_addr{ cpu_addr };
	word next_cpu_addr{ cpu_addr };

	if (sram)
		hack_addr = install_sram_hack(p_rom, code);
	else
		next_cpu_addr = code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 15, cpu_addr);

	code.jmp(hack_addr);
	code.apply_hack_and_clear(p_rom, 15, ROM::OwTransJmpGameSetupNewArea);

	return next_cpu_addr;
}

// dynamically added to bank 14, but with hooks and constants in bank 15
word fh::HackManager::install_FastStart(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
	const fh::GeneralHack& p_hack) {
	constexpr byte MAX_MANA{ 80 };
	constexpr byte MAX_HEALTH{ 80 };

	const word gold{ p_hack.word_or("gold", 1500) };
	const bool ring_of_elf{ p_hack.bool_or("ring_of_elf", true) };
	const bool sram{ p_hack.bool_or("sram", false) };

	klib::Asm6502::apply_byte(p_rom, MAX_HEALTH, 15, ROM::Start_Health);
	klib::Asm6502::apply_byte(p_rom, MAX_MANA, 15, ROM::Start_Mana);

	klib::Asm6502 code;

	// install hook from bank 15
	code.jsr(sram ? sram_hack_addr() : cpu_addr);
	code.apply_hack_and_clear(p_rom, 15, ROM::Game_Start_JSR_Game_LoadFirstLevel);

	// new routine
	code.lda_imm(MAX_MANA);
	code.sta_abs(RAM::PlayerMana);
	code.lda_imm(gold % 256);
	code.sta_abs(RAM::PlayerGold_L);
	code.lda_imm(gold / 256);
	code.sta_abs(RAM::PlayerGold_M);
	if (ring_of_elf) {
		// start with special items bit 7 set (ring of elf)
		code.lda_imm(0b10000000);
		code.sta_abs(RAM::SpecialItemBitfield);
	}
	code.jmp(ROM::Game_LoadFirstLevel);

	if (sram) {
		install_sram_hack(p_rom, code);
		return cpu_addr;
	}

	return code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 14, cpu_addr);
}

// two item drops depend on quest flags; wyvern mattock and stone dropper wing boots
// this hack will check whether the player has the item in inventory (or equipped)
// param: type=both,wing_boots,mattock
word fh::HackManager::install_QuestFlagItemDrops(const fe::Config& p_config, std::vector<byte>& p_rom,
	word cpu_addr, const fh::GeneralHack& p_hack) {
	const bool sram{ p_hack.bool_or("sram", false) };
	const std::string type{ p_hack.string_or("type", "both") };
	const bool hack_mattock{ type == "mattock" || type == "both" };
	const bool hack_wing_boots{ type == "wing_boots" || type == "both" };

	if (!hack_mattock && !hack_wing_boots)
		throw std::runtime_error(std::format("Invalid QuestFlagItemDrops hack type: {}", type));

	const word install_addr{ sram ? sram_hack_addr() : cpu_addr };
	std::optional<word> check_mattock_addr, check_wing_boots_addr;
	klib::Asm6502 code;
	/*
	A = item ID
	Returns:
		Z = 0 if the player has the item
		Z = 1 if the player does not have the item
	Preserves: X
	Clobbers: A, Y
	Could be made a generic helper if other hacks need this
	*/

	code.label("@check_has_item");
	code.cmp_abs(RAM::SelectedItem);
	code.beq("@found");
	code.ldy_imm(0x00);

	code.label("@loop");
	code.cpy_abs(RAM::NumberOfItems);
	code.beq("@not_found");
	code.cmp_abs_y(RAM::ItemInventory);
	code.beq("@found");
	code.iny();
	code.bne("@loop");

	code.label("@not_found");
	code.lda_imm(0x00);
	code.rts();

	code.label("@found");
	code.lda_imm(0x01);
	code.rts();

	// Item-specific entry points.
	if (hack_mattock) {
		code.label("@check_mattock");
		code.lda_imm(0x09);
		code.bne("@check_has_item");

		check_mattock_addr = code.label_addr("@check_mattock", install_addr);
	}
	if (hack_wing_boots) {
		code.label("@check_wing_boots");
		code.lda_imm(0x0f);
		code.bne("@check_has_item");

		check_wing_boots_addr = code.label_addr("@check_wing_boots", install_addr);
	}

	word result{ cpu_addr };

	// install the routine
	if (sram)
		install_sram_hack(p_rom, code);
	else
		result = code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 14, install_addr);

	// replace vanilla quest-flag checks with inventory checks.
	if (check_mattock_addr) {
		code.jsr(check_mattock_addr.value());
		code.nop(2);
		code.apply_hack_and_clear(p_rom, 14, ROM::SpriteBehavior_MattockDroppedFromRipasheiku_LDA_Quests);

		// do not set quest flag when picking up the item
		code.nop(8);
		code.apply_hack_and_clear(p_rom, 15, ROM::Player_PickUpMattockWithQuest);

		// do not reset the quest flag when player dies
		code.nop(8);
		code.apply_hack_and_clear(p_rom, 15, ROM::Player_Spawn_LDA_Quests);
	}
	if (check_wing_boots_addr) {
		code.jsr(check_wing_boots_addr.value());
		code.nop(2);
		code.apply_hack_and_clear(p_rom, 14, ROM::SpriteBehavior_WingBootsDroppedByZorugeriru_LDA_Quests);

		// do not set quest flag when picking up the item
		code.nop(8);
		code.apply_hack_and_clear(p_rom, 15, ROM::Player_PickUpWingBootsWithQuest);
	}

	return result;
}

// make the boss locked items show in the screen regardless of which boss it is
// optionally keep the item hidden until all enemy sprites have been removed
word fh::HackManager::install_BossLockedItems(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
	const fh::GeneralHack& p_hack) {
	const bool enemies{ p_hack.bool_or("enemies", true) };
	const bool sram{ p_hack.bool_or("sram", false) };

	klib::Asm6502 code;

	const word install_addr{ sram ? sram_hack_addr() : cpu_addr };
	code.jsr(install_addr);

	// all boss locked items will no longer check for a given sprite ID in A, but for any
	code.apply_hack_noclear(p_rom, 14, ROM::SpriteBehavior_BattleSuit_CheckForBosses);
	code.apply_hack_noclear(p_rom, 14, ROM::SpriteBehavior_BattleHelmet_CheckForBosses);
	code.apply_hack_noclear(p_rom, 14, ROM::SpriteBehavior_DragonSlayer_CheckForBosses);
	code.apply_hack_noclear(p_rom, 14, ROM::SpriteBehavior_QMattock_CheckForBosses);
	code.apply_hack_noclear(p_rom, 14, ROM::SpriteBehavior_QWingBoots_CheckForBosses);
	code.apply_hack_noclear(p_rom, 14, ROM::SpriteBehavior_BlackOnyx_CheckForBosses);
	code.apply_hack_and_clear(p_rom, 14, ROM::SpriteBehavior_Pendant_CheckForBosses);

	// return C=0 if a boss/enemy is present, C=1 otherwise
	code.txa();
	code.pha();
	code.ldy_imm(0x07);

	code.label("@next_sprite");
	code.lda_abs_y(RAM::EntitySlotActive);
	code.cmp_imm(0xff);
	code.beq("@next_slot");
	code.tax();
	code.lda_abs_x(ROM::SpriteTypeTable);

	// boss always blocks
	code.cmp_imm(0x07); // sprite type 7 - boss
	code.beq("@sprite_blocks_item");

	if (enemies) {
		// enemy blocks when requested
		code.cmp_imm(0x00); // sprite type 0 - enemy
		code.beq("@sprite_blocks_item");
	}

	code.label("@next_slot");
	code.dey();
	code.bpl("@next_sprite");

	code.pla();
	code.tax();
	code.sec();
	code.rts();

	code.label("@sprite_blocks_item");
	code.pla();
	code.tax();
	code.clc();
	code.rts();

	if (sram) {
		install_sram_hack(p_rom, code);
		return cpu_addr;
	}

	return code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 14, cpu_addr);
}

// iScript N is skipped when extended flag N is set, for triggers and/or NPCs
// returns A = iScript index, C set if the script should be skipped
word fh::HackManager::install_ConditionalScript(const fe::Config& p_config, std::vector<byte>& p_rom,
	word cpu_addr, const fh::GeneralHack& p_hack) {
	const bool trigger{ p_hack.bool_or("trigger", true) };
	const bool npc{ p_hack.bool_or("npc", false) };
	const bool sram{ p_hack.bool_or("sram", false) };

	if (!trigger && !npc)
		return cpu_addr;

	constexpr byte OP_BCS{ 0xb0 };
	klib::Asm6502 code;

	if (trigger) {
		code.jsr(sram ? sram_hack_addr() : cpu_addr);
		code.nop(2);
		code.db(OP_BCS);
		code.apply_hack_and_clear(p_rom, 14, ROM::Player_HandleTouchTrigger_STA_CurrentSprite_Value);
	}
	if (npc) {
		code.jsr(sram ? sram_hack_addr() : cpu_addr);
		code.nop(2);
		code.db(OP_BCS);
		code.apply_hack_and_clear(p_rom, 14, ROM::Player_CheckHandlePressUpOnNPC_STA_CurrentSprite_Value);
	}

	// new routine
	code.sta_abs(RAM::CurrentSprite_iScriptIndex);
	code.cmp_imm(0xff);
	code.bne("@flag_check");
	code.sec();
	code.rts();

	// A = iScript index; extended flag index is identical
	// returns A unchanged, C = corresponding extended flag value
	code.label("@flag_check");
	code.tax();
	code.and_imm(0x07);
	code.tay();
	code.txa();
	code.lsr_a(3);
	code.tax();
	code.lda_abs_x(RAM::Flags);

	code.label("@shift");
	code.lsr_a();
	code.dey();
	code.bpl("@shift");
	// restore script/flag index; LDA does not affect C
	code.lda_abs(RAM::CurrentSprite_iScriptIndex);
	code.rts();

	if (sram) {
		install_sram_hack(p_rom, code);
		return cpu_addr;
	}

	return code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 14, cpu_addr);
}

// makes ointment work against magic even while wearing a shield
// optionally also enables ointment to work against sugata's "clap" and poison
word fh::HackManager::install_OintmentFix(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
	const fh::GeneralHack& p_hack) {
	const bool sram{ p_hack.bool_or("sram", false) };
	const bool sugata{ p_hack.bool_or("sugata", true) };
	const bool poison{ p_hack.bool_or("poison", true) };

	klib::Asm6502 code;

	const word ointment_addr{ sram ? sram_hack_addr() : cpu_addr };

	code.jsr(ointment_addr);
	code.apply_hack_and_clear(p_rom, 14, ROM::Player_CheckShieldHitByMagic);

	// return shield value 3 while ointment is active, causing the vanilla
	// shield-vs-magic routine to return immediately; otherwise use the equipped shield
	code.lda_abs(RAM::TimedEffectTimers);
	code.bpl("@ointment_active");
	code.lda_abs(RAM::EquippedShield);
	code.rts();

	code.label("@ointment_active");
	code.lda_imm(0x03);
	code.rts();

	if (sram)
		install_sram_hack(p_rom, code);
	else
		cpu_addr = code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 14, cpu_addr);

	if (sugata) {
		const word sugata_addr{ sram ? sram_hack_addr() : cpu_addr };
		const word damage_addr{ get_shared_address_or_null(c::ADDR_SUGATA_MANABURN).value_or(ROM::Player_ReduceHP) };

		code.lda_abs(RAM::TimedEffectTimers);
		code.bpl("@return");
		code.jmp(damage_addr);

		code.label("@return");
		code.rts();

		if (sram)
			install_sram_hack(p_rom, code);
		else
			cpu_addr = code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 14, cpu_addr);

		set_shared_address(c::ADDR_SUGATA_OINTMENT, sugata_addr);

		code.jsr(sugata_addr);
		code.apply_hack_and_clear(p_rom, 14, ROM::SpriteBehavior_FlashDamage_JSR_ReduceHP);
	}

	if (poison) {
		const word poison_addr{ sram ? sram_hack_addr() : cpu_addr };

		code.lda_abs(RAM::TimedEffectTimers);
		code.bpl("@return");
		code.jmp(ROM::Player_ReduceHP);

		code.label("@return");
		code.rts();

		if (sram)
			install_sram_hack(p_rom, code);
		else
			cpu_addr = code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 14, cpu_addr);

		if (sram) {
			code.jmp(poison_addr);
		}
		else {
			code.jsr(cfg_word(p_config, c::ID_ROM_VANILLA_FAR_CALL));
			code.db(14);
			code.dw(poison_addr - 1);
			code.rts();
		}

		code.apply_hack_and_clear(p_rom, 15, ROM::Player_PickUpPoison_ReduceHP);
	}

	return cpu_addr;
}

word fh::HackManager::install_EnemyScripts(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
	const fh::GeneralHack& p_hack) {
	const bool sram{ p_hack.bool_or("sram", false) };

	const word install_addr{ sram ? sram_hack_addr() : cpu_addr };

	klib::Asm6502 code;

	code.lda_abs_x(RAM::EntityScriptRoot);
	code.cmp_imm(0xff);
	code.beq("@continue");

	// the enemy had a script assigned - preserve X and sprite index - and run the script
	code.txa();
	code.pha();
	code.lda_abs(RAM::CurrentEntitySlot);
	code.pha();

	code.lda_abs_x(RAM::EntityScriptRoot);
	code.jsr(cfg_word(p_config, c::ID_ROM_VANILLA_FAR_CALL));
	code.db(12);
	code.dw(ROM::IScripts_Begin - 1);

	// restore the sprite processing context
	code.pla();
	code.sta_abs(RAM::CurrentEntitySlot);
	code.pla();
	code.tax();

	code.label("@continue");
	code.jmp(ROM::Sprite_SetBehaviorNotReady);

	if (sram)
		install_sram_hack(p_rom, code);
	else
		cpu_addr = code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 14, cpu_addr);

	// install hook
	code.jmp(install_addr);
	code.apply_hack_and_clear(p_rom, 14, ROM::Sprite_SetDeathState_JMP_Sprite_SetBehaviorNotReady);

	return cpu_addr;
}

// supports using items inside buildings, disregarding player state flags
// and selling items to shops which do not sell those items for a given price
word fh::HackManager::install_FlexibleItems(const fe::Config& p_config, std::vector<byte>& p_rom,
	byte p_bank, word cpu_addr,
	const fh::GeneralHack& p_hack) {

	if (p_bank == 14)
		return install_WeaponIndoors(p_config, p_rom, cpu_addr, p_hack);

	const bool sram{ p_hack.bool_or("sram", false) };
	const bool buildings{ p_hack.bool_or("buildings", true) };
	const bool state{ p_hack.bool_or("state", true) };
	const bool selling{ p_hack.bool_or("selling", true) };
	const word price{ p_hack.word_or("price", 100) };

	klib::Asm6502 code;

	// compare against nonexistent world $ff instead of building world $04
	if (buildings)
		klib::Asm6502::apply_byte(p_rom, 0xff, 12, cfg_word(p_config, c::ID_ROM_PLAYERMENU_HANDLEINVENTORYMENUINPUT_CMP_WORLDNO));

	if (state) {
		code.nop(2);
		code.apply_hack_and_clear(p_rom, 15, ROM::GameLoop_CheckUseCurrentItem_BNE_Return);
	}

	if (!selling)
		return cpu_addr;
	else {
		// preserve the original item ID in X when no sell-table entry is found
		code.nop();
		code.apply_hack_and_clear(p_rom, 12, cfg_word(p_config, c::ID_ROM_FINDSELLMENUENTRY_TAX));

		// the sell-any-item routine itself
		code.jsr(cfg_word(p_config, c::ID_ROM_FINDSELLMENUENTRY));
		code.cmp_imm(0xff);
		code.beq("@shop_entry_missing");
		// item has a normal sell-table entry; continue with vanilla logic
		code.jmp(cfg_word(p_config, c::ID_ROM_SHOWSELLMENU_LDX_STRINGCOUNT));

		code.label("@shop_entry_missing");
		code.txa();
		code.ldx_abs(cfg_word(p_config, c::ID_RAM_UISTRINGCOUNT));
		code.sta_abs_x(cfg_word(p_config, c::ID_RAM_UIDATAARRAY));
		code.lda_imm(price % 256);
		code.sta_abs_x(cfg_word(p_config, c::ID_RAM_SHOPITEMCOSTSLO));
		code.lda_imm(price / 256);
		code.jmp(cfg_word(p_config, c::ID_ROM_SHOWSELLMENU_STA_COSTHI));

		word hack_addr{ cpu_addr };
		word next_cpu_addr{ cpu_addr };

		if (sram)
			hack_addr = install_sram_hack(p_rom, code);
		else
			next_cpu_addr = code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 12, cpu_addr);

		// hook
		code.jmp(hack_addr);
		code.apply_hack_and_clear(p_rom, 12, cfg_word(p_config, c::ID_ROM_SHOWSELLMENU_JSR_FINDSELLMENUENTRY));

		return next_cpu_addr;
	}
}

word fh::HackManager::install_WeaponIndoors(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
	const fh::GeneralHack& p_hack) {
	constexpr bool JUMP_TO_VANILLA_TAIL{ true };
	const bool sram{ p_hack.bool_or("sram", false) };
	const bool wep_indoors{ p_hack.bool_or("wep_indoors", false) };

	if (!wep_indoors)
		return cpu_addr;

	klib::Asm6502 code;

	// turn off active weapon disable when entering building
	code.nop(3);
	code.apply_hack_and_clear(p_rom, 15, ROM::Game_EnterBuilding_STA_ActiveWeapon);
	// turn off weapon equip disable when inside buildings
	klib::Asm6502::apply_byte(p_rom, 0xff, 15, ROM::Player_SetWeapon_CMP_BuildingsWorldNo);

	// replace the death-specific inventory reset to preserve ActiveWeapon
	// leave the vanilla routine intact, as game initialization falls through into it
	code.lda_imm(0x00);
	code.sta_abs(RAM::EquippedArmor);
	code.lda_imm(0xff);
	code.sta_abs(RAM::SelectedWeapon);

	if constexpr (JUMP_TO_VANILLA_TAIL)
		code.jmp(ROM::PlayerDeath_ResetSelectedItemState_STA_CurrentShield);
	else {
		code.sta_abs(RAM::EquippedShield);
		code.sta_abs(RAM::SelectedMagic);
		code.sta_abs(RAM::SelectedItem);
		code.rts();
	}

	word hack_addr{ cpu_addr };
	word next_cpu_addr{ cpu_addr };

	if (sram)
		hack_addr = install_sram_hack(p_rom, code);
	else
		next_cpu_addr = code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 14, cpu_addr);

	// hook
	code.jsr(hack_addr);
	code.apply_hack_and_clear(p_rom, 15, ROM::Player_HandleDeath_JSR_ResetSelectedItemState);

	return next_cpu_addr;
}

// routine which enables fogs for arbitrary (world, palette)-combinations
word fh::HackManager::install_FogRules(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
	const fh::GeneralHack& p_hack) {
	std::map<byte, std::set<std::optional<byte>>> rules;

	const auto rules_raw{ p_hack.split_byte_optional_byte("rules") };

	for (const auto& rule : rules_raw)
		rules[rule.first].insert(rule.second);

	if (rules.empty())
		throw std::runtime_error("FogRules requires at least one rule");

	const bool sram{ p_hack.bool_or("sram", false) };

	klib::Asm6502 code;

	// replacement fog predicate - world is in A on entry
	// returns A=0 (Z set) when fog is active, otherwise A=1 (Z clear),
	// allowing the original BNE after return to remain and be used
	std::map<byte, std::string> labels;

	// world dispatch
	for (const auto& [world, palettes] : rules) {
		if (palettes.contains(std::nullopt)) {
			code.cmp_imm(world);
			code.beq("@fog_active");
		}
		else {
			const auto label{ std::format("@world_{:02X}", world) };
			labels.emplace(world, label);
			code.cmp_imm(world);
			code.beq(label);
		}
	}

	// no world match
	code.bne("@fog_inactive");

	// palette checks
	for (const auto& [world, label] : labels) {
		code.label(label);
		code.lda_abs(RAM::ScreenPaletteIndex);

		for (const auto& palette : rules.at(world)) {
			code.cmp_imm(*palette);
			code.beq("@fog_active");
		}

		// no palette match for this world
		code.bne("@fog_inactive");
	}

	code.label("@fog_active");
	code.lda_imm(0x00);
	code.rts();
	code.label("@fog_inactive");
	code.lda_imm(0x01);
	code.rts();

	word hack_addr{ cpu_addr };
	word next_cpu_addr{ cpu_addr };

	if (sram)
		hack_addr = install_sram_hack(p_rom, code);
	else
		next_cpu_addr = code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 15, cpu_addr);

	// install hook
	code.jsr(hack_addr);
	code.nop(6);
	code.apply_hack_and_clear(p_rom, 15, ROM::Fog_OnTick_CMP_02);

	return next_cpu_addr;
}

word fh::HackManager::install_ItemPickupScripts(const fe::Config& p_config, std::vector<byte>& p_rom,
	word cpu_addr, const fh::GeneralHack& p_hack) {
	const bool sram{ p_hack.bool_or("sram", false) };

	klib::Asm6502 code;

	code.lda_abs_x(RAM::EntityScriptRoot);
	code.cmp_imm(0xff);
	code.bne("@script");

	// no script assigned; vanilla pickup
	code.lda_abs_x(RAM::EntitySlotActive);
	code.jmp(ROM::Player_PickUp);

	code.label("@script");

	// preserve current sprite slot
	code.lda_abs(RAM::CurrentEntitySlot);
	code.pha();

	code.lda_abs_x(RAM::EntityScriptRoot);
	code.jsr(cfg_word(p_config, c::ID_ROM_VANILLA_FAR_CALL));
	code.db(12);
	code.dw(ROM::IScripts_Begin - 1);

	code.pla();
	code.sta_abs(RAM::CurrentEntitySlot);
	code.rts();

	word hack_addr{ cpu_addr };
	word next_cpu_addr{ cpu_addr };

	if (sram)
		hack_addr = install_sram_hack(p_rom, code);
	else
		next_cpu_addr = code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 15, cpu_addr);

	// hook
	code.jsr(hack_addr);
	code.apply_hack_and_clear(p_rom, 14, ROM::Player_HandleTouchItem_JSR_Player_PickUp);

	return next_cpu_addr;
}

// adds a configurable item to the inventory when touching poison instead of taking damage
// can be used in conjunction with "use item" override hacks
void fh::HackManager::install_PoisonPickup(const fe::Config& p_config, std::vector<byte>& p_rom,
	const fh::GeneralHack& p_hack) const {
	const byte item{ p_hack.byte_or("item", 0x10) };
	const byte sound{ p_hack.byte_or("sound", 0x08) };
	const bool script{ p_hack.bool_or("script", true) };

	klib::Asm6502 code;

	if (!script) {
		code.nop(8);
		code.apply_hack_and_clear(p_rom, 15, ROM::Player_PickUpPoison);
	}

	// keep the vanilla LDA opcode and replace its immediate operand
	code.db(sound);
	code.jsr(ROM::Sound_PlayEffect);
	code.lda_imm(item);
	code.jsr(ROM::Player_PickUpItem);
	code.rts();

	code.apply_hack_and_clear(p_rom, 15, ROM::Player_PickUpPoison_DamageSoundIndex);
}

word fh::HackManager::install_TextSpeed(const fe::Config& p_config, std::vector<byte>& p_rom,
	word cpu_addr, const fh::GeneralHack& p_hack) {
	const byte mask{ p_hack.byte_or("mask", 0x00) };
	const bool sram{ p_hack.bool_or("sram", false) };

	klib::Asm6502 code;
	code.apply_byte(p_rom, mask, 15, cfg_word(p_config, c::ID_TEXTBOX_SHOW_NEXT_CHAR_IF_READY_TIMER_CONST));

	// new routine
	code.lda_abs(RAM::TextBox_Timer);
	code.and_imm(0x02);
	code.lsr_a();
	code.eor_imm(0x01);
	code.sta_abs(RAM::TextBox_PlayTextSound);
	code.rts();

	word hack_addr{ cpu_addr };
	word next_cpu_addr{ cpu_addr };

	if (sram)
		hack_addr = install_sram_hack(p_rom, code);
	else
		next_cpu_addr = code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 15, cpu_addr);

	// hook
	code.jsr(hack_addr);
	code.nop(2);
	code.apply_hack_and_clear(p_rom, 15, cfg_word(p_config, c::ID_TEXTBOX_SHOW_NEXT_CHAR_LDA_01));

	return next_cpu_addr;
}

void fh::HackManager::install_BugFixes(const fe::Config& p_config, std::vector<byte>& p_rom,
	const fh::GeneralHack& p_hack) const {
	const bool sile_note_fix{ p_hack.bool_or("silent_note_fix", false) };
	const bool hud_five_fix{ p_hack.bool_or("hud_five_fix", false) };
	const bool edge_clip_fix{ p_hack.bool_or("edge_clip_fix", false) };

	klib::Asm6502::apply_word(p_rom, RAM::Inventory_ArmorsCount, 15, ROM::Player_PickUpBattleSuit_WeaponsCountBug);
	klib::Asm6502::apply_word(p_rom, RAM::Inventory_WeaponsCount, 15, ROM::Player_PickUpDragonSlayer_ArmoursCountBug);
	constexpr byte OP_BEQ{ 0xf0 };
	klib::Asm6502::apply_byte(p_rom, OP_BEQ, 14, ROM::PendantBugBNE);

	// prevent sweep-unit muting of certain low notes
	if (sile_note_fix) {
		klib::Asm6502::apply_byte(p_rom, 0x08, 5, cfg_word(p_config, c::ID_ROM_MUSIC_SQ1_SWEEP_INIT));
		klib::Asm6502::apply_byte(p_rom, 0x08, 5, cfg_word(p_config, c::ID_ROM_MUSIC_SQ2_SWEEP_INIT));
	}

	// the hud's 5 has one extra pixel in row 3
	if (hud_five_fix) {
		constexpr std::size_t TILE_FIVE{ 0x35 }, TILE_BYTES{ 16 };
		constexpr unsigned ORIGINAL_CRC{ 0xc0aab9cf };
		const std::size_t off{ p_config.constant(fe::c::ID_CHR_HUD_TILE_OFFSET) + TILE_FIVE * TILE_BYTES };
		if (off + TILE_BYTES > p_rom.size() || lodepng_crc32(p_rom.data() + off, TILE_BYTES) != ORIGINAL_CRC)
			throw std::runtime_error("BugFixes: hud_five_fix needs the original hud 5 tile");
		p_rom[off + 3] = 0x06;
	}

	// a hit over the right edge can put the hero inside the next screen's wall.
	// x now stops at the edge first
	if (edge_clip_fix) {
		constexpr byte OP_NOP{ 0xea }, TO_END{ 0x1b };
		klib::Asm6502::apply_word(p_rom, ROM::Player_TryMoveRight_End, 15, ROM::Player_TryMoveRight_JMP_RTS + 1);
		klib::Asm6502::apply_byte(p_rom, TO_END, 15, ROM::Player_TryMoveRight_BCC_RTS + 1);
		klib::Asm6502::apply_byte(p_rom, OP_NOP, 15, ROM::Player_TryMoveRight_RTS);
	}
}

word fh::HackManager::install_Misc(const fe::Config& p_config, std::vector<byte>& p_rom,
	word cpu_addr, const fh::GeneralHack& p_hack) {

	// lambda which checks hack param and potentially changes
	// lda #$music_idx
	// sta Music_Current
	// to NOP(4) when given idx is $ff, otherwise updates #$music_idx
	const auto set_music = [&p_hack, &p_rom](const std::string& p_param_name,
		byte p_bank, word p_cpu_addr) -> void {
			if (p_hack.has_param(p_param_name)) {
				klib::Asm6502 code;
				byte mus_idx{ p_hack.get_byte(p_param_name) };
				if (mus_idx == 0xff)
					code.nop(4);
				else
					code.lda_imm(mus_idx);
				code.apply_hack_and_clear(p_rom, p_bank, p_cpu_addr);
			}
		};

	const bool startmenu{ p_hack.bool_or("start_menu", false) };
	const bool safe_hourglass{ p_hack.bool_or("safe_hourglass", false) };
	const bool trigger_size{ p_hack.has_param("trigger_size") };
	const bool has_intro_steps{ p_hack.has_param("intro_steps") };

	const bool preserve_mattock{ p_hack.bool_or("preserve_mattock", false) };
	const bool preserve_hourglass{ p_hack.bool_or("preserve_hourglass", false) };
	const bool preserve_wingboots{ p_hack.bool_or("preserve_wingboots", false) };
	const bool preserve_red_potion{ p_hack.bool_or("preserve_red_potion", false) };
	const bool preserve_elixir{ p_hack.bool_or("preserve_elixir", false) };

	const bool disable_glove_xp{ !p_hack.bool_or("glove_xp", true) };
	const bool disable_ointment_xp{ !p_hack.bool_or("ointment_xp", true) };

	klib::Asm6502 code;

	if (startmenu) {
		code.lda_imm(0xff);
		code.apply_hack_and_clear(p_rom, 15, ROM::GameLoop_CheckShowPlayerMenu);
	}
	if (safe_hourglass) {
		code.nop(9);
		code.apply_hack_and_clear(p_rom, 15, ROM::UseHourGlass_HalveHP);
	}
	if (trigger_size) {
		constexpr byte DIALOGUE_TRIGGER_SPRITE_ID{ 79 };

		const auto dims{ p_hack.split_bytes("trigger_size", ':') };
		if (dims.size() != 2)
			throw std::runtime_error("Misc hack trigger size param must me on the form w:h");

		word trigger_offset{ ROM::SpriteBoundingBoxTable + DIALOGUE_TRIGGER_SPRITE_ID * 4 };
		klib::Asm6502::apply_byte(p_rom, dims[0], 14, trigger_offset + 2); // w
		klib::Asm6502::apply_byte(p_rom, dims[1], 14, trigger_offset + 3); // h
	}
	if (has_intro_steps) {
		const byte sound_id{ p_hack.get_byte("intro_steps") };

		if (sound_id == 0xff)
			code.nop(5);
		else
			code.lda_imm(sound_id);
		code.apply_hack_and_clear(p_rom, 12, cfg_word(p_config, c::ID_ROM_INTRO_PLAY_STEPS));
	}

	if (preserve_mattock) {
		code.nop(3);
		code.apply_hack_and_clear(p_rom, 15, ROM::UseMattock_ClearItem);
	}
	if (preserve_hourglass) {
		code.nop(3);
		code.apply_hack_and_clear(p_rom, 15, ROM::UseHourGlass_ClearItem);
	}
	if (preserve_wingboots) {
		code.nop(3);
		code.apply_hack_and_clear(p_rom, 15, ROM::UseWingBoots_ClearItem);
	}
	if (preserve_red_potion) {
		code.nop(3);
		code.apply_hack_and_clear(p_rom, 15, ROM::UseRedPotion_ClearItem);
	}
	if (preserve_elixir) {
		code.nop(8);
		code.apply_hack_and_clear(p_rom, 15, ROM::UseElixir);
	}

	if (disable_glove_xp) {
		code.rts();
		code.apply_hack_and_clear(p_rom, 15, ROM::Player_PickUpGlove_AddXP);
	}
	if (disable_ointment_xp) {
		code.rts();
		code.apply_hack_and_clear(p_rom, 15, ROM::Player_PickUpOintment_AddXP);
	}

	if (p_hack.has_param("sugata_damage")) {
		code.db(p_hack.get_byte("sugata_damage"));
		code.apply_hack_and_clear(p_rom, 14, ROM::SpriteBehavior_FlashDamage_HP);
	}

	// bank 12 music
	set_music("music_title", 12, cfg_word(p_config, c::ID_ROM_PLAY_TITLE_MUSIC));
	set_music("music_intro", 12, cfg_word(p_config, c::ID_ROM_PLAY_INTRO_MUSIC));
	set_music("music_outro", 12, cfg_word(p_config, c::ID_ROM_PLAY_OUTRO_MUSIC));
	// bank 14 music
	set_music("music_shadow_eura", 14, ROM::SpriteBehavior_ShadowEura_SetMusic);
	// bank 15 music
	set_music("music_hourglass", 15, ROM::UseHourGlass_PlayMusic);
	set_music("music_death", 15, ROM::Player_HandleDeath_PlayMusic);
	set_music("music_boss", 15, ROM::ScreenEvents_HandleBoss_PlayMusic);
	set_music("music_end", 15, ROM::ScreenEvents_HandleFinalBossKilled_PlayMusic);
	set_music("music_mantra", 15, cfg_word(p_config, c::ID_ROM_STARTSCREEN_PLAYMUSIC));

	return cpu_addr;
}

word fh::HackManager::install_ItemScripts(const fe::Config& p_config, std::vector<byte>& p_rom,
	word cpu_addr, const fh::GeneralHack& p_hack) {
	if (!p_hack.has_param("data"))
		throw std::runtime_error("General Hack ItemScripts is missing required element 'data'");

	const auto data{ p_hack.split_twice_bytes("data", 2) };
	if (data.size() > 32)
		throw std::runtime_error("Invalid item IDs");

	const bool clear_on_use{ p_hack.bool_or("clear", true) };
	const bool sram{ p_hack.bool_or("sram", false) };

	std::map<byte, byte> item_to_script, item_to_script_extended;
	for (const auto& data_item : data) {
		if (data_item[0] <= 16)
			item_to_script[data_item[0]] = data_item[1];
		else
			item_to_script_extended[data_item[0]] = data_item[1];
	}

	klib::Asm6502 code;

	if (!item_to_script_extended.empty()) {
		// extended items routine
		code.lda_abs(RAM::SelectedItem);
		for (const auto& [item_id, script_id] : item_to_script_extended) {
			const auto l_label{ std::format("@next_{:02x}", item_id) };

			code.cmp_imm(item_id);
			code.bne(l_label);

			code.lda_imm(script_id);
			code.jsr("@use_item_script");

			code.lda_imm(0xff);
			code.rts();

			code.label(l_label);
		}

		// no extended match, return for vanilla handling
		code.lda_abs(RAM::SelectedItem);
		code.rts();
	}

	std::map<byte, std::size_t> item_offsets;
	for (const auto& [item_id, script_id] : item_to_script) {
		item_offsets[item_id] = code.size();

		code.lda_imm(script_id);
		code.jmp("@use_item_script");
	}

	code.label("@use_item_script");
	code.jsr(cfg_word(p_config, c::ID_ROM_VANILLA_FAR_CALL));
	code.db(12);
	code.dw(ROM::IScripts_Begin - 1);
	if (clear_on_use)
		code.jmp(ROM::Player_ClearSelectedItem);
	else
		code.rts();

	word install_addr{ cpu_addr };
	word next_cpu_addr{ cpu_addr };
	if (sram)
		install_addr = install_sram_hack(p_rom, code);
	else
		next_cpu_addr = code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 15, cpu_addr);

	if (!item_to_script_extended.empty()) {
		code.jsr(install_addr);
		code.apply_hack_and_clear(p_rom, 15, ROM::GameLoop_CheckUseCurrentItem_LDA_Item);
	}

	for (const auto& [item_id, offset] : item_offsets) {
		const word item_addr{ static_cast<word>(install_addr + offset) };

		klib::Asm6502::apply_word(p_rom, item_addr - 1, 15, ROM::UseItem_JumpTable + 2 * item_id);
	}

	return next_cpu_addr;
}

void fh::HackManager::install_PushBlockScript(const fe::Config& p_config, std::vector<byte>& p_rom,
	const fh::GeneralHack& p_hack) const {
	const byte frames{ p_hack.byte_or("frames", 0x60) };
	const byte script{ p_hack.byte_or("script", 0xff) };
	const bool sound{ p_hack.bool_or("sound", true) };
	const byte sound_id{ p_hack.byte_or("sound_id", 0x0f) };
	const byte sound_frames{ p_hack.byte_or("sound_frames", 0x3f) };

	if (frames == 0)
		throw std::runtime_error("PushBlockScript: 'frames' must be in the range 1-255");
	if (script == 0xff)
		throw std::runtime_error("PushBlockScript: missing or invalid 'script' parameter");
	if (sound && (sound_frames == 0 || sound_frames >= frames))
		throw std::runtime_error("PushBlockScript: 'sound_frames' must be in the range 1 to frames-1");

	klib::Asm6502 code;

	code.lda_zp(RAM::ZP_Joy1_ButtonMask);
	code.and_imm(0b00000011);
	code.beq("@reset");

	// left or right button held
	code.lda_zp(RAM::ZP_PlayerState);
	code.and_imm(0b01000000);
	code.rol_a();
	code.rol_a();
	code.rol_a();
	// isolate direction; right=1, left=0
	code.and_imm(0b00000001);
	code.tax();
	code.lda_zp(RAM::ZP_PlayerY);
	code.sta_zp(RAM::ZP_PlayerPosArgY);
	code.lda_zp(RAM::ZP_PlayerX);
	code.clc();
	code.adc_abs_x("@delta_x");
	code.sta_zp(RAM::ZP_PlayerPosArgX);

	code.jsr(ROM::Area_ConvertPixelsToBlockPos);
	code.ldy_abs_x(RAM::ScreenBuffer);
	code.jsr(ROM::Area_GetBlockProperty);
	// is the next block of type 6, push-block?
	code.cmp_imm(0x06);
	code.bne("@reset");

	code.inc_zp(RAM::ZP_BlockPushCounter);

	if (sound) {
		code.lda_zp(RAM::ZP_BlockPushCounter);
		code.cmp_imm(sound_frames);
		code.bne("@no_sound");
		code.lda_imm(sound_id);
		code.jsr(ROM::Sound_PlayEffect);
		code.label("@no_sound");
	}

	code.lda_zp(RAM::ZP_BlockPushCounter);
	code.cmp_imm(frames);
	code.bne("@return");

	// we've pushed for the required amount of frames, call the given script
	code.lda_imm(script);
	code.jsr(cfg_word(p_config, c::ID_ROM_VANILLA_FAR_CALL));
	code.db(12);
	code.dw(ROM::IScripts_Begin - 1);

	code.label("@return");
	code.rts();

	code.label("@reset");
	code.lda_imm(0x00);
	code.sta_zp(RAM::ZP_BlockPushCounter);
	code.rts();

	code.label("@delta_x");
	code.db(0xff); // -1
	code.db(0x10);

	code.apply_hack_and_clear(p_rom, 15, ROM::CheckPushBlock);
}

namespace {
	struct FallProfile { std::vector<byte> curve; byte steer; };
	const std::map<std::string, FallProfile> FALL_PROFILES{
		{ "vanilla", { {}, 0 } },
		{ "arc",     { { 1, 1, 1, 1, 2, 2, 4, 4, 4, 4, 8 }, 1 } },
		{ "zelda2",  { { 1, 2, 3, 4, 5, 6, 7, 8 }, 2 } },
		{ "floaty",  { { 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6 }, 2 } },
		{ "moon",    { { 0, 0, 1, 1, 1, 2, 2, 2, 3, 3, 4 }, 2 } },
		// the shared feel names. first picks, in the spirit of each game rather
		// than its numbers; several share a curve for now and want tuning by play
		{ "metroid",        { { 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6 }, 2 } },
		{ "megaman",        { { 1, 2, 3, 4, 5, 6, 7, 8 }, 2 } },
		{ "castlevania",    { {}, 0 } },
		{ "ninjagaiden",    { { 1, 2, 3, 4, 5, 6, 7, 8 }, 2 } },
		{ "ghostsngoblins", { {}, 0 } },
		{ "kidicarus",      { { 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6 }, 1 } },
		{ "contra",         { { 1, 2, 3, 4, 5, 6, 7, 8 }, 2 } },
		{ "arcade",         { { 1, 2, 3, 4, 5, 6, 7, 8 }, 2 } },
	};
	constexpr std::size_t FALL_MAX_ENTRIES{ 16 };
	constexpr int FALL_MAX_STEP{ 8 };
	constexpr std::size_t FALL_SIZE_MARK{ 25 };
	constexpr std::size_t FALL_SIZE_STEP{ 27 };
	constexpr std::size_t FALL_SIZE_ARMED{ 20 };
	constexpr std::size_t FALL_SIZE_ARMED_FLAG{ 8 };
	// extended flags: flag n lives at $0101 + (n >> 3), mask 1 << (n & 7)
	constexpr word FALL_FLAG_BASE{ 0x0101 };
	constexpr byte FALL_MAX_FLAG{ 247 };
	constexpr byte FALL_NO_FLAG{ 0xff };
	constexpr std::size_t FALL_SIZE_MARK_G{ 30 };
	constexpr std::size_t FALL_SIZE_STEP_G{ 42 };

	void require_vanilla(const std::vector<byte>& p_rom, word p_cpu, std::initializer_list<byte> p_bytes,
		const char* p_what) {
		const auto off{ klib::Asm6502::get_file_offset(15, p_cpu) };
		std::size_t i{ 0 };
		for (byte b : p_bytes) {
			if (p_rom.at(off + i) != b)
				throw std::runtime_error(std::format(
					"AtlasDevFallControl: {} at ${:04x} is not vanilla (byte {} is {:02x}, expected {:02x})",
					p_what, p_cpu, i, p_rom.at(off + i), b));
			++i;
		}
	}
}

// AtlasDevFallControl: an accelerating fall curve walked by the jump phase
// byte $A6 (idle during free fall), and Left/Right steering in the air.
// Three main line splices, no RAM of its own. With kind=N every stub first
// scans the AtlasDevFrameScheduler slot bytes for N and runs the vanilla
// bytes when no slot holds it, so scripts switch the hack with
// AtlasDevArmRole N; the installer seeds a boot slot unless boot=false.
// With flag=N the same gated layout tests extended flag N instead, so
// SetFlag N and ClearFlag N switch the hack with no scheduler at all.
// The regression test pins the emitted bytes for all three shapes.
word fh::HackManager::install_AtlasDevFallControl(const fe::Config& p_config, std::vector<byte>& p_rom,
	word cpu_addr, const fh::GeneralHack& p_hack) {
	using namespace fh::afs;
	std::string profile{ p_hack.string_or("profile", "arc") };
	std::transform(profile.begin(), profile.end(), profile.begin(),
		[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	const auto it{ FALL_PROFILES.find(profile) };
	if (it == FALL_PROFILES.end())
		throw std::runtime_error(std::format("AtlasDevFallControl: unknown profile '{}'", profile));
	std::vector<byte> curve{ it->second.curve };
	byte steer{ it->second.steer };

	if (p_hack.has_param("curve")) {
		curve.clear();
		for (const auto& s : p_hack.split("curve")) {
			const int v{ klib::str::parse_numeric(s) };
			if (v < 0 || v > FALL_MAX_STEP)
				throw std::runtime_error(std::format(
					"AtlasDevFallControl: curve entry {} is outside 0..{} px", v, FALL_MAX_STEP));
			curve.push_back(static_cast<byte>(v));
		}
	}
	if (p_hack.has_param("steer")) {
		steer = p_hack.get_byte("steer");
		if (steer > 2)
			throw std::runtime_error("AtlasDevFallControl: steer must be 0, 1 or 2");
	}
	if (curve.size() > FALL_MAX_ENTRIES)
		throw std::runtime_error(std::format("AtlasDevFallControl: curve has {} entries, at most {}",
			curve.size(), FALL_MAX_ENTRIES));
	if (!curve.empty() && std::all_of(curve.begin(), curve.end(), [](byte b) { return b == 0; }))
		throw std::runtime_error("AtlasDevFallControl: every curve entry is zero, the player would never fall");
	const byte kind{ p_hack.byte_or("kind", 0) };
	const bool boot{ p_hack.bool_or("boot", true) };
	const byte flag{ p_hack.has_param("flag") ? p_hack.byte_or("flag", 0) : FALL_NO_FLAG };
	if (flag != FALL_NO_FLAG && flag > FALL_MAX_FLAG)
		throw std::runtime_error(std::format("AtlasDevFallControl: flag must be 0 to {}", FALL_MAX_FLAG));
	if (flag != FALL_NO_FLAG && kind != 0)
		throw std::runtime_error("AtlasDevFallControl: flag and kind are two runtime switches; use one");
	if (flag != FALL_NO_FLAG && p_hack.has_param("boot"))
		throw std::runtime_error("AtlasDevFallControl: boot belongs to kind; a flag install is armed by the flag");

	if (curve.empty() && steer == 0)
		return cpu_addr;
	const bool sram{ p_hack.bool_or("sram", false) };
	if (sram && !sram_state)
		throw std::runtime_error("AtlasDevFallControl: sram=true requires a rom with sram support, or the SRAM hack");

	const bool by_flag{ flag != FALL_NO_FLAG };
	const bool gated{ kind != 0 || by_flag };
	const std::size_t armed_size{ by_flag ? FALL_SIZE_ARMED_FLAG : FALL_SIZE_ARMED };
	// with sram the body runs from the shared sram code area, and bank 15
	// keeps only the hooks below.
	const word body{ sram ? sram_hack_addr() : cpu_addr };
	const word armed_addr{ body };
	const word mark_addr{ static_cast<word>(body + (gated ? armed_size : 0)) };
	const word step_addr{ static_cast<word>(mark_addr + (gated ? FALL_SIZE_MARK_G : FALL_SIZE_MARK)) };
	const word curve_addr{ static_cast<word>(step_addr + (gated ? FALL_SIZE_STEP_G : FALL_SIZE_STEP)) };
	const word steer_addr{ static_cast<word>(curve.empty()
		? (gated ? body + armed_size : body)
		: curve_addr + curve.size()) };

	// ownership checks first, so a refused install leaves the ROM byte identical
	std::size_t scheduler{ 0 };
	std::size_t arm_site{ OFF_ARM0 + 3 };
	if (gated && !by_flag) {
		const word base{ find_base(p_rom) };
		if (base == 0)
			throw std::runtime_error("AtlasDevFallControl: kind needs the AtlasDevFrameScheduler hack installed first");
		scheduler = klib::Asm6502::get_file_offset(15, base);
		if (boot) {
			const auto read_operand{ [&p_rom, scheduler](std::size_t site) {
				return static_cast<word>(p_rom[scheduler + site] | (p_rom[scheduler + site + 1] << 8));
			} };
			const word stub_target{ static_cast<word>(base + OFF_STUB) };
			constexpr std::size_t pre_sites[3]{ OFF_PRE0, OFF_PRE1, OFF_PRE2 };
			for (std::size_t i{ 0 }; i < 3; ++i)
				if (p_rom[scheduler + OFF_ARM0 + i] == kind) {
					if (read_operand(pre_sites[i]) != stub_target)
						throw std::runtime_error(std::format(
							"AtlasDevFallControl: scheduler kind {} slot has a PRE claimant", kind));
					arm_site = OFF_ARM0 + i;
					break;
				}
			if (arm_site == OFF_ARM0 + 3)
				for (std::size_t i{ 0 }; i < 3; ++i)
					if (p_rom[scheduler + OFF_ARM0 + i] == 0x00
						&& read_operand(pre_sites[i]) == stub_target) {
						arm_site = OFF_ARM0 + i;
						break;
					}
			if (arm_site == OFF_ARM0 + 3)
				throw std::runtime_error("AtlasDevFallControl: scheduler arm table has no unclaimed slot");
		}
	}
	if (!curve.empty()) {
		require_vanilla(p_rom, ROM::Player_Fall_MarkDescending, { 0xa5, 0xa4, 0x09, 0x04, 0x85, 0xa4 }, "mark site");
		require_vanilla(p_rom, ROM::Player_Fall_Step, { 0xa5, 0xa1, 0x18, 0x69, 0x08, 0x85, 0xa1 }, "step site");
	}
	if (steer != 0)
		require_vanilla(p_rom, ROM::Player_Input_AirborneGate, { 0xa5, 0xa4, 0x29, 0x05, 0xf0, 0x0f }, "airborne gate");

	klib::Asm6502 code;
	if (by_flag) {
		// armed: Z set when the flag is set (and leaves mask or 0, eor mask inverts)
		code.label("@armed");
		code.lda_abs(static_cast<word>(FALL_FLAG_BASE + (flag >> 3)));
		code.and_imm(static_cast<byte>(1 << (flag & 7)));
		code.eor_imm(static_cast<byte>(1 << (flag & 7)));
		code.rts();
	}
	else if (gated) {
		// armed: Z set when some slot holds our kind; JSR and RTS keep the flags
		code.label("@armed");
		code.lda_abs(RAM_SLOT0); code.cmp_imm(kind); code.beq("@armed_yes");
		code.lda_abs(RAM_SLOT1); code.cmp_imm(kind); code.beq("@armed_yes");
		code.lda_abs(RAM_SLOT2); code.cmp_imm(kind);
		code.label("@armed_yes"); code.rts();
	}
	if (!curve.empty()) {
		const byte last{ static_cast<byte>(curve.size() - 1) };
		// mark: the first fall frame initialises the phase; 32 means an arc ran out mid air
		if (gated) { code.jsr("@armed"); code.bne("@marked"); }
		code.lda_zp(0xa4); code.and_imm(0x04); code.bne("@marked");
		code.ldx_imm(0x00);
		code.lda_zp(0xa6); code.cmp_imm(0x20); code.bne("@reset");
		code.ldx_imm(last);
		code.label("@reset"); code.stx_zp(0xa6);
		code.label("@marked"); code.lda_zp(0xa4); code.ora_imm(0x04); code.sta_zp(0xa4); code.rts();
		// step: clamp the phase to the curve, add the entry, saturate on the last one
		if (gated) { code.jsr("@armed"); code.bne("@vanilla8"); }
		code.ldx_zp(0xa6);
		code.cpx_imm(last); code.bcc("@inrange");
		code.ldx_imm(last); code.stx_zp(0xa6);
		code.label("@inrange");
		code.lda_zp(0xa1); code.clc(); code.adc_abs_x(curve_addr); code.sta_zp(0xa1);
		code.cpx_imm(last); code.bcs("@nostep");
		code.db(0xe6); code.db(0xa6);                       // INC $A6 (no inc_zp in Asm6502)
		code.label("@nostep"); code.jmp(ROM::Player_Fall_AfterStep);
		if (gated) {
			code.label("@vanilla8");                        // the displaced vanilla bytes
			code.lda_zp(0xa1); code.clc(); code.adc_imm(0x08); code.sta_zp(0xa1);
			code.jmp(ROM::Player_Fall_AfterStep);
		}
		for (byte b : curve) code.db(b);
	}
	if (steer == 1 || (gated && steer == 2)) {
		if (gated) { code.jsr("@armed"); code.bne("@vgate"); }
		if (steer == 2) {
			code.label("@normal"); code.jmp(ROM::Player_Input_Normal);
		}
		else {
			code.lda_zp(0xa4); code.and_imm(0x05); code.beq("@normal");
			code.lda_zp(0xa4); code.bmi("@momentum");
			code.lda_zp(0x16); code.and_imm(0x03); code.bne("@normal");
			code.label("@momentum"); code.jmp(ROM::Player_Input_AirborneContinue);
			code.label("@normal"); code.jmp(ROM::Player_Input_Normal);
		}
		if (gated) {
			code.label("@vgate");                           // the vanilla gate, replicated
			code.lda_zp(0xa4); code.and_imm(0x05); code.beq("@normal");
			code.jmp(ROM::Player_Input_AirborneContinue);
		}
	}

	word next{ cpu_addr };
	if (code.size() != 0) {
		if (sram) install_sram_hack(p_rom, code);
		else next = code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 15, cpu_addr);
	}

	klib::Asm6502 hook;
	if (!curve.empty()) {
		hook.jsr(mark_addr); hook.nop(3);
		hook.apply_hack_and_clear(p_rom, 15, ROM::Player_Fall_MarkDescending);
		hook.jmp(step_addr); hook.nop(4);
		hook.apply_hack_and_clear(p_rom, 15, ROM::Player_Fall_Step);
	}
	if (steer == 1 || (gated && steer == 2)) {
		hook.jmp(steer_addr); hook.nop(3);
		hook.apply_hack_and_clear(p_rom, 15, ROM::Player_Input_AirborneGate);
	}
	else if (steer == 2) {
		hook.jmp(ROM::Player_Input_Normal); hook.nop(3);
		hook.apply_hack_and_clear(p_rom, 15, ROM::Player_Input_AirborneGate);
	}
	if (gated && boot)
		p_rom[scheduler + arm_site] = kind;
	return next;
}

// orchestrator for per-bank hack injection
fh::GeneralHackUsage fh::HackManager::install_general_hacks(const fe::Config& p_config, std::vector<byte>& p_rom, byte p_bank,
	std::size_t p_cpu_addr_start, std::size_t p_cpu_addr_end, const std::vector<GeneralHack>& p_hacks,
	const fe::Game* p_game) {
	if (p_hacks.empty() && !requires_script_runtime(p_bank))
		return {};

	bool enemy_hud{ false };
	for (const auto& hack : p_hacks) {
		if (hack.get_type() == GeneralHackLib::AtlasDevEnemyHud && hack.string_or("mode", "") != "vanilla")
			enemy_hud = true;
		if (enemy_hud && hack.get_type() == GeneralHackLib::AtlasDevEnemyStats)
			throw std::runtime_error("AtlasDevEnemyHud: list AtlasDevEnemyStats before the HUD");
	}

	std::size_t crown_count{ 0 };
	bool ladder_exit{ false };
	bool jump_buffer{ false };
	for (const auto& hack : p_hacks) {
		if (hack.get_type() == GeneralHackLib::AtlasDevLadderCrown) {
			++crown_count;
			ladder_exit = ladder_exit || hack.string_or("mode", "crown") != "vanilla";
		}
	}
	if (crown_count > 1)
		throw std::runtime_error("AtlasDevLadderCrown: only one entry is allowed");
	// Crown checks retail continuations before companions install their hooks.
	// Move only Crown; all existing hacks retain their own relative order.
	auto ordered{ p_hacks };
	if (ladder_exit) {
		for (const auto& hack : p_hacks)
			if (hack.get_type() == GeneralHackLib::AtlasDevJumpControl)
				jump_buffer = jump_buffer || hack.byte_or("buffer", 5) != 0;
		const auto crown{ std::find_if(ordered.begin(), ordered.end(), [](const auto& hack) {
			return hack.get_type() == GeneralHackLib::AtlasDevLadderCrown;
		}) };
		std::rotate(ordered.begin(), crown, std::next(crown));
	}

	std::size_t cpu_window_start{ 0 };
	std::size_t cpu_window_end{ 0 };
	switch (p_bank) {
	case 12:
	case 14:
		cpu_window_start = 0x8000;
		cpu_window_end = 0xc000;
		break;
	case 15:
		cpu_window_start = 0xc000;
		cpu_window_end = 0x10000;
		break;
	default:
		throw std::runtime_error(std::format(
			"Unsupported general-hack PRG bank {}", p_bank));
	}

	if (p_cpu_addr_start < cpu_window_start
		|| p_cpu_addr_start > 0xffff
		|| p_cpu_addr_end > cpu_window_end
		|| p_cpu_addr_start > p_cpu_addr_end)
		throw std::runtime_error("Invalid general-hack CPU range");

	// Work transactionally: a rejected installer or a final capacity failure
	// must not leave a partially modified ROM in memory.
	std::vector<byte> patched_rom{ p_rom };
	// TODO: Throw if cpu range is invalid but that would be a config error
	const word cpu_start{ static_cast<word>(p_cpu_addr_start) };
	word cpu_addr{ cpu_start };

	// install runtime required by opcodes, if any
	cpu_addr = install_script_runtime_dependencies(p_config, patched_rom, p_bank, cpu_addr);
	if (cpu_addr < cpu_start)
		throw std::runtime_error(std::format("Script runtime address wrapped in bank {}", p_bank));
	if (static_cast<std::size_t>(cpu_addr) > p_cpu_addr_end)
		throw std::runtime_error(std::format("Script runtime overflow in bank {}", p_bank));

	for (const auto& hack : ordered) {
		const word previous_cpu_addr{ cpu_addr };
		switch (hack.get_type()) {
		case fh::GeneralHackLib::KillSwitch:
			cpu_addr = install_KillSwitch(p_config, patched_rom, p_bank, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::SameWorldTransPal2Mus:
			cpu_addr = install_SameWorldTransPal2Mus(p_config, patched_rom, p_bank, cpu_addr,
				hack, p_game && p_game->m_sw_door_type == fe::SameWorldDoorType::Randumizer_0_30);
			break;
		case fh::GeneralHackLib::OtherWorldTransPal2Mus:
			cpu_addr = install_OtherWorldTransPal2Mus(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::FogRules:
			cpu_addr = install_FogRules(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::DynamicTilesets:
			cpu_addr = install_DynamicTilesets(p_config, patched_rom, p_bank, cpu_addr, hack, p_game);
			break;
		case fh::GeneralHackLib::ItemPickupScripts:
			cpu_addr = install_ItemPickupScripts(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::PoisonPickup:
			install_PoisonPickup(p_config, patched_rom, hack);
			break;
		case fh::GeneralHackLib::TextSpeed:
			cpu_addr = install_TextSpeed(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::SRAM:
			install_SRAM(p_config, patched_rom, hack);
			break;
		case fh::GeneralHackLib::BugFixes:
			install_BugFixes(p_config, patched_rom, hack);
			break;
		case fh::GeneralHackLib::Misc:
			cpu_addr = install_Misc(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::PermaDoors:
			cpu_addr = install_PermaDoors(p_config, patched_rom, cpu_addr, hack, p_game);
			break;
		case fh::GeneralHackLib::ItemScripts:
			cpu_addr = install_ItemScripts(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasExpPlungeAttack: {
			const byte damage{ hack.byte_or("damage", 3) };
			if (damage < 2 || damage > 8)
				throw std::runtime_error("AtlasExpPlungeAttack: damage must be 2 to 8");
			constexpr word hit{ 0x8894 };
			const auto pos{ klib::Asm6502::get_file_offset(p_bank, hit) };
			if (patched_rom.at(pos) != 0x38 || patched_rom.at(pos + 1) != 0xe5 || patched_rom.at(pos + 2) != RAM::ZP_Temp00)
				throw std::runtime_error("AtlasExpPlungeAttack: unexpected weapon hit in ROM");

			// keep the enemy's hp while we multiply the damage after equipment bonuses
			klib::Asm6502 code;
			code.pha();
			code.lda_zp(RAM::ZP_PlayerState);
			code.and_imm(4);
			code.beq("subtract");
			code.lda_zp(RAM::ZP_Temp00);
			for (byte i{ 1 }; i < damage; ++i) {
				code.clc();
				code.adc_zp(RAM::ZP_Temp00);
				code.bcs("cap");
			}
			code.bcc("save");
			code.label("cap");
			code.lda_imm(255);
			code.label("save");
			code.sta_zp(RAM::ZP_Temp00);
			code.label("subtract");
			code.pla();
			code.sec();
			code.sbc_zp(RAM::ZP_Temp00);
			code.rts();

			word target{ cpu_addr };
			if (hack.bool_or("sram", false))
				target = install_sram_hack(patched_rom, code);
			else
				cpu_addr = code.apply_hack_and_clear_get_next_cpu_addr(patched_rom, p_bank, cpu_addr);
			code.jsr(target);
			code.apply_hack_and_clear(patched_rom, p_bank, hit);
			break;
		}
		case fh::GeneralHackLib::AtlasExpPlungePause: {
			const byte holds{ hack.byte_or("holds", 8) };
			if (holds < 1 || holds > 30)
				throw std::runtime_error("AtlasExpPlungePause: holds must be 1 to 30");
			constexpr word hit{ 0x886c };
			const auto pos{ klib::Asm6502::get_file_offset(p_bank, hit) };
			if (patched_rom.at(pos) != 0xac || klib::Asm6502::read_word(patched_rom, pos + 1) != RAM::LiveWeapon)
				throw std::runtime_error("AtlasExpPlungePause: unexpected weapon hit in ROM");

			// we can count in y since the hit loads the weapon into it next
			klib::Asm6502 code;
			code.lda_zp(RAM::ZP_PlayerState);
			code.and_imm(4);
			code.beq("weapon");
			code.ldy_imm(holds);
			code.label("wait");
			code.jsr(ROM::WaitForInterrupt);
			code.dey();
			code.bne("wait");
			code.label("weapon");
			code.ldy_abs(RAM::LiveWeapon);
			code.rts();

			word target{ cpu_addr };
			if (hack.bool_or("sram", false))
				target = install_sram_hack(patched_rom, code);
			else
				cpu_addr = code.apply_hack_and_clear_get_next_cpu_addr(patched_rom, p_bank, cpu_addr);
			code.jsr(target);
			code.apply_hack_and_clear(patched_rom, p_bank, hit);
			break;
		}
		case fh::GeneralHackLib::AtlasExpPlungeGlint: {
			const byte after{ hack.byte_or("after", 3) }, palette{ hack.byte_or("palette", 1) }, tile{ hack.byte_or("tile", 0x42) };
			if (after > 60 || palette > 3 || (tile & 1))
				throw std::runtime_error("AtlasExpPlungeGlint: use after 0 to 60, palette 0 to 3 and an even tile");
			constexpr word draw{ 0xb867 }, age{ 0x04f7 };
			if (has_project_hack(GeneralHackLib::AtlasDevGhostTrail))
				throw std::runtime_error("AtlasExpPlungeGlint and AtlasDevGhostTrail both use $04f7");
			const auto pos{ klib::Asm6502::get_file_offset(p_bank, draw) };
			if (patched_rom.at(pos) != 0xae || klib::Asm6502::read_word(patched_rom, pos + 1) != RAM::LiveWeapon)
				throw std::runtime_error("AtlasExpPlungeGlint: unexpected weapon draw in ROM");

			klib::Asm6502 code;
			code.lda_zp(RAM::ZP_PlayerState); code.and_imm(4); code.bne("fall");
			code.sta_abs(age); code.beq("weapon");
			code.label("fall"); code.lda_abs(age); code.cmp_imm(after); code.bcs("blade");
			code.inc_abs(age); code.bne("weapon");
			code.label("blade"); code.lda_zp(0x39); code.bne("weapon");
			code.ldy_abs(RAM::LiveWeapon); code.bit_zp(RAM::ZP_PlayerState); code.bpl("tip");
			code.lda_zp(RAM::ZP_PlayerAttackPhase); code.cmp_imm(2); code.bne("weapon"); code.ldy_imm(4);
			code.label("tip"); code.lda_zp(RAM::ZP_Sprites_SpriteSlot); code.asl_a(); code.asl_a();
			code.eor_zp(RAM::ZP_Sprites_StartSlotRange); code.tax();
			code.lda_zp(RAM::ZP_PlayerX); code.sec(); code.sbc_zp(RAM::ZP_PPU_ScrollX);
			code.bit_zp(RAM::ZP_PlayerState); code.bvc("left");
			code.clc(); code.adc_abs_y("right"); code.bcc("place"); code.bcs("weapon");
			code.label("left"); code.sec(); code.sbc_abs_y("mirror"); code.bcc("weapon");
			code.label("place"); code.cmp_imm(249); code.bcs("weapon"); code.sta_abs_x(RAM::SPRITE0_X);
			code.lda_zp(RAM::ZP_PlayerY); code.adc_abs_y("height"); code.bcs("weapon");
			code.sta_abs_x(RAM::SPRITE0_Y);
			code.lda_zp(RAM::ZP_FrameCounter); code.and_imm(4); code.lsr_a(); code.lsr_a();
			code.ora_imm(tile); code.sta_abs_x(RAM::SPRITE0_TILE);
			code.lda_imm(palette); code.sta_abs_x(RAM::SPRITE0_ATTRS);
			code.jsr(ROM::Sprites_IncNextSpriteSlot);
			code.label("weapon"); code.ldx_abs(RAM::LiveWeapon); code.rts();
			// the four raised blades share the fifth position when swung out
			code.label("right"); for (byte x : { 19, 19, 26, 26, 28 }) code.db(x);
			code.label("mirror"); for (byte x : { 11, 11, 18, 18, 20 }) code.db(x);
			code.label("height"); for (byte y : { 36, 28, 28, 29, 36 }) code.db(y);

			word target{ cpu_addr };
			if (hack.bool_or("sram", false))
				target = install_sram_hack(patched_rom, code);
			else
				cpu_addr = code.apply_hack_and_clear_get_next_cpu_addr(patched_rom, p_bank, cpu_addr);
			code.jsr(target);
			code.apply_hack_and_clear(patched_rom, p_bank, draw);
			break;
		}
		case fh::GeneralHackLib::AtlasExpPlungeShake: {
			const byte pixels{ hack.byte_or("pixels", 4) };
			if (pixels != 2 && pixels != 4)
				throw std::runtime_error("AtlasExpPlungeShake: pixels must be 2 or 4");
			constexpr word hit{ 0x8864 }, draw{ 0x8bef };
			constexpr byte marked{ RAM::ZP_2e }, draw_x{ 0x27 };
			const auto pos{ klib::Asm6502::get_file_offset(p_bank, hit) };
			if (patched_rom.at(pos) != 0x9d || klib::Asm6502::read_word(patched_rom, pos + 1) != RAM::EntityFlags ||
				klib::Asm6502::read_word(patched_rom, p_bank, draw) != 0xbab5 ||
				klib::Asm6502::read_word(patched_rom, p_bank, draw + 2) != 0x2785)
				throw std::runtime_error("AtlasExpPlungeShake: unexpected weapon hit or sprite draw in ROM");

			// one bit per slot so a swing can shake more than one enemy
			klib::Asm6502 code;
			code.sta_abs_x(RAM::EntityFlags);
			code.lda_zp(RAM::ZP_PlayerState); code.and_imm(4); code.beq("clear");
			code.lda_abs_x("bit"); code.ora_zp(marked); code.sta_zp(marked); code.rts();
			code.label("clear"); code.lda_abs_x("bit"); code.eor_imm(0xff);
			code.and_zp(marked); code.sta_zp(marked); code.rts();

			code.label("draw"); code.lda_zp(marked); code.and_abs_x("bit"); code.beq("normal");
			code.lda_abs_x(RAM::EntityHitStun); code.beq("end");
			code.lsr_a(); code.bcs("normal");
			code.lda_zp_x(RAM::ZP_EntityX); code.adc_imm(pixels); code.bcc("store"); code.bcs("normal");
			code.label("end"); code.jsr("clear");
			code.label("normal"); code.lda_zp_x(RAM::ZP_EntityX);
			code.label("store"); code.sta_zp(draw_x); code.rts();
			code.label("bit");
			for (unsigned i{ 0 }; i < 8; ++i) code.db(1 << i);

			const bool sram{ hack.bool_or("sram", false) };
			const word target{ sram ? sram_hack_addr() : cpu_addr };
			const word shake{ code.label_addr("draw", target) };
			if (sram)
				install_sram_hack(patched_rom, code);
			else
				cpu_addr = code.apply_hack_and_clear_get_next_cpu_addr(patched_rom, p_bank, cpu_addr);
			code.jsr(target);
			code.apply_hack_and_clear(patched_rom, p_bank, hit);
			code.jsr(shake); code.nop();
			code.apply_hack_and_clear(patched_rom, p_bank, draw);
			break;
		}
		case fh::GeneralHackLib::FastStart:
			cpu_addr = install_FastStart(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::QuestFlagItemDrops:
			cpu_addr = install_QuestFlagItemDrops(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::FlexibleItems:
			cpu_addr = install_FlexibleItems(p_config, patched_rom, p_bank, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::BossLockedItems:
			cpu_addr = install_BossLockedItems(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::ConditionalScript:
			cpu_addr = install_ConditionalScript(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::OintmentFix:
			cpu_addr = install_OintmentFix(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::EnemyScripts:
			cpu_addr = install_EnemyScripts(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::ItemSpriteBehavior:
			cpu_addr = install_ItemSpriteBehavior(p_config, patched_rom, p_bank, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::ManaBurn:
			cpu_addr = install_ManaBurn(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::MagicResistance:
			cpu_addr = install_MagicResistance(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::FlagDoorRequirements:
			cpu_addr = install_FlagDoorRequirements(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::BuildingScreenConfig:
			cpu_addr = install_BuildingScreenConfig(p_config, patched_rom, cpu_addr, hack, p_game);
			break;
		case fh::GeneralHackLib::StageDoorDirection:
			cpu_addr = install_StageDoorDirection(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::PushBlockScript:
			install_PushBlockScript(p_config, patched_rom, hack);
			break;
		case fh::GeneralHackLib::ExtraTitleScreenChr:
			cpu_addr = install_ExtraTitleScreenChr(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevFrameScheduler:
			cpu_addr = install_AtlasDevFrameScheduler(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevDayNightCycle:
			cpu_addr = install_AtlasDevDayNightCycle(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevInfectedTint:
			cpu_addr = install_AtlasDevInfectedTint(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevTimeOfDay:
			cpu_addr = install_AtlasDevTimeOfDay(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevStatusWard:
			cpu_addr = install_AtlasDevStatusWard(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevSmartKeys:
			cpu_addr = install_AtlasDevSmartKeys(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevEnemyStats:
			cpu_addr = install_AtlasDevEnemyStats(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevEnemyHud:
			cpu_addr = install_AtlasDevEnemyHud(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevCombatFeel:
			cpu_addr = install_AtlasDevCombatFeel(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevSmartMattock:
			cpu_addr = install_AtlasDevSmartMattock(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevJumpControl:
			cpu_addr = install_AtlasDevJumpControl(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevLadderControl:
			cpu_addr = install_AtlasDevLadderControl(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevSpriteSpeed:
			if (p_bank != 15)
				throw std::runtime_error("AtlasDevSpriteSpeed: requires PRG bank 15");
			cpu_addr = install_AtlasDevSpriteSpeed(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevPpuDrainUnroll:
			if (p_bank != 15)
				throw std::runtime_error("AtlasDevPpuDrainUnroll: requires PRG bank 15");
			cpu_addr = install_AtlasDevPpuDrainUnroll(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevQueueLess:
			if (p_bank != 15)
				throw std::runtime_error("AtlasDevQueueLess: requires PRG bank 15");
			cpu_addr = install_AtlasDevQueueLess(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasExpRoomPages: {
			const std::string name{ "AtlasExpRoomPages" };
			const byte pages{ hack.byte_or("pages", 4) };
			if (pages < 1 || pages > 4) throw std::runtime_error(name + ": pages must be 1 to 4");
			auto check = [&](word addr, std::initializer_list<byte> bytes) {
				const auto off{ klib::Asm6502::get_file_offset(15, addr) };
				if (off + bytes.size() > patched_rom.size() || !std::equal(bytes.begin(), bytes.end(), patched_rom.begin() + off))
					throw std::runtime_error(std::format("{}: unexpected code at ${:04x}", name, addr));
			};
			check(0xc95a, { 0x4c, 0x6a, 0xda });
			check(0xd208, { 0xa9, 0, 0x85, 0x5e, 0x85, 0x5d, 0x85, 0x5f });
			check(0xd24d, { 0xa2, 0xf0, 0xa9, 0, 0x9d, 0, 6, 0xe8, 0xd0, 0xfa, 0x60 });
			if (p_bank != 15 || fe::ROM_Manager::is_sram_enabled(p_rom)
				|| (p_rom.size() == fe::nc::EXPANDED_ROM_SIZE && !p_config.boolean_or(fe::c::ID_DUPLICATE_STATIC_BANK, false))
				|| (!sram_state && (p_rom[7] & 12) == 8 && p_rom[10] && p_rom[10] != 7))
				throw std::runtime_error(name + ": needs a stock loader and free cartridge RAM");
			if (!sram_state && (p_rom[7] & 12) == 8) patched_rom[10] = 7;
			const word size = 256 * pages + 16;
			const word base{ sram_state ? reserve_sram_top(size) : word(0x8000 - size) };
			const word low = base + pages * 256, high = low + 4, bank = low + 8, next = low + 12;
			constexpr byte ptr{ RAM::ZP_Temp08 };
			klib::Asm6502 a, hook;
			a.lda_imm(0xff);
			for (byte i = 0; i < pages; ++i) a.sta_abs(bank + i);
			a.lda_imm(0); a.sta_abs(next); a.lda_imm(0xa6); a.sta_abs(next + 1); a.jmp(0xda6a);
			a.label("lookup"); a.lda_abs(next + 1); a.cmp_imm(0xa6); a.bne("stock");
			a.ldx_abs(next); a.cpx_imm(pages); a.bcc("ready");
			a.label("stock"); a.lda_imm(0); a.sta_zp(0x5e); a.jmp(0xd20c);
			// the same room number can point to different data in another bank
			a.label("ready"); a.ldx_imm(pages - 1);
			a.label("probe"); a.lda_zp(ptr); a.cmp_abs_x(low); a.bne("skip");
			a.lda_zp(ptr + 1); a.cmp_abs_x(high); a.bne("skip");
			a.lda_abs(RAM::CurrentROMBank); a.cmp_abs_x(bank); a.beq("hit");
			a.label("skip"); a.dex(); a.bpl("probe");
			a.jsr("stock"); a.tya(); a.pha(); a.ldx_abs(next);
			a.inx(); a.cpx_imm(pages); a.bcc("advance"); a.ldx_imm(0);
			a.label("advance"); a.txa(); a.ldx_abs(next); a.sta_abs(next);
			a.lda_zp(ptr); a.sta_abs_x(low); a.lda_zp(ptr + 1); a.sta_abs_x(high);
			a.lda_abs(RAM::CurrentROMBank); a.sta_abs_x(bank); a.jsr("point");
			a.label("store"); a.lda_abs_y(RAM::ScreenBuffer); a.sta_ind_y(ptr); a.iny(); a.cpy_imm(0xf0); a.bne("store");
			for (byte z = 0x5c; z <= 0x60; ++z) { a.lda_zp(z); a.sta_ind_y(ptr); a.iny(); }
			a.pla(); a.sta_ind_y(ptr); a.jmp("finish");
			a.label("hit"); a.jsr("point");
			a.label("load"); a.lda_ind_y(ptr); a.sta_abs_y(RAM::ScreenBuffer); a.iny(); a.cpy_imm(0xf0); a.bne("load");
			for (byte z = 0x5c; z <= 0x60; ++z) { a.lda_ind_y(ptr); a.sta_zp(z); a.iny(); }
			a.lda_ind_y(ptr);
			a.label("finish"); a.tay(); a.lda_abs_x(low); a.sta_zp(ptr); a.lda_abs_x(high); a.sta_zp(ptr + 1); a.jmp(0xd24d);
			a.label("point"); a.lda_imm(byte(base)); a.sta_zp(ptr); a.txa(); a.clc();
			a.adc_imm(byte(base >> 8)); a.sta_zp(ptr + 1); a.ldy_imm(0); a.rts();
			const auto place{ place_hack(p_config, patched_rom, hack, name, cpu_addr, a.size(), 0) };
			hook.jmp(place.addr); hook.apply_hack_and_clear(patched_rom, 15, 0xc95a);
			hook.jmp(a.label_addr("lookup", place.addr)); hook.nop(); hook.apply_hack_and_clear(patched_rom, 15, 0xd208);
			cpu_addr = install_placed(patched_rom, a, place, cpu_addr, name);
			break;
		}
		case fh::GeneralHackLib::AtlasDevPreventTextbox:
			cpu_addr = install_AtlasDevPreventTextbox(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevFallControl:
			cpu_addr = install_AtlasDevFallControl(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevLadderCrown:
			if (p_bank != 15)
				throw std::runtime_error("AtlasDevLadderCrown: requires PRG bank 15");
			cpu_addr = install_AtlasDevLadderCrown(p_config, patched_rom, cpu_addr, hack, jump_buffer);
			break;
		case fh::GeneralHackLib::AtlasDevRunControl:
			cpu_addr = install_AtlasDevRunControl(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevSirGawaineControl:
			cpu_addr = install_AtlasDevDwarfControl(p_config, patched_rom, cpu_addr, hack, false);
			break;
		case fh::GeneralHackLib::AtlasDevWolfmanControl:
			cpu_addr = install_AtlasDevDwarfControl(p_config, patched_rom, cpu_addr, hack, true);
			break;
		case fh::GeneralHackLib::AtlasDevScreenTransition:
			cpu_addr = install_AtlasDevScreenTransition(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevFastBlink:
			cpu_addr = install_AtlasDevFastBlink(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevItemTimers:
			cpu_addr = install_AtlasDevItemTimers(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevLandingTuck:
			cpu_addr = install_AtlasDevLandingTuck(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevMaskmanControl:
			cpu_addr = install_AtlasDevMaskmanControl(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevHornetControl:
			cpu_addr = install_AtlasDevHornetControl(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevYuinaruControl:
			cpu_addr = install_AtlasDevYuinaruControl(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevBihorudaControl:
			cpu_addr = install_AtlasDevBihorudaControl(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevYareekaControl:
			cpu_addr = install_AtlasDevYareekaControl(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevRipasheikuControl:
			cpu_addr = install_AtlasDevRipasheikuControl(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevNagaControl:
			cpu_addr = install_AtlasDevNagaControl(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevPakukameControl:
			cpu_addr = install_AtlasDevPakukameControl(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevSugataControl:
			cpu_addr = install_AtlasDevSugataControl(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevGiantBeesControl:
			cpu_addr = install_AtlasDevGiantBeesControl(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevZorugeriruControl:
			cpu_addr = install_AtlasDevZorugeriruControl(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevNecronAidesControl:
			cpu_addr = install_AtlasDevNecronAidesControl(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevIshiisuControl:
			cpu_addr = install_AtlasDevIshiisuControl(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevTamazutsuControl:
			cpu_addr = install_AtlasDevTamazutsuControl(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevBorabohraControl:
			cpu_addr = install_AtlasDevBorabohraControl(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevMagmanControl:
			cpu_addr = install_AtlasDevMagmanControl(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevKingGrieveControl:
			cpu_addr = install_AtlasDevKingGrieveControl(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevNashControl:
			cpu_addr = install_AtlasDevNashControl(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevExecutionHoodControl:
			cpu_addr = install_AtlasDevExecutionHoodControl(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevShadowEuraControl:
			cpu_addr = install_AtlasDevShadowEuraControl(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevVerticalScroll:
			cpu_addr = install_AtlasDevVerticalScroll(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevFaxOptions:
			cpu_addr = install_AtlasDevFaxOptions(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevWindowFrame:
			cpu_addr = install_AtlasDevWindowFrame(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevItemBonus:
			cpu_addr = install_AtlasDevItemBonus(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevFlickerShare:
			cpu_addr = install_AtlasDevFlickerShare(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevShieldFront:
			cpu_addr = install_AtlasDevShieldFront(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevLargeGolds:
			cpu_addr = install_AtlasDevLargeGolds(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevTriggerLayer:
			cpu_addr = install_AtlasDevTriggerLayer(p_config, patched_rom, cpu_addr, hack, p_game);
			break;
		case fh::GeneralHackLib::AtlasDevNewGameWarp:
			cpu_addr = install_AtlasDevNewGameWarp(p_config, patched_rom, cpu_addr, hack, p_game);
			break;
		case fh::GeneralHackLib::AtlasDevDebugPages:
			cpu_addr = install_AtlasDevDebugPages(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevGhostTrail:
			cpu_addr = install_AtlasDevGhostTrail(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevTownsfolkPanic:
			cpu_addr = install_AtlasDevTownsfolkPanic(p_config, patched_rom, cpu_addr, hack);
			break;
		case fh::GeneralHackLib::AtlasDevBloodcasting:
			cpu_addr = install_AtlasDevBloodcasting(p_config, patched_rom, cpu_addr, hack);
			break;
		default:
			throw std::runtime_error("Unsupported general hack library routine.");
		}

		if (cpu_addr < previous_cpu_addr)
			throw std::runtime_error(std::format(
				"Hack address wrapped in bank ${:02x}", p_bank));
		if (static_cast<std::size_t>(cpu_addr) > p_cpu_addr_end)
			throw std::runtime_error(std::format("Hack overflow in bank ${:02x}", p_bank));
	}

	GeneralHackUsage usage{
		.bank_used = 0
	};

	if (p_bank == 15 && sram_state.has_value() && sram_state->sram_begin != sram_state->sram_cursor) {
		usage.sram_used = static_cast<std::size_t>(sram_state->sram_cursor - sram_state->sram_begin);
		usage.sram_available = static_cast<std::size_t>(sram_state->sram_limit - sram_state->sram_begin);

		const word sram_init_addr{ cpu_addr };

		cpu_addr = install_SRAM_Init(p_config, patched_rom, sram_init_addr,
			sram_state->rom_bank, sram_state->rom_begin, sram_state->sram_begin,
			static_cast<word>(sram_state->sram_cursor - sram_state->sram_begin));
	}

	usage.bank_used = static_cast<std::size_t>(cpu_addr) - p_cpu_addr_start;

	p_rom = std::move(patched_rom);
	return usage;
}

void fh::HackManager::validate_script_opcode_params(const ScriptLibraryEntry& p_entry) const {
	static const std::map<HackLib, std::set<std::string>> valid_params{
		{ HackLib::MsgEx,{ "sram", "copy" } },
		{ HackLib::MsgNoskipEx,{ "sram", "copy" } },
		{ HackLib::MsgPromptEx,{ "sram", "copy" } },
		{ HackLib::IfMsgPromptEx,{ "sram", "copy" } },
		{ HackLib::IfAnyEnemy,{ "sram" } },
		{ HackLib::IfAnyBoss,{ "sram" } },
		{ HackLib::IfAnyEnemyOrBoss,{ "sram" } },
		{ HackLib::SpawnEntityWithIScript,{ "sram" } },
		{ HackLib::IfAnySpriteOfType,{ "sram" } },
		{ HackLib::IfNotGetItem,{ "sram" } },
		{ HackLib::IfNotGetItemSilent,{ "sram" } },
		{ HackLib::AtlasDevWalkTo,{ "frames", "sram" } },
		{ HackLib::AtlasDevEntityWalkTo,{ "frames", "sram" } }
	};

	const auto it{ valid_params.find(p_entry.type) };

	for (const auto& [name, _] : p_entry.params.get_params()) {
		if (it == valid_params.end() || !it->second.contains(name))
			throw std::runtime_error(std::format("Unknown parameter '{}' for iScript opcode '{}'",
				name, klib::str::enum_to_string(p_entry.type)));
	}
}
