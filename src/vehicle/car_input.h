#pragma once

#include <cstdint>

#include "vehicle/force_feedback.h"

// Phase 6 input layer: turns the keyboard, a gamepad or a steering wheel into clean driving
// values. The car physics reads only these, never devices directly, so adding a device never
// changes the physics.
//   Keyboard: keys are on/off, so steering and pedals ramp instead of jumping.
//   Gamepad:  analog sticks/triggers through a steering curve (fine control near centre), rumble.
//   Wheel:    raw axes 1:1 (no ramping, no speed-sensitive steering); pedal axes are read
//             directly from the first connected joypad, by axis number, optionally inverted.
// Buttons (shifting, handbrake, ...) come from the input actions for every device.
class CarInput {
public:
	enum Device {
		DEVICE_KEYBOARD,
		DEVICE_GAMEPAD,
		DEVICE_WHEEL,
	};

	struct State {
		double steer = 0.0; // -1 right .. +1 left
		bool steer_held = false; // hands on the wheel: a steer key / the stick is in use
		double throttle = 0.0; // 0..1
		double brake = 0.0;
		double clutch = 0.0; // 1 = pedal fully down
		bool handbrake = false;
		bool shift_up = false; // pressed this step
		bool shift_down = false;
		int select_gear = INT32_MIN; // H-pattern gear picked this step (-1 R, 0 N), INT32_MIN = none
		bool engine_toggle = false; // the key pressed this step
		bool key_held = false; // ... and still held (turning it to START)
		bool reset = false;
		bool teleport = false;
		// Body controls (pressed this step, except the horn which is held).
		bool lights = false;
		bool high_beam = false;
		bool indicator_left = false;
		bool indicator_right = false;
		bool hazards = false;
		bool horn = false;
		bool driver_window = false;
		bool passenger_window = false;
		bool bonnet = false;
		bool trunk = false;
		bool driver_door = false;
		bool push = false; // helpers pushing the car (held)
	};

	Device device = DEVICE_KEYBOARD;
	double gamepad_steer_curve = 1.5; // exponent: >1 = finer control near centre
	int wheel_steer_axis = 0;
	int wheel_throttle_axis = 2;
	int wheel_brake_axis = 3;
	int wheel_clutch_axis = 1;
	bool wheel_pedals_inverted = true; // many wheels report +1 released, -1 pressed

	// Reads the devices for this physics step. With p_enabled false (e.g. the fly camera is on)
	// everything returns to rest.
	void update(double p_delta, bool p_enabled);
	// Set by the car each step: pulling away (nearly stopped), when a key's clutch comes up slowly.
	bool pulling_away = false;
	const State &get_state() const { return state; }

	// Gamepad rumble, 0..1 each; refreshed every call, fades on its own if not called.
	void rumble(double p_weak, double p_strong);
	// Steering wheel force feedback, -1..+1 (+ = pulling the wheel left); only with the wheel.
	void force_feedback(double p_force);
	ForceFeedback &get_force_feedback() { return ffb; }

private:
	double _wheel_pedal(int p_axis) const;
	int _first_joypad() const;

	State state;
	int held_h_gear = INT32_MIN; // wheel H-shifters hold the button while in gear
	double rumble_cooldown = 0.0;
	ForceFeedback ffb;

	// Keyboard ramp speeds (units per second).
	static constexpr double STEER_SPEED = 3.0;
	static constexpr double STEER_RETURN_SPEED = 6.0;
	static constexpr double PEDAL_SPEED = 4.0;
	// A key can't feather the clutch: when pulling away with the throttle held (the right way),
	// letting go raises the pedal over about 0.6 s, so a keyboard or gamepad driver can move off.
	// Let go with no throttle and it snaps up (a dumped clutch): the engine stalls, as in a real
	// car. On the move it comes up quickly (gear changes).
	static constexpr double CLUTCH_RELEASE_SPEED = 1.6;
};
