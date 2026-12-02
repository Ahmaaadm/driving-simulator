#include "cockpit/car_radio.h"

#include <godot_cpp/classes/box_mesh.hpp>
#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/quad_mesh.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/system_font.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/core/math.hpp>

#include "audio/audio_buses.h"
#include "audio/music_library.h"
#include "core/settings.h"
#include "vehicle/car_controller.h"

using namespace godot;

namespace {
// The head unit model ("Car Radio" by Nohal): its face is at x = 0.07 facing -X, centred
// on (y, z) = (1.807, -1.77), 5.54 units wide. Display and volume knob in the same units.
const Vector3 MODEL_FACE_CENTRE(0.07, 1.807, -1.77);
constexpr double MODEL_WIDTH = 5.54;
const Vector3 DISPLAY_CENTRE(0.072, 1.8115, -1.0265);
const Vector2 DISPLAY_SIZE(1.86, 0.57); // along z, y
const Vector3 KNOB_CENTRE(0.0, 1.779, -3.245);
constexpr int VOLUME_STEPS = 30;
constexpr double TITLE_CHARS = 16;
constexpr double SCROLL_SPEED = 3.5; // characters per second

String clock(double p_seconds) {
	const int s = Math::max(0, int(p_seconds));
	return vformat("%d:%02d", s / 60, s % 60);
}
} // namespace

void CarRadio::_ready() {
	add_to_group("car_radio");
	car = CarController::find_from(this);
	ERR_FAIL_NULL_MSG(car, "CarRadio must be inside a CarController.");
	call_deferred("_setup"); // the car model's own meshes are ready by then
}

void CarRadio::_setup() {
	if (!head_unit) {
		_setup_speakers(); // the car's own screen shows it (DigitalDisplay)
		return;
	}
	if (model.is_null()) {
		model = ResourceLoader::get_singleton()->load("res://models/car_radio/scene.gltf");
	}
	ERR_FAIL_COND_MSG(model.is_null(), "CarRadio: no head unit model.");
	for (int i = 0; i < hide_parts.size(); i++) {
		if (Node3D *part = Object::cast_to<Node3D>(get_node_or_null(hide_parts[i]))) {
			part->set_visible(false);
		}
	}

	// The unit: turned so its face looks down our -Z, scaled to `width`, centred on us.
	const double scale = width / MODEL_WIDTH;
	const Basis turn(Vector3(0, 1, 0), -Math::PI * 0.5);
	unit = Object::cast_to<Node3D>(model->instantiate());
	ERR_FAIL_NULL(unit);
	unit->set_name("HeadUnit");
	add_child(unit);
	unit->set_transform(Transform3D(turn.scaled(Vector3(scale, scale, scale)), -(turn.xform(MODEL_FACE_CENTRE) * scale)));

	// The fascia: a plate just behind the unit's face, filling the slot round it.
	if (fascia.x > 0.0 && fascia.y > 0.0) {
		Ref<BoxMesh> plate;
		plate.instantiate();
		plate->set_size(Vector3(fascia.x, fascia.y, 0.008));
		Ref<StandardMaterial3D> plastic;
		plastic.instantiate();
		plastic->set_albedo(Color(0.035, 0.035, 0.04));
		plastic->set_roughness(0.75);
		MeshInstance3D *surround = memnew(MeshInstance3D);
		surround->set_name("Fascia");
		surround->set_mesh(plate);
		surround->set_material_override(plastic);
		surround->set_position(Vector3(0, 0, 0.008)); // our -Z is the face: a little behind it
		add_child(surround);
	}

	// The printed display goes; a live one takes its place.
	if (Node3D *printed = Object::cast_to<Node3D>(unit->find_child("Object_64", true, false))) {
		printed->set_visible(false);
	}
	backlight.instantiate();
	backlight->set_albedo(Color(0.015, 0.02, 0.05));
	backlight->set_roughness(0.25);
	backlight->set_feature(BaseMaterial3D::FEATURE_EMISSION, true);
	backlight->set_emission(Color(0.08, 0.2, 0.6));
	Ref<QuadMesh> screen;
	screen.instantiate();
	screen->set_size(DISPLAY_SIZE);
	MeshInstance3D *display = memnew(MeshInstance3D);
	display->set_name("Display");
	display->set_mesh(screen);
	display->set_material_override(backlight);
	unit->add_child(display);
	const Basis facing(Vector3(0, 1, 0), -Math::PI * 0.5); // a quad / label faces +Z: turn it to -X
	display->set_transform(Transform3D(facing, DISPLAY_CENTRE + Vector3(0.004, 0, 0)));

	Ref<SystemFont> font;
	font.instantiate();
	font->set_font_names(PackedStringArray({ "DejaVu Sans Mono", "Liberation Mono", "Noto Sans Mono", "monospace" }));
	auto line = [&](double p_y, int p_size) {
		Label3D *label = memnew(Label3D);
		label->set_font(font);
		label->set_font_size(p_size);
		label->set_pixel_size(0.0055);
		label->set_outline_size(0);
		label->set_modulate(Color(0.72, 0.86, 1.0));
		label->set_draw_flag(Label3D::FLAG_DOUBLE_SIDED, false);
		label->set_transform(Transform3D(facing, Vector3(DISPLAY_CENTRE.x - 0.004, p_y, DISPLAY_CENTRE.z)));
		unit->add_child(label);
		return label;
	};
	line_top = line(DISPLAY_CENTRE.y + 0.19, 20);
	line_title = line(DISPLAY_CENTRE.y + 0.0, 34);
	line_bottom = line(DISPLAY_CENTRE.y - 0.19, 20);

	// The volume knob turns with the volume.
	Node3D *knob_parts[2] = { Object::cast_to<Node3D>(unit->find_child("Object_56", true, false)), Object::cast_to<Node3D>(unit->find_child("Object_57", true, false)) };
	knob = memnew(Node3D);
	knob->set_name("VolumeKnob");
	unit->add_child(knob);
	knob->set_position(KNOB_CENTRE);
	knob_rest = knob->get_basis();
	for (Node3D *part : knob_parts) {
		if (part) {
			part->reparent(knob, true);
		}
	}

	_setup_speakers();
}

