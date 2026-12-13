#include "common/klib/Asm6502.h"
#include "fe/Config.h"
#include "fh/HackManager.h"

#include <array>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

// runs AtlasDevSpawnEntity and AtlasDevDropItem on a small 6502, then what
// the game does after a trigger script: clear the slot in $0378
namespace {
	constexpr word ORIGIN{ 0xad00 };
	constexpr word ENTITIES{ 0x02cc }, CURRENT_SLOT{ 0x0378 };
	constexpr word CHR_PASS{ 0xc28d };
	constexpr byte TRIGGER_SLOT{ 3 };

	void require(bool p_condition, const std::string& p_message) {
		if (!p_condition)
			throw std::runtime_error(p_message);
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
		void push(byte v) { m[0x100 | sp--] = v; }
		byte pull() { return m[0x100 | ++sp]; }
		void rts() { const byte lo{ pull() }; pc = static_cast<word>((lo | pull() << 8) + 1); }

		void step() {
			const byte op{ get() };
			if (op == 0xa9) { a = get(); flags(a); }
			else if (op == 0xad) { a = m[abs()]; flags(a); }
			else if (op == 0xbd) { a = m[static_cast<word>(abs() + x)]; flags(a); }
			else if (op == 0xa2) { x = get(); flags(x); }
			else if (op == 0xae) { x = m[abs()]; flags(x); }
			else if (op == 0x8d) m[abs()] = a;
			else if (op == 0x9d) m[static_cast<word>(abs() + x)] = a;
			else if (op == 0xc9) cmp(get());
			else if (op == 0x29) { a &= get(); flags(a); }
			else if (op == 0x0a) { p = static_cast<byte>((p & ~1) | (a >> 7)); a <<= 1; flags(a); }
			else if (op == 0xca) flags(--x);
			else if (op == 0x48) push(a);
			else if (op == 0x68) { a = pull(); flags(a); }
			else if (op == 0x90) branch(!(p & 1));
			else if (op == 0xf0) branch(p & 2);
			else if (op == 0x10) branch(!(p & 0x80));
			else if (op == 0x4c) pc = abs();
			else if (op == 0x20) { const word to{ abs() }; push((pc - 1) >> 8); push(static_cast<byte>(pc - 1)); pc = to; }
			else throw std::runtime_error("unexpected opcode " + std::to_string(op));
		}
	};

	struct Lib {
		Cpu cpu;
		word load_byte{}, next_action{}, far_call{};
	};

	Lib build(fh::HackLib p_opcode) {
		std::vector<byte> rom(0x40010, 0xff);
		const fe::Config config(EOE_TEST_CONFIG_PATH, "", rom, "us");
		fh::HackManager{}.apply_script_library(config, rom, klib::Asm6502::get_file_offset(12, ORIGIN),
			{ p_opcode }, 24);
		Lib lib;
		lib.load_byte = static_cast<word>(config.constant("rom_iscripts_loadbyte"));
		lib.next_action = static_cast<word>(config.constant("rom_iscripts_invokenextaction"));
		lib.far_call = static_cast<word>(config.constant("rom_vanilla_far_call"));
		for (unsigned i{ 0 }; i < 0x4000; ++i)
			lib.cpu.m[0x8000 + i] = rom[klib::Asm6502::get_file_offset(12, static_cast<word>(0x8000 + i))];
		return lib;
	}

	// a trigger in slot 3 runs the opcode with these script bytes; returns
	// the entity table after the game clears the slot in $0378
	std::array<byte, 8> trigger(const Lib& p_lib, const std::vector<byte>& p_args) {
		Cpu cpu{ p_lib.cpu };
		for (word i{ 0 }; i < 8; ++i)
			cpu.m[ENTITIES + i] = 0xff;
		cpu.m[ENTITIES + TRIGGER_SLOT] = 0x4f;
		cpu.m[CURRENT_SLOT] = TRIGGER_SLOT;
		std::size_t next{ 0 };
		for (int n{ 0 }; cpu.pc != p_lib.next_action; ++n) {
			require(n < 500, "handler never reached the next action");
			if (cpu.pc == p_lib.load_byte) {
				require(next < p_args.size(), "read past the opcode's bytes");
				cpu.a = p_args[next++];
				cpu.flags(cpu.a);
				cpu.rts();
			}
			else if (cpu.pc == p_lib.far_call) {
				// the allocator: the highest free slot, kept in $0378
				const byte lo{ cpu.pull() };
				const word inline_at{ static_cast<word>((lo | cpu.pull() << 8) + 1) };
				byte slot{ 7 };
				while (slot != 0xff && cpu.m[ENTITIES + slot] != 0xff)
					--slot;
				require(slot != 0xff, "allocator called with no free slot");
				cpu.m[CURRENT_SLOT] = slot;
				cpu.m[ENTITIES + slot] = cpu.m[0x038b];
				cpu.pc = static_cast<word>(inline_at + 3);
			}
			else if (cpu.pc == CHR_PASS) {
				cpu.rts(); // the pass saves and restores $0378 ($c28d)
			}
			else
				cpu.step();
		}
		require(next == p_args.size(), "the opcode left bytes unread");
		require(cpu.sp == 0xff, "the opcode left the stack unbalanced");
		cpu.m[ENTITIES + cpu.m[CURRENT_SLOT]] = 0xff;
		std::array<byte, 8> slots{};
		for (word i{ 0 }; i < 8; ++i)
			slots[i] = cpu.m[ENTITIES + i];
		return slots;
	}
}

int main() try {
	const Lib spawn{ build(fh::HackLib::AtlasDevSpawnEntity) };
	auto slots{ trigger(spawn, { 42, 103 }) };
	require(slots[7] == 42, "the spawned entity survives the trigger's own clear");
	require(slots[TRIGGER_SLOT] == 0xff, "the trigger is the one cleared");

	const Lib drop{ build(fh::HackLib::AtlasDevDropItem) };
	slots = trigger(drop, { 2, 5, 154 });
	require(slots[7] == 2, "the dropped item survives the trigger's own clear");
	require(slots[TRIGGER_SLOT] == 0xff, "the trigger is the one cleared after a drop");

	std::cout << "spawn entity regression passed\n";
	return 0;
}
catch (const std::exception& ex) {
	std::cerr << ex.what() << '\n';
	return 1;
}
