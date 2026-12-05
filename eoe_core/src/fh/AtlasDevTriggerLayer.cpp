#include "AtlasDevFrameScheduler.h"
#include "HackManager.h"
#include "fh_constants.h"
#include "fe/Config.h"
#include "fe/Game.h"
#include "fe/fe_constants.h"
#include "fe/nes_constants.h"
#include "common/klib/Asm6502.h"
#include "common/klib/Kstring.h"

#include <algorithm>
#include <array>
#include <format>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

// runs a script .entrypoint when a condition holds on a screen, with no npc,
// door or sign. every line reaches the installer; the first one installs the
// whole layer from the project's list, the others install nothing.
namespace {
	const std::string NAME{ "AtlasDevTriggerLayer" };
	constexpr std::size_t MAX_TRIGGERS{ 15 };
	constexpr word MAX_WORLD{ 254 }, MAX_SCREEN{ 254 }, MAX_HOLD{ 988 }, MAX_FLAG{ 247 }, MAX_ADDR{ 0x07ff };
	constexpr byte ANY_SCREEN{ 0xff }, REPEAT{ 0x80 };
	constexpr byte TRIGGER_EVENT{ 4 }, SCRIPT_BANK{ 12 };
	constexpr word PENDING{ 0x04f8 }, LASTSCR{ 0x04f9 }, LASTWORLD{ 0x04fa }, ACTIVE{ 0x04fb };
	constexpr std::array<word, 2> TIMER{ 0x04fc, 0x04fd };
	constexpr byte ROW_SIZE{ 8 }, SETTLE_TICKS{ 8 }, LFSR_TAPS{ 0x1d }, ENTITY_SLOTS{ 8 };

	// the screen event dispatcher; the bound and the two table operands may differ
	constexpr word DISPATCHER{ fh::ROM::GameLoop_RunScreenEventHandlers };
	constexpr word BOUND{ fh::ROM::GameLoop_RunScreenEventHandlers_CMP_06 + 1 };
	constexpr word TABLE_HI{ fh::ROM::GameLoop_RunScreenEventHandlers_LDA_EventTable + 1 }, TABLE_LO{ TABLE_HI + 4 };
	const std::vector<std::optional<byte>> DISPATCHER_CODE{ 0xad, 0x2e, 0x04, 0xc9, 0xff, 0xf0, 0x10, 0x29, 0x7f,
		0x0a, 0xc9, std::nullopt, 0xb0, 0x09, 0xa8, 0xb9, std::nullopt, std::nullopt, 0x48, 0xb9, std::nullopt,
		std::nullopt, 0x48, 0x60 };

	enum Op : byte { ALWAYS, BELOW, ATLEAST, ANY, NONE, ENTITIES, CHANCE, NOT };

	// hold in 4-frame ticks; cond is repeat<<7 | op<<4
	struct Trigger { byte world, screen, hold, script, cond; word addr; byte param; };
	struct Layer { std::vector<Trigger> triggers; std::optional<byte> flag; std::optional<fh::GeneralHack> sram_line; };

	const std::map<std::string, word> NAMES{
		{ "x", 0x009e }, { "y", 0x00a1 }, { "hp", 0x0431 }, { "mp", 0x039a }, { "items", 0x03c6 },
		{ "buttons", 0x0016 }, { "invincible", 0x00ad }, { "quest", 0x042d }, { "specials", 0x042c },
		{ "ointment", 0x0427 }, { "glove", 0x0428 }, { "wingboots", 0x0429 }, { "hourglass", 0x042a },
		{ "weapon", 0x03c8 } };
	const std::map<std::string, Op> COMPARISONS{
		{ "below", BELOW }, { "atleast", ATLEAST }, { "any", ANY }, { "none", NONE }, { "not", NOT } };
	const std::vector<std::string> PARAMS{ "world", "screen", "script", "hold", "repeat", "test", "below",
		"atleast", "any", "none", "not", "atmost", "odds", "ifflag", "ifnotflag", "flag", "sram" };

	[[noreturn]] void fail(const std::string& p_why) { throw std::runtime_error(NAME + ": " + p_why); }

