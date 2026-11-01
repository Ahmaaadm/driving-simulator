#include "ui/game_menu.h"

#include <godot_cpp/classes/button.hpp>
#include <godot_cpp/classes/center_container.hpp>
#include <godot_cpp/classes/check_button.hpp>
#include <godot_cpp/classes/color_rect.hpp>
#include <godot_cpp/classes/h_box_container.hpp>
#include <godot_cpp/classes/h_slider.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/margin_container.hpp>
#include <godot_cpp/classes/option_button.hpp>
#include <godot_cpp/classes/panel_container.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/scroll_container.hpp>
#include <godot_cpp/classes/style_box_flat.hpp>
#include <godot_cpp/classes/viewport.hpp>

#include "audio/audio_buses.h"
#include "cockpit/car_mirror.h"
#include "core/settings.h"

using namespace godot;

void GameMenu::_ready() {
	set_process_mode(PROCESS_MODE_ALWAYS); // keeps working while the game is paused
	set_layer(10);
	_build();
	root->set_visible(false);

	// Display options saved last time.
	if (Control *panel = info_panel_ref.get()) {
		panel->set_visible(settings::load("hud", "info_panel", true));
	}
	if (Node3D *gizmos = gizmos_ref.get()) {
		gizmos->call_deferred("set_visible", bool(settings::load("hud", "gizmos", false)));
	}
}

void GameMenu::_unhandled_input(const Ref<InputEvent> &p_event) {
	if (p_event->is_action_pressed("pause_menu")) {
		if (is_open()) {
			close();
		} else {
			open();
		}
		get_viewport()->set_input_as_handled();
	}
}

bool GameMenu::is_open() const {
	return root && root->is_visible();
}

void GameMenu::open() {
	_refresh();
	root->set_visible(true);
	get_tree()->set_pause(true);
	Input::get_singleton()->set_mouse_mode(Input::MOUSE_MODE_VISIBLE);
	if (first_focus) {
		first_focus->grab_focus();
	}
}

void GameMenu::close() {
	root->set_visible(false);
	get_tree()->set_pause(false);
}

// --- Building the menu -------------------------------------------------------------------

