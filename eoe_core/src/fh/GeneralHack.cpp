#include "GeneralHack.h"
#include <algorithm>
#include <format>
#include <set>
#include <stdexcept>
#include "common/klib/Kstring.h"

namespace {
	fh::GeneralHackLib parse_general_hack_type(const std::string& p_type) {
		try {
			return klib::str::parse_enum_ci<fh::GeneralHackLib>(p_type);
		}
		catch (const std::runtime_error&) {
			throw std::runtime_error(std::format("Unknown general hack: '{}'", p_type));
		}
	}

	const std::map<byte, std::set<fh::GeneralHackLib>> GENERAL_HACK_BANKS{
	{ 12, {
		fh::GeneralHackLib::FlexibleItems, fh::GeneralHackLib::ExtraTitleScreenChr,
		fh::GeneralHackLib::ItemSpriteBehavior,
		fh::GeneralHackLib::AtlasDevLargeGolds,
	}},
	{ 14, {
		fh::GeneralHackLib::FastStart, fh::GeneralHackLib::QuestFlagItemDrops,
		fh::GeneralHackLib::BossLockedItems, fh::GeneralHackLib::ConditionalScript,
		fh::GeneralHackLib::OintmentFix, fh::GeneralHackLib::EnemyScripts,
		fh::GeneralHackLib::ItemSpriteBehavior, fh::GeneralHackLib::FlexibleItems,
		fh::GeneralHackLib::ManaBurn, fh::GeneralHackLib::MagicResistance,
		fh::GeneralHackLib::AtlasDevSirGawaineControl, fh::GeneralHackLib::AtlasDevWolfmanControl,
		fh::GeneralHackLib::AtlasDevMaskmanControl,
		fh::GeneralHackLib::AtlasDevHornetControl,
		fh::GeneralHackLib::AtlasDevYuinaruControl,
		fh::GeneralHackLib::AtlasDevBihorudaControl,
		fh::GeneralHackLib::AtlasDevYareekaControl,
		fh::GeneralHackLib::AtlasDevItemBonus,
		fh::GeneralHackLib::AtlasDevFlickerShare,
		fh::GeneralHackLib::AtlasDevShieldFront,
	}},
	{ 15, {
		fh::GeneralHackLib::KillSwitch,	fh::GeneralHackLib::SameWorldTransPal2Mus,
		fh::GeneralHackLib::FogRules, fh::GeneralHackLib::DynamicTilesets,
		fh::GeneralHackLib::ItemPickupScripts,
		fh::GeneralHackLib::PoisonPickup, fh::GeneralHackLib::TextSpeed,
		fh::GeneralHackLib::SRAM, fh::GeneralHackLib::BugFixes, fh::GeneralHackLib::ItemScripts,
		fh::GeneralHackLib::PermaDoors, fh::GeneralHackLib::FlagDoorRequirements,
		fh::GeneralHackLib::BuildingScreenConfig, fh::GeneralHackLib::OtherWorldTransPal2Mus,
		fh::GeneralHackLib::PushBlockScript,
		fh::GeneralHackLib::BankedStrings, fh::GeneralHackLib::Misc, fh::GeneralHackLib::StageDoorDirection,
		fh::GeneralHackLib::AtlasDevFrameScheduler,	fh::GeneralHackLib::AtlasDevDayNightCycle,
		fh::GeneralHackLib::AtlasDevInfectedTint,
		fh::GeneralHackLib::AtlasDevTimeOfDay, fh::GeneralHackLib::AtlasDevFallControl,
		fh::GeneralHackLib::AtlasDevStatusWard,
		fh::GeneralHackLib::AtlasDevJumpControl,
		fh::GeneralHackLib::AtlasDevLadderControl,
		fh::GeneralHackLib::AtlasDevLadderCrown,
		fh::GeneralHackLib::AtlasDevSmartKeys,
		fh::GeneralHackLib::AtlasDevEnemyStats,
		fh::GeneralHackLib::AtlasDevEnemyHud,
		fh::GeneralHackLib::AtlasDevCombatFeel,
		fh::GeneralHackLib::AtlasDevRunControl,
		fh::GeneralHackLib::AtlasDevSmartMattock,
		fh::GeneralHackLib::AtlasDevScreenTransition,
		fh::GeneralHackLib::AtlasDevFastBlink,
		fh::GeneralHackLib::AtlasDevItemTimers,
		fh::GeneralHackLib::AtlasDevLandingTuck,
		fh::GeneralHackLib::AtlasDevSpriteSpeed,
		fh::GeneralHackLib::AtlasDevPpuDrainUnroll,
		fh::GeneralHackLib::AtlasDevQueueLess,
		fh::GeneralHackLib::AtlasDevPreventTextbox,
		fh::GeneralHackLib::AtlasDevRipasheikuControl,
		fh::GeneralHackLib::AtlasDevNagaControl,
		fh::GeneralHackLib::AtlasDevPakukameControl,
		fh::GeneralHackLib::AtlasDevSugataControl,
		fh::GeneralHackLib::AtlasDevGiantBeesControl,
		fh::GeneralHackLib::AtlasDevZorugeriruControl,
		fh::GeneralHackLib::AtlasDevNecronAidesControl,
		fh::GeneralHackLib::AtlasDevIshiisuControl,
		fh::GeneralHackLib::AtlasDevTamazutsuControl,
		fh::GeneralHackLib::AtlasDevBorabohraControl,
		fh::GeneralHackLib::AtlasDevMagmanControl,
		fh::GeneralHackLib::AtlasDevKingGrieveControl,
		fh::GeneralHackLib::AtlasDevNashControl,
		fh::GeneralHackLib::AtlasDevExecutionHoodControl,
		fh::GeneralHackLib::AtlasDevShadowEuraControl,
		fh::GeneralHackLib::AtlasDevVerticalScroll,
		fh::GeneralHackLib::AtlasDevFaxOptions,
		fh::GeneralHackLib::AtlasDevWindowFrame,
		fh::GeneralHackLib::AtlasDevTriggerLayer,
		fh::GeneralHackLib::AtlasDevNewGameWarp,
		fh::GeneralHackLib::AtlasDevDebugPages,
		fh::GeneralHackLib::AtlasDevGhostTrail,
		fh::GeneralHackLib::AtlasDevTownsfolkPanic,
		fh::GeneralHackLib::AtlasDevBloodcasting,
	}},
	};