	word number(const fh::GeneralHack& p_hack, const std::string& p_id, word p_max) {
		int value{ -1 };
		try { value = klib::str::parse_numeric(p_hack.get_string(p_id)); }
		catch (const std::exception&) {}
		if (value < 0 || value > p_max)
			fail(std::format("{} must be 0 to {}", p_id, p_max));
		return static_cast<word>(value);
	}

	bool same_line(const fh::GeneralHack& p_a, const fh::GeneralHack& p_b) {
		return std::ranges::all_of(PARAMS, [&](const std::string& id) {
			return p_a.has_param(id) == p_b.has_param(id)
				&& (!p_a.has_param(id) || p_a.get_string(id) == p_b.get_string(id));
		});
	}

	// a line with nothing but flag= or sram= sets up the layer and adds no trigger
	bool layer_only(const fh::GeneralHack& p_hack) {
		const auto layer = [](const std::string& id) { return id == "flag" || id == "sram"; };
		return std::ranges::none_of(PARAMS, [&](const std::string& id) {
			return !layer(id) && p_hack.has_param(id);
		}) && (p_hack.has_param("flag") || p_hack.has_param("sram"));
	}

	Trigger read_trigger(const fh::GeneralHack& p_hack) {
		for (const char* id : { "world", "screen", "script" })
			if (!p_hack.has_param(id))
				fail(std::format("{} is required", id));
		Trigger t{};
		t.world = static_cast<byte>(number(p_hack, "world", MAX_WORLD));
		t.screen = p_hack.get_string("screen") == "any" ? ANY_SCREEN : static_cast<byte>(number(p_hack, "screen", MAX_SCREEN));
		const word script{ number(p_hack, "script", 255) };
		if (script == 0)
			fail("script must be 1 to 255");
		t.script = static_cast<byte>(script);
		const word hold{ p_hack.has_param("hold") ? number(p_hack, "hold", MAX_HOLD) : word{ 0 } };
		if (hold % 4)
			fail(std::format("hold must be a multiple of 4, 0 to {}", MAX_HOLD));
		t.hold = static_cast<byte>(hold / 4);
		const bool repeat{ p_hack.bool_or("repeat", false) };

		const std::size_t conditions{ static_cast<std::size_t>(std::ranges::count_if(
			std::vector<std::string>{ "test", "ifflag", "ifnotflag" },
			[&](const std::string& id) { return p_hack.has_param(id); })) };
		if (conditions > 1)
			fail("a line takes one of test, ifflag and ifnotflag");
		std::vector<std::string> comparisons;
		for (const char* id : { "below", "atleast", "any", "none", "not", "atmost", "odds" })
			if (p_hack.has_param(id))
				comparisons.push_back(id);

		Op op{ ALWAYS };
		if (p_hack.has_param("test")) {
			if (comparisons.size() != 1)
				fail("test takes exactly one of below, atleast, any, none, not, atmost and odds");
			const auto& test{ p_hack.get_string("test") };
			const auto& cmp{ comparisons.front() };
			t.param = static_cast<byte>(number(p_hack, cmp, 255));
			if (test == "entities") {
				if (cmp != "atmost")
					fail("test=entities takes atmost");
				op = ENTITIES;
			}
			else if (test == "chance") {
				if (cmp != "odds")
					fail("test=chance takes odds");
				op = CHANCE;
			}
			else {
				if (cmp == "atmost" || cmp == "odds")
					fail(std::format("{} goes with test={}", cmp, cmp == "atmost" ? "entities" : "chance"));
				op = COMPARISONS.at(cmp);
				if (NAMES.contains(test))
					t.addr = NAMES.at(test);
				else {
					int addr{ -1 };
					try { addr = klib::str::parse_numeric(test); }
					catch (const std::exception&) {}
					if (addr < 0 || addr > MAX_ADDR)
						fail(std::format("test={} is not a name or an address $0000 to ${:04x}", test, MAX_ADDR));
					t.addr = static_cast<word>(addr);
				}
			}
		}
		else if (!comparisons.empty())
			fail(std::format("{} needs a test", comparisons.front()));
		else
			for (const auto& [id, flag_op] : { std::pair<const char*, Op>{ "ifflag", ANY }, { "ifnotflag", NONE } })
				if (p_hack.has_param(id)) {
					const word flag{ number(p_hack, id, MAX_FLAG) };
					op = flag_op;
					t.addr = static_cast<word>(fh::RAM::Flags + (flag >> 3));
					t.param = static_cast<byte>(1 << (flag & 7));
				}
		t.cond = static_cast<byte>((repeat ? REPEAT : 0) | (op << 4));
		return t;
	}

