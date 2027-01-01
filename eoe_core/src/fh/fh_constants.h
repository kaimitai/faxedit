#ifndef FH_CONSTANTS_H
#define FH_CONSTANTS_H

#include <cstddef>

using byte = unsigned char;
using word = uint16_t;

namespace fh {

	namespace ROM {

		// bank 5 addresses
		constexpr word thunk_SoundEffects_HandleOnInterrupt{ 0x8003 };
		constexpr word thunk_Music_HandleOnInterrupt{ 0x8009 };

		// bank 12 addresses
		constexpr word TextBox_RectRecompute{ 0x81c0 };
		constexpr word IScripts_PositionAndFillPlaceholderText{ 0x81e8 };
		constexpr word DEADCODE_TextBox_ClosePortrait{ 0x8225 };
		constexpr word IScripts_Begin{ 0x8242 };
		constexpr word IScripts_JumpTable_Ref_U{ 0x8273 };
		constexpr word IScripts_JumpTable_Ref_L{ 0x8277 };
		constexpr word IScripts_JumpTable_OriginalLocation{ 0x827b };
		constexpr word TextBox_OpenForNPC{ 0x81e2 };
		constexpr word TextBox_Close{ 0x81fb };
		constexpr word TextBox_OpenForPortrait{ 0x821f };
		constexpr word TextBox_ClearForPortraitAndText{ 0x822b };
		constexpr word IScripts_MessageFinish{ 0x82b4 };
		// JP diverges from US/EU at [$0c:$8302] (delta +3)
		// JP diverges further from US/EU at [$0c:$8701-$8b5f] (delta +37)
		// JP diverges further from US/EU at [$0c:$8b5f-$95e9] (delta +1004)

		constexpr word Menu_WaitInput{ 0x84ed };
		constexpr word Portrait_Pump{ 0x87b0 };
		constexpr word ItemNameDraw{ 0x8c36 };
		constexpr word IconDraw{ 0x8c58 };
		constexpr word OpenWindowDraw{ 0x8ef1 };
		constexpr word WindowClose{ 0x9002 };
		// EU diverges from US at [$0c:$95e9-$992a] (delta +44)
		constexpr word TextGridLay{ 0x9910 };
		constexpr word Text_ContinueGate{ 0x9956 }; // ID_ROM_TEXT_CONTINUEGATE
		constexpr word IScripts_RootPointerLo{ 0x9f6b };
		constexpr word IScripts_RootPointerHi{ 0xa003 };

		constexpr word GameLoop_RunScreenEventHandlers{ 0xef4b };

		// bank 14 addresses
		constexpr word Player_HitEnemyWithMagic_CheckMagicType{ 0x81d5 };
		constexpr word Player_HitEnemyWithMagic_NotDeluge{ 0x81d9 };
		constexpr word Player_HitEnemyWithMagic_ReduceEnemyHP{ 0x81fd };
		constexpr word Sprites_UpdateAll{ 0x8000 };
		constexpr word HitEnemyWithMagic_JMP_BossDeath{ 0x8227 };
		constexpr word HitEnemyWithMagic_JMP_EnemyDeath{ 0x822a };
		constexpr word Sprite_CalcDistanceXToPlayer{ 0x82f8 };
		constexpr word Sprite_CalcDistanceYToPlayer{ 0x831b };
		constexpr word Sprites_CalcHorizSpriteMovement{ 0x83c1 };
		constexpr word Sprites_CalcVerticalSpriteMovement{ 0x83d1 };
		// triangle wave of A, peak $ff>>Y; Y=0 leaves A as it is
		constexpr word Sprites_CalcYFromGravity{ 0x83e1 };
		constexpr word Sprite_MoveHorizAndTurnAroundIfNeeded{ 0x8419 };
		constexpr word Sprite_MoveVertAndFlipIfNeeded{ 0x8564 };
		constexpr word Sprite_CalculateNewVertPos{ 0x85ca };
		constexpr word Player_CheckShieldHitByMagic{ 0x877c };
		constexpr word PendantBugBNE{ 0x8879 };
		constexpr word HitEnemyWithWeapon_JMP_BossDeath{ 0x88c0 };
		constexpr word HitEnemyWithWeapon_JMP_EnemyDeath{ 0x88c3 };
		constexpr word Player_HandleTouchItem_JSR_Player_PickUp{ 0x88fe };
		constexpr word Player_CheckHandlePressUpOnNPC_STA_CurrentSprite_Value{ 0x8988 };
		constexpr word Player_HandleTouchTrigger_STA_CurrentSprite_Value{ 0x89f2 };
		constexpr word Player_ApplyDamage_JMP_ReduceHP{ 0x8ad4 };
		constexpr word SPRITE_GETBOUNDS_MASKMAN{ 0x8a75 };
		constexpr word Player_ApplyDamage_LDA_Damage{ 0x8a7c };
		constexpr word Sprite_CheckHitByCastMagic_LoadHitBehavior{ 0x8b3f };
		constexpr word CAST_MAGIC_HIT_BEHAVIORS{ 0x8b7d };
		constexpr word SpriteBehavior_ShadowEura_SetMusic{ 0xa003 };
		constexpr word SpriteBehavior_MattockDroppedFromRipasheiku_LDA_Quests{ 0xa3f4 };
		constexpr word SpriteBehavior_BattleSuit_CheckForBosses{ 0xa379 };
		constexpr word SpriteBehavior_BattleHelmet_CheckForBosses{ 0xa3a9 };
		constexpr word Sprites_RemoveAll{ 0xa3b4 };
		constexpr word SpriteBehavior_DragonSlayer_CheckForBosses{ 0xa3e4 };
		constexpr word SpriteBehavior_QMattock_CheckForBosses{ 0xa408 };
		constexpr word SpriteBehavior_WingBootsDroppedByZorugeriru_LDA_Quests{ 0xa418 };
		constexpr word SpriteBehavior_QWingBoots_CheckForBosses{ 0xa42c };
		constexpr word SpriteBehavior_BlackOnyx_CheckForBosses{ 0xa450 };
		constexpr word SpriteBehavior_Pendant_CheckForBosses{ 0xa474 };
		constexpr word Sprites_MaybeResetPhaseAndEnable{ 0xa51b };
		constexpr word Sprite_Remove{ 0xa523 };
		constexpr word Screen_Is3Of4Visits{ 0xa529 };
		constexpr word Sprites_HasAnyEnemyOnScreen{ 0xa53c };
		constexpr word SpriteBehaviorPtrTable{ 0xa5e7 };
		constexpr word Sprite_IsBehaviorPendingReady{ 0xa885 };
		constexpr word Sprite_SetBehaviorNotReady{ 0xa88b };
		constexpr word Sprite_HideSprite{ 0xa8bf };
		constexpr word Sprite_SetVisible{ 0xa8ce };
		constexpr word SpriteBehavior_FlashDamage_HP{ 0xab59 };
		constexpr word SpriteBehavior_FlashDamage_JSR_ReduceHP{ 0xab5d };
		constexpr word BossDeath_ClearSprite{ 0xabb2 };
		constexpr word EnemyDeath_ClearSprite{ 0xabe8 };
		constexpr word Sprite_ShowBossDeath{ 0xabec };
		constexpr word Sprite_ShowEnemyDeathByWeapon{ 0xabf1 };
		constexpr word Sprite_ShowNormalEnemyDeathByMagic{ 0xabf6 };
		constexpr word Sprite_SetDeathState_JMP_Sprite_SetBehaviorNotReady{ 0xac1e };
		// past the hourglass check
		constexpr word Sprites_UpdateBehavior_LDX_CurrentSpriteIndex{ 0xa679 };
		constexpr word BscriptPtrTable{ 0xad2d };
		constexpr word SpriteBoundingBoxTable{ 0xb273 };
		constexpr word SpriteTypeTable{ 0xb544 };
		constexpr word SpriteDamageTable{ 0xb6d7 };
		constexpr word PlayerDeath_ResetSelectedItemState_STA_CurrentShield{ 0xb7cc };
		constexpr word Player_DrawWeapon{ 0xb7d6 };
		constexpr word Maybe_Player_CalcAnimFrame{ 0xb927 };
		constexpr word Player_DrawShield{ 0xb982 };

