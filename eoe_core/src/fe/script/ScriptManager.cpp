#include <cstdint>
#include <format>
#include <stdexcept>
#include "ScriptManager.h"
#include "fe/MessageCallback.h"
#include "fe/ROM_Manager.h"
#include "fe/fe_constants.h"
#include "fi/fi_constants.h"
#include "fm/fm_constants.h"
#include "fi/IScriptLoader.h"
#include "fi/AsmWriter.h"
#include "fi/AsmReader.h"
#include "fb/BScriptWriter.h"
#include "fb/BScriptReader.h"
#include "fm/MScriptLoader.h"
#include "fm/MMLWriter.h"
#include "fm/MMLReader.h"
#include "fm/song/MMLSongCollection.h"
#include "fm/song/Parser.h"
#include "fm/song/Tokenizer.h"
#include "fv/MiscWriter.h"
#include "fh/HackManager.h"
#include "common/klib/Kfile.h"
#include "common/klib/Kstring.h"

using word = uint16_t;

// analyzers
std::unordered_map<byte, fe::script::ScriptSemanticInfo> fe::script::extract_script_semantics(
	const fe::Config& p_config, const std::vector<byte>& p_rom,
	const std::map<byte, fi::Opcode>& p_opcodes) {
	std::unordered_map<byte, ScriptSemanticInfo> result;

	fi::IScriptLoader loader(p_config, p_rom, p_opcodes);

	for (std::size_t i{ 0 }; i < loader.get_script_count(); ++i) {
		const auto& instrs{ loader.parse_script_raw(p_rom, i) };

		for (const auto& kv : instrs) {
			const byte opcode{ kv.second.opcode_byte };

			if (opcode == fi::c::OPCODE_GET_ITEM) {
				if (kv.second.operands.empty())
					continue;

				const auto op_value{ kv.second.operands[0] };

				result[static_cast<byte>(i)].gifts.push_back(
					static_cast<byte>(op_value)
				);
			}
			else if (opcode == fi::c::OPCODE_SHOP_BUY ||
				opcode == fi::c::OPCODE_SHOP_SELL) {
				if (!kv.second.shop_index)
					continue;

				const auto& shops{ loader.get_shops() };
				const auto shop_index{ *kv.second.shop_index };

				if (shop_index < shops.size())
					for (const auto& entry : shops[shop_index].m_entries)
						result[static_cast<byte>(i)].shop_items.insert(entry.m_item);
			}
		}
	}

	return result;
}

std::unordered_map<byte, fe::script::ScriptSemanticInfo> fe::script::extract_script_semantics(
	const fe::Config& p_config, const std::vector<byte>& p_rom) {
	return extract_script_semantics(p_config, p_rom, get_iscript_opcode_info(p_config).opcodes);
}

std::map<byte, byte> fe::script::extract_set_spawn_scripts(
	const fe::Config& p_config, const std::vector<byte>& p_rom,
	const std::map<byte, fi::Opcode>& p_opcodes) {
	std::map<byte, byte> result;
	fi::IScriptLoader loader(p_config, p_rom, p_opcodes);

	for (std::size_t i{ 0 }; i < loader.get_script_count(); ++i) {
		const auto& instrs{ loader.parse_script_raw(p_rom, i) };

		for (const auto& kv : instrs) {
			const auto& instr{ kv.second };

			if (instr.opcode_byte != fi::c::OPCODE_SET_SPAWN || instr.operands.empty())
				continue;

			result[static_cast<byte>(instr.operands[0])] = static_cast<byte>(i);
		}
	}

	return result;
}

std::map<byte, byte> fe::script::extract_set_spawn_scripts(
	const fe::Config& p_config, const std::vector<byte>& p_rom) {
	return extract_set_spawn_scripts(p_config, p_rom, get_iscript_opcode_info(p_config).opcodes);
}

// helpers
void fe::script::try_patch(const std::string& p_data_type, std::size_t p_data_size,
	std::size_t p_data_max_size, const MessageCallback& p_message) {
	send_message(p_message, { std::format(
		"Trying to patch {}: Using {} of {} available bytes ({:.2f}%)",
		p_data_type, p_data_size, p_data_max_size,
		100.0f * static_cast<float>(p_data_size) / static_cast<float>(p_data_max_size)) });

	if (p_data_size > p_data_max_size)
		throw std::runtime_error(std::format("Size limits exceeded for {}", p_data_type));
}

