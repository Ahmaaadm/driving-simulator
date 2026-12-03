#include "ui/tutorial.h"

#include <godot_cpp/classes/h_box_container.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/v_box_container.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/core/math.hpp>

#include "camera/fpv_camera.h"
#include "ui/loading_screen.h"
#include "cockpit/car_radio.h"
#include "core/settings.h"
#include "ui/controls_help.h"
#include "ui/menu_style.h"
#include "vehicle/car_controller.h"
#include "world/garage.h"
#include "world/weather.h"

using namespace godot;

namespace {

enum Task {
	TASK_NONE, // read it, Enter to go on
	TASK_IGNITION,
	TASK_ENGINE,
	TASK_SELECT_D,
	TASK_DRIVE,
	TASK_STEER,
	TASK_STOP,
	TASK_INDICATE,
	TASK_LIGHTS,
	TASK_WIPERS,
	TASK_MIRRORS,
	TASK_SELECT_R,
	TASK_BACK_UP,
	TASK_PARK,
	TASK_RADIO,
	TASK_VIEW,
	TASK_SEAT, // required: the seat and view set to suit this player, confirmed with Enter
	// The manual gearbox.
	TASK_GEAR_1,
	TASK_MOVE_OFF,
	TASK_GEAR_2,
	TASK_GEAR_3,
	TASK_STOP_RUNNING,
	TASK_NEUTRAL,
	TASK_REVERSE_GEAR,
	TASK_REVERSE_MOVE,
};

struct Step {
	const char *title;
	const char *text; // {action} = that action's key(s)
	const char *task; // what to do, shown highlighted ({action} too); empty = read only
	Task kind;
	const char *part; // the car's node the view glides to; empty = the road ahead
};

const Step STEPS[] = {
	{ "Welcome", "This is the Toyota Land Cruiser 250. In a few minutes you will know every control. Look round with the mouse at any time.", "", TASK_NONE, "" },
	{ "Your seat", "Everyone sits differently and every screen is different, so set your driving position now. {seat_up} / {seat_down} raise and lower the seat, {seat_forward} / {seat_back} move it forward and back, {fov_up} / {fov_down} widen or narrow the view. You should see the road well ahead and the instruments. It is saved for each car.", "Adjust the seat height ({seat_up} / {seat_down}) and the view ({fov_up} / {fov_down}).", TASK_SEAT, "" },
	{ "The steering wheel", "Steer with {steer_left} / {steer_right} (or a gamepad stick, or a steering wheel). It turns like the real one: almost three turns from lock to lock.", "", TASK_NONE, "SteeringWheel" },
	{ "Ignition", "The key has three positions: off, ON (the dashboard lights up) and START.", "Press {engine_toggle} to turn the key to ON.", TASK_IGNITION, "" },
	{ "The instruments", "Speed in the middle, the revs, fuel and temperature, the selector's position (P R N D) and the warning lamps. They wake up with the ignition.", "", TASK_NONE, "ClusterDisplay" },
	{ "Start the engine", "With the selector in P or N, holding the key in START turns the starter until the engine fires.", "Hold {engine_toggle} until the engine runs, then let go.", TASK_ENGINE, "ClusterDisplay" },
	{ "The selector", "An automatic's selector goes R - N - D. {shift_up} moves it toward D, {shift_down} toward R. It won't go into R while rolling forward.", "Press {shift_up} to select D.", TASK_SELECT_D, "SelectorCut" },
	{ "The pedals", "{throttle} is the accelerator, {brake} the brake. {handbrake} is the handbrake. In D the car creeps forward on its own when you lift off the brake.", "", TASK_NONE, "" },
	{ "Drive off", "Gently does it: the Land Cruiser weighs 2.8 tonnes.", "Press {throttle} and drive at 20 km/h.", TASK_DRIVE, "" },
	{ "Steering", "Look where you want to go and steer smoothly.", "Steer with {steer_left} / {steer_right} for a few seconds while driving.", TASK_STEER, "" },
	{ "Braking", "Brake progressively: harder at first, easing off as the car slows (ABS stops the wheels locking).", "Brake with {brake} until the car stops.", TASK_STOP, "" },
	{ "Indicators", "Signal before every turn: {indicator_left} left, {indicator_right} right, {hazards} for the hazard lights.", "Switch an indicator on.", TASK_INDICATE, "SteeringWheel" },
	{ "Lights", "{lights} switches the headlights on and off, {high_beam} the high beam.", "Switch the headlights on.", TASK_LIGHTS, "" },
	{ "Wipers", "{wipers} steps the wipers through off, intermittent, normal and fast.", "Switch the wipers on.", TASK_WIPERS, "" },
	{ "Mirrors", "Set your mirrors before you drive. {mirror_adjust} picks the driver's mirror, then the passenger's, then the rear-view; the mouse aims it; {mirror_adjust} until done.", "Press {mirror_adjust} to start adjusting.", TASK_MIRRORS, "MirrorLeftCut" },
	{ "Reverse", "Stopped, the selector goes D - N - R. In R the centre screen shows the rear camera, with distance lines; the parking sensors beep as you get close.", "Press {shift_down} twice to select R.", TASK_SELECT_R, "CentreDisplay" },
	{ "Backing up", "Reverse slowly, watching the camera and the mirrors.", "Press {throttle} gently to back up.", TASK_BACK_UP, "" },
	{ "Parking", "Stopped, put the selector in N (or P with the engine off) and the handbrake on.", "Stop, press {shift_up} for N and hold {handbrake}.", TASK_PARK, "" },
	{ "The radio", "{radio_power} turns the radio on, {radio_previous} / {radio_next} change song, {radio_volume_down} / {radio_volume_up} the volume, {radio_focus} looks at it up close. Add your own music in the menu.", "Switch the radio on.", TASK_RADIO, "CarRadio" },
	{ "Views", "{change_view} switches between the cockpit and the outside view. {look_back} looks back, {look_left} / {look_right} left and right. Reversing turns the view round by itself.", "Press {change_view} for the outside view.", TASK_VIEW, "" },
	{ "Your car", "{car_details} shows the car's condition: oil, coolant, fuel, battery, tyres. {car_tips} shows the car's tips. Esc pauses: settings, maps, scenarios.", "", TASK_NONE, "" },
	{ "Ready", "That's everything. Drive safely!", "", TASK_NONE, "" },
};
constexpr int STEP_COUNT = sizeof(STEPS) / sizeof(STEPS[0]);

// The manual course (the Saveiro's 5-speed): the clutch and the gears, then the same controls
// as the automatic course.
const Step MANUAL_STEPS[] = {
	{ "The manual gearbox", "This is the Volkswagen Saveiro: a 5-speed manual, worked by you with the clutch. {shift_up} changes up a gear, {shift_down} changes down; from neutral, {shift_down} goes into reverse. {gear_neutral} is neutral at any time.", "", TASK_NONE, "GearLever" },
	{ "Your seat", "A different car: set your driving position again. {seat_up} / {seat_down} raise and lower the seat, {seat_forward} / {seat_back} move it forward and back, {fov_up} / {fov_down} widen or narrow the view. You should see the road well ahead and the instruments. It is saved for each car.", "Adjust the seat height ({seat_up} / {seat_down}) and the view ({fov_up} / {fov_down}).", TASK_SEAT, "" },
	{ "The clutch", "The clutch ({clutch}) disconnects the engine from the wheels. Press it before every gear change and to stop without stalling; let it up slowly to move off. (The automatic clutch is off for this lesson.)", "", TASK_NONE, "ClutchPedal" },
	{ "Start the engine", "In neutral, with the clutch down, start it as before.", "Hold {clutch}, press {engine_toggle} for ON, then hold {engine_toggle} until the engine runs.", TASK_ENGINE, "" },
	{ "First gear", "Clutch down, then change up from neutral into first. Without the clutch the gears grind and won't go in.", "Hold {clutch} and press {shift_up}.", TASK_GEAR_1, "GearLever" },
	{ "Moving off", "The hard part. Hold {throttle} for revs, then let the clutch up gently: tap {clutch} again to keep it slipping until the car is rolling, balancing it with the throttle. Let it up in one go and the engine stalls (then: clutch down, start again).", "Hold {throttle}, ease off {clutch}, and move off to 10 km/h.", TASK_MOVE_OFF, "" },
	{ "Second gear", "At about 2,500 rpm: clutch down, lift off the throttle, next gear, clutch up, throttle again.", "Clutch down, {shift_up} for second, and drive at 15 km/h.", TASK_GEAR_2, "" },
	{ "Third gear", "The same again. Short-shifting early saves fuel; holding a gear longer gives more pull.", "Clutch down, {shift_up} for third, and drive at 30 km/h.", TASK_GEAR_3, "" },
	{ "Slowing down", "Brake with {brake}. Before the car stops, press the clutch, or the engine stalls. Changing down on the way gives engine braking.", "Brake to a stop without stalling.", TASK_STOP_RUNNING, "" },
	{ "Neutral", "Stopped for a while? Neutral lets you take your foot off the clutch: {gear_neutral}, or {shift_down} down through the gears.", "Select neutral.", TASK_NEUTRAL, "GearLever" },
	{ "Reverse", "Only when stopped: clutch down, and from neutral {shift_down} goes into reverse.", "Hold {clutch} and press {shift_down} in neutral.", TASK_REVERSE_GEAR, "GearLever" },
	{ "Backing up", "Let the clutch up gently, as when moving off.", "Back up a little.", TASK_REVERSE_MOVE, "" },
	{ "Indicators", "Signal before every turn: {indicator_left} left, {indicator_right} right, {hazards} for the hazard lights.", "Switch an indicator on.", TASK_INDICATE, "SteeringWheel" },
	{ "Lights", "{lights} switches the headlights on and off, {high_beam} the high beam.", "Switch the headlights on.", TASK_LIGHTS, "" },
	{ "Wipers", "{wipers} steps the wipers through off, intermittent, normal and fast.", "Switch the wipers on.", TASK_WIPERS, "" },
	{ "Mirrors", "Set your mirrors before you drive. {mirror_adjust} picks the driver's mirror, then the passenger's, then the rear-view; the mouse aims it; {mirror_adjust} until done.", "Press {mirror_adjust} to start adjusting.", TASK_MIRRORS, "MirrorLeftCut" },
	{ "The radio", "{radio_power} turns the radio on, {radio_previous} / {radio_next} change song, {radio_volume_down} / {radio_volume_up} the volume, {radio_focus} looks at it up close. Add your own music in the menu.", "Switch the radio on.", TASK_RADIO, "CarRadio" },
	{ "Views", "{change_view} switches between the cockpit and the outside view. {look_back} looks back, {look_left} / {look_right} left and right. Reversing turns the view round by itself.", "Press {change_view} for the outside view.", TASK_VIEW, "" },
	{ "Your car", "{car_details} shows the car's condition: oil, coolant, fuel, battery, tyres. {car_tips} shows the car's tips. Esc pauses: settings, maps, scenarios.", "", TASK_NONE, "" },
	{ "Good to know", "Stalled: clutch down and start again. Flat battery: second gear, clutch down, {push_car} to push, clutch up at walking pace. For an easier manual, {drive_mode} switches on the automatic clutch.", "", TASK_NONE, "" },
	{ "Done", "You can drive a manual. Enjoy it!", "", TASK_NONE, "" },
};
constexpr int MANUAL_COUNT = sizeof(MANUAL_STEPS) / sizeof(MANUAL_STEPS[0]);
constexpr double DONE_PAUSE = 1.4; // s between doing a task and the next step

String with_keys(const char *p_text) {
	// "{action}" -> that action's key(s).
	String text = String::utf8(p_text);
	int open = text.find("{");
	while (open >= 0) {
		const int close = text.find("}", open);
		if (close < 0) {
			break;
		}
		const String action = text.substr(open + 1, close - open - 1);
		const String keys = controls_help::keys_for(action);
		text = text.substr(0, open) + (keys.is_empty() ? action : keys) + text.substr(close + 1);
		open = text.find("{", open + 1);
	}
	return text;
}

} // namespace

