#ifndef FE_CONSTANTS_H
#define FE_CONSTANTS_H

#include <array>
#include <map>
#include <string>
#include <vector>

using byte = unsigned char;

namespace fe {

	namespace c {

		constexpr char CONFIG_FILE_NAME[]{ "eoe_config.xml" };
		constexpr char CONFIG_OVERRIDE_FILE_NAME[]{ "eoe_config_override.xml" };
		constexpr char SETTINGS_FILE_NAME[]{ "eoe_settings.xml" };

		// pointers
		constexpr char ID_METADATA_PTR[]{ "metadata_ptr" };
		constexpr char ID_SPRITE_PTR[]{ "sprite_ptr" };
		constexpr char ID_SAMEWORLD_TRANS_PTR[]{ "sameworld_trans_ptr" };
		constexpr char ID_OTHERWORLD_TRANS_PTR[]{ "otherworld_trans_ptr" };
		constexpr char ID_PAL2MUS_PALETTE_PTR[]{ "pal2mus_palette_ptr" };
		constexpr char ID_PAL2MUS_MUSIC_PTR[]{ "pal2mus_music_ptr" };
		constexpr char ID_MUSIC_PTR[]{ "music_ptr" };
		// spawn point ptrs
		constexpr char ID_SPAWN_SCREEN_PTR[]{ "spawn_screen_ptr" };
		constexpr char ID_SPAWN_STAGE_PTR[]{ "spawn_stage_ptr" };
		constexpr char ID_SPAWN_XPOS_PTR[]{ "spawn_x_pos_ptr" };
		constexpr char ID_SPAWN_YPOS_PTR[]{ "spawn_y_pos_ptr" };
		constexpr char ID_SPAWN_SPRITE_SET_PTR[]{ "spawn_sprite_set_ptr" };
		constexpr char ID_SPAWN_WORLD_PTR[]{ "spawn_world_ptr" };
		// building scene ptrs
		constexpr char ID_BLD_SCENE_PALETTE_PTR[]{ "building_scene_palette_ptr" };
		constexpr char ID_BLD_SCENE_TILESET_PTR[]{ "building_scene_tileset_ptr" };
		constexpr char ID_BLD_SCENE_POS_PTR[]{ "building_scene_pos_ptr" };
		constexpr char ID_BLD_SCENE_MUSIC_PTR[]{ "building_scene_music_ptr" };
		// intro/outro animation offsets
		constexpr char ID_GFX_CINEMATIC_ANIM_PTR_LO[]{ "gfx_cinematic_anim_frame_ptr_lo" };
		// special case door destination index normalization (no same-world doors in towns originally)
		constexpr char ID_DOOR_DEST_SUB_WORLD_OFFSET[]{ "door_dest_sub_world_offset" };
		constexpr char ID_DOOR_DEST_SUB_VALUE_OFFSET[]{ "door_dest_sub_value_offset" };

		// start and end offsets
		constexpr char ID_METADATA_END[]{ "metadata_end" };
		constexpr char ID_SPRITE_DATA_END[]{ "sprite_data_end" };

		// constant sizes
		constexpr char ID_WORLD_TILEMAP_MAX_SIZE[]{ "world_tilemap_max_size" };

