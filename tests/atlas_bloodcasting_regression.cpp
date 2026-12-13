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

// runs the mana payment call in Player_CastMagic on a small 6502, with the us
// rom's bytes for Player_ReduceMP, the mana costs and the start of the health
// setter. Player_SetMP and the bar drawing are stubs, and WaitForInterrupt
// is trapped: each call is a frame, and the ppu mask shadow is logged. what
// is checked is the carry the caster sees, health, mana and the frames shown
namespace {
	constexpr word ORG{ 0xfcdd };
	constexpr std::size_t ROM_SIZE{ 0x40010 };
	constexpr word PAYMENT{ 0xba79 }, PAYMENT_END{ 0xba7c }, REDUCE{ 0xc0c3 }, COSTS{ 0xb7a9 }, WAIT{ 0xca2e },
		SETHP_US{ 0xfa75 }, SETHP_JP{ 0xfb3d };
	constexpr word FLAGS{ 0x0101 }, SELECTED{ 0x03c0 }, MANA{ 0x039a }, HP{ 0x0431 }, FRACTION{ 0x0432 };
	constexpr byte ZP_MASK{ 0x0b }, ZP_COUNTER{ 0x1a };

	// Player_ReduceMP; the jsr Player_SetMP operand is set per rom
	const std::string REDUCE_HEX{ "aec003ad9a0338fda9b790088d9a0320000018603860" };
	// UI_DrawPlayerHPValue up to the store of the health, then an rts for the drawing
	const std::string SETHP_HEX{ "c9519002a9508d99038d3104" "60" };
	const std::string WAIT_HEX{ "a51ac51af0fc60" };

	void require(bool c, const std::string& m) { if (!c) throw std::runtime_error(m); }

	std::vector<byte> from_hex(const std::string& p_hex) {
		std::vector<byte> out;
		for (std::size_t i{ 0 }; i + 1 < p_hex.size(); i += 2)
			out.push_back(static_cast<byte>(std::stoi(p_hex.substr(i, 2), nullptr, 16)));
		return out;
	}

	void put(std::vector<byte>& rom, byte bank, word cpu, const std::vector<byte>& bytes) {
		std::copy(bytes.begin(), bytes.end(), rom.begin() + klib::Asm6502::get_file_offset(bank, cpu));
	}

	std::vector<byte> vanilla_rom(word p_sethp = SETHP_US) {
		std::vector<byte> rom(ROM_SIZE, 0xff);
		rom[4] = 16;
		put(rom, 14, PAYMENT, { 0x20, 0xc3, 0xc0 });
		put(rom, 14, COSTS, { 2, 4, 6, 10, 16 });
		auto reduce{ from_hex(REDUCE_HEX) };
		const word set_mp{ static_cast<word>(p_sethp + 16) };
		reduce[16] = static_cast<byte>(set_mp);
		reduce[17] = static_cast<byte>(set_mp >> 8);
		put(rom, 15, REDUCE, reduce);
		put(rom, 15, p_sethp, from_hex(SETHP_HEX));
		put(rom, 15, set_mp, { 0x60 });
		put(rom, 15, WAIT, from_hex(WAIT_HEX));
		return rom;
	}

	fe::Config config_for(const std::vector<byte>& rom, const std::string& region) {
		fe::Config config;
		config.load_definitions(EOE_TEST_CONFIG_PATH, "");
		config.set_region(region);
		config.load_config_data(EOE_TEST_CONFIG_PATH, "", rom);
		return config;
	}

	std::size_t install(std::vector<byte>& rom, const std::string& spec, bool sram = false,
		const std::string& region = "us") {
		const auto hacks{ fh::filter_general_hacks(15, fh::parse_general_hacks(sram ? spec + " sram=true" : spec)) };
		const auto config{ config_for(rom, region) };
		fh::HackManager manager;
		if (sram) manager.init_sram_state(config);
		return manager.install_general_hacks(config, rom, 15, ORG, 0xfff0, hacks, nullptr).bank_used;
	}