bool Tutorial::is_done() {
	return bool(settings::load("tutorial", "done", false));
}

int Tutorial::get_step_count() const {
	return manual ? MANUAL_COUNT : STEP_COUNT;
}

static const Step &step_at(bool p_manual, int p_index) {
	return p_manual ? MANUAL_STEPS[p_index] : STEPS[p_index];
}

CarController *Tutorial::_car() const {
	Garage *g = Object::cast_to<Garage>(get_node_or_null(garage));
	return g ? g->get_car() : nullptr;
}

void Tutorial::_ready() {
	_build_ui();
	// The course the player chose in the menu (automatic unless they picked the manual).
	call_deferred(String(settings::load("tutorial", "course", "automatic")) == "manual" ? "start_manual" : "start"); // after the Garage has its car
}

void Tutorial::start() {
	_begin(false);
}

void Tutorial::start_manual() {
	_begin(true);
}

void Tutorial::_begin(bool p_manual) {
	// The course's car (the Land Cruiser; the Saveiro for the manual), engine off, at the start.
	manual = p_manual;
	if (Garage *g = Object::cast_to<Garage>(get_node_or_null(garage))) {
		const PackedStringArray names = g->get_car_names();
		for (int i = 0; i < names.size(); i++) {
			if (names[i].contains(manual ? "Saveiro" : "Land Cruiser")) {
				g->select(i);
			}
		}
	}
	if (CarController *car = _car()) {
		if (manual) {
			car->set_auto_clutch(false); // first: with the player's clutch the gearbox starts in neutral
			car->set_gearbox_mode(Drivetrain::MODE_SEQUENTIAL);
		}
		car->set_engine_running(false);
		car->teleport_to_start();
	}
	step = -1;
	next_step();
}

