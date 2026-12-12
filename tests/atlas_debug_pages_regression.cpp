#include "common/klib/Asm6502.h"
#include "fe/Config.h"
#include "fh/GeneralHack.h"
#include "fh/HackManager.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iterator>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

// runs the pause loop on a small 6502 with install_AtlasDevDebugPages's hook,
// as the us rom has the loop and the queue routines. the frame wait stands in
// for the nmi: it drains the ppu queue into a nametable and hands out the
// buttons. the far call into the window routines is modelled: the window is
// recorded, and its routines clobber the zero page they use. what is checked
// is what reaches the nametable, the sprites, and what the pages give back
// when they close: the window geometry, the sprite y, the zero page, the bank
// and the stack. then the refusals
namespace {
	constexpr word ORG{ 0xfcce }, SENTINEL{ 0xfff0 };
	constexpr word PAUSE_LOOP{ 0xe02b }, PAUSE_BODY{ 0xe031 }, FAR_CALL{ 0xf859 }, UPDATE_ROM_BANK{ 0xcc1a };
	constexpr word WAIT_FRAME{ 0xca25 }, WAIT_CAPACITY{ 0xcfca }, WAIT_EMPTY{ 0xcff4 }, FLIP_RANGES{ 0xcba8 };
	constexpr word OPEN_WINDOW{ 0x8ef1 }, CLOSE_WINDOW{ 0x9002 };
	constexpr byte SELECT{ 0x20 }, START{ 0x10 }, B{ 0x40 };

	void require(bool c, const std::string& m) { if (!c) throw std::runtime_error(m); }

	std::vector<byte> from_hex(const std::string& p_hex) {
		std::vector<byte> out;
		for (std::size_t i{ 0 }; i + 1 < p_hex.size(); i += 2)
			out.push_back(static_cast<byte>(std::stoi(p_hex.substr(i, 2), nullptr, 16)));
		return out;
	}

	void put(std::vector<byte>& rom, byte bank, word cpu, const std::vector<byte>& b) {
		std::copy(b.begin(), b.end(), rom.begin() + klib::Asm6502::get_file_offset(bank, cpu));
	}

	// the hook site and the game code the hack checks and runs, from the us rom;
	// p_rev_a takes the far call of us rev a and eu, which keeps a, x and y in $e2-$e4
	std::vector<byte> vanilla_rom(bool p_rev_a = false) {
		std::vector<byte> rom(0x40010, 0xff);
		const byte header[]{ 'N', 'E', 'S', 0x1a, 16, 0, 0x12, 0 };   // battery bit set
		std::copy(std::begin(header), std::end(header), rom.begin());
		put(rom, 15, PAUSE_LOOP, from_hex("a5192910f0f9a9018d20012025ca20a8cba5192910f0f4a9008d200160"));
		put(rom, 15, FAR_CALL, from_hex(p_rev_a ? "85e286e384e46885ec" : "85de86df84e06885ec"));
		put(rom, 15, FAR_CALL + 0x3e, from_hex(p_rev_a ? "a5e2a6e3a4e460" : "a5dea6dfa4e060"));
		put(rom, 15, FLIP_RANGES, from_hex("a204a084"));
		put(rom, 15, UPDATE_ROM_BANK, from_hex("8e0001a901"));
		put(rom, 15, WAIT_FRAME, from_hex("a9008510a510f0fc60"));
		put(rom, 15, WAIT_CAPACITY, from_hex("20d0cf90fb60"));
		put(rom, 15, WAIT_EMPTY, from_hex("a520c51fd0fa60"));
		put(rom, 15, 0xcfdc, from_hex("4820cacf68a6209d0005e8a5e99d0005e8a5e89d0005e860"));
		put(rom, 15, 0xf804, from_hex("a50d2901090885e9adeb000a0a0a0a26e90a26e90dea0085e860"));
		put(rom, 15, 0xf845, from_hex("9d0005e860"));
		put(rom, 12, OPEN_WINDOW, from_hex("ad080285eaad090285eb"));
		put(rom, 12, CLOSE_WINDOW, from_hex("a9018d0c02"));
		return rom;
	}