std::vector<int> fe::script::get_global_transpose(const fe::Config& p_config, const std::vector<byte>& p_rom) {
	std::vector<int> result;

	const auto transp{ p_config.constant(fm::c::ID_CHAN_PITCH_OFFSET) };

	for (std::size_t i{ 0 }; i < 4; ++i)
		result.push_back(static_cast<int>(static_cast<int8_t>(p_rom.at(i + transp))));

	return result;
}

fi::ScriptOpcodeInfo fe::script::get_iscript_opcode_info(const Config& p_config) {
	auto opcode_defs{ p_config.bmap_dense(fi::c::ID_ISCRIPT_OPCODES) };
	const auto custom_entries{ klib::parse_parameterized_entries(p_config.string_or_empty(fi::c::ID_CUSTOM_ISCRIPT_OPCODES)) };

	for (const auto& entry : custom_entries) {
		if (opcode_defs.size() >= 256)
			throw std::runtime_error("Too many iScript opcodes");
		opcode_defs.emplace(static_cast<byte>(opcode_defs.size()), "Impl=" + entry.name);
	}

	auto result{ fi::load_iscript_opcodes_from_config(opcode_defs,
		p_config.str_map(fi::c::ID_ISCRIPT_OPCODE_IMPLS)) };

	// attach installation parameters to the string-defined custom opcodes
	const auto first_custom{ result.required_impls.size() - custom_entries.size() };

	for (std::size_t i{ 0 }; i < custom_entries.size(); ++i)
		result.required_impls.at(first_custom + i).params = custom_entries.at(i).params;

	return result;
}

void fe::script::validate_iscript_layer(const fe::Config& p_config, const std::vector<byte>& p_rom,
	const std::map<byte, fi::Opcode>& p_opcodes) {
	fi::IScriptLoader loader(p_config, p_rom, p_opcodes);

	for (std::size_t i{ 0 }; i < loader.get_script_count(); ++i) {
		try {
			loader.parse_script_raw(p_rom, i);
		}
		catch (const std::exception& ex) {
			throw std::runtime_error(std::format(
				"iScript #{} failed validation: {}", i, ex.what()));
		}
	}
}

// iScripts
namespace {
	void patch_banked_strings(const fe::Config& p_config, std::vector<byte>& p_rom,
		const std::map<byte, std::vector<byte>>& p_strings, const fe::MessageCallback& p_message) {
		if (p_strings.empty())
			return;

		constexpr std::size_t PRG_BANK_SIZE{ 0x4000 };
		constexpr std::size_t INES_HEADER_SIZE{ 0x10 };

		const std::size_t string_start{ p_config.constant(fi::c::ID_STRING_DATA_START) };
		const std::size_t string_end{ p_config.constant(fi::c::ID_STRING_DATA_END) };
		const std::size_t capacity{ string_end - string_start };

		// Validate the original string range, including its exclusive endpoint.
		fe::ROM_Manager::file_range_to_cpu_range({ string_start, string_end });

		const std::size_t source_bank{ (string_start - INES_HEADER_SIZE) / PRG_BANK_SIZE };
		const std::size_t bank_offset{ (string_start - INES_HEADER_SIZE) % PRG_BANK_SIZE };

		for (const auto& [bank, data] : p_strings) {
			if (bank == source_bank)
				throw std::runtime_error("Banked strings cannot use the original string bank");

			fe::script::try_patch(std::format("bank {} strings", bank), data.size(), capacity, p_message);

			const std::size_t target_start{
				INES_HEADER_SIZE + static_cast<std::size_t>(bank) * PRG_BANK_SIZE + bank_offset
			};

			if (target_start > p_rom.size() || capacity > p_rom.size() - target_start)
				throw std::runtime_error(std::format("String bank {} exceeds ROM size", bank));

			std::copy(data.begin(), data.end(), p_rom.begin() + target_start);
			std::fill(p_rom.begin() + target_start + data.size(),
				p_rom.begin() + target_start + capacity, 0x00);
		}
	}
}

