#include "HackManager.h"
#include "fe/Config.h"
#include "fe/fe_constants.h"
#include "common/klib/Asm6502.h"
#include "fh_constants.h"

#include <cstddef>
#include <algorithm>
#include <format>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

// AtlasDevWalkTo X Contact: a script walks the hero to pixel column X while
// the game runs, then goes on. the hero gets Left or Right on the pad each
// frame, so it is the stock walk.
//
// AtlasDevEntityWalkTo Slot X: the same for an npc or a monster, with its own
// walk and speed.
//
// something touched on the way would start its own script inside this one, so
// the hidden check in CurrentSprite_CheckHitPlayer becomes a call to a gate in
// bank 15 or sram. in a walk it lets only enemies, their magic and bosses
// touch, and nothing at all as a ghost. it tells a walk by the stack:
// Sprites_UpdateAll far called from bank 12, which the stock game never does.
namespace {
	namespace RAM = fh::RAM;
	namespace ROM = fh::ROM;

	constexpr byte BANK12{ 12 }, BANK14{ 14 }, BANK15{ 15 };
	// the hero never leaves the screen
	constexpr byte LEFT_EDGE{ 0x04 }, RIGHT_EDGE{ 0xec };
	constexpr byte PAD_RIGHT{ 0x01 }, PAD_LEFT{ 0x02 };
	constexpr byte GHOST{ 0 }, DEADLY{ 2 }, CONTACTS{ 3 };
	constexpr byte DEFAULT_FRAMES{ 240 };
	constexpr byte ELIXIR{ 0x08 };
	constexpr byte NO_SCROLL{ 0xff };
	constexpr byte ENEMY{ 0 }, ENEMY_MAGIC{ 6 }, BOSS{ 7 };

	// CurrentSprite_CheckHitPlayer: the hidden check, and the category read
	constexpr word HIDDEN_CALL{ 0x8914 }, CATEGORY_READ{ 0x8943 };
	constexpr word HIDDEN_CHECK{ 0xa8c8 };
	// the npc handlers' far calls of IScripts_Begin
	constexpr word NPC_TALK_CALL{ 0x898f }, NPC_TOUCH_CALL{ 0x89f9 };
	constexpr word FAR_CALL_SIZE{ 6 };

	constexpr byte MOVE_TOWARD_PLAYER{ 0 }, WALK_FORWARD{ 4 };
	constexpr byte BEHAVIOR_READY{ 0x40 }, IN_THE_AIR{ 0x04 }, FACING_RIGHT{ 0x01 };
	constexpr byte SLOTS{ 8 };
	// BScripts_LoadNextOp: ldy #0 / lda (script),y / cmp #$ff
	constexpr word LOAD_NEXT_OP{ 0xa6bc };

	const std::string NAME{ "AtlasDevWalkTo" }, ENTITY_NAME{ "AtlasDevEntityWalkTo" }, WALKS{ "AtlasDev walks" };

	struct Walker { byte entity, speed_lo, speed_hi, phase; bool enemy; };

	void require_site(const std::vector<byte>& p_rom, byte p_bank, word p_addr,
		const std::vector<byte>& p_bytes, const std::string& p_what) {
		const auto off{ klib::Asm6502::get_file_offset(p_bank, p_addr) };
		for (std::size_t i{ 0 }; i < p_bytes.size(); ++i)
			if (p_rom.at(off + i) != p_bytes[i])
				throw std::runtime_error(std::format("{}: {} at ${:04x} is not vanilla", WALKS, p_what, p_addr));
	}

	// MMC1_PopBank - 1, the return the far call pushes under its target. it
	// differs by region, so it is read from the far call's own code
	word pop_bank_return(const std::vector<byte>& p_rom, word p_far_call) {
		constexpr std::size_t SCAN{ 0x60 };
		const auto off{ klib::Asm6502::get_file_offset(BANK15, p_far_call) };
		// lda #>MMC1_PopBank / pha / lda #<MMC1_PopBank-1 / pha
		for (std::size_t i{ off }; i < off + SCAN; ++i)
			if (p_rom.at(i) == 0xa9 && p_rom.at(i + 2) == 0x48 && p_rom.at(i + 3) == 0xa9 && p_rom.at(i + 5) == 0x48)
				return static_cast<word>(p_rom.at(i + 1) << 8 | p_rom.at(i + 4));
		throw std::runtime_error(std::format("{}: the far call at ${:04x} is not vanilla", WALKS, p_far_call));
	}

