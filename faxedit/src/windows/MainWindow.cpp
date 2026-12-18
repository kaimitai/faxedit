#include "MainWindow.h"
#include "gfx.h"
#include "./../common/imgui/imgui.h"
#include "./../common/imgui/imgui_impl_sdl3.h"
#include "./../common/imgui/imgui_impl_sdlrenderer3.h"
#include "./../common/imguifiledialog/ImGuiFileDialog.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <map>
#include "common/klib/Bitreader.h"
#include "Imgui_helper.h"
#include "fe/fe_constants.h"
#include "fe/fe_app_constants.h"
#include "fe/xml/Xml_helper_settings.h"
#include "fe/script/ScriptManager.h"
#include "common/klib/Kfile.h"
#include "fe/game/GameManager.h"
#include "fe/game/game_gfx.h"

fe::MainWindow::MainWindow(SDL_Renderer* p_rnd, const std::string& p_filepath,
	const std::string& p_region) :
	m_sel_chunk{ 0 }, m_sel_door{ 0 },
	m_sel_sprite{ 0 }, m_sel_tile_x{ 0 }, m_sel_tile_y{ 0 },
	m_sel_tile_x2{ 16 }, m_sel_tile_y2{ 0 },
	m_gfx{ fe::gfx(p_rnd, c::TILEMAP_VIEW_PX_W, c::TILEMAP_VIEW_PX_H) },
	m_atlas_palette_no{ 1 },
	m_atlas_tileset_no{ 1 },
	m_atlas_new_tileset_no{ 0 },
	m_atlas_force_update{ true },
	m_sel_metatile{ 0 },
	m_sel_npc_bundle{ 0 },
	m_sel_iscript{ 0 },
	m_sel_gfx_ts_world{ 0 },
	m_sel_gfx_ts_screen{ 0 },
	m_emode{ fe::EditMode::TilemapEditMode },
	m_gfx_emode{ fe::GfxEditMode::WorldChr },
	m_pulse_color{ 255, 255, 102, 255 }, // light yellow },
	m_pulse_time{ 0.0f },
	m_anim_time{ 0.0f },
	m_anim_frame{ 0 },
	m_iscript_window{ false },
	m_gfx_window{ false },
	m_sprite_gfx_window{ false },
	m_cinematic_window{ false },
	m_visualization_window{ false },
	m_settings_window{ false },
	m_scripting_window{ false },
	m_iscript_win_set_focus{ false },
	// cached values
	m_cache{
		.m_sprite_count = 0,
		.m_iscript_count = 0,
		.m_music_count = 0,
		.m_command_byte_count = 3,
		.m_disable_pal2_mus = false
	},
	// exit handler variables
	m_exit_app_requested{ false },
	m_exit_app_granted{ false },
	// message callback
	m_msg_callback{ [this](const fe::Message& p_message) { add_message(p_message.text, p_message.type); } }
{
	add_message("It is recommended to read the documentation for usage tips", fe::MsgType::Info);
	add_message("Transitions Mode: Shift+Left Click to move OW-transition destinations, Ctrl+Left Click to move SW-transition destinations", fe::MsgType::Info);
	add_message("Sprites Mode: Shift+Left Click to move sprites", fe::MsgType::Info);
	add_message("Doors Mode: Shift+Left Click to move doors, Ctrl+Left Click to move destionation position", fe::MsgType::Info);
	add_message("ESC: Return to default view and close optional windows", fe::MsgType::Info);
	add_message("Camera: Ctrl+Wheel/Plus/Minus = Zoom, Space+Drag or Middle Drag = Pan", fe::MsgType::Info);
	add_message("              Ctrl+Z (undo), Ctrl+Y (redo)", fe::MsgType::Info);
	add_message("Tilemap Mode: Ctrl+C (copy), Ctrl+V (paste), Shift+V (Show selection), Ctrl+Left Click to \"tile pick\", Right Click to paint", fe::MsgType::Info);
	add_message("New: Change font scale under Settings > Rendering!", fe::MsgType::Success);
	add_message(std::format("Build date: {} {} CET",
		__DATE__, __TIME__), fe::MsgType::Info);
	add_message(std::format("Version: {}", c::APP_VERSION), fe::MsgType::Info);
	add_message(c::APP_URL, fe::MsgType::Success);
	add_message("Welcome to Echoes of Eolis by Kai E. Froeland <kai.froland@gmail.com>", fe::MsgType::Success);

	fe::xml::load_settings_xml(get_settings_xml_path(), m_settings);
	camera.set_zoom_factor(m_settings.m_cam_zoom_factor);
	apply_font_scale(m_settings.m_font_scale);

	if (!p_filepath.empty())
		load_rom(p_rnd, p_filepath, p_region);

	m_gfx.generate_icon_overlays(p_rnd);
}

void fe::MainWindow::draw(SDL_Renderer* p_rnd) {

	if (m_exit_app_requested) {
		if (!m_game.has_value())
			m_exit_app_granted = true;
		else
			draw_exit_app_window(p_rnd);
	}
	else if (m_game.has_value()) {

		const SDL_Color lc_pulse_start{ 153, 153, 0, 255 };   // dark yellow
		const SDL_Color lc_pulse_end{ 255, 255, 102, 255 }; // light yellow

		// update pulsating color and animation frame counter
		float deltatime{ ImGui::GetIO().DeltaTime };
		m_pulse_time += deltatime;
		m_anim_time += deltatime;
		float t = 0.5f * (1.0f + sinf(m_pulse_time * 5.0f));
		if (m_anim_time > 0.25f) {
			m_anim_time = 0;
			++m_anim_frame;
		}

		m_pulse_color.r = static_cast<Uint8>(lc_pulse_start.r + (lc_pulse_end.r - lc_pulse_start.r) * t);
		m_pulse_color.g = static_cast<Uint8>(lc_pulse_start.g + (lc_pulse_end.g - lc_pulse_start.g) * t);
		m_pulse_color.b = static_cast<Uint8>(lc_pulse_start.b + (lc_pulse_end.b - lc_pulse_start.b) * t);
		m_pulse_color.a = 255;

		// input handling regardless of editing mode
		bool l_ctrl{ ImGui::IsKeyDown(ImGuiMod_Ctrl) };
		bool l_shift{ ImGui::IsKeyDown(ImGuiMod_Shift) };
		bool l_alt{ ImGui::IsKeyDown(ImGuiMod_Alt) };

		try {
			if (l_ctrl && ImGui::IsKeyReleased(ImGuiKey_S))
				save_xml();
			else if (l_ctrl && ImGui::IsKeyReleased(ImGuiKey_P))
				patch_nes_rom(l_shift);
			else if (l_ctrl && l_shift && ImGui::IsKeyReleased(ImGuiKey_L))
				load_xml(p_rnd);
			else if (ImGui::IsKeyReleased(ImGuiKey_Escape)) {
				camera.reset();
				m_iscript_window = false;
				m_cinematic_window = false;
				m_gfx_window = false;
				m_sprite_gfx_window = false;
				m_visualization_window = false;
				m_settings_window = false;
				m_scripting_window = false;
			}
			else if (l_ctrl && (ImGui::IsKeyPressed(ImGuiKey_Equal) ||
				ImGui::IsKeyPressed(ImGuiKey_KeypadAdd))) {
				camera.zoom_in(get_viewport());
			}
			else if (l_ctrl && (ImGui::IsKeyPressed(ImGuiKey_Minus) ||
				ImGui::IsKeyPressed(ImGuiKey_KeypadSubtract))) {
				camera.zoom_out(get_viewport());
			}
			else if (ImGui::IsKeyReleased(ImGuiKey_B)) {
				m_settings.m_show_adjacent_screens = !m_settings.m_show_adjacent_screens;
			}
			else if (l_ctrl && l_shift && ImGui::IsKeyPressed(ImGuiKey_R))
				clipboard_paste_randumizer();
			else if (l_ctrl && ImGui::IsKeyPressed(ImGuiKey_R))
				clipboard_copy_randumizer();
			else {
				const auto& l_trav_screen{ m_game->m_chunks.at(get_selected_world()).m_screens.at(get_selected_screen()) };
				std::optional<byte> l_dest;

				if (ImGui::IsKeyReleased(ImGuiKey_LeftArrow) && l_trav_screen.m_scroll_left)
					l_dest = l_trav_screen.m_scroll_left;
				else if (ImGui::IsKeyReleased(ImGuiKey_RightArrow) && l_trav_screen.m_scroll_right)
					l_dest = l_trav_screen.m_scroll_right;
				else if (ImGui::IsKeyReleased(ImGuiKey_UpArrow) && l_trav_screen.m_scroll_up)
					l_dest = l_trav_screen.m_scroll_up;
				else if (ImGui::IsKeyReleased(ImGuiKey_DownArrow) && l_trav_screen.m_scroll_down)
					l_dest = l_trav_screen.m_scroll_down;

				if (l_dest.has_value() && !select_screen(l_dest.value()))
					add_message("Invalid scroll destination", fe::MsgType::Error);
			}

			// input handling, move to separate function later
			if (m_emode == fe::EditMode::TilemapEditMode) {
				if (l_ctrl && ImGui::IsKeyPressed(ImGuiKey_C)) {
					if (l_shift)
						clipboard_copy_tilemap_changes(true);
					else if (l_alt)
						clipboard_copy_tilemap_changes(false);
					else
						clipboard_copy();
				}
				else if (l_ctrl && ImGui::IsKeyPressed(ImGuiKey_V)) {
					clipboard_paste();
				}
				else if (l_shift && ImGui::IsKeyPressed(ImGuiKey_V)) {
					clipboard_paste(false);
				}

				else if (l_ctrl && ImGui::IsKeyPressed(ImGuiKey_Z)) {
					if (!m_undo->undo(get_selected_world(), get_selected_screen()))
						add_message("No tilemap changes to undo", fe::MsgType::Info);
				}
				else if (l_ctrl && ImGui::IsKeyPressed(ImGuiKey_Y)) {
					if (!m_undo->redo(get_selected_world(), get_selected_screen()))
						add_message("No tilemap changes to redo", fe::MsgType::Info);
				}
			}

		}
		catch (const std::exception& ex) {
			add_message(ex.what(), fe::MsgType::Error);
		}

		// input handling end
		regenerate_atlas_if_needed(p_rnd);

		SDL_SetRenderDrawColor(p_rnd, 0, 33, 71, 0);
		SDL_RenderClear(p_rnd);

		ImGui_ImplSDLRenderer3_NewFrame();
		ImGui_ImplSDL3_NewFrame();
		ImGui::NewFrame();

		render_screen_texture(p_rnd);

		draw_screen_tilemap_window(p_rnd);
		draw_control_window(p_rnd);
		draw_metadata_window(p_rnd);

		if (m_iscript_window)
			draw_iscript_window(p_rnd);
		if (m_gfx_window)
			draw_gfx_window(p_rnd);
		if (m_sprite_gfx_window)
			draw_sprite_gfx_window(p_rnd);
		if (m_cinematic_window)
			draw_cinematic_window(p_rnd);
		if (m_visualization_window)
			draw_visualization_window(p_rnd);
		if (m_settings_window)
			draw_settings_window(p_rnd);
		if (m_scripting_window)
			draw_scripting_window();

		ImGui::Render();
		ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), p_rnd);
	}
	else {
		draw_filepicker_window(p_rnd);
	}
}