std::vector<byte> fe::script::asm_iscripts(const fe::Config& p_config, const std::vector<byte>& p_rom,
	const std::vector<std::string>& p_asm, const fi::ScriptOpcodeInfo& p_opcode_info,
	bool p_strict, fh::HackManager& p_hack_mgr, const MessageCallback& p_message) {
	auto rom{ p_rom };
	std::optional<word> l_tm_lookup_patch_addr;

	if (p_strict)
		send_message(p_message, { "Using strict mode - Only original ROM data region will be used" });

	fi::AsmReader reader(p_opcode_info.opcodes);

	std::size_t l_iscript_rg2_start{ p_config.constant(fi::c::ID_ISCRIPT_RG2_START) };

	if (!p_opcode_info.required_impls.empty()) {
		if (p_strict)
			throw std::runtime_error("Strict mode cannot be used with extended script library routines");

		std::vector<fh::ScriptLibraryEntry> required_libs;
		for (const auto& impl : p_opcode_info.required_impls) {
			try {
				required_libs.push_back({
					klib::str::parse_enum_ci<fh::HackLib>(impl.name),
					klib::Parameters{ impl.params } });
			}
			catch (const std::exception&) {
				throw std::runtime_error(std::format(
					"Unknown script implementation '{}'", impl.name));
			}
		}

		const auto old_rg2_start{ l_iscript_rg2_start };

		l_iscript_rg2_start = p_hack_mgr.apply_script_library(p_config, rom, l_iscript_rg2_start,
			required_libs, p_opcode_info.base_opcode_count);

		send_message(p_message, { std::format("Installed new script library routines ({} bytes)",
			l_iscript_rg2_start - old_rg2_start), fe::MsgType::Success });

		l_tm_lookup_patch_addr = p_hack_mgr.get_shared_address_or_null("tm_lookup_patch_addr");
	}

	reader.read_asm(p_config, p_asm, l_iscript_rg2_start);

	auto bytes{ reader.get_script_bytes(p_config) };
	auto strbytes{ reader.get_string_bytes(p_config) };

	send_message(p_message, { std::format("Using {} unique strings out of a maximum of 255", reader.get_string_count()) });

	std::size_t l_iscript_string_start{ p_config.constant(fi::c::ID_STRING_DATA_START) };
	std::size_t l_iscript_string_end{ p_config.constant(fi::c::ID_STRING_DATA_END) };

	std::size_t l_size_strings{ l_iscript_string_end - l_iscript_string_start };
	std::size_t l_iscript_rg2_size{ p_config.constant(fi::c::ID_ISCRIPT_RG2_END) - l_iscript_rg2_start };

	auto l_iscript_ptr{ p_config.pointer(fi::c::ID_ISCRIPT_PTR_LO) };

	std::size_t l_iscript_rg1_size{ p_config.constant(fi::c::ID_ISCRIPT_RG1_END) - l_iscript_ptr.first };

	try_patch("strings", strbytes.size(), l_size_strings, p_message);
	try_patch(std::format("pointer table ({} entries) and script data (region 1)",
		reader.get_entrypoint_count()), bytes.first.size(), l_iscript_rg1_size, p_message);
	try_patch("script data (region 2)", bytes.second.size(), l_iscript_rg2_size, p_message);

	if (p_strict && !bytes.second.empty())
		throw std::runtime_error("Strict mode was enabled but the original ROM region could not fit all data");

	// patch region 1 (ptr table + bytecode)
	for (std::size_t i{ 0 }; i < bytes.first.size(); ++i)
		rom.at(i + l_iscript_ptr.first) = bytes.first[i];
	// patch region 2 (bytecode)
	for (std::size_t i{ 0 }; i < bytes.second.size(); ++i) {
		rom.at(i + (!p_strict ? l_iscript_rg2_start : l_iscript_ptr.first + bytes.first.size())) = bytes.second[i];
	}
	// patch string data
	for (std::size_t i{ 0 }; i < strbytes.size(); ++i)
		rom.at(i + l_iscript_string_start) = strbytes[i];
	// zero out the remainder of string space to make sure no garbage string data is extracted from here later
	for (std::size_t i{ strbytes.size() }; i < l_size_strings; ++i)
		rom.at(i + l_iscript_string_start) = 0x00;
	// patch banked strings, if any
	patch_banked_strings(p_config, rom, reader.get_banked_string_bytes(p_config), p_message);

	std::size_t l_hi_byte_addr_bank_rel{ l_iscript_ptr.first + reader.get_entrypoint_count() -
	l_iscript_ptr.second };
	std::size_t l_rom_offset_hi_byte_ref{ p_config.constant(fi::c::ID_ISCRIPT_HI_REF_OFFSET) };

	// update the reference to iScript ptr table hi bytes start
	rom.at(l_rom_offset_hi_byte_ref) = static_cast<byte>(l_hi_byte_addr_bank_rel % 256);
	rom.at(l_rom_offset_hi_byte_ref + 1) = static_cast<byte>(l_hi_byte_addr_bank_rel / 256);

	const auto& tmchanges{ reader.get_tilemap_changes() };

	// add tilemap change subsystem if a [tilemap_changes] section was present in the asm
	if (!tmchanges.empty()) {
		std::size_t tmsub_size{ p_hack_mgr.apply_tilemap_change_subsystem(p_config, rom, tmchanges, l_tm_lookup_patch_addr) };
		send_message(p_message, { std::format("Installed tilemap change subsystem ({} bytes)", tmsub_size), fe::MsgType::Success });
	}
	else if (l_tm_lookup_patch_addr) {
		throw std::runtime_error("An opcode requires the dynamic tilemap change subsystem to be installed");
	}

	// duplicate bank 15 if needed
	if (fe::ROM_Manager::duplicate_static_bank_if_needed(p_config, rom))
		send_message(p_message, { "Bank 15 was duplicated to bank 31 post-patch" });

	send_message(p_message, { "Verifying generated ROM contents" });

	// parse it to see if disassembly succeeds without throwing
	validate_iscript_layer(p_config, rom, p_opcode_info.opcodes);

	return rom;
}

