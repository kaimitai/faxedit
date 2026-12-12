#include "HackManager.h"
#include "fe/Config.h"
#include "fe/Game.h"
#include "fe/fe_constants.h"
#include "common/klib/Asm6502.h"
#include "fh_constants.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <format>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

// new game warp: steps the hero to the next or the previous stage, like the
// unused debug selector at $df99. that routine is never called, the stage
// door hack writes over it, and it lands on the screen and spot of the last
// door taken, which in another stage can be inside a wall. so this hack has
// its own.
//
// stage 0 lands where a new game starts. the others land where a stage door
// brings the hero in: the next stage door of the stage before, or else the
// previous stage door of the stage after, read from the project at build
// time. then it runs the tail of Player_EnterDoorToOutside: fade, then
// Game_SetupAndLoadOutsideArea.
//
// pad 1: select pressed while right or left is held, right for the next
// stage. up would open the door the hero lands by. select alone still opens
// the menu. pad=2 is the stock input: up or down on controller 2. nothing
// happens inside buildings.
//
// the main loop's fog call at $db6b becomes a call to the new code, which
// runs the fog first. flag= and quest= gate it; given both, both must hold.
// the sites are the same in the us, us rev a, eu and jp roms. no ram is
// claimed.
namespace {
	namespace ROM = fh::ROM;
	namespace RAM = fh::RAM;

	constexpr byte BANK15{ 15 };
	constexpr int MAX_FLAG{ 247 }, MAX_QUEST{ 7 };
	constexpr std::size_t STAGE_COUNT{ 6 };
	constexpr byte SELECT{ 0x20 }, UP_DOWN{ 0x0c }, DOWN{ 0x04 }, LEFT_RIGHT{ 0x03 }, LEFT{ 0x02 };

	// jsr Fog_OnTick in Game_MainLoop
	constexpr word Game_MainLoop_fogTick{ 0xdb6b };
	constexpr word Fog_OnTick{ 0xdfc5 };
	constexpr std::array<byte, 3> FOG_CALL_ORIG{ 0x20, 0xc5, 0xdf };
	// Game_SetupAndLoadOutsideArea: the flush wait, then the stage's world
	constexpr std::array<byte, 6> SETUP_ORIG{ 0x20, 0xf7, 0xca, 0xae, 0x35, 0x04 };
	// Screen_PaletteFadeOut: the fade starts at step 0
	constexpr std::array<byte, 5> FADE_ORIG{ 0xa9, 0x00, 0x8d, 0x30, 0x04 };

	template <std::size_t N>
	void require_site(const std::vector<byte>& p_rom, word p_addr, const std::array<byte, N>& p_orig,
		const std::string& p_name) {
		const auto off{ klib::Asm6502::get_file_offset(BANK15, p_addr) };
		for (std::size_t i{ 0 }; i < N; ++i)
			if (off + i >= p_rom.size() || p_rom[off + i] != p_orig[i])
				throw std::runtime_error(std::format("{}: the vanilla site at ${:04x} is not intact", p_name, p_addr));
	}

	// the destination of the first door of a type in a stage's world, as packed yx
	std::optional<byte> stage_door_dest(const fe::Game& p_game, std::size_t p_stage, fe::DoorType p_type) {
		const auto world{ p_game.m_stages.m_stages[p_stage].m_world_id };
		if (world >= p_game.m_chunks.size())
			return std::nullopt;
		for (const auto& screen : p_game.m_chunks[world].m_screens)
			for (const auto& door : screen.m_doors)
				if (door.m_door_type == p_type)
					return static_cast<byte>(door.m_dest_coords.second << 4 | door.m_dest_coords.first);
		return std::nullopt;
	}

	// screen and packed yx of each stage's landing
	std::pair<std::array<byte, STAGE_COUNT>, std::array<byte, STAGE_COUNT>> landings(const fe::Game& p_game,
		const std::string& p_name) {
		const auto& stages{ p_game.m_stages.m_stages };
		if (stages.size() != STAGE_COUNT)
			throw std::runtime_error(std::format("{}: {} stages, the game has {}", p_name, stages.size(), STAGE_COUNT));
		std::array<byte, STAGE_COUNT> screens{}, positions{};
		// a new game starts in stage 0
		screens[0] = static_cast<byte>(p_game.m_stages.m_start_screen);
		positions[0] = static_cast<byte>(p_game.m_stages.m_start_y << 4 | p_game.m_stages.m_start_x);
		for (std::size_t to{ 1 }; to < STAGE_COUNT; ++to) {
			std::optional<std::pair<std::size_t, byte>> landing;
			for (std::size_t from{ 0 }; from < STAGE_COUNT && !landing; ++from)
				if (from != to && stages[from].m_next_stage == to)
					if (const auto pos{ stage_door_dest(p_game, from, fe::DoorType::NextWorld) })
						landing = { stages[from].m_next_screen, *pos };
			for (std::size_t from{ 0 }; from < STAGE_COUNT && !landing; ++from)
				if (from != to && stages[from].m_prev_stage == to)
					if (const auto pos{ stage_door_dest(p_game, from, fe::DoorType::PrevWorld) })
						landing = { stages[from].m_prev_screen, *pos };
			if (!landing)
				throw std::runtime_error(std::format("{}: no stage door leads into stage {}", p_name, to));
			screens[to] = static_cast<byte>(landing->first);
			positions[to] = landing->second;
		}
		return { screens, positions };
	}
}

