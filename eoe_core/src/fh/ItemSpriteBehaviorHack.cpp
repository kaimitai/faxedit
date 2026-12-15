#include "HackManager.h"
#include "fh_constants.h"
#include "common/klib/Asm6502.h"

namespace {
	constexpr char CAN_ACQUIRE_ADDR_ID[] = "ItemSpriteBehavior.CanAcquire";
	constexpr char NOT_OWNED_ADDR_ID[] = "ItemSpriteBehavior.NotOwned";
}

word fh::HackManager::install_ItemSpriteBehavior(const fe::Config& p_config, std::vector<byte>& p_rom,
	byte p_bank, word cpu_addr, const fh::GeneralHack& p_hack) {
	if (p_bank == 12)
		return install_ItemSpriteBehavior_Bank12Helpers(p_config, p_rom, cpu_addr, p_hack);

	const bool sram{ p_hack.bool_or("sram", false) };

	return cpu_addr;
}

word fh::HackManager::install_ItemSpriteBehavior_Bank12Helpers(const fe::Config& p_config, std::vector<byte>& p_rom,
	word cpu_addr, const fh::GeneralHack& p_hack) {

	const bool sram{ p_hack.bool_or("sram", false) };
	klib::Asm6502 code;

	// A = item ID
	// Y = 0 if acquisition allowed, 1 if denied
	const word can_acquire_addr{ sram ? sram_hack_addr() : cpu_addr };

	code.label("CanAcquire");
	code.pha();
	code.ora_imm(0x00);
	code.jsr(cfg_word(p_config, c::ID_ROM_SHOP_CHECKITEMOWNERSHIP));
	code.pla();
	code.bcs("@denied");

	// special items bypass inventory capacity checks
	code.ldx_imm(0x07);
	code.label("@special_loop");
	code.cmp_abs_x(cfg_word(p_config, c::ID_ROM_ITEM_SPECIALIDTABLE));
	code.beq("@allowed");
	code.dex();
	code.bpl("@special_loop");

	// check inventory capacity
	code.jsr(cfg_word(p_config, c::ID_ROM_ITEM_DECODECATEGORY));
	code.tax();
	code.lda_abs_x(RAM::InventoryCounts);
	code.cmp_abs_x(cfg_word(p_config, c::ID_ROM_INVENTORY_CAPACITIES));
	code.beq("@denied");

	code.label("@allowed");
	code.ldy_imm(0);
	code.rts();

	code.label("@denied");
	code.ldy_imm(1);
	code.rts();

	if (sram)
		install_sram_hack(p_rom, code);
	else
		cpu_addr = code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 12, cpu_addr);

	set_shared_address(CAN_ACQUIRE_ADDR_ID, can_acquire_addr);

	// A = item ID
	// Y = 0 if not owned, 1 if owned
	const word not_owned_addr{ sram ? sram_hack_addr() : cpu_addr };

	code.label("NotOwned");
	code.jsr(cfg_word(p_config, c::ID_ROM_PLAYER_LACKSITEM));
	code.ldy_imm(0);
	code.bcs("@not_owned");
	code.iny();
	code.label("@not_owned");
	code.rts();

	if (sram)
		install_sram_hack(p_rom, code);
	else
		cpu_addr = code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 12, cpu_addr);

	set_shared_address(NOT_OWNED_ADDR_ID, not_owned_addr);

	return cpu_addr;
}
