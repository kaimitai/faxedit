#include "ROM_Manager.h"
#include <algorithm>
#include <stdexcept>

#include <format>
#include "Config.h"
#include "common/klib/Kfile.h"
#include "common/klib/Kstring.h"
#include "fe_constants.h"

// this function will extract all tilemaps and try to pack them across the 3
// tilemap banks, and update the tilemap metadata
fe::TileMapPackingResult fe::ROM_Manager::encode_game_tilemaps(const fe::Config& p_config,
	std::vector<byte>& p_rom, const fe::Game& p_game) const {
	constexpr bool CLEAR_UNUSED_TILEMAP_BANKS{ false };

	auto l_tilemap_banks{ p_config.vset_as_set(c::ID_TILEMAP_BANKS) };

	auto l_predef{ p_config.bmap_numeric(c::ID_TILEMAP_TO_PREDEFINED_BANK) };
	std::size_t l_max_bank_size{ p_config.constant(c::ID_WORLD_TILEMAP_MAX_SIZE) };

	// precompute all world tilemaps' total sizes (all ptrs + data)
	auto l_world_tilemap_sizes{ get_world_tilemap_sizes(p_game) };

	// we now have all the total sizes, let us recurse and assign everything
	std::vector<int> l_assignments(8, -1);
	std::map<byte, std::size_t> l_used_sizes;

	// initialize the used sizes map with the banks we will use
	for (const auto b : l_tilemap_banks)
		l_used_sizes[b] = 0;

	// let us add the predefined assignments
	for (const auto& kv : l_predef) {
		l_used_sizes[static_cast<byte>(kv.second)] += l_world_tilemap_sizes[kv.first];
		l_assignments[kv.first] = static_cast<int>(kv.second);
	}

	// ensure we did not already cross the size limits
	// with the pre-defined placements
	bool l_predef_within_limits{ true };
	for (const auto& kv : l_used_sizes)
		if (kv.second > l_max_bank_size)
			l_predef_within_limits = false;

	// let us try to pack everything
	bool l_success{ l_predef_within_limits &&
		pack_tilemaps_recursively(l_world_tilemap_sizes, 0,
		l_used_sizes, l_assignments, l_max_bank_size) };

	std::map<std::size_t, std::vector<std::size_t>> l_assign_map;

	// we found a possible packing, execute it
	if (l_success) {
		// turn our vector of assignments into a map from bank no
		// to vector of all world nos living here
		for (std::size_t w{ 0 }; w < l_assignments.size(); ++w)
			l_assign_map[static_cast<std::size_t>(l_assignments[w])].push_back(w);

		for (const auto& kv : l_assign_map) {
			auto l_file_bank_offset{ bank_no_to_file_offset(static_cast<byte>(kv.first)) };

			auto l_bank_tm_data{ encode_bank_tilemap_data(p_game,
				l_file_bank_offset, kv.first, kv.second) };

			patch_bytes(l_bank_tm_data, p_rom, l_file_bank_offset);
		}

		// clear out unused tilemap banks if enabled
		if constexpr (CLEAR_UNUSED_TILEMAP_BANKS) {
			for (byte b : l_tilemap_banks)
				if (!l_assign_map.contains(b))
					clear_bank_data(p_rom, b);
		}

		// and patch the world to bank/ptr metadata in ROM as well
		std::size_t lc_md_world_to_bank{ p_config.constant(c::ID_WORLD_TILEMAP_MD) };
		std::size_t lc_md_world_to_ptr{ lc_md_world_to_bank + 8 };

		std::vector<std::size_t> l_md_world_to_ptr(8, 0);
		std::map<std::size_t, std::size_t> l_md_bank_to_ptr;

		for (const auto& kv : l_assign_map) {
			byte l_ptr_no{ 0 };
			for (std::size_t i{ 0 }; i < kv.second.size(); ++i) {
				p_rom.at(lc_md_world_to_bank + kv.second[i]) = static_cast<byte>(kv.first);
				p_rom.at(lc_md_world_to_ptr + kv.second[i]) = l_ptr_no++;
			}
		}
	}

	return fe::TileMapPackingResult(l_success,
		l_assign_map, l_world_tilemap_sizes);
}

std::vector<byte> fe::ROM_Manager::encode_bank_tilemap_data(const fe::Game& p_game,
	std::size_t p_bank_offset,
	std::size_t p_bank_no,
	const std::vector<std::size_t>& p_worlds) const {

	// offset + 2 bytes per world pointer
	std::size_t l_cur_rom_offset{
		p_bank_offset +
		p_worlds.size() * 2 };

	std::vector<std::vector<byte>> l_all_screen_data_chunks;

	for (std::size_t i{ 0 }; i < p_worlds.size(); ++i) {
		std::vector<std::vector<byte>> l_cmpr_scr;

		for (std::size_t s{ 0 }; s < p_game.m_chunks[p_worlds[i]].m_screens.size(); ++s)
			l_cmpr_scr.push_back(p_game.m_chunks[p_worlds[i]].m_screens[s].get_tilemap_bytes());

		auto l_data{
		build_pointer_table_and_data(
			l_cur_rom_offset,
			p_bank_offset,
			l_cmpr_scr)
		};

		l_cur_rom_offset += l_data.size();

		l_all_screen_data_chunks.push_back(std::move(l_data));

	}

	// ptr table start and zero addr are the same here since the ptr table
	// start at the very beginning of each bank
	auto l_all_screens_w_ptr_table{ build_pointer_table_and_data(
		p_bank_offset,
		p_bank_offset,
		l_all_screen_data_chunks
	) };

	return l_all_screens_w_ptr_table;
}

bool fe::ROM_Manager::pack_tilemaps_recursively(const std::vector<std::size_t>& p_sizes,
	std::size_t p_index,
	std::map<byte, std::size_t>& p_used_bank_bytes,
	std::vector<int>& p_bank_assignments,
	std::size_t p_bank_max_size) const {

	if (p_index == p_sizes.size())
		return true;
	else if (p_bank_assignments[p_index] != -1) {
		return pack_tilemaps_recursively(p_sizes, p_index + 1,
			p_used_bank_bytes,
			p_bank_assignments,
			p_bank_max_size);
	}
	else {

		for (auto& kv : p_used_bank_bytes) {
			if (kv.second + p_sizes[p_index] <= p_bank_max_size) {
				p_bank_assignments[p_index] = kv.first;
				kv.second += p_sizes[p_index];
				if (pack_tilemaps_recursively(p_sizes, p_index + 1, p_used_bank_bytes,
					p_bank_assignments, p_bank_max_size))
					return true;
				else {
					kv.second -= p_sizes[p_index];
					p_bank_assignments[p_index] = -1;
				}
			}
		}

	}

	return false;

}