void GameMenu::_build() {
	root = memnew(Control);
	root->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	add_child(root);

	ColorRect *shade = memnew(ColorRect);
	shade->set_color(Color(0, 0, 0, 0.55));
	shade->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	root->add_child(shade);

	CenterContainer *centre = memnew(CenterContainer);
	centre->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	root->add_child(centre);

	PanelContainer *panel = memnew(PanelContainer);
	Ref<StyleBoxFlat> background;
	background.instantiate();
	background->set_bg_color(Color(0.11, 0.12, 0.14, 0.97));
	background->set_corner_radius_all(8);
	panel->add_theme_stylebox_override("panel", background);
	centre->add_child(panel);
	MarginContainer *margin = memnew(MarginContainer);
	for (const char *side : { "margin_left", "margin_right", "margin_top", "margin_bottom" }) {
		margin->add_theme_constant_override(side, 20);
	}
	panel->add_child(margin);
	VBoxContainer *layout = memnew(VBoxContainer);
	layout->add_theme_constant_override("separation", 12);
	margin->add_child(layout);

	Label *title = memnew(Label);
	title->set_text("Paused");
	title->add_theme_font_size_override("font_size", 28);
	title->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	layout->add_child(title);

	ScrollContainer *scroll = memnew(ScrollContainer);
	scroll->set_custom_minimum_size(Vector2(600, 520));
	scroll->set_horizontal_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
	layout->add_child(scroll);
	VBoxContainer *list = memnew(VBoxContainer);
	list->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	list->add_theme_constant_override("separation", 6);
	scroll->add_child(list);

	if (Garage *garage = garage_ref.get()) {
		_heading(list, "Car");
		_option(list, "Drive", garage->get_car_names(), "car");
	}
	_heading(list, "Driving");
	_option(list, "Drive mode", PackedStringArray({ "Road (all assists)", "Sport (no stability control)", "Drift (assists off, loose rear)" }), "drive_mode");
	_toggle(list, "ABS", "abs");
	_toggle(list, "Traction control", "traction_control");
	_toggle(list, "Stability control (ESC)", "stability_control");
	_option(list, "Gearbox", PackedStringArray({ "Automatic", String::utf8("Manual: E / Q to shift"), String::utf8("H-pattern: 1–6, 0 = R, N") }), "gearbox");
	_toggle(list, "Automatic clutch", "auto_clutch");

	_heading(list, "Controls");
	_option(list, "Controller", PackedStringArray({ "Keyboard", "Gamepad", "Steering wheel" }), "device");
	_toggle(list, "Wheel pedals report pressed as -1", "pedals_inverted");

	_heading(list, "Camera");
	_slider(list, "Field of view", 40, 100, 1, "fov");
	_slider(list, "Head movement", 0, 100, 5, "head_movement");
	_slider(list, "Camera shake", 0, 100, 5, "camera_shake");
	_toggle(list, "Look into corners", "look_to_apex");

	_heading(list, "Audio");
	_slider(list, "Master volume", 0, 100, 5, "volume_master");
	_slider(list, "Engine", 0, 100, 5, "volume_engine");
	_slider(list, "Effects (tyres, wind, road)", 0, 100, 5, "volume_effects");

	_heading(list, "Display");
	_option(list, "Speedometer (F1)", PackedStringArray({ "Full", "Minimal", "Off" }), "speedometer");
	_option(list, "Speed unit", PackedStringArray({ "km/h", "mph" }), "speed_unit");
	_option(list, "Time of day", PackedStringArray({ "Day", "Dusk", "Night" }), "time_of_day");
	_option(list, "Mirrors", PackedStringArray({ "Off", "Low", "High" }), "mirror_quality");
	_toggle(list, "On-screen rear mirror", "virtual_mirror");
	_toggle(list, "Driving info panel", "info_panel");
	_toggle(list, "3D physics gizmos", "gizmos");

	HBoxContainer *buttons = memnew(HBoxContainer);
	buttons->set_alignment(BoxContainer::ALIGNMENT_CENTER);
	buttons->add_theme_constant_override("separation", 16);
	layout->add_child(buttons);
	struct ButtonSpec {
		const char *text;
		void (GameMenu::*handler)();
	};
	for (const ButtonSpec &spec : { ButtonSpec{ "Resume", &GameMenu::_on_resume }, ButtonSpec{ "Reset car", &GameMenu::_on_reset }, ButtonSpec{ "Quit", &GameMenu::_on_quit } }) {
		Button *button = memnew(Button);
		button->set_text(spec.text);
		button->set_custom_minimum_size(Vector2(130, 0));
		button->connect("pressed", callable_mp(this, spec.handler));
		buttons->add_child(button);
		if (!first_focus) {
			first_focus = button;
		}
	}
}

void GameMenu::_heading(VBoxContainer *p_list, const String &p_text) {
	Label *label = memnew(Label);
	label->set_text(p_text);
	label->add_theme_font_size_override("font_size", 20);
	label->add_theme_color_override("font_color", Color(1, 0.75, 0.3));
	p_list->add_child(label);
}

static HBoxContainer *make_row(VBoxContainer *p_list, const String &p_label) {
	HBoxContainer *row = memnew(HBoxContainer);
	Label *label = memnew(Label);
	label->set_text(p_label);
	label->set_custom_minimum_size(Vector2(260, 0));
	row->add_child(label);
	p_list->add_child(row);
	return row;
}

void GameMenu::_option(VBoxContainer *p_list, const String &p_label, const PackedStringArray &p_items, const String &p_key) {
	OptionButton *option = memnew(OptionButton);
	for (const String &item : p_items) {
		option->add_item(item);
	}
	option->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	option->connect("item_selected", callable_mp(this, &GameMenu::_on_option).bind(p_key));
	make_row(p_list, p_label)->add_child(option);
	controls.insert(p_key, option);
}