	Layer read_layer(const std::vector<fh::GeneralHack>& p_project) {
		Layer layer;
		for (const auto& hack : p_project) {
			if (hack.get_type() != fh::GeneralHackLib::AtlasDevTriggerLayer)
				continue;
			if (hack.has_param("flag")) {
				if (layer.flag.has_value())
					fail("flag goes on one line only");
				layer.flag = static_cast<byte>(number(hack, "flag", MAX_FLAG));
			}
			if (hack.has_param("sram")) {
				if (layer.sram_line.has_value())
					fail("sram goes on one line only");
				layer.sram_line = hack;
			}
			if (!layer_only(hack))
				layer.triggers.push_back(read_trigger(hack));
		}
		if (layer.triggers.empty())
			fail("no trigger lines");
		if (layer.triggers.size() > MAX_TRIGGERS)
			fail(std::format("{} triggers, at most {}", layer.triggers.size(), MAX_TRIGGERS));
		// the watcher has one lane for the screen's row and one for the world's any row
		for (std::size_t i{ 0 }; i < layer.triggers.size(); ++i)
			for (std::size_t j{ 0 }; j < i; ++j) {
				const auto& t{ layer.triggers[i] };
				if (t.world != layer.triggers[j].world || t.screen != layer.triggers[j].screen)
					continue;
				if (t.screen == ANY_SCREEN)
					fail(std::format("world {} has two screen=any triggers", static_cast<int>(t.world)));
				fail(std::format("world {} screen {} has two triggers", static_cast<int>(t.world),
					static_cast<int>(t.screen)));
			}
		return layer;
	}

	bool dispatcher_is_stock(const std::vector<byte>& p_rom) {
		const auto at{ klib::Asm6502::get_file_offset(15, DISPATCHER) };
		for (std::size_t i{ 0 }; i < DISPATCHER_CODE.size(); ++i)
			if (DISPATCHER_CODE[i].has_value() && p_rom.at(at + i) != *DISPATCHER_CODE[i])
				return false;
		const auto bound{ p_rom.at(klib::Asm6502::get_file_offset(15, BOUND)) };
		return bound % 2 == 0 && bound >= 6
			&& klib::Asm6502::read_word(p_rom, 15, TABLE_HI) == klib::Asm6502::read_word(p_rom, 15, TABLE_LO) + 1;
	}

	// main loop side: disarms before the script runs, so the watcher can queue the next one
	void emit_handler(klib::Asm6502& c, word p_mmc1) {
		c.lda_abs(PENDING);
		c.beq("@done");
		c.tay();
		c.lda_imm(0x00);
		c.sta_abs(PENDING);
		c.lda_imm(0xff);
		c.sta_abs(fh::RAM::CurrentScreen_SpecialEventID);
		c.lda_abs(fh::RAM::CurrentROMBank);
		c.pha();
		c.ldx_imm(SCRIPT_BANK);
		c.jsr(p_mmc1);
		c.tya();
		c.jsr(fh::ROM::IScripts_Begin);
		c.pla();
		c.tax();
		c.jsr(p_mmc1);
		c.label("@done");
		c.rts();
	}

	// copies the dispatcher's table to p_cpu_addr with the handler in slot 4.
	// slot 3 keeps a tilemap change handler, or gets an rts until one comes
	word install_lane(std::vector<byte>& p_rom, word p_cpu_addr, word p_handler, std::vector<word> p_entries) {
		klib::Asm6502 code;
		word next{ static_cast<word>(p_cpu_addr + 2 * (TRIGGER_EVENT + 1)) };
		if (p_entries.size() == TRIGGER_EVENT - 1) {
			code.rts();
			p_entries.push_back(static_cast<word>(next - 1));
			next = code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 15, next);
		}
		p_entries.push_back(static_cast<word>(p_handler - 1));
		for (const word entry : p_entries)
			code.dw(entry);
		code.apply_hack_and_clear(p_rom, 15, p_cpu_addr);