void fe::MainWindow::apply_font_scale(float p_scale) const {
#ifdef __APPLE__
	constexpr float PLATFORM_FONT_SCALE{ 1.5f };
#else
	constexpr float PLATFORM_FONT_SCALE{ 1.0f };
#endif

	ImGui::GetStyle().FontScaleMain = PLATFORM_FONT_SCALE * p_scale;
}

void fe::MainWindow::imgui_text(const std::string& p_str) const {
	ImGui::TextUnformatted(p_str.c_str());
}

void fe::MainWindow::show_output_messages(void) const {
	const auto get_style_idx = [](fe::MsgType p_type) -> std::size_t {
		switch (p_type) {
		case fe::MsgType::Info: return 6;
		case fe::MsgType::Error: return 1;
		case fe::MsgType::Warning: return 4;
		case fe::MsgType::Success: return 2;
		default:
			throw std::runtime_error("Message Type not linked to UI color style");
		}
		};

	ImGui::SeparatorText("Output Messages");
	for (const auto& msg : m_messages) {
		ImGui::PushStyleColor(ImGuiCol_Text, ui::g_uiStyles[get_style_idx(msg.type)].active);
		ImGui::TextUnformatted(msg.text.c_str());
		ImGui::PopStyleColor();
	}
}

void fe::MainWindow::draw_metatile_info(std::size_t p_sel_chunk, std::size_t p_sel_screen,
	std::size_t p_sel_x, std::size_t p_sel_y) {

	byte l_metatile_id{ m_game->m_chunks.at(get_selected_world()).m_screens.at(get_selected_screen()).m_tilemap.at(p_sel_y).at(p_sel_x) };

	ImGui::Begin("Metatile##mt");

	imgui_text("Metatile ID: " +
		klib::Bitreader::byte_to_hex(l_metatile_id));

	imgui_text("Position: " + std::to_string(p_sel_x) + "," + std::to_string(p_sel_y));

	imgui_text("Property: " + klib::Bitreader::byte_to_hex(m_game->m_chunks.at(get_selected_world()).m_metatiles.at(l_metatile_id).m_block_property));

	ImGui::End();

}

void fe::MainWindow::regenerate_atlas_if_needed(SDL_Renderer* p_rnd) {
	const auto l_palette{ get_selected_palette() };

	if (m_atlas_new_tileset_no != m_atlas_tileset_no ||
		l_palette != m_atlas_palette_no ||
		m_atlas_force_update) {

		m_gfx.generate_atlas(p_rnd,
			m_cache.m_world_ppu_tilesets.at(m_atlas_new_tileset_no),
			m_game->m_palettes.at(l_palette));
		generate_metatile_textures(p_rnd);

		m_atlas_tileset_no = m_atlas_new_tileset_no;
		m_atlas_palette_no = l_palette;
		m_atlas_force_update = false;
	}
}

// can be regenerated independently of the atlas
void fe::MainWindow::generate_metatile_textures(SDL_Renderer* p_rnd,
	std::size_t p_mt_no) {
	const auto& mts{ m_game->m_chunks.at(get_selected_world()).m_metatiles };

	if (p_mt_no == 256) {
		for (std::size_t i{ 0 }; i < mts.size(); ++i)
			m_gfx.generate_mt_texture(p_rnd,
				m_game->m_chunks.at(get_selected_world()).m_metatiles.at(i).m_tilemap,
				i, mts[i].m_attr_tl);
	}
	else if (p_mt_no < mts.size())
		m_gfx.generate_mt_texture(p_rnd,
			m_game->m_chunks.at(get_selected_world()).m_metatiles.at(p_mt_no).m_tilemap,
			p_mt_no, mts[p_mt_no].m_attr_tl);

	// set the rendertarget back to default
	SDL_SetRenderTarget(p_rnd, nullptr);
}

std::string fe::MainWindow::get_description(byte p_index,
	const std::map<byte, std::string>& p_map, bool p_show_idx) const {
	const auto iter{ p_map.find(p_index) };

	if (iter == end(p_map))
		return std::format("Unknown ({})", klib::Bitreader::byte_to_hex(p_index));
	else if (p_show_idx)
		return std::format("{} ({})", iter->second, klib::Bitreader::byte_to_hex(p_index));
	else
		return std::format("{}", iter->second);
}

std::string fe::MainWindow::get_description(byte p_index,
	const std::vector<std::string>& p_vec) const {
	if (p_index < p_vec.size())
		return std::format("{} ({})", p_vec[p_index], klib::Bitreader::byte_to_hex(p_index));
	else
		return std::format("Unknown ({})", klib::Bitreader::byte_to_hex(p_index));
}

std::string fe::MainWindow::get_sprite_label(std::size_t p_sprite_id) const {
	return std::format("{} ({})",
		m_cache.m_labels_sprites[p_sprite_id],
		get_description(m_game->m_sprite_meta.m_sprite_meta.at(p_sprite_id).m_type, m_cache.m_labels_sprite_types, false)
	);
}

void fe::MainWindow::add_message(const std::string& p_msg, fe::MsgType p_type, bool p_allow_repeat) {
	if (m_messages.size() > 50)
		m_messages.pop_back();

	if (p_allow_repeat || m_messages.empty() || m_messages.front().text != p_msg)
		m_messages.push_front({ p_msg, p_type });
}

// remember to push and pop IDs before calling this function
std::optional<std::pair<byte, byte>> fe::MainWindow::show_position_slider(byte p_x, byte p_y) {

	byte l_x{ p_x }, l_y{ p_y };
	bool l_updated{ false };

	imgui_text("x");
	ImGui::SameLine();
	if (ui::imgui_slider_with_arrows("pslx", "", l_x, 0, 15))
		l_updated = true;

	imgui_text("y");
	ImGui::SameLine();
	if (ui::imgui_slider_with_arrows("psly", "", l_y, 0, 12))
		l_updated = true;

	if (l_updated)
		return std::make_pair(l_x, l_y);
	else
		return std::nullopt;
}