	fe::Config config(const std::vector<byte>& rom) {
		fe::Config result;
		result.load_definitions(EOE_TEST_CONFIG_PATH, "");
		result.set_region("us");
		result.load_config_data(EOE_TEST_CONFIG_PATH, "", rom);
		return result;
	}

	std::size_t install(std::vector<byte>& rom, const std::string& spec, bool sram = false) {
		const auto cfg{ config(rom) };
		fh::HackManager m;
		if (sram) m.init_sram_state(cfg);
		const auto all{ fh::parse_general_hacks(spec) };
		m.set_project_hacks(all);
		return m.install_general_hacks(cfg, rom, 15, ORG, 0xffe0, fh::filter_general_hacks(15, all), nullptr).bank_used;
	}

	// p_reason, when given, is part of the message
	void refused(std::vector<byte> rom, const std::string& spec, const std::string& why, const std::string& p_reason = "") {
		bool threw{ false };
		try { install(rom, spec); }
		catch (const std::exception& e) {
			threw = true;
			require(std::string{ e.what() }.find(p_reason) != std::string::npos, why + ": " + e.what());
		}
		require(threw, "must refuse: " + why);
	}

	struct Machine {
		std::array<byte, 0x10000> m{};
		std::array<byte, 0x1000> vram{};      // $2000-$2fff
		byte a{}, x{}, y{}, p{}, sp{ 0xfd };
		word pc{};
		const std::vector<byte>* rom{};
		std::map<int, byte> presses;          // frame -> buttons pressed on it
		int frame{ 0 };
		std::vector<std::array<byte, 4>> opened;
		int closed{ 0 };

		byte get() { return m[pc++]; }
		word abs() { const byte lo{ get() }; return static_cast<word>(lo | get() << 8); }
		byte nz(byte v) { p = static_cast<byte>((p & ~0x82) | (v == 0 ? 2 : 0) | (v & 0x80)); return v; }
		void push(byte v) { m[0x100 | sp--] = v; }
		byte pull() { return m[0x100 | ++sp]; }
		void branch(bool taken) { const auto d{ static_cast<std::int8_t>(get()) }; if (taken) pc = static_cast<word>(pc + d); }
		void compare(byte r, byte v) { p = static_cast<byte>((p & ~1) | (r >= v)); nz(static_cast<byte>(r - v)); }
		void adc(byte v) { const int s{ a + v + (p & 1) }; p = static_cast<byte>((p & ~1) | (s > 0xff)); a = nz(static_cast<byte>(s)); }
		void sbc(byte v) { const int d{ a - v - (1 - (p & 1)) }; p = static_cast<byte>((p & ~1) | (d >= 0)); a = nz(static_cast<byte>(d)); }
		void rts() { const byte lo{ pull() }; pc = static_cast<word>((lo | pull() << 8) + 1); }
		byte asl(byte v) { p = static_cast<byte>((p & ~1) | (v >> 7)); return nz(static_cast<byte>(v << 1)); }
		byte lsr(byte v) { p = static_cast<byte>((p & ~1) | (v & 1)); return nz(static_cast<byte>(v >> 1)); }
		byte rol(byte v) { const byte c{ static_cast<byte>(p & 1) }; p = static_cast<byte>((p & ~1) | (v >> 7)); return nz(static_cast<byte>(v << 1 | c)); }
		word ind_y() { const byte z{ get() }; return static_cast<word>((m[z] | m[static_cast<byte>(z + 1)] << 8) + y); }

		void map_bank(byte bank) {
			std::copy_n(rom->begin() + klib::Asm6502::get_file_offset(bank, 0x8000), 0x4000, m.begin() + 0x8000);
			m[0x0100] = bank;
		}