// return the total size each set of world tilemaps take - including ptrs and ptr to ptrs
std::vector<std::size_t> fe::ROM_Manager::get_world_tilemap_sizes(const fe::Game& p_game) const {
	std::vector<std::size_t> result;

	for (std::size_t world{ 0 }; world < 8; ++world) {
		// extract all tilemaps for this world
		std::vector<std::vector<byte>> l_tilemp_data;
		for (const auto& screen : p_game.m_chunks.at(world).m_screens)
			l_tilemp_data.push_back(screen.get_tilemap_bytes());

		// simulate a ptr table + data section generation, and keep the sizes
		auto l_data{ build_pointer_table_and_data(0, 0, l_tilemp_data) };
		// add 2 bytes for the master ptr
		result.push_back(l_data.size() + 2);
	}

	return result;
}

std::size_t fe::ROM_Manager::get_ptr_to_rom_offset(const std::vector<byte>& p_rom,
	std::size_t p_ptr_offset, std::size_t p_zero_addr) const {
	std::size_t l_rel_addr{ from_uint16_le(
		std::make_pair(p_rom.at(p_ptr_offset), p_rom.at(p_ptr_offset + 1))
) };

	return p_zero_addr + l_rel_addr;
}

std::size_t fe::ROM_Manager::get_ptr_to_rom_offset(const std::vector<byte>& p_rom,
	std::pair<std::size_t, std::size_t> p_ptr) const {
	return get_ptr_to_rom_offset(p_rom, p_ptr.first, p_ptr.second);
}

std::size_t fe::ROM_Manager::read_uint16_le(const std::vector<byte>& p_rom, std::size_t p_offset) const {
	return static_cast<std::size_t>(p_rom.at(p_offset)) +
		256 * static_cast<std::size_t>(p_rom.at(p_offset + 1));
}

std::vector<byte> fe::ROM_Manager::read_bytes(const std::vector<byte>& p_rom,
	std::size_t p_offset, std::size_t p_count) const {
	return std::vector<byte>(begin(p_rom) + p_offset, begin(p_rom) + p_offset + p_count);
}

// given ROM offset and zero addr of ptr table start - detect how many ptrs are present
// assumes data follows the ptr table - and that the table has at least one ptr
std::size_t fe::ROM_Manager::get_ptr_table_entry_count(const std::vector<byte>& p_rom,
	std::size_t p_ptr_rom_address, std::size_t p_zero_addr) const {
	std::size_t min_ptr_value{ get_ptr_to_rom_offset(p_rom, p_ptr_rom_address, p_zero_addr) };
	std::size_t cur_rom_offset{ p_ptr_rom_address };
	std::size_t result{ 0 };

	while (cur_rom_offset < min_ptr_value) {
		min_ptr_value = std::min(min_ptr_value, get_ptr_to_rom_offset(p_rom, cur_rom_offset, p_zero_addr));
		cur_rom_offset += 2;
		++result;
	}

	return result;
}

byte fe::ROM_Manager::bits_needed(std::size_t p_count) const {
	if (p_count <= 1 || p_count > 256)
		return 1;

	unsigned bits = 0;
	while ((static_cast<std::size_t>(1) << bits) < p_count)
		++bits;

	return static_cast<byte>(bits);
}

// this function encodes the game sprite data in the same way as the original game
std::vector<byte> fe::ROM_Manager::encode_game_sprite_data_new(const fe::Config& p_config,
	const fe::Game& p_game) const {
	std::vector<std::vector<byte>> l_all_screen_sprite_data;

	auto l_sprite_ptr{ p_config.pointer(c::ID_SPRITE_PTR) };

	std::size_t l_cur_rom_offset{ l_sprite_ptr.first + 2 * p_game.m_chunks.size() };

	for (std::size_t c{ 0 }; c < p_game.m_chunks.size(); ++c) {
		std::vector<std::vector<byte>> l_screen_sprite_data;

		if (c == c::CHUNK_IDX_BUILDINGS) {
			for (const auto& bundle : p_game.m_npc_bundles)
				l_screen_sprite_data.push_back(bundle.get_bytes());
		}
		else {
			const auto& chunk{ p_game.m_chunks[c] };

			for (std::size_t s{ 0 }; s < chunk.m_screens.size(); ++s)
				l_screen_sprite_data.push_back(chunk.m_screens[s].m_sprite_set.get_bytes());
		}

		auto l_data{ build_pointer_table_and_data(
	l_cur_rom_offset,
	l_sprite_ptr.second,
	l_screen_sprite_data)
		};

		l_cur_rom_offset += l_data.size();

		l_all_screen_sprite_data.push_back(std::move(l_data));
	}

	auto l_all_screens_w_ptr_table{ build_pointer_table_and_data(
l_sprite_ptr.first,
	l_sprite_ptr.second,
	l_all_screen_sprite_data
) };

	return l_all_screens_w_ptr_table;

}

// this function takes a vector of contiguous data elements
// a pointer table is generated, pointing to the data given
// which starts immediately after the pointer table
// duplicate entries are stored once, and pointed to from several ptr table entries
std::vector<byte> fe::ROM_Manager::build_pointer_table_and_data(
	std::size_t p_rom_loc_ptr_table,
	std::size_t p_ptr_base_rom_offset,
	const std::vector<std::vector<byte>>& p_data) const {

	std::vector<std::size_t> l_ptr_table;
	std::vector<std::vector<byte>> l_inserted_data;
	std::vector<std::size_t> l_inserted_offsets;
	std::vector<byte> l_rom_data;

	for (const auto& l_data_chunk : p_data) {
		std::size_t l_rom_offset{ 0 };
		bool l_found{ false };

		// linearly search for duplicates - ok since our data is short and few
		for (std::size_t i{ 0 }; i < l_inserted_data.size(); ++i) {
			if (l_inserted_data[i] == l_data_chunk) {
				l_rom_offset = l_inserted_offsets[i];
				l_found = true;
				break;
			}
		}

		if (!l_found) {
			l_rom_offset = p_rom_loc_ptr_table + 2 * p_data.size() + l_rom_data.size();
			l_inserted_data.push_back(l_data_chunk);
			l_inserted_offsets.push_back(l_rom_offset);
			l_rom_data.insert(end(l_rom_data), begin(l_data_chunk), end(l_data_chunk));
		}

		std::size_t l_ptr_value{ l_rom_offset - p_ptr_base_rom_offset };
		l_ptr_table.push_back(l_ptr_value);
	}

	std::vector<byte> l_result;

	// generate pointer table
	for (std::size_t l_ptr : l_ptr_table) {
		auto l_ptr_bytes{ to_uint16_le(l_ptr) };
		l_result.push_back(l_ptr_bytes.first);
		l_result.push_back(l_ptr_bytes.second);
	}

	// append the data it points to
	l_result.insert(end(l_result), begin(l_rom_data), end(l_rom_data));

	return l_result;
}