void fe::MainWindow::show_world_screen_slider(std::size_t& p_world, std::size_t& p_screen) {
	if (fe::ui::imgui_slider_with_arrows("##vws",
		std::format("World {}: {}", p_world, get_description(static_cast<byte>(p_world), m_cache.m_labels_worlds)),
		p_world, static_cast<std::size_t>(0), m_game->m_chunks.size() - 1,
		"",
		false, true)) {
		p_screen = std::min(p_screen, m_game->m_chunks.at(p_world).m_screens.size() - 1);
	}

	const auto& screens{ m_game->m_chunks.at(p_world).m_screens };

	fe::ui::imgui_slider_with_arrows("###vss",
		std::format("Screen #{}/{}", p_screen, screens.size()),
		p_screen, 0, screens.size() - 1, "", false, true);
}

void fe::MainWindow::show_sprite_screen(fe::Sprite_set& p_sprites, std::size_t& p_sel_sprite) {
	std::size_t l_sprite_cnt{ p_sprites.size() };

	auto& l_sprites{ p_sprites.m_sprites };

	if (l_sprites.empty()) {
		imgui_text("No sprites defined");
	}
	else {
		if (p_sel_sprite >= l_sprite_cnt)
			p_sel_sprite = l_sprite_cnt - 1;

		auto& l_sprite{ l_sprites[p_sel_sprite] };

		ui::imgui_slider_with_arrows("###spritesel",
			std::format("Selected sprite: #{}/{}", p_sel_sprite, l_sprite_cnt),
			p_sel_sprite, 0, l_sprite_cnt - 1, "", false, true);

		ImGui::SeparatorText(std::format("Sprite ID: {}", l_sprite.m_id).c_str());

		ui::imgui_slider_with_arrows("###spriteid",
			get_sprite_label(l_sprite.m_id),
			l_sprite.m_id, 0, m_cache.m_sprite_count - 1);

		ImGui::SeparatorText("Position");

		auto l_new_pos{ show_position_slider(l_sprite.m_x, l_sprite.m_y) };

		if (l_new_pos.has_value()) {
			l_sprite.m_x = l_new_pos.value().first;
			l_sprite.m_y = l_new_pos.value().second;
		}

		ImGui::SeparatorText("Script");

		if (!l_sprite.m_text_id.has_value()) {
			imgui_text("No script defined");

			if (ui::imgui_button("Add script", 2, "Define a script for the sprite"))
				l_sprite.m_text_id = 0;
		}
		else {
			ui::imgui_slider_with_arrows("###sprdiag",
				std::format("Script: {}", l_sprite.m_text_id.value()),
				l_sprite.m_text_id.value(), 0, m_cache.m_iscript_count - 1);

			if (ui::imgui_button("View script", 4)) {
				m_sel_iscript = l_sprite.m_text_id.value();
				m_iscript_window = true;
				m_iscript_win_set_focus = true;
			}
			ImGui::SameLine();
			if (ui::imgui_button("Remove script", 1))
				l_sprite.m_text_id.reset();
		}

		ImGui::Separator();
	}

	ImGui::SeparatorText("Add or remove sprites");

	if (ui::imgui_button("Add sprite", 2, "", l_sprites.size() >= 8)) {
		p_sprites.push_back(fe::Sprite(0x2a, 0, 0));
		p_sel_sprite = p_sprites.size() - 1;
	}

	if (!p_sprites.empty()) {
		ImGui::SameLine();

		if (ui::imgui_button("Remove sprite", 1))
			l_sprites.erase(begin(l_sprites) + p_sel_sprite--);
	}

	ImGui::SeparatorText("Event Handler");
	auto& l_cb{ p_sprites.m_command_byte };

	if (l_cb.has_value()) {
		ui::imgui_slider_with_arrows("###sscb",
			std::format("Value: {}", get_description(l_cb.value(), m_cache.m_labels_cmd_byte)),
			p_sprites.m_command_byte.value(), 0, m_cache.m_command_byte_count - 1, "Special events for the screen");
		if (ui::imgui_button("Delete event handler", 1))
			p_sprites.m_command_byte.reset();
	}
	else {
		if (ui::imgui_button("Add event handler", 2, ""))
			p_sprites.m_command_byte = 0x01;
	}
}

void fe::MainWindow::show_sprite_npc_bundle_screen(void) {
	auto l_bset{ m_game->m_npc_bundles };
	if (m_sel_npc_bundle >= l_bset.size())
		m_sel_npc_bundle = l_bset.size() - 1;

	ImGui::SeparatorText(std::format("Building Sprite Set: {}", m_sel_npc_bundle).c_str());

	ui::imgui_slider_with_arrows("###npcbsel", "", m_sel_npc_bundle,
		0, l_bset.size() - 1, "", false, true);

	ImGui::SeparatorText("Building Parameter Sprites");

	ImGui::PushID("###bldparam");

	show_sprite_screen(m_game->m_npc_bundles.at(m_sel_npc_bundle),
		m_sel_npc_bundle_sprite);

	auto sbp{ m_cache.m_labels_spec_sprite_sets.find(static_cast<byte>(m_sel_npc_bundle)) };

	if (sbp != end(m_cache.m_labels_spec_sprite_sets)) {
		ImGui::Separator();
		imgui_text(std::format("Special Significance: {}", sbp->second));
	}

	ImGui::PopID();

	ImGui::SeparatorText("Add or Remove Building Sprite Sets");

	if (ui::imgui_button("Add Sprite Set", 2, "", l_bset.size() == 0xff))
		m_game->m_npc_bundles.push_back(fe::Sprite_set());

	ImGui::SameLine();

	// don't delete below 70 - there are some hard coded references in the game code
	if (ui::imgui_button("Remove Sprite Set", 1, "", !ImGui::IsKeyDown(ImGuiMod_Shift)
		|| l_bset.size() <= 70 || m_sel_npc_bundle != m_game->m_npc_bundles.size() - 1)) {

		bool l_bset_used{ false };
		for (const auto& chunk : m_game->m_chunks)
			for (const auto& scr : chunk.m_screens)
				for (const auto& door : scr.m_doors)
					if (door.m_door_type == fe::DoorType::Building &&
						door.m_npc_bundle == m_sel_npc_bundle)
						l_bset_used = true;

		if (l_bset_used)
			add_message("Building Sprite Set has references", fe::MsgType::Error);
		else {
			m_game->m_npc_bundles.erase(begin(m_game->m_npc_bundles) + m_sel_npc_bundle);
			if (m_sel_npc_bundle >= m_game->m_npc_bundles.size())
				m_sel_npc_bundle = m_game->m_npc_bundles.size() - 1;
			if (m_sel_npc_bundle_sprite >= m_game->m_npc_bundles.at(m_sel_npc_bundle).size())
				m_sel_npc_bundle_sprite = m_game->m_npc_bundles.at(m_sel_npc_bundle).size() - 1;
		}
	}
}

std::string fe::MainWindow::get_editmode_as_string(void) const {
	if (m_emode == fe::EditMode::TilemapEditMode)
		return "Tilemap";
	else if (m_emode == fe::EditMode::Sprites)
		return "Sprites";
	else if (m_emode == fe::EditMode::Doors)
		return "Doors";
	else if (m_emode == fe::EditMode::Transitions)
		return "Transitions";
	else if (m_emode == fe::EditMode::Scrolling)
		return "Scrolling";
	else
		return "Other";
}

fe::Size4 fe::MainWindow::get_selection_dims(void) const {
	if (m_sel_tile_x2 == 16)
		return Size4(m_sel_tile_x, m_sel_tile_y, 1, 1);
	else
		return Size4(
			std::min(m_sel_tile_x, m_sel_tile_x2),
			std::min(m_sel_tile_y, m_sel_tile_y2),
			std::max(m_sel_tile_x, m_sel_tile_x2) - std::min(m_sel_tile_x, m_sel_tile_x2) + 1,
			std::max(m_sel_tile_y, m_sel_tile_y2) - std::min(m_sel_tile_y, m_sel_tile_y2) + 1
		);
}

void fe::MainWindow::clipboard_copy(void) {
	const auto l_rect{ get_selection_dims() };
	const auto& l_tm{ m_game->m_chunks.at(get_selected_world()).m_screens.at(get_selected_screen()).m_tilemap };

	std::vector<std::vector<byte>> l_clip;

	for (std::size_t j{ l_rect.y }; j < l_rect.y + l_rect.h; ++j) {
		std::vector<byte> l_tmp;

		for (std::size_t i{ l_rect.x }; i < l_rect.x + l_rect.w; ++i)
			l_tmp.push_back(l_tm.at(j).at(i));

		l_clip.push_back(l_tmp);
	}

	m_clip_manager.copy_tilemap(get_selected_world(), get_selected_screen(), l_clip);

	add_message(std::format("Copied {}x{} rectangle to clipboard",
		l_clip.at(0).size(), l_clip.size()), fe::MsgType::Info);
}