		// bank 15 addresses
		constexpr word Screen_ClearSprites{ 0xc130 };
		constexpr word Screen_LoadSpriteInfo{ 0xc1b4 };
		constexpr word GameLoop_CheckUseCurrentItem_BNE_Return{ 0xc47c };
		constexpr word GameLoop_CheckUseCurrentItem_LDA_Pressed{ 0xc484 };
		constexpr word GameLoop_CheckUseCurrentItem_LDA_Item{ 0xc48b };
		constexpr word Player_ClearSelectedItem{ 0xc4bf };
		constexpr word UseElixir{ 0xc4ca };
		constexpr word UseItem_JumpTable{ 0xc49d };
		constexpr word UseRedPotion_ClearItem{ 0xc53b };
		constexpr word UseWingBoots_ClearItem{ 0xc581 };
		constexpr word UseHourGlass_ClearItem{ 0xc5d0 };
		constexpr word UseHourGlass_PlayMusic{ 0xc5e6 };
		constexpr word Player_UseMattock{ 0xc616 };
		constexpr word UseMattock_ClearItem{ 0xc64c };
		constexpr word Game_ClearTimedItems{ 0xc6af };
		constexpr word Player_PickUpWingBootsWithQuest{ 0xc6d0 };
		constexpr word Player_PickUpBattleSuit_WeaponsCountBug{ 0xc6f8 };
		constexpr word Player_PickUpDragonSlayer_ArmoursCountBug{ 0xc738 };
		constexpr word Player_PickUpMattockWithQuest{ 0xc74a };
		constexpr word Player_PickUp{ 0xc764 };
		constexpr word Player_PickUpGlove_AddXP{ 0xc7e1 };
		constexpr word Player_PickUpPoison{ 0xc83c };
		constexpr word Player_PickUpPoison_DamageSoundIndex{ 0xc845 };
		constexpr word Player_PickUpPoison_ReduceHP{ 0xc85d };
		constexpr word Player_PickUpOintment_AddXP{ 0xc88c };
		constexpr word Player_PickUpItem{ 0xc8cd };
		constexpr word Game_Init{ 0xc913 };
		constexpr word Game_Init_JSR_Game_InitMMCAndBank{ 0xc954 };
		constexpr word Game_Init_JSR_Game_InitScreenAndMusic{ Game_Init_JSR_Game_InitMMCAndBank + 3 };
		constexpr word OnInterrupt_UpdateAudio_LDA_Bank{ 0xc972 };
		constexpr word OnInterrupt{ 0xc999 };
		constexpr word OnInterrupt_UpdateAudioAndInput{ 0xc9b7 };
		constexpr word OnInterrupt_PopAndReturn{ 0xc9d0 };
		constexpr word OnInterrupt_UpdateInput{ 0xc9cb };
		constexpr word PPU_WaitForSprite0{ 0xca02 };

		constexpr word WaitForNextFrame{ 0xca25 };
		constexpr word WaitForInterrupt{ 0xca2e };

		// mmc3 replacement routines
		constexpr word MMC3_UpdateROMBank{ 0xcc1a };
		constexpr word MMC3_IRQHandler{ 0xcc42 };
		constexpr word MMC3_TemporaryBankSwitch{ 0xcc85 };
		constexpr word MMC3_SetR6{ 0xcc8f };
		constexpr word MMC3_SetR7{ 0xcc98 };
		constexpr word MMC3_RestoreMapperState{ 0xcca1 };
		constexpr word MMC3_UpdateAudio{ 0xccbd };
		constexpr word MMC3_NMIEntry{ 0xccc9 };
		constexpr word MMC3_SetupHUDIRQ{ 0xcccf };

