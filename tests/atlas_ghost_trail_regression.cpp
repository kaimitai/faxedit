#include "common/klib/Asm6502.h"
#include "fe/Config.h"
#include "fe/nes_constants.h"
#include "fh/AtlasDevFrameScheduler.h"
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

// runs the AtlasDevFrameScheduler tick with AtlasDevGhostTrail and
// AtlasDevTownsfolkPanic on a small 6502, frame after frame, with the
// engine's side played by the test: every frame parks all OAM entries,
// draws the hero into entries 1 to 4 and 33 to 36 and sets the slot
// cursor. the ghost entries are checked against a model of the trail
// each frame, and the marks and walker speeds against the panic's rule.
// bank 15 and the sram code area both run.
namespace {
	constexpr word ORG{ 0xfcce };
	constexpr std::size_t ROM_SIZE{ 0x40010 };
	constexpr word TICK{ 0xc9af }, TICK_END{ 0xc9b4 };
	constexpr word LAG{ 0x04f7 }, CNT_LO{ 0x04db }, SLOT0{ 0x04d8 };
	constexpr word OAM{ 0x0700 };
	constexpr byte HERO_ATTR{ 0x40 };
	constexpr word SRAM_CODE{ 0x6806 }, SRAM_BACKING{ 0xa700 };
	constexpr word TYPE_TABLE{ 0xb544 };

	void require(bool c, const std::string& m) { if (!c) throw std::runtime_error(m); }

	std::vector<byte> from_hex(const std::string& p_hex) {
		std::vector<byte> out;
		for (std::size_t i{ 0 }; i + 1 < p_hex.size(); i += 2)
			out.push_back(static_cast<byte>(std::stoi(p_hex.substr(i, 2), nullptr, 16)));
		return out;
	}

	// Sprites_Reset $cb53, Sprites_IncNextSpriteSlot $f228, and the head of
	// Sprites_HasBoss $eff8 with its type table operand, as in every retail rom
	const std::string RESET_HEX{
		"a000843384348435843884378439842 5a55a301be625a8b996cb8d0007a97f8d0107a9238d0207b998cb8d0307a004a9f0"
		"990007c8c8c8c8d0f7a51c29804980851c" };
	const std::string NEXT_SLOT_HEX{ "a525492085252920d00ae625a525c9209002e639" };
	const std::string HAS_BOSS_HEX{ "a207bccc02b944b5c907d0" };

	void put(std::vector<byte>& rom, byte bank, word cpu, const std::vector<byte>& bytes) {
		std::copy(bytes.begin(), bytes.end(), rom.begin() + klib::Asm6502::get_file_offset(bank, cpu));
	}

	std::string unspaced(std::string s) { s.erase(std::remove(s.begin(), s.end(), ' '), s.end()); return s; }

	std::vector<byte> vanilla_rom() {
		std::vector<byte> rom(ROM_SIZE, 0xff);
		rom[0] = 'N'; rom[1] = 'E'; rom[2] = 'S'; rom[3] = 0x1a;
		rom[4] = fe::nc::VANILLA_BANK_COUNT; rom[5] = 0; rom[6] = 0x10;
		put(rom, 15, 0xc9af, { 0xa9, 0x07, 0x8d, 0x14, 0x40 });
		put(rom, 15, 0xc9de, { 0x8d, 0x01, 0x20, 0xa5, 0x5a });
		put(rom, 15, 0xcb53, from_hex(unspaced(RESET_HEX)));
		put(rom, 15, 0xf228, from_hex(NEXT_SLOT_HEX));
		put(rom, 15, 0xeff8, from_hex(HAS_BOSS_HEX));
		// type table: enemies 0, npcs $34 to $45 are type 2, a boss at $32
		std::vector<byte> types(101, 0x00);
		for (std::size_t id{ 0x34 }; id <= 0x45; ++id) types[id] = 0x02;
		types[0x32] = 0x07;
		put(rom, 14, TYPE_TABLE, types);
		return rom;
	}

	fe::Config us_config(const std::vector<byte>& rom) {
		fe::Config config;
		config.load_definitions(EOE_TEST_CONFIG_PATH, "");
		config.set_region("us");
		config.load_config_data(EOE_TEST_CONFIG_PATH, "", rom);
		return config;
	}