		// the nmi: drain the queue as len, hi, lo, data; then the buttons of the frame
		void nmi() {
			while (m[0x1f] != m[0x20]) {
				byte r{ m[0x1f] };
				const byte len{ m[0x500 + r++] };
				word at{ static_cast<word>(m[0x500 + r++] << 8) };
				at = static_cast<word>(at | m[0x500 + r++]);
				for (byte i{ 0 }; i < (len & 0x7f); ++i) {
					require(at >= 0x2000 && at < 0x3000, std::format("a queue write at ${:04x}", at));
					vram[at - 0x2000] = m[0x500 + r++];
					at = static_cast<word>(at + ((len & 0x80) ? 32 : 1));
				}
				m[0x1f] = r;
			}
			++frame;
			const auto pressed{ presses.find(frame) };
			m[0x19] = pressed == presses.end() ? 0 : pressed->second;
			m[0x10] = 1;
		}

		// the window routines: the frame and a blank inside are drawn as $ee, the
		// screen behind put back as $bb. they use $e8-$ef, as the game's do
		void window(word p_target) {
			const byte wx{ m[0x208] }, wy{ m[0x209] }, ww{ m[0x20a] }, wh{ m[0x20b] };
			const word base{ static_cast<word>(0x2000 + (m[0x0d] & 1) * 0x400) };
			const bool open{ p_target == OPEN_WINDOW };
			if (open)
				opened.push_back({ wx, wy, ww, wh });
			else
				++closed;
			for (int r{ 0 }; r < wh; ++r)
				for (int c{ 0 }; c < ww; ++c)
					vram[base - 0x2000 + (wy + r) * 32 + wx + c] = open ? 0xee : 0xbb;
			m[0x20c] = open ? 0 : 1;
			for (byte z{ 0xe8 }; z < 0xf0; ++z)
				m[z] = 0x5a;
		}

