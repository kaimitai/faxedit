#include "common/klib/Asm6502.h"
#include "fe/Config.h"
#include "fh/GeneralHack.h"
#include "fh/HackManager.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

// pins install_AtlasDevShadowEuraControl to known bytes for the default, the
// shortest walk, the longest walk with the shortest pause and the first throw
// off, the second throw off with the longest pause, a tuned shape with a
// longer step and the full box, and a flag; the code goes in bank 15 and the
// sites, the step table and the box in bank 14. magic=off runs the stock magic
// hit test on a small 6502, from bank 15 and from sram
namespace {
	constexpr word ORG{ 0xfcce };
	constexpr byte BANK{ 15 };
	constexpr word END{ 0xfff0 };
	constexpr std::size_t ROM_SIZE{ 0x40010 };

	std::vector<byte> from_hex(const std::string& p_hex) {
		std::vector<byte> out;
		for (std::size_t i{ 0 }; i + 1 < p_hex.size(); i += 2)
			out.push_back(static_cast<byte>(std::stoi(p_hex.substr(i, 2), nullptr, 16)));
		return out;
	}

	// shadow eura's routine, $9fe3 to $a092, with its step table at $a064
	const std::string ROUTINE_HEX{
		"2085a8d01fa9069d0403a9009dfc029df4029de402a9149dec02207b862094a8a90a85fa207b86bde4024ab043fef402bdf4022907d038"
		"fefc02bdfc02c90a9005a9009dfc0248c903f004c908d0032077a068a8b964a08d7503a9008d7403209484deec02d008fee402a91e9dec"
		"0260207b86deec02d008fee402a9149dec02600000080808000008080820828cbdfc024c8e8cbddc022901a8b5ba187991a08d8403b5c2"
		"1869108d85034c2da10020" };
	const std::string TABLE_HEX{ "00000808080000080808" };
	const std::string BOX_HEX{ "08002850" };

	struct Region { byte bank; word cpu; const char* hex; };
	struct Shape { const char* spec; std::size_t size; std::vector<Region> regions; };
	// each shape: the free space it takes and every byte it writes
	const std::vector<Shape> SHAPES{
		{ "AtlasDevShadowEuraControl", 0, {
		} },
		{ "AtlasDevShadowEuraControl walk=1", 0, {
			{ 14, 0x9ff9, "01" },
			{ 14, 0xa05f, "01" },
		} },
		{ "AtlasDevShadowEuraControl walk=255 pause=16 fire1=0", 0, {
			{ 14, 0x9ff9, "ff" },
			{ 14, 0xa02b, "ff" },
			{ 14, 0xa04e, "10" },
			{ 14, 0xa05f, "ff" },
		} },
		{ "AtlasDevShadowEuraControl fire2=0 pause=255", 0, {
			{ 14, 0xa02f, "ff" },
			{ 14, 0xa04e, "ff" },
		} },
		{ "AtlasDevShadowEuraControl walk=10 pause=60 fire1=2 fire2=6 step=12 body=1", 0, {
			{ 14, 0x9ff9, "0a" },
			{ 14, 0xa02b, "02" },
			{ 14, 0xa02f, "06" },
			{ 14, 0xa04e, "3c" },
			{ 14, 0xa05f, "0a" },
			{ 14, 0xa066, "0c0c0c" },
			{ 14, 0xa06b, "0c0c0c" },
			{ 14, 0xb33f, "00f83058" },
		} },
		{ "AtlasDevShadowEuraControl flag=12", 0, {
		} },
		{ "AtlasDevShadowEuraControl walk=10 pause=60 fire1=2 fire2=6 step=12 body=1 flag=12", 90, {
			{ 14, 0x9ff8, "4cd4fc" },
			{ 14, 0xa029, "4ce5fc" },
			{ 14, 0xa04d, "4c06fd" },
			{ 14, 0xa05e, "4c17fd" },
			{ 14, 0xa066, "0c0c0c" },
			{ 14, 0xa06b, "0c0c0c" },
			{ 14, 0xb33f, "00f83058" },
			{ 15, 0xfcce, "ad020129106020cefcf004a90ad002a9149dec024cfd9f4820cefcd00b6848c903f00fc9084cfefc6848c902f004c906d0034c32a04c35a020cefcf004a93cd002a91e9dec024c52a020cefcf004a90ad002a9149dec024c63a0" },
		} },
		{ "AtlasDevShadowEuraControl fire1=1 flag=12", 35, {
			{ 14, 0xa029, "4ccefc" },
			{ 15, 0xfcce, "48ad02012910d00b6848c903f00fc9084ce9fc6848c901f004c908d0034c32a04c35a0" },
		} },
		{ "AtlasDevShadowEuraControl fire1=1 pause=255 flag=12", 54, {
			{ 14, 0xa029, "4ccefc" },
			{ 14, 0xa04d, "4cf1fc" },
			{ 15, 0xfcce, "48ad02012910d00b6848c903f00fc9084ce9fc6848c901f004c908d0034c32a04c35a0ad02012910f004a9" },
			{ 15, 0xfcfa, "d002a91e9dec024c52a0" },
		} },
		{ "AtlasDevShadowEuraControl mode=vanilla", 0, {
		} },
	};