	std::size_t install(std::vector<byte>& rom, const std::string& spec, bool sram = false, word org = ORG) {
		const auto hacks{ fh::filter_general_hacks(15, fh::parse_general_hacks(spec)) };
		fh::HackManager manager;
		if (!sram) return manager.install_general_hacks(fe::Config{}, rom, 15, org, 0xfff0, hacks, nullptr).bank_used;
		const auto config{ us_config(rom) };
		manager.init_sram_state(config);
		return manager.install_general_hacks(config, rom, 15, org, 0xfff0, hacks, nullptr).bank_used;
	}

	void refused(const std::vector<byte>& rom, const std::string& spec, word org = ORG) {
		auto copy{ rom };
		bool threw{ false };
		try { install(copy, spec, false, org); } catch (const std::exception&) { threw = true; }
		require(threw, "accepted: " + spec);
	}

	struct Cpu {
		std::array<byte, 0x10000> m{};
		byte a{}, x{}, y{}, sp{ 0xfd };
		bool c{}, z{}, n{}, v{};
		word pc{};
		unsigned cycles{};

		byte get() { return m[pc++]; }
		word abs() { const byte lo{ get() }; return static_cast<word>(lo | get() << 8); }
		byte nz(byte r) { z = r == 0; n = (r & 0x80) != 0; return r; }
		void push(byte b) { m[0x100 | sp--] = b; }
		byte pull() { return m[0x100 | ++sp]; }
		void branch(bool taken) { const auto d{ static_cast<std::int8_t>(get()) }; cycles += 2; if (taken) { pc = static_cast<word>(pc + d); ++cycles; } }
		void compare(byte r, byte val) { c = r >= val; nz(static_cast<byte>(r - val)); }
		void adc(byte val) {
			const unsigned sum{ static_cast<unsigned>(a) + val + (c ? 1 : 0) };
			v = (~(a ^ val) & (a ^ sum) & 0x80) != 0;
			c = sum > 0xff; a = nz(static_cast<byte>(sum));
		}
		void sbc(byte val) { adc(static_cast<byte>(~val)); }

		void step() {
			const word at{ pc };
			const byte op{ get() };
			word t{};
			switch (op) {
			case 0xa9: a = nz(get()); cycles += 2; break;
			case 0xa5: a = nz(m[get()]); cycles += 3; break;
			case 0xb5: a = nz(m[static_cast<byte>(get() + x)]); cycles += 4; break;
			case 0xad: a = nz(m[abs()]); cycles += 4; break;
			case 0xbd: a = nz(m[static_cast<word>(abs() + x)]); cycles += 4; break;
			case 0xb9: a = nz(m[static_cast<word>(abs() + y)]); cycles += 4; break;
			case 0xa2: x = nz(get()); cycles += 2; break;
			case 0xa0: y = nz(get()); cycles += 2; break;
			case 0x85: m[get()] = a; cycles += 3; break;
			case 0x8d: m[abs()] = a; cycles += 4; break;
			case 0x9d: m[static_cast<word>(abs() + x)] = a; cycles += 5; break;
			case 0x99: m[static_cast<word>(abs() + y)] = a; cycles += 5; break;
			case 0x05: a = nz(a | m[get()]); cycles += 3; break;
			case 0x0d: a = nz(a | m[abs()]); cycles += 4; break;
			case 0x09: a = nz(a | get()); cycles += 2; break;
			case 0x45: a = nz(a ^ m[get()]); cycles += 3; break;
			case 0x49: a = nz(a ^ get()); cycles += 2; break;
			case 0x29: a = nz(a & get()); cycles += 2; break;
			case 0x69: adc(get()); cycles += 2; break;
			case 0x6d: adc(m[abs()]); cycles += 4; break;
			case 0xe9: sbc(get()); cycles += 2; break;
			case 0xed: sbc(m[abs()]); cycles += 4; break;
			case 0xfd: sbc(m[static_cast<word>(abs() + x)]); cycles += 4; break;
			case 0xc9: compare(a, get()); cycles += 2; break;
			case 0xc0: compare(y, get()); cycles += 2; break;
			case 0x4a: c = (a & 1) != 0; a = nz(static_cast<byte>(a >> 1)); cycles += 2; break;
			case 0x0a: c = (a & 0x80) != 0; a = nz(static_cast<byte>(a << 1)); cycles += 2; break;
			case 0xee: t = abs(); m[t] = nz(static_cast<byte>(m[t] + 1)); cycles += 6; break;
			case 0xce: t = abs(); m[t] = nz(static_cast<byte>(m[t] - 1)); cycles += 6; break;
			case 0x38: c = true; cycles += 2; break;
			case 0x18: c = false; cycles += 2; break;
			case 0xc8: y = nz(static_cast<byte>(y + 1)); cycles += 2; break;
			case 0x88: y = nz(static_cast<byte>(y - 1)); cycles += 2; break;
			case 0xca: x = nz(static_cast<byte>(x - 1)); cycles += 2; break;
			case 0xaa: x = nz(a); cycles += 2; break;
			case 0xa8: y = nz(a); cycles += 2; break;
			case 0xba: x = nz(sp); cycles += 2; break;
			case 0x48: push(a); cycles += 3; break;
			case 0x68: a = nz(pull()); cycles += 4; break;
			case 0xea: cycles += 2; break;
			case 0xf0: branch(z); break;
			case 0xd0: branch(!z); break;
			case 0x30: branch(n); break;
			case 0x10: branch(!n); break;
			case 0xb0: branch(c); break;
			case 0x90: branch(!c); break;
			case 0x4c: pc = abs(); cycles += 3; break;
			case 0x20: t = abs(); push(static_cast<byte>((pc - 1) >> 8)); push(static_cast<byte>(pc - 1)); pc = t; cycles += 6; break;
			case 0x60: { const byte lo{ pull() }; pc = static_cast<word>((lo | pull() << 8) + 1); cycles += 6; break; }
			default: throw std::runtime_error(std::format("unexpected opcode ${:02x} at ${:04x}", op, at));
			}
		}

