#include "Xml_helper.h"
#include "Xml_helper_config.h"
#include "Xml_helper_game.h"
#include "Xml_helper_settings.h"
#include "Xml_constants.h"
#include "./../fe_app_constants.h"
#include "./../Config.h"
#include "common/klib/Kfile.h"
#include "common/klib/Kstring.h"
#include <format>
#include <limits>
#include <sstream>
#include <stdexcept>

using byte = unsigned char;

pugi::xml_document fe::xml::load_xml_file(const std::string& p_filepath) {
	pugi::xml_document l_doc;
	if (!l_doc.load_file(p_filepath.c_str()))
		throw std::runtime_error("Could not load xml file " + p_filepath);
	return l_doc;
}

void fe::xml::save_xml_file(const pugi::xml_document& p_doc, const std::string& p_filepath) {
	std::ostringstream output;
	p_doc.save(output);
	if (!output)
		throw std::runtime_error("Could not serialize " + p_filepath);

	const auto xml{ output.str() };
	klib::file::write_bytes_to_file(
		std::vector<byte>(xml.begin(), xml.end()), p_filepath);
}

fe::Game fe::xml::load_game_xml_from_file(const std::string& p_filepath) {
	return load_game_xml(load_xml_file(p_filepath));
}

void fe::xml::save_game_xml_to_file(const std::string& p_filepath, const fe::Game& p_game) {
	save_xml_file(save_game_xml(p_game), p_filepath);
}

