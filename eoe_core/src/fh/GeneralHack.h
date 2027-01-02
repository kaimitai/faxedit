#ifndef FH_GENERAL_HACK_H
#define FH_GENERAL_HACK_H

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "common/klib/Parameters.h"

using byte = unsigned char;
using word = uint16_t;

namespace fh {

	enum class GeneralHackLib {
		FlexibleItems, DynamicTilesets, StageDoorDirection,
		KillSwitch, SameWorldTransPal2Mus, FogRules, ItemPickupScripts, PoisonPickup, TextSpeed,
		SRAM, BugFixes, ItemScripts, PermaDoors, OintmentFix, FlagDoorRequirements,
		BuildingScreenConfig, OtherWorldTransPal2Mus, Misc,
		PushBlockScript, ExtraTitleScreenChr, EnemyScripts, ItemSpriteBehavior,
		ManaBurn, MagicResistance,
		AtlasDevFrameScheduler, AtlasDevDayNightCycle, AtlasDevInfectedTint,
		AtlasDevTimeOfDay, AtlasDevJumpControl, AtlasDevFallControl,
		AtlasDevStatusWard,
		AtlasDevLadderControl, AtlasDevLadderCrown, AtlasDevSmartKeys, AtlasDevEnemyStats, AtlasDevCombatFeel,
		AtlasDevEnemyHud, AtlasDevRunControl,
		AtlasDevSmartMattock,
		AtlasDevSirGawaineControl, AtlasDevWolfmanControl,
		AtlasDevScreenTransition,
		AtlasDevFastBlink,
		AtlasDevItemTimers,
		AtlasDevLandingTuck,
		AtlasDevSpriteSpeed,
		AtlasDevPpuDrainUnroll,
		AtlasDevQueueLess,
		AtlasDevPreventTextbox,
		AtlasDevMaskmanControl,
		AtlasDevHornetControl,
		AtlasDevYuinaruControl,
		AtlasDevBihorudaControl,
		AtlasDevYareekaControl,
		AtlasDevRipasheikuControl,
		AtlasDevNagaControl,
		AtlasDevPakukameControl,
		AtlasDevSugataControl,
		AtlasDevGiantBeesControl,
		AtlasDevZorugeriruControl,
		AtlasDevNecronAidesControl,
		AtlasDevIshiisuControl,
		AtlasDevTamazutsuControl,
		AtlasDevBorabohraControl,
		AtlasDevMagmanControl,
		AtlasDevKingGrieveControl,
		AtlasDevNashControl,
		AtlasDevExecutionHoodControl,
		AtlasDevShadowEuraControl,
		AtlasDevVerticalScroll,
		AtlasDevFaxOptions,
		AtlasDevWindowFrame,
		AtlasDevItemBonus,
		AtlasDevFlickerShare,
		AtlasDevShieldFront,
		AtlasDevLargeGolds,
		AtlasDevTriggerLayer,
		AtlasDevNewGameWarp,
		AtlasDevDebugPages,
		AtlasDevGhostTrail,
		AtlasDevTownsfolkPanic,
		AtlasDevBloodcasting,
		FastStart, QuestFlagItemDrops, BossLockedItems, ConditionalScript,
		AtlasExpPlungeAttack,
		AtlasExpPlungePause,
		AtlasExpPlungeGlint,
		AtlasExpPlungeShake,
		AtlasExpRoomPages
	};

	class GeneralHack : public klib::Parameters {
		GeneralHackLib type;

	public:
		GeneralHack(const std::string& p_type);
		GeneralHack(const std::string& p_type,
			const std::map<std::string, std::string>& p_params);

		GeneralHackLib get_type(void) const;
	};

	std::vector<GeneralHack> parse_general_hacks(const std::string& p_str);
	std::vector<GeneralHack> filter_general_hacks(byte p_bank, const std::vector<GeneralHack>& p_hacks);
}

#endif