void CarRadio::_setup_speakers() {
	// The speakers: stereo, on the radio bus (muffled from outside the car).
	audio_buses::ensure();
	player = memnew(AudioStreamPlayer);
	player->set_name("Speakers");
	player->set_bus("Radio");
	player->set_process_mode(PROCESS_MODE_ALWAYS); // keeps playing with the menu open
	player->connect("finished", callable_mp(this, &CarRadio::_on_finished));
	add_child(player);

	power = settings::load("radio", "power", true);
	volume = settings::load("radio", "volume", 0.6);
	track = settings::load("radio", "track", String::utf8(music_library::DEFAULT_SONG)); // a new player hears the default
	resume_at = settings::load("radio", "position", 0.0);
	reload_library();
}

void CarRadio::reload_library() {
	library = music_library::list();
	if (!player) {
		return;
	}
	if (library.is_empty()) {
		player->stop();
		player->set_stream(Ref<AudioStream>());
		track = String();
		return;
	}
	if (!library.has(track)) {
		const bool was_playing = player->is_playing();
		track = library[0];
		resume_at = 0.0;
		if (was_playing || player->get_stream().is_null()) {
			_start(track, 0.0);
		}
	} else if (player->get_stream().is_null()) {
		_start(track, resume_at);
	}
}

int CarRadio::import_music(const PackedStringArray &p_paths) {
	const int added = music_library::import(p_paths);
	reload_library();
	return added;
}

bool CarRadio::remove_music(const String &p_name) {
	const bool removed = music_library::remove(p_name);
	reload_library();
	return removed;
}

