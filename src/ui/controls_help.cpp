#include "ui/controls_help.h"

#include <godot_cpp/classes/grid_container.hpp>
#include <godot_cpp/classes/input_event_joypad_button.hpp>
#include <godot_cpp/classes/input_event_joypad_motion.hpp>
#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/classes/input_event_mouse_button.hpp>
#include <godot_cpp/classes/input_map.hpp>
#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/panel_container.hpp>

#include "ui/menu_style.h"

using namespace godot;

namespace controls_help {
namespace {

struct Entry {
	const char *actions; // space-separated: their keys are listed together
	const char *what;
};
struct Group {
	const char *title;
	const Entry *entries;
	int count;
};

const Entry DRIVING[] = {
	{ "throttle", "Accelerate" },
	{ "brake", "Brake" },
	{ "steer_left steer_right", "Steer left / right" },
	{ "handbrake", "Handbrake" },
	{ "clutch", "Clutch (with the automatic clutch off)" },
	{ "push_car", "Push the car (bump start)" },
};
const Entry GEARS[] = {
	{ "engine_toggle", "Key: ignition on / off; hold to start" },
	{ "shift_up shift_down", "Shift up / down (automatic: selector toward D / toward R: R - N - D)" },
	{ "gear_1 gear_2 gear_3 gear_4 gear_5 gear_6", "Automatic: hold that gear in D (for hills)" },
	{ "drive_mode", "Driving mode: automatic / manual (E / Q) with your clutch / manual with the automatic clutch (stopped)" },
	{ "gear_reverse", "Automatic: R" },
	{ "gear_neutral", "Neutral" },
};
const Entry LIGHTS[] = {
	{ "lights", "Headlights" },
	{ "high_beam", "High beam" },
	{ "indicator_left indicator_right", "Indicators left / right" },
	{ "hazards", "Hazard lights" },
	{ "horn", "Horn" },
	{ "wipers", "Wipers (off / intermittent / normal / fast)" },
};
const Entry BODY[] = {
	{ "driver_window passenger_window", "Driver's / passenger's window" },
	{ "driver_door", "Driver's door" },
	{ "bonnet trunk", "Bonnet / boot" },
};
const Entry VIEW[] = {
	{ "change_view", "Cockpit / chase camera" },
	{ "look_back", "Look back" },
	{ "look_left look_right", "Look left / right" },
	{ "seat_up seat_down", "Seat up / down" },
	{ "seat_forward seat_back", "Seat forward / back" },
	{ "fov_up fov_down", "Field of view wider / narrower" },
	{ "toggle_steering_wheel", "Hide the steering wheel" },
	{ "mirror_adjust", "Adjust the mirrors (then the mouse or numpad 8/4/6/2)" },
	{ "mirror_quality", "Mirror quality" },
	{ "virtual_mirror", "On-screen rear mirror" },
	{ "toggle_camera", "Free camera (fly around)" },
};
const Entry RADIO[] = {
	{ "radio_power", "Radio on / off" },
	{ "radio_previous radio_next", "Previous / next song" },
	{ "radio_volume_down radio_volume_up", "Radio volume down / up" },
	{ "radio_focus", "Look at the radio up close" },
};
const Entry GAME[] = {
	{ "pause_menu", "Pause menu" },
	{ "car_details", "Car details and condition" },
	{ "car_tips", "Show this car's tips again" },
	{ "toggle_speedometer", "Speedometer style" },
	{ "toggle_minimap", "Mini map" },
	{ "toggle_debug", "Physics gizmos" },
	{ "reset_car", "Reset (put the car back on its wheels)" },
	{ "teleport_start", "Recover to the start (towed, repaired, refuelled)" },
};

#define GROUP(m_title, m_entries) { m_title, m_entries, int(sizeof(m_entries) / sizeof(m_entries[0])) }
const Group GROUPS[] = {
	GROUP("Driving", DRIVING),
	GROUP("Gears and engine", GEARS),
	GROUP("Lights and signals", LIGHTS),
	GROUP("The car's body", BODY),
	GROUP("Views", VIEW),
	GROUP("Radio", RADIO),
	GROUP("The game", GAME),
};

String key_name(const Ref<InputEventKey> &p_key) {
	// The key's name on this keyboard layout (physical position), shortened a little.
	String name = p_key->get_physical_keycode() != KEY_NONE ? p_key->as_text_physical_keycode() : p_key->as_text_keycode();
	name = name.replace(" (Physical)", "");
	static const char *long_names[][2] = { { "PageUp", "PgUp" }, { "PageDown", "PgDn" }, { "Escape", "Esc" }, { "BracketLeft", "[" }, { "BracketRight", "]" },
		{ "Semicolon", ";" }, { "Apostrophe", "'" }, { "Comma", "," }, { "Period", "." }, { "Slash", "/" }, { "Equal", "=" }, { "Minus", "-" } };
	for (const auto &pair : long_names) {
		if (name == pair[0]) {
			return pair[1];
		}
	}
	return name;
}

// Xbox-style names (the usual labels on PC pads).
String pad_button_name(JoyButton p_button) {
	switch (p_button) {
		case JOY_BUTTON_A: return "A";
		case JOY_BUTTON_B: return "B";
		case JOY_BUTTON_X: return "X";
		case JOY_BUTTON_Y: return "Y";
		case JOY_BUTTON_LEFT_SHOULDER: return "LB";
		case JOY_BUTTON_RIGHT_SHOULDER: return "RB";
		case JOY_BUTTON_BACK: return "View";
		case JOY_BUTTON_START: return "Menu";
		case JOY_BUTTON_LEFT_STICK: return String::utf8("Left stick click");
		case JOY_BUTTON_RIGHT_STICK: return String::utf8("Right stick click");
		case JOY_BUTTON_DPAD_UP: return String::utf8("D-pad ↑");
		case JOY_BUTTON_DPAD_DOWN: return String::utf8("D-pad ↓");
		case JOY_BUTTON_DPAD_LEFT: return String::utf8("D-pad ←");
		case JOY_BUTTON_DPAD_RIGHT: return String::utf8("D-pad →");
		default: return String();
	}
}

String pad_axis_name(JoyAxis p_axis, double p_value) {
	switch (p_axis) {
		case JOY_AXIS_TRIGGER_LEFT: return "LT";
		case JOY_AXIS_TRIGGER_RIGHT: return "RT";
		case JOY_AXIS_LEFT_X: return p_value < 0.0 ? String::utf8("Left stick ←") : String::utf8("Left stick →");
		case JOY_AXIS_LEFT_Y: return p_value < 0.0 ? String::utf8("Left stick ↑") : String::utf8("Left stick ↓");
		case JOY_AXIS_RIGHT_X: return p_value < 0.0 ? String::utf8("Right stick ←") : String::utf8("Right stick →");
		case JOY_AXIS_RIGHT_Y: return p_value < 0.0 ? String::utf8("Right stick ↑") : String::utf8("Right stick ↓");
		default: return String();
	}
}

} // namespace

void build(VBoxContainer *p_list) {
	InputMap *map = InputMap::get_singleton();
	for (const Group &group : GROUPS) {
		Label *heading = memnew(Label);
		heading->set_text(String(group.title).to_upper());
		heading->add_theme_font_size_override("font_size", 13);
		heading->add_theme_color_override("font_color", MENU_ACCENT);
		p_list->add_child(heading);
		PanelContainer *card = memnew(PanelContainer);
		card->add_theme_stylebox_override("panel", flat(Color(1, 1, 1, 0.035), 8, 10));
		p_list->add_child(card);
		GridContainer *grid = memnew(GridContainer);
		grid->set_columns(3);
		grid->add_theme_constant_override("h_separation", 18);
		grid->add_theme_constant_override("v_separation", 5);
		card->add_child(grid);
		for (int i = 0; i < group.count; i++) {
			const Entry &entry = group.entries[i];
			PackedStringArray keys, pads;
			for (const String &action : String(entry.actions).split(" ", false)) {
				if (!map->has_action(action)) {
					continue;
				}
				const TypedArray<InputEvent> events = map->action_get_events(action);
				for (int e = 0; e < events.size(); e++) {
					const Ref<InputEventKey> key = events[e];
					const Ref<InputEventJoypadButton> button = events[e];
					const Ref<InputEventMouseButton> mouse = events[e];
					if (key.is_valid()) {
						const String name = key_name(key);
						if (!keys.has(name)) {
							keys.push_back(name);
						}
					} else if (button.is_valid()) {
						const String name = pad_button_name(button->get_button_index());
						if (!name.is_empty() && !pads.has(name)) {
							pads.push_back(name);
						}
					} else if (const Ref<InputEventJoypadMotion> motion = events[e]; motion.is_valid()) {
						const String name = pad_axis_name(motion->get_axis(), motion->get_axis_value());
						if (!name.is_empty() && !pads.has(name)) {
							pads.push_back(name);
						}
					} else if (mouse.is_valid()) {
						const String name = mouse->as_text();
						if (!keys.has(name)) {
							keys.push_back(name);
						}
					}
				}
			}
			Label *key_label = memnew(Label);
			key_label->set_text(String::utf8(" · ").join(keys));
			key_label->add_theme_color_override("font_color", MENU_ACCENT);
			key_label->set_custom_minimum_size(Vector2(150, 0));
			grid->add_child(key_label);
			Label *what = memnew(Label);
			what->set_text(String::utf8(entry.what));
			what->set_h_size_flags(Control::SIZE_EXPAND_FILL);
			grid->add_child(what);
			Label *pad = memnew(Label);
			pad->set_text(pads.is_empty() ? String() : String::utf8("Pad: ") + String::utf8(" · ").join(pads));
			pad->add_theme_color_override("font_color", MENU_DIM);
			pad->add_theme_font_size_override("font_size", 13);
			grid->add_child(pad);
		}
	}
	Label *more = memnew(Label);
	more->set_text(String::utf8("Also: F11 full screen  ·  mouse to look round in the cockpit  ·  parking course: Enter next level, Backspace retry."));
	more->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	more->add_theme_color_override("font_color", MENU_DIM);
	more->add_theme_font_size_override("font_size", 13);
	p_list->add_child(more);
}

String keys_for(const String &p_actions) {
	PackedStringArray keys;
	InputMap *map = InputMap::get_singleton();
	for (const String &action : p_actions.split(" ", false)) {
		if (!map->has_action(action)) {
			continue;
		}
		const TypedArray<InputEvent> events = map->action_get_events(action);
		for (int e = 0; e < events.size(); e++) {
			const Ref<InputEventKey> key = events[e];
			if (key.is_valid()) {
				keys.push_back(key_name(key));
				break; // the first key of each action
			}
		}
	}
	return String::utf8(" / ").join(keys);
}

} // namespace controls_help
