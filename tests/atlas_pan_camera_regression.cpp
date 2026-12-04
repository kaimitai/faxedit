#include "common/klib/Asm6502.h"
#include "common/klib/Kstring.h"
#include "fe/Config.h"
#include "fh/HackManager.h"
#include "fi/Opcode.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using Bytes = std::vector<byte>;
constexpr word ORIGIN{ 0xad00 };
constexpr word WAIT_FRAME{ 0xca2e }, STEP_PAN{ 0xd2e7 }, PARKED_X{ 0xd1e7 };
constexpr byte CAMERA{ 0x0c }, PAGE{ 0x0d }, DIRECTION{ 0x54 };
constexpr word DEAD{ 0x0438 }, SMOOTH{ 0x042f }, OAM{ 0x0700 };

void require(bool value, const std::string& message) {
	if (!value) throw std::runtime_error(message);
}

std::size_t offset(word cpu) {
	return klib::Asm6502::get_file_offset(12, cpu);
}

void put_word(Bytes& rom, word cpu, word value) {
	const auto at{ offset(cpu) };
	rom[at] = static_cast<byte>(value);
	rom[at + 1] = static_cast<byte>(value >> 8);
}

// runs one handler. the pan step is modelled as one pixel a call, ending the
// pan when the camera reaches a full screen. 'stall' calls first do nothing,
// like the step when it loads a seam column. the log has 'S' for a step and
// 'F' for a frame.
struct Machine {
	std::array<byte, 0x10000> m{};
	byte a{}, x{}, y{}, sp{ 0xf0 };
	bool carry{}, zero{}, negative{};
	word pc{}, load{}, next{};
	Bytes script;
	std::size_t read{};
	unsigned stall{};
	std::string log;

	byte get() { return m[pc++]; }
	word address() { const byte lo{ get() }; return static_cast<word>(lo | get() << 8); }
	word indexed() { return static_cast<word>(address() + x); }
	byte nz(byte v) { zero = v == 0; negative = v >= 0x80; return v; }
	void compare(byte left, byte right) { carry = left >= right; nz(static_cast<byte>(left - right)); }
	void add(byte v) {
		const unsigned sum{ static_cast<unsigned>(a) + v + carry };
		carry = sum > 0xff; a = nz(static_cast<byte>(sum));
	}
	void branch(bool yes) {
		const auto delta{ static_cast<std::int8_t>(get()) };
		if (yes) pc = static_cast<word>(pc + delta);
	}
	void call(word target) {
		if (target == load) a = script.at(read++);
		else if (target == WAIT_FRAME) log += 'F';
		else if (target == STEP_PAN) {
			log += 'S';
			if (m[DIRECTION] > 1) return;
			if (stall) { --stall; return; }
			m[CAMERA] += m[DIRECTION] ? 1 : -1;
			if (m[CAMERA] == 0) m[DIRECTION] = 0xff;
		}
		else throw std::runtime_error("unexpected call");
	}
	void run(word start) {
		pc = start;
		for (unsigned steps{}; steps < 400000; ++steps) {
			word at;
			switch (get()) {
			case 0x20: call(address()); break;
			case 0x4c: at = address(); if (at == next) return; pc = at; break;
			case 0x48: m[0x100 | sp--] = a; break;
			case 0x68: a = nz(m[0x100 | ++sp]); break;
			case 0xa9: a = nz(get()); break;
			case 0xa5: a = nz(m[get()]); break;
			case 0xad: a = nz(m[address()]); break;
			case 0xbd: a = nz(m[indexed()]); break;
			case 0xa2: x = nz(get()); break;
			case 0x85: m[get()] = a; break;
			case 0x9d: m[indexed()] = a; break;
			case 0xaa: x = nz(a); break;
			case 0xa8: y = nz(a); break;
			case 0x8a: a = nz(x); break;
			case 0x98: a = nz(y); break;
			case 0xba: x = nz(sp); break;
			case 0xe8: x = nz(static_cast<byte>(x + 1)); break;
			case 0xde: at = indexed(); m[at] = nz(static_cast<byte>(m[at] - 1)); break;
			case 0xfe: at = indexed(); m[at] = nz(static_cast<byte>(m[at] + 1)); break;
			case 0x4a: carry = a & 1; a = nz(a >> 1); break;
			case 0x29: a = nz(a & get()); break;
			case 0x49: a = nz(a ^ get()); break;
			case 0x18: carry = false; break;
			case 0x38: carry = true; break;
			case 0x69: add(get()); break;
			case 0xe9: add(static_cast<byte>(~get())); break;
			case 0xc9: compare(a, get()); break;
			case 0xc5: compare(a, m[get()]); break;
			case 0xdd: compare(a, m[indexed()]); break;
			case 0xe0: compare(x, get()); break;
			case 0xc0: compare(y, get()); break;
			case 0x90: branch(!carry); break;
			case 0xb0: branch(carry); break;
			case 0xd0: branch(!zero); break;
			case 0xf0: branch(zero); break;
			default: throw std::runtime_error("unexpected instruction");
			}
		}
		throw std::runtime_error("handler did not finish");
	}
};

