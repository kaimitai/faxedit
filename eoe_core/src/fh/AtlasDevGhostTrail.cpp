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
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

// ghost trail: an afterimage of the hero that lags behind him when he
// moves and settles back under him when he stops. it runs as a PRE role
// on AtlasDevFrameScheduler, right before the OAM DMA: it eases a lagged
// copy of the hero's X toward the real one, then copies the hero's eight
// sprites into OAM entries 56 to 63, shifted back by the lag and drawn in
// another sprite palette. the engine parks every OAM entry each frame, so
// a frame the trail skips simply shows no ghost.
//
// the hero is always the first sprite drawn, so his eight sprites are OAM
// entries 1 to 4 and 33 to 36; only palette 0 entries are copied, so a
// frame where the hero blinks copies nothing. entries 56 to 63 are the
// last the engine hands out, and the trail only draws while the slot
// cursor shows them unused. the ghost shares the hero's rows, so those
// rows carry four sprites instead of two.
//
// the trail sits on all three PRE vectors and acts only on its own kind,
// so AtlasDevArmRole 1 switches it from any slot. with a flag it also
// draws only while that flag is set. a four byte hook in front of the
// entry lets AtlasDevTownsfolkPanic run on the frames the trail runs.
namespace {
	namespace ROM = fh::ROM;
	namespace RAM = fh::RAM;

	const std::string NAME{ "AtlasDevGhostTrail" };
	constexpr byte BANK15{ 15 };
	constexpr int MAX_FLAG{ 247 };
	constexpr word LAG_X{ 0x04f7 };          // the lagged copy of the hero's X
	constexpr word OAM_HERO_A{ 0x0704 };     // OAM entries 1 to 4
	constexpr word OAM_HERO_B{ 0x0784 };     // OAM entries 33 to 36
	constexpr word OAM_GHOST_A{ 0x07e0 };    // OAM entries 56 to 59
	constexpr word OAM_GHOST_B{ 0x07f0 };    // OAM entries 60 to 63
	// the engine hands out sprites in pairs, n and n + 32; pair 24 is the
	// first that reaches entry 56
	constexpr byte GHOST_PAIR{ 24 };
	// the trail snaps to the hero instead of easing when he is this far
	// away: the first frame, or a screen change
	constexpr byte SNAP{ 0x40 };

	// Sprites_Reset parks every entry and flips the two halves each frame
	constexpr word Sprites_Reset{ 0xcb53 };
	constexpr std::array<byte, 66> RESET_ORIG{
		0xa0, 0x00, 0x84, 0x33, 0x84, 0x34, 0x84, 0x35, 0x84, 0x38, 0x84, 0x37, 0x84, 0x39, 0x84, 0x25,
		0xa5, 0x5a, 0x30, 0x1b, 0xe6, 0x25, 0xa8, 0xb9, 0x96, 0xcb, 0x8d, 0x00, 0x07, 0xa9, 0x7f, 0x8d,
		0x01, 0x07, 0xa9, 0x23, 0x8d, 0x02, 0x07, 0xb9, 0x98, 0xcb, 0x8d, 0x03, 0x07, 0xa0, 0x04, 0xa9,
		0xf0, 0x99, 0x00, 0x07, 0xc8, 0xc8, 0xc8, 0xc8, 0xd0, 0xf7, 0xa5, 0x1c, 0x29, 0x80, 0x49, 0x80,
		0x85, 0x1c };
	// one sprite in the low half, the next in the high half, pair by pair
	constexpr std::array<byte, 20> NEXT_SLOT_ORIG{
		0xa5, 0x25, 0x49, 0x20, 0x85, 0x25, 0x29, 0x20, 0xd0, 0x0a, 0xe6, 0x25, 0xa5, 0x25, 0xc9, 0x20,
		0x90, 0x02, 0xe6, 0x39 };

	[[noreturn]] void fail(const std::string& p_why) { throw std::runtime_error(NAME + ": " + p_why); }

