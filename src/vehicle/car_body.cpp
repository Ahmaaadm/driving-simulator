#include "vehicle/car_body.h"

#include <godot_cpp/core/math.hpp>

using namespace godot;

namespace {
constexpr double WINDOW_DOWN_SECONDS = 2.8; // like the recorded window motor
constexpr double WINDOW_UP_SECONDS = 3.5;
constexpr double LID_SECONDS = 1.1; // bonnet / trunk lifted or closed by hand
constexpr double LID_MAX_SPEED = 1.5; // m/s: above this the bonnet and trunk stay shut
constexpr double CANCEL_TURN = 0.35; // steering that counts as "turned" for the indicator
constexpr double CANCEL_BACK = 0.12; // ... and back to straight, which cancels it
} // namespace

void CarBody::update(double p_delta, const CarInput::State &p_controls, const Inputs &p_inputs) {
	refusal_time -= p_delta;
	if (refusal_time <= 0.0) {
		refusal = "";
	}

	// Lights.
	if (p_controls.lights) {
		headlights = !headlights;
	}
	if (p_controls.high_beam) {
		high_beam = !high_beam;
		headlights = headlights || high_beam;
	}
	brake_lights = p_inputs.ignition && p_inputs.brake > 0.05;
	reverse_lights = p_inputs.ignition && p_inputs.reverse_gear;

	// Indicators: press the same side again to cancel; hazards on their own button.
	if (p_controls.indicator_left) {
		indicator = indicator == 1 ? 0 : 1;
		turned = false;
	}
	if (p_controls.indicator_right) {
		indicator = indicator == -1 ? 0 : -1;
		turned = false;
	}
	if (p_controls.hazards) {
		hazards = !hazards;
	}
	if (indicator != 0) {
		// Self-cancelling: once the wheel has turned the indicated way and comes back.
		const double toward = p_inputs.steer * indicator;
		if (toward > CANCEL_TURN) {
			turned = true;
		} else if (turned && toward < CANCEL_BACK) {
			indicator = 0;
		}
	}
	const bool blinking = hazards || (indicator != 0 && p_inputs.ignition);
	blink_time = blinking ? blink_time + p_delta : 0.0;

	horn = p_controls.horn;

	// Openings.
	if (p_controls.driver_window) {
		_toggle_opening(OPENING_DRIVER_WINDOW, p_inputs);
	}
	if (p_controls.passenger_window) {
		_toggle_opening(OPENING_PASSENGER_WINDOW, p_inputs);
	}
	if (p_controls.bonnet) {
		_toggle_opening(OPENING_BONNET, p_inputs);
	}
	if (p_controls.trunk) {
		_toggle_opening(OPENING_TRUNK, p_inputs);
	}
	if (p_controls.driver_door) {
		_toggle_opening(OPENING_DRIVER_DOOR, p_inputs);
	}
	for (int i = 0; i < OPENING_COUNT; i++) {
		const bool window = i == OPENING_DRIVER_WINDOW || i == OPENING_PASSENGER_WINDOW;
		if (window && !p_inputs.ignition) {
			continue; // the motor has no power: the glass stops where it is
		}
		const double seconds = window ? (open[i] ? WINDOW_DOWN_SECONDS : WINDOW_UP_SECONDS) : LID_SECONDS;
		position[i] = Math::move_toward(position[i], open[i] ? 1.0 : 0.0, p_delta / seconds);
	}
}

void CarBody::_toggle_opening(Opening p_opening, const Inputs &p_inputs) {
	const bool window = p_opening == OPENING_DRIVER_WINDOW || p_opening == OPENING_PASSENGER_WINDOW;
	if (window && !p_inputs.ignition) {
		refusal = "Windows need the ignition on (press I)";
		refusal_time = 2.0;
		return;
	}
	if (!window && !open[p_opening] && p_inputs.speed > LID_MAX_SPEED) {
		refusal = p_opening == OPENING_BONNET ? "Stop the car to open the bonnet" : (p_opening == OPENING_TRUNK ? "Stop the car to open the trunk" : "Stop the car to open the door");
		refusal_time = 2.0;
		return;
	}
	open[p_opening] = !open[p_opening];
}

bool CarBody::is_indicator_lit(bool p_left) const {
	if (!(p_left ? is_indicating_left() : is_indicating_right()) || blink_time <= 0.0) {
		return false;
	}
	return Math::fmod(blink_time, BLINK_PERIOD) < BLINK_PERIOD * 0.5;
}