	byte walk_frames(const klib::Parameters& p_params, const std::string& p_name) {
		const byte frames{ p_params.byte_or("frames", DEFAULT_FRAMES) };
		if (frames == 0)
			throw std::runtime_error(p_name + ": frames must be 1 to 255");
		return frames;
	}

	// reads X and keeps it on the screen
	void load_x(klib::Asm6502& p_code, word p_load_byte) {
		p_code.jsr(p_load_byte);
		p_code.cmp_imm(LEFT_EDGE);
		p_code.bcs("@left_ok");
		p_code.lda_imm(LEFT_EDGE);
		p_code.label("@left_ok");
		p_code.cmp_imm(RIGHT_EDGE + 1);
		p_code.bcc("@right_ok");
		p_code.lda_imm(RIGHT_EDGE);
		p_code.label("@right_ok");
	}

	// the entities that can walk, with the speed and phase of the first walk in
	// their script. enemies come first, for the hourglass check
	std::vector<Walker> read_walkers(const std::vector<byte>& p_rom, std::size_t p_count) {
		const auto rd{ [&](int addr) { return p_rom.at(klib::Asm6502::get_file_offset(BANK14, static_cast<word>(addr))); } };
		const auto rd_word{ [&](int addr) { return rd(addr) | rd(addr + 1) << 8; } };
		// what may come before the walk: behavior and its operand bytes, op and
		// its size
		const std::map<byte, int> behavior_args{ { 1, 0 }, { 3, 0 }, { 5, 0 }, { 9, 3 }, { 21, 0 } };
		const std::map<byte, int> op_size{ { 2, 2 }, { 4, 1 }, { 7, 2 } };
		std::vector<Walker> result;

		for (std::size_t entity{ 0 }; entity < p_count; ++entity) {
			int addr{ rd_word(static_cast<int>(ROM::BscriptPtrTable + 2 * entity)) };
			std::set<int> seen;
			// each behavior adds one, a jump starts again. the sprite is drawn by it
			byte phase{ 0 };
			while (addr >= 0x8000 && addr < 0xbffb && seen.insert(addr).second) {
				const byte op{ rd(addr) };
				if (op == 0) {
					++phase;
					const byte behavior{ rd(addr + 1) };
					if (behavior == MOVE_TOWARD_PLAYER || behavior == WALK_FORWARD) {
						if (rd_word(addr + 3) != 0)
							result.push_back({ static_cast<byte>(entity), rd(addr + 3), rd(addr + 4), phase,
								rd(static_cast<int>(ROM::SpriteTypeTable + entity)) == ENEMY });
						break;
					}
					const auto args{ behavior_args.find(behavior) };
					if (args == behavior_args.end())
						break;
					addr += 3 + args->second;
				}
				else if (op == 5) {
					phase = 0;
					addr = rd_word(addr + 1);
				}
				else if (const auto size{ op_size.find(op) }; size != op_size.end()) {
					if (op == 7)
						phase = rd(addr + 1);
					addr += size->second;
				}
				else
					break;
			}
		}
		std::stable_partition(result.begin(), result.end(), [](const Walker& w) { return w.enemy; });
		return result;
	}
}