void GameMenu::_toggle(VBoxContainer *p_list, const String &p_label, const String &p_key) {
	CheckButton *toggle = memnew(CheckButton);
	toggle->connect("toggled", callable_mp(this, &GameMenu::_on_toggle).bind(p_key));
	make_row(p_list, p_label)->add_child(toggle);
	controls.insert(p_key, toggle);
}

void GameMenu::_slider(VBoxContainer *p_list, const String &p_label, double p_min, double p_max, double p_step, const String &p_key) {
	HBoxContainer *row = make_row(p_list, p_label);
	HSlider *slider = memnew(HSlider);
	slider->set_min(p_min);
	slider->set_max(p_max);
	slider->set_step(p_step);
	slider->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	slider->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
	slider->connect("value_changed", callable_mp(this, &GameMenu::_on_slider).bind(p_key));
	row->add_child(slider);
	Label *value = memnew(Label);
	value->set_custom_minimum_size(Vector2(56, 0));
	value->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	row->add_child(value);
	controls.insert(p_key, slider);
	value_labels.insert(p_key, value);
}

// --- Syncing and applying ----------------------------------------------------------------

TypedArray<Node> GameMenu::_mirrors() const {
	CarController *car = car_ref.get();
	return car ? car->find_children("*", "CarMirror", true, false) : TypedArray<Node>();
}

void GameMenu::_refresh() {
	refreshing = true;
	CarController *car = car_ref.get();
	FPVCamera *camera = fpv_camera_ref.get();
	auto set_option = [this](const String &p_key, int p_index) {
		Object::cast_to<OptionButton>(controls[p_key])->select(p_index);
	};
	auto set_toggle = [this](const String &p_key, bool p_on) {
		Object::cast_to<CheckButton>(controls[p_key])->set_pressed_no_signal(p_on);
	};
	auto set_slider = [this](const String &p_key, double p_value, const String &p_text) {
		Object::cast_to<HSlider>(controls[p_key])->set_value_no_signal(p_value);
		value_labels[p_key]->set_text(p_text);
	};

	if (car) {
		set_option("drive_mode", car->get_drive_mode());
		set_toggle("abs", car->get_abs_enabled());
		set_toggle("traction_control", car->get_tc_enabled());
		set_toggle("stability_control", car->get_esc_enabled());
		set_option("gearbox", car->get_gearbox_mode());
		set_toggle("auto_clutch", car->get_auto_clutch());
		set_option("device", car->get_input_device());
		set_toggle("pedals_inverted", car->get_input().wheel_pedals_inverted);
	}
	if (camera) {
		set_slider("fov", camera->get_base_fov(), vformat(String::utf8("%d°"), int(camera->get_base_fov())));
		set_slider("head_movement", camera->get_head_movement() * 100.0, vformat("%d%%", int(Math::round(camera->get_head_movement() * 100.0))));
		set_slider("camera_shake", camera->get_camera_shake() * 100.0, vformat("%d%%", int(Math::round(camera->get_camera_shake() * 100.0))));
		set_toggle("look_to_apex", camera->get_look_to_apex() > 0.0);
	}
	for (const char *bus : { "Master", "Engine", "Effects" }) {
		const double volume = audio_buses::get_volume(bus) * 100.0;
		set_slider(String("volume_") + String(bus).to_lower(), volume, vformat("%d%%", int(Math::round(volume))));
	}
	if (Garage *garage = garage_ref.get()) {
		set_option("car", garage->get_selected());
	}
	if (Speedometer *speedometer = speedometer_ref.get()) {
		set_option("speedometer", speedometer->get_style());
		set_option("speed_unit", speedometer->get_mph() ? 1 : 0);
	}
	if (TimeOfDay *time_of_day = time_of_day_ref.get()) {
		set_option("time_of_day", time_of_day->get_time());
	}
	const TypedArray<Node> mirrors = _mirrors();
	if (!mirrors.is_empty()) {
		set_option("mirror_quality", Object::cast_to<CarMirror>(mirrors[0])->get_quality());
	}
	if (VirtualMirror *mirror = virtual_mirror_ref.get()) {
		set_toggle("virtual_mirror", mirror->is_visible());
	}
	if (Control *panel = info_panel_ref.get()) {
		set_toggle("info_panel", panel->is_visible());
	}
	if (Node3D *gizmos = gizmos_ref.get()) {
		set_toggle("gizmos", gizmos->is_visible());
	}
	refreshing = false;
}