	const std::map<fh::GeneralHackLib, std::set<std::string>> GENERAL_HACK_PARAMS{
		{ fh::GeneralHackLib::FlexibleItems, { "buildings", "price", "selling", "state", "wep_indoors", "sram" }},
		{ fh::GeneralHackLib::KillSwitch, { "script_a", "script_b", "sram" }},
		{ fh::GeneralHackLib::SameWorldTransPal2Mus, { "sram" }},
		{ fh::GeneralHackLib::OtherWorldTransPal2Mus, { "sram" }},
		{ fh::GeneralHackLib::FogRules, { "rules", "sram" }},
		{ fh::GeneralHackLib::ItemPickupScripts, { "sram" }},
		{ fh::GeneralHackLib::PoisonPickup, { "item", "sound", "script" }},
		{ fh::GeneralHackLib::TextSpeed, { "mask", "sram" }},
		{ fh::GeneralHackLib::BuildingScreenConfig, { "spawns", "right", "end_screen", "exit_palettes", "exit_music", "pal2mus", "sram" }},
		{ fh::GeneralHackLib::AtlasDevFrameScheduler, {} },
		{ fh::GeneralHackLib::AtlasDevSpriteSpeed, { "mode", "sram" } },
		{ fh::GeneralHackLib::AtlasDevPpuDrainUnroll, { "budget", "sram" } },
		{ fh::GeneralHackLib::AtlasDevQueueLess, { "dedup", "sram" } },
		{ fh::GeneralHackLib::AtlasDevPreventTextbox, { "textbox", "sram" } },
		{ fh::GeneralHackLib::AtlasDevDayNightCycle, { "length" } },
		{ fh::GeneralHackLib::AtlasDevInfectedTint, { "colors", "pulse", "armed" } },
		{ fh::GeneralHackLib::AtlasDevTimeOfDay, { "hourlength", "start", "cell" } },
		{ fh::GeneralHackLib::AtlasDevStatusWard, { "radius", "push", "exempt", "trigger", "pull", "arc", "fieldpulse", "aura", "fieldfx", "fieldtile", "fieldattr", "fieldspeed", "fieldcount", "fielddir", "edgepark", "fieldpattern", "fieldblink", "fieldframes", "fieldanimspeed" } },
		{ fh::GeneralHackLib::AtlasDevJumpControl, { "profile", "coyote", "buffer", "shorthop", "airjumps", "switchable", "armed", "flag", "sram" } },
		{ fh::GeneralHackLib::AtlasDevLadderControl, { "profile", "up", "down", "wingup", "wingdown", "attack", "attackpose", "attackflag", "flag", "sram" } },
		{ fh::GeneralHackLib::AtlasDevFallControl, { "profile", "curve", "steer", "kind", "boot", "flag", "sram" } },
		{ fh::GeneralHackLib::AtlasDevLadderCrown, { "mode", "downhold", "align", "roompolicy", "rooms", "flush", "sram" } },
		{ fh::GeneralHackLib::AtlasDevSmartKeys, { "mode", "flag" } },
		{ fh::GeneralHackLib::AtlasDevEnemyStats, { "profile", "hp", "damage", "xp", "gold", "stagger" } },
		{ fh::GeneralHackLib::AtlasDevEnemyHud, { "names", "visibility", "mode", "sram" } },
		{ fh::GeneralHackLib::AtlasDevCombatFeel, { "profile", "walk", "walkmax", "ramp", "iframes", "knockbackframes", "knockback", "attack", "moveattack", "sram" } },
		{ fh::GeneralHackLib::AtlasDevRunControl, { "speed", "accel", "window", "mode", "tap", "walk_cycle", "kind", "boot", "sram" } },
		{ fh::GeneralHackLib::AtlasDevSmartMattock, { "mode", "push", "flag", "sram" } },
		{ fh::GeneralHackLib::AtlasDevSirGawaineControl, { "windup", "tell", "back", "swing", "lunge", "sword", "recover", "reach", "approach", "chase", "bodyhurt", "flag", "mode", "sram" } },
		{ fh::GeneralHackLib::AtlasDevWolfmanControl, { "windup", "tell", "back", "swing", "lunge", "sword", "recover", "reach", "approach", "chase", "bodyhurt", "flag", "mode", "sram" } },
		{ fh::GeneralHackLib::AtlasDevScreenTransition,
			{ "left", "right", "up", "down", "h", "v", "flag", "mode" } },
		{ fh::GeneralHackLib::AtlasDevFastBlink, { "flag", "mode", "sram" } },
		{ fh::GeneralHackLib::AtlasDevItemTimers, { "hourglass", "ointment", "glove", "flag", "mode", "sram" } },
		{ fh::GeneralHackLib::AtlasDevLandingTuck, { "profile", "flag", "mode", "sram" } },
		{ fh::GeneralHackLib::AtlasDevMaskmanControl, { "spear", "flag", "mode" } },
		{ fh::GeneralHackLib::AtlasDevHornetControl, { "speed", "bob", "period", "flag", "mode" } },
		{ fh::GeneralHackLib::AtlasDevYuinaruControl, { "xspeed", "xloop", "yspeed", "yloop", "flag", "mode" } },
		{ fh::GeneralHackLib::AtlasDevBihorudaControl, { "xspeed", "xloop", "yspeed", "yloop", "flag", "mode" } },
		{ fh::GeneralHackLib::AtlasDevYareekaControl, { "dash", "dashlen", "flag", "mode" } },
		{ fh::GeneralHackLib::AtlasDevRipasheikuControl, { "drift", "sit", "fire", "flag", "mode" } },
		{ fh::GeneralHackLib::AtlasDevNagaControl, { "chase", "zone", "flag", "mode" } },
		{ fh::GeneralHackLib::AtlasDevPakukameControl, { "delay", "cap", "windup", "flag", "mode" } },
		{ fh::GeneralHackLib::AtlasDevSugataControl, { "damage", "flash", "flag", "mode" } },
		{ fh::GeneralHackLib::AtlasDevGiantBeesControl, { "rise", "dive", "hover", "flag", "mode" } },
		{ fh::GeneralHackLib::AtlasDevZorugeriruControl, { "rest", "windup", "cap", "fall", "body", "flag", "mode" } },
		{ fh::GeneralHackLib::AtlasDevNecronAidesControl, { "climb", "walk", "cling", "flag", "mode" } },
		{ fh::GeneralHackLib::AtlasDevIshiisuControl, { "walk", "range", "windup", "recover", "face", "flag", "mode" } },
		{ fh::GeneralHackLib::AtlasDevTamazutsuControl, { "hide", "up", "warn", "flag", "mode" } },
		{ fh::GeneralHackLib::AtlasDevBorabohraControl, { "speed", "loop", "turn", "body", "flag", "mode" } },
		{ fh::GeneralHackLib::AtlasDevMagmanControl, { "hide", "stay", "distance", "flag", "mode" } },
		{ fh::GeneralHackLib::AtlasDevKingGrieveControl, { "shots", "hover", "rest", "body", "flag", "mode" } },
		{ fh::GeneralHackLib::AtlasDevNashControl, { "hide", "windup", "attack", "throw", "flag", "mode" } },
		{ fh::GeneralHackLib::AtlasDevExecutionHoodControl, { "walk", "length", "pause", "flag", "mode" } },
		{ fh::GeneralHackLib::AtlasDevShadowEuraControl, { "walk", "pause", "fire1", "fire2", "step", "body", "magic", "flag", "mode", "sram" } },
		{ fh::GeneralHackLib::AtlasDevVerticalScroll, { "up", "down", "flip", "bias", "flag", "enemies", "bank", "addr", "sram", "mode" } },
		{ fh::GeneralHackLib::AtlasDevFaxOptions, { "bank", "addr", "sram" } },
		{ fh::GeneralHackLib::AtlasDevWindowFrame, { "style", "band", "corner", "diamond", "tl", "top", "tr", "side", "bl", "br" } },
		{ fh::GeneralHackLib::AtlasDevItemBonus, { "weapon_attack", "armor_attack", "shield_attack", "weapon_defense",
			"armor_defense", "shield_defense", "flag", "mode", "sram" } },
		{ fh::GeneralHackLib::AtlasDevFlickerShare, { "flag", "mode", "sram" } },
		{ fh::GeneralHackLib::AtlasDevShieldFront, {} },
		{ fh::GeneralHackLib::AtlasDevLargeGolds, { "spend", "add", "flag", "mode", "sram" } },
		{ fh::GeneralHackLib::AtlasDevTriggerLayer, { "world", "screen", "script", "hold", "repeat", "test", "below",
			"atleast", "any", "none", "not", "atmost", "odds", "ifflag", "ifnotflag", "flag", "sram" } },
		{ fh::GeneralHackLib::AtlasDevNewGameWarp, { "pad", "flag", "quest", "mode", "sram" } },
		{ fh::GeneralHackLib::AtlasDevDebugPages, { "pages", "watch", "flag", "mode", "bank", "addr", "sram" } },
		{ fh::GeneralHackLib::AtlasDevGhostTrail, { "armed", "flag", "palette", "lag", "spread", "mode", "sram" } },
		{ fh::GeneralHackLib::AtlasDevTownsfolkPanic, { "flag", "speed", "tile", "palette", "bounce", "mode", "sram" } },
		{ fh::GeneralHackLib::AtlasDevBloodcasting,
			{ "cost", "deluge", "thunder", "fire", "death", "tilte", "flash", "emphasis", "flag", "mode", "sram" } },
		{ fh::GeneralHackLib::FastStart, { "gold", "ring_of_elf", "sram" }},
		{ fh::GeneralHackLib::QuestFlagItemDrops, { "type", "sram" }},
		{ fh::GeneralHackLib::BossLockedItems, { "enemies", "sram" }},
		{ fh::GeneralHackLib::DynamicTilesets, { "data", "bank", "addr", "enter_building", "exit_building", "sameworld", "otherworld", "start_screen", "stage_doors", "sram" }},
		{ fh::GeneralHackLib::SRAM, { "ranges", "save_gold", "keep_gold", "color", "absolute_spawn", "fix_intro_music" }},
		{ fh::GeneralHackLib::BugFixes, { "silent_note_fix", "hud_five_fix" }},
		{ fh::GeneralHackLib::Misc, { "start_menu", "safe_hourglass", "trigger_size", "intro_steps",
			"preserve_mattock", "preserve_hourglass", "preserve_wingboots", "preserve_red_potion", "preserve_elixir",
			"glove_xp", "ointment_xp", "sugata_damage", "music_title", "music_intro", "music_outro", "music_shadow_eura",
	        "music_hourglass", "music_death", "music_boss", "music_end", "music_mantra" }},
		{ fh::GeneralHackLib::ConditionalScript, { "trigger", "npc", "sram" }},
		{ fh::GeneralHackLib::ItemScripts, { "data", "clear", "sram" }},
		{ fh::GeneralHackLib::PermaDoors, { "bank", "addr", "sound", "sfx", "script", "sram" }},
		{ fh::GeneralHackLib::OintmentFix, { "sugata", "poison", "sram" }},
		{ fh::GeneralHackLib::FlagDoorRequirements, { "data", "bank", "addr", "sram" }},
		{ fh::GeneralHackLib::BankedStrings, { "copy", "sram" }},
		{ fh::GeneralHackLib::StageDoorDirection, { "left", "right", "start_left", "bank", "addr", "sram" }},
		{ fh::GeneralHackLib::PushBlockScript, { "frames", "script", "sound", "sound_id", "sound_frames" }},
		{ fh::GeneralHackLib::ExtraTitleScreenChr, { "file", "data", "sram" }},
		{ fh::GeneralHackLib::EnemyScripts, { "sram" }},
		{ fh::GeneralHackLib::ItemSpriteBehavior, { "data", "behavior_id", "assign_scripts", "sram" }},
		{ fh::GeneralHackLib::ManaBurn,{ "data", "sugata", "sram" }},
		{ fh::GeneralHackLib::MagicResistance,{ "deluge", "push", "sram" } },
	};

