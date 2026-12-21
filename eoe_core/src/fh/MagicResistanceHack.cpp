#include "HackManager.h"
#include "fh_constants.h"
#include "fe/fe_constants.h"
#include "common/klib/Asm6502.h"
#include <format>
#include <stdexcept>
#include <vector>

namespace {

	byte transform_deluge_resistance(byte p_val) {
		switch (p_val) {
		case 0:
			return 0b00;
		case 25:
			return 0b01;
		case 50:
			return 0b10;
		case 100:
			return 0b11;
		default:
			throw std::runtime_error(std::format("Invalid Deluge resistance value: '{}'", p_val));
		}
	}

}

word fh::HackManager::install_MagicResistance(const fe::Config& p_config, std::vector<byte>& p_rom,
	word cpu_addr, const fh::GeneralHack& p_hack) {
	const bool sram{ p_hack.bool_or("sram", false) };
	if (!p_hack.has_param("deluge"))
		throw std::runtime_error("MagicResistance lacks parameter 'deluge'");

	const auto deluge_data{ p_hack.split_twice_bytes("deluge", 2) };

	// init the lookup bitfield with %00 for each sprite (0% resistance)
	std::vector<byte> resistance_table((p_config.constant(fe::c::ID_SPRITE_COUNT) + 3) / 4, 0x00);
	for (const auto& elm : deluge_data) {
		const auto sprite_id{ elm.at(0) };
		const auto res_value{ elm.at(1) };

		const auto index{ sprite_id / 4 };
		const auto shift{ (sprite_id % 4) * 2 };

		resistance_table.at(index) &= ~(0b11 << shift);
		resistance_table.at(index) |= transform_deluge_resistance(res_value) << shift;
	}

	const auto install_addr{ sram ? sram_hack_addr() : cpu_addr };

	klib::Asm6502 code;

	code.cpy_imm(0x00);
	code.beq("@deluge");
	// not Deluge - jump back to vanilla resistance logic
	code.jmp(ROM::Player_HitEnemyWithMagic_NotDeluge);

	code.label("@deluge");
	code.lda_abs_x(RAM::EntitySlotActive);
	code.tay();
	code.and_imm(0b11);
	code.sta_zp(RAM::ZP_Temp01); // index within the packed byte

	code.tya();
	code.lsr_a(2);
	code.tay(); // index into resistance table

	code.lda_abs_y("@deluge_resistance_table");
	code.ldy_zp(RAM::ZP_Temp01);
	code.beq("@decoded");

	code.label("@shift");
	code.lsr_a(2);
	code.dey();
	code.bne("@shift");

	code.label("@decoded");
	code.and_imm(0b11);
	code.beq("@done"); // 0% resistance

	code.cmp_imm(0b01);
	code.beq("@quarter"); // 25% resistance

	code.cmp_imm(0b10);
	code.beq("@half"); // 50% resistance

	// 100% resistance
	code.lda_imm(0x00);
	code.sta_zp(RAM::ZP_Temp00);
	code.jmp(ROM::Player_HitEnemyWithMagic_ReduceEnemyHP);

	code.label("@quarter");
	code.lda_zp(RAM::ZP_Temp00);
	code.lsr_a(2);
	code.sta_zp(RAM::ZP_Temp02);
	code.lda_zp(RAM::ZP_Temp00);
	code.sec();
	code.sbc_zp(RAM::ZP_Temp02);
	code.sta_zp(RAM::ZP_Temp00);
	code.jmp(ROM::Player_HitEnemyWithMagic_ReduceEnemyHP);

	code.label("@half");
	code.lsr_zp(RAM::ZP_Temp00);

	code.label("@done");
	code.jmp(ROM::Player_HitEnemyWithMagic_ReduceEnemyHP);

	code.label("@deluge_resistance_table");
	for (byte b : resistance_table)
		code.db(b);

	// Deluge, Thunder and Fire push the sprite back. sprites with push 0 get the
	// hit behavior of Death and Tilte, which don't
	const bool push{ p_hack.has_param("push") };
	if (push) {
		code.label("@push");
		code.lda_abs_x(RAM::EntitySlotActive);
		for (const auto& elm : p_hack.split_twice_bytes("push", 2)) {
			if (elm.at(1) > 1)
				throw std::runtime_error(std::format("Invalid push value: '{}'", elm.at(1)));
			if (elm.at(1) == 0) {
				code.cmp_imm(elm.at(0));
				code.beq("@no_push");
			}
		}
		code.lda_abs_y(ROM::CAST_MAGIC_HIT_BEHAVIORS);
		code.rts();

		code.label("@no_push");
		code.lda_imm(0xff);
		code.rts();
	}
	const word push_addr{ push ? code.label_addr("@push", install_addr) : word{ 0 } };

	word next_cpu_addr{ cpu_addr };

	if (sram)
		install_sram_hack(p_rom, code);
	else
		next_cpu_addr = code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 14, install_addr);

	// install hook
	code.jmp(install_addr);
	code.nop();
	code.apply_hack_and_clear(p_rom, 14, ROM::Player_HitEnemyWithMagic_CheckMagicType);

	if (push) {
		code.jsr(push_addr);
		code.apply_hack_and_clear(p_rom, 14, ROM::Sprite_CheckHitByCastMagic_LoadHitBehavior);
	}

	return next_cpu_addr;
}
