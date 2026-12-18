#include "common/klib/Asm6502.h"
#include "fe/Config.h"
#include "fh/GeneralHack.h"
#include "fh/HackManager.h"
#include <algorithm>
#include <array>
#include <format>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

// installs AtlasDevShieldFront on an authored instruction fixture, then runs
// the helper and the stock slot routine at $f228 to see where the shield and
// the body land in the sprite table.
namespace {
	using Asm = klib::Asm6502;
	constexpr word SHIELD{ 0xb982 }, SLOT_ROUTINE{ 0xf228 }, ORIGIN{ 0xbf00 };
	constexpr std::array<word, 5> SITES{ 0xdb56, 0xdbb5, 0xdbd3, 0xdc02, 0xdc5c };

	void require(bool ok, const std::string& message) {
		if (!ok) throw std::runtime_error(message);
	}
	void put(std::vector<byte>& rom, byte bank, word addr, const std::string& hex) {
		for (std::size_t i{ 0 }; i < hex.size(); i += 2)
			rom.at(Asm::get_file_offset(bank, addr) + i / 2) = byte(std::stoul(hex.substr(i, 2), nullptr, 16));
	}
	std::vector<byte> fixture() {
		std::vector<byte> rom(0x40010, 0xff); std::fill_n(rom.begin(), 16, 0);
		rom[0] = 'N'; rom[1] = 'E'; rom[2] = 'S'; rom[3] = 0x1a; rom[4] = 16; rom[6] = 0x11;
		put(rom, 14, SHIELD, "adc703104dadbf033048c903");
		put(rom, 15, SLOT_ROUTINE, "a525492085252920d00ae625a525c9209002e63960");
		// shield, body, weapon
		for (const word site : SITES) put(rom, 15, site, "2082b920eeeb20d6b7");
		return rom;
	}
	std::size_t install(std::vector<byte>& rom, const std::string& spec = "AtlasDevShieldFront",
		word origin = ORIGIN, std::size_t end = 0xc000, byte bank = 14) {
		return fh::HackManager{}.install_general_hacks(fe::Config{}, rom, bank, origin, end,
			fh::parse_general_hacks(spec), nullptr).bank_used;
	}
	void reject(std::vector<byte> rom, const std::string& spec = "AtlasDevShieldFront",
		word origin = ORIGIN, std::size_t end = 0xc000, byte bank = 14) {
		const auto before{ rom }; bool threw{ false };
		try { install(rom, spec, origin, end, bank); } catch (const std::exception&) { threw = true; }
		require(threw, "invalid install accepted: " + spec);
		require(rom == before, "failed install changed ROM");
	}

	// the slot byte at $25: bit 5 is the half, the low five bits the entry
	struct Machine {
		const std::vector<byte>& rom;
		std::array<byte, 0x100> zp{};
		std::vector<byte> shield, body;   // the slot byte of every tile drawn
		unsigned shield_tiles{ 2 };       // how many tiles one shield frame draws

