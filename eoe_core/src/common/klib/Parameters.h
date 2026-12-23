#ifndef KLIB_PARAMETERS_H
#define KLIB_PARAMETERS_H

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using word = uint16_t;
using byte = unsigned char;

namespace klib {

	class Parameters {
		std::map<std::string, std::string> params;

	public:
		Parameters(void) = default;
		Parameters(const std::map<std::string, std::string>& p_params);

		bool has_param(const std::string& p_id) const;
		const std::map<std::string, std::string>& get_params(void) const;

		word get_word(const std::string& p_id) const;
		byte get_byte(const std::string& p_id) const;
		bool get_bool(const std::string& p_id) const;
		const std::string& get_string(const std::string& p_id) const;

		// specialized helpers
		std::vector<std::string> split(const std::string& p_id, char p_delim = '+') const;
		std::vector<byte> split_bytes(const std::string& p_id, char p_delim = '+') const;
		std::vector<std::vector<std::string>> split_twice(const std::string& p_id,
			char p_delim_outer = '+', char p_delim_inner = ':') const;
		std::vector<std::pair<byte, std::optional<byte>>>
			split_byte_optional_byte(const std::string& p_id) const;
		std::vector<std::pair<word, byte>> split_word_byte(const std::string& p_id) const;
		std::vector<std::pair<word, byte>> split_word_byte(const std::string& p_id, const std::string& p_default) const;
		std::vector<std::vector<byte>> split_twice_bytes(const std::string& p_id, std::size_t inner_size = 0) const;

		// default value helpers
		word word_or(const std::string& p_id, word p_default) const;
		byte byte_or(const std::string& p_id, byte p_default) const;
		bool bool_or(const std::string& p_id, bool p_default) const;
		std::string string_or(const std::string& p_id, const std::string& p_default) const;
	};

	struct ParameterizedEntry {
		std::string name;
		std::map<std::string, std::string> params;

		bool operator==(const ParameterizedEntry&) const = default;
	};

	std::vector<ParameterizedEntry> parse_parameterized_entries(const std::string& p_str);
}

#endif
