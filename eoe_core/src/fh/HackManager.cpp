#include "HackManager.h"
#include "AtlasDevFrameScheduler.h"
#include "fh_constants.h"
#include "fe/fe_constants.h"
#include "fe/nes_constants.h"
#include "fe/ROM_Manager.h"
#include "fm/fm_util.h"
#include "common/klib/Asm6502.h"
#include "common/klib/Kstring.h"
#include <algorithm>
#include <cassert>
#include <set>
#include <stdexcept>

fh::HackManager::HackManager(void) :
	m_combined_build{ false }
{
}

bool fh::HackManager::is_combined_build(void) const {
	return m_combined_build;
}

fh::HackManager fh::HackManager::create(const fe::Config& p_config, const std::vector<byte>& p_rom,
	bool p_combined_build) {
	HackManager hack_mgr;
	hack_mgr.m_combined_build = p_combined_build;
	const auto general_hacks{ fh::parse_general_hacks(p_config.string_or_empty(fe::c::ID_GENERAL_HACKS)) };
	hack_mgr.set_project_hacks(general_hacks);

	if (fe::ROM_Manager::is_sram_enabled(p_rom) || hack_mgr.has_project_hack(GeneralHackLib::SRAM))
		hack_mgr.init_sram_state(p_config);

	return hack_mgr;
}

void fh::HackManager::init_sram_state(const fe::Config& p_config) {
	const word sram_addr{ get_SRAM_savefile_end_addr() };
	const word rom_addr{ cfg_word(p_config, c::ID_SRAM_CODE_ADDR) };

	sram_state = SramState{
		.rom_bank = cfg_byte(p_config, c::ID_SRAM_CODE_BANK),
		.rom_begin = rom_addr,
		.rom_cursor = rom_addr,
		.sram_begin = sram_addr,
		.sram_cursor = sram_addr
	};
}

word fh::HackManager::install_sram_hack(std::vector<byte>& p_rom, klib::Asm6502& p_code) {
	if (!sram_state)
		throw std::runtime_error("SRAM state not initialized");

	auto& state{ *sram_state };

	const word runtime_addr{ state.sram_cursor };

	if (static_cast<std::size_t>(state.sram_cursor) + p_code.size() > state.sram_limit)
		throw std::runtime_error("SRAM overflow when installing asm routine");

	const std::size_t rom_end{ state.rom_bank == 15 || state.rom_bank == 31 ? 0x10000u : 0xc000u };
	if (static_cast<std::size_t>(state.rom_cursor) + p_code.size() > rom_end)
		throw std::runtime_error("ROM bank overflow when installing SRAM asm routine");

	const std::size_t size{ p_code.apply_hack_and_clear_relocated(p_rom, state.rom_bank,
		state.rom_cursor, state.sram_cursor) };

	state.rom_cursor += static_cast<word>(size);
	state.sram_cursor += static_cast<word>(size);

	return runtime_addr;
}

word fh::HackManager::sram_hack_addr() const {
	if (!sram_state)
		throw std::runtime_error("SRAM state not initialized");
	return sram_state->sram_cursor;
}

word fh::HackManager::reserve_sram_top(std::size_t p_size) {
	if (!sram_state)
		throw std::runtime_error("SRAM state not initialized");
	auto& state{ *sram_state };
	if (state.sram_cursor + p_size > state.sram_limit)
		throw std::runtime_error("SRAM overflow when reserving a block");
	state.sram_limit = static_cast<word>(state.sram_limit - p_size);
	return state.sram_limit;
}

namespace {

	bool requires_banked_strings(fh::HackLib p_type) {
		switch (p_type) {
		case fh::HackLib::MsgEx:
		case fh::HackLib::MsgNoskipEx:
		case fh::HackLib::MsgPromptEx:
		case fh::HackLib::IfMsgPromptEx:
			return true;
		default:
			return false;
		}
	}

}

// TODO: consider making table-driven if it becomes large enough
bool fh::HackManager::requires_script_runtime(byte p_bank) const {
	switch (p_bank) {
	case 12:
		return requires_runtime(c::REQ_SCRIPT_VAR_RESET);
	case 14:
		return false;
	case 15:
		return has_script_opcode(HackLib::AtlasDevWalkTo) || has_script_opcode(HackLib::AtlasDevEntityWalkTo)
			|| std::any_of(m_project_opcodes.begin(),
			m_project_opcodes.end(),
			[](const auto& entry) {
				return requires_banked_strings(entry.type);
			});
	default:
		return false;
	}
}

// reads the next script operand as a flag number, stores the byte number (relative to start of flags block)
// in X, and the bit number (0-7) in that byte in Y
word fh::HackManager::apply_helper_DecodeScriptFlag(const fe::Config& p_config, std::vector<byte>& p_rom,
	word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = flag no

	code.pha(); // save original flag
	code.lsr_a(3); // A = flag no / 8
	code.tax(); // X = byte index

	code.pla();
	code.and_imm(0x07); // A = bit number
	code.tay();

	code.rts();

	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// reads the next script operand as a quest flag number (0-7)
// and stores the corresponding bit number in Y
word fh::HackManager::apply_helper_DecodeQuestFlag(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = quest flag no
	code.and_imm(0x07); // A = bit number
	code.tay();

	code.rts();

	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// if A equals the operand, jump - otherwise continue script execution
word fh::HackManager::apply_helper_IfAEquals(const fe::Config& p_config, std::vector<byte>& p_rom,
	word cpu_addr) const {
	klib::Asm6502 code;

	code.pha();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = operand (comparison value)
	code.sta_zp(RAM::ZP_Temp07);
	code.pla();
	code.cmp_zp(RAM::ZP_Temp07);
	code.beq("@equal");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));

	code.label("@equal");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// if min <= A <= max, jump - otherwise continue script execution
word fh::HackManager::apply_helper_IfABetween(const fe::Config& p_config, std::vector<byte>& p_rom,
	word cpu_addr) const {
	klib::Asm6502 code;

	// preserve value to test
	code.pha();

	// load minimum
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.sta_zp(RAM::ZP_e2);

	// load maximum
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.sta_zp(RAM::ZP_e3);

	// restore value to test
	code.pla();

	// if A < min -> fail
	code.cmp_zp(RAM::ZP_e2);
	code.bcc("@fail");

	// if A <= max -> success
	code.cmp_zp(RAM::ZP_e3);
	code.beq("@success");
	code.bcc("@success");

	code.label("@fail");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));

	code.label("@success");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// Converts the player's current pixel position to a block position.
// Returns: X = (Y_block << 4) | X_block
word fh::HackManager::apply_helper_GetPlayerBlockPos(std::vector<byte>& p_rom,
	word cpu_addr) const {
	klib::Asm6502 code;

	code.lda_zp(RAM::ZP_PlayerPosX);
	code.clc();
	code.adc_imm(0x07);                 // normalize to player center
	code.sta_zp(RAM::ZP_PlayerPosArgX);

	code.lda_zp(RAM::ZP_PlayerPosY);
	code.sta_zp(RAM::ZP_PlayerPosArgY);

	code.jsr(ROM::Area_ConvertPixelsToBlockPos);

	code.rts();

	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// helper which reads the next script operand as a 16-bit cpu address and stores it in ($e2,$e3)
word fh::HackManager::apply_helper_LoadWord(const fe::Config& p_config, std::vector<byte>& p_rom,
	word cpu_addr) const {
	klib::Asm6502 code;

	// lo byte
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.sta_zp(RAM::ZP_e2);

	// hi byte
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.sta_zp(RAM::ZP_e3);

	code.rts();

	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// Input: A = sprite type ID to search for
// Output: A = $00 if present, $01 otherwise
// Clobbers: X, Y, ZP_Temp08
word fh::HackManager::apply_helper_IfSpriteTypePresent(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	const auto spr_type_offset{ p_config.constant(fe::c::ID_SPRITE_TYPE_OFFSET) };
	const auto sprite_count{ p_config.constant(fe::c::ID_SPRITE_COUNT) };

	klib::Asm6502 code;

	code.sta_zp(RAM::ZP_Temp08);
	code.ldy_imm(0x07);

	code.label("@slot");
	code.lda_abs_y(RAM::EntitySlotActive);
	code.cmp_imm(static_cast<byte>(sprite_count));
	code.bcs("@next_slot");

	code.tax();
	code.lda_abs_x("@sprite_types");
	code.cmp_zp(RAM::ZP_Temp08);
	code.beq("@present");

	code.label("@next_slot");
	code.dey();
	code.bpl("@slot");

	code.lda_imm(0x01);
	code.rts();

	code.label("@present");
	code.lda_imm(0x00);
	code.rts();

	code.label("@sprite_types");
	for (std::size_t i{ 0 }; i < sprite_count; ++i)
		code.db(p_rom.at(spr_type_offset + i));

	return code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 12, cpu_addr);
}

// script library hacks
word fh::HackManager::apply_SetFlag(const fe::Config& p_config, std::vector<byte>& p_rom,
	word cpu_addr, word flag_decode_helper_addr, word bitmask_table_addr) const {
	klib::Asm6502 code;

	code.jsr(flag_decode_helper_addr);

	code.lda_abs_x(RAM::Flags);
	code.ora_abs_y(bitmask_table_addr);
	code.sta_abs_x(RAM::Flags);

	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_ClearFlag(const fe::Config& p_config, std::vector<byte>& p_rom,
	word cpu_addr, word flag_decode_helper_addr, word bitmask_table_addr) const {
	klib::Asm6502 code;

	code.jsr(flag_decode_helper_addr);

	code.lda_abs_x(RAM::Flags);
	code.sta_zp(RAM::ZP_Temp07);

	code.lda_abs_y(bitmask_table_addr);
	code.eor_imm(0xff); // invert mask

	code.and_zp(RAM::ZP_Temp07);
	code.sta_abs_x(RAM::Flags);

	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_IfFlag(const fe::Config& p_config, std::vector<byte>& p_rom,
	word cpu_addr, word flag_decode_helper_addr, word bitmask_table_addr) const {
	klib::Asm6502 code;

	code.jsr(flag_decode_helper_addr);

	code.lda_abs_x(RAM::Flags);
	code.and_abs_y(bitmask_table_addr);
	code.bne("@set");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));

	code.label("@set");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_SelectFlag(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	const word SelectedFlagRamAddr{ cfg_word(p_config, c::ID_HACK_SCRIPT_SELECTED_FLAG_RAM_ADDR) };

	// A = flag number
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	// remember the selected flag number
	code.sta_mem(SelectedFlagRamAddr);
	// continue executing the script
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_SetSelectedFlag(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr, word bitmask_table_addr) const {
	klib::Asm6502 code;

	const word SelectedFlagRamAddr{ cfg_word(p_config, c::ID_HACK_SCRIPT_SELECTED_FLAG_RAM_ADDR) };

	// A = selected flag number
	code.lda_mem(SelectedFlagRamAddr);

	// if no flag has been selected, do nothing
	code.cmp_imm(0xff);
	code.beq("@done");

	// decode flag number -> X = byte index, Y = bit index
	code.pha();
	code.lsr_a(3);
	code.tax();

	code.pla();
	code.and_imm(0x07);
	code.tay();

	// set the bit
	code.lda_abs_x(RAM::Flags);
	code.ora_abs_y(bitmask_table_addr);
	code.sta_abs_x(RAM::Flags);

	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_ClearSelectedFlag(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr, word bitmask_table_addr) const {
	klib::Asm6502 code;

	const word SelectedFlagRamAddr{ cfg_word(p_config, c::ID_HACK_SCRIPT_SELECTED_FLAG_RAM_ADDR) };

	// A = selected flag number
	code.lda_mem(SelectedFlagRamAddr);

	// if no flag has been selected, do nothing
	code.cmp_imm(0xff);
	code.beq("@done");

	// decode flag number -> X = byte index, Y = bit index
	code.pha();
	code.lsr_a(3);
	code.tax();

	code.pla();
	code.and_imm(0x07);
	code.tay();

	// clear the bit
	code.lda_abs_x(RAM::Flags);
	code.sta_zp(RAM::ZP_Temp07);

	code.lda_abs_y(bitmask_table_addr);
	code.eor_imm(0xff);

	code.and_zp(RAM::ZP_Temp07);
	code.sta_abs_x(RAM::Flags);

	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_IfSelectedFlag(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr, word bitmask_table_addr) const {
	klib::Asm6502 code;

	const word SelectedFlagRamAddr{ cfg_word(p_config, c::ID_HACK_SCRIPT_SELECTED_FLAG_RAM_ADDR) };

	// A = selected flag number
	code.lda_mem(SelectedFlagRamAddr);

	// if no flag has been selected, treat it as clear
	code.cmp_imm(0xff);
	code.beq("@clear");

	// decode flag number -> X = byte index, Y = bit index
	code.pha();
	code.lsr_a(3);
	code.tax();

	code.pla();
	code.and_imm(0x07);
	code.tay();

	// test the bit
	code.lda_abs_x(RAM::Flags);
	code.and_abs_y(bitmask_table_addr);
	code.bne("@set");

	code.label("@clear");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));

	code.label("@set");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_SetQuestFlag(const fe::Config& p_config, std::vector<byte>& p_rom,
	word cpu_addr, word quest_flag_decode_helper_addr, word bitmask_table_addr) const {
	klib::Asm6502 code;

	code.jsr(quest_flag_decode_helper_addr);

	code.lda_abs(RAM::QuestFlags);
	code.ora_abs_y(bitmask_table_addr);
	code.sta_abs(RAM::QuestFlags);

	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_ClearQuestFlag(const fe::Config& p_config, std::vector<byte>& p_rom,
	word cpu_addr, word quest_flag_decode_helper_addr, word bitmask_table_addr) const {
	klib::Asm6502 code;

	code.jsr(quest_flag_decode_helper_addr);

	code.lda_abs(RAM::QuestFlags);
	code.sta_zp(RAM::ZP_Temp07);

	code.lda_abs_y(bitmask_table_addr);
	code.eor_imm(0xff); // invert mask

	code.and_zp(RAM::ZP_Temp07);
	code.sta_abs(RAM::QuestFlags);

	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_IfQuestFlag(const fe::Config& p_config, std::vector<byte>& p_rom,
	word cpu_addr, word quest_flag_decode_helper_addr, word bitmask_table_addr) const {
	klib::Asm6502 code;

	code.jsr(quest_flag_decode_helper_addr);

	code.lda_abs(RAM::QuestFlags);
	code.and_abs_y(bitmask_table_addr);
	code.bne("@set");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));

	code.label("@set");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// runs custom screen handler - data-driven tilemap changes (by default handler index 3)
// we can certainly assume that RAM::CurrentScreen_SpecialEventID is 0xff when this is invoked
// so we are not storing and restoring it
word fh::HackManager::apply_RunScreenHandler(const fe::Config& p_config, std::vector<byte>& p_rom,
	word cpu_addr) const {
	klib::Asm6502 code;

	code.lda_imm(cfg_byte(p_config, c::ID_TM_CHANGE_HANDLER_IDX));
	code.sta_abs(RAM::CurrentScreen_SpecialEventID);

	code.jsr(ROM::GameLoop_RunScreenEventHandlers);

	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// runs the custom tilemap changes for a given flag whether or not that flag is set, and whether or not
// the screen event handler is enabled for the current screen at all
word fh::HackManager::apply_ApplyTilemapChanges(const fe::Config& p_config, std::vector<byte>& p_rom,
	word cpu_addr) {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));

	code.jsr(cfg_word(p_config, c::ID_ROM_VANILLA_FAR_CALL));
	code.db(cfg_byte(p_config, c::ID_TM_CHANGE_BANK));

	code.label("@addr");
	code.dw(0xffff);

	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	// store the location of the far call destination and patch it later
	set_shared_address("tm_lookup_patch_addr", code.label_addr("@addr", cpu_addr));

	return code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 12, cpu_addr);
}

word fh::HackManager::apply_GetXP(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = xp lo byte
	code.sta_zp(RAM::ZP_Temp_Int24_L);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = xp hi byte
	code.sta_zp(RAM::ZP_Temp_Int24_M);
	code.jsr(cfg_word(p_config, c::ID_ROM_PLAYER_UPDATEEXPERIENCE));

	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_IfWorld(std::vector<byte>& p_rom, word cpu_addr, word helper_if_a_equals_addr) const {
	klib::Asm6502 code;

	code.lda_zp(RAM::ZP_CurrentWorld);
	code.jmp(helper_if_a_equals_addr);

	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_IfScreen(std::vector<byte>& p_rom, word cpu_addr, word helper_if_a_equals_addr) const {
	klib::Asm6502 code;

	code.lda_zp(RAM::ZP_CurrentScreen);
	code.jmp(helper_if_a_equals_addr);

	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_IfWorldAndScreen(const fe::Config& p_config, std::vector<byte>& p_rom,
	word cpu_addr, word helper_if_a_equals_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = world no
	code.cmp_zp(RAM::ZP_CurrentWorld);
	code.bne("@nomatch");

	// world matched, let the helper branch on screen
	code.lda_zp(RAM::ZP_CurrentScreen);
	code.jmp(helper_if_a_equals_addr);

	code.label("@nomatch");
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = screen no for discard
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));

	return code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 12, cpu_addr);
}

word fh::HackManager::apply_IfStage(std::vector<byte>& p_rom, word cpu_addr, word helper_if_a_equals_addr) const {
	klib::Asm6502 code;

	code.lda_abs(RAM::CurrentStage);
	code.jmp(helper_if_a_equals_addr);

	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_Die(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.lda_imm(0x01);
	code.sta_abs(RAM::PlayerIsDead);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_JSR(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	const word ScriptReturn_Lo_ram_addr{ cfg_word(p_config, c::ID_HACK_SCRIPT_JSR_RAM_ADDR_LO) };
	const word ScriptReturn_Hi_ram_addr{ cfg_word(p_config, c::ID_HACK_SCRIPT_JSR_RAM_ADDR_HI) };

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = target lo
	code.pha();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = target hi
	code.pha();

	// compute return address = base + offset
	code.clc();
	code.lda_zp(RAM::ZP_ScriptAddr);
	code.adc_zp(RAM::ZP_ScriptOffset);
	code.sta_mem(ScriptReturn_Lo_ram_addr);

	code.lda_zp(RAM::ZP_ScriptAddrU);
	code.adc_imm(0x00);
	code.sta_mem(ScriptReturn_Hi_ram_addr);

	// restore target
	code.pla();
	code.sta_zp(RAM::ZP_ScriptAddrU);
	code.pla();
	code.sta_zp(RAM::ZP_ScriptAddr);
	code.lda_imm(0x00);
	code.sta_zp(RAM::ZP_ScriptOffset);

	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_Return(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	const word ScriptReturn_Lo_ram_addr{ cfg_word(p_config, c::ID_HACK_SCRIPT_JSR_RAM_ADDR_LO) };
	const word ScriptReturn_Hi_ram_addr{ cfg_word(p_config, c::ID_HACK_SCRIPT_JSR_RAM_ADDR_HI) };

	// retrieve lo addr
	code.lda_mem(ScriptReturn_Lo_ram_addr);
	code.sta_zp(RAM::ZP_ScriptAddr);

	// retrieve hi addr
	code.lda_mem(ScriptReturn_Hi_ram_addr);
	code.sta_zp(RAM::ZP_ScriptAddrU);

	// set offset to 0 - as the JSR normalized the target address
	code.lda_imm(0x00);
	code.sta_zp(RAM::ZP_ScriptOffset);

	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_ForceDoor(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	// the requirement check has already failed and invoked this script
	// override that result so the caller proceeds through the door afterall
	code.lda_imm(0x00);
	code.sta_abs(RAM::DoorKeyRequirement);

	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_IfYX(std::vector<byte>& p_rom, word cpu_addr,
	word helper_get_player_block_pos_addr, word helper_if_a_equals_addr) const {
	klib::Asm6502 code;

	code.jsr(helper_get_player_block_pos_addr); // X = packed YX
	code.txa();                                 // A = packed YX
	code.jmp(helper_if_a_equals_addr);          // compare with script operand

	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_IfDoorYX(std::vector<byte>& p_rom, word cpu_addr,
	word helper_if_a_equals_addr) const {
	klib::Asm6502 code;

	code.lda_zp(RAM::ZP_DoorBlockPos);
	code.jmp(helper_if_a_equals_addr);

	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_IfAddrEquals(std::vector<byte>& p_rom, word cpu_addr,
	word helper_load_word_addr, word helper_if_a_equals_addr) const {
	klib::Asm6502 code;

	code.jsr(helper_load_word_addr);
	code.ldy_imm(0x00);
	code.lda_ind_y(RAM::ZP_e2);
	code.jmp(helper_if_a_equals_addr);

	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_IfAddrBetween(std::vector<byte>& p_rom, word cpu_addr,
	word helper_load_word_addr, word helper_if_a_between_addr) const {
	klib::Asm6502 code;

	code.jsr(helper_load_word_addr);
	code.ldy_imm(0x00);
	code.lda_ind_y(RAM::ZP_e2);
	code.jmp(helper_if_a_between_addr);

	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_SetAddr(const fe::Config& p_config, std::vector<byte>& p_rom,
	word cpu_addr, word helper_load_word_addr) const {
	klib::Asm6502 code;

	// ($e2,$e3) = destination address
	code.jsr(helper_load_word_addr);

	// value operand
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));

	code.ldy_imm(0x00);
	code.sta_ind_y(RAM::ZP_e2);

	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_Respawn(const fe::Config& p_config, std::vector<byte>& p_rom,
	word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_VANILLA_FAR_CALL));
	code.db(14);
	code.dw(ROM::Player_HandleDeath_Respawn - 1);

	return code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 12, cpu_addr);
}

word fh::HackManager::apply_ClearSelectedItem(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(ROM::Player_ClearSelectedItem);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 12, cpu_addr);
}

word fh::HackManager::apply_ShowItem(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = item ID
	code.pha(); // consumed by DrawItemImage
	code.pha(); // consumed by DrawItemName
	code.jmp(cfg_word(p_config, c::ID_ROM_SHOWITEM_ENTRY)); // invokes next script action

	return code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 12, cpu_addr);
}

word fh::HackManager::apply_GetItemSilent(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = item ID
	code.jsr(cfg_word(p_config, c::ID_ROM_ADDTOINVENTORY));
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 12, cpu_addr);
}

namespace {

	// check if a given item can be received, using shop purchase logic
	//     input: A = item ID
	//    output: C clear if allowed, C set if denied
	// preserves: A

	word apply_helper_ReceiveItemShopLogic(const fe::Config& p_config,
		std::vector<byte>& p_rom, word cpu_addr) {
		klib::Asm6502 code;

		code.pha();
		code.ora_imm(0x00);
		code.jsr(fh::HackManager::cfg_word(p_config, fh::c::ID_ROM_SHOP_CHECKITEMOWNERSHIP));
		code.pla();
		code.bcs("@denied");

		// special item check
		code.ldx_imm(0x07);
		code.label("@special_loop");
		code.cmp_abs_x(fh::HackManager::cfg_word(p_config, fh::c::ID_ROM_ITEM_SPECIALIDTABLE));
		code.beq("@allowed");
		code.dex();
		code.bpl("@special_loop");

		// capacity checks
		code.pha();
		code.jsr(fh::HackManager::cfg_word(p_config, fh::c::ID_ROM_ITEM_DECODECATEGORY));
		code.tax();
		code.lda_abs_x(fh::RAM::InventoryCounts);
		code.cmp_abs_x(fh::HackManager::cfg_word(p_config, fh::c::ID_ROM_INVENTORY_CAPACITIES));
		code.beq("@full");
		code.pla();

		code.label("@allowed");
		code.clc();
		code.rts();

		code.label("@full");
		code.pla();

		code.label("@denied");
		code.sec();
		code.rts();

		return code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 12, cpu_addr);
	}
}

word fh::HackManager::apply_IfNotGetItem(const fe::Config& p_config, std::vector<byte>& p_rom,
	word cpu_addr, word p_shop_logic_receive_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = item ID
	code.jsr(p_shop_logic_receive_addr);
	code.bcs("@failed");

	// preserve A across "manually" skipping the address parameter, then jump into vanilla GetItem
	code.pha();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.pla();
	code.jmp(cfg_word(p_config, c::ID_ROM_GETITEM_FROM_A));

	code.label("@failed");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	return code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 12, cpu_addr);
}

word fh::HackManager::apply_IfNotGetItemSilent(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr, word p_shop_logic_receive_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = item ID
	code.jsr(p_shop_logic_receive_addr);
	code.bcs("@failed");

	code.jsr(cfg_word(p_config, c::ID_ROM_ADDTOINVENTORY));
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));

	code.label("@failed");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	return code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 12, cpu_addr);
}

word fh::HackManager::apply_SetDefaultMusic(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = music track index
	code.sta_zp(RAM::ZP_MusicCurrent);
	code.sta_abs(RAM::World_DefaultMusic);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 12, cpu_addr);
}

word fh::HackManager::apply_IfAnyEnemy(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr, word lookup_helper_addr) const {
	klib::Asm6502 code;

	code.lda_imm(fe::c::SPRITE_TYPE_ENEMY);
	code.jsr(lookup_helper_addr);
	code.beq("@present");

	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));

	code.label("@present");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	return code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 12, cpu_addr);
}

word fh::HackManager::apply_IfAnyBoss(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr, word lookup_helper_addr) const {
	klib::Asm6502 code;

	code.lda_imm(fe::c::SPRITE_TYPE_BOSS);
	code.jsr(lookup_helper_addr);
	code.beq("@present");

	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));

	code.label("@present");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	return code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 12, cpu_addr);
}

word fh::HackManager::apply_IfAnyEnemyOrBoss(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr, word lookup_helper_addr) const {
	klib::Asm6502 code;

	code.lda_imm(fe::c::SPRITE_TYPE_ENEMY);
	code.jsr(lookup_helper_addr);
	code.beq("@present");

	code.lda_imm(fe::c::SPRITE_TYPE_BOSS);
	code.jsr(lookup_helper_addr);
	code.beq("@present");

	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));

	code.label("@present");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	return code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 12, cpu_addr);
}

word fh::HackManager::apply_IfAnySpriteOfType(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr, word lookup_helper_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = sprite type
	code.jsr(lookup_helper_addr);
	code.beq("@present");

	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));

	code.label("@present");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	return code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 12, cpu_addr);
}

word fh::HackManager::apply_AtlasDevSetVar(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr, word p_var_operand_helper_addr) const {
	klib::Asm6502 code;
	const word Vars{ cfg_word(p_config, c::ID_HACK_SCRIPT_VAR_RAM_ADDR) };

	code.jsr(p_var_operand_helper_addr); // X = register, A = value, C = invalid
	code.bcs("@done");
	code.sta_abs_x(Vars);
	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevAddVar(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr, word p_var_operand_helper_addr) const {
	klib::Asm6502 code;
	const word Vars{ cfg_word(p_config, c::ID_HACK_SCRIPT_VAR_RAM_ADDR) };

	code.jsr(p_var_operand_helper_addr);
	code.bcs("@done");
	code.clc();
	code.adc_abs_x(Vars);
	code.sta_abs_x(Vars);
	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevSubVar(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr, word p_var_operand_helper_addr) const {
	klib::Asm6502 code;
	const word Vars{ cfg_word(p_config, c::ID_HACK_SCRIPT_VAR_RAM_ADDR) };

	code.jsr(p_var_operand_helper_addr);
	code.bcs("@done");
	// register minus value with the value in A: complement and add
	code.eor_imm(0xff);
	code.sec();
	code.adc_abs_x(Vars);
	code.sta_abs_x(Vars);
	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevIfVarEqual(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr, word p_var_operand_helper_addr) const {
	klib::Asm6502 code;
	const word Vars{ cfg_word(p_config, c::ID_HACK_SCRIPT_VAR_RAM_ADDR) };

	code.jsr(p_var_operand_helper_addr);
	code.bcs("@false");
	code.cmp_abs_x(Vars);
	code.bne("@false");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));
	code.label("@false");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevIfVarLess(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr, word p_var_operand_helper_addr) const {
	klib::Asm6502 code;
	const word Vars{ cfg_word(p_config, c::ID_HACK_SCRIPT_VAR_RAM_ADDR) };

	// true when register < value; A holds the value, so the test is
	// value > register: carry set without equality
	code.jsr(p_var_operand_helper_addr);
	code.bcs("@false");
	code.cmp_abs_x(Vars);
	code.bcc("@false");
	code.beq("@false");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));
	code.label("@false");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevIfVarGreaterEqual(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr, word p_var_operand_helper_addr) const {
	klib::Asm6502 code;
	const word Vars{ cfg_word(p_config, c::ID_HACK_SCRIPT_VAR_RAM_ADDR) };

	// true when register >= value; with A = value that is value <= register:
	// equality, or carry clear
	code.jsr(p_var_operand_helper_addr);
	code.bcs("@false");
	code.cmp_abs_x(Vars);
	code.beq("@true");
	code.bcs("@false");
	code.label("@true");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));
	code.label("@false");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevRandomVar Register Maximum: stores a value from 0 through Maximum