void fe::MainWindow::clipboard_paste(bool l_update_data) {
	const auto l_clip{ m_clip_manager.paste_tilemap() };

	if (l_clip.empty())
		add_message("Clipboard is empty", fe::MsgType::Error);
	else if (m_sel_tile_y + l_clip.size() > 13 ||
		m_sel_tile_x + l_clip[0].size() > 16)
		add_message("Clipboard data does not fit.", fe::MsgType::Error);
	// all good, paste or at least show selection rectangle
	else {
		if (l_update_data) {
			// validate the metatile indexes
			std::size_t max_index{ m_game->m_chunks.at(get_selected_world()).m_metatiles.size() - 1 };
			for (std::size_t j{ 0 }; j < l_clip.size(); ++j)
				for (std::size_t i{ 0 }; i < l_clip[j].size(); ++i) {
					if (l_clip[j][i] > max_index)
						throw std::runtime_error(
							std::format("Clipboard tilemap index {} at ({}, {}) exceeds max metatile-index {}",
								l_clip[j][i], i, j, max_index)
						);
				}

			m_undo->apply_tilemap_edit(get_selected_world(), get_selected_screen(),
				m_sel_tile_x, m_sel_tile_y, l_clip);
		}

		m_sel_tile_x2 = m_sel_tile_x + l_clip[0].size() - 1;
		m_sel_tile_y2 = m_sel_tile_y + l_clip.size() - 1;

		if (l_update_data)
			add_message("Clipboard data pasted", fe::MsgType::Info);
	}
}

// copy/paste for the Randumizer's internal format
void fe::MainWindow::clipboard_copy_randumizer(void) {
	const auto l_world{ get_selected_world() };
	const auto l_screen_no{ get_selected_screen() };
	const auto& l_screen{ m_game->m_chunks.at(l_world).m_screens.at(l_screen_no) };
	const auto& l_sprite_set{ l_screen.m_sprite_set };
	const bool l_building{ l_world == c::CHUNK_IDX_BUILDINGS };

	std::string l_suffix;

	if (!l_building) {
		for (const auto& sprite : l_sprite_set.m_sprites) {
			l_suffix += std::format("{:02X} {:02X} {:02X}", sprite.m_id, sprite.m_x, sprite.m_y);

			if (sprite.m_text_id)
				l_suffix += std::format(" {:02X}", *sprite.m_text_id);

			l_suffix += '\n';
		}

		if (l_sprite_set.m_command_byte)
			l_suffix += std::format("{:02X}\n", *l_sprite_set.m_command_byte);
	}

	m_clip_manager.copy_tilemap(l_world, l_screen_no, l_screen.m_tilemap, l_suffix);

	add_message("Randumizer screen representation copied", fe::MsgType::Info);
}

void fe::MainWindow::clipboard_paste_randumizer(void) {
	const auto l_clip{ m_clip_manager.paste_randumizer() };
	const auto l_world{ get_selected_world() };
	const auto l_screen_no{ get_selected_screen() };
	const bool l_building{ l_world == c::CHUNK_IDX_BUILDINGS };

	// validate metatile indexes before modifying anything
	const auto max_index{ m_game->m_chunks.at(l_world).m_metatiles.size() - 1 };
	for (std::size_t j{ 0 }; j < l_clip.m_tilemap.size(); ++j)
		for (std::size_t i{ 0 }; i < l_clip.m_tilemap[j].size(); ++i)
			if (l_clip.m_tilemap[j][i] > max_index)
				throw std::runtime_error(
					std::format("Clipboard tilemap index {} at ({}, {}) exceeds max metatile-index {}",
						l_clip.m_tilemap[j][i], i, j, max_index)
				);

	std::vector<fe::Sprite> l_sprites;
	if (!l_building) {
		// validate sprites
		if (l_clip.m_sprites.size() > 8)
			throw std::runtime_error("Clipboard contains more than 8 sprites");

		for (const auto& sprite : l_clip.m_sprites) {
			if (sprite.m_id >= m_cache.m_sprite_count)
				throw std::runtime_error(std::format("Invalid sprite ID {:02X}", sprite.m_id));

			if (sprite.m_x > 15 || sprite.m_y > 15)
				throw std::runtime_error(std::format("Invalid sprite coordinates ({:X}, {:X})",
					sprite.m_x, sprite.m_y));
		}

		// prepare sprites
		for (const auto& sprite : l_clip.m_sprites) {
			if (sprite.m_script_id)
				l_sprites.emplace_back(sprite.m_id, sprite.m_x, sprite.m_y, *sprite.m_script_id);
			else
				l_sprites.emplace_back(sprite.m_id, sprite.m_x, sprite.m_y);
		}
	}

	// apply tilemap and replace sprites
	m_undo->apply_tilemap_edit(l_world, l_screen_no, 0, 0, l_clip.m_tilemap);

	if (!l_building) {
		auto& l_screen{ m_game->m_chunks.at(l_world).m_screens.at(l_screen_no) };
		l_screen.m_sprite_set.m_sprites = std::move(l_sprites);
		l_screen.m_sprite_set.m_command_byte = l_clip.m_event_handler_id;
	}

	add_message("Randumizer screen representation pasted", fe::MsgType::Info);
}

// this function copies the selection on a format where it can be used in the
// [tilemap_changes] section in the script asm-file
void fe::MainWindow::clipboard_copy_tilemap_changes(bool p_incl_header) {
	const auto rect{ get_selection_dims() };
	const auto& tm{
		m_game->m_chunks.at(get_selected_world())
			.m_screens.at(get_selected_screen())
			.m_tilemap
	};

	std::string text;

	if (p_incl_header) {
		text += std::format("world {}\n", get_selected_world());
		text += std::format("screen {}\n", get_selected_screen());
		text += "flag ?    ; TODO: specify trigger flag\n\n";
	}

	for (std::size_t y = rect.y; y < rect.y + rect.h; ++y)
		for (std::size_t x = rect.x; x < rect.x + rect.w; ++x)
			text += std::format("{},{},{}\n", x, y, tm.at(y).at(x));

	SDL_SetClipboardText(text.c_str());

	add_message(
		std::format("Copied {}x{} tilemap {} to clipboard",
			rect.w, rect.h,
			p_incl_header ? "block" : "entries"),
		fe::MsgType::Info);
}

void fe::MainWindow::draw_exit_app_window(SDL_Renderer* p_rnd) {
	SDL_SetRenderDrawColor(p_rnd, 96, 96, 255, 0);
	SDL_RenderClear(p_rnd);

	ImGui_ImplSDLRenderer3_NewFrame();
	ImGui_ImplSDL3_NewFrame();
	ImGui::NewFrame();

	ui::imgui_screen("Close Application?", c::WIN_ROM_X, c::WIN_ROM_Y, c::WIN_ROM_W, c::WIN_ROM_H,
		4);

	if (ui::imgui_button("Return to editor", 2))
		m_exit_app_requested = false;

	ImGui::SameLine();

	if (ui::imgui_button("Exit", 1)) {
		try {
			xml::save_settings_xml(get_settings_xml_path(), m_settings);
		}
		catch (const std::exception&) {
			// ignore for now - no harm done
		}
		m_exit_app_granted = true;
	}

	ImGui::End();

	ImGui::Render();
	ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), p_rnd);
}

void fe::MainWindow::draw_filepicker_window(SDL_Renderer* p_rnd) {
	SDL_SetRenderDrawColor(p_rnd, 96, 96, 255, 0);
	SDL_RenderClear(p_rnd);

	ImGui_ImplSDLRenderer3_NewFrame();
	ImGui_ImplSDL3_NewFrame();
	ImGui::NewFrame();

	ui::imgui_screen("ROM select", c::WIN_CONTROLS_X, c::WIN_CONTROLS_Y, c::WIN_CONTROLS_W, c::WIN_CONTROLS_H,
		4);

	if (ui::imgui_button("Load nes ROM file", 4, "Load Faxanadu (U).nes")) {
		IGFD::FileDialogConfig config;
		config.path = ".";
		config.flags = ImGuiFileDialogFlags_HideColumnDate;

		ImGuiFileDialog::Instance()->SetFileStyle(
			IGFD_FileStyleByTypeDir, "", ImVec4(0.4f, 0.7f, 1.0f, 1.0f) // Light blue for folders
		);

		ImGuiFileDialog::Instance()->SetFileStyle(
			IGFD_FileStyleByTypeFile, ".nes", ImVec4(1.0f, 0.6f, 0.2f, 1.0f) // Orange for .nes files
		);

		ImGuiFileDialog::Instance()->OpenDialog(
			"ChooseROM",
			"Choose a .nes file",
			".nes", config
		);
	}

	ImGui::SetNextWindowPos(ImVec2(static_cast<float>(c::WIN_ROM_X), static_cast<float>(c::WIN_ROM_Y)), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSize(ImVec2(static_cast<float>(c::WIN_ROM_W), static_cast<float>(c::WIN_ROM_H)), ImGuiCond_FirstUseEver);

	if (ImGuiFileDialog::Instance()->Display("ChooseROM")) {
		if (ImGuiFileDialog::Instance()->IsOk()) {
			std::string filePath = ImGuiFileDialog::Instance()->GetFilePathName();

			load_rom(p_rnd, filePath);
		}
		ImGuiFileDialog::Instance()->Close();
	}

	show_output_messages();

	ImGui::End();

	ImGui::Render();
	ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), p_rnd);
}