		void step() {
			if (pc == WAIT_FRAME) { nmi(); rts(); return; }
			// the queue waits span a frame only when there is something to wait for
			if (pc == WAIT_CAPACITY || pc == WAIT_EMPTY) { if (m[0x1f] != m[0x20]) nmi(); rts(); return; }
			if (pc == FLIP_RANGES) { rts(); return; }
			if (pc == UPDATE_ROM_BANK) { map_bank(x); rts(); return; }
			if (pc == FAR_CALL) {
				// jsr far_call / .byte bank / .word target-1: kept registers, own zero page
				const byte lo{ pull() }; const word ret{ static_cast<word>((lo | pull() << 8) + 1) };
				require(m[ret] == 12, "a far call not into bank 12");
				const word target{ static_cast<word>((m[ret + 1] | m[ret + 2] << 8) + 1) };
				require(target == OPEN_WINDOW || target == CLOSE_WINDOW, std::format("a far call to ${:04x}", target));
				const byte kept{ m[FAR_CALL + 1] };   // the rom's own far call: $de or $e2
				m[kept] = a; m[kept + 1] = x; m[kept + 2] = y;
				window(target);
				pc = static_cast<word>(ret + 3);
				return;
			}
			const byte op{ get() };
			word at{};
			switch (op) {
			case 0xa9: a = nz(get()); break;
			case 0xa5: a = nz(m[get()]); break;
			case 0xad: a = nz(m[abs()]); break;
			case 0xbd: a = nz(m[static_cast<word>(abs() + x)]); break;
			case 0xb9: a = nz(m[static_cast<word>(abs() + y)]); break;
			case 0xb1: a = nz(m[ind_y()]); break;
			case 0xa2: x = nz(get()); break;
			case 0xa6: x = nz(m[get()]); break;
			case 0xa0: y = nz(get()); break;
			case 0xbc: y = nz(m[static_cast<word>(abs() + x)]); break;
			case 0x85: m[get()] = a; break;
			case 0x8d: m[abs()] = a; break;
			case 0x9d: m[static_cast<word>(abs() + x)] = a; break;
			case 0x86: m[get()] = x; break;
			case 0x84: m[get()] = y; break;
			case 0x8e: m[abs()] = x; break;
			case 0x48: push(a); break;
			case 0x68: a = nz(pull()); break;
			case 0xaa: x = nz(a); break;
			case 0xa8: y = nz(a); break;
			case 0x8a: a = nz(x); break;
			case 0x98: a = nz(y); break;
			case 0xba: x = nz(sp); break;
			case 0x18: p &= ~1; break;
			case 0x38: p |= 1; break;
			case 0x69: adc(get()); break;
			case 0xe9: sbc(get()); break;
			case 0x29: a = nz(a & get()); break;
			case 0x09: a = nz(a | get()); break;
			case 0x0d: a = nz(a | m[abs()]); break;
			case 0xc9: compare(a, get()); break;
			case 0xc5: compare(a, m[get()]); break;
			case 0xd9: compare(a, m[static_cast<word>(abs() + y)]); break;
			case 0xc0: compare(y, get()); break;
			case 0x0a: a = asl(a); break;
			case 0x4a: a = lsr(a); break;
			case 0x26: at = get(); m[at] = rol(m[at]); break;
			case 0xfe: at = static_cast<word>(abs() + x); nz(++m[at]); break;
			case 0xe8: x = nz(static_cast<byte>(x + 1)); break;
			case 0xca: x = nz(static_cast<byte>(x - 1)); break;
			case 0xc8: y = nz(static_cast<byte>(y + 1)); break;
			case 0x88: y = nz(static_cast<byte>(y - 1)); break;
			case 0xd0: branch(!(p & 2)); break;
			case 0xf0: branch(p & 2); break;
			case 0x90: branch(!(p & 1)); break;
			case 0xb0: branch(p & 1); break;
			case 0x10: branch(!(p & 0x80)); break;
			case 0x4c: pc = abs(); break;
			case 0x20: at = abs(); push(static_cast<byte>((pc - 1) >> 8)); push(static_cast<byte>(pc - 1)); pc = at; break;
			case 0x60: rts(); break;
			case 0xea: break;
			default: throw std::runtime_error(std::format("unexpected opcode ${:02x} at ${:04x}", op, pc - 1));
			}
		}

		// the pause loop from after its start check, until start leaves it or the frame limit
		void run_until(int p_frame) {
			for (long steps{ 0 }; frame < p_frame && pc != SENTINEL + 1; ++steps) {
				require(steps < 20000000, "runaway");
				step();
			}
		}

		// the nametable row, as text, from the window's text column
		std::string row(int p_row, word p_base = 0x2000) const {
			std::string s;
			for (int c{ 3 }; c < 29; ++c) {
				const byte t{ vram[p_base - 0x2000 + p_row * 32 + c] };
				s += t == 0x00 ? ' ' : t == 0x3a ? ':' : t >= 0x10 && t <= 0x29 ? static_cast<char>('A' + t - 0x10) :
					t >= 0x30 && t <= 0x39 ? static_cast<char>('0' + t - 0x30) : t == 0xee ? '.' : '?';
			}
			return s;
		}
	};

	std::string hex(byte v) { return std::format("{:02X}", v); }

