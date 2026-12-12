#include "common/klib/Asm6502.h"
#include "fe/Config.h"
#include "fh/GeneralHack.h"
#include "fh/HackManager.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

// runs GameLoop_CountdownItems on a small 6502, with the us rom's bytes for it
// and for the wing boots countdown, and stubs for the other countdowns and
// UI_DrawTimeValue that log their calls. what is checked is which time gets
// drawn, and that the ointment countdown still runs
namespace {
	constexpr word ORG{ 0xfcdd };
	constexpr std::size_t ROM_SIZE{ 0x40010 };
	constexpr word COUNTDOWN{ 0xc88f }, COUNTDOWN_END{ 0xc8a2 };
	constexpr word HOURGLASS_DEC{ 0xc5eb }, WINGBOOTS_DEC{ 0xc59d }, WINGBOOTS_RTS{ 0xc5c7 }, GLOVE_DEC{ 0xc89b },
		OINTMENT_DEC{ 0xc8b4 }, DRAW_US{ 0xf990 }, DRAW_JP{ 0xfa58 };
	constexpr word FLAGS{ 0x0101 };
	constexpr word SRAM_CODE{ 0x6806 };      // the test copies bank 9's $a700 sram image here
	constexpr byte ZP_DRAWS{ 0xf0 }, ZP_DRAWN{ 0xf1 }, ZP_OINTMENT_RUNS{ 0xf2 };

	// GameLoop_CountdownItems: three jsr, then jmp Game_DecOintmentDuration
	const std::string COUNTDOWN_HEX{ "20ebc5209dc5209bc84cb4c8" };
	// Game_DecWingBootsDuration up to and with jmp UI_DrawTimeValue
	const std::string WINGBOOTS_HEX{ "ad29043025a5a5098085a5a51a293fd019ce2904ad290430034c90f9" };
	const std::string DRAW_STUB{ "85f1e6f060" };      // sta drawn, inc draws, rts
	const std::string OINTMENT_STUB{ "e6f260" };      // inc ointment runs, rts

	void require(bool c, const std::string& m) { if (!c) throw std::runtime_error(m); }

	std::vector<byte> from_hex(const std::string& p_hex) {
		std::vector<byte> out;
		for (std::size_t i{ 0 }; i + 1 < p_hex.size(); i += 2)
			out.push_back(static_cast<byte>(std::stoi(p_hex.substr(i, 2), nullptr, 16)));
		return out;
	}

	void put(std::vector<byte>& rom, word cpu, const std::vector<byte>& bytes) {
		std::copy(bytes.begin(), bytes.end(), rom.begin() + klib::Asm6502::get_file_offset(15, cpu));
	}

	std::vector<byte> vanilla_rom(word p_draw = DRAW_US) {
		std::vector<byte> rom(ROM_SIZE, 0xff);
		put(rom, COUNTDOWN, from_hex(COUNTDOWN_HEX));
		auto wing{ from_hex(WINGBOOTS_HEX) };
		wing[wing.size() - 2] = static_cast<byte>(p_draw);
		wing[wing.size() - 1] = static_cast<byte>(p_draw >> 8);
		put(rom, WINGBOOTS_DEC, wing);
		put(rom, WINGBOOTS_RTS, { 0x60 });
		put(rom, HOURGLASS_DEC, { 0x60 });
		put(rom, GLOVE_DEC, { 0x60 });
		put(rom, OINTMENT_DEC, from_hex(OINTMENT_STUB));
		put(rom, p_draw, from_hex(DRAW_STUB));
		return rom;
	}

	std::size_t install(std::vector<byte>& rom, const std::string& spec, bool sram = false) {
		const auto hacks{ fh::filter_general_hacks(15, fh::parse_general_hacks(sram ? spec + " sram=true" : spec)) };
		fe::Config config;
		config.load_definitions(EOE_TEST_CONFIG_PATH, "");
		config.set_region("us");
		config.load_config_data(EOE_TEST_CONFIG_PATH, "", rom);
		fh::HackManager manager;
		if (sram) manager.init_sram_state(config);
		const auto usage{ manager.install_general_hacks(config, rom, 15, ORG, 0xfff0, hacks, nullptr) };
		return sram ? usage.sram_used.value_or(0) : usage.bank_used;
	}

	struct Cpu {
		std::array<byte, 0x10000> m{};
		byte a{}, x{}, y{}, p{}, sp{ 0xf0 };
		word pc{};

		byte get() { return m[pc++]; }
		word abs() { const byte lo{ get() }; return static_cast<word>(lo | get() << 8); }
		byte nz(byte v) { p = static_cast<byte>((p & ~0x82) | (v == 0 ? 2 : 0) | (v & 0x80)); return v; }
		void push(byte v) { m[0x100 | sp--] = v; }
		byte pull() { return m[0x100 | ++sp]; }
		void branch(bool taken) { const auto d{ static_cast<std::int8_t>(get()) }; if (taken) pc = static_cast<word>(pc + d); }