// in a script register. The game's own random offset $da is stepped with a
// maximal-length LFSR so successive rolls in one frame differ, the frame
// counter is mixed in so the roll is as random as the frame the player
// acted on, and an 8x8 multiply keeping the high byte scales the byte to
// the range with every value equally likely to within one part in 256.
// Vanilla only ever uses $da as a table index, so any value left in it is
// valid there.
word fh::HackManager::apply_AtlasDevRandomVar(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr, word p_var_operand_helper_addr) const {
	klib::Asm6502 code;
	const word Vars{ cfg_word(p_config, c::ID_HACK_SCRIPT_VAR_RAM_ADDR) };

	code.jsr(p_var_operand_helper_addr); // X = register, A = maximum, C = invalid
	code.bcs("@done");
	code.sta_zp(RAM::ZP_e3);

	// step the offset; a zero offset, which the LFSR could never leave, is
	// seeded from the frame counter first
	code.lda_zp(RAM::ZP_RandomOffset);
	code.bne("@step");
	code.lda_zp(RAM::ZP_FrameCounter);
	code.ora_imm(0x01);
	code.label("@step");
	code.asl_a();
	code.bcc("@stepped");
	code.eor_imm(0x1d); // x^8 + x^4 + x^3 + x^2 + 1, period 255
	code.label("@stepped");
	code.sta_zp(RAM::ZP_RandomOffset);
	code.eor_zp(RAM::ZP_FrameCounter);

	// range = maximum + 1; a wrap to 0 means 256, and the byte is the answer
	code.db(0xe6); code.db(RAM::ZP_e3); // INC $e3
	code.beq("@store");
	code.sta_zp(RAM::ZP_e2);

	// A = high byte of byte * range, one range bit per pass
	code.lda_imm(0x00);
	code.ldy_imm(0x08);
	code.label("@multiply");
	code.db(0x46); code.db(RAM::ZP_e3); // LSR $e3
	code.bcc("@shift");
	code.clc();
	code.adc_zp(RAM::ZP_e2);
	code.label("@shift");
	code.db(0x6a); // ROR A
	code.dey();
	code.bne("@multiply");

	code.label("@store");
	code.sta_abs_x(Vars);
	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevCopyVar Source Destination: copies one script register into
// another. An invalid register on either side consumes both operands and
// does nothing.
word fh::HackManager::apply_AtlasDevCopyVar(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr, word p_var_operand_helper_addr) const {
	klib::Asm6502 code;
	const word Vars{ cfg_word(p_config, c::ID_HACK_SCRIPT_VAR_RAM_ADDR) };
	const byte VarCount{ cfg_byte(p_config, c::ID_HACK_SCRIPT_VAR_COUNT) };

	code.jsr(p_var_operand_helper_addr); // X = source, A = destination, C = invalid source
	code.bcs("@done");
	code.cmp_imm(VarCount);
	code.bcs("@done");
	code.tay();
	code.lda_abs_x(Vars);
	code.sta_abs_y(Vars);
	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

namespace {

	// The AtlasDev visual effects declare their signature by name in the
	// configuration's iscript_opcode_impls table, so the emitter asks the
	// configuration how many operands the project wants rather than baking a
	// single arity into the code.  One Byte operand emits the original
	// one-operand handler; the tuned form emits the configurable one.
	std::size_t atlasdev_operand_count(const fe::Config& p_config, const std::string& p_impl) {
		const auto impls{ klib::str::to_lowercase_string_map(
			p_config.str_map("iscript_opcode_impls")) };
		const auto it{ impls.find(klib::str::to_lower(p_impl)) };
		if (it == end(impls))
			throw std::runtime_error("No signature declared for implementation " + p_impl);

		std::size_t result{ 0 };
		for (const auto& part : klib::str::split_string(it->second, ',')) {
			const auto entry{ klib::str::to_lower(klib::str::trim(part)) };
			if (entry.starts_with("args="))
				result = klib::str::split_string(entry.substr(5), '+').size();
			else if (entry.starts_with("argtype=") && entry != "argtype=none")
				result = 1;
		}

		return result;
	}

	std::size_t atlasdev_arity(const fe::Config& p_config, const std::string& p_impl,
		std::size_t p_tuned) {
		const auto result{ atlasdev_operand_count(p_config, p_impl) };
		if (result != 1 && result != p_tuned)
			throw std::runtime_error(p_impl +
				" must declare exactly one Byte operand (legacy form) or its full tuned signature");
		return result;
	}

}

// AtlasDevShakeScreen Frames [Amplitude Period]
//
// Frames    total NMI frames the effect blocks for; 0 is a no-op.
// Amplitude offset magnitude in pixels added to and subtracted from the entry
//           scroll byte $0C.  1..8 read as a shake; 0 holds still; values
//           above ~16 read as a jump cut rather than a shake.  The legacy
//           one-operand form is Amplitude 2.
// Period    NMI frames between direction flips.  1 is the legacy per-frame
//           alternation; 4..8 read as a sway.  0 means "never flip inside a
//           255-frame effect" (the countdown wraps), i.e. a static offset.
//
// Presets, each one checked on hardware:
//   SHAKE_RUMBLE    60 1 1     low buzz, minimum visible amplitude
//   SHAKE_CLASSIC   60 2 1     same motion as the one-operand form
//   SHAKE_HEAVY     60 4 1     heavy impact
//   SHAKE_SLOW_SWAY 60 3 6     slow sway; reads as swimming, not impact
//   SHAKE_QUAKE     90 8 2     long, wide earthquake
//
// The entry value of $0C is restored exactly on completion in both forms.
// Interiors whose non-visible nametable page holds a stale screen strobe that
// page on the inward phase; that is kept deliberately, it gives a second
// effect for free, so treat it as documented behaviour rather than a defect.
word fh::HackManager::apply_AtlasDevShakeScreen(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	const auto operands{ atlasdev_arity(p_config, "AtlasDevShakeScreen", 3) };

	if (operands == 1) {
		code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // total frames
		code.cmp_imm(0x00);                                       // LoadByte returns Z from STY
		code.beq("@done");
		code.pha();                                                // stack: count
		code.lda_mem(0x000c); code.pha();                         // stack: base,count
		code.label("@frame");
		code.tsx(); code.lda_abs_x(0x0102); code.and_imm(0x01); // TSX; count parity
		code.beq("@left");
		code.lda_abs_x(0x0101); code.clc(); code.adc_imm(0x02);
		code.sta_mem(0x000c); code.lda_imm(0x01); code.bne("@wait");
		code.label("@left");
		code.lda_abs_x(0x0101); code.sec(); code.sbc_imm(0x02); // SBC #2
		code.sta_mem(0x000c);
		code.label("@wait");
		code.jsr(ROM::WaitForInterrupt);                           // NMI owns $2005
		code.tsx(); code.dec_abs_x(0x0102);             // TSX; DEC count,X
		code.bne("@frame");
		code.lda_abs_x(0x0101); code.sta_mem(0x000c);              // exact restoration
		code.pla(); code.pla();
		code.label("@done");
		code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
		return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
	}

	// Every operand must be consumed before any early exit, otherwise the
	// script cursor would resume inside this instruction's operand bytes.
	// Stack after the six pushes, with X from TSX:
	//   phase=$0101,X dir=$0102,X base=$0103,X
	//   period=$0104,X amplitude=$0105,X frames=$0106,X
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); code.pha(); // frames
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); code.pha(); // amplitude
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); code.pha(); // period
	code.tsx(); code.lda_abs_x(0x0103);                    // TSX; A = frames
	code.bne("@run");
	code.pla(); code.pla(); code.pla();
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	code.label("@run");
	code.lda_mem(0x000c); code.pha();                          // entry scroll
	code.lda_imm(0x01); code.pha();                            // outward phase first
	code.tsx(); code.lda_abs_x(0x0103); code.pha();         // phase = period
	code.label("@frame");
	code.tsx(); code.lda_abs_x(0x0102);                     // TSX; direction
	code.beq("@inward");
	code.lda_abs_x(0x0103); code.clc(); code.adc_abs_x(0x0105); // base + amplitude
	code.clc(); code.bcc("@store");
	code.label("@inward");
	code.lda_abs_x(0x0103); code.sec(); code.sbc_abs_x(0x0105); // base - amplitude
	code.label("@store");
	code.sta_mem(0x000c);                                      // NMI owns $2005
	code.jsr(ROM::WaitForInterrupt);
	code.tsx(); code.dec_abs_x(0x0101);             // TSX; DEC phase,X
	code.bne("@tick");
	code.lda_abs_x(0x0104); code.sta_abs_x(0x0101);            // reload phase
	code.lda_abs_x(0x0102); code.eor_imm(0x01); code.sta_abs_x(0x0102);
	code.label("@tick");
	code.dec_abs_x(0x0106);                            // DEC frames,X
	code.bne("@frame");
	code.lda_abs_x(0x0103); code.sta_mem(0x000c);              // exact restoration
	code.pla(); code.pla(); code.pla(); code.pla(); code.pla(); code.pla();
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevFadeOut Frames [Depth] / AtlasDevFadeIn Frames [Depth]
//
// Frames  total NMI frames; 0 publishes the terminal state immediately.
// Depth   how many of the four vanilla fade stages to traverse, 1..4.
//         4 is the legacy full fade to black.  1..3 stop at a partial
//         darkness that is exactly reversible, because vanilla $D0AD always
//         recomputes each stage from the selected source palette at $03D0
//         rather than from the live palette: stage k is an absolute image,
//         not an accumulated subtraction.
//
// Presets, each one checked on hardware:
//   FADE_DIM   45 1     barely dim; keeps the room readable
//   FADE_DUSK  45 2     dusk
//   FADE_GLOOM 45 3     deep gloom, shapes still visible
//   FADE_BLACK 60 4     full fade to black
//
// Both handlers distribute Depth stages over Frames NMI frames with an
// integer error accumulator, so short durations skip shades rather than
// silently lengthening the effect.  The accumulator is byte-wide and its
// carry is preserved, which is what keeps durations $FD..$FF exact.
//
// Sprites are deliberately untouched: these handlers drive the vanilla
// background-palette path, exactly as vanilla's own Screen_FadeToBlack does
// at all five of its call sites.  See the docs for why no Sprites operand
// ships.
//
// Stack after the pushes, with X from TSX:
//   stage=$0101,X error=$0102,X total=$0103,X depth=$0104,X remaining=$0105,X
word fh::HackManager::apply_AtlasDevFadeOut(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	const auto operands{ atlasdev_arity(p_config, "AtlasDevFadeOut", 2) };

	if (operands == 1) {
		code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
		code.cmp_imm(0x00); // LoadByte's final STY means its incoming Z is not A's Z
		code.bne("@timed");
		code.lda_imm(0x03); code.sta_mem(0x0430);
		code.jsr(ROM::PPUBuffer_WaitEmpty); code.lda_mem(0x03d0);
		code.jsr(ROM::Screen_SetFadePalette);
		code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
		code.label("@timed");
		code.pha(); code.pha(); code.lda_imm(0); code.pha(); code.pha();
		code.label("@frame");
		code.tsx(); code.lda_abs_x(0x0102); code.clc(); code.adc_imm(4);
		code.bcs("@subtract"); // preserve the ninth bit for totals $FD..$FF
		code.label("@advance");
		code.cmp_abs_x(0x0103); code.bcc("@calculated"); code.sec();
		code.label("@subtract");
		code.sbc_abs_x(0x0103); code.sta_abs_x(0x0102);
		code.lda_abs_x(0x0101); code.clc(); code.adc_imm(1); code.sta_abs_x(0x0101);
		code.lda_abs_x(0x0102); code.bcc("@advance");
		code.label("@calculated");
		code.sta_abs_x(0x0102); code.lda_abs_x(0x0101); code.beq("@wait");
		code.sec(); code.sbc_imm(1); code.sta_mem(0x0430);
		code.jsr(ROM::PPUBuffer_WaitEmpty); code.lda_mem(0x03d0);
		code.jsr(ROM::Screen_SetFadePalette);
		code.label("@wait");
		code.jsr(ROM::WaitForInterrupt); code.tsx(); code.dec_abs_x(0x0104);
		code.bne("@frame");
		code.pla(); code.pla(); code.pla(); code.pla();
		code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
		return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
	}

	// Stack after the pushes, with X from TSX:
	//   stage=$0101,X error=$0102,X total=$0103,X depth=$0104,X remaining=$0105,X
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); code.pha(); // frames
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));            // depth
	// Vanilla's own fade guards the four-entry delta table at $D0E0 the same
	// way ($DA42); an unclamped stage index would read code bytes as deltas.
	code.cmp_imm(5); code.bcc("@ceiling"); code.lda_imm(4);
	code.label("@ceiling");
	code.cmp_imm(1); code.bcs("@floor"); code.lda_imm(1);
	code.label("@floor");
	code.pha();
	code.tsx(); code.lda_abs_x(0x0102);                    // TSX; A = frames
	code.bne("@timed");
	code.lda_abs_x(0x0101); code.sec(); code.sbc_imm(1); // terminal stage
	code.sta_mem(0x0430);
	code.jsr(ROM::PPUBuffer_WaitEmpty); code.lda_mem(0x03d0);
	code.jsr(ROM::Screen_SetFadePalette);
	code.pla(); code.pla();
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	code.label("@timed");
	code.pha(); code.lda_imm(0); code.pha(); code.pha();       // total, error, stage
	code.label("@frame");
	code.tsx(); code.lda_abs_x(0x0102); code.clc(); code.adc_abs_x(0x0104);
	code.bcs("@subtract"); // preserve the ninth bit for totals $FD..$FF
	code.label("@advance");
	code.cmp_abs_x(0x0103); code.bcc("@calculated"); code.sec();
	code.label("@subtract");
	code.sbc_abs_x(0x0103); code.sta_abs_x(0x0102);
	code.lda_abs_x(0x0101); code.clc(); code.adc_imm(1); code.sta_abs_x(0x0101);
	code.lda_abs_x(0x0102); code.bcc("@advance");
	code.label("@calculated");
	code.sta_abs_x(0x0102); code.lda_abs_x(0x0101); code.beq("@wait");
	code.sec(); code.sbc_imm(1); code.sta_mem(0x0430);
	code.jsr(ROM::PPUBuffer_WaitEmpty); code.lda_mem(0x03d0);
	code.jsr(ROM::Screen_SetFadePalette);
	code.label("@wait");
	code.jsr(ROM::WaitForInterrupt); code.tsx(); code.dec_abs_x(0x0105);
	code.bne("@frame");
	code.pla(); code.pla(); code.pla(); code.pla(); code.pla();
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevFadeIn(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	const auto operands{ atlasdev_arity(p_config, "AtlasDevFadeIn", 2) };

	if (operands == 1) {
		code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
		code.cmp_imm(0x00); // LoadByte's final STY means its incoming Z is not A's Z
		code.bne("@timed");
		// The full restore replicates what Screen_LoadBackgroundPalette ($D00D)
		// does in the unmodified game: A = the area's palette id from $03D0,
		// copy its bank-11 entry into the $0293 shadow, queue the upload.
		// $D00D itself must not be called: the extended-flags boot hook
		// repurposes $D005-$D012 as its init stub whenever flag opcodes are
		// installed, so in those builds a call lands mid-hook on a JSR to
		// Game_InitMMCAndBank and resets the game.  $D03B and $D090 are live
		// vanilla routines with callers of their own, including a bank-12
		// caller at $9F2C, so this path is safe from the switched window.
		code.jsr(ROM::PPUBuffer_WaitEmpty); code.lda_mem(0x03d0);
		code.jsr(ROM::Screen_CopyBgPaletteToShadow);
		code.jsr(ROM::PPUBuffer_QueuePaletteUpload);
		code.lda_imm(0xff); code.sta_mem(0x0430);
		code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
		code.label("@timed");
		code.pha(); code.pha(); code.lda_imm(0); code.pha(); code.pha();
		code.label("@frame");
		code.tsx(); code.lda_abs_x(0x0102); code.clc(); code.adc_imm(4);
		code.bcs("@subtract"); // preserve the ninth bit for totals $FD..$FF
		code.label("@advance");
		code.cmp_abs_x(0x0103); code.bcc("@calculated"); code.sec();
		code.label("@subtract");
		code.sbc_abs_x(0x0103); code.sta_abs_x(0x0102);
		code.lda_abs_x(0x0101); code.clc(); code.adc_imm(1); code.sta_abs_x(0x0101);
		code.lda_abs_x(0x0102); code.bcc("@advance");
		code.label("@calculated");
		code.sta_abs_x(0x0102); code.lda_abs_x(0x0101); code.beq("@wait");
		code.cmp_imm(4); code.bcs("@full");
		code.eor_imm(3); code.sta_mem(0x0430); // 1->2, 2->1, 3->0
		code.jsr(ROM::PPUBuffer_WaitEmpty); code.lda_mem(0x03d0);
		code.jsr(ROM::Screen_SetFadePalette);
		code.lda_imm(1); code.bne("@wait");
		code.label("@full");
		code.jsr(ROM::PPUBuffer_WaitEmpty); code.lda_mem(0x03d0); // as the zero path
		code.jsr(ROM::Screen_CopyBgPaletteToShadow);
		code.jsr(ROM::PPUBuffer_QueuePaletteUpload);
		code.lda_imm(0xff); code.sta_mem(0x0430);
		code.label("@wait");
		code.jsr(ROM::WaitForInterrupt); code.tsx(); code.dec_abs_x(0x0104);
		code.bne("@frame");
		code.pla(); code.pla(); code.pla(); code.pla();
		code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
		return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
	}

	// Stack after the pushes, with X from TSX:
	//   stage=$0101,X error=$0102,X total=$0103,X depth=$0104,X remaining=$0105,X
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); code.pha(); // frames
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));            // depth
	code.cmp_imm(5); code.bcc("@ceiling"); code.lda_imm(4);   // guard $D0E0's four entries
	code.label("@ceiling");
	code.cmp_imm(1); code.bcs("@floor"); code.lda_imm(1);
	code.label("@floor");
	code.pha();
	code.tsx(); code.lda_abs_x(0x0102);                    // TSX; A = frames
	code.bne("@timed");
	code.jsr(ROM::PPUBuffer_WaitEmpty); code.lda_mem(0x03d0); // see the one-operand form
	code.jsr(ROM::Screen_CopyBgPaletteToShadow);
	code.jsr(ROM::PPUBuffer_QueuePaletteUpload);
	code.lda_imm(0xff); code.sta_mem(0x0430);
	code.pla(); code.pla();
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	code.label("@timed");
	code.pha(); code.lda_imm(0); code.pha(); code.pha();       // total, error, stage
	code.label("@frame");
	code.tsx(); code.lda_abs_x(0x0102); code.clc(); code.adc_abs_x(0x0104);
	code.bcs("@subtract"); // preserve the ninth bit for totals $FD..$FF
	code.label("@advance");
	code.cmp_abs_x(0x0103); code.bcc("@calculated"); code.sec();
	code.label("@subtract");
	code.sbc_abs_x(0x0103); code.sta_abs_x(0x0102);
	code.lda_abs_x(0x0101); code.clc(); code.adc_imm(1); code.sta_abs_x(0x0101);
	code.lda_abs_x(0x0102); code.bcc("@advance");
	code.label("@calculated");
	code.sta_abs_x(0x0102); code.lda_abs_x(0x0101); code.beq("@wait");
	code.cmp_abs_x(0x0104); code.bcs("@full");   // stage >= depth: full restore
	code.lda_abs_x(0x0104); code.sec(); code.sbc_abs_x(0x0101); // depth-stage
	code.sec(); code.sbc_imm(1);        // ... minus one
	code.sta_mem(0x0430);
	code.jsr(ROM::PPUBuffer_WaitEmpty); code.lda_mem(0x03d0);
	code.jsr(ROM::Screen_SetFadePalette);
	code.lda_imm(1); code.bne("@wait");
	code.label("@full");
	code.jsr(ROM::PPUBuffer_WaitEmpty); code.lda_mem(0x03d0); // see the one-operand form
	code.jsr(ROM::Screen_CopyBgPaletteToShadow);
	code.jsr(ROM::PPUBuffer_QueuePaletteUpload);
	code.lda_imm(0xff); code.sta_mem(0x0430);
	code.label("@wait");
	code.jsr(ROM::WaitForInterrupt); code.tsx(); code.dec_abs_x(0x0105);
	code.bne("@frame");
	code.pla(); code.pla(); code.pla(); code.pla(); code.pla();
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

namespace {

	byte music_id_bound(const fe::Config& p_config, const std::vector<byte>& p_rom) {
		// An explicit ceiling also supports custom song-table layouts.
		const auto override_id{ p_config.constant_or(fh::c::ID_HACK_MUSIC_MAX_ID, 0) };
		const auto max_id{ override_id == 0 ? fm::util::get_music_count(p_config, p_rom) : override_id };
		// Music_Load shifts the ID three times in an 8-bit register.
		// ID 32 would wrap its eight-byte song-table index back to zero.
		if (max_id < 1 || max_id > 31)
			throw std::runtime_error("Music opcode ceiling must be between 1 and 31 (hack_music_max_id: 0=auto)");
		return static_cast<byte>(max_id + 1);
	}

}