void fe::ROM_Manager::patch_bytes(const std::vector<byte>& p_source, std::vector<byte>& p_target, std::size_t p_target_offset) const {
	std::copy(begin(p_source), end(p_source), begin(p_target) + p_target_offset);
}

void fe::ROM_Manager::patch_ptr(std::vector<byte>& p_rom, std::size_t p_offset, std::size_t p_ptr_value) const {
	p_rom.at(p_offset) = static_cast<byte>(p_ptr_value % 256);
	p_rom.at(p_offset + 1) = static_cast<byte>(p_ptr_value / 256);
}

std::pair<byte, byte> fe::ROM_Manager::to_uint16_le(std::size_t p_value) {
	return std::make_pair(static_cast<byte>(p_value % 0x100),
		static_cast<byte>(p_value / 0x100));
}

std::size_t fe::ROM_Manager::from_uint16_le(const std::pair<byte, byte>& p_value) {
	return static_cast<std::size_t>(p_value.first) +
		256 * static_cast<std::size_t>(p_value.second);
}

std::vector<byte> fe::ROM_Manager::encode_game_metadata_all(const fe::Config& p_config,
	const fe::Game& p_game, byte p_door_dest_sub_world,
	std::optional<byte>& p_door_dest_sub_value) const {
	std::vector<std::vector<byte>> l_all_chunk_meta_data;
	auto l_md_ptr{ p_config.pointer(c::ID_METADATA_PTR) };

	std::size_t l_cur_rom_offset{ l_md_ptr.first + 2 + 2 * p_game.m_chunks.size() };

	for (std::size_t c{ 0 }; c < p_game.m_chunks.size(); ++c) {

		std::vector<std::vector<byte>> l_chunk_md;

		const auto& chunk{ p_game.m_chunks[c] };

		// useless pointer to attribute pointer
		// update value before packing
		l_chunk_md.push_back(std::vector<byte>());

		l_chunk_md.push_back(chunk.get_block_property_bytes());
		l_chunk_md.push_back(chunk.get_screen_scroll_bytes());

		auto l_door_data{ chunk.get_door_bytes(c, c == p_door_dest_sub_world) };

		// door data followed by door destination table
		l_chunk_md.push_back(l_door_data.door_bytes);
		l_chunk_md.push_back(l_door_data.door_destination_bytes);
		if (l_door_data.normalization_value)
			p_door_dest_sub_value = l_door_data.normalization_value;

		l_chunk_md.push_back(chunk.get_palette_attribute_bytes());

		l_chunk_md.push_back(chunk.get_metatile_top_left_bytes());
		l_chunk_md.push_back(chunk.get_metatile_top_right_bytes());
		l_chunk_md.push_back(chunk.get_metatile_bottom_left_bytes());
		l_chunk_md.push_back(chunk.get_metatile_bottom_right_bytes());

		auto l_data{ build_pointer_table_and_data(
					l_cur_rom_offset, l_md_ptr.first, l_chunk_md) };

		auto l_attr_ptr{ to_uint16_le(l_cur_rom_offset + 10 - l_md_ptr.first) };

		l_data.at(0) = l_attr_ptr.first;
		l_data.at(1) = l_attr_ptr.second;

		l_cur_rom_offset += l_data.size();

		l_all_chunk_meta_data.push_back(std::move(l_data));
	}

	auto l_all_chunks_w_ptr_table{ build_pointer_table_and_data(
		l_md_ptr.first + 2, l_md_ptr.second, l_all_chunk_meta_data) };

	return l_all_chunks_w_ptr_table;
}

std::pair<std::size_t, std::size_t> fe::ROM_Manager::encode_metadata(const fe::Config& p_config,
	const fe::Game& p_game, std::vector<byte>& p_rom) const {

	// add 2 to the ptr since we actually don't encode the first two bytes
	auto l_md_ptr{ p_config.pointer(c::ID_METADATA_PTR) };
	std::size_t l_md_end{ p_config.constant(c::ID_METADATA_END) };
	std::size_t l_md_size{ l_md_end - (l_md_ptr.first + 2) };

	std::optional<byte> door_dest_sub_val;
	byte door_dest_sub_world{ p_rom.at(p_config.constant(c::ID_DOOR_DEST_SUB_WORLD_OFFSET)) };

	auto l_metadata{ encode_game_metadata_all(p_config, p_game, door_dest_sub_world, door_dest_sub_val) };

	if (l_metadata.size() <= l_md_size)
		patch_bytes(l_metadata, p_rom, l_md_ptr.first + 2);

	if (door_dest_sub_val)
		p_rom.at(p_config.constant(c::ID_DOOR_DEST_SUB_VALUE_OFFSET)) = *door_dest_sub_val;

	return std::make_pair(l_metadata.size(), l_md_size);
}

std::pair<std::size_t, std::size_t> fe::ROM_Manager::encode_sprite_data(const fe::Config& p_config,
	const fe::Game& p_game, std::vector<byte>& p_rom) const {
	auto l_sprite_data{ encode_game_sprite_data_new(p_config, p_game) };

	auto l_sprite_ptr{ p_config.pointer(c::ID_SPRITE_PTR) };
	std::size_t l_sprite_data_size{
		p_config.constant(c::ID_SPRITE_DATA_END) -
		l_sprite_ptr.first
	};

	if (l_sprite_data.size() <= l_sprite_data_size)
		patch_bytes(l_sprite_data, p_rom, l_sprite_ptr.first);
	return std::make_pair(l_sprite_data.size(), l_sprite_data_size);
}

