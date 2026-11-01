#pragma once

#include <godot_cpp/variant/packed_float64_array.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>

// Engine, clutch and gearbox (Phase 7, simple version). Plain C++: CarController owns one,
// feeds it the pedals and wheel speed every physics step, and gets back the drive force.
//
// Engine: torque from a curve (rpm -> N·m), rev limiter at the redline, engine braking off
// throttle, an idle speed, a starter motor that cranks while the key is held at START (it
// catches after CRANK_SECONDS), and stalling (only when the player works the clutch).
// Gearbox: automatic (selector N / D: N key, then E or a gear key for Drive), manual
// sequential (shift up/down) or H-pattern (pick a gear directly, clutch needed unless
// auto-clutch is on). Gear -1 = reverse, 0 = neutral.
class Drivetrain {
public:
	enum Mode {
		MODE_AUTOMATIC,
		MODE_SEQUENTIAL,
		MODE_H_PATTERN,
	};

	struct Controls {
		double throttle = 0.0; // 0..1
		double clutch = 0.0; // 0..1, 1 = pedal fully down (disengaged)
		bool shift_up = false; // pressed this step
		bool shift_down = false;
		int select_gear = INT32_MIN; // H-pattern: gear picked this step, INT32_MIN = none
		bool want_reverse = false; // automatic: the car wants to back up
	};

	// Spec (per car).
	godot::PackedFloat64Array gear_ratios = { 3.6, 2.1, 1.4, 1.0, 0.8 };
	double reverse_ratio = 3.4;
	double final_drive = 3.9;
	double efficiency = 0.85;
	double idle_rpm = 800.0;
	// Cold start: when the engine catches, the idle flares to warmup_rpm and settles back to
	// idle_rpm over warmup_seconds (the ECU's fast idle while the engine warms up).
	double warmup_rpm = 2000.0;
	double warmup_seconds = 6.0;
	double redline_rpm = 6500.0;
	// rpm -> N·m, points sorted by rpm. Default: the doc's family car, 200 N·m at 4,000.
	godot::PackedVector2Array torque_curve = { godot::Vector2(1000, 130), godot::Vector2(4000, 200), godot::Vector2(6500, 160) };
	double shift_time = 0.25; // s, drive cut while the clutch is out

	// Settings.
	Mode mode = MODE_AUTOMATIC;
	bool auto_clutch = true;
	double torque_scale = 1.0; // drive modes: > 1 for a livelier engine
	bool sport_shifting = false; // automatic holds gears longer

	// Returns the total drive force at the driven wheels' contact patches (N, + = forward).
	// p_wheel_rpm: signed rpm of the driven wheels (+ = rolling forward).
	double update(double p_delta, const Controls &p_controls, double p_wheel_rpm, double p_wheel_radius);

	// Changes gearbox type: an H-pattern starts in neutral, the others keep driving in gear.
	void set_mode(Mode p_mode);
	// Back to the starting gear (respawn): neutral for the H-pattern, first otherwise.
	void reset_gear();
	// Neutral in every mode (the automatic's selector goes to N): parked with the engine off.
	void select_neutral();
	// The starter motor: turns the engine while on; it catches after CRANK_SECONDS of cranking.
	void set_starter(bool p_on);
	void stop_engine();
	void set_running(bool p_running); // instant, no crank (tests, respawn)

	bool is_running() const { return running; }
	bool is_cranking() const { return starter && !running; }
	bool is_in_neutral() const { return gear == 0 && shift_timer <= 0.0; }
	bool is_selector_neutral() const { return mode == MODE_AUTOMATIC && auto_neutral; }
	bool is_stalled() const { return stalled; }
	bool is_shifting() const { return shift_timer > 0.0; }
	double get_rpm() const { return rpm; }
	double get_idle_target() const; // idle right now (raised while warming up)
	int get_gear() const { return gear; }
	int get_gear_count() const { return gear_ratios.size(); }
	double get_clutch_engagement() const { return engagement; } // 0 = open, 1 = locked
	// 0..1: how hard the drivetrain is shuddering, from pulling away in a high gear (clutch
	// judder) or lugging the engine at very low revs under throttle.
	double get_judder() const { return judder; }
	double torque_at(double p_rpm) const;

private:
	void _change_gear(int p_gear, bool p_needs_clutch_check, double p_clutch);
	void _automatic_shift(double p_throttle, double p_wheel_rpm);
	double _ratio(int p_gear) const;

	bool running = false;
	bool stalled = false;
	bool starter = false;
	double crank_time = 0.0; // s the starter has been turning the engine
	double warmup_time = -1.0; // s since the engine caught, -1 = warm
	bool auto_neutral = false; // automatic: selector in N
	double rpm = 0.0;
	int gear = 1;
	int pending_gear = 1; // gear being engaged during a shift
	double shift_timer = 0.0;
	double engagement = 1.0;
	double judder = 0.0;
};
