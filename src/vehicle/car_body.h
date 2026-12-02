#pragma once

#include "vehicle/car_input.h"

// The car's body controls (plain C++, owned by CarController, like Drivetrain): lights,
// indicators, horn, electric windows, bonnet and trunk. It only keeps the state; cockpit and
// body components (CarLight, CarOpening), CarAudio and the HUD read it.
//   Lights:      off / on (dipped), high beam on top. Tail lights follow the headlights; brake
//                and reverse lights need the ignition.
//   Indicators:  left / right blink 75 times a minute with the ignition on and cancel
//                themselves once the steering wheel comes back after the turn, like a real
//                stalk. Hazards blink both sides even with the ignition off.
//   Windows:     electric, need the ignition: one press runs the glass all the way down or up
//                (press again to reverse it).
//   Bonnet/trunk/driver's door: open only below walking speed.
class CarBody {
public:
	enum Opening {
		OPENING_DRIVER_WINDOW,
		OPENING_PASSENGER_WINDOW,
		OPENING_BONNET,
		OPENING_TRUNK,
		OPENING_DRIVER_DOOR,
		OPENING_COUNT,
	};

	struct Inputs {
		bool ignition = false;
		double steer = 0.0; // -1 right .. +1 left
		double brake = 0.0;
		bool reverse_gear = false;
		double speed = 0.0; // m/s
	};

	void update(double p_delta, const CarInput::State &p_controls, const Inputs &p_inputs);

	bool are_headlights_on() const { return headlights; }
	bool is_high_beam_on() const { return headlights && high_beam; }
	bool are_brake_lights_on() const { return brake_lights; }
	bool are_reverse_lights_on() const { return reverse_lights; }
	bool is_indicating_left() const { return hazards || indicator == 1; }
	bool is_indicating_right() const { return hazards || indicator == -1; }
	bool are_hazards_on() const { return hazards; }
	bool is_indicator_lit(bool p_left) const; // blinking: true while the bulb is on
	bool is_horn_on() const { return horn; }
	double get_opening(Opening p_opening) const { return position[p_opening]; } // 0 closed .. 1 open
	bool is_opening_moving(Opening p_opening) const { return position[p_opening] != (open[p_opening] ? 1.0 : 0.0); }
	bool is_opening_wanted_open(Opening p_opening) const { return open[p_opening]; }
	// Why the last request was refused (for the on-screen hint), empty if none.
	const char *get_refusal() const { return refusal; }

	static constexpr double BLINK_PERIOD = 0.8; // s: 75 flashes a minute

private:
	void _toggle_opening(Opening p_opening, const Inputs &p_inputs);

	bool headlights = false;
	bool high_beam = false;
	bool brake_lights = false;
	bool reverse_lights = false;
	int indicator = 0; // 1 left, -1 right, 0 off
	bool hazards = false;
	double blink_time = 0.0;
	bool turned = false; // the wheel has been turned the indicated way since the indicator went on
	bool horn = false;
	bool open[OPENING_COUNT] = {};
	double position[OPENING_COUNT] = {};
	const char *refusal = "";
	double refusal_time = 0.0;
};