fe::Bank15PatchResult fe::ROM_Manager::encode_bank_15_data(const fe::Config& p_config,
	const fe::Game& p_game, std::vector<byte>& p_rom, bool p_encode_pal2mus) const {
	constexpr bool PAD_WITH_FF{ false };

	const auto free_ranges{ parse_bank_15_free_ranges(p_config) };
	std::size_t total_free_space{ 0 }, total_used_space{ 0 };

	for (const auto& [start, end] : free_ranges)
		total_free_space += end - start;

	std::vector<std::vector<std::vector<byte>>> all_bank15_data;
	std::vector<Pointer> ptrs;

	// pack pal2mus
	if (p_encode_pal2mus) {
		all_bank15_data.push_back({ p_game.m_pal_to_music.get_palette_bytes() });
		all_bank15_data.push_back({ p_game.m_pal_to_music.get_music_bytes() });

		ptrs.push_back(p_config.pointer(c::ID_PAL2MUS_PALETTE_PTR));
		ptrs.push_back(p_config.pointer(c::ID_PAL2MUS_MUSIC_PTR));

		// patch the pal2mus entry count - not premature since if alloc fails the patch will be rolled back
		p_rom.at(p_config.constant(c::ID_PAL2MUS_ENTRY_COUNT_OFFSET)) =
			static_cast<byte>(p_game.m_pal_to_music.get_slot_count()) - 1;
	}

	// pack all transition data
	std::vector<std::vector<byte>> l_all_sw_trans_data, l_all_ow_trans_data;
	for (std::size_t i{ 0 }; i < p_game.m_chunks.size(); ++i) {
		l_all_sw_trans_data.push_back(p_game.m_chunks[i].get_sameworld_transition_bytes());
		l_all_ow_trans_data.push_back(p_game.m_chunks[i].get_otherworld_transition_bytes());
	}

	all_bank15_data.push_back(l_all_sw_trans_data);
	all_bank15_data.push_back(l_all_ow_trans_data);

	ptrs.push_back(p_config.pointer(c::ID_SAMEWORLD_TRANS_PTR));
	ptrs.push_back(p_config.pointer(c::ID_OTHERWORLD_TRANS_PTR));

	// pack all spawn point data
	std::vector<byte> spawn_world, spawn_screen, spawn_stage, spawn_xpos, spawn_ypos, spawn_spriteset;
	for (const auto& spawn : p_game.m_spawn_locations) {
		spawn_world.push_back(spawn.m_world);
		spawn_screen.push_back(spawn.m_screen);
		spawn_stage.push_back(spawn.m_stage);
		spawn_xpos.push_back(spawn.m_x << 4);
		spawn_ypos.push_back(spawn.m_y << 4);
		spawn_spriteset.push_back(spawn.m_sprite_set);
	}

	all_bank15_data.push_back({ spawn_world });
	all_bank15_data.push_back({ spawn_screen });
	all_bank15_data.push_back({ spawn_stage });
	all_bank15_data.push_back({ spawn_xpos });
	all_bank15_data.push_back({ spawn_ypos });
	all_bank15_data.push_back({ spawn_spriteset });

	ptrs.push_back(p_config.pointer(c::ID_SPAWN_WORLD_PTR));
	ptrs.push_back(p_config.pointer(c::ID_SPAWN_SCREEN_PTR));
	ptrs.push_back(p_config.pointer(c::ID_SPAWN_STAGE_PTR));
	ptrs.push_back(p_config.pointer(c::ID_SPAWN_XPOS_PTR));
	ptrs.push_back(p_config.pointer(c::ID_SPAWN_YPOS_PTR));
	ptrs.push_back(p_config.pointer(c::ID_SPAWN_SPRITE_SET_PTR));

	// patch the bit count part of the mantra - it needs to be wide enough to encode/decode all spawns
	if (!is_sram_enabled(p_rom)) {
		byte l_bits{ bits_needed(p_game.m_spawn_locations.size()) };

		if (p_config.has_constant(c::ID_SPAWN_BIT_COUNT_DECODE_OFFSET))
			p_rom.at(p_config.constant(c::ID_SPAWN_BIT_COUNT_DECODE_OFFSET)) = l_bits;
		if (p_config.has_constant(c::ID_SPAWN_BIT_COUNT_ENCODE_OFFSET))
			p_rom.at(p_config.constant(c::ID_SPAWN_BIT_COUNT_ENCODE_OFFSET)) = l_bits;
	}

	// pack all building scene data
	std::vector<byte> bld_scene_pal, bld_scene_tileset, bld_scene_pos, bld_scene_mus;
	for (const auto& bscene : p_game.m_building_scenes) {
		bld_scene_pal.push_back(static_cast<byte>(bscene.m_palette));
		bld_scene_tileset.push_back(static_cast<byte>(bscene.m_tileset));
		bld_scene_pos.push_back(static_cast<byte>(bscene.m_x + 16 * bscene.m_y));
		bld_scene_mus.push_back(static_cast<byte>(bscene.m_music));
	}

	all_bank15_data.push_back({ bld_scene_pal });
	all_bank15_data.push_back({ bld_scene_tileset });
	all_bank15_data.push_back({ bld_scene_pos });
	all_bank15_data.push_back({ bld_scene_mus });

	ptrs.push_back(p_config.pointer(c::ID_BLD_SCENE_PALETTE_PTR));
	ptrs.push_back(p_config.pointer(c::ID_BLD_SCENE_TILESET_PTR));
	ptrs.push_back(p_config.pointer(c::ID_BLD_SCENE_POS_PTR));
	ptrs.push_back(p_config.pointer(c::ID_BLD_SCENE_MUSIC_PTR));

	fe::GodAllocator allocator;
	const auto allocresult{ allocator.init_and_allocate(ptrs, all_bank15_data, free_ranges,
		PAD_WITH_FF) };

	std::size_t free_range_cpu_start{ 0 };
	std::size_t free_range_cpu_end{ 0 };

	if (!allocresult)
		throw std::runtime_error(std::format("Could not pack all bank 15 data (transitions, palette-to-music, spawns, building scenes) within {} bytes",
			total_free_space));
	else {
		const auto& ptrtablewrites{ allocresult->ptr_table_writes };
		const auto& datawrites{ allocresult->bucket_writes };

		for (const auto& ptrwrite : ptrtablewrites)
			patch_bytes(ptrwrite.data, p_rom, ptrwrite.rom_offset);
		for (const auto& datawrite : datawrites) {
			patch_bytes(datawrite.data, p_rom, datawrite.rom_offset);
			total_used_space += datawrite.data.size();
		}

		// calculate cpu address range of the remainder of the last range
		// TODO: Make this more elegant
		constexpr std::size_t BANK15_ROM_START{ 0x10 + 0x0f * 0x4000 };
		constexpr std::size_t BANK15_CPU_START{ 0xc000 };

		const auto& last_range{ free_ranges.back() };
		const auto& last_write{ datawrites.back() };

		free_range_cpu_start = BANK15_CPU_START + (last_range.first + last_write.data.size() - BANK15_ROM_START);
		free_range_cpu_end = BANK15_CPU_START + (last_range.second - BANK15_ROM_START);
	}

	return fe::Bank15PatchResult{
		.used_bytes = total_used_space,
		.available_bytes = total_free_space,
		.free_range_cpu_start = free_range_cpu_start,
		.free_range_cpu_end = free_range_cpu_end
	};
}