void Tutorial::next_step() {
	step++;
	step_time = 0.0;
	done_time = -1.0;
	counter = 0.0;
	seat_height_done = seat_fov_done = false;
	seat_start_fov = -1.0;
	if (step >= get_step_count()) {
		call_deferred("finish", false);
		return;
	}
	_show_step();
}

void Tutorial::_show_step() {
	const Step &s = step_at(manual, step);
	counter_label->set_text(vformat(String::utf8("%s  ·  %d / %d"), manual ? String::utf8("MANUAL GEARBOX") : String::utf8("TUTORIAL"), step + 1, get_step_count()));
	title->set_text(String::utf8(s.title).to_upper());
	body->set_text(with_keys(s.text));
	task->set_visible(s.task[0] != 0);
	task->set_text(with_keys(s.task));
	task->add_theme_color_override("font_color", MENU_ACCENT);
	progress->set_value(100.0 * step / Math::max(1, get_step_count() - 1));
	const bool last = step == get_step_count() - 1;
	footer->set_text(last ? (manual ? String::utf8("Enter: drive in the Highlands  ·  Backspace: the main menu")
									: String::utf8("Enter: drive in the Highlands  ·  M: learn the manual gearbox (optional)  ·  Backspace: the main menu"))
						  : (s.task[0] != 0 ? String::utf8("Enter: skip this step  ·  Backspace: end the tutorial") : String::utf8("Enter: next  ·  Backspace: end the tutorial")));
	_focus_on(String::utf8(s.part));
}

