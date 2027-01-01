#ifndef FH_HACKMANAGER_H
#define FH_HACKMANAGER_H

#include "common/magic_enum.hpp"
#include "fe/Config.h"
#include "TilemapChanges.h"
#include "GeneralHack.h"
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "common/klib/Parameters.h"

using byte = unsigned char;
using word = uint16_t;

namespace klib {
	class Asm6502;
}

namespace fe {
	struct Game;
}

namespace fh {

	enum class HackLib {
		SetFlag, ClearFlag, IfFlag, SelectFlag, SetSelectedFlag, IfSelectedFlag, ClearSelectedFlag,
		SetQuestFlag, ClearQuestFlag, IfQuestFlag,
		RunScreenHandler, ApplyTilemapChanges, GetXP, IfWorld, IfScreen, IfWorldAndScreen, IfStage, Die,
		JSR, Return, ForceDoor, IfYX, IfDoorYX,
		IfAddrEquals, IfAddrBetween, SetAddr,
		Respawn, MsgEx, MsgNoskipEx, MsgPromptEx, IfMsgPromptEx,
		ClearSelectedItem, ShowItem, GetItemSilent, IfNotGetItem, IfNotGetItemSilent, SetDefaultMusic,
		IfAnyEnemy, IfAnyBoss, IfAnyEnemyOrBoss, IfAnySpriteOfType, SpawnEntityWithIScript,
		AtlasDevSetVar, AtlasDevAddVar, AtlasDevSubVar,
		AtlasDevIfVarEqual, AtlasDevIfVarLess, AtlasDevIfVarGreaterEqual, AtlasDevRandomVar, AtlasDevCopyVar,
		AtlasDevShakeScreen, AtlasDevFadeOut, AtlasDevFadeIn,
		AtlasDevSetMusic, AtlasDevPlaySFX, AtlasDevIfMusic,
		AtlasDevShowSequentialMessages, AtlasDevShowNumberInMessage, AtlasDevShowChoiceToVar, AtlasDevClearPortrait, AtlasDevEntitySayMessage, AtlasDevShowMessageFromVar, AtlasDevHideTextbox, AtlasDevSetPortrait,
		AtlasDevOpenTextbox, AtlasDevCloseDialogue,
		AtlasDevIfEntityCountAtLeast, AtlasDevCountActiveEntities, AtlasDevFindEntity,
		AtlasDevFreezeEntities, AtlasDevResumeEntities, AtlasDevIfBossPresent,
		AtlasDevIfEntityTypePresent, AtlasDevIfEntitySlotActive, AtlasDevIfEntityHidden,
		AtlasDevSetEntityHidden, AtlasDevSetEntityHealth, AtlasDevDamageEntity,
		AtlasDevHealEntity, AtlasDevSetEntityInvincible, AtlasDevFaceEntityToPlayer,
		AtlasDevKnockbackEntity,
		AtlasDevSetEntityBehavior, AtlasDevSetEntitySpeed, AtlasDevSetEntityFacing,
		AtlasDevEntityFieldToVar, AtlasDevDrawVarNumber,
		AtlasDevGetLocationToVars, AtlasDevGetPlayerPositionToVars,
		AtlasDevVarBitOp, AtlasDevVarShift, AtlasDevClampVar, AtlasDevIfVarMask,
		AtlasDevIfPlayerFacing, AtlasDevIfPlayerClimbing, AtlasDevIfPlayerGrounded,
		AtlasDevIfPlayerAttacking, AtlasDevIfPlayerInvincible, AtlasDevIfPlayerDead,
		AtlasDevIfSelectedWeapon, AtlasDevIfSelectedMagic,
		AtlasDevIfSelectedItem, AtlasDevIfEquippedItem, AtlasDevEquipItem, AtlasDevRemoveAllItems,
		AtlasDevUseSelectedItem, AtlasDevIfInventoryFull, AtlasDevClearCarriedInventory,
		AtlasDevDamagePlayer, AtlasDevSetInvincibilityFrames, AtlasDevKnockbackPlayer,
		AtlasDevForceJump, AtlasDevSetPlayerVelocity, AtlasDevAttack,
		AtlasDevWaitFrames, AtlasDevWaitForButtonPress,
		AtlasDevIfButtonHeld, AtlasDevIfButtonPressed,
		AtlasDevSetFacing, AtlasDevSetPlayerPosition,
		AtlasDevOpenWindow, AtlasDevShowIcon, AtlasDevCloseWindow,
		AtlasDevLayText, AtlasDevOpenWindowAtEntity, AtlasDevRestoreRect,
		AtlasDevShowItemName, AtlasDevShowIconEx, AtlasDevClearText,
		AtlasDevLayTextAt, AtlasDevClearTextLine, AtlasDevLayTextLine, AtlasDevSetHealth, AtlasDevSetMana, AtlasDevFullHeal, AtlasDevFullMana, AtlasDevIfHealthBelow, AtlasDevIfHealthAtLeast, AtlasDevIfManaAtLeast, AtlasDevSetExperience, AtlasDevSetGold, AtlasDevIfGoldAtLeast, AtlasDevIfXPAtLeast, AtlasDevIfItemCount,
		AtlasDevSetPalette, AtlasDevRestorePalette, AtlasDevLoadBgPalette, AtlasDevLoadSpritePalette,
		AtlasDevFlashScreen, AtlasDevSetColorEmphasis, AtlasDevQueuePaletteFlush, AtlasDevWipeScreenStep,
		AtlasDevAnimateTiles, AtlasDevSetTextColor, AtlasDevSetAttrRect, AtlasDevPlaceChrTile,
		AtlasDevDissolveEntity, AtlasDevSetEntityPosition, AtlasDevSetEntityScript,
		AtlasDevSetEntityBScript, AtlasDevIfEntityInRange,
		AtlasDevWarpToDoor, AtlasDevWarpAreaScreenPos,
		AtlasDevSpawnEntity, AtlasDevDropItem, AtlasDevDespawnEntity,
		AtlasDevDespawnAllEntities, AtlasDevSetMetatile, AtlasDevSetScreenEvent,
		AtlasDevApplyEffect, AtlasDevCastSpell, AtlasDevIfMagicActive,
		AtlasDevClearVisibleMagic, AtlasDevSpawnMagicAt,
		AtlasDevCastSpellFromEntity, AtlasDevSetMagicPosition,
		AtlasDevSetMagicFacing,
		AtlasDevArmRole, AtlasDevDayNight,
		AtlasDevIfEffectActive, AtlasDevGetEffectTime,
		AtlasDevClearTimedEffect, AtlasDevClearTimedEffects,
		AtlasDevRepeat, AtlasDevSwitch, AtlasDevSwapVar, AtlasDevIfRandomChance,
		AtlasDevPeekToVar, AtlasDevFrameCountToVar, AtlasDevReadFlagToVar,
		AtlasDevWriteVarToMetatile,
		AtlasDevShowInventoryMenu,
		AtlasDevShowMessageTimed,
		AtlasDevSayText, AtlasDevSayWord, AtlasDevMsgWaitDismiss,
		AtlasDevPanCamera, AtlasDevPanCameraEx,
		AtlasDevWalkTo, AtlasDevEntityWalkTo,
		// Keep Count last.
		Count
	};