fe::Game fe::xml::load_game_xml(const pugi::xml_document& l_doc) {
	fe::Game l_game;

	auto n_root{ l_doc.child(c::TAG_ROOT) };

	// Read version and be backward-compatible when the format changes

	// extract game-level metadata
	if (n_root.attribute(c::ATTR_ROOT_SW_DOOR_TYPE)) {
		l_game.m_sw_door_type = klib::str::parse_enum_ci<fe::SameWorldDoorType>(n_root.attribute(c::ATTR_ROOT_SW_DOOR_TYPE).as_string());
	}
	if (n_root.attribute(c::ATTR_ROOT_TILESET_TYPE)) {
		l_game.m_tileset_type = klib::str::parse_enum_ci<fe::TilesetType>(n_root.attribute(c::ATTR_ROOT_TILESET_TYPE).as_string());
	}
	if (n_root.attribute(c::ATTR_ROOT_PALETTE_TYPE)) {
		l_game.m_palette_type = klib::str::parse_enum_ci<fe::PaletteType>(n_root.attribute(c::ATTR_ROOT_PALETTE_TYPE).as_string());
	}
	if (n_root.attribute(c::ATTR_ROOT_IO_CHR_TYPE)) {
		l_game.m_gfx_manager.m_io_chr_type = klib::str::parse_enum_ci<fe::IntroOutroChrType>(n_root.attribute(c::ATTR_ROOT_IO_CHR_TYPE).as_string());
	}

	// stage definitions
	auto n_stages{ n_root.child(c::TAG_STAGES) };
	{
		byte l_start_scr{ parse_numeric_byte(n_stages.attribute(c::ATTR_SCREEN_ID).as_string()) };
		byte l_start_x{ parse_numeric_byte(n_stages.attribute(c::ATTR_X).as_string()) };
		byte l_start_y{ parse_numeric_byte(n_stages.attribute(c::ATTR_Y).as_string()) };
		byte l_start_hp{ parse_numeric_byte(n_stages.attribute(c::ATTR_HP).as_string()) };

		std::vector<fe::Stage> l_stages;
		for (auto n_stage{ n_stages.child(c::TAG_STAGE) }; n_stage;
			n_stage = n_stage.next_sibling(c::TAG_STAGE)) {
			l_stages.push_back(fe::Stage(
				parse_numeric_byte(n_stage.attribute(c::ATTR_CHUNK_ID).as_string()),
				parse_numeric_byte(n_stage.attribute(c::ATTR_PREV_STAGE).as_string()),
				parse_numeric_byte(n_stage.attribute(c::ATTR_NEXT_STAGE).as_string()),
				parse_numeric_byte(n_stage.attribute(c::ATTR_PREV_SCREEN).as_string()),
				parse_numeric_byte(n_stage.attribute(c::ATTR_NEXT_SCREEN).as_string()),
				parse_numeric_byte(n_stage.attribute(c::ATTR_PREV_REQ).as_string()),
				parse_numeric_byte(n_stage.attribute(c::ATTR_NEXT_REQ).as_string())
			));
		}

		l_game.m_stages = fe::StageManager(l_start_scr, l_start_x, l_start_y,
			l_start_hp, l_stages);
	}

	// extract palettes
	auto n_palettes = n_root.child(c::TAG_PALETTES);
	for (auto n_palette{ n_palettes.child(c::TAG_PALETTE) }; n_palette;
		n_palette = n_palette.next_sibling(c::TAG_PALETTE)) {
		l_game.m_palettes.push_back(parse_byte_list(n_palette.attribute(c::ATTR_BYTES).as_string()));

		// if the hud attribute index exists, we get it from here
		// older xml versions will not have it, but then it is pulled from ROM
		if (n_palette.attribute(c::ATTR_HUD_ATTR_INDEX))
			l_game.m_hud_attributes.m_palette_to_hud_idx.push_back(
				parse_numeric_byte(n_palette.attribute(c::ATTR_HUD_ATTR_INDEX).as_string())
			);
	}

	// extract hud attribute lookup table if it exists, otherwise
	// it must be pulled from ROM later
	auto n_hud_attrs{ n_root.child(c::TAG_HUD_ATTRIBUTES) };
	if (n_hud_attrs) {
		for (auto n_hud_attr{ n_hud_attrs.child(c::TAG_HUD_ATTRIBUTE) };
			n_hud_attr; n_hud_attr = n_hud_attr.next_sibling(c::TAG_HUD_ATTRIBUTE)) {
			l_game.m_hud_attributes.m_hud_attributes.push_back(
				fe::PaletteAttribute(
					parse_numeric_byte(n_hud_attr.attribute(c::ATTR_MT_PAL_TL).as_string()),
					parse_numeric_byte(n_hud_attr.attribute(c::ATTR_MT_PAL_TR).as_string()),
					parse_numeric_byte(n_hud_attr.attribute(c::ATTR_MT_PAL_BL).as_string()),
					parse_numeric_byte(n_hud_attr.attribute(c::ATTR_MT_PAL_BR).as_string())
				)
			);
		}
	}

	// extract building parameters
	auto n_bparams = n_root.child(c::TAG_NPC_BUNDLES);
	for (auto n_bparam{ n_bparams.child(c::TAG_NPC_BUNDLE) }; n_bparam;
		n_bparam = n_bparam.next_sibling(c::TAG_NPC_BUNDLE)) {

		fe::Sprite_set l_sprite_set;

		if (n_bparam.attribute(c::ATTR_SPRITE_COMM_BYTE))
			l_sprite_set.m_command_byte = parse_numeric_byte(n_bparam.attribute(c::ATTR_SPRITE_COMM_BYTE).as_string());

		for (auto n_bld_sprite{ n_bparam.child(c::TAG_SPRITE) }; n_bld_sprite;
			n_bld_sprite = n_bld_sprite.next_sibling(c::TAG_SPRITE)) {

			fe::Sprite l_sprite(
				parse_numeric_byte(n_bld_sprite.attribute(c::ATTR_ID).as_string()),
				parse_numeric_byte(n_bld_sprite.attribute(c::ATTR_X).as_string()),
				parse_numeric_byte(n_bld_sprite.attribute(c::ATTR_Y).as_string())
			);

			if (n_bld_sprite.attribute(c::ATTR_TEXT_ID))
				l_sprite.m_text_id = parse_numeric_byte(n_bld_sprite.attribute(c::ATTR_TEXT_ID).as_string());

			l_sprite_set.m_sprites.push_back(l_sprite);
		}

		l_game.m_npc_bundles.push_back(l_sprite_set);
	}

	// extract spawn points
	auto n_spawns = n_root.child(c::TAG_SPAWN_POINTS);

	// remain backward compatible and set building sprite set
	// value here if missing (beta-2 and earlier did not have this parameter)
	const std::vector<byte> lc_spawn_sprite_sets{
		0x02, 0x0b, 0x10, 0x1e, 0x23, 0x2b, 0x33, 0x3c
	};
	std::size_t spawnspritesetno{ 0 };

	for (auto n_spawn{ n_spawns.child(c::TAG_SPAWN_POINT) }; n_spawn;
		n_spawn = n_spawn.next_sibling(c::TAG_SPAWN_POINT)) {

		byte l_sprite_set{ n_spawn.attribute(c::TAG_NPC_BUNDLE) ?
			parse_numeric_byte(n_spawn.attribute(c::TAG_NPC_BUNDLE).as_string()) :
			lc_spawn_sprite_sets.at(spawnspritesetno)
		};

		l_game.m_spawn_locations.push_back(fe::Spawn_location(
			parse_numeric_byte(n_spawn.attribute(c::ATTR_CHUNK_ID).as_string()),
			parse_numeric_byte(n_spawn.attribute(c::ATTR_SCREEN_ID).as_string()),
			parse_numeric_byte(n_spawn.attribute(c::ATTR_STAGE_ID).as_string()),
			parse_numeric_byte(n_spawn.attribute(c::ATTR_X).as_string()),
			parse_numeric_byte(n_spawn.attribute(c::ATTR_Y).as_string()),
			l_sprite_set
		));
		++spawnspritesetno;
	}

	// extract push-block parameters
	auto n_push_block{ n_root.child(c::TAG_PUSH_BLOCK) };

	l_game.m_push_block = fe::Push_block_parameters(
		parse_numeric_byte(n_push_block.attribute(c::ATTR_STAGE_ID).as_string()),
		parse_numeric_byte(n_push_block.attribute(c::ATTR_SCREEN_ID).as_string()),
		parse_numeric_byte(n_push_block.attribute(c::ATTR_X).as_string()),
		parse_numeric_byte(n_push_block.attribute(c::ATTR_Y).as_string()),
		parse_numeric_byte(n_push_block.attribute(c::ATTR_BLOCK_COUNT).as_string()),
		parse_numeric_byte(n_push_block.attribute(c::ATTR_SOURCE_BLOCK0).as_string()),
		parse_numeric_byte(n_push_block.attribute(c::ATTR_SOURCE_BLOCK1).as_string()),
		parse_numeric_byte(n_push_block.attribute(c::ATTR_TARGET_BLOCK0).as_string()),
		parse_numeric_byte(n_push_block.attribute(c::ATTR_TARGET_BLOCK1).as_string()),
		parse_numeric_byte(n_push_block.attribute(c::ATTR_DELTA_X).as_string()),
		parse_numeric_byte(n_push_block.attribute(c::ATTR_DRAW_BLOCK).as_string()),
		parse_numeric_byte(n_push_block.attribute(c::ATTR_COVER_X).as_string()),
		parse_numeric_byte(n_push_block.attribute(c::ATTR_COVER_Y).as_string())
	);

	// check if attribute exists, to be backward compatible with beta-1
	// we make sure the default constructor populates the vector if not
	auto n_jump_on = n_root.child(c::TAG_JUMP_ON_ANIMATION);
	if (n_jump_on)
		l_game.m_jump_on_animation = parse_byte_list(
			n_jump_on.attribute(c::TAG_METATILES).as_string()
		);

	// if building scenes are not set (pre beta-5), extract them from ROM
	// after the import
	auto n_bscenes = n_root.child(c::TAG_BUILDING_SCENES);
	if (n_bscenes) {
		for (auto n_scene{ n_bscenes.child(c::TAG_SCENE) }; n_scene;
			n_scene = n_scene.next_sibling(c::TAG_SCENE)) {

			l_game.m_building_scenes.push_back(fe::Scene(
				parse_numeric(n_scene.attribute(c::ATTR_DEFAULT_PALETTE).as_string()),
				parse_numeric(n_scene.attribute(c::ATTR_TILESET).as_string()),
				parse_numeric(n_scene.attribute(c::ATTR_MUSIC).as_string()),
				parse_numeric_byte(n_scene.attribute(c::ATTR_X).as_string()),
				parse_numeric_byte(n_scene.attribute(c::ATTR_Y).as_string())
			));
		}
	}

	// if collision boxes are not defined, extract from ROM post-import
	auto n_coll_boxes{ n_root.child(c::TAG_COLLISION_BOXES) };
	if (n_coll_boxes) {
		auto& boxes{ l_game.m_sprite_meta.m_collision_boxes };

		for (auto n_box{ n_coll_boxes.child(c::TAG_COLLISION_BOX) }; n_box;
			n_box = n_box.next_sibling(c::TAG_COLLISION_BOX)) {
			boxes.push_back(fe::CollisionShape{
				.w = parse_numeric_byte(n_box.attribute(c::ATTR_W).as_string()),
				.h = parse_numeric_byte(n_box.attribute(c::ATTR_H).as_string())
				});
		}
	}

	// if sprite metadata is not defined, extract from ROM post-import
	auto n_sprite_metas{ n_root.child(c::TAG_SPRITE_METADATA) };
	if (n_sprite_metas) {
		auto& sprite_metas{ l_game.m_sprite_meta.m_sprite_meta };

		for (auto n_sprite_meta{ n_sprite_metas.child(c::TAG_SPRITE) }; n_sprite_meta;
			n_sprite_meta = n_sprite_meta.next_sibling(c::TAG_SPRITE)) {
			sprite_metas.push_back(fe::SpriteMetadata{
				.m_interaction_box {
					.x_offset = parse_numeric_byte(n_sprite_meta.attribute(c::ATTR_INTERACT_X).as_string()),
					.y_offset = parse_numeric_byte(n_sprite_meta.attribute(c::ATTR_INTERACT_Y).as_string()),
					.w = parse_numeric_byte(n_sprite_meta.attribute(c::ATTR_INTERACT_W).as_string()),
					.h = parse_numeric_byte(n_sprite_meta.attribute(c::ATTR_INTERACT_H).as_string())
				},
				.m_weapon_box {
					.w = parse_numeric_byte(n_sprite_meta.attribute(c::ATTR_WEAPON_BOX_W).as_string()),
					.h = parse_numeric_byte(n_sprite_meta.attribute(c::ATTR_WEAPON_BOX_H).as_string())
				},
				.m_collision_box_index = parse_numeric_byte(n_sprite_meta.attribute(c::ATTR_COLLISION_INDEX).as_string()),
				.m_type = parse_numeric_byte(n_sprite_meta.attribute(c::ATTR_TYPE).as_string())
				});
		}
	}

	// if palette to music map is not defined, extract from ROM post-import
	auto n_pal2mus{ n_root.child(c::TAG_PALETTE_TO_MUSIC) };
	if (n_pal2mus) {
		auto& slots{ l_game.m_pal_to_music.m_slots };

		for (auto n_slot{ n_pal2mus.child(c::TAG_SLOT) }; n_slot;
			n_slot = n_slot.next_sibling(c::TAG_SLOT)) {
			slots.push_back(fe::PaletteMusicSlot(
				parse_numeric_byte(n_slot.attribute(c::TAG_PALETTE).as_string()),
				parse_numeric_byte(n_slot.attribute(c::ATTR_MUSIC).as_string())
			));
		}
	}

	// if fog is not defined, use the default values for the fog-struct's constructor
	auto n_fog{ n_root.child(c::TAG_FOG) };
	if (n_fog) {
		l_game.m_fog = fe::Fog(
			parse_numeric_byte(n_fog.attribute(c::ATTR_CHUNK_ID).as_string()),
			parse_numeric_byte(n_fog.attribute(c::TAG_PALETTE).as_string())
		);
	}

	// if tilesets are not defined, extract from rom post-import
	auto n_tilesets{ n_root.child(c::TAG_TILESETS) };
	if (n_tilesets) {

		for (auto n_tileset{ n_tilesets.child(c::TAG_TILESET) }; n_tileset;
			n_tileset = n_tileset.next_sibling(c::TAG_TILESET)) {

			std::size_t l_ppu_start_idx{ parse_numeric(n_tileset.attribute(c::ATTR_PPU_START_IDX).as_string()) };
			std::vector<klib::NES_tile> l_tiles;

			for (auto n_chr_tile{ n_tileset.child(c::TAG_CHR_TILE) }; n_chr_tile;
				n_chr_tile = n_chr_tile.next_sibling(c::TAG_CHR_TILE)) {
				l_tiles.push_back(klib::NES_tile(parse_byte_list(n_chr_tile.attribute(c::ATTR_BYTES).as_string())));
			}

			l_game.m_tilesets.push_back(fe::Tileset(l_ppu_start_idx, l_tiles));
		}
	}

	// if tilesets are not defined, extract from rom post-import
	auto n_chrbanks{ n_root.child(c::TAG_CHR_BANKS) };
	if (n_chrbanks) {
		// set the script font variant if it exists
		if (n_chrbanks.attribute(c::ATTR_FONT_VARIANT))
			l_game.m_gfx_manager.m_font_variant = klib::str::parse_enum_ci<fe::ScriptFontVariant>(
				n_chrbanks.attribute(c::ATTR_FONT_VARIANT).as_string());
		else
			l_game.m_gfx_manager.m_font_variant = fe::ScriptFontVariant::None;

		for (auto n_chrbank{ n_chrbanks.child(c::TAG_CHR_BANK) }; n_chrbank;
			n_chrbank = n_chrbank.next_sibling(c::TAG_CHR_BANK)) {

			std::string chrbankid{ n_chrbank.attribute(c::ATTR_ID).as_string() };
			klib::NESTileFormat format{ klib::NESTileFormat::TwoBPP };
			if (n_chrbank.attribute(c::ATTR_FORMAT))
				format = klib::str::parse_enum_ci<klib::NESTileFormat>(n_chrbank.attribute(c::ATTR_FORMAT).as_string());

			std::vector<klib::NES_tile> l_tiles;

			for (auto n_chr_tile{ n_chrbank.child(c::TAG_CHR_TILE) }; n_chr_tile;
				n_chr_tile = n_chr_tile.next_sibling(c::TAG_CHR_TILE)) {
				l_tiles.push_back(klib::NES_tile(parse_byte_list(n_chr_tile.attribute(c::ATTR_BYTES).as_string()), 0, format));
			}
			l_game.m_gfx_manager.set_chr_bank(chrbankid, l_tiles);
			l_game.m_gfx_manager.set_chr_bank_format(chrbankid, format);
		}
	}

	// if gfx images are note defined, extract from rom post-import
	auto n_images{ n_root.child(c::TAG_GFX_IMAGES) };
	if (n_images) {
		for (auto n_image{ n_images.child(c::TAG_GFX_IMAGE) }; n_image;
			n_image = n_image.next_sibling(c::TAG_GFX_IMAGE)) {

			std::string gfx_id{ n_image.attribute(c::ATTR_ID).as_string() };
			if (n_image.attribute(c::TAG_PALETTE)) {
				l_game.m_gfx_manager.set_palette(gfx_id,
					parse_byte_list(n_image.attribute(c::TAG_PALETTE).as_string()));
			}

			auto n_tilemap{ n_image.child(c::TAG_TILEMAP) };
			if (n_tilemap) {
				std::vector<std::vector<byte>> l_tilemap;

				for (auto n_row{ n_tilemap.child(c::TAG_ROW) }; n_row;
					n_row = n_row.next_sibling(c::TAG_ROW)) {
					l_tilemap.push_back(
						parse_byte_list(n_row.attribute(c::ATTR_BYTES).as_string())
					);
				}

				l_game.m_gfx_manager.set_tilemap(gfx_id, l_tilemap);
			}

			auto n_attr_table{ n_image.child(c::TAG_GFX_ATTRTABLE) };
			if (n_attr_table) {
				std::vector<std::vector<byte>> l_attr_table;

				for (auto n_row{ n_attr_table.child(c::TAG_ROW) }; n_row;
					n_row = n_row.next_sibling(c::TAG_ROW)) {
					l_attr_table.push_back(
						parse_byte_list(n_row.attribute(c::ATTR_BYTES).as_string())
					);
				}

				l_game.m_gfx_manager.set_attribute_table(gfx_id, l_attr_table);
			}

		}
	}

	// extract worlds
	auto n_chunks = n_root.child(c::TAG_CHUNKS);
	for (auto n_chunk{ n_chunks.child(c::TAG_CHUNK) }; n_chunk;
		n_chunk = n_chunk.next_sibling(c::TAG_CHUNK)) {

		fe::Chunk l_chunk;

		// extract chunk-level metadata

		// chunk scene values
		// if any are missing (pre beta-5) they will be loaded from ROM after the xml load
		l_chunk.m_scene.m_palette = parse_numeric_byte(n_chunk.attribute(c::ATTR_DEFAULT_PALETTE).as_string());

		auto n_scene_tileset{ n_chunk.attribute(c::ATTR_TILESET) };
		if (n_scene_tileset)
			l_chunk.m_scene.m_tileset = parse_numeric_byte(n_chunk.attribute(c::ATTR_TILESET).as_string());

		auto n_scene_music{ n_chunk.attribute(c::ATTR_MUSIC) };
		if (n_scene_music)
			l_chunk.m_scene.m_music = parse_numeric_byte(n_chunk.attribute(c::ATTR_MUSIC).as_string());

		auto n_scene_x{ n_chunk.attribute(c::ATTR_X) };
		if (n_scene_x)
			l_chunk.m_scene.m_x = parse_numeric_byte(n_chunk.attribute(c::ATTR_X).as_string());

		auto n_scene_y{ n_chunk.attribute(c::ATTR_Y) };
		if (n_scene_y)
			l_chunk.m_scene.m_y = parse_numeric_byte(n_chunk.attribute(c::ATTR_Y).as_string());

		// mattock animation
		l_chunk.m_mattock_animation = parse_byte_list(n_chunk.attribute(c::ATTR_MATTOCK_ANIMATION).as_string());

		// chunk metatile definitions
		auto n_metatiles{ n_chunk.child(c::TAG_METATILES) };
		for (auto n_metatile{ n_metatiles.child(c::TAG_METATILE) }; n_metatile;
			n_metatile = n_metatile.next_sibling(c::TAG_METATILE)) {
			const auto l_tilemap_bytes{ parse_byte_list(n_metatile.attribute(c::TAG_TILEMAP).as_string()) };

			l_chunk.m_metatiles.push_back(fe::Metatile(
				l_tilemap_bytes.at(0),
				l_tilemap_bytes.at(1),
				l_tilemap_bytes.at(2),
				l_tilemap_bytes.at(3),
				parse_numeric_byte(n_metatile.attribute(c::ATTR_MT_PAL_TL).as_string()),
				parse_numeric_byte(n_metatile.attribute(c::ATTR_MT_PAL_TR).as_string()),
				parse_numeric_byte(n_metatile.attribute(c::ATTR_MT_PAL_BL).as_string()),
				parse_numeric_byte(n_metatile.attribute(c::ATTR_MT_PAL_BR).as_string()),
				parse_numeric_byte(n_metatile.attribute(c::ATTR_MT_PROPERTY).as_string())
			));
		}

		// parse screens

		auto n_screens{ n_chunk.child(c::TAG_SCREENS) };
		for (auto n_screen{ n_screens.child(c::TAG_SCREEN) }; n_screen; n_screen = n_screen.next_sibling(c::TAG_SCREEN)) {
			fe::Screen l_screen;

			// screen metadata

			// scrolling
			if (n_screen.attribute(c::ATTR_SCREEN_ID_LEFT))
				l_screen.m_scroll_left = parse_numeric_byte(n_screen.attribute(c::ATTR_SCREEN_ID_LEFT).as_string());
			if (n_screen.attribute(c::ATTR_SCREEN_ID_RIGHT))
				l_screen.m_scroll_right = parse_numeric_byte(n_screen.attribute(c::ATTR_SCREEN_ID_RIGHT).as_string());
			if (n_screen.attribute(c::ATTR_SCREEN_ID_UP))
				l_screen.m_scroll_up = parse_numeric_byte(n_screen.attribute(c::ATTR_SCREEN_ID_UP).as_string());
			if (n_screen.attribute(c::ATTR_SCREEN_ID_DOWN))
				l_screen.m_scroll_down = parse_numeric_byte(n_screen.attribute(c::ATTR_SCREEN_ID_DOWN).as_string());

			// optional command byte originating from the sprite data
			if (n_screen.attribute(c::ATTR_SPRITE_COMM_BYTE))
				l_screen.m_sprite_set.m_command_byte = parse_numeric_byte(n_screen.attribute(c::ATTR_SPRITE_COMM_BYTE).as_string());

			// optional sameworld-transition override
			auto n_scr_sw_trans{ n_screen.child(c::TAG_SCREEN_INTERCHUNK_TRANSTION) };
			if (n_scr_sw_trans)
				l_screen.m_interchunk_scroll = fe::InterChunkScroll(
					parse_numeric_byte(n_scr_sw_trans.attribute(c::ATTR_DEST_SCREEN_NO).as_string()),
					parse_numeric_byte(n_scr_sw_trans.attribute(c::ATTR_DEST_X).as_string()),
					parse_numeric_byte(n_scr_sw_trans.attribute(c::ATTR_DEST_Y).as_string()),
					parse_numeric_byte(n_scr_sw_trans.attribute(c::ATTR_DEST_PALETTE).as_string()));

			// optional otherworld-transition override
			auto n_scr_ow_trans{ n_screen.child(c::TAG_SCREEN_INTRACHUNK_TRANSTION) };
			if (n_scr_ow_trans)
				l_screen.m_intrachunk_scroll = fe::IntraChunkScroll(
					parse_numeric_byte(n_scr_ow_trans.attribute(c::ATTR_CHUNK_ID).as_string()),
					parse_numeric_byte(n_scr_ow_trans.attribute(c::ATTR_DEST_SCREEN_NO).as_string()),
					parse_numeric_byte(n_scr_ow_trans.attribute(c::ATTR_DEST_X).as_string()),
					parse_numeric_byte(n_scr_ow_trans.attribute(c::ATTR_DEST_Y).as_string()),
					parse_numeric_byte(n_scr_ow_trans.attribute(c::ATTR_DEST_PALETTE).as_string()));

			auto n_scr_tilemap{ n_screen.child(c::TAG_TILEMAP) };
			for (auto n_scr_tl_row{ n_scr_tilemap.first_child() }; n_scr_tl_row; n_scr_tl_row = n_scr_tl_row.next_sibling())
				l_screen.m_tilemap.push_back(parse_byte_list(n_scr_tl_row.attribute(c::ATTR_BYTES).as_string()));

			// screen sprites
			auto n_sprites{ n_screen.child(c::TAG_SPRITES) };
			for (auto n_sprite{ n_sprites.child(c::TAG_SPRITE) }; n_sprite; n_sprite = n_sprite.next_sibling(c::TAG_SPRITE)) {
				if (n_sprite.attribute(c::ATTR_TEXT_ID))
					l_screen.m_sprite_set.push_back(fe::Sprite(
						parse_numeric_byte(n_sprite.attribute(c::ATTR_ID).as_string()),
						parse_numeric_byte(n_sprite.attribute(c::ATTR_X).as_string()),
						parse_numeric_byte(n_sprite.attribute(c::ATTR_Y).as_string()),
						parse_numeric_byte(n_sprite.attribute(c::ATTR_TEXT_ID).as_string())));
				else
					l_screen.m_sprite_set.push_back(fe::Sprite(
						parse_numeric_byte(n_sprite.attribute(c::ATTR_ID).as_string()),
						parse_numeric_byte(n_sprite.attribute(c::ATTR_X).as_string()),
						parse_numeric_byte(n_sprite.attribute(c::ATTR_Y).as_string())
					));
			}

			// screen doors
			auto n_doors{ n_screen.child(c::TAG_DOORS) };
			for (auto n_door{ n_doors.child(c::TAG_DOOR) }; n_door; n_door = n_door.next_sibling(c::TAG_DOOR)) {
				fe::DoorType l_sc_door_type{ text_to_doortype(n_door.attribute(c::ATTR_TYPE).as_string()) };
				byte l_sc_door_x{ parse_numeric_byte(n_door.attribute(c::ATTR_X).as_string()) };
				byte l_sc_door_y{ parse_numeric_byte(n_door.attribute(c::ATTR_Y).as_string()) };
				byte l_sc_door_dest_x{ parse_numeric_byte(n_door.attribute(c::ATTR_DEST_X).as_string()) };
				byte l_sc_door_dest_y{ parse_numeric_byte(n_door.attribute(c::ATTR_DEST_Y).as_string()) };
				byte l_sc_door_dest_screen{ n_door.attribute(c::ATTR_DEST_SCREEN_NO) ? parse_numeric_byte(n_door.attribute(c::ATTR_DEST_SCREEN_NO).as_string()) : static_cast<byte>(0) };
				byte l_sc_door_dest_palette{ n_door.attribute(c::ATTR_DEST_PALETTE) ? parse_numeric_byte(n_door.attribute(c::ATTR_DEST_PALETTE).as_string()) : static_cast<byte>(0) };
				byte l_sc_door_npc_bundle_no{ n_door.attribute(c::ATTR_DEST_PARAM_ID) ? parse_numeric_byte(n_door.attribute(c::ATTR_DEST_PARAM_ID).as_string()) : static_cast<byte>(0) };
				byte l_sc_door_unk_byte{ n_door.attribute(c::ATTR_UNKNOWN_BYTE) ? parse_numeric_byte(n_door.attribute(c::ATTR_UNKNOWN_BYTE).as_string()) : static_cast<byte>(0) };
				byte l_sc_door_req{ n_door.attribute(c::ATTR_REQUIREMENT) ? parse_numeric_byte(n_door.attribute(c::ATTR_REQUIREMENT).as_string()) : static_cast<byte>(0) };

				l_screen.m_doors.push_back(fe::Door(l_sc_door_type, l_sc_door_x, l_sc_door_y, l_sc_door_dest_x, l_sc_door_dest_y, l_sc_door_req,
					l_sc_door_dest_palette, l_sc_door_npc_bundle_no, l_sc_door_dest_screen, l_sc_door_unk_byte));
			}

			l_chunk.m_screens.push_back(l_screen);
		}

		l_game.m_chunks.push_back(l_chunk);
	}

	// extract sprite gfx if it is defined in the xml, otherwise read from rom bytes afterward
	auto n_sprite_gfx{ n_root.child(c::TAG_SPRITE_GFX) };
	if (n_sprite_gfx) {

		// extract sprite start frames
		auto n_npc_start_frames{ n_sprite_gfx.child(c::TAG_NPC_START_FRAMES) };
		for (auto n_start_frame{ n_npc_start_frames.child(c::TAG_SPRITE) }; n_start_frame;
			n_start_frame = n_start_frame.next_sibling(c::TAG_SPRITE)) {
			l_game.m_sprite_gfx_manager.npc_start_frames.push_back(
				parse_numeric(n_start_frame.attribute(c::ATTR_NPC_FRAME_NO).as_string()));
		}

		// extract sprite update handler map
		auto n_npc_upd_handlers{ n_sprite_gfx.child(c::TAG_NPC_UPDATE_HANDLERS) };
		for (auto n_handler{ n_npc_upd_handlers.child(c::TAG_SPRITE) }; n_handler;
			n_handler = n_handler.next_sibling(c::TAG_SPRITE)) {
			l_game.m_sprite_gfx_manager.sprite_id_to_handler_id.push_back(
				parse_numeric(n_handler.attribute(c::ATTR_HANDLER).as_string()));
		}

		// extract shield load lists
		auto n_shield_lls{ n_sprite_gfx.child(c::TAG_SHIELD_LOAD_LISTS) };
		for (auto n_load_list{ n_shield_lls.child(c::TAG_LOAD_LIST) }; n_load_list;
			n_load_list = n_load_list.next_sibling(c::TAG_LOAD_LIST)) {
			l_game.m_sprite_gfx_manager.m_shield_load_lists.push_back(
				parse_byte_list(n_load_list.attribute(c::ATTR_BYTES).as_string()));
		}

		// extract shield frame indexes
		auto n_shield_frame_idxs{ n_sprite_gfx.child(c::TAG_SHIELD_FRAME_INDEXES) };
		l_game.m_sprite_gfx_manager.shield_frame_indexes = parse_byte_list(
			n_shield_frame_idxs.attribute(c::TAG_FRAMES).as_string()
		);

		// extract chr-banks and frames
		l_game.m_sprite_gfx_manager.c_npcs = read_sprite_gfx_container(n_sprite_gfx.child(c::TAG_NPC_GFX), true);
		l_game.m_sprite_gfx_manager.c_player = read_sprite_gfx_container(n_sprite_gfx.child(c::TAG_PLAYER_GFX));
		l_game.m_sprite_gfx_manager.c_portraits = read_sprite_gfx_container(n_sprite_gfx.child(c::TAG_PORTRAIT_GFX));

	}

	// extract cinematic data if defined in the xml, otherwise read from rom bytes afterward
	auto n_cinematic{ n_root.child(c::TAG_CINEMATIC) };
	read_cinematic_data(n_cinematic, l_game);

	return l_game;
}

