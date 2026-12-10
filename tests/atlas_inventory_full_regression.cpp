#include "common/klib/Asm6502.h"
#include "fe/Config.h"
#include "fh/HackManager.h"
#include "fi/Opcode.h"

#include <array>
#include <cstdint>
#include <format>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

// runs AtlasDevIfInventoryFull Item Label on a small 6502 with the rom's
// special item ids, category decode and capacities, for every item id and
// every list full or one short. LoadByte is a stub that hands out the item
namespace {
	using Bytes = std::vector<byte>;
	constexpr word ORIGIN{ 0xad00 }, COUNTS{ 0x03c2 };
	constexpr byte ZP_ITEM{ 0x00 };
	constexpr std::array<byte, 8> SPECIAL{ 0x80, 0x81, 0x82, 0x83, 0x92, 0x8a, 0x93, 0x94 };
	constexpr std::array<byte, 5> CAPACITY{ 4, 4, 4, 4, 8 };

	void require(bool c, const std::string& m) { if (!c) throw std::runtime_error(m); }

	std::size_t offset(byte bank, word cpu) { return klib::Asm6502::get_file_offset(bank, cpu); }

	void put(Bytes& rom, byte bank, word cpu, const Bytes& bytes) {
		std::copy(bytes.begin(), bytes.end(), rom.begin() + offset(bank, cpu));
	}

	void put_word(Bytes& rom, word cpu, word value) {
		put(rom, 12, cpu, { static_cast<byte>(value), static_cast<byte>(value >> 8) });
	}

	struct Cpu {
		std::array<byte, 0x10000> m{};
		byte a{}, x{}, p{}, sp{ 0xf0 };
		word pc{};

		byte get() { return m[pc++]; }
		word abs() { const byte lo{ get() }; return static_cast<word>(lo | get() << 8); }
		byte nz(byte v) { p = static_cast<byte>((p & ~0x82) | (v == 0 ? 2 : 0) | (v & 0x80)); return v; }
		void push(byte v) { m[0x100 | sp--] = v; }
		byte pull() { return m[0x100 | ++sp]; }
		void branch(bool taken) { const auto d{ static_cast<std::int8_t>(get()) }; if (taken) pc = static_cast<word>(pc + d); }
		void cmp(byte r, byte v) { p = static_cast<byte>((p & ~1) | (r >= v ? 1 : 0)); nz(static_cast<byte>(r - v)); }

		// only what the handler and the stubs use; anything else fails the test
		void step() {
			const byte op{ get() };
			word at{};
			switch (op) {
			case 0xa5: a = nz(m[get()]); break;
			case 0xa2: x = nz(get()); break;
			case 0xbd: at = abs(); a = nz(m[static_cast<word>(at + x)]); break;
			case 0xc9: cmp(a, get()); break;
			case 0xdd: at = abs(); cmp(a, m[static_cast<word>(at + x)]); break;
			case 0xaa: x = nz(a); break;
			case 0xca: nz(--x); break;
			case 0x4a: p = static_cast<byte>((p & ~1) | (a & 1)); a = nz(a >> 1); break;
			case 0x90: branch(!(p & 1)); break;
			case 0xb0: branch(p & 1); break;
			case 0xf0: branch(p & 2); break;
			case 0x10: branch(!(p & 0x80)); break;
			case 0xea: break;
			case 0x4c: pc = abs(); break;
			case 0x20: at = abs(); push(static_cast<byte>((pc - 1) >> 8)); push(static_cast<byte>(pc - 1)); pc = at; break;
			case 0x60: { const byte lo{ pull() }; pc = static_cast<word>((lo | pull() << 8) + 1); } break;
			default: throw std::runtime_error(std::format("unexpected opcode ${:02x} at ${:04x}", op, pc - 1));
			}
		}
	};