// z set when a walk may run: an npc or TriggerLayer script, the hero alive and
// no scroll pending. anywhere else the game can't be run from a script
word fh::HackManager::apply_helper_WalkAllowed(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	const word pop_bank{ pop_bank_return(p_rom, cfg_word(p_config, c::ID_ROM_VANILLA_FAR_CALL)) };

	klib::Asm6502 code;
	code.lda_abs(RAM::PlayerIsDead);
	code.bne("@no");
	code.lda_zp(RAM::ZP_Screen_ScrollDirection);
	code.cmp_imm(NO_SCROLL);
	code.bne("@no");
	// above this call's return: IScripts_Begin's. the game always far calls it,
	// TriggerLayer calls it directly
	code.tsx();
	code.lda_abs_x(0x0103);
	code.cmp_imm(static_cast<byte>(pop_bank));
	code.bne("@yes");
	code.lda_abs_x(0x0104);
	code.cmp_imm(static_cast<byte>(pop_bank >> 8));
	code.bne("@yes");
	// then the caller's bank, and its return
	for (const word site : { NPC_TALK_CALL, NPC_TOUCH_CALL }) {
		const word ret{ static_cast<word>(site + FAR_CALL_SIZE - 1) };
		const std::string next{ std::format("@not_{:04x}", site) };
		code.lda_abs_x(0x0106);
		code.cmp_imm(static_cast<byte>(ret));
		code.bne(next);
		code.lda_abs_x(0x0107);
		code.cmp_imm(static_cast<byte>(ret >> 8));
		code.beq("@yes");
		code.label(next);
	}
	code.label("@no");
	code.lda_imm(0x01);
	code.rts();
	code.label("@yes");
	code.lda_imm(0x00);
	code.rts();

	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, BANK12, cpu_addr));
}