void Tutorial::_focus_on(const String &p_part) {
	FPVCamera *camera = Object::cast_to<FPVCamera>(get_tree()->get_first_node_in_group("fpv_camera"));
	if (!camera) {
		const TypedArray<Node> cameras = get_tree()->get_root()->find_children("*", "FPVCamera", true, false);
		camera = cameras.is_empty() ? nullptr : Object::cast_to<FPVCamera>(cameras[0]);
	}
	CarController *car = _car();
	if (!camera || !car) {
		return;
	}
	// Found anywhere in the car (a door takes its mirror with it, so it may have moved).
	Node *part = p_part.is_empty() ? nullptr : car->find_child(p_part, true, false);
	if (!part) {
		camera->clear_look();
		return;
	}
	// Where it is: the middle of its meshes (or its display's), in car space.
	Node *meshes_of = part;
	if (part->has_method("get_display")) {
		Node *screen = part->get_node_or_null(NodePath(part->call("get_display")));
		meshes_of = screen ? screen : part;
	}
	const Transform3D to_car = car->get_global_transform().affine_inverse();
	AABB bounds;
	bool any = false;
	TypedArray<Node> found = meshes_of->find_children("*", "MeshInstance3D", true, false);
	if (Object::cast_to<MeshInstance3D>(meshes_of)) {
		found.push_back(meshes_of);
	}
	for (int i = 0; i < found.size(); i++) {
		MeshInstance3D *mesh = Object::cast_to<MeshInstance3D>(found[i]);
		if (!mesh || mesh->get_mesh().is_null()) {
			continue;
		}
		const AABB box = to_car.xform(mesh->get_global_transform().xform(mesh->get_aabb()));
		bounds = any ? bounds.merge(box) : box;
		any = true;
	}
	Vector3 centre = any ? bounds.get_center() : to_car.xform(Object::cast_to<Node3D>(part) ? Object::cast_to<Node3D>(part)->get_global_position() : Vector3());
	if (part->has_method("get_pivot") && !any) {
		centre = part->call("get_pivot");
	}
	// Look at it from the seat, zoomed so it fills a good part of the view.
	const Node3D *head = Object::cast_to<Node3D>(car->get_node_or_null("DriverHead"));
	const Vector3 eye = head ? head->get_position() : Vector3(0.4, 1.4, -0.2);
	const double size = any ? double(bounds.size.length()) : 0.3;
	const double distance = Math::max(0.2, double(eye.distance_to(centre)));
	camera->look_at_car_point(centre, Math::clamp(Math::rad_to_deg(2.0 * Math::atan(size * 0.9 / distance)), 22.0, 60.0));
}