		// player x per pan direction while the full-width pan runs
		constexpr word PanParkedXTable{ 0xd1e7 };
		// advances the armed horizontal pan by one pixel
		constexpr word Screen_StepPan{ 0xd2e7 };
		constexpr word Game_InitScreenAndMusic{ 0xca78 };
		constexpr word PPU_WaitUntilFlushed{ 0xcaf7 };
		constexpr word Screen_ResetForGamePlay{ 0xcb17 };
		constexpr word Screen_ResetSpritesForGamePlay{ 0xcb47 };
		constexpr word Game_InitMMCAndBank{ 0xcbbf };
		constexpr word PPUBuffer_Draw{ 0xcf3c };
		// Waits until the PPU queue has room for up to $24 bytes.
		constexpr word PPUBuffer_WaitForCapacity{ 0xcfca };
		constexpr word PPUBuffer_HasCapacity{ 0xcfd0 };
		constexpr word PPUBuffer_WaitEmpty{ 0xcff4 };
		constexpr word PPUBuffer_DrawAll{ 0xcffb };
		constexpr word Sprites_FlipRanges{ 0xcba8 };
		constexpr word MMC1_UpdateROMBank_SerialWrite{ 0xcc21 };
		constexpr word MMC1_EnsurePRG{ 0xcc85 };
		constexpr word MMC1_EnsurePRG_fastPath{ 0xccd2 };
		constexpr word CurrentSprite_ResetPPUTileOffset{ 0xcd6f };
		constexpr word Sprites_LoadImageForCurrentSprite{ 0xcdb5 };
		constexpr word Area_LoadTiles{ 0xceb8 };
		constexpr word Area_LoadTiles_LDX_Bank{ 0xcee1 };
		constexpr word PPUQueueAppendHeader{ 0xcfdc };
		constexpr word Screen_CopyBgPaletteToShadow{ 0xd03b };
		// Stages the selected sprite palette and stores its index at $03d4.
		constexpr word Screen_CopySpritePaletteToShadow{ 0xd062 };
		constexpr word PPUBuffer_QueuePaletteUpload{ 0xd090 };
		constexpr word Screen_SetFadePalette{ 0xd0ad };
		constexpr word Sound_PlayEffect{ 0xd0e4 };
		constexpr word Area_LoadScrollData{ 0xd127 };
		constexpr word Screen_LoadBlockDataVert{ 0xd3ba };
		constexpr word SET_BLOCKS_TILEMAP_OFFSETS_L{ 0xd4cf };
		constexpr word SET_BLOCKS_TILEMAP_OFFSETS_U{ 0xd4d1 };
		// item menu effect tails: clear the selection, use sound, effect, return.
		// same address in us, us rev a, eu and jp
		constexpr word UseRedPotionEffect{ 0xc53b };
		constexpr word UseWingBootsEffect{ 0xc581 };
		constexpr word UseHourGlassEffect{ 0xc5d0 };
		constexpr word UseHourGlass_HalveHP{ 0xc5d8 };
		// the hurt pipeline's HP step: 16-bit subtract from the damage cells,
		// clamp, HUD bar, Elixir or death latch. same address in every region
		constexpr word Player_ReduceHP{ 0xc08e };
		constexpr word UI_DrawPlayerHP{ 0xc0bd };
		constexpr word PaletteAttributeLoad_LDX_Bank{ 0xd040 };
		constexpr word PaletteAttributeLoad_LDA_Index{ 0xd045 };
		constexpr word PaletteDataLoad_LDX_Bank{ 0xd078 };
		constexpr word PaletteFadeOut_LDX_Bank{ 0xd0be };
		constexpr word Area_SetBlocks{ 0xd7c5 };
		constexpr word Area_SetBlockAtPosition{ 0xd7b0 };
		constexpr word EntityAllocate{ 0xc205 };
		constexpr word EntityChrPass{ 0xc28d };
		constexpr word Player_HandleDeath_JSR_ResetSelectedItemState{ 0xd91c };
		constexpr word Player_HandleDeath_PlayMusic{ 0xd988 };
		constexpr word Player_HandleDeath_InitGoldXP{ 0xd99a };
		constexpr word Player_HandleDeath_Respawn{ 0xd9a0 };
		constexpr word Game_InitStateForStartScreen_STA_CurrentStage{ 0xda71 };
		constexpr word Game_SetupNewArea_JSR_Screen_ResetForGamePlay{ 0xdad3 };
		constexpr word Game_SetupAndLoadOutsideArea{ 0xdadc };
		constexpr word Player_Spawn{ 0xdb0a };
		constexpr word Player_Spawn_LDA_Quests{ 0xdb12 };
		constexpr word Game_Start{ 0xdb26 };
		constexpr word Game_Start_JSR_Game_LoadFirstLevel{ 0xdb2c };
		constexpr word Start_Mana{ 0xdb30 };
		constexpr word Game_Start_ClearXP_Hi{ 0xdb39 };
		constexpr word Game_UpdateForScroll{ 0xdd0f };
		constexpr word Screen_Load{ 0xdd46 };
		constexpr word Game_SpawnInTemple_LDA_OutsidePalette{ 0xdd84 };
		constexpr word Game_SpawnInTemple_LDA_OutsideMusic{ 0xdd8a };
		constexpr word Game_SpawnInTemple_LDA_Palette{ 0xdd90 };
		constexpr word Game_SpawnInTemple_SetFacing{ 0xdda6 };
		constexpr word EndGameScreen{ 0xddde };
		constexpr word EndGameMusic{ 0xdde5 };
		constexpr word EndGamePosition{ 0xddea };
		constexpr word EndGamePalette{ 0xddee };
		constexpr word EndGameTileset{ 0xddf9 };
		constexpr word EndGame_SetFacing{ 0xddfd };
		constexpr word Game_EnterBuilding_STA_ActiveWeapon{ 0xde08 };
		constexpr word Game_EnterBuilding_JSR_Area_LoadTiles{ 0xde53 };
		constexpr word Game_ExitBuilding_JSR_Area_LoadTiles{ 0xde92 };
		constexpr word Game_LoadFirstLevel{ 0xdea7 };
		constexpr word Start_Health{ 0xdeaf };
		constexpr word Game_LoadFirstLevel_JSR_Area_LoadTiles{ 0xded7 };
		constexpr word Game_LoadCurrentArea_JSR_Area_LoadTiles{ 0xdf1a };
		constexpr word Game_EnterAreaHandler{ 0xdf64 };
		constexpr word Game_EnterAreaHandler_JSR_Area_LoadTiles{ 0xdf8e };
		constexpr word Game_LoadCurrentArea_LoadPalette{ 0xdf1d };
		constexpr word Game_LoadCurrentArea_LDX_Stage{ 0xdf22 };
		constexpr word Fog_OnTick_CMP_02{ 0xdfc7 };
		constexpr word GameLoop_CheckShowPlayerMenu{ 0xe016 };
		constexpr word GameLoop_CheckPauseGame_JSR_Sprites_FlipRanges{ 0xe039 };
		constexpr word Player_SetInitialState{ 0xe0aa };
		constexpr word Player_SetInitialState_SetFlags{ 0xe0bc };
		constexpr word GameLoop_UpdatePlayer{ 0xe0ca };
		constexpr word Player_HandleIFrames{ 0xe0e8 };
		constexpr word Player_CheckHandleAttack_JSR_IsClimbing{ 0xe107 };
		constexpr word Player_CheckHandleAttack_BCS_Climbing{ 0xe10a };
		constexpr word Player_TryMoveRight{ 0xe1cf };
		constexpr word Player_TryMoveRight_JMP_RTS{ 0xe1fb };
		constexpr word Player_TryMoveRight_BCC_RTS{ 0xe202 };
		constexpr word Player_TryMoveRight_RTS{ 0xe21a };
		constexpr word Player_TryMoveRight_End{ 0xe21f };
		constexpr word Player_TryMoveLeft{ 0xe220 };
		constexpr word Player_SetStandardAcceleration{ 0xe27f };
		constexpr word Player_CheckHandleClimbDown{ 0xe349 };
		constexpr word Player_HandleVertLadderOrJump{ 0xe399 };
		constexpr word Player_GrabClimbLadderOrJump{ 0xe43a };
		constexpr word PLAYER_JUMP_CURVE{ 0xe4d6 };
		constexpr word Player_CheckHandleEnterDoor_LDX_pal2mus_slots{ 0xe54a };
		constexpr word Player_CheckHandleEnterDoor_enterScreen{ 0xe565 };
		constexpr word Player_EnterDoorToOutside_JMP_SetupArea{ 0xe5d7 };
		constexpr word EnterBuilding_SetFacing{ 0xe5a6 };
		constexpr word Player_CheckIfPassable{ 0xe6c8 };
		constexpr word Area_SetStateFromDoorDestination_STA_DoorReq{ 0xe84c };
		constexpr word Area_ConvertPixelsToBlockPos{ 0xe86c };
		constexpr word ScreenBuffer_IsBlockImpassable{ 0xe87c };
		constexpr word Area_GetBlockProperty{ 0xe8c6 };
		constexpr word BLOCK_PROPERTY_IMPASSABLE_MAP{ 0xe8d9 };
		constexpr word CheckPushBlock{ 0xe95d };
		constexpr word SwTransJmpSetupEnterScreen{ 0xea2c };
		constexpr word ExitBuilding_SetFacing{ 0xea50 };
		constexpr word OwTransJmpGameSetupNewArea{ 0xea91 };
		constexpr word Game_RunDoorRequirementHandler{ 0xeb2f };
		constexpr word Game_RunDoorRequirementHandler_BEQ_RTS{ 0xeb32 };
		constexpr word Game_RunDoorRequirementHandler_TAY{ 0xeb35 };
		constexpr word DOOR_REQUIREMENT_LOOKUP_FUNC_ADDRS{ 0xeb3f };
		constexpr word Game_UnlockDoorWithUsableItem{ 0xebd1 };
		constexpr word Game_UnlockDoorWithKey_afterUse{ 0xebd9 };
		constexpr word Game_UnlockDoorWithSoundEffect{ 0xebe1 };
		constexpr word Player_DrawBody{ 0xebee };
		constexpr word Player_GetBodySpriteFrameOffset{ 0xecac };
		constexpr word Player_IsClimbing{ 0xecf6 };
		constexpr word Player_SetWeapon_CMP_BuildingsWorldNo{ 0xedf0 };
		constexpr word GameLoop_RunScreenEventHandlers_CMP_06{ 0xef55 };
		constexpr word GameLoop_RunScreenEventHandlers_LDA_EventTable{ 0xef5a };
		constexpr word ScreenEvents_HandleBoss_PlayMusic{ 0xefab };
		constexpr word ScreenEvents_HandleFinalBossKilled_PlayMusic{ 0xefd9 };
		constexpr word Sprites_HasBoss{ 0xeff8 };
		constexpr word Sprite_SetPlayerAppearanceAddr{ 0xf039 };
		constexpr word Sprites_IncNextSpriteSlot{ 0xf228 };
		constexpr word Portrait_LoadTiles{ 0xf24d };
		constexpr word Portrait_Clear{ 0xf281 };
		constexpr word Messages_Load{ 0xf3f5 }; // ID_ROM_MESSAGES_LOAD
		constexpr word Text_ShowNextChar{ 0xf466 }; // ID_ROM_TEXTBOX_SHOWNEXTCHAR
		constexpr word TextGridRowQueue{ 0xf5d9 };
		constexpr word PPUAddressFromPos{ 0xf804 };
		constexpr word PPUAdvanceRow{ 0xf826 };
		constexpr word PPUQueuePayload{ 0xf845 };
		// One vanilla caller; inputs $ea/$eb tile position, $ec/$ed/$ee value,
		// Y digit count 1..7.  Emits through the buffered PPU queue.
		constexpr word Number_DrawAtPos{ 0xfa03 };
		constexpr word UI_DrawPlayerHPValue{ 0xfa75 };
		constexpr word Player_SetMP{ 0xfa85 };
		constexpr word Hud_DrawGold{ 0xf9e7 };
		constexpr word SpecialItemIdTable{ 0x9add };
		constexpr word SpecialItemMaskTable{ 0x8d52 };