		byte at(word pc) const { return rom.at(Asm::get_file_offset(pc >= 0xc000 ? 15 : 14, pc)); }
		// the tile draw at $f0fe: once the table is full ($39) a tile is neither
		// drawn nor given an entry
		void draw(std::vector<byte>& into, unsigned tiles) {
			for (unsigned i{ 0 }; i < tiles && zp[0x39] == 0; ++i) { into.push_back(zp[0x25]); call(SLOT_ROUTINE); }
		}
		void call(word pc) {
			std::vector<word> stack; std::vector<byte> pushed; byte a{}; bool carry{}, zero{};
			const auto next = [&]() { return at(pc++); };
			const auto address = [&]() { const word lo{ next() }; return word(lo | (word(next()) << 8)); };
			const auto branch = [&](bool take) {
				const auto delta{ static_cast<signed char>(next()) }; if (take) pc = word(pc + delta);
			};
			for (unsigned steps{ 0 }; steps < 200; ++steps) {
				if (pc == SHIELD) {
					// nothing during a dialogue or without a shield
					draw(shield, shield_tiles);
					if (stack.empty()) return;
					pc = stack.back(); stack.pop_back(); continue;
				}
				switch (next()) {
				case 0x20: { const word to{ address() }; stack.push_back(pc); pc = to; break; }
				case 0x4c: pc = address(); break;
				case 0x60: if (stack.empty()) return; pc = stack.back(); stack.pop_back(); break;
				case 0xa5: a = zp[next()]; break;
				case 0x85: zp[next()] = a; break;
				case 0x49: a ^= next(); break;
				case 0x45: a ^= zp[next()]; zero = a == 0; break;
				case 0x48: pushed.push_back(a); break;
				case 0x68: a = pushed.back(); pushed.pop_back(); zero = a == 0; break;
				case 0xf0: branch(zero); break;
				case 0x29: a &= next(); zero = a == 0; break;
				case 0xe6: ++zp[next()]; break;
				case 0xc9: { const auto v{ next() }; carry = a >= v; zero = a == v; break; }
				case 0xd0: branch(!zero); break;
				case 0x90: branch(!carry); break;
				default: throw std::runtime_error(std::format("unexpected instruction before ${:04x}", pc));
				}
			}
			throw std::runtime_error("the helper did not return");
		}
		// how many entries were handed out before this one: the halves take turns
		static unsigned turn(byte slot) { return 2u * (slot & 0x1f) + ((slot & 0x20) ? 1u : 0u); }
		// place in the drawing order when the given half goes first
		static unsigned place(byte slot, byte first_half) {
			return ((slot & 0x20) == first_half ? 0u : 32u) + (slot & 0x1f);
		}
		// is every shield tile in front of every body tile, whichever half goes first
		bool shield_in_front() const {
			for (const byte first : { byte(0x00), byte(0x20) })
				for (std::size_t tile{ 0 }; tile < shield_tiles; ++tile) {
					unsigned front{ 64 };
					for (std::size_t i{ tile }; i < shield.size(); i += shield_tiles) front = std::min(front, place(shield[i], first));
					for (const byte b : body) if (place(b, first) < front) return false;
				}
			return true;
		}
	};

	Machine frame(const std::vector<byte>& rom, word shield_call, byte start, unsigned body_tiles, unsigned shield_tiles = 2) {
		Machine m{ rom }; m.shield_tiles = shield_tiles; m.zp[0x25] = start;
		m.call(shield_call);
		m.draw(m.body, body_tiles);
		return m;
	}