	// steps until the pc reaches one of the continuations
	void run(Cpu& cpu, word jump, word skip) {
		for (int n{}; cpu.pc != jump && cpu.pc != skip; ++n) {
			require(n < 200, "the handler never left");
			cpu.step();
		}
	}

	void test_region(const std::string& region) {
		Bytes rom(0x40010, 0xff);
		put_word(rom, 0x8277, 0x9100);
		put_word(rom, 0x8273, 0x9120);
		const fe::Config config(EOE_TEST_CONFIG_PATH, "", rom, region);
		const auto c{ [&](const char* name) { return static_cast<word>(config.constant(name)); } };

		put(rom, 12, c("rom_item_specialidtable"), Bytes(SPECIAL.begin(), SPECIAL.end()));
		// past the five lists: zero capacities and high counts, so an id from $a0
		// that read a list would see it full
		Bytes capacities(CAPACITY.begin(), CAPACITY.end());
		capacities.insert(capacities.end(), { 0, 0, 0 });
		put(rom, 12, c("rom_inventory_capacities"), capacities);
		put(rom, 15, c("rom_item_decodecategory"), { 0x4a, 0x4a, 0x4a, 0x4a, 0x4a, 0x60 });
		put(rom, 12, c("rom_iscripts_loadbyte"), { 0xa5, ZP_ITEM, 0x60 });

		fh::HackManager{}.apply_script_library(config, rom, offset(12, ORIGIN),
			{ fh::HackLib::AtlasDevIfInventoryFull }, 24);

		const word jump{ c("rom_iscripts_jumptonextaddr") }, skip{ c("rom_iscripts_skipaddrandinvoke") };
		Cpu base;
		for (unsigned i{}; i < 0x4000; ++i) {
			base.m[0x8000 + i] = rom[offset(12, static_cast<word>(0x8000 + i))];
			base.m[0xc000 + i] = rom[offset(15, static_cast<word>(0xc000 + i))];
		}

		for (unsigned item{}; item < 0x100; ++item)
			for (unsigned full_lists{}; full_lists < 32; ++full_lists) {
				Cpu cpu{ base };
				cpu.m[ZP_ITEM] = static_cast<byte>(item);
				for (unsigned k{}; k < 5; ++k)
					cpu.m[COUNTS + k] = static_cast<byte>(CAPACITY[k] - ((full_lists >> k & 1) ? 0 : 1));
				for (unsigned k{ 5 }; k < 8; ++k) cpu.m[COUNTS + k] = 0xff;
				cpu.pc = ORIGIN;
				run(cpu, jump, skip);

				bool special{ false };
				for (byte s : SPECIAL) special = special || s == item;
				const bool expected{ item < 0xa0 && !special && (full_lists >> (item >> 5) & 1) };
				require((cpu.pc == jump) == expected, std::format("{}: item ${:02x}, full lists {:05b}: {}",
					region, item, full_lists, expected ? "no jump" : "jumped"));
				require(cpu.sp == 0xf0, region + ": stack");
			}
	}

	void test_opcode() {
		Bytes rom(0x40010, 0xff);
		const fe::Config config(EOE_TEST_CONFIG_PATH, "", rom, "us");
		auto opcodes{ config.bmap("iscript_opcodes") };
		opcodes[0x18] = "Mnemonic=AtlasDevIfInventoryFull,Impl=AtlasDevIfInventoryFull";
		const auto info{ fi::load_iscript_opcodes_from_config(opcodes, config.str_map("iscript_opcode_impls")) };
		const auto& opcode{ info.opcodes.at(0x18) };
		require(opcode.args.size() == 1 && opcode.flow == fi::Flow::Jump && opcode.size() == 4,
			"opcode shape: Item then Label");
	}
}

int main() {
	try {
		test_opcode();
		test_region("us");
		test_region("jp");
		std::cout << "inventory full regression passed\n";
		return 0;
	} catch (const std::exception& error) {
		std::cerr << error.what() << '\n';
		return 1;
	}
}
