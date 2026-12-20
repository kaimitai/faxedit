#ifndef FE_MAINWINDOW_H
#define FE_MAINWINDOW_H

#include <SDL3/SDL.h>
#include <deque>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include "fe/MessageCallback.h"
#include "gfx.h"
#include "UndoInterface.h"
#include "ClipBoardManager.h"
#include "fe/EditorSettings.h"
#include "fe/sprite/SpriteGfxSnapshotManager.h"
#include "fe/Config.h"
#include "fe/Game.h"
#include "common/klib/Image.h"
#include "fe/WorldVisualizer.h"
#include "fe/ROM_Manager.h"
#include "fi/IScriptLoader.h"
#include "./../common/imgui/imgui.h"
#include "./../common/imgui/imgui_impl_sdl3.h"
#include "./../common/imgui/imgui_impl_sdlrenderer3.h"

namespace fh {
	class HackManager;
}

namespace fe {

	enum EditMode { TilemapEditMode, Sprites, Doors, Scrolling, Transitions, Other };
	enum ChrPickerMode { Default, HUD, All };
	enum GfxEditMode { WorldChr, BgGraphics, WorldPalettes, GfxPalettes, HUDAttributes, WorldChrBank, GfxChrBank };
	enum class SpriteGfxEditMode { Settings, Portraits, NPC, Player };
	enum class CinematicEditMode { Player, Ripples, Waterfall, Palette, AnimationFrames };

	struct Size4 {
		std::size_t x, y, w, h;
	};

	struct MainCache {
		// labels
		std::map<byte, std::string> m_labels_cmd_byte,
			m_labels_door_reqs, m_labels_block_props,
			m_labels_palettes, m_labels_spec_sprite_sets,
			m_labels_music, m_labels_buildings, m_labels_tilesets,
			m_labels_sprite_types, m_labels_sprite_handlers;
		std::vector<std::string> m_labels_worlds, m_labels_sprites;
		// counts
		std::size_t m_sprite_count, m_iscript_count, m_music_count,
			m_command_byte_count;
		// palettes shared between worlds and game gfx images
		std::map<std::size_t, std::string> m_shared_palettes;
		// flags
		bool m_disable_pal2_mus;
		// sprite dimensions; holding sprite size and cartesian offsets per animation frame
		std::vector<fe::SpriteAnimationGUIData> m_sprite_dims;
		// iscripts
		fi::ScriptOpcodeInfo iscript_opcode_info;
		std::map<std::size_t, std::vector<fi::AsmToken>> m_iscripts;
		std::vector<klib::RGB> m_nes_palette;
		// world tileset cache (for all 256 ppu tiles, not only tileset tiles)
		std::vector<std::vector<klib::NES_tile>> m_world_ppu_tilesets;
	};

	struct Viewport {
		float src_x0_px;
		float src_y0_px;
		float src_x1_px;
		float src_y1_px;

		float cam_x0;
		float cam_y0;
		float cam_w;
		float cam_h;

		float visible_w_px;
		float visible_h_px;
	};

	struct Camera {
		float center_x_px, center_y_px;
		float zoom, m_zoom_factor;

		Camera(void);

		void reset(void);
		void set_zoom_factor(float p_factor);
		void clamp_to(const Viewport& vp);
		void pan(float p_dx_px, float p_dy_px, const fe::Viewport& p_vp);
		void zoom_at(float p_wheel_delta, float p_anchor_x, float p_anchor_y,
			float p_u, float p_v, const fe::Viewport& p_vp);
		void zoom_about_center(float p_delta, const Viewport& p_vp);
		void zoom_in(const Viewport& p_vp);
		void zoom_out(const Viewport& p_vp);
	};

	struct WorldNavigationState {
		std::size_t screen{ 0 };
		std::size_t palette{ 0 };
	};

	class MainWindow {

		// message callback for reports from eoe_core
		fe::MessageCallback m_msg_callback;
		// config
		fe::Config m_config;
		// tilemap undo interface
		std::optional<fe::UndoInterface> m_undo;
		fe::SpriteGfxSnapshotManager m_sprite_snap_manager;
		// settings
		fe::EditorSettings m_settings;
		// cache
		fe::MainCache m_cache;
		// file info
		std::filesystem::path m_path;
		std::string m_filename, m_loaded_rom_path, m_region_override;
		// screen rendering
		Camera camera;

		// selectors
		std::vector<WorldNavigationState> m_world_navigation_states;