word fh::HackManager::install_AtlasDevNewGameWarp(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
	const fh::GeneralHack& p_hack, const fe::Game* p_game) {
	const std::string name{ "AtlasDevNewGameWarp" };
	// every parameter is judged in every mode, vanilla included
	std::string mode{ p_hack.string_or("mode", "") };
	std::transform(mode.begin(), mode.end(), mode.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	if (p_hack.has_param("mode") && mode != "vanilla")
		throw std::runtime_error(name + ": mode must be vanilla");
	int flag{ -1 };
	if (p_hack.has_param("flag")) {
		flag = static_cast<int>(p_hack.word_or("flag", 0));
		if (flag > MAX_FLAG)
			throw std::runtime_error(std::format("{}: flag must be 0 to {}", name, MAX_FLAG));
	}
	int quest{ -1 };
	if (p_hack.has_param("quest")) {
		quest = static_cast<int>(p_hack.word_or("quest", 0));
		if (quest > MAX_QUEST)
			throw std::runtime_error(std::format("{}: quest must be 0 to {}", name, MAX_QUEST));
	}
	const byte pad{ p_hack.byte_or("pad", 1) };
	if (pad != 1 && pad != 2)
		throw std::runtime_error(name + ": pad must be 1 or 2");
	if (mode == "vanilla")
		return cpu_addr;

	// checked first, so a refused install leaves the rom byte identical
	if (p_game == nullptr)
		throw std::runtime_error(name + ": needs the project's stage doors");
	const auto [screens, positions] = landings(*p_game, name);
	require_site(p_rom, Game_MainLoop_fogTick, FOG_CALL_ORIG, name);
	require_site(p_rom, ROM::Game_SetupAndLoadOutsideArea, SETUP_ORIG, name);
	require_site(p_rom, ROM::Screen_PaletteFadeOut, FADE_ORIG, name);

	klib::Asm6502 code;
	code.jsr(Fog_OnTick);
	if (flag >= 0) {
		code.lda_abs(static_cast<word>(RAM::Flags + (flag >> 3)));
		code.and_imm(static_cast<byte>(1 << (flag & 7)));
		code.beq("@done");
	}
	if (quest >= 0) {
		code.lda_abs(RAM::QuestFlags);
		code.and_imm(static_cast<byte>(1 << quest));
		code.beq("@done");
	}
	code.lda_zp(RAM::ZP_CurrentWorld);
	code.cmp_imm(static_cast<byte>(fe::c::CHUNK_IDX_BUILDINGS));
	code.beq("@done");
	if (pad == 1) {
		code.lda_zp(RAM::ZP_Joy1_ChangedButtonMask);
		code.and_imm(SELECT);
		code.beq("@done");
		code.lda_zp(RAM::ZP_Joy1_ButtonMask);
		code.and_imm(LEFT_RIGHT);
		code.beq("@done");
		code.and_imm(LEFT);
	}
	else {
		code.lda_zp(RAM::ZP_Joy2_ButtonMask);
		code.and_imm(UP_DOWN);
		code.beq("@done");
		code.and_imm(DOWN);
	}
	code.beq("@next");
	// the previous stage
	code.ldx_abs(RAM::CurrentStage);
	code.dex();
	code.bpl("@go");
	code.ldx_imm(STAGE_COUNT - 1);
	code.bne("@go");
	// the next stage
	code.label("@next");
	code.ldx_abs(RAM::CurrentStage);
	code.inx();
	code.cpx_imm(STAGE_COUNT);
	code.bcc("@go");
	code.ldx_imm(0);
	// the tail of Player_EnterDoorToOutside, with the landing of the stage
	code.label("@go");
	code.stx_abs(RAM::CurrentStage);
	code.lda_abs_x("@screens");
	code.sta_zp(RAM::ZP_TransitionScreen);
	code.lda_abs_x("@positions");
	code.sta_zp(RAM::ZP_TransitionStartPos);
	code.jsr(ROM::Screen_PaletteFadeOut);
	code.jmp(ROM::Game_SetupAndLoadOutsideArea);
	code.label("@done");
	code.rts();
	code.label("@screens");
	for (const byte screen : screens)
		code.db(screen);
	code.label("@positions");
	for (const byte pos : positions)
		code.db(pos);

	// called from the main loop with bank 14 mapped, so bank 15 or sram
	const auto place{ place_hack(p_config, p_rom, p_hack, name, cpu_addr, code.size(), 0) };
	const word entry{ place.addr };
	const word cursor{ install_placed(p_rom, code, place, cpu_addr, name) };
	code.jsr(entry);
	code.apply_hack_and_clear(p_rom, BANK15, Game_MainLoop_fogTick);
	return cursor;
}
