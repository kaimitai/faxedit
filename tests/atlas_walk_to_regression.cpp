#include "common/klib/Asm6502.h"
#include "fe/Config.h"
#include "fh/GeneralHack.h"
#include "fh/HackManager.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <format>
#include <functional>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

// runs the opcode and its gate on a small 6502, with the game's routines
// modelled where a walk calls them
namespace {
using Bytes = std::vector<byte>;
constexpr word ORIGIN{ 0xad00 }, GATE_ORG{ 0xfcd4 }, SRAM_CODE{ 0x6806 };
constexpr word WAIT_FRAME{ 0xca25 }, RESET_SPRITES{ 0xcb47 }, DRAW_HP{ 0xc0bd }, USE_ELIXIR{ 0xc4ca };
constexpr word UPDATE_PLAYER{ 0xe0ca }, DRAW_SHIELD{ 0xb982 }, DRAW_BODY{ 0xebee }, DRAW_WEAPON{ 0xb7d6 };
constexpr word SPRITES{ 0x8000 }, HIDDEN{ 0xa8c8 }, CATEGORIES{ 0xb544 }, GATE_CALL{ 0x8914 };
// what called IScripts_Begin: npc talk, npc touch, a pickup, TriggerLayer
constexpr word TALK{ 0x8994 }, TOUCH{ 0x89fe }, PICKUP{ 0xc4d9 }, TRIGGER{ 0xfb08 };
constexpr byte AREA{ 0x24 }, SCREEN{ 0x63 }, SCRIPT_PTR{ 0xdb }, PUSH{ 0xd7 }, SCROLL{ 0x54 }, X{ 0x9e };
constexpr byte PAD{ 0x16 }, PAD_PREV{ 0x18 }, PRESSED{ 0x19 }, MERCY{ 0xad };
constexpr word SLOT{ 0x0378 }, DEAD{ 0x0438 }, ACTIVE{ 0x02cc }, FLAGS{ 0x02dc }, HP{ 0x0431 }, SPECIALS{ 0x042c };
constexpr byte RIGHT{ 0x01 }, LEFT{ 0x02 }, A{ 0x80 }, ELIXIR{ 0x08 };
constexpr byte GHOST{ 0 }, HITS{ 1 }, DEADLY{ 2 };

void require(bool value, const std::string& message) {
	if (!value) throw std::runtime_error(message);
}

std::size_t offset(byte bank, word cpu) { return klib::Asm6502::get_file_offset(bank, cpu); }
void put(Bytes& rom, byte bank, word cpu, const Bytes& bytes) {
	std::copy(bytes.begin(), bytes.end(), rom.begin() + offset(bank, cpu));
}

struct Region { std::string name; word far, pop1; };

// the stock bytes the opcode reads, on a blank rom
Bytes stock(const Region& r) {
	Bytes rom(0x40010, 0xff);
	put(rom, 14, 0x8910, { 0xc9, 0xff, 0xf0, 0xf5, 0x20, 0xc8, 0xa8, 0xd0, 0x7f });
	put(rom, 14, 0x8943, { 0xbc, 0xcc, 0x02, 0xb9, 0x44, 0xb5 });
	const Bytes call{ 0x20, static_cast<byte>(r.far), static_cast<byte>(r.far >> 8), 0x0c, 0x41, 0x82 };
	put(rom, 14, 0x898f, call);
	put(rom, 14, 0x89f9, call);
	put(rom, 15, static_cast<word>(r.far + 0x40), { 0xa9, static_cast<byte>((r.pop1 + 1) >> 8), 0x48,
		0xa9, static_cast<byte>(r.pop1), 0x48 });
	put(rom, 12, 0x8277, { 0x00, 0x91 });
	put(rom, 12, 0x8273, { 0x20, 0x91 });
	put(rom, 12, 0x9100, Bytes(24, 0x40));
	put(rom, 12, 0x9120, Bytes(24, 0x87));
	return rom;
}

// a 6502 with the game's routines modelled where a walk calls them
struct Machine {
	std::array<byte, 0x10000> m{};
	byte a{}, x{}, y{}, sp{ 0xf0 };
	bool c{}, z{}, n{}, v{};
	word pc{};
	std::map<word, std::function<void()>> calls;
	std::vector<word> stops;
	word stopped{};
	std::size_t steps{};

