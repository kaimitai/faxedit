#include "HackManager.h"
#include "fh_constants.h"
#include "fe/Config.h"
#include "common/klib/Asm6502.h"
#include "common/klib/Kstring.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <format>
#include <initializer_list>
#include <iterator>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

// the pages run their own frame loop while the game is paused, so no ram is
// claimed. on close they give back the window geometry at $0208-$020c, the y
// of sprites 1 to 63 (sprite 0 is the status bar split) and zero page
// $de-$e0, $e2-$e4 and $e6-$ef: the far call keeps a, x and y in $de-$e0 on
// US and in $e2-$e4 on US rev A and EU, and the window routines use the
// rest. the trampoline saves $0100 itself and uses $e5. JP is refused, its
// window routines differ.
namespace {
	const std::string NAME{ "AtlasDevDebugPages" };
	constexpr byte BANK15{ 15 }, PAGE_BANK{ 9 }, WINDOW_BANK{ 12 };
	constexpr int MAX_FLAG{ 247 };
	constexpr std::size_t MAX_WATCH{ 16 }, WIDTH{ 26 };

	constexpr byte BUTTON_B{ 0x40 }, BUTTON_SELECT{ 0x20 }, BUTTON_START{ 0x10 };
	constexpr byte SPRITE_SIZE{ 4 }, HIDDEN_Y{ 0xf0 };

	// x, y, width and height of the window, then the closed flag; the window
	// is AtlasDevFaxOptions'. text runs from x 3, 26 tiles wide
	constexpr std::array<word, 5> GEOMETRY{ fh::RAM::TextBox_X, fh::RAM::TextBox_Y, fh::RAM::TextBox_Width,
		fh::RAM::TextBox_Height, fh::RAM::TextBox_Closed };
	constexpr std::array<byte, 4> WINDOW{ 2, 6, 28, 22 };
	constexpr byte TEXT_X{ 3 }, TITLE_Y{ 8 }, FIRST_Y{ 10 }, CONTROLS_Y{ 25 };

	// the font tiles
	constexpr byte SPACE{ 0x00 }, COLON{ 0x3a }, LETTER_A{ 0x10 }, DIGIT_0{ 0x30 };
	// a line is x, y, its width in tiles, then tiles, VALUE lo hi for a byte
	// shown as two hex digits, and END
	constexpr byte VALUE{ 0xfe }, END{ 0xff };

	// the line's text pointer, and the address of the value being shown
	constexpr byte LINE_LO{ fh::RAM::ZP_Temp_Int24_L }, LINE_HI{ fh::RAM::ZP_Temp_Int24_M };
	constexpr byte VALUE_LO{ fh::RAM::ZP_Temp_Int24_U }, VALUE_HI{ fh::RAM::ZP_ef };
	constexpr byte POS_X{ fh::RAM::ZP_ea }, POS_Y{ fh::RAM::ZP_eb };

	constexpr std::array<byte, 16> SAVED_ZP{
		fh::RAM::ZP_BankedCallSavedA, fh::RAM::ZP_BankedCallSavedX, fh::RAM::ZP_BankedCallSavedY,
		fh::RAM::ZP_e2, fh::RAM::ZP_e3, fh::RAM::ZP_e4, fh::RAM::ZP_e6, fh::RAM::ZP_e7,
		fh::RAM::ZP_e8, fh::RAM::ZP_e9, POS_X, POS_Y, LINE_LO, LINE_HI, VALUE_LO, VALUE_HI };

	// jsr Sprites_FlipRanges
	constexpr std::array<byte, 3> PAUSE_ORIG{ 0x20, 0xa8, 0xcb };
	// the far call reloads the saved a, x and y this far in, then jumps to its target
	constexpr word FAR_CALL_RELOAD{ 0x3e };
	constexpr byte JMP{ 0x4c };

	[[noreturn]] void fail(const std::string& p_why) { throw std::runtime_error(NAME + ": " + p_why); }

	bool matches(const std::vector<byte>& p_rom, byte p_bank, word p_addr, std::initializer_list<byte> p_bytes) {
		auto off{ klib::Asm6502::get_file_offset(p_bank, p_addr) };
		for (const byte b : p_bytes)
			if (off >= p_rom.size() || p_rom[off++] != b)
				return false;
		return true;
	}

