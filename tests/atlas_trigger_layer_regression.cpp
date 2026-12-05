#include "common/klib/Asm6502.h"
#include "fe/Config.h"
#include "fe/Game.h"
#include "fh/AtlasDevFrameScheduler.h"
#include "fh/GeneralHack.h"
#include "fh/HackManager.h"
#include "fh/TilemapChanges.h"

#include <cstddef>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

// installs the layer on a blank rom with the scheduler's sites and the screen
// event dispatcher: the lines it takes and refuses, the event table, the
// handler and the bank 9 body. a refusal must leave the rom alone
namespace {
	constexpr word ORG{ 0xfcce }, SRAM_CODE{ 0x6806 };
	constexpr std::size_t ROM_SIZE{ 0x40010 }, EXPANDED_ROM_SIZE{ 0x80010 }, HANDLER_SIZE{ 35 }, TRAMPOLINE{ 9 };
	const std::string SCHEDULER{ "AtlasDevFrameScheduler\n" };
	const std::string LINE{ "AtlasDevTriggerLayer world=0 screen=1 script=2" };

	void require(bool c, const std::string& m) { if (!c) throw std::runtime_error(m); }

	std::vector<byte> from_hex(const std::string& p_hex) {
		std::vector<byte> out;
		for (std::size_t i{ 0 }; i + 1 < p_hex.size(); i += 2)
			out.push_back(static_cast<byte>(std::stoi(p_hex.substr(i, 2), nullptr, 16)));
		return out;
	}

	void put(std::vector<byte>& rom, byte bank, word cpu, const std::vector<byte>& bytes) {
		const auto off{ klib::Asm6502::get_file_offset(bank, cpu) };
		for (std::size_t i{ 0 }; i < bytes.size(); ++i) rom[off + i] = bytes[i];
	}