std::vector<byte> fe::script::asm_iscripts(const fe::Config& p_config, const std::vector<byte>& p_rom,
	const std::vector<std::string>& p_asm, const fi::ScriptOpcodeInfo& p_opcode_info,
	bool p_strict, const MessageCallback& p_message) {
	fh::HackManager hack_mgr{ fh::HackManager::create(p_config, p_rom) };
	return asm_iscripts(p_config, p_rom, p_asm, p_opcode_info, p_strict, hack_mgr, p_message);
}

void fe::script::asm_iscripts_to_file(const fe::Config& p_config, const std::vector<byte>& p_rom,
	const std::string& p_asm_filename, const std::string& p_out_filename,
	const fi::ScriptOpcodeInfo& p_opcode_info, bool p_strict,
	const MessageCallback& p_message) {

	send_message(p_message, { std::format("Attempting to parse assembly file {}", p_asm_filename) });
	const auto asm_code{ klib::file::read_file_as_strings(p_asm_filename) };
	const auto patched_rom{ asm_iscripts(p_config, p_rom, asm_code,	p_opcode_info,p_strict,	p_message) };

	send_message(p_message, { std::format("Attempting to patch file {}", p_out_filename) });
	klib::file::write_bytes_to_file(patched_rom, p_out_filename);
	send_message(p_message, { "File patched", fe::MsgType::Success });
}

std::string fe::script::disasm_iscripts(const fe::Config& p_config, const std::vector<byte>& p_rom,
	const std::map<byte, fi::Opcode>& p_opcodes, bool p_shop_comments, std::size_t& p_entrypoint_count) {

	fi::IScriptLoader loader(p_config, p_rom, p_opcodes);
	loader.parse_rom(p_rom);

	p_entrypoint_count = loader.get_script_count();

	fi::AsmWriter asmw;
	return asmw.generate_asm(
		p_config,
		loader.get_opcodes(),
		loader.get_instructions(),
		loader.get_ptr_table(),
		loader.get_jump_targets(),
		loader.get_strings(),
		loader.get_banked_strings(),
		loader.get_shops(),
		p_shop_comments);
}

void fe::script::disasm_iscripts_to_file(const fe::Config& p_config, const std::vector<byte>& p_rom,
	const std::map<byte, fi::Opcode>& p_opcodes, const std::string& p_filename,
	bool p_shop_comments, bool p_overwrite,
	const MessageCallback& p_message) {
	std::size_t script_count{ 0 };

	if (!p_overwrite && klib::file::file_exists(p_filename))
		throw std::runtime_error(std::format("Assembly file {} exists, and overwrite-flag is not set", p_filename));

	send_message(p_message, { "Attempting to parse ROM scripting layer" });
	const auto asm_code{ disasm_iscripts(p_config, p_rom, p_opcodes, p_shop_comments, script_count) };
	send_message(p_message, { std::format("Detected {} script entrypoints", script_count) });
	send_message(p_message, { std::format("Generating output file {}", p_filename) });
	klib::file::write_string_to_file(asm_code, p_filename);
	send_message(p_message, { "Extraction complete!", fe::MsgType::Success });
}