// all static data patching
void fe::ROM_Manager::encode_static_data(const fe::Config& p_config, const fe::Game& p_game, std::vector<byte>& p_rom) const {
	encode_palette_data(p_config, p_game, p_rom);
	encode_stage_data(p_config, p_game, p_rom);
	encode_mattock_animations(p_config, p_game, p_rom);
	encode_push_block(p_config, p_game, p_rom);
	encode_jump_on_tiles(p_config, p_game, p_rom);
	encode_scene_data(p_config, p_game, p_rom);
	encode_fog_data(p_config, p_game, p_rom);

	// TODO: The title screen uses one of the "world palettes" - so make sure this is patched last
	// can we handle this more elegantly?
	p_game.m_gfx_manager.patch_rom(p_rom);
}

void fe::ROM_Manager::encode_chr_data(const fe::Config& p_config,
	const fe::Game& p_game, std::vector<byte>& p_rom) const {

	const std::size_t tileset_count{ p_config.constant(c::ID_WORLD_TILESET_COUNT) };

	// drop all chr tiles in the tileset chr bank
	std::size_t l_chr_wtile_offset{ bank_no_to_file_offset(static_cast<byte>(p_config.constant(c::ID_TILESET_PRIMARY_BANK))) };
	std::size_t l_chr_wtile_offset_2nd{ 0 };
	if (p_game.m_tileset_type == TilesetType::Doubled)
		l_chr_wtile_offset_2nd = bank_no_to_file_offset(static_cast<byte>(p_config.constant(c::ID_TILESET_SECONDARY_BANK)));

	std::size_t l_chr_offset{ 0 }, l_chr_2nd_offset{ 0 };

	for (std::size_t i{ 0 }; i < tileset_count; ++i) {
		const auto& primary{ p_game.m_tilesets.at(i) };

		if (primary.tiles.size() % 16 != 0 || primary.start_idx % 16 != 0)
			throw std::runtime_error(std::format("Tileset has chr-tile count of {} and ppu start index {} - but both must be divisible by 16 to fit on ppu pages", primary.tiles.size(), primary.start_idx));
		else if (primary.start_idx + primary.tiles.size() > 256)
			throw std::runtime_error(std::format("Tileset has chr-tile count of {} and ppu start index {} - but last index must be < 256", primary.tiles.size(), primary.start_idx));

		for (const auto& tile : primary.tiles) {
			if (l_chr_offset >= 0x4000)
				throw std::runtime_error("Chr-tiles across world tilesets exceeds bank size");
			patch_bytes(tile.to_bytes(), p_rom, l_chr_wtile_offset + l_chr_offset);
			l_chr_offset += 16;
		}

		if (p_game.m_tileset_type == TilesetType::Doubled) {
			const auto& secondary{ p_game.m_tilesets.at(i + tileset_count) };

			if (secondary.start_idx != primary.start_idx || secondary.tiles.size() != primary.tiles.size()) {
				throw std::runtime_error(std::format("Tileset {} and doubled tileset {} must have identical metadata",
					i, i + tileset_count));
			}

			for (const auto& tile : secondary.tiles) {
				patch_bytes(tile.to_bytes(), p_rom, l_chr_wtile_offset_2nd + l_chr_2nd_offset);
				l_chr_2nd_offset += 16;
			}
		}
	}

	// next patch the ptr table - we know where each ptr should point
	std::size_t l_tileset_to_addr{ p_config.constant(c::ID_WORLD_TILESET_TO_ADDR_OFFSET) };
	// char bank is loaded into cpu mem 0x8000
	std::size_t l_rel_addr{ 0x8000 };

	for (std::size_t i{ 0 }; i < tileset_count; ++i) {
		p_rom.at(l_tileset_to_addr + 2 * i) = static_cast<byte>(l_rel_addr % 256);
		p_rom.at(l_tileset_to_addr + 2 * i + 1) = static_cast<byte>(l_rel_addr / 256);
		l_rel_addr += 16 * p_game.m_tilesets[i].tiles.size();
	}

	// next patch the upper ppu address for each tileset, this depends on the ppu start index
	std::size_t ppu_addr_offset{ l_tileset_to_addr + 2 * tileset_count };
	for (std::size_t i{ 0 }; i < tileset_count; ++i) {
		p_rom.at(ppu_addr_offset + i) = static_cast<byte>(
			0x10 + (p_game.m_tilesets.at(i).start_idx / 0x10)
			);
	}

	// next patch the number of ppu pages for each tileset, this depends on the chr tile count
	std::size_t ppu_numpage_offset{ l_tileset_to_addr + 3 * tileset_count };
	for (std::size_t i{ 0 }; i < tileset_count; ++i) {
		p_rom.at(ppu_numpage_offset + i) = static_cast<byte>(
			p_game.m_tilesets.at(i).tiles.size() / 0x10
			);
	}
}

// patch ROM in place for the palette data
void fe::ROM_Manager::encode_palette_data(const fe::Config& p_config,
	const fe::Game& p_game, std::vector<byte>& p_rom) const {
	std::size_t l_palette_offset{ p_game.get_palette_file_offset(p_config) };
	for (const auto& palette : p_game.m_palettes) {
		patch_bytes(palette, p_rom, l_palette_offset);
		l_palette_offset += 16;
	}

	// we are now at the palette to hud idx offset
	const auto& hud{ p_game.m_hud_attributes };
	for (std::size_t i{ 0 }; i < hud.m_palette_to_hud_idx.size(); ++i)
		p_rom.at(l_palette_offset + i) = hud.m_palette_to_hud_idx[i];

	// and finally patch the hud attributes themselves
	std::size_t l_hud_attr_offset{ p_config.constant(c::ID_HUD_ATTRIBUTE_LOOKUP_OFFSET) };
	for (std::size_t i{ 0 }; i < hud.m_hud_attributes.size(); ++i)
		p_rom.at(l_hud_attr_offset + i) = hud.m_hud_attributes[i].to_byte();
}

