#include "cockpit/mirror_adjuster.h"

#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/classes/input_event_mouse_motion.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/core/math.hpp>

#include "cockpit/car_mirror.h"
#include "core/settings.h"
#include "ui/controls_help.h"
#include "ui/menu_style.h"
#include "vehicle/car_controller.h"

using namespace godot;

namespace {
constexpr double MOUSE_RATE = 0.0012; // rad per pixel
constexpr double KEY_RATE = 0.25; // rad per s
} // namespace

void MirrorAdjuster::_ready() {
	car = CarController::find_from(this);
	layer = memnew(CanvasLayer);
	layer->set_layer(4);
	add_child(layer);
	hint = memnew(Label);
	hint->set_anchors_preset(Control::PRESET_CENTER_BOTTOM);
	hint->set_offset(SIDE_LEFT, -360);
	hint->set_offset(SIDE_RIGHT, 360);
	hint->set_offset(SIDE_TOP, -150);
	hint->set_offset(SIDE_BOTTOM, -110);
	hint->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	hint->add_theme_font_size_override("font_size", 18);
	hint->add_theme_color_override("font_color", MENU_ACCENT);
	hint->add_theme_color_override("font_outline_color", Color(0, 0, 0));
	hint->add_theme_constant_override("outline_size", 6);
	hint->set_visible(false);
	layer->add_child(hint);
}

void MirrorAdjuster::_collect() {
	// The car's mirrors in the order a mirror switch goes: driver's door, passenger's, rear-view.
	mirrors.clear();
	if (!car) {
		return;
	}
	const TypedArray<Node> found = car->find_children("*", "CarMirror", true, false);
	for (int pass = 0; pass < 3; pass++) {
		for (int i = 0; i < found.size(); i++) {
			CarMirror *mirror = Object::cast_to<CarMirror>(found[i]);
			if (!mirror || !mirror->is_ready_to_adjust()) {
				continue;
			}
			const int kind = mirror->is_door_mirror() ? (mirror->is_passenger_side() ? 1 : 0) : 2;
			if (kind == pass) {
				mirrors.push_back(mirror);
			}
		}
	}
}

String MirrorAdjuster::_label(CarMirror *p_mirror) const {
	if (!p_mirror->is_door_mirror()) {
		return String::utf8("the rear-view mirror");
	}
	return p_mirror->is_passenger_side() ? String::utf8("the passenger's door mirror") : String::utf8("the driver's door mirror");
}

void MirrorAdjuster::_save() {
	if (!car) {
		return;
	}
	const String section = "mirrors_" + car->get_scene_file_path().get_file().get_basename();
	for (int i = 0; i < int(mirrors.size()); i++) {
		settings::save(section, String::num_int64(i), mirrors[i]->get_adjust());
	}
}

void MirrorAdjuster::_process(double p_delta) {
	if (!car) {
		return;
	}
	// The mirrors set themselves up a moment after the car: then apply what was saved.
	if (!loaded) {
		_collect();
		if (!mirrors.is_empty()) {
			loaded = true;
			const String section = "mirrors_" + car->get_scene_file_path().get_file().get_basename();
			for (int i = 0; i < int(mirrors.size()); i++) {
				mirrors[i]->set_adjust(settings::load(section, String::num_int64(i), Vector2()));
			}
		}
		return;
	}
	if (selected < 0 || selected >= int(mirrors.size())) {
		return;
	}
	// Numpad 8 / 2 / 4 / 6 aim it too.
	Input *input = Input::get_singleton();
	Vector2 move;
	move.x += input->is_physical_key_pressed(KEY_KP_4) ? 1.0 : 0.0;
	move.x -= input->is_physical_key_pressed(KEY_KP_6) ? 1.0 : 0.0;
	move.y += input->is_physical_key_pressed(KEY_KP_8) ? 1.0 : 0.0;
	move.y -= input->is_physical_key_pressed(KEY_KP_2) ? 1.0 : 0.0;
	if (move != Vector2()) {
		mirrors[selected]->set_adjust(mirrors[selected]->get_adjust() + move * KEY_RATE * p_delta);
	}
	const Vector2 a = mirrors[selected]->get_adjust();
	hint->set_text(vformat(String::utf8("Adjusting %s   left-right %+d°  up-down %+d°\nMouse or numpad 8/4/6/2 to aim  ·  %s: next  ·  Backspace: reset"), _label(mirrors[selected]),
			int(Math::round(Math::rad_to_deg(a.x))), int(Math::round(Math::rad_to_deg(a.y))), controls_help::keys_for("mirror_adjust")));
}

void MirrorAdjuster::_input(const Ref<InputEvent> &p_event) {
	if (!car || !car->is_inside_tree()) {
		return;
	}
	if (p_event->is_action_pressed("mirror_adjust")) {
		_collect();
		if (mirrors.is_empty()) {
			return;
		}
		selected = selected + 1 >= int(mirrors.size()) ? -1 : selected + 1;
		hint->set_visible(selected >= 0);
		if (selected < 0) {
			_save();
		}
		get_viewport()->set_input_as_handled();
		return;
	}
	if (selected < 0 || selected >= int(mirrors.size())) {
		return;
	}
	// While adjusting, the mouse aims the mirror (not the head).
	const Ref<InputEventMouseMotion> motion = p_event;
	if (motion.is_valid()) {
		const Vector2 d = motion->get_relative();
		mirrors[selected]->set_adjust(mirrors[selected]->get_adjust() + Vector2(-d.x, -d.y) * MOUSE_RATE);
		get_viewport()->set_input_as_handled();
		return;
	}
	const Ref<InputEventKey> key = p_event;
	if (key.is_valid() && key->is_pressed() && !key->is_echo() && key->get_keycode() == KEY_BACKSPACE) {
		mirrors[selected]->set_adjust(Vector2());
		get_viewport()->set_input_as_handled();
	}
}