// bScripts
std::vector<byte> fe::script::asm_bscripts(const fe::Config& p_config, const std::vector<byte>& p_rom,
	const std::vector<std::string>& p_asm, bool p_strict, const MessageCallback& p_message) {
	auto rom{ p_rom };

	if (p_strict)
		send_message(p_message, { "Using strict mode - Only original ROM data region will be used" });

	fb::BScriptReader reader(p_config);
	reader.read_asm(p_asm, p_config);

	const auto bytes{ reader.to_bytes() };

	send_message(p_message, { std::format("Total script byte size (including ptr table): {}",
		bytes.first.size() + bytes.second.size()) });

	auto bscriptptr{ p_config.pointer(fb::c::ID_BSCRIPT_PTR) };

	std::size_t l_bscript_rg1_end{ p_config.constant(fb::c::ID_BSCRIPT_RG1_END) };
	std::size_t l_bscript_rg1_size{ l_bscript_rg1_end - bscriptptr.first };

	std::size_t l_rg2_start{ p_config.constant(fb::c::ID_BSCRIPT_RG2_START) };
	std::size_t l_rg2_end{ p_config.constant(fb::c::ID_BSCRIPT_RG2_END) };
	std::size_t l_bscript_rg2_size{ l_rg2_end - l_rg2_start };

	try_patch("bscript pointer table and data (region 1)", bytes.first.size(), l_bscript_rg1_size, p_message);
	try_patch("bscript data (region 2)", bytes.second.size(), l_bscript_rg2_size, p_message);

	if (p_strict && !bytes.second.empty())
		throw std::runtime_error("Strict mode was enabled but the original ROM region could not fit all data");

	// clearing out the first section (TODO: this can probably be removed)
	fe::ROM_Manager::clear_rom_section(rom, bscriptptr.first, l_bscript_rg1_end);

	for (std::size_t i{ 0 }; i < bytes.first.size(); ++i)
		rom.at(bscriptptr.first + i) = bytes.first[i];
	for (std::size_t i{ 0 }; i < bytes.second.size(); ++i)
		rom.at(l_rg2_start + i) = bytes.second[i];

	send_message(p_message, { "Verifying generated ROM contents" });
	// parse generated ROM to verify the behavior script layer is valid
	try {
		fb::BScriptLoader staticanalysisread(p_config, rom);
	}
	catch (const std::runtime_error& ex) {
		throw std::runtime_error(std::format("Invalid ROM generated. Ensure all code paths end\n{}",
			ex.what()));
	}

	return rom;
}

void fe::script::asm_bscripts_to_file(const fe::Config& p_config, const std::vector<byte>& p_rom,
	const std::string& p_basm_filename, const std::string& p_out_filename, bool p_strict,
	const MessageCallback& p_message) {

	send_message(p_message,
		{ std::format("Attempting to parse assembly file {}", p_basm_filename) });

	const auto asm_code{ klib::file::read_file_as_strings(p_basm_filename) };
	const auto patched_rom{ asm_bscripts(p_config,p_rom,asm_code,p_strict,p_message) };

	send_message(p_message, { std::format("Attempting to patch file {}", p_out_filename) });
	klib::file::write_bytes_to_file(patched_rom, p_out_filename);
	send_message(p_message, { "File patched", fe::MsgType::Success });
}

std::string fe::script::disasm_bscripts(const fe::Config& p_config, const std::vector<byte>& p_rom) {
	fb::BScriptLoader loader(p_config, p_rom);
	loader.parse_rom();

	fb::BScriptWriter asmw(p_config);
	return asmw.generate_asm(loader);
}

void fe::script::disasm_bscripts_to_file(const fe::Config& p_config, const std::vector<byte>& p_rom,
	const std::string& p_filename, bool p_overwrite, const MessageCallback& p_message) {

	if (!p_overwrite && klib::file::file_exists(p_filename))
		throw std::runtime_error(std::format("Assembly file {} exists, and overwrite-flag is not set", p_filename));

	send_message(p_message, { "Attempting to parse ROM behavior script layer" });
	const auto asm_code{ disasm_bscripts(p_config, p_rom) };
	send_message(p_message, { std::format("Generating output file {}", p_filename) });
	klib::file::write_string_to_file(asm_code, p_filename);
	send_message(p_message, { "Extraction complete!", fe::MsgType::Success });
}