	// an unexpanded mmc1 header, the scheduler's two nmi sites and the
	// screen event dispatcher with its three vanilla entries
	std::vector<byte> vanilla_rom() {
		std::vector<byte> rom(ROM_SIZE, 0xff);
		const std::vector<byte> header{ 'N', 'E', 'S', 0x1a, 16, 0, 0x10, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
		for (std::size_t i{ 0 }; i < header.size(); ++i) rom[i] = header[i];
		put(rom, 15, 0xc9af, from_hex("a9078d1440"));
		put(rom, 15, 0xc9de, from_hex("8d0120a55a"));
		put(rom, 15, 0xef4b, from_hex("ad2e04c9fff010297f0ac906b009a8b964ef48b963ef486068ef9defd3ef"));
		return rom;
	}

	// the editor's expansion appends banks 16 to 31 and declares 32 banks
	std::vector<byte> expanded(std::vector<byte> rom) {
		rom.resize(EXPANDED_ROM_SIZE, 0xff);
		rom[4] = 32;
		return rom;
	}

	fe::Config config(const std::vector<byte>& rom, const std::string& region) {
		fe::Config result;
		result.load_definitions(EOE_TEST_CONFIG_PATH, "");
		result.set_region(region);
		result.load_config_data(EOE_TEST_CONFIG_PATH, "", rom);
		return result;
	}

	// sram starts the sram code area, as the SRAM hack or an sram rom does
	fh::GeneralHackUsage install(std::vector<byte>& rom, const std::string& spec, const std::string& region = "us",
		const fe::Game* game = nullptr, bool sram = false) {
		const auto all{ fh::parse_general_hacks(spec) };
		const auto cfg{ config(rom, region) };
		fh::HackManager manager;
		manager.set_project_hacks(all);
		if (sram)
			manager.init_sram_state(cfg);
		return manager.install_general_hacks(cfg, rom, 15, ORG, 0xffe0, fh::filter_general_hacks(15, all), game);
	}

	void refused(std::vector<byte> rom, const std::string& spec, const std::string& why,
		const std::string& region = "us", const fe::Game* game = nullptr, bool sram = false) {
		const auto before{ rom };
		std::string message;
		try { install(rom, spec, region, game, sram); } catch (const std::exception& e) { message = e.what(); }
		require(message.starts_with("AtlasDevTriggerLayer: "), "must refuse: " + why + " (got '" + message + "')");
		require(rom == before, "refusal must not write: " + why);
	}

	void installs(const std::string& spec, const std::string& why) {
		auto rom{ vanilla_rom() };
		try { install(rom, spec); }
		catch (const std::exception& e) { throw std::runtime_error("must install: " + why + ": " + e.what()); }
	}

	word rd(const std::vector<byte>& rom, word cpu) { return klib::Asm6502::read_word(rom, 15, cpu); }

	std::vector<byte> bytes_at(const std::vector<byte>& rom, word cpu, std::size_t n) {
		const auto off{ klib::Asm6502::get_file_offset(15, cpu) };
		return { rom.begin() + off, rom.begin() + off + n };
	}

	// the dispatcher's table: lo operand at $ef5f, hi operand at $ef5b, bound at $ef56
	std::vector<word> table(const std::vector<byte>& rom) {
		require(rd(rom, 0xef5b) == rd(rom, 0xef5f) + 1, "hi operand is not the lo operand + 1");
		std::vector<word> out;
		for (std::size_t i{ 0 }; i < bytes_at(rom, 0xef56, 1)[0] / 2u; ++i)
			out.push_back(rd(rom, static_cast<word>(rd(rom, 0xef5f) + 2 * i)));
		return out;
	}

	const std::vector<word> VANILLA_ENTRIES{ 0xef68, 0xef9d, 0xefd3 };

	// a table of p_entries at $cb0c, like kaimitai's tilemap change subsystem leaves it
	std::vector<byte> rom_with_table(const std::vector<word>& p_entries) {
		auto rom{ vanilla_rom() };
		for (std::size_t i{ 0 }; i < p_entries.size(); ++i)
			put(rom, 15, static_cast<word>(0xcb0c + 2 * i), { static_cast<byte>(p_entries[i]), static_cast<byte>(p_entries[i] >> 8) });
		put(rom, 15, 0xef56, { static_cast<byte>(p_entries.size() * 2) });
		put(rom, 15, 0xef5b, { 0x0d, 0xcb });
		put(rom, 15, 0xef5f, { 0x0c, 0xcb });
		return rom;
	}

	// the scheduler core's file offset and where its POST lane points
	struct Post { std::size_t core; word org; };
	Post post(const std::vector<byte>& rom) {
		const auto core{ klib::Asm6502::get_file_offset(15, fh::afs::find_base(rom)) };
		return { core, static_cast<word>(rom[core + fh::afs::OFF_POST] | rom[core + fh::afs::OFF_POST + 1] << 8) };
	}

	std::vector<byte> bank9(const std::vector<byte>& rom, word cpu, std::size_t n) {
		const auto off{ klib::Asm6502::get_file_offset(9, cpu) };
		return { rom.begin() + off, rom.begin() + off + n };
	}

	std::vector<byte> row(byte world, byte screen, byte hold, byte script, byte cond, word addr, byte param) {
		return { world, screen, hold, script, cond, static_cast<byte>(addr), static_cast<byte>(addr >> 8), param };
	}

	// gate, 4-frame tick, then the tail every exit goes through
	constexpr std::size_t TAIL{ 12 };
	const std::string PROLOGUE{ "ad3104f007addb042903f00160" };
	const std::string PROLOGUE_FLAG30{ "ad3104f00ead04012940f007addb042903f00160" };
	// reviewed against role_body in tools/build_trigger_table.py, with the hp gate and the byte after $ff
	constexpr std::size_t ALWAYS_SIZE{ 493 };
	const std::string ALWAYS_BODY{
		"ad3104f007addb042903f00160adf804f00ead2e04c9ffd0f3a9048d2e04d0eca524cdfa04d00ca56349ffcdf904d003"
		"4cae80a5248dfa04a56349ff8df904a9ff8dfb04a200a000bde381c9fff05fc524d053bde481c9fff02bc563d048adfb"
		"0429f0c9f0d03fadfb04290f8dfb04980a0a0a0a0dfb048dfb04203b811869088dfc04d021adfb04290fc90fd018adfb"
		"0429f08dfb04980dfb048dfb04203b811869088dfd048a186908aac8d09aadfb044a4a4a4ac90ff03b0a0a0aaaadfc04"
		"f032adf804d02d203b81cdfc04b005cefc04d020205681b008203b818dfc04d013cefc04d00e204381bde7811006203b"
		"818dfc04adfb04290fc90ff03b0a0a0aaaadfd04f032adf804d02d203b81cdfd04b005cefd04d020205681b008203b81"
		"8dfd04d013cefd04d00e204381bde7811006203b818dfd044c0c80bde581d002a90160bde6818df804ad2e04c9ffd005"
		"a9048d2e0460bde7812970d0023860c950f05ac960f03b4820da81a868c910f024c920f028c930f014c940f00898ddea"
		"81d0da1860983dea81f0d2d0f6983dea81d0caf0ee98ddea8190c2b0e698ddea8160addb04459e0a9002491d0a900249"
		"1d0a9002491dddea8190a2b0c6bdea81a88a48a207bdcc02c9fff003883007ca10f368aa386068aa1860bde98148bde8"
		"8148600001000200000000ff00" };

	std::string lines(std::size_t n) {
		std::string out{ SCHEDULER };
		for (std::size_t i{ 0 }; i < n; ++i)
			out += "AtlasDevTriggerLayer world=0 screen=" + std::to_string(i) + " script=2\n";
		return out;
	}
}

int main() {
	try {
		// refuses_without_scheduler
		refused(vanilla_rom(), LINE, "no AtlasDevFrameScheduler earlier in the list");
		refused(vanilla_rom(), LINE + "\nAtlasDevFrameScheduler", "the scheduler after the layer");

		// refuses_bad_lines
		for (const auto& [bad, why] : std::vector<std::pair<std::string, std::string>>{
			{ "world=0 screen=1 script=0", "script 0 is the nothing-pending value" },
			{ "world=0 screen=1 script=256", "script above 255" },
			{ "screen=1 script=2", "a missing world" },
			{ "world=0 script=2", "a missing screen" },
			{ "world=0 screen=1", "a missing script" },
			{ "world=255 screen=1 script=2", "world 255 ends the table" },
			{ "world=0 screen=foo script=2", "a screen that is neither a number nor any" },
			{ "world=0 screen=1 script=2 hold=6", "hold not a multiple of 4" },
			{ "world=0 screen=1 script=2 hold=992", "hold above 988" },
			{ "world=0 screen=1 script=2 test=hp", "a test without a comparison" },
			{ "world=0 screen=1 script=2 below=3", "a comparison without a test" },
			{ "world=0 screen=1 script=2 test=hp below=3 atleast=1", "two comparisons" },
			{ "world=0 screen=1 script=2 test=hp below=3 ifflag=1", "a test and a flag condition" },
			{ "world=0 screen=1 script=2 ifflag=1 ifnotflag=2", "two flag conditions" },
			{ "world=0 screen=1 script=2 test=$0800 below=1", "an address above $07ff" },
			{ "world=0 screen=1 script=2 test=nosuch below=1", "an unknown name" },
			{ "world=0 screen=1 script=2 test=textbox below=1", "textbox: screen loads write $0213 too" },
			{ "world=0 screen=1 script=2 test=hp below=256", "a comparison value above 255" },
			{ "world=0 screen=1 script=2 ifflag=248", "ifflag above 247" },
			{ "world=0 screen=1 script=2 flag=248", "flag above 247" },
			{ "world=0 screen=1 script=2 odds=3", "odds without test=chance" },
			{ "world=0 screen=1 script=2 test=hp odds=3", "odds with another test" },
			{ "world=0 screen=1 script=2 atmost=1", "atmost without test=entities" },
			{ "world=0 screen=1 script=2 test=entities below=3", "entities takes atmost" },
			{ "world=0 screen=1 script=2 test=chance below=3", "chance takes odds" },
			{ "world=0 screen=1 script=2 test=chance", "chance without odds" } })
			refused(vanilla_rom(), SCHEDULER + "AtlasDevTriggerLayer " + bad, why);
		installs(SCHEDULER + "AtlasDevTriggerLayer world=0 screen=any script=2 test=chance odds=3 repeat=true",
			"screen=any with chance");
		installs(SCHEDULER + "AtlasDevTriggerLayer world=254 screen=$0c script=255 hold=988 test=$07ff any=$80",
			"the top of every range");
		installs(SCHEDULER + "AtlasDevTriggerLayer world=0 screen=1 script=2 test=entities atmost=1\n"
			"AtlasDevTriggerLayer world=0 screen=2 script=3 ifnotflag=247", "entities and ifnotflag");

		// refuses_sixteenth
		installs(lines(15), "15 triggers");
		refused(vanilla_rom(), lines(16), "a 16th trigger");

		// refuses_two_layer_flags
		refused(vanilla_rom(), SCHEDULER + LINE + " flag=30\nAtlasDevTriggerLayer world=0 screen=2 script=3 flag=30",
			"flag on two lines");
		installs(SCHEDULER + LINE + " flag=30\nAtlasDevTriggerLayer world=0 screen=2 script=3", "flag on one line");
		installs(SCHEDULER + "AtlasDevTriggerLayer flag=30\n" + LINE, "flag on a line of its own");
		refused(vanilla_rom(), SCHEDULER + "AtlasDevTriggerLayer flag=30", "a flag and no trigger");

		// refuses_shared_lane: a screen keeps one row, a world one any row
		refused(vanilla_rom(), SCHEDULER + LINE + "\nAtlasDevTriggerLayer world=0 screen=1 script=3 hold=60",
			"two rows on one screen");
		refused(vanilla_rom(), SCHEDULER + "AtlasDevTriggerLayer world=0 screen=any script=2\n"
			"AtlasDevTriggerLayer world=0 screen=any script=3", "two any rows in one world");
		installs(SCHEDULER + LINE + "\nAtlasDevTriggerLayer world=1 screen=1 script=3", "one screen in two worlds");
		installs(SCHEDULER + LINE + "\nAtlasDevTriggerLayer world=0 screen=any script=3", "a screen row and an any row");

		// table_from_vanilla
		{
			auto rom{ vanilla_rom() };
			install(rom, SCHEDULER + LINE);
			require(bytes_at(rom, 0xef56, 1)[0] == 0x0a, "bound is not $0a");
			const auto t{ table(rom) };
			require(t.size() == 5, "table does not hold five entries");
			for (std::size_t i{ 0 }; i < 3; ++i)
				require(t[i] == VANILLA_ENTRIES[i], "vanilla entry " + std::to_string(i) + " changed");
			require(bytes_at(rom, static_cast<word>(t[3] + 1), 1)[0] == 0x60, "slot 3 is not an rts placeholder");

			// handler_bytes
			require(bytes_at(rom, static_cast<word>(t[4] + 1), 35) == from_hex(
				"adf804f01da8a9008df804a9ff8d2e04ad000148a20c201acc9820428268aa201acc60"),
				"handler bytes changed");
		}

		// table_keeps_slot3
		{
			auto rom{ rom_with_table({ 0xef68, 0xef9d, 0xefd3, 0xe893 }) };
			install(rom, SCHEDULER + LINE);
			const auto t{ table(rom) };
			require(t.size() == 5 && t[3] == 0xe893, "slot 3 was not kept");
			require(bytes_at(rom, static_cast<word>(t[4] + 1), 3) == from_hex("adf804"), "slot 4 is not ours");
		}

		// refuses_full_table
		refused(rom_with_table({ 0xef68, 0xef9d, 0xefd3, 0xe893, 0xe893 }), SCHEDULER + LINE, "five entries present");

		// refuses_changed_dispatcher
		{
			auto rom{ vanilla_rom() };
			put(rom, 15, 0xef59, { 0xea });
			refused(rom, SCHEDULER + LINE, "a dispatcher that is not vanilla");
		}

		// slot3_and_slot4_coexist, also with the handler in sram
		for (const bool sram : { false, true }) {
			auto rom{ vanilla_rom() };
			install(rom, SCHEDULER + LINE + (sram ? " sram=true" : ""), "us", nullptr, sram);
			const word ours{ table(rom)[4] };
			fh::TilemapChanges changes;
			changes.add_flag(0, 1, 0);
			changes.add_change(0, 1, 0, 2, 3, 4);
			fh::HackManager{}.apply_tilemap_change_subsystem(config(rom, "us"), rom, changes);
			const auto t{ table(rom) };
			require(rd(rom, 0xef5f) == 0xcb0c, "tilemap changes did not move the table to $cb0c");
			require(t.size() == 5 && t[3] == 0xe893 && t[4] == ours, "slot 3 and slot 4 do not coexist");
			for (std::size_t i{ 0 }; i < 3; ++i)
				require(t[i] == VANILLA_ENTRIES[i], "vanilla entry changed after tilemap changes");
		}

		// refuses_screen_event4: a screen or npc bundle whose event is 4 would take the slot
		{
			fe::Game game;
			game.m_chunks.resize(2);
			game.m_chunks[1].m_screens.resize(3);
			game.m_chunks[1].m_screens[2].m_sprite_set.m_command_byte = 0x01;
			auto rom{ vanilla_rom() };
			install(rom, SCHEDULER + LINE, "us", &game);
			game.m_chunks[1].m_screens[2].m_sprite_set.m_command_byte = 0x04;
			refused(vanilla_rom(), SCHEDULER + LINE, "a screen with event 4", "us", &game);
			game.m_chunks[1].m_screens[2].m_sprite_set.m_command_byte = 0x01;
			game.m_npc_bundles.resize(1);
			game.m_npc_bundles[0].m_command_byte = 0x84;
			refused(vanilla_rom(), SCHEDULER + LINE, "an npc bundle with event $84", "us", &game);
		}

		// claims_post
		{
			auto plain{ vanilla_rom() }, rom{ vanilla_rom() };
			install(plain, SCHEDULER);
			install(rom, SCHEDULER + LINE);
			const auto [core, org] = post(rom);
			require(org >= 0x8000 && org < 0xc000 && bank9(rom, org, 3) == from_hex("ad3104"), "POST does not point at the watcher");
			require(rom[core + fh::afs::OFF_POSTARMED] == 1, "POST is not armed");
			for (std::size_t i{ 0 }; i < fh::afs::CORE_SIZE; ++i)
				if (i != fh::afs::OFF_POST && i != fh::afs::OFF_POST + 1 && i != fh::afs::OFF_POSTARMED)
					require(rom[core + i] == plain[core + i], "the watcher changed a scheduler byte other than POST");
		}

		// chains_post
		{
			auto tint{ vanilla_rom() }, rom{ vanilla_rom() }, alone{ vanilla_rom() };
			install(tint, SCHEDULER + "AtlasDevInfectedTint");
			install(rom, SCHEDULER + "AtlasDevInfectedTint\n" + LINE);
			install(alone, SCHEDULER + LINE);
			const word to{ post(tint).org };
			require(bank9(rom, static_cast<word>(post(rom).org + TAIL), 3) == std::vector<byte>{ 0x4c, static_cast<byte>(to), static_cast<byte>(to >> 8) },
				"the chained watcher does not end in a jmp to the tint");
			require(bank9(alone, static_cast<word>(post(alone).org + TAIL), 1) == from_hex("60"), "the watcher alone does not end in rts");
		}

		// keeps_body_under_later_roles: a later POST role takes the first run of
		// free $ff bytes in bank 9, whatever the last row holds
		for (const auto& [last, size] : std::vector<std::pair<std::string, std::size_t>>{
			{ LINE, ALWAYS_SIZE }, { "AtlasDevTriggerLayer world=0 screen=1 script=2 test=x any=$ff", ALWAYS_SIZE + 4 } }) {
			auto alone{ vanilla_rom() }, rom{ vanilla_rom() };
			install(alone, SCHEDULER + last);
			install(rom, SCHEDULER + last + "\nAtlasDevInfectedTint");
			const word org{ post(alone).org };
			require(bank9(rom, org, size) == bank9(alone, org, size), "a later POST role overwrote the watcher: " + last);
		}

		// emission_pins: one always row in full, then what each kind changes
		{
			auto rom{ vanilla_rom() };
			install(rom, SCHEDULER + LINE);
			require(bank9(rom, post(rom).org, ALWAYS_SIZE) == from_hex(ALWAYS_BODY), "the watcher body changed");
			require(bank9(rom, post(rom).org, PROLOGUE.size() / 2) == from_hex(PROLOGUE), "the prologue changed");
		}
		struct Kind { std::string line; byte screen, cond; std::string stub; byte param; };
		for (const Kind& k : std::vector<Kind>{
			{ "world=0 screen=1 script=2 test=hp below=20", 1, 0x10, "ad310460", 20 },
			{ "world=0 screen=1 script=2 test=entities atmost=1", 1, 0x50, "", 1 },
			{ "world=0 screen=1 script=2 test=chance odds=3 repeat=true", 1, 0xe0, "", 3 },
			{ "world=0 screen=1 script=2 ifnotflag=40", 1, 0x40, "ad060160", 0x01 },
			{ "world=0 screen=any script=2", 0xff, 0x00, "", 0 } }) {
			auto rom{ vanilla_rom() };
			install(rom, SCHEDULER + "AtlasDevTriggerLayer " + k.line);
			const auto stub{ from_hex(k.stub) };
			const word end{ static_cast<word>(post(rom).org + ALWAYS_SIZE + stub.size()) };
			const word stub_at{ static_cast<word>(end - 10 - stub.size()) };
			auto want{ stub };
			const auto r{ row(0, k.screen, 0, 2, k.cond, stub.empty() ? 0 : static_cast<word>(stub_at - 1), k.param) };
			want.insert(want.end(), r.begin(), r.end());
			want.push_back(0xff);
			want.push_back(0x00);
			require(bank9(rom, stub_at, want.size()) == want, "stub and row for '" + k.line + "' changed");
		}
		{
			auto rom{ vanilla_rom() };
			install(rom, SCHEDULER + LINE + " flag=30");
			require(bank9(rom, post(rom).org, PROLOGUE_FLAG30.size() / 2) == from_hex(PROLOGUE_FLAG30), "the flag prologue changed");
			require(bank9(rom, static_cast<word>(post(rom).org + ALWAYS_SIZE + 7 - 10), 9) == from_hex("0001000200000000ff"),
				"the flag row moved");
		}

		// rows_layout
		{
			auto rom{ vanilla_rom() };
			install(rom, SCHEDULER + "AtlasDevTriggerLayer world=0 screen=1 script=2 hold=240\n"
				"AtlasDevTriggerLayer world=2 screen=any script=20 test=chance odds=3 repeat=true");
			require(bank9(rom, static_cast<word>(post(rom).org + ALWAYS_SIZE + 8 - 18), 17) ==
				from_hex("00013c020000000002ff0014e0000003ff"), "two rows are not laid out as two 8-byte rows and $ff");
		}

		// refuses_other_regions
		refused(expanded(vanilla_rom()), SCHEDULER + LINE, "the en-transl configuration", "en-transl");
		refused(expanded(vanilla_rom()), SCHEDULER + LINE, "a 512 KiB rom in a 256 KiB region");
		auto banks32{ vanilla_rom() };
		banks32[4] = 32;
		refused(banks32, SCHEDULER + LINE, "a 256 KiB rom with 32 prg banks");
		auto banks16{ expanded(vanilla_rom()) };
		banks16[4] = 16;
		refused(banks16, SCHEDULER + LINE, "a 512 KiB rom with 16 prg banks", "us-512");
		for (const std::string region : { "us-rev-a", "eu", "jp" }) {
			auto rom{ vanilla_rom() };
			install(rom, SCHEDULER + LINE, region);
		}

		// expanded_regions: a 512 KiB rom gets the bytes a 256 KiB one gets
		{
			auto plain{ vanilla_rom() };
			install(plain, SCHEDULER + LINE);
			for (const std::string region : { "us-512", "us-rev-a-512", "eu-512", "jp-512" }) {
				auto rom{ expanded(vanilla_rom()) };
				install(rom, SCHEDULER + LINE, region);
				require(rom == expanded(plain), "the 512 KiB install differs from the 256 KiB one: " + region);
			}
		}

		// sram_handler: the handler goes to the sram code area through its backing
		// bank, and bank 15 keeps the table and the rts
		struct Layout { std::string region; bool expand; byte bank; word addr; };
		for (const Layout& layout : { Layout{ "us", false, 9, 0xa700 }, Layout{ "us-512", true, 27, 0x8000 } }) {
			const auto& region{ layout.region };
			const auto base{ layout.expand ? expanded(vanilla_rom()) : vanilla_rom() };
			auto plain{ base }, rom{ base };
			const auto bank15{ install(plain, SCHEDULER + LINE, region).bank_used };
			const auto usage{ install(rom, SCHEDULER + LINE + " sram=true", region, nullptr, true) };
			require(usage.sram_used == HANDLER_SIZE && usage.bank_used + HANDLER_SIZE == bank15 + TRAMPOLINE,
				"the handler did not move from bank 15 to sram: " + region);
			require(table(rom)[4] == SRAM_CODE - 1, "slot 4 does not enter the sram code area: " + region);
			const auto backing{ klib::Asm6502::get_file_offset(layout.bank, layout.addr) };
			require(std::vector<byte>(rom.begin() + backing, rom.begin() + backing + HANDLER_SIZE) ==
				bytes_at(plain, static_cast<word>(table(plain)[4] + 1), HANDLER_SIZE), "the sram copy is not the handler: " + region);
		}

		// refuses_sram: without sram support, and on two lines
		refused(vanilla_rom(), SCHEDULER + LINE + " sram=true", "sram=true without sram support");
		refused(vanilla_rom(), SCHEDULER + LINE + " sram=true\nAtlasDevTriggerLayer world=0 screen=2 script=3 sram=false",
			"sram on two lines", "us", nullptr, true);

		// sram_line: sram goes on any one line, or a line of its own
		for (const auto& spec : { SCHEDULER + "AtlasDevTriggerLayer sram=true\n" + LINE,
			SCHEDULER + LINE + "\nAtlasDevTriggerLayer world=0 screen=2 script=3 sram=true" }) {
			auto rom{ vanilla_rom() };
			require(install(rom, spec, "us", nullptr, true).sram_used == HANDLER_SIZE, "sram=true was not taken: " + spec);
		}
	}
	catch (const std::exception& e) {
		std::cerr << "atlas_trigger_layer_regression: " << e.what() << '\n';
		return 1;
	}
	std::cout << "atlas_trigger_layer_regression: ok\n";
	return 0;
}
