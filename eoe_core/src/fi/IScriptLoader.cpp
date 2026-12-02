#include "IScriptLoader.h"
#include "common/klib/Asm6502.h"
#include "fi_constants.h"
#include <algorithm>
#include <format>

using byte = unsigned char;

fi::IScriptLoader::IScriptLoader(const fe::Config& p_config,
	const std::vector<byte>& p_rom, const std::map<byte, fi::Opcode>& p_opcodes) :
	m_opcodes{ p_opcodes }
{
	parse_strings(p_config, p_rom);

	auto l_iscript_ptr{ p_config.pointer(c::ID_ISCRIPT_PTR_LO) };
	std::size_t l_iscript_hi_ref_offset{ p_config.constant(c::ID_ISCRIPT_HI_REF_OFFSET) };
	std::size_t l_iscript_hi_addr{ static_cast<std::size_t>(p_rom.at(l_iscript_hi_ref_offset)) +
		256 * static_cast<std::size_t>(p_rom.at(l_iscript_hi_ref_offset + 1)) };

	std::size_t l_iscript_count{ l_iscript_hi_addr - (l_iscript_ptr.first - l_iscript_ptr.second) };

	m_ptr_zero_addr = l_iscript_ptr.second;
	m_defines_item = p_config.bmap(c::ID_DEFINES_ITEM);
	m_defines_quest = p_config.bmap(c::ID_DEFINES_QUEST);
	m_defines_rank = p_config.bmap(c::ID_DEFINES_RANK);
	m_defines_textbox = p_config.bmap(c::ID_DEFINES_TEXTBOX);

	for (std::size_t i{ 0 }; i < l_iscript_count; ++i)
		m_ptr_table.push_back(static_cast<std::size_t>(p_rom.at(l_iscript_ptr.first + i))
			+ 256 * static_cast<std::size_t>(p_rom.at(l_iscript_ptr.first + l_iscript_count + i))
			+ l_iscript_ptr.second);
}

std::size_t fi::IScriptLoader::get_script_count(void) const {
	return m_ptr_table.size();
}

// TODO: Move metadata parsing out to separate function as well
// this function should never be called as it is
void fi::IScriptLoader::reset(void) {
	m_ptr_table.clear();
	m_instructions.clear();
	m_shops.clear();
	m_jump_targets.clear();
	m_shop_addresses.clear();
	m_strings.clear();
	m_banked_strings.clear();
}

void fi::IScriptLoader::parse_rom(const std::vector<byte>& p_rom) {
	for (const auto offset : m_ptr_table)
		parse_blob_from_entrypoint(p_rom, offset, true);

	normalize_shop_indexes();
}

const std::map<size_t, fi::Instruction>& fi::IScriptLoader::parse_script_raw(const std::vector<byte>& p_rom,
	std::size_t p_script_no) {
	m_instructions.clear();
	m_jump_targets.clear();

	parse_blob_from_entrypoint(p_rom, m_ptr_table[p_script_no], true);

	return m_instructions;
}

const std::map<byte, fi::Opcode>& fi::IScriptLoader::get_opcodes(void) const {
	return m_opcodes;
}

const std::map<std::size_t, fi::Instruction>& fi::IScriptLoader::get_instructions(void) const {
	return m_instructions;
}

const std::vector<std::size_t>& fi::IScriptLoader::get_ptr_table(void) const {
	return m_ptr_table;
}

const std::set<std::size_t>& fi::IScriptLoader::get_jump_targets(void) const {
	return m_jump_targets;
}

const std::vector<fi::FaxString>& fi::IScriptLoader::get_strings(void) const {
	return m_strings;
}

const std::map<byte, std::vector<fi::FaxString>>& fi::IScriptLoader::get_banked_strings(void) const {
	return m_banked_strings;
}

const std::vector<fi::Shop>& fi::IScriptLoader::get_shops(void) const {
	return m_shops;
}