// one frame of the game: A is the pad, Y the contact. the play part of
// Game_MainLoop: the hero, its sprites, then every entity.
// z clear when a door tile switched the world or the screen
word fh::HackManager::apply_helper_WalkTick(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	const word far_call{ cfg_word(p_config, c::ID_ROM_VANILLA_FAR_CALL) };
	klib::Asm6502 code;
	const auto far14{ [&](word target) {
		code.jsr(far_call);
		code.db(BANK14);
		code.dw(static_cast<word>(target - 1));
	} };

	code.tax();
	code.lda_zp(RAM::ZP_CurrentWorld);
	code.pha();
	code.lda_zp(RAM::ZP_CurrentScreen);
	code.pha();
	// a screen load writes its tiles through the script pointer
	for (const byte zp : { RAM::ZP_ScriptOffset, RAM::ZP_ScriptAddrU, RAM::ZP_ScriptAddr }) {
		code.lda_zp(zp);
		code.pha();
	}
	code.txa();
	code.pha();
	code.tya();
	code.pha();
	// a push block never gets to its count, so it starts no script in here
	code.lda_imm(0xff);
	code.sta_zp(RAM::ZP_BlockPushCounter);
	code.jsr(ROM::WaitForNextFrame);
	code.jsr(ROM::Screen_ResetSpritesForGamePlay);
	// the real pad goes where the nmi takes its previous pad from, so a held
	// button is no new press later
	code.lda_zp(RAM::ZP_Joy1_ButtonMask);
	code.sta_zp(RAM::ZP_Joy1_PrevButtonMask);
	code.tsx();
	code.lda_abs_x(0x0102);
	code.sta_zp(RAM::ZP_Joy1_ButtonMask);
	code.sta_zp(RAM::ZP_Joy1_ChangedButtonMask);
	far14(ROM::GameLoop_UpdatePlayer);
	far14(ROM::Player_DrawShield);
	far14(ROM::Player_DrawBody);
	far14(ROM::Player_DrawWeapon);
	// the gate finds the contact right above this call
	far14(ROM::Sprites_UpdateAll);
	code.pla();
	code.pla();
	for (const byte zp : { RAM::ZP_ScriptAddr, RAM::ZP_ScriptAddrU, RAM::ZP_ScriptOffset }) {
		code.pla();
		code.sta_zp(zp);
	}
	code.pla();
	code.cmp_zp(RAM::ZP_CurrentScreen);
	code.bne("@switched");
	code.pla();
	code.cmp_zp(RAM::ZP_CurrentWorld);
	code.rts();
	code.label("@switched");
	code.pla();
	code.lda_imm(0x01);
	code.rts();

	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, BANK12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevWalkTo(const fe::Config& p_config, std::vector<byte>& p_rom,
	word cpu_addr, const klib::Parameters& p_params, word walk_allowed_addr, word walk_tick_addr) const {
	const byte frames{ walk_frames(p_params, NAME) };
	verify_combined_build(NAME);

	const word load_byte{ cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE) };
	const word end_action{ static_cast<word>(read_script_opcode_addrs(p_rom, 1).at(0) + 1) };
	klib::Asm6502 code;

	code.jsr(walk_allowed_addr);
	code.pha();                                  // 0 when the walk may run
	load_x(code, load_byte);
	code.pha();
	code.jsr(load_byte);                         // Contact
	code.cmp_imm(CONTACTS);
	code.bcc("@contact_ok");
	code.lda_imm(GHOST);
	code.label("@contact_ok");
	code.pha();
	code.tsx();
	code.lda_abs_x(0x0103);
	code.beq("@walk");
	code.jmp("@skip");
	code.label("@walk");
	code.lda_zp(RAM::ZP_Joy1_ButtonMask);
	code.sta_zp(RAM::ZP_Joy1_PrevButtonMask);
	// a talk script runs inside the sprite loop, which wants its slot back
	code.lda_abs(RAM::CurrentEntitySlot);
	code.pha();
	// a killing hit with the elixir would start its script in this one
	code.lda_abs(RAM::SpecialItemBitfield);
	code.and_imm(ELIXIR);
	code.pha();
	code.lda_abs(RAM::SpecialItemBitfield);
	code.and_imm(static_cast<byte>(~ELIXIR));
	code.sta_abs(RAM::SpecialItemBitfield);
	code.lda_imm(frames);
	code.pha();
	code.pha();                                  // room for the mercy time

	// from the stack pointer up: mercy time before the frame, frames left,
	// elixir, slot, Contact, X, allowed
	code.label("@frame");
	code.tsx();
	code.lda_zp(RAM::ZP_PlayerInvincibilityTimer);
	code.sta_abs_x(0x0101);
	code.lda_abs_x(0x0106);
	code.sec();
	code.sbc_zp(RAM::ZP_PlayerPosX);
	code.clc();
	code.adc_imm(0x01);
	code.cmp_imm(0x03);
	code.bcc("@arrived");                        // within a pixel
	code.lda_abs_x(0x0106);
	code.cmp_zp(RAM::ZP_PlayerPosX);
	code.lda_imm(PAD_RIGHT);
	code.bcs("@steer");
	code.lda_imm(PAD_LEFT);
	code.label("@steer");
	// past X in one step: the way back is not the way it went
	code.ldy_abs_x(0x0102);
	code.cpy_imm(frames);
	code.beq("@go");
	code.cmp_zp(RAM::ZP_Joy1_ButtonMask);
	code.beq("@go");
	code.label("@arrived");
	code.jmp("@done");
	code.label("@go");
	code.ldy_abs_x(0x0105);
	code.jsr(walk_tick_addr);
	code.bne("@done");                           // a door
	code.lda_zp(RAM::ZP_Screen_ScrollDirection);
	code.cmp_imm(NO_SCROLL);
	code.bne("@done");                           // a screen change
	code.tsx();
	code.ldy_abs_x(0x0105);
	code.beq("@count");                          // ghost
	// only a hit makes the mercy time go up
	code.lda_abs_x(0x0101);
	code.cmp_zp(RAM::ZP_PlayerInvincibilityTimer);
	code.bcs("@count");
	code.cpy_imm(DEADLY);
	code.beq("@done");
	code.lda_abs(RAM::PlayerHP);
	code.bne("@done");
	// hits never takes the last hp
	code.sta_abs(RAM::PlayerIsDead);
	code.lda_imm(0x01);
	code.sta_abs(RAM::PlayerHP);
	code.jsr(ROM::UI_DrawPlayerHP);
	code.jmp("@done");
	code.label("@count");
	code.dec_abs_x(0x0102);
	code.beq("@done");
	code.jmp("@frame");

	code.label("@done");
	// the real pad back
	code.lda_zp(RAM::ZP_Joy1_PrevButtonMask);
	code.sta_zp(RAM::ZP_Joy1_ButtonMask);
	code.lda_imm(0x00);
	code.sta_zp(RAM::ZP_Joy1_ChangedButtonMask);
	code.pla();
	code.pla();
	code.pla();
	code.ora_abs(RAM::SpecialItemBitfield);
	code.sta_abs(RAM::SpecialItemBitfield);
	code.pla();
	code.sta_abs(RAM::CurrentEntitySlot);
	code.pla();
	code.tay();
	code.pla();
	code.pla();
	code.cpy_imm(DEADLY);
	code.bne("@next");
	code.lda_abs(RAM::PlayerIsDead);
	code.beq("@next");
	// dead: the script ends as at End, and the stock death runs after it. with
	// the elixir, End returns into UseElixir, where the hit would have gone
	code.lda_abs(RAM::SpecialItemBitfield);
	code.and_imm(ELIXIR);
	code.beq("@end");
	code.lda_imm(0x00);
	code.sta_abs(RAM::PlayerIsDead);
	code.lda_imm((ROM::UseElixir - 1) >> 8);
	code.pha();
	code.lda_imm((ROM::UseElixir - 1) & 0xff);
	code.pha();
	code.label("@end");
	code.jmp(end_action);

	code.label("@skip");
	code.pla();
	code.pla();
	code.pla();
	code.label("@next");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, BANK12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevEntityWalkTo(const fe::Config& p_config, std::vector<byte>& p_rom,
	word cpu_addr, const klib::Parameters& p_params, word walk_allowed_addr, word walk_tick_addr) const {
	const byte frames{ walk_frames(p_params, ENTITY_NAME) };
	verify_combined_build(ENTITY_NAME);

	require_site(p_rom, BANK14, ROM::Sprites_UpdateBehavior_LDX_CurrentSpriteIndex, { 0xae,
		RAM::CurrentEntitySlot & 0xff, RAM::CurrentEntitySlot >> 8, 0xbd,
		RAM::EntityProgramLo & 0xff, RAM::EntityProgramLo >> 8 }, "Sprites_UpdateBehavior");
	require_site(p_rom, BANK14, LOAD_NEXT_OP, { 0xa0, 0x00, 0xb1, 0xca, 0xc9, 0xff }, "BScripts_LoadNextOp");
	// a walked entity's script: the $ff in that cmp, which ends a script
	constexpr word IDLE_SCRIPT{ LOAD_NEXT_OP + 5 };

	const auto walkers{ read_walkers(p_rom, p_config.constant(fe::c::ID_SPRITE_COUNT)) };
	if (walkers.empty() || walkers.size() > 0x80)
		throw std::runtime_error(ENTITY_NAME + ": 1 to 128 entities must walk");
	const auto enemies{ std::count_if(walkers.begin(), walkers.end(), [](const Walker& w) { return w.enemy; }) };

	const word load_byte{ cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE) };
	const std::vector<word> kept{ RAM::EntityOpsMode, RAM::EntityProgramLo, RAM::EntityProgramHi,
		RAM::EntityBehaviorTicks, RAM::EntitySpeedFraction, RAM::EntitySpeedWhole, RAM::EntityPhase };
	klib::Asm6502 code;

	code.jsr(walk_allowed_addr);
	code.pha();                                  // 0 when the walk may run
	code.jsr(load_byte);                         // Slot
	code.pha();
	load_x(code, load_byte);
	code.pha();
	code.tsx();
	code.lda_abs_x(0x0103);
	code.bne("@skip_far");
	code.ldy_abs_x(0x0102);
	code.cpy_imm(SLOTS);
	code.bcs("@skip_far");
	code.ldx_imm(static_cast<byte>(walkers.size() - 1));
	code.label("@find");
	code.lda_abs_x("@entities");
	code.cmp_abs_y(RAM::EntitySlotActive);
	code.beq("@found");
	code.dex();
	code.bpl("@find");
	code.label("@skip_far");
	code.jmp("@skip");

	code.label("@found");
	code.lda_zp(RAM::ZP_Joy1_ButtonMask);
	code.sta_zp(RAM::ZP_Joy1_PrevButtonMask);
	// its own script goes on after the walk
	for (const word array : kept) {
		code.lda_abs_y(array);
		code.pha();
	}
	code.lda_abs_y(RAM::EntityFlags);
	code.and_imm(BEHAVIOR_READY);
	code.pha();
	code.lda_abs(RAM::CurrentEntitySlot);
	code.pha();
	code.txa();
	code.pha();
	code.lda_imm(frames);
	code.pha();

	// from the stack pointer up: frames left, walker, the sprite loop's slot,
	// ready, the seven kept in reverse, X, Slot, allowed
	code.label("@frame");
	code.tsx();
	code.ldy_abs_x(0x010d);
	code.lda_abs_x(0x0102);
	code.tax();
	code.lda_abs_x("@entities");
	code.cmp_abs_y(RAM::EntitySlotActive);
	code.bne("@arrived");                        // it died
	code.tsx();
	code.lda_abs_y(RAM::ZP_EntityX);
	code.clc();
	code.adc_imm(0x01);
	code.sec();
	code.sbc_abs_x(0x010c);
	code.cmp_imm(0x03);
	code.bcc("@arrived");                        // within a pixel
	code.lda_abs_x(0x0101);
	code.cmp_imm(frames);
	code.beq("@go");
	// a fall turns it every frame
	code.lda_abs_y(RAM::EntityFlags);
	code.and_imm(IN_THE_AIR);
	code.bne("@go");
	// it faces away from X: it went past, or a wall turned it
	code.lda_abs_x(0x010c);
	code.cmp_abs_y(RAM::ZP_EntityX);
	code.lda_abs_y(RAM::EntityFlags);
	code.and_imm(FACING_RIGHT);
	code.bcs("@wants_right");
	code.beq("@go");
	code.label("@arrived");
	code.jmp("@done");
	code.label("@wants_right");
	code.beq("@arrived");
	code.label("@go");
	// its walk, for ever, with an empty script
	code.lda_imm(WALK_FORWARD);
	code.sta_abs_y(RAM::EntityOpsMode);
	code.lda_imm(0x00);
	code.sta_abs_y(RAM::EntityBehaviorTicks);
	code.lda_imm(IDLE_SCRIPT & 0xff);
	code.sta_abs_y(RAM::EntityProgramLo);
	code.lda_imm(IDLE_SCRIPT >> 8);
	code.sta_abs_y(RAM::EntityProgramHi);
	code.lda_abs_y(RAM::EntityFlags);
	code.and_imm(static_cast<byte>(~FACING_RIGHT));
	code.ora_imm(BEHAVIOR_READY);
	code.sta_abs_y(RAM::EntityFlags);
	code.lda_abs_x(0x010c);
	code.cmp_abs_y(RAM::ZP_EntityX);
	code.bcc("@faced");
	code.lda_abs_y(RAM::EntityFlags);
	code.ora_imm(FACING_RIGHT);
	code.sta_abs_y(RAM::EntityFlags);
	code.label("@faced");
	code.lda_abs_x(0x0102);
	code.tax();
	code.lda_abs_x("@speeds_lo");
	code.sta_abs_y(RAM::EntitySpeedFraction);
	code.lda_abs_x("@speeds_hi");
	code.sta_abs_y(RAM::EntitySpeedWhole);
	code.lda_abs_x("@phases");
	code.sta_abs_y(RAM::EntityPhase);
	// the hero stands, as a ghost
	code.lda_imm(0x00);
	code.tay();
	code.jsr(walk_tick_addr);
	code.bne("@gone");                           // another screen's entities
	// the sprite loop left it out: all frozen, or an enemy under the hourglass
	code.tsx();
	code.lda_abs(RAM::EntityUpdateFreeze);
	code.bne("@self");
	code.lda_abs(RAM::DurationHourGlass);
	code.bmi("@moved");
	code.lda_abs_x(0x0102);
	code.cmp_imm(static_cast<byte>(enemies));
	code.bcs("@moved");
	code.label("@self");
	code.lda_abs_x(0x010d);
	code.sta_abs(RAM::CurrentEntitySlot);
	code.jsr(cfg_word(p_config, c::ID_ROM_VANILLA_FAR_CALL));
	code.db(BANK14);
	code.dw(ROM::Sprites_UpdateBehavior_LDX_CurrentSpriteIndex - 1);
	code.label("@moved");
	code.lda_zp(RAM::ZP_Screen_ScrollDirection);
	code.cmp_imm(NO_SCROLL);
	code.bne("@done");                           // a screen change
	code.tsx();
	code.dec_abs_x(0x0101);
	code.beq("@done");
	code.jmp("@frame");

	code.label("@done");
	code.tsx();
	code.ldy_abs_x(0x010d);
	code.lda_abs_x(0x0102);
	code.tax();
	code.lda_abs_x("@entities");
	code.cmp_abs_y(RAM::EntitySlotActive);
	code.bne("@gone");
	code.tsx();
	code.lda_abs_y(RAM::EntityFlags);
	code.and_imm(static_cast<byte>(~BEHAVIOR_READY));
	code.ora_abs_x(0x0104);
	code.sta_abs_y(RAM::EntityFlags);
	word at{ 0x010b };
	for (const word array : kept) {
		code.lda_abs_x(at--);
		code.sta_abs_y(array);
	}
	code.label("@gone");
	code.lda_zp(RAM::ZP_Joy1_PrevButtonMask);
	code.sta_zp(RAM::ZP_Joy1_ButtonMask);
	code.lda_imm(0x00);
	code.sta_zp(RAM::ZP_Joy1_ChangedButtonMask);
	code.pla();
	code.pla();
	code.pla();
	code.sta_abs(RAM::CurrentEntitySlot);
	code.pla();
	for (std::size_t i{ 0 }; i < kept.size(); ++i)
		code.pla();
	code.label("@skip");
	code.pla();
	code.pla();
	code.pla();
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	code.label("@entities");
	for (const auto& walker : walkers)
		code.db(walker.entity);
	code.label("@speeds_lo");
	for (const auto& walker : walkers)
		code.db(walker.speed_lo);
	code.label("@speeds_hi");
	for (const auto& walker : walkers)
		code.db(walker.speed_hi);
	code.label("@phases");
	for (const auto& walker : walkers)
		code.db(walker.phase);

	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, BANK12, cpu_addr));
}

