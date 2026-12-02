#pragma once

#include <godot_cpp/templates/local_vector.hpp>
#include <godot_cpp/classes/button.hpp>

#include <godot_cpp/classes/file_dialog.hpp>
#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/canvas_layer.hpp>
#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/v_box_container.hpp>
#include <godot_cpp/templates/hash_map.hpp>

#include "camera/fpv_camera.h"
#include "core/node_ref.h"
#include "ui/speedometer.h"
#include "ui/virtual_mirror.h"
#include "vehicle/car_controller.h"
#include "world/garage.h"
#include "world/time_of_day.h"

// Pause menu with the driving options (pause_menu action: Esc, gamepad Start). Pauses the game
// while open and works with mouse, keyboard and gamepad. Every change is applied at once and
// saved to user://settings.cfg:
//   Map: which scene to drive in (`maps` / `map_names`)
//   Car: which car to drive (from the Garage)
//   Driving: drive mode, ABS / traction control / stability control, gearbox, auto-clutch
//   Controls: controller type, wheel pedal direction
//   Camera: field of view, head movement, camera shake, look into corners
//   Audio: master, engine, effects and music volume
//   Radio: on/off, volume, the player's songs (added from their computer, copied in)
//   Display: speedometer style and unit, time of day, mirror quality, on-screen mirror,
//            driving info panel, 3D gizmos
class GameMenu : public godot::CanvasLayer {
	GDCLASS(GameMenu, godot::CanvasLayer)

public:
	void _ready() override;
	void _unhandled_input(const godot::Ref<godot::InputEvent> &p_event) override;

	void open();
	void close();
	bool is_open() const;

	void set_car(CarController *p_car) { car_ref.set(p_car); }
	CarController *get_car() const { return car_ref.get(); }
	void set_fpv_camera(FPVCamera *p_camera) { fpv_camera_ref.set(p_camera); }
	FPVCamera *get_fpv_camera() const { return fpv_camera_ref.get(); }
	void set_info_panel(godot::Control *p_panel) { info_panel_ref.set(p_panel); }
	godot::Control *get_info_panel() const { return info_panel_ref.get(); }
	void set_gizmos(godot::Node3D *p_gizmos) { gizmos_ref.set(p_gizmos); }
	godot::Node3D *get_gizmos() const { return gizmos_ref.get(); }
	void set_virtual_mirror(VirtualMirror *p_mirror) { virtual_mirror_ref.set(p_mirror); }
	VirtualMirror *get_virtual_mirror() const { return virtual_mirror_ref.get(); }
	void set_speedometer(Speedometer *p_value) { speedometer_ref.set(p_value); }
	Speedometer *get_speedometer() const { return speedometer_ref.get(); }
	void set_time_of_day(TimeOfDay *p_value) { time_of_day_ref.set(p_value); }
	TimeOfDay *get_time_of_day() const { return time_of_day_ref.get(); }
	void set_maps(const godot::PackedStringArray &p_value) { maps = p_value; }
	godot::PackedStringArray get_maps() const { return maps; }
	void set_map_names(const godot::PackedStringArray &p_value) { map_names = p_value; }
	godot::PackedStringArray get_map_names() const { return map_names; }
	void set_garage(Garage *p_value) { garage_ref.set(p_value); }
	Garage *get_garage() const { return garage_ref.get(); }

protected:
	static void _bind_methods();

private:
	void _build();
	void _fit_panel();
	void _refresh();
	void _heading(godot::VBoxContainer *p_list, const godot::String &p_text);
	void _note(godot::VBoxContainer *p_list, const godot::String &p_text);
	void _show_page(int p_index);
	void _on_details();
	void _on_recover();
	void _option(godot::VBoxContainer *p_list, const godot::String &p_label, const godot::PackedStringArray &p_items, const godot::String &p_key);
	void _toggle(godot::VBoxContainer *p_list, const godot::String &p_label, const godot::String &p_key);
	void _slider(godot::VBoxContainer *p_list, const godot::String &p_label, double p_min, double p_max, double p_step, const godot::String &p_key);
	void _on_option(int p_index, const godot::String &p_key);
	void _on_toggle(bool p_on, const godot::String &p_key);
	void _on_slider(double p_value, const godot::String &p_key);
	void _on_resume();
	void _on_scenario(int p_index);
	void _on_parking_level(int p_index);
	void _on_reset();
	void _on_quit();
	void _on_main_menu();
	class CarRadio *_radio() const;
	void _refresh_songs();
	void _on_add_music();
	void _on_music_chosen(const godot::PackedStringArray &p_paths);
	void _on_open_music_folder();
	void _on_play_song(const godot::String &p_name);
	void _on_remove_song(const godot::String &p_name);
	void set_toggle_radio_on();
	void show_page_named(const godot::String &p_name);

	NodeRef<CarController> car_ref;
	NodeRef<FPVCamera> fpv_camera_ref;
	NodeRef<godot::Control> info_panel_ref;
	NodeRef<godot::Node3D> gizmos_ref;
	NodeRef<VirtualMirror> virtual_mirror_ref;
	NodeRef<Speedometer> speedometer_ref;
	NodeRef<TimeOfDay> time_of_day_ref;
	NodeRef<Garage> garage_ref;
	godot::PackedStringArray maps; // scene paths
	godot::PackedStringArray map_names;

	godot::Control *root = nullptr;
	godot::Control *panel = nullptr;
	bool hud_was_visible = true;
	godot::Control *first_focus = nullptr;
	godot::Label *page_title = nullptr;
	godot::LocalVector<godot::Control *> pages;
	godot::LocalVector<godot::Button *> tabs;
	godot::PackedStringArray page_names;
	godot::HashMap<godot::String, godot::Control *> controls;
	godot::HashMap<godot::String, godot::Label *> value_labels;
	godot::VBoxContainer *song_list = nullptr;
	godot::Label *scenario_status = nullptr;
	class GraphicsPage *graphics_page = nullptr;
	godot::LocalVector<godot::Label *> parking_stars;
	godot::Label *music_status = nullptr;
	godot::FileDialog *music_dialog = nullptr;
	bool refreshing = false; // ignore change signals while syncing the controls
};