void fe::xml::read_cinematic_data(pugi::xml_node p_node, fe::Game& p_game) {
	if (!p_node)
		return;

	auto& cinematic{ p_game.cinematic };

	// parse chr bank
	auto n_chr_bank{ p_node.child(c::TAG_CHR_BANK) };
	if (n_chr_bank)
		cinematic.tiles = read_chr_bank(n_chr_bank);

	// parse animation frames
	auto n_frames{ p_node.child(c::TAG_FRAMES) };
	if (n_frames) {
		for (auto n_frame{ n_frames.child(c::TAG_FRAME) }; n_frame;
			n_frame = n_frame.next_sibling(c::TAG_FRAME))
			cinematic.frames.push_back(read_frame(n_frame));
	}

	// parse sprite palettes
	auto n_intro_pal{ p_node.child(c::TAG_SPRITE_PALETTE_INTRO) };
	if (n_intro_pal)
		cinematic.sprite_palette_intro = parse_byte_list(n_intro_pal.attribute(c::ATTR_BYTES).as_string());
	auto n_outro_pal{ p_node.child(c::TAG_SPRITE_PALETTE_OUTRO) };
	if (n_outro_pal)
		cinematic.sprite_palette_outro = parse_byte_list(n_outro_pal.attribute(c::ATTR_BYTES).as_string());

	// parse waterfall
	auto n_waterfall{ p_node.child(c::TAG_WATERFALL) };
	if (n_waterfall) {
		cinematic.waterfall_position.x = parse_numeric_byte(n_waterfall.attribute(c::ATTR_X).as_string());
		cinematic.waterfall_position.y = parse_numeric_byte(n_waterfall.attribute(c::ATTR_Y).as_string());
	}

	// parse ripples
	auto n_ripples{ p_node.child(c::TAG_RIPPLES) };
	if (n_ripples) {
		for (auto n_ripple{ n_ripples.child(c::TAG_RIPPLE) }; n_ripple;
			n_ripple = n_ripple.next_sibling(c::TAG_RIPPLE)) {
			fe::SplashRippleAnimationData ripple;
			ripple.initial_position.x = parse_numeric_byte(n_ripple.attribute(c::ATTR_X).as_string());
			ripple.initial_position.y = parse_numeric_byte(n_ripple.attribute(c::ATTR_Y).as_string());
			ripple.velocity.vel_x = n_ripple.attribute(c::ATTR_VELOCITY_X).as_int();
			ripple.velocity.vel_y = n_ripple.attribute(c::ATTR_VELOCITY_Y).as_int();
			cinematic.ripple_data.push_back(ripple);
		}
	}

	// parse player animations
	auto n_anims{ p_node.child(c::TAG_PLAYER_ANIMATIONS) };
	if (n_anims) {
		for (auto n_anim{ n_anims.child(c::TAG_PLAYER_ANIMATION) }; n_anim;
			n_anim = n_anim.next_sibling(c::TAG_PLAYER_ANIMATION)) {
			fe::SplashPlayerAnimationData anim;
			anim.initial_position.x = parse_numeric_byte(n_anim.attribute(c::ATTR_X).as_string());
			anim.initial_position.y = parse_numeric_byte(n_anim.attribute(c::ATTR_Y).as_string());

			auto n_depths{ n_anim.child(c::TAG_DEPTH_STAGES) };
			for (auto n_depth{ n_depths.child(c::TAG_DEPTH_STAGE) }; n_depth;
				n_depth = n_depth.next_sibling(c::TAG_DEPTH_STAGE)) {
				fe::DepthState stage{};

				stage.y_threshold = parse_numeric_byte(n_depth.attribute(c::ATTR_CUTOFF_Y).as_string());
				stage.velocity.vel_x = n_depth.attribute(c::ATTR_VELOCITY_X).as_int();
				stage.velocity.vel_y = n_depth.attribute(c::ATTR_VELOCITY_Y).as_int();

				anim.depth_stages.push_back(stage);
			}

			cinematic.player_data.push_back(anim);
		}
	}
}