// the gate, in the hack pass
word fh::HackManager::install_walk_gate(const fe::Config& p_config, std::vector<byte>& p_rom,
	word cpu_addr, const klib::Parameters& p_params) {
	const word far_call{ cfg_word(p_config, c::ID_ROM_VANILLA_FAR_CALL) };
	const word pop_bank{ pop_bank_return(p_rom, far_call) };

	require_site(p_rom, BANK14, HIDDEN_CALL, { 0x20, HIDDEN_CHECK & 0xff, HIDDEN_CHECK >> 8, 0xd0 },
		"the hidden check");
	require_site(p_rom, BANK14, CATEGORY_READ, { 0xbc, RAM::EntitySlotActive & 0xff,
		RAM::EntitySlotActive >> 8, 0xb9 }, "the category read");
	for (const word site : { NPC_TALK_CALL, NPC_TOUCH_CALL })
		require_site(p_rom, BANK14, site, { 0x20, static_cast<byte>(far_call), static_cast<byte>(far_call >> 8),
			BANK12, (ROM::IScripts_Begin - 1) & 0xff, (ROM::IScripts_Begin - 1) >> 8 }, "the npc script call");
	const word categories{ klib::Asm6502::read_word(p_rom, BANK14, CATEGORY_READ + 4) };

	// z set lets the sprite touch the hero
	klib::Asm6502 code;
	code.jsr(HIDDEN_CHECK);
	code.bne("@done");
	code.txa();
	code.pha();
	code.tsx();
	// from the slot up: the returns of the two calls that led here, the far
	// call's PopBank and bank, the tick's return, the contact
	code.lda_abs_x(0x0106);
	code.cmp_imm(static_cast<byte>(pop_bank));
	code.bne("@touch");
	code.lda_abs_x(0x0107);
	code.cmp_imm(static_cast<byte>(pop_bank >> 8));
	code.bne("@touch");
	code.lda_abs_x(0x0108);
	code.cmp_imm(BANK12);
	code.bne("@touch");
	code.lda_abs_x(0x010b);
	code.beq("@apart");                          // ghost
	code.pla();
	code.tax();
	code.pha();
	code.ldy_abs_x(RAM::EntitySlotActive);
	code.lda_abs_y(categories);
	for (const byte category : { ENEMY, ENEMY_MAGIC, BOSS }) {
		code.cmp_imm(category);
		code.beq("@touch");
	}
	code.label("@apart");
	code.pla();
	code.tax();
	code.lda_imm(0x01);
	code.rts();
	code.label("@touch");
	code.pla();
	code.tax();
	code.lda_imm(0x00);
	code.label("@done");
	code.rts();

	const auto place{ place_hack(p_config, p_rom, p_params, WALKS, cpu_addr, code.size(), 0) };
	cpu_addr = install_placed(p_rom, code, place, cpu_addr, WALKS);
	code.jsr(place.addr);
	code.apply_hack_and_clear(p_rom, BANK14, HIDDEN_CALL);
	return cpu_addr;
}