// mScripts
std::vector<byte> fe::script::asm_mscripts(const fe::Config& p_config, const std::vector<byte>& p_rom,
	const std::vector<std::string>& p_asm, const MessageCallback& p_message) {
	auto rom{ p_rom };

	fm::MMLReader reader(p_config);
	reader.read_mscript_asm(p_asm, p_config);

	const auto bytes{ reader.get_bytes() };
	const auto& musicptr{ p_config.pointer(fm::c::ID_MUSIC_PTR) };

	try_patch("Music", bytes.size(), p_config.constant(fm::c::ID_MUSIC_DATA_END) - musicptr.first, p_message);
	for (std::size_t i{ 0 }; i < bytes.size(); ++i)
		rom.at(musicptr.first + i) = bytes[i];

	return rom;
}

void fe::script::asm_mscripts_to_file(const fe::Config& p_config, const std::vector<byte>& p_rom,
	const std::string& p_asm_filename, const std::string& p_out_filename,
	const MessageCallback& p_message) {

	send_message(p_message, { std::format("Attempting to parse assembly file {}", p_asm_filename) });
	const auto asm_code{ klib::file::read_file_as_strings(p_asm_filename) };
	const auto patched_rom{ asm_mscripts(p_config, p_rom, asm_code, p_message) };

	send_message(p_message, { std::format("Attempting to patch file {}", p_out_filename) });
	klib::file::write_bytes_to_file(patched_rom, p_out_filename);
	send_message(p_message, { "File patched", fe::MsgType::Success });
}

std::string fe::script::disasm_mscripts(const fe::Config& p_config, const std::vector<byte>& p_rom,
	bool p_emit_notes, const MessageCallback& p_message) {
	fm::MScriptLoader loader(p_config, p_rom);
	loader.parse_rom();

	send_message(p_message, { std::format("Detected {} music tracks", loader.get_song_count()) });

	fm::MMLWriter writer(p_config);
	return writer.generate_mml(
		loader.m_instrs,
		loader.m_opcodes,
		loader.m_ptr_table,
		loader.m_jump_targets,
		loader.m_chan_pitch_offsets,
		p_emit_notes);
}

void fe::script::disasm_mscripts_to_file(const fe::Config& p_config, const std::vector<byte>& p_rom,
	const std::string& p_filename, bool p_emit_notes, bool p_overwrite,
	const MessageCallback& p_message) {

	if (!p_overwrite && klib::file::file_exists(p_filename))
		throw std::runtime_error(std::format(
			"Music asm file {} exists, and overwrite-flag is not set",
			p_filename));

	send_message(p_message, { std::format("Note value emission {}", p_emit_notes ? "enabled" : "disabled") });

	send_message(p_message, { "Attempting to parse ROM music layer" });
	const auto mscript_asm{ disasm_mscripts(p_config, p_rom, p_emit_notes, p_message) };
	send_message(p_message, { std::format("Generating output file {}", p_filename) });
	klib::file::write_string_to_file(mscript_asm, p_filename);
	send_message(p_message, { "Extraction complete!", fe::MsgType::Success });
}

// misc interface
std::vector<byte> fe::script::build_misc(const fe::Config& p_config, const std::vector<byte>& p_rom,
	const std::vector<std::string>& p_txt, const MessageCallback& p_message) {
	auto rom{ p_rom };

	fv::MiscWriter reader(rom, p_config);
	reader.load_txt(p_txt);

	const int item_count{ reader.patch_rom(rom, p_config) };

	if (fe::ROM_Manager::duplicate_static_bank_if_needed(p_config, rom))
		send_message(p_message, { "Bank 15 was duplicated to bank 31 post-patch" });

	send_message(p_message, { std::format("Patched {} miscellaneous data items", item_count) });

	return rom;
}

void fe::script::build_misc_to_file(const fe::Config& p_config, const std::vector<byte>& p_rom,
	const std::string& p_txt_filename, const std::string& p_out_filename,
	const MessageCallback& p_message) {
	send_message(p_message, { std::format("Attempting to parse {}", p_txt_filename) });

	const auto txt{ klib::file::read_file_as_strings(p_txt_filename) };
	const auto patched_rom{ build_misc(p_config, p_rom, txt, p_message) };

	send_message(p_message, { std::format("Attempting to patch {}", p_out_filename) });
	klib::file::write_bytes_to_file(patched_rom, p_out_filename);
	send_message(p_message, { std::format("Misc data written to file {}!", p_out_filename), fe::MsgType::Success });
}