	void require_code(const std::vector<byte>& p_rom, byte p_bank, word p_addr, std::initializer_list<byte> p_bytes) {
		if (!matches(p_rom, p_bank, p_addr, p_bytes))
			fail(std::format("the game code at bank {} ${:04x} differs from the US, US rev A and EU ROMs, "
				"the only ones supported", p_bank, p_addr));
	}

	// the far call keeps a, x and y in $de-$e0 or in $e2-$e4
	void require_far_call(const std::vector<byte>& p_rom, word p_far_call) {
		for (const byte zp : { fh::RAM::ZP_BankedCallSavedA, fh::RAM::ZP_e2 }) {
			const byte x{ static_cast<byte>(zp + 1) }, y{ static_cast<byte>(zp + 2) };
			if (matches(p_rom, BANK15, p_far_call, { 0x85, zp, 0x86, x, 0x84, y, 0x68, 0x85, 0xec })
				&& matches(p_rom, BANK15, static_cast<word>(p_far_call + FAR_CALL_RELOAD), { 0xa5, zp, 0xa6, x, 0xa4, y, 0x60 }))
				return;
		}
		fail(std::format("the far call at ${:04x} differs from the US, US rev A and EU ROMs, the only ones supported",
			p_far_call));
	}

	byte tile(char c) {
		if (c >= 'A' && c <= 'Z')
			return static_cast<byte>(LETTER_A + (c - 'A'));
		if (c >= '0' && c <= '9')
			return static_cast<byte>(DIGIT_0 + (c - '0'));
		if (c == ' ')
			return SPACE;
		if (c == ':')
			return COLON;
		throw std::logic_error(std::format("{}: the font has no '{}'", NAME, c));
	}

	// one line of a page: text, and bytes shown as two hex digits
	struct Line {
		byte x{ TEXT_X }, y{};
		std::vector<byte> data;
		std::size_t width{ 0 };
		bool live{ false };

		Line& text(const std::string& p_text) {
			for (const char c : p_text)
				data.push_back(tile(c));
			width += p_text.size();
			return *this;
		}
		// a value of several bytes, high byte first
		Line& value(std::initializer_list<word> p_addrs) {
			for (const word addr : p_addrs) {
				data.push_back(VALUE);
				data.push_back(static_cast<byte>(addr & 0xff));
				data.push_back(static_cast<byte>(addr >> 8));
				width += 2;
			}
			live = true;
			return *this;
		}
	};

	std::string hex4(word p_value) { return std::format("{:04X}", p_value); }

	// the label column of the player page
	std::string label(const std::string& p_text, std::size_t p_width) {
		return p_text + std::string(p_width - p_text.size(), ' ');
	}

	std::vector<Line> entities_page() {
		using namespace fh::RAM;
		std::vector<Line> lines;
		lines.push_back(Line{ .y = FIRST_Y }.text("SLOT ID  X   Y   HP"));
		for (byte slot{ 0 }; slot < 8; ++slot) {
			Line line{ .x = static_cast<byte>(TEXT_X + 1), .y = static_cast<byte>(FIRST_Y + 2 + slot) };
			line.text(std::format("{}   ", slot)).value({ static_cast<word>(EntitySlotActive + slot) })
				.text("  ").value({ static_cast<word>(ZP_EntityX + slot) })
				.text("  ").value({ static_cast<word>(ZP_EntityY + slot) })
				.text("  ").value({ static_cast<word>(EntityHealth + slot) });
			lines.push_back(line);
		}
		return lines;
	}

	std::vector<Line> player_page() {
		using namespace fh::RAM;
		std::vector<Line> lines;
		auto row = [&](byte p_row) -> Line& {
			lines.push_back(Line{ .y = static_cast<byte>(FIRST_Y + 2 * p_row) });
			return lines.back();
		};
		row(0).text(label("WORLD", 7)).value({ ZP_CurrentWorld }).text("   ").text(label("SCREEN", 7)).value({ ZP_CurrentScreen });
		row(1).text(label("X", 7)).value({ ZP_PlayerPosX }).text("   ").text(label("Y", 7)).value({ ZP_PlayerPosY });
		row(2).text(label("HP", 7)).value({ PlayerHP, PlayerHPFraction }).text(" ").text(label("MP", 7)).value({ PlayerMana });
		row(3).text(label("GOLD", 7)).value({ PlayerGold_U, PlayerGold_M, PlayerGold_L });
		row(4).text(label("XP", 7)).value({ PlayerXP_U, PlayerXP_L });
		row(5).text(label("STATE", 7)).value({ ZP_PlayerState }).text("   ").text(label("STATUS", 7)).value({ ZP_PlayerStatus });
		return lines;
	}