pugi::xml_document fe::xml::save_game_xml(const fe::Game& p_game) {

	// create document object
	pugi::xml_document doc;

	// add comments about editor
	auto n_comments = doc.append_child(pugi::node_comment);
	n_comments.set_value(c::COMMENTS_ROOT);

	auto n_metadata = doc.append_child(c::TAG_ROOT);
	n_metadata.append_attribute(c::ATTR_ROOT_VERSION);
	n_metadata.attribute(c::ATTR_ROOT_VERSION).set_value(fe::c::APP_VERSION);
	n_metadata.append_attribute(c::ATTR_ROOT_SW_DOOR_TYPE);
	n_metadata.attribute(c::ATTR_ROOT_SW_DOOR_TYPE).set_value(klib::str::enum_to_string(p_game.m_sw_door_type));
	n_metadata.append_attribute(c::ATTR_ROOT_TILESET_TYPE);
	n_metadata.attribute(c::ATTR_ROOT_TILESET_TYPE).set_value(klib::str::enum_to_string(p_game.m_tileset_type));
	n_metadata.append_attribute(c::ATTR_ROOT_PALETTE_TYPE);
	n_metadata.attribute(c::ATTR_ROOT_PALETTE_TYPE).set_value(klib::str::enum_to_string(p_game.m_palette_type));
	n_metadata.append_attribute(c::ATTR_ROOT_IO_CHR_TYPE);
	n_metadata.attribute(c::ATTR_ROOT_IO_CHR_TYPE).set_value(klib::str::enum_to_string(p_game.m_gfx_manager.m_io_chr_type));

	// game metadata

	// for each stage
	auto n_stages = n_metadata.append_child(c::TAG_STAGES);

	n_stages.append_attribute(c::ATTR_SCREEN_ID);
	n_stages.attribute(c::ATTR_SCREEN_ID).set_value(p_game.m_stages.m_start_screen);
	n_stages.append_attribute(c::ATTR_X);
	n_stages.attribute(c::ATTR_X).set_value(p_game.m_stages.m_start_x);
	n_stages.append_attribute(c::ATTR_Y);
	n_stages.attribute(c::ATTR_Y).set_value(p_game.m_stages.m_start_y);
	n_stages.append_attribute(c::ATTR_HP);
	n_stages.attribute(c::ATTR_HP).set_value(p_game.m_stages.m_start_hp);

	for (std::size_t i{ 0 }; i < p_game.m_stages.m_stages.size(); ++i) {
		auto n_stage = n_stages.append_child(c::TAG_STAGE);
		n_stage.append_attribute(c::ATTR_NO);
		n_stage.attribute(c::ATTR_NO).set_value(i);
		n_stage.append_attribute(c::ATTR_CHUNK_ID);
		n_stage.attribute(c::ATTR_CHUNK_ID).set_value(p_game.m_stages.m_stages[i].m_world_id);
		n_stage.append_attribute(c::ATTR_PREV_STAGE);
		n_stage.attribute(c::ATTR_PREV_STAGE).set_value(p_game.m_stages.m_stages[i].m_prev_stage);
		n_stage.append_attribute(c::ATTR_PREV_SCREEN);
		n_stage.attribute(c::ATTR_PREV_SCREEN).set_value(p_game.m_stages.m_stages[i].m_prev_screen);
		n_stage.append_attribute(c::ATTR_PREV_REQ);
		n_stage.attribute(c::ATTR_PREV_REQ).set_value(byte_to_hex(p_game.m_stages.m_stages[i].m_prev_requirement));
		n_stage.append_attribute(c::ATTR_NEXT_STAGE);
		n_stage.attribute(c::ATTR_NEXT_STAGE).set_value(p_game.m_stages.m_stages[i].m_next_stage);
		n_stage.append_attribute(c::ATTR_NEXT_SCREEN);
		n_stage.attribute(c::ATTR_NEXT_SCREEN).set_value(p_game.m_stages.m_stages[i].m_next_screen);
		n_stage.append_attribute(c::ATTR_NEXT_REQ);
		n_stage.attribute(c::ATTR_NEXT_REQ).set_value(byte_to_hex(p_game.m_stages.m_stages[i].m_next_requirement));
	}

	// for each palette
	auto n_palettes{ n_metadata.append_child(c::TAG_PALETTES) };

	for (std::size_t i{ 0 }; i < p_game.m_palettes.size(); ++i) {
		auto n_palette{ n_palettes.append_child(c::TAG_PALETTE) };
		n_palette.append_attribute(c::ATTR_NO);
		n_palette.attribute(c::ATTR_NO).set_value(i);
		n_palette.append_attribute(c::ATTR_BYTES);
		n_palette.attribute(c::ATTR_BYTES).set_value(join_bytes(p_game.m_palettes[i], true));

		n_palette.append_attribute(c::ATTR_HUD_ATTR_INDEX);
		n_palette.attribute(c::ATTR_HUD_ATTR_INDEX).set_value(
			byte_to_hex(p_game.m_hud_attributes.m_palette_to_hud_idx.at(i))
		);
	}

	// for each hud attribute
	auto n_hud_atts{ n_metadata.append_child(c::TAG_HUD_ATTRIBUTES) };
	const auto& l_hatts{ p_game.m_hud_attributes.m_hud_attributes };

	for (std::size_t i{ 0 }; i < l_hatts.size(); ++i) {
		auto n_hud_att{ n_hud_atts.append_child(c::TAG_HUD_ATTRIBUTE) };

		n_hud_att.append_attribute(c::ATTR_NO);
		n_hud_att.attribute(c::ATTR_NO).set_value(i);

		n_hud_att.append_attribute(c::ATTR_MT_PAL_TL);
		n_hud_att.attribute(c::ATTR_MT_PAL_TL).set_value(byte_to_hex(l_hatts[i].m_tl));
		n_hud_att.append_attribute(c::ATTR_MT_PAL_TR);
		n_hud_att.attribute(c::ATTR_MT_PAL_TR).set_value(byte_to_hex(l_hatts[i].m_tr));
		n_hud_att.append_attribute(c::ATTR_MT_PAL_BL);
		n_hud_att.attribute(c::ATTR_MT_PAL_BL).set_value(byte_to_hex(l_hatts[i].m_bl));
		n_hud_att.append_attribute(c::ATTR_MT_PAL_BR);
		n_hud_att.attribute(c::ATTR_MT_PAL_BR).set_value(byte_to_hex(l_hatts[i].m_br));
	}

	// for each npc-bundle
	auto n_bundles{ n_metadata.append_child(c::TAG_NPC_BUNDLES) };

	for (std::size_t i{ 0 }; i < p_game.m_npc_bundles.size(); ++i) {
		auto n_bundle{ n_bundles.append_child(c::TAG_NPC_BUNDLE) };

		const auto& l_bundle{ p_game.m_npc_bundles[i] };

		n_bundle.append_attribute(c::ATTR_NO);
		n_bundle.attribute(c::ATTR_NO).set_value(i);

		if (l_bundle.m_command_byte.has_value()) {
			n_bundle.append_attribute(c::ATTR_SPRITE_COMM_BYTE);
			n_bundle.attribute(c::ATTR_SPRITE_COMM_BYTE).set_value(byte_to_hex(l_bundle.m_command_byte.value()));
		}

		for (std::size_t s{ 0 }; s < l_bundle.m_sprites.size(); ++s) {
			auto n_bld_sprite{ n_bundle.append_child(c::TAG_SPRITE) };

			n_bld_sprite.append_attribute(c::ATTR_NO);
			n_bld_sprite.attribute(c::ATTR_NO).set_value(s);

			n_bld_sprite.append_attribute(c::ATTR_ID);
			n_bld_sprite.attribute(c::ATTR_ID).set_value(l_bundle.m_sprites[s].m_id);

			n_bld_sprite.append_attribute(c::ATTR_X);
			n_bld_sprite.attribute(c::ATTR_X).set_value(l_bundle.m_sprites[s].m_x);

			n_bld_sprite.append_attribute(c::ATTR_Y);
			n_bld_sprite.attribute(c::ATTR_Y).set_value(l_bundle.m_sprites[s].m_y);

			if (l_bundle.m_sprites[s].m_text_id.has_value()) {
				n_bld_sprite.append_attribute(c::ATTR_TEXT_ID);
				n_bld_sprite.attribute(c::ATTR_TEXT_ID).set_value(byte_to_hex(l_bundle.m_sprites[s].m_text_id.value()));
			}
		}

	}

	// for each spawn point
	auto n_spawns{ n_metadata.append_child(c::TAG_SPAWN_POINTS) };

	for (std::size_t i{ 0 }; i < p_game.m_spawn_locations.size(); ++i) {
		const auto& l_sl{ p_game.m_spawn_locations[i] };

		auto n_spawn{ n_spawns.append_child(c::TAG_SPAWN_POINT) };

		n_spawn.append_attribute(c::ATTR_NO);
		n_spawn.attribute(c::ATTR_NO).set_value(i);

		n_spawn.append_attribute(c::ATTR_CHUNK_ID);
		n_spawn.attribute(c::ATTR_CHUNK_ID).set_value(l_sl.m_world);
		n_spawn.append_attribute(c::ATTR_STAGE_ID);
		n_spawn.attribute(c::ATTR_STAGE_ID).set_value(l_sl.m_stage);
		n_spawn.append_attribute(c::ATTR_SCREEN_ID);
		n_spawn.attribute(c::ATTR_SCREEN_ID).set_value(l_sl.m_screen);
		n_spawn.append_attribute(c::ATTR_X);
		n_spawn.attribute(c::ATTR_X).set_value(l_sl.m_x);
		n_spawn.append_attribute(c::ATTR_Y);
		n_spawn.attribute(c::ATTR_Y).set_value(l_sl.m_y);
		n_spawn.append_attribute(c::TAG_NPC_BUNDLE);
		n_spawn.attribute(c::TAG_NPC_BUNDLE).set_value(l_sl.m_sprite_set);
	}

	auto n_push_block{ n_metadata.append_child(c::TAG_PUSH_BLOCK) };

	n_push_block.append_attribute(c::ATTR_STAGE_ID);
	n_push_block.attribute(c::ATTR_STAGE_ID).set_value(p_game.m_push_block.m_stage);
	n_push_block.append_attribute(c::ATTR_SCREEN_ID);
	n_push_block.attribute(c::ATTR_SCREEN_ID).set_value(p_game.m_push_block.m_screen);
	n_push_block.append_attribute(c::ATTR_X);
	n_push_block.attribute(c::ATTR_X).set_value(p_game.m_push_block.m_x);
	n_push_block.append_attribute(c::ATTR_Y);
	n_push_block.attribute(c::ATTR_Y).set_value(p_game.m_push_block.m_y);
	n_push_block.append_attribute(c::ATTR_DRAW_BLOCK);
	n_push_block.attribute(c::ATTR_DRAW_BLOCK).set_value(byte_to_hex(p_game.m_push_block.m_draw_block));
	n_push_block.append_attribute(c::ATTR_DELTA_X);
	n_push_block.attribute(c::ATTR_DELTA_X).set_value(p_game.m_push_block.m_pos_delta);
	n_push_block.append_attribute(c::ATTR_BLOCK_COUNT);
	n_push_block.attribute(c::ATTR_BLOCK_COUNT).set_value(p_game.m_push_block.m_block_count);
	n_push_block.append_attribute(c::ATTR_SOURCE_BLOCK0);
	n_push_block.attribute(c::ATTR_SOURCE_BLOCK0).set_value(byte_to_hex(p_game.m_push_block.m_source_0));
	n_push_block.append_attribute(c::ATTR_SOURCE_BLOCK1);
	n_push_block.attribute(c::ATTR_SOURCE_BLOCK1).set_value(byte_to_hex(p_game.m_push_block.m_source_1));
	n_push_block.append_attribute(c::ATTR_TARGET_BLOCK0);
	n_push_block.attribute(c::ATTR_TARGET_BLOCK0).set_value(byte_to_hex(p_game.m_push_block.m_target_0));
	n_push_block.append_attribute(c::ATTR_TARGET_BLOCK1);
	n_push_block.attribute(c::ATTR_TARGET_BLOCK1).set_value(byte_to_hex(p_game.m_push_block.m_target_1));
	n_push_block.append_attribute(c::ATTR_COVER_X);
	n_push_block.attribute(c::ATTR_COVER_X).set_value(p_game.m_push_block.m_cover_x);
	n_push_block.append_attribute(c::ATTR_COVER_Y);
	n_push_block.attribute(c::ATTR_COVER_Y).set_value(p_game.m_push_block.m_cover_y);

	auto n_jump_on{ n_metadata.append_child(c::TAG_JUMP_ON_ANIMATION) };
	n_jump_on.append_attribute(c::TAG_METATILES);
	n_jump_on.attribute(c::TAG_METATILES).set_value(
		join_bytes(p_game.m_jump_on_animation, true)
	);

	// building room scene data
	auto n_bscenes{ n_metadata.append_child(c::TAG_BUILDING_SCENES) };
	for (std::size_t i{ 0 }; i < p_game.m_building_scenes.size(); ++i) {
		auto n_scene{ n_bscenes.append_child(c::TAG_SCENE) };

		n_scene.append_attribute(c::ATTR_NO);
		n_scene.attribute(c::ATTR_NO).set_value(i);

		n_scene.append_attribute(c::ATTR_DEFAULT_PALETTE);
		n_scene.attribute(c::ATTR_DEFAULT_PALETTE).set_value(
			byte_to_hex(static_cast<byte>(p_game.m_building_scenes[i].m_palette)));

		n_scene.append_attribute(c::ATTR_TILESET);
		n_scene.attribute(c::ATTR_TILESET).set_value(
			byte_to_hex(static_cast<byte>(p_game.m_building_scenes[i].m_tileset)));

		n_scene.append_attribute(c::ATTR_MUSIC);
		n_scene.attribute(c::ATTR_MUSIC).set_value(
			byte_to_hex(static_cast<byte>(p_game.m_building_scenes[i].m_music)));

		n_scene.append_attribute(c::ATTR_X);
		n_scene.attribute(c::ATTR_X).set_value(
			byte_to_hex(p_game.m_building_scenes[i].m_x));

		n_scene.append_attribute(c::ATTR_Y);
		n_scene.attribute(c::ATTR_Y).set_value(
			byte_to_hex(p_game.m_building_scenes[i].m_y));
	}

	// collision boxes and sprite metadata
	auto n_coll_boxes{ n_metadata.append_child(c::TAG_COLLISION_BOXES) };

	const auto& collboxes{ p_game.m_sprite_meta.m_collision_boxes };
	for (std::size_t i{ 0 }; i < collboxes.size(); ++i) {
		auto n_coll_box{ n_coll_boxes.append_child(c::TAG_COLLISION_BOX) };
		n_coll_box.append_attribute(c::ATTR_NO);
		n_coll_box.attribute(c::ATTR_NO).set_value(i);

		n_coll_box.append_attribute(c::ATTR_W);
		n_coll_box.attribute(c::ATTR_W).set_value(collboxes[i].w);

		n_coll_box.append_attribute(c::ATTR_H);
		n_coll_box.attribute(c::ATTR_H).set_value(collboxes[i].h);
	}

	auto n_sprite_metas{ n_metadata.append_child(c::TAG_SPRITE_METADATA) };

	const auto& spr_metas{ p_game.m_sprite_meta.m_sprite_meta };
	for (std::size_t i{ 0 }; i < spr_metas.size(); ++i) {
		auto n_sprite_meta{ n_sprite_metas.append_child(c::TAG_SPRITE) };
		n_sprite_meta.append_attribute(c::ATTR_NO);
		n_sprite_meta.attribute(c::ATTR_NO).set_value(i);

		n_sprite_meta.append_attribute(c::ATTR_TYPE);
		n_sprite_meta.attribute(c::ATTR_TYPE).set_value(spr_metas[i].m_type);

		n_sprite_meta.append_attribute(c::ATTR_COLLISION_INDEX);
		n_sprite_meta.attribute(c::ATTR_COLLISION_INDEX).set_value(spr_metas[i].m_collision_box_index);

		n_sprite_meta.append_attribute(c::ATTR_INTERACT_X);
		n_sprite_meta.attribute(c::ATTR_INTERACT_X).set_value(spr_metas[i].m_interaction_box.x_offset);
		n_sprite_meta.append_attribute(c::ATTR_INTERACT_Y);
		n_sprite_meta.attribute(c::ATTR_INTERACT_Y).set_value(spr_metas[i].m_interaction_box.y_offset);
		n_sprite_meta.append_attribute(c::ATTR_INTERACT_W);
		n_sprite_meta.attribute(c::ATTR_INTERACT_W).set_value(spr_metas[i].m_interaction_box.w);
		n_sprite_meta.append_attribute(c::ATTR_INTERACT_H);
		n_sprite_meta.attribute(c::ATTR_INTERACT_H).set_value(spr_metas[i].m_interaction_box.h);

		n_sprite_meta.append_attribute(c::ATTR_WEAPON_BOX_W);
		n_sprite_meta.attribute(c::ATTR_WEAPON_BOX_W).set_value(spr_metas[i].m_weapon_box.w);
		n_sprite_meta.append_attribute(c::ATTR_WEAPON_BOX_H);
		n_sprite_meta.attribute(c::ATTR_WEAPON_BOX_H).set_value(spr_metas[i].m_weapon_box.h);
	}

	// palette to music slots
	auto n_p2m_slots{ n_metadata.append_child(c::TAG_PALETTE_TO_MUSIC) };

	const auto& slots{ p_game.m_pal_to_music.m_slots };
	for (std::size_t i{ 0 }; i < slots.size(); ++i) {
		auto n_slot{ n_p2m_slots.append_child(c::TAG_SLOT) };
		n_slot.append_attribute(c::ATTR_NO);
		n_slot.attribute(c::ATTR_NO).set_value(i);

		n_slot.append_attribute(c::TAG_PALETTE);
		n_slot.attribute(c::TAG_PALETTE).set_value(byte_to_hex(slots[i].m_palette));

		n_slot.append_attribute(c::ATTR_MUSIC);
		n_slot.attribute(c::ATTR_MUSIC).set_value(byte_to_hex(slots[i].m_music));
	}

	auto n_fog{ n_metadata.append_child(c::TAG_FOG) };
	n_fog.append_attribute(c::ATTR_CHUNK_ID);
	n_fog.attribute(c::ATTR_CHUNK_ID).set_value(byte_to_hex(p_game.m_fog.m_world_no));
	n_fog.append_attribute(c::TAG_PALETTE);
	n_fog.attribute(c::TAG_PALETTE).set_value(byte_to_hex(p_game.m_fog.m_palette_no));

	// for each tileset
	auto n_tilesets{ n_metadata.append_child(c::TAG_TILESETS) };

	for (std::size_t i{ 0 }; i < p_game.m_tilesets.size(); ++i) {
		auto n_tileset{ n_tilesets.append_child(c::TAG_TILESET) };
		n_tileset.append_attribute(c::ATTR_NO);
		n_tileset.attribute(c::ATTR_NO).set_value(i);
		n_tileset.append_attribute(c::ATTR_PPU_START_IDX);
		n_tileset.attribute(c::ATTR_PPU_START_IDX).set_value(p_game.m_tilesets[i].start_idx);

		// for each chr-tile
		for (std::size_t j{ 0 }; j < p_game.m_tilesets[i].tiles.size(); ++j) {
			auto n_chr_tile{ n_tileset.append_child(c::TAG_CHR_TILE) };
			n_chr_tile.append_attribute(c::ATTR_NO);
			n_chr_tile.attribute(c::ATTR_NO).set_value(j);

			n_chr_tile.append_attribute(c::ATTR_BYTES);
			n_chr_tile.attribute(c::ATTR_BYTES).set_value(join_bytes(p_game.m_tilesets[i].tiles[j].to_bytes(), true));
		}
	}

	const auto& gfx_mgr{ p_game.m_gfx_manager };

	// for each gfx tilemap image
	auto n_images{ n_metadata.append_child(c::TAG_GFX_IMAGES) };

	for (const auto& kv : gfx_mgr.tilemapdata) {
		auto n_image{ n_images.append_child(c::TAG_GFX_IMAGE) };
		n_image.append_attribute(c::ATTR_ID);
		n_image.attribute(c::ATTR_ID).set_value(kv.first);
		n_image.append_attribute(c::TAG_CHR_BANK);
		n_image.attribute(c::TAG_CHR_BANK).set_value(gfx_mgr.get_tilemap_chr_bank_id(kv.first));

		if (gfx_mgr.is_palette_dynamic(kv.first)) {
			n_image.append_attribute(c::TAG_PALETTE);
			n_image.attribute(c::TAG_PALETTE).set_value(join_bytes(kv.second.palette, true));
		}

		auto n_tilemap{ n_image.append_child(c::TAG_TILEMAP) };
		for (std::size_t i{ 0 }; i < kv.second.tilemap.size(); ++i) {
			auto n_row{ n_tilemap.append_child(c::TAG_ROW) };
			n_row.append_attribute(c::ATTR_NO);
			n_row.attribute(c::ATTR_NO).set_value(i);

			n_row.append_attribute(c::ATTR_BYTES);
			n_row.attribute(c::ATTR_BYTES).set_value(join_bytes(kv.second.tilemap[i], true));
		}

		if (gfx_mgr.is_attr_table_dynamic(kv.first)) {
			auto n_attr_table{ n_image.append_child(c::TAG_GFX_ATTRTABLE) };
			for (std::size_t i{ 0 }; i < kv.second.attrmap.size(); ++i) {
				auto n_row{ n_attr_table.append_child(c::TAG_ROW) };
				n_row.append_attribute(c::ATTR_NO);
				n_row.attribute(c::ATTR_NO).set_value(i);

				n_row.append_attribute(c::ATTR_BYTES);
				n_row.attribute(c::ATTR_BYTES).set_value(join_bytes(kv.second.attrmap[i], true));
			}
		}
	}

	// for each chr-tile bank
	auto n_chrbanks{ n_metadata.append_child(c::TAG_CHR_BANKS) };
	n_chrbanks.append_attribute(c::ATTR_FONT_VARIANT);
	n_chrbanks.attribute(c::ATTR_FONT_VARIANT).set_value(klib::str::enum_to_string(gfx_mgr.m_font_variant));

	for (const auto& chrbank : gfx_mgr.chrbanks) {
		auto n_chrbank{ n_chrbanks.append_child(c::TAG_CHR_BANK) };
		n_chrbank.append_attribute(c::ATTR_ID);
		n_chrbank.attribute(c::ATTR_ID).set_value(chrbank.first);
		n_chrbank.append_attribute(c::ATTR_FORMAT);
		n_chrbank.attribute(c::ATTR_FORMAT).set_value(klib::str::enum_to_string(chrbank.second.format));

		// for each chr-tile in the bank
		for (std::size_t i{ 0 }; i < chrbank.second.tiles.size(); ++i) {
			auto n_chr_tile{ n_chrbank.append_child(c::TAG_CHR_TILE) };
			n_chr_tile.append_attribute(c::ATTR_NO);
			n_chr_tile.attribute(c::ATTR_NO).set_value(i);

			n_chr_tile.append_attribute(c::ATTR_BYTES);
			n_chr_tile.attribute(c::ATTR_BYTES).set_value(join_bytes(chrbank.second.tiles[i].to_bytes(chrbank.second.format), true));
		}
	}

	// for each world
	auto n_chunks{ n_metadata.append_child(c::TAG_CHUNKS) };

	for (std::size_t i{ 0 }; i < p_game.m_chunks.size(); ++i) {
		const auto& lc_chunk{ p_game.m_chunks[i] };

		auto n_chunk{ n_chunks.append_child(c::TAG_CHUNK) };

		n_chunk.append_attribute(c::ATTR_NO);
		n_chunk.attribute(c::ATTR_NO).set_value(i);

		// chunk metadata
		n_chunk.append_attribute(c::ATTR_DEFAULT_PALETTE);
		n_chunk.attribute(c::ATTR_DEFAULT_PALETTE).set_value(byte_to_hex(static_cast<byte>(lc_chunk.m_scene.m_palette)));

		n_chunk.append_attribute(c::ATTR_TILESET);
		n_chunk.attribute(c::ATTR_TILESET).set_value(byte_to_hex(static_cast<byte>(lc_chunk.m_scene.m_tileset)));

		n_chunk.append_attribute(c::ATTR_MUSIC);
		n_chunk.attribute(c::ATTR_MUSIC).set_value(byte_to_hex(static_cast<byte>(lc_chunk.m_scene.m_music)));

		n_chunk.append_attribute(c::ATTR_X);
		n_chunk.attribute(c::ATTR_X).set_value(byte_to_hex(lc_chunk.m_scene.m_x));

		n_chunk.append_attribute(c::ATTR_Y);
		n_chunk.attribute(c::ATTR_Y).set_value(byte_to_hex(lc_chunk.m_scene.m_y));

		// mattock animation
		n_chunk.append_attribute(c::ATTR_MATTOCK_ANIMATION);
		n_chunk.attribute(c::ATTR_MATTOCK_ANIMATION).set_value(join_bytes(lc_chunk.m_mattock_animation, true));

		// for each metatile
		auto n_metatiles{ n_chunk.append_child(c::TAG_METATILES) };

		for (std::size_t mt{ 0 }; mt < lc_chunk.m_metatiles.size(); ++mt) {
			const auto& lc_metatile{ lc_chunk.m_metatiles[mt] };

			auto n_metatile{ n_metatiles.append_child(c::TAG_METATILE) };
			n_metatile.append_attribute(c::ATTR_NO);
			n_metatile.attribute(c::ATTR_NO).set_value(mt);

			n_metatile.append_attribute(c::ATTR_MT_PROPERTY);
			n_metatile.attribute(c::ATTR_MT_PROPERTY).set_value(byte_to_hex(lc_metatile.m_block_property));


			// the metatile tilemap is just 4 tiles, so we just flatten the tilemap and push the bytes
			const auto& lc_mt_tm{ lc_metatile.m_tilemap };

			n_metatile.append_attribute(c::TAG_TILEMAP);
			n_metatile.attribute(c::TAG_TILEMAP).set_value(
				join_bytes(
					{ lc_mt_tm.at(0).at(0),
					lc_mt_tm.at(0).at(1),
					lc_mt_tm.at(1).at(0),
					lc_mt_tm.at(1).at(1) }
					, true)
			);

			n_metatile.append_attribute(c::ATTR_MT_PAL_TL);
			n_metatile.attribute(c::ATTR_MT_PAL_TL).set_value(byte_to_hex(lc_metatile.m_attr_tl));
			n_metatile.append_attribute(c::ATTR_MT_PAL_TR);
			n_metatile.attribute(c::ATTR_MT_PAL_TR).set_value(byte_to_hex(lc_metatile.m_attr_tr));
			n_metatile.append_attribute(c::ATTR_MT_PAL_BL);
			n_metatile.attribute(c::ATTR_MT_PAL_BL).set_value(byte_to_hex(lc_metatile.m_attr_bl));
			n_metatile.append_attribute(c::ATTR_MT_PAL_BR);
			n_metatile.attribute(c::ATTR_MT_PAL_BR).set_value(byte_to_hex(lc_metatile.m_attr_br));
		}

		auto n_screens{ n_chunk.append_child(c::TAG_SCREENS) };

		// for each screen

		for (std::size_t s{ 0 }; s < lc_chunk.m_screens.size(); ++s) {

			const auto& lc_screen{ lc_chunk.m_screens[s] };

			auto n_screen{ n_screens.append_child(c::TAG_SCREEN) };
			n_screen.append_attribute(c::ATTR_NO);
			n_screen.attribute(c::ATTR_NO).set_value(s);

			// screen metadata

			// regular scrolling
			if (lc_screen.m_scroll_left.has_value()) {
				n_screen.append_attribute(c::ATTR_SCREEN_ID_LEFT);
				n_screen.attribute(c::ATTR_SCREEN_ID_LEFT).set_value(lc_screen.m_scroll_left.value());
			}
			if (lc_screen.m_scroll_right.has_value()) {
				n_screen.append_attribute(c::ATTR_SCREEN_ID_RIGHT);
				n_screen.attribute(c::ATTR_SCREEN_ID_RIGHT).set_value(lc_screen.m_scroll_right.value());
			}
			if (lc_screen.m_scroll_up.has_value()) {
				n_screen.append_attribute(c::ATTR_SCREEN_ID_UP);
				n_screen.attribute(c::ATTR_SCREEN_ID_UP).set_value(lc_screen.m_scroll_up.value());
			}
			if (lc_screen.m_scroll_down.has_value()) {
				n_screen.append_attribute(c::ATTR_SCREEN_ID_DOWN);
				n_screen.attribute(c::ATTR_SCREEN_ID_DOWN).set_value(lc_screen.m_scroll_down.value());
			}

			if (lc_screen.m_sprite_set.m_command_byte.has_value()) {
				n_screen.append_attribute(c::ATTR_SPRITE_COMM_BYTE);
				n_screen.attribute(c::ATTR_SPRITE_COMM_BYTE).set_value(byte_to_hex(lc_screen.m_sprite_set.m_command_byte.value()));
			}

			// intra-chunk scrolling
			if (lc_screen.m_intrachunk_scroll.has_value()) {
				auto n_sinter_s{ n_screen.append_child(c::TAG_SCREEN_INTRACHUNK_TRANSTION) };

				n_sinter_s.append_attribute(c::ATTR_CHUNK_ID);
				n_sinter_s.attribute(c::ATTR_CHUNK_ID).set_value(lc_screen.m_intrachunk_scroll.value().m_dest_chunk);
				n_sinter_s.append_attribute(c::ATTR_DEST_SCREEN_NO);
				n_sinter_s.attribute(c::ATTR_DEST_SCREEN_NO).set_value(lc_screen.m_intrachunk_scroll.value().m_dest_screen);
				n_sinter_s.append_attribute(c::ATTR_DEST_X);
				n_sinter_s.attribute(c::ATTR_DEST_X).set_value(lc_screen.m_intrachunk_scroll.value().m_dest_x);
				n_sinter_s.append_attribute(c::ATTR_DEST_Y);
				n_sinter_s.attribute(c::ATTR_DEST_Y).set_value(lc_screen.m_intrachunk_scroll.value().m_dest_y);
				n_sinter_s.append_attribute(c::ATTR_DEST_PALETTE);
				n_sinter_s.attribute(c::ATTR_DEST_PALETTE).set_value(byte_to_hex(lc_screen.m_intrachunk_scroll.value().m_palette_id));
			}

			// inter-chunk scrolling
			if (lc_screen.m_interchunk_scroll.has_value()) {
				auto n_sinter_s{ n_screen.append_child(c::TAG_SCREEN_INTERCHUNK_TRANSTION) };

				n_sinter_s.append_attribute(c::ATTR_DEST_SCREEN_NO);
				n_sinter_s.attribute(c::ATTR_DEST_SCREEN_NO).set_value(lc_screen.m_interchunk_scroll.value().m_dest_screen);
				n_sinter_s.append_attribute(c::ATTR_DEST_X);
				n_sinter_s.attribute(c::ATTR_DEST_X).set_value(lc_screen.m_interchunk_scroll.value().m_dest_x);
				n_sinter_s.append_attribute(c::ATTR_DEST_Y);
				n_sinter_s.attribute(c::ATTR_DEST_Y).set_value(lc_screen.m_interchunk_scroll.value().m_dest_y);
				n_sinter_s.append_attribute(c::ATTR_DEST_PALETTE);
				n_sinter_s.attribute(c::ATTR_DEST_PALETTE).set_value(lc_screen.m_interchunk_scroll.value().m_palette_id);
			}

			// tilemap
			auto n_screen_tilemap{ n_screen.append_child(c::TAG_TILEMAP) };

			for (std::size_t stc{ 0 }; stc < lc_screen.m_tilemap.size(); ++stc) {
				auto n_str{ n_screen_tilemap.append_child(c::TAG_TILEMAP_ROW) };

				n_str.append_attribute(c::ATTR_NO);
				n_str.attribute(c::ATTR_NO).set_value(stc);

				n_str.append_attribute(c::ATTR_BYTES);
				n_str.attribute(c::ATTR_BYTES).set_value(join_bytes(lc_screen.m_tilemap[stc], true));
			}

			// for each sprite, if any
			if (!p_game.m_chunks[i].m_screens[s].m_sprite_set.empty()) {

				auto n_screen_sprites{ n_screen.append_child(c::TAG_SPRITES) };

				for (std::size_t sp{ 0 }; sp < p_game.m_chunks[i].m_screens[s].m_sprite_set.size(); ++sp) {
					const auto& lc_sprite{ p_game.m_chunks[i].m_screens[s].m_sprite_set.m_sprites[sp] };

					auto n_sprite{ n_screen_sprites.append_child(c::TAG_SPRITE) };
					n_sprite.append_attribute(c::ATTR_NO);
					n_sprite.attribute(c::ATTR_NO).set_value(sp);

					n_sprite.append_attribute(c::ATTR_ID);
					n_sprite.attribute(c::ATTR_ID).set_value(byte_to_hex(lc_sprite.m_id));

					n_sprite.append_attribute(c::ATTR_X);
					n_sprite.attribute(c::ATTR_X).set_value(lc_sprite.m_x);

					n_sprite.append_attribute(c::ATTR_Y);
					n_sprite.attribute(c::ATTR_Y).set_value(lc_sprite.m_y);

					if (lc_sprite.m_text_id.has_value()) {
						n_sprite.append_attribute(c::ATTR_TEXT_ID);
						n_sprite.attribute(c::ATTR_TEXT_ID).set_value(byte_to_hex(lc_sprite.m_text_id.value()));
					}

				}
			}

			// for each door, if any
			if (!p_game.m_chunks[i].m_screens[s].m_doors.empty()) {
				auto n_screen_doors{ n_screen.append_child(c::TAG_DOORS) };

				for (std::size_t door{ 0 }; door < p_game.m_chunks[i].m_screens[s].m_doors.size(); ++door) {

					const auto& lc_door{ p_game.m_chunks[i].m_screens[s].m_doors[door] };

					auto n_door{ n_screen_doors.append_child(c::TAG_DOOR) };
					n_door.append_attribute(c::ATTR_NO);
					n_door.attribute(c::ATTR_NO).set_value(door);

					n_door.append_attribute(c::ATTR_TYPE);

					if (lc_door.m_door_type == fe::DoorType::SameWorld)
						n_door.attribute(c::ATTR_TYPE).set_value(c::VAL_DOOR_TYPE_INTERCHUNK);
					else if (lc_door.m_door_type == fe::DoorType::Building)
						n_door.attribute(c::ATTR_TYPE).set_value(c::VAL_DOOR_TYPE_BUILDING);
					else if (lc_door.m_door_type == fe::DoorType::PrevWorld)
						n_door.attribute(c::ATTR_TYPE).set_value(c::VAL_DOOR_TYPE_PREVCHUNK);
					else
						n_door.attribute(c::ATTR_TYPE).set_value(c::VAL_DOOR_TYPE_NEXTCHUNK);

					n_door.append_attribute(c::ATTR_X);
					n_door.attribute(c::ATTR_X).set_value(lc_door.m_coords.first);

					n_door.append_attribute(c::ATTR_Y);
					n_door.attribute(c::ATTR_Y).set_value(lc_door.m_coords.second);

					n_door.append_attribute(c::ATTR_DEST_X);
					n_door.attribute(c::ATTR_DEST_X).set_value(lc_door.m_dest_coords.first);

					n_door.append_attribute(c::ATTR_DEST_Y);
					n_door.attribute(c::ATTR_DEST_Y).set_value(lc_door.m_dest_coords.second);

					if (lc_door.m_door_type == fe::DoorType::SameWorld || lc_door.m_door_type == fe::DoorType::Building) {
						n_door.append_attribute(c::ATTR_DEST_SCREEN_NO);
						n_door.attribute(c::ATTR_DEST_SCREEN_NO).set_value(lc_door.m_dest_screen_id);

						n_door.append_attribute(c::ATTR_REQUIREMENT);
						n_door.attribute(c::ATTR_REQUIREMENT).set_value(lc_door.m_requirement);

						if (lc_door.m_door_type == fe::DoorType::SameWorld) {
							n_door.append_attribute(c::ATTR_DEST_PALETTE);
							n_door.attribute(c::ATTR_DEST_PALETTE).set_value(byte_to_hex(lc_door.m_dest_palette_id));
						}
						else {
							n_door.append_attribute(c::ATTR_DEST_PARAM_ID);
							n_door.attribute(c::ATTR_DEST_PARAM_ID).set_value(byte_to_hex(lc_door.m_npc_bundle));
						}

						n_door.append_attribute(c::ATTR_UNKNOWN_BYTE);
						n_door.attribute(c::ATTR_UNKNOWN_BYTE).set_value(byte_to_hex(lc_door.m_unknown));
					}

				}
			}

		}
	}

	// sprite gfx
	auto n_sprite_gfx = n_metadata.append_child(c::TAG_SPRITE_GFX);

	// npcs - store the start frame per npc
	auto n_npc_start_frames{ n_sprite_gfx.append_child(c::TAG_NPC_START_FRAMES) };
	const auto& npc_start_frame_vec{ p_game.m_sprite_gfx_manager.npc_start_frames };

	for (std::size_t i{ 0 }; i < npc_start_frame_vec.size(); ++i) {
		auto n_start_frame{ n_npc_start_frames.append_child(c::TAG_SPRITE) };
		n_start_frame.append_attribute(c::ATTR_NO);
		n_start_frame.attribute(c::ATTR_NO).set_value(i);
		n_start_frame.append_attribute(c::ATTR_NPC_FRAME_NO);
		n_start_frame.attribute(c::ATTR_NPC_FRAME_NO).set_value(npc_start_frame_vec[i]);
	}

	// npcs - store the update handler index per npc
	auto n_npc_handlers{ n_sprite_gfx.append_child(c::TAG_NPC_UPDATE_HANDLERS) };
	const auto& npc_handler_vec{ p_game.m_sprite_gfx_manager.sprite_id_to_handler_id };

	for (std::size_t i{ 0 }; i < npc_handler_vec.size(); ++i) {
		auto n_handler{ n_npc_handlers.append_child(c::TAG_SPRITE) };
		n_handler.append_attribute(c::ATTR_NO);
		n_handler.attribute(c::ATTR_NO).set_value(i);
		n_handler.append_attribute(c::ATTR_HANDLER);
		n_handler.attribute(c::ATTR_HANDLER).set_value(npc_handler_vec[i]);
	}

	// shield load lists - store them for now (highly special case)
	auto n_shield_load_lists{ n_sprite_gfx.append_child(c::TAG_SHIELD_LOAD_LISTS) };
	const auto& shield_lls{ p_game.m_sprite_gfx_manager.m_shield_load_lists };
	for (std::size_t i{ 0 }; i < shield_lls.size(); ++i) {
		auto n_load_list{ n_shield_load_lists.append_child(c::TAG_LOAD_LIST) };
		n_load_list.append_attribute(c::ATTR_NO);
		n_load_list.attribute(c::ATTR_NO).set_value(i);
		n_load_list.append_attribute(c::ATTR_BYTES);
		n_load_list.attribute(c::ATTR_BYTES).set_value(join_bytes(shield_lls[i], true));
	}

	// player animation state to shield frame index map
	auto n_shield_frame_idxs{ n_sprite_gfx.append_child(c::TAG_SHIELD_FRAME_INDEXES) };
	n_shield_frame_idxs.append_attribute(c::TAG_FRAMES);
	n_shield_frame_idxs.attribute(c::TAG_FRAMES).set_value(
		join_bytes(p_game.m_sprite_gfx_manager.shield_frame_indexes)
	);

	auto n_npcs{ n_sprite_gfx.append_child(c::TAG_NPC_GFX) };
	add_sprite_gfx_container(n_npcs, p_game.m_sprite_gfx_manager.c_npcs, true);
	auto n_player{ n_sprite_gfx.append_child(c::TAG_PLAYER_GFX) };
	add_sprite_gfx_container(n_player, p_game.m_sprite_gfx_manager.c_player);
	auto n_portraits{ n_sprite_gfx.append_child(c::TAG_PORTRAIT_GFX) };
	add_sprite_gfx_container(n_portraits, p_game.m_sprite_gfx_manager.c_portraits);

	// cinematic
	const auto& cinema{ p_game.cinematic };
	auto n_cinematic{ n_metadata.append_child(c::TAG_CINEMATIC) };

	// add cinematic player animation data
	auto n_player_anims{ n_cinematic.append_child(c::TAG_PLAYER_ANIMATIONS) };
	for (std::size_t i{ 0 }; i < cinema.player_data.size(); ++i)
		add_player_animation(n_player_anims, i, cinema.player_data[i]);

	// add cinematic player animation data
	auto n_ripple_anims{ n_cinematic.append_child(c::TAG_RIPPLES) };
	for (std::size_t i{ 0 }; i < cinema.ripple_data.size(); ++i)
		add_ripple_animation(n_ripple_anims, i, cinema.ripple_data[i]);

	// add cinematic waterfall animation data
	auto n_waterfall{ n_cinematic.append_child(c::TAG_WATERFALL) };
	n_waterfall.append_attribute(c::ATTR_X);
	n_waterfall.attribute(c::ATTR_X).set_value(cinema.waterfall_position.x);
	n_waterfall.append_attribute(c::ATTR_Y);
	n_waterfall.attribute(c::ATTR_Y).set_value(cinema.waterfall_position.y);

	// add cinematic sprite palettes
	auto n_intro_pal{ n_cinematic.append_child(c::TAG_SPRITE_PALETTE_INTRO) };
	n_intro_pal.append_attribute(c::ATTR_BYTES);
	n_intro_pal.attribute(c::ATTR_BYTES).set_value(join_bytes(cinema.sprite_palette_intro, true));
	auto n_outro_pal{ n_cinematic.append_child(c::TAG_SPRITE_PALETTE_OUTRO) };
	n_outro_pal.append_attribute(c::ATTR_BYTES);
	n_outro_pal.attribute(c::ATTR_BYTES).set_value(join_bytes(cinema.sprite_palette_outro, true));

	// add cinematic chr bank
	add_chr_bank(n_cinematic, 0, cinema.tiles);

	// add cinematic animation frames
	auto n_cinema_frames{ n_cinematic.append_child(c::TAG_FRAMES) };
	for (std::size_t i{ 0 }; i < cinema.frames.size(); ++i)
		add_frame(n_cinema_frames, i, cinema.frames[i]);

	// return generated xml doc
	return doc;
}