// AtlasDevSetMusic State: 0 stops music; positive IDs request a song.
// Values above the detected or configured song count are a deliberate no-op.
word fh::HackManager::apply_AtlasDevSetMusic(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = requested state
	code.cmp_imm(music_id_bound(p_config, p_rom));             // 0=stop, installed songs
	code.bcs("@done");                                        // out of range: safe no-op
	code.sta_zp(RAM::ZP_MusicCurrent);

	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// --- AtlasDev dialogue opcodes ---------------------------------------
// AtlasDevShowMessageFromVar requires the script-variable feature and will
// fail the build with a named missing-constant error without it; see the
// note in docs/advanced_doc.md before enabling that one.

word fh::HackManager::apply_AtlasDevShowSequentialMessages(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	// Four message-id operands; 0 marks an unused slot.  Ids are
	// 1-based indexes into the bank-13 string table -- raw ids bypass
	// the compiler's string relocation, so scripts should reference
	// [reserved_strings] indexes or table positions they control.
	// Messages_Load is fully reentrant (the textbox frame and grid are
	// laid once at script open), so each id is loaded and pumped with
	// the vanilla Msg pattern; the one-A-press gate between messages is
	// the engine's own continue test.  B skips the remaining messages
	// (operands still consumed -- the stream never desyncs) and the
	// script continues; it does not end the script.
	code.lda_imm(0x04);
	code.db(0x48); // PHA -- remaining-slots counter on the stack
	code.label("@next");
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // id
	code.beq("@advance"); // 0: unused slot
	code.jsr(ROM::Messages_Load);
	code.label("@pump");
	code.jsr(ROM::Portrait_Pump);
	code.jsr(ROM::Text_ShowNextChar);
	code.jsr(ROM::Text_ContinueGate);
	code.bcs("@dismiss"); // B pressed
	code.bne("@pump");
	code.label("@advance");
	code.db(0x68); // PLA
	code.db(0x38); // SEC
	code.db(0xe9); code.db(0x01); // SBC #$01
	code.beq("@done");
	code.db(0x48); // PHA
	code.bne("@next"); // A nonzero here: branch always
	code.label("@dismiss");
	code.db(0x68); // PLA
	code.db(0x38); // SEC
	code.db(0xe9); code.db(0x01); // SBC #$01
	code.beq("@done");
	code.tax();
	code.label("@drain");
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // consume
	code.db(0xca); // DEX
	code.bne("@drain");
	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevPlaySFX Id: a public sound effect, $00..$1c. Higher values are
// ignored because the effect routine indexes its table unchecked. Whether
// the music keeps playing under it depends on the effect, not this opcode.
word fh::HackManager::apply_AtlasDevPlaySFX(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = public SFX ID
	code.cmp_imm(0x1d);                                       // IDs $00..$1c only
	code.bcs("@done");
	code.jsr(ROM::Sound_PlayEffect);

	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevShowNumberInMessage Message Register
word fh::HackManager::apply_AtlasDevShowNumberInMessage(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	const word Vars{ cfg_word(p_config, c::ID_HACK_SCRIPT_VAR_RAM_ADDR) };
	// True in-string substitution would need a new control byte in the
	// fixed-bank text interpreter (a CMP chain with no free byte) --
	// not pure, rejected.  Instead: reveal the whole message WITHOUT
	// the A-wait, then render the register as three digits at the text
	// cursor (box origin + 2 + column $0216 / line $0217) with the
	// same converter the shipped DrawVarNumber uses, then run the
	// engine's own A-wait.  Digit tiles $30-$39 are HUD-resident, so
	// the number needs no grid tiles.  Message id 0 is a no-op (both
	// operands still consumed).  B dismisses as vanilla Msg does.
	// The converter's 24-bit input ($ec/$ed/$ee) CANNOT be filled before the
	// message is revealed: the reveal clobbers all three.  Portrait_Pump
	// writes $ed and compares $ec, and the tile helpers at $f860-$f866 write
	// $ec, $ed and $ee outright.  Filling them first drew whatever the reveal
	// happened to leave behind.  So keep both operands on the stack across
	// the loop -- the same technique AtlasDevShowSequentialMessages uses for
	// its counter -- and load the register only just before the draw.
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // message id
	code.db(0x48); // PHA                          stack: [id]
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // register
	// Bound the index by the configured count, not by a hardcoded eight.
	// Reading the base from hack_script_var_ram_addr while masking the index
	// with AND #$07 means a project that declares four registers still lets
	// register 7 read past the end of its own file.
	code.cmp_imm(cfg_byte(p_config, c::ID_HACK_SCRIPT_VAR_COUNT));
	code.bcc("@reg_ok");
	code.lda_imm(0x00);
	code.label("@reg_ok");
	code.db(0x48); // PHA                          stack: [id, reg]
	code.db(0xba); // TSX -- read the id back without disturbing either entry
	code.lda_abs_x(0x0102); // A = message id
	code.beq("@drop");
	code.jsr(ROM::Messages_Load);
	code.label("@pump"); // reveal fully, no A-wait yet
	code.jsr(ROM::Portrait_Pump);
	code.jsr(ROM::Text_ShowNextChar);
	code.db(0xad); code.db(0x13); code.db(0x02); // LDA $0213 stream active?
	code.bne("@pump");
	code.db(0xad); code.db(0x08); code.db(0x02); // LDA $0208 box x
	code.db(0x18); // CLC
	code.db(0x69); code.db(0x02); // ADC #$02
	code.db(0x6d); code.db(0x16); code.db(0x02); // ADC $0216 cursor column
	code.sta_zp(0xea);
	code.db(0xad); code.db(0x09); code.db(0x02); // LDA $0209 box y
	code.db(0x18); // CLC
	code.db(0x69); code.db(0x02); // ADC #$02
	code.db(0x6d); code.db(0x17); code.db(0x02); // ADC $0217 cursor line
	code.sta_zp(0xeb);
	// Only now is it safe to fill the converter's input.
	code.db(0x68); // PLA -- register index      stack: [id]
	code.tax();
	code.lda_abs_x(Vars);
	code.sta_zp(0xec); // 24-bit value for the converter, low byte
	code.lda_imm(0x00);
	code.sta_zp(0xed);
	code.sta_zp(0xee);
	code.db(0xa0); code.db(0x03); // LDY #$03 -- three digits (0-255)
	code.jsr(ROM::Number_DrawAtPos);
	code.db(0x68); // PLA -- discard the message id   stack: []
	code.label("@wait"); // now the engine's own continue gate
	code.jsr(ROM::Portrait_Pump);
	code.jsr(ROM::Text_ContinueGate);
	code.bcs("@done");
	code.bne("@wait");
	code.jmp("@done"); // stack is already balanced on this path

	code.label("@drop"); // message id 0: both operands consumed, nothing drawn
	code.db(0x68); // PLA -- register
	code.db(0x68); // PLA -- message id

	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevShowChoiceToVar Count Register
word fh::HackManager::apply_AtlasDevShowChoiceToVar(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	// Runs the vanilla menu selection loop ($84ED: portrait tick,
	// Menu_UpdateAndDraw, joypad) over Count rows, then stores the
	// chosen index in a script register -- $FF when the player
	// cancels with B.  The shop's purchase path is never entered:
	// only the cursor state ($021E current, $021F count) is used, and
	// the script draws its own choice text.  Count is clamped to 1..8.
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // count
	code.cmp_imm(0x01);
	code.db(0xb0); code.db(0x02); // BCS @count_min
	code.lda_imm(0x01);
	code.cmp_imm(0x09);
	code.bcc("@count_ok");
	code.lda_imm(0x08);
	code.label("@count_ok");
	code.sta_abs(0x021f);
	code.lda_imm(0x00);
	code.sta_abs(0x021e); // cursor starts on the first row
	const word Vars{ cfg_word(p_config, c::ID_HACK_SCRIPT_VAR_RAM_ADDR) };
	const byte VarCount{ cfg_byte(p_config, c::ID_HACK_SCRIPT_VAR_COUNT) };
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // register
	code.cmp_imm(VarCount); code.bcc("@reg_ok");
	code.lda_imm(0x00);                       // out of range selects register 0
	code.label("@reg_ok");
	code.sta_zp(0xee);
	code.jsr(ROM::Menu_WaitInput);
	code.bcc("@confirmed"); // carry clear = A pressed
	code.lda_imm(0xff);     // carry set = B pressed, report cancel
	code.bne("@store");
	code.label("@confirmed");
	code.lda_abs(0x021e);
	code.label("@store");
	code.db(0xa6); code.db(0xee); // LDX $EE
	code.sta_abs_x(Vars);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevClearPortrait(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	// The vanilla portrait teardown ($F281): id := $FF, image cleared,
	// area palette restored.  Dialogue/window state untouched, so a
	// script can drop the portrait and keep talking.
	code.jsr(ROM::Portrait_Clear);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevEntitySayMessage(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	// Consume only Slot.  The Message index is left as the very next script
	// byte; vanilla ShowMessage's own LoadByte call consumes it below, so
	// $DB/$DC/$DD only ever advance through IScripts_LoadByte itself and are
	// never separately touched by this handler.
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Slot
	code.cmp_imm(0x08);
	code.bcs("@skip");                                        // slot >= 8: invalid
	code.tax();
	code.lda_abs_x(RAM::EntitySlotActive);                    // $02CC+slot
	code.bmi("@skip");                                        // inactive slot
	code.lda_abs_x(RAM::EntityScriptRoot);                    // $036C+slot
	code.cmp_imm(0xff);
	code.beq("@skip");                                        // no script assigned
	code.tax();                                                // X = root index 0..151
	code.lda_abs_x(ROM::IScripts_RootPointerLo);
	code.sta_zp(0xea);
	code.lda_abs_x(ROM::IScripts_RootPointerHi);
	code.sta_zp(0xeb);
	code.ldy_imm(0x00);
	code.lda_ind_y(0xea);              // A = that entity's raw context byte

	// From here down this is FaxIScripts' own already-proven, owner-passed
	// SetPortrait state machine (tools/faxiscripts_setportrait.py), operating
	// on a derived byte instead of a fresh LoadByte operand, with every exit
	// retargeted from InvokeNextAction to vanilla ShowMessage so the Message
	// index that follows Slot in the script is consumed and rendered next.
	code.cmp_imm(0x00);
	code.beq("@valid");
	code.cmp_imm(0x80);
	code.bcc("@skip");
	code.cmp_imm(0x8b);
	code.bcs("@skip");

	code.label("@valid");
	code.cmp_abs(RAM::IScriptTextBoxContext);
	code.beq("@skip");
	code.pha();
	code.lda_abs(RAM::IScriptTextBoxContext);
	code.bmi("@from_portrait");

	code.pla();
	code.beq("@store_generic");
	code.pha();
	code.jsr(ROM::TextBox_Close);
	code.pla();
	code.sta_abs(RAM::IScriptTextBoxContext);
	code.and_imm(0x7f);
	code.jsr(ROM::Portrait_LoadTiles);
	code.jsr(ROM::TextBox_OpenForPortrait);
	code.jsr(ROM::TextBox_OpenForNPC);
	code.jmp("@show");

	code.label("@store_generic");
	code.sta_abs(RAM::IScriptTextBoxContext);
	code.jmp("@show");

	code.label("@from_portrait");
	code.pla();
	code.sta_abs(RAM::IScriptTextBoxContext);
	code.beq("@to_generic");
	code.lda_abs(RAM::PortraitSavedPalette);
	code.pha();
	code.lda_abs(RAM::IScriptTextBoxContext);
	code.and_imm(0x7f);
	code.jsr(ROM::Portrait_LoadTiles);
	code.pla();
	code.sta_abs(RAM::PortraitSavedPalette);
	code.jmp("@show");

	code.label("@to_generic");
	code.jsr(ROM::Portrait_Clear);
	code.jsr(ROM::TextBox_ClearForPortraitAndText);
	code.jsr(ROM::TextBox_OpenForNPC);

	code.label("@skip");
	code.jmp("@show");

	// Inlined copy of the vanilla message loop that used to live at $82D9.
	// That entry stub has no callers anywhere in the ROM, which makes it the
	// kind of region a modding framework legitimately reclaims; FaxIScripts
	// already does exactly that with $D005-$D012 for its extended-flags boot
	// stub.  Everything the stub actually ran is live and still called here:
	// $F3F5, $87B0, $F466, $9956, and the shared close tail at $82B4.
	code.label("@show");
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.jsr(ROM::Messages_Load);
	code.label("@show_char");
	code.jsr(ROM::Portrait_Pump);
	code.jsr(ROM::Text_ShowNextChar);
	code.jsr(ROM::Text_ContinueGate);
	code.bcs("@show_close");
	code.bne("@show_char");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	code.label("@show_close");
	code.jmp(ROM::IScripts_MessageFinish);

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevShowMessageFromVar Register
word fh::HackManager::apply_AtlasDevShowMessageFromVar(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	const word Vars{ cfg_word(p_config, c::ID_HACK_SCRIPT_VAR_RAM_ADDR) };
	const byte Count{ cfg_byte(p_config, c::ID_HACK_SCRIPT_VAR_COUNT) };
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = register
	code.cmp_imm(Count); code.bcs("@invalid");
	code.tay(); code.lda_abs_y(Vars); // A = message ID
	code.cmp_imm(1); code.bcc("@invalid");
	code.cmp_imm(194); code.bcs("@invalid");
	// Inline the vanilla message loop rather than tail-entering $82DC, three
	// bytes into the entry stub at $82D9.  That stub has no callers anywhere
	// in the ROM, so it is reclaimable space, and entering it mid-routine
	// would land mid-instruction if it ever moved.  The routines below are
	// all live code the game calls itself.  A is already the message ID, so
	// the stub's own LoadByte is exactly what gets skipped.
	code.jsr(ROM::Messages_Load);
	code.label("@show_char");
	code.jsr(ROM::Portrait_Pump);
	code.jsr(ROM::Text_ShowNextChar);
	code.jsr(ROM::Text_ContinueGate);
	code.bcs("@show_close");
	code.bne("@show_char");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	code.label("@show_close");
	code.jmp(ROM::IScripts_MessageFinish);
	code.label("@invalid");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevHideTextbox(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	// $81FB is the generic vanilla End-action close path:
	// JSR $81C0 (select the dialogue rectangle), JMP $9002 (restore it).
	code.jsr(ROM::TextBox_Close);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevIfMusic Song Label: jumps when Song is the track selected.
// Music_Current holds the requested ID before the NMI picks it up and the
// same ID with bit 7 set afterwards, so both forms are compared.
word fh::HackManager::apply_AtlasDevIfMusic(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = requested song
	code.cmp_imm(music_id_bound(p_config, p_rom));             // same domain as SetMusic
	code.bcs("@not_equal");                                   // out of range: false

	code.cmp_zp(RAM::ZP_MusicCurrent);                        // pending form
	code.beq("@equal");
	code.ora_imm(0x80);
	code.cmp_zp(RAM::ZP_MusicCurrent);                        // NMI-promoted form
	code.beq("@equal");

	code.label("@not_equal");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));

	code.label("@equal");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevOpenTextbox(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	// The counterpart to AtlasDevHideTextbox.  $81E2 is the vanilla open the
	// game itself uses for an NPC conversation, called from three places: it
	// selects the dialogue rectangle, lays the frame, and points the text
	// cursor ($ea/$eb) at the rectangle origin plus two.  Text tiles only
	// exist while a box is open, so this is what makes text drawn after a
	// close visible again without forcing a portrait.
	code.jsr(ROM::TextBox_OpenForNPC);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevCloseDialogue(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	// The portrait counterpart to AtlasDevHideTextbox, which restores only
	// whichever rectangle $81C0 has selected.  A portrait conversation
	// occupies the larger portrait-and-text rectangle, so closing it needs
	// $822B, which sets that rectangle explicitly before restoring it.
	//
	// Drop the context first so the portrait tick cannot repopulate portrait
	// OAM from an NMI landing in the middle of the teardown, and so any later
	// message in the same script is handled as a plain one.
	code.lda_imm(0x00);
	code.sta_abs(RAM::IScriptTextBoxContext);
	code.jsr(ROM::Portrait_Clear);
	code.jsr(ROM::TextBox_ClearForPortraitAndText);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevIfEntityCountAtLeast Count Label
//
// Branches when at least Count of the eight entity slots are live.  This is
// the shape wave gating actually wants -- "once two of the three guards are
// down, open the door" -- and it answers it without a script variable, so it
// needs no RAM the project has not already allocated.
//
// $02CC..$02D3 is the game's own eight-slot table; bit 7 set means the slot is
// free.  The engine frees a slot itself once an entity's position byte reaches
// $F0, so an entity that walks off stops counting exactly as a killed one does.
//
// Count 0 always branches.  Count above 8 never does, because eight slots
// cannot hold nine entities.  Both fall out of the countdown below rather than
// needing a range check.
word fh::HackManager::apply_AtlasDevIfEntityCountAtLeast(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	// Count down from the operand rather than up from zero, so the threshold
	// lives in Y and the accumulator stays free for the table read.  A running
	// total would need somewhere to keep the operand across the loop, and the
	// obvious zero-page scratch ($ec..$ee) is the number converter's input --
	// borrowing it is what broke ShowNumberInMessage.
	//
	// The TAY has to come before the zero test.  LoadByte returns the operand
	// in A but leaves N and Z describing its own script-pointer increment
	// (its last flag-setting instruction is the INY), so branching straight
	// off the JSR tests the pointer, not the operand.  TAY re-derives the
	// flags from A.
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Count
	code.tay();                                               // Y = slots still needed
	code.beq("@taken");                                       // at least zero: always

	code.ldx_imm(0x07);
	code.label("@slot");
	code.lda_abs_x(RAM::EntitySlotActive);
	code.bmi("@skip");                                        // bit 7 set = free slot
	code.db(0x88);                                            // DEY -- one more live one
	code.beq("@taken");                                       // seen enough; stop early
	code.label("@skip");
	code.dex();
	code.bpl("@slot");                                        // X walks 7..0 and no lower

	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));

	code.label("@taken");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// The entity opcodes below share one operand convention, and it is worth
// stating once.  A slot operand outside 0..7 is REJECTED, never folded: the
// handler leaves the game untouched and continues.  Masking the operand with
// AND #$07 would be shorter, but it makes "slot 8" act on slot 0, which is
// worse than doing nothing because it silently moves the wrong actor.
//
// AtlasDevFreezeEntities
//
// $0426 is a plain flag, not a timer: the per-slot update loop skips every
// entity while it is nonzero, and vanilla brackets one of its own calls with
// 1 then 0.  Nothing else clears it during play, so a script that freezes
// MUST resume; ending the script while frozen leaves the game frozen.
word fh::HackManager::apply_AtlasDevFreezeEntities(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.lda_imm(0x01);
	code.sta_abs(RAM::EntityUpdateFreeze);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevResumeEntities -- the other half of AtlasDevFreezeEntities.
word fh::HackManager::apply_AtlasDevResumeEntities(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.lda_imm(0x00);
	code.sta_abs(RAM::EntityUpdateFreeze);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevIfBossPresent Label
//
// Branches when any slot holds a boss.  The boss set is category 7 of the
// bank-14 sprite category table -- exactly {$11,$12} and [$2D..$33] -- which
// cannot be read from here, because bank 14 is unmapped while bank-12 code
// runs and the table has no fixed-bank copy.  The constants are therefore
// inlined.  A free slot holds $ff and an inactive one has bit 7 set, so
// neither can match any of these identities.
word fh::HackManager::apply_AtlasDevIfBossPresent(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.ldy_imm(0x07);
	code.label("@slot");
	code.lda_abs_y(RAM::EntitySlotActive);
	code.cmp_imm(0x11);
	code.beq("@present");
	code.cmp_imm(0x12);
	code.beq("@present");
	code.cmp_imm(0x2d);
	code.bcc("@next");
	code.cmp_imm(0x34);
	code.bcc("@present");
	code.label("@next");
	code.db(0x88);              // DEY
	code.bpl("@slot");

	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));
	code.label("@present");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevIfEntityTypePresent Type Label
//
// Branches when any slot holds the given entity identity.  Identities run to
// $64, and the guard matters: an unclamped $ff would match every EMPTY slot
// and report the room as full of whatever was asked for.
word fh::HackManager::apply_AtlasDevIfEntityTypePresent(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Type
	code.cmp_imm(0x65);
	code.bcs("@absent");
	code.ldy_imm(0x07);
	code.label("@slot");
	code.cmp_abs_y(RAM::EntitySlotActive);
	code.beq("@present");
	code.db(0x88);              // DEY
	code.bpl("@slot");

	code.label("@absent");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));
	code.label("@present");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevIfEntitySlotActive Slot Label
//
// Branches when the slot holds a live entity.  There is deliberately no
// negated form: invert the branch target instead.
word fh::HackManager::apply_AtlasDevIfEntitySlotActive(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Slot
	code.cmp_imm(0x08);
	code.bcs("@inactive");      // never read past $02d3
	code.tax();
	code.lda_abs_x(RAM::EntitySlotActive);
	code.bmi("@inactive");      // bit 7 set = free
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	code.label("@inactive");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevIfEntityHidden Slot Label
//
// Reads the same flag bit AtlasDevSetEntityHidden writes and the engine's own
// sword-hit test consults.  An invalid slot is not hidden, matching
// AtlasDevIfEntitySlotActive's treatment of one.
word fh::HackManager::apply_AtlasDevIfEntityHidden(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Slot
	code.cmp_imm(0x08);
	code.bcs("@visible");
	code.tax();
	code.lda_abs_x(RAM::EntityFlags);
	code.and_imm(0x10);
	code.beq("@visible");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	code.label("@visible");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevSetEntityHidden Slot Hidden
//
// Bit 4 of the per-slot flag byte is the engine's own hidden test.  Zero
// shows, nonzero hides; the entity's behaviour keeps running either way, so
// this hides an actor without removing it.
word fh::HackManager::apply_AtlasDevSetEntityHidden(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Slot
	code.cmp_imm(0x08);
	code.bcs("@drop");
	code.tax();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Hidden
	code.cmp_imm(0x00);         // LoadByte's own flags describe its pointer
	code.beq("@show");
	code.lda_abs_x(RAM::EntityFlags);
	code.ora_imm(0x10);
	code.sta_abs_x(RAM::EntityFlags);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	code.label("@show");
	code.lda_abs_x(RAM::EntityFlags);
	code.and_imm(0xef);
	code.sta_abs_x(RAM::EntityFlags);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	// An invalid slot still has to consume its second operand, or the
	// interpreter would read the Hidden byte as the next opcode.
	code.label("@drop");
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevSetEntityHealth Slot Health
//
// $0344,X is the live HP the damage code decrements.  Death fires on
// subtract-borrow rather than on zero, so Health 0 means "dies to the next
// hit", not "dead".
word fh::HackManager::apply_AtlasDevSetEntityHealth(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Slot
	code.cmp_imm(0x08);
	code.bcs("@drop");
	code.tax();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Health
	code.sta_abs_x(RAM::EntityHealth);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	code.label("@drop");
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevDamageEntity Slot Damage
//
// Respects the entity's hit window, plays the normal hit sound and starts the
// normal eight-frame flinch. Lethal damage enters the weapon-death tail, so
// experience, boss deaths and delayed drops stay under the game's control.
// Like ordinary damage, HP 0 survives until another positive hit borrows.
word fh::HackManager::apply_AtlasDevDamageEntity(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Slot
	code.cmp_imm(0x08);
	code.bcs("@reject");
	code.tax();
	code.lda_abs_x(RAM::EntitySlotActive);
	code.bmi("@reject");
	code.lda_abs_x(RAM::EntityHitStun);
	code.bne("@reject");
	code.lda_abs_x(RAM::EntityMagicState);
	code.bpl("@reject");

	// The normal weapon path accepts category 0 enemies and category 7 bosses.
	// Their identity ranges come from the same bank-14 table used by
	// AtlasDevIfBossPresent, which is not mapped while this handler runs.
	code.lda_abs_x(RAM::EntitySlotActive);
	code.beq("@combat");                         // $00
	code.cmp_imm(0x03);
	code.bcc("@reject");                         // $01-$02
	code.cmp_imm(0x0a);
	code.bcc("@combat");                         // $03-$09
	code.cmp_imm(0x0b);
	code.bcc("@reject");                         // $0a
	code.cmp_imm(0x13);
	code.bcc("@combat");                         // $0b-$12
	code.cmp_imm(0x15);
	code.bcc("@reject");                         // $13-$14
	code.cmp_imm(0x34);
	code.bcc("@combat");                         // $15-$33
	code.cmp_imm(0x46);
	code.bcc("@reject");                         // $34-$45
	code.cmp_imm(0x48);
	code.bcc("@combat");                         // $46-$47

	code.label("@reject");
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	code.label("@combat");
	code.txa();
	code.pha();                                      // stack: [slot]
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Damage
	code.cmp_imm(0x00);
	code.beq("@zero");
	code.pha();                                      // stack: [slot, damage]

	// Weapon hits copy the player's facing bit to the enemy. The hit-window
	// update then moves the enemy in the attack direction.
	code.lda_zp(RAM::ZP_PlayerState);
	code.asl_a(); code.asl_a();                      // player bit 6 -> carry
	code.lda_abs_x(RAM::EntityFlags);
	code.and_imm(0xfe);
	code.adc_imm(0x00);
	code.sta_abs_x(RAM::EntityFlags);
	code.lda_imm(0x02);
	code.jsr(ROM::Sound_PlayEffect);
	code.lda_imm(0x08);

	// Read both saved operands from the stack. This keeps the subtraction
	// independent of shared zero-page scratch bytes across an interrupt.
	code.tsx();
	code.db(0xbc); code.dw(0x0102);                 // LDY $0102,X: slot
	code.db(0x99); code.dw(RAM::EntityHitStun);     // STA $034C,Y
	code.lda_abs_y(RAM::EntityHealth);
	code.sec();
	code.sbc_abs_x(0x0101);                         // damage
	code.db(0x99); code.dw(RAM::EntityHealth);      // STA $0344,Y
	code.bcc("@lethal");
	code.pla(); code.pla();
	code.jmp("@done");

	code.label("@zero");
	code.pla();                                      // discard slot
	code.jmp("@done");

	code.label("@lethal");
	code.pla(); code.pla();                         // discard damage and slot
	code.tya();
	code.tax();

	// The experience routine reloads X from $0378. Point it at this slot for
	// the death call, then restore the entity loop's previous slot.
	code.lda_abs(RAM::CurrentEntitySlot);
	code.pha();
	code.txa();
	code.sta_abs(RAM::CurrentEntitySlot);
	code.jsr(cfg_word(p_config, c::ID_ROM_VANILLA_FAR_CALL));
	code.db(ROM::TransitionBank);
	code.dw(ROM::EntityWeaponDeathTail - 1);
	code.pla();
	code.sta_abs(RAM::CurrentEntitySlot);

	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevHealEntity Slot Amount
//
// Entity slots do not keep a separate maximum HP value. Healing therefore
// adds to live HP and clamps at $ff instead of wrapping through zero.
word fh::HackManager::apply_AtlasDevHealEntity(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Slot
	code.cmp_imm(0x08);
	code.bcs("@drop");
	code.tax();
	code.lda_abs_x(RAM::EntitySlotActive);
	code.bmi("@drop");
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Amount
	code.clc();
	code.adc_abs_x(RAM::EntityHealth);
	code.bcc("@store");
	code.lda_imm(0xff);
	code.label("@store");
	code.sta_abs_x(RAM::EntityHealth);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	code.label("@drop");
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevSetEntityInvincible Slot Frames
//
// $034C,X is the byte vanilla's own weapon-hit handler sets to 8 on every
// successful hit and the death path clears.  The per-slot dispatch loop skips
// the entire collision-response block while it is nonzero, then decrements it,
// so this reuses the existing i-frame window rather than adding a hook.
// Frames 0 clears it immediately, matching the death path.
word fh::HackManager::apply_AtlasDevSetEntityInvincible(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Slot
	code.cmp_imm(0x08);
	code.bcs("@drop");
	code.tax();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Frames
	code.sta_abs_x(RAM::EntityHitStun);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	code.label("@drop");
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevFaceEntityToPlayer Slot
//
// Calls the same horizontal-facing helper used by behavior scripts. If both
// are on the same X coordinate, the entity keeps its current direction.
word fh::HackManager::apply_AtlasDevFaceEntityToPlayer(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Slot
	code.cmp_imm(0x08);
	code.bcs("@done");
	code.tax();
	code.lda_abs_x(RAM::EntitySlotActive);
	code.bmi("@done");
	code.jsr(cfg_word(p_config, c::ID_ROM_VANILLA_FAR_CALL));
	code.db(ROM::TransitionBank);
	code.dw(ROM::EntityFacePlayerX - 1);

	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevKnockbackEntity Slot Direction Profile
//
// Starts the same horizontal launch state machine used by vanilla magic hits.
// Profile 0 is 3 px/frame for 4 frames, profile 1 is 2 px/frame for 8 frames,
// and profile 2 is 4 px/frame until a wall. Existing launch state is replaced.
// This is deliberately separate from EntityHitStun: that counter flashes and
// pauses a slot, and while nonzero it defers launch movement rather than
// participating in it.
word fh::HackManager::apply_AtlasDevKnockbackEntity(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Slot
	code.cmp_imm(0x08);
	code.bcs("@drop");
	code.tax();
	code.lda_abs_x(RAM::EntitySlotActive);
	code.bmi("@drop");

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Direction
	code.pha();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Profile
	code.cmp_imm(0x03);
	code.bcs("@invalid_profile");
	code.sta_abs_x(RAM::EntityMagicState);
	code.cmp_imm(0x00);
	code.beq("@profile_zero");
	code.cmp_imm(0x01);
	code.beq("@profile_one");
	code.lda_imm(0xff);                             // profile 2: until wall
	code.bne("@store_counter");

	code.label("@profile_zero");
	code.lda_imm(0x04);
	code.bne("@store_counter");

	code.label("@profile_one");
	code.lda_imm(0x08);

	code.label("@store_counter");
	code.sta_abs_x(RAM::EntityMagicCounter);
	code.pla();
	code.cmp_imm(0x01);                            // carry = Direction != 0
	code.lda_abs_x(RAM::EntityFlags);
	code.and_imm(0xfe);
	code.adc_imm(0x00);
	code.sta_abs_x(RAM::EntityFlags);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	code.label("@invalid_profile");
	code.pla();
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	// Invalid and inactive slots still consume Direction and Profile so the
	// next byte in the script is always interpreted as an opcode.
	code.label("@drop");
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevSetEntityBehavior Slot Behaviour
//
// Selects one of the engine's own behaviours and clears the behaviour-ready
// flag so its initializer runs on the next tick.  Bit 7 is masked off because
// it means "run BScript ops" rather than "dispatch a behaviour".  Behaviour 6
// is refused: the dispatcher special-cases it into an unrelated jump.
word fh::HackManager::apply_AtlasDevSetEntityBehavior(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Slot
	code.cmp_imm(0x08);
	code.bcs("@drop");
	code.tax();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Behaviour
	code.and_imm(0x7f);
	code.cmp_imm(0x06);
	code.beq("@done");
	code.sta_abs_x(RAM::EntityOpsMode);
	code.lda_abs_x(RAM::EntityFlags);
	code.and_imm(0xbf);         // clear ready, so the initializer runs
	code.sta_abs_x(RAM::EntityFlags);
	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	code.label("@drop");
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevSetEntitySpeed Slot Fraction Whole
//
// Walker behaviours cache their speed per slot and copy it into the per-tick
// delta every frame, so writing the cache changes how fast the entity walks.
// This reaches the walker pair only (behaviours 0 and 4); flyers keep their
// velocity elsewhere and are unaffected.  A behaviour restart re-reads the ROM
// operand and overwrites this.
word fh::HackManager::apply_AtlasDevSetEntitySpeed(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Slot
	code.cmp_imm(0x08);
	code.bcs("@drop");
	code.tax();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Fraction
	code.sta_abs_x(RAM::EntitySpeedFraction);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Whole
	code.sta_abs_x(RAM::EntitySpeedWhole);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	code.label("@drop");
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevSetEntityFacing Slot Direction
//
// Bit 0 of the per-slot flag byte is the engine's own facing bit.  Direction 0
// faces left, anything else faces right.  An inactive slot is left alone.
word fh::HackManager::apply_AtlasDevSetEntityFacing(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Slot
	code.cmp_imm(0x08);
	code.bcs("@drop");
	code.tax();
	code.lda_abs_x(RAM::EntitySlotActive);
	code.bmi("@drop");          // free slot: consume the operand and do nothing
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Direction
	code.cmp_imm(0x00);         // LoadByte's own flags describe its pointer
	code.beq("@left");
	code.lda_abs_x(RAM::EntityFlags);
	code.ora_imm(0x01);
	code.sta_abs_x(RAM::EntityFlags);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	code.label("@left");
	code.lda_abs_x(RAM::EntityFlags);
	code.and_imm(0xfe);
	code.sta_abs_x(RAM::EntityFlags);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	code.label("@drop");
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevEntityFieldToVar Slot Field Register
//
// Reads one per-slot byte into a script register.  Both entity array groups
// have stride 8, so the address is base + field*8 + slot with no table:
// fields 0-5 from $02CC (identity, ops mode, flags, phase, speed fraction,
// speed whole) and fields 6-11 from $0344 (HP, hit-stun, program lo, program
// hi, $0364, dialogue entrypoint).  A field of 12 or above folds to 0, which
// reads the identity; that is harmless because this opcode only ever reads.
// An out-of-range slot is rejected, and still consumes both remaining
// operands so the interpreter cannot mistake one for the next opcode.
word fh::HackManager::apply_AtlasDevEntityFieldToVar(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	const word Vars{ cfg_word(p_config, c::ID_HACK_SCRIPT_VAR_RAM_ADDR) };
	const byte VarCount{ cfg_byte(p_config, c::ID_HACK_SCRIPT_VAR_COUNT) };

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Slot
	code.cmp_imm(0x08);
	code.bcs("@drop_two");
	code.pha();                 // stack: [slot] -- no zero page is borrowed

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Field
	code.cmp_imm(0x0c);
	code.bcc("@field_ok");
	code.lda_imm(0x00);
	code.label("@field_ok");
	code.cmp_imm(0x06);
	code.bcc("@low_group");

	code.sbc_imm(0x06);         // carry is set by the CMP
	code.asl_a(); code.asl_a(); code.asl_a();
	code.tsx();
	code.clc();
	code.adc_abs_x(0x0101);     // + slot, read from its stack cell
	code.tax();
	code.lda_abs_x(RAM::EntityHealth);   // $0344 group
	code.jmp("@store");

	code.label("@low_group");
	code.asl_a(); code.asl_a(); code.asl_a();
	code.tsx();
	code.clc();
	code.adc_abs_x(0x0101);
	code.tax();
	code.lda_abs_x(RAM::EntitySlotActive); // $02CC group

	code.label("@store");
	code.pha();                 // stack: [slot, value] -- LoadByte destroys Y
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Register
	code.cmp_imm(VarCount);
	code.bcc("@reg_ok");
	code.lda_imm(0x00);
	code.label("@reg_ok");
	code.tax();
	code.pla();                 // A = value
	code.sta_abs_x(Vars);
	code.pla();                 // discard the slot; stack balanced
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	code.label("@drop_two");
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevDrawVarNumber Register X Y Digits
//
// Draws a script register as a zero-padded decimal at a raw tile position,
// through $FA03, the routine the HUD itself uses.  Digit tiles are resident
// in gameplay CHR, so nothing needs uploading, and the write goes through the
// buffered PPU queue.  This is the readable alternative to
// AtlasDevShowNumberInMessage: the digits land wherever the script says,
// never over the dialogue text, and a later draw at the same position simply
// replaces the earlier number.  The tiles persist like any background tiles
// until the screen is redrawn.
//
// Digits clamps to 1..7, $FA03's own legal range.  X and Y are raw tile
// coordinates; numbers are not boxes, so there is no evenness constraint.
word fh::HackManager::apply_AtlasDevDrawVarNumber(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	const word Vars{ cfg_word(p_config, c::ID_HACK_SCRIPT_VAR_RAM_ADDR) };
	const byte VarCount{ cfg_byte(p_config, c::ID_HACK_SCRIPT_VAR_COUNT) };

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Register
	code.cmp_imm(VarCount);
	code.bcc("@reg_ok");
	code.lda_imm(0x00);
	code.label("@reg_ok");
	code.tax();
	code.lda_abs_x(Vars);
	// $ec/$ed/$ee are the converter's own 24-bit input, $ea/$eb its position
	// input; filling them here is the intended calling convention, not a
	// borrow, and nothing runs between the fill and the JSR.
	code.sta_zp(0xec);
	code.lda_imm(0x00);
	code.sta_zp(0xed);
	code.sta_zp(0xee);

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = X tile
	code.sta_zp(0xea);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Y tile
	code.sta_zp(0xeb);

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Digits
	code.cmp_imm(0x01);
	code.bcs("@lo_ok");
	code.lda_imm(0x01);
	code.label("@lo_ok");
	code.cmp_imm(0x08);
	code.bcc("@hi_ok");
	code.lda_imm(0x07);
	code.label("@hi_ok");
	code.tay();
	code.jsr(ROM::Number_DrawAtPos);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevGetLocationToVars WorldRegister ScreenRegister
word fh::HackManager::apply_AtlasDevGetLocationToVars(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	const word Vars{ cfg_word(p_config, c::ID_HACK_SCRIPT_VAR_RAM_ADDR) };
	const byte VarCount{ cfg_byte(p_config, c::ID_HACK_SCRIPT_VAR_COUNT) };

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); code.pha();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); code.pha();
	code.tsx(); // $0102,X = world register; $0101,X = screen register
	code.lda_abs_x(0x0102); code.cmp_imm(VarCount); code.bcs("@done");
	code.lda_abs_x(0x0101); code.cmp_imm(VarCount); code.bcs("@done");
	code.lda_abs_x(0x0102); code.cmp_abs_x(0x0101); code.beq("@done");

	code.lda_abs_x(0x0102); code.tay();
	code.lda_zp(RAM::ZP_CurrentWorld); code.db(0x99); code.dw(Vars);
	code.lda_abs_x(0x0101); code.tay();
	code.lda_zp(RAM::ZP_CurrentScreen); code.db(0x99); code.dw(Vars);

	code.label("@done"); code.pla(); code.pla();
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevGetPlayerPositionToVars XRegister YRegister
word fh::HackManager::apply_AtlasDevGetPlayerPositionToVars(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
	word helper_get_player_block_pos_addr) const {
	klib::Asm6502 code;
	const word Vars{ cfg_word(p_config, c::ID_HACK_SCRIPT_VAR_RAM_ADDR) };
	const byte VarCount{ cfg_byte(p_config, c::ID_HACK_SCRIPT_VAR_COUNT) };

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); code.pha();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); code.pha();
	code.tsx(); // $0102,X = X register; $0101,X = Y register
	code.lda_abs_x(0x0102); code.cmp_imm(VarCount); code.bcs("@done");
	code.lda_abs_x(0x0101); code.cmp_imm(VarCount); code.bcs("@done");
	code.lda_abs_x(0x0102); code.cmp_abs_x(0x0101); code.beq("@done");

	// Use the same player-center conversion as IfYX.
	code.jsr(helper_get_player_block_pos_addr);
	code.txa(); code.pha(); // packed block position: YYYYXXXX
	code.tsx();             // $0103,X = X register; $0102,X = Y register

	code.db(0xbc); code.dw(0x0103); // LDY $0103,X
	code.lda_abs_x(0x0101); code.and_imm(0x0f);
	code.db(0x99); code.dw(Vars);

	code.db(0xbc); code.dw(0x0102); // LDY $0102,X
	code.lda_abs_x(0x0101); code.lsr_a(4);
	code.db(0x99); code.dw(Vars);
	code.pla();

	code.label("@done"); code.pla(); code.pla();
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevVarBitOp Register Operation Value
// Operation: 0 = AND, 1 = OR, 2 = XOR.
word fh::HackManager::apply_AtlasDevVarBitOp(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr, word p_var_operand_helper_addr) const {
	klib::Asm6502 code;
	const word Vars{ cfg_word(p_config, c::ID_HACK_SCRIPT_VAR_RAM_ADDR) };
	const word LoadByte{ cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE) };

	code.jsr(p_var_operand_helper_addr); // X = register, A = operation, C = invalid
	code.sta_zp(RAM::ZP_e2);
	code.jsr(LoadByte); // A = value; LoadByte keeps X and the carry
	code.bcs("@done");
	code.sta_zp(RAM::ZP_e3);
	code.lda_abs_x(Vars);
	code.ldy_zp(RAM::ZP_e2);
	code.beq("@and");
	code.dey();
	code.beq("@or");
	code.dey();
	code.bne("@done");
	code.eor_zp(RAM::ZP_e3);
	code.jmp("@store");
	code.label("@or");
	code.ora_zp(RAM::ZP_e3);
	code.jmp("@store");
	code.label("@and");
	code.and_zp(RAM::ZP_e3);
	code.label("@store");
	code.sta_abs_x(Vars);
	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevVarShift Register Direction Count
// Direction: 0 = left, 1 = right. Counts above seven produce zero.
word fh::HackManager::apply_AtlasDevVarShift(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr, word p_var_operand_helper_addr) const {
	klib::Asm6502 code;
	const word Vars{ cfg_word(p_config, c::ID_HACK_SCRIPT_VAR_RAM_ADDR) };
	const word LoadByte{ cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE) };

	code.jsr(p_var_operand_helper_addr); // X = register, A = direction, C = invalid
	code.sta_zp(RAM::ZP_e2);
	code.jsr(LoadByte); // A = count; LoadByte keeps X and the carry
	code.bcs("@done");
	code.tay();
	code.lda_zp(RAM::ZP_e2);
	code.beq("@left");
	code.cmp_imm(0x01);
	code.bne("@done");
	code.cpy_imm(0x08);
	code.bcs("@zero");
	code.lda_abs_x(Vars);
	code.cpy_imm(0x00);
	code.beq("@store");
	code.label("@right_loop");
	code.lsr_a();
	code.dey();
	code.bne("@right_loop");
	code.beq("@store");
	code.label("@left");
	code.cpy_imm(0x08);
	code.bcs("@zero");
	code.lda_abs_x(Vars);
	code.cpy_imm(0x00);
	code.beq("@store");
	code.label("@left_loop");
	code.asl_a();
	code.dey();
	code.bne("@left_loop");
	code.beq("@store");
	code.label("@zero");
	code.lda_imm(0x00);
	code.label("@store");
	code.sta_abs_x(Vars);
	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevClampVar Register Minimum Maximum
word fh::HackManager::apply_AtlasDevClampVar(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr, word p_var_operand_helper_addr) const {
	klib::Asm6502 code;
	const word Vars{ cfg_word(p_config, c::ID_HACK_SCRIPT_VAR_RAM_ADDR) };
	const word LoadByte{ cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE) };

	code.jsr(p_var_operand_helper_addr); // X = register, A = minimum, C = invalid
	code.sta_zp(RAM::ZP_e2);
	code.jsr(LoadByte); // A = maximum; LoadByte keeps X and the carry
	code.bcs("@done");
	code.sta_zp(RAM::ZP_e3);
	code.cmp_zp(RAM::ZP_e2);
	code.bcc("@done"); // maximum below minimum: leave the register alone
	code.lda_abs_x(Vars);
	code.cmp_zp(RAM::ZP_e2);
	code.bcc("@minimum");
	code.cmp_zp(RAM::ZP_e3);
	code.beq("@done");
	code.bcc("@done");
	code.lda_zp(RAM::ZP_e3);
	code.bcs("@store"); // carry is still set from the compare
	code.label("@minimum");
	code.lda_zp(RAM::ZP_e2);
	code.label("@store");
	code.sta_abs_x(Vars);
	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevIfVarMask Register Mask Expected Label
word fh::HackManager::apply_AtlasDevIfVarMask(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr, word p_var_operand_helper_addr) const {
	klib::Asm6502 code;
	const word Vars{ cfg_word(p_config, c::ID_HACK_SCRIPT_VAR_RAM_ADDR) };
	const word LoadByte{ cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE) };

	code.jsr(p_var_operand_helper_addr); // X = register, A = mask, C = invalid
	code.sta_zp(RAM::ZP_e2);
	code.jsr(LoadByte); // A = expected; LoadByte keeps X and the carry
	code.bcs("@false");
	code.sta_zp(RAM::ZP_e3);

	// Expected may only contain bits selected by Mask.
	code.lda_zp(RAM::ZP_e2);
	code.eor_imm(0xff);
	code.and_zp(RAM::ZP_e3);
	code.bne("@false");
	code.lda_abs_x(Vars);
	code.and_zp(RAM::ZP_e2);
	code.cmp_zp(RAM::ZP_e3);
	code.bne("@false");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));
	code.label("@false");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));
	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevIfPlayerFacing Direction Label: jumps when the player faces the
// requested way; even values mean left, odd mean right. $A4 bit 6 is the
// engine's own facing bit, clear for left and set for right, so the test
// reads the same state the sprite flipper does.
word fh::HackManager::apply_AtlasDevIfPlayerFacing(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.and_imm(0x01);
	code.beq("@want_left");
	code.lda_zp(RAM::ZP_PlayerState);
	code.and_imm(0x40);
	code.bne("@true");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));

	code.label("@want_left");
	code.lda_zp(RAM::ZP_PlayerState);
	code.and_imm(0x40);
	code.beq("@true");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));

	code.label("@true");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevIfPlayerClimbing Label: jumps while the player is actively on a
// ladder. Goes through the same fixed-bank predicate the movement code
// itself uses; carry comes back set only during an actual climb.
word fh::HackManager::apply_AtlasDevIfPlayerClimbing(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_PLAYER_ISCLIMBING));
	code.bcs("@true");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));
	code.label("@true");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevIfPlayerGrounded Label: jumps when the player stands on ground.
// Grounded here means none of the engine's jumping, falling or climbing
// state bits are set, so a jump's landing frame answers true.
word fh::HackManager::apply_AtlasDevIfPlayerGrounded(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.lda_zp(RAM::ZP_PlayerState);
	code.and_imm(0x15);
	code.beq("@true");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));
	code.label("@true");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevIfPlayerAttacking Label: $A4 bit 7 is a sword swing in progress.
word fh::HackManager::apply_AtlasDevIfPlayerAttacking(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.lda_zp(RAM::ZP_PlayerState);
	code.bmi("@true");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));
	code.label("@true");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevIfPlayerInvincible Label: the nonzero hurt timer blocks damage.
word fh::HackManager::apply_AtlasDevIfPlayerInvincible(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.lda_zp(RAM::ZP_PlayerInvincibilityTimer);
	code.bne("@true");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));
	code.label("@true");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevIfPlayerDead Label: jumps inside the death dialogue. HP cannot
// answer this; the death path clears its one-shot latch before the script
// starts, and fatal fixed-point damage can leave a nonzero fractional HP
// byte, so zero-versus-nonzero lies in both directions. What is truthful:
// the death call enters IScripts_Begin with $ff, which maps to reserved
// root $1f and is stored at $0200 for the dialogue. Testing that root
// needs no hook and cannot false-positive in ordinary play.
word fh::HackManager::apply_AtlasDevIfPlayerDead(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.lda_abs(RAM::CurrentIScriptRoot);
	code.cmp_imm(0x1f);
	code.beq("@true");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));
	code.label("@true");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevIfSelectedWeapon Weapon Label
word fh::HackManager::apply_AtlasDevIfSelectedWeapon(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.cmp_abs(RAM::SelectedWeapon);
	code.beq("@true");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));
	code.label("@true");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevIfSelectedMagic Magic Label
word fh::HackManager::apply_AtlasDevIfSelectedMagic(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.cmp_abs(RAM::SelectedMagic);
	code.beq("@true");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));
	code.label("@true");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevIfSelectedItem Item Label: true when the selected usable item is
// this one. takes the item define, so nothing outside the usable item
// category matches
word fh::HackManager::apply_AtlasDevIfSelectedItem(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.cmp_imm(0x80); // usable items are $80..$9f
	code.bcc("@false");
	code.cmp_imm(0xa0);
	code.bcs("@false");
	code.and_imm(0x1f);
	code.cmp_abs(RAM::SelectedItem);
	code.beq("@true");
	code.label("@false");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));
	code.label("@true");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevIfEquippedItem Item Label: true when the item is the selected one
// in its own category (weapon, armour, shield, magic, usable item). the
// category comes from the item define through the game's decoder, so one
// opcode covers all five selection cells
word fh::HackManager::apply_AtlasDevIfEquippedItem(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.cmp_imm(0xa0); // no selection cell above category 4
	code.bcs("@false");
	code.sta_zp(RAM::ZP_e2);
	code.jsr(cfg_word(p_config, c::ID_ROM_ITEM_DECODECATEGORY)); // A = category
	code.tay();
	code.lda_zp(RAM::ZP_e2);
	code.and_imm(0x1f);
	code.cmp_abs_y(RAM::SelectedWeapon); // $03bd + category
	code.beq("@true");
	code.label("@false");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));
	code.label("@true");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevEquipItem Item: equip an owned item through the game's equip
// routine. special items, items the player lacks and an already selected
// item do nothing
word fh::HackManager::apply_AtlasDevEquipItem(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.cmp_imm(0xa0);
	code.bcs("@done");
	code.ldx_imm(0x07);
	code.label("@special");
	code.cmp_abs_x(cfg_word(p_config, c::ID_ROM_ITEM_SPECIALIDTABLE));
	code.beq("@done");
	code.dex();
	code.bpl("@special");
	code.sta_zp(RAM::ZP_e2);
	code.jsr(cfg_word(p_config, c::ID_ROM_ITEM_DECODECATEGORY));
	code.tay();
	code.lda_zp(RAM::ZP_e2);
	code.and_imm(0x1f);
	code.cmp_abs_y(RAM::SelectedWeapon); // already selected in its category
	code.beq("@done");
	code.lda_zp(RAM::ZP_e2);
	code.jsr(cfg_word(p_config, c::ID_ROM_PLAYER_LACKSITEM)); // carry set when not owned
	code.bcs("@done");
	code.lda_zp(RAM::ZP_e2);
	code.jsr(cfg_word(p_config, c::ID_ROM_PLAYER_EQUIP));
	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevRemoveAllItems Item: take every carried copy of an item with
// eight calls of the game's removal routine (eight is the largest category
// capacity). the routine refuses special items itself
word fh::HackManager::apply_AtlasDevRemoveAllItems(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.cmp_imm(0xa0);
	code.bcs("@done");
	code.sta_zp(RAM::ZP_e2);
	code.ldx_imm(0x08);
	code.label("@remove");
	code.txa();
	code.pha();
	code.lda_zp(RAM::ZP_e2);
	code.jsr(cfg_word(p_config, c::ID_ROM_PLAYER_REMOVEITEM));
	code.pla();
	code.tax();
	code.dex();
	code.bne("@remove");
	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevUseSelectedItem: apply the selected usable item's effect like the
// menu does, entered at the effect tails so the interpreter's pointers are
// not reloaded mid-script. red potion, wing boots and hourglass; anything
// else selected does nothing
word fh::HackManager::apply_AtlasDevUseSelectedItem(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.lda_abs(RAM::SelectedItem);
	code.cmp_imm(0x10); // red potion
	code.beq("@potion");
	code.cmp_imm(0x0f); // wing boots
	code.beq("@boots");
	code.cmp_imm(0x0d); // hourglass
	code.bne("@done");
	code.jsr(ROM::UseHourGlassEffect);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	code.label("@potion");
	code.jsr(ROM::UseRedPotionEffect);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	code.label("@boots");
	code.jsr(ROM::UseWingBootsEffect);
	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevIfInventoryFull Item Label: jump when the item's own list is full,
// the check the shop makes before a sale; GetItem would write over the last
// item of that list. special items are flags and ids from $a0 have no list,
// so neither ever jumps
word fh::HackManager::apply_AtlasDevIfInventoryFull(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.cmp_imm(0xa0);
	code.bcs("@room");
	code.ldx_imm(0x07);
	code.label("@special");
	code.cmp_abs_x(cfg_word(p_config, c::ID_ROM_ITEM_SPECIALIDTABLE));
	code.beq("@room");
	code.dex();
	code.bpl("@special");
	code.jsr(cfg_word(p_config, c::ID_ROM_ITEM_DECODECATEGORY)); // A = list 0-4
	code.tax();
	code.lda_abs_x(RAM::InventoryCounts);
	code.cmp_abs_x(cfg_word(p_config, c::ID_ROM_INVENTORY_CAPACITIES));
	code.bcc("@room");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));
	code.label("@room");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevClearCarriedInventory: zero the five ordinary counts, the live
// lengths the game reads. equipment, selections and special items survive
word fh::HackManager::apply_AtlasDevClearCarriedInventory(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.lda_imm(0x00);
	code.sta_abs(RAM::Inventory_WeaponsCount);
	code.sta_abs(RAM::Inventory_ArmorsCount);
	code.sta_abs(RAM::Inventory_ShieldsCount);
	code.sta_abs(RAM::Inventory_MagicsCount);
	code.sta_abs(RAM::Inventory_ItemsCount);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevDamagePlayer Amount: hurt the player through the game's own hurt
// pipeline, not an hp poke: stage the amount, hurt sound, the touch
// handler's invincibility window, the knockback bit, then Player_ReduceHP
// (16-bit subtract, clamp, hud bar, Elixir or death latch). a strictly
// fatal hit with the Elixir bit set makes Player_ReduceHP run the Elixir
// script synchronously, which replaces the interpreter's pointers; that one
// path is predicted and ends with RTS instead of continuing a script that
// is gone
word fh::HackManager::apply_AtlasDevDamagePlayer(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // amount
	code.sta_abs(RAM::DamageAmount);
	code.lda_imm(0x00);
	code.sta_abs(RAM::DamageAmountFraction);
	code.lda_imm(0x04); // hurt sound
	code.jsr(ROM::Sound_PlayEffect);
	code.lda_imm(0x3c);
	code.sta_zp(RAM::ZP_PlayerInvincibilityTimer);
	code.lda_zp(RAM::ZP_PlayerStatus);
	code.ora_imm(0x02);
	code.sta_zp(RAM::ZP_PlayerStatus);
	code.lda_abs(RAM::PlayerHP);
	code.cmp_abs(RAM::DamageAmount);
	code.bcs("@continue"); // not strictly fatal
	code.lda_abs(RAM::SpecialItemBitfield);
	code.and_imm(0x08); // Elixir
	code.beq("@continue");
	code.jsr(ROM::Player_ReduceHP);
	code.rts(); // the Elixir script ran; the outer script is gone
	code.label("@continue");
	code.jsr(ROM::Player_ReduceHP);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevSetInvincibilityFrames Frames: set the hurt/invincibility timer
// the damage gate reads. 0 cancels it; values above $39 also shove, by the
// per-frame tick's own design
word fh::HackManager::apply_AtlasDevSetInvincibilityFrames(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // frames
	code.sta_zp(RAM::ZP_PlayerInvincibilityTimer);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevKnockbackPlayer Direction Strength: shove the player left (0) or
// right (1) the way a hit does: $39 + strength shove frames at 8 px/frame
// (the leftover $39 ticks are the usual invincibility), facing toward the
// shove, knockback bit, hurt sound. the shove plays out after the script
// ends, since the world is frozen while it runs
word fh::HackManager::apply_AtlasDevKnockbackPlayer(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // direction
	code.and_imm(0x01);
	code.sta_zp(RAM::ZP_e2);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // strength
	code.cmp_imm(0xc7);
	code.bcc("@strength_ok");
	code.lda_imm(0xc6); // the timer must not wrap
	code.label("@strength_ok");
	code.clc();
	code.adc_imm(0x39);
	code.sta_zp(RAM::ZP_PlayerInvincibilityTimer);
	code.lda_zp(RAM::ZP_PlayerState);
	code.and_imm(0xbf); // face left
	code.ldx_zp(RAM::ZP_e2);
	code.bne("@facing_set");
	code.ora_imm(0x40); // shoved left: face right, toward the source
	code.label("@facing_set");
	code.sta_zp(RAM::ZP_PlayerState);
	code.lda_zp(RAM::ZP_PlayerStatus);
	code.ora_imm(0x02);
	code.sta_zp(RAM::ZP_PlayerStatus);
	code.lda_imm(0x04);
	code.jsr(ROM::Sound_PlayEffect);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevForceJump Curve: start a jump from the given point of the 32-step
// jump curve on the first frame after the script (0 = a full jump, $10-$1f
// start mid-fall). the curve updater does the rest, ceiling and landing
// included, without the button and can-act gates that guard natural jumps
word fh::HackManager::apply_AtlasDevForceJump(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // curve
	code.and_imm(0x1f);
	code.sta_zp(RAM::ZP_PlayerJumpIndex);
	code.lda_zp(RAM::ZP_PlayerState);
	code.ora_imm(0x03); // jumping
	code.sta_zp(RAM::ZP_PlayerState);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevSetPlayerVelocity Fraction Whole: set the horizontal speed pair
// the mover applies each walking frame, fraction then whole pixels like
// SetEntitySpeed. transient by nature: the acceleration ramp, a knockback
// or a turn overwrite it
word fh::HackManager::apply_AtlasDevSetPlayerVelocity(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // fraction
	code.sta_zp(RAM::ZP_PlayerSpeedFraction);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // whole
	code.sta_zp(RAM::ZP_PlayerSpeed);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevAttack: start a weapon swing exactly like the engine's own start
// path (attack bit, both timers zeroed); the state machine runs it on the
// first frame after the script, no button or climb gates. a harmless
// 19-frame pose with no weapon equipped
word fh::HackManager::apply_AtlasDevAttack(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.lda_zp(RAM::ZP_PlayerState);
	code.ora_imm(0x80);
	code.sta_zp(RAM::ZP_PlayerState);
	code.lda_imm(0x00);
	code.sta_zp(RAM::ZP_PlayerAttackTimer);
	code.sta_zp(RAM::ZP_PlayerAttackPhase);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevCountActiveEntities Register
//
// Stores how many of the eight entity slots are live, 0..8, into a script
// register.  AtlasDevIfEntityCountAtLeast answers the common form of this
// question as a branch and needs no register at all; reach for this one only
// when the number itself is wanted, to print or to do arithmetic on.
word fh::HackManager::apply_AtlasDevCountActiveEntities(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	const word Vars{ cfg_word(p_config, c::ID_HACK_SCRIPT_VAR_RAM_ADDR) };
	const byte VarCount{ cfg_byte(p_config, c::ID_HACK_SCRIPT_VAR_COUNT) };

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Register
	code.cmp_imm(VarCount);
	code.bcc("@reg_ok");
	code.lda_imm(0x00);         // out of range selects register 0, as elsewhere
	code.label("@reg_ok");
	code.pha();                 // stack: [register]

	// Three values are live at once -- the running count, the slot index and
	// the byte just read -- and there are only three registers, so the slot
	// byte is read into Y with LDY abs,X rather than into A.  That keeps the
	// count in A across the whole loop and borrows no zero page.
	code.lda_imm(0x00);         // A = running count
	code.ldx_imm(0x07);
	code.label("@slot");
	code.db(0xbc); code.dw(RAM::EntitySlotActive); // LDY $02CC,X, N from the slot
	code.bmi("@skip");                             // bit 7 set = free slot
	code.clc();
	code.adc_imm(0x01);
	code.label("@skip");
	code.dex();
	code.bpl("@slot");          // X walks 7..0 and no lower

	code.tay();                 // park the count; Y is free again here
	code.pla();                 // A = register, stack balanced
	code.tax();
	code.tya();                 // A = count
	code.sta_abs_x(Vars);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevFindEntity Identity Register
//
// Stores the lowest slot holding the requested entity identity, or $FF when
// no slot does.  The result is a slot index, so it pairs with the opcodes
// that take one.
word fh::HackManager::apply_AtlasDevFindEntity(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	const word Vars{ cfg_word(p_config, c::ID_HACK_SCRIPT_VAR_RAM_ADDR) };
	const byte VarCount{ cfg_byte(p_config, c::ID_HACK_SCRIPT_VAR_COUNT) };

	// The identity has to survive the second operand fetch, and LoadByte
	// clobbers Y as well as A, so the stack is the only place for it.
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Identity
	code.pha();                                               // stack: [identity]

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Register
	code.cmp_imm(VarCount);
	code.bcc("@reg_ok");
	code.lda_imm(0x00);
	code.label("@reg_ok");
	code.tay();                 // Y = register, held across the search

	code.pla();                 // A = identity, stack balanced from here on
	// Bit 7 set in a slot is the engine's free marker, so no live entity ever
	// carries an identity of $80 or above.  Searching for one could only ever
	// match an empty slot, which would report a free slot as a find; answer
	// "absent" instead, without reading the table.
	code.bmi("@absent");

	code.ldx_imm(0x00);
	code.label("@loop");
	code.cmp_abs_x(RAM::EntitySlotActive);
	code.beq("@found");
	code.inx();
	code.cpx_imm(0x08);
	code.bcc("@loop");          // slots 0..7 and no further

	code.label("@absent");
	code.lda_imm(0xff);
	code.bne("@store");         // $ff is nonzero, so this always branches

	code.label("@found");
	code.txa();                 // the slot index is the answer

	code.label("@store");
	code.db(0x99); code.dw(Vars); // STA Vars,Y
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevSetPortrait(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = raw textbox context
	code.cmp_imm(0x00);                                       // GENERIC is exactly $00
	code.beq("@valid");
	code.cmp_imm(0x80);
	code.bcc("@continue");                                  // $01..$7f: invalid, no-op
	code.cmp_imm(0x8b);
	code.bcs("@continue");                                  // $8b..$ff: invalid, no-op

	code.label("@valid");
	code.cmp_abs(RAM::IScriptTextBoxContext);
	code.beq("@continue");                                  // exact same context: no-op
	code.pha();                                                // preserve validated new context
	code.lda_abs(RAM::IScriptTextBoxContext);
	code.bmi("@from_portrait");

	// Generic -> generic only changes the raw context.  Generic -> portrait
	// restores the old rectangle before building the portrait and text frames.
	code.pla();
	code.beq("@store_generic");
	code.pha();
	code.jsr(ROM::TextBox_Close);
	code.pla();
	code.sta_abs(RAM::IScriptTextBoxContext);
	code.and_imm(0x7f);
	code.jsr(ROM::Portrait_LoadTiles);
	code.jsr(ROM::TextBox_OpenForPortrait);
	code.jsr(ROM::TextBox_OpenForNPC);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	code.label("@store_generic");
	code.sta_abs(RAM::IScriptTextBoxContext);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	code.label("@from_portrait");
	code.pla();
	code.sta_abs(RAM::IScriptTextBoxContext);                  // NMI sees new context first
	code.beq("@to_generic");

	// Portrait -> portrait: $F24D normally saves the *current* portrait
	// palette (2) over $03D3.  Preserve the original pre-portrait value so a
	// later End or portrait -> generic transition restores gameplay correctly.
	code.lda_abs(RAM::PortraitSavedPalette);
	code.pha();
	code.lda_abs(RAM::IScriptTextBoxContext);
	code.and_imm(0x7f);
	code.jsr(ROM::Portrait_LoadTiles);
	code.pla();
	code.sta_abs(RAM::PortraitSavedPalette);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	code.label("@to_generic");
	code.jsr(ROM::Portrait_Clear);
	code.jsr(ROM::TextBox_ClearForPortraitAndText);
	code.jsr(ROM::TextBox_OpenForNPC);

	code.label("@continue");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevWaitFrames(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.tax();
	code.beq("@done");
	code.label("@loop");
	code.jsr(ROM::WaitForInterrupt);
	code.dex();
	code.bne("@loop");
	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevWaitForButtonPress(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.pha();
	code.label("@release");
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_UPDATEPORTRAITANIMATION));
	code.pla(); code.pha(); code.and_zp(0x16); code.bne("@release");
	code.label("@wait");
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_UPDATEPORTRAITANIMATION));
	code.pla(); code.pha(); code.and_zp(0x19); code.beq("@wait");
	code.pla();
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevIfButtonHeld(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.and_zp(0x16); code.beq("@false");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));
	code.label("@false");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));
	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevIfButtonPressed(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.and_zp(0x19); code.beq("@false");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));
	code.label("@false");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));
	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevSetFacing(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.cmp_imm(0x00); code.bne("@face_right");
	code.lda_zp(0xa4); code.and_imm(0xbf); code.sta_zp(0xa4);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	code.label("@face_right");
	code.lda_zp(0xa4); code.ora_imm(0x40); code.sta_zp(0xa4);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevSetPlayerPosition(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.pha();
	code.lda_zp(0x0e); code.bne("@reject");
	code.db(0xba);
	code.lda_abs_x(0x0101); code.and_imm(0xf0); code.cmp_imm(0xb0); code.bcs("@reject");
	code.lda_abs_x(0x0101); code.tax();
	code.db(0xbc); code.dw(0x0600); code.jsr(0xe8c6); code.bne("@reject");
	code.txa(); code.clc(); code.adc_imm(0x10); code.tax();
	code.db(0xbc); code.dw(0x0600); code.jsr(0xe8c6); code.bne("@reject");
	code.txa(); code.clc(); code.adc_imm(0x10); code.tax();
	code.db(0xbc); code.dw(0x0600); code.jsr(0xe8c6); code.cmp_imm(0x01); code.bne("@reject");
	code.pla(); code.tax();
	code.and_imm(0xf0); code.sta_zp(0xa1); code.sta_zp(0xb3);
	code.txa(); code.asl_a(); code.asl_a(); code.asl_a(); code.asl_a();
	code.sta_zp(0x9e); code.sta_zp(0xb2);
	code.lda_zp(0xa4); code.and_imm(0x40); code.sta_zp(0xa4);
	code.lda_zp(0xa5); code.and_imm(0x80); code.sta_zp(0xa5);
	code.lda_imm(0x00);
	code.sta_zp(0x9d); code.sta_zp(0x9f); code.sta_zp(0xa0);
	code.sta_zp(0xa2); code.sta_zp(0xa3); code.sta_zp(0xa6);
	code.sta_zp(0xa9); code.sta_zp(0xaa); code.sta_zp(0xac);
	code.sta_zp(0xae); code.sta_zp(0xb1); code.sta_zp(0xb4);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	code.label("@reject");
	code.pla();
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevOpenWindow(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.cmp_imm(0x1d); code.bcc("@x_ok"); code.lda_imm(0x1c);
	code.label("@x_ok"); code.sta_abs(0x0208);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.cmp_imm(0x1b); code.bcc("@y_ok"); code.lda_imm(0x1a);
	code.label("@y_ok"); code.sta_abs(0x0209);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.cmp_imm(0x21); code.bcc("@width_ok"); code.lda_imm(0x20);
	code.label("@width_ok"); code.sta_abs(0x020a);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.cmp_imm(0x1f); code.bcc("@height_ok"); code.lda_imm(0x1e);
	code.label("@height_ok"); code.sta_abs(0x020b);
	code.jsr(ROM::OpenWindowDraw);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevShowIcon(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.cmp_imm(0x14); code.bcc("@icon_ok"); code.lda_imm(0x13);
	code.label("@icon_ok"); code.pha();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.sta_zp(0xee); code.lda_abs(0x0208); code.clc(); code.adc_zp(0xee); code.sta_zp(0xea);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.sta_zp(0xef); code.lda_abs(0x0209); code.clc(); code.adc_zp(0xef); code.sta_zp(0xeb);
	code.pla(); code.tax(); code.jsr(ROM::IconDraw);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevCloseWindow(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	code.jsr(ROM::WindowClose);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevLayText(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	code.lda_abs(0x0208); code.clc(); code.adc_imm(0x02); code.sta_zp(0xea);
	code.lda_abs(0x0209); code.clc(); code.adc_imm(0x02); code.sta_zp(0xeb);
	code.jsr(ROM::TextGridLay);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevOpenWindowAtEntity(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.cmp_imm(0x08); code.bcs("@player"); code.tax();
	code.db(0xb5); code.db(0xba); code.sta_zp(0xe8);
	code.db(0xb5); code.db(0xc2); code.sta_zp(0xe9); code.bcc("@join");
	code.label("@player");
	code.lda_zp(0x9e); code.sta_zp(0xe8); code.lda_zp(0xa1); code.sta_zp(0xe9);
	code.label("@join");
	code.lda_zp(0xe8); code.lsr_a(3); code.sta_zp(0xee);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.clc(); code.adc_zp(0xee); code.and_imm(0xfe); code.sta_abs(0x0208);
	code.lda_zp(0xe9); code.lsr_a(3); code.sta_zp(0xef);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.clc(); code.adc_zp(0xef); code.and_imm(0xfe); code.sta_abs(0x0209);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.and_imm(0xfe); code.sta_abs(0x020a);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.and_imm(0xfe); code.sta_abs(0x020b);
	code.jsr(ROM::OpenWindowDraw);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevRestoreRect(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.and_imm(0xfe); code.sta_abs(0x0208);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.and_imm(0xfe); code.sta_abs(0x0209);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.and_imm(0xfe); code.sta_abs(0x020a);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.and_imm(0xfe); code.sta_abs(0x020b);
	code.jsr(ROM::WindowClose);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevShowItemName(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.cmp_imm(0xa0); code.bcs("@invalid"); code.pha();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); code.sta_zp(0xea);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); code.sta_zp(0xeb);
	code.pla(); code.jsr(ROM::ItemNameDraw);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	code.label("@invalid");
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevShowIconEx(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.cmp_imm(0x14); code.bcc("@shape_ok"); code.lda_imm(0x13);
	code.label("@shape_ok"); code.pha();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); code.and_imm(0x1f); code.pha();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.sta_zp(0xee); code.lda_abs(0x0208); code.clc(); code.adc_zp(0xee); code.sta_zp(0xea);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.sta_zp(0xef); code.lda_abs(0x0209); code.clc(); code.adc_zp(0xef); code.sta_zp(0xeb);
	code.pla(); code.sta_zp(0xee); code.pla(); code.tax(); code.lda_zp(0xee);
	code.jsr(ROM::IconDraw);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevClearText(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	code.lda_abs(0x0208); code.clc(); code.adc_imm(0x02); code.sta_zp(0xea);
	code.lda_abs(0x0209); code.clc(); code.adc_imm(0x02); code.sta_zp(0xeb);
	code.jsr(ROM::PPUAddressFromPos);
	code.lda_imm(0x04); code.sta_zp(0xef);
	code.label("@row");
	code.lda_imm(0x10); code.jsr(ROM::PPUQueueAppendHeader);
	code.lda_imm(0x10); code.sta_zp(0xec);
	code.label("@byte");
	code.lda_imm(0x00); code.jsr(ROM::PPUQueuePayload);
	code.db(0xc6); code.db(0xec); code.bne("@byte");
	code.db(0x86); code.db(0x20); code.jsr(ROM::PPUAdvanceRow);
	code.db(0xc6); code.db(0xef); code.bne("@row");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevLayTextAt(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); code.sta_zp(0xea);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); code.sta_zp(0xeb);
	code.jsr(ROM::TextGridLay);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevClearTextLine(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.and_imm(0x03); code.clc(); code.adc_imm(0x02);
	code.db(0x6d); code.dw(0x0209); code.sta_zp(0xeb);
	code.lda_abs(0x0208); code.clc(); code.adc_imm(0x02); code.sta_zp(0xea);
	code.jsr(ROM::PPUAddressFromPos);
	code.lda_imm(0x10); code.jsr(ROM::PPUQueueAppendHeader);
	code.lda_imm(0x10); code.sta_zp(0xec);
	code.label("@byte");
	code.lda_imm(0x00); code.jsr(ROM::PPUQueuePayload);
	code.db(0xc6); code.db(0xec); code.bne("@byte");
	code.db(0x86); code.db(0x20);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevLayTextLine(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); code.sta_zp(0xea);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); code.sta_zp(0xeb);
	code.jsr(ROM::PPUAddressFromPos);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); code.tay();
	code.jsr(ROM::TextGridRowQueue);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr, code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevSetHealth Value: sets the player's health directly. The operand
// is held across a clear of the fractional HP byte, then handed to the
// fixed-bank tail Player_AddHP itself jumps to, which clamps $51..$ff to
// the $50 maximum, writes integer HP and redraws the Power bar. Setting
// zero empties the bar but does not itself start the death sequence; only
// the damage path checks for death.
word fh::HackManager::apply_AtlasDevSetHealth(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = health value
	code.pha();                              // keep it across the fraction clear
	code.lda_imm(0x00);
	code.sta_abs(RAM::PlayerHPFraction);     // fractional HP := 0
	code.pla();
	code.jsr(ROM::UI_DrawPlayerHPValue);     // clamp to $50, write HP, redraw bar
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevSetMana Amount: sets current MP through the fixed-bank setter,
// the entry vanilla Player_AddMP itself tails into.  $00..$50 land
// exactly; anything higher clamps to the fixed $50 maximum, so a script
// cannot overfill the bar.  The setter stores MP $039a and redraws the
// HUD magic bar in the same call, so bar and value can never disagree.
word fh::HackManager::apply_AtlasDevSetMana(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = requested MP
	code.jsr(ROM::Player_SetMP);                              // clamp, store, redraw bar
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevFullHeal
//
// HP is unsigned 8.8 fixed point at $0431:$0432, and every bounded vanilla
// path -- AddHP's clamp, the HUD setter itself, and the complete Elixir
// refill loop -- embeds full as a fixed $50:$00. None of them reads rank,
// armor, shield, or any other equipment; there is no variable maximum in
// the game. The handler clears the fractional byte, then passes $50 through
// the fixed-bank HUD setter, which stores both HP copies and redraws the
// power bar, so the refill is visible the same frame with no mapper access.
word fh::HackManager::apply_AtlasDevFullHeal(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.lda_imm(0x00);
	code.sta_abs(RAM::PlayerHPFraction);
	code.lda_imm(0x50);
	code.jsr(ROM::UI_DrawPlayerHPValue);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevFullMana
//
// MP is one byte at $039a with a fixed $50 maximum: AddMP, the fixed-bank
// setter, and the Elixir refill loop all embed the literal cap, and none of
// them reads rank or equipment, so full is the same value for every player.
// Passing $50 through Player_SetMP stores the byte and redraws the magic bar
// in one call -- the same entrypoint vanilla AddMP tail-jumps into, so the
// HUD can never disagree with the stored value.
word fh::HackManager::apply_AtlasDevFullMana(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.lda_imm(0x50);
	code.jsr(ROM::Player_SetMP);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevIfHealthBelow Threshold Label: jumps when the player's health is
// strictly below the threshold. HP is the fixed-point pair $0431:$0432 with
// the whole points in $0431; only that byte is compared, so health equal to
// the threshold does not jump even while the fraction is nonzero -- the
// fraction can only place health further above the threshold, never below it.
// Uses nothing beyond A and the flags; the operand loader's JSR is balanced.
word fh::HackManager::apply_AtlasDevIfHealthBelow(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = threshold
	code.cmp_abs(RAM::PlayerHP); // threshold - HP whole byte
	code.bcc("@false"); // threshold < HP
	code.beq("@false"); // threshold == HP
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));
	code.label("@false");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevIfHealthAtLeast Threshold Label: jumps when the player's integer
// HP is at least the threshold. HP is the engine's fixed-point pair --
// integer byte at $0431, fraction at $0432 -- and only the integer byte the
// HUD bar draws is compared, so fractional chip damage never changes the
// answer by itself. The operand arrives in A, so carry-clear means the
// threshold sits below the live HP and BEQ catches the boundary; both
// routes take the jump. The engine clamps HP at $50, so thresholds above
// 80 can never pass.
word fh::HackManager::apply_AtlasDevIfHealthAtLeast(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.cmp_abs(RAM::PlayerHP);
	code.bcc("@true");
	code.beq("@true");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));
	code.label("@true");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevIfManaAtLeast Threshold Label: jumps when the player's magic
// points are greater than or equal to the operand. MP is the single
// unsigned byte at $039a -- no fixed-point fraction like HP -- and the
// game's own add and spend paths cap it at $50, so thresholds above
// that simply never pass. The loader leaves the threshold in A and one
// CMP answers the whole question: carry clear means the threshold is
// below MP, zero means equal, and either takes the jump. Uses only A
// and the flags; no scratch RAM.
word fh::HackManager::apply_AtlasDevIfManaAtLeast(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = threshold
	code.cmp_abs(RAM::PlayerMana);                            // threshold - MP
	code.bcc("@true");                                        // threshold < MP
	code.beq("@true");                                        // threshold == MP
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));

	code.label("@true");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevSetExperience Value: replaces the 16-bit XP counter, recomputes
// both title cells from rank zero through the vanilla threshold checker, and
// redraws the five-digit experience HUD.  The threshold helper advances by at
// most one rank per call, so fifteen calls exhaust Faxanadu's complete 0..15
// title domain without duplicating its comparison table in injected code.
word fh::HackManager::apply_AtlasDevSetExperience(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // XP low
	code.sta_abs(RAM::PlayerXP_L);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // XP high
	code.sta_abs(RAM::PlayerXP_U);

	code.lda_imm(0x00);
	code.sta_abs(RAM::PendingTitle);
	code.ldy_imm(0x0f);
	code.label("@rank");
	code.jsr(cfg_word(p_config, c::ID_ROM_PLAYER_RANKREFRESH));
	code.db(0x88); // DEY -- rank helper preserves Y
	code.bne("@rank");
	code.lda_abs(RAM::PendingTitle);
	code.sta_abs(RAM::PlayerTitle);
	code.jsr(cfg_word(p_config, c::ID_ROM_PLAYER_EXPHUDREDRAW));
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevSetGold Lo Mid Hi
//
// Writes an exact gold amount.  Gold is a 24-bit little-endian counter at
// $0392..$0394; the three operands land there directly, low byte first, so
// any value 0..16777215 is expressible.  After the stores the handler runs
// $f9e7, the vanilla routine that converts the counter to decimal and
// redraws the seven-digit HUD field -- the same tail every vanilla gold
// change goes through -- so the display can never disagree with the stored
// value.  The routine is resident in the fixed bank, callable from the
// bank-12 handler without a bank switch, exactly like WaitForInterrupt and
// Number_DrawAtPos.
word fh::HackManager::apply_AtlasDevSetGold(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = gold lo
	code.sta_abs(RAM::PlayerGold_L);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = gold mid
	code.sta_abs(RAM::PlayerGold_M);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = gold hi
	code.sta_abs(RAM::PlayerGold_U);

	code.jsr(ROM::Hud_DrawGold);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevIfGoldAtLeast ThresholdLo ThresholdMid ThresholdHi Label
//
// Jumps when the player's gold is at least the given 24-bit threshold.
// $0392..$0394 is the game's own little-endian gold counter -- vanilla's
// add and subtract both propagate carry from low through middle to high --
// and the three operands arrive in that same low-first order, so the low
// and middle bytes are parked on the stack while the high byte is fetched.
//
// The comparison is lexicographic from the high byte down.  At each
// significance the operand byte is compared against the counter byte:
// operand below means the counter already exceeds the threshold there
// (taken), operand above means it can never reach it (not taken), and a
// tie defers one byte down.  A tie at every level is gold equal to the
// threshold, which is taken -- that is what makes the test at-least
// rather than strictly-greater.  Every exit has to drop whatever operand
// bytes are still stacked; the digit in each label is exactly that count.
word fh::HackManager::apply_AtlasDevIfGoldAtLeast(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // threshold low
	code.pha();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // threshold middle
	code.pha();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // threshold high, in A

	code.cmp_abs(RAM::PlayerGold_U);
	code.bcc("@true2");                 // counter's high byte is larger: taken
	code.bne("@false2");                // smaller: not taken

	code.pla();                         // high bytes tie; the middle decides
	code.cmp_abs(RAM::PlayerGold_M);
	code.bcc("@true1");
	code.bne("@false1");

	code.pla();                         // middle ties too; the low byte decides,
	code.cmp_abs(RAM::PlayerGold_L);          // and equality all the way down means
	code.bcc("@true0");                 // gold equals the threshold, which an
	code.beq("@true0");                 // at-least test takes
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));

	code.label("@true2");               // two operand bytes still stacked
	code.pla();
	code.pla();
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	code.label("@false2");
	code.pla();
	code.pla();
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));

	code.label("@true1");               // one still stacked
	code.pla();
	code.label("@true0");               // stack already clean
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	code.label("@false1");
	code.pla();
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevIfXPAtLeast Value Label: jumps when the player's experience is at
// least Value. Experience is the little-endian 16-bit counter at $0390/$0391,
// the same pair the engine's own experience add carries through. The Short
// operand arrives low byte first, so the low byte parks on the stack while
// the high bytes decide: a threshold high byte below the player's answers
// true and one above answers false, both without reading the low byte at
// all; only a tie falls through to the low compare, where below-or-equal
// means the threshold is reached. Every exit pops the parked byte, so the
// stack balances on all paths. The label digit is the operand byte index
// under comparison.
word fh::HackManager::apply_AtlasDevIfXPAtLeast(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // threshold lo
	code.pha();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // threshold hi
	code.cmp_abs(RAM::PlayerXP_U);
	code.bcc("@true1");
	code.bne("@false1");

	code.pla();
	code.cmp_abs(RAM::PlayerXP_L);
	code.bcc("@true0");
	code.beq("@true0");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));

	code.label("@true1");
	code.pla();
	code.label("@true0");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	code.label("@false1");
	code.pla();
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevIfItemCount Item Count Label
//
// jumps when the player's exact ownership count for Item is at least Count.
// "count" is the vanilla definition, read from the same data the fixed-bank
// inventory routines Player_LacksItem ($8CF7) and Player_RemoveItem ($9A6A)
// use: matching entries in the item's category carried array (five arrays
// packed at $039D, 4+4+4+4+8 category-local slots, live length per category
// at $03C2..$03C6), plus one when that category's selected/equipped register
// ($03BD..$03C1) holds the same category-local id.  the eight special items
// ($80/$81/$82/$83/$92/$8A/$93/$94) are single bits in $042C, so their count
// is exactly zero or one.  an id outside the five defined classes ($00-$03
// weapons, $20-$23 armor, $40-$43 shields, $60-$64 magic, $80-$95 items) is
// always false, Count zero included, and is rejected before any table is
// indexed.  only the live prefix of each array is scanned; stale bytes past
// the count never contribute.
//
// the handler is deliberately scratch-free: every intermediate -- the operand
// pair, the category-local id, the running count, the slots-remaining counter
// and the slot cursor -- lives on the hardware stack, reached through
// TSX + LDA/CMP/DEC/INC $01xx,X, so no zero-page byte is claimed and an NMI at
// any instruction boundary (the vanilla handler preserves A/X/Y and everything
// below its own frame) cannot corrupt the state.  both operands are consumed
// up front; each of the two tails drops them before taking its continuation.
word fh::HackManager::apply_AtlasDevIfItemCount(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // item
	code.pha();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // count
	code.pha();

	// classify the item id straight off the stack: nine compare/branch pairs
	// carve the five defined classes out of the byte range, everything else
	// falls to @invalid.  stack offsets: $0102,X = item, $0101,X = count.
	code.tsx();
	code.lda_abs_x(0x0102);
	code.cmp_imm(0x04);
	code.bcc("@ordinary");        // $00-$03 weapons
	code.cmp_imm(0x20);
	code.bcc("@invalid");
	code.cmp_imm(0x24);
	code.bcc("@ordinary");        // $20-$23 armor
	code.cmp_imm(0x40);
	code.bcc("@invalid");
	code.cmp_imm(0x44);
	code.bcc("@ordinary");        // $40-$43 shields
	code.cmp_imm(0x60);
	code.bcc("@invalid");
	code.cmp_imm(0x65);
	code.bcc("@ordinary");        // $60-$64 magic
	code.cmp_imm(0x80);
	code.bcc("@invalid");
	code.cmp_imm(0x96);
	code.bcc("@special_scan");    // $80-$95 items, the eight specials among them

	code.label("@invalid");       // undefined id: unconditionally false
	code.pla();
	code.pla();
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));

	// the special ids are not contiguous, so probe the exact eight-entry
	// table the vanilla remove path carries; X holds the row on a hit and
	// selects the matching mask over in @special_hit.  a miss falls through
	// into @ordinary, where the id counts as a plain carried item.
	code.label("@special_scan");
	code.ldx_imm(0x07);
	code.label("@special_probe");
	code.cmp_abs_x(ROM::SpecialItemIdTable);
	code.beq("@special_hit");
	code.dex();
	code.bpl("@special_probe");

	// ordinary item: category = id >> 5, local id = id & $1f.  seed the
	// running count from the selected/equipped register (the same $03BD,Y
	// test Player_LacksItem makes -- equipment does not sit in the carried
	// array), then walk the live prefix.
	code.label("@ordinary");
	code.pha();
	code.lsr_a(5);
	code.tay();                   // Y = category
	code.pla();
	code.and_imm(0x1f);
	code.pha();                   // stack: [item count local]
	code.lda_abs_y(RAM::SelectedWeapon); // base of the five-register file
	code.tsx();
	code.cmp_abs_x(0x0101);       // selected register == local id?
	code.bne("@not_selected");
	code.lda_imm(0x01);
	code.bne("@seeded");
	code.label("@not_selected");
	code.lda_imm(0x00);
	code.label("@seeded");
	code.pha();                   // running count, 0 or 1
	code.lda_abs_y(RAM::InventoryCounts);
	code.pha();                   // slots remaining in the live prefix
	code.tya();
	code.asl_a();
	code.asl_a();
	code.tax();                   // X = category * 4 = first slot index

	// per-slot loop.  the register juggling is the price of scratch-freedom:
	// X serves both as the slot cursor and as the stack index, so the cursor
	// is parked on the stack around every stack-relative access.  relative to
	// the parked cursor: $0102,X = remaining, $0104,X = local id; after the
	// two match-path pushes, $0104,X lands on the running count instead.
	code.label("@slot");
	code.txa();
	code.pha();                   // park the cursor
	code.tsx();
	code.lda_abs_x(0x0102);       // slots remaining
	code.beq("@scanned");
	code.dec_abs_x(0x0102);
	code.pla();
	code.tax();
	code.txa();
	code.pha();
	code.tsx();
	code.lda_abs_x(0x0104);       // category-local id
	code.tay();
	code.pla();
	code.tax();
	code.tya();
	code.cmp_abs_x(RAM::InventoryArrays); // carried slot == local id?
	code.bne("@miss");
	code.pha();
	code.txa();
	code.pha();
	code.tsx();
	code.db(0xfe); code.dw(0x0104); // INC $0104,X -- running count (no inc_abs_x mnemonic)
	code.pla();
	code.tax();
	code.pla();
	code.label("@miss");
	code.inx();
	code.bne("@slot");            // always taken; the cursor never wraps

	// unwind: drop cursor and remaining, keep the count through X while the
	// local id comes off, then compare against the Count operand still on
	// the stack.  CMP leaves carry set exactly when count >= Count.
	code.label("@scanned");
	code.pla();
	code.tax();
	code.pla();
	code.pla();
	code.tax();                   // X = running count
	code.pla();
	code.txa();
	code.tsx();
	code.cmp_abs_x(0x0101);
	code.bcs("@true");

	code.label("@false");
	code.pla();
	code.pla();
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));
	code.label("@true");
	code.pla();
	code.pla();
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	// special item: one bit of the bitfield through the mask row matching the
	// id row found above; the resulting 0-or-1 count meets the same >=
	// comparison and shares the two tails.
	code.label("@special_hit");
	code.lda_abs(RAM::SpecialItemBitfield);
	code.db(0x3d); code.dw(ROM::SpecialItemMaskTable); // AND $8D52,X (no and_abs_x mnemonic)
	code.beq("@special_zero");
	code.lda_imm(0x01);
	code.bne("@special_compare");
	code.label("@special_zero");
	code.lda_imm(0x00);
	code.label("@special_compare");
	code.tsx();
	code.cmp_abs_x(0x0101);
	code.bcs("@true");
	code.bcc("@false");

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevSetPalette Sub C0 C1 C2 C3: queues four colours at
// $3f00 + Sub*4. Attribute cells using that sub-palette recolour together.
// The queue cursor is published after all four payload bytes are written.
word fh::HackManager::apply_AtlasDevSetPalette(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = sub 0-3
	code.and_imm(0x03);
	code.asl_a();
	code.asl_a();                           // sub * 4
	code.sta_zp(RAM::ZP_e8);                // PPU address = $3f00 + sub*4
	code.lda_imm(0x3f);
	code.sta_zp(RAM::ZP_e9);
	code.lda_imm(0x04);
	code.jsr(ROM::PPUQueueAppendHeader);    // four-byte raw packet
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // colour 0
	code.jsr(cfg_word(p_config, c::ID_ROM_PPU_QUEUE_PAYLOAD));
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // colour 1
	code.jsr(cfg_word(p_config, c::ID_ROM_PPU_QUEUE_PAYLOAD));
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // colour 2
	code.jsr(cfg_word(p_config, c::ID_ROM_PPU_QUEUE_PAYLOAD));
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // colour 3
	code.jsr(cfg_word(p_config, c::ID_ROM_PPU_QUEUE_PAYLOAD));
	code.db(0x86); code.db(RAM::ZP_PPUBufferWriteCursor); // STX $20 -- publish (no stx_zp mnemonic)
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevRestorePalette: drains the queue, stages the area's background
// palette selected by $03d0, and queues the 32-byte palette upload.
word fh::HackManager::apply_AtlasDevRestorePalette(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(ROM::PPUBuffer_WaitEmpty);
	code.lda_abs(RAM::ScreenPaletteIndex);
	code.jsr(ROM::Screen_CopyBgPaletteToShadow);
	code.jsr(ROM::PPUBuffer_QueuePaletteUpload);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevLoadBgPalette Index: stores the selector at $03d0, drains the
// queue, stages the background palette, and queues its upload.
word fh::HackManager::apply_AtlasDevLoadBgPalette(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = palette set
	code.sta_abs(RAM::ScreenPaletteIndex);
	code.jsr(ROM::PPUBuffer_WaitEmpty);
	code.lda_abs(RAM::ScreenPaletteIndex);
	code.jsr(ROM::Screen_CopyBgPaletteToShadow);
	code.jsr(ROM::PPUBuffer_QueuePaletteUpload);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevLoadSpritePalette Index: drains the queue, stages the selected
// sprite palette, and queues the complete palette shadow.
word fh::HackManager::apply_AtlasDevLoadSpritePalette(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = palette set
	code.pha();
	code.jsr(ROM::PPUBuffer_WaitEmpty);
	code.pla();
	code.jsr(ROM::Screen_CopySpritePaletteToShadow);
	code.jsr(ROM::PPUBuffer_QueuePaletteUpload);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevFlashScreen Frames: sets the PPUMASK greyscale bit in $0b for
// the requested frames, then restores the previous value. Zero is a no-op.
word fh::HackManager::apply_AtlasDevFlashScreen(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = frames
	code.tax();
	code.beq("@done");
	code.lda_zp(RAM::ZP_PPUMaskShadow);
	code.pha();                              // saved pre-flash shadow
	code.ora_imm(0x01);                      // greyscale on
	code.sta_zp(RAM::ZP_PPUMaskShadow);
	code.label("@frame");
	code.jsr(ROM::WaitForInterrupt);
	code.dex();
	code.bne("@frame");
	code.pla();
	code.sta_zp(RAM::ZP_PPUMaskShadow);      // restore the previous mask
	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevSetColorEmphasis Emphasis: replaces PPUMASK bits 5..7 in the
// $0b shadow while preserving bits 0..4. The NMI copies $0b to $2001.
word fh::HackManager::apply_AtlasDevSetColorEmphasis(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = emphasis byte
	code.db(0x45); code.db(RAM::ZP_PPUMaskShadow); // EOR $0b (no eor_zp mnemonic)
	code.and_imm(0xe0);
	code.db(0x45); code.db(RAM::ZP_PPUMaskShadow); // EOR $0b
	code.sta_zp(RAM::ZP_PPUMaskShadow);            // publish once; NMI does the rest
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevQueuePaletteFlush: queues command $00, which copies the staged
// palette at $0293-$02b2 to PPU palette RAM.
word fh::HackManager::apply_AtlasDevQueuePaletteFlush(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(ROM::PPUBuffer_WaitForCapacity);
	code.jsr(ROM::PPUBuffer_QueuePaletteUpload);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevWipeScreenStep Phase AddrHi AddrLo: queues command $fa as
// [$fa, Phase, AddrHi, AddrLo]. It erodes one 16-byte CHR tile, with Phase
// selecting the columns cleared by this step.
word fh::HackManager::apply_AtlasDevWipeScreenStep(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(ROM::PPUBuffer_WaitForCapacity);
	code.db(0xa6); code.db(RAM::ZP_PPUBufferWriteCursor); // LDX $20 (no ldx_zp mnemonic)
	code.lda_imm(0xfa);                      // queue command: column erase
	code.jsr(cfg_word(p_config, c::ID_ROM_PPU_QUEUE_PAYLOAD));
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // phase 0-7
	code.jsr(cfg_word(p_config, c::ID_ROM_PPU_QUEUE_PAYLOAD));
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // PPU address hi
	code.jsr(cfg_word(p_config, c::ID_ROM_PPU_QUEUE_PAYLOAD));
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // PPU address lo
	code.jsr(cfg_word(p_config, c::ID_ROM_PPU_QUEUE_PAYLOAD));
	code.db(0x86); code.db(RAM::ZP_PPUBufferWriteCursor); // STX $20 -- publish
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevAnimateTiles FirstTile Count: queues one command $fc rotation
// for each consecutive PT1 tile. Zero is a no-op and Count clamps to 8.
// Eight calls return a tile to its original pixels.
word fh::HackManager::apply_AtlasDevAnimateTiles(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = first tile
	code.sta_zp(RAM::ZP_Temp_Int24_U);       // running tile id
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = count
	code.beq("@done");
	code.cmp_imm(0x09);
	code.bcc("@count_ok");
	code.lda_imm(0x08);                      // clamp to 8 tiles
	code.label("@count_ok");
	code.sta_zp(RAM::ZP_ef);
	code.jsr(ROM::PPUBuffer_WaitForCapacity);
	code.db(0xa6); code.db(RAM::ZP_PPUBufferWriteCursor); // LDX $20 (no ldx_zp mnemonic)
	code.label("@tile");
	code.lda_imm(0xfc);                      // queue command: rotate tiles
	code.sta_abs_x(RAM::PPUBufferRing);
	code.inx();
	code.lda_zp(RAM::ZP_Temp_Int24_U);
	code.lsr_a(4);
	code.clc();
	code.adc_imm(0x10);                      // pattern table 1
	code.sta_abs_x(RAM::PPUBufferRing);      // PPU address hi
	code.inx();
	code.lda_zp(RAM::ZP_Temp_Int24_U);
	code.asl_a();
	code.asl_a();
	code.asl_a();
	code.asl_a();
	code.sta_abs_x(RAM::PPUBufferRing);      // PPU address lo
	code.inx();
	code.db(0xe6); code.db(RAM::ZP_Temp_Int24_U); // INC $ee (no inc_zp mnemonic)
	code.dec_zp(RAM::ZP_ef);
	code.bne("@tile");
	code.db(0x86); code.db(RAM::ZP_PPUBufferWriteCursor); // STX $20 -- publish
	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevSetTextColor Colour: changes colour 3 of the textbox sub-palette
// selected by $038d. The same colour is used by the HUD. $ff reloads the
// room's background palette. Some textbox-close paths also reload it.
word fh::HackManager::apply_AtlasDevSetTextColor(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = colour, $ff restores
	code.cmp_imm(0xff);
	code.beq("@restore");
	code.pha();
	code.jsr(ROM::PPUBuffer_WaitEmpty);
	code.lda_abs(RAM::TextBoxSubPalette);
	code.and_imm(0x03);
	code.asl_a();
	code.asl_a();
	code.adc_imm(0x03);                      // sub*4 + 3, carry clear (see above)
	code.tax();
	code.pla();
	code.sta_abs_x(RAM::PaletteShadow);      // the staged glyph-colour byte
	code.jsr(ROM::PPUBuffer_QueuePaletteUpload);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	code.label("@restore");
	code.jsr(ROM::PPUBuffer_WaitEmpty);
	code.lda_abs(RAM::ScreenPaletteIndex);
	code.jsr(ROM::Screen_CopyBgPaletteToShadow);
	code.jsr(ROM::PPUBuffer_QueuePaletteUpload);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevSetAttrRect AttrX AttrY AttrW AttrH Sub: assigns one sub-palette
// to a rectangle of 32x32-pixel attribute cells. The value is copied into
// all four quadrants of each attribute byte. Zero sizes are no-ops and the
// rectangle clips at the 8x8 table edge.
word fh::HackManager::apply_AtlasDevSetAttrRect(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // attr x
	code.and_imm(0x07);
	code.sta_zp(RAM::ZP_ea);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // attr y
	code.and_imm(0x07);
	code.sta_zp(RAM::ZP_eb);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // attr width
	code.sta_zp(RAM::ZP_Temp_Int24_L);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // attr height
	code.sta_zp(RAM::ZP_Temp_Int24_M);

	// sub -> all four quadrants: v = s | s<<2, then v |= v<<4
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // sub 0-3
	code.and_imm(0x03);
	code.sta_zp(RAM::ZP_Temp_Int24_U);
	code.asl_a();
	code.asl_a();
	code.db(0x05); code.db(RAM::ZP_Temp_Int24_U); // ORA $ee (no ora_zp mnemonic)
	code.sta_zp(RAM::ZP_Temp_Int24_U);
	code.asl_a();
	code.asl_a();
	code.asl_a();
	code.asl_a();
	code.db(0x05); code.db(RAM::ZP_Temp_Int24_U); // ORA $ee
	code.sta_zp(RAM::ZP_Temp_Int24_U);            // finished attribute byte

	// Clip width to 8-x.  All operands have already been consumed, so a
	// zero dimension can continue at @done without desynchronizing the script.
	code.lda_imm(0x08);
	code.sec();
	code.db(0xe5); code.db(RAM::ZP_ea);      // SBC $ea (no sbc_zp mnemonic)
	code.cmp_zp(RAM::ZP_Temp_Int24_L);
	code.bcs("@width_ok");
	code.sta_zp(RAM::ZP_Temp_Int24_L);
	code.label("@width_ok");
	code.lda_zp(RAM::ZP_Temp_Int24_L);
	code.beq("@done");

	// Clip height to 8-y.
	code.lda_imm(0x08);
	code.sec();
	code.db(0xe5); code.db(RAM::ZP_eb);      // SBC $eb (no sbc_zp mnemonic)
	code.cmp_zp(RAM::ZP_Temp_Int24_M);
	code.bcs("@height_ok");
	code.sta_zp(RAM::ZP_Temp_Int24_M);
	code.label("@height_ok");
	code.lda_zp(RAM::ZP_Temp_Int24_M);
	code.beq("@done");

	code.lda_zp(RAM::ZP_CameraNametableParity);
	code.and_imm(0x01);
	code.asl_a();
	code.asl_a();
	code.ora_imm(0x23);
	code.sta_zp(RAM::ZP_e9);                 // attribute base hi: $23 or $27
	code.lda_zp(RAM::ZP_eb);
	code.asl_a();
	code.asl_a();
	code.asl_a();                            // row * 8
	code.clc();
	code.adc_zp(RAM::ZP_ea);                 // + column
	code.clc();
	code.adc_imm(0xc0);                      // + $c0: the attribute table
	code.sta_zp(RAM::ZP_e8);

	code.label("@row");
	code.lda_zp(RAM::ZP_Temp_Int24_L);
	code.jsr(ROM::PPUQueueAppendHeader);     // one packet of Width bytes
	code.lda_zp(RAM::ZP_Temp_Int24_L);
	code.sta_zp(RAM::ZP_ef);                 // per-row counter, in memory
	code.label("@byte");
	code.lda_zp(RAM::ZP_Temp_Int24_U);
	code.jsr(cfg_word(p_config, c::ID_ROM_PPU_QUEUE_PAYLOAD));
	code.dec_zp(RAM::ZP_ef);
	code.bne("@byte");
	code.db(0x86); code.db(RAM::ZP_PPUBufferWriteCursor); // STX $20 -- publish the row
	code.lda_zp(RAM::ZP_e8);
	code.clc();
	code.adc_imm(0x08);                      // next attribute row
	code.sta_zp(RAM::ZP_e8);
	code.dec_zp(RAM::ZP_Temp_Int24_M);
	code.bne("@row");
	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevPlaceChrTile Tile X Y: queues one background tile. X is limited
// to 0..31 and Y to 0..29 so the write stays outside the attribute table.
word fh::HackManager::apply_AtlasDevPlaceChrTile(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // tile
	code.pha();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // x
	code.and_imm(0x1f);
	code.sta_zp(RAM::ZP_ea);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // y
	code.cmp_imm(0x1e);
	code.bcc("@y_ok");
	code.lda_imm(0x1d);
	code.label("@y_ok");
	code.sta_zp(RAM::ZP_eb);
	code.jsr(cfg_word(p_config, c::ID_ROM_PPU_ADDRESS_FROM_POS));
	code.lda_imm(0x01);
	code.jsr(ROM::PPUQueueAppendHeader);
	code.pla();
	code.jsr(cfg_word(p_config, c::ID_ROM_PPU_QUEUE_PAYLOAD));
	code.db(0x86); code.db(RAM::ZP_PPUBufferWriteCursor); // STX $20 -- publish
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// Finds the door at packed YX and runs the normal door transition.
// Missing doors continue the script. Region exits keep their normal lock.
word fh::HackManager::apply_AtlasDevWarpToDoor(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = packed door pos
	code.tax();
	code.lda_imm(0x00);
	code.sta_zp(RAM::ZP_DoorMatchFlag);
	code.jsr(ROM::Door_MatchAtBlockPos);
	code.lda_zp(RAM::ZP_DoorMatchFlag);
	code.bne("@found");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	code.label("@found");
	code.jsr(ROM::TextBox_RectRecompute);
	code.jsr(cfg_word(p_config, c::ID_ROM_WINDOW_CLOSE));
	code.lda_imm(0x00);
	code.sta_abs(RAM::DoorKeyRequirement);
	code.jsr(cfg_word(p_config, c::ID_ROM_VANILLA_FAR_CALL));
	code.db(ROM::TransitionBank);
	code.dw(ROM::Door_Dispatch - 1);
	code.jmp(ROM::Game_MainLoop);

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// Runs the normal same-area or cross-area transition.
// Rejects area 4 and values above 7. Screen IDs are not checked.
word fh::HackManager::apply_AtlasDevWarpAreaScreenPos(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = target area
	code.sta_zp(0xee);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = target screen
	code.sta_zp(0xef);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = packed start pos
	code.pha();

	code.lda_zp(0xee);
	code.cmp_imm(0x04);
	code.beq("@refused");
	code.cmp_imm(0x08);
	code.bcc("@loadable");
	code.label("@refused");
	code.pla();
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	code.label("@loadable");
	code.lda_zp(RAM::ZP_CurrentWorld);
	code.cmp_imm(0x04);
	code.bne("@weapon_live");
	code.lda_abs(RAM::SelectedWeapon);
	code.sta_abs(RAM::LiveWeapon);
	code.label("@weapon_live");

	code.jsr(ROM::TextBox_RectRecompute);
	code.jsr(cfg_word(p_config, c::ID_ROM_WINDOW_CLOSE));

	code.pla();
	code.sta_zp(RAM::ZP_TransitionStartPos);
	code.lda_zp(0xef);
	code.sta_zp(RAM::ZP_TransitionScreen);
	code.db(0xa6); code.db(0xee); // LDX $EE
	code.lda_abs_x(ROM::AreaPaletteTable);
	code.sta_zp(RAM::ZP_TransitionPalette);
	code.lda_zp(0xee);
	code.cmp_zp(RAM::ZP_CurrentWorld);
	code.beq("@same_area");

	code.sta_zp(RAM::ZP_CurrentWorld);
	code.ldx_imm(0x05);
	code.label("@region_scan");
	code.lda_abs_x(ROM::RegionAreaTable);
	code.cmp_zp(RAM::ZP_CurrentWorld);
	code.beq("@region_set");
	code.dex();
	code.bpl("@region_scan");
	code.bne("@region_done");
	code.label("@region_set");
	code.db(0x8e); code.dw(RAM::CurrentStage); // STX $0435
	code.label("@region_done");
	code.jsr(ROM::Screen_PaletteFadeOut);
	code.jsr(cfg_word(p_config, c::ID_ROM_VANILLA_FAR_CALL));
	code.db(ROM::TransitionBank);
	code.dw(ROM::Game_SetupNewArea - 1);
	code.jmp(ROM::Game_MainLoop);

	code.label("@same_area");
	code.jsr(ROM::Screen_PaletteFadeOut);
	code.jsr(cfg_word(p_config, c::ID_ROM_VANILLA_FAR_CALL));
	code.db(ROM::TransitionBank);
	code.dw(ROM::Game_SetupEnterScreen - 1);
	code.jmp(ROM::Game_MainLoop);

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevSpawnEntity(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.cmp_imm(0x65);
	code.bcc("@type_ok");
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	code.label("@type_ok");
	code.sta_abs(0x038b);
	code.ldx_imm(0x07);
	code.label("@scan");
	code.lda_abs_x(RAM::EntitySlotActive);
	code.cmp_imm(0xff);
	code.beq("@slot");
	code.dex();
	code.bpl("@scan");
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	code.label("@slot");
	// the allocator leaves the new slot in $0378; a trigger clears the slot
	// in $0378 when its script ends, so it is put back
	code.lda_abs(RAM::CurrentEntitySlot);
	code.pha();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.pha();
	code.and_imm(0xf0);
	code.sta_abs(0x038a);
	code.pla();
	code.asl_a(); code.asl_a(); code.asl_a(); code.asl_a();
	code.sta_abs(0x0389);
	code.jsr(cfg_word(p_config, c::ID_ROM_VANILLA_FAR_CALL));
	code.db(ROM::TransitionBank);
	code.dw(ROM::EntityAllocate - 1);
	code.db(0xae); code.dw(0x0378); // LDX allocated slot
	code.lda_imm(0x00);
	code.sta_abs_x(RAM::EntityHitStun);
	code.lda_imm(0xff);
	code.sta_abs_x(RAM::EntityScriptRoot);
	code.jsr(ROM::EntityChrPass);
	code.pla();
	code.sta_abs(RAM::CurrentEntitySlot);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// based on AtlasDevSpawnEntity
// takes script index as param, and assumes valid inputs
// TODO: share code with AtlasDevSpawnEntity
word fh::HackManager::apply_SpawnEntityWithIScript(const fe::Config& p_config, std::vector<byte>& p_rom,
	word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.sta_abs(RAM::CurrentSprite_Entity);
	code.ldx_imm(0x07);
	code.label("@scan");
	code.lda_abs_x(RAM::EntitySlotActive);
	code.cmp_imm(0xff);
	code.beq("@slot");
	code.dex();
	code.bpl("@scan");
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // discard position
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // discard script index
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	code.label("@slot");
	// the allocator leaves the new slot in $0378; a trigger clears the slot
	// in $0378 when its script ends, so it is put back
	code.lda_abs(RAM::CurrentEntitySlot);
	code.pha(); // push current sprite
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.pha(); // push position
	code.and_imm(0xf0);
	code.sta_abs(RAM::CurrentSprite_YPos);
	code.pla();
	code.asl_a(4);
	code.sta_abs(RAM::CurrentSprite_XPos);
	code.jsr(cfg_word(p_config, c::ID_ROM_VANILLA_FAR_CALL));
	code.db(ROM::TransitionBank);
	code.dw(ROM::EntityAllocate - 1);
	code.ldx_abs(RAM::CurrentEntitySlot); // LDX allocated slot
	code.lda_imm(0x00);
	code.sta_abs_x(RAM::EntityHitStun);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.sta_abs_x(RAM::EntityScriptRoot);
	code.jsr(ROM::EntityChrPass);

	// restore current sprite
	code.pla();
	code.sta_abs(RAM::CurrentEntitySlot);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevDropItem(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.cmp_imm(0x65);
	code.bcc("@type_ok");
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	code.label("@type_ok");
	code.sta_abs(0x038b);
	code.ldx_imm(0x07);
	code.label("@scan");
	code.lda_abs_x(RAM::EntitySlotActive);
	code.cmp_imm(0xff);
	code.beq("@slot");
	code.dex();
	code.bpl("@scan");
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	code.label("@slot");
	// the slot in $0378 is put back, as in AtlasDevSpawnEntity
	code.lda_abs(RAM::CurrentEntitySlot);
	code.pha();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.pha();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.pha();
	code.and_imm(0xf0);
	code.sta_abs(0x038a);
	code.pla();
	code.asl_a(); code.asl_a(); code.asl_a(); code.asl_a();
	code.sta_abs(0x0389);
	code.jsr(cfg_word(p_config, c::ID_ROM_VANILLA_FAR_CALL));
	code.db(ROM::TransitionBank);
	code.dw(ROM::EntityAllocate - 1);
	code.db(0xae); code.dw(0x0378); // LDX allocated slot
	code.lda_imm(0x00);
	code.sta_abs_x(RAM::EntityHitStun);
	code.pla();
	code.sta_abs_x(RAM::EntityScriptRoot);
	code.jsr(ROM::EntityChrPass);
	code.pla();
	code.sta_abs(RAM::CurrentEntitySlot);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevDespawnEntity(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.cmp_imm(0x08);
	code.bcs("@done");
	code.tax();
	code.lda_imm(0xff);
	code.sta_abs_x(RAM::EntitySlotActive);
	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevDespawnAllEntities(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.ldx_imm(0x07);
	code.lda_imm(0xff);
	code.label("@loop");
	code.sta_abs_x(RAM::EntitySlotActive);
	code.dex();
	code.bpl("@loop");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevSetMetatile(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	// no metatile-id upper bound here: the vanilla per-world maxima do not
	// hold once metatile definitions are edited, so the position and world
	// checks remain and the id is the modder's responsibility
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.pha();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.pha();
	code.tsx();
	code.lda_abs_x(0x0102);
	code.and_imm(0xf0);
	code.cmp_imm(0xd0);
	code.bcs("@reject");
	code.ldx_zp(RAM::ZP_CurrentWorld);
	code.cpx_imm(0x08);
	code.bcc("@apply");
	code.label("@reject");
	code.pla(); code.pla();
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	code.label("@apply");
	code.pla(); code.sta_abs(0x03ce);
	code.pla(); code.sta_abs(0x03cf);
	code.jsr(ROM::Area_SetBlockAtPosition);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevDissolveEntity(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.pha();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.sta_zp(RAM::ZP_e3);
	code.pla();
	code.cmp_imm(0x08);
	code.bcs("@done");
	code.tax();
	code.lda_abs_x(RAM::EntitySlotActive);
	code.bmi("@done");
	code.lda_zp(RAM::ZP_e3);
	code.and_imm(0x01);
	code.beq("@keep_drop");
	code.lda_imm(0x13);
	code.bne("@store_drop");
	code.label("@keep_drop");
	code.lda_abs_x(RAM::EntitySlotActive);
	code.label("@store_drop");
	code.sta_abs_x(RAM::EntityDropIdentity);
	code.lda_zp(RAM::ZP_e3);
	code.and_imm(0x02);
	code.beq("@normal");
	code.lda_imm(0x64);
	code.sta_abs_x(RAM::EntitySlotActive);
	code.lda_imm(0x64);
	code.sta_abs_x(RAM::EntityProgramLo);
	code.bne("@program_hi");
	code.label("@normal");
	code.lda_imm(0x13);
	code.sta_abs_x(RAM::EntitySlotActive);
	code.lda_imm(0x5c);
	code.sta_abs_x(RAM::EntityProgramLo);
	code.label("@program_hi");
	code.lda_imm(0xaf);
	code.sta_abs_x(RAM::EntityProgramHi);
	code.lda_imm(0xff);
	code.sta_abs_x(RAM::EntityOpsMode);
	code.sta_abs_x(RAM::EntityMagicState);
	code.lda_imm(0x00);
	code.sta_abs_x(RAM::EntitySpeedFraction);
	code.sta_abs_x(RAM::EntityHitStun);
	code.lda_abs_x(RAM::EntityFlags);
	code.and_imm(0xbf);
	code.sta_abs_x(RAM::EntityFlags);
	code.lda_imm(0x03);
	code.jsr(ROM::Sound_PlayEffect);
	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevSetEntityPosition(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.sta_zp(RAM::ZP_e2);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.sta_zp(RAM::ZP_e3);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.sta_zp(RAM::ZP_e4);
	code.lda_zp(RAM::ZP_e2);
	code.cmp_imm(0x08);
	code.bcs("@done");
	code.tax();
	code.lda_zp(RAM::ZP_e3);
	code.db(0x95); code.db(RAM::ZP_EntityX); // STA entity X,X
	code.lda_zp(RAM::ZP_e4);
	code.db(0x95); code.db(RAM::ZP_EntityY); // STA entity Y,X
	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevSetEntityScript(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.sta_zp(RAM::ZP_e2);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.sta_zp(RAM::ZP_e3);
	code.lda_zp(RAM::ZP_e2);
	code.cmp_imm(0x08);
	code.bcs("@done");
	code.tax();
	code.lda_zp(RAM::ZP_e3);
	code.sta_abs_x(RAM::EntityScriptRoot);
	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevSetEntityBScript(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.sta_zp(RAM::ZP_e2);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.sta_zp(RAM::ZP_e3);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.sta_zp(RAM::ZP_e4);
	code.lda_zp(RAM::ZP_e2);
	code.cmp_imm(0x08);
	code.bcs("@done");
	code.tax();
	code.lda_zp(RAM::ZP_e3);
	code.sta_abs_x(RAM::EntityProgramLo);
	code.lda_zp(RAM::ZP_e4);
	code.sta_abs_x(RAM::EntityProgramHi);
	code.lda_imm(0xff);
	code.sta_abs_x(RAM::EntityOpsMode);
	code.lda_abs_x(RAM::EntityFlags);
	code.and_imm(0xbf);
	code.sta_abs_x(RAM::EntityFlags);
	code.lda_imm(0x00);
	code.sta_abs_x(RAM::EntityPhase);
	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevIfEntityInRange(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.sta_zp(RAM::ZP_e2);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.sta_zp(RAM::ZP_e3);
	code.cmp_imm(0x10);
	code.bcs("@false");
	code.lda_zp(RAM::ZP_e2);
	code.cmp_imm(0x08);
	code.bcs("@false");
	code.tax();
	code.lda_abs_x(RAM::EntitySlotActive);
	code.bmi("@false");
	code.db(0xb5); code.db(RAM::ZP_EntityX); // LDA entity X,X
	code.and_imm(0xf0);
	code.sta_zp(RAM::ZP_e4);
	code.lda_zp(RAM::ZP_PlayerX);
	code.and_imm(0xf0);
	code.sec();
	code.db(0xe5); code.db(RAM::ZP_e4); // SBC entity X block
	code.bcs("@x_abs");
	code.eor_imm(0xff);
	code.adc_imm(0x01);
	code.label("@x_abs");
	code.lsr_a(4);
	code.cmp_zp(RAM::ZP_e3);
	code.bcc("@check_y");
	code.beq("@check_y");
	code.bcs("@false");
	code.label("@check_y");
	code.db(0xb5); code.db(RAM::ZP_EntityY); // LDA entity Y,X
	code.and_imm(0xf0);
	code.sta_zp(RAM::ZP_e4);
	code.lda_zp(RAM::ZP_PlayerY);
	code.and_imm(0xf0);
	code.sec();
	code.db(0xe5); code.db(RAM::ZP_e4); // SBC entity Y block
	code.bcs("@y_abs");
	code.eor_imm(0xff);
	code.adc_imm(0x01);
	code.label("@y_abs");
	code.lsr_a(4);
	code.cmp_zp(RAM::ZP_e3);
	code.bcc("@true");
	code.beq("@true");
	code.label("@false");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));
	code.label("@true");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// Accepts events 0-2 and $FF. Invalid values leave the current event unchanged.
word fh::HackManager::apply_AtlasDevSetScreenEvent(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.cmp_imm(0x03);
	code.bcc("@apply");
	code.cmp_imm(0xff);
	code.bne("@done");
	code.label("@apply");
	code.sta_abs(RAM::CurrentScreen_SpecialEventID);
	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}


// AtlasDevApplyEffect Effect Duration: starts one of the four vanilla timed
// effects (0 ointment, 1 glove, 2 wing boots, 3 hour glass). Writing the
// counter is the whole implementation. The engine's effect tick owns the
// flight bit, the cadence and expiry. Effect masks to 0-3, Duration to
// $00-$7f because bit 7 is the inactive encoding. No item is consumed.
word fh::HackManager::apply_AtlasDevApplyEffect(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // effect
	code.and_imm(0x03);
	code.sta_zp(RAM::ZP_Temp_Int24_U);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // duration
	code.cmp_imm(0x80);
	code.bcc("@duration_ok");
	code.lda_imm(0x7f);
	code.label("@duration_ok");
	code.db(0xa6); code.db(RAM::ZP_Temp_Int24_U); // LDX effect
	code.sta_abs_x(RAM::TimedEffectTimers);
	code.cpx_imm(0x02);
	code.bne("@no_hud");
	code.jsr(cfg_word(p_config, c::ID_ROM_HUD_DRAW_TIMER));
	code.label("@no_hud");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// bit 7 clear marks an active effect, including a counter of zero.
word fh::HackManager::apply_AtlasDevIfEffectActive(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.and_imm(0x03);
	code.tax();
	code.lda_abs_x(RAM::TimedEffectTimers);
	code.bpl("@active");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));
	code.label("@active");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// inactive effects report zero. invalid registers consume both operands
// without writing to the configured script register block.
word fh::HackManager::apply_AtlasDevGetEffectTime(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	const word Vars{ cfg_word(p_config, c::ID_HACK_SCRIPT_VAR_RAM_ADDR) };
	const byte Count{ cfg_byte(p_config, c::ID_HACK_SCRIPT_VAR_COUNT) };

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // effect
	code.and_imm(0x03);
	code.tax();
	code.lda_abs_x(RAM::TimedEffectTimers);
	code.bpl("@value");
	code.lda_imm(0x00);
	code.label("@value");
	code.pha(); // retain the value across the register operand fetch
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.cmp_imm(Count);
	code.bcs("@drop");
	code.tax();
	code.pla();
	code.sta_abs_x(Vars);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	code.label("@drop");
	code.pla();
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// cancellation skips expiry scripts. hour glass restores area music only
// while its counter is active and its music is still selected.
word fh::HackManager::apply_AtlasDevClearTimedEffect(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.and_imm(0x03);
	code.tax();
	code.cpx_imm(0x03);
	code.bne("@clear");
	code.lda_abs_x(RAM::TimedEffectTimers);
	code.bmi("@clear");
	code.lda_zp(RAM::ZP_MusicCurrent);
	code.and_imm(0x7f);
	code.cmp_imm(0x0b);
	code.bne("@clear");
	code.lda_abs(RAM::World_DefaultMusic);
	code.sta_zp(RAM::ZP_MusicCurrent);
	code.label("@clear");
	code.lda_imm(0xff);
	code.sta_abs_x(RAM::TimedEffectTimers);
	code.cpx_imm(0x02);
	code.bne("@done");
	code.lda_zp(RAM::ZP_PlayerStatus);
	code.and_imm(0x7f);
	code.sta_zp(RAM::ZP_PlayerStatus);
	code.lda_imm(0x00); // the hud routine takes the number in a
	code.jsr(cfg_word(p_config, c::ID_ROM_HUD_DRAW_TIMER));
	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// clear every counter and the flight bit, then redraw the timer as zero.
word fh::HackManager::apply_AtlasDevClearTimedEffects(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.lda_abs(RAM::TimedEffectTimers + 3);
	code.bmi("@clear");
	code.lda_zp(RAM::ZP_MusicCurrent);
	code.and_imm(0x7f);
	code.cmp_imm(0x0b);
	code.bne("@clear");
	code.lda_abs(RAM::World_DefaultMusic);
	code.sta_zp(RAM::ZP_MusicCurrent);
	code.label("@clear");
	code.lda_imm(0xff);
	for (byte effect{ 0 }; effect < 4; ++effect)
		code.sta_abs(static_cast<word>(RAM::TimedEffectTimers + effect));
	code.lda_zp(RAM::ZP_PlayerStatus);
	code.and_imm(0x7f);
	code.sta_zp(RAM::ZP_PlayerStatus);
	code.lda_imm(0x00);
	code.jsr(cfg_word(p_config, c::ID_ROM_HUD_DRAW_TIMER));
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevRepeat Register Count closes a loop body.  The register holds the
// remaining passes: the first execution finds it zero, stores Count and jumps
// back; every later pass decrements it and jumps while it is nonzero, so the
// body runs Count + 1 times in total.  Count 0 falls through immediately.
// The register file is cleared when a script begins and ends, so a script
// that ends mid-loop cannot leak its counter into the next conversation.
word fh::HackManager::apply_AtlasDevRepeat(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr, word p_var_operand_helper_addr) const {
	klib::Asm6502 code;
	const word Vars{ cfg_word(p_config, c::ID_HACK_SCRIPT_VAR_RAM_ADDR) };

	code.jsr(p_var_operand_helper_addr); // X = register, A = count, C = invalid
	code.bcs("@done");
	code.tay();
	code.lda_abs_x(Vars);
	code.bne("@running");
	code.db(0x98); // TYA, a fresh loop stores the count
	code.beq("@exhaust"); // count 0: the body already ran once, fall through
	code.sta_abs_x(Vars);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));
	code.label("@running");
	code.sec();
	code.sbc_imm(0x01);
	code.sta_abs_x(Vars);
	code.bne("@take");
	code.label("@exhaust");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));
	code.label("@take");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));
	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevSwitch Register RowCount dispatches over a jump ladder: the rows
// immediately following the opcode must be RowCount vanilla Jump rows, three
// bytes each.  The handler skips three stream bytes per remaining row and
// returns, so the selected Jump row then executes natively.  A value at or
// above RowCount skips the whole ladder, which is the default case, and the
// selection is 0-based.  The ladder must stay byte-adjacent to the opcode:
// keep ladders short and early in an entrypoint so the linker cannot split
// the compiled stream inside one.
word fh::HackManager::apply_AtlasDevSwitch(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr, word p_var_operand_helper_addr) const {
	klib::Asm6502 code;
	const word Vars{ cfg_word(p_config, c::ID_HACK_SCRIPT_VAR_RAM_ADDR) };

	code.jsr(p_var_operand_helper_addr); // X = register, A = row count, C = invalid
	code.bcs("@done");
	code.pha(); // rows still unread live on the stack
	code.lda_abs_x(Vars);
	code.tax(); // X = selector value
	code.label("@skip");
	code.db(0x8a); // TXA
	code.beq("@selected");
	code.db(0x68); // PLA, one row consumed
	code.beq("@invoke"); // ladder exhausted: the default case falls through
	code.sec();
	code.sbc_imm(0x01);
	code.db(0x48); // PHA
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // skip one
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); //   Jump row,
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); //   three bytes
	code.db(0xca); // DEX
	code.bne("@skip");
	code.label("@selected");
	code.db(0x68); // PLA, balance the stack
	code.label("@invoke");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevSwapVar First Second exchanges two script registers in place.
word fh::HackManager::apply_AtlasDevSwapVar(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr, word p_var_operand_helper_addr) const {
	klib::Asm6502 code;
	const word Vars{ cfg_word(p_config, c::ID_HACK_SCRIPT_VAR_RAM_ADDR) };
	const byte VarCount{ cfg_byte(p_config, c::ID_HACK_SCRIPT_VAR_COUNT) };

	code.jsr(p_var_operand_helper_addr); // X = first register, A = second, C = invalid
	code.bcs("@done");
	code.cmp_imm(VarCount);
	code.bcs("@done");
	code.tay();
	code.lda_abs_x(Vars);
	code.sta_zp(RAM::ZP_e2);
	code.lda_abs_y(Vars);
	code.sta_abs_x(Vars);
	code.lda_zp(RAM::ZP_e2);
	code.sta_abs_y(Vars);
	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevIfRandomChance Probability branches with the same odds
// AtlasDevRandomVar draws below its maximum: it steps the shared generator
// exactly the same way and jumps when the resulting byte is below the
// operand.  Probability 0 never branches and does not step the generator.
word fh::HackManager::apply_AtlasDevIfRandomChance(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = probability
	code.tay(); // loadbyte returns pointer flags, so refresh them from A
	code.beq("@false");
	code.sta_zp(RAM::ZP_e3);

	// step the shared generator the way AtlasDevRandomVar does
	code.lda_zp(RAM::ZP_RandomOffset);
	code.bne("@step");
	code.lda_zp(RAM::ZP_FrameCounter);
	code.ora_imm(0x01);
	code.label("@step");
	code.asl_a();
	code.bcc("@stepped");
	code.eor_imm(0x1d);
	code.label("@stepped");
	code.sta_zp(RAM::ZP_RandomOffset);
	code.eor_zp(RAM::ZP_FrameCounter);

	code.cmp_zp(RAM::ZP_e3);
	code.bcc("@true");
	code.label("@false");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));
	code.label("@true");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevPeekToVar AddrLo AddrHi Register reads one byte of RAM into a
// script register, the read-only memory inspector.  Scripts can show the
// byte live through AtlasDevShowNumberInMessage.
word fh::HackManager::apply_AtlasDevPeekToVar(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	const word Vars{ cfg_word(p_config, c::ID_HACK_SCRIPT_VAR_RAM_ADDR) };
	const byte VarCount{ cfg_byte(p_config, c::ID_HACK_SCRIPT_VAR_COUNT) };

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // address low
	code.sta_zp(RAM::ZP_Temp_Int24_U);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // address high
	code.sta_zp(RAM::ZP_ef);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // register
	code.cmp_imm(VarCount);
	code.bcs("@done");
	code.tax();
	code.ldy_imm(0x00);
	code.db(0xb1); code.db(RAM::ZP_Temp_Int24_U); // LDA ($ee),Y
	code.sta_abs_x(Vars);
	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevFrameCountToVar Register copies the free-running dialogue timer at
// $021d into a script register; it advances one frame at a time while the
// text machinery runs, which makes it a timestamp source for on-screen
// timers drawn with AtlasDevShowNumberInMessage.
word fh::HackManager::apply_AtlasDevFrameCountToVar(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	const word Vars{ cfg_word(p_config, c::ID_HACK_SCRIPT_VAR_RAM_ADDR) };
	const byte VarCount{ cfg_byte(p_config, c::ID_HACK_SCRIPT_VAR_COUNT) };

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // register
	code.cmp_imm(VarCount);
	code.bcs("@done");
	code.tax();
	code.lda_abs(RAM::TextBox_Timer);
	code.sta_abs_x(Vars);
	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevReadFlagToVar Flag Register stores persistent flag 0..247 as a
// canonical 0 or 1 in a script register.  An out-of-range flag consumes both
// operands and does nothing rather than reading beyond the 31-byte flag
// block.
word fh::HackManager::apply_AtlasDevReadFlagToVar(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr, word flag_decode_helper_addr, word bitmask_table_addr) const {
	klib::Asm6502 code;
	const word Vars{ cfg_word(p_config, c::ID_HACK_SCRIPT_VAR_RAM_ADDR) };
	const byte VarCount{ cfg_byte(p_config, c::ID_HACK_SCRIPT_VAR_COUNT) };

	code.jsr(flag_decode_helper_addr); // X = byte index, Y = bit number
	code.cpx_imm(0x1f);
	code.bcc("@read");
	code.lda_imm(0x00); // out of range: canonical 0, operands still consumed
	code.jmp("@store");
	code.label("@read");
	code.lda_abs_x(RAM::Flags);
	code.and_abs_y(bitmask_table_addr);
	code.beq("@zero");
	code.lda_imm(0x01);
	code.label("@zero");
	code.label("@store");
	code.sta_zp(RAM::ZP_e2);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // register
	code.cmp_imm(VarCount);
	code.bcs("@done");
	code.tax();
	code.lda_zp(RAM::ZP_e2);
	code.sta_abs_x(Vars);
	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevWriteVarToMetatile PackedYX Register is AtlasDevSetMetatile with
// the tile id taken from a script register instead of an operand, so
// computed conditions can place tiles.  The same packed-position and world
// checks apply; the tile id itself is the modder's responsibility, exactly
// as with AtlasDevSetMetatile.
word fh::HackManager::apply_AtlasDevWriteVarToMetatile(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	const word Vars{ cfg_word(p_config, c::ID_HACK_SCRIPT_VAR_RAM_ADDR) };
	const byte VarCount{ cfg_byte(p_config, c::ID_HACK_SCRIPT_VAR_COUNT) };

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // packed YX
	code.sta_zp(RAM::ZP_e2);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // register
	code.cmp_imm(VarCount);
	code.bcs("@done");
	code.tax();
	code.lda_abs_x(Vars); // the tile id from the register
	code.pha();
	code.lda_zp(RAM::ZP_e2);
	code.and_imm(0xf0);
	code.cmp_imm(0xd0);
	code.bcs("@reject");
	code.ldx_zp(RAM::ZP_CurrentWorld);
	code.cpx_imm(0x08);
	code.bcc("@apply");
	code.label("@reject");
	code.pla(); // drop the staged tile
	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	code.label("@apply");
	code.pla(); // tile id
	code.sta_abs(0x03ce);
	code.lda_zp(RAM::ZP_e2); // packed position
	code.sta_abs(0x03cf);
	code.jsr(ROM::Area_SetBlockAtPosition);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevCastSpell(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.cmp_imm(0x05);
	code.bcc("@cast");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	code.label("@cast");
	code.tay();
	code.sta_abs(RAM::VisibleMagicState);
	code.lda_zp(RAM::ZP_PlayerState);
	code.and_imm(0x40);
	code.sta_abs(RAM::VisibleMagicFlags);
	code.lda_imm(0x00);
	code.sta_abs(RAM::VisibleMagicXFraction);
	code.sta_abs(RAM::VisibleMagicYFraction);
	code.sta_abs(RAM::VisibleMagicCounter);
	code.sta_abs(RAM::VisibleMagicPhase);
	code.lda_zp(RAM::ZP_PlayerPosX);
	code.sta_abs(RAM::VisibleMagicX);
	code.lda_zp(RAM::ZP_PlayerPosY);
	code.cpy_imm(0x01);
	code.beq("@store_y");
	code.cpy_imm(0x02);
	code.beq("@store_y");
	code.clc();
	code.adc_imm(0x08);
	code.label("@store_y");
	code.sta_abs(RAM::VisibleMagicY);
	code.cpy_imm(0x04);
	code.bne("@done");
	code.lda_abs(RAM::VisibleMagicFlags);
	code.ora_imm(0x80);
	code.sta_abs(RAM::VisibleMagicFlags);
	code.lda_imm(0x21);
	code.sta_abs(RAM::VisibleMagicCounter);
	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevIfMagicActive(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.lda_abs(RAM::VisibleMagicState);
	code.bpl("@active");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));
	code.label("@active");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::apply_AtlasDevClearVisibleMagic(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.lda_imm(0xff);
	code.sta_abs(RAM::VisibleMagicState);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevSpawnMagicAt Magic PackedYX Direction
//
// Rebuilds the complete eight-byte visible-magic initializer at an explicit
// metatile origin. PackedYX uses the screen-list convention (Y high nibble,
// X low nibble); Direction is exactly 0 left or 1 right. Like CastSpell, a
// valid call replaces the single current projectile and does not spend MP.
word fh::HackManager::apply_AtlasDevSpawnMagicAt(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // magic
	code.pha();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // PackedYX
	code.pha();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // direction
	code.pha();
	code.cmp_imm(0x02);
	code.bcs("@drop");
	code.tsx();
	code.lda_abs_x(0x0102); // PackedYX
	code.cmp_imm(0xd0);
	code.bcs("@drop");
	code.lda_abs_x(0x0103); // magic
	code.cmp_imm(0x05);
	code.bcs("@drop");
	code.tay();
	code.sta_abs(RAM::VisibleMagicState);

	code.lda_abs_x(0x0101); // direction
	code.beq("@left");
	code.lda_imm(0x40);
	code.label("@left");
	code.sta_abs(RAM::VisibleMagicFlags);
	code.lda_imm(0x00);
	code.sta_abs(RAM::VisibleMagicXFraction);
	code.sta_abs(RAM::VisibleMagicYFraction);
	code.sta_abs(RAM::VisibleMagicCounter);
	code.sta_abs(RAM::VisibleMagicPhase);

	code.lda_abs_x(0x0102);
	code.db(0x0a); code.db(0x0a); code.db(0x0a); code.db(0x0a);
	code.sta_abs(RAM::VisibleMagicX);
	code.lda_abs_x(0x0102);
	code.and_imm(0xf0);
	code.cpy_imm(0x01);
	code.beq("@store_y");
	code.cpy_imm(0x02);
	code.beq("@store_y");
	code.clc();
	code.adc_imm(0x08);
	code.label("@store_y");
	code.sta_abs(RAM::VisibleMagicY);
	code.cpy_imm(0x04);
	code.bne("@drop");
	code.lda_abs(RAM::VisibleMagicFlags);
	code.ora_imm(0x80);
	code.sta_abs(RAM::VisibleMagicFlags);
	code.lda_imm(0x21);
	code.sta_abs(RAM::VisibleMagicCounter);

	code.label("@drop");
	code.pla(); code.pla(); code.pla();
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevCastSpellFromEntity Slot Magic
//
// Uses a live slot's pixel coordinates and maps its bit-0 facing flag to the
// visible-magic block's bit-6 direction flag. A free or invalid slot and an
// invalid magic id are exact no-ops after both operands are consumed.
word fh::HackManager::apply_AtlasDevCastSpellFromEntity(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // slot
	code.pha();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // magic
	code.pha();
	code.tsx();
	code.lda_abs_x(0x0102); // slot
	code.cmp_imm(0x08);
	code.bcs("@drop");
	code.lda_abs_x(0x0101); // magic
	code.cmp_imm(0x05);
	code.bcs("@drop");
	code.tay();
	code.lda_abs_x(0x0102);
	code.tax(); // entity slot; Y keeps magic
	code.lda_abs_x(RAM::EntitySlotActive);
	code.bmi("@drop");
	code.tya();
	code.sta_abs(RAM::VisibleMagicState);

	code.lda_abs_x(RAM::EntityFlags);
	code.and_imm(0x01);
	code.beq("@entity_left");
	code.lda_imm(0x40);
	code.label("@entity_left");
	code.sta_abs(RAM::VisibleMagicFlags);
	code.lda_imm(0x00);
	code.sta_abs(RAM::VisibleMagicXFraction);
	code.sta_abs(RAM::VisibleMagicYFraction);
	code.sta_abs(RAM::VisibleMagicCounter);
	code.sta_abs(RAM::VisibleMagicPhase);
	code.db(0xb5); code.db(RAM::ZP_EntityX); // LDA $BA,X
	code.sta_abs(RAM::VisibleMagicX);
	code.db(0xb5); code.db(RAM::ZP_EntityY); // LDA $C2,X
	code.cpy_imm(0x01);
	code.beq("@entity_store_y");
	code.cpy_imm(0x02);
	code.beq("@entity_store_y");
	code.clc();
	code.adc_imm(0x08);
	code.label("@entity_store_y");
	code.sta_abs(RAM::VisibleMagicY);
	code.cpy_imm(0x04);
	code.bne("@drop");
	code.lda_abs(RAM::VisibleMagicFlags);
	code.ora_imm(0x80);
	code.sta_abs(RAM::VisibleMagicFlags);
	code.lda_imm(0x21);
	code.sta_abs(RAM::VisibleMagicCounter);

	code.label("@drop");
	code.pla(); code.pla();
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevSetMagicPosition PackedYX
//
// Teleports only a valid active magic state (0..11). Fractional coordinates
// are cleared and the vanilla collision scratch is rebuilt on the next tick.
word fh::HackManager::apply_AtlasDevSetMagicPosition(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.pha();
	code.cmp_imm(0xd0);
	code.bcs("@drop");
	code.lda_abs(RAM::VisibleMagicState);
	code.bmi("@drop");
	code.cmp_imm(0x0c);
	code.bcs("@drop");
	code.lda_imm(0x00);
	code.sta_abs(RAM::VisibleMagicXFraction);
	code.sta_abs(RAM::VisibleMagicYFraction);
	code.tsx();
	code.lda_abs_x(0x0101);
	code.db(0x0a); code.db(0x0a); code.db(0x0a); code.db(0x0a);
	code.sta_abs(RAM::VisibleMagicX);
	code.lda_abs_x(0x0101);
	code.and_imm(0xf0);
	code.sta_abs(RAM::VisibleMagicY);
	code.label("@drop");
	code.pla();
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevSetMagicFacing Direction
//
// Redirects only a valid active magic state. Bit 7 is Tilte's vertical phase
// and is preserved; only bit 6 changes. Direction must be exactly 0 or 1.
word fh::HackManager::apply_AtlasDevSetMagicFacing(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.pha();
	code.cmp_imm(0x02);
	code.bcs("@drop");
	code.lda_abs(RAM::VisibleMagicState);
	code.bmi("@drop");
	code.cmp_imm(0x0c);
	code.bcs("@drop");
	code.lda_abs(RAM::VisibleMagicFlags);
	code.and_imm(0xbf);
	code.tsx();
	code.db(0xbc); code.dw(0x0101); // LDY direction
	code.beq("@store");
	code.ora_imm(0x40);
	code.label("@store");
	code.sta_abs(RAM::VisibleMagicFlags);
	code.label("@drop");
	code.pla();
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// Shared operand frame for the two-operand var opcodes: reads the register
// and value operands, validates the register, and returns X = register
// index, A = value, carry set on an out-of-range register. Both operands
// are always consumed so the script pointer stays aligned either way. The
// engine's LoadByte preserves X and the carry, which is what makes the
// tail JMP work: on the good path CMP has already cleared the carry.
word fh::HackManager::apply_helper_LoadVarOperands(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	const word LoadByte{ cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE) };
	const byte Count{ cfg_byte(p_config, c::ID_HACK_SCRIPT_VAR_COUNT) };

	code.jsr(LoadByte);      // A = register
	code.cmp_imm(Count);
	code.bcs("@bad");
	code.tax();
	code.jmp(LoadByte);      // A = value, X and clear carry preserved
	code.label("@bad");
	code.jsr(LoadByte);      // consume the value
	code.sec();
	code.rts();

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// The retail menu clears the current dialogue. Save its type, run the menu,
// then rebuild the dialogue frame before the script continues.
word fh::HackManager::apply_AtlasDevShowInventoryMenu(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	code.jsr(ROM::TextBox_Close);
	code.lda_abs(RAM::IScriptTextBoxContext);
	code.pha();
	code.lda_imm(0x00);
	code.sta_abs(RAM::IScriptTextBoxContext);
	code.jsr(ROM::TextBox_ClearForPortraitAndText);
	code.jsr(cfg_word(p_config, c::ID_ROM_PLAYER_MENU_SHOW));
	code.pla();
	code.sta_abs(RAM::IScriptTextBoxContext);
	code.bpl("@generic");
	code.jsr(ROM::TextBox_OpenForPortrait);
	code.label("@generic");
	code.jsr(ROM::TextBox_OpenForNPC);
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevShowMessageTimed Message Frames Skip: Msg, but every wait for A, at
// a <p> and at the end, is a wait of Frames frames. A new press of a button in
// Skip ends a wait early. Message id 0 only waits.
word fh::HackManager::apply_AtlasDevShowMessageTimed(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	// The operands stay on the stack: the reveal clobbers A, X and Y.
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // message id
	code.pha();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // frames
	code.pha();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // skip mask
	code.pha();
	code.tsx();
	code.lda_abs_x(0x0103); // message id
	code.beq("@finish");
	code.jsr(cfg_word(p_config, c::ID_ROM_MESSAGES_LOAD));

	code.label("@reveal");
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_UPDATEPORTRAITANIMATION));
	code.jsr(cfg_word(p_config, c::ID_ROM_TEXTBOX_SHOWNEXTCHAR));
	code.lda_abs(RAM::TextBox_Paused);
	code.bne("@page");
	code.lda_abs(RAM::StringID); // 0 once the message ends
	code.bne("@reveal");
	code.beq("@finish"); // always taken

	code.label("@page"); // with no A gate, nothing else releases a <p>
	code.jsr("@hold");
	code.jsr(cfg_word(p_config, c::ID_ROM_TEXT_RELEASEPAUSE));
	code.jmp("@reveal");

	code.label("@finish");
	code.jsr("@hold");
	code.pla();
	code.pla();
	code.pla();
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	// Frames is at $0104,X here, and Skip once the count is pushed.
	code.label("@hold");
	code.tsx();
	code.lda_abs_x(0x0104);
	code.beq("@held");
	code.label("@tick");
	code.pha(); // Portrait_Pump clobbers X and Y
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_UPDATEPORTRAITANIMATION));
	code.tsx();
	code.lda_abs_x(0x0104);
	code.and_zp(0x19); // new presses this frame
	code.bne("@skipped");
	code.pla();
	code.sec();
	code.sbc_imm(0x01);
	code.bne("@tick");
	code.rts();
	code.label("@skipped");
	code.pla();
	code.label("@held");
	code.rts();

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

word fh::HackManager::install_script_variable_reset(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr, bool p_clear_composed_line) const {
	klib::Asm6502 code;
	const word Begin{ ROM::IScripts_Begin };
	const word Vars{ cfg_word(p_config, c::ID_HACK_SCRIPT_VAR_RAM_ADDR) };
	const byte Count{ cfg_byte(p_config, c::ID_HACK_SCRIPT_VAR_COUNT) };
	if (Count == 0 || Count > 0x80)
		throw std::runtime_error("Script variable count must be between 1 and 128.");

	// Clear every register, then reproduce the six displaced Begin bytes.
	// The Begin clear alone defines the lifetime: every script starts from
	// zeroed registers, so no clear at End is needed and the end handler
	// is left unpatched.
	code.pha();
	code.lda_imm(0x00);
	code.ldx_imm(Count - 1);
	code.label("@clear_begin");
	code.sta_abs_x(Vars);
	code.dex();
	code.bpl("@clear_begin");
	// a message left open ends with its script
	if (p_clear_composed_line)
		code.sta_abs(cfg_word(p_config, c::ID_HACK_SCRIPT_COMPOSED_LINE_RAM_ADDR));
	code.pla();
	code.cmp_imm(0xff);
	code.bne("@continue");
	code.lda_imm(0x1f);
	code.label("@continue");
	code.jmp(Begin + 6);
	word next{ get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr)) };

	code.jmp(cpu_addr);
	code.nop(3);
	code.apply_hack_and_clear(p_rom, 12, Begin);

	return next;
}

// AtlasDevArmRole Kind State
//
// runtime control for AtlasDevFrameScheduler roles. the scheduler's
// three slot bytes are ram, so a script can arm and disarm roles
// mid-game; this opcode is that writer. a nonzero State arms Kind: a
// slot already holding it is left alone, otherwise the first free slot
// takes it, and with all three busy nothing happens. State zero clears
// every slot holding Kind. Kind zero is the empty slot marker and is
// refused. without the scheduler installed the slot bytes drive
// nothing, so the opcode is inert.
word fh::HackManager::apply_AtlasDevArmRole(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = Kind
	code.cmp_imm(0x00);
	code.bne("@kind_ok");
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // consume State
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
	code.label("@kind_ok");
	code.tax();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = State
	emit_arm_role_tail(p_config, code);

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevDayNight State
//
// sugar for AtlasDevArmRole with the day/night kind: a nonzero State
// starts the cycle, zero stops it. the AtlasDevDayNightCycle role
// restores the palette to full daylight before going quiet, so stopping
// the cycle at midnight does not strand a dark screen.
word fh::HackManager::apply_AtlasDevDayNight(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); // A = State
	code.ldx_imm(0x02);                                        // day/night kind
	emit_arm_role_tail(p_config, code);

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// shared tail for the role control opcodes: A = State with stale
// flags (LoadByte's own flags describe its pointer), X = the role kind
void fh::HackManager::emit_arm_role_tail(const fe::Config& p_config, klib::Asm6502& p_code) const {
	constexpr word slots[3]{ fh::afs::RAM_SLOT0, fh::afs::RAM_SLOT1, fh::afs::RAM_SLOT2 };

	p_code.cmp_imm(0x00);
	p_code.beq("@disarm");
	p_code.txa();
	for (word slot : slots) {
		p_code.cmp_abs(slot);
		p_code.beq("@done");
	}
	p_code.lda_abs(slots[0]); p_code.beq("@put0");
	p_code.lda_abs(slots[1]); p_code.beq("@put1");
	p_code.lda_abs(slots[2]); p_code.beq("@put2");
	p_code.jmp("@done");
	p_code.label("@put0"); p_code.txa(); p_code.sta_abs(slots[0]); p_code.jmp("@done");
	p_code.label("@put1"); p_code.txa(); p_code.sta_abs(slots[1]); p_code.jmp("@done");
	p_code.label("@put2"); p_code.txa(); p_code.sta_abs(slots[2]); p_code.jmp("@done");
	p_code.label("@disarm");
	p_code.txa();
	p_code.cmp_abs(slots[0]); p_code.bne("@d1");
	p_code.lda_imm(0x00); p_code.sta_abs(slots[0]); p_code.txa();
	p_code.label("@d1");
	p_code.cmp_abs(slots[1]); p_code.bne("@d2");
	p_code.lda_imm(0x00); p_code.sta_abs(slots[1]); p_code.txa();
	p_code.label("@d2");
	p_code.cmp_abs(slots[2]); p_code.bne("@done");
	p_code.lda_imm(0x00); p_code.sta_abs(slots[2]);
	p_code.label("@done");
	p_code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));
}

// say text: one message typed from several fragments. the string at $ec/$ed
// goes through the game's own typewriter. the first fragment enters
// Messages_Load after the string is found, which puts the cursor back and
// clears the box; later ones leave both alone and go on where the last one
// stopped. one ram byte says which it is, cleared when a script begins.
word fh::HackManager::apply_helper_StreamText(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;
	const word Open{ cfg_word(p_config, c::ID_HACK_SCRIPT_COMPOSED_LINE_RAM_ADDR) };

	// stored first: the box clear uses $ec/$ed
	code.lda_zp(RAM::ZP_Temp_Int24_L);
	code.sta_abs(RAM::TextSourceLo);
	code.lda_zp(RAM::ZP_Temp_Int24_M);
	code.sta_abs(RAM::TextSourceHi);
	code.lda_imm(0x00);
	code.sta_abs(RAM::TextSourceOffset);

	code.lda_abs(Open);
	code.bne("@continue");
	code.lda_imm(0x01);
	code.sta_abs(Open);
	code.jsr(cfg_word(p_config, c::ID_ROM_MESSAGES_LOAD_RESET));
	code.label("@continue");

	code.lda_imm(0x01);
	code.sta_abs(RAM::StringID); // nonzero until the string ends
	code.label("@pump");
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_UPDATEPORTRAITANIMATION));
	code.jsr(cfg_word(p_config, c::ID_ROM_TEXTBOX_SHOWNEXTCHAR));
	code.lda_abs(RAM::StringID);
	code.beq("@done");
	code.lda_abs(RAM::TextBox_Paused);
	code.beq("@pump");
	// a <p> in a fragment: the game's gate draws the cursor and A releases it
	code.jsr(cfg_word(p_config, c::ID_ROM_TEXT_CHECK_CONTINUEGATE));
	code.jmp("@pump");
	code.label("@done");
	code.rts();

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevSayText Text: types one fragment. 0 types nothing.
word fh::HackManager::apply_AtlasDevSayText(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr, word stream_text_helper_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.sta_zp(RAM::ZP_Temp_Int24_L);
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.sta_zp(RAM::ZP_Temp_Int24_M);
	code.ora_zp(RAM::ZP_Temp_Int24_L);
	code.beq("@done");
	code.jsr(stream_text_helper_addr);

	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevSayWord Register Text0..Text7: types the fragment the register
// picks. all eight are read every time; a bad register, a value above 7 or
// a 0 types nothing.
word fh::HackManager::apply_AtlasDevSayWord(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr, word stream_text_helper_addr) const {
	klib::Asm6502 code;
	const word Vars{ cfg_word(p_config, c::ID_HACK_SCRIPT_VAR_RAM_ADDR) };
	const byte VarCount{ cfg_byte(p_config, c::ID_HACK_SCRIPT_VAR_COUNT) };

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.cmp_imm(VarCount);
	code.bcc("@reg_ok");
	code.lda_imm(0xff);
	code.bne("@selected");
	code.label("@reg_ok");
	code.tax();
	code.lda_abs_x(Vars);
	code.cmp_imm(0x08);
	code.bcc("@selected");
	code.lda_imm(0xff);
	code.label("@selected");
	code.sta_zp(RAM::ZP_Temp_Int24_U);
	code.lda_imm(0x00);
	code.sta_zp(RAM::ZP_Temp_Int24_L);
	code.sta_zp(RAM::ZP_Temp_Int24_M);
	code.ldx_imm(0x00);

	code.label("@read");
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.pha();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.pha();
	code.txa();
	code.cmp_zp(RAM::ZP_Temp_Int24_U);
	code.bne("@discard");
	code.pla();
	code.sta_zp(RAM::ZP_Temp_Int24_M);
	code.pla();
	code.sta_zp(RAM::ZP_Temp_Int24_L);
	code.jmp("@next");
	code.label("@discard");
	code.pla();
	code.pla();
	code.label("@next");
	code.inx();
	code.cpx_imm(0x08);
	code.bne("@read");

	code.lda_zp(RAM::ZP_Temp_Int24_L);
	code.ora_zp(RAM::ZP_Temp_Int24_M);
	code.beq("@done");
	code.jsr(stream_text_helper_addr);

	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevMsgWaitDismiss: the prompt and A wait that end a Msg. the next
// fragment starts a new message.
word fh::HackManager::apply_AtlasDevMsgWaitDismiss(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.lda_imm(0x00);
	code.sta_abs(RAM::StringID); // 0, so the gate takes its end of message side
	code.label("@wait");
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_UPDATEPORTRAITANIMATION));
	code.jsr(cfg_word(p_config, c::ID_ROM_TEXT_CHECK_CONTINUEGATE));
	code.bcc("@wait");

	code.lda_imm(0x00);
	code.sta_abs(cfg_word(p_config, c::ID_HACK_SCRIPT_COMPOSED_LINE_RAM_ADDR));
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevPanCamera Direction: arms the game's own full-width pan on the
// current screen and returns. A bad direction, a camera that is not at rest,
// a dead player or a screen without smooth scrolling does nothing.
word fh::HackManager::apply_AtlasDevPanCamera(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.cmp_imm(0x02);
	code.bcs("@done");
	code.tax();
	code.lda_zp(RAM::ZP_Screen_ScrollDirection);
	code.cmp_imm(0xff);
	code.bne("@done");
	code.lda_abs(RAM::PlayerIsDead);
	code.bne("@done");
	code.lda_abs(RAM::SmoothPanEnabled);
	code.beq("@done");
	code.lda_zp(RAM::ZP_PPU_ScrollX);
	code.bne("@done");
	code.lda_zp(RAM::ZP_CameraNametableParity);
	code.sta_zp(RAM::ZP_PPU_ScrollScreenHoriz);
	code.lda_zp(RAM::ZP_PPU_ScrollX);
	code.sta_zp(RAM::ZP_PanLoadCounter);
	code.lda_imm(0x04);
	code.sta_zp(RAM::ZP_Screen_ScrollPlayerTransitionCounter);
	code.lda_zp(RAM::ZP_PlayerPosY);
	code.sta_zp(RAM::ZP_Maybe_PlayerY_ForScroll);
	code.lda_abs_x(ROM::PanParkedXTable);
	code.sta_zp(RAM::ZP_PanParkedX);
	// the direction goes last, it is what starts the pan
	code.txa();
	code.sta_zp(RAM::ZP_Screen_ScrollDirection);
	code.label("@done");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// AtlasDevPanCameraEx Direction Distance Speed Flags: a blocking pan on the
// current screen. Direction is 0 left or 1 right, Distance 1-255 pixels,
// Speed 1-4 pixels a frame, the most the vanilla pan does. Flags need one of
// bit 0, stay at the target, or bit 1, pan back first. Bit 2 eases both ends.
//
// Each pixel is one call of the game's own pan step. Its full-screen setup is
// not called: that decodes a destination screen, and there is none here. The
// sprites other than sprite 0 are moved with the background, so the hud split
// holds. The loop state stays on the stack.
word fh::HackManager::apply_AtlasDevPanCameraEx(
	const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const {
	klib::Asm6502 code;

	// all four are read before any check. from the stack pointer up:
	// Flags, Speed, Distance, Direction.
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); code.pha();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); code.pha();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); code.pha();
	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE)); code.pha();
	code.tsx();
	code.lda_abs_x(0x0104); code.cmp_imm(0x02); code.bcc("@direction_ok");
	code.jmp("@reject");
	code.label("@direction_ok");
	code.lda_abs_x(0x0103); code.bne("@distance_ok"); code.jmp("@reject");
	code.label("@distance_ok");
	code.lda_abs_x(0x0102); code.bne("@speed_nonzero"); code.jmp("@reject");
	code.label("@speed_nonzero"); code.cmp_imm(0x05);
	code.bcc("@speed_ok"); code.jmp("@reject");
	code.label("@speed_ok");
	code.lda_abs_x(0x0101); code.and_imm(0xf8); code.beq("@flags_range_ok");
	code.jmp("@reject");
	code.label("@flags_range_ok");
	code.lda_abs_x(0x0101); code.and_imm(0x03); code.cmp_imm(0x01);
	code.beq("@flags_ok"); code.cmp_imm(0x02); code.beq("@flags_ok");
	code.jmp("@reject");
	code.label("@flags_ok");
	code.lda_zp(RAM::ZP_Screen_ScrollDirection); code.cmp_imm(0xff);
	code.beq("@pan_idle"); code.jmp("@reject");
	code.label("@pan_idle");
	code.lda_abs(RAM::PlayerIsDead); code.beq("@alive"); code.jmp("@reject");
	code.label("@alive");
	code.lda_abs(RAM::SmoothPanEnabled); code.bne("@screen_live");
	code.jmp("@reject");
	code.label("@screen_live");

	// keep the three bytes the pan borrows, then set what the step reads:
	// the load cursor, the nametable page and the direction. a transition
	// counter of 4 skips the part where the pan drags the player.
	code.lda_zp(RAM::ZP_PanParkedX); code.pha();
	code.lda_zp(RAM::ZP_Maybe_PlayerY_ForScroll); code.pha();
	code.lda_zp(RAM::ZP_Screen_ScrollPlayerTransitionCounter); code.pha();
	code.lda_zp(RAM::ZP_PPU_ScrollX); code.sta_zp(RAM::ZP_PanLoadCounter);
	code.lda_zp(RAM::ZP_CameraNametableParity);
	code.sta_zp(RAM::ZP_PPU_ScrollScreenHoriz);
	code.tsx(); code.lda_abs_x(0x0107); code.sta_zp(RAM::ZP_Screen_ScrollDirection);
	code.lda_imm(0x04); code.sta_zp(RAM::ZP_Screen_ScrollPlayerTransitionCounter);

	// from the stack pointer up while it runs: progress, remaining, the three
	// saved bytes, Flags, Speed, Distance, Direction.
	code.tsx(); code.lda_abs_x(0x0106); code.pha(); // remaining
	code.lda_imm(0x00); code.pha();                // progress
	code.jsr(ROM::WaitForInterrupt);               // start right after a frame

	code.label("@frame");
	code.tsx(); code.lda_abs_x(0x0106); code.and_imm(0x04);
	code.beq("@linear");
	// the smaller of Speed and 1 + progress / 8
	code.lda_abs_x(0x0101); code.lsr_a(3); code.clc(); code.adc_imm(0x01);
	code.cmp_abs_x(0x0107); code.bcc("@accel_ready");
	code.lda_abs_x(0x0107);
	code.label("@accel_ready");
	code.pha();
	// and of that and 1 + (remaining - 1) / 8
	code.tsx(); code.lda_abs_x(0x0103); code.sec(); code.sbc_imm(0x01);
	code.lsr_a(3); code.clc(); code.adc_imm(0x01);
	code.cmp_abs_x(0x0101); code.bcc("@ease_ready");
	code.lda_abs_x(0x0101);
	code.label("@ease_ready");
	code.tay(); code.pla(); code.tya(); code.jmp("@clamp_steps");
	code.label("@linear");
	code.lda_abs_x(0x0107);
	code.label("@clamp_steps");
	code.tsx(); code.cmp_abs_x(0x0102); code.bcc("@steps_ready");
	code.lda_abs_x(0x0102);
	code.label("@steps_ready");
	code.pha(); // steps this frame

	code.label("@pixel");
	// a step can load a seam column and leave the camera where it was. only a
	// step that moved it counts as a pixel.
	code.lda_zp(RAM::ZP_PPU_ScrollX); code.pha();
	code.jsr(ROM::Screen_StepPan);
	code.pla(); code.cmp_zp(RAM::ZP_PPU_ScrollX); code.beq("@attempt_done");
	// move the x of every sprite but sprite 0
	code.tsx(); code.lda_abs_x(0x010a); code.tay();
	code.ldx_imm(0x07);
	code.label("@oam");
	code.lda_abs_x(RAM::SPRITE0_Y);
	code.cpy_imm(0x00); code.beq("@oam_left");
	code.sec(); code.sbc_imm(0x01); code.jmp("@oam_store");
	code.label("@oam_left");
	code.clc(); code.adc_imm(0x01);
	code.label("@oam_store");
	code.sta_abs_x(RAM::SPRITE0_Y);
	code.inx(); code.inx(); code.inx(); code.inx();
	code.cpx_imm(0x03); code.bne("@oam");
	code.tsx();
	code.dec_abs_x(0x0103);                     // remaining
	code.db(0xfe); code.dw(0x0102);             // INC progress,X
	// the step ends the pan at each full screen; go on if pixels are left
	code.lda_abs_x(0x0103); code.beq("@attempt_done");
	code.lda_abs_x(0x010a); code.sta_zp(RAM::ZP_Screen_ScrollDirection);
	code.label("@attempt_done");
	code.tsx();
	code.dec_abs_x(0x0101); code.bne("@pixel");
	code.pla();
	code.jsr(ROM::WaitForInterrupt);
	code.tsx(); code.lda_abs_x(0x0102); code.beq("@leg_done");
	code.jmp("@frame");

	code.label("@leg_done");
	code.tsx(); code.lda_abs_x(0x0106); code.and_imm(0x02);
	code.beq("@finish");
	// the way back: the same distance the other way, ending as a hold
	code.lda_abs_x(0x0106); code.eor_imm(0x03); code.sta_abs_x(0x0106);
	code.lda_abs_x(0x0109); code.eor_imm(0x01); code.sta_abs_x(0x0109);
	code.sta_zp(RAM::ZP_Screen_ScrollDirection);
	code.lda_abs_x(0x0108); code.sta_abs_x(0x0102);
	code.lda_imm(0x00); code.sta_abs_x(0x0101);
	code.jmp("@frame");

	code.label("@finish");
	code.lda_imm(0xff); code.sta_zp(RAM::ZP_Screen_ScrollDirection);
	code.tsx();
	code.lda_abs_x(0x0103); code.sta_zp(RAM::ZP_Screen_ScrollPlayerTransitionCounter);
	code.lda_abs_x(0x0104); code.sta_zp(RAM::ZP_Maybe_PlayerY_ForScroll);
	code.lda_abs_x(0x0105); code.sta_zp(RAM::ZP_PanParkedX);
	for (int i{ 0 }; i < 9; ++i) code.pla();
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	code.label("@reject");
	code.pla(); code.pla(); code.pla(); code.pla();
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_INVOKENEXTACTION));

	return get_next_cpu_addr(cpu_addr,
		code.apply_hack_and_clear(p_rom, 12, cpu_addr));
}

// main orchestrator - injects the script routines specified by users through the configuration xml
// and extends the scripting language itself
std::size_t fh::HackManager::apply_script_library(const fe::Config& p_config, std::vector<byte>& p_rom,
	std::size_t p_file_offset, const std::vector<ScriptLibraryEntry>& p_lib, std::size_t p_base_opcode_count) {

	for (const auto& entry : p_lib)
		validate_script_opcode_params(entry);

	const std::set<HackLib> FLAG_REQUIRED{ HackLib::SetFlag, HackLib::ClearFlag, HackLib::IfFlag,
	HackLib::SelectFlag, HackLib::SetSelectedFlag, HackLib::ClearSelectedFlag, HackLib::IfSelectedFlag,
	HackLib::AtlasDevReadFlagToVar };
	const std::set<HackLib> QUEST_FLAG_REQUIRED{ HackLib::SetQuestFlag, HackLib::ClearQuestFlag, HackLib::IfQuestFlag };
	const std::set<HackLib> COMPARE_EQUALS_REQUIRED{ HackLib::IfWorld, HackLib::IfScreen, HackLib::IfStage, HackLib::IfYX, HackLib::IfDoorYX,
	HackLib::IfAddrEquals, HackLib::IfWorldAndScreen };
	const std::set<HackLib> COMPARE_BETWEEN_REQUIRED{ HackLib::IfAddrBetween };
	const std::set<HackLib> LOAD_WORD_REQUIRED{ HackLib::IfAddrEquals, HackLib::IfAddrBetween, HackLib::SetAddr };
	const std::set<HackLib> BLOCK_POS_REQUIRED{
		HackLib::IfYX, HackLib::AtlasDevGetPlayerPositionToVars };
	const std::set<HackLib> VAR_OPERAND_REQUIRED{
	HackLib::AtlasDevSetVar, HackLib::AtlasDevAddVar, HackLib::AtlasDevSubVar,
	HackLib::AtlasDevIfVarEqual, HackLib::AtlasDevIfVarLess,
	HackLib::AtlasDevIfVarGreaterEqual, HackLib::AtlasDevRandomVar, HackLib::AtlasDevCopyVar,
	HackLib::AtlasDevVarBitOp, HackLib::AtlasDevVarShift, HackLib::AtlasDevClampVar,
	HackLib::AtlasDevIfVarMask, HackLib::AtlasDevRepeat, HackLib::AtlasDevSwitch,
	HackLib::AtlasDevSwapVar };
	const std::set<HackLib> DYNAMIC_TEXT_REQUIRED{
		HackLib::AtlasDevSayText, HackLib::AtlasDevSayWord };
	// both fragment opcodes need the Begin hook: it clears their ram byte too
	const std::set<HackLib> SCRIPT_VARIABLE_REQUIRED{
		HackLib::AtlasDevSayText, HackLib::AtlasDevSayWord,
		HackLib::AtlasDevSetVar, HackLib::AtlasDevAddVar, HackLib::AtlasDevSubVar,
		HackLib::AtlasDevIfVarEqual, HackLib::AtlasDevIfVarLess,
		HackLib::AtlasDevIfVarGreaterEqual, HackLib::AtlasDevRandomVar, HackLib::AtlasDevCopyVar,
		HackLib::AtlasDevShowNumberInMessage, HackLib::AtlasDevShowChoiceToVar,
		HackLib::AtlasDevShowMessageFromVar, HackLib::AtlasDevCountActiveEntities,
		HackLib::AtlasDevFindEntity, HackLib::AtlasDevEntityFieldToVar,
		HackLib::AtlasDevDrawVarNumber, HackLib::AtlasDevGetLocationToVars,
		HackLib::AtlasDevGetPlayerPositionToVars, HackLib::AtlasDevVarBitOp,
		HackLib::AtlasDevVarShift, HackLib::AtlasDevClampVar,
		HackLib::AtlasDevIfVarMask, HackLib::AtlasDevGetEffectTime,
	HackLib::AtlasDevRepeat, HackLib::AtlasDevSwitch, HackLib::AtlasDevSwapVar,
	HackLib::AtlasDevPeekToVar, HackLib::AtlasDevFrameCountToVar,
	HackLib::AtlasDevReadFlagToVar, HackLib::AtlasDevWriteVarToMetatile };
	// opcodes needing access to the sprite type table
	const std::set<HackLib> SPRITE_TYPE_LOOKUP_REQUIRED{
		HackLib::IfAnyEnemy, HackLib::IfAnyBoss, HackLib::IfAnyEnemyOrBoss, HackLib::IfAnySpriteOfType };
	// opcodes needing access to the get item using shop logic helper
	const std::set<HackLib> RECEIVE_ITEM_SHOP_LOGIC_REQUIRED{ HackLib::IfNotGetItem, HackLib::IfNotGetItemSilent };
	// flag functions need access to the bitmask lookup table
	std::set<HackLib> BITMASK_TABLE_REQUIRED{ FLAG_REQUIRED };
	BITMASK_TABLE_REQUIRED.insert(begin(QUEST_FLAG_REQUIRED), end(QUEST_FLAG_REQUIRED));

	std::vector<word> script_impl_addresses{ read_script_opcode_addrs(p_rom, p_base_opcode_count) };

	const auto rom_addr_start{ klib::Asm6502::get_rom_address(p_file_offset) };
	assert(rom_addr_start.Bank == 12);

	word cpu_addr{ rom_addr_start.CpuAddr };
	// cpu addresses of optional helpers
	std::optional<word> bitmask_table_addr,
		sprite_type_lookup_addr,
		flag_decode_helper_addr,
		quest_flag_decode_helper_addr,
		compare_equals_helper_addr,
		compare_between_helper_addr,
		load_word_helper_addr,
		block_pos_helper_addr,
		var_operand_helper_addr,
		stream_text_helper_addr,
		walk_allowed_addr,
		walk_tick_addr,
		receive_item_shop_logic_addr;

	// check if the bitmask lookup table needs to be installed
	if (requires_any(p_lib, BITMASK_TABLE_REQUIRED)) {
		const std::vector<byte> BITMASK_TABLE{ 0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80 };
		bitmask_table_addr = cpu_addr;
		cpu_addr = get_next_cpu_addr(bitmask_table_addr.value(), klib::Asm6502::apply_bytes(p_rom, BITMASK_TABLE, 12, bitmask_table_addr.value()));
	}

	// check if the sprite type lookup needs to be installed
	if (requires_any(p_lib, SPRITE_TYPE_LOOKUP_REQUIRED)) {
		sprite_type_lookup_addr = cpu_addr;
		cpu_addr = apply_helper_IfSpriteTypePresent(p_config, p_rom, sprite_type_lookup_addr.value());
	}

	// check if the receive item using shop logic helper needs to be installed
	if (requires_any(p_lib, RECEIVE_ITEM_SHOP_LOGIC_REQUIRED)) {
		receive_item_shop_logic_addr = cpu_addr;
		cpu_addr = apply_helper_ReceiveItemShopLogic(p_config, p_rom, receive_item_shop_logic_addr.value());
	}

	// check if the flag-check helper must be installed
	if (requires_any(p_lib, FLAG_REQUIRED)) {
		// install hack which clears flag-memory since vanilla does not
		install_hack_clear_flag_memory(p_config, p_rom);
		// install wram to sram for flag data for en-transl and derivatives
		if (p_config.boolean_or(c::ID_FLAGS_WRAM_TO_SRAM, false))
			install_static_hack_flags_to_sram(p_config, p_rom);
		// install the persistent flag decoder helper
		flag_decode_helper_addr = cpu_addr;
		cpu_addr = apply_helper_DecodeScriptFlag(p_config, p_rom, flag_decode_helper_addr.value());
	}

	// check if the quest flag-check helper must be installed
	if (requires_any(p_lib, QUEST_FLAG_REQUIRED)) {
		quest_flag_decode_helper_addr = cpu_addr;
		cpu_addr = apply_helper_DecodeQuestFlag(p_config, p_rom, cpu_addr);
	}

	// install the generic A == operand helper
	if (requires_any(p_lib, COMPARE_EQUALS_REQUIRED)) {
		compare_equals_helper_addr = cpu_addr;
		cpu_addr = apply_helper_IfAEquals(p_config, p_rom, cpu_addr);
	}

	// install the generic min <= A <= max helper
	if (requires_any(p_lib, COMPARE_BETWEEN_REQUIRED)) {
		compare_between_helper_addr = cpu_addr;
		cpu_addr = apply_helper_IfABetween(p_config, p_rom, cpu_addr);
	}

	// check if the load word into (lo, hi) = ($e2, $e3) helper must be installed
	if (requires_any(p_lib, LOAD_WORD_REQUIRED)) {
		load_word_helper_addr = cpu_addr;
		cpu_addr = apply_helper_LoadWord(p_config, p_rom, cpu_addr);
	}

	// check if the block normalizer helper must be installed
	if (requires_any(p_lib, BLOCK_POS_REQUIRED)) {
		block_pos_helper_addr = cpu_addr;
		cpu_addr = apply_helper_GetPlayerBlockPos(p_rom, cpu_addr);
	}

	if (requires_any(p_lib, SCRIPT_VARIABLE_REQUIRED)) {
		// runtime hooks must not be installed during iScript assembly,
		// as they would persist in the editor's ROM data
		// defer installation until the ROM patching/hack install pass
		verify_combined_build("Script variable runtime");
		require_runtime(c::REQ_SCRIPT_VAR_RESET);
	}

	// operand frame shared by the two-operand var opcodes
	if (requires_any(p_lib, VAR_OPERAND_REQUIRED)) {
		var_operand_helper_addr = cpu_addr;
		cpu_addr = apply_helper_LoadVarOperands(p_config, p_rom, cpu_addr);
	}

	if (requires_any(p_lib, DYNAMIC_TEXT_REQUIRED)) {
		stream_text_helper_addr = cpu_addr;
		cpu_addr = apply_helper_StreamText(p_config, p_rom, cpu_addr);
		require_runtime(c::REQ_DYNAMIC_TEXT);
	}

	if (requires_any(p_lib, { HackLib::AtlasDevWalkTo, HackLib::AtlasDevEntityWalkTo })) {
		walk_allowed_addr = cpu_addr;
		cpu_addr = apply_helper_WalkAllowed(p_config, p_rom, cpu_addr);
		walk_tick_addr = cpu_addr;
		cpu_addr = apply_helper_WalkTick(p_config, p_rom, cpu_addr);
	}

	for (const auto& entry : p_lib) {
		const auto llib{ entry.type };

		script_impl_addresses.push_back(cpu_addr - 1);

		switch (llib) {

		case HackLib::SetFlag: {
			cpu_addr = apply_SetFlag(p_config, p_rom, cpu_addr, flag_decode_helper_addr.value(), bitmask_table_addr.value());
			break;
		}
		case HackLib::ClearFlag: {
			cpu_addr = apply_ClearFlag(p_config, p_rom, cpu_addr, flag_decode_helper_addr.value(), bitmask_table_addr.value());
			break;
		}
		case HackLib::IfFlag: {
			cpu_addr = apply_IfFlag(p_config, p_rom, cpu_addr, flag_decode_helper_addr.value(), bitmask_table_addr.value());
			break;
		}
		case HackLib::SelectFlag: {
			cpu_addr = apply_SelectFlag(p_config, p_rom, cpu_addr);
			break;
		}
		case HackLib::SetSelectedFlag: {
			cpu_addr = apply_SetSelectedFlag(p_config, p_rom, cpu_addr, bitmask_table_addr.value());
			break;
		}
		case HackLib::ClearSelectedFlag: {
			cpu_addr = apply_ClearSelectedFlag(p_config, p_rom, cpu_addr, bitmask_table_addr.value());
			break;
		}
		case HackLib::IfSelectedFlag: {
			cpu_addr = apply_IfSelectedFlag(p_config, p_rom, cpu_addr, bitmask_table_addr.value());
			break;
		}
		case HackLib::SetQuestFlag: {
			cpu_addr = apply_SetQuestFlag(p_config, p_rom, cpu_addr, quest_flag_decode_helper_addr.value(), bitmask_table_addr.value());
			break;
		}
		case HackLib::ClearQuestFlag: {
			cpu_addr = apply_ClearQuestFlag(p_config, p_rom, cpu_addr, quest_flag_decode_helper_addr.value(), bitmask_table_addr.value());
			break;
		}
		case HackLib::IfQuestFlag: {
			cpu_addr = apply_IfQuestFlag(p_config, p_rom, cpu_addr, quest_flag_decode_helper_addr.value(), bitmask_table_addr.value());
			break;
		}
		case HackLib::RunScreenHandler: {
			cpu_addr = apply_RunScreenHandler(p_config, p_rom, cpu_addr);
			break;
		}
		case HackLib::ApplyTilemapChanges: {
			cpu_addr = apply_ApplyTilemapChanges(p_config, p_rom, cpu_addr);
			break;
		}
		case HackLib::GetXP: {
			cpu_addr = apply_GetXP(p_config, p_rom, cpu_addr);
			break;
		}
		case HackLib::IfWorld: {
			cpu_addr = apply_IfWorld(p_rom, cpu_addr, compare_equals_helper_addr.value());
			break;
		}
		case HackLib::IfScreen: {
			cpu_addr = apply_IfScreen(p_rom, cpu_addr, compare_equals_helper_addr.value());
			break;
		}
		case HackLib::IfWorldAndScreen: {
			cpu_addr = apply_IfWorldAndScreen(p_config, p_rom, cpu_addr, compare_equals_helper_addr.value());
			break;
		}
		case HackLib::IfStage: {
			cpu_addr = apply_IfStage(p_rom, cpu_addr, compare_equals_helper_addr.value());
			break;
		}
		case HackLib::Die: {
			cpu_addr = apply_Die(p_config, p_rom, cpu_addr);
			break;
		}
		case HackLib::JSR: {
			cpu_addr = apply_JSR(p_config, p_rom, cpu_addr);
			break;
		}
		case HackLib::Return: {
			cpu_addr = apply_Return(p_config, p_rom, cpu_addr);
			break;
		}
		case HackLib::ForceDoor: {
			cpu_addr = apply_ForceDoor(p_config, p_rom, cpu_addr);
			break;
		}
		case HackLib::IfYX: {
			cpu_addr = apply_IfYX(p_rom, cpu_addr, block_pos_helper_addr.value(), compare_equals_helper_addr.value());
			break;
		}
		case HackLib::IfDoorYX: {
			cpu_addr = apply_IfDoorYX(p_rom, cpu_addr, compare_equals_helper_addr.value());
			break;
		}
		case HackLib::IfAddrEquals: {
			cpu_addr = apply_IfAddrEquals(p_rom, cpu_addr, load_word_helper_addr.value(), compare_equals_helper_addr.value());
			break;
		}
		case HackLib::IfAddrBetween: {
			cpu_addr = apply_IfAddrBetween(p_rom, cpu_addr, load_word_helper_addr.value(), compare_between_helper_addr.value());
			break;
		}
		case HackLib::SetAddr:
			cpu_addr = apply_SetAddr(p_config, p_rom, cpu_addr, load_word_helper_addr.value());
			break;
		case HackLib::Respawn:
			cpu_addr = apply_Respawn(p_config, p_rom, cpu_addr);
			break;
		case HackLib::MsgEx:
			cpu_addr = apply_MsgEx(p_config, p_rom, cpu_addr);
			break;
		case HackLib::MsgNoskipEx:
			cpu_addr = apply_MsgNoskipEx(p_config, p_rom, cpu_addr);
			break;
		case HackLib::MsgPromptEx:
			cpu_addr = apply_MsgPromptEx(p_config, p_rom, cpu_addr);
			break;
		case HackLib::IfMsgPromptEx:
			cpu_addr = apply_IfMsgPromptEx(p_config, p_rom, cpu_addr);
			break;
		case HackLib::ClearSelectedItem:
			cpu_addr = apply_ClearSelectedItem(p_config, p_rom, cpu_addr);
			break;
		case HackLib::ShowItem:
			cpu_addr = apply_ShowItem(p_config, p_rom, cpu_addr);
			break;
		case HackLib::GetItemSilent:
			cpu_addr = apply_GetItemSilent(p_config, p_rom, cpu_addr);
			break;
		case HackLib::IfNotGetItem:
			cpu_addr = apply_IfNotGetItem(p_config, p_rom, cpu_addr, receive_item_shop_logic_addr.value());
			break;
		case HackLib::IfNotGetItemSilent:
			cpu_addr = apply_IfNotGetItemSilent(p_config, p_rom, cpu_addr, receive_item_shop_logic_addr.value());
			break;
		case HackLib::SetDefaultMusic:
			cpu_addr = apply_SetDefaultMusic(p_config, p_rom, cpu_addr);
			break;
		case HackLib::IfAnyEnemy:
			cpu_addr = apply_IfAnyEnemy(p_config, p_rom, cpu_addr, sprite_type_lookup_addr.value());
			break;
		case HackLib::IfAnyBoss:
			cpu_addr = apply_IfAnyBoss(p_config, p_rom, cpu_addr, sprite_type_lookup_addr.value());
			break;
		case HackLib::IfAnyEnemyOrBoss:
			cpu_addr = apply_IfAnyEnemyOrBoss(p_config, p_rom, cpu_addr, sprite_type_lookup_addr.value());
			break;
		case HackLib::IfAnySpriteOfType:
			cpu_addr = apply_IfAnySpriteOfType(p_config, p_rom, cpu_addr, sprite_type_lookup_addr.value());
			break;
		case HackLib::SpawnEntityWithIScript:
			cpu_addr = apply_SpawnEntityWithIScript(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevSetVar:
			cpu_addr = apply_AtlasDevSetVar(p_config, p_rom, cpu_addr, var_operand_helper_addr.value());
			break;
		case HackLib::AtlasDevAddVar:
			cpu_addr = apply_AtlasDevAddVar(p_config, p_rom, cpu_addr, var_operand_helper_addr.value());
			break;
		case HackLib::AtlasDevSubVar:
			cpu_addr = apply_AtlasDevSubVar(p_config, p_rom, cpu_addr, var_operand_helper_addr.value());
			break;
		case HackLib::AtlasDevIfVarEqual:
			cpu_addr = apply_AtlasDevIfVarEqual(p_config, p_rom, cpu_addr, var_operand_helper_addr.value());
			break;
		case HackLib::AtlasDevIfVarLess:
			cpu_addr = apply_AtlasDevIfVarLess(p_config, p_rom, cpu_addr, var_operand_helper_addr.value());
			break;
		case HackLib::AtlasDevIfVarGreaterEqual:
			cpu_addr = apply_AtlasDevIfVarGreaterEqual(p_config, p_rom, cpu_addr, var_operand_helper_addr.value());
			break;
		case HackLib::AtlasDevRandomVar:
			cpu_addr = apply_AtlasDevRandomVar(p_config, p_rom, cpu_addr, var_operand_helper_addr.value());
			break;
		case HackLib::AtlasDevCopyVar:
			cpu_addr = apply_AtlasDevCopyVar(p_config, p_rom, cpu_addr, var_operand_helper_addr.value());
			break;

		case HackLib::AtlasDevShakeScreen: {
			cpu_addr = apply_AtlasDevShakeScreen(p_config, p_rom, cpu_addr);
			break;
		}
		case HackLib::AtlasDevFadeOut: {
			cpu_addr = apply_AtlasDevFadeOut(p_config, p_rom, cpu_addr);
			break;
		}
		case HackLib::AtlasDevFadeIn: {
			cpu_addr = apply_AtlasDevFadeIn(p_config, p_rom, cpu_addr);
			break;
		}
		case HackLib::AtlasDevSetMusic:
			cpu_addr = apply_AtlasDevSetMusic(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevPlaySFX:
			cpu_addr = apply_AtlasDevPlaySFX(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevIfMusic:
			cpu_addr = apply_AtlasDevIfMusic(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevShowSequentialMessages:
			cpu_addr = apply_AtlasDevShowSequentialMessages(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevShowNumberInMessage:
			cpu_addr = apply_AtlasDevShowNumberInMessage(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevShowChoiceToVar:
			cpu_addr = apply_AtlasDevShowChoiceToVar(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevClearPortrait:
			cpu_addr = apply_AtlasDevClearPortrait(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevEntitySayMessage:
			cpu_addr = apply_AtlasDevEntitySayMessage(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevShowMessageFromVar:
			cpu_addr = apply_AtlasDevShowMessageFromVar(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevHideTextbox:
			cpu_addr = apply_AtlasDevHideTextbox(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevSetPortrait:
			cpu_addr = apply_AtlasDevSetPortrait(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevOpenTextbox:
			cpu_addr = apply_AtlasDevOpenTextbox(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevCloseDialogue:
			cpu_addr = apply_AtlasDevCloseDialogue(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevIfEntityCountAtLeast:
			cpu_addr = apply_AtlasDevIfEntityCountAtLeast(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevCountActiveEntities:
			cpu_addr = apply_AtlasDevCountActiveEntities(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevFindEntity:
			cpu_addr = apply_AtlasDevFindEntity(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevFreezeEntities:
			cpu_addr = apply_AtlasDevFreezeEntities(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevResumeEntities:
			cpu_addr = apply_AtlasDevResumeEntities(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevIfBossPresent:
			cpu_addr = apply_AtlasDevIfBossPresent(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevIfEntityTypePresent:
			cpu_addr = apply_AtlasDevIfEntityTypePresent(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevIfEntitySlotActive:
			cpu_addr = apply_AtlasDevIfEntitySlotActive(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevIfEntityHidden:
			cpu_addr = apply_AtlasDevIfEntityHidden(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevSetEntityHidden:
			cpu_addr = apply_AtlasDevSetEntityHidden(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevSetEntityHealth:
			cpu_addr = apply_AtlasDevSetEntityHealth(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevDamageEntity:
			cpu_addr = apply_AtlasDevDamageEntity(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevHealEntity:
			cpu_addr = apply_AtlasDevHealEntity(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevSetEntityInvincible:
			cpu_addr = apply_AtlasDevSetEntityInvincible(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevFaceEntityToPlayer:
			cpu_addr = apply_AtlasDevFaceEntityToPlayer(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevKnockbackEntity:
			cpu_addr = apply_AtlasDevKnockbackEntity(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevSetEntityBehavior:
			cpu_addr = apply_AtlasDevSetEntityBehavior(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevSetEntitySpeed:
			cpu_addr = apply_AtlasDevSetEntitySpeed(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevSetEntityFacing:
			cpu_addr = apply_AtlasDevSetEntityFacing(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevEntityFieldToVar:
			cpu_addr = apply_AtlasDevEntityFieldToVar(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevDrawVarNumber:
			cpu_addr = apply_AtlasDevDrawVarNumber(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevGetLocationToVars:
			cpu_addr = apply_AtlasDevGetLocationToVars(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevGetPlayerPositionToVars:
			cpu_addr = apply_AtlasDevGetPlayerPositionToVars(p_config, p_rom, cpu_addr,
				block_pos_helper_addr.value());
			break;

		case HackLib::AtlasDevVarBitOp:
			cpu_addr = apply_AtlasDevVarBitOp(p_config, p_rom, cpu_addr, var_operand_helper_addr.value());
			break;

		case HackLib::AtlasDevVarShift:
			cpu_addr = apply_AtlasDevVarShift(p_config, p_rom, cpu_addr, var_operand_helper_addr.value());
			break;

		case HackLib::AtlasDevClampVar:
			cpu_addr = apply_AtlasDevClampVar(p_config, p_rom, cpu_addr, var_operand_helper_addr.value());
			break;

		case HackLib::AtlasDevIfVarMask:
			cpu_addr = apply_AtlasDevIfVarMask(p_config, p_rom, cpu_addr, var_operand_helper_addr.value());
			break;

		case HackLib::AtlasDevIfPlayerFacing:
			cpu_addr = apply_AtlasDevIfPlayerFacing(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevIfPlayerClimbing:
			cpu_addr = apply_AtlasDevIfPlayerClimbing(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevIfPlayerGrounded:
			cpu_addr = apply_AtlasDevIfPlayerGrounded(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevIfPlayerAttacking:
			cpu_addr = apply_AtlasDevIfPlayerAttacking(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevIfPlayerInvincible:
			cpu_addr = apply_AtlasDevIfPlayerInvincible(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevIfPlayerDead:
			cpu_addr = apply_AtlasDevIfPlayerDead(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevIfSelectedWeapon:
			cpu_addr = apply_AtlasDevIfSelectedWeapon(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevIfSelectedMagic:
			cpu_addr = apply_AtlasDevIfSelectedMagic(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevIfSelectedItem:
			cpu_addr = apply_AtlasDevIfSelectedItem(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevIfEquippedItem:
			cpu_addr = apply_AtlasDevIfEquippedItem(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevEquipItem:
			cpu_addr = apply_AtlasDevEquipItem(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevRemoveAllItems:
			cpu_addr = apply_AtlasDevRemoveAllItems(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevUseSelectedItem:
			cpu_addr = apply_AtlasDevUseSelectedItem(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevIfInventoryFull:
			cpu_addr = apply_AtlasDevIfInventoryFull(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevClearCarriedInventory:
			cpu_addr = apply_AtlasDevClearCarriedInventory(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevDamagePlayer:
			cpu_addr = apply_AtlasDevDamagePlayer(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevSetInvincibilityFrames:
			cpu_addr = apply_AtlasDevSetInvincibilityFrames(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevKnockbackPlayer:
			cpu_addr = apply_AtlasDevKnockbackPlayer(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevForceJump:
			cpu_addr = apply_AtlasDevForceJump(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevSetPlayerVelocity:
			cpu_addr = apply_AtlasDevSetPlayerVelocity(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevAttack:
			cpu_addr = apply_AtlasDevAttack(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevWaitFrames:
			cpu_addr = apply_AtlasDevWaitFrames(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevWaitForButtonPress:
			cpu_addr = apply_AtlasDevWaitForButtonPress(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevIfButtonHeld:
			cpu_addr = apply_AtlasDevIfButtonHeld(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevIfButtonPressed:
			cpu_addr = apply_AtlasDevIfButtonPressed(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevSetFacing:
			cpu_addr = apply_AtlasDevSetFacing(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevSetPlayerPosition:
			cpu_addr = apply_AtlasDevSetPlayerPosition(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevOpenWindow:
			cpu_addr = apply_AtlasDevOpenWindow(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevShowIcon:
			cpu_addr = apply_AtlasDevShowIcon(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevCloseWindow:
			cpu_addr = apply_AtlasDevCloseWindow(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevLayText:
			cpu_addr = apply_AtlasDevLayText(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevOpenWindowAtEntity:
			cpu_addr = apply_AtlasDevOpenWindowAtEntity(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevRestoreRect:
			cpu_addr = apply_AtlasDevRestoreRect(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevShowItemName:
			cpu_addr = apply_AtlasDevShowItemName(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevShowIconEx:
			cpu_addr = apply_AtlasDevShowIconEx(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevClearText:
			cpu_addr = apply_AtlasDevClearText(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevLayTextAt:
			cpu_addr = apply_AtlasDevLayTextAt(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevClearTextLine:
			cpu_addr = apply_AtlasDevClearTextLine(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevLayTextLine:
			cpu_addr = apply_AtlasDevLayTextLine(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevSetHealth:
			cpu_addr = apply_AtlasDevSetHealth(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevSetMana:
			cpu_addr = apply_AtlasDevSetMana(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevFullHeal:
			cpu_addr = apply_AtlasDevFullHeal(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevFullMana:
			cpu_addr = apply_AtlasDevFullMana(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevIfHealthBelow:
			cpu_addr = apply_AtlasDevIfHealthBelow(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevIfHealthAtLeast:
			cpu_addr = apply_AtlasDevIfHealthAtLeast(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevIfManaAtLeast:
			cpu_addr = apply_AtlasDevIfManaAtLeast(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevSetExperience:
			cpu_addr = apply_AtlasDevSetExperience(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevSetGold:
			cpu_addr = apply_AtlasDevSetGold(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevIfGoldAtLeast:
			cpu_addr = apply_AtlasDevIfGoldAtLeast(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevIfXPAtLeast:
			cpu_addr = apply_AtlasDevIfXPAtLeast(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevIfItemCount:
			cpu_addr = apply_AtlasDevIfItemCount(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevSetPalette:
			cpu_addr = apply_AtlasDevSetPalette(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevRestorePalette:
			cpu_addr = apply_AtlasDevRestorePalette(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevLoadBgPalette:
			cpu_addr = apply_AtlasDevLoadBgPalette(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevLoadSpritePalette:
			cpu_addr = apply_AtlasDevLoadSpritePalette(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevFlashScreen:
			cpu_addr = apply_AtlasDevFlashScreen(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevSetColorEmphasis:
			cpu_addr = apply_AtlasDevSetColorEmphasis(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevQueuePaletteFlush:
			cpu_addr = apply_AtlasDevQueuePaletteFlush(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevWipeScreenStep:
			cpu_addr = apply_AtlasDevWipeScreenStep(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevAnimateTiles:
			cpu_addr = apply_AtlasDevAnimateTiles(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevSetTextColor:
			cpu_addr = apply_AtlasDevSetTextColor(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevSetAttrRect:
			cpu_addr = apply_AtlasDevSetAttrRect(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevPlaceChrTile:
			cpu_addr = apply_AtlasDevPlaceChrTile(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevWarpToDoor:
			cpu_addr = apply_AtlasDevWarpToDoor(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevWarpAreaScreenPos:
			cpu_addr = apply_AtlasDevWarpAreaScreenPos(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevSpawnEntity:
			cpu_addr = apply_AtlasDevSpawnEntity(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevDropItem:
			cpu_addr = apply_AtlasDevDropItem(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevDespawnEntity:
			cpu_addr = apply_AtlasDevDespawnEntity(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevDespawnAllEntities:
			cpu_addr = apply_AtlasDevDespawnAllEntities(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevSetMetatile:
			cpu_addr = apply_AtlasDevSetMetatile(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevDissolveEntity:
			cpu_addr = apply_AtlasDevDissolveEntity(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevSetEntityPosition:
			cpu_addr = apply_AtlasDevSetEntityPosition(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevSetEntityScript:
			cpu_addr = apply_AtlasDevSetEntityScript(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevSetEntityBScript:
			cpu_addr = apply_AtlasDevSetEntityBScript(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevIfEntityInRange:
			cpu_addr = apply_AtlasDevIfEntityInRange(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevSetScreenEvent:
			cpu_addr = apply_AtlasDevSetScreenEvent(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevApplyEffect:
			cpu_addr = apply_AtlasDevApplyEffect(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevCastSpell:
			cpu_addr = apply_AtlasDevCastSpell(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevIfMagicActive:
			cpu_addr = apply_AtlasDevIfMagicActive(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevClearVisibleMagic:
			cpu_addr = apply_AtlasDevClearVisibleMagic(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevSpawnMagicAt:
			cpu_addr = apply_AtlasDevSpawnMagicAt(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevCastSpellFromEntity:
			cpu_addr = apply_AtlasDevCastSpellFromEntity(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevSetMagicPosition:
			cpu_addr = apply_AtlasDevSetMagicPosition(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevSetMagicFacing:
			cpu_addr = apply_AtlasDevSetMagicFacing(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevArmRole:
			cpu_addr = apply_AtlasDevArmRole(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevDayNight:
			cpu_addr = apply_AtlasDevDayNight(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevIfEffectActive:
			cpu_addr = apply_AtlasDevIfEffectActive(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevGetEffectTime:
			cpu_addr = apply_AtlasDevGetEffectTime(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevClearTimedEffect:
			cpu_addr = apply_AtlasDevClearTimedEffect(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevClearTimedEffects:
			cpu_addr = apply_AtlasDevClearTimedEffects(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevRepeat:
			cpu_addr = apply_AtlasDevRepeat(p_config, p_rom, cpu_addr, var_operand_helper_addr.value());
			break;
		case HackLib::AtlasDevSwitch:
			cpu_addr = apply_AtlasDevSwitch(p_config, p_rom, cpu_addr, var_operand_helper_addr.value());
			break;
		case HackLib::AtlasDevSwapVar:
			cpu_addr = apply_AtlasDevSwapVar(p_config, p_rom, cpu_addr, var_operand_helper_addr.value());
			break;
		case HackLib::AtlasDevIfRandomChance:
			cpu_addr = apply_AtlasDevIfRandomChance(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevPeekToVar:
			cpu_addr = apply_AtlasDevPeekToVar(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevFrameCountToVar:
			cpu_addr = apply_AtlasDevFrameCountToVar(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevReadFlagToVar: {
			cpu_addr = apply_AtlasDevReadFlagToVar(p_config, p_rom, cpu_addr,
				flag_decode_helper_addr.value(), bitmask_table_addr.value());
			break;
		}
		case HackLib::AtlasDevWriteVarToMetatile:
			cpu_addr = apply_AtlasDevWriteVarToMetatile(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevShowInventoryMenu:
			cpu_addr = apply_AtlasDevShowInventoryMenu(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevShowMessageTimed:
			cpu_addr = apply_AtlasDevShowMessageTimed(p_config, p_rom, cpu_addr);
			break;

		case HackLib::AtlasDevSayText:
			cpu_addr = apply_AtlasDevSayText(p_config, p_rom, cpu_addr,
				stream_text_helper_addr.value());
			break;
		case HackLib::AtlasDevSayWord:
			cpu_addr = apply_AtlasDevSayWord(p_config, p_rom, cpu_addr,
				stream_text_helper_addr.value());
			break;
		case HackLib::AtlasDevMsgWaitDismiss:
			cpu_addr = apply_AtlasDevMsgWaitDismiss(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevPanCamera:
			cpu_addr = apply_AtlasDevPanCamera(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevPanCameraEx:
			cpu_addr = apply_AtlasDevPanCameraEx(p_config, p_rom, cpu_addr);
			break;
		case HackLib::AtlasDevWalkTo:
			cpu_addr = apply_AtlasDevWalkTo(p_config, p_rom, cpu_addr, entry.params,
				walk_allowed_addr.value(), walk_tick_addr.value());
			break;
		case HackLib::AtlasDevEntityWalkTo:
			cpu_addr = apply_AtlasDevEntityWalkTo(p_config, p_rom, cpu_addr, entry.params,
				walk_allowed_addr.value(), walk_tick_addr.value());
			break;

		case HackLib::Count:
		default:
			throw std::runtime_error("Unsupported script library routine.");
		}
	}

	// recreate the script jump table and update references
	cpu_addr += static_cast<word>(write_script_opcode_table(p_rom, cpu_addr, script_impl_addresses));

	// store the opcode defs
	m_project_opcodes = p_lib;

	return klib::Asm6502::get_file_offset(rom_addr_start.Bank, cpu_addr);
}

// compatibility wrapper for regression tests
// TODO: update tests and remove
std::size_t fh::HackManager::apply_script_library(const fe::Config& p_config, std::vector<byte>& p_rom,
	std::size_t p_file_offset, const std::vector<HackLib>& p_lib, std::size_t p_base_opcode_count) {

	std::vector<ScriptLibraryEntry> entries;
	entries.reserve(p_lib.size());

	for (const auto& type : p_lib)
		entries.push_back({ type,{} });

	return apply_script_library(p_config, p_rom, p_file_offset, entries, p_base_opcode_count);
}

// secondary orchestrator for installing additional opcode runtime dependencies
word fh::HackManager::install_script_runtime_dependencies(const fe::Config& p_config, std::vector<byte>& p_rom,
	byte p_bank, word cpu_addr) {

	if (p_bank == 12) {
		if (requires_runtime(c::REQ_SCRIPT_VAR_RESET))
			cpu_addr = install_script_variable_reset(p_config, p_rom, cpu_addr, requires_runtime(c::REQ_DYNAMIC_TEXT));
	}
	else if (p_bank == 15) {
		bool banked_strings{ false };
		bool sram{ false };
		bool copy_bank{ false };

		for (const auto& entry : m_project_opcodes) {
			if (!requires_banked_strings(entry.type))
				continue;

			banked_strings = true;
			sram |= entry.params.bool_or("sram", false);
			copy_bank |= entry.params.bool_or("copy", false);
		}

		if (banked_strings)
			cpu_addr = install_BankedStrings(p_config, p_rom, cpu_addr, sram, copy_bank);

		// one gate for both walks, in sram if one of them asks for it
		const ScriptLibraryEntry* walk{ nullptr };
		for (const auto& entry : m_project_opcodes)
			if ((entry.type == HackLib::AtlasDevWalkTo || entry.type == HackLib::AtlasDevEntityWalkTo)
				&& (!walk || entry.params.bool_or("sram", false)))
				walk = &entry;
		if (walk)
			cpu_addr = install_walk_gate(p_config, p_rom, cpu_addr, walk->params);
	}

	return cpu_addr;
}

// given the extended library, check if any helpers are required
bool fh::HackManager::requires_any(const std::vector<fh::ScriptLibraryEntry>& p_entries,
	const std::set<HackLib>& p_required) const {
	return std::any_of(p_entries.begin(), p_entries.end(),
		[&](const auto& entry) {
			return p_required.contains(entry.type);
		});
}

// other hacks
word fh::HackManager::install_hack_clear_flag_memory(const fe::Config& p_config, std::vector<byte>& p_rom) const {
	const word Hack_ClearPersistentFlags{ cfg_word(p_config, c::ID_HACK_CLEAR_PERSISTENT_FLAGS) };

	klib::Asm6502 code;

	// Helper at $D005.
	code.ldx_imm(c::FlagsByteCount);      // #$1F

	code.label("@loop");
	code.sta_abs_x(RAM::Flags - 1);     // STA $0100,X
	code.dex();
	code.bne("@loop");

	code.jsr(ROM::Game_InitMMCAndBank);
	code.jmp(ROM::Game_Init_JSR_Game_InitScreenAndMusic);
	word result{ static_cast<word>(Hack_ClearPersistentFlags + code.apply_hack_and_clear(p_rom, 15, Hack_ClearPersistentFlags)) };

	// Replace JSR Game_InitMMCAndBank
	code.jmp(Hack_ClearPersistentFlags);
	code.apply_hack_and_clear(p_rom, 15, ROM::Game_Init_JSR_Game_InitMMCAndBank);

	return result;
}

// installs a series of hacks, static and dynamic, which allow the requirement byte in
// sameworld doors to encode a destination stage as well
// door data must be migrated elsewhere by setting requirement = (destination_stage) << 4 + requirement
void fh::HackManager::install_hack_sameworld_to_stage_doors(const fe::Config& p_config, std::vector<byte>& p_rom) {
	// new routine addresses

	// randumizer addresses for reference
	// const word Hack_ClearPendingStageAndLoadWorld{ 0xfda0 };
	// const word Hack_SetPendingStage{ 0xfe00 };
	// const word Hack_HandlePalette{ 0xfe20 };
	// const word Hack_ExtractStageAndRequirement{ 0xfe40 };
	// (we do not add a separate function for palette to music like the
	// randomizer as we already handle the map dynamically in the frontend)

	// new routine addresses to avoid claiming free space
	// default: use the sound effect priority table from index 1
	const word Hack_HandlePalette{ static_cast<word>(p_config.constant_or(c::ID_HACK_HANDLE_PALETTE_ADDR, 0xf389)) };
	// default: use the normally unreachable debug code, lay the functions out contiguously there
	const word Hack_SetPendingStage{ static_cast<word>(p_config.constant_or(c::ID_HACK_SET_PENDING_STAGE_ADDR, 0xdf99)) };
	const word Hack_ExtractStageAndRequirement{ static_cast<word>(p_config.constant_or(c::ID_HACK_DECODE_REQ_ADDR, 0xdfa8)) };
	const word Hack_ClearPendingStageAndLoadWorld{ static_cast<word>(p_config.constant_or(c::ID_HACK_LOAD_WORLD_ADDR, 0xdfb7)) };

	klib::Asm6502 code{};

	// new routine for setting pending stage: Hack_SetPendingStage
	code.lda_imm(0x01);
	code.sta_abs(RAM::Hack_StageChangePending);
	code.lda_abs(RAM::Hack_PendingStage);
	code.sta_abs(RAM::CurrentStage);
	code.jsr(ROM::Game_SetupAndLoadOutsideArea);
	code.rts();
	code.apply_hack_and_clear(p_rom, 15, Hack_SetPendingStage);

	// update the sameworld-door logic to jump into our new routine instead of vanilla
	code.jmp(Hack_SetPendingStage);
	code.apply_hack_and_clear(p_rom, 15, ROM::Player_CheckHandleEnterDoor_enterScreen);

	// new routine for handling hack door palette: Hack_HandlePalette
	code.lda_imm(0x00);
	code.jsr(ROM::Screen_CopySpritePaletteToShadow);
	code.lda_abs(RAM::Hack_StageChangePending);
	code.cmp_imm(0x01);
	code.beq("@stage_pending");
	// hack stage change not pending, use vanilla palette logic
	code.jmp(ROM::Game_LoadCurrentArea_LDX_Stage);
	// hack stage change pending - clear the flag and load screen
	code.label("@stage_pending");
	code.lda_imm(0x00);
	code.sta_abs(RAM::Hack_StageChangePending);
	code.jmp(ROM::Screen_Load);
	code.apply_hack_and_clear(p_rom, 15, Hack_HandlePalette);

	// update the stage palette logic to jump into our palette handler
	code.jmp(Hack_HandlePalette);
	code.nop();
	code.nop();
	code.apply_hack_and_clear(p_rom, 15, ROM::Game_LoadCurrentArea_LoadPalette);

	// extract stage and actual door requirement from hack-door data: Hack_ExtractStageAndRequirement
	code.tay();
	// get stage from the requirement byte (hi nibble)
	code.lsr_a();
	code.lsr_a();
	code.lsr_a();
	code.lsr_a();
	code.sta_abs(RAM::Hack_PendingStage);
	code.tya();
	// get actual requirement (lo nibble)
	code.and_imm(0x0f);
	code.sta_abs(RAM::DoorKeyRequirement);
	code.rts();
	code.apply_hack_and_clear(p_rom, 15, Hack_ExtractStageAndRequirement);

	// instead of storing A in door requirement ram directly, jump to the new routine
	code.jsr(Hack_ExtractStageAndRequirement);
	code.apply_hack_and_clear(p_rom, 15, ROM::Area_SetStateFromDoorDestination_STA_DoorReq);

	// clear pending hack stage change flag and load world
	code.lda_imm(0x00);
	code.sta_abs(RAM::Hack_StageChangePending);
	code.jmp(ROM::Game_SetupAndLoadOutsideArea);
	code.apply_hack_and_clear(p_rom, 15, Hack_ClearPendingStageAndLoadWorld);

	// hook vanilla code into our new routine
	code.jmp(Hack_ClearPendingStageAndLoadWorld);
	code.apply_hack_and_clear(p_rom, 15, ROM::Player_EnterDoorToOutside_JMP_SetupArea);
}

// installs a hack which loads tilesets from two different banks depending on index
void fh::HackManager::install_hack_double_tileset(const fe::Config& p_config, std::vector<byte>& p_rom) {
	const word HackDoubleTilesetAddr{ cfg_word(p_config, c::ID_HACK_DOUBLE_TILESET_ADDR) };
	const byte PrimaryBank{ cfg_byte(p_config, fe::c::ID_TILESET_PRIMARY_BANK) };
	const byte SecondaryBank{ cfg_byte(p_config, fe::c::ID_TILESET_SECONDARY_BANK) };
	const byte tileset_count{ cfg_byte(p_config, fe::c::ID_WORLD_TILESET_COUNT) };
	const word MMC1_UpdateROMBank{ cfg_word(p_config, c::ID_ROM_MMC1_UPDATEROMBANK) };

	klib::Asm6502 code;
	// signature and version number
	code.db(0x4b);
	code.db(0x46);
	code.db(0x00);

	code.lda_zp(RAM::ZP_TilesIndex);
	code.cmp_imm(tileset_count);
	code.bcc("@primary");
	code.sec();
	code.sbc_imm(tileset_count);
	code.sta_zp(RAM::ZP_TilesIndex);
	code.ldx_imm(SecondaryBank);
	code.bne("@selected");

	code.label("@primary");
	code.ldx_imm(PrimaryBank);

	code.label("@selected");
	code.stx_zp(RAM::ZP_e2);
	code.lda_zp(RAM::ZP_TilesIndex);
	code.asl_a();
	code.tay();
	code.rts();

	code.apply_hack_and_clear(p_rom, 15, HackDoubleTilesetAddr);

	// inject hook
	code.jsr(HackDoubleTilesetAddr + 3); // jump past the signature
	code.nop();
	code.apply_hack_and_clear(p_rom, 15, ROM::Area_LoadTiles);

	// make the final gfx loader use the stored bank
	code.ldx_zp(RAM::ZP_e2);
	code.apply_hack_and_clear(p_rom, 15, ROM::Area_LoadTiles_LDX_Bank);
}

void fh::HackManager::install_hack_expanded_intro_outro_chr(const fe::Config& p_config, std::vector<byte>& p_rom) {
	const auto expand_addr{ p_config.constant(fe::c::ID_EXPANDED_INTRO_OUTRO_ADDR) };
	const byte expand_bank{ cfg_byte(p_config, fe::c::ID_EXPANDED_INTRO_OUTRO_BANK) };

	const word intro_chr_addr{ static_cast<word>(expand_addr) };
	const word outro_chr_addr{ static_cast<word>(intro_chr_addr + 0x1000) };
	const word loader_addr{ static_cast<word>(outro_chr_addr + 0x1000) };

	klib::Asm6502 code;

	// new routine next to the chr data - returns ptr to the chr data depending on scenery index
	code.lda_abs(RAM::SplashAnimation_SceneIndex);
	code.beq("@intro");

	code.lda_imm(outro_chr_addr % 256);
	code.sta_zp(RAM::ZP_ScriptAddr);
	code.lda_imm(outro_chr_addr / 256);
	code.sta_zp(RAM::ZP_ScriptAddrU);
	code.rts();

	code.label("@intro");
	code.lda_imm(intro_chr_addr % 256);
	code.sta_zp(RAM::ZP_ScriptAddr);
	code.lda_imm(intro_chr_addr / 256);
	code.sta_zp(RAM::ZP_ScriptAddrU);
	code.rts();

	code.apply_hack_and_clear(p_rom, expand_bank, loader_addr);

	// install hook
	code.jsr(cfg_word(p_config, c::ID_ROM_VANILLA_FAR_CALL));
	code.db(cfg_byte(p_config, fe::c::ID_EXPANDED_INTRO_OUTRO_BANK));
	code.dw(loader_addr - 1);
	code.nop(2);
	code.lda_imm(0x00);
	code.sta_zp(RAM::ZP_e8);
	code.lda_imm(0x10);
	code.sta_zp(RAM::ZP_e9);
	code.ldx_imm(expand_bank);
	code.ldy_imm(0x00);

	code.apply_hack_and_clear(p_rom, 12, cfg_word(p_config, c::ID_ROM_SCENERY_LOAD_BG_TILES));
}

void fh::HackManager::install_hack_expanded_palettes(const fe::Config& p_config, std::vector<byte>& p_rom) {
	const byte expand_bank{ cfg_byte(p_config, fe::c::ID_EXPANDED_PALETTE_BANK) };

	klib::Asm6502 code;

	// simple hack that switches to a custom bank when retrieving palette related data
	code.ldx_imm(expand_bank);
	code.apply_hack_noclear(p_rom, 15, ROM::PaletteAttributeLoad_LDX_Bank);
	code.apply_hack_noclear(p_rom, 15, ROM::PaletteDataLoad_LDX_Bank);
	code.apply_hack_and_clear(p_rom, 15, ROM::PaletteFadeOut_LDX_Bank);

	// the HUD indexes start immediately after the palettes themselves
	code.lda_abs_y(static_cast<word>(0x8000 + 16 * 256));
	code.apply_hack_and_clear(p_rom, 15, ROM::PaletteAttributeLoad_LDA_Index);
}

// this code ensures the flag RAM is stored and restored via SRAM for the translation hack 'en-transl' and derivatives
void fh::HackManager::install_static_hack_flags_to_sram(const fe::Config& p_config, std::vector<byte>& p_rom) const {
	const word HackStaticExtraSave{ 0x90c0 };
	const word HackStaticExtraLoad{ 0x90dd };

	const word SRAM_Save_Hook = 0x9cdf;
	const word SRAM_Load_Hook = 0x9121;
	const word SRAM_Save_Continue = 0x9ce3;

	const word SRAM_FlagsBlock_Start{ 0x6171 };

	klib::Asm6502 code;

	// *** extra save routine ***
	code.ldx_imm(c::FlagsByteCount);
	code.label("@next");
	// save $0101-$011f -> $6171-$618f
	code.lda_abs_x(RAM::Flags - 1);
	code.sta_abs_x(SRAM_FlagsBlock_Start - 1);
	code.dex();
	code.bne("@next");

	code.lda_imm(0x14);
	code.sta_zp(0xe9);
	code.jmp(SRAM_Save_Continue);

	code.apply_hack_and_clear(p_rom, 12, HackStaticExtraSave);

	// *** extra load routine ***
	// If the original loop wasn't finished, continue it.
	code.bne("@continue");

	code.ldx_imm(c::FlagsByteCount);
	// load $6171-$618f -> $0101-$011f
	code.label("@next");
	code.lda_abs_x(SRAM_FlagsBlock_Start - 1);
	code.sta_abs_x(RAM::Flags - 1);
	code.dex();
	code.bne("@next");

	code.rts();
	code.label("@continue");
	code.jmp(0x910d);

	code.apply_hack_and_clear(p_rom, 12, HackStaticExtraLoad);

	// install save hook
	code.jmp(HackStaticExtraSave);
	code.apply_hack_and_clear(p_rom, 12, SRAM_Save_Hook);

	// install load hook
	code.jmp(HackStaticExtraLoad);
	code.apply_hack_and_clear(p_rom, 12, SRAM_Load_Hook);
}

// util
void fh::HackManager::verify_combined_build(const std::string& p_txt) const {
	if (!m_combined_build)
		throw std::runtime_error(
			std::format("{} requires a combined build (iScript assembly and subsequent ROM patching)", p_txt)
		);
}

word fh::HackManager::cfg_word(const fe::Config& p_config, const std::string& p_id) {
	return static_cast<word>(p_config.constant(p_id));
}

byte fh::HackManager::cfg_byte(const fe::Config& p_config, const std::string& p_id) {
	return static_cast<byte>(p_config.constant(p_id));
}

word fh::HackManager::get_next_cpu_addr(word cpu_addr, std::size_t hack_size, std::size_t max_addr) const {
	auto next_addr{ cpu_addr + hack_size };
	if (next_addr > max_addr)
		throw std::runtime_error("Hack overflow");
	return static_cast<word>(next_addr);
}

std::vector<word> fh::HackManager::read_script_opcode_addrs(const std::vector<byte>& p_rom, std::size_t p_opcode_count) const {
	std::vector<word> result;

	word ptrs_hi{ klib::Asm6502::read_word(p_rom, 12, ROM::IScripts_JumpTable_Ref_U) };
	word ptrs_lo{ klib::Asm6502::read_word(p_rom, 12, ROM::IScripts_JumpTable_Ref_L) };

	std::size_t offset_hi{ klib::Asm6502::get_file_offset(12, ptrs_hi) };
	std::size_t offset_lo{ klib::Asm6502::get_file_offset(12, ptrs_lo) };

	for (std::size_t i{ 0 }; i < p_opcode_count; ++i)
		result.push_back(static_cast<word>(p_rom.at(offset_lo + i) | p_rom.at(offset_hi + i) << 8));

	return result;
}

std::size_t fh::HackManager::write_script_opcode_table(std::vector<byte>& p_rom, word table_cpu_addr,
	const std::vector<word>& p_jump_table) const {

	word ref_lo{ table_cpu_addr };
	word ref_hi{ static_cast<word>(table_cpu_addr + p_jump_table.size()) };

	klib::Asm6502::apply_word(p_rom, ref_hi, 12, ROM::IScripts_JumpTable_Ref_U);
	klib::Asm6502::apply_word(p_rom, ref_lo, 12, ROM::IScripts_JumpTable_Ref_L);

	return klib::Asm6502::apply_words_as_split_table(p_rom, p_jump_table, 12, table_cpu_addr);
}

std::vector<word> fh::HackManager::read_screen_event_handler_addrs(const fe::Config& p_config,
	const std::vector<byte>& p_rom) const {
	const word dispatcher_addr{ ROM::GameLoop_RunScreenEventHandlers_LDA_EventTable };

	// TODO: sanity check that the two LDA operands differ by exactly one
	const word table_ref{ klib::Asm6502::read_word(p_rom, 15, static_cast<word>(dispatcher_addr + 5)) };

	std::vector<word> result;

	for (std::size_t i{ 0 }; i < detect_screen_event_handler_count(p_config, p_rom); ++i)
		result.push_back(klib::Asm6502::read_word(p_rom, 15, static_cast<word>(table_ref + 2 * i)));

	return result;
}

std::size_t fh::HackManager::detect_screen_event_handler_count(const fe::Config& p_config,
	const std::vector<byte>& p_rom) const {
	return p_rom.at(p_config.constant(c::ID_COMMAND_BYTE_COUNT_OFFSET)) / 2;
}

void fh::HackManager::install_hack_surom_expansion(const fe::Config& p_config, std::vector<byte>& p_rom) {
	if (p_rom.size() != fe::nc::VANILLA_ROM_SIZE || p_rom[4] != fe::nc::VANILLA_BANK_COUNT)
		throw std::runtime_error("ROM not eligible for expansion");

	const auto bank15_free{ fe::ROM_Manager::parse_bank_15_free_ranges(p_config) };
	if (bank15_free.empty())
		throw std::runtime_error("No free space configured in bank15");
	const auto cpu_range{ fe::ROM_Manager::file_range_to_cpu_range(bank15_free.back()) };
	const word cpu_addr{ static_cast<word>(cpu_range.first) };

	klib::Asm6502 code;
	code.txa();
	code.and_imm(0x10);
	code.sta_abs(0xbfff);
	code.lsr_a();
	code.sta_abs(0xbfff);
	code.lsr_a();
	code.sta_abs(0xbfff);
	code.lsr_a();
	code.sta_abs(0xbfff);
	code.lsr_a();
	code.sta_abs(0xbfff);
	code.txa();
	code.and_imm(0x0f);
	code.sta_abs(0xffff);
	code.lsr_a();
	code.sta_abs(0xffff);
	code.lsr_a();
	code.sta_abs(0xffff);
	code.lsr_a();
	code.sta_abs(0xffff);
	code.lsr_a();
	code.sta_abs(0xffff);
	code.rts();
	const word next_addr{ code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 15, cpu_addr) };
	if (static_cast<std::size_t>(next_addr) > cpu_range.second)
		throw std::runtime_error("Not enough free space in bank 15 to install the bank switch routine");

	// call site 1
	code.jsr(cpu_addr);
	code.nop(17);
	code.apply_hack_and_clear(p_rom, 15, ROM::MMC1_UpdateROMBank_SerialWrite);
	// call site 2
	code.jmp(cpu_addr);
	code.apply_hack_and_clear(p_rom, 15, ROM::MMC1_EnsurePRG_fastPath);

	p_rom.resize(p_rom.size() + fe::nc::VANILLA_BANK_COUNT * fe::nc::PRG_BANK_SIZE, 0xff);
	fe::ROM_Manager::duplicate_static_bank(p_rom);

	// update iNES header
	p_rom.at(4) = fe::nc::EXPANDED_BANK_COUNT;
}

// general hack lookup
const std::vector<fh::GeneralHack>& fh::HackManager::get_project_hacks(void) const {
	return m_project_hacks;
}

bool fh::HackManager::has_project_hack(fh::GeneralHackLib p_type) const {
	return std::any_of(m_project_hacks.begin(), m_project_hacks.end(),
		[p_type](const auto& hack) {
			return hack.get_type() == p_type;
		});
}

// custom opcode lookup
const std::vector<fh::ScriptLibraryEntry>& fh::HackManager::get_installed_script_opcodes(void) const {
	return m_project_opcodes;
}

bool fh::HackManager::has_script_opcode(fh::HackLib p_type) const {
	return std::any_of(m_project_opcodes.begin(), m_project_opcodes.end(),
		[p_type](const auto& entry) {
			return entry.type == p_type;
		});
}

void fh::HackManager::set_shared_address(const std::string& p_addr_id, word p_addr, bool p_throw_if_exists) {
	const auto [it, inserted] { m_shared_addresses.try_emplace(p_addr_id, p_addr) };

	if (!inserted) {
		if (p_throw_if_exists)
			throw std::runtime_error("Shared address already exists: " + p_addr_id);
		it->second = p_addr;
	}
}

word fh::HackManager::get_shared_address(const std::string& p_addr_id) const {
	return m_shared_addresses.at(p_addr_id);
}

std::optional<word> fh::HackManager::get_shared_address_or_null(const std::string& p_addr_id) const {
	const auto it{ m_shared_addresses.find(p_addr_id) };
	if (it == m_shared_addresses.end())
		return std::nullopt;
	return it->second;
}

bool fh::HackManager::has_shared_address(const std::string& p_addr_id) const {
	return m_shared_addresses.contains(p_addr_id);
}

void fh::HackManager::register_address_fixup(const std::string& p_name, std::size_t p_offset) {
	m_address_fixups[p_name].push_back(p_offset);
}

void fh::HackManager::resolve_address_fixups(const std::string& p_name, std::vector<byte>& p_rom, word p_addr) {
	const auto it{ m_address_fixups.find(p_name) };

	if (it == m_address_fixups.end())
		return;

	for (const auto offset : it->second) {
		p_rom.at(offset) = static_cast<byte>(p_addr & 0xff);
		p_rom.at(offset + 1) = static_cast<byte>(p_addr >> 8);
	}

	m_address_fixups.erase(it);
}

void fh::HackManager::verify_address_fixups(void) const {
	if (!m_address_fixups.empty())
		throw std::runtime_error("Unresolved address fixup: " + m_address_fixups.begin()->first);
}

// boolean condition helpers
void fh::HackManager::require_runtime(const std::string& p_name) {
	m_runtime_requirements.insert(p_name);
}

bool fh::HackManager::requires_runtime(const std::string& p_name) const {
	return m_runtime_requirements.contains(p_name);
}