	template <std::size_t N>
	void require_site(const std::vector<byte>& p_rom, word p_addr, const std::array<byte, N>& p_orig) {
		const auto off{ klib::Asm6502::get_file_offset(BANK15, p_addr) };
		for (std::size_t i{ 0 }; i < N; ++i)
			if (off + i >= p_rom.size() || p_rom[off + i] != p_orig[i])
				fail(std::format("the vanilla site at ${:04x} is not intact", p_addr));
	}

	void require_free(const std::vector<byte>& p_rom, word p_addr, std::size_t p_size) {
		const auto off{ klib::Asm6502::get_file_offset(BANK15, p_addr) };
		for (std::size_t i{ 0 }; i < p_size; ++i)
			if (off + i >= p_rom.size() || p_rom[off + i] != 0xff)
				fail(std::format("bank 15 space at ${:04x} is not free", p_addr + i));
	}

	word operand(const std::vector<byte>& p_rom, std::size_t p_off) {
		return static_cast<word>(p_rom[p_off] | (p_rom[p_off + 1] << 8));
	}

	struct Shape {
		int flag;
		byte palette, lag, spread;
	};

	// the body, from its entry. p_tail is the hook every running frame ends on
	void emit_trail(klib::Asm6502& c, const Shape& p_shape, word p_tail) {
		c.cmp_imm(fh::agt::KIND);
		c.beq("@run");
		c.label("@off");
		c.rts();
		c.label("@run");
		if (p_shape.flag >= 0) {
			c.lda_abs(static_cast<word>(RAM::Flags + (p_shape.flag >> 3)));
			c.and_imm(static_cast<byte>(1 << (p_shape.flag & 7)));
			c.beq("@off");
		}
		// ease the lagged X toward the hero by the distance over 2^lag,
		// rounded away from zero so it always arrives
		c.lda_zp(RAM::ZP_PlayerX);
		c.sec();
		c.sbc_abs(LAG_X);
		c.clc();
		c.adc_imm(SNAP);
		c.bpl("@near");
		c.lda_zp(RAM::ZP_PlayerX);
		c.sta_abs(LAG_X);
		c.jmp(p_tail);
		c.label("@near");
		c.sec();
		c.sbc_imm(SNAP);
		c.bmi("@behind");
		c.clc();
		c.adc_imm(static_cast<byte>((1 << p_shape.lag) - 1));
		c.lsr_a(p_shape.lag);
		c.bpl("@ease");
		c.label("@behind");
		// arithmetic shift of a negative distance
		c.eor_imm(0x80);
		c.lsr_a(p_shape.lag);
		c.sec();
		c.sbc_imm(static_cast<byte>(0x80 >> p_shape.lag));
		c.label("@ease");
		c.clc();
		c.adc_abs(LAG_X);
		c.sta_abs(LAG_X);
		// leave the entries alone when the engine has handed them out
		c.lda_zp(RAM::ZP_Sprites_SpriteSlot);
		c.and_imm(0x1f);
		c.cmp_imm(GHOST_PAIR);
		c.bcs("@tail");
		// the trail: what is left of the distance, spread out
		c.lda_zp(RAM::ZP_PlayerX);
		c.sec();
		c.sbc_abs(LAG_X);
		const byte most{ static_cast<byte>(0x7f >> p_shape.spread) };
		if (most < 0x3f) {
			c.bpl("@ahead");
			c.cmp_imm(static_cast<byte>(0x100 - most));
			c.bcs("@spread");
			c.lda_imm(static_cast<byte>(0x100 - most));
			c.bne("@spread");
			c.label("@ahead");
			c.cmp_imm(static_cast<byte>(most + 1));
			c.bcc("@spread");
			c.lda_imm(most);
			c.label("@spread");
		}
		for (byte i{ 0 }; i < p_shape.spread; ++i)
			c.asl_a();
		c.beq("@tail");              // standing still, the ghost is under the hero
		// the distance sits on the stack, at $0101,x
		c.pha();
		c.tsx();
		c.lda_abs_x(0x0101);
		c.bmi("@right");
		// ghost to the left: both hero columns must stay on screen
		for (const word column : { word{ OAM_HERO_A + 3 }, word{ OAM_HERO_B + 3 } }) {
			c.lda_abs(column);
			c.sec();
			c.sbc_abs_x(0x0101);
			c.bcc("@drop");
		}
		c.bcs("@copy");
		c.label("@tail");
		c.jmp(p_tail);
		c.label("@right");
		for (const word column : { word{ OAM_HERO_A + 3 }, word{ OAM_HERO_B + 3 } }) {
			c.lda_abs(column);
			c.sec();
			c.sbc_abs_x(0x0101);
			c.bcs("@drop");
		}
		// four passes, an entry from each half per pass
		c.label("@copy");
		c.ldy_imm(12);
		c.label("@loop");
		for (const auto& [from, to] : { std::pair{ OAM_HERO_A, OAM_GHOST_A }, std::pair{ OAM_HERO_B, OAM_GHOST_B } }) {
			const std::string skip{ std::format("@skip{:04x}", from) };
			c.lda_abs_y(static_cast<word>(from + 2));
			c.and_imm(0x03);
			c.bne(skip);                     // not palette 0, not the hero
			c.lda_abs_y(static_cast<word>(from + 3));
			c.sec();
			c.sbc_abs_x(0x0101);
			c.sta_abs_y(static_cast<word>(to + 3));
			c.lda_abs_y(static_cast<word>(from + 1));
			c.sta_abs_y(static_cast<word>(to + 1));
			c.lda_abs_y(static_cast<word>(from + 2));
			c.ora_imm(p_shape.palette);
			c.sta_abs_y(static_cast<word>(to + 2));
			c.lda_abs_y(from);
			c.sta_abs_y(to);
			c.label(skip);
		}
		c.dey(); c.dey(); c.dey(); c.dey();
		c.bpl("@loop");
		c.label("@drop");
		c.pla();
		c.jmp(p_tail);
	}