void fe::MainWindow::load_rom(SDL_Renderer* p_rnd, const std::string& p_filepath,
	const std::string& p_region) {
	const auto config_files{ get_config_file_paths(p_filepath) };
	auto l_config_xml_path{ config_files.first };
	auto l_config_override_xml_path{ config_files.second };

	// Load file as bytes and create game
	try {
		auto loaded{ fe::game::load_rom(p_filepath, l_config_xml_path, l_config_override_xml_path, p_region, m_msg_callback) };

		// build anything that can throw before committing
		auto nes_palette{ fe::game::gfx::parse_nes_palette(loaded.config) };

		// everything succeeded - commit
		m_config = std::move(loaded.config);
		m_game = std::move(loaded.game);
		m_region_override = p_region;
		m_cache.m_nes_palette = std::move(nes_palette);

		cache_config_variables();
		m_cache.m_shared_palettes = m_game->get_shared_palettes(m_config);

		try {
			m_cache.iscript_opcode_info = fe::script::get_iscript_opcode_info(m_config);
		}
		catch (const std::exception& ex) {
			add_message(std::format("Error when reading iScript opcode definitions: {}", ex.what()), fe::MsgType::Error);
			add_message("Using original iScript opcode definitions", fe::MsgType::Info);
			m_cache.iscript_opcode_info = fi::load_vanilla_opcodes();
		}

		// the game object has world tilesets, let us make a cache of 256
		// tile big tilesets for the UI to send to the renderer
		generate_world_tilesets();
		initialize_hud_tilemap();

		std::filesystem::path romPath(p_filepath);

		m_path = romPath.parent_path();
		m_filename = romPath.stem().string();
		m_loaded_rom_path = p_filepath;

		// gen NES palette
		m_gfx.set_nes_palette(m_config.bmap_as_numeric_vec(c::ID_NES_PALETTE, 64));
		// gen door requirement gfx
		generate_door_req_gfx(p_rnd);
		generate_editor_sprite_gfx(p_rnd);

		refresh_rom_caches(m_game->m_rom_data);

		const auto hacks{ m_game->get_managed_hacks_description() };
		if (!hacks.empty())
			add_message(std::format("Managed Hacks: {}", hacks), MsgType::Info);

		init_world_navigation(true);

		select_default_tileset();

		m_undo.reset();
		m_undo.emplace(m_game.value());

		add_message("Loaded " + p_filepath, fe::MsgType::Success);
	}
	catch (const std::exception& ex) {
		add_message(ex.what(), fe::MsgType::Error);
	}
	catch (...) {
		add_message("Unknown error occurred", fe::MsgType::Error);
	}
}

std::pair<std::string, std::string> fe::MainWindow::get_config_file_paths(const std::string& p_rom_path) {
	std::filesystem::path l_config_dir;
	const char* basePath{ SDL_GetBasePath() };
	if (basePath)
		l_config_dir = basePath;
	else
		l_config_dir = std::filesystem::current_path();

	std::error_code ec;
	if (!std::filesystem::is_regular_file(l_config_dir / c::CONFIG_FILE_NAME, ec)) {
		// Native app bundles keep data files in Contents/Resources while
		// SDL_GetBasePath() points to Contents/MacOS.
		const auto l_bundle_resources{ l_config_dir.parent_path() / "Resources" };
		if (std::filesystem::is_regular_file(l_bundle_resources / c::CONFIG_FILE_NAME, ec))
			l_config_dir = l_bundle_resources;
	}

	auto l_override_path{ l_config_dir / c::CONFIG_OVERRIDE_FILE_NAME };

	const auto l_rom_dir{ std::filesystem::path{ p_rom_path }.parent_path() };
	const auto l_rom_override_path{ l_rom_dir / c::CONFIG_OVERRIDE_FILE_NAME };

	if (std::filesystem::is_regular_file(l_rom_override_path, ec))
		l_override_path = l_rom_override_path;

	if (std::filesystem::is_regular_file(l_override_path, ec))
		add_message(std::format("Using config override: {}", l_override_path.string()), MsgType::Info);

	return std::make_pair(
		(l_config_dir / c::CONFIG_FILE_NAME).string(),
		l_override_path.string());
}

int fe::MainWindow::load_external_rom_data(const std::vector<byte>& p_bytes) {
	int byte_diffs{ 0 };

	// check if there actually are any changes
	if (p_bytes.size() != m_game->m_rom_data.size())
		throw std::runtime_error("ROM file size mismatch - cannot partially reload");

	for (std::size_t i{ 0 }; i < p_bytes.size(); ++i)
		if (m_game->m_rom_data[i] != p_bytes[i])
			++byte_diffs;

	if (m_region_override.empty()) {
		const auto l_config_files{ get_config_file_paths(m_loaded_rom_path) };

		fe::Config tmp_config;
		tmp_config.load_definitions(l_config_files.first, l_config_files.second);
		tmp_config.determine_region(p_bytes);

		if (tmp_config.get_region() != m_config.get_region())
			throw std::runtime_error(std::format("Reloaded ROM's region {} does not match current region ({})",
				tmp_config.get_region(), m_config.get_region()));
	}

	// extract scripts, music count and screen event handler count
	refresh_rom_caches(p_bytes);

	m_game->m_rom_data = p_bytes;

	return byte_diffs;
}

// copy some config vars to the GUI so we don't need to look them up
// every draw frame
void fe::MainWindow::cache_config_variables(void) {
	// maps that can be sparse or even empty
	m_cache.m_labels_cmd_byte = m_config.bmap(c::ID_CMD_BYTE_LABELS);
	m_cache.m_labels_door_reqs = m_config.bmap(c::ID_DOOR_REQ_LABELS);
	m_cache.m_labels_block_props = m_config.bmap(c::ID_BLOCK_PROP_LABELS);
	m_cache.m_labels_palettes = m_config.bmap(c::ID_PALETTE_LABELS);
	m_cache.m_labels_spec_sprite_sets = m_config.bmap(c::ID_SPECIAL_SPRITE_SET_LABELS);
	m_cache.m_labels_music = m_config.bmap(c::ID_MUSIC_LABELS);
	m_cache.m_labels_buildings = m_config.bmap(c::ID_BUILDING_LABELS);
	m_cache.m_labels_tilesets = m_config.bmap(c::ID_TILESET_LABELS);
	m_cache.m_labels_sprite_types = m_config.bmap(c::ID_SPRITE_TYPE_LABELS);
	m_cache.m_labels_sprite_handlers = m_config.bmap(c::ID_SPRITE_HANDLER_LABELS);

	// constants
	m_cache.m_sprite_count = m_config.constant(c::ID_SPRITE_COUNT);

	// maps we convert to vectors
	m_cache.m_labels_worlds = m_config.bmap_as_vec(c::ID_WORLD_LABELS, 8);
	m_cache.m_labels_sprites = m_config.bmap_as_vec(c::ID_SPRITE_LABELS, m_cache.m_sprite_count);

	// bools
	m_cache.m_disable_pal2_mus = m_config.boolean_or(c::ID_DISABLE_PAL2MUS, false);
}

// reload config from disk into a temporary, assuming the region is the same as current
fe::Config fe::MainWindow::hot_reload_config(void) {
	const auto config_files{ get_config_file_paths(m_loaded_rom_path) };
	return fe::Config(config_files.first, config_files.second, m_game->m_rom_data, m_config.get_region());
}

std::string fe::MainWindow::get_ips_path(void) const {
	return get_filepath("ips", false);
}

std::string fe::MainWindow::get_xml_path(void) const {
	return get_filepath("xml", false);
}

std::string fe::MainWindow::get_nes_path(void) const {
	return get_filepath("nes", true);
}

std::string fe::MainWindow::get_filepath(const std::string& p_ext, bool p_add_out) const {
	std::string stemLower = m_filename;
	std::filesystem::path outputPath;

	if (!p_add_out) {
		outputPath = m_path / (m_filename + "." + p_ext);
	}
	else {
		outputPath = m_path / (m_filename + "-out" + "." + p_ext);
	}

	return outputPath.string();
}

std::string fe::MainWindow::get_settings_xml_path(void) const {
	const char* basePath = SDL_GetBasePath();
	std::string dir = basePath ? basePath : "./";
	return (std::filesystem::path(dir) / c::SETTINGS_FILE_NAME).string();
}

