#include "AtlasDevGhostTrail.h"
#include "AtlasDevFrameScheduler.h"
#include "HackManager.h"
#include "fe/Config.h"
#include "fh_constants.h"
#include "common/klib/Asm6502.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <format>
#include <stdexcept>
#include <string>
#include <vector>

// townsfolk panic: a modifier on AtlasDevGhostTrail. on every frame the
// trail runs, each townsperson on screen walks at a faster pace and gets a
// mark over the head. townsfolk are the entities the game's own type table
// calls npcs; the installer reads that range from the rom. the pace is
// written every frame, since the walk scripts set their own; when the panic
// stops, townsfolk keep it until the screen loads them again. up to four
// marks go in OAM entries 52 to 55, only while the slot cursor shows them
// unused, and never over a townsperson the engine is not drawing that frame.
//
// the trail's hook jumps here, so this costs nothing on frames the trail
// does not run, and a frame with no townsfolk costs one pass over the
// eight entity slots.
namespace {
	namespace RAM = fh::RAM;

	const std::string NAME{ "AtlasDevTownsfolkPanic" };
	constexpr byte BANK15{ 15 }, BANK14{ 14 };
	constexpr int MAX_FLAG{ 247 };
	constexpr word OAM_MARKS{ 0x07d0 };      // OAM entries 52 to 55
	constexpr byte MARK_PAIR{ 20 };          // the first sprite pair to reach entry 52
	constexpr byte MARKS_END{ 16 };          // four entries of four bytes
	constexpr byte NOT_DRAWN{ 0xff };        // the ops mode of a slot the engine draws nothing for
	// the mark sits 10 pixels above the head; an entity's top row is its Y plus 32
	constexpr byte MARK_Y{ 32 - 10 };
	constexpr byte MARK_X{ 4 };              // over the middle of a 16 pixel body
	constexpr byte TYPE_NPC{ 0x02 };
	constexpr std::size_t TYPE_COUNT{ 101 };
	// Sprites_HasBoss reads the type table: ldx #7 / ldy $02cc,x / lda table,y / cmp #7 / bne
	constexpr std::array<byte, 5> HAS_BOSS_HEAD{ 0xa2, 0x07, 0xbc, 0xcc, 0x02 };

	[[noreturn]] void fail(const std::string& p_why) { throw std::runtime_error(NAME + ": " + p_why); }

	struct Shape {
		int flag;
		word speed;
		byte tile, palette, bounce, first, last;
	};

	// the npc ids, which must be one run
	std::pair<byte, byte> npc_range(const std::vector<byte>& p_rom) {
		const auto boss{ klib::Asm6502::get_file_offset(BANK15, fh::ROM::Sprites_HasBoss) };
		if (boss + 11 > p_rom.size())
			fail("the vanilla site at Sprites_HasBoss is not intact");
		for (std::size_t i{ 0 }; i < HAS_BOSS_HEAD.size(); ++i)
			if (p_rom[boss + i] != HAS_BOSS_HEAD[i])
				fail(std::format("the vanilla site at ${:04x} is not intact", fh::ROM::Sprites_HasBoss));
		if (p_rom[boss + 5] != 0xb9 || p_rom[boss + 8] != 0xc9 || p_rom[boss + 9] != 0x07 || p_rom[boss + 10] != 0xd0)
			fail(std::format("the vanilla site at ${:04x} is not intact", fh::ROM::Sprites_HasBoss));
		const word table{ static_cast<word>(p_rom[boss + 6] | (p_rom[boss + 7] << 8)) };
		if (table < 0x8000 || table + TYPE_COUNT > 0xc000)
			fail("the entity type table is not in bank 14");
		const auto at{ klib::Asm6502::get_file_offset(BANK14, table) };
		int first{ -1 }, last{ -1 };
		for (std::size_t id{ 0 }; id < TYPE_COUNT; ++id) {
			if (p_rom[at + id] != TYPE_NPC)
				continue;
			if (first < 0)
				first = static_cast<int>(id);
			else if (last != static_cast<int>(id) - 1)
				fail("the npc ids in the entity type table are not one run");
			last = static_cast<int>(id);
		}
		if (first < 0)
			fail("the entity type table has no npcs");
		return { static_cast<byte>(first), static_cast<byte>(last) };
	}