	// the pause loop with the hack: bank 3 mapped, sprites, zero page and the window geometry set to known values
	Machine paused(const std::vector<byte>& rom, word sram_image = 0) {
		Machine c;
		c.rom = &rom;
		std::copy_n(rom.begin() + klib::Asm6502::get_file_offset(15, 0xc000), 0x4000, c.m.begin() + 0xc000);
		c.map_bank(3);
		if (sram_image)
			std::copy_n(rom.begin() + klib::Asm6502::get_file_offset(9, 0xa700), 0x1000, c.m.begin() + sram_image);
		for (int i{ 0 }; i < 64; ++i)
			c.m[0x700 + 4 * i] = static_cast<byte>(0x20 + i);
		for (byte z{ 0xde }; z < 0xf0; ++z)
			c.m[z] = static_cast<byte>(z ^ 0x33);
		for (word g{ 0x208 }; g <= 0x20c; ++g)
			c.m[g] = static_cast<byte>(g & 0x0f);
		for (byte s{ 0 }; s < 8; ++s) {
			c.m[0x2cc + s] = static_cast<byte>(0x10 + s);
			c.m[0xba + s] = static_cast<byte>(0xa0 + s);
			c.m[0xc2 + s] = static_cast<byte>(0x3b + s);
			c.m[0x344 + s] = static_cast<byte>(0xc0 + s);
		}
		c.m[0x24] = 0x04; c.m[0x63] = 0x1e; c.m[0x9e] = 0x7f; c.m[0xa1] = 0xb0;
		c.m[0x431] = 0x50; c.m[0x432] = 0x80; c.m[0x39a] = 0x2d;
		c.m[0x392] = 0x56; c.m[0x393] = 0x34; c.m[0x394] = 0x12; c.m[0x390] = 0xef; c.m[0x391] = 0xbe;
		c.m[0xa4] = 0x09; c.m[0xa5] = 0x40;
		c.push(static_cast<byte>(SENTINEL >> 8)); c.push(static_cast<byte>(SENTINEL & 0xff));
		c.pc = PAUSE_BODY;
		return c;
	}

	struct Saved { std::array<byte, 0x12> zp; std::array<byte, 5> geometry; std::array<byte, 64> sprite_y; byte sp; };
	Saved saved(const Machine& c) {
		Saved s{};
		std::copy_n(c.m.begin() + 0xde, s.zp.size(), s.zp.begin());
		std::copy_n(c.m.begin() + 0x208, 5, s.geometry.begin());
		for (int i{ 0 }; i < 64; ++i) s.sprite_y[i] = c.m[0x700 + 4 * i];
		s.sp = c.sp;
		return s;
	}

	void given_back(const Machine& c, const Saved& s, const std::string& what) {
		for (std::size_t i{ 0 }; i < s.zp.size(); ++i)
			if (0xde + i != 0xe5)   // the trampoline's scratch
				require(c.m[0xde + i] == s.zp[i], std::format("{}: zero page ${:02x} not given back", what, 0xde + i));
		require(std::equal(s.geometry.begin(), s.geometry.end(), c.m.begin() + 0x208), what + ": window geometry not given back");
		for (int i{ 0 }; i < 64; ++i)
			require(c.m[0x700 + 4 * i] == s.sprite_y[i], std::format("{}: sprite {} y not given back", what, i));
		require(c.sp == s.sp, what + ": the stack is not balanced");
		require(c.m[0x0100] == 3, what + ": the bank is not given back");
	}

	std::vector<std::string> entity_rows(const Machine& c) {
		std::vector<std::string> rows;
		for (byte s{ 0 }; s < 8; ++s)
			rows.push_back(std::format(".{}   {}  {}  {}  {}", s, hex(c.m[0x2cc + s]), hex(c.m[0xba + s]), hex(c.m[0xc2 + s]), hex(c.m[0x344 + s])));
		return rows;
	}

