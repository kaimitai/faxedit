#include "common/klib/Asm6502.h"
#include "fe/Config.h"
#include "fh/GeneralHack.h"
#include "fh/HackManager.h"
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
	using Asm = klib::Asm6502;
	void require(bool ok, const std::string& message) {
		if (!ok) throw std::runtime_error(message);
	}
	void put(std::vector<byte>& rom, word addr, const std::string& hex) {
		for (std::size_t i{ 0 }; i < hex.size(); i += 2)
			rom.at(Asm::get_file_offset(15, addr) + i / 2) =
				static_cast<byte>(std::stoul(hex.substr(i, 2), nullptr, 16));
	}
	std::vector<byte> fixture() {
		// instruction-only queue fixture; no cartridge data is needed.
		std::vector<byte> rom(0x40010, 0xff);
		std::fill_n(rom.begin(), 16, 0);
		rom[0] = 'N'; rom[1] = 'E'; rom[2] = 'S'; rom[3] = 0x1a;
		rom[4] = 16; rom[6] = 0x11;
		put(rom, 0xcf5b, "a9d08522a9068521");
		put(rom, 0xcf63, "a61fe420f04aa50a29fba8bd00051006297fc8c8c8c88c0020bd0005297fa8e8bd00058d0620e8bd00058d0620e8981865228522");
		put(rom, 0xcf97, "bd0005e88d072088d0f6");
		put(rom, 0xcfa1, "861fc621f00cbc000588c0f9b004a52230b0a9008d06208d062060");
		put(rom, 0xc9af, "a9078d1440"); put(rom, 0xc9de, "8d0120a55a");
		return rom;
	}
	std::size_t install(std::vector<byte>& rom, const std::string& spec = "AtlasDevPpuDrainUnroll",
		word origin = 0xfcce, std::size_t end = 0xffe0, byte bank = 15) {
		return fh::HackManager{}.install_general_hacks(fe::Config{}, rom, bank, origin, end,
			fh::parse_general_hacks(spec), nullptr).bank_used;
	}
	void reject(std::vector<byte> rom, const std::string& spec = "AtlasDevPpuDrainUnroll",
		word origin = 0xfcce, std::size_t end = 0xffe0, byte bank = 15) {
		const auto before{ rom }; bool threw{ false };
		try { install(rom, spec, origin, end, bank); }
		catch (const std::exception&) { threw = true; }
		require(threw, "invalid install accepted: " + spec);
		require(before == rom, "rejected install changed ROM");
	}
	// execute the emitted copier and check every queue read and PPU write.
	void run(const std::vector<byte>& rom, word origin, byte x, byte y) {
		byte a{ 0 }; bool carry{ false }, zero{ false }; word pc{ origin };
		const unsigned count{ y ? unsigned(y) : 256 }, start{ x };
		unsigned writes{ 0 }, reads{ 0 }, steps{ 0 };
		const auto next = [&]() { return rom.at(Asm::get_file_offset(15, pc++)); };
		const auto address = [&]() { const word lo{ next() }; return word(lo | (word(next()) << 8)); };
		const auto nz = [&](byte value) { zero = value == 0; return value; };
		const auto branch = [&](bool take) {
			const auto delta{ static_cast<signed char>(next()) };
			if (take) pc = static_cast<word>(pc + delta);
		};
		while (pc != 0xcfa1 && ++steps < 10000) {
			switch (next()) {
			case 0xc0: { const auto v{ next() }; carry = y >= v; zero = y == v; break; }
			case 0xe0: { const auto v{ next() }; carry = x >= v; zero = x == v; break; }
			case 0x90: branch(!carry); break;
			case 0xb0: branch(carry); break;
			case 0xd0: branch(!zero); break;
			case 0xf0: branch(zero); break;
			case 0xbd: {
				const auto addr{ address() + x };
				require(addr == 0x0500 + ((start + reads) & 255), "out-of-ring or out-of-order read");
				a = nz(static_cast<byte>(addr)); ++reads; break;
			}
			case 0x8d:
				require(address() == 0x2007 && writes < count && a == byte(start + writes), "incorrect PPU output");
				++writes; break;
			case 0xe8: x = nz(byte(x + 1)); break;
			case 0x88: y = nz(byte(y - 1)); break;
			case 0x8a: a = nz(x); break;
			case 0x98: a = nz(y); break;
			case 0xaa: x = nz(a); break;
			case 0xa8: y = nz(a); break;
			case 0x18: carry = false; break;
			case 0x38: carry = true; break;
			case 0x69: { const unsigned v{ a + unsigned(next()) + carry }; a = nz(byte(v)); carry = v > 255; break; }
			case 0xe9: { const int v{ a - int(next()) - !carry }; a = nz(byte(v)); carry = v >= 0; break; }
			case 0x4c: pc = address(); break;
			default: throw std::runtime_error("unexpected copier instruction");
			}
		}
		require(pc == 0xcfa1 && writes == count && reads == count && y == 0
			&& x == byte(start + count), "copier continuation mismatch");
	}
	fe::Config config(const std::vector<byte>& rom, const std::string& region = "us") {
		fe::Config result;
		result.load_definitions(EOE_TEST_CONFIG_PATH, "");
		result.set_region(region);
		result.load_config_data(EOE_TEST_CONFIG_PATH, "", rom);
		return result;
	}
	// the editor's expansion appends banks 16 to 31 and declares 32 banks
	std::vector<byte> expanded(std::vector<byte> rom) {
		rom.resize(0x80010, 0xff);
		rom[4] = 32;
		return rom;
	}
	// an expanded rom gets the same bank 15, in a region that copies it into bank 31
	void test_expanded() {
		auto plain{ fixture() };
		const auto used{ install(plain) };
		auto rom{ expanded(fixture()) };
		const auto before{ rom };
		const auto install_512 = [](std::vector<byte>& r) {
			return fh::HackManager{}.install_general_hacks(config(r, "us-512"), r, 15, 0xfcce, 0xffe0,
				fh::parse_general_hacks("AtlasDevPpuDrainUnroll"), nullptr).bank_used;
		};
		require(install_512(rom) == used, "expanded: space used differs");
		require(std::equal(plain.begin() + 16, plain.end(), rom.begin() + 16), "expanded: bank 0 to 15 differ");
		require(std::equal(rom.begin() + 0x40010, rom.end(), before.begin() + 0x40010),
			"expanded: banks 16 to 31 were written");
		reject(expanded(fixture()));
		auto sixteen{ expanded(fixture()) };
		sixteen[4] = 16;
		const auto unchanged{ sixteen };
		bool threw{ false };
		try { install_512(sixteen); }
		catch (const std::exception&) { threw = true; }
		require(threw && sixteen == unchanged, "expanded: accepted a 512 KiB rom declaring 16 banks");
	}
	// sram=true: the same 131 bytes in the sram code area, on one page
	void test_sram() {
		constexpr word SRAM_CODE{ 0x6806 };
		auto plain{ fixture() }; install(plain, "AtlasDevPpuDrainUnroll", 0xfd00);
		const auto helper{ plain.begin() + Asm::get_file_offset(15, 0xfd00) };
		struct Layout { std::string region; bool expand; byte bank; word backing; };
		// alone it fits the first page. after the 204 byte sprite clear helper
		// it would cross one, so it starts at the next
		for (const Layout& layout : { Layout{ "us", false, 9, 0xa700 }, Layout{ "us-512", true, 27, 0x8000 } }) for (const bool crowded : { false, true }) {
			auto rom{ layout.expand ? expanded(fixture()) : fixture() };
			std::string spec{ "AtlasDevPpuDrainUnroll sram=true budget=64" };
			if (crowded) {
				put(rom, 0xcb47, "a900855a855bf004a9ff855aa0008433843484358438843784398425a55a301be625a8"
					"b996cb8d0007a97f8d0107a9238d0207b998cb8d0307a004a9f0990007c8c8c8c8d0f7a51c29804980851c60");
				spec = "AtlasDevSpriteSpeed mode=clear sram=true\n" + spec;
			}
			const auto cfg{ config(rom, layout.region) };
			fh::HackManager manager;
			manager.init_sram_state(cfg);
			const auto usage{ manager.install_general_hacks(cfg, rom, 15, 0xfcce, 0xffe0,
				fh::filter_general_hacks(15, fh::parse_general_hacks(spec)), nullptr) };
			const std::size_t before{ crowded ? 204u : 0u }, pad{ crowded ? 0x2eu : 0u };
			const word entry{ static_cast<word>(SRAM_CODE + before + pad) };
			require(usage.sram_used == before + pad + 131, "sram=true: sram bytes");
			require((entry & 0xff) + 131 <= 0x100, "sram=true: the helper crosses a page");
			const auto hook{ Asm::get_file_offset(15, 0xcf97) };
			require(rom[hook] == 0x4c && rom[hook + 1] == (entry & 0xff) && rom[hook + 2] == entry / 256,
				"sram=true: the hook does not enter sram");
			const auto image{ rom.begin() + Asm::get_file_offset(layout.bank, static_cast<word>(layout.backing + before)) };
			require(std::all_of(image, image + pad, [](byte value) { return value == 0xea; }), "sram=true: padding");
			require(std::equal(helper, helper + 131, image + pad), "sram=true: helper bytes");
			require(rom[Asm::get_file_offset(15, 0xcf5c)] == byte(0 - 64), "sram=true: threshold");
		}
		reject(fixture(), "AtlasDevPpuDrainUnroll sram=true");
		reject(fixture(), "AtlasDevPpuDrainUnroll bank=9");
	}
	void test() {
		for (const word cursor : { 0xc100, 0xfcce, 0xfd00, 0xfd01, 0xfe80 }) {
			auto rom{ fixture() }; const auto before{ rom };
			const word origin{ static_cast<word>((unsigned(cursor) + 255) & ~255u) };
			require(install(rom, "AtlasDevPpuDrainUnroll", cursor) == origin + 131u - cursor, "padding not allocated");
			const auto hook{ Asm::get_file_offset(15, 0xcf97) };
			require(rom[hook] == 0x4c && rom[hook + 1] == 0 && rom[hook + 2] == origin / 256, "wrong hook");
			for (std::size_t i{ 0 }; i < rom.size(); ++i)
				if (!(i >= hook && i < hook + 10) && !(i >= Asm::get_file_offset(15, origin)
					&& i < Asm::get_file_offset(15, origin) + 131))
					require(rom[i] == before[i], "write outside owned spans");
			for (unsigned x{ 0 }; x < 256; ++x)
				for (unsigned y{ 0 }; y < 256; ++y) run(rom, origin, byte(x), byte(y));
		}
		for (unsigned budget{ 1 }; budget <= 64; ++budget) {
			auto rom{ fixture() }; install(rom, "AtlasDevPpuDrainUnroll budget=" + std::to_string(budget));
			require(rom[Asm::get_file_offset(15, 0xcf5c)] == byte(0 - budget), "wrong threshold");
		}
		for (const std::string value : { "0", "65", "127", "256", "-1", "junk" })
			reject(fixture(), "AtlasDevPpuDrainUnroll budget=" + value);
		reject(fixture(), "AtlasDevPpuDrainUnroll unknown=1");
		reject(fixture(), "AtlasDevPpuDrainUnroll\nAtlasDevPpuDrainUnroll");
		reject(fixture(), "AtlasDevPpuDrainUnroll", 0xfcce, 0xfd82);
		auto exact{ fixture() }; require(install(exact, "AtlasDevPpuDrainUnroll", 0xfcce, 0xfd83) == 181, "exact fit");
		reject(fixture(), "AtlasDevPpuDrainUnroll", 0xff80, 0x10000);
		reject(fixture(), "AtlasDevPpuDrainUnroll", 0x8000, 0xbfff, 14);
		for (const word addr : { 0xcf5b, 0xcf63, 0xcf97, 0xcfa1, 0xfcce, 0xfd00, 0xfd82 }) {
			auto rom{ fixture() }; rom[Asm::get_file_offset(15, addr)] ^= 1; reject(rom);
		}
		for (const byte flags : { 0x10, 0x11, 0x12, 0x13 }) {
			auto rom{ fixture() }; rom[6] = flags; rom[15] = 0xab; install(rom);
		}
		for (const auto [index, value] : { std::pair{0, 0}, {4, 32}, {5, 1}, {6, 0x15}, {7, 0x10} }) {
			auto rom{ fixture() }; rom[index] = byte(value); reject(rom);
		}
		auto short_rom{ fixture() }; short_rom.resize(16); reject(short_rom);
		for (const std::string spec : { "AtlasDevFrameScheduler\nAtlasDevPpuDrainUnroll",
			"AtlasDevPpuDrainUnroll\nAtlasDevFrameScheduler" }) {
			auto rom{ fixture() }; install(rom, spec);
		}
	}
}

int main() {
	try {
		test(); test_expanded(); test_sram();
		std::cout << "ppu drain regression passed\n";
		return 0;
	} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