	std::optional<std::size_t> pick_arm_site(const std::vector<byte>& p_rom, std::size_t p_scheduler) {
		using namespace fh::afs;
		for (std::size_t i{ 0 }; i < 3; ++i)
			if (p_rom[p_scheduler + OFF_ARM0 + i] == fh::agt::KIND)
				return OFF_ARM0 + i;
		for (std::size_t i{ 0 }; i < 3; ++i)
			if (p_rom[p_scheduler + OFF_ARM0 + i] == 0)
				return OFF_ARM0 + i;
		return std::nullopt;
	}
}

word fh::agt::find_free_hook(const std::vector<byte>& p_rom) {
	using namespace fh::afs;
	const word base{ find_base(p_rom) };
	if (base == 0)
		return 0;
	const auto scheduler{ klib::Asm6502::get_file_offset(BANK15, base) };
	const word entry{ operand(p_rom, scheduler + OFF_PRE0) };
	if (operand(p_rom, scheduler + OFF_PRE1) != entry || operand(p_rom, scheduler + OFF_PRE2) != entry)
		return 0;
	if (entry < 0xc000 + HOOK_SIZE || entry > 0xfff0)
		return 0;
	const auto hook{ klib::Asm6502::get_file_offset(BANK15, static_cast<word>(entry - HOOK_SIZE)) };
	if (hook + HOOK_SIZE + 3 > p_rom.size())
		return 0;
	// jmp done / done: rts, then cmp #kind, or a jmp into the sram code area
	const word done{ static_cast<word>(entry - 1) };
	if (p_rom[hook] != 0x4c || operand(p_rom, hook + 1) != done || p_rom[hook + 3] != 0x60)
		return 0;
	const bool cmp{ p_rom[hook + 4] == 0xc9 && p_rom[hook + 5] == KIND };
	const word far{ operand(p_rom, hook + 5) };
	const bool sram{ p_rom[hook + 4] == 0x4c && far >= 0x6000 && far < 0x8000 };
	if (!cmp && !sram)
		return 0;
	return static_cast<word>(entry - HOOK_SIZE + 1);
}

