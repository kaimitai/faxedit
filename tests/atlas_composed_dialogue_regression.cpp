#include "common/klib/Asm6502.h"
#include "common/klib/Kstring.h"
#include "fe/Config.h"
#include "fh/HackManager.h"
#include "fi/Opcode.h"

#include <algorithm>
#include <format>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using Bytes = std::vector<byte>;
constexpr word ORIGIN{ 0xad00 };
constexpr word BEGIN{ 0x8242 };
constexpr word OPEN{ 0x0185 };
constexpr std::size_t HELPER_SIZE{ 56 };
constexpr std::size_t SAY_TEXT_SIZE{ 20 };
constexpr std::size_t SAY_WORD_SIZE{ 72 };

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

byte lo(word value) { return static_cast<byte>(value); }
byte hi(word value) { return static_cast<byte>(value >> 8); }

void require_bytes(const Bytes& rom, word cpu, const Bytes& expected, const std::string& what) {
	const auto at{ rom.begin() + offset(cpu) };
	if (std::equal(expected.begin(), expected.end(), at))
		return;
	std::string got;
	for (std::size_t i{ 0 }; i < expected.size(); ++i)
		got += std::format("{:02x} ", at[i]);
	throw std::runtime_error(what + ": got " + got);
}

Bytes blank_rom() {
	Bytes rom(0x40010, 0xff);
	put_word(rom, 0x8277, 0x9100);
	put_word(rom, 0x8273, 0x9120);
	return rom;
}

// assembles the scripts, then runs the hack pass, which adds the Begin hook.
// returns the hook's address
word install(const fe::Config& config, Bytes& rom, const std::vector<fh::HackLib>& library) {
	auto manager{ fh::HackManager::create(config, rom, true) };
	const auto end{ manager.apply_script_library(config, rom, offset(ORIGIN), library, 24) };
	require_bytes(rom, BEGIN, Bytes(6, 0xff), "script assembly leaves begin alone");
	const word hook{ static_cast<word>(ORIGIN + end - offset(ORIGIN)) };
	manager.install_general_hacks(config, rom, 12, hook, 0xc000, {});
	return hook;
}

// the text routines differ between regions, so each one is checked
void test_region(const std::string& region, word load, word pump, word gate,
	word reset, word show_next) {
	Bytes rom{ blank_rom() };
	const fe::Config config(EOE_TEST_CONFIG_PATH, "", rom, region);
	require(config.constant("rom_iscripts_loadbyte") == load, region + ": operand loader");
	require(config.constant("rom_iscripts_updateportraitanimation") == pump, region + ": portrait tick");
	require(config.constant("rom_text_check_continuegate") == gate, region + ": continue gate");
	require(config.constant("rom_messages_load_reset") == reset, region + ": box reset");
	require(config.constant("rom_textbox_shownextchar") == show_next, region + ": glyph tick");
	require(config.constant("hack_script_composed_line_ram_addr") == OPEN, region + ": message byte");

	const word hook{ install(config, rom, { fh::HackLib::AtlasDevSayText,
		fh::HackLib::AtlasDevSayWord, fh::HackLib::AtlasDevMsgWaitDismiss }) };

	const word next{ static_cast<word>(config.constant("rom_iscripts_invokenextaction")) };
	const word vars{ static_cast<word>(config.constant("hack_script_var_ram_addr")) };

	// the Begin hook clears the registers, then the message byte
	require_bytes(rom, BEGIN, { 0x4c, lo(hook), hi(hook), 0xea, 0xea, 0xea }, region + ": begin patch");
	require_bytes(rom, hook, {
		0x48,
		0xa9, 0x00,
		0xa2, 0x07,
		0x9d, lo(vars), hi(vars),
		0xca,
		0x10, 0xfa,
		0x8d, lo(OPEN), hi(OPEN),
		0x68,
		0xc9, 0xff,
		0xd0, 0x02,
		0xa9, 0x1f,
		0x4c, lo(BEGIN + 6), hi(BEGIN + 6)
		}, region + ": begin hook");

	const word helper{ ORIGIN };
	const word pump_loop{ helper + 33 };
	require_bytes(rom, helper, {
		0xa5, 0xec, 0x8d, 0x18, 0x02,   // the string
		0xa5, 0xed, 0x8d, 0x19, 0x02,
		0xa9, 0x00, 0x8d, 0x14, 0x02,
		0xad, lo(OPEN), hi(OPEN),     // first fragment?
		0xd0, 0x08,
		0xa9, 0x01, 0x8d, lo(OPEN), hi(OPEN),
		0x20, lo(reset), hi(reset),
		0xa9, 0x01, 0x8d, 0x13, 0x02,   // @continue
		0x20, lo(pump), hi(pump),       // @pump
		0x20, lo(show_next), hi(show_next),
		0xad, 0x13, 0x02,
		0xf0, 0x0b,
		0xad, 0x15, 0x02,               // a <p>
		0xf0, 0xf0,
		0x20, lo(gate), hi(gate),
		0x4c, lo(pump_loop), hi(pump_loop),
		0x60
		}, region + ": stream helper");

	const word say_text{ helper + HELPER_SIZE };
	require_bytes(rom, say_text, {
		0x20, lo(load), hi(load), 0x85, 0xec,
		0x20, lo(load), hi(load), 0x85, 0xed,
		0x05, 0xec,
		0xf0, 0x03,
		0x20, lo(helper), hi(helper),
		0x4c, lo(next), hi(next)
		}, region + ": say text");

	const word say_word{ say_text + SAY_TEXT_SIZE };
	const word skip{ say_word + 0x37 };
	require_bytes(rom, say_word, {
		0x20, lo(load), hi(load),       // register
		0xc9, 0x08, 0x90, 0x04,
		0xa9, 0xff, 0xd0, 0x0a,         // a bad register picks nothing
		0xaa, 0xbd, lo(vars), hi(vars),
		0xc9, 0x08, 0x90, 0x02,
		0xa9, 0xff,                     // so does a value above 7
		0x85, 0xee,
		0xa9, 0x00, 0x85, 0xec, 0x85, 0xed,
		0xa2, 0x00,
		0x20, lo(load), hi(load), 0x48, // @read: all eight are read
		0x20, lo(load), hi(load), 0x48,
		0x8a, 0xc5, 0xee, 0xd0, 0x09,
		0x68, 0x85, 0xed, 0x68, 0x85, 0xec,
		0x4c, lo(skip), hi(skip),
		0x68, 0x68,
		0xe8, 0xe0, 0x08, 0xd0, 0xe3,
		0xa5, 0xec, 0x05, 0xed,
		0xf0, 0x03,
		0x20, lo(helper), hi(helper),
		0x4c, lo(next), hi(next)
		}, region + ": say word");

	const word dismiss{ say_word + SAY_WORD_SIZE };
	require_bytes(rom, dismiss, {
		0xa9, 0x00, 0x8d, 0x13, 0x02,
		0x20, lo(pump), hi(pump),       // @wait
		0x20, lo(gate), hi(gate),
		0x90, 0xf8,
		0xa9, 0x00, 0x8d, lo(OPEN), hi(OPEN),
		0x4c, lo(next), hi(next)
		}, region + ": wait dismiss");
}