void GameMenu::_on_option(int p_index, const String &p_key) {
	if (refreshing) {
		return;
	}
	CarController *car = car_ref.get();
	if (p_key == "car" && garage_ref.get()) {
		// The garage swaps the car and hands the new one to everyone (this menu too).
		garage_ref.get()->select(p_index);
		_refresh();
		return;
	}
	if (car && p_key == "drive_mode") {
		car->apply_drive_mode(CarController::DriveMode(p_index));
		car->save_settings();
		_refresh(); // the mode also changed the assists
	} else if (car && p_key == "gearbox") {
		car->set_gearbox_mode(Drivetrain::Mode(p_index));
		car->save_settings();
	} else if (car && p_key == "device") {
		car->set_input_device(CarInput::Device(p_index));
		car->save_settings();
	} else if (p_key == "speedometer" && speedometer_ref.get()) {
		speedometer_ref.get()->set_style(Speedometer::Style(p_index));
	} else if (p_key == "speed_unit" && speedometer_ref.get()) {
		speedometer_ref.get()->set_mph(p_index == 1);
	} else if (p_key == "time_of_day" && time_of_day_ref.get()) {
		time_of_day_ref.get()->set_time(TimeOfDay::Time(p_index));
	} else if (p_key == "mirror_quality") {
		const TypedArray<Node> mirrors = _mirrors();
		for (int i = 0; i < mirrors.size(); i++) {
			Object::cast_to<CarMirror>(mirrors[i])->set_quality(CarMirror::Quality(p_index));
		}
		settings::save("graphics", "mirror_quality", p_index);
	}
}

void GameMenu::_on_toggle(bool p_on, const String &p_key) {
	if (refreshing) {
		return;
	}
	CarController *car = car_ref.get();
	FPVCamera *camera = fpv_camera_ref.get();
	if (car && p_key == "abs") {
		car->set_abs_enabled(p_on);
	} else if (car && p_key == "traction_control") {
		car->set_tc_enabled(p_on);
	} else if (car && p_key == "stability_control") {
		car->set_esc_enabled(p_on);
	} else if (car && p_key == "auto_clutch") {
		car->set_auto_clutch(p_on);
	} else if (car && p_key == "pedals_inverted") {
		car->get_input().wheel_pedals_inverted = p_on;
	} else if (camera && p_key == "look_to_apex") {
		camera->set_look_to_apex(p_on ? 10.0 : 0.0);
		camera->save_settings();
	} else if (p_key == "virtual_mirror") {
		if (VirtualMirror *mirror = virtual_mirror_ref.get()) {
			mirror->call("_set_shown", p_on);
		}
		settings::save("hud", "virtual_mirror", p_on);
	} else if (p_key == "info_panel") {
		if (Control *panel = info_panel_ref.get()) {
			panel->set_visible(p_on);
		}
		settings::save("hud", "info_panel", p_on);
	} else if (p_key == "gizmos") {
		if (Node3D *gizmos = gizmos_ref.get()) {
			gizmos->set_visible(p_on);
		}
		settings::save("hud", "gizmos", p_on);
	}
	if (car) {
		car->save_settings();
	}
}