// screen element draw routines
void fe::MainWindow::draw_sprites(SDL_Renderer* p_rnd,
	const std::vector<fe::Sprite>& p_sprites,
	std::size_t p_sel_sprite_no) const {

	for (std::size_t i{ 0 }; i < p_sprites.size(); ++i) {
		std::size_t l_anim_frame{ m_settings.m_animate ?
			m_anim_frame % m_gfx.get_anim_frame_count(p_sprites[i].m_id) :
			m_gfx.get_anim_frame_count(p_sprites[i].m_id) - 1
		};
		std::size_t l_spriteid{ static_cast<std::size_t>(p_sprites[i].m_id) };

		const auto [vx, vy] { world_mt_to_view_mt(p_sprites[i].m_x,
			p_sprites[i].m_y)};

		m_gfx.draw_sprite_on_screen(p_rnd,
			l_spriteid,
			l_anim_frame,
			16 * vx +
			m_cache.m_sprite_dims[l_spriteid].offsets[l_anim_frame].first,
			16 * vy +
			m_cache.m_sprite_dims[l_spriteid].offsets[l_anim_frame].second
		);
	}

	// draw rectangle for selected sprite
	if (p_sel_sprite_no < p_sprites.size()) {
		const auto& l_sprite{ p_sprites[p_sel_sprite_no] };

		const auto [vx, vy] { world_mt_to_view_mt(l_sprite.m_x,
			l_sprite.m_y)};

		m_gfx.draw_pixel_rect_on_screen(p_rnd, m_pulse_color,
			16 * vx, 16 * vy,
			m_cache.m_sprite_dims[l_sprite.m_id].w,
			m_cache.m_sprite_dims[l_sprite.m_id].h
		);
	}
}

namespace {

	enum class ScreenDirection {
		Left, Right, Up, Down,
		UpLeft, UpRight, DownLeft, DownRight
	};

	struct AdjacentScreen {
		ScreenDirection direction;
		int src_x, src_y, src_w, src_h;
		int dst_x, dst_y;
	};

	constexpr AdjacentScreen ADJACENT_SCREENS[8]{
		{
			ScreenDirection::Left,
			fe::c::TILEMAP_SCREEN_MT_W - fe::c::TILEMAP_BORDER_MT_W,
			0,
			fe::c::TILEMAP_BORDER_MT_W,
			fe::c::TILEMAP_SCREEN_MT_H,
			-fe::c::TILEMAP_BORDER_MT_W,
			0
		},
		{
			ScreenDirection::Right,
			0,
			0,
			fe::c::TILEMAP_BORDER_MT_W,
			fe::c::TILEMAP_SCREEN_MT_H,
			fe::c::TILEMAP_SCREEN_MT_W,
			0
		},
		{
			ScreenDirection::Up,
			0,
			fe::c::TILEMAP_SCREEN_MT_H - fe::c::TILEMAP_BORDER_MT_H,
			fe::c::TILEMAP_SCREEN_MT_W,
			fe::c::TILEMAP_BORDER_MT_H,
			0,
			-fe::c::TILEMAP_BORDER_MT_H
		},
		{
			ScreenDirection::Down,
			0,
			0,
			fe::c::TILEMAP_SCREEN_MT_W,
			fe::c::TILEMAP_BORDER_MT_H,
			0,
			fe::c::TILEMAP_SCREEN_MT_H
		},
		{
			ScreenDirection::UpLeft,
			fe::c::TILEMAP_SCREEN_MT_W - fe::c::TILEMAP_BORDER_MT_W,
			fe::c::TILEMAP_SCREEN_MT_H - fe::c::TILEMAP_BORDER_MT_H,
			fe::c::TILEMAP_BORDER_MT_W,
			fe::c::TILEMAP_BORDER_MT_H,
			-fe::c::TILEMAP_BORDER_MT_W,
			-fe::c::TILEMAP_BORDER_MT_H
		},
		{
			ScreenDirection::UpRight,
			0,
			fe::c::TILEMAP_SCREEN_MT_H - fe::c::TILEMAP_BORDER_MT_H,
			fe::c::TILEMAP_BORDER_MT_W,
			fe::c::TILEMAP_BORDER_MT_H,
			fe::c::TILEMAP_SCREEN_MT_W,
			-fe::c::TILEMAP_BORDER_MT_H
		},
		{
			ScreenDirection::DownLeft,
			fe::c::TILEMAP_SCREEN_MT_W - fe::c::TILEMAP_BORDER_MT_W,
			0,
			fe::c::TILEMAP_BORDER_MT_W,
			fe::c::TILEMAP_BORDER_MT_H,
			-fe::c::TILEMAP_BORDER_MT_W,
			fe::c::TILEMAP_SCREEN_MT_H
		},
		{
			ScreenDirection::DownRight,
			0,
			0,
			fe::c::TILEMAP_BORDER_MT_W,
			fe::c::TILEMAP_BORDER_MT_H,
			fe::c::TILEMAP_SCREEN_MT_W,
			fe::c::TILEMAP_SCREEN_MT_H
		}
	};

	bool is_diagonal(ScreenDirection p_direction) {
		switch (p_direction) {
		case ScreenDirection::UpLeft:
		case ScreenDirection::UpRight:
		case ScreenDirection::DownLeft:
		case ScreenDirection::DownRight:
			return true;

		default:
			return false;
		}
	}

	std::optional<byte> get_cardinal_screen(const fe::Screen& p_screen,
		ScreenDirection p_direction) {
		switch (p_direction) {
		case ScreenDirection::Left:
			return p_screen.m_scroll_left;

		case ScreenDirection::Right:
			return p_screen.m_scroll_right;

		case ScreenDirection::Up:
			return p_screen.m_scroll_up;

		case ScreenDirection::Down:
			return p_screen.m_scroll_down;

		default:
			return std::nullopt;
		}
	}

	std::optional<byte> follow(const fe::Chunk& p_chunk,
		std::optional<byte> p_screen_id, ScreenDirection p_direction) {
		if (!p_screen_id || *p_screen_id >= p_chunk.m_screens.size())
			return std::nullopt;
		const auto& screen{ p_chunk.m_screens.at(*p_screen_id) };
		return get_cardinal_screen(screen, p_direction);
	}

	std::optional<byte> resolve_diagonal(std::optional<byte> p_path1,
		std::optional<byte> p_path2, bool p_allow_ambiguous) {
		if (!p_path1)
			return p_path2;
		else if (!p_path2)
			return p_path1;
		else if (*p_path1 == *p_path2)
			return p_path1;
		else if (p_allow_ambiguous)
			return p_path1;
		else return std::nullopt;
	}

	std::optional<byte> get_diagonal_screen(const fe::Chunk& p_chunk,
		const fe::Screen& p_screen, ScreenDirection first,
		ScreenDirection second, bool p_allow_ambiguous) {
		auto path1{ follow(p_chunk, get_cardinal_screen(p_screen, first),
			second) };
		auto path2{ follow(p_chunk, get_cardinal_screen(p_screen, second),
			first) };

		return resolve_diagonal(path1, path2, p_allow_ambiguous);
	}

	std::optional<byte> get_adjacent_screen(const fe::Chunk& p_chunk,
		const fe::Screen& p_screen,
		ScreenDirection p_direction, bool p_allow_ambiguous) {
		switch (p_direction) {
		case ScreenDirection::Left:
		case ScreenDirection::Right:
		case ScreenDirection::Up:
		case ScreenDirection::Down:
			return get_cardinal_screen(p_screen, p_direction);

		case ScreenDirection::UpLeft:
			return get_diagonal_screen(p_chunk, p_screen,
				ScreenDirection::Left, ScreenDirection::Up,
				p_allow_ambiguous);

		case ScreenDirection::UpRight:
			return get_diagonal_screen(p_chunk, p_screen,
				ScreenDirection::Right, ScreenDirection::Up,
				p_allow_ambiguous);

		case ScreenDirection::DownLeft:
			return get_diagonal_screen(p_chunk, p_screen,
				ScreenDirection::Left, ScreenDirection::Down,
				p_allow_ambiguous);

		case ScreenDirection::DownRight:
			return get_diagonal_screen(p_chunk, p_screen,
				ScreenDirection::Right, ScreenDirection::Down,
				p_allow_ambiguous);

		}
		return std::nullopt;
	}

}

