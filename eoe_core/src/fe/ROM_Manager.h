#ifndef FE_ROM_MANAGER_H
#define FE_ROM_MANAGER_H

#include "GodAllocator.h"
#include "Game.h"
#include "fe_constants.h"
#include "common/klib/NES_tile.h"
#include <map>
#include <cstdint>
#include <stdexcept>
#include <utility>
#include <vector>

using byte = unsigned char;
using PtrDef = std::pair<std::size_t, std::size_t>;

namespace fe {

	class Config;

	struct TileMapPackingResult {
		bool m_result;
		std::map<std::size_t, std::vector<std::size_t>> m_assignments;
		std::vector<std::size_t> m_sizes;
	};

	struct Bank15PatchResult {
		std::size_t used_bytes;
		std::size_t available_bytes;
		std::size_t free_range_cpu_start;
		std::size_t free_range_cpu_end;
	};

	class ROM_Manager {
	public:

		std::vector<byte> build_pointer_table_and_data(
			std::size_t p_rom_loc_ptr_table,
			std::size_t p_ptr_base_rom_offset,
			const std::vector<std::vector<byte>>& p_data) const;

		std::vector<byte> build_pointer_table_and_data_aggressive(
			std::size_t p_rom_loc_ptr_table,
			std::size_t p_ptr_base_rom_offset,
			const std::vector<std::vector<byte>>& p_data) const;

		std::pair<std::vector<byte>, std::vector<byte>> build_pointer_table_and_data_aggressive_decoupled(
			std::size_t p_rom_loc_ptr_table,
			std::size_t p_ptr_base_rom_offset,
			std::size_t p_rom_loc_data,
			const std::vector<std::vector<byte>>& p_data) const;

		static void duplicate_static_bank(std::vector<byte>& p_rom);
		void clear_bank_data(std::vector<byte>& p_rom, byte p_bank_no) const;
		bool is_bank_clear(const std::vector<byte>& p_rom, byte p_bank_no) const;

	public:
		ROM_Manager(void) = default;

		// encode tilemaps, ensure a packing if found if any is possible
		fe::TileMapPackingResult encode_game_tilemaps(const fe::Config& p_config,
			std::vector<byte>& p_rom, const fe::Game& p_game) const;
		// given an assignment vector and bank no, pack
		std::vector<byte> encode_bank_tilemap_data(const fe::Game& p_game,
			std::size_t p_bank_offset,
			std::size_t p_bank_no,
			const std::vector<std::size_t>& p_worlds) const;
		// recursive function used to find a tilemap packing
		bool pack_tilemaps_recursively(const std::vector<std::size_t>& p_sizes,
			std::size_t p_index,
			std::map<byte, std::size_t>& p_used_bank_bytes,
			std::vector<int>& p_bank_assignments,
			std::size_t p_bank_max_size) const;
		std::vector<std::size_t> get_world_tilemap_sizes(const fe::Game& p_game) const;

		// encoding data with variable locations, needing pointer tables
		std::vector<byte> encode_game_sprite_data_new(const fe::Config& p_config, const fe::Game& p_game) const;
		std::vector<byte> encode_game_metadata_all(const fe::Config& p_config, const fe::Game& p_game,
			byte p_door_dest_sub_world, std::optional<byte>& p_door_dest_sub_value) const;
		std::vector<byte> encode_game_otherworld_trans(const fe::Config& p_config, const fe::Game& p_game) const;
		std::vector<byte> encode_game_sameworld_trans(const fe::Config& p_config, const fe::Game& p_game) const;

		// encode in place and return a pair of used size and max size
		std::pair<std::size_t, std::size_t> encode_metadata(const fe::Config& p_config, const fe::Game& p_game, std::vector<byte>& p_rom) const;
		std::pair<std::size_t, std::size_t> encode_sprite_data(const fe::Config& p_config, const fe::Game& p_game, std::vector<byte>& p_rom) const;
		Bank15PatchResult encode_bank_15_data(const fe::Config& p_config, const fe::Game& p_game, std::vector<byte>& p_rom,
			bool p_encode_pal2mus = true) const;