		// only the instructions the hook, the wing boots countdown and the stubs use; anything else fails the test
		void step() {
			const byte op{ get() };
			word at{};
			switch (op) {
			case 0xa9: a = nz(get()); break;
			case 0xa5: a = nz(m[get()]); break;
			case 0xad: a = nz(m[abs()]); break;
			case 0x85: m[get()] = a; break;
			case 0x29: a = nz(a & get()); break;
			case 0x09: a = nz(a | get()); break;
			case 0xe6: at = get(); nz(++m[at]); break;
			case 0xce: at = abs(); nz(--m[at]); break;
			case 0x10: branch(!(p & 0x80)); break;
			case 0x30: branch(p & 0x80); break;
			case 0xd0: branch(!(p & 2)); break;
			case 0xf0: branch(p & 2); break;
			case 0x4c: pc = abs(); break;
			case 0x20: at = abs(); push(static_cast<byte>((pc - 1) >> 8)); push(static_cast<byte>(pc - 1)); pc = at; break;
			case 0x60: { const byte lo{ pull() }; pc = static_cast<word>((lo | pull() << 8) + 1); } break;
			default: throw std::runtime_error(std::format("unexpected opcode ${:02x} at ${:04x}", op, pc - 1));
			}
		}
	};

	struct Timers { byte hourglass{ 0xff }, wingboots{ 0xff }, glove{ 0xff }, ointment{ 0xff }; };

	// one countdown pass; returns the times drawn and how often the ointment countdown ran
	std::string pass(const std::vector<byte>& rom, Timers t, bool p_tick = true, int p_flag_set = -1, bool sram = false) {
		Cpu c;
		std::copy_n(rom.begin() + klib::Asm6502::get_file_offset(15, 0xc000), 0x4000, c.m.begin() + 0xc000);
		if (sram) std::copy_n(rom.begin() + klib::Asm6502::get_file_offset(9, 0xa700), 0x200, c.m.begin() + SRAM_CODE);
		if (p_flag_set >= 0) c.m[FLAGS + (p_flag_set >> 3)] |= static_cast<byte>(1 << (p_flag_set & 7));
		c.m[0x042a] = t.hourglass; c.m[0x0429] = t.wingboots; c.m[0x0428] = t.glove; c.m[0x0427] = t.ointment;
		c.m[0x1a] = p_tick ? 0x40 : 0x41;
		// return to COUNTDOWN_END, where the test stops
		c.push(static_cast<byte>((COUNTDOWN_END - 1) >> 8)); c.push(static_cast<byte>(COUNTDOWN_END - 1));
		c.pc = COUNTDOWN;
		for (int steps{ 0 }; c.pc != COUNTDOWN_END; ++steps) {
			require(steps < 1000, "the countdown does not return");
			c.step();
		}
		require(c.sp == 0xf0, "the stack after the countdown");
		std::string drawn{ c.m[ZP_DRAWS] ? std::to_string(c.m[ZP_DRAWN]) : "-" };
		return std::format("{}x{} o{}", drawn, c.m[ZP_DRAWS], c.m[ZP_OINTMENT_RUNS]);
	}
}

int main() {
	try {
		const auto stock{ vanilla_rom() };
		require(pass(stock, { .ointment = 20 }) == "-x0 o1", "stock: no ointment time");

		auto rom{ stock };
		install(rom, "AtlasDevItemTimers");
		require(pass(rom, { .hourglass = 7, .ointment = 20 }) == "7x1 o1", "the hour glass first");
		require(pass(rom, { .ointment = 20 }) == "20x1 o1", "the ointment");
		require(pass(rom, { .ointment = 0 }) == "0x1 o1", "the last second");
		require(pass(rom, { .ointment = 20 }, false) == "-x0 o1", "only when the timers tick");
		require(pass(rom, { .hourglass = 7, .wingboots = 5 }) == "4x1 o1", "the wing boots keep the field");
		require(pass(rom, { .glove = 9 }) == "-x0 o1", "no glove by default");

		auto glove{ stock };
		install(glove, "AtlasDevItemTimers glove=true");
		require(pass(glove, { .glove = 9 }) == "9x1 o1", "glove=true");

		auto flagged{ stock };
		install(flagged, "AtlasDevItemTimers flag=44");
		require(pass(flagged, { .ointment = 20 }, true, 44) == "20x1 o1", "flag set");
		require(pass(flagged, { .ointment = 20 }, true, 45) == "-x0 o1", "flag clear");

		auto sram{ stock };
		install(sram, "AtlasDevItemTimers", true);
		require(pass(sram, { .ointment = 20 }, true, -1, true) == "20x1 o1", "sram");

		auto jp{ vanilla_rom(DRAW_JP) };
		install(jp, "AtlasDevItemTimers");
		require(pass(jp, { .ointment = 20 }) == "20x1 o1", "jp");

		auto edited{ stock };
		put(edited, COUNTDOWN + 9, { 0x60 });
		bool threw{ false };
		try { install(edited, "AtlasDevItemTimers"); } catch (const std::exception&) { threw = true; }
		require(threw, "an edited countdown is refused");

		std::cout << "atlas item timers regression passed\n";
		return 0;
	}
	catch (const std::exception& e) {
		std::cerr << e.what() << '\n';
		return 1;
	}
}
