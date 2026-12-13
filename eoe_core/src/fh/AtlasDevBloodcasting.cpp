#include "HackManager.h"
#include "fe/Config.h"
#include "common/klib/Asm6502.h"
#include "fh_constants.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <format>
#include <stdexcept>
#include <string>
#include <vector>

// bloodcasting: a spell the hero lacks the mana for is paid with health
// instead, and never with the last point. the screen flashes red for a few
// frames when it happens.
//
// Player_CastMagic calls Player_ReduceMP at $ba79 in bank 14; the call goes
// to the new code instead, which makes the same call first. paid in mana,
// it returns as stock. short of mana, it takes the spell's health cost
// through the stock health setter, which redraws the bar, and returns as a
// paid cast. with too little health it returns as stock, and nothing is
// cast. the fraction of a point is left alone.
//
// the flash sets red emphasis in the ppu mask shadow and waits for the nmi,
// so the game holds still for those frames, then the mask is put back. pal
// swaps the red and green emphasis bits, so eu gets the $40 bit.
//
// the health setter sits elsewhere in the jp rom, and the mana costs are a
// table in bank 14, so both are read from the payment routine, which is the
// same in every region apart from its call to Player_SetMP. no ram is
// claimed.
//
// with a flag the health payment happens only while the flag is set.
namespace {
	namespace ROM = fh::ROM;
	namespace RAM = fh::RAM;

	constexpr byte BANK14{ 14 }, BANK15{ 15 };
	constexpr int MAX_FLAG{ 247 };
	constexpr int SPELLS{ 5 };
	// one point is always left, out of at most 80
	constexpr word MAX_COST{ 79 };
	constexpr word MAX_FLASH{ 60 };

	// the call in Player_CastMagic
	constexpr word CastMagic_payment{ 0xba79 };
	constexpr word Player_ReduceMP{ 0xc0c3 };
	constexpr std::array<byte, 3> PAYMENT_ORIG{ 0x20, 0xc3, 0xc0 };
	// Player_ReduceMP: ldx SelectedMagic, lda mana, sec, sbc MAGIC_COSTS,x, bcc,
	// sta mana, jsr Player_SetMP, clc, rts, sec, rts. the two operands are read, not checked
	constexpr std::array<byte, 22> REDUCE_ORIG{ 0xae, 0xc0, 0x03, 0xad, 0x9a, 0x03, 0x38, 0xfd, 0x00, 0x00,
		0x90, 0x08, 0x8d, 0x9a, 0x03, 0x20, 0x00, 0x00, 0x18, 0x60, 0x38, 0x60 };
	constexpr std::size_t REDUCE_COSTS{ 8 }, REDUCE_SETMP{ 16 };
	// UI_DrawPlayerHPValue sits just before Player_SetMP: clamp to 80, store, draw
	constexpr std::size_t SETHP_BEFORE_SETMP{ 16 };
	constexpr std::array<byte, 12> SETHP_ORIG{ 0xc9, 0x51, 0x90, 0x02, 0xa9, 0x50, 0x8d, 0x99, 0x03, 0x8d, 0x31, 0x04 };
	// WaitForInterrupt: wait for the nmi to bump $1a; only a is used
	constexpr std::array<byte, 7> WAIT_ORIG{ 0xa5, 0x1a, 0xc5, 0x1a, 0xf0, 0xfc, 0x60 };

	constexpr byte RED_NTSC{ 0x20 }, RED_PAL{ 0x40 };

	template <std::size_t N>
	void require_site(const std::vector<byte>& p_rom, byte p_bank, word p_addr, const std::array<byte, N>& p_orig,
		const std::string& p_name, std::size_t p_skip_a = N, std::size_t p_skip_b = N) {
		const auto off{ klib::Asm6502::get_file_offset(p_bank, p_addr) };
		for (std::size_t i{ 0 }; i < N; ++i) {
			if (i == p_skip_a || i == p_skip_a + 1 || i == p_skip_b || i == p_skip_b + 1)
				continue;
			if (off + i >= p_rom.size() || p_rom[off + i] != p_orig[i])
				throw std::runtime_error(std::format("{}: the vanilla site at ${:04x} is not intact", p_name, p_addr));
		}
	}

	word operand(const std::vector<byte>& p_rom, byte p_bank, word p_addr) {
		const auto off{ klib::Asm6502::get_file_offset(p_bank, p_addr) };
		return static_cast<word>(p_rom.at(off) | p_rom.at(off + 1) << 8);
	}
}

