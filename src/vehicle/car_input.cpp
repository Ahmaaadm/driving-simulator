#include "vehicle/car_input.h"

#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/core/math.hpp>

using namespace godot;

namespace {
// H-pattern gear actions, in the order of the gears they select.
const char *GEAR_ACTIONS[] = { "gear_reverse", "gear_neutral", "gear_1", "gear_2", "gear_3", "gear_4", "gear_5", "gear_6" };
constexpr int FIRST_GEAR_VALUE = -1; // GEAR_ACTIONS[0] is reverse
} // namespace

int CarInput::_first_joypad() const {
	const TypedArray<int> pads = Input::get_singleton()->get_connected_joypads();
	return pads.is_empty() ? -1 : int(pads[0]);
}

double CarInput::_wheel_pedal(int p_axis) const {
	const int pad = _first_joypad();
	if (pad < 0 || p_axis < 0) {
		return 0.0;
	}
	const double raw = Input::get_singleton()->get_joy_axis(pad, JoyAxis(p_axis));
	return Math::clamp(wheel_pedals_inverted ? (1.0 - raw) * 0.5 : (raw + 1.0) * 0.5, 0.0, 1.0);
}

void CarInput::update(double p_delta, bool p_enabled) {
	Input *input = Input::get_singleton();

	double steer_target = 0.0;
	double throttle_target = 0.0;
	double brake_target = 0.0;
	double clutch_target = 0.0;
	state.handbrake = false;
	state.shift_up = false;
	state.shift_down = false;
	state.select_gear = INT32_MIN;
	state.engine_toggle = false;
	state.key_held = false;
	state.reset = false;
	state.teleport = false;
	state.lights = state.high_beam = state.indicator_left = state.indicator_right = state.hazards = false;
	state.horn = state.driver_window = state.passenger_window = state.bonnet = state.trunk = state.driver_door = state.push = false;

	if (p_enabled) {
		steer_target = input->get_axis("steer_right", "steer_left");
		throttle_target = input->get_action_strength("throttle");
		brake_target = input->get_action_strength("brake");
		clutch_target = input->get_action_strength("clutch");

		if (device == DEVICE_GAMEPAD) {
			steer_target = Math::sign(steer_target) * Math::pow(Math::abs(steer_target), gamepad_steer_curve);
		} else if (device == DEVICE_WHEEL && _first_joypad() >= 0) {
			// Wheel left is a negative axis; our steer is + for left.
			steer_target = -input->get_joy_axis(_first_joypad(), JoyAxis(wheel_steer_axis));
			throttle_target = Math::max(throttle_target, _wheel_pedal(wheel_throttle_axis));
			brake_target = Math::max(brake_target, _wheel_pedal(wheel_brake_axis));
			clutch_target = Math::max(clutch_target, _wheel_pedal(wheel_clutch_axis));
		}

		state.handbrake = input->is_action_pressed("handbrake");
		state.shift_up = input->is_action_just_pressed("shift_up");
		state.shift_down = input->is_action_just_pressed("shift_down");
		state.engine_toggle = input->is_action_just_pressed("engine_toggle");
		state.key_held = input->is_action_pressed("engine_toggle");
		state.reset = input->is_action_just_pressed("reset_car");
		state.teleport = input->is_action_just_pressed("teleport_start");
		state.lights = input->is_action_just_pressed("lights");
		state.high_beam = input->is_action_just_pressed("high_beam");
		state.indicator_left = input->is_action_just_pressed("indicator_left");
		state.indicator_right = input->is_action_just_pressed("indicator_right");
		state.hazards = input->is_action_just_pressed("hazards");
		state.horn = input->is_action_pressed("horn");
		state.driver_window = input->is_action_just_pressed("driver_window");
		state.passenger_window = input->is_action_just_pressed("passenger_window");
		state.bonnet = input->is_action_just_pressed("bonnet");
		state.trunk = input->is_action_just_pressed("trunk");
		state.driver_door = input->is_action_just_pressed("driver_door");
		state.push = input->is_action_pressed("push_car");

		for (int i = 0; i < int(sizeof(GEAR_ACTIONS) / sizeof(GEAR_ACTIONS[0])); i++) {
			if (input->is_action_just_pressed(GEAR_ACTIONS[i])) {
				state.select_gear = FIRST_GEAR_VALUE + i;
				held_h_gear = state.select_gear;
			} else if (device == DEVICE_WHEEL && held_h_gear == FIRST_GEAR_VALUE + i && input->is_action_just_released(GEAR_ACTIONS[i])) {
				// A wheel's H-shifter releases its button when the lever leaves the gear.
				state.select_gear = 0;
				held_h_gear = INT32_MIN;
			}
		}
	}

	state.steer_held = Math::abs(steer_target) > 0.05;
	if (device == DEVICE_KEYBOARD) {
		// Keys are on/off: ramp, and return the steering to centre faster than it turns in.
		const bool returning = Math::abs(steer_target) < Math::abs(state.steer) || steer_target * state.steer < 0.0;
		state.steer = Math::move_toward(state.steer, steer_target, (returning ? STEER_RETURN_SPEED : STEER_SPEED) * p_delta);
		state.throttle = Math::move_toward(state.throttle, throttle_target, PEDAL_SPEED * p_delta);
		state.brake = Math::move_toward(state.brake, brake_target, PEDAL_SPEED * p_delta);
		state.clutch = Math::move_toward(state.clutch, clutch_target, (clutch_target < state.clutch && pulling_away && throttle_target > 0.2 ? CLUTCH_RELEASE_SPEED : PEDAL_SPEED) * p_delta);
	} else {
		state.steer = Math::clamp(steer_target, -1.0, 1.0);
		state.throttle = throttle_target;
		state.brake = brake_target;
		// A gamepad's clutch is a button too: it rises over a second when let go. A wheel's
		// clutch pedal is the player's own foot.
		state.clutch = device == DEVICE_WHEEL ? clutch_target : Math::move_toward(state.clutch, clutch_target, (clutch_target < state.clutch && pulling_away && throttle_target > 0.2 ? CLUTCH_RELEASE_SPEED : PEDAL_SPEED) * p_delta);
	}

	rumble_cooldown -= p_delta;
}

void CarInput::rumble(double p_weak, double p_strong) {
	if (device != DEVICE_GAMEPAD || rumble_cooldown > 0.0) {
		return;
	}
	const int pad = _first_joypad();
	if (pad < 0) {
		return;
	}
	rumble_cooldown = 0.05;
	if (p_weak > 0.02 || p_strong > 0.02) {
		Input::get_singleton()->start_joy_vibration(pad, Math::clamp(p_weak, 0.0, 1.0), Math::clamp(p_strong, 0.0, 1.0), 0.1);
	}
}

void CarInput::force_feedback(double p_force) {
	if (device != DEVICE_WHEEL) {
		ffb.close();
		return;
	}
	ffb.set_force(p_force);
}