		// constant offsets
		constexpr char ID_WORLD_TILEMAP_MD[]{ "world_tilemap_metadata" };
		constexpr char ID_PALETTE_OFFSET[]{ "palette_offset" };
		constexpr char ID_PALETTE_COUNT[]{ "palette_count" };
		constexpr char ID_HUD_ATTRIBUTE_LOOKUP_OFFSET[]{ "hud_attribute_lookup_offset" };
		constexpr char ID_HUD_ATTRIBUTE_LOOKUP_COUNT[]{ "hud_attribute_lookup_count" };
		constexpr char ID_SPAWN_LOC_DATA_START[]{ "spawn_loc_data_start" };
		constexpr char ID_STAGE_CONN_OFFSET[]{ "stage_conn_offset" };
		constexpr char ID_STAGE_SCREEN_OFFSET[]{ "stage_screen_offset" };
		constexpr char ID_STAGE_REQ_OFFSET[]{ "stage_req_offset" };
		constexpr char ID_STAGE_TO_WORLD_OFFSET[]{ "stage_to_world_offset" };
		constexpr char ID_GAME_START_POS_OFFSET[]{ "game_start_pos_offset" };
		constexpr char ID_GAME_START_SCREEN_OFFSET[]{ "game_start_screen_offset" };
		constexpr char ID_GAME_START_HP_OFFSET[]{ "game_start_hp_offset" };
		constexpr char ID_MATTOCK_ANIM_OFFSET[]{ "mattock_animations_offset" };
		constexpr char ID_JUMP_ON_ANIM_OFFSET[]{ "jump_on_animation_offset" };
		constexpr char ID_PAL2MUS_ENTRY_COUNT_OFFSET[]{ "pal2mus_entry_count_offset" };
		constexpr char ID_COMMAND_BYTE_COUNT_OFFSET[]{ "command_byte_count_offset" };

		// spawn point bit size offsets (mantra)
		constexpr char ID_SPAWN_BIT_COUNT_DECODE_OFFSET[]{ "spawn_bit_count_decode_offset" };
		constexpr char ID_SPAWN_BIT_COUNT_ENCODE_OFFSET[]{ "spawn_bit_count_encode_offset" };

		// scene definition start offsets
		constexpr char ID_WORLD_SCENE_OFFSET[]{ "world_scene_offset" };

		// fog parameter offsets
		constexpr char ID_FOG_WORLD_OFFSET[]{ "fog_world_offset" };
		constexpr char ID_FOG_PALETTE_OFFSET[]{ "fog_palette_offset" };
		constexpr char ID_FOG_RESERVED_CHR_IDXS[]{ "reserved_fog_chr_indexes" };

		// path to mascon parameter offsets
		constexpr char ID_PTM_STAGE_NO_OFFSET[]{ "ptm_stage_no_offset" };
		constexpr char ID_PTM_SCREEN_NO_OFFSET[]{ "ptm_screen_no_offset" };
		constexpr char ID_PTM_BLOCK_COUNT_OFFSET[]{ "ptm_block_count_offset" };
		constexpr char ID_PTM_START_POS_OFFSET[]{ "ptm_start_pos_offset" };
		constexpr char ID_PTM_REPLACE_TILE_OFFSET[]{ "ptm_replace_tile_offset" };
		constexpr char ID_PTM_POS_DELTA_OFFSET[]{ "ptm_pos_delta_offset" };
		constexpr char ID_PTM_TILE_NO_OFFSET[]{ "ptm_tile_no_offset" };
		constexpr char ID_PTM_COVER_POS_OFFSET[]{ "ptm_cover_pos_offset" };

		// gfx definition constants
		constexpr char ID_TITLE_CHR_OFFSET[]{ "title_screen_chr_offset" };
		constexpr char ID_TITLE_CHR_PPU_INDEX[]{ "title_screen_chr_ppu_index" };
		constexpr char ID_TITLE_CHR_PPU_COUNT[]{ "title_screen_chr_ppu_count" };
		constexpr char ID_TITLE_TILEMAP_OFFSET[]{ "title_screen_tilemap_offset" };
		constexpr char ID_TITLE_ATTRIBUTE_OFFSET[]{ "title_screen_attribute_offset" };
		constexpr char ID_TITLE_PALETTE_INDEX[]{ "title_screen_palette_index" };
		constexpr char ID_TITLE_TILEMAP_MT_X[]{ "title_screen_mt_x" };
		constexpr char ID_TITLE_TILEMAP_MT_Y[]{ "title_screen_mt_y" };
		constexpr char ID_TITLE_TILEMAP_MT_W[]{ "title_screen_mt_w" };
		constexpr char ID_TITLE_TILEMAP_MT_H[]{ "title_screen_mt_h" };