		std::size_t
			// world
			m_sel_chunk,
			// screen objects
			m_sel_door, m_sel_sprite,
			// tilemap editor
			// select a tile or a region
			m_sel_tile_x, m_sel_tile_y,
			m_sel_tile_x2, m_sel_tile_y2,
			// metatile select editor
			m_sel_metatile,
			// npc bundles aka building parameters
			m_sel_npc_bundle, m_sel_npc_bundle_sprite,
			// selected iscript
			m_sel_iscript,
			// gfx selectors
			m_sel_gfx_ts_world,
			m_sel_gfx_ts_screen;
		// clipboard
		fe::ClipboardManager m_clip_manager;
		// rendering options
		bool m_iscript_window, m_iscript_win_set_focus,
			m_gfx_window, m_sprite_gfx_window, m_cinematic_window,
			m_visualization_window, m_settings_window,
			m_scripting_window;

		fe::ChrTilemap m_hud_tilemap;

		fe::EditMode m_emode;
		fe::GfxEditMode m_gfx_emode;
		std::size_t m_atlas_tileset_no, m_atlas_palette_no,
			m_atlas_new_tileset_no;
		bool m_atlas_force_update;
		std::optional<fe::Game> m_game;
		fe::gfx m_gfx;
		std::deque<fe::Message> m_messages;
		fe::ROM_Manager m_rom_manager;

		// oscillating color for selected object
		SDL_Color m_pulse_color;
		float m_pulse_time, m_anim_time;
		std::size_t m_anim_frame;

		// application exit handler variables
		bool m_exit_app_requested, m_exit_app_granted;

		void apply_font_scale(float p_scale) const;
		void imgui_text(const std::string& p_str) const;
		void regenerate_atlas_if_needed(SDL_Renderer* p_rnd);
		void load_rom(SDL_Renderer* p_rnd, const std::string& p_filepath,
			const std::string& p_region = std::string());
		std::pair<std::string, std::string> get_config_file_paths(const std::string& p_rom_path);
		int load_external_rom_data(const std::vector<byte>& p_bytes);
		void cache_config_variables(void);
		fe::Config hot_reload_config(void);

		std::string get_ips_path(void) const;
		std::string get_xml_path(void) const;
		std::string get_nes_path(void) const;
		std::string get_filepath(const std::string& p_ext, bool p_add_out = false) const;
		std::string get_settings_xml_path(void) const;

		std::string get_description(byte p_index, const std::map<byte, std::string>& p_map, bool p_show_idx = true) const;
		std::string get_description(byte p_index, const std::vector<std::string>& p_vec) const;
		std::string get_sprite_label(std::size_t p_sprite_id) const;

		void draw_metatile_info(std::size_t p_sel_chunk, std::size_t p_sel_screen,
			std::size_t p_sel_x, std::size_t p_sel_y);

		void generate_world_tilesets(void);
		void draw_control_window(SDL_Renderer* p_rnd);
		void draw_screen_tilemap_window(SDL_Renderer* p_rnd);
		void draw_metadata_window(SDL_Renderer* p_rnd);
		void draw_iscript_window(SDL_Renderer* p_rnd);
		void draw_filepicker_window(SDL_Renderer* p_rnd);
		void draw_exit_app_window(SDL_Renderer* p_rnd);
		void draw_gfx_window(SDL_Renderer* p_rnd);
		void draw_sprite_gfx_window(SDL_Renderer* p_rnd);
		void show_gfx_chr_bank_screen(SDL_Renderer* p_rnd);
		void show_world_chr_bank_screen(SDL_Renderer* p_rnd);
		void draw_cinematic_window(SDL_Renderer* p_rnd);
		void draw_visualization_window(SDL_Renderer* p_rnd);
		void draw_settings_window(SDL_Renderer* p_rnd);
		void draw_scripting_window(void);

		bool draw_sprite_slider(const std::string& p_id, std::size_t& sprite_no);
		void draw_sprite_metadata_tab(SDL_Renderer* p_rnd);

		void show_output_messages(void) const;

		void add_message(const std::string& p_msg, fe::MsgType p_type = fe::MsgType::Info,
			bool p_allow_repeat = false);

		std::optional<std::pair<byte, byte>> show_position_slider(byte p_x, byte p_y);
		void show_world_screen_slider(std::size_t& p_world, std::size_t& p_screen);
		void show_sprite_screen(fe::Sprite_set& p_sprites, std::size_t& p_sel_sprite);
		void show_sprite_npc_bundle_screen(void);
		void show_stage_door_data(fe::Door& p_door);
		void show_randomizer_sameworld_door_data(fe::Door& p_door);
		void show_stages_data(void);
		void show_screen_scroll_data(void);

		void show_mt_definition_tab(SDL_Renderer* p_rnd, fe::Chunk& p_chunk);

		void show_sprite_set_contents(std::size_t p_sprite_set);
		void show_scene(fe::Scene& p_scene, bool p_show_pos);

		std::string get_editmode_as_string(void) const;

