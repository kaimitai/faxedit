#include "TilemapChanges.h"
#include <algorithm>
#include <cassert>
#include <format>
#include <stdexcept>

fh::TilemapChanges::TilemapChanges(byte p_init_max_world_idx) {
	resize_data_if_needed(p_init_max_world_idx);
}

bool fh::TilemapChanges::empty(void) const {
	for (const auto& world : data)
		if (!world.empty())
			return false;

	return true;
}

std::vector<byte> fh::TilemapChanges::to_bytes(word cpu_addr) const {
	std::vector<byte> result;

	const std::size_t world_ptr_table_size = data.size() * sizeof(word);
	word next_cpu_addr = static_cast<word>(cpu_addr + world_ptr_table_size + EOE_TILEMAP_CHANGE_HEADER.size());

	std::vector<word> world_table_addrs;

	for (std::size_t world{ 0 }; world < data.size(); ++world) {
		world_table_addrs.push_back(next_cpu_addr);
		next_cpu_addr += static_cast<word>(descriptor_count(static_cast<byte>(world)) * DESCRIPTOR_SIZE + 1);
	}

	std::vector<std::vector<word>> block_addrs(data.size());

	for (std::size_t world{ 0 }; world < data.size(); ++world) {
		for (const auto& [screen, change] : data[world]) {
			for (const auto& flag_change : change.flags) {
				block_addrs[world].push_back(next_cpu_addr);
				next_cpu_addr += static_cast<word>(1 + flag_change.changes.size() * 2);
			}
		}
	}

	const word empty_table_addr = next_cpu_addr;

	// emit header with version info for the sake of disassembly
	result.insert(result.end(), begin(EOE_TILEMAP_CHANGE_HEADER), end(EOE_TILEMAP_CHANGE_HEADER));

	// emit world pointers
	for (std::size_t world = 0; world < data.size(); ++world) {
		word addr = data[world].empty() ? empty_table_addr : world_table_addrs[world];

		result.push_back(addr & 0xff);
		result.push_back(addr >> 8);
	}

	// emit descriptors in screen order, preserving user-defined flag order
	for (std::size_t world = 0; world < data.size(); ++world) {
		std::size_t descriptor_idx{ 0 };

		for (const auto& [screen, change] : data[world]) {
			for (const auto& flag_change : change.flags) {
				const word addr = block_addrs[world].at(descriptor_idx++);

				result.push_back(screen);
				result.push_back(flag_change.flag);
				result.push_back(addr & 0xff);
				result.push_back(addr >> 8);
			}
		}

		result.push_back(0xff);
	}

	// emit tile change blocks in descriptor order
	for (std::size_t world{ 0 }; world < data.size(); ++world) {
		for (const auto& [screen, change] : data[world]) {
			for (const auto& flag_change : change.flags) {
				if (flag_change.changes.empty())
					throw std::runtime_error(
						std::format(
							"Flag {} for screen {} in world {} has no tile changes",
							flag_change.flag, screen, world));

				result.push_back(static_cast<byte>(flag_change.changes.size()));

				for (const auto& tile : flag_change.changes) {
					result.push_back(static_cast<byte>((tile.y << 4) | tile.x));
					result.push_back(tile.id);
				}
			}
		}
	}

	// shared 0xff for all worlds with no screen tilemap changes
	result.push_back(0xff);
	++next_cpu_addr;

	assert(result.size() == static_cast<std::size_t>(next_cpu_addr - cpu_addr));

	return result;
}

bool fh::TilemapChanges::has_multi_flag_screens(void) const {
	for (const auto& world : data)
		for (const auto& [screen, change] : world)
			if (change.flags.size() > 1)
				return true;

	return false;
}

void fh::TilemapChanges::resize_data_if_needed(byte p_world) {
	if (p_world > MAX_WORLD)
		throw std::runtime_error(std::format("World {} exceeds the maximum supported world index ({})", p_world, MAX_WORLD));

	if (data.size() <= p_world)
		data.resize(p_world + 1);
}

std::size_t fh::TilemapChanges::descriptor_count(byte p_world) const {
	std::size_t result{ 0 };

	for (const auto& [screen, change] : data.at(p_world))
		result += change.flags.size();

	return result;
}

void fh::TilemapChanges::add_flag(byte p_world, byte p_screen, byte p_flag) {
	resize_data_if_needed(p_world);

	if (p_screen == 0xff)
		throw std::runtime_error("Screen $ff is reserved as the descriptor terminator");

	if (descriptor_count(p_world) >= MAX_DESCRIPTORS_PER_WORLD)
		throw std::runtime_error(std::format(
			"World {} exceeds the maximum of {} tilemap change descriptors",
			p_world, MAX_DESCRIPTORS_PER_WORLD));

	auto& flags = data[p_world][p_screen].flags;

	auto it = std::find_if(begin(flags), end(flags),
		[p_flag](const FlagTilemapChange& change) {
			return change.flag == p_flag;
		});

	if (it != end(flags))
		throw std::runtime_error(std::format(
			"Duplicate flag {} for screen {} in world {}",
			p_flag, p_screen, p_world));

	flags.push_back(FlagTilemapChange{ .flag = p_flag });
}

void fh::TilemapChanges::add_change(byte p_world, byte p_screen, byte p_flag,
	byte p_x, byte p_y, byte p_id) {
	if (p_world >= data.size())
		throw std::runtime_error(std::format("World {} not initialized", p_world));

	auto it = data[p_world].find(p_screen);

	if (it == end(data[p_world]))
		throw std::runtime_error(std::format("Screen {} in world {} has not been initialized", p_screen, p_world));

	auto& flags = it->second.flags;

	auto flag_it = std::find_if(begin(flags), end(flags),
		[p_flag](const FlagTilemapChange& change) {
			return change.flag == p_flag;
		});

	if (flag_it == end(flags))
		throw std::runtime_error(std::format("Flag {} for screen {} in world {} has not been initialized",
			p_flag, p_screen, p_world));

	if (p_x >= 16 || p_y >= 13)
		throw std::runtime_error(std::format("Tile coordinate ({}, {}) is outside the supported range (0-15 by 0-12)",
			p_x, p_y));

	if (flag_it->changes.size() >= MAX_TILE_CHANGES)
		throw std::runtime_error(std::format("Flag {} for screen {} in world {} exceeds the maximum of {} tile changes",
			p_flag, p_screen, p_world, MAX_TILE_CHANGES));

	flag_it->changes.push_back(TileChange{
		.x = p_x,
		.y = p_y,
		.id = p_id
		});
}