		// one scheduler tick, from the hook at $c9af to the instruction after it
		unsigned tick() {
			cycles = 0;
			sp = 0xfd;
			pc = TICK;
			for (int steps{ 0 }; pc != TICK_END; ++steps) {
				require(steps < 5000, "the tick does not end");
				step();
			}
			require(sp == 0xfd, "the stack is not balanced");
			return cycles;
		}
	};

	Cpu load(const std::vector<byte>& rom, bool sram) {
		Cpu c;
		std::copy_n(rom.begin() + klib::Asm6502::get_file_offset(15, 0xc000), 0x4000, c.m.begin() + 0xc000);
		if (sram)
			std::copy_n(rom.begin() + klib::Asm6502::get_file_offset(9, SRAM_BACKING), 0x400, c.m.begin() + SRAM_CODE);
		return c;
	}

	// the engine's side of a frame: park everything, draw the hero, set the cursor
	struct Frame {
		byte hero_x{ 0x80 }, hero_y{ 0x90 }, cursor{ 0x29 };
		bool hero_drawn{ true };
	};

	void engine(Cpu& c, const Frame& f) {
		for (word e{ 0 }; e < 64; ++e) {
			c.m[OAM + e * 4] = 0xf0;
			c.m[OAM + e * 4 + 1] = static_cast<byte>(0xa0 + e);   // stale bytes the park leaves
			c.m[OAM + e * 4 + 2] = static_cast<byte>(e & 3);
			c.m[OAM + e * 4 + 3] = static_cast<byte>(e * 3);
		}
		c.m[0x9e] = f.hero_x;
		c.m[0x25] = f.cursor;
		// a hero that blinks out leaves his entries to a monster in palette 1
		for (word row{ 0 }; row < 4; ++row)
			for (word half{ 0 }; half < 2; ++half) {
				const word e{ static_cast<word>(1 + row + half * 32) };
				c.m[OAM + e * 4] = static_cast<byte>(f.hero_y + 0x20 + row * 8);
				c.m[OAM + e * 4 + 1] = static_cast<byte>(row * 2 + half);
				c.m[OAM + e * 4 + 2] = f.hero_drawn ? HERO_ATTR : byte{ 0x01 };
				c.m[OAM + e * 4 + 3] = static_cast<byte>(f.hero_x + half * 8);
			}
	}

