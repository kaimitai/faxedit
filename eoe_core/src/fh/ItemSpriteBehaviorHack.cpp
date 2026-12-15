#include "HackManager.h"
#include "fh_constants.h"
#include "common/klib/Asm6502.h"
#include <vector>

namespace {
	constexpr char CAN_ACQUIRE_ADDR_ID[] = "ItemSpriteBehavior.CanAcquire";
	constexpr char NOT_OWNED_ADDR_ID[] = "ItemSpriteBehavior.NotOwned";

	enum class InitPredicate : byte {
		Always,
		CanAcquire,
		NotOwned,
		FlagClear,
		Random
	};

	enum class InitFailure : byte {
		RemoveSelf,
		RemoveAllSprites
	};

	enum class ContinuousPredicate : byte {
		Always,
		NoEnemies,
		NoBosses,
		NoEnemiesOrBosses
	};

	struct SpriteBehavior {
		byte sprite_id;
		InitPredicate init_predicate;
		byte init_parameter;
		InitFailure init_failure;
		ContinuousPredicate continuous_predicate;
	};

	void append_lookup(klib::Asm6502& code, const std::vector<SpriteBehavior>& behaviors) {

		code.label("SpriteTable");
		for (const auto& behavior : behaviors)
			code.db(behavior.sprite_id);
		code.db(0xff);

		code.label("InitPredicateTable");
		for (const auto& behavior : behaviors)
			code.db(static_cast<byte>(behavior.init_predicate));

		code.label("InitParameterTable");
		for (const auto& behavior : behaviors)
			code.db(behavior.init_parameter);

		code.label("InitFailureTable");
		for (const auto& behavior : behaviors)
			code.db(static_cast<byte>(behavior.init_failure));

		code.label("ContinuousPredicateTable");
		for (const auto& behavior : behaviors)
			code.db(static_cast<byte>(behavior.continuous_predicate));

		//  input: A = sprite ID
		// output: X = index into the parallel tables
		// output: A = $FF if not found
		code.label("LookupSprite");
		code.ldx_imm(0);
		code.label("@lookup");
		code.cmp_abs_x("SpriteTable");
		code.beq("@found");
		code.inx();
		code.ldy_abs_x("SpriteTable");
		code.bmi("@not_found");
		code.jmp("@lookup");

		code.label("@not_found");
		code.lda_imm(0xff);
		code.label("@found");
		code.rts();
	}

	void append_init_check(const fe::Config& p_config, klib::Asm6502& code,
		word can_acquire_addr, word not_owned_addr) {

		code.label("InitCheck");
		code.jsr(fh::ROM::Sprite_IsBehaviorPendingReady);
		code.bne("ContinuousCheck");

		// look up the initialization predicate
		code.lda_abs_x(fh::RAM::EntitySlotActive);
		code.jsr("LookupSprite");
		code.lda_abs_x("InitPredicateTable");

		// restore the current sprite slot
		code.ldx_abs(fh::RAM::CurrentEntitySlot);

		code.cmp_imm(static_cast<byte>(InitPredicate::NotOwned));
		code.beq("@not_owned");
		code.cmp_imm(static_cast<byte>(InitPredicate::FlagClear));
		code.beq("@flag_clear");
		code.cmp_imm(static_cast<byte>(InitPredicate::Random));
		code.beq("@random");
		code.cmp_imm(static_cast<byte>(InitPredicate::CanAcquire));
		code.beq("@can_acquire");

		// default: always initialize
		code.jmp("@success");

		// check if flag is clear
		code.label("@flag_clear");
		code.jsr("LookupInitParameter");

		code.tax();
		code.lsr_a(3);
		code.tay();

		code.txa();
		code.and_imm(0x07);
		code.tax();

		code.lda_abs_y(fh::RAM::Flags);
		code.and_abs_x("BitmaskTable");
		code.beq("@success");
		code.jmp("InitFailure");

		// vanilla visit-based condition
		code.label("@random");
		code.jsr(fh::ROM::Screen_Is3Of4Visits);
		code.bcc("@success");
		code.jmp("InitFailure");

		// check whether the configured item can be acquired
		code.label("@can_acquire");
		code.jsr("LookupInitParameter");
		code.jsr(fh::HackManager::cfg_word(p_config, fh::c::ID_ROM_VANILLA_FAR_CALL));
		code.db(12);
		code.dw(can_acquire_addr - 1);
		code.cpy_imm(0);
		code.beq("@success");
		code.jmp("InitFailure");

		// check whether the configured item is not owned
		code.label("@not_owned");
		code.jsr("LookupInitParameter");
		code.jsr(fh::HackManager::cfg_word(p_config, fh::c::ID_ROM_VANILLA_FAR_CALL));
		code.db(12);
		code.dw(not_owned_addr - 1);
		code.cpy_imm(0);
		code.beq("@success");
		code.jmp("InitFailure");

		// initialization succeeded
		code.label("@success");
		code.ldx_abs(fh::RAM::CurrentEntitySlot);
		code.jsr(fh::ROM::Sprites_MaybeResetPhaseAndEnable);
		code.jmp("ContinuousCheck");

		// helper which retrieves the init parameter
		code.label("LookupInitParameter");
		code.lda_abs_x(fh::RAM::EntitySlotActive);
		code.jsr("LookupSprite");
		code.lda_abs_x("InitParameterTable");
		code.rts();

		code.label("BitmaskTable");
		code.db(0x01); code.db(0x02); code.db(0x04); code.db(0x08);
		code.db(0x10); code.db(0x20); code.db(0x40); code.db(0x80);
	}

