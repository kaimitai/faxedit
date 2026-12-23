#include "Parameters.h"
#include "Kstring.h"
#include <algorithm>
#include <cctype>
#include <format>
#include <stdexcept>

namespace {

	std::vector<std::string> split_value(const std::string& p_value, char p_delim) {
		std::vector<std::string> result;

		for (const auto& elem : klib::str::split_string(p_value, p_delim))
			result.push_back(klib::str::trim(elem));

		return result;
	}

	std::vector<std::vector<std::string>> split_twice_value(
		const std::string& p_value, char p_delim_outer, char p_delim_inner) {

		std::vector<std::vector<std::string>> result;

		for (const auto& elem : split_value(p_value, p_delim_outer))
			result.push_back(split_value(elem, p_delim_inner));

		return result;
	}

	std::vector<std::pair<byte, std::optional<byte>>> parse_byte_optional_byte(
		const std::string& p_value, const std::string& p_id) {

		std::vector<std::pair<byte, std::optional<byte>>> result;

		for (const auto& vec : split_twice_value(p_value, '+', ':')) {
			if (vec.empty() || vec.size() > 2)
				throw std::runtime_error("invalid parameter format for " + p_id);

			const int first{ klib::str::parse_numeric(vec[0]) };
			if (first < 0 || first > 0xff)
				throw std::runtime_error(std::format(
					"Parameter '{}' element '{}' is not a valid byte", p_id, vec[0]));

			std::optional<byte> second;
			if (vec.size() == 2) {
				const int value{ klib::str::parse_numeric(vec[1]) };
				if (value < 0 || value > 0xff)
					throw std::runtime_error(std::format(
						"Parameter '{}' element '{}' is not a valid byte", p_id, vec[1]));

				second = static_cast<byte>(value);
			}

			result.emplace_back(static_cast<byte>(first), second);
		}

		return result;
	}

	std::vector<std::pair<word, byte>> parse_word_byte(
		const std::string& p_value, const std::string& p_id) {

		std::vector<std::pair<word, byte>> result;

		for (const auto& vec : split_twice_value(p_value, '+', ':')) {
			if (vec.size() != 2)
				throw std::runtime_error("invalid parameter format for " + p_id);

			const int first{ klib::str::parse_numeric(vec[0]) };
			if (first < 0 || first > 0xffff)
				throw std::runtime_error(std::format(
					"Parameter '{}' element '{}' is not a valid word", p_id, vec[0]));

			result.emplace_back(
				static_cast<word>(first),
				klib::str::parse_byte(vec[1]));
		}

		return result;
	}

	std::vector<std::vector<byte>> parse_twice_bytes(
		const std::string& p_value, const std::string& p_id, std::size_t p_inner_size) {

		std::vector<std::vector<byte>> result;

		for (const auto& vec : split_twice_value(p_value, '+', ':')) {
			std::vector<byte> inner_bytes;

			for (const auto& str : vec)
				inner_bytes.push_back(klib::str::parse_byte(str));

			if (p_inner_size != 0 && inner_bytes.size() != p_inner_size)
				throw std::runtime_error(std::format(
					"Parameter '{}' expected list with {} elements, but got {}",
					p_id, p_inner_size, inner_bytes.size()));

			result.push_back(std::move(inner_bytes));
		}

		return result;
	}

	std::vector<std::string> split_quoted_whitespace(const std::string& str) {
		std::vector<std::string> result;
		std::string token;
		bool quoted{ false };

		for (char c : str) {
			if (c == '"') {
				quoted = !quoted;
				continue;
			}

			if (!quoted && std::isspace(static_cast<unsigned char>(c))) {
				if (!token.empty()) {
					result.push_back(token);
					token.clear();
				}
			}
			else
				token += c;
		}

		if (quoted)
			throw std::runtime_error("Unterminated quoted string");

		if (!token.empty())
			result.push_back(token);

		return result;
	}

}

klib::Parameters::Parameters(
	const std::map<std::string, std::string>& p_params) :
	params{ p_params }
{
}