		Size4 get_selection_dims(void) const;
		void clipboard_copy(void);
		void clipboard_paste(bool l_update_data = true);
		// randumizer copy/paste
		void clipboard_copy_randumizer(void);
		void clipboard_paste_randumizer(void);
		// helper for the tilemap change
		void clipboard_copy_tilemap_changes(bool p_incl_header);

		void scroll_button(std::string p_button_text, std::optional<byte> p_scroll_dest);
		void scroll_left_button(const fe::Screen& p_screen);
		void scroll_right_button(const fe::Screen& p_screen);
		void scroll_up_button(const fe::Screen& p_screen);
		void scroll_down_button(const fe::Screen& p_screen);
		void enter_door_button(const fe::Screen& p_screen);
		void transition_sw_button(const fe::Screen& p_screen);
		void transition_ow_button(const fe::Screen& p_screen);

		void enter_randomizer_stage_door(const fe::Door& p_door);

		// selection helpers
		std::size_t get_selected_world(void) const;
		std::size_t get_selected_screen(void) const;
		std::size_t get_selected_palette(void) const;
		bool select_world(std::size_t p_world);
		bool select_screen(std::size_t p_screen);
		void select_palette(std::size_t p_palette);
		void select_default_palette(void);
		bool navigate_to(std::size_t p_world, std::size_t p_screen);
		bool is_valid_selection(std::size_t p_world, std::size_t p_screen) const;
		bool validate_selection(bool p_clamp_screen = false);
		void init_world_navigation(bool p_reset);
		void select_default_tileset(void);
		void select_default_palette_and_tileset(void);

		// screen element draw functions
		void draw_sprites(SDL_Renderer* p_rnd,
			const std::vector<fe::Sprite>& p_sprites,
			std::size_t p_sel_sprite_no) const;

		// helper functions for the gfx file import
		std::string get_bmp_path(void) const;
		std::string get_bmp_filename(std::size_t p_gfx_key) const;
		std::string get_bmp_filepath(std::size_t p_gfx_key) const;
		ImVec4 SDL_Color_to_imgui(const SDL_Color& c) const;
		bool show_palette_window(std::size_t p_pal_key, std::vector<byte>& p_palette);
		std::vector<byte> update_pal_bg_idx(std::vector<byte>& p_palette, byte p_nes_pal_idx);

		// world tileset import/export shared procedures
		void refresh_world_gfx(SDL_Renderer* p_rnd, std::size_t p_gfx_key,
			const fe::WorldTilesetGfxDef& p_gfx_def);
		void save_world_gfx(std::size_t p_gfx_key, const fe::WorldTilesetGfxDef& p_gfx_def);
		void load_world_gfx(SDL_Renderer* p_rnd, std::size_t p_gfx_key,
			fe::WorldTilesetGfxDef p_gfx_def, fe::ChrDedupMode p_dedup_mode);
		void commit_world_gfx(std::size_t p_gfx_key, const fe::WorldTilesetGfxDef& p_gfx_def);
		void draw_custom_world_gfx(SDL_Renderer* p_rnd, fe::ChrDedupMode p_dedup_mode);

		void initialize_hud_tilemap(void);
		void generate_door_req_gfx(SDL_Renderer* p_rnd);

		// gfx functions for chr logic
		std::pair<std::vector<fe::ChrGfxTile>, std::set<std::size_t>> get_complete_world_tileset_w_metadata(std::size_t p_tileset_no,
			bool p_normalize = false) const;
		std::pair<std::vector<klib::NES_tile>, std::set<std::size_t>> get_world_tileset_w_metadata(std::size_t p_tileset_no) const;
		void set_world_tileset_tiles(SDL_Renderer* p_rnd, std::size_t p_tileset_no,
			const fe::ChrReorderResult& p_result);
		void set_world_tileset_tiles(SDL_Renderer* p_rnd, std::size_t p_tileset_no,
			const std::vector<klib::NES_tile>& p_tiles);
		fe::ChrReorderResult reorder_chr_tiles(const std::vector<klib::NES_tile>& tiles,
			const std::set<std::size_t>& fixed_indexes = std::set<std::size_t>()) const;
		std::string get_chr_folder(void) const;
		std::string get_chr_file_path(const std::string& p_bank_id) const;
		void save_chr(const std::vector<klib::NES_tile>& tiles, const std::string& p_bank_id,
			klib::NESTileFormat p_format = klib::NESTileFormat::TwoBPP);
		std::vector<klib::NES_tile> load_chr(const std::string& p_bank_id, std::size_t p_chr_tile_count,
			klib::NESTileFormat p_format = klib::NESTileFormat::TwoBPP);