	byte nz(byte value) { z = value == 0; n = value & 0x80; return value; }
	byte get() { return m[pc++]; }
	word get_word() { const byte lo{ get() }; return static_cast<word>(lo | get() << 8); }
	void push(byte value) { m[0x100 | sp--] = value; }
	byte pull() { return m[0x100 | ++sp]; }
	void compare(byte r, byte value) { c = r >= value; nz(static_cast<byte>(r - value)); }
	void adc(byte value) {
		const unsigned sum{ a + value + (c ? 1u : 0u) };
		v = (~(a ^ value) & (a ^ sum) & 0x80) != 0;
		c = sum > 0xff; a = nz(static_cast<byte>(sum));
	}
	void branch(bool taken) {
		const auto delta{ static_cast<std::int8_t>(get()) };
		if (taken) pc = static_cast<word>(pc + delta);
	}
	word address(byte op) {
		switch (op & 0x1f) {
		case 0x05: case 0x06: case 0x04: return get();
		case 0x15: case 0x16: case 0x14: return static_cast<byte>(get() + ((op == 0x96 || op == 0xb6) ? y : x));
		case 0x0d: case 0x0e: case 0x0c: return get_word();
		case 0x1d: case 0x1e: case 0x1c: return static_cast<word>(get_word() + (op == 0xbe ? y : x));
		case 0x19: return static_cast<word>(get_word() + y);
		case 0x11: { const byte zp{ get() }; return static_cast<word>((m[zp] | m[static_cast<byte>(zp + 1)] << 8) + y); }
		default: throw std::runtime_error(std::format("addressing ${:02x}", op));
		}
	}
	void run(word start) {
		pc = start;
		for (steps = 0; steps < 2000000; ++steps) {
			if (std::find(stops.begin(), stops.end(), pc) != stops.end()) { stopped = pc; return; }
			const byte op{ get() };
			switch (op) {
			case 0x20: {
				const word target{ get_word() };
				if (calls.contains(target)) { calls[target](); break; }
				const word ret{ static_cast<word>(pc - 1) };
				push(static_cast<byte>(ret >> 8)); push(static_cast<byte>(ret)); pc = target; break;
			}
			case 0x60: { const byte lo{ pull() }; pc = static_cast<word>((lo | pull() << 8) + 1); break; }
			case 0x4c: pc = get_word(); break;
			case 0x48: push(a); break;
			case 0x68: a = nz(pull()); break;
			case 0x08: push(static_cast<byte>((n << 7) | (v << 6) | 0x30 | (z << 1) | c)); break;
			case 0x28: { const byte p{ pull() }; n = p & 0x80; v = p & 0x40; z = p & 2; c = p & 1; break; }
			case 0xaa: x = nz(a); break; case 0xa8: y = nz(a); break;
			case 0x8a: a = nz(x); break; case 0x98: a = nz(y); break;
			case 0xba: x = nz(sp); break; case 0x9a: sp = x; break;
			case 0xe8: x = nz(static_cast<byte>(x + 1)); break; case 0xca: x = nz(static_cast<byte>(x - 1)); break;
			case 0xc8: y = nz(static_cast<byte>(y + 1)); break; case 0x88: y = nz(static_cast<byte>(y - 1)); break;
			case 0x18: c = false; break; case 0x38: c = true; break; case 0xb8: v = false; break;
			case 0xea: break;
			case 0x0a: c = a & 0x80; a = nz(static_cast<byte>(a << 1)); break;
			case 0x4a: c = a & 1; a = nz(a >> 1); break;
			case 0x2a: { const bool old{ c }; c = a & 0x80; a = nz(static_cast<byte>(a << 1 | old)); break; }
			case 0x6a: { const bool old{ c }; c = a & 1; a = nz(static_cast<byte>(a >> 1 | old << 7)); break; }
			case 0xa9: a = nz(get()); break; case 0xa2: x = nz(get()); break; case 0xa0: y = nz(get()); break;
			case 0x09: a = nz(a | get()); break; case 0x29: a = nz(a & get()); break; case 0x49: a = nz(a ^ get()); break;
			case 0x69: adc(get()); break; case 0xe9: adc(static_cast<byte>(~get())); break;
			case 0xc9: compare(a, get()); break; case 0xe0: compare(x, get()); break; case 0xc0: compare(y, get()); break;
			case 0x10: branch(!n); break; case 0x30: branch(n); break;
			case 0x90: branch(!c); break; case 0xb0: branch(c); break;
			case 0xd0: branch(!z); break; case 0xf0: branch(z); break;
			case 0x50: branch(!v); break; case 0x70: branch(v); break;
			default: {
				const word at{ address(op) };
				switch (op & 0xe0) {
				case 0x00: if ((op & 3) == 1) a = nz(a | m[at]); else if ((op & 3) == 2) { c = m[at] & 0x80; m[at] = nz(static_cast<byte>(m[at] << 1)); } else throw std::runtime_error("op " + std::to_string(op)); break;
				case 0x20: if ((op & 3) == 1) a = nz(a & m[at]); else if (op == 0x24 || op == 0x2c) { z = (a & m[at]) == 0; n = m[at] & 0x80; v = m[at] & 0x40; } else { const bool old{ c }; c = m[at] & 0x80; m[at] = nz(static_cast<byte>(m[at] << 1 | old)); } break;
				case 0x40: if ((op & 3) == 1) a = nz(a ^ m[at]); else { c = m[at] & 1; m[at] = nz(m[at] >> 1); } break;
				case 0x60: if ((op & 3) == 1) adc(m[at]); else { const bool old{ c }; c = m[at] & 1; m[at] = nz(static_cast<byte>(m[at] >> 1 | old << 7)); } break;
				case 0x80: m[at] = (op & 3) == 1 ? a : (op & 3) == 2 ? x : y; break;
				case 0xa0: if ((op & 3) == 1) a = nz(m[at]); else if ((op & 3) == 2) x = nz(m[at]); else y = nz(m[at]); break;
				case 0xc0: if ((op & 3) == 1) compare(a, m[at]); else if ((op & 3) == 2) m[at] = nz(static_cast<byte>(m[at] - 1)); else compare(y, m[at]); break;
				case 0xe0: if ((op & 3) == 1) adc(static_cast<byte>(~m[at])); else if ((op & 3) == 2) m[at] = nz(static_cast<byte>(m[at] + 1)); else compare(x, m[at]); break;
				}
			}
			}
		}
		throw std::runtime_error("the code did not finish");
	}
};

struct Library {
	Bytes rom;
	Region region;
	word walk{}, load{}, next{}, end{}, sram_image{};
	byte sram_bank{};
};

// assembles the scripts, then runs the hack pass, which adds the gate
Library build(const Region& region, const std::map<std::string, std::string>& params = {}, Bytes rom = {}) {
	Library lib{ rom.empty() ? stock(region) : rom, region };
	const auto before{ lib.rom };
	const fe::Config config(EOE_TEST_CONFIG_PATH, "", lib.rom, region.name);
	auto manager{ fh::HackManager::create(config, lib.rom, true) };
	manager.init_sram_state(config);
	manager.apply_script_library(config, lib.rom, offset(12, ORIGIN),
		std::vector<fh::ScriptLibraryEntry>{ { fh::HackLib::AtlasDevWalkTo, klib::Parameters{ params } } }, 24);
	require(std::equal(before.begin() + offset(14, 0x8000), before.end(), lib.rom.begin() + offset(14, 0x8000)),
		"building the scripts leaves banks 14 and 15 alone");
	manager.install_general_hacks(config, lib.rom, 15, GATE_ORG, 0xfff0, {});

	const auto table{ [&](word pointer) {
		return offset(12, klib::Asm6502::read_word(lib.rom, 12, pointer)); } };
	lib.walk = static_cast<word>(1 + lib.rom[table(0x8277) + 24] + (lib.rom[table(0x8273) + 24] << 8));
	lib.end = 0x8741;
	lib.load = static_cast<word>(config.constant("rom_iscripts_loadbyte"));
	lib.next = static_cast<word>(config.constant("rom_iscripts_invokenextaction"));
	lib.sram_bank = static_cast<byte>(config.constant("sram_code_bank"));
	lib.sram_image = static_cast<word>(config.constant("sram_code_addr"));
	return lib;
}

// one walk from a script. the hero steps as GameLoop_UpdatePlayer moves it:
// 0.75 px a frame, up to 1.5 px
struct Walk {
	Machine cpu;
	const Library& lib;
	Bytes script;
	std::size_t read{};
	unsigned frames{}, drawn{}, bar{};  // hero sprites and hp bars drawn
	byte held{};                       // what the player holds
	int wall{ 0x100 }, door{ 0x100 };  // no x past the wall; a door tile
	byte door_byte{ AREA };
	unsigned speed{ 0xc0 }, top_speed{ 0x180 };
	bool pad_clean{ true }, pushed{};
	unsigned hit_frame{};              // an enemy touches the hero on this frame
	byte damage{}, mercy{ 0x3c };

