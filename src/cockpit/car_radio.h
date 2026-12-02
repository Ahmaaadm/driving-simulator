#pragma once

#include <godot_cpp/classes/audio_stream_player.hpp>
#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/label3d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/packed_scene.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/variant/typed_array.hpp>

class CarController;

// Cockpit component: the car's MP3 radio. Put it directly under the car at the middle of
// the radio slot's face (car space: +X left, +Y up, +Z forward), turned so its -Z faces the
// driver; `width` sizes the head unit (a DIN slot is 0.18 m). It shows the head unit model
// with a live display (track, time, volume), and plays the player's music library
// (music_library: files they add from the menu) in order, round and round.
//   Power comes with the ignition (accessory); it cuts out while the starter cranks.
//   F on/off, [ / ] previous / next track, ; / ' volume (the knob turns).
//   Heard clearly inside the car, muffled from outside (more through open windows).
// The state (on, volume, track and position) carries over between cars and drives.
// `hide_parts` hides a car model's own radio meshes it replaces.
class CarRadio : public godot::Node3D {
	GDCLASS(CarRadio, godot::Node3D)

public:
	void _ready() override;
	void _process(double p_delta) override;
	void _unhandled_input(const godot::Ref<godot::InputEvent> &p_event) override;

	void set_model(const godot::Ref<godot::PackedScene> &p_value) { model = p_value; }
	godot::Ref<godot::PackedScene> get_model() const { return model; }
	void set_width(double p_value) { width = p_value; }
	double get_width() const { return width; }
	// A matte black surround plate this size (m, 0 = none) filling the slot round the unit,
	// like the fascia kit fitters use when a slot is bigger than a DIN radio.
	void set_fascia(const godot::Vector2 &p_value) { fascia = p_value; }
	godot::Vector2 get_fascia() const { return fascia; }
	// false: no head unit of ours; the car's own infotainment screen shows the radio
	// (DigitalDisplay) and the node marks that screen (Tab looks at it).
	void set_head_unit(bool p_value) { head_unit = p_value; }
	bool get_head_unit() const { return head_unit; }
	void set_hide_parts(const godot::TypedArray<godot::NodePath> &p_value) { hide_parts = p_value; }
	godot::TypedArray<godot::NodePath> get_hide_parts() const { return hide_parts; }

	void set_power(bool p_on);
	bool get_power() const { return power; }
	void set_volume(double p_value);
	double get_volume() const { return volume; }
	void next_track();
	void previous_track();
	void play_track(const godot::String &p_name);
	void reload_library(); // after songs were added or removed
	// Copies the files (absolute paths) into the music folder / removes one; reloads. For scripts.
	int import_music(const godot::PackedStringArray &p_paths);
	bool remove_music(const godot::String &p_name);
	godot::PackedStringArray get_library() const { return library; }
	godot::String get_track() const { return track; }
	bool is_playing() const;
	// Paused by the player (the play / pause button), not by the power.
	void set_paused(bool p_paused);
	bool is_paused() const { return user_paused; }
	void seek(double p_seconds);
	double get_position() const;
	double get_length() const;
	int get_track_number() const { return library.find(track) + 1; } // 1-based, 0 = none
	bool has_power() const { return _has_power(); }
	// A short line for the HUD when something changes ("♪ Title"), empty otherwise.
	godot::String get_toast() const { return toast_time > 0.0 ? toast : godot::String(); }

protected:
	static void _bind_methods();

private:
	void _setup();
	void _setup_speakers();
	void _start(const godot::String &p_name, double p_position);
	void _on_finished();
	void _save();
	void _show(const godot::String &p_text);
	void _update_display(double p_delta);
	bool _has_power() const;

	godot::Ref<godot::PackedScene> model;
	double width = 0.18;
	bool head_unit = true;
	godot::Vector2 fascia;
	godot::TypedArray<godot::NodePath> hide_parts;

	CarController *car = nullptr;
	godot::Node3D *unit = nullptr;
	godot::Node3D *knob = nullptr;
	godot::Basis knob_rest;
	godot::Label3D *line_top = nullptr;
	godot::Label3D *line_title = nullptr;
	godot::Label3D *line_bottom = nullptr;
	godot::Ref<godot::StandardMaterial3D> backlight;
	godot::AudioStreamPlayer *player = nullptr;

	bool power = true;
	double volume = 0.6;
	godot::PackedStringArray library;
	godot::String track;
	double resume_at = 0.0;
	bool paused_for_power = false;
	bool user_paused = false;
	double save_timer = 0.0;
	double scroll = 0.0;
	godot::String toast;
	double toast_time = 0.0;
	double heard_gain = 1.0; // smoothed
	double heard_cutoff = 18000.0;
	double volume_shown = 0.0; // s the display shows the volume instead of the track time
};