		constexpr byte TransitionBank{ 0x0e };
		constexpr word EntityFacePlayerX{ 0x867b };
		constexpr word EntityWeaponDeathTail{ 0x889c };
		constexpr word Door_Dispatch{ 0xe533 };
		constexpr word Game_SetupEnterScreen{ 0xdaa0 };
		constexpr word Game_SetupNewArea{ 0xdacd };
		constexpr word Screen_PaletteFadeOut{ 0xda2f };
		constexpr word Door_MatchAtBlockPos{ 0xe7f5 };
		constexpr word Game_MainLoop{ 0xdb45 };
		constexpr word RegionAreaTable{ 0xdafe };
		constexpr word AreaPaletteTable{ 0xdf4c };

		constexpr word SameWorldDoor_JMP_Game_SetupEnterScreen{ 0xe565 };
		constexpr word SameWorldTransition_JMP_Game_SetupEnterScreen{ 0xea2c };
		constexpr word Game_SetupEnterScreen_JSR_Screen_Load{ 0xdaa3 };

		// AtlasDevFallControl: the fall block and the airborne input gate in
		// the bank-15 player handler (docs/fall-control.md in the Atlas repo).
		constexpr word Player_Fall_MarkDescending{ 0xe3d1 };      // LDA $A4 / ORA #$04 / STA $A4
		constexpr word Player_Fall_Step{ 0xe3f5 };                // LDA $A1 / CLC / ADC #$08 / STA $A1
		constexpr word Player_Fall_AfterStep{ 0xe3fc };           // CMP #$C1 on the new $A1
		constexpr word Player_Input_AirborneGate{ 0xe182 };       // LDA $A4 / AND #$05 / BEQ $E197
		constexpr word Player_Input_Normal{ 0xe197 };             // the normal (and flight) input path
		constexpr word Player_Input_AirborneContinue{ 0xe188 };   // vanilla airborne continuation

		constexpr word InterruptVectorTable{ 0xfffa };
	}