void fi::IScriptLoader::parse_strings(const fe::Config& p_config, const std::vector<byte>& p_rom) {
	m_strings.clear();
	m_string_pointers.clear();
	std::string encodedstring;

	const auto& lc_char_map{ p_config.bmap(c::ID_STRING_CHAR_MAP) };
	// where each string starts, for TextPointer operands
	std::size_t pointer_target{ p_config.constant(c::ID_STRING_DATA_START) };

	for (std::size_t i{ pointer_target };
		i < p_config.constant(c::ID_STRING_DATA_END) && m_strings.size() < 255;
		++i) {

		if (p_rom.at(i) == 0xff) {
			m_string_pointers[klib::Asm6502::get_rom_address(pointer_target).CpuAddr] = m_strings.size();
			pointer_target = i + 1;
			m_strings.push_back(encodedstring);
			encodedstring.clear();
		}
		else {
			byte b{ p_rom.at(i) };
			auto iter{ lc_char_map.find(b) };
			if (iter == end(lc_char_map))
				encodedstring += std::format("<${:02x}>", b);
			else
				encodedstring += iter->second;
		}

	}

	// banked strings
	constexpr std::size_t PRG_BANK_SIZE{ 0x4000 };
	constexpr std::size_t INES_HEADER_SIZE{ 0x10 };

	const std::size_t string_start{ p_config.constant(c::ID_STRING_DATA_START) };
	const std::size_t string_end{ p_config.constant(c::ID_STRING_DATA_END) };
	const std::size_t source_bank{ (string_start - INES_HEADER_SIZE) / PRG_BANK_SIZE };
	const std::size_t bank_offset{ (string_start - INES_HEADER_SIZE) % PRG_BANK_SIZE };
	const std::size_t capacity{ string_end - string_start };

	m_banked_strings.clear();

	for (const byte bank : p_config.vset_as_set(c::ID_STRING_BANKS)) {
		if (bank == source_bank)
			throw std::runtime_error("Banked strings cannot use the original string bank");

		const std::size_t start{
			INES_HEADER_SIZE + static_cast<std::size_t>(bank) * PRG_BANK_SIZE + bank_offset
		};

		std::string encoded_banked_string;
		auto& strings{ m_banked_strings[bank] };

		for (std::size_t i{ start }; i < start + capacity && strings.size() < 255; ++i) {
			const byte b{ p_rom.at(i) };

			if (b == 0xff) {
				strings.emplace_back(encoded_banked_string);
				encoded_banked_string.clear();
			}
			else {
				const auto iter{ lc_char_map.find(b) };

				if (iter == lc_char_map.end())
					encoded_banked_string += std::format("<${:02x}>", b);
				else
					encoded_banked_string += iter->second;
			}
		}
	}
}

byte fi::IScriptLoader::read_byte(const std::vector<byte>& p_rom, std::size_t& offset) const {
	if (offset >= p_rom.size())
		throw std::out_of_range("ROM read out of bounds");
	return p_rom[offset++];
}

uint16_t fi::IScriptLoader::read_short(const std::vector<byte>& p_rom, std::size_t& offset) const {
	uint8_t lo = read_byte(p_rom, offset);
	uint8_t hi = read_byte(p_rom, offset);
	return static_cast<uint16_t>(hi << 8 | lo);
}

std::string fi::IScriptLoader::to_hex(std::size_t val) const {
	return std::format("${:x}", val);
}

std::vector<fi::AsmToken> fi::IScriptLoader::parse_script(const std::vector<byte>& p_rom, std::size_t p_script_no) {
	m_instructions.clear();
	m_jump_targets.clear();

	parse_blob_from_entrypoint(p_rom, m_ptr_table[p_script_no], true);

	return get_asm_code();
}

void fi::IScriptLoader::parse_blob_from_entrypoint(const std::vector<byte>& p_rom,
	std::size_t offset, bool at_entrypoint) {
	if (m_instructions.find(offset) != end(m_instructions))
		return;

	size_t cursor = offset;

	if (at_entrypoint)
		m_instructions.insert(std::make_pair(offset,
			fi::Instruction({ Instruction_type::Directive, read_byte(p_rom, cursor), 1 })
		));

	while (cursor < p_rom.size()) {
		if (m_instructions.find(cursor) != end(m_instructions))
			return;

		size_t instr_offset = cursor;
		uint8_t opcode_byte = read_byte(p_rom, cursor);
		std::optional<std::size_t> shop_index;

		auto it = m_opcodes.find(opcode_byte);
		if (it == m_opcodes.end()) {
			throw std::runtime_error("Unknown opcode " + to_hex(opcode_byte) +
				" at offset " + to_hex(instr_offset));
		}

		const Opcode& op = it->second;
		std::vector<uint16_t> operands;

		for (const auto& arg : op.args) {
			if (arg.type == ArgType::Byte)
				operands.push_back(read_byte(p_rom, cursor));
			else if (arg.type == ArgType::Short)
				operands.push_back(read_short(p_rom, cursor));
		}

		std::optional<std::size_t> target_addr;

		// track jump targets, extract shops
		if (op.flow == Flow::Jump || op.flow == Flow::Read) {
			target_addr = static_cast<std::size_t>(read_short(p_rom, cursor))
				+ m_ptr_zero_addr;

			if (op.flow == Flow::Jump)
				m_jump_targets.insert(target_addr.value());
			else {
				const auto& shop_iter{ m_shop_addresses.find(target_addr.value()) };

				if (shop_iter == end(m_shop_addresses)) {
					// new shop, parse it and assign index
					fi::Shop newshop;
					std::size_t shop_offset{ target_addr.value() };
					while (p_rom.at(shop_offset) != 0xff) {
						newshop.add_entry(p_rom.at(shop_offset),
							p_rom.at(shop_offset + 1),
							p_rom.at(shop_offset + 2));
						shop_offset += 3;
					}

					shop_index = m_shops.size();
					m_shop_addresses[target_addr.value()] = shop_index.value();
					m_shops.push_back(newshop);

				}
				else {
					// already seen shop, use its index
					shop_index = shop_iter->second;
				}
			}
		}

		m_instructions.insert(
			std::make_pair(instr_offset,
				fi::Instruction{
					.type = fi::Instruction_type::OpCode,
					.opcode_byte = opcode_byte,
					.size = it->second.size(),
					.jump_target = target_addr,
					.byte_offset = instr_offset,
					.operands = std::move(operands),
					.shop_index = shop_index
				}));

		if (op.flow == Flow::Jump) {
			// parse all branches recursively, but store and restore cursors
			std::size_t temp_cursor{ cursor };
			cursor = target_addr.value();

			parse_blob_from_entrypoint(p_rom, cursor, false);

			cursor = temp_cursor;
		}

		if (op.ends_stream)
			break;

	}
}