	void refused(const std::vector<byte>& rom, const std::string& spec) {
		auto copy{ rom };
		bool threw{ false };
		try { install(copy, spec); } catch (const std::exception&) { threw = true; }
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
		void adc(byte v) {
			const int sum{ a + v + (p & 1) };
			p = static_cast<byte>((p & ~1) | (sum > 0xff ? 1 : 0));
			a = nz(static_cast<byte>(sum));
		}
		void cmp(byte r, byte v) { p = static_cast<byte>((p & ~1) | (r >= v ? 1 : 0)); nz(static_cast<byte>(r - v)); }
		void rts() { const byte lo{ pull() }; pc = static_cast<word>((lo | pull() << 8) + 1); }

		// only the instructions the hook, the payment and the stubs use; anything else fails the test
		void step() {
			const byte op{ get() };
			word at{};
			switch (op) {
			case 0xa9: a = nz(get()); break;
			case 0xa5: a = nz(m[get()]); break;
			case 0xad: a = nz(m[abs()]); break;
			case 0xbd: at = abs(); a = nz(m[static_cast<word>(at + x)]); break;
			case 0xae: x = nz(m[abs()]); break;
			case 0xa0: y = nz(get()); break;
			case 0x85: m[get()] = a; break;
			case 0x8d: m[abs()] = a; break;
			case 0x29: a = nz(a & get()); break;
			case 0x09: a = nz(a | get()); break;
			case 0x49: a = nz(a ^ get()); break;
			case 0x6d: adc(m[abs()]); break;
			case 0xfd: at = abs(); adc(static_cast<byte>(~m[static_cast<word>(at + x)])); break;
			case 0xc9: cmp(a, get()); break;
			case 0xc5: cmp(a, m[get()]); break;
			case 0x38: p |= 1; break;
			case 0x18: p &= ~1; break;
			case 0x48: push(a); break;
			case 0x68: a = nz(pull()); break;
			case 0x88: nz(--y); break;
			case 0x90: branch(!(p & 1)); break;
			case 0xb0: branch(p & 1); break;
			case 0xd0: branch(!(p & 2)); break;
			case 0xf0: branch(p & 2); break;
			case 0x4c: pc = abs(); break;
			case 0x20: at = abs(); push(static_cast<byte>((pc - 1) >> 8)); push(static_cast<byte>(pc - 1)); pc = at; break;
			case 0x60: rts(); break;
			default: throw std::runtime_error(std::format("unexpected opcode ${:02x} at ${:04x}", op, pc - 1));
			}
		}
	};

	struct Hero { byte spell{ 0 }, mana{ 0 }, hp{ 20 }, mask{ 0x1e }; int flag_set{ -1 }; };

	struct Cast {
		bool paid{};
		byte mana{}, hp{}, fraction{}, mask{};
		std::vector<byte> frames;              // the mask shadow at each frame the cast waited
	};

	Cast cast(const std::vector<byte>& rom, Hero h, bool sram = false) {
		Cpu c;
		std::copy_n(rom.begin() + klib::Asm6502::get_file_offset(14, 0x8000), 0x4000, c.m.begin() + 0x8000);
		std::copy_n(rom.begin() + klib::Asm6502::get_file_offset(15, 0xc000), 0x4000, c.m.begin() + 0xc000);
		if (sram) std::copy_n(rom.begin() + klib::Asm6502::get_file_offset(9, 0xa700), 0x200, c.m.begin() + 0x6806);
		if (h.flag_set >= 0) c.m[FLAGS + (h.flag_set >> 3)] |= static_cast<byte>(1 << (h.flag_set & 7));
		c.m[SELECTED] = h.spell; c.m[MANA] = h.mana; c.m[HP] = h.hp; c.m[FRACTION] = 0xab;
		c.m[ZP_MASK] = h.mask; c.m[ZP_COUNTER] = 0x40;
		Cast out;
		c.pc = PAYMENT;
		for (int steps{ 0 }; c.pc != PAYMENT_END; ++steps) {
			require(steps < 2000, "the payment does not return");
			if (c.pc == WAIT) {                // the nmi: shows the mask, bumps the counter
				out.frames.push_back(c.m[ZP_MASK]);
				++c.m[ZP_COUNTER];
				c.rts();
				continue;
			}
			c.step();
		}
		require(c.sp == 0xf0, "the stack after the payment");
		out.paid = !(c.p & 1);
		out.mana = c.m[MANA]; out.hp = c.m[HP]; out.fraction = c.m[FRACTION]; out.mask = c.m[ZP_MASK];
		return out;
	}

	std::string show(const Cast& r) {
		std::string frames;
		for (const byte f : r.frames) frames += std::format(" {:02x}", f);
		return std::format("{} mp{} hp{} mask{:02x} frames{}", r.paid ? "paid" : "refused", r.mana, r.hp,
			r.mask, frames.empty() ? " -" : frames);
	}

	void expect(const Cast& r, const std::string& p_want, const std::string& p_what) {
		require(r.fraction == 0xab, p_what + ": the fraction changed");
		require(show(r) == p_want, std::format("{}: {}, not {}", p_what, show(r), p_want));
	}

	// six red frames then the mask restored
	std::string flash(byte p_mask, byte p_during, int p_frames = 6) {
		std::string s;
		for (int i{ 0 }; i < p_frames; ++i) s += std::format(" {:02x}", p_during);
		return s + std::format(" {:02x}", p_mask);
	}
}