	namespace RAM {
		constexpr byte ZP_Temp00{ 0x00 };
		constexpr byte ZP_Temp01{ 0x01 };
		constexpr byte ZP_Temp02{ 0x02 };
		constexpr byte ZP_Temp_Addr_L{ ZP_Temp02 };
		constexpr byte ZP_Temp03{ 0x03 };
		constexpr byte ZP_Temp_Addr_U{ ZP_Temp03 };
		constexpr byte ZP_Temp07{ 0x07 };
		constexpr byte ZP_Temp08{ 0x08 };
		constexpr byte ZP_PPU_ControlFlags{ 0x0a };
		// PPUMASK shadow copied to $2001 by the NMI.
		constexpr byte ZP_PPUMaskShadow{ 0x0b };
		constexpr byte ZP_PPU_ScrollX{ 0x0c };
		// Horizontal nametable page; bit 0 selects $23c0/$27c0 attributes.
		constexpr byte ZP_CameraNametableParity{ 0x0d };
		constexpr byte ZP_PanLoadCounter{ 0x45 };
		constexpr byte ZP_PanParkedX{ 0xb2 };
		constexpr byte ZP_FrameHandshake{ 0x10 };
		constexpr byte ZP_SavedPRGBank{ 0x11 };
		constexpr byte ZP_MMC1_ShiftSync{ 0x12 };
		constexpr byte ZP_Game_InterruptHandlersEnabled{ 0x13 };
		constexpr byte ZP_PauseInterruptCounter{ 0x14 };
		constexpr byte ZP_Joy1_ButtonMask{ 0x16 };
		constexpr byte ZP_Joy2_ButtonMask{ 0x17 };
		constexpr byte ZP_Joy1_PrevButtonMask{ 0x18 };
		constexpr byte ZP_Joy1_ChangedButtonMask{ 0x19 };
		// Free-running frame counter, incremented by the NMI.
		constexpr byte ZP_FrameCounter{ 0x1a };
		constexpr byte ZP_Sprites_StartSlotRange{ 0x1c };
		constexpr byte ZP_PPUBufferReadCursor{ 0x1f };
		// Offset the vanilla GetRandom ($ca6e) reads its next table byte at; any
		// value is a valid offset. Same byte in the US, US rev A, EU and JP ROMs.
		constexpr byte ZP_RandomOffset{ 0xda };
		// Producer cursor of the $0500 PPU command ring.  Producers seed X
		// from it, write payload bytes, and publish with one STX; the NMI
		// consumer compares it against the read cursor $1f.
		constexpr byte ZP_PPUBufferWriteCursor{ 0x20 };
		constexpr byte ZP_CurrentWorld{ 0x24 };
		constexpr byte ZP_Sprites_SpriteSlot{ 0x25 };
		constexpr byte ZP_MovingSpriteVisibility{ 0x26 };
		constexpr byte ZP_Arg_DrawSprite_PosY{ 0x28 };
		constexpr byte ZP_CurrentSprite_FlipMask{ 0x29 };
		// 7 unused bytes of zeropage (at least on US)
		constexpr byte ZP_2c{ 0x2c };
		constexpr byte ZP_2d{ 0x2d };
		constexpr byte ZP_2e{ 0x2e };
		constexpr byte ZP_2f{ 0x2f };
		constexpr byte ZP_30{ 0x30 };
		constexpr byte ZP_31{ 0x31 };
		constexpr byte ZP_32{ 0x32 };
		constexpr byte ZP_Sprites_PPUOffset{ 0x33 };
		constexpr byte ZP_Sprite_TileInfo_ReadAddr_L{ 0x3a };
		constexpr byte ZP_Sprite_TileInfo_ReadAddr_U{ 0x3b };
		constexpr byte ZP_Temp_Sprites_TileXOffset{ 0x42 };
		constexpr byte ZP_Screen_ScrollVertLoadCounter{ 0x44 };
		constexpr byte ZP_Screen_ScrollVertBlocks_PPUTileMapAddr_L{ 0x4e };
		constexpr byte ZP_Screen_ScrollVertBlocks_PPUTileMapAddr_U{ 0x4f };
		constexpr byte ZP_Screen_ScrollVertBlocks_PPUAttrAddr_L{ 0x52 };
		constexpr byte ZP_Screen_ScrollVertBlocks_PPUAttrAddr_U{ 0x53 };
		// 0 left, 1 right, 2 up, 3 down, $ff none
		constexpr byte ZP_Screen_ScrollDirection{ 0x54 };
		constexpr byte ZP_PPU_ScrollY{ 0x57 };
		constexpr byte ZP_PPU_ScrollScreenHoriz{ 0x59 };
		constexpr byte ZP_Sprites_Sprite0Mode{ 0x5a };
		constexpr byte ZP_PPU_ForceLowerPatternTables{ 0x5b };
		constexpr byte ZP_CurrentScreen{ 0x63 };
		constexpr byte ZP_DoorBlockPos{ 0x6a };
		constexpr byte ZP_Screen_ScrollLoadMode{ 0x6e };
		constexpr byte ZP_Screen_ScrollHandlersPending{ 0x73 };
		constexpr byte ZP_Screen_ScrollHorizBlocksLoaded{ 0x74 };
		constexpr byte ZP_Screen_MaybeUnused_0075{ 0x75 };
		constexpr byte ZP_Screen_ScrollHorizAttrsLoaded{ 0x76 };
		constexpr byte ZP_TilesIndex = 0x95;
		constexpr byte ZP_CurrentSprite_StartPPUTileOffset{ 0x9a };
		constexpr byte ZP_PlayerPosX_Frac{ 0x9d };
		constexpr byte ZP_PlayerPosX = 0x9e;
		constexpr byte ZP_Screen_Maybe_ScrollXCounter{ 0x9f };
		constexpr byte ZP_PlayerClimbFlySpeedModifier = 0xa0;
		constexpr byte ZP_PlayerPosY = 0xa1;
		constexpr byte ZP_PlayerMovementTick{ 0xa3 };
		constexpr byte ZP_PlayerPosArgX = 0xb5;
		constexpr byte ZP_PlayerPosArgY = 0xb6;
		constexpr byte ZP_BlockPushCounter{ 0xd7 };
		constexpr byte ZP_ScriptAddr{ 0xdb };
		constexpr byte ZP_ScriptAddrU{ 0xdc };
		constexpr byte ZP_ScriptOffset{ 0xdd };
		// the vanilla far call keeps a, x and y here while it switches banks, on
		// the US ROM; US rev A and EU keep them at $e2-$e4
		constexpr byte ZP_BankedCallSavedA{ 0xde };
		constexpr byte ZP_BankedCallSavedX{ 0xdf };
		constexpr byte ZP_BankedCallSavedY{ 0xe0 };
		constexpr byte ZP_e2{ 0xe2 };
		constexpr byte ZP_e3{ 0xe3 };
		constexpr byte ZP_e4{ 0xe4 };
		constexpr byte ZP_e5{ 0xe5 };
		constexpr byte ZP_e6{ 0xe6 };
		constexpr byte ZP_e7{ 0xe7 };
		// $e8/$e9 are PPUQueueAppendHeader's PPU address input (lo/hi);
		// $ea/$eb are PPUAddressFromPos' tile position input (x/y).
		constexpr byte ZP_e8{ 0xe8 };
		constexpr byte ZP_e9{ 0xe9 };
		constexpr byte ZP_ea{ 0xea };
		constexpr byte ZP_eb{ 0xeb };
		constexpr byte ZP_Temp_Int24_L{ 0xec };
		constexpr byte ZP_Temp_Int24_M{ 0xed };
		constexpr byte ZP_Temp_Int24_U{ 0xee };
		constexpr byte ZP_ef{ 0xef };
		constexpr byte ZP_MusicCurrent{ 0xfa };
		constexpr byte ZP_PlayerState{ 0xa4 };
		constexpr byte ZP_PlayerInvincibilityTimer{ 0xad };
		// player status bits: bit 1 = hurt/knockback
		constexpr byte ZP_PlayerStatus{ 0xa5 };
		// index into the 32-step jump curve
		constexpr byte ZP_PlayerJumpIndex{ 0xa6 };
		// horizontal speed, fraction then whole pixels per frame
		constexpr byte ZP_PlayerSpeedFraction{ 0xa9 };
		constexpr byte ZP_PlayerSpeed{ 0xaa };
		// the swing's two timers, zeroed when a swing starts
		constexpr byte ZP_PlayerAttackTimer{ 0xac };
		constexpr byte ZP_PlayerAttackPhase{ 0xae };
		constexpr byte ZP_Maybe_PlayerY_ForScroll{ 0xb3 };
		constexpr byte ZP_Screen_ScrollPlayerTransitionCounter{ 0xb4 };

