#include "ui/radio_panel.h"

#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/h_box_container.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/margin_container.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/style_box_flat.hpp>
#include <godot_cpp/classes/v_box_container.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/core/math.hpp>

#include "audio/music_library.h"
#include "camera/fpv_camera.h"
#include "cockpit/car_radio.h"

using namespace godot;

namespace {
String clock(double p_seconds) {
	const int s = Math::max(0, int(p_seconds));
	return vformat("%d:%02d", s / 60, s % 60);
}

// A colour of its own for each song (the "cover").
Color cover_colour(const String &p_name) {
	const double hue = double(uint32_t(p_name.hash()) % 360u) / 360.0;
	return Color::from_hsv(hue, 0.55, 0.62);
}

Ref<StyleBoxFlat> rounded(const Color &p_colour, int p_radius) {
	Ref<StyleBoxFlat> box;
	box.instantiate();
	box->set_bg_color(p_colour);
	box->set_corner_radius_all(p_radius);
	box->set_anti_aliased(true);
	return box;
}
} // namespace

Button *RadioPanel::_button(const String &p_text, const String &p_tip, int p_size) {
	Button *button = memnew(Button);
	button->set_text(p_text);
	button->set_tooltip_text(p_tip);
	button->set_custom_minimum_size(Vector2(p_size, p_size));
	button->add_theme_font_size_override("font_size", int(p_size * 0.45));
	button->add_theme_stylebox_override("normal", rounded(Color(1, 1, 1, 0.08), p_size / 2));
	button->add_theme_stylebox_override("hover", rounded(Color(1, 1, 1, 0.18), p_size / 2));
	button->add_theme_stylebox_override("pressed", rounded(Color(1, 0.6, 0.25, 0.45), p_size / 2));
	button->add_theme_stylebox_override("focus", rounded(Color(0, 0, 0, 0), p_size / 2));
	button->set_focus_mode(FOCUS_NONE);
	return button;
}

