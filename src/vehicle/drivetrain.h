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
// (shift up / down with E / Q); it needs the clutch pedal to change gear and pull away unless
// the automatic clutch is on. Gear -1 = reverse, 0 = neutral.
class Drivetrain {
public:
	enum Mode {
		MODE_AUTOMATIC,
		MODE_SEQUENTIAL,
	};

	struct Controls {
		double throttle = 0.0; // 0..1
		double clutch = 0.0; // 0..1, 1 = pedal fully down (disengaged)
		bool shift_up = false; // pressed this step
		bool shift_down = false;
		int select_gear = INT32_MIN; // a gear picked this step (automatic: hold it; 0 = neutral), INT32_MIN = none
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
	// Diesel: an idle governor adds fuel to hold idle under load, so in 1st (even 2nd) the
	// vehicle creeps off with the clutch let out and no throttle instead of stalling; it only
	// stalls when lugged for a while in a tall gear.
	bool diesel = false;
	// Turbo: s for the boost to build. Without boost the engine gives NA_TORQUE of its torque.
	double turbo_lag = 0.0;
	// How fast the engine revs freely (rpm/s): a light petrol engine flicks up, a big diesel's
	// heavy flywheel winds up slowly. It falls at up to REV_DOWN_RATE.
	double rev_rate = 9000.0;
	// Engine braking multiplier (a big diesel holds a heavy vehicle back harder). It also
	// scales the compression drag of an engine turned over without running.
	double engine_brake = 1.0;
	// Rotating inertia of crank and flywheel (kg m^2): how hard the engine is to spin up when
	// the wheels turn it through the clutch (bump starting).
	double engine_inertia = 0.18;

	// Automatic gearbox: a torque converter. It slips (the engine can rev to its stall speed
	// against stopped wheels, multiplying torque up to CONVERTER_TORQUE_RATIO), makes the car creep
	// in gear at idle, and locks up in the higher gears when cruising.
	double converter_stall_rpm = 2400.0;

	// Set by the car every step: the key at ON (combustion possible), and how strongly the
	// battery turns the starter (1 = healthy; below STRONG_CRANK it can't reach firing speed).
	bool ignition = true;
	double starter_strength = 1.0;
	bool spark = true; // enough battery left for the ignition (a petrol engine needs it to fire)
	double fuel_supply = 1.0; // 0..1: the pump picking up fuel (0 = tank empty, sloshing away from the pickup)
	double engine_temp = 90.0; // °C coolant: a cold engine is lazier and rougher
	bool damage_enabled = true; // over-revving and clutch abuse do lasting harm

	// Settings.
	Mode mode = MODE_AUTOMATIC;
	bool auto_clutch = false; // the player works the clutch (an assist in the settings)
	double torque_scale = 1.0; // drive modes: > 1 for a livelier engine
	bool sport_shifting = false; // automatic holds gears longer

	// Returns the total drive force at the driven wheels' contact patches (N, + = forward).
	// p_wheel_rpm: signed rpm of the driven wheels (+ = rolling forward).
	double update(double p_delta, const Controls &p_controls, double p_wheel_rpm, double p_wheel_radius);

	// Changes gearbox type: the manual with the player's clutch starts in neutral.
	void set_mode(Mode p_mode);
	// Back to the starting gear (respawn): neutral with the player's clutch, first otherwise.
	void reset_gear();
	// Neutral in every mode (the automatic's selector goes to N): parked with the engine off.
	void select_neutral();
	// The starter motor: turns the engine while on; it catches after CRANK_SECONDS of cranking.
	void set_starter(bool p_on);
	void stop_engine();
	void set_running(bool p_running); // instant, no crank (tests, respawn)