struct Library {
	Bytes rom;
	word pan{}, pan_ex{}, load{}, next{};

	// a screen at rest: camera 0, no pan, player alive, smooth scrolling on
	Machine machine(Bytes script) const {
		Machine cpu;
		std::copy(rom.begin() + offset(0x8000), rom.begin() + offset(0x8000) + 0x4000,
			cpu.m.begin() + 0x8000);
		cpu.load = load; cpu.next = next;
		cpu.script = std::move(script);
		cpu.m[PARKED_X] = 0x00; cpu.m[PARKED_X + 1] = 0xf0;
		cpu.m[DIRECTION] = 0xff; cpu.m[SMOOTH] = 1; cpu.m[PAGE] = 1;
		cpu.m[0xa1] = 0x60;
		cpu.m[0xb2] = 0x11; cpu.m[0xb3] = 0x22; cpu.m[0xb4] = 0x33;
		for (unsigned i{}; i < 256; ++i) cpu.m[OAM + i] = 0x80;
		return cpu;
	}
};

Library build(const std::string& region) {
	Bytes source(0x40010, 0xff);
	put_word(source, 0x8277, 0x9100);
	put_word(source, 0x8273, 0x9120);
	for (unsigned i{}; i < 24; ++i) {
		source[offset(0x9100) + i] = static_cast<byte>(0x40 + i);
		source[offset(0x9120) + i] = 0x87;
	}
	const fe::Config config(EOE_TEST_CONFIG_PATH, "", source, region);

	Library lib;
	lib.rom = source;
	fh::HackManager{}.apply_script_library(config, lib.rom, offset(ORIGIN), {
		fh::HackLib::AtlasDevPanCamera, fh::HackLib::AtlasDevPanCameraEx }, 24);

	const auto table{ [&](word pointer) {
		const auto at{ offset(pointer) };
		return offset(static_cast<word>(lib.rom[at] | lib.rom[at + 1] << 8));
	} };
	const auto low{ table(0x8277) }, high{ table(0x8273) };
	const auto handler{ [&](unsigned opcode) {
		return static_cast<word>(1 + lib.rom[low + opcode] + (lib.rom[high + opcode] << 8));
	} };
	lib.pan = handler(24);
	lib.pan_ex = handler(25);
	lib.load = static_cast<word>(config.constant("rom_iscripts_loadbyte"));
	lib.next = static_cast<word>(config.constant("rom_iscripts_invokenextaction"));
	return lib;
}

// what a refusal must leave alone
bool at_rest(const Machine& cpu) {
	return cpu.log.empty() && cpu.m[0x45] == 0 && cpu.m[0x59] == 0 &&
		cpu.m[0xb2] == 0x11 && cpu.m[0xb3] == 0x22 && cpu.m[0xb4] == 0x33 &&
		cpu.m[OAM + 7] == 0x80;
}

void test_pan(const Library& lib, const std::string& region) {
	for (const byte direction : { byte{ 0 }, byte{ 1 } }) {
		auto cpu{ lib.machine({ direction }) };
		cpu.run(lib.pan);
		require(cpu.read == 1 && cpu.log.empty() && cpu.m[DIRECTION] == direction &&
			cpu.m[0x59] == 1 && cpu.m[0x45] == 0 && cpu.m[0xb4] == 4 &&
			cpu.m[0xb3] == 0x60 && cpu.m[0xb2] == (direction ? 0xf0 : 0x00),
			region + ": pan armed");
	}

	const auto refused{ [&](byte direction, word at, byte value) {
		auto cpu{ lib.machine({ direction }) };
		const byte before{ cpu.m[at] = value };
		cpu.run(lib.pan);
		require(cpu.read == 1 && at_rest(cpu) && cpu.m[at] == before &&
			(at == DIRECTION || cpu.m[DIRECTION] == 0xff), region + ": pan refusal");
	} };
	refused(2, DIRECTION, 0xff);
	refused(1, DIRECTION, 0);      // a pan is armed
	refused(1, DEAD, 1);
	refused(1, SMOOTH, 0);
	refused(1, CAMERA, 8);         // the camera is offset
}

// the steps of each frame of one leg, by the documented rule
std::string leg(unsigned distance, unsigned speed, bool ease) {
	std::string out;
	for (unsigned progress{}; progress < distance;) {
		const unsigned remaining{ distance - progress };
		unsigned steps{ speed };
		if (ease) steps = std::min({ speed, 1 + progress / 8, 1 + (remaining - 1) / 8 });
		steps = std::min(steps, remaining);
		out += std::string(steps, 'S') + 'F';
		progress += steps;
	}
	return out;
}