void RadioPanel::_ready() {
	set_mouse_filter(MOUSE_FILTER_IGNORE);
	set_anchors_and_offsets_preset(PRESET_FULL_RECT);

	// The card: bottom centre.
	card = memnew(PanelContainer);
	card->add_theme_stylebox_override("panel", rounded(Color(0.06, 0.07, 0.09, 0.9), 18));
	card->set_anchors_preset(PRESET_CENTER_BOTTOM);
	card->set_custom_minimum_size(Vector2(620, 0));
	card->set_offset(SIDE_LEFT, -310);
	card->set_offset(SIDE_RIGHT, 310);
	card->set_offset(SIDE_TOP, -210);
	card->set_offset(SIDE_BOTTOM, -28);
	add_child(card);
	MarginContainer *margin = memnew(MarginContainer);
	for (const char *side : { "margin_left", "margin_right", "margin_top", "margin_bottom" }) {
		margin->add_theme_constant_override(side, 18);
	}
	card->add_child(margin);
	HBoxContainer *row = memnew(HBoxContainer);
	row->add_theme_constant_override("separation", 18);
	margin->add_child(row);

	// Cover: a colour square with a note.
	cover = memnew(ColorRect);
	cover->set_custom_minimum_size(Vector2(132, 132));
	cover->set_v_size_flags(SIZE_SHRINK_CENTER);
	row->add_child(cover);
	cover_glyph = memnew(Label);
	cover_glyph->set_text(String::utf8("♪"));
	cover_glyph->add_theme_font_size_override("font_size", 64);
	cover_glyph->add_theme_color_override("font_color", Color(1, 1, 1, 0.85));
	cover_glyph->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	cover_glyph->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	cover_glyph->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
	cover->add_child(cover_glyph);

	VBoxContainer *column = memnew(VBoxContainer);
	column->set_h_size_flags(SIZE_EXPAND_FILL);
	column->add_theme_constant_override("separation", 4);
	row->add_child(column);

	count = memnew(Label);
	count->add_theme_font_size_override("font_size", 13);
	count->add_theme_color_override("font_color", Color(1, 0.65, 0.3));
	column->add_child(count);
	song = memnew(Label);
	song->add_theme_font_size_override("font_size", 28);
	song->add_theme_color_override("font_color", Color(0.97, 0.97, 0.98));
	song->set_text_overrun_behavior(TextServer::OVERRUN_TRIM_ELLIPSIS);
	song->set_clip_text(true);
	column->add_child(song);
	artist = memnew(Label);
	artist->add_theme_font_size_override("font_size", 17);
	artist->add_theme_color_override("font_color", Color(0.68, 0.71, 0.76));
	artist->set_text_overrun_behavior(TextServer::OVERRUN_TRIM_ELLIPSIS);
	artist->set_clip_text(true);
	column->add_child(artist);

	// Time: elapsed, a seek bar, length.
	HBoxContainer *time_row = memnew(HBoxContainer);
	time_row->add_theme_constant_override("separation", 10);
	column->add_child(time_row);
	elapsed = memnew(Label);
	elapsed->add_theme_font_size_override("font_size", 13);
	elapsed->set_custom_minimum_size(Vector2(40, 0));
	time_row->add_child(elapsed);
	progress = memnew(HSlider);
	progress->set_h_size_flags(SIZE_EXPAND_FILL);
	progress->set_v_size_flags(SIZE_SHRINK_CENTER);
	progress->set_step(0.1);
	progress->set_focus_mode(FOCUS_NONE);
	progress->connect("value_changed", callable_mp(this, &RadioPanel::_on_seek));
	progress->connect("drag_started", callable_mp(this, &RadioPanel::_on_seek_started));
	progress->connect("drag_ended", callable_mp(this, &RadioPanel::_on_seek_ended));
	time_row->add_child(progress);
	total = memnew(Label);
	total->add_theme_font_size_override("font_size", 13);
	total->set_custom_minimum_size(Vector2(40, 0));
	total->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	time_row->add_child(total);

	// Controls.
	HBoxContainer *controls = memnew(HBoxContainer);
	controls->add_theme_constant_override("separation", 10);
	column->add_child(controls);
	power = _button(String::utf8("⏻"), "Radio on / off (F)", 38);
	power->connect("pressed", callable_mp(this, &RadioPanel::_on_power));
	controls->add_child(power);
	Button *previous = _button(String::utf8("⏮"), "Previous ([)", 38);
	previous->connect("pressed", callable_mp(this, &RadioPanel::_on_previous));
	controls->add_child(previous);
	play = _button(String::utf8("⏸"), "Play / pause", 46);
	play->connect("pressed", callable_mp(this, &RadioPanel::_on_play));
	controls->add_child(play);
	Button *next = _button(String::utf8("⏭"), "Next (])", 38);
	next->connect("pressed", callable_mp(this, &RadioPanel::_on_next));
	controls->add_child(next);
	Label *speaker = memnew(Label);
	speaker->set_text(String::utf8("🔈"));
	speaker->set_v_size_flags(SIZE_SHRINK_CENTER);
	controls->add_child(speaker);
	volume = memnew(HSlider);
	volume->set_min(0.0);
	volume->set_max(30.0);
	volume->set_step(1.0);
	volume->set_h_size_flags(SIZE_EXPAND_FILL);
	volume->set_v_size_flags(SIZE_SHRINK_CENTER);
	volume->set_focus_mode(FOCUS_NONE);
	volume->connect("value_changed", callable_mp(this, &RadioPanel::_on_volume));
	controls->add_child(volume);

	hint = memnew(Label);
	hint->set_text(String::utf8("Tab: back to the road"));
	hint->add_theme_font_size_override("font_size", 13);
	hint->add_theme_color_override("font_color", Color(1, 1, 1, 0.6));
	hint->add_theme_color_override("font_outline_color", Color(0, 0, 0, 0.8));
	hint->add_theme_constant_override("outline_size", 4);
	hint->set_anchors_preset(PRESET_CENTER_BOTTOM);
	hint->set_offset(SIDE_LEFT, -100);
	hint->set_offset(SIDE_RIGHT, 100);
	hint->set_offset(SIDE_TOP, -24);
	hint->set_offset(SIDE_BOTTOM, -6);
	hint->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	add_child(hint);

	card->set_visible(false);
	hint->set_visible(false);
}

CarRadio *RadioPanel::_radio() const {
	return Object::cast_to<CarRadio>(get_tree()->get_first_node_in_group("car_radio"));
}

FPVCamera *RadioPanel::_camera() const {
	return Object::cast_to<FPVCamera>(get_tree()->get_first_node_in_group("fpv_camera"));
}

void RadioPanel::open() {
	CarRadio *radio = _radio();
	FPVCamera *camera = _camera();
	if (!radio || !camera) {
		return;
	}
	focused = true;
	previous_camera = get_viewport()->get_camera_3d();
	camera->make_current();
	camera->set_focus(radio);
	previous_mouse_mode = int(Input::get_singleton()->get_mouse_mode());
	Input::get_singleton()->set_mouse_mode(Input::MOUSE_MODE_VISIBLE);
	card->set_visible(true);
	hint->set_visible(true);
	// Clear the screen of the driving HUD (the mini map can stay).
	hidden_hud.clear();
	if (Node *hud = get_parent()) {
		for (int i = 0; i < hud->get_child_count(); i++) {
			CanvasItem *item = Object::cast_to<CanvasItem>(hud->get_child(i));
			if (item && item != this && item->is_visible() && !item->is_in_group("minimap")) {
				item->set_visible(false);
				hidden_hud.push_back(ObjectID(item->get_instance_id()));
			}
		}
	}
}