		constexpr word CurrentROMBank{ 0x0100 };
		// IScripts_Begin stores the active root index here before opening the
		// textbox. Vanilla root $1f is reserved for the death dialogue.
		constexpr word CurrentIScriptRoot{ 0x0200 };
		constexpr word IScriptTextBoxContext{ 0x0201 };
		// the window OpenWindowDraw draws and WindowClose clears, in tiles;
		// WindowClose sets TextBox_Closed
		constexpr word TextBox_X{ 0x0208 };
		constexpr word TextBox_Y{ 0x0209 };
		constexpr word TextBox_Width{ 0x020a };
		constexpr word TextBox_Height{ 0x020b };
		constexpr word TextBox_Closed{ 0x020c };
		// The eight-slot entity arrays.  Every one of these is the game's own
		// RAM rather than space a hack must reserve: counting absolute
		// references in the vanilla PRG gives 72 for $02cc, 141 for $02dc and
		// 162 for $02e4, against zero for any address a hack invented.
		constexpr word EntitySlotActive{ 0x02cc };   // identity; bit 7 set = free
		constexpr word EntityOpsMode{ 0x02d4 };      // behaviour id, or $ff for BScript
		constexpr word EntityFlags{ 0x02dc };        // bit 0 facing, bit 4 hidden
		constexpr word EntityPhase{ 0x02e4 };
		constexpr word EntitySpeedFraction{ 0x02ec };
		constexpr word EntitySpeedWhole{ 0x02f4 };
		constexpr word EntityDropIdentity{ 0x02fc };
		constexpr word CurrentSprites_PPUOffsets{ 0x032c };
		constexpr word EntityMagicState{ 0x0334 };
		constexpr word EntityMagicCounter{ 0x033c };
		// speed arguments of the sprite movers in bank 14
		constexpr word Arg_DeltaX_Frac{ 0x0374 };
		constexpr word Arg_DeltaX_Full{ 0x0375 };
		constexpr word Arg_DeltaY_Frac{ 0x0376 };
		constexpr word Arg_DeltaY_Full{ 0x0377 };
		constexpr word CurrentEntitySlot{ 0x0378 };
		constexpr word SpriteUpdateCounter{ 0x0383 };
		constexpr word CurrentSprite_XPos{ 0x0389 };
		constexpr word CurrentSprite_YPos{ 0x038a };
		constexpr word CurrentSprite_Entity{ 0x038b };
		constexpr word EntityHealth{ 0x0344 };
		constexpr word EntityHitStun{ 0x034c };      // vanilla's own i-frame counter
		constexpr word EntityProgramLo{ 0x0354 };
		constexpr word EntityProgramHi{ 0x035c };
		constexpr word EntityBehaviorTicks{ 0x0364 }; // 0 runs the behavior for ever
		constexpr word EntityScriptRoot{ 0x036c };
		constexpr word EntityUpdateFreeze{ 0x0426 }; // nonzero pauses every slot
		constexpr byte ZP_EntityX{ 0xba };
		constexpr byte ZP_EntityY{ 0xc2 };
		constexpr byte ZP_PlayerX{ 0x9e };
		constexpr byte ZP_PlayerY{ 0xa1 };
		constexpr word ItemInventory{ 0x03ad };
		constexpr word SelectedItem{ 0x03c1 };
		constexpr word NumberOfItems{ 0x03c6 };
		constexpr word World_DefaultMusic{ 0x03d1 };
		constexpr word SavedScreen{ 0x03d6 };
		constexpr word PortraitSavedPalette{ 0x03d3 };
		constexpr word BuildingTileset{ 0x03d9 };
		constexpr word DestBuildingScreen{ 0x03da };
		constexpr word Screen_TransitionCounter{ 0x03db };
		constexpr word SelectedWeapon{ 0x03bd };
		constexpr word SelectedMagic{ 0x03c0 };
		constexpr word TextBox_PlayTextSound{ 0x0212 };
		constexpr word StringID{ 0x0213 };
		constexpr word TextBox_Paused{ 0x0215 };
		constexpr word TextBox_Timer{ 0x021d };
		// the string Text_ShowNextChar types: offset, then address
		constexpr word TextSourceOffset{ 0x0214 };
		constexpr word TextSourceLo{ 0x0218 };
		constexpr word TextSourceHi{ 0x0219 };
		constexpr word Screen_ScrollVertPPUAttrData{ 0x028a };
		constexpr word VisibleMagicState{ 0x02b3 };
		constexpr word VisibleMagicFlags{ 0x02b4 };
		constexpr word VisibleMagicXFraction{ 0x02b5 };
		constexpr word VisibleMagicX{ 0x02b6 };
		constexpr word VisibleMagicYFraction{ 0x02b7 };
		constexpr word VisibleMagicY{ 0x02b8 };
		constexpr word VisibleMagicCounter{ 0x02b9 };
		constexpr word VisibleMagicPhase{ 0x02ba };

		constexpr word Flags{ 0x0101 };
		constexpr word DoorKeyRequirement{ 0x042b };
		constexpr word QuestFlags{ 0x042d };
		constexpr word CurrentScreen_SpecialEventID{ 0x042e };
		constexpr word CurrentStage{ 0x0435 };
		constexpr word SmoothPanEnabled{ 0x042f };
		constexpr word PlayerIsDead{ 0x0438 };
		constexpr word PlayerSpawn{ 0x0439 };
		constexpr word ScreenBuffer{ 0x0600 };
		constexpr word PlayerHPFraction{ 0x0432 };
		constexpr word PlayerHP{ 0x0431 };
		// damage staged for Player_ReduceHP, fraction then whole
		constexpr word DamageAmountFraction{ 0x04bc };
		constexpr word DamageAmount{ 0x04bd };
		constexpr word PlayerGold_L{ 0x0392 };
		constexpr word PlayerGold_M{ 0x0393 };
		constexpr word PlayerGold_U{ 0x0394 };
		constexpr word InventoryArrays{ 0x039d };
		constexpr word InventoryCounts{ 0x03c2 };
		constexpr word SpecialItemBitfield{ 0x042c };
		constexpr word PlayerMana{ 0x039a };
		constexpr word PlayerXP_L{ 0x0390 };
		constexpr word PlayerXP_U{ 0x0391 };
		constexpr word Inventory_Weapons{ 0x039d };
		constexpr word Inventory_Armors{ 0x03a1 };
		constexpr word Inventory_Shields{ 0x03a5 };
		constexpr word Inventory_Magics{ 0x03a9 };
		constexpr word Inventory_Items{ 0x03ad };
		constexpr word EquippedArmor{ 0x03be };
		constexpr word EquippedShield{ 0x03bf };
		constexpr word Inventory_WeaponsCount{ 0x03c2 };
		constexpr word Inventory_ArmorsCount{ 0x03c3 };
		constexpr word Inventory_ShieldsCount{ 0x03c4 };
		constexpr word Inventory_MagicsCount{ 0x03c5 };
		constexpr word Inventory_ItemsCount{ 0x03c6 };
		constexpr word PlayerTitle{ 0x0437 };
		constexpr word PendingTitle{ 0x04ed };
		// The 32-byte staged palette ($0293-$02b2, background then sprite
		// half) that queue command $00 copies to PPU palette RAM whole.
		constexpr word PaletteShadow{ 0x0293 };
		// The sub-palette the engine caches for textbox glyphs (single
		// vanilla writer, $d048); glyphs render in that sub's colour 3.
		constexpr word CurrentSprite_iScriptIndex{ 0x038c };
		constexpr word TextBoxSubPalette{ 0x038d };
		// Selector for the ROM background palette set; area transitions
		// overwrite it, RestorePalette re-stages from it.
		constexpr word ScreenPaletteIndex{ 0x03d0 };
		// PPU command ring; write cursor $20, read cursor $1f.
		constexpr word PPUBufferRing{ 0x0500 };
		constexpr byte ZP_DoorMatchFlag{ 0xb7 };
		constexpr byte ZP_TransitionScreen{ 0x64 };
		constexpr byte ZP_TransitionPalette{ 0x65 };
		constexpr byte ZP_TransitionStartPos{ 0x6c };
		constexpr word LiveWeapon{ 0x03c8 };
		// The four one-byte timed-effect counters, in this order: ointment,
		// glove, wing boots, hour glass.  Bit 7 set is the engine's own
		// "inactive" encoding - $c6af initialises all four to $ff - and the
		// effect tick decrements them one step per 64 frames while it is
		// clear.  Region-invariant: all four retail images reference
		// $0427-$042a the same number of times.
		constexpr word TimedEffectTimers{ 0x0427 };
		constexpr word DurationGlove{ 0x0428 };
		constexpr word DurationWingBoots{ 0x0429 };
		constexpr word DurationHourGlass{ 0x042a };
		constexpr word StartScreenSelection{ 0x0687 }; // 0=START, 1=CONTINUE
		constexpr word SplashAnimation_SceneIndex{ 0x06a5 };
		constexpr word SPRITE0_Y{ 0x0700 };
		constexpr word SPRITE0_TILE{ 0x0701 };
		constexpr word SPRITE0_ATTRS{ 0x0702 };
		constexpr word SPRITE0_X{ 0x0703 };