	void test() {
		const auto pristine{ fixture() };
		// stock: with the head row one tile short, the torso passes in front
		// of the shield on every other frame
		{
			bool flickers{ false };
			for (unsigned tiles{ 1 }; tiles <= 8; ++tiles)
				flickers = flickers || !frame(pristine, SHIELD, 1, tiles).shield_in_front();
			require(flickers, "the stock order was expected to flicker");
		}
		for (const word origin : { ORIGIN, word(0xbfeb) }) {
			auto rom{ fixture() };
			require(install(rom, "AtlasDevShieldFront", origin) == 21, "wrong allocation");
			const auto off{ Asm::get_file_offset(14, origin) };
			const std::array<byte, 21> want{ 0xa5, 0x25, 0x48, 0x20, 0x82, 0xb9, 0x68, 0x45, 0x25, 0xf0, 0x07,
				0x29, 0x20, 0xd0, 0x03, 0x20, 0x28, 0xf2, 0x4c, 0x82, 0xb9 };
			require(std::equal(want.begin(), want.end(), rom.begin() + off), "wrong helper");
			for (std::size_t i{ 0 }; i < rom.size(); ++i) {
				bool owned{ i >= off && i < off + want.size() };
				for (const word site : SITES) {
					const auto s{ Asm::get_file_offset(15, site) };
					owned = owned || (i >= s && i < s + 3);
				}
				if (!owned) require(rom[i] == pristine[i], "write outside owned spans");
			}
			for (const word site : SITES) {
				const auto s{ Asm::get_file_offset(15, site) };
				require(rom[s] == 0x20 && rom[s + 1] == byte(origin) && rom[s + 2] == byte(origin >> 8), "wrong hook");
			}
			// any shield shape and any body size, from either half, up to the
			// end of the table and past it
			for (const byte start : { byte(0x00), byte(0x01), byte(0x21), byte(0x0a), byte(0x2a), byte(0x14),
				byte(0x1c), byte(0x3c), byte(0x1d), byte(0x3d), byte(0x1e), byte(0x3e), byte(0x1f), byte(0x3f) })
				for (unsigned shield_tiles{ 1 }; shield_tiles <= 6; ++shield_tiles)
					for (unsigned tiles{ 0 }; tiles <= 16; ++tiles) {
						// one entry is skipped after an even shield, none after an odd one
						const unsigned spent{ 2 * shield_tiles + (shield_tiles % 2 == 0 ? 1u : 0u) + tiles };
						const auto m{ frame(rom, origin, start, tiles, shield_tiles) };
						if (Machine::turn(start) + spent >= 64) {
							// the table fills: the helper returns, the game is told, no
							// entry is used twice, and what was drawn is still in order
							const unsigned left{ 64 - Machine::turn(start) };
							require(m.zp[0x39] != 0, "a full table is not reported");
							require(m.shield.size() + m.body.size() <= left, "more tiles than entries left");
							auto all{ m.shield }; all.insert(all.end(), m.body.begin(), m.body.end());
							std::sort(all.begin(), all.end());
							require(std::adjacent_find(all.begin(), all.end()) == all.end(), "full table: two tiles share an entry");
							require(m.shield_in_front(), std::format("full table, shield of {} tiles, body of {} tiles from slot ${:02x}: the body passes in front",
								shield_tiles, tiles, start));
							continue;
						}
						require(m.shield.size() == 2 * shield_tiles, "the shield is drawn twice");
						for (unsigned i{ 0 }; i < shield_tiles; ++i)
							require((m.shield[i] ^ m.shield[i + shield_tiles]) & 0x20, "each shield tile has a copy in each half");
						require(m.shield_in_front(), std::format("shield of {} tiles, body of {} tiles from slot ${:02x}: the body passes in front",
							shield_tiles, tiles, start));
						require(Machine::turn(m.zp[0x25]) - Machine::turn(start) == spent, "wrong number of entries spent");
					}
			// without a shield nothing is spent
			const auto bare{ frame(rom, origin, 1, 8, 0) };
			require(bare.shield.empty() && bare.body.size() == 8 && bare.body[0] == 0x01 && bare.zp[0x25] == 0x05, "no shield: nothing spent");
		}
		for (const std::string spec : { "AtlasDevShieldFront mode=vanilla", "AtlasDevShieldFront sram=true",
			"AtlasDevShieldFront\nAtlasDevShieldFront" }) reject(fixture(), spec);
		for (const word site : SITES) {
			auto rom{ fixture() }; rom[Asm::get_file_offset(15, site) + 1] ^= 1; reject(rom);
		}
		{ auto rom{ fixture() }; rom[Asm::get_file_offset(14, SHIELD) + 4] ^= 1; reject(rom); }
		{ auto rom{ fixture() }; rom[Asm::get_file_offset(15, SLOT_ROUTINE)] ^= 1; reject(rom); }
		{ auto rom{ fixture() }; rom[Asm::get_file_offset(14, ORIGIN) + 20] = 0; reject(rom); }
		reject(fixture(), "AtlasDevShieldFront", 0xbfec, 0xc000);
	}
}

int main() {
	try {
		test();
		std::cout << "shield front regression passed\n"; return 0;
	} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