	// two addresses to a line
	std::vector<Line> watch_page(const std::vector<word>& p_watch) {
		std::vector<Line> lines;
		for (std::size_t i{ 0 }; i < p_watch.size(); ++i) {
			if (i % 2 == 0)
				lines.push_back(Line{ .y = static_cast<byte>(FIRST_Y + i / 2) });
			else
				lines.back().text("      ");
			lines.back().text(hex4(p_watch[i]) + ":").value({ p_watch[i] });
		}
		return lines;
	}

	std::vector<word> read_watch(const fh::GeneralHack& p_hack) {
		std::vector<word> result;
		if (!p_hack.has_param("watch"))
			return result;
		for (const auto& item : klib::str::split_string(p_hack.get_string("watch"), '+')) {
			int addr{ -1 };
			try { addr = klib::str::parse_numeric(klib::str::trim(item)); }
			catch (const std::exception&) {}
			// ram and sram; never the registers between, which a read can change
			if (addr < 0 || (addr > 0x07ff && addr < 0x6000) || addr > 0x7fff)
				fail(std::format("watch address {} is not $0000-$07ff or $6000-$7fff", item));
			result.push_back(static_cast<word>(addr));
		}
		if (result.empty() || result.size() > MAX_WATCH)
			fail(std::format("watch takes 1 to {} addresses", MAX_WATCH));
		return result;
	}