	void append_init_failure(klib::Asm6502& code) {
		code.label("InitFailure");
		code.ldx_abs(fh::RAM::CurrentEntitySlot);

		// look up the configured failure action
		code.lda_abs_x(fh::RAM::EntitySlotActive);
		code.jsr("LookupSprite");
		code.lda_abs_x("InitFailureTable");

		// restore the current sprite slot
		code.ldx_abs(fh::RAM::CurrentEntitySlot);

		code.cmp_imm(static_cast<byte>(InitFailure::RemoveAllSprites));
		code.beq("@remove_all");
		code.jmp(fh::ROM::Sprite_Remove);

		// clear all eight sprite slots
		code.label("@remove_all");
		code.jmp(fh::ROM::Sprites_RemoveAll);
	}

	// carry set if any boss is present
	// restores X to the current sprite slot
	void append_has_any_boss(klib::Asm6502& code) {
		code.label("HasAnyBoss");
		code.ldy_imm(7);

		code.label("@boss_loop");
		code.lda_abs_y(fh::RAM::EntitySlotActive);
		code.cmp_imm(0xff);
		code.beq("@next_boss");

		code.tax();
		code.lda_abs_x(fh::ROM::SpriteTypeTable);
		code.cmp_imm(7); // boss category
		code.beq("@boss_found");

		code.label("@next_boss");
		code.dey();
		code.bpl("@boss_loop");

		code.ldx_abs(fh::RAM::CurrentEntitySlot);
		code.clc();
		code.rts();

		code.label("@boss_found");
		code.ldx_abs(fh::RAM::CurrentEntitySlot);
		code.sec();
		code.rts();
	}

	void append_continuous_check(klib::Asm6502& code) {
		code.label("ContinuousCheck");

		// look up the sprite's continuous predicate
		code.lda_abs_x(fh::RAM::EntitySlotActive);
		code.jsr("LookupSprite");
		code.lda_abs_x("ContinuousPredicateTable");

		// restore the current sprite slot
		code.ldx_abs(fh::RAM::CurrentEntitySlot);

		code.cmp_imm(static_cast<byte>(ContinuousPredicate::NoEnemies));
		code.beq("@no_enemies");
		code.cmp_imm(static_cast<byte>(ContinuousPredicate::NoBosses));
		code.beq("@no_bosses");
		code.cmp_imm(static_cast<byte>(ContinuousPredicate::NoEnemiesOrBosses));
		code.beq("@no_enemies_or_bosses");

		// default: always visible
		code.jmp(fh::ROM::Sprite_SetVisible);

		code.label("@no_enemies");
		code.jsr(fh::ROM::Sprites_HasAnyEnemyOnScreen);
		code.bcs("@hide");
		code.jmp(fh::ROM::Sprite_SetVisible);

		code.label("@no_enemies_or_bosses");
		code.jsr(fh::ROM::Sprites_HasAnyEnemyOnScreen);
		code.bcs("@hide");

		// fall through to the boss check
		code.label("@no_bosses");
		code.jsr("HasAnyBoss");
		code.bcs("@hide");
		code.jmp(fh::ROM::Sprite_SetVisible);

		code.label("@hide");
		code.jmp(fh::ROM::Sprite_HideSprite);
	}

	void append_behavior_block(const fe::Config& p_config, klib::Asm6502& code,
		const std::vector<SpriteBehavior>& behaviors, word can_acquire_addr, word not_owned_addr) {
		code.label("NewSpriteBehavior");
		append_init_check(p_config, code, can_acquire_addr, not_owned_addr);
		append_continuous_check(code);
		append_init_failure(code);
		append_has_any_boss(code);
		append_lookup(code, behaviors);
	}

}

word fh::HackManager::install_ItemSpriteBehavior(const fe::Config& p_config, std::vector<byte>& p_rom,
	byte p_bank, word cpu_addr, const fh::GeneralHack& p_hack) {
	if (p_bank == 12)
		return install_ItemSpriteBehavior_Bank12Helpers(p_config, p_rom, cpu_addr, p_hack);

	const bool sram{ p_hack.bool_or("sram", false) };
	const byte behavior_id{ p_hack.byte_or("behavior_id", 5) };
	const bool assign_scripts{ p_hack.bool_or("assign_scripts", true) };

	// TODO: initialize from hack params and throw if this is empty
	std::vector<SpriteBehavior> behaviors;

	const word install_addr{ sram ? sram_hack_addr() : cpu_addr };
	klib::Asm6502 code;

	append_behavior_block(p_config, code, behaviors,
		get_shared_address(CAN_ACQUIRE_ADDR_ID), get_shared_address(NOT_OWNED_ADDR_ID));

	klib::Asm6502::apply_word(p_rom, code.label_addr("newbehavior", install_addr),
		14, ROM::SpriteBehaviorPtrTable + 2 * behavior_id);

	if (assign_scripts) {
		code.label("bScript");
		code.db(0x00); // opcode: use behavior
		code.db(behavior_id); // behavior index
		code.db(0x00); // unused behavior param
		code.db(0xff); // opcode: end

		const word bscript_addr{ code.label_addr("bScript", install_addr) };

		for (const auto& behavior : behaviors)
			klib::Asm6502::apply_word(p_rom, bscript_addr,
				14, ROM::BscriptPtrTable + 2 * behavior.sprite_id);
	}

	if (sram)
		install_sram_hack(p_rom, code);
	else
		cpu_addr = code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 14, cpu_addr);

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