		constexpr char ID_INTRO_ANIM_CHR_OFFSET[]{ "intro_anim_chr_offset" };
		constexpr char ID_INTRO_ANIM_CHR_PPU_INDEX[]{ "intro_anim_chr_ppu_index" };
		constexpr char ID_INTRO_ANIM_CHR_PPU_COUNT[]{ "intro_anim_chr_ppu_count" };
		constexpr char ID_INTRO_ANIM_TILEMAP_OFFSET[]{ "intro_anim_tilemap_offset" };
		constexpr char ID_INTRO_ANIM_ATTRIBUTE_OFFSET[]{ "intro_anim_attribute_offset" };
		constexpr char ID_INTRO_ANIM_PALETTE_OFFSET[]{ "intro_anim_palette_offset" };
		constexpr char ID_INTRO_ANIM_TILEMAP_MT_X[]{ "intro_anim_mt_x" };
		constexpr char ID_INTRO_ANIM_TILEMAP_MT_Y[]{ "intro_anim_mt_y" };
		constexpr char ID_INTRO_ANIM_TILEMAP_MT_W[]{ "intro_anim_mt_w" };
		constexpr char ID_INTRO_ANIM_TILEMAP_MT_H[]{ "intro_anim_mt_h" };

		constexpr char ID_OUTRO_ANIM_CHR_OFFSET[]{ "outro_anim_chr_offset" };
		constexpr char ID_OUTRO_ANIM_CHR_PPU_INDEX[]{ "outro_anim_chr_ppu_index" };
		constexpr char ID_OUTRO_ANIM_CHR_PPU_COUNT[]{ "outro_anim_chr_ppu_count" };
		constexpr char ID_OUTRO_ANIM_TILEMAP_OFFSET[]{ "outro_anim_tilemap_offset" };
		constexpr char ID_OUTRO_ANIM_ATTRIBUTE_OFFSET[]{ "outro_anim_attribute_offset" };
		constexpr char ID_OUTRO_ANIM_PALETTE_OFFSET[]{ "outro_anim_palette_offset" };
		constexpr char ID_OUTRO_ANIM_TILEMAP_MT_X[]{ "outro_anim_mt_x" };
		constexpr char ID_OUTRO_ANIM_TILEMAP_MT_Y[]{ "outro_anim_mt_y" };
		constexpr char ID_OUTRO_ANIM_TILEMAP_MT_W[]{ "outro_anim_mt_w" };
		constexpr char ID_OUTRO_ANIM_TILEMAP_MT_H[]{ "outro_anim_mt_h" };

		constexpr char ID_ITEM_VSCREEN_CHR_OFFSET[]{ "item_vscreen_chr_offset" };
		constexpr char ID_ITEM_VSCREEN_CHR_PPU_INDEX[]{ "item_vscreen_chr_ppu_index" };
		constexpr char ID_ITEM_VSCREEN_CHR_PPU_COUNT[]{ "item_vscreen_chr_ppu_count" };
		constexpr char ID_ITEM_VSCREEN_TILEMAP_OFFSET[]{ "item_vscreen_tilemap_offset" };
		constexpr char ID_ITEM_VSCREEN_TILEMAP_MT_X[]{ "item_vscreen_mt_x" };
		constexpr char ID_ITEM_VSCREEN_TILEMAP_MT_Y[]{ "item_vscreen_mt_y" };
		constexpr char ID_ITEM_VSCREEN_TILEMAP_MT_W[]{ "item_vscreen_mt_w" };
		constexpr char ID_ITEM_VSCREEN_TILEMAP_MT_H[]{ "item_vscreen_mt_h" };

