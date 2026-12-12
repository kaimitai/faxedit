#include "common/klib/Asm6502.h"
#include "fe/Config.h"
#include "fe/Door.h"
#include "fe/Game.h"
#include "fh/GeneralHack.h"
#include "fh/HackManager.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

// runs the main loop's fog call through install_AtlasDevNewGameWarp on a
// small 6502: the fog still runs, and the warp to the next or previous stage
// happens only outdoors, for the right input on the right pad, with the gate
// open, and wraps round the six stages. checks the stage, the landing screen
// and position taken from the stage doors, the fade before the area setup
// and the stack, from bank 15 and from the sram code area
namespace {
	constexpr word ORG{ 0xfcce };
	constexpr std::size_t ROM_SIZE{ 0x40010 };
	constexpr word SRAM_CODE{ 0x6806 };

	constexpr word FOG_CALL{ 0xdb6b }, AFTER_CALL{ 0xdb6e }, FOG_ON_TICK{ 0xdfc5 }, SETUP_AREA{ 0xdadc }, FADE{ 0xda2f };
	constexpr word FLAGS{ 0x0101 }, QUESTS{ 0x042d }, STAGE{ 0x0435 };
	constexpr byte ZP_JOY1{ 0x16 }, ZP_JOY2{ 0x17 }, ZP_JOY1_NEW{ 0x19 }, ZP_WORLD{ 0x24 }, ZP_SCREEN{ 0x64 }, ZP_POS{ 0x6c };
	constexpr byte SELECT{ 0x20 }, START{ 0x10 }, UP{ 0x08 }, DOWN{ 0x04 }, LEFT{ 0x02 }, RIGHT{ 0x01 }, A{ 0x80 }, B{ 0x40 };

	void require(bool c, const std::string& m) { if (!c) throw std::runtime_error(m); }

	std::vector<byte> vanilla_rom() {
		std::vector<byte> rom(ROM_SIZE, 0xff);
		for (const auto& [cpu, bytes] : { std::pair{ FOG_CALL, std::vector<byte>{ 0x20, 0xc5, 0xdf } },
			std::pair{ SETUP_AREA, std::vector<byte>{ 0x20, 0xf7, 0xca, 0xae, 0x35, 0x04 } },
			std::pair{ FADE, std::vector<byte>{ 0xa9, 0x00, 0x8d, 0x30, 0x04 } } }) {
			const auto off{ klib::Asm6502::get_file_offset(15, cpu) };
			for (std::size_t i{ 0 }; i < bytes.size(); ++i) rom[off + i] = bytes[i];
		}
		return rom;
	}

	// the stock stage links: world, previous stage and screen, next stage and screen
	struct Link { std::size_t world, prev, prev_screen, next, next_screen; };
	constexpr std::array<Link, 6> LINKS{ { { 0, 0, 0, 1, 0 }, { 1, 0, 8, 2, 17 }, { 2, 1, 40, 3, 0 }, { 5, 2, 31, 4, 0 },
		{ 6, 3, 39, 5, 8 }, { 7, 4, 14, 5, 14 } } };

	// each world has its stage doors on screen 3, after a building door, and a second next
	// door on screen 4; the first next door leads to (world, 9), the previous door to
	// (world + 2, 10)
	fe::Game stock_game() {
		fe::Game game;
		game.m_chunks.resize(8);
		game.m_stages.m_stages.clear();
		game.m_stages.m_start_screen = 2;
		game.m_stages.m_start_x = 1;
		game.m_stages.m_start_y = 9;
		for (const auto& l : LINKS) {
			game.m_stages.m_stages.push_back({ l.world, l.prev, l.next, l.prev_screen, l.next_screen, 0, 0 });
			auto& screens{ game.m_chunks[l.world].m_screens };
			screens.resize(5);
			const auto w{ static_cast<byte>(l.world) };
			screens[2].m_doors.push_back(fe::Door(fe::DoorType::Building, 4, 9, 1, 1));
			screens[3].m_doors.push_back(fe::Door(fe::DoorType::NextWorld, 14, 9, w, 9));
			screens[3].m_doors.push_back(fe::Door(fe::DoorType::PrevWorld, 1, 9, static_cast<byte>(w + 2), 10));
			screens[4].m_doors.push_back(fe::Door(fe::DoorType::NextWorld, 5, 5, 15, 1));
		}
		return game;
	}
	const fe::Game GAME{ stock_game() };
	// screen and packed yx of each stage's landing: eolis at the game start, the others
	// through the next door of the stage before
	constexpr std::array<byte, 6> LAND_SCREEN{ 2, 0, 17, 0, 0, 8 }, LAND_POS{ 0x91, 0x90, 0x91, 0x92, 0x95, 0x96 };