word fh::HackManager::install_AtlasDevGhostTrail(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
	const fh::GeneralHack& p_hack) {
	using namespace fh::afs;
	// every parameter is judged in every mode, vanilla included
	std::string mode{ p_hack.string_or("mode", "") };
	std::transform(mode.begin(), mode.end(), mode.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	if (p_hack.has_param("mode") && mode != "vanilla")
		fail("mode must be vanilla");
	Shape shape{ -1, 2, 3, 2 };
	if (p_hack.has_param("flag")) {
		shape.flag = static_cast<int>(p_hack.word_or("flag", 0));
		if (shape.flag > MAX_FLAG)
			fail(std::format("flag must be 0 to {}", MAX_FLAG));
	}
	const word palette{ p_hack.word_or("palette", 2) };
	if (palette > 3)
		fail("palette must be 0 to 3");
	shape.palette = static_cast<byte>(palette);
	const word lag{ p_hack.word_or("lag", 3) };
	if (lag < 1 || lag > 4)
		fail("lag must be 1 to 4");
	shape.lag = static_cast<byte>(lag);
	const word spread{ p_hack.word_or("spread", 2) };
	if (spread > 3)
		fail("spread must be 0 to 3");
	shape.spread = static_cast<byte>(spread);
	const word armed{ p_hack.word_or("armed", 1) };
	if (armed > 1)
		fail("armed must be 0 or 1");
	if (mode == "vanilla")
		return cpu_addr;

	// every check before the first write, so a refusal leaves the rom alone
	const word base{ find_base(p_rom) };
	if (base == 0)
		fail("requires AtlasDevFrameScheduler earlier in the list");
	require_site(p_rom, Sprites_Reset, RESET_ORIG);
	require_site(p_rom, ROM::Sprites_IncNextSpriteSlot, NEXT_SLOT_ORIG);
	const auto scheduler{ klib::Asm6502::get_file_offset(BANK15, base) };
	const word stub{ static_cast<word>(base + OFF_STUB) };
	for (const auto pre : { OFF_PRE0, OFF_PRE1, OFF_PRE2 })
		if (operand(p_rom, scheduler + pre) != stub)
			fail("a scheduler PRE vector is already claimed; the trail needs all three");
	std::optional<std::size_t> arm_site;
	if (armed != 0) {
		arm_site = pick_arm_site(p_rom, scheduler);
		if (!arm_site.has_value())
			fail("the scheduler has no free slot; install it with armed=0");
	}

	// bank 15 holds the hook and the entry; with sram=true the entry is a
	// jmp to the body in the sram code area
	const bool sram{ p_hack.bool_or("sram", false) };
	const word entry{ static_cast<word>(cpu_addr + fh::agt::HOOK_SIZE) };
	klib::Asm6502 head;
	head.jmp(static_cast<word>(cpu_addr + 3));
	head.rts();
	klib::Asm6502 body;
	emit_trail(body, shape, cpu_addr);
	const word after_head{ static_cast<word>(entry + (sram ? 3 : 0)) };
	require_free(p_rom, cpu_addr, after_head - cpu_addr);
	const auto place{ place_hack(p_config, p_rom, p_hack, NAME, after_head, body.size(), 0) };
	if (sram)
		head.jmp(place.addr);

	head.apply_hack_and_clear(p_rom, BANK15, cpu_addr);
	const word next{ install_placed(p_rom, body, place, after_head, NAME) };
	for (const auto pre : { OFF_PRE0, OFF_PRE1, OFF_PRE2 }) {
		p_rom[scheduler + pre] = entry & 0xff;
		p_rom[scheduler + pre + 1] = entry >> 8;
	}
	if (arm_site.has_value())
		p_rom[scheduler + *arm_site] = fh::agt::KIND;
	return next;
}