// sprite gfx helpers
void fe::xml::add_sprite_gfx_container(pugi::xml_node p_node, const fe::SpriteFrameCollection& p_coll,
	bool sparsify_last_bank) {
	auto n_chr_banks{ p_node.append_child(c::TAG_CHR_BANKS) };

	for (std::size_t i{ 0 }; i < p_coll.banks.size(); ++i)
		add_chr_bank(n_chr_banks, i,
			p_coll.get_chr_bank(i, sparsify_last_bank)
		);

	auto n_frames{ p_node.append_child(c::TAG_FRAMES) };

	for (std::size_t i{ 0 }; i < p_coll.frames.size(); ++i)
		add_frame(n_frames, i, p_coll.frames[i].frame);
}

void fe::xml::add_frame(pugi::xml_node p_node, std::size_t p_frame_no, const fe::SpriteAnimationFrame& p_frame) {
	auto n_frame{ p_node.append_child(c::TAG_FRAME) };
	const auto tilemap{ p_frame.tilemap };

	n_frame.append_attribute(c::ATTR_NO);
	n_frame.attribute(c::ATTR_NO).set_value(p_frame_no);
	n_frame.append_attribute(c::ATTR_OFFSET_X);
	n_frame.attribute(c::ATTR_OFFSET_X).set_value(p_frame.offset_x);
	n_frame.append_attribute(c::ATTR_OFFSET_Y);
	n_frame.attribute(c::ATTR_OFFSET_Y).set_value(p_frame.offset_y);
	n_frame.append_attribute(c::ATTR_PIVOT_X);
	n_frame.attribute(c::ATTR_PIVOT_X).set_value(p_frame.pivot_x);

	for (std::size_t j{ 0 }; j < tilemap.size(); ++j) {
		auto n_row{ n_frame.append_child(c::TAG_ROW) };
		n_row.append_attribute(c::ATTR_NO);
		n_row.attribute(c::ATTR_NO).set_value(j);

		for (std::size_t i{ 0 }; i < tilemap[j].size(); ++i) {
			auto n_tile{ n_row.append_child(c::TAG_TILE) };
			n_tile.append_attribute(c::ATTR_NO);
			n_tile.attribute(c::ATTR_NO).set_value(i);

			if (tilemap[j][i]) {
				const auto tile{ tilemap[j][i].value() };

				n_tile.append_attribute(c::ATTR_CHR_INDEX);
				n_tile.attribute(c::ATTR_CHR_INDEX).set_value(tile.index);
				n_tile.append_attribute(c::ATTR_SUB_PAL);
				n_tile.attribute(c::ATTR_SUB_PAL).set_value(tile.sub_palette);
				if (tile.h_flip) {
					n_tile.append_attribute(c::ATTR_HFLIP);
					n_tile.attribute(c::ATTR_HFLIP).set_value(true);
				}
				if (tile.v_flip) {
					n_tile.append_attribute(c::ATTR_VFLIP);
					n_tile.attribute(c::ATTR_VFLIP).set_value(true);
				}
			}
		}
	}
}