	// the trail's rule, from the docs
	struct Trail {
		int lag_shift{ 3 }, spread{ 2 };
		byte lag{ 0 };
		// the ghost's X offset this frame, 0 when nothing is drawn
		int step(const Frame& f) {
			const int d{ static_cast<std::int8_t>(static_cast<byte>(f.hero_x - lag)) };
			if (d < -64 || d > 63) { lag = f.hero_x; return 0; }
			const int ease{ d >= 0 ? (d + (1 << lag_shift) - 1) >> lag_shift : -((-d + (1 << lag_shift) - 1) >> lag_shift) };
			lag = static_cast<byte>(lag + ease);
			if ((f.cursor & 0x1f) >= 24) return 0;
			int d2{ static_cast<std::int8_t>(static_cast<byte>(f.hero_x - lag)) };
			if (spread >= 2) d2 = std::clamp(d2, -(0x7f >> spread), 0x7f >> spread);
			const int dx{ static_cast<std::int8_t>(static_cast<byte>(d2 << spread)) };
			if (dx == 0 || !f.hero_drawn) return dx == 0 ? 0 : 0x100;
			for (int col : { int{ f.hero_x }, f.hero_x + 8 }) {
				const int at{ (col & 0xff) - dx };
				if (at < 0 || at > 0xff) return 0;
			}
			return dx;
		}
	};

	// entries 56 to 63 must be the hero shifted by dx, or all parked
	void expect_ghost(const Cpu& c, int dx, byte palette, const std::string& what) {
		for (word row{ 0 }; row < 4; ++row)
			for (word half{ 0 }; half < 2; ++half) {
				const word hero{ static_cast<word>(OAM + (1 + row + half * 32) * 4) };
				const word ghost{ static_cast<word>(OAM + (56 + row + half * 4) * 4) };
				if (dx == 0 || dx == 0x100) {
					require(c.m[ghost] == 0xf0, what + ": a ghost entry is drawn");
					continue;
				}
				require(c.m[ghost] == c.m[hero], what + ": ghost Y");
				require(c.m[ghost + 1] == c.m[hero + 1], what + ": ghost tile");
				require(c.m[ghost + 2] == (HERO_ATTR | palette), what + ": ghost attributes");
				require(c.m[ghost + 3] == static_cast<byte>(c.m[hero + 3] - dx), what + std::format(": ghost X {} want {}",
					c.m[ghost + 3], static_cast<byte>(c.m[hero + 3] - dx)));
			}
	}

	// a walk: right, a stop, left, a screen change, an edge, a full sprite table
	std::vector<Frame> walk() {
		std::vector<Frame> frames;
		Frame f;
		for (int i{ 0 }; i < 40; ++i) { f.hero_x = static_cast<byte>(f.hero_x + (i % 2 ? 2 : 1)); frames.push_back(f); }
		for (int i{ 0 }; i < 40; ++i) frames.push_back(f);
		for (int i{ 0 }; i < 50; ++i) { f.hero_x = static_cast<byte>(f.hero_x - 2); frames.push_back(f); }
		f.hero_x = static_cast<byte>(f.hero_x + 50); frames.push_back(f);   // a jump the clamp must cut
		for (int i{ 0 }; i < 4; ++i) frames.push_back(f);
		f.hero_x = static_cast<byte>(f.hero_x - 50); frames.push_back(f);
		for (int i{ 0 }; i < 4; ++i) frames.push_back(f);
		f.hero_x = 0xf0; frames.push_back(f);        // a screen change
		for (int i{ 0 }; i < 20; ++i) { f.hero_x = static_cast<byte>(f.hero_x - 3); frames.push_back(f); }
		for (int i{ 0 }; i < 20; ++i) { f.hero_x = static_cast<byte>(f.hero_x + 3); frames.push_back(f); }
		f.cursor = 0x18; for (int i{ 0 }; i < 6; ++i) { f.hero_x = static_cast<byte>(f.hero_x - 2); frames.push_back(f); }
		f.cursor = 0x37; for (int i{ 0 }; i < 6; ++i) { f.hero_x = static_cast<byte>(f.hero_x - 2); frames.push_back(f); }
		f.hero_drawn = false; for (int i{ 0 }; i < 4; ++i) { f.hero_x = static_cast<byte>(f.hero_x + 2); frames.push_back(f); }
		f.hero_drawn = true;
		f.hero_x = 0x06; frames.push_back(f);
		for (int i{ 0 }; i < 12; ++i) { f.hero_x = static_cast<byte>(f.hero_x + 2); frames.push_back(f); }
		return frames;
	}