void CarRadio::_start(const String &p_name, double p_position) {
	track = p_name;
	scroll = 0.0;
	Ref<AudioStream> stream = music_library::load(p_name);
	if (stream.is_null()) {
		_show(String::utf8("Can't play ") + p_name);
		return;
	}
	player->set_stream(stream);
	if (power && _has_power()) {
		player->play(Math::clamp(p_position, 0.0, Math::max(0.0, stream->get_length() - 1.0)));
		paused_for_power = false;
	} else {
		player->play(p_position);
		player->set_stream_paused(true);
		paused_for_power = true;
	}
	_show(String::utf8("♪ ") + music_library::title(p_name));
	_save();
}

void CarRadio::_on_finished() {
	next_track();
}

void CarRadio::next_track() {
	if (library.is_empty()) {
		return;
	}
	const int i = library.find(track);
	_start(library[(i + 1) % library.size()], 0.0);
}

void CarRadio::previous_track() {
	if (library.is_empty()) {
		return;
	}
	// Like a real radio: back to the start of this song, or (in its first seconds) the one before.
	if (player && player->is_playing() && player->get_playback_position() > 4.0) {
		player->seek(0.0);
		return;
	}
	const int i = library.find(track);
	_start(library[(i - 1 + library.size()) % library.size()], 0.0);
}

void CarRadio::play_track(const String &p_name) {
	if (library.has(p_name)) {
		_start(p_name, 0.0);
	}
}

void CarRadio::set_paused(bool p_paused) {
	user_paused = p_paused;
	_show(user_paused ? String::utf8("❚❚ Paused") : String::utf8("▶ ") + music_library::title(track));
}

void CarRadio::seek(double p_seconds) {
	if (player && player->get_stream().is_valid()) {
		const double at = Math::clamp(p_seconds, 0.0, Math::max(0.0, get_length() - 0.5));
		resume_at = at;
		if (player->is_playing()) {
			player->seek(at);
		}
		_save();
	}
}

double CarRadio::get_position() const {
	return player && player->is_playing() ? player->get_playback_position() : resume_at;
}

double CarRadio::get_length() const {
	return player && player->get_stream().is_valid() ? player->get_stream()->get_length() : 0.0;
}

bool CarRadio::is_playing() const {
	return player && player->is_playing() && !player->get_stream_paused();
}

void CarRadio::set_power(bool p_on) {
	power = p_on;
	_show(power ? String::utf8("Radio on") : String::utf8("Radio off"));
	_save();
}

void CarRadio::set_volume(double p_value) {
	volume = Math::clamp(Math::round(p_value * VOLUME_STEPS) / VOLUME_STEPS, 0.0, 1.0);
	volume_shown = 1.5;
	_save();
}

bool CarRadio::_has_power() const {
	// Accessory power with the key at ON; the starter takes it all while it cranks.
	return car && car->is_ignition_on() && !car->is_engine_cranking();
}

void CarRadio::_save() {
	settings::save("radio", "power", power);
	settings::save("radio", "volume", volume);
	settings::save("radio", "track", track);
	settings::save("radio", "position", player && player->is_playing() ? player->get_playback_position() : resume_at);
}

void CarRadio::_show(const String &p_text) {
	toast = p_text;
	toast_time = 2.5;
}

void CarRadio::_unhandled_input(const Ref<InputEvent> &p_event) {
	if (!player || !car) {
		return;
	}
	bool handled = true;
	if (p_event->is_action_pressed("radio_power")) {
		set_power(!power);
	} else if (p_event->is_action_pressed("radio_next")) {
		next_track();
	} else if (p_event->is_action_pressed("radio_previous")) {
		previous_track();
	} else if (p_event->is_action_pressed("radio_volume_up", true)) {
		set_volume(volume + 1.0 / VOLUME_STEPS);
	} else if (p_event->is_action_pressed("radio_volume_down", true)) {
		set_volume(volume - 1.0 / VOLUME_STEPS);
	} else {
		handled = false;
	}
	if (handled) {
		get_viewport()->set_input_as_handled();
	}
}