word fh::HackManager::install_AtlasDevBloodcasting(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
	const fh::GeneralHack& p_hack) {
	const std::string name{ "AtlasDevBloodcasting" };
	// every parameter is judged in every mode, vanilla included
	std::string mode{ p_hack.string_or("mode", "") };
	std::transform(mode.begin(), mode.end(), mode.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	if (p_hack.has_param("mode") && mode != "vanilla")
		throw std::runtime_error(name + ": mode must be vanilla");
	int flag{ -1 };
	if (p_hack.has_param("flag")) {
		flag = static_cast<int>(p_hack.word_or("flag", 0));
		if (flag > MAX_FLAG)
			throw std::runtime_error(std::format("{}: flag must be 0 to {}", name, MAX_FLAG));
	}
	const char* const spell_names[SPELLS]{ "deluge", "thunder", "fire", "death", "tilte" };
	if (p_hack.has_param("cost") && (p_hack.word_or("cost", 0) < 1 || p_hack.word_or("cost", 0) > MAX_COST))
		throw std::runtime_error(std::format("{}: cost must be 1 to {}", name, MAX_COST));
	for (const char* spell : spell_names)
		if (p_hack.word_or(spell, 0) > MAX_COST)
			throw std::runtime_error(std::format("{}: {} must be 0 to {}", name, spell, MAX_COST));
	const word flash{ p_hack.word_or("flash", 6) };
	if (flash > MAX_FLASH)
		throw std::runtime_error(std::format("{}: flash must be 0 to {} frames", name, MAX_FLASH));
	auto region{ p_config.get_region() };
	if (region.ends_with("-512")) region.resize(region.size() - 4);
	const byte emphasis{ p_hack.byte_or("emphasis", region == "eu" ? RED_PAL : RED_NTSC) };
	if (emphasis == 0 || (emphasis & 0x1f) != 0)
		throw std::runtime_error(name + ": emphasis must be a mix of $20, $40 and $80");
	if (mode == "vanilla")
		return cpu_addr;

	// ownership checks first, so a refused install leaves the rom byte identical
	require_site(p_rom, BANK14, CastMagic_payment, PAYMENT_ORIG, name);
	require_site(p_rom, BANK15, Player_ReduceMP, REDUCE_ORIG, name, REDUCE_COSTS, REDUCE_SETMP);
	require_site(p_rom, BANK15, ROM::WaitForInterrupt, WAIT_ORIG, name);
	const word magic_costs{ operand(p_rom, BANK15, static_cast<word>(Player_ReduceMP + REDUCE_COSTS)) };
	if (magic_costs < 0x8000 || magic_costs + SPELLS > 0xc000)
		throw std::runtime_error(std::format("{}: the mana costs at ${:04x} are not in bank 14", name, magic_costs));
	const word set_mp{ operand(p_rom, BANK15, static_cast<word>(Player_ReduceMP + REDUCE_SETMP)) };
	if (set_mp < 0xc000 + SETHP_BEFORE_SETMP)
		throw std::runtime_error(std::format("{}: Player_SetMP at ${:04x} is not in bank 15", name, set_mp));
	const word set_hp{ static_cast<word>(set_mp - SETHP_BEFORE_SETMP) };
	require_site(p_rom, BANK15, set_hp, SETHP_ORIG, name);

	// the health cost of each spell: twice its mana cost unless given, 0 never pays with health
	std::array<byte, SPELLS> costs{};
	for (int i{ 0 }; i < SPELLS; ++i) {
		const byte mana{ p_rom[klib::Asm6502::get_file_offset(BANK14, static_cast<word>(magic_costs + i))] };
		const word fallback{ p_hack.word_or("cost", static_cast<word>(std::min<int>(2 * mana, MAX_COST))) };
		costs[i] = static_cast<byte>(p_hack.word_or(spell_names[i], fallback));
	}
	if (std::all_of(costs.begin(), costs.end(), [](byte c) { return c == 0; }))
		throw std::runtime_error(name + ": no spell left to pay with health");

	klib::Asm6502 code;
	code.jsr(Player_ReduceMP);                    // the stock payment; x is the spell when short
	code.bcc("@done");                            // paid in mana
	if (flag >= 0) {
		code.lda_abs(static_cast<word>(RAM::Flags + (flag >> 3)));
		code.and_imm(static_cast<byte>(1 << (flag & 7)));
		code.beq("@done");                        // carry is still set
	}
	code.lda_abs_x("@costs");
	code.beq("@refuse");
	// health less the cost; carry clear when short, zero when nothing is left
	code.eor_imm(0xff);
	code.sec();
	code.adc_abs(RAM::PlayerHP);
	code.bcc("@refuse");
	code.beq("@refuse");
	code.jsr(set_hp);
	if (flash > 0) {
		code.lda_zp(RAM::ZP_PPUMaskShadow);
		code.pha();
		code.and_imm(0x1f);
		code.ora_imm(emphasis);
		code.sta_zp(RAM::ZP_PPUMaskShadow);
		code.ldy_imm(static_cast<byte>(flash));
		code.label("@flash");
		code.jsr(ROM::WaitForInterrupt);
		code.dey();
		code.bne("@flash");
		code.pla();
		code.sta_zp(RAM::ZP_PPUMaskShadow);
		code.jsr(ROM::WaitForInterrupt);          // the mask is back before play goes on
	}
	code.clc();
	code.rts();
	code.label("@refuse");
	code.sec();
	code.label("@done");
	code.rts();
	code.label("@costs");
	for (const byte c : costs)
		code.db(c);

	// in bank 15, or with sram=true in the sram code area. the stock payment
	// reads the mana costs from bank 14, so the code cannot sit in another bank
	const auto place{ place_hack(p_config, p_rom, p_hack, name, cpu_addr, code.size(), 0) };
	const word body{ place.addr };
	const word cursor{ install_placed(p_rom, code, place, cpu_addr, name) };
	code.jsr(body);
	code.apply_hack_and_clear(p_rom, BANK14, CastMagic_payment);
	return cursor;
}