	void validate_general_hack_params(fh::GeneralHackLib p_type,
		const std::map<std::string, std::string>& p_params) {
		const auto& valid_params{ GENERAL_HACK_PARAMS.at(p_type) };
		for (const auto& [name, value] : p_params) {
			(void)value;
			if (!valid_params.contains(name))
				throw std::runtime_error(std::format(
					"Unknown parameter '{}' for general hack '{}'",
					name, klib::str::enum_to_string(p_type)));
		}
	}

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
					"General hack parameter '{}' element '{}' is not a valid byte", p_id, vec[0]));

			std::optional<byte> second;
			if (vec.size() == 2) {
				const int value{ klib::str::parse_numeric(vec[1]) };
				if (value < 0 || value > 0xff)
					throw std::runtime_error(std::format(
						"General hack parameter '{}' element '{}' is not a valid byte", p_id, vec[1]));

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
					"General hack parameter '{}' element '{}' is not a valid word", p_id, vec[0]));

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
					"Hack parameter '{}' expected list with {} elements, but got {}",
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

fh::GeneralHack::GeneralHack(const std::string& p_type) :
	type{ parse_general_hack_type(p_type) }
{
	validate_general_hack_params(type, params);
}

fh::GeneralHack::GeneralHack(const std::string& p_type, const std::map<std::string, std::string>& p_params) :
	type{ parse_general_hack_type(p_type) },
	params{ p_params }
{
	validate_general_hack_params(type, params);
}