std::string fe::script::extract_misc(const fe::Config& p_config, const std::vector<byte>& p_rom,
	bool p_include_all_sprites) {
	fv::MiscWriter writer(p_rom, p_config, p_include_all_sprites);
	writer.load_rom(p_rom, p_config);
	return writer.generate_txt();
}

void fe::script::extract_misc_to_file(const fe::Config& p_config, const std::vector<byte>& p_rom,
	const std::string& p_filename, bool p_include_all_sprites, bool p_overwrite,
	const MessageCallback& p_message) {

	if (!p_overwrite && klib::file::file_exists(p_filename))
		throw std::runtime_error(std::format("Txt file {} exists, and overwrite-flag is not set", p_filename));

	if (p_include_all_sprites)
		send_message(p_message, { "Will output misc data for all sprites (not only enemies and bosses)" });

	send_message(p_message, { "Extracting miscellaneous ROM data" });

	const auto txt{ extract_misc(p_config, p_rom, p_include_all_sprites) };

	send_message(p_message, { std::format("Generating output file {}", p_filename) });
	klib::file::write_string_to_file(txt, p_filename);
	send_message(p_message, { std::format("Extraction to {} complete!", p_filename), fe::MsgType::Success });
}

// MML interface
std::string fe::script::decompile_mml(const fe::Config& p_config, const std::vector<byte>& p_rom) {

	fm::MScriptLoader loader(p_config, p_rom);
	fm::MMLSongCollection collection(get_global_transpose(p_config, p_rom));
	collection.extract_bytecode_collection(loader);

	return collection.to_string();
}

void fe::script::decompile_mml_to_file(const fe::Config& p_config, const std::vector<byte>& p_rom,
	const std::string& p_filename, bool p_overwrite, const MessageCallback& p_message) {

	if (!p_overwrite && klib::file::file_exists(p_filename))
		throw std::runtime_error(std::format("MML file {} exists, and overwrite-flag is not set", p_filename));

	send_message(p_message, { "Decompiling music to MML" });

	const auto mml{ decompile_mml(p_config, p_rom) };
	klib::file::write_string_to_file(mml, p_filename);
	send_message(p_message,
		{ std::format("MML extracted to {}!", p_filename), fe::MsgType::Success });
}

fm::MMLSongCollection fe::script::parse_mml(const std::vector<std::string>& p_mml) {
	std::string mml_string;

	for (const auto& line : p_mml)
		mml_string += std::format("{}\n", klib::str::strip_comment(line));

	fm::Tokenizer tokenizer(mml_string);
	const auto tokens{ tokenizer.tokenize() };

	fm::Parser parser(tokens);

	auto collection{ parser.parse() };
	collection.sort();

	return collection;
}

std::vector<byte> fe::script::compile_mml(const fe::Config& p_config, const std::vector<byte>& p_rom,
	const std::vector<std::string>& p_mml, const MessageCallback& p_message) {
	auto rom{ p_rom };

	auto collection{ parse_mml(p_mml) };

	const auto bytes{ collection.to_bytecode(p_config) };

	const auto& musicptr{ p_config.pointer(fm::c::ID_MUSIC_PTR) };

	try_patch("Music", bytes.size(), p_config.constant(fm::c::ID_MUSIC_DATA_END) - musicptr.first, p_message);

	for (std::size_t i{ 0 }; i < bytes.size(); ++i)
		rom.at(musicptr.first + i) = bytes[i];

	return rom;
}

void fe::script::compile_mml_to_file(const fe::Config& p_config, const std::vector<byte>& p_rom,
	const std::string& p_mml_filename, const std::string& p_out_filename, const MessageCallback& p_message) {
	send_message(p_message, { std::format("Attempting to parse MML file {}", p_mml_filename) });

	const auto mml{ klib::file::read_file_as_strings(p_mml_filename) };
	const auto patched_rom{ compile_mml(p_config, p_rom, mml, p_message) };

	send_message(p_message, { std::format("Attempting to patch file {}", p_out_filename) });
	klib::file::write_bytes_to_file(patched_rom, p_out_filename);
	send_message(p_message, { "File patched", fe::MsgType::Success });
}