// screen rendering helpers
void fe::MainWindow::render_screen_texture(SDL_Renderer* p_rnd) {
	SDL_SetRenderTarget(p_rnd, m_gfx.get_screen_texture());

	m_gfx.clear_screen_texture(p_rnd);

	const auto& l_chunk{ m_game->m_chunks.at(get_selected_world()) };
	const auto& l_screen{ m_game->m_chunks.at(get_selected_world()).m_screens.at(get_selected_screen()) };

	blit_screen_tilemap(p_rnd, l_chunk, l_screen, 0, 0, 16, 13, 0, 0, true);

	if (m_settings.m_show_adjacent_screens) {
		constexpr bool OVERLAYS_ON_ADJACENT_SCREENS{ true };

		for (const auto& adj : ADJACENT_SCREENS) {

			if (is_diagonal(adj.direction) &&
				!m_settings.m_show_diagonal_adjacent)
				continue;

			const auto neighbor{ get_adjacent_screen(l_chunk, l_screen,
				adj.direction, m_settings.m_show_ambiguous_diagonals) };

			if (!neighbor)
				continue;

			blit_screen_tilemap(p_rnd,
				l_chunk, l_chunk.m_screens.at(*neighbor),
				adj.src_x, adj.src_y, adj.src_w, adj.src_h,
				adj.dst_x, adj.dst_y, OVERLAYS_ON_ADJACENT_SCREENS);
		}

		m_gfx.draw_screen_border_overlay(p_rnd,
			c::TILEMAP_VIEW_PX_W, c::TILEMAP_VIEW_PX_H,
			c::TILEMAP_BORDER_MT_W * 16, c::TILEMAP_BORDER_MT_W * 16,
			c::TILEMAP_BORDER_MT_H * 16, c::TILEMAP_BORDER_MT_H * 16,
			m_settings.m_border_alpha);
	}

	// draw grid if enabled
	if (m_settings.m_show_grid)
		m_gfx.draw_gridlines_on_screen(
			p_rnd,
			c::TILEMAP_BORDER_MT_W,
			c::TILEMAP_BORDER_MT_H,
			c::TILEMAP_SCREEN_MT_W,
			c::TILEMAP_SCREEN_MT_H,
			128);

	// draw selected rectangle
	if (m_emode == fe::EditMode::TilemapEditMode) {
		if (m_sel_tile_x2 < 16) {
			const auto l_rect{ get_selection_dims() };
			const auto [vx, vy] { world_mt_to_view_mt(static_cast<int>(l_rect.x),
				static_cast<int>(l_rect.y))};

			m_gfx.draw_rect_on_screen(p_rnd, SDL_Color(255, 120, 0, 255),
				vx, vy,
				static_cast<int>(l_rect.w), static_cast<int>(l_rect.h));
		}
		else {
			const auto [vx, vy] { world_mt_to_view_mt(static_cast<int>(m_sel_tile_x),
				static_cast<int>(m_sel_tile_y))};

			m_gfx.draw_rect_on_screen(p_rnd, SDL_Color(255, 255, 0, 255),
				vx, vy, 1, 1);
		}
	}
	else if (m_emode == fe::EditMode::Sprites) {
		bool l_building{ get_selected_world() == c::CHUNK_IDX_BUILDINGS };
		bool l_showsprites{ !l_building || m_settings.m_show_sprite_sets_in_buildings };

		if (l_showsprites)
			draw_sprites(p_rnd,
				l_building ? m_game->m_npc_bundles.at(m_sel_npc_bundle).m_sprites : l_screen.m_sprite_set.m_sprites,
				l_building ? m_sel_npc_bundle_sprite : m_sel_sprite);
	}
	else if (m_emode == fe::EditMode::Doors) {
		// draw placeholder rectangles for doors
		for (std::size_t d{ 0 }; d < l_screen.m_doors.size(); ++d) {
			const auto& l_door{ l_screen.m_doors[d] };

			const auto [vx, vy] { world_mt_to_view_mt(
				static_cast<int>(l_door.m_coords.first),
				static_cast<int>(l_door.m_coords.second))};

			m_gfx.draw_rect_on_screen(p_rnd,
				d == m_sel_door ? m_pulse_color : SDL_Color(70, 100, 160, 255),
				vx, vy, 1, 1);

			// draw requirement
			if (m_settings.m_door_req_overlay) {
				byte l_dreq{ 0 };
				if (l_door.m_door_type == fe::DoorType::Building ||
					l_door.m_door_type == fe::DoorType::SameWorld) {
					l_dreq = l_door.m_requirement;
					if (m_game->m_sw_door_type == fe::SameWorldDoorType::Randumizer_0_30 &&
						l_door.m_door_type == fe::DoorType::SameWorld)
						l_dreq %= 16;
				}
				else {
					auto l_stage{ m_game->m_stages.get_stage_from_world(get_selected_world()) };
					if (l_stage.has_value()) {
						if (l_door.m_door_type == fe::DoorType::NextWorld)
							l_dreq = l_stage.value()->m_next_requirement;
						else
							l_dreq = l_stage.value()->m_prev_requirement;
					}
				}

				const auto [dvx, dvy] {
					world_mt_to_view_mt(l_door.m_coords.first,
						l_door.m_coords.second)};

				m_gfx.draw_door_req(p_rnd, dvx, dvy, l_dreq);
			}

		}
	}

	SDL_SetRenderTarget(p_rnd, nullptr);
}

void fe::MainWindow::blit_screen_tilemap(SDL_Renderer* p_rnd, const fe::Chunk& p_chunk,
	const fe::Screen& p_screen, int src_x, int src_y, int src_w, int src_h,
	int world_x, int world_y, bool p_overlay) {

	const auto& l_tilemap{ p_screen.m_tilemap };
	byte mattock_mt_id{ p_chunk.m_mattock_animation.at(0) };

	for (int y{ src_y }; y < src_y + src_h; ++y)
		for (int x{ src_x }; x < src_x + src_w; ++x) {
			const int wx = world_x + (x - src_x);
			const int wy = world_y + (y - src_y);

			const auto [vx, vy] { world_mt_to_view_mt(wx, wy)};

			byte mt_no = l_tilemap.at(y).at(x);
			byte blockprop{ p_chunk.m_metatiles[mt_no].m_block_property };

			const auto& l_metatile{ p_chunk.m_metatiles.at(mt_no) };
			const auto& l_mt_tilemap{ l_metatile.m_tilemap };
			byte l_pal_no{ l_metatile.get_palette_attribute(x, y) };

			m_gfx.blit_to_screen(p_rnd, l_mt_tilemap.at(0).at(0), l_pal_no, 2 * vx, 2 * vy);
			m_gfx.blit_to_screen(p_rnd, l_mt_tilemap.at(0).at(1), l_pal_no, 2 * vx + 1, 2 * vy);
			m_gfx.blit_to_screen(p_rnd, l_mt_tilemap.at(1).at(0), l_pal_no, 2 * vx, 2 * vy + 1);
			m_gfx.blit_to_screen(p_rnd, l_mt_tilemap.at(1).at(1), l_pal_no, 2 * vx + 1, 2 * vy + 1);

			// draw overlay
			if (p_overlay) {
				if (blockprop < m_settings.m_overlays.size() && m_settings.m_overlays[blockprop])
					m_gfx.draw_icon_overlay(p_rnd, vx, vy, blockprop);
				if (mt_no == mattock_mt_id && m_settings.m_mattock_overlay)
					m_gfx.draw_icon_overlay(p_rnd, vx, vy, 16);
			}
		}
}

fe::Viewport fe::MainWindow::get_viewport(void) const {

	Viewport vp{};

	const float zoom{ std::max(camera.zoom, 1.0f) };

	if (m_settings.m_show_adjacent_screens) {
		vp.cam_x0 = 0.0f;
		vp.cam_y0 = 0.0f;
		vp.cam_w = static_cast<float>(c::TILEMAP_VIEW_PX_W);
		vp.cam_h = static_cast<float>(c::TILEMAP_VIEW_PX_H);
	}
	else {
		vp.cam_x0 = c::TILEMAP_BORDER_MT_W * 16.0f;
		vp.cam_y0 = c::TILEMAP_BORDER_MT_H * 16.0f;
		vp.cam_w = c::TILEMAP_SCREEN_MT_W * 16.0f;
		vp.cam_h = c::TILEMAP_SCREEN_MT_H * 16.0f;
	}

	vp.visible_w_px = vp.cam_w / zoom;
	vp.visible_h_px = vp.cam_h / zoom;

	const float half_w{ vp.visible_w_px * 0.5f };
	const float half_h{ vp.visible_h_px * 0.5f };

	const float cx{
		std::clamp(
			camera.center_x_px,
			vp.cam_x0 + half_w,
			vp.cam_x0 + vp.cam_w - half_w)
	};

	const float cy{
		std::clamp(
			camera.center_y_px,
			vp.cam_y0 + half_h,
			vp.cam_y0 + vp.cam_h - half_h)
	};

	vp.src_x0_px = cx - half_w;
	vp.src_y0_px = cy - half_h;

	vp.src_x1_px = cx + half_w;
	vp.src_y1_px = cy + half_h;

	return vp;
}

fe::Camera::Camera(void) {
	set_zoom_factor(1.2f);
	reset();
}