	fe::Config config(const std::vector<byte>& rom) {
		fe::Config result;
		result.load_definitions(EOE_TEST_CONFIG_PATH, "");
		result.set_region("us");
		result.load_config_data(EOE_TEST_CONFIG_PATH, "", rom);
		return result;
	}

	std::size_t install(std::vector<byte>& rom, const std::string& spec, bool sram = false, const fe::Game* game = &GAME) {
		const auto hacks{ fh::filter_general_hacks(15, fh::parse_general_hacks(spec)) };
		fh::HackManager manager;
		if (!sram)
			return manager.install_general_hacks(fe::Config{}, rom, 15, ORG, 0xfff0, hacks, game).bank_used;
		const auto cfg{ config(rom) };
		manager.init_sram_state(cfg);
		return manager.install_general_hacks(cfg, rom, 15, ORG, 0xfff0, hacks, game).sram_used.value_or(0);
	}

	void refused(const std::vector<byte>& rom, const std::string& spec, const fe::Game* game = &GAME) {
		auto copy{ rom };
		bool threw{ false };
		try { install(copy, spec, false, game); } catch (const std::exception&) { threw = true; }
		require(threw, "accepted: " + spec);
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
		void compare(byte r, byte v) { p = static_cast<byte>((p & ~1) | (r >= v)); nz(static_cast<byte>(r - v)); }
		void rts() { const byte lo{ pull() }; pc = static_cast<word>((lo | pull() << 8) + 1); }

		// only the instructions the hook uses; anything else fails the test
		void step() {
			const byte op{ get() };
			word at{};
			switch (op) {
			case 0xa9: a = nz(get()); break;
			case 0xa2: x = nz(get()); break;
			case 0xa5: a = nz(m[get()]); break;
			case 0xad: a = nz(m[abs()]); break;
			case 0xae: x = nz(m[abs()]); break;
			case 0x85: m[get()] = a; break;
			case 0x8e: m[abs()] = x; break;
			case 0x29: a = nz(a & get()); break;
			case 0xe8: x = nz(static_cast<byte>(x + 1)); break;
			case 0xca: x = nz(static_cast<byte>(x - 1)); break;
			case 0xc9: compare(a, get()); break;
			case 0xe0: compare(x, get()); break;
			case 0xbd: a = nz(m[static_cast<word>(abs() + x)]); break;
			case 0x10: branch(!(p & 0x80)); break;
			case 0x90: branch(!(p & 1)); break;
			case 0xd0: branch(!(p & 2)); break;
			case 0xf0: branch(p & 2); break;
			case 0x4c: pc = abs(); break;
			case 0x20: at = abs(); push(static_cast<byte>((pc - 1) >> 8)); push(static_cast<byte>(pc - 1)); pc = at; break;
			case 0x60: rts(); break;
			default: throw std::runtime_error(std::format("unexpected opcode ${:02x} at ${:04x}", op, pc - 1));
			}
		}
	};

	struct Input {
		byte held{ 0 }, pressed{ 0 }, pad2{ 0 };
	};

	struct Outcome {
		bool warped{ false }, returned{ false }, balanced{ false };
		int fog{ 0 }, fade{ 0 };
		byte stage{ 0 }, screen{ 0 }, pos{ 0 };
	};

	// one pass of the main loop over the fog call: from the jsr at $db6b to
	// the next instruction, or into the area setup
	Outcome run(const std::vector<byte>& rom, byte p_stage, Input p_in, std::vector<int> p_flags = {}, byte p_quests = 0,
		bool sram = false, byte p_world = 1) {
		Cpu c;
		const auto bank15{ klib::Asm6502::get_file_offset(15, 0xc000) };
		std::copy_n(rom.begin() + bank15, 0x4000, c.m.begin() + 0xc000);
		if (sram) {
			const auto backing{ klib::Asm6502::get_file_offset(9, 0xa700) };
			std::copy_n(rom.begin() + backing, 0x200, c.m.begin() + SRAM_CODE);
		}
		for (const int f : p_flags) c.m[FLAGS + (f >> 3)] |= static_cast<byte>(1 << (f & 7));
		c.m[QUESTS] = p_quests;
		c.m[STAGE] = p_stage;
		c.m[ZP_SCREEN] = 0x0b;
		c.m[ZP_POS] = 0x77;
		c.m[ZP_WORLD] = p_world;
		c.m[ZP_JOY1] = p_in.held;
		c.m[ZP_JOY1_NEW] = p_in.pressed;
		c.m[ZP_JOY2] = p_in.pad2;
		Outcome o;
		const byte before{ c.sp };
		c.pc = FOG_CALL;
		for (int steps{ 0 };; ++steps) {
			require(steps < 1000, "the fog call does not come back");
			if (c.pc == FOG_ON_TICK) { ++o.fog; c.rts(); continue; }
			if (c.pc == FADE) { ++o.fade; c.rts(); continue; }
			if (c.pc == SETUP_AREA) { o.warped = true; break; }
			if (c.pc == AFTER_CALL) { o.returned = true; break; }
			c.step();
		}
		o.balanced = c.sp == before;
		o.stage = c.m[STAGE];
		o.screen = c.m[ZP_SCREEN];
		o.pos = c.m[ZP_POS];
		return o;
	}