std::vector<klib::ParameterizedEntry> klib::parse_parameterized_entries(const std::string& p_str) {
	std::vector<klib::ParameterizedEntry> result;

	std::string entries{ p_str };
	std::replace(entries.begin(), entries.end(), '\n', ',');

	for (const auto& raw_entry : klib::str::split_string(entries, ',')) {
		const std::string entry{ klib::str::trim(raw_entry) };

		if (entry.empty())
			continue;

		const auto tokens{ split_quoted_whitespace(entry) };

		if (tokens.empty())
			continue;

		std::map<std::string, std::string> params;

		for (std::size_t i{ 1 }; i < tokens.size();) {
			std::string key;
			std::string value;

			const auto eq{ tokens[i].find('=') };

			if (eq != std::string::npos) {
				key = tokens[i].substr(0, eq);
				value = tokens[i].substr(eq + 1);
				++i;

				// foo= value
				if (value.empty() && i < tokens.size())
					value = tokens[i++];
			}
			else {
				key = tokens[i++];

				// foo =bar / foo = bar
				if (i >= tokens.size())
					throw std::runtime_error("Missing value for parameter " + key);

				if (tokens[i] == "=") {
					++i;

					if (i >= tokens.size())
						throw std::runtime_error("Missing value for parameter " + key);

					value = tokens[i++];
				}
				else if (tokens[i].starts_with("=")) {
					value = tokens[i].substr(1);
					++i;
				}
				else {
					throw std::runtime_error("Expected '=' after parameter " + key);
				}
			}

			if (key.empty())
				throw std::runtime_error("Empty parameter name");

			key = klib::str::to_lower(key);

			if (value.empty())
				throw std::runtime_error(
					"Empty value for parameter " + key);

			if (!params.emplace(key, value).second)
				throw std::runtime_error("Parameter redefined: " + key);
		}

		result.push_back({ tokens.front(), std::move(params) });
	}

	return result;
}


bool klib::Parameters::has_param(const std::string& p_id) const {
	return params.contains(p_id);
}

const std::map<std::string, std::string>& klib::Parameters::get_params(void) const {
	return params;
}

word klib::Parameters::get_word(const std::string& p_id) const {
	const int value{ klib::str::parse_numeric(params.at(p_id)) };

	if (value < 0 || value > 0xffff)
		throw std::runtime_error(
			std::format("Parameter '{}' is not a valid word", p_id));

	return static_cast<word>(value);
}

byte klib::Parameters::get_byte(const std::string& p_id) const {
	const int value{ klib::str::parse_numeric(params.at(p_id)) };

	if (value < 0 || value > 0xff)
		throw std::runtime_error(
			std::format("Parameter '{}' is not a valid byte", p_id));

	return static_cast<byte>(value);
}

bool klib::Parameters::get_bool(const std::string& p_id) const {
	return klib::str::parse_bool_ci(params.at(p_id));
}

const std::string& klib::Parameters::get_string(const std::string& p_id) const {
	return params.at(p_id);
}

std::vector<std::string> klib::Parameters::split(const std::string& p_id, char p_delim) const {
	return split_value(get_string(p_id), p_delim);
}

std::vector<byte> klib::Parameters::split_bytes(const std::string& p_id, char p_delim) const {
	std::vector<byte> result;

	for (const auto& str : split(p_id, p_delim))
		result.push_back(klib::str::parse_byte(str));

	return result;
}

std::vector<std::vector<std::string>> klib::Parameters::split_twice(const std::string& p_id,
	char p_delim_outer, char p_delim_inner) const {
	return split_twice_value(get_string(p_id), p_delim_outer, p_delim_inner);
}

std::vector<std::pair<byte, std::optional<byte>>> klib::Parameters::split_byte_optional_byte(
	const std::string& p_id) const {
	return parse_byte_optional_byte(get_string(p_id), p_id);
}

std::vector<std::pair<word, byte>> klib::Parameters::split_word_byte(const std::string& p_id) const {
	return parse_word_byte(get_string(p_id), p_id);
}

std::vector<std::pair<word, byte>> klib::Parameters::split_word_byte(const std::string& p_id,
	const std::string& p_default) const {
	return parse_word_byte(string_or(p_id, p_default), p_id);
}

std::vector<std::vector<byte>> klib::Parameters::split_twice_bytes(const std::string& p_id,
	std::size_t p_inner_size) const {
	return parse_twice_bytes(get_string(p_id), p_id, p_inner_size);
}

// default value helpers
word klib::Parameters::word_or(const std::string& p_id, word p_default) const {
	return has_param(p_id) ? get_word(p_id) : p_default;
}

byte klib::Parameters::byte_or(const std::string& p_id, byte p_default) const {
	return has_param(p_id) ? get_byte(p_id) : p_default;
}

bool klib::Parameters::bool_or(const std::string& p_id, bool p_default) const {
	return has_param(p_id) ? get_bool(p_id) : p_default;
}

std::string klib::Parameters::string_or(const std::string& p_id, const std::string& p_default) const {
	return has_param(p_id) ? get_string(p_id) : p_default;
}