// midi
std::vector<smf::MidiFile> fe::script::mml_to_midi(const std::vector<std::string>& p_mml) {
	auto collection{ parse_mml(p_mml) };
	return collection.to_midi();
}

std::vector<smf::MidiFile> fe::script::rom_to_midi(const fe::Config& p_config, const std::vector<byte>& p_rom) {
	fm::MScriptLoader loader(p_config, p_rom);

	fm::MMLSongCollection collection(
		get_global_transpose(p_config, p_rom));
	collection.extract_bytecode_collection(loader);

	return collection.to_midi();
}

void fe::script::write_midi_files(std::vector<smf::MidiFile>& p_midis, const std::string& p_out_file_prefix,
	const MessageCallback& p_message) {

	send_message(p_message, { "Attempting to write MIDI files..." });

	for (std::size_t i{ 0 }; i < p_midis.size(); ++i) {
		const std::string filename{ std::format("{}-{:02}.mid", p_out_file_prefix, i + 1) };
		p_midis[i].write(filename);
		send_message(p_message,
			{ std::format("Wrote {}!", filename), fe::MsgType::Success });
	}
}

void fe::script::mml_to_midi_files(const std::string& p_mml_filename, const std::string& p_out_file_prefix,
	const MessageCallback& p_message) {
	send_message(p_message, { std::format("Attempting to parse MML file {}", p_mml_filename) });

	const auto mml{ klib::file::read_file_as_strings(p_mml_filename) };
	auto midis{ mml_to_midi(mml) };
	write_midi_files(midis, p_out_file_prefix, p_message);
}

void fe::script::rom_to_midi_files(const fe::Config& p_config, const std::vector<byte>& p_rom,
	const std::string& p_out_file_prefix, const MessageCallback& p_message) {
	auto midis{ rom_to_midi(p_config, p_rom) };
	write_midi_files(midis, p_out_file_prefix, p_message);
}

// lilypond
std::vector<std::string> fe::script::mml_to_lilypond(const std::vector<std::string>& p_mml, bool p_percussion) {
	auto collection{ parse_mml(p_mml) };
	return collection.to_lilypond(p_percussion);
}

std::vector<std::string> fe::script::rom_to_lilypond(const fe::Config& p_config, const std::vector<byte>& p_rom,
	bool p_percussion) {
	fm::MScriptLoader loader(p_config, p_rom);
	fm::MMLSongCollection collection(get_global_transpose(p_config, p_rom));
	collection.extract_bytecode_collection(loader);
	return collection.to_lilypond(p_percussion);
}

void fe::script::write_lilypond_files(const std::vector<std::string>& p_lilypond,
	const std::string& p_out_file_prefix, const MessageCallback& p_message) {

	send_message(p_message, { "Attempting to write LilyPond files..." });

	for (std::size_t i{ 0 }; i < p_lilypond.size(); ++i) {
		const std::string filename{ std::format("{}-{:02}.ly", p_out_file_prefix, i + 1) };
		klib::file::write_string_to_file(p_lilypond[i], filename);
		send_message(p_message, { std::format("Wrote {}!", filename), fe::MsgType::Success });
	}
}

void fe::script::mml_to_lilypond_files(const std::string& p_mml_filename, const std::string& p_out_file_prefix,
	bool p_percussion, const MessageCallback& p_message) {
	send_message(p_message, { std::format("LilyPond percussion staff {}", p_percussion ? "enabled" : "disabled") });
	send_message(p_message, { std::format("Attempting to parse MML file {}", p_mml_filename) });

	const auto mml{ klib::file::read_file_as_strings(p_mml_filename) };
	const auto lilypond{ mml_to_lilypond(mml, p_percussion) };
	write_lilypond_files(lilypond, p_out_file_prefix, p_message);
}

void fe::script::rom_to_lilypond_files(const fe::Config& p_config, const std::vector<byte>& p_rom,
	const std::string& p_out_file_prefix, bool p_percussion, const MessageCallback& p_message) {
	send_message(p_message, { std::format("LilyPond percussion staff {}", p_percussion ? "enabled" : "disabled") });
	const auto lilypond{ rom_to_lilypond(p_config, p_rom, p_percussion) };
	write_lilypond_files(lilypond, p_out_file_prefix, p_message);
}
