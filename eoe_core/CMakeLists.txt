add_library(eoe_core STATIC

    src/common/klib/Asm6502.cpp
    src/common/klib/Bitreader.cpp
    src/common/klib/Bitwriter.cpp
    src/common/klib/IPS_Patch.cpp
    src/common/klib/Kfile.cpp
    src/common/klib/Kstring.cpp
    src/common/klib/NES_tile.cpp
    src/common/klib/Image.cpp
    src/common/klib/Parameters.cpp

    src/common/midifile/Binasc.cpp
    src/common/midifile/MidiEvent.cpp
    src/common/midifile/MidiEventList.cpp
    src/common/midifile/MidiFile.cpp
    src/common/midifile/MidiMessage.cpp
    src/common/midifile/Options.cpp

    src/common/pugixml/pugixml.cpp

    src/common/lodepng.cpp

    #fe
    src/fe/ChrStructures.cpp
    src/fe/Chunk.cpp
    src/fe/Config.cpp
    src/fe/Door.cpp
    src/fe/Game.cpp
    src/fe/GfxTilemapManager.cpp
    src/fe/GodAllocator.cpp
    src/fe/InterChunkScroll.cpp
    src/fe/IntraChunkScroll.cpp
    src/fe/Metatile.cpp
    src/fe/ROM_Manager.cpp
    src/fe/Screen.cpp
    src/fe/Sprite.cpp
    src/fe/Sprite_set.cpp
    src/fe/SpriteMetadataManager.cpp
    src/fe/StageManager.cpp
    src/fe/PaletteMusicMap.cpp
    src/fe/EditorSettings.cpp
    src/fe/ScreenRef.cpp
    src/fe/MetatileRef.cpp
    src/fe/Cinematic.cpp
    src/fe/WorldVisualizer.cpp
    src/fe/xml/Xml_helper.cpp

    src/fe/sprite/SpriteAnimationFrame.cpp
    src/fe/sprite/SpriteFrameCollection.cpp
    src/fe/sprite/SpriteGfxManager.cpp
    src/fe/sprite/SpriteGfxSnapshotManager.cpp
    src/fe/sprite/SpriteGUILoader.cpp

    src/fe/game/GameManager.cpp
    src/fe/game/game_gfx.cpp

    src/fe/script/ScriptManager.cpp

    #fi
    src/fi/AsmReader.cpp
    src/fi/AsmReaderStaticLinker.cpp
    src/fi/AsmWriter.cpp
    src/fi/FaxString.cpp
    src/fi/IScriptLoader.cpp
    src/fi/Opcode.cpp
    src/fi/Shop.cpp

    # fb
    src/fb/BScriptLoader.cpp
    src/fb/BScriptOpcode.cpp
    src/fb/BScriptReader.cpp
    src/fb/BScriptWriter.cpp

    # fm
    src/fm/MMLReader.cpp
    src/fm/MMLWriter.cpp
    src/fm/MScriptLoader.cpp
    src/fm/MusicOpcode.cpp
    src/fm/fm_util.cpp

    src/fm/song/Fraction.cpp
    src/fm/song/LilyPond.cpp
    src/fm/song/MMLChannel.cpp
    src/fm/song/MMLSong.cpp
    src/fm/song/MMLSongCollection.cpp
    src/fm/song/Parser.cpp
    src/fm/song/Tokenizer.cpp

    # fh
    src/fh/HackManager.cpp
    src/fh/HackPlacement.cpp
    src/fh/AtlasDevDayNightCycle.cpp
    src/fh/AtlasDevInfectedTint.cpp
    src/fh/AtlasDevTimeOfDay.cpp
    src/fh/AtlasDevJumpControl.cpp
    src/fh/AtlasDevLadderControl.cpp
    src/fh/AtlasDevLadderCrown.cpp
    src/fh/AtlasDevStatusWard.cpp
    src/fh/AtlasDevSmartKeys.cpp
    src/fh/AtlasDevEnemyStats.cpp
    src/fh/AtlasDevEnemyHud.cpp
    src/fh/AtlasDevCombatFeel.cpp
    src/fh/AtlasDevRunControl.cpp
    src/fh/AtlasDevSmartMattock.cpp
    src/fh/AtlasDevDwarfControl.cpp
    src/fh/AtlasDevScreenTransition.cpp
    src/fh/AtlasDevFastBlink.cpp
    src/fh/AtlasDevItemTimers.cpp
    src/fh/AtlasDevLandingTuck.cpp
    src/fh/AtlasDevSpriteSpeed.cpp
    src/fh/AtlasDevPpuDrainUnroll.cpp
    src/fh/AtlasDevQueueLess.cpp
    src/fh/AtlasDevPreventTextbox.cpp
    src/fh/AtlasDevMaskmanControl.cpp
    src/fh/AtlasDevHornetControl.cpp
    src/fh/AtlasDevYuinaruControl.cpp
    src/fh/AtlasDevBihorudaControl.cpp
    src/fh/AtlasDevYareekaControl.cpp
    src/fh/AtlasDevRipasheikuControl.cpp
    src/fh/AtlasDevNagaControl.cpp
    src/fh/AtlasDevPakukameControl.cpp
    src/fh/AtlasDevSugataControl.cpp
    src/fh/AtlasDevGiantBeesControl.cpp
    src/fh/AtlasDevZorugeriruControl.cpp
    src/fh/AtlasDevNecronAidesControl.cpp
    src/fh/AtlasDevIshiisuControl.cpp
    src/fh/AtlasDevTamazutsuControl.cpp
    src/fh/AtlasDevBorabohraControl.cpp
    src/fh/AtlasDevMagmanControl.cpp
    src/fh/AtlasDevKingGrieveControl.cpp
    src/fh/AtlasDevNashControl.cpp
    src/fh/AtlasDevExecutionHoodControl.cpp
    src/fh/AtlasDevShadowEuraControl.cpp
    src/fh/AtlasDevVerticalScroll.cpp
    src/fh/AtlasDevFaxOptions.cpp
    src/fh/AtlasDevFaxOptionsMenu.cpp
    src/fh/AtlasDevWindowFrame.cpp
    src/fh/AtlasDevItemBonus.cpp
    src/fh/AtlasDevFlickerShare.cpp
    src/fh/AtlasDevShieldFront.cpp
    src/fh/AtlasDevLargeGolds.cpp
    src/fh/AtlasDevTriggerLayer.cpp
    src/fh/AtlasDevWalkTo.cpp
    src/fh/AtlasDevNewGameWarp.cpp
    src/fh/AtlasDevDebugPages.cpp
    src/fh/AtlasDevGhostTrail.cpp
    src/fh/AtlasDevTownsfolkPanic.cpp
    src/fh/AtlasDevBloodcasting.cpp
    src/fh/AtlasDevFrameScheduler.cpp
    src/fh/GeneralHacks.cpp
    src/fh/GeneralHack.cpp
    src/fh/TilemapChanges.cpp
    src/fh/SramHack.cpp
    src/fh/PermaDoorHack.cpp
    src/fh/FlagDoorRequirements.cpp
    src/fh/DynamicTilesetsHack.cpp
    src/fh/BuildingScreenConfigHack.cpp
    src/fh/BankedStringsHack.cpp
    src/fh/StageDoorDirectionHack.cpp
    src/fh/ExtraTitleScreenChrHack.cpp
    src/fh/DynamicTilemapChanges.cpp
    src/fh/ItemSpriteBehaviorHack.cpp
    src/fh/ManaBurnHack.cpp
    src/fh/MagicResistanceHack.cpp
    src/fh/SpriteTypeOpcodes.cpp
    src/fh/MapperHacks.cpp

    # fv
    src/fv/MiscWriter.cpp

    # mantra
    src/mantra/Mantra.cpp
    src/mantra/mantra_math.cpp
)

target_include_directories(eoe_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_features(eoe_core PUBLIC cxx_std_20)

if(BUILD_TESTING)
    add_executable(eoe_core_data_integrity_tests
        tests/data_integrity_tests.cpp
    )
    target_link_libraries(eoe_core_data_integrity_tests PRIVATE eoe_core)
    target_compile_features(eoe_core_data_integrity_tests PRIVATE cxx_std_20)
    add_test(NAME eoe_core.data-integrity COMMAND eoe_core_data_integrity_tests)
endif()