void fi::IScriptLoader::normalize_shop_indexes() {
	if (m_shop_addresses.size() != m_shops.size())
		throw std::runtime_error("Shop normalization failed: inconsistent shop count");
	else if (m_shops.empty())
		return;

	// (shop ROM address, old shop index)
	std::vector<std::pair<std::size_t, std::size_t>> shops_by_addr;
	shops_by_addr.reserve(m_shop_addresses.size());

	for (const auto& [addr, old_index] : m_shop_addresses)
		shops_by_addr.emplace_back(addr, old_index);

	std::sort(begin(shops_by_addr), end(shops_by_addr));

	// old index -> new index
	std::vector<std::size_t> old_to_new(m_shops.size());

	std::vector<fi::Shop> reordered_shops;
	reordered_shops.reserve(m_shops.size());

	for (std::size_t new_index{ 0 }; new_index < shops_by_addr.size(); ++new_index) {
		const auto [addr, old_index] = shops_by_addr[new_index];
		old_to_new[old_index] = new_index;
		reordered_shops.push_back(m_shops[old_index]);
		m_shop_addresses[addr] = new_index;
	}

	m_shops = std::move(reordered_shops);

	// remap instruction operands for shop-reading opcodes
	for (auto& [offset, instr] : m_instructions) {
		if (instr.type == fi::Instruction_type::OpCode) {
			auto opcode_it = m_opcodes.find(instr.opcode_byte);
			if (opcode_it != m_opcodes.end() &&
				opcode_it->second.flow == Flow::Read &&
				instr.shop_index.has_value()) {
				instr.shop_index = old_to_new.at(*instr.shop_index);
			}
		}
	}
}

