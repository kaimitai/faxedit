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

// item timers: the hud's time field only counts down the wing boots. this
// hack also shows the hour glass, ointment or glove time there while the wing
// boots are not running, in that order, each second as the item ticks. when
// one runs out the field keeps 00, as it does after the wing boots.
//
// GameLoop_CountdownItems ends in a jmp to the ointment countdown; it becomes
// a jmp to the new code, which runs that countdown and then draws the time on
// the frames where the timers tick. UI_DrawTimeValue sits elsewhere in the jp
// rom, so its address is read from the wing boots countdown's own jmp to it.
// every site is checked against its vanilla bytes first; they are identical
// in the us, us rev a, eu and jp roms apart from that jmp. no ram is claimed.
//
// with a flag the time is drawn only while the flag is set.
namespace {
	namespace RAM = fh::RAM;

	constexpr byte BANK15{ 15 };
	constexpr int MAX_FLAG{ 247 };

	// GameLoop_CountdownItems: hour glass, wing boots and glove, then jmp Game_DecOintmentDuration
	constexpr word CountdownItems{ 0xc88f }, CountdownItems_ointment{ 0xc898 };
	constexpr std::array<byte, 12> COUNTDOWN_ORIG{ 0x20, 0xeb, 0xc5, 0x20, 0x9d, 0xc5, 0x20, 0x9b, 0xc8,
		0x4c, 0xb4, 0xc8 };
	constexpr word Game_DecOintmentDuration{ 0xc8b4 };
	// Game_DecWingBootsDuration up to its jmp UI_DrawTimeValue
	constexpr word Game_DecWingBootsDuration{ 0xc59d }, WingBoots_drawTime{ 0xc5b6 };
	constexpr std::array<byte, 26> WINGBOOTS_ORIG{ 0xad, 0x29, 0x04, 0x30, 0x25, 0xa5, 0xa5, 0x09, 0x80, 0x85,
		0xa5, 0xa5, 0x1a, 0x29, 0x3f, 0xd0, 0x19, 0xce, 0x29, 0x04, 0xad, 0x29, 0x04, 0x30, 0x03, 0x4c };

	constexpr byte TICK_MASK{ 0x3f };               // the timers tick when these bits of $1a are clear

	template <std::size_t N>
	void require_site(const std::vector<byte>& p_rom, word p_addr, const std::array<byte, N>& p_orig,
		const std::string& p_name) {
		const auto off{ klib::Asm6502::get_file_offset(BANK15, p_addr) };
		for (std::size_t i{ 0 }; i < N; ++i)
			if (off + i >= p_rom.size() || p_rom[off + i] != p_orig[i])
				throw std::runtime_error(std::format("{}: the vanilla site at ${:04x} is not intact", p_name, p_addr));
	}
}

word fh::HackManager::install_AtlasDevItemTimers(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
	const fh::GeneralHack& p_hack) {
	const std::string name{ "AtlasDevItemTimers" };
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
	const bool hourglass{ p_hack.bool_or("hourglass", true) };
	const bool ointment{ p_hack.bool_or("ointment", true) };
	const bool glove{ p_hack.bool_or("glove", false) };
	if (!hourglass && !ointment && !glove)
		throw std::runtime_error(name + ": no item left to show");
	if (mode == "vanilla")
		return cpu_addr;

	// ownership checks first, so a refused install leaves the rom byte identical
	require_site(p_rom, CountdownItems, COUNTDOWN_ORIG, name);
	require_site(p_rom, Game_DecWingBootsDuration, WINGBOOTS_ORIG, name);
	const auto jmp_off{ klib::Asm6502::get_file_offset(BANK15, static_cast<word>(WingBoots_drawTime + 1)) };
	const word draw_time{ static_cast<word>(p_rom[jmp_off] | p_rom[jmp_off + 1] << 8) };
	if (draw_time < 0xc000)
		throw std::runtime_error(std::format("{}: UI_DrawTimeValue at ${:04x} is not in bank 15", name, draw_time));

	klib::Asm6502 code;
	code.jsr(Game_DecOintmentDuration);           // the countdown the jmp went to
	if (flag >= 0) {
		code.lda_abs(static_cast<word>(RAM::Flags + (flag >> 3)));
		code.and_imm(static_cast<byte>(1 << (flag & 7)));
		code.beq("@done");
	}
	code.lda_zp(RAM::ZP_FrameCounter);
	code.and_imm(TICK_MASK);
	code.bne("@done");
	code.lda_abs(RAM::DurationWingBoots);
	code.bpl("@done");                            // the wing boots draw their own time
	if (hourglass) { code.lda_abs(RAM::DurationHourGlass); code.bpl("@draw"); }
	if (ointment) { code.lda_abs(RAM::TimedEffectTimers); code.bpl("@draw"); }
	if (glove) { code.lda_abs(RAM::DurationGlove); code.bpl("@draw"); }
	code.label("@done");
	code.rts();
	code.label("@draw");
	code.jmp(draw_time);

	// in bank 15, or with sram=true in the sram code area
	const auto place{ place_hack(p_config, p_rom, p_hack, name, cpu_addr, code.size(), 0) };
	const word body{ place.addr };
	const word cursor{ install_placed(p_rom, code, place, cpu_addr, name) };
	code.jmp(body);
	code.apply_hack_and_clear(p_rom, BANK15, CountdownItems_ointment);
	return cursor;
}