	// select opens the entities page, the values follow ram, select shows the
	// player page, select closes; then start leaves the pause loop
	void walk_pages(const std::vector<byte>& rom, const std::string& what, word sram_image = 0) {
		auto c{ paused(rom, sram_image) };
		const auto before{ saved(c) };
		c.presses = { { 3, SELECT }, { 80, SELECT }, { 150, SELECT }, { 170, START } };
		c.run_until(60);
		require(c.opened.size() == 1, what + ": select opens one window");
		require(c.opened[0][0] == 2 && c.opened[0][1] == 6 && c.opened[0][2] == 28 && c.opened[0][3] == 22,
			what + ": the window is not 2, 6, 28, 22");
		require(c.row(8).starts_with("ENTITIES") && c.row(8).ends_with("1:2"), what + ": title " + c.row(8));
		require(c.row(10).starts_with("SLOT ID  X   Y   HP."), what + ": header " + c.row(10));
		const auto want{ entity_rows(c) };
		for (int s{ 0 }; s < 8; ++s)
			require(c.row(12 + s).starts_with(want[s]), what + ": slot " + c.row(12 + s) + " wants " + want[s]);
		require(c.row(25).starts_with("SELECT NEXT"), what + ": controls " + c.row(25));
		for (int i{ 1 }; i < 64; ++i)
			require(c.m[0x700 + 4 * i] == 0xf0, std::format("{}: sprite {} not hidden", what, i));
		require(c.m[0x700] == before.sprite_y[0], what + ": sprite 0 moved; it is the status bar split");
		// a value changed while the page is up shows within one round of the lines
		c.m[0xba + 5] = 0x9c;
		c.run_until(70);
		require(c.row(17).starts_with(".5   15  9C"), what + ": slot 5 not refreshed: " + c.row(17));

		c.run_until(140);
		require(c.opened.size() == 2, what + ": select opens the next page in a fresh window");
		require(c.row(8).starts_with("PLAYER") && c.row(8).ends_with("2:2"), what + ": title " + c.row(8));
		for (const auto& [r, text] : std::vector<std::pair<int, std::string>>{
			{ 10, "WORLD  04   SCREEN 1E" }, { 12, "X      7F   Y      B0" }, { 14, "HP     5080 MP     2D" },
			{ 16, "GOLD   123456" }, { 18, "XP     BEEF" }, { 20, "STATE  09   STATUS 40" } })
			require(c.row(r).starts_with(text), what + ": " + c.row(r) + " wants " + text);

		c.run_until(160);
		require(c.closed == 1, what + ": select on the last page closes");
		require(c.pc != SENTINEL + 1, what + ": closing leaves the game paused");
		given_back(c, before, what);
		c.run_until(400);
		require(c.pc == SENTINEL + 1, what + ": start leaves the pause loop");
		require(c.opened.size() == 2 && c.closed == 1, what + ": nothing opened after the close");
	}
}

