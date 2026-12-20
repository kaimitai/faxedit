#include "HackManager.h"
#include "common/klib/Asm6502.h"
#include "fh/fh_constants.h"
#include "fe/fe_constants.h"

word fh::HackManager::install_ManaBurn(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
	const fh::GeneralHack& p_hack) {
	const bool sram{ p_hack.bool_or("sram", false) };
	const auto data{ p_hack.split_twice_bytes("data", 2) };

	const std::size_t SPRITE_COUNT{ p_config.constant(fe::c::ID_SPRITE_COUNT) };

	std::vector<byte> MANA_DAMAGE_TABLE(SPRITE_COUNT, 0);
	for (const auto& vals : data)
		MANA_DAMAGE_TABLE.at(vals.at(0)) = vals.at(1);

	const auto install_addr{ sram ? sram_hack_addr() : cpu_addr };

	klib::Asm6502 code;

	code.lda_abs_y("@table");
	code.beq("@none");

	code.lda_abs(RAM::PlayerMana);
	code.sec();
	code.sbc_abs_y("@table");
	code.bcs("@store");
	code.lda_imm(0x00);

	code.label("@store");
	code.sta_abs(RAM::PlayerMana);

	code.label("@none");
	code.lda_abs_y(ROM::SpriteDamageTable);
	code.rts();

	code.label("@table");
	for (byte b : MANA_DAMAGE_TABLE)
		code.db(b);

	code.label("@updatebars");
	code.lda_abs(RAM::PlayerMana);
	code.jsr(ROM::Player_SetMP);
	code.jmp(ROM::Player_ReduceHP);

	word updatebars_addr{ code.label_addr("@updatebars", install_addr) };
	word next_cpu_addr{ cpu_addr };

	if (sram)
		install_sram_hack(p_rom, code);
	else
		next_cpu_addr = code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 14, install_addr);

	// mp-reduce hook
	code.jsr(install_addr);
	code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 14, ROM::Player_ApplyDamage_LDA_Damage);

	// reduce hp hook - redraw mana too
	code.jmp(updatebars_addr);
	code.apply_hack_and_clear(p_rom, 14, ROM::Player_ApplyDamage_JMP_ReduceHP);

	return next_cpu_addr;
}