// with no fragment opcode the Begin hook is unchanged
void test_hook_without_dialogue() {
	Bytes rom{ blank_rom() };
	const fe::Config config(EOE_TEST_CONFIG_PATH, "", rom, "us");
	const word hook{ install(config, rom, { fh::HackLib::AtlasDevSetVar }) };
	require_bytes(rom, hook + 9, { 0x10, 0xfa, 0x68, 0xc9, 0xff }, "plain begin hook");
}

void test_opcodes() {
	Bytes rom(0x40010, 0xff);
	const fe::Config config(EOE_TEST_CONFIG_PATH, "", rom, "us");
	auto opcodes{ config.bmap("iscript_opcodes") };
	opcodes[0x18] = "Impl=AtlasDevSayText";
	opcodes[0x19] = "Impl=AtlasDevSayWord";
	opcodes[0x1a] = "Impl=AtlasDevMsgWaitDismiss";
	const auto info{ fi::load_iscript_opcodes_from_config(
		opcodes, config.str_map("iscript_opcode_impls")) };

	const auto& say_text{ info.opcodes.at(0x18) };
	require(say_text.args.size() == 1 && say_text.size() == 3 &&
		say_text.args[0].type == fi::ArgType::Short &&
		say_text.args[0].domain == fi::ArgDomain::TextPointer, "say text shape");

	const auto& say_word{ info.opcodes.at(0x19) };
	require(say_word.args.size() == 9 && say_word.size() == 18 &&
		say_word.args[0].type == fi::ArgType::Byte, "say word shape");
	for (std::size_t i{ 1 }; i < say_word.args.size(); ++i)
		require(say_word.args[i].domain == fi::ArgDomain::TextPointer, "say word pointers");

	const auto& dismiss{ info.opcodes.at(0x1a) };
	require(dismiss.args.empty() && dismiss.size() == 1 &&
		dismiss.flow == fi::Flow::Continue && !dismiss.ends_stream, "wait dismiss shape");

	for (const char* name : { "AtlasDevSayText", "AtlasDevSayWord", "AtlasDevMsgWaitDismiss" })
		klib::str::parse_enum_ci<fh::HackLib>(name);

	// an address does not fit in a Byte
	bool rejected{ false };
	try {
		auto bad{ config.bmap("iscript_opcodes") };
		bad[0x18] = "Mnemonic=Bad,Args=Byte:TextPointer";
		fi::load_iscript_opcodes_from_config(bad, config.str_map("iscript_opcode_impls"));
	}
	catch (const std::exception&) {
		rejected = true;
	}
	require(rejected, "byte text pointer rejected");
}
}

int main() {
	try {
		test_opcodes();
		test_hook_without_dialogue();
		test_region("us", 0x87a4, 0x87b0, 0x992a, 0xf434, 0xf466);
		test_region("us-rev-a", 0x87a4, 0x87b0, 0x996e, 0xf434, 0xf466);
		test_region("eu", 0x87a4, 0x87b0, 0x996e, 0xf434, 0xf466);
		test_region("jp", 0x877c, 0x8788, 0x9d51, 0xf541, 0xf55a);
		std::cout << "composed dialogue regression passed\n";
		return 0;
	} catch (const std::exception& error) {
		std::cerr << error.what() << '\n';
		return 1;
	}
}
