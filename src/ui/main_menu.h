#pragma once

#include <godot_cpp/classes/audio_stream_player.hpp>
#include <godot_cpp/classes/button.hpp>
#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/canvas_layer.hpp>
#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/http_request.hpp>
#include <godot_cpp/classes/environment.hpp>
#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/packed_scene.hpp>
#include <godot_cpp/classes/progress_bar.hpp>
#include <godot_cpp/classes/font.hpp>
#include <godot_cpp/classes/v_box_container.hpp>
#include <godot_cpp/templates/local_vector.hpp>

class CarController;
class GraphicsPage;

// The start menu: a showroom at golden hour (a wet plaza, street lamps, hills in the haze) with
// the chosen car on a glowing platform, the camera circling it. Drive (the chosen map with the
// chosen car), Map (every map, with what's in it), Settings (graphics and sound), Controls and
// Quit; the car is picked in the carousel at the bottom (< >, or the arrow keys) with its
// figures as bars and its features as chips. Choices are
// saved (the Garage spawns the saved car). Maps and cars load in the background with a
// progress bar.
class MainMenu : public godot::Node3D {
	GDCLASS(MainMenu, godot::Node3D)

public:
	void _ready() override;
	void _process(double p_delta) override;
	void _unhandled_input(const godot::Ref<godot::InputEvent> &p_event) override;

	void set_car_scenes(const godot::PackedStringArray &p_value) { car_scenes = p_value; }
	godot::PackedStringArray get_car_scenes() const { return car_scenes; }
	void set_car_names(const godot::PackedStringArray &p_value) { car_names = p_value; }
	godot::PackedStringArray get_car_names() const { return car_names; }
	void set_maps(const godot::PackedStringArray &p_value) { maps = p_value; }
	godot::PackedStringArray get_maps() const { return maps; }
	void set_map_names(const godot::PackedStringArray &p_value) { map_names = p_value; }
	godot::PackedStringArray get_map_names() const { return map_names; }
	void set_map_descriptions(const godot::PackedStringArray &p_value) { map_descriptions = p_value; }
	godot::PackedStringArray get_map_descriptions() const { return map_descriptions; }
	void set_music(const godot::String &p_value) { music = p_value; }
	godot::String get_music() const { return music; }

	void drive(); // load the chosen map
	void tutorial(); // ask automatic or manual, then load the tutorial
	void start_tutorial(bool p_manual);
	void select_car(int p_index);
	void select_map(int p_index);

protected:
	static void _bind_methods();

private:
	enum Page {
		PAGE_HOME,
		PAGE_MAP,
		PAGE_SETTINGS,
		PAGE_HELP,
		PAGE_CREDITS,
	};

	void _build_showroom();
	void _build_ui();
	void _show(int p_page);
	void _show_car(godot::Node *p_scene_root);
	void _update_summary();
	void _update_specs();
	void _on_volume(double p_value, const godot::String &p_bus);
	void _on_quit();
	// Is there a newer release on GitHub? Asked once at start; a banner offers the download.
	void _check_for_update();
	void _on_release_checked(int p_result, int p_code, const godot::PackedStringArray &p_headers, const godot::PackedByteArray &p_body);
	void _open_release();
	// Windows: the new version's installer, downloaded in the game, then run silently over the
	// old one (it restarts the game); the leftover installer is cleared on the next start.
	void _on_installer_downloaded(int p_result, int p_code, const godot::PackedStringArray &p_headers, const godot::PackedByteArray &p_body);
	void _clear_old_update();
	godot::Control *update_banner = nullptr;
	godot::Label *update_label = nullptr;
	godot::Button *update_button = nullptr;
	godot::String release_url;
	godot::String installer_url;
	godot::String latest_version;
	godot::HTTPRequest *installer_download = nullptr;
	void _load(const godot::String &p_scene, const godot::String &p_title);
	godot::Button *_menu_button(godot::VBoxContainer *p_parent, const godot::String &p_text, bool p_main = false);
	void _step_car(int p_step) { select_car((car + p_step + int(car_scenes.size())) % godot::Math::max(1, int(car_scenes.size()))); }
	godot::Ref<godot::Font> title_font, menu_font;
	godot::Ref<godot::Environment> mirror_environment; // the showroom without SSR, for the car's mirrors

	godot::PackedStringArray car_scenes; // paths, loaded one at a time in the background
	godot::PackedStringArray car_names;
	godot::PackedStringArray maps;
	godot::PackedStringArray map_names;
	godot::PackedStringArray map_descriptions;
	godot::String music; // looping background music
	godot::AudioStreamPlayer *music_player = nullptr;
	double music_fade = 0.0; // 0..1

	int car = 0;
	int map = 0;
	int page = PAGE_HOME;
	godot::String loading_car; // path being loaded for the showroom
	godot::String loading_map;
	CarController *shown = nullptr;
	double orbit = 0.6;
	double car_length = 4.6;

	godot::Node3D *stage = nullptr;
	godot::Camera3D *camera = nullptr;
	godot::CanvasLayer *ui = nullptr;
	godot::Button *drive_button = nullptr;
	godot::Label *summary = nullptr;
	godot::Control *map_page = nullptr;
	godot::Control *settings_page = nullptr;
	godot::Control *help_page = nullptr;
	godot::Control *credits_page = nullptr;
	godot::Control *spec_card = nullptr;
	godot::Label *spec_title = nullptr;
	godot::Label *spec_subtitle = nullptr;
	godot::Label *spec_counter = nullptr;
	godot::ProgressBar *stat_bars[3] = {};
	godot::Label *stat_values[3] = {};
	godot::Control *chips = nullptr;
	godot::Label *car_loading = nullptr;
	godot::LocalVector<godot::Button *> map_buttons;
	godot::Control *loading = nullptr;
	godot::Label *loading_label = nullptr;
	godot::Label *loading_hint = nullptr;
	double hint_time = 0.0;
	int hint_index = 0;
	void _next_hint();
	godot::ProgressBar *loading_bar = nullptr;
	GraphicsPage *graphics_page = nullptr;
	godot::Control *welcome = nullptr; // first launch: the tutorial before anything
	godot::Button *welcome_button = nullptr;
	godot::Control *about = nullptr; // first launch: what the game is and who made it
	godot::Button *about_button = nullptr;
	void _close_about();
	godot::Control *course_choice = nullptr; // the tutorial: automatic (Land Cruiser) or manual (Saveiro)
	godot::Button *course_button = nullptr;
};