fh::GeneralHackLib fh::GeneralHack::get_type() const {
	return type;
}

bool fh::GeneralHack::has_param(const std::string& p_id) const {
	return params.contains(p_id);
}

word fh::GeneralHack::get_word(const std::string& p_id) const {
	const int value{ klib::str::parse_numeric(params.at(p_id)) };

	if (value < 0 || value > 0xffff)
		throw std::runtime_error(
			std::format("General hack parameter '{}' is not a valid word", p_id));

	return static_cast<word>(value);
}

byte fh::GeneralHack::get_byte(const std::string& p_id) const {
	const int value{ klib::str::parse_numeric(params.at(p_id)) };

	if (value < 0 || value > 0xff)
		throw std::runtime_error(
			std::format("General hack parameter '{}' is not a valid byte", p_id));

	return static_cast<byte>(value);
}

bool fh::GeneralHack::get_bool(const std::string& p_id) const {
	return klib::str::parse_bool_ci(params.at(p_id));
}

const std::string& fh::GeneralHack::get_string(const std::string& p_id) const {
	return params.at(p_id);
}

std::vector<std::string> fh::GeneralHack::split(const std::string& p_id, char p_delim) const {
	return split_value(get_string(p_id), p_delim);
}

std::vector<byte> fh::GeneralHack::split_bytes(const std::string& p_id, char p_delim) const {
	std::vector<byte> result;

	for (const auto& str : split(p_id, p_delim))
		result.push_back(klib::str::parse_byte(str));

	return result;
}

