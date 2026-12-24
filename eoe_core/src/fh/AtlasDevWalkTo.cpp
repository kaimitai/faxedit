#include "HackManager.h"
#include "fe/Config.h"
#include "common/klib/Asm6502.h"
#include "fh_constants.h"

#include <cstddef>
#include <format>
#include <stdexcept>
#include <string>
#include <vector>

// AtlasDevWalkTo X Contact: a script walks the hero to pixel column X while
// the game runs, then goes on. the hero gets Left or Right on the pad each
// frame, so it is the stock walk.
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

	const std::string NAME{ "AtlasDevWalkTo" };

	void require_site(const std::vector<byte>& p_rom, byte p_bank, word p_addr,
		const std::vector<byte>& p_bytes, const std::string& p_what) {
		const auto off{ klib::Asm6502::get_file_offset(p_bank, p_addr) };
		for (std::size_t i{ 0 }; i < p_bytes.size(); ++i)
			if (p_rom.at(off + i) != p_bytes[i])
				throw std::runtime_error(std::format("{}: {} at ${:04x} is not vanilla", NAME, p_what, p_addr));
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
		throw std::runtime_error(std::format("{}: the far call at ${:04x} is not vanilla", NAME, p_far_call));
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
	const byte frames{ p_params.byte_or("frames", DEFAULT_FRAMES) };
	if (frames == 0)
		throw std::runtime_error(NAME + ": frames must be 1 to 255");
	verify_combined_build(NAME);

	const word load_byte{ cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE) };
	const word end_action{ static_cast<word>(read_script_opcode_addrs(p_rom, 1).at(0) + 1) };
	klib::Asm6502 code;

	code.jsr(walk_allowed_addr);
	code.pha();                                  // 0 when the walk may run
	code.jsr(load_byte);                         // X
	code.cmp_imm(LEFT_EDGE);
	code.bcs("@left_ok");
	code.lda_imm(LEFT_EDGE);
	code.label("@left_ok");
	code.cmp_imm(RIGHT_EDGE + 1);
	code.bcc("@right_ok");
	code.lda_imm(RIGHT_EDGE);
	code.label("@right_ok");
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

	const auto place{ place_hack(p_config, p_rom, p_params, NAME, cpu_addr, code.size(), 0) };
	cpu_addr = install_placed(p_rom, code, place, cpu_addr, NAME);
	code.jsr(place.addr);
	code.apply_hack_and_clear(p_rom, BANK14, HIDDEN_CALL);
	return cpu_addr;
}