	void require(bool c, const std::string& m) { if (!c) throw std::runtime_error(m); }

	// the magic hit test, $8adc to its overlap check at $8afc: the cast type, hidden and empty slot exits, then
	// the category, where only enemies (0) and bosses (7) go on
	constexpr word HIT_TEST{ 0x8adc }, OVERLAP{ 0x8afc }, NO_HIT{ 0x8b72 }, EARLY_OUT{ 0x8ad7 }, HIDDEN{ 0xa8c8 };
	const std::string HIT_HEX{ "adb302c905b0f4ae780320c8a8d0ecbdcc02c9fff0e5a8b944b5f004c907d076" };
	constexpr word CAST_TYPE{ 0x02b3 }, SLOT{ 0x0378 }, ENTITIES{ 0x02cc }, CATEGORIES{ 0xb544 }, FLAG12{ 0x0102 };
	constexpr byte EURA{ 0x33 }, GRIEVE{ 0x32 }, ENEMY{ 0x10 }, NPC{ 0x40 };
	constexpr word CALLER{ 0x0400 };

	struct Cpu {
		std::array<byte, 0x10000> m{};
		byte a{}, x{}, y{}, p{}, sp{ 0xf0 };
		word pc{};

		byte get() { return m[pc++]; }
		word abs() { const byte lo{ get() }; return static_cast<word>(lo | get() << 8); }
		byte nz(byte v) { p = static_cast<byte>((p & ~0x82) | (v == 0 ? 2 : 0) | (v & 0x80)); return v; }
		void cmp(byte r, byte v) { p = static_cast<byte>((p & ~1) | (r >= v)); nz(static_cast<byte>(r - v)); }
		void branch(bool taken) { const auto d{ static_cast<std::int8_t>(get()) }; if (taken) pc = static_cast<word>(pc + d); }
		void push(byte v) { m[0x100 | sp--] = v; }
		byte pull() { return m[0x100 | ++sp]; }

		// only the instructions the test and the hook use; anything else fails the test
		void step() {
			const byte op{ get() };
			switch (op) {
			case 0xa9: a = nz(get()); break;
			case 0xad: a = nz(m[abs()]); break;
			case 0xae: x = nz(m[abs()]); break;
			case 0xbd: a = nz(m[static_cast<word>(abs() + x)]); break;
			case 0xb9: a = nz(m[static_cast<word>(abs() + y)]); break;
			case 0x29: a = nz(a & get()); break;
			case 0xc9: cmp(a, get()); break;
			case 0xc0: cmp(y, get()); break;
			case 0xa8: y = nz(a); break;
			case 0x68: a = nz(pull()); break;
			case 0xf0: branch(p & 2); break;
			case 0xd0: branch(!(p & 2)); break;
			case 0xb0: branch(p & 1); break;
			case 0x20: { const word at{ abs() }; push(static_cast<byte>((pc - 1) >> 8)); push(static_cast<byte>(pc - 1)); pc = at; break; }
			case 0x60: { const byte lo{ pull() }; pc = static_cast<word>((lo | pull() << 8) + 1); break; }
			default: throw std::runtime_error("unexpected opcode");
			}
		}
	};

	// banks 14 and 15, the sram code copied from bank 9 as the boot code does, and stubs: a visible sprite, rts
	// at both exits and a jsr into the test. with p_sram bank 15's free space is blanked, so only sram code runs
	Cpu load(const std::vector<byte>& p_rom, bool p_sram) {
		Cpu c;
		std::copy_n(p_rom.begin() + klib::Asm6502::get_file_offset(14, 0x8000), 0x4000, c.m.begin() + 0x8000);
		std::copy_n(p_rom.begin() + klib::Asm6502::get_file_offset(15, 0xc000), 0x4000, c.m.begin() + 0xc000);
		std::copy_n(p_rom.begin() + klib::Asm6502::get_file_offset(9, 0xa700), 0x200, c.m.begin() + 0x6806);
		if (p_sram)
			std::fill(c.m.begin() + ORG, c.m.begin() + END, byte{ 0 });
		c.m[HIDDEN] = 0xa9; c.m[HIDDEN + 1] = 0x00; c.m[HIDDEN + 2] = 0x60;
		c.m[EARLY_OUT] = 0x60; c.m[NO_HIT] = 0x60;
		c.m[CALLER] = 0x20; c.m[CALLER + 1] = static_cast<byte>(HIT_TEST); c.m[CALLER + 2] = static_cast<byte>(HIT_TEST >> 8);
		c.m[CATEGORIES + EURA] = 7; c.m[CATEGORIES + GRIEVE] = 7; c.m[CATEGORIES + ENEMY] = 0; c.m[CATEGORIES + NPC] = 4;
		return c;
	}