		constexpr char ID_CINEMATIC_SPRITE_CHR_OFFSET[]{ "cinematic_sprite_chr_offset" };
		constexpr char ID_CINEMATIC_SPRITE_CHR_COUNT[]{ "cinematic_sprite_chr_count" };
		constexpr char ID_CINEMATIC_MIN_ANIM_FRAME_COUNT[]{ "cinematic_min_anim_frame_count" };
		constexpr char ID_CINEMATIC_PALETTE_CUTOFF[]{ "cinematic_palette_cutoff" };

		constexpr char ID_CINEMATIC_FRAME_PTR_HI_REF_OFFSET[]{ "cinematic_frame_ptr_hi_ref_offset" };
		constexpr char ID_CINEMATIC_WATERFALL_X_OFFSET[]{ "cinematic_waterfall_x_offset" };
		constexpr char ID_CINEMATIC_WATERFALL_Y_OFFSET[]{ "cinematic_waterfall_y_offset" };
		constexpr char ID_CINEMATIC_RIPPLE_DATA_OFFSET[]{ "cinematic_ripple_data_offset" };

		constexpr char ID_CINEMATIC_INTRO_PLAYER_X_OFFSET[]{ "cinematic_intro_player_x_offset" };
		constexpr char ID_CINEMATIC_INTRO_PLAYER_Y_OFFSET[]{ "cinematic_intro_player_y_offset" };
		constexpr char ID_CINEMATIC_INTRO_VEL_X_OFFSET[]{ "cinematic_intro_vel_x_offset" };
		constexpr char ID_CINEMATIC_INTRO_VEL_Y_OFFSET[]{ "cinematic_intro_vel_y_offset" };
		constexpr char ID_CINEMATIC_INTRO_THRESHOLD_OFFSET[]{ "cinematic_intro_threshold_offset" };

		constexpr char ID_CINEMATIC_OUTRO_PLAYER_X_OFFSET[]{ "cinematic_outro_player_x_offset" };
		constexpr char ID_CINEMATIC_OUTRO_PLAYER_Y_OFFSET[]{ "cinematic_outro_player_y_offset" };
		constexpr char ID_CINEMATIC_OUTRO_VEL_X_OFFSET[]{ "cinematic_outro_vel_x_offset" };
		constexpr char ID_CINEMATIC_OUTRO_VEL_Y_OFFSET[]{ "cinematic_outro_vel_y_offset" };
		constexpr char ID_CINEMATIC_OUTRO_THRESHOLD_OFFSET[]{ "cinematic_outro_threshold_offset" };
		constexpr char ID_CINEMATIC_OUTRO_TERMINAL_THRESHOLD_OFFSET[]{ "cinematic_outro_terminal_threshold_offset" };

		// iScript constants needed for size validation when patching cinematic data
		constexpr char ID_ISCRIPT_DATA_RG2_START[]{ "iscript_data_rg2_start" };
		constexpr char ID_ISCRIPT_DATA_RG2_END[]{ "iscript_data_rg2_end" };

		// map IDs
		constexpr char ID_WORLD_LABELS[]{ "world_labels" };
		constexpr char ID_SPRITE_LABELS[]{ "sprite_labels" };
		constexpr char ID_SPRITE_TYPE_LABELS[]{ "sprite_type_labels" };
		constexpr char ID_SPRITE_HANDLER_LABELS[]{ "sprite_update_handler_labels" };
		constexpr char ID_BUILDING_LABELS[]{ "building_labels" };
		constexpr char ID_BLOCK_PROP_LABELS[]{ "block_property_labels" };
		constexpr char ID_DOOR_REQ_LABELS[]{ "door_requirement_labels" };
		constexpr char ID_PALETTE_LABELS[]{ "palette_labels" };
		constexpr char ID_TILESET_LABELS[]{ "tileset_labels" };
		constexpr char ID_MUSIC_LABELS[]{ "music_labels" };
		constexpr char ID_SPECIAL_SPRITE_SET_LABELS[]{ "special_sprite_set_labels" };
		constexpr char ID_CMD_BYTE_LABELS[]{ "command_byte_labels" };
		constexpr char ID_TILEMAP_TO_PREDEFINED_BANK[]{ "world_tilemap_to_predefined_bank" };
		constexpr char ID_BG_CHR_ROM_OFFSETS[]{ "bg_chr_rom_offsets" };
		constexpr char ID_NES_PALETTE[]{ "nes_palette" };
		constexpr char ID_HUD_TILEMAP[]{ "hud_tilemap" };
		constexpr char ID_DOOR_REQ_ITEM_GFX[]{ "door_requirement_item_gfx" };
		constexpr char ID_SCRIPT_ITEM_GFX[]{ "script_item_gfx" };