		// RAM used by the sameworld to stage-door hack
		constexpr word Hack_StageChangePending{ 0x1fff };
		constexpr word Hack_PendingStage{ 0x1ffe };
	}

	namespace PPU {
		constexpr word PPU_CTRL{ 0x2000 };
		constexpr word PPU_MASK{ 0x2001 };
		constexpr word PPU_STATUS{ 0x2002 };
		constexpr word PPU_SCROLL{ 0x2005 };
		constexpr word PPU_ADDR{ 0x2006 };
		constexpr word PPU_DATA{ 0x2007 };
		constexpr word OAM_DMA{ 0x4014 };
	}

	namespace APU {
		constexpr word APU_FRAME_COUNTER{ 0x4017 };
		constexpr word APU_STATUS{ 0x4015 };
	}

	// the addresses the game writes; each register answers anywhere in its 8 KiB range
	namespace MMC1 {
		constexpr word MMC1_CONTROL{ 0x9fff };
		constexpr word MMC1_CHR_BANK0{ 0xbfff };
		constexpr word MMC1_PRG_BANK{ 0xffff };
	}

	// MMC3 hardware registers (mirrored addresses)
	namespace MMC3 {
		constexpr word MMC3_BankSelect{ 0x9ffc };
		constexpr word MMC3_BankData{ 0x9ffd };
		constexpr word MMC3_Mirroring{ 0xbffc };
		constexpr word MMC3_PRGRAMProtect{ 0xbffd };

		// IRQ registers
		constexpr word MMC3_IRQLatch{ 0xdffc };
		constexpr word MMC3_IRQReload{ 0xdffd };
		constexpr word MMC3_IRQDisable{ 0xfffc };
		constexpr word MMC3_IRQEnable{ 0xfffd };
	}

	namespace c {
		constexpr byte FlagsByteCount{ 0x1f };

		constexpr char ID_ROM_ISCRIPTS_LOADBYTE[]{ "rom_iscripts_loadbyte" };
		constexpr char ID_ROM_ISCRIPTS_SKIPADDRANDINVOKE[]{ "rom_iscripts_skipaddrandinvoke" };
		constexpr char ID_ROM_ISCRIPTS_JUMPTONEXTADDR[]{ "rom_iscripts_jumptonextaddr" };
		constexpr char ID_ROM_ISCRIPTS_INVOKENEXTACTION[]{ "rom_iscripts_invokenextaction" };
		constexpr char ID_ROM_ISCRIPTS_UPDATEPORTRAITANIMATION[]{ "rom_iscripts_updateportraitanimation" };
		constexpr char ID_ROM_MMC1_UPDATEROMBANK[]{ "rom_mmc1_updaterombank" };
		constexpr char ID_ROM_PLAYER_UPDATEEXPERIENCE[]{ "rom_player_updateexperience" };
		constexpr char ID_ROM_PLAYER_RANKREFRESH[]{ "rom_player_rankrefresh" };
		constexpr char ID_ROM_PLAYER_EXPHUDREDRAW[]{ "rom_player_exphudredraw" };
		constexpr char ID_ROM_PLAYER_ISCLIMBING[]{ "rom_player_isclimbing" };
		constexpr char ID_ROM_ITEM_DECODECATEGORY[]{ "rom_item_decodecategory" };
		constexpr char ID_ROM_ITEM_SPECIALIDTABLE[]{ "rom_item_specialidtable" };
		constexpr char ID_ROM_PLAYER_EQUIP[]{ "rom_player_equip" };
		constexpr char ID_ROM_PLAYER_LACKSITEM[]{ "rom_player_lacksitem" };
		constexpr char ID_ROM_PLAYER_REMOVEITEM[]{ "rom_player_removeitem" };
		constexpr char ID_ROM_INVENTORY_CAPACITIES[]{ "rom_inventory_capacities" };
		constexpr char ID_ROM_PPU_ADDRESS_FROM_POS[]{ "rom_ppu_address_from_pos" };
		constexpr char ID_ROM_PPU_QUEUE_PAYLOAD[]{ "rom_ppu_queue_payload" };
		constexpr char ID_ROM_WINDOW_CLOSE[]{ "rom_window_close" };
		constexpr char ID_ROM_VANILLA_FAR_CALL[]{ "rom_vanilla_far_call" };
		constexpr char ID_ROM_PLAYER_MENU_SHOW[]{ "rom_player_menu_show" };
		constexpr char ID_ROM_HUD_DRAW_TIMER[]{ "rom_hud_draw_timer" };

		// ram addresses differing between regions
		constexpr char ID_RAM_UISTRINGCOUNT[]{ "ram_uistringcount" };
		constexpr char ID_RAM_UIDATAARRAY[]{ "ram_uidataarray" };
		constexpr char ID_RAM_SHOPITEMCOSTSLO[]{ "ram_shopitemcostslo" };

		// bank 5 cpu addresses
		constexpr char ID_ROM_MUSIC_SQ1_SWEEP_INIT[]{ "rom_music_sq1_sweep_init" };
		constexpr char ID_ROM_MUSIC_SQ2_SWEEP_INIT[]{ "rom_music_sq2_sweep_init" };