bool Tutorial::_step_done(double p_delta) {
	CarController *car = _car();
	if (!car) {
		return false;
	}
	const double kmh = car->get_forward_speed() * 3.6;
	Input *input = Input::get_singleton();
	switch (step_at(manual, step).kind) {
		case TASK_IGNITION:
			return car->is_ignition_on();
		case TASK_ENGINE:
			return car->is_engine_running();
		case TASK_SELECT_D:
			return car->get_selector_text() == "D";
		case TASK_DRIVE:
			return kmh > 17.0;
		case TASK_STEER:
			if (Math::abs(car->get_steer()) > 0.3 && Math::abs(kmh) > 4.0) {
				counter += p_delta;
			}
			return counter > 2.5;
		case TASK_STOP:
			return Math::abs(kmh) < 0.5;
		case TASK_INDICATE:
			return car->is_indicator_lit(true) || car->is_indicator_lit(false) || counter > 0.0;
		case TASK_LIGHTS:
			return car->are_headlights_on();
		case TASK_WIPERS: {
			const Weather *weather = Object::cast_to<Weather>(get_tree()->get_first_node_in_group("weather"));
			return weather && weather->get_wiper_mode() > 0;
		}
		case TASK_MIRRORS:
			return input->is_action_just_pressed("mirror_adjust") || counter > 0.0;
		case TASK_SELECT_R:
			return car->get_selector_text() == "R";
		case TASK_BACK_UP:
			return kmh < -3.0;
		case TASK_PARK:
			return Math::abs(kmh) < 0.5 && (car->get_selector_text() == "N" || car->get_selector_text() == "P") && car->is_handbrake_on();
		case TASK_RADIO: {
			const CarRadio *radio = Object::cast_to<CarRadio>(get_tree()->get_first_node_in_group("car_radio"));
			return radio && radio->get_power();
		}
		case TASK_VIEW:
			return input->is_action_just_pressed("change_view");
		case TASK_SEAT:
			return false; // confirmed with Enter, once both are adjusted
		case TASK_GEAR_1:
			return car->get_gear() == 1;
		case TASK_MOVE_OFF:
			return car->is_engine_running() && kmh > 9.0;
		case TASK_GEAR_2:
			return car->is_engine_running() && car->get_gear() == 2 && kmh > 13.0;
		case TASK_GEAR_3:
			return car->is_engine_running() && car->get_gear() == 3 && kmh > 27.0;
		case TASK_STOP_RUNNING:
			return car->is_engine_running() && Math::abs(kmh) < 1.0;
		case TASK_NEUTRAL:
			return car->get_gear() == 0;
		case TASK_REVERSE_GEAR:
			return car->get_gear() < 0;
		case TASK_REVERSE_MOVE:
			return car->get_gear() < 0 && kmh < -2.0;
		default:
			return false;
	}
}