	unsigned run_walk(Cpu& c, Trail model, byte palette, const std::string& what, unsigned& drawn) {
		unsigned worst{ 0 };
		drawn = 0;
		int n{ 0 };
		for (const auto& f : walk()) {
			engine(c, f);
			worst = std::max(worst, c.tick());
			const int dx{ model.step(f) };
			require(c.m[LAG] == model.lag, std::format("{}: frame {}: lag {} want {}", what, n, c.m[LAG], model.lag));
			expect_ghost(c, dx, palette, std::format("{}: frame {}", what, n));
			if (dx != 0 && dx != 0x100) ++drawn;
			++n;
		}
		return worst;
	}

	// eight entity slots for the panic
	struct Entity { byte id, ops, x, y; };
	const std::array<Entity, 8> STREET{ {
		{ 0x34, 0x04, 0x30, 0x90 },     // walking man
		{ 0xff, 0x00, 0x00, 0x00 },     // empty
		{ 0x47, 0x00, 0x60, 0x80 },     // zozura, a monster
		{ 0x45, 0xff, 0x70, 0x90 },     // a townsperson the engine draws nothing for
		{ 0x3d, 0x15, 0x90, 0x88 },     // smoking man
		{ 0x33, 0x00, 0xa0, 0x80 },     // one below the npcs
		{ 0x46, 0x00, 0xb0, 0x80 },     // one above
		{ 0x44, 0x80, 0xc0, 0x90 },     // walking woman
	} };

	void place_street(Cpu& c) {
		for (std::size_t i{ 0 }; i < 8; ++i) {
			c.m[0x02cc + i] = STREET[i].id;
			c.m[0x02d4 + i] = STREET[i].ops;
			c.m[0xba + i] = STREET[i].x;
			c.m[0xc2 + i] = STREET[i].y;
			c.m[0x02ec + i] = 0xc0;
			c.m[0x02f4 + i] = 0x00;
		}
	}

	bool npc(byte id) { return id >= 0x34 && id <= 0x45; }

	// walker speed on every npc and only on them; marks over the drawn ones, slot 7 first
	void expect_panic(const Cpu& c, bool on, bool marks, word speed, byte tile, byte palette, byte bounce, const std::string& what) {
		std::size_t k{ 0 };
		for (int i{ 7 }; i >= 0; --i) {
			const bool hit{ on && npc(STREET[i].id) };
			const word want{ hit && speed != 0 ? speed : word{ 0x00c0 } };
			require(c.m[0x02ec + i] == (want & 0xff) && c.m[0x02f4 + i] == (want >> 8),
				std::format("{}: slot {} speed {:02x}.{:02x}", what, i, c.m[0x02f4 + i], c.m[0x02ec + i]));
			if (!hit || !marks || STREET[i].ops == 0xff || k == 4)
				continue;
			const word e{ static_cast<word>(OAM + (52 + k) * 4) };
			const byte up{ (c.m[CNT_LO] & 0x08) ? bounce : byte{ 0 } };
			require(c.m[e] == static_cast<byte>(STREET[i].y + 22 - up), std::format("{}: mark {} Y {}", what, k, c.m[e]));
			require(c.m[e + 1] == tile && c.m[e + 2] == palette, what + ": mark tile or palette");
			require(c.m[e + 3] == static_cast<byte>(STREET[i].x + 4), what + ": mark X");
			++k;
		}
		for (; k < 4; ++k)
			require(c.m[OAM + (52 + k) * 4] == 0xf0, std::format("{}: mark entry {} is drawn", what, 52 + k));
	}