// return the script as vector of asm tokens to be parsed by the renderer
std::vector<fi::AsmToken> fi::IScriptLoader::get_asm_code(void) const {
	std::vector<fi::AsmToken> result;
	std::map<std::size_t, std::string> labels;
	int last_label{ 0 };

	const auto& get_next_label = [](std::size_t p_offset, int& p_lastlabel,
		std::map<std::size_t, std::string>& p_labels) -> std::string {
			auto labiter{ p_labels.find(p_offset) };
			if (labiter != end(p_labels))
				return labiter->second;

			std::string tmp_label{ std::format("@iscript_{:03}",
				p_lastlabel++) };
			p_labels[p_offset] = tmp_label;
			return tmp_label;
		};

	for (const auto& instrs : m_instructions) {
		std::size_t offset{ instrs.first };
		const auto& instr{ instrs.second };

		// add label
		if (m_jump_targets.find(offset) != end(m_jump_targets))
			result.push_back(fi::AsmToken(std::format("{}:", get_next_label(offset, last_label, labels)), 1, true));

		// add .textbox if script starts here
		if (instr.type == fi::Instruction_type::Directive) {
			result.push_back(fi::AsmToken(".textbox", 3, false));
			result.push_back(fi::AsmToken(get_define(fi::ArgDomain::TextBox, instr.opcode_byte), 0, true));
		}
		// any other opcode
		else {
			const auto& op{ m_opcodes.find(instr.opcode_byte)->second };
			result.push_back(fi::AsmToken(std::format("  {}", op.name), 4, false));

			if (instr.operands.size() != op.args.size())
				throw std::runtime_error(std::format("Operand count mismatch for opcode {}", op.name));

			for (std::size_t i{ 0 }; i < op.args.size(); ++i) {
				const auto& arg{ op.args[i] };
				const auto opval{ instr.operands[i] };

				// text commands - show string or index
				if (arg.domain == fi::ArgDomain::TextString) {
					const std::size_t str_ind{ static_cast<std::size_t>(opval) };

					if (str_ind == 0 || str_ind > m_strings.size()) {
						result.push_back(fi::AsmToken(get_define(arg.domain, static_cast<byte>(opval)), 5, false));
						result.push_back(fi::AsmToken("; undefined string index", 2, false));
					}
					else {
						result.push_back(fi::AsmToken(std::format("\"{}\"", m_strings[str_ind - 1].get_string()), 3, false));
					}
				}
				else if (arg.domain == fi::ArgDomain::TextPointer) {
					const auto iter{ m_string_pointers.find(static_cast<uint16_t>(opval)) };

					if (opval == 0)
						result.push_back(fi::AsmToken("0", 5, false));
					else if (iter == m_string_pointers.end()) {
						result.push_back(fi::AsmToken(std::format("{}", opval), 5, false));
						result.push_back(fi::AsmToken("; invalid text pointer", 2, false));
					}
					else {
						result.push_back(fi::AsmToken(
							std::format("\"{}\"", m_strings[iter->second].get_string()), 3, false));
					}
				}
				else if (arg.domain == fi::ArgDomain::BankedTextString) {
					const byte bank{ static_cast<byte>(opval & 0xff) };
					const byte index{ static_cast<byte>(opval >> 8) };

					const auto iter{ m_banked_strings.find(bank) };

					if (index == 0 || iter == m_banked_strings.end() ||
						index > iter->second.size()) {
						result.push_back(fi::AsmToken(std::format("{}", opval), 5, false));
						result.push_back(fi::AsmToken("; undefined banked string", 2, false));
					}
					else {
						result.push_back(fi::AsmToken(
							std::format("\"{}\"", iter->second[index - 1].get_string()), 3, false));
					}
				}
				else if (arg.type == fi::ArgType::Byte) {
					result.push_back(fi::AsmToken(get_define(arg.domain, static_cast<byte>(opval)), 5, false));
				}
				else if (arg.type == fi::ArgType::Short) {
					result.push_back(fi::AsmToken(std::format("{}", opval), 5, false));
				}
			}

			if (op.flow == fi::Flow::Jump) {
				result.push_back(fi::AsmToken(get_next_label(instr.jump_target.value(), last_label, labels), 1, false));
			}
			else if (op.flow == fi::Flow::Read) {
				const auto shop_index{ instr.shop_index.value() };

				if (shop_index >= m_shops.size())
					result.push_back(fi::AsmToken("; invalid shop index", 2, false));
				else {
					result.push_back(fi::AsmToken(std::format("{}", shop_index), 5, false));
					result.push_back(fi::AsmToken(std::format("; {}",
						serialize_shop_as_string(m_shops[shop_index])), 2, true));
				}
			}
		}

		result.back().newline = true;
	}

	return result;
}

std::string fi::IScriptLoader::get_define(fi::ArgDomain domain, byte arg) const {
	if (domain == fi::ArgDomain::Item)
		return get_define(m_defines_item, arg);
	else if (domain == fi::ArgDomain::Quest)
		return get_define(m_defines_quest, arg);
	else if (domain == fi::ArgDomain::Rank)
		return get_define(m_defines_rank, arg);
	else if (domain == fi::ArgDomain::TextBox)
		return get_define(m_defines_textbox, arg);
	else
		return std::format("{}", arg);
}

std::string fi::IScriptLoader::get_define(const std::map<byte, std::string>& p_map, byte arg) const {
	const auto iter{ p_map.find(arg) };
	if (iter != end(p_map))
		return iter->second;
	else
		return std::format("${:02x}", arg);
}

std::string fi::IScriptLoader::serialize_shop_as_string(const fi::Shop& p_shop) const {
	std::string l_shop_string;

	for (std::size_t j{ 0 }; j < p_shop.m_entries.size(); ++j) {
		l_shop_string += std::format("({} {})",
			get_define(fi::ArgDomain::Item, p_shop.m_entries[j].m_item),
			p_shop.m_entries[j].m_price);
		if (j != p_shop.m_entries.size() - 1)
			l_shop_string.push_back(' ');
	}

	return l_shop_string;
}

std::size_t fi::IScriptLoader::get_bytecode_end_offset(void) const {
	if (m_instructions.empty())
		throw std::runtime_error("No iScript instructions parsed");

	const auto& [offset, instr] { *m_instructions.rbegin() };
	return offset + instr.size;
}
