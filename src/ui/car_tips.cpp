#include "ui/car_tips.h"

#include <godot_cpp/classes/v_box_container.hpp>
#include <godot_cpp/core/math.hpp>

#include "cockpit/digital_display.h"
#include "ui/controls_help.h"
#include "ui/menu_style.h"
#include "vehicle/car_controller.h"

using namespace godot;

namespace {
constexpr int PER_PAGE = 3;
constexpr double PAGE_TIME = 7.0; // s per page
} // namespace

void CarTips::_ready() {
	set_layer(3);
	car = CarController::find_from(get_parent());
	card = memnew(PanelContainer);
	card->add_theme_stylebox_override("panel", flat(Color(0.05, 0.055, 0.07, 0.82), 10, 12));
	card->set_anchors_preset(Control::PRESET_TOP_RIGHT);
	card->set_offset(SIDE_LEFT, -356);
	card->set_offset(SIDE_RIGHT, -16);
	card->set_offset(SIDE_TOP, 296);
	card->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	card->set_modulate(Color(1, 1, 1, 0));
	add_child(card);
	VBoxContainer *list = memnew(VBoxContainer);
	list->add_theme_constant_override("separation", 4);
	card->add_child(list);
	title = memnew(Label);
	title->add_theme_font_size_override("font_size", 14);
	title->add_theme_color_override("font_color", MENU_ACCENT);
	list->add_child(title);
	body = memnew(Label);
	body->add_theme_font_size_override("font_size", 14);
	body->add_theme_color_override("font_color", MENU_TEXT);
	body->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	list->add_child(body);
	footer = memnew(Label);
	footer->add_theme_font_size_override("font_size", 12);
	footer->add_theme_color_override("font_color", MENU_DIM);
	list->add_child(footer);
	call_deferred("show_tips"); // after the car's parts are set up
}

void CarTips::_build_tips() {
	tips.clear();
	if (!car) {
		return;
	}
	auto key = [](const char *p_actions) { return controls_help::keys_for(p_actions); };
	tips.push_back(key("engine_toggle") + String::utf8(": the key. Press for ON, hold to start the engine."));
	if (car->get_gearbox_mode() == Drivetrain::MODE_AUTOMATIC) {
		tips.push_back(key("shift_up shift_down") + String::utf8(": the selector, toward D / toward R (R · N · D). ") + key("throttle") + String::utf8(" drives, ") + key("brake") + String::utf8(" brakes."));
		tips.push_back(key("gear_3") + String::utf8(" etc. hold a gear in D (for hills); ") + key("shift_up") + String::utf8(" goes back to D. ") + key("handbrake") + String::utf8(": handbrake."));
	} else if (car->get_gearbox_mode() == Drivetrain::MODE_SEQUENTIAL) {
		tips.push_back(key("shift_up shift_down") + String::utf8(": gear up / down. ") + key("clutch") + String::utf8(": clutch (with the automatic clutch off)."));
	} else {
		tips.push_back(String::utf8("1-6: gears, ") + key("gear_reverse") + String::utf8(": reverse, ") + key("gear_neutral") + String::utf8(": neutral (H-pattern). ") + key("clutch") + String::utf8(": clutch."));
	}
	tips.push_back(key("driver_window passenger_window") + String::utf8(": driver's / passenger's window.  ") + key("driver_door") + String::utf8(": door."));
	tips.push_back(key("bonnet trunk") + String::utf8(": bonnet / boot.  ") + key("lights") + String::utf8(": lights, ") + key("high_beam") + String::utf8(": high beam."));
	tips.push_back(key("indicator_left indicator_right") + String::utf8(": indicators, ") + key("hazards") + String::utf8(": hazards, ") + key("horn") + String::utf8(": horn, ") + key("wipers") + String::utf8(": wipers."));
	tips.push_back(key("radio_power") + String::utf8(": radio, ") + key("radio_previous radio_next") + String::utf8(": songs, ") + key("radio_focus") + String::utf8(": look at it."));
	tips.push_back(key("mirror_adjust") + String::utf8(": adjust the mirrors (driver's, passenger's, rear-view) with the mouse."));
	tips.push_back(key("look_left look_right") + String::utf8(": look left / right, ") + key("look_back") + String::utf8(": look back, ") + key("change_view") + String::utf8(": outside view."));
	// What's special about this car.
	if (car->get_parking_sensors()) {
		tips.push_back(String::utf8("Parking sensors: below 15 km/h they beep faster as you get closer (the rear ones in R)."));
	}
	bool camera = false;
	const TypedArray<Node> displays = car->find_children("*", "DigitalDisplay", true, false);
	for (int i = 0; i < displays.size(); i++) {
		DigitalDisplay *display = Object::cast_to<DigitalDisplay>(displays[i]);
		camera = camera || (display && display->get_rear_camera());
	}
	if (camera) {
		tips.push_back(String::utf8("Rear camera: in R the centre screen shows the view behind, with distance lines."));
	}
	if (car->get_mirror_reverse_dip()) {
		tips.push_back(String::utf8("In R the passenger's mirror dips to show the kerb."));
	}
	if (car->get_brake_response() > 0.05) {
		tips.push_back(String::utf8("Air brakes: they take a moment to build. Brake early and firmly."));
	}
	if (!car->get_power_steering()) {
		tips.push_back(String::utf8("No power steering: heavy when parking, lighter once moving."));
	}
	if (car->get_gearbox_mode() != Drivetrain::MODE_AUTOMATIC) {
		tips.push_back(String::utf8("Flat battery? 2nd gear, clutch down, ") + controls_help::keys_for("push_car") + String::utf8(" to push, then let the clutch up."));
	}
	tips.push_back(controls_help::keys_for("car_details") + String::utf8(": the car's details and condition.  ") + controls_help::keys_for("car_tips") + String::utf8(": these tips again."));
}

void CarTips::show_tips() {
	_build_tips();
	page = 0;
	clock = 0.0;
	showing = !tips.is_empty();
}

void CarTips::_process(double p_delta) {
	const int pages = (tips.size() + PER_PAGE - 1) / PER_PAGE;
	double target = 0.0;
	if (showing) {
		clock += p_delta;
		page = int(clock / PAGE_TIME);
		if (page >= pages) {
			showing = false;
		} else {
			target = 1.0;
			String text;
			for (int i = page * PER_PAGE; i < Math::min(int(tips.size()), (page + 1) * PER_PAGE); i++) {
				text += String::utf8("•  ") + tips[i] + (i + 1 < (page + 1) * PER_PAGE ? "\n" : "");
			}
			body->set_text(text);
			title->set_text((car_name.is_empty() ? String::utf8("This car") : car_name) + String::utf8(" · tips"));
			footer->set_text(vformat(String::utf8("%d / %d  ·  %s: show again"), page + 1, pages, controls_help::keys_for("car_tips")));
		}
	}
	Color m = card->get_modulate();
	m.a = Math::move_toward(double(m.a), target, p_delta * 3.0);
	card->set_modulate(m);
}

void CarTips::_unhandled_input(const Ref<InputEvent> &p_event) {
	if (p_event->is_action_pressed("car_tips")) {
		if (showing) {
			showing = false; // a second press hides it
		} else {
			show_tips();
		}
		get_viewport()->set_input_as_handled();
	}
}

void CarTips::_bind_methods() {
	godot::ClassDB::bind_method(godot::D_METHOD("show_tips"), &CarTips::show_tips);
}