		code.cmp_imm(static_cast<byte>(p_entries.size() * 2));
		code.apply_hack_and_clear(p_rom, 15, fh::ROM::GameLoop_RunScreenEventHandlers_CMP_06);
		code.lda_abs_y(static_cast<word>(p_cpu_addr + 1));
		code.pha();
		code.lda_abs_y(p_cpu_addr);
		code.pha();
		code.apply_hack_and_clear(p_rom, 15, fh::ROM::GameLoop_RunScreenEventHandlers_LDA_EventTable);
		return next;
	}

	bool tests_address(const Trigger& p_trigger) {
		const byte op{ static_cast<byte>((p_trigger.cond >> 4) & 0x07) };
		return op != ALWAYS && op != ENTITIES && op != CHANCE;
	}

	// nmi side, on the scheduler's POST chain with bank 9 mapped. every 4th
	// frame: rescan the rows on a world or screen change, then count down the
	// two picked rows and fire. p_table is the rows' address, 0 to size it
	void emit_watcher(klib::Asm6502& c, const Layer& p_layer, bool p_chained, word p_chain_target, word p_table) {
		constexpr byte WORLD{ fh::RAM::ZP_CurrentWorld }, SCREEN{ fh::RAM::ZP_CurrentScreen };
		constexpr word EVENT{ fh::RAM::CurrentScreen_SpecialEventID };
		auto field = [p_table](byte p_field) { return static_cast<word>(p_table + p_field); };

		// hp is 0 on the title screen and while the hero dies
		c.lda_abs(fh::RAM::PlayerHP);
		c.beq("@out");
		if (p_layer.flag.has_value()) {
			c.lda_abs(static_cast<word>(fh::RAM::Flags + (*p_layer.flag >> 3)));
			c.and_imm(static_cast<byte>(1 << (*p_layer.flag & 7)));
			c.beq("@out");
		}
		c.lda_abs(fh::afs::RAM_CNT_LO);
		c.and_imm(0x03);
		c.beq("@tick");
		c.label("@out");
		if (p_chained)
			c.jmp(p_chain_target);
		else
			c.rts();

		// a fire not taken yet: screen setup writes $ff over the event, so
		// arm it again, but only over an idle event
		c.label("@tick");
		c.lda_abs(PENDING);
		c.beq("@track");
		c.lda_abs(EVENT);
		c.cmp_imm(0xff);
		c.bne("@out");
		c.lda_imm(TRIGGER_EVENT);
		c.sta_abs(EVENT);
		c.bne("@out");

		// the screen is kept inverted, so the boot value 0 cannot match screen 0
		c.label("@track");
		c.lda_zp(WORLD);
		c.cmp_abs(LASTWORLD);
		c.bne("@rescan");
		c.lda_zp(SCREEN);
		c.eor_imm(0xff);
		c.cmp_abs(LASTSCR);
		c.bne("@rescan");
		c.jmp("@steady");
		c.label("@rescan");
		c.lda_zp(WORLD);
		c.sta_abs(LASTWORLD);
		c.lda_zp(SCREEN);
		c.eor_imm(0xff);
		c.sta_abs(LASTSCR);

		// lane 0 (high nibble) takes the first row naming this screen, lane 1
		// the first any row of this world; $f is idle. x = row offset, y = row
		c.lda_imm(0xff);
		c.sta_abs(ACTIVE);
		c.ldx_imm(0x00);
		c.ldy_imm(0x00);
		c.label("@scan");
		c.lda_abs_x(field(0));
		c.cmp_imm(0xff);
		c.beq("@steady");
		c.cmp_zp(WORLD);
		c.bne("@next");
		c.lda_abs_x(field(1));
		c.cmp_imm(ANY_SCREEN);
		c.beq("@any_screen");
		c.cmp_zp(SCREEN);
		c.bne("@next");
		c.lda_abs(ACTIVE);
		c.and_imm(0xf0);
		c.cmp_imm(0xf0);
		c.bne("@next");
		c.lda_abs(ACTIVE);
		c.and_imm(0x0f);
		c.sta_abs(ACTIVE);
		c.tya();
		c.asl_a();
		c.asl_a();
		c.asl_a();
		c.asl_a();
		c.ora_abs(ACTIVE);
		c.sta_abs(ACTIVE);
		c.jsr("@hold");
		c.clc();
		c.adc_imm(SETTLE_TICKS);
		c.sta_abs(TIMER[0]);
		c.bne("@next");
		c.label("@any_screen");
		c.lda_abs(ACTIVE);
		c.and_imm(0x0f);
		c.cmp_imm(0x0f);
		c.bne("@next");
		c.lda_abs(ACTIVE);
		c.and_imm(0xf0);
		c.sta_abs(ACTIVE);
		c.tya();
		c.ora_abs(ACTIVE);
		c.sta_abs(ACTIVE);
		c.jsr("@hold");
		c.clc();
		c.adc_imm(SETTLE_TICKS);
		c.sta_abs(TIMER[1]);
		c.label("@next");
		c.txa();
		c.clc();
		c.adc_imm(ROW_SIZE);
		c.tax();
		c.iny();
		c.bne("@scan");

		// each lane settles for 8 ticks, then counts the hold down while the
		// condition holds and restarts it when not. 0 means fired
		c.label("@steady");
		for (std::size_t lane{ 0 }; lane < TIMER.size(); ++lane) {
			const auto end{ std::format("@end{}", lane) }, check{ std::format("@check{}", lane) },
				held{ std::format("@held{}", lane) };
			c.lda_abs(ACTIVE);
			if (lane == 0) {
				c.lsr_a();
				c.lsr_a();
				c.lsr_a();
				c.lsr_a();
			}
			else
				c.and_imm(0x0f);
			c.cmp_imm(0x0f);
			c.beq(end);
			c.asl_a();
			c.asl_a();
			c.asl_a();
			c.tax();
			c.lda_abs(TIMER[lane]);
			c.beq(end);
			c.lda_abs(PENDING);
			c.bne(end);
			c.jsr("@hold");
			c.cmp_abs(TIMER[lane]);
			c.bcs(check);
			c.dec_abs(TIMER[lane]);
			c.bne(end);
			c.label(check);
			c.jsr("@cond");
			c.bcs(held);
			c.jsr("@hold");
			c.sta_abs(TIMER[lane]);
			c.bne(end);
			c.label(held);
			c.dec_abs(TIMER[lane]);
			c.bne(end);
			c.jsr("@fire");
			c.lda_abs_x(field(4));
			c.bpl(end);
			c.jsr("@hold");
			c.sta_abs(TIMER[lane]);
			c.label(end);
		}
		c.jmp("@out");

		// a = the row's hold in ticks, at least 1. x = row offset
		c.label("@hold");
		c.lda_abs_x(field(2));
		c.bne("@hold_set");
		c.lda_imm(0x01);
		c.label("@hold_set");
		c.rts();

		// hand the row's script to the handler, arming the event only over an
		// idle one; the re-arm above covers the rest
		c.label("@fire");
		c.lda_abs_x(field(3));
		c.sta_abs(PENDING);
		c.lda_abs(EVENT);
		c.cmp_imm(0xff);
		c.bne("@fired");
		c.lda_imm(TRIGGER_EVENT);
		c.sta_abs(EVENT);
		c.label("@fired");
		c.rts();

		// carry set when the row's condition holds. x = row offset, kept
		c.label("@cond");
		c.lda_abs_x(field(4));
		c.and_imm(0x70);
		c.bne("@test");
		c.label("@true");
		c.sec();
		c.rts();
		c.label("@test");
		c.cmp_imm(static_cast<byte>(ENTITIES << 4));
		c.beq("@entities");
		c.cmp_imm(static_cast<byte>(CHANCE << 4));
		c.beq("@chance");
		c.pha();
		c.jsr("@read");
		c.tay();
		c.pla();
		c.cmp_imm(static_cast<byte>(BELOW << 4));
		c.beq("@below");
		c.cmp_imm(static_cast<byte>(ATLEAST << 4));
		c.beq("@atleast");
		c.cmp_imm(static_cast<byte>(ANY << 4));
		c.beq("@any_bit");
		c.cmp_imm(static_cast<byte>(NONE << 4));
		c.beq("@no_bit");
		c.tya();
		c.cmp_abs_x(field(7));
		c.bne("@true");
		c.label("@false");
		c.clc();
		c.rts();
		c.label("@no_bit");
		c.tya();
		c.and_abs_x(field(7));
		c.beq("@true");
		c.bne("@false");
		c.label("@any_bit");
		c.tya();
		c.and_abs_x(field(7));
		c.bne("@true");
		c.beq("@false");
		c.label("@below");
		c.tya();
		c.cmp_abs_x(field(7));
		c.bcc("@true");
		c.bcs("@false");
		c.label("@atleast");
		c.tya();
		c.cmp_abs_x(field(7));
		c.rts();

		// odds/256 per tick from the scheduler counter and the hero's x, no state
		c.label("@chance");
		c.lda_abs(fh::afs::RAM_CNT_LO);
		c.eor_zp(fh::RAM::ZP_PlayerX);
		for (int step{ 0 }; step < 3; ++step) {
			const auto next{ std::format("@lfsr{}", step) };
			c.asl_a();
			c.bcc(next);
			c.eor_imm(LFSR_TAPS);
			c.label(next);
		}
		c.cmp_abs_x(field(7));
		c.bcc("@true");
		c.bcs("@false");

		// occupied entity slots ($ff is empty) at most param
		c.label("@entities");
		c.lda_abs_x(field(7));
		c.tay();
		c.txa();
		c.pha();
		c.ldx_imm(static_cast<byte>(ENTITY_SLOTS - 1));
		c.label("@slot");
		c.lda_abs_x(fh::RAM::EntitySlotActive);
		c.cmp_imm(0xff);
		c.beq("@empty");
		c.dey();
		c.bmi("@crowded");
		c.label("@empty");
		c.dex();
		c.bpl("@slot");
		c.pla();
		c.tax();
		c.sec();
		c.rts();
		c.label("@crowded");
		c.pla();
		c.tax();
		c.clc();
		c.rts();

		// a = the byte at the row's address: rts into the row's lda/rts stub
		c.label("@read");
		c.lda_abs_x(field(6));
		c.pha();
		c.lda_abs_x(field(5));
		c.pha();
		c.rts();
		for (std::size_t i{ 0 }; i < p_layer.triggers.size(); ++i)
			if (tests_address(p_layer.triggers[i])) {
				c.label(std::format("@stub{}", i));
				c.lda_abs(p_layer.triggers[i].addr);
				c.rts();
			}

		// world, screen, hold, script, cond, stub address - 1, param; $ff ends
		c.label("@table");
		for (std::size_t i{ 0 }; i < p_layer.triggers.size(); ++i) {
			const auto& t{ p_layer.triggers[i] };
			for (const byte value : { t.world, t.screen, t.hold, t.script, t.cond })
				c.db(value);
			if (tests_address(t))
				c.dw(std::format("@stub{}", i), -1);
			else
				c.dw(word{ 0 });
			c.db(t.param);
		}
		c.db(0xff);
		// a POST role installed later takes the first run of free $ff bytes
		c.db(0x00);
	}

	// a screen or npc bundle with screen event 4 would run the handler
	void refuse_event_users(const fe::Game& p_game) {
		auto ours = [](const fe::Sprite_set& p_set) {
			return p_set.m_command_byte.has_value() && (*p_set.m_command_byte & 0x7f) == TRIGGER_EVENT;
		};
		for (std::size_t world{ 0 }; world < p_game.m_chunks.size(); ++world)
			for (std::size_t screen{ 0 }; screen < p_game.m_chunks[world].m_screens.size(); ++screen)
				if (ours(p_game.m_chunks[world].m_screens[screen].m_sprite_set))
					fail(std::format("world {} screen {} uses screen event {}", world, screen, TRIGGER_EVENT));
		for (std::size_t bundle{ 0 }; bundle < p_game.m_npc_bundles.size(); ++bundle)
			if (ours(p_game.m_npc_bundles[bundle]))
				fail(std::format("npc bundle {} uses screen event {}", bundle, TRIGGER_EVENT));
	}

	bool first_line(const std::vector<fh::GeneralHack>& p_project, const fh::GeneralHack& p_hack) {
		const auto first{ std::ranges::find_if(p_project, [](const fh::GeneralHack& h) {
			return h.get_type() == fh::GeneralHackLib::AtlasDevTriggerLayer; }) };
		if (first == p_project.end())
			fail("the project's hack list was not given to the hack manager");
		return same_line(*first, p_hack);
	}
}