// patch ROM in place for the stage data
void fe::ROM_Manager::encode_stage_data(const fe::Config& p_config, const fe::Game& p_game, std::vector<byte>& p_rom) const {
	const auto& l_stages{ p_game.m_stages };

	// the stage data itself
	for (std::size_t i{ 0 }; i < 6; ++i) {
		const auto& l_stage{ l_stages.m_stages[i] };

		p_rom.at(p_config.constant(c::ID_STAGE_CONN_OFFSET) + 2 * i) = static_cast<byte>(l_stage.m_prev_stage);
		p_rom.at(p_config.constant(c::ID_STAGE_CONN_OFFSET) + 2 * i + 1) = static_cast<byte>(l_stage.m_next_stage);
		p_rom.at(p_config.constant(c::ID_STAGE_SCREEN_OFFSET) + 2 * i) = static_cast<byte>(l_stage.m_prev_screen);
		p_rom.at(p_config.constant(c::ID_STAGE_SCREEN_OFFSET) + 2 * i + 1) = static_cast<byte>(l_stage.m_next_screen);
		p_rom.at(p_config.constant(c::ID_STAGE_REQ_OFFSET) + 2 * i) = static_cast<byte>(l_stage.m_prev_requirement);
		p_rom.at(p_config.constant(c::ID_STAGE_REQ_OFFSET) + 2 * i + 1) = static_cast<byte>(l_stage.m_next_requirement);
		p_rom.at(p_config.constant(c::ID_STAGE_TO_WORLD_OFFSET) + i) = static_cast<byte>(l_stage.m_world_id);
	}

	// start data 
	p_rom.at(p_config.constant(c::ID_GAME_START_SCREEN_OFFSET)) = static_cast<byte>(l_stages.m_start_screen);
	p_rom.at(p_config.constant(c::ID_GAME_START_POS_OFFSET)) = l_stages.m_start_x + (l_stages.m_start_y << 4);
	p_rom.at(p_config.constant(c::ID_GAME_START_HP_OFFSET)) = l_stages.m_start_hp;
}

std::vector<byte> fe::ROM_Manager::encode_game_sameworld_trans(const fe::Config& p_config,
	const fe::Game& p_game) const {
	auto l_sw_ptr{ p_config.pointer(c::ID_SAMEWORLD_TRANS_PTR) };

	std::vector<std::vector<byte>> l_all_sw_trans_data;

	for (std::size_t i{ 0 }; i < p_game.m_chunks.size(); ++i) {
		l_all_sw_trans_data.push_back(
			p_game.m_chunks[i].get_sameworld_transition_bytes()
		);
	}

	return build_pointer_table_and_data_aggressive(l_sw_ptr.first,
		l_sw_ptr.second, l_all_sw_trans_data);
}


std::vector<byte> fe::ROM_Manager::encode_game_otherworld_trans(const fe::Config& p_config,
	const fe::Game& p_game) const {
	auto l_ow_ptr{ p_config.pointer(c::ID_OTHERWORLD_TRANS_PTR) };
	std::vector<std::vector<byte>> l_all_ow_trans_data;

	for (std::size_t i{ 0 }; i < p_game.m_chunks.size(); ++i) {
		l_all_ow_trans_data.push_back(
			p_game.m_chunks[i].get_otherworld_transition_bytes()
		);
	}

	return build_pointer_table_and_data_aggressive(l_ow_ptr.first,
		l_ow_ptr.second, l_all_ow_trans_data);
}

// creates the ptr table and data as one contiguous blob
std::vector<byte> fe::ROM_Manager::build_pointer_table_and_data_aggressive(
	std::size_t p_rom_loc_ptr_table,
	std::size_t p_ptr_base_rom_offset,
	const std::vector<std::vector<byte>>& p_data) const {
	auto l_data{ build_pointer_table_and_data_aggressive_decoupled(p_rom_loc_ptr_table, p_ptr_base_rom_offset,
		p_rom_loc_ptr_table + 2 * p_data.size(), p_data) };

	std::vector<byte> l_result(l_data.first);
	l_result.insert(end(l_result), begin(l_data.second), end(l_data.second));

	return l_result;
}

// look for deduplication opportunities by putting the largest data elements
// first, and then see if any of the smaller are contiguous sub-data of any previous
// TODO: Make it even more aggressive by using pointer-bytes made so far
// as data (pointer destinations), if possible
std::pair<std::vector<byte>, std::vector<byte>> fe::ROM_Manager::build_pointer_table_and_data_aggressive_decoupled(
	std::size_t p_rom_loc_ptr_table,
	std::size_t p_ptr_base_rom_offset,
	std::size_t p_rom_loc_data,
	const std::vector<std::vector<byte>>& p_data) const
{
	struct Entry {
		const std::vector<byte>* data;
		std::size_t original_index;
	};

	// Step 1: Sort input blocks by descending size for better deduplication
	std::vector<Entry> sorted;
	sorted.reserve(p_data.size());
	for (std::size_t i = 0; i < p_data.size(); ++i)
		sorted.push_back({ &p_data[i], i });

	std::sort(sorted.begin(), sorted.end(), [](const Entry& a, const Entry& b) {
		return a.data->size() > b.data->size();
		});

	// Step 2: Build deduplicated data section and track pointer targets
	std::vector<byte> data_section;
	std::vector<std::size_t> pointers(p_data.size());

	for (const auto& entry : sorted) {
		const auto& vec = *entry.data;
		std::size_t offset = std::string::npos;

		// Brute-force search for subvector match in already placed data
		for (std::size_t i = 0; i + vec.size() <= data_section.size(); ++i) {
			if (std::equal(vec.begin(), vec.end(), data_section.begin() + i)) {
				offset = i;
				break;
			}
		}

		// If no match found, append new data
		if (offset == std::string::npos) {
			offset = data_section.size();
			data_section.insert(data_section.end(), vec.begin(), vec.end());
		}

		// Compute ROM address of the data block
		std::size_t rom_offset = p_rom_loc_data + offset;
		pointers[entry.original_index] = rom_offset - p_ptr_base_rom_offset;
	}

	// Step 3: Build pointer table (2 bytes per pointer, little-endian)
	std::vector<byte> pointer_table(p_data.size() * 2);
	for (std::size_t i = 0; i < p_data.size(); ++i) {
		std::size_t ptr = pointers[i];
		pointer_table[i * 2] = static_cast<byte>(ptr & 0xFF);       // Low byte
		pointer_table[i * 2 + 1] = static_cast<byte>((ptr >> 8) & 0xFF); // High byte
	}

	// Step 4: Return pointer table and data section separately
	return { pointer_table, data_section };
}