void fe::Camera::set_zoom_factor(float p_factor) {
	if (!std::isfinite(p_factor))
		p_factor = 1.2f;

	m_zoom_factor = std::clamp(p_factor, 1.1f, 4.0f);
}

void fe::Camera::reset(void) {
	center_x_px = c::TILEMAP_VIEW_PX_W / 2.0f;
	center_y_px = c::TILEMAP_VIEW_PX_H / 2.0f;
	zoom = 1.0f;
}

void fe::Camera::clamp_to(const fe::Viewport& p_vp) {
	const float half_w{ p_vp.visible_w_px * 0.5f };
	const float half_h{ p_vp.visible_h_px * 0.5f };

	center_x_px = std::clamp(
		center_x_px,
		p_vp.cam_x0 + half_w,
		p_vp.cam_x0 + p_vp.cam_w - half_w);

	center_y_px = std::clamp(
		center_y_px,
		p_vp.cam_y0 + half_h,
		p_vp.cam_y0 + p_vp.cam_h - half_h);
}

std::pair<int, int> fe::MainWindow::world_mt_to_view_mt(int x, int y) const {
	return {
		x + c::TILEMAP_BORDER_MT_W,
		y + c::TILEMAP_BORDER_MT_H
	};
}

void fe::Camera::pan(float p_dx_px, float p_dy_px, const fe::Viewport& p_vp) {
	center_x_px += p_dx_px;
	center_y_px += p_dy_px;

	clamp_to(p_vp);
}

void fe::Camera::zoom_at(float p_wheel_delta, float p_anchor_x, float p_anchor_y,
	float p_u, float p_v, const fe::Viewport& p_vp) {
	zoom *= std::pow(m_zoom_factor, p_wheel_delta);
	zoom = std::clamp(zoom, 1.0f, 16.0f);

	const float new_visible_w{ p_vp.cam_w / zoom };
	const float new_visible_h{ p_vp.cam_h / zoom };

	center_x_px = p_anchor_x - (p_u - 0.5f) * new_visible_w;
	center_y_px = p_anchor_y - (p_v - 0.5f) * new_visible_h;

	Viewport zoomed_vp{ p_vp };
	zoomed_vp.visible_w_px = new_visible_w;
	zoomed_vp.visible_h_px = new_visible_h;

	clamp_to(zoomed_vp);
}

void fe::Camera::zoom_about_center(float p_delta, const fe::Viewport& p_vp) {
	zoom_at(
		p_delta,
		center_x_px,
		center_y_px,
		0.5f,
		0.5f,
		p_vp);
}

void fe::Camera::zoom_in(const Viewport& p_vp) {
	zoom_about_center(1.0f, p_vp);
}

void fe::Camera::zoom_out(const Viewport& p_vp) {
	zoom_about_center(-1.0f, p_vp);
}

std::pair<float, float> fe::MainWindow::view_px_to_world_px(float view_x_px,
	float view_y_px) const {
	return {
		view_x_px - c::TILEMAP_BORDER_MT_W * 16.0f,
		view_y_px - c::TILEMAP_BORDER_MT_H * 16.0f
	};
}

std::pair<float, float> fe::MainWindow::world_px_to_view_px(float world_x_px,
	float world_y_px) const {
	return {
		world_x_px + c::TILEMAP_BORDER_MT_W * 16.0f,
		world_y_px + c::TILEMAP_BORDER_MT_H * 16.0f
	};
}

void fe::MainWindow::refresh_rom_caches(const std::vector<byte>& p_rom, bool p_report) {
	refresh_iscript_cache(p_rom, p_report);
	refresh_mscript_cache(p_rom, p_report);
	refresh_screen_event_handler_cache(p_rom, p_report);
}

bool fe::MainWindow::refresh_iscript_cache(const std::vector<byte>& p_bytes, bool p_report_count) {
	m_cache.m_iscripts.clear();
	bool result{ true };

	try {
		fi::IScriptLoader loader(m_config, p_bytes, m_cache.iscript_opcode_info.opcodes);
		m_cache.m_iscript_count = loader.get_script_count();

		if (p_report_count)
			add_message(std::format("Detected {} iScripts", m_cache.m_iscript_count), fe::MsgType::Info);

		for (std::size_t i{ 0 }; i < m_cache.m_iscript_count; ++i) {
			try {
				m_cache.m_iscripts[i] = loader.parse_script(p_bytes, i);
			}
			catch (const std::exception& ex) {
				add_message(
					std::format("Unable to parse iScript #{}: {}", i, ex.what()), fe::MsgType::Error);
				result = false;
			}
		}
	}
	catch (...) {
		add_message("Malformed script section - script count could not be deduced - using default (152)", fe::MsgType::Error);
		m_cache.m_iscript_count = 152;
		return false;
	}

	return result;
}

bool fe::MainWindow::refresh_mscript_cache(const std::vector<byte>& p_bytes, bool p_report) {
	try {
		m_cache.m_music_count = m_rom_manager.get_music_count(m_config, p_bytes);
		if (p_report)
			add_message(std::format("Detected {} music tracks", m_cache.m_music_count), fe::MsgType::Info);
		return true;
	}
	catch (...) {
		add_message("Music count could not be deduced - using default (16)", fe::MsgType::Error);
		m_cache.m_music_count = 16;
		return false;
	}
}

void fe::MainWindow::refresh_screen_event_handler_cache(const std::vector<byte>& p_bytes, bool p_report) {
	// extract screen handler event count
	if (m_config.has_constant(c::ID_COMMAND_BYTE_COUNT_OFFSET)) {
		m_cache.m_command_byte_count = p_bytes.at(m_config.constant(c::ID_COMMAND_BYTE_COUNT_OFFSET)) / 2;

		if (p_report)
			add_message(std::format("Detected {} screen event handlers", m_cache.m_command_byte_count), fe::MsgType::Info);
	}
	else if (p_report)
		add_message("Screen event handler count could not be deduced - using default (3)", fe::MsgType::Info);
}

// selection helpers
std::size_t fe::MainWindow::get_selected_world() const {
	return m_sel_chunk;
}

std::size_t fe::MainWindow::get_selected_screen() const {
	return m_world_navigation_states.at(get_selected_world()).screen;
}

std::size_t fe::MainWindow::get_selected_palette(void) const {
	return m_world_navigation_states.at(get_selected_world()).palette;
}

bool fe::MainWindow::select_world(std::size_t p_world) {
	if (p_world >= m_world_navigation_states.size())
		return false;

	return navigate_to(p_world, m_world_navigation_states[p_world].screen);
}

bool fe::MainWindow::select_screen(std::size_t p_screen) {
	return navigate_to(get_selected_world(), p_screen);
}

void fe::MainWindow::select_palette(std::size_t p_palette) {
	m_world_navigation_states.at(get_selected_world()).palette = p_palette;
}

void fe::MainWindow::select_default_palette(void) {
	select_palette(m_game->get_default_palette_no(get_selected_world(), get_selected_screen()));
}

bool fe::MainWindow::navigate_to(std::size_t p_world, std::size_t p_screen) {
	if (!is_valid_selection(p_world, p_screen))
		return false;

	m_sel_chunk = p_world;
	m_world_navigation_states.at(p_world).screen = p_screen;

	return true;
}

bool fe::MainWindow::is_valid_selection(std::size_t p_world,
	std::size_t p_screen) const {
	return p_world < m_game->m_chunks.size() &&
		p_screen < m_game->m_chunks[p_world].m_screens.size();
}

bool fe::MainWindow::validate_selection(bool p_clamp_screen) {
	auto l_world{ get_selected_world() };
	auto l_screen{ get_selected_screen() };

	if (is_valid_selection(l_world, l_screen))
		return true;

	if (l_world >= m_game->m_chunks.size())
		l_world = 0;

	const auto l_screen_count{ m_game->m_chunks.at(l_world).m_screens.size() };

	if (l_screen >= l_screen_count)
		l_screen = p_clamp_screen ? l_screen_count - 1 : 0;

	navigate_to(l_world, l_screen);

	return false;
}

void fe::MainWindow::init_world_navigation(bool p_reset) {
	if (p_reset)
		m_world_navigation_states.clear();

	m_world_navigation_states.resize(m_game->m_chunks.size());

	for (std::size_t i{ 0 }; i < m_world_navigation_states.size(); ++i) {
		auto& l_state{ m_world_navigation_states[i] };

		if (l_state.screen >= m_game->m_chunks[i].m_screens.size())
			l_state.screen = 0;

		l_state.palette = m_game->get_default_palette_no(i, l_state.screen);
	}
}

void fe::MainWindow::select_default_tileset(void) {
	m_atlas_new_tileset_no = m_game->get_default_tileset_no(get_selected_world(), get_selected_screen());
}

void fe::MainWindow::select_default_palette_and_tileset(void) {
	select_default_palette();
	select_default_tileset();
}