void CarRadio::_process(double p_delta) {
	if (!player || !car) {
		return;
	}
	toast_time = Math::max(0.0, toast_time - p_delta);
	volume_shown = Math::max(0.0, volume_shown - p_delta);

	// Power: pause when the radio or the ignition goes off, carry on where it was.
	const bool on = power && !user_paused && _has_power() && player->get_stream().is_valid();
	if (on && paused_for_power) {
		player->set_stream_paused(false);
		if (!player->is_playing()) {
			player->play(resume_at);
		}
		paused_for_power = false;
	} else if (!on && !paused_for_power && player->is_playing()) {
		resume_at = player->get_playback_position();
		player->set_stream_paused(true);
		paused_for_power = true;
		_save();
	}
	save_timer += p_delta;
	if (save_timer > 2.0) {
		save_timer = 0.0;
		if (is_playing()) {
			resume_at = player->get_playback_position();
			settings::save("radio", "position", resume_at);
		}
	}

	// Where we hear it from: in the cabin clearly; outside through the body (more through
	// open windows and the door), fading with distance. Measured as the camera sees the car,
	// so it can't flicker between inside and outside at speed.
	double gain = 1.0;
	double cutoff = 18000.0;
	const double distance = car->get_camera_distance(Node3D::get_position()); // where we sit in the car (not the song's position)
	if (distance > 1.6) {
		double open = 0.0;
		for (const int opening : { int(CarBody::OPENING_DRIVER_WINDOW), int(CarBody::OPENING_PASSENGER_WINDOW), int(CarBody::OPENING_DRIVER_DOOR) }) {
			open = Math::max(open, car->get_opening(opening));
		}
		cutoff = Math::lerp(650.0, 4500.0, open);
		gain = Math::lerp(0.35, 0.85, open) * Math::clamp(1.0 - (distance - 2.0) / 40.0, 0.0, 1.0);
	} else {
		// Speed-compensated volume, like a real car radio: up to +4 dB by 130 km/h, so the
		// music stays clear over the wind and the road.
		gain = 1.0 + 0.58 * Math::clamp(car->get_linear_velocity().length() / 36.0, 0.0, 1.0);
	}
	// Glide, never jump: a sudden change in level or tone is heard as a glitch.
	const double ease = 1.0 - Math::exp(-p_delta / 0.15);
	heard_gain = Math::lerp(heard_gain, gain, ease);
	heard_cutoff = Math::exp(Math::lerp(Math::log(heard_cutoff), Math::log(cutoff), ease));
	audio_buses::set_radio_muffle(heard_cutoff);
	const double level = volume * volume * heard_gain;
	player->set_volume_db(level <= 0.0001 ? -80.0 : Math::linear_to_db(level));

	if (knob) {
		knob->set_basis(Basis(Vector3(1, 0, 0), -volume * Math::TAU * 0.8) * knob_rest);
	}
	_update_display(p_delta);
}

void CarRadio::_update_display(double p_delta) {
	if (!line_title) {
		return;
	}
	const bool lit = power && _has_power();
	backlight->set_emission_energy_multiplier(lit ? 0.9 : 0.0);
	line_top->set_visible(lit);
	line_title->set_visible(lit);
	line_bottom->set_visible(lit);
	if (!lit) {
		return;
	}
	const Dictionary now = Time::get_singleton()->get_time_dict_from_system();
	const String time = vformat("%02d:%02d", int(now["hour"]), int(now["minute"]));
	if (library.is_empty()) {
		line_top->set_text(vformat("%-22s%s", "MP3", time));
		line_title->set_text("NO MUSIC");
		line_bottom->set_text(String::utf8("ESC > RADIO > ADD"));
		return;
	}
	const int index = library.find(track) + 1;
	const double at = get_position();
	const String state = is_playing() ? String::utf8("▶") : String::utf8("❚❚");
	if (volume_shown > 0.0) {
		line_top->set_text(vformat("VOL %02d", int(Math::round(volume * VOLUME_STEPS))));
	} else {
		line_top->set_text(vformat("%s %s   %02d/%02d   %s", state, clock(at), index, library.size(), time));
	}

	// The song name, big (scrolling when long); the artist under it.
	String name = music_library::song(track).to_upper();
	if (name.length() > TITLE_CHARS) {
		scroll += p_delta * SCROLL_SPEED;
		const String loop = name + "    ";
		const int start = int(scroll) % loop.length();
		name = (loop + loop).substr(start, int(TITLE_CHARS));
	} else {
		scroll = 0.0;
	}
	line_title->set_text(name);
	String who = music_library::artist(track);
	if (who.length() > 26) {
		who = who.substr(0, 25) + String::utf8("…");
	}
	line_bottom->set_text(who);
}