		// counts
		constexpr char ID_SPRITE_COUNT[]{ "sprite_count" };
		constexpr char ID_DEFAULT_SPAWN_COUNT[]{ "default_spawn_count" };

		// chr constants
		constexpr char ID_WORLD_TILESET_COUNT[]{ "world_tileset_count" };
		constexpr char ID_CHR_HUD_TILE_OFFSET[]{ "chr_hud_tile_offset" };
		constexpr char ID_WORLD_TILESET_TO_ADDR_OFFSET[]{ "world_tileset_to_addr_offset" };
		constexpr char ID_TILESET_PRIMARY_BANK[]{ "tileset_primary_bank" };
		constexpr char ID_TILESET_SECONDARY_BANK[]{ "tileset_secondary_bank" };
		constexpr char ID_EXPANDED_PALETTE_BANK[]{ "expanded_palette_bank" };
		constexpr char ID_EXPANDED_INTRO_OUTRO_BANK[]{ "expanded_intro_outro_bank" };
		constexpr char ID_EXPANDED_INTRO_OUTRO_ADDR[]{ "expanded_intro_outro_addr" };

		// other
		constexpr char ID_INTERACTION_BOX_OFFSET[]{ "sprite_interaction_box_offset" };
		constexpr char ID_SPRITE_WEAPON_BOX_OFFSET[]{ "sprite_weapon_box_offset" };
		constexpr char ID_SPRITE_COLLISION_BOX_COUNT[]{ "sprite_collision_box_count" };
		constexpr char ID_SPRITE_COLLISION_BOX_WIDTH_OFFSET[]{ "sprite_collision_box_width_offset" };
		constexpr char ID_SPRITE_COLLISION_BOX_HEIGHT_OFFSET[]{ "sprite_collision_box_height_offset" };
		constexpr char ID_SPRITE_COLLISION_BOX_TYPE_OFFSET[]{ "sprite_collision_box_type_offset" };
		constexpr char ID_SPRITE_TYPE_OFFSET[]{ "sprite_type_offset" };
		constexpr char ID_SPRITE_HANDLER_GUI[]{ "sprite_update_handler_gui" };
		constexpr char ID_BANK15_FREE_SPACE[]{ "bank15_free_space" };
		constexpr char ID_TILEMAP_BANKS[]{ "tilemap_banks" };
		constexpr char ID_ISCRIPT_OPCODES[]{ "iscript_opcodes" };
		constexpr char ID_ISCRIPT_OPCODE_IMPLS[]{ "iscript_opcode_impls" };

		// bools
		constexpr char ID_DISABLE_PAL2MUS[]{ "disable_pal2mus" };
		constexpr char ID_RANDOMIZER_DOORS[]{ "randomizer_doors" };
		constexpr char ID_DOUBLE_TILESET[]{ "double_tileset" };
		constexpr char ID_EXPANDED_PALETTES[]{ "expanded_palettes" };
		constexpr char ID_EXPANDED_CINEMATIC_BG_CHR[]{ "expanded_cinematic_bg_chr" };
		constexpr char ID_DUPLICATE_STATIC_BANK[]{ "duplicate_static_bank" };

		// constants not stored in the config xml
		// move them to xml if it becomes necessary
		constexpr std::size_t CHUNK_IDX_TOWNS{ 0x03 };
		constexpr std::size_t CHUNK_IDX_BUILDINGS{ 0x04 };
		constexpr std::size_t CHR_HUD_TILE_COUNT{ 60 };