void test_pan_ex(const Library& lib, const std::string& region) {
	const auto run{ [&](Bytes script, byte camera = 0, unsigned stall = 0) {
		auto cpu{ lib.machine(std::move(script)) };
		cpu.m[CAMERA] = camera; cpu.stall = stall;
		cpu.run(lib.pan_ex);
		require(cpu.read == 4 && cpu.sp == 0xf0, region + ": pan ex operands");
		return cpu;
	} };
	const auto finished{ [&](const Machine& cpu, byte camera, byte sprites) {
		return cpu.m[CAMERA] == camera && cpu.m[DIRECTION] == 0xff &&
			cpu.m[0xb2] == 0x11 && cpu.m[0xb3] == 0x22 && cpu.m[0xb4] == 0x33 &&
			cpu.m[OAM + 3] == 0x80 && cpu.m[OAM + 7] == sprites &&
			cpu.m[OAM + 255] == sprites && cpu.m[OAM + 4] == 0x80;
	} };

	// hold, right: the sprites go left with the background
	auto cpu{ run({ 1, 64, 2, 1 }) };
	require(cpu.log == "F" + leg(64, 2, false) && finished(cpu, 64, 0x40),
		region + ": hold right");
	require(cpu.m[0x45] == 0 && cpu.m[0x59] == 1, region + ": pan ex cursor");

	// hold, left, from an offset camera, at the top speed
	cpu = run({ 0, 48, 4, 1 }, 64);
	require(cpu.log == "F" + leg(48, 4, false) && finished(cpu, 16, 0xb0),
		region + ": hold left");

	// return: out and back, the sprites end where they were
	cpu = run({ 1, 64, 2, 2 });
	require(cpu.log == "F" + leg(64, 2, false) + leg(64, 2, false) &&
		finished(cpu, 0, 0x80), region + ": return");

	// ease, and a distance the speed does not divide
	cpu = run({ 1, 61, 4, 6 });
	require(cpu.log == "F" + leg(61, 4, true) + leg(61, 4, true) &&
		finished(cpu, 0, 0x80), region + ": ease");
	require(leg(61, 4, true).substr(0, 4) == "SFSF", "ease starts at one pixel");

	// across a full screen: the step ends the pan, the handler goes on
	cpu = run({ 1, 32, 2, 1 }, 0xf0);
	require(finished(cpu, 0x10, 0x60), region + ": across a screen");

	// steps that do not move the camera are not counted as pixels
	cpu = run({ 0, 16, 1, 1 }, 0, 4);
	require(finished(cpu, 0xf0, 0x90) &&
		std::count(cpu.log.begin(), cpu.log.end(), 'S') == 20, region + ": seam steps");

	const std::vector<Bytes> bad{
		{ 2, 64, 2, 1 }, { 1, 0, 2, 1 }, { 1, 64, 0, 1 }, { 1, 64, 5, 1 },
		{ 1, 64, 2, 0 }, { 1, 64, 2, 3 }, { 1, 64, 2, 4 }, { 1, 64, 2, 9 }
	};
	for (const auto& script : bad)
		require(at_rest(run(script)), region + ": pan ex operand refusal");

	const auto refused{ [&](word at, byte value) {
		auto state{ lib.machine({ 1, 64, 2, 1 }) };
		state.m[at] = value;
		state.run(lib.pan_ex);
		require(state.read == 4 && state.sp == 0xf0 && at_rest(state) &&
			state.m[at] == value, region + ": pan ex state refusal");
	} };
	refused(DIRECTION, 1);
	refused(DEAD, 1);
	refused(SMOOTH, 0);
}

void test_opcodes() {
	Bytes rom(0x40010, 0xff);
	const fe::Config config(EOE_TEST_CONFIG_PATH, "", rom, "us");
	auto opcodes{ config.bmap("iscript_opcodes") };
	opcodes[0x18] = "Impl=AtlasDevPanCamera";
	opcodes[0x19] = "Impl=AtlasDevPanCameraEx";
	const auto info{ fi::load_iscript_opcodes_from_config(
		opcodes, config.str_map("iscript_opcode_impls")) };

	const std::array<std::size_t, 2> sizes{ 2, 5 };
	for (std::size_t i{}; i < sizes.size(); ++i) {
		const auto& opcode{ info.opcodes.at(static_cast<byte>(0x18 + i)) };
		require(opcode.size() == sizes[i] && opcode.flow == fi::Flow::Continue &&
			!opcode.ends_stream, "opcode shape");
		for (const auto& arg : opcode.args)
			require(arg.type == fi::ArgType::Byte, "operand type");
	}
	for (const char* name : { "AtlasDevPanCamera", "AtlasDevPanCameraEx" })
		klib::str::parse_enum_ci<fh::HackLib>(name);
}
}

int main() {
	try {
		test_opcodes();
		for (const char* region : { "us", "us-rev-a", "eu", "jp" }) {
			const auto lib{ build(region) };
			test_pan(lib, region);
			test_pan_ex(lib, region);
		}
		std::cout << "pan camera regression passed\n";
		return 0;
	} catch (const std::exception& error) {
		std::cerr << error.what() << '\n';
		return 1;
	}
}