void fe::ROM_Manager::encode_mattock_animations(const fe::Config& p_config,
	const fe::Game& p_game, std::vector<byte>& p_rom) const {

	std::size_t l_mattock_anim_offset{ p_config.constant(c::ID_MATTOCK_ANIM_OFFSET) };
	for (std::size_t i{ 0 }; i < 8; ++i) {
		for (std::size_t m{ 0 }; m < 4; ++m)
			p_rom.at(l_mattock_anim_offset + 4 * i + m) =
			p_game.m_chunks.at(i).m_mattock_animation.at(m);
	}
}

void fe::ROM_Manager::encode_push_block(const fe::Config& p_config,
	const fe::Game& p_game, std::vector<byte>& p_rom) const {
	const auto& l_pb{ p_game.m_push_block };

	p_rom.at(p_config.constant(c::ID_PTM_STAGE_NO_OFFSET)) = l_pb.m_stage;
	p_rom.at(p_config.constant(c::ID_PTM_SCREEN_NO_OFFSET)) = l_pb.m_screen;
	p_rom.at(p_config.constant(c::ID_PTM_START_POS_OFFSET)) = (l_pb.m_y << 4) + l_pb.m_x;
	p_rom.at(p_config.constant(c::ID_PTM_POS_DELTA_OFFSET)) = l_pb.m_pos_delta;
	p_rom.at(p_config.constant(c::ID_PTM_REPLACE_TILE_OFFSET)) = l_pb.m_source_0;
	p_rom.at(p_config.constant(c::ID_PTM_REPLACE_TILE_OFFSET) + 1) = l_pb.m_source_1;
	p_rom.at(p_config.constant(c::ID_PTM_REPLACE_TILE_OFFSET) + 2) = l_pb.m_target_0;
	p_rom.at(p_config.constant(c::ID_PTM_REPLACE_TILE_OFFSET) + 3) = l_pb.m_target_1;
	p_rom.at(p_config.constant(c::ID_PTM_TILE_NO_OFFSET)) = l_pb.m_draw_block;
	p_rom.at(p_config.constant(c::ID_PTM_BLOCK_COUNT_OFFSET)) = l_pb.m_block_count;
	p_rom.at(p_config.constant(c::ID_PTM_COVER_POS_OFFSET)) = (l_pb.m_cover_y << 4) + l_pb.m_cover_x;
}

void fe::ROM_Manager::encode_jump_on_tiles(const fe::Config& p_config,
	const fe::Game& p_game, std::vector<byte>& p_rom) const {
	std::size_t l_jump_on_anim_offset{ p_config.constant(c::ID_JUMP_ON_ANIM_OFFSET) };
	for (std::size_t i{ 0 }; i < p_game.m_jump_on_animation.size() && i < 4; ++i)
		p_rom.at(l_jump_on_anim_offset + i) = p_game.m_jump_on_animation[i];
}

void fe::ROM_Manager::encode_scene_data(const fe::Config& p_config, const fe::Game& p_game,
	std::vector<byte>& p_rom) const {
	// patch scenes for each world
	std::size_t l_wscene_start{ p_config.constant(c::ID_WORLD_SCENE_OFFSET) };
	const auto& wscenes{ p_game.m_chunks };

	for (std::size_t i{ 0 }; i < wscenes.size(); ++i) {
		p_rom.at(l_wscene_start + i) = static_cast<byte>(wscenes[i].m_scene.m_tileset);
		p_rom.at(l_wscene_start + 8 + i) = static_cast<byte>(wscenes[i].m_scene.m_palette);
		p_rom.at(l_wscene_start + 16 + i) = wscenes[i].m_scene.get_pos_as_byte();
		p_rom.at(l_wscene_start + 24 + i) = static_cast<byte>(wscenes[i].m_scene.m_music);
	}
}

void fe::ROM_Manager::encode_fog_data(const fe::Config& p_config, const fe::Game& p_game, std::vector<byte>& p_rom) const {
	p_rom.at(p_config.constant(c::ID_FOG_WORLD_OFFSET)) = p_game.m_fog.m_world_no;
	p_rom.at(p_config.constant(c::ID_FOG_PALETTE_OFFSET)) = p_game.m_fog.m_palette_no;
}

std::size_t fe::ROM_Manager::get_music_count(const fe::Config& p_config, const std::vector<byte>& p_rom) const {
	auto musicptr{ p_config.pointer(c::ID_MUSIC_PTR) };
	std::size_t result{ 0 };
	std::size_t lowest_target{ 0x10000 };

	for (std::size_t i{ 0 }; ; i += 2) {
		std::size_t next_ptr_addr{ (musicptr.first - musicptr.second) + (i + 2) };
		if (next_ptr_addr > lowest_target + 1)
			break;

		++result;
		std::size_t ptr_addr{ static_cast<std::size_t>(p_rom.at(musicptr.first + i)) +
			256 * static_cast<std::size_t>(p_rom.at(musicptr.first + i + 1)) };
		lowest_target = std::min(lowest_target, ptr_addr);
	}

	return result / 4;
}

std::size_t fe::ROM_Manager::bank_no_to_file_offset(byte p_bank_no) {
	return 0x4000 * static_cast<std::size_t>(p_bank_no) + 0x10;
}

int fe::ROM_Manager::get_bank_byte_diffs(const std::vector<byte>& p_rom,
	byte p_bank_a, byte p_bank_b) {
	const std::size_t BANK_A_START{ bank_no_to_file_offset(p_bank_a) };
	const std::size_t BANK_B_START{ bank_no_to_file_offset(p_bank_b) };

	int diffs{ 0 };

	for (std::size_t i{ 0 }; i < 0x4000; ++i)
		if (p_rom.at(BANK_A_START + i) != p_rom.at(BANK_B_START + i))
			++diffs;

	return diffs;
}

void fe::ROM_Manager::duplicate_static_bank(std::vector<byte>& p_rom) {
	auto bank15_start{ bank_no_to_file_offset(15) };
	auto bank31_start{ bank_no_to_file_offset(31) };

	for (std::size_t i{ 0 }; i < 0x4000; ++i)
		p_rom.at(bank31_start + i) = p_rom.at(bank15_start + i);
}

bool fe::ROM_Manager::duplicate_static_bank_if_needed(const fe::Config& p_config, std::vector<byte>& p_rom) {
	bool l_duplicate{ p_config.boolean_or(fe::c::ID_DUPLICATE_STATIC_BANK, false) };

	if (l_duplicate)
		duplicate_static_bank(p_rom);

	return l_duplicate;
}