void CarRadio::_bind_methods() {
	ClassDB::bind_method(D_METHOD("_setup"), &CarRadio::_setup);
	ClassDB::bind_method(D_METHOD("set_head_unit", "on"), &CarRadio::set_head_unit);
	ClassDB::bind_method(D_METHOD("get_head_unit"), &CarRadio::get_head_unit);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "head_unit"), "set_head_unit", "get_head_unit");
	ClassDB::bind_method(D_METHOD("set_model", "model"), &CarRadio::set_model);
	ClassDB::bind_method(D_METHOD("get_model"), &CarRadio::get_model);
	ClassDB::bind_method(D_METHOD("set_width", "metres"), &CarRadio::set_width);
	ClassDB::bind_method(D_METHOD("get_width"), &CarRadio::get_width);
	ClassDB::bind_method(D_METHOD("set_fascia", "size"), &CarRadio::set_fascia);
	ClassDB::bind_method(D_METHOD("get_fascia"), &CarRadio::get_fascia);
	ClassDB::bind_method(D_METHOD("set_hide_parts", "parts"), &CarRadio::set_hide_parts);
	ClassDB::bind_method(D_METHOD("get_hide_parts"), &CarRadio::get_hide_parts);
	ClassDB::bind_method(D_METHOD("set_power", "on"), &CarRadio::set_power);
	ClassDB::bind_method(D_METHOD("get_power"), &CarRadio::get_power);
	ClassDB::bind_method(D_METHOD("set_volume", "volume"), &CarRadio::set_volume);
	ClassDB::bind_method(D_METHOD("get_volume"), &CarRadio::get_volume);
	ClassDB::bind_method(D_METHOD("next_track"), &CarRadio::next_track);
	ClassDB::bind_method(D_METHOD("previous_track"), &CarRadio::previous_track);
	ClassDB::bind_method(D_METHOD("play_track", "name"), &CarRadio::play_track);
	ClassDB::bind_method(D_METHOD("reload_library"), &CarRadio::reload_library);
	ClassDB::bind_method(D_METHOD("get_track"), &CarRadio::get_track);
	ClassDB::bind_method(D_METHOD("set_paused", "paused"), &CarRadio::set_paused);
	ClassDB::bind_method(D_METHOD("is_paused"), &CarRadio::is_paused);
	ClassDB::bind_method(D_METHOD("seek", "seconds"), &CarRadio::seek);
	ClassDB::bind_method(D_METHOD("get_position"), &CarRadio::get_position);
	ClassDB::bind_method(D_METHOD("get_length"), &CarRadio::get_length);
	ClassDB::bind_method(D_METHOD("import_music", "paths"), &CarRadio::import_music);
	ClassDB::bind_method(D_METHOD("remove_music", "name"), &CarRadio::remove_music);
	ClassDB::bind_method(D_METHOD("get_library"), &CarRadio::get_library);
	ClassDB::bind_method(D_METHOD("is_playing"), &CarRadio::is_playing);
	ClassDB::bind_method(D_METHOD("get_toast"), &CarRadio::get_toast);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "model", PROPERTY_HINT_RESOURCE_TYPE, "PackedScene"), "set_model", "get_model");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "width", PROPERTY_HINT_RANGE, "0.05,0.4,0.001,suffix:m"), "set_width", "get_width");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "fascia", PROPERTY_HINT_NONE, "suffix:m"), "set_fascia", "get_fascia");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "hide_parts", PROPERTY_HINT_ARRAY_TYPE, "NodePath"), "set_hide_parts", "get_hide_parts");
}