void fe::xml::add_chr_bank(pugi::xml_node p_node, std::size_t p_bank_no, const std::vector<klib::NES_tile>& p_tiles) {
	auto n_chr_bank{ p_node.append_child(c::TAG_CHR_BANK) };
	n_chr_bank.append_attribute(c::ATTR_NO);
	n_chr_bank.attribute(c::ATTR_NO).set_value(p_bank_no);

	for (std::size_t i{ 0 }; i < p_tiles.size(); ++i) {
		auto n_chr_tile{ n_chr_bank.append_child(c::TAG_CHR_TILE) };
		n_chr_tile.append_attribute(c::ATTR_NO);
		n_chr_tile.attribute(c::ATTR_NO).set_value(i);
		n_chr_tile.append_attribute(c::ATTR_BYTES);
		n_chr_tile.attribute(c::ATTR_BYTES).set_value(join_bytes(p_tiles[i].to_bytes(), true));
	}
}

void fe::xml::add_player_animation(pugi::xml_node p_node, std::size_t p_animation_no,
	const fe::SplashPlayerAnimationData& p_anim) {
	auto n_anim{ p_node.append_child(c::TAG_PLAYER_ANIMATION) };
	n_anim.append_attribute(c::ATTR_NO);
	n_anim.attribute(c::ATTR_NO).set_value(p_animation_no);
	n_anim.append_attribute(c::ATTR_X);
	n_anim.attribute(c::ATTR_X).set_value(p_anim.initial_position.x);
	n_anim.append_attribute(c::ATTR_Y);
	n_anim.attribute(c::ATTR_Y).set_value(p_anim.initial_position.y);

	auto n_stages{ n_anim.append_child(c::TAG_DEPTH_STAGES) };

	for (std::size_t i{ 0 }; i < p_anim.depth_stages.size(); ++i) {
		const auto& cin_stage{ p_anim.depth_stages[i] };

		auto n_stage{ n_stages.append_child(c::TAG_DEPTH_STAGE) };
		n_stage.append_attribute(c::ATTR_NO);
		n_stage.attribute(c::ATTR_NO).set_value(i);

		n_stage.append_attribute(c::ATTR_CUTOFF_Y);
		n_stage.attribute(c::ATTR_CUTOFF_Y).set_value(cin_stage.y_threshold);
		n_stage.append_attribute(c::ATTR_VELOCITY_X);
		n_stage.attribute(c::ATTR_VELOCITY_X).set_value(cin_stage.velocity.vel_x);
		n_stage.append_attribute(c::ATTR_VELOCITY_Y);
		n_stage.attribute(c::ATTR_VELOCITY_Y).set_value(cin_stage.velocity.vel_y);
	}
}

void fe::xml::add_ripple_animation(pugi::xml_node p_node, std::size_t p_animation_no,
	const fe::SplashRippleAnimationData& p_anim) {
	auto n_anim{ p_node.append_child(c::TAG_RIPPLE) };
	n_anim.append_attribute(c::ATTR_NO);
	n_anim.attribute(c::ATTR_NO).set_value(p_animation_no);
	n_anim.append_attribute(c::ATTR_X);
	n_anim.attribute(c::ATTR_X).set_value(p_anim.initial_position.x);
	n_anim.append_attribute(c::ATTR_Y);
	n_anim.attribute(c::ATTR_Y).set_value(p_anim.initial_position.y);
	n_anim.append_attribute(c::ATTR_VELOCITY_X);
	n_anim.attribute(c::ATTR_VELOCITY_X).set_value(p_anim.velocity.vel_x);
	n_anim.append_attribute(c::ATTR_VELOCITY_Y);
	n_anim.attribute(c::ATTR_VELOCITY_Y).set_value(p_anim.velocity.vel_y);
}

fe::SpriteFrameCollection fe::xml::read_sprite_gfx_container(pugi::xml_node p_node,
	bool expand_last_bank) {
	fe::SpriteFrameCollection result;

	auto n_chr_banks{ p_node.child(c::TAG_CHR_BANKS) };
	for (auto n_bank{ n_chr_banks.child(c::TAG_CHR_BANK) }; n_bank; n_bank = n_bank.next_sibling(c::TAG_CHR_BANK))
		result.add_chr_bank(read_chr_bank(n_bank));

	auto n_frames{ p_node.child(c::TAG_FRAMES) };
	for (auto n_frame{ n_frames.child(c::TAG_FRAME) }; n_frame; n_frame = n_frame.next_sibling(c::TAG_FRAME))
		result.add_frame(read_frame(n_frame));

	if (expand_last_bank)
		result.expand_last_bank();

	return result;
}

std::vector<klib::NES_tile> fe::xml::read_chr_bank(pugi::xml_node p_node) {
	std::vector<klib::NES_tile> result;

	for (auto n_tile{ p_node.child(c::TAG_CHR_TILE) }; n_tile; n_tile = n_tile.next_sibling(c::TAG_CHR_TILE))
		result.push_back(parse_byte_list(n_tile.attribute(c::ATTR_BYTES).as_string()));

	return result;
}

fe::SpriteAnimationFrame fe::xml::read_frame(pugi::xml_node p_node) {
	fe::SpriteAnimationFrame result;

	result.offset_x = p_node.attribute(c::ATTR_OFFSET_X).as_int();
	result.offset_y = p_node.attribute(c::ATTR_OFFSET_Y).as_int();
	result.pivot_x = p_node.attribute(c::ATTR_PIVOT_X).as_int();

	for (auto n_row{ p_node.child(c::TAG_ROW) }; n_row; n_row = n_row.next_sibling(c::TAG_ROW)) {
		std::vector<std::optional<fe::SpriteFrameTile>> tile_row;

		for (auto n_tile{ n_row.child(c::TAG_TILE) }; n_tile; n_tile = n_tile.next_sibling(c::TAG_TILE)) {
			auto n_idx{ n_tile.attribute(c::ATTR_CHR_INDEX) };
			if (n_idx) {
				auto n_sub_pal{ n_tile.attribute(c::ATTR_SUB_PAL) };
				auto n_hflip{ n_tile.attribute(c::ATTR_HFLIP) };
				auto n_vflip{ n_tile.attribute(c::ATTR_VFLIP) };

				tile_row.push_back(fe::SpriteFrameTile{
					.index = static_cast<byte>(parse_numeric(n_idx.as_string())),
					.sub_palette = static_cast<byte>(parse_numeric(n_sub_pal.as_string())),
					.v_flip = (n_vflip ? n_vflip.as_bool() : false),
					.h_flip = (n_hflip ? n_hflip.as_bool() : false)
					});
			}
			else
				tile_row.push_back(std::nullopt);
		}

		result.tilemap.push_back(tile_row);
	}

	return result;
}

// editor settings
void fe::xml::save_settings_xml(const std::string& p_filepath, const fe::EditorSettings& p_settings) {
	pugi::xml_document doc;

	// add comments about editor
	auto n_comments = doc.append_child(pugi::node_comment);
	n_comments.set_value(c::COMMENTS_SETTINGS_ROOT);

	auto n_settings = doc.append_child(c::TAG_SETTINGS_ROOT);
	n_settings.append_attribute(c::ATTR_ROOT_VERSION);
	n_settings.attribute(c::ATTR_ROOT_VERSION).set_value(fe::c::APP_VERSION);

	add_setting(n_settings, c::SETTINGS_PARAM_TRANSP_TOLERANCE, p_settings.transp_tolerance);
	for (std::size_t i{ 0 }; i < p_settings.coll_palettes.size(); ++i)
		add_setting(n_settings, std::format("{}-{}", c::SETTINGS_PARAM_SPRITE_PALETTE, i),
			p_settings.coll_palettes[i]);
	add_setting(n_settings, c::SETTINGS_PARAM_FRAME_SCALING, p_settings.scale_frame);
	add_setting(n_settings, c::SETTINGS_PARAM_BANK_SCALING, p_settings.scale_bank);
	add_setting(n_settings, c::SETTINGS_PARAM_FONT_SCALE, p_settings.m_font_scale);
	add_setting(n_settings, c::SETTINGS_PARAM_SHOW_BLD_SPRITE_SETS, p_settings.m_show_sprite_sets_in_buildings);
	add_setting(n_settings, c::SETTINGS_PARAM_SHOW_GRID, p_settings.m_show_grid);
	add_setting(n_settings, c::SETTINGS_PARAM_ANIMATE_SPRITES, p_settings.m_animate);
	add_setting(n_settings, c::SETTINGS_PARAM_ADJACENT_SCREENS, p_settings.m_show_adjacent_screens);
	add_setting(n_settings, c::SETTINGS_PARAM_DIAGONAL_SCREENS, p_settings.m_show_diagonal_adjacent);
	add_setting(n_settings, c::SETTINGS_PARAM_AMBIGUOUS_DIAGONAL_SCREENS, p_settings.m_show_ambiguous_diagonals);

	for (std::size_t i{ 0 }; i < p_settings.m_overlays.size(); ++i) {
		bool io_enabled{ static_cast<bool>(p_settings.m_overlays[i]) };
		add_setting(n_settings, std::format("{}-{}", c::SETTINGS_PARAM_IO_BLOCK_PROPERTY, i),
			io_enabled);
	}

	add_setting(n_settings, c::SETTINGS_PARAM_IO_MATTOCK, p_settings.m_mattock_overlay);
	add_setting(n_settings, c::SETTINGS_PARAM_IO_DOOR_REQS, p_settings.m_door_req_overlay);

	add_setting(n_settings, c::SETTINGS_PARAM_PATCH_TILEMAPS, p_settings.m_patch_tilemaps);
	add_setting(n_settings, c::SETTINGS_PARAM_PATCH_SPRITE_DATA, p_settings.m_patch_sprite_data);
	add_setting(n_settings, c::SETTINGS_PARAM_PATCH_METADATA, p_settings.m_patch_metadata);
	add_setting(n_settings, c::SETTINGS_PARAM_PATCH_BANK15_DATA, p_settings.m_patch_bank15_data);
	add_setting(n_settings, c::SETTINGS_PARAM_PATCH_WORLD_CHR_DATA, p_settings.m_patch_world_chr_data);

	add_setting(n_settings, c::SETTINGS_PARAM_PATCH_SPRITE_GFX, p_settings.m_patch_sprite_gfx);
	add_setting(n_settings, c::SETTINGS_PARAM_PATCH_CINEMATICS, p_settings.m_patch_cinematics);
	add_setting(n_settings, c::SETTINGS_PARAM_THROW_ON_CINEMATIC_OVERFLOW, p_settings.throw_on_cinematic_overflow);

	add_setting(n_settings, c::SETTINGS_PARAM_PATCH_PALETTES, p_settings.m_patch_palettes);
	add_setting(n_settings, c::SETTINGS_PARAM_PATCH_STAGES, p_settings.m_patch_stages);
	add_setting(n_settings, c::SETTINGS_PARAM_PATCH_MATTOCK, p_settings.m_patch_mattock_animations);
	add_setting(n_settings, c::SETTINGS_PARAM_PATCH_PUSH_BLOCK, p_settings.m_patch_push_blocks);
	add_setting(n_settings, c::SETTINGS_PARAM_PATCH_JUMP_ON, p_settings.m_patch_jump_on_tiles);
	add_setting(n_settings, c::SETTINGS_PARAM_PATCH_SCENES, p_settings.m_patch_scenes);
	add_setting(n_settings, c::SETTINGS_PARAM_PATCH_FOG, p_settings.m_patch_fog);
	add_setting(n_settings, c::SETTINGS_PARAM_PATCH_BG_GFX, p_settings.m_patch_bg_gfx);

	add_setting(n_settings, c::SETTINGS_PARAM_PRE_PATCH_ISCRIPTS, p_settings.m_pre_patch_iscripts);
	add_setting(n_settings, c::SETTINGS_PARAM_PRE_PATCH_BSCRIPTS, p_settings.m_pre_patch_bscripts);
	add_setting(n_settings, c::SETTINGS_PARAM_PRE_PATCH_MSCRIPTS, p_settings.m_pre_patch_mscripts);
	add_setting(n_settings, c::SETTINGS_PARAM_PRE_PATCH_MISC, p_settings.m_pre_patch_misc);
	add_setting(n_settings, c::SETTINGS_PARAM_PRE_PATCH_MML, p_settings.m_pre_patch_mml);

	add_setting(n_settings, c::SETTINGS_PARAM_SHOW_DOOR_PADDING, p_settings.m_door_pad_byte);
	add_setting(n_settings, c::SETTINGS_PARAM_ENABLE_CONFIG_DUMP, p_settings.m_enable_config_dump);
	add_setting(n_settings, c::SETTINGS_PARAM_ENABLE_IPS_BUTTON, p_settings.m_enable_ips_button);

	add_setting(n_settings, c::SETTINGS_PARAM_BORDER_ALPHA, static_cast<int>(p_settings.m_border_alpha));
	add_setting(n_settings, c::SETTINGS_PARAM_CAM_ZOOM_FACTOR, p_settings.m_cam_zoom_factor);
	add_setting(n_settings, c::SETTINGS_PARAM_INVERT_ZOOM, p_settings.m_invert_zoom);

	add_setting(n_settings, c::SETTINGS_PARAM_WARN_TILEMAP_95, p_settings.m_warn_tilemap_95_pct);
	add_setting(n_settings, c::SETTINGS_PARAM_WARN_DOOR_DEST_00, p_settings.m_warn_00_doors);

	// Serialize before replacing the existing settings file. This keeps the
	// previous valid document intact if either serialization or writing fails.
	save_xml_file(doc, p_filepath);
}