	enum class Hit { Overlap, NoHit };

	// each spell type against slot 5 holding p_entity: it reaches the overlap check with x the slot and one return
	// on the stack, or it is back in the caller with the stack as it was
	Hit cast(const std::vector<byte>& p_rom, byte p_entity, bool p_flag, const std::string& p_what, bool p_sram = false) {
		Hit first{};
		for (byte type{ 0 }; type < 5; ++type) {
			Cpu c{ load(p_rom, p_sram) };
			c.m[CAST_TYPE] = type; c.m[SLOT] = 5; c.m[ENTITIES + 5] = p_entity; c.m[FLAG12] = p_flag ? 0x10 : 0xef;
			c.pc = CALLER;
			for (int steps{ 0 }; c.pc != OVERLAP && c.pc != CALLER + 3; ++steps) {
				require(steps < 100, p_what + ": the hit test does not finish");
				c.step();
			}
			const Hit hit{ c.pc == OVERLAP ? Hit::Overlap : Hit::NoHit };
			require(c.sp == (hit == Hit::Overlap ? 0xee : 0xf0), p_what + ": the stack is not balanced");
			require(c.x == 5, p_what + ": x is not the slot");
			if (type == 0) first = hit;
			require(hit == first, p_what + ": a spell is handled unlike deluge");
		}
		return first;
	}

	void put(std::vector<byte>& rom, byte bank, word cpu, const std::vector<byte>& bytes) {
		const auto off{ klib::Asm6502::get_file_offset(bank, cpu) };
		for (std::size_t i{ 0 }; i < bytes.size(); ++i) rom[off + i] = bytes[i];
	}

	std::vector<byte> vanilla_rom() {
		std::vector<byte> rom(ROM_SIZE, 0xff);
		put(rom, 14, 0x9fe3, from_hex(ROUTINE_HEX));
		put(rom, 14, 0xb33f, from_hex(BOX_HEX));
		put(rom, 14, HIT_TEST, from_hex(HIT_HEX));
		return rom;
	}

	std::size_t install(std::vector<byte>& rom, const std::string& spec) {
		const auto hacks{ fh::filter_general_hacks(BANK, fh::parse_general_hacks(spec)) };
		return fh::HackManager{}.install_general_hacks(fe::Config{}, rom, BANK, ORG, END, hacks, nullptr).bank_used;
	}

	// the us rom's sram code area, and where its image sits in bank 9
	constexpr word SRAM_CODE{ 0x6806 }, SRAM_IMAGE{ 0xa700 };

	// p_spec with sram=true, on a rom with sram support
	std::vector<byte> install_sram(const std::string& p_spec, std::size_t& p_bank_used) {
		auto rom{ vanilla_rom() };
		rom[4] = 16;
		fe::Config config;
		config.load_definitions(EOE_TEST_CONFIG_PATH, "");
		config.set_region("us");
		config.load_config_data(EOE_TEST_CONFIG_PATH, "", rom);
		fh::HackManager manager;
		manager.init_sram_state(config);
		const auto hacks{ fh::filter_general_hacks(BANK, fh::parse_general_hacks(p_spec + " sram=true")) };
		p_bank_used = manager.install_general_hacks(config, rom, BANK, ORG, END, hacks, nullptr).bank_used;
		return rom;
	}

	// the same bytes, except that every address into the code moved from ORG to
	// SRAM_CODE. with p_stock only the bytes the hack wrote can hold one
	bool moved(const byte* p_plain, const byte* p_sram, std::size_t p_count, std::size_t p_size,
		const byte* p_stock = nullptr) {
		std::size_t i{ 0 };
		while (i < p_count) {
			if (i + 1 < p_count && (!p_stock || p_plain[i] != p_stock[i] || p_plain[i + 1] != p_stock[i + 1])) {
				const int from{ p_plain[i] | p_plain[i + 1] << 8 }, to{ p_sram[i] | p_sram[i + 1] << 8 };
				if (from >= ORG && from < ORG + static_cast<int>(p_size)) {
					if (to != from - ORG + SRAM_CODE)
						return false;
					i += 2;
					continue;
				}
			}
			if (p_plain[i] != p_sram[i])
				return false;
			++i;
		}
		return true;
	}
}