		// sprite gfx functions and procedures
		void show_sprite_gfx_editor(SDL_Renderer* p_rnd,
			std::size_t p_coll, fe::SpriteFrameCollection& p_collection);
		std::string get_sprite_gfx_file_prefix(std::size_t p_gfx_key) const;
		std::string get_sprite_gfx_bank_name(std::size_t p_coll_id, std::size_t p_sel_bank_id,
			std::size_t p_bank_id, std::size_t p_bank_count, std::size_t p_tile_count) const;
		std::optional<std::pair<int, int>> imgui_select_tile_image(SDL_Texture* tex, float scale, int& p_sel_x, int& p_sel_y) const;

		// cinematic ui helpers
		void show_cinematic_edit_mode(bool& p_mode);
		void show_cinematic_position(fe::AnimPosition& p_pos) const;
		void show_cinematic_threshold(fe::DepthState& p_pos) const;
		void show_cinematic_velocity(fe::Velocity& p_velocity) const;
		void show_cinematic_frames(SDL_Renderer* p_rnd);

		void export_cinematic_chr_bank(const std::vector<klib::NES_tile>& p_bank);
		void import_cinematic_chr_bank(std::vector<klib::NES_tile>& p_cinematic_bank);
		void export_cinematic_frame_bmps(void);
		void import_cinematic_frame_bmps(void);

		// world visualization helpers
		void export_world_png(const fe::WorldVisualizer& p_visualizer,
			std::size_t p_world, std::size_t p_screen,
			const fe::SpriteGUILoader& p_sprites,
			const fe::WorldVisualizationOptions& p_options);

		void export_sprite_frame_bmps(const fe::SpriteFrameCollection& p_coll, std::size_t p_coll_id,
			std::size_t p_bank_id);
		void import_sprite_frame_bmps(fe::SpriteFrameCollection& p_coll, std::size_t p_coll_id,
			std::size_t p_bank_id);
		void export_sprite_chr_bank(const fe::SpriteFrameCollection& p_coll, std::size_t p_coll_id,
			std::size_t p_bank_id);
		void import_sprite_chr_bank(fe::SpriteFrameCollection& p_coll, std::size_t p_coll_id,
			std::size_t p_bank_id);

		void update_sgfx_result_for_common_bank(fe::SpriteImportResult& import);
		void generate_editor_sprite_gfx(SDL_Renderer* p_rnd);

		// load functions
		void load_xml(SDL_Renderer* p_rnd);

		// save functions
		void save_xml(void);
		void patch_nes_rom(bool p_in_place);

		// camera and screen rendering helpers
		void render_screen_texture(SDL_Renderer* p_rnd);
		void blit_screen_tilemap(SDL_Renderer* p_rnd, const fe::Chunk& p_chunk,
			const fe::Screen& p_screen, int src_x, int src_y, int src_w, int src_h,
			int world_x, int world_y, bool p_overlay);
		fe::Viewport get_viewport(void) const;
		std::pair<int, int> world_mt_to_view_mt(int x, int y) const;
		std::pair<float, float> view_px_to_world_px(float view_x, float view_y) const;
		std::pair<float, float> world_px_to_view_px(float world_x_px,
			float world_y_px) const;

		// debug and patching functions
		void dump_debug_data(bool p_complete = false);
		void generate_extended_flag_to_door_map_asm(const fe::Game& p_game, bool incl_defensive_returns) const;
		bool will_assemble_iscripts(void) const;
		void assemble_iscripts(const fe::Config& p_config, fh::HackManager& p_hack_mgr);
		void assemble_iscripts(const fe::Config& p_config);
		void assemble_bscripts(const fe::Config& p_config);
		void assemble_mscripts(const fe::Config& p_config);
		void build_misc(const fe::Config& p_config);
		void compile_mml(const fe::Config& p_config);
		void build_scripts_for_patch(const fe::Config& p_config, fh::HackManager& p_hack_mgr);
		std::filesystem::path get_script_dir(void) const;
		std::string get_script_path(const std::string& p_name, const std::string& p_extension) const;
		std::string get_mml_path(void) const;
		std::string get_script_file_prefix(const std::string& p_name) const;

		// scripting helpers
		void refresh_rom_caches(const std::vector<byte>& p_rom, bool p_report = true);
		bool refresh_iscript_cache(const std::vector<byte>& p_bytes, bool p_report = true);
		bool refresh_mscript_cache(const std::vector<byte>& p_bytes, bool p_report = true);
		void refresh_screen_event_handler_cache(const std::vector<byte>& p_bytes, bool p_report = true);

	public:

		MainWindow(SDL_Renderer* p_rnd,
			const std::string& p_filepath = std::string(),
			const std::string& p_region = std::string());
		void generate_metatile_textures(SDL_Renderer* p_rnd,
			std::size_t p_mt_no = 256);
		void draw(SDL_Renderer* p_rnd);

		void request_exit_app(void);
		bool is_exit_app_granted(void) const;
	};

}

#endif