		// other bank 12 cpu addresses
		constexpr char ID_ISCRIPTACTIONSETSPAWN[]{ "rom_iscriptactionsetspawn" };
		constexpr char ID_ROM_GETITEM_FROM_A[]{ "rom_getitem_from_a" };
		constexpr char ID_ROM_SHOWITEM_ENTRY[]{ "rom_showitem_entry" };
		constexpr char ID_ROM_PROGRESSIVELYSUBTRACTGOLD[]{ "rom_progressivelysubtractgold" };
		constexpr char ID_ROM_SHOP_CHECKITEMOWNERSHIP[]{ "rom_shop_checkitemownership" };
		constexpr char ID_ROM_PROGRESSIVELYADDGOLD[]{ "rom_progressivelyaddgold" };
		constexpr char ID_ROM_SHOWSELLMENU_JSR_FINDSELLMENUENTRY[]{ "rom_showsellmenu_jsr_findsellmenuentry" };
		constexpr char ID_ROM_SHOWSELLMENU_LDX_STRINGCOUNT[]{ "rom_showsellmenu_ldx_stringcount" };
		constexpr char ID_ROM_SHOWSELLMENU_STA_COSTHI[]{ "rom_showsellmenu_sta_costhi" };
		constexpr char ID_ROM_FINDSELLMENUENTRY[]{ "rom_findsellmenuentry" };
		constexpr char ID_ROM_FINDSELLMENUENTRY_TAX[]{ "rom_findsellmenuentry_tax" };
		constexpr char ID_ROM_PLAYERMENU_HANDLEINVENTORYMENUINPUT_CMP_WORLDNO[]{ "rom_playermenu_handleinventorymenuinput_cmp_worldno" };
		constexpr char ID_ISCRIPTACTIONSHOWMANTRA[]{ "rom_iscriptactionshowmantra" };
		constexpr char ID_ROM_TEXT_CHECK_CONTINUEGATE[]{ "rom_text_check_continuegate" };
		constexpr char ID_ROM_TEXT_CONTINUEGATE[]{ "rom_text_continuegate" };
		constexpr char ID_ROM_TEXT_RELEASEPAUSE[]{ "rom_text_releasepause" };
		constexpr char ID_ROM_MESSAGES_LOAD[]{ "rom_messages_load" };
		constexpr char ID_ROM_MESSAGES_LOAD_RESET[]{ "rom_messages_load_reset" };
		constexpr char ID_ROM_TEXTBOX_SHOWNEXTCHAR[]{ "rom_textbox_shownextchar" };
		constexpr char ID_ROM_TEXT_QUESTION_CONTINUEGATE[]{ "rom_text_question_continuegate" };
		constexpr char ID_MANTRALOAD[]{ "rom_mantraload" };
		constexpr char ID_ROM_ADDTOINVENTORY[]{ "rom_addtoinventory" };
		constexpr char ID_STARTSCREEN_DRAW[]{ "rom_startscreen_draw" };
		constexpr char ID_STARTSCREEN_DRAW_JSR_CLEARALLTILEMAPS[]{ "rom_startscreen_draw_jsr_ppu_clearalltilemaps" };
		constexpr char ID_ROM_PLAY_TITLE_MUSIC[]{ "rom_play_title_music" };
		constexpr char ID_STARTSCREEN_DRAW_JSR_PPU_WRITETILESFROMCHRRAM[]{ "rom_startscreen_draw_jsr_ppu_writetilesfromchrram" };
		constexpr char ID_STARTSCREEN_DEFAULTSELECTION[]{ "rom_startscreen_defaultselection" };
		constexpr char ID_STARTSCREEN_INPUTSELECT[]{ "rom_startscreen_inputselect" };
		constexpr char ID_ROM_PLAY_INTRO_MUSIC[]{ "rom_play_intro_music" };
		constexpr char ID_ROM_SCENERY_LOAD_BG_TILES[]{ "rom_scenery_load_bg_tiles" };
		constexpr char ID_ROM_INTRO_PLAY_STEPS[]{ "rom_intro_play_steps" };
		constexpr char ID_ROM_PLAY_OUTRO_MUSIC[]{ "rom_play_outro_music" };

		// bank 15 cpu addresses
		constexpr char ID_ROM_MESSAGES_LOAD_JSR_MMC1_UPDATEROMBANK[]{ "rom_messages_load_jsr_mmc1_updaterombank" };
		constexpr char ID_ROM_TEXTBOX_SHOWNEXTCHAR_JSR_MMC1_UPDATEROMBANK[]{ "rom_textbox_shownextchar_jsr_mmc1_updaterombank" };
		constexpr char ID_TEXTBOX_SHOW_NEXT_CHAR_LDA_01[]{ "textbox_show_next_char_lda_01" };
		constexpr char ID_TEXTBOX_SHOW_NEXT_CHAR_IF_READY_TIMER_CONST[]{ "textbox_show_next_char_if_ready_timer_const" };
		constexpr char ID_ROM_STARTSCREEN_PLAYMUSIC[]{ "rom_startscreen_playmusic" };
		constexpr char ID_CHOOSECONTINUE_TARGETADDR[]{ "rom_choosecontinue_targetaddr" };
		constexpr char ID_CONTINUE_INIT_XP_GOLD[]{ "rom_continue_init_xp_gold" };
		constexpr char ID_PPU_WRITETILESFROMCHRRAM[]{ "rom_ppu_writetilesfromchrram" };
		constexpr char ID_ROM_PPU_CLEARALLTILEMAPS[]{ "rom_ppu_clearalltilemaps" };

		constexpr char ID_HACK_CLEAR_PERSISTENT_FLAGS[]{ "hack_clear_persistent_flags" };
		constexpr char ID_TM_CHANGE_BANK[]{ "hack_tm_change_bank" };
		constexpr char ID_TM_CHANGE_CPU_ADDR[]{ "hack_tm_change_cpu_addr" };
		constexpr char ID_TM_CHANGE_HANDLER_CPU_ADDR[]{ "hack_tm_handler_cpu_addr" };
		constexpr char ID_TM_CHANGE_HANDLER_TABLE_CPU_ADDR[]{ "hack_tm_handler_table_cpu_addr" };
		constexpr char ID_TM_CHANGE_HANDLER_WAIT_FRAMES[]{ "hack_tm_change_wait_frames" };
		constexpr char ID_TM_CHANGE_HANDLER_SOUND_EFFECT[]{ "hack_tm_change_sound_effect" };
		constexpr char ID_TM_CHANGE_HANDLER_IDX[]{ "hack_tm_change_handler_index" };

		constexpr char ID_HACK_SCRIPT_JSR_RAM_ADDR_LO[]{ "hack_script_jsr_ram_addr_lo" };
		constexpr char ID_HACK_SCRIPT_JSR_RAM_ADDR_HI[]{ "hack_script_jsr_ram_addr_hi" };
		constexpr char ID_HACK_SCRIPT_SELECTED_FLAG_RAM_ADDR[]{ "hack_script_selected_flag_ram_addr" };
		constexpr char ID_HACK_SCRIPT_COMPOSED_LINE_RAM_ADDR[]{ "hack_script_composed_line_ram_addr" };
		constexpr char ID_HACK_MUSIC_MAX_ID[]{ "hack_music_max_id" };

		// sameworld to stage-door hack injection point IDs
		constexpr char ID_HACK_HANDLE_PALETTE_ADDR[]{ "hack_handle_palette_addr" };
		constexpr char ID_HACK_SET_PENDING_STAGE_ADDR[]{ "hack_set_pending_stage_addr" };
		constexpr char ID_HACK_DECODE_REQ_ADDR[]{ "hack_decode_req_addr" };
		constexpr char ID_HACK_LOAD_WORLD_ADDR[]{ "hack_load_world_addr" };

		// double tileset hack
		constexpr char ID_HACK_DOUBLE_TILESET_ADDR[]{ "hack_double_tileset_addr" };

		// sram backing code
		constexpr char ID_SRAM_CODE_BANK[]{ "sram_code_bank" };
		constexpr char ID_SRAM_CODE_ADDR[]{ "sram_code_addr" };

		// Transient iScript registers.
		constexpr char ID_HACK_SCRIPT_VAR_RAM_ADDR[]{ "hack_script_var_ram_addr" };
		constexpr char ID_HACK_SCRIPT_VAR_COUNT[]{ "hack_script_var_count" };

		constexpr char ID_FLAGS_WRAM_TO_SRAM[]{ "flags_wram_to_sram" };

		constexpr char ID_ISCRIPT_RG2_START[]{ "iscript_data_rg2_start" };
		constexpr char ID_COMMAND_BYTE_COUNT_OFFSET[]{ "command_byte_count_offset" };

		// names of shared addresses, fixups and cross-stage information
		constexpr char ADDR_SUGATA_MANABURN[]{ "SugataManaburn" };
		constexpr char ADDR_SUGATA_OINTMENT[]{ "SugataOintment" };

		constexpr char REQ_SCRIPT_VAR_RESET[]{ "script_variable_reset" };
		constexpr char REQ_DYNAMIC_TEXT[]{ "clear_composed_line" };
	}
}

#endif