	struct ScriptLibraryEntry {
		HackLib type;
		klib::Parameters params;
	};

	struct SramState {
		byte rom_bank;
		word rom_begin;
		word rom_cursor;
		word sram_begin;
		word sram_cursor;
		word sram_limit{ 0x8000 };      // sram code stops below this; blocks above it are reserved
	};

	// where a hack's relocatable code goes: the sram code area, or a rom bank
	struct HackPlacement {
		bool sram{ false };
		byte bank{ 15 };                // with sram, the bank that backs the sram code area
		word addr{};                    // runtime address of the code's first byte
		std::size_t size{};             // the most code install_placed accepts
		std::size_t far_entries{};      // trampolines still reserved at the bank 15 cursor
	};

	struct GeneralHackUsage {
		std::size_t bank_used{};
		std::optional<std::size_t> sram_used{};
		std::optional<std::size_t> sram_available{};
	};

	class HackManager {
		// sram to code installer
		std::optional<SramState> sram_state;
		word install_sram_hack(std::vector<byte>& p_rom, klib::Asm6502& p_code);
		word install_sram_opcode(std::vector<byte>& p_rom, klib::Asm6502& p_code,
			const std::string& p_txt);
		word sram_hack_addr(void) const;
		// internal state needed for different installers to communicate address info across passes
		std::unordered_map<std::string, word> m_shared_addresses;
		// for a symbol, all ROM file offsets which should be patched with the resolved address of the symbol
		std::unordered_map<std::string, std::vector<std::size_t>> m_address_fixups;
		// symbols which exist or not, for boolean signaling across stages
		std::unordered_set<std::string> m_runtime_requirements;

		// whether iScript assembly and ROM patching are performed
		// within the same build operation using this manager.
		// allows installers to enforce cross stage dependencies
		bool m_combined_build;

