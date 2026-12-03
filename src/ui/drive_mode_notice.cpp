#include "ui/drive_mode_notice.h"

#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/style_box_flat.hpp>
#include <godot_cpp/classes/v_box_container.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/core/math.hpp>

#include "ui/controls_help.h"
#include "ui/menu_style.h"
#include "vehicle/car_controller.h"

using namespace godot;

namespace {
constexpr double SHOW_TIME = 7.0; // s on screen, then it fades
constexpr double FADE_TIME = 0.8;
constexpr double CHANGE_KMH = 3.0; // the gearbox is changed stopped (or as good as)
} // namespace

void DriveModeNotice::_ready() {
	set_layer(3);
	car_ref.set(CarController::find_from(get_parent()));
	// The tutorial sets the gearbox for its course: no switching there.
	if (Node *scene = get_tree()->get_current_scene()) {
		enabled = scene->find_child("Tutorial", true, false) == nullptr;
	}
	card = memnew(PanelContainer);
	Ref<StyleBoxFlat> box = flat(Color(0.05, 0.055, 0.07, 0.86), 6, 14);
	box->set_border_width(SIDE_LEFT, 4);
	box->set_border_color(MENU_ACCENT);
	card->add_theme_stylebox_override("panel", box);
	card->set_anchors_preset(Control::PRESET_CENTER_TOP);
	card->set_offset(SIDE_LEFT, -300);
	card->set_offset(SIDE_RIGHT, 300);
	card->set_offset(SIDE_TOP, 124);
	card->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	card->set_modulate(Color(1, 1, 1, 0));
	add_child(card);
	VBoxContainer *list = memnew(VBoxContainer);
	list->add_theme_constant_override("separation", 4);
	card->add_child(list);
	title = memnew(Label);
	title->add_theme_font_size_override("font_size", 20);
	title->add_theme_color_override("font_color", MENU_TEXT);
	list->add_child(title);
	body = memnew(Label);
	body->add_theme_font_size_override("font_size", 14);
	body->add_theme_color_override("font_color", MENU_DIM);
	body->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	list->add_child(body);
	if (enabled) {
		call_deferred("show_notice", String()); // once the car has loaded its settings
	}
}

int DriveModeNotice::_state() const {
	const CarController *car = car_ref.get();
	if (!car || car->get_gearbox_mode() == Drivetrain::MODE_AUTOMATIC) {
		return 0;
	}
	return car->get_auto_clutch() ? 2 : 1;
}

void DriveModeNotice::show_notice(const String &p_extra) {
	CarController *car = car_ref.get();
	if (!car || !card) {
		return;
	}
	auto key = [](const char *p_actions) { return controls_help::keys_for(p_actions); };
	const String change = key("drive_mode") + String::utf8(": change the driving mode");
	String mode, how;
	if (car->get_automatic_only()) {
		mode = String::utf8("Automatic (this car only came as an automatic)");
		how = key("shift_up shift_down") + String::utf8(" move the selector R · N · D, ") + key("throttle") + String::utf8(" drives, ") + key("brake") + String::utf8(" brakes.");
	} else {
		switch (_state()) {
			case 0:
				mode = String::utf8("Automatic");
				how = key("shift_up shift_down") + String::utf8(" move the selector R · N · D, ") + key("throttle") + String::utf8(" drives, ") + key("brake") + String::utf8(" brakes.");
				break;
			case 1:
				mode = String::utf8("Manual (E / Q) · your clutch");
				how = String::utf8("Hold ") + key("clutch") + String::utf8(", then ") + key("shift_up shift_down") + String::utf8(" for a gear up / down (from N, down is reverse). Let the clutch up slowly with a little throttle to pull away.");
				break;
			default:
				mode = String::utf8("Manual (E / Q) · automatic clutch");
				how = key("shift_up shift_down") + String::utf8(" change gear; the clutch works itself.");
				break;
		}
		how += String::utf8("\n") + change + String::utf8(" (stopped).");
	}
	if (!p_extra.is_empty()) {
		how = p_extra + String::utf8("\n") + how;
	}
	title->set_text(String::utf8("DRIVING MODE  ·  ") + mode);
	body->set_text(how);
	clock = 0.0;
}

void DriveModeNotice::_cycle() {
	CarController *car = car_ref.get();
	if (!car) {
		return;
	}
	if (car->get_automatic_only()) {
		show_notice(String::utf8("This car only came with an automatic gearbox."));
		return;
	}
	if (Math::abs(car->get_forward_speed()) * 3.6 > CHANGE_KMH) {
		show_notice(String::utf8("Stop the car to change the driving mode."));
		return;
	}
	const int next = (_state() + 1) % 3;
	static const Drivetrain::Mode MODES[3] = { Drivetrain::MODE_AUTOMATIC, Drivetrain::MODE_SEQUENTIAL, Drivetrain::MODE_SEQUENTIAL };
	static const bool AUTO_CLUTCH[3] = { false, false, true };
	car->set_auto_clutch(AUTO_CLUTCH[next]);
	car->set_gearbox_mode(MODES[next]);
	car->save_settings();
	show_notice();
}

void DriveModeNotice::_process(double p_delta) {
	if (!card) {
		return;
	}
	clock += p_delta;
	const double alpha = clock < SHOW_TIME ? Math::min(1.0, clock / 0.25) : Math::max(0.0, 1.0 - (clock - SHOW_TIME) / FADE_TIME);
	card->set_modulate(Color(1, 1, 1, enabled ? alpha : 0.0));
}

void DriveModeNotice::_unhandled_input(const Ref<InputEvent> &p_event) {
	if (!enabled || !p_event->is_action_pressed("drive_mode")) {
		return;
	}
	get_viewport()->set_input_as_handled();
	_cycle();
}

void DriveModeNotice::_bind_methods() {
	ClassDB::bind_method(D_METHOD("show_notice", "extra"), &DriveModeNotice::show_notice, DEFVAL(String()));
}