int main() {
	try {
		require(ROUTINE_HEX.size() == 0xb0 * 2 && ROUTINE_HEX.substr(0x102, 0x14) == TABLE_HEX,
			"the routine is 176 bytes with the step table at $a064");
		for (const auto& shape : SHAPES) {
			auto rom{ vanilla_rom() };
			const auto n{ install(rom, shape.spec) };
			const std::string spec{ shape.spec };
			require(n == shape.size, spec + ": size " + std::to_string(n));
			auto want{ vanilla_rom() };
			for (const auto& r : shape.regions) {
				const auto bytes{ from_hex(r.hex) };
				const auto off{ klib::Asm6502::get_file_offset(r.bank, r.cpu) };
				for (std::size_t i{ 0 }; i < bytes.size(); ++i) want[off + i] = bytes[i];
			}
			for (std::size_t i{ 0 }; i < rom.size(); ++i)
				require(rom[i] == want[i], spec + ": file offset " + std::to_string(i) + " differs from the expected install");
		}
		{
			const auto pristine{ vanilla_rom() };
			auto rom{ vanilla_rom() };
			require(install(rom, "AtlasDevShadowEuraControl mode=vanilla") == 0, "vanilla installs nothing");
			require(rom == pristine, "vanilla leaves the rom byte identical");
		}
		{
			const auto pristine{ vanilla_rom() };
			for (const char* bad : { "AtlasDevShadowEuraControl walk=0", "AtlasDevShadowEuraControl walk=256",
				"AtlasDevShadowEuraControl pause=15", "AtlasDevShadowEuraControl pause=256",
				"AtlasDevShadowEuraControl fire1=10", "AtlasDevShadowEuraControl fire2=10",
				"AtlasDevShadowEuraControl step=0", "AtlasDevShadowEuraControl step=17",
				"AtlasDevShadowEuraControl body=2", "AtlasDevShadowEuraControl flag=248",
				"AtlasDevShadowEuraControl mode=on", "AtlasDevShadowEuraControl speed=3",
				"AtlasDevShadowEuraControl mode=vanilla walk=0" }) {
				auto rom{ vanilla_rom() };
				bool threw{ false };
				try { install(rom, bad); } catch (const std::exception&) { threw = true; }
				require(threw, std::string("must refuse: ") + bad);
				require(rom == pristine, std::string("refusal must not write: ") + bad);
			}
		}
		{
			auto rom{ vanilla_rom() };
			rom[klib::Asm6502::get_file_offset(14, 0xa02a)] ^= 0x01;
			const auto before{ rom };
			bool threw{ false };
			try { install(rom, "AtlasDevShadowEuraControl"); } catch (const std::exception&) { threw = true; }
			require(threw && rom == before, "a non vanilla fire site is refused and nothing is written");
		}
		{
			auto rom{ vanilla_rom() };
			put(rom, 14, 0xa05e, { 0x4c, 0x00, 0x90 });   // something else owns the site
			bool threw{ false };
			try { install(rom, "AtlasDevShadowEuraControl"); } catch (const std::exception&) { threw = true; }
			require(threw, "a site patched by something else is refused");
		}
		{
			auto rom{ vanilla_rom() };
			rom[klib::Asm6502::get_file_offset(14, 0xa066)] = 0x07;   // a step table someone else changed
			const auto before{ rom };
			bool threw{ false };
			try { install(rom, "AtlasDevShadowEuraControl step=12"); } catch (const std::exception&) { threw = true; }
			require(threw && rom == before, "a changed step table is refused with step set and nothing is written");
		}
		{
			auto rom{ vanilla_rom() };
			rom[klib::Asm6502::get_file_offset(14, 0xb33f)] = 0x05;   // a box someone else changed
			const auto before{ rom };
			bool threw{ false };
			try { install(rom, "AtlasDevShadowEuraControl body=1"); } catch (const std::exception&) { threw = true; }
			require(threw && rom == before, "a changed box is refused with body=1 and nothing is written");
		}
		{
			auto rom{ vanilla_rom() };
			rom[klib::Asm6502::get_file_offset(15, 0xfcd0)] = 0x00;   // bank 15 space already used
			const auto before{ rom };
			bool threw{ false };
			try { install(rom, "AtlasDevShadowEuraControl walk=10 pause=60 fire1=2 fire2=6 step=12 body=1 flag=12"); } catch (const std::exception&) { threw = true; }
			require(threw && rom == before, "used bank 15 space is refused and nothing is written");
		}
		// sram=true puts the same code in the sram code area, and the hooks jump there
		for (const auto& shape : SHAPES) {
			auto plain{ vanilla_rom() };
			const auto size{ install(plain, shape.spec) };
			if (size == 0)
				continue;
			std::size_t bank_used{ 0 };
			const auto sram{ install_sram(shape.spec, bank_used) };
			const auto stock{ vanilla_rom() };
			const std::string spec{ shape.spec };
			const auto code{ klib::Asm6502::get_file_offset(BANK, ORG) };
			const auto image{ klib::Asm6502::get_file_offset(9, SRAM_IMAGE) };
			const auto bank14{ klib::Asm6502::get_file_offset(14, 0x8000) };
			require(moved(&plain[code], &sram[image], size, size), spec + ": the sram code differs");
			// the bank keeps only the copier for the sram code
			require(bank_used < size, spec + ": the bank cursor moved");
			require(std::equal(&sram[code + bank_used], &sram[code + size], &stock[code + bank_used]), spec + ": code left in the bank");
			require(moved(&plain[bank14], &sram[bank14], 0x4000, size, &stock[bank14]), spec + ": a hook does not jump to the sram code");
		}
		{
			// the stock test lets every spell reach shadow eura
			const auto rom{ vanilla_rom() };
			require(cast(rom, EURA, false, "stock eura") == Hit::Overlap, "stock: eura is not hit by magic");
		}
		{
			auto rom{ vanilla_rom() };
			install(rom, "AtlasDevShadowEuraControl magic=off");
			require(cast(rom, EURA, false, "magic=off eura") == Hit::NoHit, "magic=off: a spell reaches eura");
			require(cast(rom, GRIEVE, false, "magic=off grieve") == Hit::Overlap, "magic=off: king grieve is no longer hit");
			require(cast(rom, ENEMY, false, "magic=off enemy") == Hit::Overlap, "magic=off: an enemy is no longer hit");
			require(cast(rom, NPC, false, "magic=off npc") == Hit::NoHit, "magic=off: a townsperson is hit");
		}
		{
			auto rom{ vanilla_rom() };
			install(rom, "AtlasDevShadowEuraControl magic=off flag=12");
			require(cast(rom, EURA, true, "flag set eura") == Hit::NoHit, "flag set: a spell reaches eura");
			require(cast(rom, EURA, false, "flag clear eura") == Hit::Overlap, "flag clear: eura is not hit");
			require(cast(rom, GRIEVE, true, "flag set grieve") == Hit::Overlap, "flag set: king grieve is no longer hit");
		}
		{
			// with three hooks or more the flag test is a shared routine
			auto rom{ vanilla_rom() };
			install(rom, "AtlasDevShadowEuraControl walk=10 pause=60 magic=off flag=12");
			require(cast(rom, EURA, true, "shared flag set eura") == Hit::NoHit, "shared flag set: a spell reaches eura");
			require(cast(rom, EURA, false, "shared flag clear eura") == Hit::Overlap, "shared flag clear: eura is not hit");
		}
		{
			std::size_t bank_used{ 0 };
			const auto rom{ install_sram("AtlasDevShadowEuraControl magic=off flag=12", bank_used) };
			require(cast(rom, EURA, true, "sram eura", true) == Hit::NoHit, "sram: a spell reaches eura");
			require(cast(rom, EURA, false, "sram flag clear eura", true) == Hit::Overlap, "sram flag clear: eura is not hit");
			require(cast(rom, GRIEVE, true, "sram grieve", true) == Hit::Overlap, "sram: king grieve is no longer hit");
		}
		{
			auto rom{ vanilla_rom() };
			rom[klib::Asm6502::get_file_offset(14, 0x8af4)] = 0x45;   // a category load someone else moved
			bool threw{ false };
			try { install(rom, "AtlasDevShadowEuraControl magic=off"); } catch (const std::exception&) { threw = true; }
			require(threw, "a changed hit test is refused with magic=off");
			install(rom, "AtlasDevShadowEuraControl walk=10");
		}
		{
			auto rom{ vanilla_rom() };
			bool threw{ false };
			try { install(rom, "AtlasDevShadowEuraControl magic=none"); } catch (const std::exception&) { threw = true; }
			require(threw, "magic must be on or off");
		}
		std::cout << "atlas_shadow_eura_control_regression: ok\n";
	}
	catch (const std::exception& e) { std::cerr << "atlas_shadow_eura_control_regression: " << e.what() << "\n"; return 1; }
	return 0;
}