		constexpr std::size_t PALETTE_SPRITES_NON_BUILDING{ 28 };
		constexpr std::size_t PALETTE_SPRITES_BUILDINGS{ 29 };

		// gfx tilemap image keys
		constexpr char CHR_GFX_ID_TITLE[]{ "title" };
		constexpr char CHR_GFX_ID_INTRO[]{ "intro" };
		constexpr char CHR_GFX_ID_OUTRO[]{ "outro" };
		constexpr char CHR_GFX_ID_ITEMS[]{ "items" };
		static const inline std::array<std::string, 4> CHR_GFX_IDS = {
		CHR_GFX_ID_TITLE, CHR_GFX_ID_INTRO, CHR_GFX_ID_OUTRO, CHR_GFX_ID_ITEMS
		};
		constexpr std::size_t CHR_GFX_NUM_ID_CUSTOM_WORLD{ 800 };

		// cinematic gfx keys - unique identifiers needed by various pipelines
		constexpr std::size_t CINEMATIC_NUM_ID_INTRO{ 25000 };
		constexpr std::size_t CINEMATIC_NUM_ID_OUTRO{ CINEMATIC_NUM_ID_INTRO + 1 };
		constexpr std::size_t CINEMATIC_NUM_ID_GFX_COLL{ 10 };

		// make sure this has the same order in enum fe::DoorType
		// used for door type dropdowns in the guid
		inline const char* LABELS_DOOR_TYPES[]{
			"Same World",
			"Building",
			"Previous Stage",
			"Next Stage"
		};

		// block properties
		constexpr byte BLOCK_PROPERTY_SW_FOREGROUND{ 0x09 };
		constexpr byte BLOCK_PROPERTY_SW_LADDER{ 0x0a };
		constexpr byte BLOCK_PROPERTY_OW_FOREGROUND{ 0x0c };
		constexpr byte BLOCK_PROPERTY_OW_RETURN{ 0x0d };

		// sprite types
		constexpr byte SPRITE_TYPE_ENEMY{ 0x00 };
		constexpr byte SPRITE_TYPE_DROP{ 0x01 };
		constexpr byte SPRITE_TYPE_NPC{ 0x02 };
		constexpr byte SPRITE_TYPE_EFFECT{ 0x03 };
		constexpr byte SPRITE_TYPE_TRIGGER{ 0x04 };
		constexpr byte SPRITE_TYPE_ITEM{ 0x05 };
		constexpr byte SPRITE_TYPE_MAGIC{ 0x06 };
		constexpr byte SPRITE_TYPE_BOSS{ 0x07 };

		// sceen rendering camera constants
		constexpr int TILEMAP_SCREEN_MT_W{ 16 };
		constexpr int TILEMAP_SCREEN_MT_H{ 13 };
		constexpr int TILEMAP_BORDER_MT_W{ 4 };
		constexpr int TILEMAP_BORDER_MT_H{ 4 };
		constexpr int TILEMAP_VIEW_MT_W{ TILEMAP_SCREEN_MT_W + 2 * TILEMAP_BORDER_MT_W };
		constexpr int TILEMAP_VIEW_MT_H{ TILEMAP_SCREEN_MT_H + 2 * TILEMAP_BORDER_MT_H };
		constexpr int TILEMAP_VIEW_PX_W{ TILEMAP_VIEW_MT_W * 16 };
		constexpr int TILEMAP_VIEW_PX_H{ TILEMAP_VIEW_MT_H * 16 };
		constexpr float VIEW_CENTER_X{ TILEMAP_VIEW_MT_W / 2.0f };
		constexpr float VIEW_CENTER_Y{ TILEMAP_VIEW_MT_H / 2.0f };

		// string constants
		constexpr char ID_GENERAL_HACKS[]{ "general_hacks" };
	}

}

#endif