void RadioPanel::close() {
	focused = false;
	if (FPVCamera *camera = _camera()) {
		camera->set_focus(nullptr);
	}
	if (previous_camera && previous_camera != _camera() && previous_camera->is_inside_tree()) {
		previous_camera->make_current();
	}
	previous_camera = nullptr;
	Input::get_singleton()->set_mouse_mode(Input::MouseMode(previous_mouse_mode));
	card->set_visible(false);
	hint->set_visible(false);
	for (const ObjectID &id : hidden_hud) {
		if (CanvasItem *item = Object::cast_to<CanvasItem>(ObjectDB::get_instance(id))) {
			item->set_visible(true);
		}
	}
	hidden_hud.clear();
}

void RadioPanel::_unhandled_input(const Ref<InputEvent> &p_event) {
	if (p_event->is_action_pressed("radio_focus")) {
		if (focused) {
			close();
		} else {
			open();
		}
		get_viewport()->set_input_as_handled();
	} else if (focused && p_event->is_action_pressed("ui_cancel")) {
		close();
		get_viewport()->set_input_as_handled();
	}
}

void RadioPanel::_process(double p_delta) {
	if (!focused) {
		return;
	}
	CarRadio *radio = _radio();
	if (!radio) {
		close();
		return;
	}
	syncing = true;
	const PackedStringArray library = radio->get_library();
	const bool lit = radio->get_power() && radio->has_power();
	card->set_modulate(Color(1, 1, 1, lit ? 1.0 : 0.7));
	if (library.is_empty()) {
		count->set_text("MP3");
		song->set_text("No music yet");
		artist->set_text(String::utf8("Esc → Radio → Add music from your PC…"));
		cover->set_color(Color(0.25, 0.27, 0.3));
	} else {
		const String track = radio->get_track();
		count->set_text(!lit ? String(radio->get_power() ? "NO POWER: KEY TO ON (I)" : "RADIO OFF")
							 : vformat("TRACK %d OF %d", radio->get_track_number(), library.size()));
		song->set_text(music_library::song(track));
		const String who = music_library::artist(track);
		artist->set_text(who.is_empty() ? String("Unknown artist") : who);
		cover->set_color(cover_colour(track));
	}
	const double length = radio->get_length();
	progress->set_max(Math::max(length, 0.1));
	if (!seeking) {
		progress->set_value(radio->get_position());
	}
	elapsed->set_text(clock(seeking ? progress->get_value() : radio->get_position()));
	total->set_text(clock(length));
	play->set_text(radio->is_playing() ? String::utf8("⏸") : String::utf8("▶"));
	power->add_theme_color_override("font_color", radio->get_power() ? Color(1, 0.65, 0.3) : Color(0.6, 0.6, 0.6));
	volume->set_value(Math::round(radio->get_volume() * 30.0));
	syncing = false;
}

void RadioPanel::_on_power() {
	if (CarRadio *radio = _radio()) {
		radio->set_power(!radio->get_power());
	}
}

void RadioPanel::_on_previous() {
	if (CarRadio *radio = _radio()) {
		radio->previous_track();
	}
}

void RadioPanel::_on_play() {
	if (CarRadio *radio = _radio()) {
		if (!radio->get_power()) {
			radio->set_power(true);
			radio->set_paused(false);
		} else {
			radio->set_paused(radio->is_playing());
		}
	}
}

void RadioPanel::_on_next() {
	if (CarRadio *radio = _radio()) {
		radio->next_track();
	}
}

void RadioPanel::_on_seek_started() {
	seeking = true;
}

void RadioPanel::_on_seek_ended(bool p_changed) {
	seeking = false;
	if (CarRadio *radio = _radio()) {
		radio->seek(progress->get_value());
	}
}

void RadioPanel::_on_seek(double p_value) {
	// A click on the bar (not a drag) jumps straight there.
	if (!syncing && !seeking) {
		if (CarRadio *radio = _radio()) {
			radio->seek(p_value);
		}
	}
}

void RadioPanel::_on_volume(double p_value) {
	if (!syncing) {
		if (CarRadio *radio = _radio()) {
			radio->set_volume(p_value / 30.0);
		}
	}
}

void RadioPanel::_bind_methods() {
	ClassDB::bind_method(D_METHOD("open"), &RadioPanel::open);
	ClassDB::bind_method(D_METHOD("close"), &RadioPanel::close);
	ClassDB::bind_method(D_METHOD("is_open"), &RadioPanel::is_open);
}