void Tutorial::_process(double p_delta) {
	if (step < 0 || step >= get_step_count()) {
		return;
	}
	step_time += p_delta;
	// The car's own tips card would cover ours: not during the tutorial.
	if (CarController *car = _car()) {
		if (CanvasLayer *tips = Object::cast_to<CanvasLayer>(car->get_node_or_null("CarTips"))) {
			tips->set_visible(false);
		}
	}
	const Step &s = step_at(manual, step);
	if (s.kind == TASK_NONE) {
		return;
	}
	if (s.kind == TASK_SEAT) {
		_update_seat();
		return;
	}
	if (manual && done_time < 0.0 && step >= 5) {
		CarController *car = _car();
		const bool stalled = car && !car->is_engine_running() && car->is_ignition_on();
		const String text = with_keys(s.task);
		task->set_text(stalled ? String::utf8("Stalled: hold ") + controls_help::keys_for("clutch") + String::utf8(", then hold ") + controls_help::keys_for("engine_toggle") + String::utf8(" to start again.") : text);
	}
	if (done_time < 0.0) {
		if (s.kind == TASK_INDICATE || s.kind == TASK_MIRRORS) {
			// Lamps blink and keys are momentary: remember that it happened.
			if (_step_done(p_delta)) {
				counter = 1.0;
			}
		}
		if (_step_done(p_delta)) {
			done_time = 0.0;
			task->set_text(String::utf8("Done!  ") + task->get_text());
			task->add_theme_color_override("font_color", Color(0.45, 0.95, 0.5));
		}
	} else {
		done_time += p_delta;
		if (done_time > DONE_PAUSE) {
			next_step();
		}
	}
}

void Tutorial::_update_seat() {
	FPVCamera *camera = Object::cast_to<FPVCamera>(get_tree()->get_root()->find_child("FPVCamera", true, false));
	if (!camera) {
		seat_height_done = seat_fov_done = true; // nothing to adjust
		return;
	}
	if (seat_start_fov < 0.0) {
		seat_start = camera->get_seat_offset();
		seat_start_fov = camera->get_base_fov();
	}
	const Vector3 seat = camera->get_seat_offset();
	seat_height_done = seat_height_done || !Math::is_equal_approx(double(seat.y), double(seat_start.y));
	seat_fov_done = seat_fov_done || !Math::is_equal_approx(camera->get_base_fov(), seat_start_fov);
	const String tick = String::utf8("✔ "), todo = String::utf8("• ");
	String text = vformat(String::utf8("%sSeat height %+d cm  (%s)\n%sView %d°  (%s)\nSeat forward / back %+d cm  (%s, optional)"),
			seat_height_done ? tick : todo, int(Math::round(seat.y * 100.0)), controls_help::keys_for("seat_up") + " / " + controls_help::keys_for("seat_down"),
			seat_fov_done ? tick : todo, int(Math::round(camera->get_base_fov())), controls_help::keys_for("fov_up") + " / " + controls_help::keys_for("fov_down"),
			int(Math::round(seat.z * 100.0)), controls_help::keys_for("seat_forward") + " / " + controls_help::keys_for("seat_back"));
	const bool ready = seat_height_done && seat_fov_done;
	text += ready ? String::utf8("\nFeels right? Press Enter to continue.") : String::utf8("\nAdjust both to continue.");
	task->set_text(text);
	task->add_theme_color_override("font_color", ready ? Color(0.45, 0.95, 0.5) : MENU_ACCENT);
	footer->set_text(ready ? String::utf8("Enter: continue") : String::utf8("Set your seat and view first (required)"));
}

void Tutorial::finish(bool p_drive_on) {
	settings::save("tutorial", "done", true);
	if (FPVCamera *camera = Object::cast_to<FPVCamera>(get_tree()->get_root()->find_child("FPVCamera", true, false))) {
		camera->clear_look();
	}
	// Through the loading screen: loading the Highlands at once froze the game for seconds.
	LoadingScreen::change_scene(get_tree(), p_drive_on ? "res://scenes/highlands.tscn" : "res://scenes/main_menu.tscn", p_drive_on ? "Highlands" : "Main menu");
}