	Walk(const Library& p_lib, Bytes p_script, byte from, word caller = TALK) : lib{ p_lib }, script{ std::move(p_script) } {
		std::copy_n(lib.rom.begin() + offset(12, 0x8000), 0x4000, cpu.m.begin() + 0x8000);
		cpu.m[X] = from; cpu.m[SCROLL] = 0xff; cpu.m[SLOT] = 5; cpu.m[HP] = 10;
		cpu.m[SCRIPT_PTR] = 0x12; cpu.m[SCRIPT_PTR + 1] = 0x9a; cpu.m[SCRIPT_PTR + 2] = 0x05;
		// the stack IScripts_Begin leaves: far called, or called by TriggerLayer
		const auto push_word{ [this](word w) { cpu.push(static_cast<byte>(w >> 8)); cpu.push(static_cast<byte>(w)); } };
		if (caller != TRIGGER) {
			push_word(caller);
			cpu.push(caller < 0xc000 ? 14 : 5);
			push_word(lib.region.pop1);
		}
		else
			push_word(caller);
		cpu.stops = { lib.next, lib.end };
		cpu.calls[lib.load] = [this] { cpu.a = script.at(read++); };
		cpu.calls[RESET_SPRITES] = [] {};
		cpu.calls[DRAW_HP] = [this] { ++bar; };
		cpu.calls[WAIT_FRAME] = [this] {
			++frames;
			cpu.m[PAD_PREV] = cpu.m[PAD];
			cpu.m[PAD] = held;
			cpu.m[PRESSED] = static_cast<byte>(held & ~cpu.m[PAD_PREV]);
		};
		cpu.calls[lib.region.far] = [this] {
			const word target{ static_cast<word>((cpu.m[cpu.pc + 1] | cpu.m[cpu.pc + 2] << 8) + 1) };
			require(cpu.m[cpu.pc] == 14, "a far call to another bank");
			cpu.pc = static_cast<word>(cpu.pc + 3);
			if (target == UPDATE_PLAYER) update();
			else if (target == SPRITES) sprites();
			else {
				require(target == DRAW_SHIELD || target == DRAW_BODY || target == DRAW_WEAPON, "an unknown far call");
				++drawn;
			}
		};
	}
	void update() {
		if (cpu.m[MERCY]) --cpu.m[MERCY];
		const byte pad{ cpu.m[PAD] };
		pad_clean = pad_clean && (pad == RIGHT || pad == LEFT) && cpu.m[PRESSED] == pad;
		pushed = pushed || ++cpu.m[PUSH] == 1;
		int fx{ cpu.m[X] * 256 + cpu.m[0x9d] + (pad & RIGHT ? 1 : -1) * static_cast<int>(speed) };
		if (fx / 256 >= wall) fx = (wall - 1) * 256;
		if (fx < 0 || fx / 256 >= 0xf1) { cpu.m[SCROLL] = 1; fx = std::clamp(fx, 0, 0xf0ff); }
		cpu.m[X] = static_cast<byte>(fx / 256); cpu.m[0x9d] = static_cast<byte>(fx);
		speed = std::min(speed + 4, top_speed);
		if (cpu.m[X] >= door) {
			cpu.m[door_byte] = 1;
			std::fill_n(cpu.m.begin() + SCRIPT_PTR, 3, byte{ 0x77 });
		}
	}
	// an enemy's touch, as Player_SetDamagedBySprite and Player_ReduceHP do it
	void sprites() {
		cpu.m[SLOT] = 0;
		if (frames != hit_frame) return;
		cpu.m[MERCY] = mercy;
		if (cpu.m[HP] >= damage) { cpu.m[HP] -= damage; return; }
		cpu.m[HP] = 0;
		if (!(cpu.m[SPECIALS] & ELIXIR)) cpu.m[DEAD] = 1;
		else throw std::runtime_error("the elixir starts its script inside the walk");
	}
	Walk& go() { cpu.run(lib.walk); return *this; }
	bool went_on(byte stack = 0xeb) const { return cpu.stopped == lib.next && read == 2 && cpu.sp == stack; }
	bool at(int x) const { return std::abs(cpu.m[X] - x) <= 1; }
};

void test_walk(const Library& lib) {
	const auto& r{ lib.region.name };

	Walk right{ lib, { 0x80, GHOST }, 0x40 };
	right.held = A;
	right.go();
	require(right.went_on() && right.at(0x80), r + ": a walk right arrives and the script goes on");
	require(right.pad_clean, r + ": the hero gets Right and nothing the player holds");
	require(right.cpu.m[PAD] == A && right.cpu.m[PRESSED] == 0, r + ": a button held through the walk is no new press");
	require(right.drawn == 3 * right.frames, r + ": the hero is drawn every frame");
	require(right.cpu.m[SLOT] == 5, r + ": the sprite loop gets its slot back");
	require(Walk{ lib, { 0x30, GHOST }, 0xa0 }.go().at(0x30), r + ": a walk left arrives");
	require(Walk{ lib, { 0xff, GHOST }, 0xe0 }.go().at(0xec), r + ": the walk stays off the right edge");
	require(Walk{ lib, { 0x00, GHOST }, 0x10 }.go().at(0x04), r + ": the walk stays off the left edge");

	Walk there{ lib, { 0x80, GHOST }, 0x81 };
	there.cpu.m[PAD] = A;
	there.go();
	require(there.went_on() && there.frames == 0 && there.cpu.m[PAD] == A, r + ": already there, nothing changes");

	Walk fast{ lib, { 0x80, GHOST }, 0x41 };
	fast.speed = fast.top_speed = 0x500;
	fast.go();
	require(fast.frames < 16, r + ": a fast hero stops where it passes X");

	Walk blocked{ lib, { 0xc0, GHOST }, 0x40 };
	blocked.wall = 0x60;
	blocked.go();
	require(blocked.went_on() && blocked.frames == 240, r + ": a wall costs the time limit");
	require(!blocked.pushed, r + ": a push block starts no script");
	const auto brief{ build(lib.region, { { "frames", "30" } }) };
	require(Walk{ brief, { 0xc0, GHOST }, 0x40 }.go().frames == 30, r + ": frames sets the time limit");

	for (const byte changed : { AREA, SCREEN, SCROLL }) {
		Walk door{ lib, { 0xc0, GHOST }, 0x40 };
		door.door = 0x50; door.door_byte = changed;
		door.go();
		require(door.went_on() && door.at(0x50), r + ": a door tile or a scroll ends the walk");
		require(door.cpu.m[SCRIPT_PTR] == 0x12 && door.cpu.m[SCRIPT_PTR + 1] == 0x9a && door.cpu.m[SCRIPT_PTR + 2] == 0x05,
			r + ": the script goes on after a door");
	}
}

void test_contact(const Library& lib) {
	const auto& r{ lib.region.name };
	const auto hurt{ [&](byte contact, byte damage, byte specials = 0, byte mercy = 0x3c) {
		Walk w{ lib, { 0x80, contact }, 0x40 };
		w.hit_frame = 10; w.damage = damage; w.mercy = mercy;
		w.cpu.m[SPECIALS] = specials;
		w.go();
		require(w.bar == (contact == HITS && w.cpu.m[HP] == 1), r + ": hits: the hp bar shows the last hp");
		return w.cpu;
	} };
	const auto hit{ hurt(HITS, 3) };
	require(hit.stopped == lib.next && hit.m[HP] == 7 && hit.m[X] < 0x60, r + ": hits: the walk ends at the hit");
	require(hurt(HITS, 3, 0, 90).m[X] < 0x60, r + ": hits: with a longer mercy time too");
	const auto saved{ hurt(HITS, 20, ELIXIR | 1) };
	require(saved.stopped == lib.next && saved.m[HP] == 1 && !saved.m[DEAD] && saved.m[SPECIALS] == (ELIXIR | 1),
		r + ": hits: the last hp and the elixir stay");

	require(hurt(7, 3).m[X] >= 0x7f, r + ": a contact above 2 is ghost");
	require(hurt(DEADLY, 3).stopped == lib.next, r + ": deadly: a hit that does not kill goes on");
	const auto dead{ hurt(DEADLY, 20) };
	require(dead.stopped == lib.end && dead.sp == 0xeb && dead.m[DEAD], r + ": deadly: the script ends and the hero dies");
	const auto used{ hurt(DEADLY, 20, ELIXIR) };
	require(used.stopped == lib.end && used.sp == 0xe9 && (used.m[0x1ea] | used.m[0x1eb] << 8) == USE_ELIXIR - 1
		&& !used.m[DEAD] && used.m[SPECIALS] == ELIXIR, r + ": deadly: the elixir runs after End");
}

void test_callers(const Library& lib) {
	const auto& r{ lib.region.name };
	require(Walk{ lib, { 0x80, GHOST }, 0x40, TOUCH }.go().at(0x80), r + ": an npc touch script walks");
	Walk trigger{ lib, { 0x80, GHOST }, 0x40, TRIGGER };
	require(trigger.go().at(0x80) && trigger.went_on(0xee), r + ": a TriggerLayer script walks");
	Walk pickup{ lib, { 0x80, DEADLY }, 0x40, PICKUP };
	require(pickup.go().went_on() && pickup.frames == 0, r + ": a pickup script does not walk");
	Walk dead{ lib, { 0x80, DEADLY }, 0x40 };
	dead.cpu.m[DEAD] = 1;
	require(dead.go().went_on() && dead.frames == 0, r + ": a dead hero does not walk");
	Walk scroll{ lib, { 0x80, GHOST }, 0x40 };
	scroll.cpu.m[SCROLL] = 0;
	require(scroll.go().went_on() && scroll.frames == 0, r + ": no walk while a scroll is pending");
}

// the gate, called where CurrentSprite_CheckHitPlayer calls it
void test_gate(const Library& lib, bool sram) {
	const auto r{ lib.region.name + (sram ? " sram" : "") };
	Machine cpu;
	std::copy_n(lib.rom.begin() + offset(14, 0x8000), 0x4000, cpu.m.begin() + 0x8000);
	std::copy_n(lib.rom.begin() + offset(15, 0xc000), 0x4000, cpu.m.begin() + 0xc000);
	std::copy_n(lib.rom.begin() + offset(lib.sram_bank, lib.sram_image), 0x100, cpu.m.begin() + SRAM_CODE);
	const word gate{ static_cast<word>(cpu.m[GATE_CALL + 1] | cpu.m[GATE_CALL + 2] << 8) };
	require(gate == (sram ? SRAM_CODE : GATE_ORG), r + ": the gate's place");
	require(!sram || klib::Asm6502::read_word(lib.rom, 15, GATE_ORG + 1) != HIDDEN, r + ": no gate left in bank 15");
	for (unsigned i{}; i < 8; ++i) cpu.m[CATEGORIES + i] = static_cast<byte>(i);
	cpu.calls[HIDDEN] = [&] { cpu.a = cpu.nz(cpu.m[FLAGS + cpu.x]); };
	cpu.stops = { GATE_CALL + 3 };

	// may a sprite of this category touch the hero
	const auto touches{ [&](byte category, byte bank, byte contact, bool hidden = false) {
		cpu.sp = 0xf0;
		for (const byte b : { contact, byte{ 0xad }, byte{ 0x40 }, bank, static_cast<byte>(lib.region.pop1 >> 8),
			static_cast<byte>(lib.region.pop1), byte{ 0x80 }, byte{ 0x40 }, byte{ 0x89 }, byte{ 0x16 } })
			cpu.push(b);
		cpu.x = 3;
		cpu.m[ACTIVE + 3] = category;
		cpu.m[FLAGS + 3] = hidden;
		cpu.run(gate);
		require(cpu.x == 3 && cpu.sp == 0xe8, r + ": the gate keeps x and the stack");
		return cpu.z;
	} };
	for (const byte category : { 0, 6, 7 }) {
		require(touches(category, 12, HITS), r + ": hits: enemies, magic and bosses touch");
		require(!touches(category, 12, GHOST), r + ": ghost: nothing touches");
	}
	require(!touches(2, 12, DEADLY), r + ": an npc never touches in a walk");
	require(!touches(0, 12, HITS, true), r + ": a hidden enemy does not touch");
	require(touches(2, 9, GHOST), r + ": another bank's call is not a walk");
	// the game's own call: the stack is empty above it, and 12 was the last script
	cpu.sp = 0xff;
	for (const byte b : { 0xdb, 0x67, 0x80, 0x40, 0x89, 0x16 }) cpu.push(b);
	cpu.m[0x0200] = 12; cpu.m[0x0203] = 0;
	cpu.m[ACTIVE + 3] = 2; cpu.m[FLAGS + 3] = 0;
	cpu.run(gate);
	require(cpu.z, r + ": out of a walk every touch is stock");
}

void test_refused(const Region& region) {
	auto rom{ stock(region) };
	put(rom, 14, GATE_CALL, { 0x20, 0x00, 0xff });
	bool threw{ false };
	try { build(region, {}, rom); } catch (const std::exception&) { threw = true; }
	require(threw, region.name + ": a hidden check someone else changed is refused");
}
}

int main() {
	try {
		for (const Region& region : { Region{ "us", 0xf859, 0xf8c5 }, Region{ "jp", 0xf921, 0xf98d } }) {
			const auto lib{ build(region) };
			test_walk(lib);
			test_contact(lib);
			test_callers(lib);
			test_gate(lib, false);
			test_gate(build(region, { { "sram", "true" } }), true);
			test_refused(region);
		}
		std::cout << "walk to regression passed\n";
		return 0;
	}
	catch (const std::exception& error) {
		std::cerr << error.what() << '\n';
		return 1;
	}
}