void fe::ROM_Manager::clear_rom_section(std::vector<byte>& p_rom, std::size_t p_start,
	std::size_t p_end, byte p_value) {
	for (std::size_t i{ p_start }; i < p_end; ++i)
		p_rom.at(i) = p_value;
}

std::pair<std::size_t, std::size_t> fe::ROM_Manager::file_range_to_cpu_range(const std::pair<std::size_t, std::size_t>& p_range) {
	constexpr std::size_t INES_HEADER_SIZE{ 0x10 };
	constexpr std::size_t PRG_BANK_SIZE{ 0x4000 };
	constexpr std::size_t CPU_BANK_START{ 0x8000 };
	constexpr std::size_t CPU_STATIC_BANK_START{ 0xc000 };

	if (p_range.first >= p_range.second || p_range.first < INES_HEADER_SIZE)
		throw std::runtime_error("Invalid ROM file range");

	const std::size_t start_bank{ (p_range.first - INES_HEADER_SIZE) / PRG_BANK_SIZE };
	const std::size_t end_bank{ (p_range.second - 1 - INES_HEADER_SIZE) / PRG_BANK_SIZE };

	if (start_bank != end_bank)
		throw std::runtime_error("ROM file range crosses PRG bank boundary");

	const std::size_t bank_file_start{ INES_HEADER_SIZE + start_bank * PRG_BANK_SIZE };

	const std::size_t cpu_bank_start{ start_bank == 15 || start_bank == 31 ?
		CPU_STATIC_BANK_START : CPU_BANK_START };

	return std::make_pair(cpu_bank_start + p_range.first - bank_file_start,
		cpu_bank_start + p_range.second - bank_file_start);
}

std::pair<std::size_t, std::size_t> fe::ROM_Manager::find_trailing_free_range(const std::vector<byte>& p_rom,
	const std::pair<std::size_t, std::size_t>& p_range,
	byte p_free_value, std::size_t p_cushion) {
	if (p_range.first >= p_range.second || p_range.second > p_rom.size())
		throw std::runtime_error("Invalid ROM file range");

	std::size_t start{ p_range.second };

	while (start > p_range.first && p_rom.at(start - 1) == p_free_value)
		--start;

	start = std::min(start + p_cushion, p_range.second);

	return { start, p_range.second };
}

uint16_t fe::ROM_Manager::find_trailing_free_cpu_addr(const std::vector<byte>& p_rom, byte p_bank,
	byte p_free_value, std::size_t p_cushion) {
	constexpr std::size_t HEADER_SIZE{ 0x10 };
	constexpr std::size_t BANK_SIZE{ 0x4000 };

	const std::size_t bank_start{ HEADER_SIZE + static_cast<std::size_t>(p_bank) * BANK_SIZE };
	const std::size_t bank_end{ bank_start + BANK_SIZE };
	const auto free_range{ find_trailing_free_range(p_rom,{ bank_start, bank_end }, p_free_value, p_cushion) };

	return static_cast<uint16_t>(0x8000 + (free_range.first - bank_start));
}

void fe::ROM_Manager::clear_bank_data(std::vector<byte>& p_rom, byte p_bank_no) const {
	auto bank_start{ bank_no_to_file_offset(p_bank_no) };

	for (std::size_t i{ 0 }; i < 0x4000; ++i)
		p_rom.at(bank_start + i) = 0xff;
}

bool fe::ROM_Manager::is_bank_clear(const std::vector<byte>& p_rom, byte p_bank_no) const {
	auto bank_start{ bank_no_to_file_offset(p_bank_no) };

	for (std::size_t i{ 0 }; i < 0x4000; ++i)
		if (p_rom.at(bank_start + i) != 0xff)
			return false;

	return true;
}

std::vector<std::pair<std::size_t, std::size_t>> fe::ROM_Manager::parse_bank_15_free_ranges(const fe::Config& p_config) {
	const auto freespace_strs{ p_config.bmap(c::ID_BANK15_FREE_SPACE) };
	std::vector<std::pair<std::size_t, std::size_t>> free_ranges;

	for (const auto& kv : freespace_strs) {
		auto endpoints{ klib::str::split_string(kv.second, ':') };
		if (endpoints.size() != 2)
			throw std::runtime_error(std::format("Invalid ROM range: {}", kv.second));

		std::size_t start_ep{ static_cast<std::size_t>(klib::str::parse_numeric(klib::str::trim(endpoints.at(0)))) };
		std::size_t end_ep{ static_cast<std::size_t>(klib::str::parse_numeric(klib::str::trim(endpoints.at(1)))) };

		if (start_ep >= end_ep)
			throw std::runtime_error(std::format("Invalid ROM range: {}", kv.second));

		free_ranges.emplace_back(start_ep, end_ep);
	}

	return free_ranges;
}

bool fe::ROM_Manager::is_nes_2(const std::vector<byte>& p_rom) {
	constexpr byte NES_2_HEADER_MASK{ 0x0c };
	constexpr byte NES_2_HEADER_VALUE{ 0x08 };

	return (p_rom.at(7) & NES_2_HEADER_MASK) == NES_2_HEADER_VALUE;
}

bool fe::ROM_Manager::is_sram_enabled(const std::vector<byte>& p_rom) {
	return p_rom.at(6) & 0x02;
}

void fe::ROM_Manager::enable_sram(std::vector<byte>& p_rom) {
	constexpr byte BATTERY_BACKED_PRG_RAM{ 0x02 };

	constexpr byte PRG_RAM_MASK{ 0x0f };
	constexpr byte PRG_NVRAM_8K{ 0x70 };

	// mark PRG-RAM as battery-backed
	p_rom.at(6) |= BATTERY_BACKED_PRG_RAM;

	// NES 2.0 additionally specifies the PRG-NVRAM size
	if (is_nes_2(p_rom)) {
		if (is_mmc3(p_rom))
			p_rom.at(10) = PRG_NVRAM_8K;
		else
			p_rom.at(10) = (p_rom.at(10) & PRG_RAM_MASK) | PRG_NVRAM_8K;
	}
}

bool fe::ROM_Manager::is_mmc3(const std::vector<byte>& p_rom) {
	return (p_rom.at(6) & 0xf0) == 0x40 &&
		(p_rom.at(7) & 0xf0) == 0x00 &&
		(!is_nes_2(p_rom) || (p_rom.at(8) & 0x0f) == 0x00);
}