	void stays(const Outcome& o, byte p_stage, const std::string& what) {
		require(o.returned && !o.warped && o.balanced && o.fog == 1 && o.fade == 0 && o.stage == p_stage && o.screen == 0x0b
			&& o.pos == 0x77, what + ": should be the stock fog call and nothing else");
	}

	void warps(const Outcome& o, byte p_to, const std::string& what) {
		require(o.warped && !o.returned && o.fog == 1 && o.fade == 1, what + ": no warp");
		require(o.stage == p_to && o.screen == LAND_SCREEN[p_to] && o.pos == LAND_POS[p_to],
			std::format("{}: went to stage {} screen {} at ${:02x}", what, o.stage, o.screen, o.pos));
	}

	const Input SELECT_RIGHT{ RIGHT, SELECT }, SELECT_LEFT{ LEFT, SELECT };
}

int main() {
	try {
		const auto stock{ vanilla_rom() };
		stays(run(stock, 2, SELECT_RIGHT), 2, "stock");

		auto rom{ stock };
		install(rom, "AtlasDevNewGameWarp");
		warps(run(rom, 3, SELECT_RIGHT), 4, "select with right");
		warps(run(rom, 3, SELECT_LEFT), 2, "select with left");
		warps(run(rom, 5, SELECT_RIGHT), 0, "right from the last stage");
		warps(run(rom, 0, SELECT_LEFT), 5, "left from eolis");
		stays(run(rom, 3, { 0, SELECT }), 3, "select alone");
		stays(run(rom, 3, { static_cast<byte>(RIGHT | SELECT), 0 }), 3, "select held from before");
		stays(run(rom, 3, SELECT_RIGHT, {}, 0, false, 4), 3, "inside a building");

		// trunk's next door gone: mist is entered from branch's previous door instead
		auto game{ stock_game() };
		game.m_chunks[1].m_screens[3].m_doors.erase(game.m_chunks[1].m_screens[3].m_doors.begin());
		game.m_chunks[1].m_screens[4].m_doors.clear();
		auto doors{ stock };
		install(doors, "AtlasDevNewGameWarp", false, &game);
		const auto o{ run(doors, 1, SELECT_RIGHT) };
		require(o.warped && o.stage == 2 && o.screen == 31 && o.pos == 0xa7, "mist from branch");
		// no way into mist at all
		game.m_chunks[5].m_screens[3].m_doors.clear();
		refused(stock, "AtlasDevNewGameWarp", &game);

		auto pad2{ stock };
		install(pad2, "AtlasDevNewGameWarp pad=2");
		warps(run(pad2, 5, { 0, 0, UP }), 0, "pad 2 up");
		warps(run(pad2, 0, { 0, 0, DOWN }), 5, "pad 2 down");
		stays(run(pad2, 2, SELECT_RIGHT), 2, "pad 1 with pad=2");

		auto gated{ stock };
		install(gated, "AtlasDevNewGameWarp flag=24 quest=7");
		stays(run(gated, 0, SELECT_RIGHT, { 24 }), 0, "flag set, quest clear");
		stays(run(gated, 0, SELECT_RIGHT, {}, 0x80), 0, "quest set, flag clear");
		warps(run(gated, 0, SELECT_RIGHT, { 24 }, 0x80), 1, "both set");

		auto sram{ stock };
		install(sram, "AtlasDevNewGameWarp sram=true", true);
		warps(run(sram, 2, SELECT_RIGHT, {}, 0, true), 3, "sram");

		auto edited{ stock };
		edited[klib::Asm6502::get_file_offset(15, FOG_CALL)] ^= 0x01;
		refused(edited, "AtlasDevNewGameWarp");
		refused(stock, "AtlasDevNewGameWarp", nullptr);
		std::cout << "atlas_new_game_warp_regression: ok\n";
	}
	catch (const std::exception& e) { std::cerr << "atlas_new_game_warp_regression: " << e.what() << "\n"; return 1; }
	return 0;
}