	bool is_running() const { return running; }
	bool is_cranking() const { return starter && !running; }
	// The starter is turning but too slowly to fire (weak battery).
	bool is_cranking_weak() const { return is_cranking() && starter_strength < STRONG_CRANK; }
	// Not running but turned by the wheels through the clutch (bump starting, or rolling in
	// gear with the engine off).
	bool is_motoring() const { return motoring; }
	double get_catch_rpm() const;
	static constexpr double STRONG_CRANK = 0.85;
	bool is_in_neutral() const { return gear == 0 && shift_timer <= 0.0; }
	bool is_selector_neutral() const { return mode == MODE_AUTOMATIC && auto_neutral; }
	// The automatic's selector in N (true) or a drive position (D or R, by Controls.want_reverse).
	void set_selector_neutral(bool p_neutral) {
		auto_neutral = p_neutral;
		auto_limit = 0;
	}
	// Automatic: the highest gear the selector allows (the 4 / 3 / 2 / 1 positions, or Touch
	// Shift's - / + in D); 0 = D, every gear. E raises it back toward D, Q lowers it.
	int get_auto_limit() const { return auto_limit; }
	void set_auto_limit(int p_limit) { auto_limit = godot::Math::clamp(p_limit, 0, int(gear_ratios.size()) - 1); }
	int get_limit_change() const { return limit_change; } // +1 / -1 the step it just took, for the lever's nudge
	bool is_stalled() const { return stalled; }
	bool is_shifting() const { return shift_timer > 0.0; }
	// A gear was refused just now because the clutch pedal wasn't down (manual clutch).
	bool is_clutch_refused() const { return clutch_refused > 0.0; }
	double get_rpm() const { return rpm; }
	double get_idle_target() const; // idle right now (raised while warming up)
	int get_gear() const { return gear; }
	int get_gear_count() const { return gear_ratios.size(); }
	double get_clutch_engagement() const { return engagement; } // 0 = open, 1 = locked
	double get_boost() const { return boost; } // turbo boost 0..1
	// The engine's inertia as the driven wheels feel it through the gears (kg m², all of them
	// together): the flywheel times the overall ratio squared, as far as the clutch passes it.
	double get_driveline_inertia() const;
	double get_engine_torque() const { return engine_torque_out; } // N·m the engine made last step
	// Engine torque derating (overheating protection): 1 = full power.
	double power_limit = 1.0;
	double get_clutch_slip() const { return clutch_slip; } // auto-clutch: 0 = closed .. 1 = slipping fully (pulling away)
	// 0..1: how hard the drivetrain is shuddering, from pulling away in a high gear (clutch
	// judder) or lugging the engine at very low revs under throttle.
	double get_judder() const { return judder; }
	double torque_at(double p_rpm) const;
	double peak_torque() const;

	// --- Wear, damage and the rest of the engine's life.
	// Litres of fuel per second right now (from the power made and the engine's own friction).
	double get_fuel_rate() const { return fuel_rate; }
	bool is_out_of_fuel() const { return starved; } // died (or won't catch) for want of fuel
	// 0 = healthy .. 1 = wrecked: over-revving bends valves (power loss, knocking); at 1 it seizes.
	double get_engine_damage() const { return engine_damage; }
	void set_engine_damage(double p_value) { engine_damage = godot::Math::clamp(p_value, 0.0, 1.0); }
	bool is_seized() const { return engine_damage >= 1.0; }
	double get_knock() const { return running ? knock : 0.0; } // 0..1 a damaged engine's knocking
	double get_over_rev() const { return over_rev; } // s since the wheels forced it past the redline
	bool is_misfiring() const { return misfire > 0.0; }
	double get_clutch_temp() const { return clutch_temp; } // °C
	double get_clutch_wear() const { return clutch_wear; } // 0 new .. 1 gone
	bool is_clutch_slipping() const { return clutch_overpowered; } // the engine overpowers it (worn or hot)
	void repair(); // engine, clutch: new
	void set_clutch_wear(double p_value) { clutch_wear = godot::Math::clamp(p_value, 0.0, 1.0); }
	bool is_grinding() const { return grind > 0.0; } // gears clashing just now
	double get_grind() const { return grind; }
	// Automatic: the torque converter's speed ratio (turbine / engine) and lock-up clutch.
	double get_converter_ratio() const { return converter_ratio; }
	bool is_converter_locked() const { return converter_locked; }
	double get_throttle() const { return throttle_body; } // the throttle as the engine has it (lags the pedal)

private:
	void _change_gear(int p_gear, bool p_needs_clutch_check, double p_clutch, double p_wheel_rpm = 0.0);
	double _random();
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
	double clutch_slip = 0.0;
	bool motoring = false;
	double engine_torque_out = 0.0;
	double catch_time = 0.0; // s the engine has been turned at firing speed with the ignition on
	double clutch_refused = 0.0; // s left to show the refusal
	double judder = 0.0;
	double boost = 0.0; // 0..1
	double lug_time = 0.0; // s a diesel has been held below its stall speed
	double release_clock = 10.0; // s since the clutch was last pressed
	double fuel_rate = 0.0;
	bool starved = false;
	double starve_time = 0.0;
	double engine_damage = 0.0;
	double knock = 0.0;
	double over_rev = 0.0;
	double limiter_time = 0.0;
	double misfire = 0.0; // s left of the current misfire
	double clutch_temp = 40.0;
	double clutch_wear = 0.0;
	bool clutch_overpowered = false;
	bool was_locked = false;
	bool was_player_clutch = false;
	int auto_limit = 0;
	int limit_change = 0;
	double grind = 0.0;
	double converter_ratio = 0.0;
	bool converter_locked = false;
	double throttle_body = 0.0;
	unsigned int seed = 12345u;
};