		// the project's whole general hack list, every bank group
		std::vector<GeneralHack> m_project_hacks;
		// the project's whole custom opcode list
		std::vector<ScriptLibraryEntry> m_project_opcodes;
		// helper which checks if any opcode in a list has a parameter sram=true
		bool any_opcode_sram(std::initializer_list<fh::HackLib> p_types) const;
		bool any_opcode_sram(const std::set<fh::HackLib>& p_types) const;
		// helper which installs opcodes depending on params
		word install_opcode(std::vector<byte>& p_rom, klib::Asm6502& p_code,
			word cpu_addr, word& p_impl_addr, const klib::Parameters& p_params, const std::string& p_txt);
		std::size_t opcode_file_offset(word cpu_addr, const klib::Parameters& p_params, std::size_t p_offset) const;

		// script action library
		word apply_SetFlag(const fe::Config& p_config, std::vector<byte>& p_rom,
			word cpu_addr, word flag_decode_helper_addr, word bitmask_table_addr) const;
		word apply_ClearFlag(const fe::Config& p_config, std::vector<byte>& p_rom,
			word cpu_addr, word flag_decode_helper_addr, word bitmask_table_addr) const;
		word apply_IfFlag(const fe::Config& p_config, std::vector<byte>& p_rom,
			word cpu_addr, word flag_decode_helper_addr, word bitmask_table_addr) const;
		word apply_SelectFlag(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_SetSelectedFlag(const fe::Config& p_config, std::vector<byte>& p_rom,
			word cpu_addr, word bitmask_table_addr) const;
		word apply_ClearSelectedFlag(const fe::Config& p_config, std::vector<byte>& p_rom,
			word cpu_addr, word bitmask_table_addr) const;
		word apply_IfSelectedFlag(const fe::Config& p_config, std::vector<byte>& p_rom,
			word cpu_addr, word bitmask_table_addr) const;
		word apply_SetQuestFlag(const fe::Config& p_config, std::vector<byte>& p_rom,
			word cpu_addr, word quest_flag_decode_helper_addr, word bitmask_table_addr) const;
		word apply_ClearQuestFlag(const fe::Config& p_config, std::vector<byte>& p_rom,
			word cpu_addr, word quest_flag_decode_helper_addr, word bitmask_table_addr) const;
		word apply_IfQuestFlag(const fe::Config& p_config, std::vector<byte>& p_rom,
			word cpu_addr, word quest_flag_decode_helper_addr, word bitmask_table_addr) const;
		word apply_RunScreenHandler(const fe::Config& p_config, std::vector<byte>& p_rom,
			word cpu_addr) const;
		word apply_ApplyTilemapChanges(const fe::Config& p_config, std::vector<byte>& p_rom,
			word cpu_addr);
		word apply_GetXP(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_IfWorld(std::vector<byte>& p_rom, word cpu_addr, word helper_if_a_equals_addr) const;
		word apply_IfScreen(std::vector<byte>& p_rom, word cpu_addr, word helper_if_a_equals_addr) const;
		word apply_IfWorldAndScreen(const fe::Config& p_config, std::vector<byte>& p_rom,
			word cpu_addr, word helper_if_a_equals_addr) const;
		word apply_IfStage(std::vector<byte>& p_rom, word cpu_addr, word helper_if_a_equals_addr) const;
		word apply_Die(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_JSR(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_Return(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_ForceDoor(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_IfYX(std::vector<byte>& p_rom, word cpu_addr,
			word helper_get_player_block_pos_addr, word helper_if_a_equals_addr) const;
		word apply_IfDoorYX(std::vector<byte>& p_rom, word cpu_addr,
			word helper_if_a_equals_addr) const;
		word apply_IfAddrEquals(std::vector<byte>& p_rom, word cpu_addr,
			word helper_load_word_addr, word helper_if_a_equals_addr) const;
		word apply_IfAddrBetween(std::vector<byte>& p_rom, word cpu_addr,
			word helper_load_word_addr, word helper_if_a_between_addr) const;
		word apply_SetAddr(const fe::Config& p_config, std::vector<byte>& p_rom,
			word cpu_addr, word helper_load_word_addr) const;
		word apply_Respawn(const fe::Config& p_config, std::vector<byte>& p_rom,
			word cpu_addr) const;

		word apply_MsgEx(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
			const klib::Parameters& p_params, word& p_impl_addr);
		word apply_MsgNoskipEx(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
			const klib::Parameters& p_params, word& p_impl_addr);
		word apply_MsgPromptEx(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
			const klib::Parameters& p_params, word& p_impl_addr);
		word apply_IfMsgPromptEx(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
			const klib::Parameters& p_params, word& p_impl_addr);

		word apply_ClearSelectedItem(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_ShowItem(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_GetItemSilent(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;

		word apply_helper_ReceiveItemShopLogic(const fe::Config& p_config, std::vector<byte>& p_rom,
			word& cpu_addr, bool p_sram);
		word apply_IfNotGetItem(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
			const klib::Parameters& params, word& p_impl_addr, word p_shop_logic_receive_addr);
		word apply_IfNotGetItemSilent(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
			const klib::Parameters& params, word& p_impl_addr, word p_shop_logic_receive_addr);

		word apply_SetDefaultMusic(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;

		word apply_IfAnyEnemy(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr);
		word apply_IfAnyBoss(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr);
		word apply_IfAnyEnemyOrBoss(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr);
		word apply_IfAnySpriteOfType(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr);
		word apply_SpawnEntityWithIScript(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
			const klib::Parameters& params, word& p_impl_addr);

		word apply_AtlasDevSetVar(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr, word p_var_operand_helper_addr) const;
		word apply_AtlasDevAddVar(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr, word p_var_operand_helper_addr) const;
		word apply_AtlasDevSubVar(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr, word p_var_operand_helper_addr) const;
		word apply_AtlasDevIfVarEqual(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr, word p_var_operand_helper_addr) const;
		word apply_AtlasDevIfVarLess(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr, word p_var_operand_helper_addr) const;
		word apply_AtlasDevIfVarGreaterEqual(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr, word p_var_operand_helper_addr) const;
		word apply_AtlasDevRandomVar(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr, word p_var_operand_helper_addr) const;
		word apply_AtlasDevCopyVar(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr, word p_var_operand_helper_addr) const;

		word apply_AtlasDevShakeScreen(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevFadeOut(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevFadeIn(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevSetMusic(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevPlaySFX(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevIfMusic(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;

		word apply_AtlasDevShowSequentialMessages(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevShowNumberInMessage(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevShowChoiceToVar(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevClearPortrait(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevEntitySayMessage(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevShowMessageFromVar(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevHideTextbox(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevSetPortrait(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevOpenTextbox(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevCloseDialogue(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevIfEntityCountAtLeast(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevCountActiveEntities(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevFindEntity(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevFreezeEntities(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevResumeEntities(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevIfBossPresent(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevIfEntityTypePresent(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevIfEntitySlotActive(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevIfEntityHidden(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevSetEntityHidden(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevSetEntityHealth(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevDamageEntity(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevHealEntity(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevSetEntityInvincible(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevFaceEntityToPlayer(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevKnockbackEntity(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevSetEntityBehavior(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevSetEntitySpeed(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevSetEntityFacing(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevEntityFieldToVar(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevDrawVarNumber(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevGetLocationToVars(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevGetPlayerPositionToVars(const fe::Config& p_config, std::vector<byte>& p_rom,
			word cpu_addr, word helper_get_player_block_pos_addr) const;
		word apply_AtlasDevVarBitOp(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr, word p_var_operand_helper_addr) const;
		word apply_AtlasDevVarShift(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr, word p_var_operand_helper_addr) const;
		word apply_AtlasDevClampVar(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr, word p_var_operand_helper_addr) const;
		word apply_AtlasDevIfVarMask(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr, word p_var_operand_helper_addr) const;
		word apply_AtlasDevIfPlayerFacing(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevIfPlayerClimbing(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevIfPlayerGrounded(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevIfPlayerAttacking(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevIfPlayerInvincible(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevIfPlayerDead(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevIfSelectedWeapon(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevIfSelectedMagic(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevIfSelectedItem(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevIfEquippedItem(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevEquipItem(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevRemoveAllItems(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevUseSelectedItem(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevIfInventoryFull(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevClearCarriedInventory(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevDamagePlayer(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevSetInvincibilityFrames(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevKnockbackPlayer(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevForceJump(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevSetPlayerVelocity(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevAttack(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevWaitFrames(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevWaitForButtonPress(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevIfButtonHeld(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevIfButtonPressed(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevSetFacing(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevSetPlayerPosition(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevOpenWindow(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevShowIcon(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevCloseWindow(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevLayText(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevOpenWindowAtEntity(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevRestoreRect(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevShowItemName(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevShowIconEx(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevClearText(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevLayTextAt(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevClearTextLine(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevLayTextLine(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevSetHealth(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevSetMana(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevFullHeal(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevFullMana(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevIfHealthBelow(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevIfHealthAtLeast(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevIfManaAtLeast(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevSetExperience(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevSetGold(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevIfGoldAtLeast(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevIfXPAtLeast(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevIfItemCount(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevSetPalette(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevRestorePalette(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevLoadBgPalette(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevLoadSpritePalette(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevFlashScreen(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevSetColorEmphasis(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevQueuePaletteFlush(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevWipeScreenStep(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevAnimateTiles(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevSetTextColor(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevSetAttrRect(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevPlaceChrTile(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevWarpToDoor(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevWarpAreaScreenPos(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevSpawnEntity(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevDissolveEntity(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevSetEntityPosition(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevSetEntityScript(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevSetEntityBScript(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevIfEntityInRange(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevDropItem(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevDespawnEntity(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevDespawnAllEntities(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevSetMetatile(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevSetScreenEvent(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevApplyEffect(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevIfEffectActive(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevGetEffectTime(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevClearTimedEffect(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevClearTimedEffects(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevRepeat(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr, word p_var_operand_helper_addr) const;
		word apply_AtlasDevSwitch(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr, word p_var_operand_helper_addr) const;
		word apply_AtlasDevSwapVar(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr, word p_var_operand_helper_addr) const;
		word apply_AtlasDevIfRandomChance(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevPeekToVar(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevFrameCountToVar(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevReadFlagToVar(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr, word flag_decode_helper_addr, word bitmask_table_addr) const;
		word apply_AtlasDevWriteVarToMetatile(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevShowInventoryMenu(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevShowMessageTimed(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevSayText(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr, word stream_text_helper_addr) const;
		word apply_AtlasDevSayWord(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr, word stream_text_helper_addr) const;
		word apply_AtlasDevMsgWaitDismiss(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_helper_StreamText(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevPanCamera(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevPanCameraEx(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_helper_WalkAllowed(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_helper_WalkTick(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevWalkTo(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
			const klib::Parameters& p_params, word walk_allowed_addr, word walk_tick_addr) const;
		word apply_AtlasDevEntityWalkTo(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
			const klib::Parameters& p_params, word walk_allowed_addr, word walk_tick_addr) const;
		word install_walk_gate(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
			const klib::Parameters& p_params);
		word apply_AtlasDevCastSpell(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevIfMagicActive(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevClearVisibleMagic(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevSpawnMagicAt(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevCastSpellFromEntity(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevSetMagicPosition(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevSetMagicFacing(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevArmRole(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_AtlasDevDayNight(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		void emit_arm_role_tail(const fe::Config& p_config, klib::Asm6502& p_code) const;

		// shared helpers for the script action library
		word apply_helper_DecodeScriptFlag(const fe::Config& p_config, std::vector<byte>& p_rom,
			word cpu_addr) const;
		word apply_helper_DecodeQuestFlag(const fe::Config& p_config, std::vector<byte>& p_rom,
			word cpu_addr) const;
		word apply_helper_IfAEquals(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_helper_IfABetween(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_helper_GetPlayerBlockPos(std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_helper_LoadWord(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr) const;
		word apply_SpriteTypeHelper(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr, bool p_sram);

		bool requires_any(const std::vector<fh::ScriptLibraryEntry>& p_entries, const std::set<HackLib>& p_required) const;

		// other hacks
		word install_hack_clear_flag_memory(const fe::Config& p_config, std::vector<byte>& p_rom) const;
		void install_static_hack_flags_to_sram(const fe::Config& p_config, std::vector<byte>& p_rom) const;

		// tilemap change hacks
		word install_hack_tm_flag_helper(std::vector<byte>& p_rom, byte p_bank, word p_cpu_addr,
			word p_table_addr) const;
		word install_hack_tm_tilemap_changer(const fe::Config& p_config, std::vector<byte>& p_rom, byte p_bank, word p_cpu_addr) const;
		word install_hack_tm_descriptor_handler(std::vector<byte>& p_rom, byte p_bank, word p_cpu_addr,
			word flag_helper_cpu_addr, word tm_changer_cpu_addr, bool p_multi_flags) const;
		word install_hack_tm_lookup(std::vector<byte>& p_rom, byte p_bank, word p_cpu_addr,
			word descriptor_handler_cpu_addr, word data_table_start_cpu_addr) const;

		word install_hack_tm_event_handler(const fe::Config& p_config, std::vector<byte>& p_rom,
			byte tm_lookup_bank, word tm_lookup_cpu_addr) const;
		word install_script_variable_reset(const fe::Config& p_config, std::vector<byte>& p_rom,
			word cpu_addr, bool p_clear_composed_line) const;
		word apply_helper_LoadVarOperands(const fe::Config& p_config, std::vector<byte>& p_rom,
			word cpu_addr) const;

		// general hack library implementations
		// bank 15 general hacks
		word install_KillSwitch(const fe::Config& p_config, std::vector<byte>& p_rom, byte p_bank, word cpu_addr,
			const fh::GeneralHack& p_hack);
		word install_SameWorldTransPal2Mus(const fe::Config& p_config, std::vector<byte>& p_rom, byte p_bank, word cpu_addr,
			const fh::GeneralHack& p_hack, bool p_stage_door_hack_installed = true);
		word install_OtherWorldTransPal2Mus(const fe::Config& p_config, std::vector<byte>& p_rom,
			word cpu_addr, const fh::GeneralHack& p_hack);
		word install_FogRules(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack& p_hack);
		word install_DynamicTilesets(const fe::Config& p_config, std::vector<byte>& p_rom, byte p_bank,
			word cpu_addr, const fh::GeneralHack& p_hack, const fe::Game* p_game);
		word install_ItemPickupScripts(const fe::Config& p_config, std::vector<byte>& p_rom,
			word cpu_addr, const fh::GeneralHack& p_hack);
		void install_PoisonPickup(const fe::Config& p_config, std::vector<byte>& p_rom,
			const fh::GeneralHack& p_hack) const;
		word install_TextSpeed(const fe::Config& p_config, std::vector<byte>& p_rom,
			word cpu_addr, const fh::GeneralHack& p_hack);
		void install_SRAM(const fe::Config& p_config, std::vector<byte>& p_rom,
			const fh::GeneralHack& p_hack) const;
		static word get_SRAM_savefile_end_addr(void);
		void install_BugFixes(const fe::Config& p_config, std::vector<byte>& p_rom,
			const fh::GeneralHack& p_hack) const;
		word install_ItemScripts(const fe::Config& p_config, std::vector<byte>& p_rom,
			word cpu_addr, const fh::GeneralHack& p_hack);
		word install_PermaDoors(const fe::Config& p_config, std::vector<byte>& p_rom,
			word cpu_addr, const fh::GeneralHack& p_hack, const fe::Game* p_game);
		word install_FlagDoorRequirements(const fe::Config& p_config, std::vector<byte>& p_rom,
			word cpu_addr, const fh::GeneralHack& p_hack);
		word install_BuildingScreenConfig(const fe::Config& p_config, std::vector<byte>& p_rom,
			word cpu_addr, const fh::GeneralHack& p_hack, const fe::Game* p_game = nullptr);
		word install_BankedStrings(const fe::Config& p_config, std::vector<byte>& p_rom,
			word cpu_addr, bool p_sram, bool p_copy_bank);
		word install_Misc(const fe::Config& p_config, std::vector<byte>& p_rom,
			word cpu_addr, const fh::GeneralHack& p_hack);
		word install_StageDoorDirection(const fe::Config& p_config, std::vector<byte>& p_rom,
			word cpu_addr, const fh::GeneralHack& p_hack, const fe::Game* p_game = nullptr);
		void install_PushBlockScript(const fe::Config& p_config, std::vector<byte>& p_rom,
			const fh::GeneralHack& p_hack) const;
		// bank 14 general hacks
		word install_FastStart(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack& p_hack);
		word install_QuestFlagItemDrops(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack& p_hack);
		word install_BossLockedItems(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack& p_hack);
		word install_ConditionalScript(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack& p_hack);
		word install_OintmentFix(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack& p_hack);
		word install_EnemyScripts(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack& p_hack);
		word install_WeaponIndoors(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack& p_hack);
		word install_ItemSpriteBehavior(const fe::Config& p_config, std::vector<byte>& p_rom,
			byte p_bank, word cpu_addr, const fh::GeneralHack& p_hack);
		word install_ItemSpriteBehavior_Bank12Helpers(const fe::Config& p_config, std::vector<byte>& p_rom,
			word cpu_addr, const fh::GeneralHack& p_hack);
		word install_ManaBurn(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack& p_hack);
		word install_MagicResistance(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack& p_hack);
		// bank 15
		word install_AtlasDevFrameScheduler(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&) const;
		word install_AtlasDevDayNightCycle(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&) const;
		word install_AtlasDevInfectedTint(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&) const;
		word install_AtlasDevTimeOfDay(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&) const;
		word install_AtlasDevJumpControl(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&);
		word install_AtlasDevSpriteSpeed(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack& p_hack);
		word install_AtlasDevPpuDrainUnroll(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack& p_hack);
		word install_AtlasDevQueueLess(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack& p_hack);
		word install_AtlasDevPreventTextbox(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack& p_hack);
		word install_AtlasDevLadderControl(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack& p_hack);
		word install_AtlasDevSmartKeys(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack& p_hack) const;
		word install_AtlasDevEnemyHud(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack& p_hack);
		word install_AtlasDevEnemyStats(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack& p_hack) const;
		word install_AtlasDevCombatFeel(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack& p_hack);
		word install_AtlasDevSmartMattock(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&);
		word install_AtlasDevFallControl(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&);
		word install_AtlasDevLadderCrown(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&, bool jump_buffer);
		word install_AtlasDevRunControl(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&);
		word install_AtlasDevDwarfControl(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&, bool p_wolfman);
		word install_AtlasDevScreenTransition(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&) const;
		word install_AtlasDevFastBlink(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&);
		word install_AtlasDevItemTimers(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&);
		word install_AtlasDevLandingTuck(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&);
		word install_AtlasDevMaskmanControl(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&) const;
		word install_AtlasDevHornetControl(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&) const;
		word install_AtlasDevYuinaruControl(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&) const;
		word install_AtlasDevBihorudaControl(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&) const;
		word install_AtlasDevYareekaControl(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&) const;
		word install_AtlasDevRipasheikuControl(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&) const;
		word install_AtlasDevNagaControl(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&) const;
		word install_AtlasDevPakukameControl(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&) const;
		word install_AtlasDevSugataControl(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&) const;
		word install_AtlasDevGiantBeesControl(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&) const;
		word install_AtlasDevZorugeriruControl(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&) const;
		word install_AtlasDevNecronAidesControl(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&) const;
		word install_AtlasDevIshiisuControl(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&) const;
		word install_AtlasDevTamazutsuControl(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&) const;
		word install_AtlasDevBorabohraControl(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&) const;
		word install_AtlasDevMagmanControl(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&) const;
		word install_AtlasDevKingGrieveControl(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&) const;
		word install_AtlasDevNashControl(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&) const;
		word install_AtlasDevExecutionHoodControl(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&) const;
		word install_AtlasDevShadowEuraControl(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&);
		word install_AtlasDevVerticalScroll(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack&);
		word install_AtlasDevFaxOptions(const fe::Config& p_config, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack& p_hack);
		word install_AtlasDevWindowFrame(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack& p_hack) const;
		word install_AtlasDevItemBonus(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack& p_hack);
		word install_AtlasDevFlickerShare(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack& p_hack);
		word install_AtlasDevShieldFront(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack& p_hack);
		word install_AtlasDevLargeGolds(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack& p_hack);
		word install_AtlasDevTriggerLayer(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack& p_hack, const fe::Game* p_game);
		word install_AtlasDevNewGameWarp(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack& p_hack, const fe::Game* p_game);
		word install_AtlasDevDebugPages(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack& p_hack);
		word install_AtlasDevGhostTrail(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack& p_hack);
		word install_AtlasDevTownsfolkPanic(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack& p_hack);
		word install_AtlasDevBloodcasting(const fe::Config&, std::vector<byte>& p_rom, word cpu_addr,
			const fh::GeneralHack& p_hack);
		// bank 12 general hacks
		word install_AtlasDevStatusWard(const fe::Config&, std::vector<byte>&, word, const fh::GeneralHack&) const;
		word install_FlexibleItems(const fe::Config& p_config, std::vector<byte>& p_rom, byte p_bank, word cpu_addr,
			const fh::GeneralHack& p_hack);
		word install_ExtraTitleScreenChr(const fe::Config& p_config, std::vector<byte>& p_rom,
			word cpu_addr, const fh::GeneralHack& p_hack);
		// secondary orchestrator for installing runtimes for opcodes in other banks
		word install_script_runtime_dependencies(const fe::Config& p_config, std::vector<byte>& p_rom,
			byte p_bank, word cpu_addr);

		// util
		word get_next_cpu_addr(word cpu_addr, std::size_t hack_size, std::size_t max_addr = 0xc000) const;
		std::vector<word> read_script_opcode_addrs(const std::vector<byte>& p_rom, std::size_t p_opcode_count) const;
		std::size_t write_script_opcode_table(std::vector<byte>& p_rom, word cpu_addr,
			const std::vector<word>& p_jump_table) const;
		std::vector<word> read_screen_event_handler_addrs(const fe::Config& p_config, const std::vector<byte>& p_rom) const;
		std::size_t detect_screen_event_handler_count(const fe::Config& p_config, const std::vector<byte>& p_rom) const;
		void validate_script_opcode_params(const ScriptLibraryEntry& p_entry) const;

	public:
		HackManager(void);
		bool is_combined_build(void) const;
		static HackManager create(const fe::Config& p_config, const std::vector<byte>& p_rom,
			bool p_combined_build = false);
		void init_sram_state(const fe::Config& p_config, bool p_mmc3 = false);
		// reserves p_size bytes at the top of sram that no sram code may use
		word reserve_sram_top(std::size_t p_size);
		void set_project_hacks(const std::vector<GeneralHack>& p_hacks) { m_project_hacks = p_hacks; }
		bool requires_script_runtime(byte p_bank) const;

		// relocatable placement
		HackPlacement place_hack(const fe::Config& p_config, const std::vector<byte>& p_rom,
			const klib::Parameters& p_hack, const std::string& p_name, word cpu_addr, std::size_t p_size,
			std::size_t p_far_entries = 1, byte p_default_bank = 15) const;
		word install_placed(std::vector<byte>& p_rom, klib::Asm6502& p_code, const HackPlacement& p_place,
			word cpu_addr, const std::string& p_name);
		word far_entry(const fe::Config& p_config, std::vector<byte>& p_rom, HackPlacement& p_place,
			word p_entry, word& cpu_addr, const std::string& p_name) const;
		word far_entry_nmi(std::vector<byte>& p_rom, HackPlacement& p_place, word p_entry, word& cpu_addr,
			const std::string& p_name) const;

		static void install_hack_sameworld_to_stage_doors(const fe::Config& p_config, std::vector<byte>& p_rom);
		static void install_hack_double_tileset(const fe::Config& p_config, std::vector<byte>& p_rom);
		static void install_hack_expanded_intro_outro_chr(const fe::Config& p_config, std::vector<byte>& p_rom);
		static void install_hack_expanded_palettes(const fe::Config& p_config, std::vector<byte>& p_rom);
		std::size_t apply_tilemap_change_subsystem(const fe::Config& p_config, std::vector<byte>& p_rom,
			const fh::TilemapChanges& tm_changes, std::optional<word> p_flag_lookup_patch_addr = std::nullopt) const;
		std::size_t apply_script_library(const fe::Config& p_config, std::vector<byte>& p_rom,
			std::size_t p_file_offset, const std::vector<ScriptLibraryEntry>& p_lib,
			std::size_t p_base_opcode_count);
		std::size_t apply_script_library(const fe::Config& p_config, std::vector<byte>& p_rom,
			std::size_t p_file_offset, const std::vector<HackLib>& p_lib, std::size_t p_base_opcode_count);
		fh::GeneralHackUsage install_general_hacks(const fe::Config& p_config, std::vector<byte>& p_rom, byte p_bank,
			std::size_t p_cpu_addr_start, std::size_t p_cpu_addr_end, const std::vector<GeneralHack>& p_hacks,
			const fe::Game* p_game = nullptr);
		static void install_hack_surom_expansion(const fe::Config& p_config, std::vector<byte>& p_rom);
		static void install_hack_mmc3_and_expand(const fe::Config& p_config, std::vector<byte>& p_rom);

		// general hack lookup
		const std::vector<GeneralHack>& get_project_hacks(void) const;
		bool has_project_hack(GeneralHackLib p_type) const;
		// custom opcode lookup
		const std::vector<ScriptLibraryEntry>& get_installed_script_opcodes(void) const;
		bool has_script_opcode(HackLib p_type) const;

		// general state helpers
		void set_shared_address(const std::string& p_addr_id, word p_addr, bool p_throw_if_exists = true);
		word get_shared_address(const std::string& p_addr_id) const;
		std::optional<word> get_shared_address_or_null(const std::string& p_addr_id) const;
		bool has_shared_address(const std::string& p_addr_id) const;

		// fixup helpers
		void register_address_fixup(const std::string& p_name, std::size_t p_offset);
		void resolve_address_fixups(const std::string& p_name, std::vector<byte>& p_rom, word p_addr);
		void verify_address_fixups(void) const;

		// boolean condition helpers
		void require_runtime(const std::string& p_name);
		bool requires_runtime(const std::string& p_name) const;

		// util
		void verify_combined_build(const std::string& p_txt) const;
		static word cfg_word(const fe::Config& p_config, const std::string& p_id);
		static byte cfg_byte(const fe::Config& p_config, const std::string& p_id);
	};

}

namespace magic_enum::customize {

	template<>
	struct enum_range<fh::HackLib> {
		static constexpr int min = 0;
		static constexpr int max = static_cast<int>(fh::HackLib::Count) - 1;
	};

}

#endif