int main() {
	try {
		const auto stock{ vanilla_rom() };
		expect(cast(stock, { .spell = 0, .mana = 5 }), "paid mp3 hp20 mask1e frames -", "stock: paid in mana");
		expect(cast(stock, { .spell = 0, .mana = 1 }), "refused mp1 hp20 mask1e frames -", "stock: short of mana");
		{
			auto rom{ stock };
			install(rom, "AtlasDevBloodcasting");
			expect(cast(rom, { .spell = 0, .mana = 5 }), "paid mp3 hp20 mask1e frames -", "enough mana: stock");
			expect(cast(rom, { .spell = 4, .mana = 16 }), "paid mp0 hp20 mask1e frames -", "the exact mana: stock");
			expect(cast(rom, { .spell = 0, .mana = 1 }), "paid mp1 hp16 mask1e frames" + flash(0x1e, 0x3e),
				"short of mana: twice the mana cost in health");
			expect(cast(rom, { .spell = 4, .mana = 15, .hp = 40 }), "paid mp15 hp8 mask1e frames" + flash(0x1e, 0x3e),
				"tilte: 32");
			expect(cast(rom, { .spell = 2, .mana = 0, .hp = 13 }), "paid mp0 hp1 mask1e frames" + flash(0x1e, 0x3e),
				"down to the last point");
			expect(cast(rom, { .spell = 2, .mana = 0, .hp = 12 }), "refused mp0 hp12 mask1e frames -",
				"the last point is kept");
			expect(cast(rom, { .spell = 3, .mana = 9, .hp = 3 }), "refused mp9 hp3 mask1e frames -", "too little health");
			expect(cast(rom, { .spell = 1, .mana = 3, .hp = 80, .mask = 0x9e }),
				"paid mp3 hp72 mask9e frames" + flash(0x9e, 0x3e), "the mask's own emphasis comes back");
		}
		{
			auto rom{ stock };
			install(rom, "AtlasDevBloodcasting cost=1 death=0 tilte=79 flash=2");
			expect(cast(rom, { .spell = 1, .mana = 0 }), "paid mp0 hp19 mask1e frames" + flash(0x1e, 0x3e, 2), "cost=1");
			expect(cast(rom, { .spell = 3, .mana = 0, .hp = 80 }), "refused mp0 hp80 mask1e frames -",
				"death=0: never with health");
			expect(cast(rom, { .spell = 4, .mana = 0, .hp = 80 }), "paid mp0 hp1 mask1e frames" + flash(0x1e, 0x3e, 2),
				"tilte=79");
		}
		{
			auto rom{ stock };
			install(rom, "AtlasDevBloodcasting flash=0");
			expect(cast(rom, { .spell = 0, .mana = 1 }), "paid mp1 hp16 mask1e frames -", "flash=0: no frames");
		}
		{
			auto rom{ stock };
			install(rom, "AtlasDevBloodcasting emphasis=$80");
			expect(cast(rom, { .spell = 0, .mana = 1 }), "paid mp1 hp16 mask1e frames" + flash(0x1e, 0x9e), "emphasis=$80");
		}
		{
			auto rom{ stock };
			install(rom, "AtlasDevBloodcasting", false, "eu");
			expect(cast(rom, { .spell = 0, .mana = 1 }), "paid mp1 hp16 mask1e frames" + flash(0x1e, 0x5e),
				"eu: red is the $40 bit");
		}
		{
			auto rom{ stock };
			install(rom, "AtlasDevBloodcasting flag=44");
			expect(cast(rom, { .spell = 0, .mana = 1, .flag_set = 44 }), "paid mp1 hp16 mask1e frames" + flash(0x1e, 0x3e),
				"flag set");
			expect(cast(rom, { .spell = 0, .mana = 1, .flag_set = 45 }), "refused mp1 hp20 mask1e frames -",
				"the next flag: stock");
			expect(cast(rom, { .spell = 0, .mana = 5, .flag_set = 45 }), "paid mp3 hp20 mask1e frames -",
				"flag clear, enough mana: stock");
		}
		{
			auto rom{ stock };
			install(rom, "AtlasDevBloodcasting", true);
			expect(cast(rom, { .spell = 0, .mana = 1 }, true), "paid mp1 hp16 mask1e frames" + flash(0x1e, 0x3e), "sram");
		}
		{
			auto jp{ vanilla_rom(SETHP_JP) };
			install(jp, "AtlasDevBloodcasting", false, "jp");
			expect(cast(jp, { .spell = 0, .mana = 1 }), "paid mp1 hp16 mask1e frames" + flash(0x1e, 0x3e),
				"jp: the health setter read from the payment");
		}
		refused(stock, "AtlasDevBloodcasting cost=80");
		refused(stock, "AtlasDevBloodcasting deluge=0 thunder=0 fire=0 death=0 tilte=0");
		{
			auto other{ stock };
			put(other, 14, PAYMENT, { 0x20, 0x00, 0xc0 });      // the cast calls something else
			refused(other, "AtlasDevBloodcasting");
		}
		{
			auto other{ stock };
			put(other, 15, static_cast<word>(SETHP_US + 1), { 0x64 });      // the health setter is not where it was read
			refused(other, "AtlasDevBloodcasting");
		}
		std::cout << "atlas bloodcasting regression passed\n";
		return 0;
	}
	catch (const std::exception& e) {
		std::cerr << e.what() << '\n';
		return 1;
	}
}