void fe::xml::load_settings_xml(const std::string& p_filepath, fe::EditorSettings& p_settings) {
	try {
		pugi::xml_document l_doc;
		if (!l_doc.load_file(p_filepath.c_str()))
			throw std::runtime_error("Could not load xml file " + p_filepath);

		auto n_root{ l_doc.child(c::TAG_SETTINGS_ROOT) };

		read_setting_int(n_root, c::SETTINGS_PARAM_TRANSP_TOLERANCE, p_settings.transp_tolerance);
		for (std::size_t i{ 0 }; i < p_settings.coll_palettes.size(); ++i)
			read_setting_uint(n_root,
				std::format("{}-{}", c::SETTINGS_PARAM_SPRITE_PALETTE, i),
				p_settings.coll_palettes[i]);

		read_setting_float(n_root, c::SETTINGS_PARAM_FRAME_SCALING, p_settings.scale_frame);
		read_setting_float(n_root, c::SETTINGS_PARAM_BANK_SCALING, p_settings.scale_bank);
		read_setting_float(n_root, c::SETTINGS_PARAM_FONT_SCALE, p_settings.m_font_scale);
		read_setting_bool(n_root, c::SETTINGS_PARAM_SHOW_BLD_SPRITE_SETS, p_settings.m_show_sprite_sets_in_buildings);
		read_setting_bool(n_root, c::SETTINGS_PARAM_SHOW_GRID, p_settings.m_show_grid);
		read_setting_bool(n_root, c::SETTINGS_PARAM_ANIMATE_SPRITES, p_settings.m_animate);
		read_setting_bool(n_root, c::SETTINGS_PARAM_ADJACENT_SCREENS, p_settings.m_show_adjacent_screens);
		read_setting_bool(n_root, c::SETTINGS_PARAM_DIAGONAL_SCREENS, p_settings.m_show_diagonal_adjacent);
		read_setting_bool(n_root, c::SETTINGS_PARAM_AMBIGUOUS_DIAGONAL_SCREENS, p_settings.m_show_ambiguous_diagonals);

		for (std::size_t i{ 0 }; i < p_settings.m_overlays.size(); ++i) {
			bool io_enabled{ false };
			read_setting_bool(n_root, std::format("{}-{}", c::SETTINGS_PARAM_IO_BLOCK_PROPERTY, i),
				io_enabled);
			p_settings.m_overlays[i] = io_enabled;
		}

		read_setting_bool(n_root, c::SETTINGS_PARAM_IO_MATTOCK, p_settings.m_mattock_overlay);
		read_setting_bool(n_root, c::SETTINGS_PARAM_IO_DOOR_REQS, p_settings.m_door_req_overlay);

		read_setting_bool(n_root, c::SETTINGS_PARAM_PATCH_TILEMAPS, p_settings.m_patch_tilemaps);
		read_setting_bool(n_root, c::SETTINGS_PARAM_PATCH_SPRITE_DATA, p_settings.m_patch_sprite_data);
		read_setting_bool(n_root, c::SETTINGS_PARAM_PATCH_METADATA, p_settings.m_patch_metadata);
		read_setting_bool(n_root, c::SETTINGS_PARAM_PATCH_BANK15_DATA, p_settings.m_patch_bank15_data);
		read_setting_bool(n_root, c::SETTINGS_PARAM_PATCH_WORLD_CHR_DATA, p_settings.m_patch_world_chr_data);
		read_setting_bool(n_root, c::SETTINGS_PARAM_PATCH_SPRITE_GFX, p_settings.m_patch_sprite_gfx);
		read_setting_bool(n_root, c::SETTINGS_PARAM_PATCH_CINEMATICS, p_settings.m_patch_cinematics);
		read_setting_bool(n_root, c::SETTINGS_PARAM_THROW_ON_CINEMATIC_OVERFLOW, p_settings.throw_on_cinematic_overflow);

		read_setting_bool(n_root, c::SETTINGS_PARAM_PATCH_PALETTES, p_settings.m_patch_palettes);
		read_setting_bool(n_root, c::SETTINGS_PARAM_PATCH_STAGES, p_settings.m_patch_stages);
		read_setting_bool(n_root, c::SETTINGS_PARAM_PATCH_MATTOCK, p_settings.m_patch_mattock_animations);
		read_setting_bool(n_root, c::SETTINGS_PARAM_PATCH_PUSH_BLOCK, p_settings.m_patch_push_blocks);
		read_setting_bool(n_root, c::SETTINGS_PARAM_PATCH_JUMP_ON, p_settings.m_patch_jump_on_tiles);
		read_setting_bool(n_root, c::SETTINGS_PARAM_PATCH_SCENES, p_settings.m_patch_scenes);
		read_setting_bool(n_root, c::SETTINGS_PARAM_PATCH_FOG, p_settings.m_patch_fog);
		read_setting_bool(n_root, c::SETTINGS_PARAM_PATCH_BG_GFX, p_settings.m_patch_bg_gfx);

		read_setting_bool(n_root, c::SETTINGS_PARAM_PRE_PATCH_ISCRIPTS, p_settings.m_pre_patch_iscripts);
		read_setting_bool(n_root, c::SETTINGS_PARAM_PRE_PATCH_BSCRIPTS, p_settings.m_pre_patch_bscripts);
		read_setting_bool(n_root, c::SETTINGS_PARAM_PRE_PATCH_MSCRIPTS, p_settings.m_pre_patch_mscripts);
		read_setting_bool(n_root, c::SETTINGS_PARAM_PRE_PATCH_MISC, p_settings.m_pre_patch_misc);
		read_setting_bool(n_root, c::SETTINGS_PARAM_PRE_PATCH_MML, p_settings.m_pre_patch_mml);

		read_setting_bool(n_root, c::SETTINGS_PARAM_SHOW_DOOR_PADDING, p_settings.m_door_pad_byte);
		read_setting_bool(n_root, c::SETTINGS_PARAM_ENABLE_CONFIG_DUMP, p_settings.m_enable_config_dump);
		read_setting_bool(n_root, c::SETTINGS_PARAM_ENABLE_IPS_BUTTON, p_settings.m_enable_ips_button);

		read_setting_byte(n_root, c::SETTINGS_PARAM_BORDER_ALPHA, p_settings.m_border_alpha);
		read_setting_float(n_root, c::SETTINGS_PARAM_CAM_ZOOM_FACTOR, p_settings.m_cam_zoom_factor);
		read_setting_bool(n_root, c::SETTINGS_PARAM_INVERT_ZOOM, p_settings.m_invert_zoom);

		read_setting_bool(n_root, c::SETTINGS_PARAM_WARN_TILEMAP_95, p_settings.m_warn_tilemap_95_pct);
		read_setting_bool(n_root, c::SETTINGS_PARAM_WARN_DOOR_DEST_00, p_settings.m_warn_00_doors);
	}
	catch (const std::exception&) {
		// ignore - not critical
	}

	p_settings.sanitize();
}

pugi::xml_attribute fe::xml::find_settings_param_attr(pugi::xml_node p_root_node,
	const std::string p_param) {
	for (auto n_param{ p_root_node.child(c::TAG_PARAM) }; n_param;
		n_param = n_param.next_sibling(c::TAG_PARAM)) {
		auto attr{ n_param.attribute(c::ATTR_NAME) };
		if (attr && attr.as_string() == p_param)
			return n_param.attribute(c::ATTR_VALUE);
	}

	return pugi::xml_attribute();
}

void fe::xml::read_setting_float(pugi::xml_node p_root_node, const std::string& p_param_name,
	float& p_value) {
	auto n_attr{ find_settings_param_attr(p_root_node, p_param_name) };
	if (n_attr)
		p_value = n_attr.as_float();
}

void fe::xml::read_setting_int(pugi::xml_node p_root_node, const std::string& p_param_name,
	int& p_value) {
	auto n_attr{ find_settings_param_attr(p_root_node, p_param_name) };
	if (n_attr)
		p_value = n_attr.as_int();
}

void fe::xml::read_setting_byte(pugi::xml_node p_root_node, const std::string& p_param_name,
	byte& p_value) {
	int tmp{ static_cast<int>(p_value) };
	read_setting_int(p_root_node, p_param_name, tmp);
	p_value = static_cast<byte>(tmp);
}

void fe::xml::read_setting_uint(pugi::xml_node p_root_node, const std::string& p_param_name,
	std::size_t& p_value) {
	auto n_attr{ find_settings_param_attr(p_root_node, p_param_name) };
	if (n_attr)
		p_value = n_attr.as_uint();
}

void fe::xml::read_setting_bool(pugi::xml_node p_root_node, const std::string& p_param_name,
	bool& p_value) {
	auto n_attr{ find_settings_param_attr(p_root_node, p_param_name) };
	if (n_attr)
		p_value = n_attr.as_bool();
}

// eoe config helpers
pugi::xml_document fe::xml::load_config_xml(const std::string& p_config_xml_file,
	bool p_throw_on_file_not_exists) {

	pugi::xml_document l_doc;
	auto loadresult{ l_doc.load_file(p_config_xml_file.c_str()) };
	if (!loadresult) {
		if (loadresult.status == pugi::status_file_not_found) {
			if (p_throw_on_file_not_exists)
				throw std::runtime_error("File not found: " + p_config_xml_file);
			else
				return l_doc;
		}
		else {
			throw std::runtime_error(std::format(
				"Could not parse XML file '{}': {} (offset {})",
				p_config_xml_file,
				loadresult.description(),
				loadresult.offset
			));
		}
	}

	auto n_root{ l_doc.child(c::TAG_CONFIG_ROOT) };

	if (!n_root)
		throw std::runtime_error(std::format(
			"Invalid XML file '{}': missing <{}> root element",
			p_config_xml_file, c::TAG_CONFIG_ROOT
		));

	return l_doc;
}