std::vector<std::vector<std::string>> fh::GeneralHack::split_twice(const std::string& p_id,
	char p_delim_outer, char p_delim_inner) const {
	return split_twice_value(get_string(p_id), p_delim_outer, p_delim_inner);
}

std::vector<std::pair<byte, std::optional<byte>>> fh::GeneralHack::split_byte_optional_byte(
	const std::string& p_id) const {
	return parse_byte_optional_byte(get_string(p_id), p_id);
}

std::vector<std::pair<word, byte>> fh::GeneralHack::split_word_byte(const std::string& p_id) const {
	return parse_word_byte(get_string(p_id), p_id);
}

std::vector<std::pair<word, byte>> fh::GeneralHack::split_word_byte(const std::string& p_id,
	const std::string& p_default) const {
	return parse_word_byte(string_or(p_id, p_default), p_id);
}

std::vector<std::vector<byte>> fh::GeneralHack::split_twice_bytes(const std::string& p_id,
	std::size_t p_inner_size) const {
	return parse_twice_bytes(get_string(p_id), p_id, p_inner_size);
}

// default value helpers
word fh::GeneralHack::word_or(const std::string& p_id, word p_default) const {
	return has_param(p_id) ? get_word(p_id) : p_default;
}

byte fh::GeneralHack::byte_or(const std::string& p_id, byte p_default) const {
	return has_param(p_id) ? get_byte(p_id) : p_default;
}