	void run_panic(Cpu& c, bool expect_on, word speed, byte tile, byte palette, byte bounce, const std::string& what) {
		Frame f;
		int ghosts{ 0 };
		for (int i{ 0 }; i < 24; ++i) {
			place_street(c);
			f.hero_x = static_cast<byte>(f.hero_x + 2);
			f.cursor = i < 20 ? 0x2a : 0x14;            // the last frames leave no room for marks
			engine(c, f);
			c.tick();
			expect_panic(c, expect_on, f.cursor == 0x2a, speed, tile, palette, bounce, std::format("{}: frame {}", what, i));
			if (c.m[OAM + 56 * 4] != 0xf0) ++ghosts;
		}
		// the panic must also run on the frames the ghost is drawn
		require(!expect_on || ghosts > 12, std::format("{}: the ghost was drawn on only {} frames", what, ghosts));
	}
}

int main() {
	try {
		const auto pristine{ vanilla_rom() };
		for (const bool sram : { false, true }) {
			const std::string where{ sram ? "sram" : "bank 15" };
			const std::string tail{ sram ? " sram=true" : "" };
			{
				auto rom{ pristine };
				install(rom, "AtlasDevFrameScheduler\nAtlasDevGhostTrail" + tail, sram);
				Cpu c{ load(rom, sram) };
				unsigned drawn{};
				const unsigned worst{ run_walk(c, Trail{}, 2, where, drawn) };
				require(drawn > 60, where + std::format(": the ghost was drawn on only {} frames", drawn));
				std::cout << where << ": trail alone, worst tick " << worst << " cycles\n";
			}
			{
				auto rom{ pristine };
				install(rom, "AtlasDevFrameScheduler\nAtlasDevGhostTrail palette=1 lag=2 spread=3" + tail, sram);
				Cpu c{ load(rom, sram) };
				unsigned drawn{};
				run_walk(c, Trail{ 2, 3 }, 1, where + ", lag=2 spread=3", drawn);
				require(drawn > 60, where + ": lag=2 spread=3 drew too little");
			}
			{
				// flag 12 is bit 4 of $0102; the trail stops while it is clear, lag and all
				auto rom{ pristine };
				install(rom, "AtlasDevFrameScheduler\nAtlasDevGhostTrail flag=12" + tail, sram);
				Cpu c{ load(rom, sram) };
				c.m[0x0102] = 0xef;
				for (const auto& f : walk()) {
					engine(c, f); c.tick();
					expect_ghost(c, 0, 2, where + ", flag clear");
					require(c.m[LAG] == 0, where + ": the lag moved with the flag clear");
				}
				c.m[0x0102] = 0x10;
				unsigned drawn{};
				run_walk(c, Trail{}, 2, where + ", flag set", drawn);
				require(drawn > 60, where + ": flag set drew too little");
			}
			{
				// armed=0 takes no slot; AtlasDevArmRole 1 1 puts kind 1 in any slot
				auto rom{ pristine };
				install(rom, "AtlasDevFrameScheduler\nAtlasDevGhostTrail armed=0" + tail, sram);
				Cpu c{ load(rom, sram) };
				for (const auto& f : walk()) { engine(c, f); c.tick(); expect_ghost(c, 0, 2, where + ", dormant"); }
				for (const word slot : { word{ 0x04d8 }, word{ 0x04d9 }, word{ 0x04da } }) {
					Cpu armed{ load(rom, sram) };
					armed.m[0x04de] = 0x01;
					armed.m[0x04d8] = 0x02;            // another role, which the trail ignores
					armed.m[slot] = 0x01;
					unsigned drawn{};
					run_walk(armed, Trail{}, 2, std::format("{}, armed in ${:04x}", where, slot), drawn);
					require(drawn > 60, where + ": armed at runtime drew too little");
				}
			}
			{
				auto rom{ pristine };
				install(rom, "AtlasDevFrameScheduler\nAtlasDevGhostTrail\nAtlasDevTownsfolkPanic" + tail, sram);
				Cpu c{ load(rom, sram) };
				unsigned drawn{};
				const unsigned worst{ run_walk(c, Trail{}, 2, where + ", with the panic", drawn) };
				std::cout << where << ": trail and panic, worst tick on the walk " << worst << " cycles\n";
				Cpu street{ load(rom, sram) };
				run_panic(street, true, 0x0180, 0x75, 3, 2, where + ", panic");
				// the panic rides the trail: none when the trail is switched off
				Cpu off{ load(rom, sram) };
				off.m[0x04de] = 0x01;
				off.m[SLOT0] = 0x00;
				run_panic(off, false, 0x0180, 0x75, 3, 2, where + ", trail off");
			}
			{
				auto rom{ pristine };
				install(rom, "AtlasDevFrameScheduler\nAtlasDevGhostTrail\nAtlasDevTownsfolkPanic flag=30 speed=$0240 tile=$73 palette=1 bounce=0" + tail, sram);
				Cpu c{ load(rom, sram) };
				c.m[0x0104] = 0xbf;
				run_panic(c, false, 0x0240, 0x73, 1, 0, where + ", panic flag clear");
				c.m[0x0104] = 0x40;
				run_panic(c, true, 0x0240, 0x73, 1, 0, where + ", panic flag set");
				rom = pristine;
				install(rom, "AtlasDevFrameScheduler\nAtlasDevGhostTrail\nAtlasDevTownsfolkPanic speed=0 bounce=4" + tail, sram);
				c = load(rom, sram);
				run_panic(c, true, 0, 0x75, 3, 4, where + ", marks only");
			}
		}
		{
			// five drawn townsfolk get four marks
			auto rom{ pristine };
			install(rom, "AtlasDevFrameScheduler\nAtlasDevGhostTrail\nAtlasDevTownsfolkPanic");
			Cpu c{ load(rom, false) };
			Frame f;
			unsigned crowd{ 0 };
			for (int n{ 0 }; n < 30; ++n) {
				place_street(c);
				for (std::size_t i{ 0 }; i < 8; ++i) { c.m[0x02cc + i] = static_cast<byte>(0x34 + i); c.m[0x02d4 + i] = 0x00; }
				f.hero_x = static_cast<byte>(f.hero_x + 2);
				engine(c, f);
				crowd = std::max(crowd, c.tick());
				for (word e{ 52 }; e < 56; ++e)
					require(c.m[OAM + e * 4] != 0xf0, "a crowd fills all four marks");
				for (std::size_t i{ 0 }; i < 8; ++i)
					require(c.m[0x02f4 + i] == 0x01 && c.m[0x02ec + i] == 0x80, "a crowd all panics");
				require(c.m[OAM + 56 * 4 + 1] != 0x75, "a fifth mark lands on the ghost");
			}
			require(c.m[OAM + 56 * 4] != 0xf0, "the crowd frames draw the ghost");
			std::cout << "trail and panic, eight townsfolk, worst tick " << crowd << " cycles\n";
		}

		// refusals
		{
			auto scheduled{ pristine };
			install(scheduled, "AtlasDevFrameScheduler");
			refused(pristine, "AtlasDevFrameScheduler\nAtlasDevGhostTrail lag=5");
			refused(pristine, "AtlasDevFrameScheduler\nAtlasDevTownsfolkPanic");
			refused(pristine, "AtlasDevGhostTrail");
			{
				auto rom{ pristine };
				rom[klib::Asm6502::get_file_offset(15, 0xf228)] ^= 0x01;
				refused(rom, "AtlasDevFrameScheduler\nAtlasDevGhostTrail");
			}
			{
				auto rom{ pristine };
				rom[klib::Asm6502::get_file_offset(14, TYPE_TABLE + 0x3c)] = 0x00;   // a gap in the npc run
				refused(rom, "AtlasDevFrameScheduler\nAtlasDevGhostTrail\nAtlasDevTownsfolkPanic");
			}
			{
				// a claimed PRE vector, and a full arm table unless armed=0
				auto rom{ scheduled };
				const auto base{ klib::Asm6502::get_file_offset(15, ORG) };
				rom[base + fh::afs::OFF_PRE1] = 0x00;
				refused(rom, "AtlasDevGhostTrail", ORG + 156);
				rom = scheduled;
				for (std::size_t i{ 0 }; i < 3; ++i) rom[base + fh::afs::OFF_ARM0 + i] = static_cast<byte>(2 + i);
				refused(rom, "AtlasDevGhostTrail", ORG + 156);
				install(rom, "AtlasDevGhostTrail armed=0", false, ORG + 156);
			}
		}
		std::cout << "atlas_ghost_trail_regression: ok\n";
		return 0;
	}
	catch (const std::exception& ex) {
		std::cerr << "atlas_ghost_trail_regression: " << ex.what() << '\n';
		return 1;
	}
}