	std::vector<std::string> read_pages(const fh::GeneralHack& p_hack, bool p_watch) {
		std::vector<std::string> pages;
		if (!p_hack.has_param("pages")) {
			pages = { "entities", "player" };
			if (p_watch)
				pages.push_back("watch");
			return pages;
		}
		for (const auto& item : klib::str::split_string(p_hack.get_string("pages"), '+')) {
			auto page{ klib::str::trim(item) };
			std::transform(page.begin(), page.end(), page.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			if (page != "entities" && page != "player" && page != "watch")
				fail(std::format("pages takes entities, player and watch, not {}", item));
			if (std::ranges::find(pages, page) != pages.end())
				fail(std::format("pages lists {} twice", page));
			pages.push_back(page);
		}
		const bool listed{ std::ranges::find(pages, "watch") != pages.end() };
		if (listed && !p_watch)
			fail("the watch page needs watch=");
		if (!listed && p_watch)
			fail("watch= needs the watch page in pages");
		return pages;
	}

	// a page's lines: the title, its own lines and the controls. the lines
	// without a value are drawn once; the others repeat
	std::vector<Line> page_lines(const std::string& p_page, std::size_t p_number, std::size_t p_count,
		const std::vector<word>& p_watch) {
		const auto lines{ p_page == "entities" ? entities_page() : p_page == "player" ? player_page() : watch_page(p_watch) };
		std::string title{ p_page };
		std::transform(title.begin(), title.end(), title.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
		const std::string number{ std::format("{}:{}", p_number + 1, p_count) };
		std::vector<Line> result{ Line{ .y = TITLE_Y }.text(title + std::string(WIDTH - title.size() - number.size(), ' ') + number) };
		std::ranges::copy_if(lines, std::back_inserter(result), [](const Line& l) { return !l.live; });
		result.push_back(Line{ .y = CONTROLS_Y }.text("SELECT NEXT   B START BACK"));
		std::ranges::copy_if(lines, std::back_inserter(result), [](const Line& l) { return l.live; });
		return result;
	}

	struct Page { byte first, wrap, end; };

	void emit_pages(klib::Asm6502& code, const std::vector<std::vector<Line>>& p_pages, word p_far_call) {
		using namespace fh::RAM;
		namespace ROM = fh::ROM;
		std::vector<Page> pages;
		std::vector<const Line*> lines;
		for (const auto& page : p_pages) {
			Page p{ static_cast<byte>(lines.size()), 0, 0 };
			bool live{ false };
			for (const auto& line : page) {
				if (line.live && !live)
					p.wrap = static_cast<byte>(lines.size());
				live = live || line.live;
				lines.push_back(&line);
			}
			p.end = static_cast<byte>(lines.size());
			pages.push_back(p);
		}
		if (lines.size() > 0x7f)
			throw std::logic_error(NAME + ": too many lines");

		// the far call reads the bank and the target less one after its jsr
		const auto window_call = [&](word p_target) {
			code.jsr(p_far_call);
			code.db(WINDOW_BANK);
			code.dw(static_cast<word>(p_target - 1));
		};

		// open: save what the pages borrow, hide the sprites
		for (const byte zp : SAVED_ZP) {
			code.lda_zp(zp);
			code.pha();
		}
		for (const word geometry : GEOMETRY) {
			code.lda_abs(geometry);
			code.pha();
		}
		code.ldx_imm(SPRITE_SIZE);
		code.label("@hide_sprites");
		code.lda_abs_x(SPRITE0_Y);
		code.pha();
		code.lda_imm(HIDDEN_Y);
		code.sta_abs_x(SPRITE0_Y);
		code.txa();
		code.clc();
		code.adc_imm(SPRITE_SIZE);
		code.tax();
		code.bne("@hide_sprites");
		code.jsr(ROM::WaitForNextFrame);
		for (std::size_t i{ 0 }; i < WINDOW.size(); ++i) {
			code.lda_imm(WINDOW[i]);
			code.sta_abs(GEOMETRY[i]);
		}
		code.lda_imm(0);

		// a = the page: a fresh window, then its first line. the page and the
		// line are kept on the stack, at $0102,x and $0101,x after tsx
		code.label("@page");
		code.pha();
		window_call(ROM::OpenWindowDraw);
		code.tsx();
		code.ldy_abs_x(0x0101);
		code.lda_abs_y("@first");
		code.pha();

		// one line a frame
		code.label("@frame");
		code.jsr(ROM::WaitForNextFrame);
		code.lda_zp(ZP_Joy1_ChangedButtonMask);
		code.and_imm(BUTTON_SELECT | BUTTON_B | BUTTON_START);
		code.bne("@key");
		code.tsx();
		code.ldy_abs_x(0x0101);
		code.jsr("@draw_line");
		// after the last line, back to the first with a value
		code.tsx();
		code.inc_abs_x(0x0101);
		code.ldy_abs_x(0x0102);
		code.lda_abs_x(0x0101);
		code.cmp_abs_y("@end");
		code.bcc("@frame");
		code.lda_abs_y("@wrap");
		code.sta_abs_x(0x0101);
		code.jmp("@frame");

		// select shows the next page, and after the last one closes; b and start close
		code.label("@key");
		code.tax();
		code.pla();
		code.pla();
		code.tay();
		code.txa();
		code.and_imm(BUTTON_B | BUTTON_START);
		code.bne("@close");
		code.iny();
		code.tya();
		code.cmp_imm(static_cast<byte>(pages.size()));
		code.bcc("@page");

		// close: clear the window and give back what was borrowed
		code.label("@close");
		window_call(ROM::WindowClose);
		code.jsr(ROM::PPUBuffer_WaitEmpty);
		code.ldx_imm(static_cast<byte>(0x100 - SPRITE_SIZE));
		code.label("@restore_sprites");
		code.pla();
		code.sta_abs_x(SPRITE0_Y);
		code.txa();
		code.sec();
		code.sbc_imm(SPRITE_SIZE);
		code.tax();
		code.bne("@restore_sprites");
		for (auto geometry{ GEOMETRY.rbegin() }; geometry != GEOMETRY.rend(); ++geometry) {
			code.pla();
			code.sta_abs(*geometry);
		}
		// a frame, so the press that closed the pages does not reach the pause screen
		code.jsr(ROM::WaitForNextFrame);
		for (auto zp{ SAVED_ZP.rbegin() }; zp != SAVED_ZP.rend(); ++zp) {
			code.pla();
			code.sta_zp(*zp);
		}
		code.rts();

		// y = the line: its position and width, then its tiles and values
		code.label("@draw_line");
		code.tya();
		code.asl_a();
		code.tay();
		code.lda_abs_y("@lines");
		code.sta_zp(LINE_LO);
		code.lda_abs_y("@lines", 1);
		code.sta_zp(LINE_HI);
		code.ldy_imm(0);
		code.lda_ind_y(LINE_LO);
		code.sta_zp(POS_X);
		code.iny();
		code.lda_ind_y(LINE_LO);
		code.sta_zp(POS_Y);
		code.jsr(ROM::PPUAddressFromPos);
		code.iny();
		code.lda_ind_y(LINE_LO);
		code.jsr(ROM::PPUQueueAppendHeader);
		code.iny();
		code.label("@item");
		code.lda_ind_y(LINE_LO);
		code.iny();
		code.cmp_imm(END);
		code.beq("@line_done");
		code.cmp_imm(VALUE);
		code.beq("@value");
		code.jsr(ROM::PPUQueuePayload);
		code.jmp("@item");
		code.label("@value");
		code.lda_ind_y(LINE_LO);
		code.sta_zp(VALUE_LO);
		code.iny();
		code.lda_ind_y(LINE_LO);
		code.sta_zp(VALUE_HI);
		code.iny();
		code.tya();
		code.pha();
		code.ldy_imm(0);
		code.lda_ind_y(VALUE_LO);
		code.pha();
		code.lsr_a(4);
		code.jsr("@digit");
		code.pla();
		code.and_imm(0x0f);
		code.jsr("@digit");
		code.pla();
		code.tay();
		code.jmp("@item");
		code.label("@line_done");
		code.stx_zp(ZP_PPUBufferWriteCursor);
		code.rts();
		// a = 0 to 15: one hex digit
		code.label("@digit");
		code.cmp_imm(10);
		code.bcc("@decimal");
		code.adc_imm(LETTER_A - 10 - 1);
		code.jmp(ROM::PPUQueuePayload);
		code.label("@decimal");
		code.adc_imm(DIGIT_0);
		code.jmp(ROM::PPUQueuePayload);

		// per page: its first line, the first one with a value, and the end
		code.label("@first");
		for (const auto& p : pages)
			code.db(p.first);
		code.label("@wrap");
		for (const auto& p : pages)
			code.db(p.wrap);
		code.label("@end");
		for (const auto& p : pages)
			code.db(p.end);
		code.label("@lines");
		for (std::size_t i{ 0 }; i < lines.size(); ++i)
			code.dw(std::format("@line_{}", i));
		for (std::size_t i{ 0 }; i < lines.size(); ++i) {
			const auto& line{ *lines[i] };
			if (line.x + line.width > TEXT_X + WIDTH)
				throw std::logic_error(NAME + ": a line does not fit the window");
			code.label(std::format("@line_{}", i));
			code.db(line.x);
			code.db(line.y);
			code.db(static_cast<byte>(line.width));
			for (const byte b : line.data)
				code.db(b);
			code.db(END);
		}
	}
}

word fh::HackManager::install_AtlasDevDebugPages(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
	const fh::GeneralHack& p_hack) {
	// every parameter is judged in every mode, vanilla included
	std::string mode{ p_hack.string_or("mode", "") };
	std::transform(mode.begin(), mode.end(), mode.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	if (p_hack.has_param("mode") && mode != "vanilla")
		fail("mode must be vanilla");
	int flag{ -1 };
	if (p_hack.has_param("flag")) {
		flag = static_cast<int>(p_hack.word_or("flag", 0));
		if (flag > MAX_FLAG)
			fail(std::format("flag must be 0 to {}", MAX_FLAG));
	}
	const auto watch{ read_watch(p_hack) };
	const auto names{ read_pages(p_hack, !watch.empty()) };
	for (const auto& hack : m_project_hacks)
		if (hack.get_type() == GeneralHackLib::KillSwitch || hack.get_type() == GeneralHackLib::AtlasDevFaxOptions)
			fail(std::format("cannot be combined with {}, they share select on the pause screen",
				klib::str::enum_to_string(hack.get_type())));
	if (mode == "vanilla")
		return cpu_addr;

	// ownership checks first, so a refused install leaves the rom byte identical
	const word far_call{ cfg_word(p_config, c::ID_ROM_VANILLA_FAR_CALL) };
	require_far_call(p_rom, far_call);
	require_code(p_rom, BANK15, ROM::Sprites_FlipRanges, { 0xa2, 0x04, 0xa0, 0x84 });
	require_code(p_rom, BANK15, cfg_word(p_config, c::ID_ROM_MMC1_UPDATEROMBANK), { 0x8e, 0x00, 0x01, 0xa9, 0x01 });
	require_code(p_rom, BANK15, ROM::WaitForNextFrame, { 0xa9, 0x00, 0x85, 0x10, 0xa5, 0x10, 0xf0, 0xfc, 0x60 });
	// AtlasDevFastBlink puts a jmp here; its stub is the stock wait while the frame handlers run, as they do here
	if (p_rom[klib::Asm6502::get_file_offset(BANK15, ROM::PPUBuffer_WaitEmpty)] != JMP)
		require_code(p_rom, BANK15, ROM::PPUBuffer_WaitEmpty, { 0xa5, 0x20, 0xc5, 0x1f, 0xd0, 0xfa, 0x60 });
	require_code(p_rom, BANK15, ROM::PPUQueueAppendHeader, { 0x48, 0x20, 0xca, 0xcf, 0x68, 0xa6, 0x20 });
	require_code(p_rom, BANK15, ROM::PPUAddressFromPos, { 0xa5, 0x0d, 0x29, 0x01, 0x09, 0x08, 0x85, 0xe9 });
	require_code(p_rom, BANK15, ROM::PPUQueuePayload, { 0x9d, 0x00, 0x05, 0xe8, 0x60 });
	require_code(p_rom, WINDOW_BANK, ROM::OpenWindowDraw, { 0xad, 0x08, 0x02, 0x85, 0xea, 0xad, 0x09, 0x02, 0x85, 0xeb });
	require_code(p_rom, WINDOW_BANK, ROM::WindowClose, { 0xa9, 0x01, 0x8d, 0x0c, 0x02 });
	const auto pause_off{ klib::Asm6502::get_file_offset(BANK15, ROM::GameLoop_CheckPauseGame_JSR_Sprites_FlipRanges) };
	if (!std::equal(PAUSE_ORIG.begin(), PAUSE_ORIG.end(), p_rom.begin() + pause_off))
		fail(std::format("the vanilla site at ${:04x} is not intact", ROM::GameLoop_CheckPauseGame_JSR_Sprites_FlipRanges));

	std::vector<std::vector<Line>> pages;
	for (std::size_t i{ 0 }; i < names.size(); ++i)
		pages.push_back(page_lines(names[i], i, names.size(), watch));

	// the pause hook: the stock call, then select opens the pages. they follow
	klib::Asm6502 code;
	code.label("@pause");
	code.jsr(ROM::Sprites_FlipRanges);
	if (flag >= 0) {
		code.lda_abs(static_cast<word>(RAM::Flags + (flag >> 3)));
		code.and_imm(static_cast<byte>(1 << (flag & 7)));
		code.beq("@pause_done");
	}
	code.lda_zp(RAM::ZP_Joy1_ChangedButtonMask);
	code.and_imm(BUTTON_SELECT);
	code.bne("@pages");
	code.label("@pause_done");
	code.rts();
	code.label("@pages");

	// bank= and addr= place the pages; the pause hook is never in a switchable bank
	std::map<std::string, std::string> resident_params;
	if (p_hack.has_param("sram"))
		resident_params.insert({ "sram", p_hack.get_string("sram") });
	const GeneralHack resident{ NAME, resident_params };
	auto place{ place_hack(p_config, p_rom, resident, NAME, cpu_addr, code.size(), 1) };
	const word pause{ code.label_addr("@pause", place.addr) };
	const word entry{ code.label_addr("@pages", place.addr) };
	klib::Asm6502 body;
	emit_pages(body, pages, far_call);

	// written to a copy until everything is in, so a refusal leaves the rom as it was
	std::vector<byte> patched{ p_rom };
	word next{ install_placed(patched, code, place, cpu_addr, NAME) };
	auto body_place{ place_hack(p_config, patched, p_hack, NAME, next, body.size(), 1, PAGE_BANK) };
	const word body_addr{ body_place.addr };
	next = install_placed(patched, body, body_place, next, NAME);
	if (far_entry(p_config, patched, body_place, body_addr, next, NAME) != entry)
		throw std::logic_error(NAME + ": the page code's entry is not at the end of the pause hook");

	code.jsr(pause);
	code.apply_hack_and_clear(patched, BANK15, ROM::GameLoop_CheckPauseGame_JSR_Sprites_FlipRanges);
	p_rom = std::move(patched);
	return next;
}