		// encoding data in-place using a given address and stride-indexed
		// no need to return anything here as the data is of fixed length
		void encode_static_data(const fe::Config& p_config, const fe::Game& p_game, std::vector<byte>& p_rom) const;

		void encode_palette_data(const fe::Config& p_config, const fe::Game& p_game, std::vector<byte>& p_rom) const;
		void encode_stage_data(const fe::Config& p_config, const fe::Game& p_game, std::vector<byte>& p_rom) const;
		void encode_mattock_animations(const fe::Config& p_config, const fe::Game& p_game, std::vector<byte>& p_rom) const;
		void encode_push_block(const fe::Config& p_config, const fe::Game& p_game, std::vector<byte>& p_rom) const;
		void encode_jump_on_tiles(const fe::Config& p_config, const fe::Game& p_game, std::vector<byte>& p_rom) const;
		void encode_scene_data(const fe::Config& p_config, const fe::Game& p_game, std::vector<byte>& p_rom) const;
		void encode_fog_data(const fe::Config& p_config, const fe::Game& p_game, std::vector<byte>& p_rom) const;
		void encode_chr_data(const fe::Config& p_config, const fe::Game& p_game, std::vector<byte>& p_rom) const;

		// util
		void patch_bytes(const std::vector<byte>& p_source, std::vector<byte>& p_target, std::size_t p_target_offset) const;
		void patch_ptr(std::vector<byte>& p_rom, std::size_t p_offset, std::size_t p_ptr_value) const;
		static std::pair<byte, byte> to_uint16_le(std::size_t p_value);
		static std::size_t from_uint16_le(const std::pair<byte, byte>& p_value);
		std::size_t get_ptr_to_rom_offset(const std::vector<byte>& p_rom,
			std::size_t p_ptr_offset,
			std::size_t p_zero_addr) const;
		std::size_t get_ptr_to_rom_offset(const std::vector<byte>& p_rom,
			std::pair<std::size_t, std::size_t> p_ptr) const;
		std::size_t read_uint16_le(const std::vector<byte>& p_rom, std::size_t p_offset) const;
		std::vector<byte> read_bytes(const std::vector<byte>& p_rom, std::size_t p_offset, std::size_t p_count) const;
		std::size_t get_ptr_table_entry_count(const std::vector<byte>& p_rom,
			std::size_t p_ptr_rom_address, std::size_t p_zero_addr) const;
		byte bits_needed(std::size_t p_count) const;
		static std::size_t bank_no_to_file_offset(byte p_bank_no);
		static int get_bank_byte_diffs(const std::vector<byte>& p_rom,
			byte p_bank_a, byte p_bank_b);
		static bool duplicate_static_bank_if_needed(const fe::Config& p_config, std::vector<byte>& p_rom);
		static void clear_rom_section(std::vector<byte>& p_rom, std::size_t p_start, std::size_t p_end,
			byte p_value = 0xff);
		static std::pair<std::size_t, std::size_t> file_range_to_cpu_range(const std::pair<std::size_t, std::size_t>& p_range);
		static std::pair<std::size_t, std::size_t> find_trailing_free_range(const std::vector<byte>& p_rom,
			const std::pair<std::size_t, std::size_t>& p_range,
			byte p_free_value = 0xff, std::size_t p_cushion = 1);
		static uint16_t find_trailing_free_cpu_addr(const std::vector<byte>& p_rom, byte p_bank,
			byte p_free_value = 0xff, std::size_t p_cushion = 1);
		static std::vector<std::pair<std::size_t, std::size_t>> parse_bank_15_free_ranges(const fe::Config& p_config);
		static bool is_nes_2(const std::vector<byte>& p_rom);
		static bool is_sram_enabled(const std::vector<byte>& p_rom);
		static void enable_sram(std::vector<byte>& p_rom);
		static bool is_mmc3(const std::vector<byte>& p_rom);

		// caching utils
		std::size_t get_music_count(const fe::Config& p_config, const std::vector<byte>& p_rom) const;
	};

}

#endif