void Tutorial::_unhandled_input(const Ref<InputEvent> &p_event) {
	const Ref<InputEventKey> key = p_event;
	if (key.is_null() || !key->is_pressed() || key->is_echo() || step < 0) {
		return;
	}
	// Mark the key handled first: finishing changes the scene, taking us out of the tree.
	const bool last = step == get_step_count() - 1;
	if (step_at(manual, step).kind == TASK_SEAT && !(seat_height_done && seat_fov_done)) {
		if (key->get_keycode() == KEY_ENTER || key->get_keycode() == KEY_KP_ENTER || key->get_keycode() == KEY_BACKSPACE) {
			get_viewport()->set_input_as_handled(); // required: no skipping this one
		}
		return;
	}
	if (key->get_keycode() == KEY_ENTER || key->get_keycode() == KEY_KP_ENTER) {
		get_viewport()->set_input_as_handled();
		if (last) {
			call_deferred("finish", true);
		} else {
			next_step();
		}
	} else if (key->get_keycode() == KEY_BACKSPACE) {
		get_viewport()->set_input_as_handled();
		call_deferred("finish", false);
	} else if (key->get_keycode() == KEY_M && last && !manual) {
		get_viewport()->set_input_as_handled();
		call_deferred("start_manual");
	}
}

void Tutorial::_build_ui() {
	layer = memnew(CanvasLayer);
	layer->set_layer(6);
	add_child(layer);
	PanelContainer *panel = memnew(PanelContainer);
	Ref<StyleBoxFlat> box = flat(Color(0.04, 0.042, 0.055, 0.9), 4, 18);
	box->set_border_width(SIDE_TOP, 3);
	box->set_border_color(MENU_ACCENT);
	panel->add_theme_stylebox_override("panel", box);
	panel->set_anchors_preset(Control::PRESET_CENTER_TOP);
	panel->set_offset(SIDE_LEFT, -360);
	panel->set_offset(SIDE_RIGHT, 360);
	panel->set_offset(SIDE_TOP, 124);
	panel->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	panel->set_theme(menu_theme());
	layer->add_child(panel);
	VBoxContainer *list = memnew(VBoxContainer);
	list->add_theme_constant_override("separation", 6);
	panel->add_child(list);
	counter_label = memnew(Label);
	counter_label->add_theme_font_size_override("font_size", 12);
	counter_label->add_theme_color_override("font_color", MENU_ACCENT);
	list->add_child(counter_label);
	progress = memnew(ProgressBar);
	progress->set_show_percentage(false);
	progress->set_custom_minimum_size(Vector2(0, 4));
	progress->add_theme_stylebox_override("background", flat(Color(1, 1, 1, 0.1), 2));
	progress->add_theme_stylebox_override("fill", flat(MENU_ACCENT, 2));
	list->add_child(progress);
	title = memnew(Label);
	title->add_theme_font_size_override("font_size", 24);
	list->add_child(title);
	body = memnew(Label);
	body->add_theme_font_size_override("font_size", 16);
	body->add_theme_color_override("font_color", MENU_TEXT);
	body->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	list->add_child(body);
	task = memnew(Label);
	task->add_theme_font_size_override("font_size", 18);
	task->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	list->add_child(task);
	footer = memnew(Label);
	footer->add_theme_font_size_override("font_size", 12);
	footer->add_theme_color_override("font_color", MENU_DIM);
	list->add_child(footer);
}

void Tutorial::_bind_methods() {
	ClassDB::bind_method(D_METHOD("start"), &Tutorial::start);
	ClassDB::bind_method(D_METHOD("start_manual"), &Tutorial::start_manual);
	ClassDB::bind_method(D_METHOD("finish", "drive_on"), &Tutorial::finish);
	ClassDB::bind_method(D_METHOD("next_step"), &Tutorial::next_step);
	ClassDB::bind_method(D_METHOD("get_step"), &Tutorial::get_step);
	ClassDB::bind_method(D_METHOD("get_step_count"), &Tutorial::get_step_count);
	ClassDB::bind_method(D_METHOD("set_garage", "path"), &Tutorial::set_garage);
	ClassDB::bind_method(D_METHOD("get_garage"), &Tutorial::get_garage);
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "garage", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Garage"), "set_garage", "get_garage");
}