int main() {
	try {
		{
			auto rom{ vanilla_rom() };
			install(rom, "AtlasDevDebugPages");
			walk_pages(rom, "plain");
		}
		{
			auto rom{ vanilla_rom(true) };
			install(rom, "AtlasDevDebugPages");
			walk_pages(rom, "us rev a and eu far call");
		}
		{
			// b and start close at once, back to the pause screen
			for (const byte key : { B, START }) {
				auto rom{ vanilla_rom() };
				install(rom, "AtlasDevDebugPages");
				auto c{ paused(rom) };
				const auto before{ saved(c) };
				c.presses = { { 3, SELECT }, { 40, key }, { 90, START } };
				c.run_until(60);
				require(c.closed == 1 && c.opened.size() == 1 && c.pc != SENTINEL + 1, "b or start closes, still paused");
				given_back(c, before, "b or start");
				c.run_until(120);
				require(c.pc == SENTINEL + 1, "a second start resumes");
			}
		}
		{
			// with a flag, select opens the pages only while the flag is set
			auto rom{ vanilla_rom() };
			install(rom, "AtlasDevDebugPages flag=11 pages=entities");
			auto c{ paused(rom) };
			c.presses = { { 3, SELECT }, { 20, SELECT }, { 60, B }, { 80, START } };
			c.m[0x102] = 0xf7;
			c.run_until(15);
			require(c.opened.empty(), "flag clear: select does nothing");
			c.m[0x102] = 0x08;
			c.run_until(50);
			require(c.opened.size() == 1 && c.row(8).starts_with("ENTITIES") && c.row(8).ends_with("1:1"), "flag set: select opens");
			c.run_until(200);
			require(c.closed == 1 && c.pc == SENTINEL + 1, "flag: b closes, start resumes");
		}
		{
			// the lines go on the nametable on screen
			auto rom{ vanilla_rom() };
			install(rom, "AtlasDevDebugPages pages=player");
			auto c{ paused(rom) };
			c.m[0x0d] = 0x03;
			c.presses = { { 3, SELECT } };
			c.run_until(40);
			require(c.row(10, 0x2400).starts_with("WORLD  04"), "the right nametable: " + c.row(10, 0x2400));
			require(c.row(10, 0x2000).find_first_not_of(' ') == std::string::npos, "nothing on the nametable off screen");
		}
		{
			// the watch page: two values to a line, in list order
			auto rom{ vanilla_rom() };
			install(rom, "AtlasDevDebugPages pages=watch+entities watch=$0101+$07ff+$6000");
			auto c{ paused(rom) };
			c.m[0x101] = 0xa5; c.m[0x7ff] = 0x3c; c.m[0x6000] = 0x7e;
			c.presses = { { 3, SELECT } };
			c.run_until(40);
			require(c.row(8).starts_with("WATCH") && c.row(8).ends_with("1:2"), "watch: title " + c.row(8));
			require(c.row(10).starts_with("0101:A5      07FF:3C"), "watch: " + c.row(10));
			require(c.row(11).starts_with("6000:7E"), "watch: " + c.row(11));
		}
		{
			// bank= and addr= move the pages; in bank 15 they follow the hook, with no trampoline
			auto in10{ vanilla_rom() };
			install(in10, "AtlasDevDebugPages bank=10 addr=$9000");
			require(in10[klib::Asm6502::get_file_offset(10, 0x9000)] != 0xff, "bank=10 addr=$9000: nothing at $9000");
			walk_pages(in10, "bank 10");
			// all of bank 15's free space takes one page
			auto in15{ vanilla_rom() };
			install(in15, "AtlasDevDebugPages bank=15 pages=player");
			auto c{ paused(in15) };
			const auto before{ saved(c) };
			c.presses = { { 3, SELECT }, { 50, B } };
			c.run_until(40);
			require(c.row(10).starts_with("WORLD  04"), "bank=15: " + c.row(10));
			c.run_until(70);
			require(c.closed == 1, "bank=15: b closes");
			given_back(c, before, "bank=15");
			refused(vanilla_rom(), "AtlasDevDebugPages bank=15", "two pages do not fit bank 15");
		}
		{
			// sram=true: the hook and the pages run from sram
			auto rom{ vanilla_rom() };
			const auto cfg{ config(rom) };
			fh::HackManager m;
			m.init_sram_state(cfg);
			m.install_general_hacks(cfg, rom, 15, ORG, 0xffe0,
				fh::filter_general_hacks(15, fh::parse_general_hacks("AtlasDevDebugPages sram=true")), nullptr);
			const auto off{ klib::Asm6502::get_file_offset(15, 0xe039) };
			const word hook{ static_cast<word>(rom[off + 1] | rom[off + 2] << 8) };
			require(rom[off] == 0x20 && hook >= 0x6000 && hook < 0x8000, "sram=true: the hook does not enter sram");
			walk_pages(rom, "sram", hook);
		}
		refused(vanilla_rom(), "AtlasDevDebugPages pages=watch", "the watch page with nothing to watch");
		// both share select on the pause screen, whatever the order
		for (const char* both : { "AtlasDevDebugPages\nKillSwitch", "AtlasDevDebugPages\nAtlasDevLandingTuck flag=3\nAtlasDevFaxOptions" })
			refused(vanilla_rom(), both, both, "they share select on the pause screen");
		{
			auto rom{ vanilla_rom() };
			rom[klib::Asm6502::get_file_offset(15, 0xe039)] ^= 0x01;
			refused(rom, "AtlasDevDebugPages", "an edited pause loop");
		}
		std::cout << "atlas_debug_pages_regression: ok\n";
	}
	catch (const std::exception& e) { std::cerr << "atlas_debug_pages_regression: " << e.what() << "\n"; return 1; }
	return 0;
}
