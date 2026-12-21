#include "HackManager.h"
#include "fh_constants.h"
#include "fe/Game.h"
#include "fe/fe_constants.h"
#include "common/klib/Asm6502.h"
#include <format>
#include <stdexcept>
#include <vector>

namespace {
	constexpr byte SCRATCH_VAR{ fh::RAM::ZP_e5 };
}

word fh::HackManager::install_BuildingScreenConfig(const fe::Config& p_config, std::vector<byte>& p_rom,
	word cpu_addr, const fh::GeneralHack& p_hack, const fe::Game* p_game) {
	// read the references to the tables as words directly from ROM
	const auto bld_scene_palette{ klib::Asm6502::read_word(p_rom, p_config.pointer(fe::c::ID_BLD_SCENE_PALETTE_PTR).first) };
	const auto bld_scene_tileset{ klib::Asm6502::read_word(p_rom, p_config.pointer(fe::c::ID_BLD_SCENE_TILESET_PTR).first) };
	const auto bld_scene_pos{ klib::Asm6502::read_word(p_rom, p_config.pointer(fe::c::ID_BLD_SCENE_POS_PTR).first) };
	const auto bld_scene_music{ klib::Asm6502::read_word(p_rom, p_config.pointer(fe::c::ID_BLD_SCENE_MUSIC_PTR).first) };

	const bool sram_install{ p_hack.bool_or("sram", false) };
	const bool install_end_screen{ p_hack.has_param("end_screen") };

	std::vector<byte> directions(p_game ? p_game->m_building_scenes.size() : 10, 0x00);
	const bool install_directions{ p_hack.has_param("right") };
	if (install_directions) {
		const auto right_screens{ p_hack.split_bytes("right") };
		for (byte screen : right_screens)
			if (screen >= directions.size())
				throw std::runtime_error(std::format("BuildingScreenConfig references invalid building screen index {}", screen));
			else
				directions[screen] = 0x40;
	}


	const bool install_spawns{ p_hack.has_param("spawns") };
	std::vector<byte> spawn_screens;

	if (install_spawns) {
		spawn_screens.resize(p_game ? p_game->m_spawn_locations.size() : 8, 1);
		for (const auto& spawn : p_hack.split_twice_bytes("spawns", 2))
			spawn_screens.at(spawn.at(0)) = spawn.at(1);
	}

	const bool install_exit_palettes{ p_hack.has_param("exit_palettes") };
	const bool pal2mus{ p_hack.bool_or("pal2mus", false) };
	const bool install_exit_music{ p_hack.has_param("exit_music") || pal2mus };

	std::vector<byte> exit_palettes, exit_music;

	if (install_exit_palettes || install_exit_music) {
		if (!p_game)
			throw std::runtime_error("BuildingScreenConfig requires game data when configuring exit palettes or music");
	}

	if (install_exit_palettes || pal2mus) {
		for (const auto& spawn : p_game->m_spawn_locations)
			exit_palettes.push_back(static_cast<byte>(
				p_game->get_default_palette_no(spawn.m_world, spawn.m_screen)));

		if (install_exit_palettes)
			for (const auto& entry : p_hack.split_twice_bytes("exit_palettes", 2))
				exit_palettes.at(entry.at(0)) = entry.at(1);
	}

	if (install_exit_music) {
		for (const auto& spawn : p_game->m_spawn_locations)
			exit_music.push_back(static_cast<byte>(
				p_game->get_default_music_no(spawn.m_world, spawn.m_screen)));

		if (pal2mus)
			for (std::size_t i{ 0 }; i < exit_music.size(); ++i)
				exit_music[i] = p_game->m_pal_to_music.get_music(exit_palettes.at(i)).value_or(exit_music[i]);

		if (p_hack.has_param("exit_music"))
			for (const auto& entry : p_hack.split_twice_bytes("exit_music", 2))
				exit_music.at(entry.at(0)) = entry.at(1);
	}

	klib::Asm6502 code;

	if (install_spawns) {
		// load position
		code.lda_abs_x(bld_scene_pos);
		code.sta_zp(RAM::ZP_TransitionStartPos);
		// load tileset
		code.lda_abs_x(bld_scene_tileset);
		code.sta_abs(RAM::BuildingTileset);

		code.rts();

		code.label("@spawn_screens");
		for (byte b : spawn_screens)
			code.db(b);
	}

	if (install_exit_palettes) {
		code.label("@exit_palettes");
		for (byte palette : exit_palettes)
			code.db(palette);
	}

	if (install_exit_music) {
		code.label("@exit_music");
		for (byte music : exit_music)
			code.db(music);
	}

	if (install_directions) {
		// entry path
		code.label("@set_direction");
		code.ldx_zp(RAM::ZP_TransitionScreen);
		code.lda_abs_x("@directions");
		code.jmp("@combine_direction");

		// exit path
		code.label("@exit_direction");
		code.ldx_zp(RAM::ZP_TransitionScreen);
		code.lda_abs_x("@directions");
		code.eor_imm(0x40);

		// shared tail
		code.label("@combine_direction");
		code.sta_zp(SCRATCH_VAR);
		code.lda_zp(RAM::ZP_PlayerState);
		code.and_imm(0xbf);
		code.ora_zp(SCRATCH_VAR);
		code.rts();

		// data table
		code.label("@directions");
		for (byte direction : directions)
			code.db(direction);
	}

	word hack_addr{ cpu_addr };
	word next_cpu_addr{ cpu_addr };

	const auto lookup_table_offset{ install_spawns ? code.label_position("@spawn_screens") : 0 };
	const auto set_direction_offset{ install_directions ? code.label_position("@set_direction") : 0 };
	const auto exit_direction_offset{ install_directions ? code.label_position("@exit_direction") : 0 };
	const auto exit_palettes_offset{ install_exit_palettes ? code.label_position("@exit_palettes") : 0 };
	const auto exit_music_offset{ install_exit_music ? code.label_position("@exit_music") : 0 };

	if (install_spawns || install_exit_palettes || install_exit_music || install_directions) {
		if (sram_install)
			hack_addr = install_sram_hack(p_rom, code);
		else
			next_cpu_addr = code.apply_hack_and_clear_get_next_cpu_addr(p_rom, 15, cpu_addr);
	}

	const word lookup_table_addr{ static_cast<word>(lookup_table_offset + hack_addr) };
	const word set_direction_addr{ static_cast<word>(hack_addr + set_direction_offset) };
	const word exit_direction_addr{ static_cast<word>(hack_addr + exit_direction_offset) };

	if (install_spawns) {
		// hook - do as much work as we can on "this side"
		// assumes X holds spawn point index
		// store building screen index and use this to lookup the scene data
		code.lda_abs_x(lookup_table_addr);
		code.sta_zp(RAM::ZP_TransitionScreen);
		code.tax();

		// load palette index
		code.lda_abs_x(bld_scene_palette);
		code.sta_zp(RAM::ZP_TransitionPalette);
		// load music index
		code.lda_abs_x(bld_scene_music);
		code.sta_abs(RAM::World_DefaultMusic);
		// lookup the other two values in the new routine
		code.jsr(hack_addr);
		code.nop(2);
		code.apply_hack_and_clear(p_rom, 15, ROM::Game_SpawnInTemple_LDA_Palette);
	}

	// direction override hooks
	if (install_directions) {
		// when spawning in church/temple, load the direction from metadata
		code.jsr(set_direction_addr);
		code.nop();
		code.apply_hack_noclear(p_rom, 15, ROM::Game_SpawnInTemple_SetFacing);
		// when entering buildings normally
		code.apply_hack_and_clear(p_rom, 15, ROM::EnterBuilding_SetFacing);
		// when exiting buildings, reverse the direction
		code.jsr(exit_direction_addr);
		code.nop();
		code.apply_hack_and_clear(p_rom, 15, ROM::ExitBuilding_SetFacing);
	}

	// override the saved overworld palette when spawning in a building
	if (install_exit_palettes) {
		const word exit_palettes_addr{ static_cast<word>(exit_palettes_offset + hack_addr) };
		code.lda_abs_x(exit_palettes_addr);
		code.apply_hack_and_clear(p_rom, 15, ROM::Game_SpawnInTemple_LDA_OutsidePalette);
	}

	// override the saved overworld music when spawning in a building
	if (install_exit_music) {
		const word exit_music_addr{ static_cast<word>(exit_music_offset + hack_addr) };
		code.lda_abs_x(exit_music_addr);
		code.apply_hack_and_clear(p_rom, 15, ROM::Game_SpawnInTemple_LDA_OutsideMusic);
	}

	if (install_end_screen) {
		const byte endgame_screen{ p_hack.byte_or("end_screen", 0) };

		if (!p_game)
			throw std::runtime_error("BuildingScreenConfig requires game data when using parameter end_screen");
		if (endgame_screen >= p_game->m_building_scenes.size())
			throw std::runtime_error(std::format("BuildingScreenConfig references invalid endgame screen index {}", endgame_screen));

		const auto& scene{ p_game->m_building_scenes.at(endgame_screen) };

		klib::Asm6502::apply_byte(p_rom, endgame_screen, 15, ROM::EndGameScreen);
		klib::Asm6502::apply_byte(p_rom, static_cast<byte>(scene.m_music), 15, ROM::EndGameMusic);
		klib::Asm6502::apply_byte(p_rom, scene.get_pos_as_byte(), 15, ROM::EndGamePosition);
		klib::Asm6502::apply_byte(p_rom, static_cast<byte>(scene.m_palette), 15, ROM::EndGamePalette);
		klib::Asm6502::apply_byte(p_rom, static_cast<byte>(scene.m_tileset), 15, ROM::EndGameTileset);

		// only override facing when direction overrides are enabled
		if (install_directions) {
			const bool face_right{ directions.at(endgame_screen) == 0x40 };
			if (face_right)
				code.ora_imm(0x40);
			else
				code.and_imm(0xbf);
			code.apply_hack_and_clear(p_rom, 15, ROM::EndGame_SetFacing + 2);
		}
	}

	return next_cpu_addr;
}