void fe::xml::load_configuration(const pugi::xml_document& p_doc,
	const fe::ConfigRegion& p_region,
	std::map<std::string, std::size_t>& p_constants,
	std::map<std::string, std::pair<std::size_t, std::size_t>>& p_pointers,
	std::map<std::string, std::vector<byte>>& p_sets,
	std::map<std::string, std::map<byte, std::string>>& p_byte_maps,
	std::map<std::string, std::string>& p_strings,
	std::map<std::string, std::map<std::string, std::string>>& p_string_maps,
	std::map<std::string, bool>& p_bools,
	const std::vector<byte>& p_rom) {

	auto n_root{ p_doc.child(c::TAG_CONFIG_ROOT) };

	// constants
	auto n_consts{ n_root.child(c::TAG_CONSTANTS) };
	if (n_consts) {
		for (auto n_const{ n_consts.child(c::TAG_CONSTANT) }; n_const;
			n_const = n_const.next_sibling(c::TAG_CONSTANT)) {

			if (matches_config_region(n_const, p_region)) {

				std::string l_name{ n_const.attribute(c::ATTR_NAME).as_string() };

				if (p_constants.find(l_name) == end(p_constants))
					p_constants.insert(std::make_pair(l_name,
						parse_numeric(n_const.attribute(c::ATTR_VALUE).as_string())
					));
			}
		}
	}

	// pointers
	auto n_ptrs{ n_root.child(c::TAG_POINTERS) };
	if (n_ptrs) {
		for (auto n_ptr{ n_ptrs.child(c::TAG_POINTER) }; n_ptr;
			n_ptr = n_ptr.next_sibling(c::TAG_POINTER)) {

			if (matches_config_region(n_ptr, p_region)) {

				std::string l_name{ n_ptr.attribute(c::ATTR_NAME).as_string() };

				if (p_pointers.find(l_name) == end(p_pointers))
					p_pointers.insert(std::make_pair(l_name,
						std::make_pair(
							parse_numeric(n_ptr.attribute(c::ATTR_VALUE).as_string()),
							parse_numeric(n_ptr.attribute(c::ATTR_ZERO_ADDR).as_string())
						)
					));
			}
		}
	}

	// sets
	auto n_sets{ n_root.child(c::TAG_SETS) };
	if (n_sets) {
		for (auto n_set{ n_sets.child(c::TAG_SET) }; n_set;
			n_set = n_set.next_sibling(c::TAG_SET)) {

			if (matches_config_region(n_set, p_region)) {

				std::string l_name{ n_set.attribute(c::ATTR_NAME).as_string() };

				if (p_sets.find(l_name) == end(p_sets))
					p_sets.insert(std::make_pair(l_name,
						parse_byte_list(n_set.attribute(c::ATTR_VALUES).as_string())
					));
			}
		}
	}

	// bools
	auto n_bools{ n_root.child(c::TAG_BOOLS) };
	if (n_bools) {
		for (auto n_bool{ n_bools.child(c::TAG_BOOL) }; n_bool;
			n_bool = n_bool.next_sibling(c::TAG_BOOL)) {

			if (matches_config_region(n_bool, p_region)) {

				std::string l_name{ n_bool.attribute(c::ATTR_NAME).as_string() };

				if (p_bools.find(l_name) == end(p_bools)) {
					bool final_bool_value{ false };

					if (n_bool.attribute(c::ATTR_VALUE)) {
						final_bool_value = n_bool.attribute(c::ATTR_VALUE).as_bool();
					}
					else if (n_bool.attribute(c::ATTR_CONDITION)) {
						final_bool_value = evaluate_bool_condition(
							p_rom,
							n_bool.attribute(c::ATTR_CONDITION).as_string());
					}
					else
						throw std::runtime_error(
							std::format("Boolean '{}' has neither value nor condition", l_name)
						);

					p_bools.insert(std::make_pair(l_name, final_bool_value));
				}
			}
		}
	}

	// strings
	auto n_strings{ n_root.child(c::TAG_STRINGS) };
	if (n_strings) {
		for (auto n_string{ n_strings.child(c::TAG_STRING) }; n_string;
			n_string = n_string.next_sibling(c::TAG_STRING)) {

			if (matches_config_region(n_string, p_region)) {

				std::string l_name{ n_string.attribute(c::ATTR_NAME).as_string() };

				if (p_strings.find(l_name) == end(p_strings)) {
					const auto attr_value{ n_string.attribute(c::ATTR_VALUE) };

					p_strings.insert(std::make_pair(
						l_name,
						attr_value ? attr_value.as_string() : n_string.text().as_string()
					));
				}
			}
		}
	}

	// maps byte -> string (labels, char maps etc)
	auto n_bmaps{ n_root.child(c::TAG_BYTE_TO_STR_MAPS) };
	if (n_bmaps) {
		for (auto n_bmap{ n_bmaps.child(c::TAG_BYTE_TO_STR_MAP) }; n_bmap;
			n_bmap = n_bmap.next_sibling(c::TAG_BYTE_TO_STR_MAP)) {

			if (matches_config_region(n_bmap, p_region)) {

				std::string l_name{ n_bmap.attribute(c::ATTR_NAME).as_string() };

				// first matching map wins; merge maps only add missing entries
				if (p_byte_maps.find(l_name) == end(p_byte_maps) ||
					n_bmap.attribute(c::ATTR_MERGE).as_bool(false)) {
					std::map<byte, std::string> l_tmp_bmap;

					for (auto n_entry{ n_bmap.child(c::TAG_ENTRY) }; n_entry;
						n_entry = n_entry.next_sibling(c::TAG_ENTRY)) {

						const byte l_key{ parse_numeric_byte(n_entry.attribute(c::ATTR_BYTE).as_string()) };

						if (l_tmp_bmap.find(l_key) != end(l_tmp_bmap))
							throw std::runtime_error(std::format(
								"Duplicate byte key {} in byte_to_string_map '{}'",
								byte_to_hex(l_key), l_name));

						l_tmp_bmap.insert(std::make_pair(
							l_key,
							n_entry.attribute(c::ATTR_STRING).as_string()
						));
					}

					auto l_it{ p_byte_maps.find(l_name) };
					if (l_it == end(p_byte_maps))
						p_byte_maps.insert(std::make_pair(l_name, std::move(l_tmp_bmap)));
					else
						for (const auto& [key, value] : l_tmp_bmap)
							l_it->second.insert(std::make_pair(key, value));
				}
			}
		}
	}

	// maps string -> string
	auto n_str_maps{ n_root.child(c::TAG_STRING_TO_STR_MAPS) };
	if (n_str_maps) {
		for (auto n_str_map{ n_str_maps.child(c::TAG_STRING_TO_STR_MAP) }; n_str_map;
			n_str_map = n_str_map.next_sibling(c::TAG_STRING_TO_STR_MAP)) {

			if (matches_config_region(n_str_map, p_region)) {

				std::string l_name{ n_str_map.attribute(c::ATTR_NAME).as_string() };

				if (p_string_maps.find(l_name) == end(p_string_maps)) {
					std::map<std::string, std::string> l_tmp_str_map;

					for (auto n_entry{ n_str_map.child(c::TAG_ENTRY) }; n_entry;
						n_entry = n_entry.next_sibling(c::TAG_ENTRY)) {
						l_tmp_str_map.insert(std::make_pair(
							n_entry.attribute(c::ATTR_KEY).as_string(),
							n_entry.attribute(c::ATTR_VALUE).as_string()
						));
					}

					p_string_maps.insert(std::make_pair(l_name, l_tmp_str_map));
				}
			}
		}
	}
}

void fe::xml::load_configuration(const std::string& p_config_xml_file,
	const fe::ConfigRegion& p_region,
	std::map<std::string, std::size_t>& p_constants,
	std::map<std::string, std::pair<std::size_t, std::size_t>>& p_pointers,
	std::map<std::string, std::vector<byte>>& p_sets,
	std::map<std::string, std::map<byte, std::string>>& p_byte_maps,
	std::map<std::string, std::string>& p_strings,
	std::map<std::string, std::map<std::string, std::string>>& p_string_maps,
	std::map<std::string, bool>& p_bools,
	const std::vector<byte>& p_rom,
	bool p_throw_on_file_not_exists) {
	auto doc{ load_config_xml(p_config_xml_file, p_throw_on_file_not_exists) };
	if (doc)
		return load_configuration(doc, p_region, p_constants, p_pointers,
			p_sets, p_byte_maps, p_strings, p_string_maps, p_bools, p_rom);
}

std::vector<fe::RegionDefinition> fe::xml::load_region_defs(const std::string& p_config_xml_file,
	bool p_throw_on_file_not_exists) {
	auto doc{ load_config_xml(p_config_xml_file, p_throw_on_file_not_exists) };
	if (!doc)
		return {};
	return load_region_defs(doc);
}

std::vector<fe::RegionDefinition> fe::xml::load_region_defs(const pugi::xml_document& p_doc) {
	std::vector<fe::RegionDefinition> result;

	auto n_root{ p_doc.child(c::TAG_CONFIG_ROOT) };
	auto n_regions{ n_root.child(c::TAG_REGIONS) };

	if (n_regions) {
		for (auto n_region{ n_regions.child(c::TAG_REGION) }; n_region;
			n_region = n_region.next_sibling(c::TAG_REGION)) {
			fe::RegionDefinition l_region;

			l_region.m_name = n_region.attribute(c::ATTR_NAME).as_string();
			if (n_region.attribute(c::ATTR_FILE_SIZE))
				l_region.m_filesize = parse_numeric(n_region.attribute(c::ATTR_FILE_SIZE).as_string());

			if (n_region.attribute(c::ATTR_CRC32))
				l_region.m_crc32 = static_cast<unsigned>(
					parse_numeric(n_region.attribute(c::ATTR_CRC32).as_string()));

			if (n_region.attribute(c::ATTR_COMPATIBLE_REGIONS)) {

				for (const auto& reg : split_csv(n_region.attribute(
					c::ATTR_COMPATIBLE_REGIONS).as_string())) {
					l_region.m_compatible_regions.insert(reg);
				}
			}

			for (auto n_sig{ n_region.child(c::TAG_SIGNATURE) }; n_sig;
				n_sig = n_sig.next_sibling(c::TAG_SIGNATURE)) {
				l_region.m_defs.push_back(std::make_pair(
					parse_numeric(n_sig.attribute(c::ATTR_OFFSET).as_string()),
					parse_byte_list(n_sig.attribute(c::ATTR_VALUES).as_string())
				));
			}

			result.push_back(l_region);
		}
	}

	return result;
}

// utility functions
bool fe::xml::region_match(const fe::ConfigRegion& current_region, const std::string& region_list,
	bool exact_match_only) {
	size_t start = 0;
	size_t end;

	while ((end = region_list.find(',', start)) != std::string::npos) {
		std::string token = region_list.substr(start, end - start);
		token = trim_whitespace(token);
		if (token == current_region.region)
			return true;

		if (!exact_match_only &&
			current_region.compatible_regions.contains(token))
			return true;

		start = end + 1;
	}

	// Handle final token
	std::string token{ trim_whitespace(region_list.substr(start)) };

	if (token == current_region.region)
		return true;

	if (!exact_match_only &&
		current_region.compatible_regions.contains(token))
		return true;

	return false;
}

bool fe::xml::matches_config_region(const pugi::xml_node& p_node,
	const fe::ConfigRegion& p_region) {
	if (!p_node.attribute(c::TAG_REGION))
		return true;

	bool exact_match_only{
		p_node.attribute(c::ATTR_EXACT_MATCH_ONLY).as_bool(false)
	};

	return region_match(
		p_region,
		p_node.attribute(c::TAG_REGION).as_string(),
		exact_match_only
	);
}

bool fe::xml::is_byte_match(const std::vector<byte>& p_rom, std::size_t p_offset,
	const std::vector<byte>& p_vals) {
	if (p_rom.size() < (p_offset + p_vals.size()))
		return false;

	for (std::size_t i{ 0 }; i < p_vals.size(); ++i)
		if (p_vals[i] != p_rom[p_offset + i])
			return false;

	return true;
}

bool fe::xml::evaluate_bool_condition(const std::vector<byte>& p_rom,
	const std::string& p_condition) {
	std::size_t pos{ 0 };

	while (pos < p_condition.size()) {

		// skip whitespace
		while (pos < p_condition.size() &&
			std::isspace(static_cast<unsigned char>(p_condition[pos])))
			++pos;

		if (pos >= p_condition.size())
			break;

		auto eq_pos{ p_condition.find('=', pos) };

		if (eq_pos == std::string::npos)
			throw std::runtime_error(
				"Invalid condition expression: " + p_condition);

		const bool negate{ eq_pos > pos && p_condition[eq_pos - 1] == '!' };
		const auto offset_end{ negate ? eq_pos - 1 : eq_pos };

		std::string offset_str{
			trim_whitespace(
				p_condition.substr(pos, offset_end - pos))
		};

		pos = eq_pos + 1;

		std::size_t end_pos{ pos };

		while (end_pos < p_condition.size() &&
			!std::isspace(static_cast<unsigned char>(p_condition[end_pos])))
			++end_pos;

		std::string bytes_str{
			p_condition.substr(pos, end_pos - pos)
		};

		pos = end_pos;

		const auto offset{ parse_numeric(offset_str) };
		const auto bytes{ parse_byte_list(bytes_str) };
		const bool match{ is_byte_match(p_rom, offset, bytes) };

		if (negate ? match : !match)
			return false;
	}

	return true;
}

std::string fe::xml::join_bytes(const std::vector<byte>& p_bytes, bool p_hex) {
	if (p_bytes.empty())
		return std::string();
	else {

		std::string result = (p_hex ? byte_to_hex(p_bytes[0]) : std::to_string(p_bytes[0]));

		for (size_t i = 1; i < p_bytes.size(); ++i)
			result += "," + (p_hex ? byte_to_hex(p_bytes[i]) : std::to_string(p_bytes[i]));

		return result;
	}
}

std::string fe::xml::trim_whitespace(const std::string& p_value) {
	std::size_t start = 0;
	while (start < p_value.size() && std::isspace(static_cast<unsigned char>(p_value[start]))) ++start;

	std::size_t end = p_value.size();
	while (end > start && std::isspace(static_cast<unsigned char>(p_value[end - 1])))
		--end;

	return p_value.substr(start, end - start);
}

byte fe::xml::parse_numeric_byte(const std::string& p_token) {
	size_t result = parse_numeric(p_token);
	if (result > 0xff)
		throw std::runtime_error("Value exceeds byte range: " + p_token);
	return static_cast<byte>(result);
}

size_t fe::xml::parse_numeric(const std::string& p_token) {
	std::string value = trim_whitespace(p_token);
	if (value.empty())
		throw std::runtime_error("Empty value");

	int base = 10;
	std::string number = value;

	// Hex formats: 0xNN or $NN
	if (value.size() >= 2 && value[0] == '0' && (value[1] == 'x' || value[1] == 'X')) {
		base = 16;
		number = value.substr(2);
	}
	else if (value[0] == '$') {
		base = 16;
		number = value.substr(1);
	}
	if (number.empty())
		throw std::runtime_error("Numeric prefix has no digits: " + p_token);

	size_t result = 0;
	for (char c : number) {
		int digit{ -1 };
		if (c >= '0' && c <= '9')
			digit = c - '0';
		else if (c >= 'a' && c <= 'f')
			digit = c - 'a' + 10;
		else if (c >= 'A' && c <= 'F')
			digit = c - 'A' + 10;

		if (digit < 0 || digit >= base)
			throw std::runtime_error("Invalid digit in token: " + p_token);
		if (result > (std::numeric_limits<size_t>::max() - static_cast<size_t>(digit))
			/ static_cast<size_t>(base))
			throw std::runtime_error("Numeric token out of range: " + p_token);

		result = result * static_cast<size_t>(base) + static_cast<size_t>(digit);
	}

	return result;
}

std::vector<std::string> fe::xml::split_bytes(const std::string& p_values) {
	std::vector<std::string> l_result;
	std::size_t start = 0;

	while (start < p_values.size()) {
		std::size_t end = p_values.find(',', start);
		if (end == std::string::npos) end = p_values.size();

		l_result.push_back(trim_whitespace(p_values.substr(start, end - start)));
		start = end + 1;
	}

	return l_result;
}

std::vector<std::string> fe::xml::split_csv(const std::string& p_values) {
	std::vector<std::string> result;

	std::size_t start = 0;

	while (start < p_values.size()) {

		std::size_t end = p_values.find(',', start);

		if (end == std::string::npos)
			end = p_values.size();

		std::string token{
			trim_whitespace(
				p_values.substr(start, end - start)
			)
		};

		if (!token.empty())
			result.push_back(token);
		start = end + 1;
	}

	return result;
}

std::string fe::xml::byte_to_hex(byte p_byte) {
	constexpr char hex_chars[] = "0123456789abcdef";
	std::string out{ c::HEX_PREFIX };
	out += hex_chars[(p_byte >> 4) & 0xF];
	out += hex_chars[p_byte & 0xF];
	return out;
}

// parse comma - separated string (takes decimals, hex, prefixed by 0x, 0X or $, trims whitespace) into vector of bytes
std::vector<byte> fe::xml::parse_byte_list(const std::string& input) {
	std::vector<byte> result;
	for (const auto& token : split_bytes(input)) {
		result.push_back(parse_numeric_byte(token));
	}
	return result;
}

fe::DoorType fe::xml::text_to_doortype(const std::string& p_str) {
	if (p_str == c::VAL_DOOR_TYPE_BUILDING)
		return fe::DoorType::Building;
	else if (p_str == c::VAL_DOOR_TYPE_INTERCHUNK)
		return fe::DoorType::SameWorld;
	else if (p_str == c::VAL_DOOR_TYPE_NEXTCHUNK)
		return fe::DoorType::NextWorld;
	else if (p_str == c::VAL_DOOR_TYPE_PREVCHUNK)
		return fe::DoorType::PrevWorld;
	else
		throw std::runtime_error("Invalid door-type given in xml");
}
