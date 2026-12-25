#include "HackManager.h"
#include "fh_constants.h"
#include "common/klib/Asm6502.h"
#include "fe/Config.h"
#include "fe/fe_constants.h"

using byte = unsigned char;

namespace {
	constexpr char SPRITE_TYPE_LOOKUP_FIXUP[]{ "sprite-type-lookup" };

	constexpr byte ZP_SCRATCH_01{ fh::RAM::ZP_e4 };
	constexpr byte ZP_SCRATCH_02{ fh::RAM::ZP_e5 };
}

// Input: A = first sprite type to search for
//        X = second sprite type to search for
// Output: Y = matching entity slot, or $ff if absent
// Clobbers: A, X, flags and two zp scratch variables
// Requires: PRG bank 14 mapped
word fh::HackManager::apply_SpriteTypeHelper(const fe::Config& p_config, std::vector<byte>& p_rom,
	word cpu_addr, bool p_sram) {
	const word install_addr{ p_sram ? sram_hack_addr() : cpu_addr };

	klib::Asm6502 code;

	code.label("@lookup");
	code.sta_zp(ZP_SCRATCH_01);
	code.stx_zp(ZP_SCRATCH_02);
	code.ldy_imm(0x07);

	code.label("@slot");
	code.lda_abs_y(fh::RAM::EntitySlotActive);
	code.cmp_imm(static_cast<byte>(p_config.constant(fe::c::ID_SPRITE_COUNT)));
	code.bcs("@next_slot");

	code.tax();
	code.lda_abs_x(fh::ROM::SpriteTypeTable);
	code.cmp_zp(ZP_SCRATCH_01);
	code.beq("@done");
	code.cmp_zp(ZP_SCRATCH_02);
	code.beq("@done");

	code.label("@next_slot");
	code.dey();
	code.bpl("@slot");

	code.label("@done");
	code.rts();

	const word lookup_addr{ code.label_addr("@lookup", install_addr) };
	resolve_address_fixups(SPRITE_TYPE_LOOKUP_FIXUP, p_rom, static_cast<word>(lookup_addr - 1));

	if (p_sram) {
		install_sram_hack(p_rom, code);
		return cpu_addr;
	}

	return code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 14, install_addr);
}

word fh::HackManager::apply_IfAnyEnemy(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) {
	verify_combined_build("IfAnyEnemy");

	klib::Asm6502 code;

	code.lda_imm(fe::c::SPRITE_TYPE_ENEMY);
	code.tax();

	code.jsr(cfg_word(p_config, c::ID_ROM_VANILLA_FAR_CALL));
	code.db(14);
	code.label("@lookup_addr");
	code.dw(0xffff);

	code.tya();
	code.bpl("@present");

	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));

	code.label("@present");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	register_address_fixup(SPRITE_TYPE_LOOKUP_FIXUP,
		klib::Asm6502::get_file_offset(12, code.label_addr("@lookup_addr", cpu_addr)));

	return code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 12, cpu_addr);
}


word fh::HackManager::apply_IfAnyBoss(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) {
	verify_combined_build("IfAnyBoss");

	klib::Asm6502 code;

	code.lda_imm(fe::c::SPRITE_TYPE_BOSS);
	code.tax();

	code.jsr(cfg_word(p_config, c::ID_ROM_VANILLA_FAR_CALL));
	code.db(14);
	code.label("@lookup_addr");
	code.dw(0xffff);

	code.tya();
	code.bpl("@present");

	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));

	code.label("@present");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	register_address_fixup(SPRITE_TYPE_LOOKUP_FIXUP,
		klib::Asm6502::get_file_offset(12, code.label_addr("@lookup_addr", cpu_addr)));

	return code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 12, cpu_addr);
}

word fh::HackManager::apply_IfAnyEnemyOrBoss(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) {
	verify_combined_build("IfAnyEnemyOrBoss");

	klib::Asm6502 code;

	code.lda_imm(fe::c::SPRITE_TYPE_ENEMY);
	code.ldx_imm(fe::c::SPRITE_TYPE_BOSS);

	code.jsr(cfg_word(p_config, c::ID_ROM_VANILLA_FAR_CALL));
	code.db(14);
	code.label("@lookup_addr");
	code.dw(0xffff);

	code.tya();
	code.bpl("@present");

	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));

	code.label("@present");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	register_address_fixup(SPRITE_TYPE_LOOKUP_FIXUP,
		klib::Asm6502::get_file_offset(12, code.label_addr("@lookup_addr", cpu_addr)));

	return code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 12, cpu_addr);
}

word fh::HackManager::apply_IfAnySpriteOfType(const fe::Config& p_config,
	std::vector<byte>& p_rom, word cpu_addr) {
	verify_combined_build("IfAnySpriteOfType");

	klib::Asm6502 code;

	code.jsr(cfg_word(p_config, c::ID_ROM_ISCRIPTS_LOADBYTE));
	code.tax();

	code.jsr(cfg_word(p_config, c::ID_ROM_VANILLA_FAR_CALL));
	code.db(14);
	code.label("@lookup_addr");
	code.dw(0xffff);

	code.tya();
	code.bpl("@present");

	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE));

	code.label("@present");
	code.jmp(cfg_word(p_config, c::ID_ROM_ISCRIPTS_JUMPTONEXTADDR));

	register_address_fixup(SPRITE_TYPE_LOOKUP_FIXUP,
		klib::Asm6502::get_file_offset(12, code.label_addr("@lookup_addr", cpu_addr)));

	return code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 12, cpu_addr);
}