	void emit_panic(klib::Asm6502& c, const Shape& p_shape) {
		if (p_shape.flag >= 0) {
			c.lda_abs(static_cast<word>(RAM::Flags + (p_shape.flag >> 3)));
			c.and_imm(static_cast<byte>(1 << (p_shape.flag & 7)));
			c.bne("@on");
			c.rts();
			c.label("@on");
		}
		// y walks the mark entries; past the end means no marks this frame
		c.ldy_imm(0);
		c.lda_zp(RAM::ZP_Sprites_SpriteSlot);
		c.and_imm(0x1f);
		c.cmp_imm(MARK_PAIR);
		c.bcc("@room");
		c.ldy_imm(MARKS_END);
		c.label("@room");
		c.ldx_imm(7);
		c.label("@loop");
		c.lda_abs_x(RAM::EntitySlotActive);
		c.cmp_imm(p_shape.first);
		c.bcc("@next");
		c.cmp_imm(static_cast<byte>(p_shape.last + 1));
		c.bcs("@next");
		if (p_shape.speed != 0) {
			c.lda_imm(static_cast<byte>(p_shape.speed & 0xff));
			c.sta_abs_x(RAM::EntitySpeedFraction);
			c.lda_imm(static_cast<byte>(p_shape.speed >> 8));
			c.sta_abs_x(RAM::EntitySpeedWhole);
		}
		c.cpy_imm(MARKS_END);
		c.bcs("@next");
		c.lda_abs_x(RAM::EntityOpsMode);
		c.cmp_imm(NOT_DRAWN);
		c.beq("@next");
		if (p_shape.bounce != 0) {
			// up by bounce pixels for 8 frames out of 16
			c.lda_abs(fh::afs::RAM_CNT_LO);
			c.and_imm(0x08);
			c.bne("@high");
		}
		c.lda_zp_x(RAM::ZP_EntityY);
		c.clc();
		c.adc_imm(MARK_Y);
		if (p_shape.bounce != 0) {
			c.jmp("@put");
			c.label("@high");
			c.lda_zp_x(RAM::ZP_EntityY);
			c.clc();
			c.adc_imm(static_cast<byte>(MARK_Y - p_shape.bounce));
			c.label("@put");
		}
		c.sta_abs_y(OAM_MARKS);
		c.lda_imm(p_shape.tile);
		c.sta_abs_y(static_cast<word>(OAM_MARKS + 1));
		c.lda_imm(p_shape.palette);
		c.sta_abs_y(static_cast<word>(OAM_MARKS + 2));
		c.lda_zp_x(RAM::ZP_EntityX);
		c.clc();
		c.adc_imm(MARK_X);
		c.sta_abs_y(static_cast<word>(OAM_MARKS + 3));
		c.iny(); c.iny(); c.iny(); c.iny();
		c.label("@next");
		c.dex();
		c.bpl("@loop");
		c.rts();
	}
}

word fh::HackManager::install_AtlasDevTownsfolkPanic(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
	const fh::GeneralHack& p_hack) {
	// every parameter is judged in every mode, vanilla included
	std::string mode{ p_hack.string_or("mode", "") };
	std::transform(mode.begin(), mode.end(), mode.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	if (p_hack.has_param("mode") && mode != "vanilla")
		fail("mode must be vanilla");
	Shape shape{ -1, 0x0180, 0x75, 3, 2, 0, 0 };
	if (p_hack.has_param("flag")) {
		shape.flag = static_cast<int>(p_hack.word_or("flag", 0));
		if (shape.flag > MAX_FLAG)
			fail(std::format("flag must be 0 to {}", MAX_FLAG));
	}
	shape.speed = p_hack.word_or("speed", shape.speed);
	if (shape.speed > 0x07ff)
		fail("speed must be 0 to $7FF");
	const word tile{ p_hack.word_or("tile", shape.tile) };
	if (tile > 0xff)
		fail("tile must be 0 to $FF");
	shape.tile = static_cast<byte>(tile);
	const word palette{ p_hack.word_or("palette", shape.palette) };
	if (palette > 3)
		fail("palette must be 0 to 3");
	shape.palette = static_cast<byte>(palette);
	const word bounce{ p_hack.word_or("bounce", shape.bounce) };
	if (bounce > 4)
		fail("bounce must be 0 to 4");
	shape.bounce = static_cast<byte>(bounce);
	if (mode == "vanilla")
		return cpu_addr;

	// every check before the first write, so a refusal leaves the rom alone
	const word hook{ fh::agt::find_free_hook(p_rom) };
	if (hook == 0)
		fail("requires AtlasDevGhostTrail earlier in the list, with no other modifier on it");
	const auto range{ npc_range(p_rom) };
	shape.first = range.first;
	shape.last = range.second;

	klib::Asm6502 code;
	emit_panic(code, shape);
	const auto place{ place_hack(p_config, p_rom, p_hack, NAME, cpu_addr, code.size(), 0) };
	const word next{ install_placed(p_rom, code, place, cpu_addr, NAME) };
	const auto at{ klib::Asm6502::get_file_offset(BANK15, hook) };
	p_rom[at] = place.addr & 0xff;
	p_rom[at + 1] = place.addr >> 8;
	return next;
}
