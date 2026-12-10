#include "common/klib/Asm6502.h"
#include "fe/Config.h"
#include "fh/HackManager.h"

#include <array>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

// runs AtlasDevIfInventoryFull on a small 6502 with the us tables
namespace {
	constexpr word ORIGIN{ 0xad00 };

	void require(bool p_condition, const std::string& p_message) {
		if (!p_condition)
			throw std::runtime_error(p_message);
	}

	void put(std::vector<byte>& p_rom, byte p_bank, word p_cpu, const std::vector<byte>& p_bytes) {
		std::copy(p_bytes.begin(), p_bytes.end(), p_rom.begin() + klib::Asm6502::get_file_offset(p_bank, p_cpu));
	}

	struct Cpu {
		std::array<byte, 0x10000> m{};
		byte a{}, x{}, p{}, sp{ 0xff };
		word pc{ ORIGIN };

		byte get() { return m[pc++]; }
		word abs() { const byte lo{ get() }; return static_cast<word>(lo | get() << 8); }
		void flags(byte v) { p = static_cast<byte>((p & ~0x82) | (v == 0 ? 2 : 0) | (v & 0x80)); }
		void cmp(byte v) { p = static_cast<byte>((p & ~1) | (a >= v ? 1 : 0)); flags(static_cast<byte>(a - v)); }
		void branch(bool p_taken) { const auto d{ static_cast<signed char>(get()) }; if (p_taken) pc = static_cast<word>(pc + d); }

		void step() {
			const byte op{ get() };
			if (op == 0xa5) { a = m[get()]; flags(a); }
			else if (op == 0xa2) { x = get(); flags(x); }
			else if (op == 0xbd) { a = m[static_cast<word>(abs() + x)]; flags(a); }
			else if (op == 0xc9) cmp(get());
			else if (op == 0xdd) cmp(m[static_cast<word>(abs() + x)]);
			else if (op == 0xaa) { x = a; flags(x); }
			else if (op == 0xca) flags(--x);
			else if (op == 0x4a) { p = static_cast<byte>((p & ~1) | (a & 1)); a >>= 1; flags(a); }
			else if (op == 0x90) branch(!(p & 1));
			else if (op == 0xb0) branch(p & 1);
			else if (op == 0xf0) branch(p & 2);
			else if (op == 0x10) branch(!(p & 0x80));
			else if (op == 0x4c) pc = abs();
			else if (op == 0x20) { const word to{ abs() }; m[0x100 | sp--] = (pc - 1) >> 8; m[0x100 | sp--] = static_cast<byte>(pc - 1); pc = to; }
			else if (op == 0x60) { pc = static_cast<word>(m[0x100 | ++sp] | m[0x100 | ++sp] << 8); ++pc; }
			else throw std::runtime_error("unexpected opcode " + std::to_string(op));
		}
	};

	Cpu g_cpu;
	word g_jump{}, g_skip{};

	void setup() {
		std::vector<byte> rom(0x40010, 0xff);
		put(rom, 12, 0x8277, { 0x00, 0x91 });
		put(rom, 12, 0x8273, { 0x20, 0x91 });
		put(rom, 12, 0x9add, { 0x80, 0x81, 0x82, 0x83, 0x92, 0x8a, 0x93, 0x94 });
		put(rom, 12, 0x847d, { 4, 4, 4, 4, 8, 0, 0, 0 });
		put(rom, 15, 0xf785, { 0x4a, 0x4a, 0x4a, 0x4a, 0x4a, 0x60 });
		put(rom, 12, 0x87a4, { 0xa5, 0x00, 0x60 }); // LoadByte hands out the item from $00

		const fe::Config config(EOE_TEST_CONFIG_PATH, "", rom, "us");
		fh::HackManager{}.apply_script_library(config, rom, klib::Asm6502::get_file_offset(12, ORIGIN),
			{ fh::HackLib::AtlasDevIfInventoryFull }, 24);
		g_jump = static_cast<word>(config.constant("rom_iscripts_jumptonextaddr"));
		g_skip = static_cast<word>(config.constant("rom_iscripts_skipaddrandinvoke"));

		for (unsigned i{ 0 }; i < 0x4000; ++i) {
			g_cpu.m[0x8000 + i] = rom[klib::Asm6502::get_file_offset(12, static_cast<word>(0x8000 + i))];
			g_cpu.m[0xc000 + i] = rom[klib::Asm6502::get_file_offset(15, static_cast<word>(0xc000 + i))];
		}
	}

	// counts for weapons, armor, shields, magic and items
	bool jumps(byte p_item, std::array<byte, 5> p_counts) {
		Cpu cpu{ g_cpu };
		cpu.m[0x00] = p_item;
		for (std::size_t i{ 0 }; i < 5; ++i)
			cpu.m[0x03c2 + i] = p_counts[i];
		cpu.m[0x03c7] = 0xff; // an id from $a0 would read this as a full list
		for (int n{ 0 }; cpu.pc != g_jump && cpu.pc != g_skip; ++n) {
			require(n < 100, "handler never returned");
			cpu.step();
		}
		return cpu.pc == g_jump;
	}
}

int main() try {
	setup();
	require(jumps(0x90, { 0, 0, 0, 0, 8 }), "red potion, items full");
	require(!jumps(0x90, { 4, 4, 4, 4, 7 }), "red potion, one item free");
	require(jumps(0x01, { 4, 0, 0, 0, 0 }), "long sword, weapons full");
	require(!jumps(0x01, { 3, 4, 4, 4, 8 }), "long sword, one weapon free");
	require(jumps(0x62, { 0, 0, 0, 4, 0 }), "magic, magic full");
	require(!jumps(0x80, { 4, 4, 4, 4, 8 }), "a ring is a flag and never fills");
	require(!jumps(0xa0, { 4, 4, 4, 4, 8 }), "an id from $a0 has no list");
	std::cout << "inventory full regression passed\n";
	return 0;
}
catch (const std::exception& ex) {
	std::cerr << ex.what() << '\n';
	return 1;
}