bool fh::GeneralHack::bool_or(const std::string& p_id, bool p_default) const {
	return has_param(p_id) ? get_bool(p_id) : p_default;
}

std::string fh::GeneralHack::string_or(const std::string& p_id, const std::string& p_default) const {
	return has_param(p_id) ? get_string(p_id) : p_default;
}

std::vector<fh::GeneralHack> fh::parse_general_hacks(const std::string& p_str) {
	std::vector<fh::GeneralHack> result;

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
				throw std::runtime_error("Empty general hack parameter name");
			key = klib::str::to_lower(key);

			if (value.empty())
				throw std::runtime_error("Empty value for parameter " + key);

			if (!params.emplace(key, value).second)
				throw std::runtime_error("General hack parameter redefined: " + key);
		}

		result.emplace_back(tokens.front(), params);
	}

	return result;
}

std::vector<fh::GeneralHack> fh::filter_general_hacks(byte p_bank, const std::vector<fh::GeneralHack>& p_hacks) {
	std::vector<GeneralHack> result;

	const auto it{ GENERAL_HACK_BANKS.find(p_bank) };
	if (it == GENERAL_HACK_BANKS.end())
		return result;

	for (const auto& hack : p_hacks)
		if (it->second.contains(hack.get_type()))
			result.push_back(hack);

	return result;
}