word fh::HackManager::install_AtlasDevTriggerLayer(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
	const fh::GeneralHack& p_hack, const fe::Game* p_game) {
	using namespace fh::afs;
	if (!first_line(m_project_hacks, p_hack))
		return cpu_addr;
	const auto layer{ read_layer(m_project_hacks) };
	// an expanded region keeps the code of the region it was expanded from
	auto region{ p_config.get_region() };
	if (region.ends_with("-512")) region.resize(region.size() - 4);
	if (region != "us" && region != "us-rev-a" && region != "eu" && region != "jp")
		fail(std::format("the {} configuration is not supported", region));
	const bool expanded{ p_rom.size() == fe::nc::EXPANDED_ROM_SIZE };
	const byte banks{ expanded ? fe::nc::EXPANDED_BANK_COUNT : fe::nc::VANILLA_BANK_COUNT };
	if ((!expanded && p_rom.size() != fe::nc::VANILLA_ROM_SIZE) || p_rom[0] != 'N' || p_rom[1] != 'E' ||
		p_rom[2] != 'S' || p_rom[3] != 0x1a || p_rom[4] != banks || p_rom[5] != 0 ||
		(p_rom[6] & 0xf4) != 0x10 || (p_rom[7] & 0xf0) != 0)
		fail("requires a 256 KiB or editor-expanded 512 KiB MMC1 cartridge without a trainer");
	// bank 31 is the fixed bank whenever a bank above 15 is switched in
	if (expanded && !p_config.boolean_or(fe::c::ID_DUPLICATE_STATIC_BANK, false))
		fail("a 512 KiB rom needs a region that copies bank 15 into bank 31");
	const word base{ find_base(p_rom) };
	if (base == 0)
		fail("requires AtlasDevFrameScheduler earlier in the list");
	if (!dispatcher_is_stock(p_rom))
		fail(std::format("the screen event dispatcher at ${:04x} is not vanilla", DISPATCHER));
	const auto entries{ read_screen_event_handler_addrs(p_config, p_rom) };
	if (entries.size() > TRIGGER_EVENT)
		fail(std::format("screen event {} is taken", TRIGGER_EVENT));
	if (p_game != nullptr)
		refuse_event_users(*p_game);
	const auto scheduler{ klib::Asm6502::get_file_offset(15, base) };
	const auto chain{ validate_post_chain_state(p_rom, scheduler, base, NAME.c_str()) };

	// the rows' address is known once the body has a place
	klib::Asm6502 sizing;
	emit_watcher(sizing, layer, chain.chained, chain.target, 0);
	const word org{ find_pristine_post_bank9_org(p_rom, sizing.size()) };
	if (org == 0)
		fail("no free bank 9 window");
	klib::Asm6502 watcher;
	emit_watcher(watcher, layer, chain.chained, chain.target, static_cast<word>(org + sizing.label_position("@table")));
	klib::Asm6502 handler;
	emit_handler(handler, cfg_word(p_config, fh::c::ID_ROM_MMC1_UPDATEROMBANK));
	// sram=true moves only the handler: the tilemap change subsystem reads the table from bank 15
	const auto place{ place_hack(p_config, p_rom, layer.sram_line.value_or(p_hack), NAME, cpu_addr, handler.size(), 0) };

	watcher.apply_hack_and_clear(p_rom, 9, org);
	p_rom[scheduler + OFF_POST] = org & 0xff;
	p_rom[scheduler + OFF_POST + 1] = org >> 8;
	p_rom[scheduler + OFF_POSTARMED] = 0x01;
	return install_lane(p_rom, install_placed(p_rom, handler, place, cpu_addr, NAME), place.addr, entries);
}