void GameMenu::_on_slider(double p_value, const String &p_key) {
	if (refreshing) {
		return;
	}
	if (p_key.begins_with("volume_")) {
		const String bus = p_key.trim_prefix("volume_");
		audio_buses::set_volume(bus.capitalize(), p_value / 100.0);
		settings::save("audio", bus, p_value / 100.0);
		value_labels[p_key]->set_text(vformat("%d%%", int(p_value)));
		return;
	}
	FPVCamera *camera = fpv_camera_ref.get();
	if (!camera) {
		return;
	}
	if (p_key == "fov") {
		camera->set_base_fov(p_value);
		value_labels[p_key]->set_text(vformat(String::utf8("%d°"), int(p_value)));
	} else if (p_key == "head_movement") {
		camera->set_head_movement(p_value / 100.0);
		value_labels[p_key]->set_text(vformat("%d%%", int(p_value)));
	} else if (p_key == "camera_shake") {
		camera->set_camera_shake(p_value / 100.0);
		value_labels[p_key]->set_text(vformat("%d%%", int(p_value)));
	}
	camera->save_settings();
}

void GameMenu::_on_resume() {
	close();
}

void GameMenu::_on_reset() {
	if (CarController *car = car_ref.get()) {
		car->reset_upright();
	}
	close();
}

void GameMenu::_on_quit() {
	get_tree()->quit();
}

void GameMenu::_bind_methods() {
	ClassDB::bind_method(D_METHOD("open"), &GameMenu::open);
	ClassDB::bind_method(D_METHOD("close"), &GameMenu::close);
	ClassDB::bind_method(D_METHOD("is_open"), &GameMenu::is_open);
	ClassDB::bind_method(D_METHOD("set_car", "car"), &GameMenu::set_car);
	ClassDB::bind_method(D_METHOD("get_car"), &GameMenu::get_car);
	ClassDB::bind_method(D_METHOD("set_fpv_camera", "camera"), &GameMenu::set_fpv_camera);
	ClassDB::bind_method(D_METHOD("get_fpv_camera"), &GameMenu::get_fpv_camera);
	ClassDB::bind_method(D_METHOD("set_info_panel", "panel"), &GameMenu::set_info_panel);
	ClassDB::bind_method(D_METHOD("get_info_panel"), &GameMenu::get_info_panel);
	ClassDB::bind_method(D_METHOD("set_gizmos", "gizmos"), &GameMenu::set_gizmos);
	ClassDB::bind_method(D_METHOD("get_gizmos"), &GameMenu::get_gizmos);
	ClassDB::bind_method(D_METHOD("set_virtual_mirror", "mirror"), &GameMenu::set_virtual_mirror);
	ClassDB::bind_method(D_METHOD("get_virtual_mirror"), &GameMenu::get_virtual_mirror);
	ClassDB::bind_method(D_METHOD("set_speedometer", "speedometer"), &GameMenu::set_speedometer);
	ClassDB::bind_method(D_METHOD("get_speedometer"), &GameMenu::get_speedometer);
	ClassDB::bind_method(D_METHOD("set_garage", "garage"), &GameMenu::set_garage);
	ClassDB::bind_method(D_METHOD("get_garage"), &GameMenu::get_garage);
	ClassDB::bind_method(D_METHOD("set_time_of_day", "time_of_day"), &GameMenu::set_time_of_day);
	ClassDB::bind_method(D_METHOD("get_time_of_day"), &GameMenu::get_time_of_day);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "car", PROPERTY_HINT_NODE_TYPE, "CarController"), "set_car", "get_car");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "fpv_camera", PROPERTY_HINT_NODE_TYPE, "FPVCamera"), "set_fpv_camera", "get_fpv_camera");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "info_panel", PROPERTY_HINT_NODE_TYPE, "Control"), "set_info_panel", "get_info_panel");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "gizmos", PROPERTY_HINT_NODE_TYPE, "Node3D"), "set_gizmos", "get_gizmos");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "virtual_mirror", PROPERTY_HINT_NODE_TYPE, "VirtualMirror"), "set_virtual_mirror", "get_virtual_mirror");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "speedometer", PROPERTY_HINT_NODE_TYPE, "Speedometer"), "set_speedometer", "get_speedometer");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "time_of_day", PROPERTY_HINT_NODE_TYPE, "TimeOfDay"), "set_time_of_day", "get_time_of_day");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "garage", PROPERTY_HINT_NODE_TYPE, "Garage"), "set_garage", "get_garage");
}
