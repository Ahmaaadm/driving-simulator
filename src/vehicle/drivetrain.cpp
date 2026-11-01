#include "vehicle/drivetrain.h"

#include <godot_cpp/core/math.hpp>

using namespace godot;

namespace {
constexpr double CRANK_SECONDS = 0.9;
constexpr double CRANK_RPM = 250.0;
constexpr double STALL_RPM = 450.0;
constexpr double REV_UP_RATE = 9000.0; // rpm/s free revving
constexpr double REV_DOWN_RATE = 3500.0;
constexpr double LAUNCH_SLIP_RPM = 2000.0; // extra revs the auto-clutch allows when pulling away
constexpr double CLUTCH_BITE_RPM = 1800.0; // wheel-side rpm by which the auto-clutch is fully closed
constexpr double LUG_RPM = 1300.0; // below this under throttle the engine labours and shakes
// Engine braking: friction and pumping torque when the throttle is closed.
constexpr double ENGINE_BRAKE_BASE = 12.0; // N·m
constexpr double ENGINE_BRAKE_PER_RPM = 0.004; // N·m per rpm
} // namespace

void Drivetrain::set_mode(Mode p_mode) {
	if (p_mode == mode) {
		return;
	}
	mode = p_mode;
	if (mode == MODE_H_PATTERN || gear < 1) {
		reset_gear();
	}
}

void Drivetrain::reset_gear() {
	gear = mode == MODE_H_PATTERN ? 0 : 1;
	pending_gear = gear;
	shift_timer = 0.0;
	auto_neutral = false;
}

void Drivetrain::select_neutral() {
	gear = 0;
	pending_gear = 0;
	shift_timer = 0.0;
	auto_neutral = true;
}

void Drivetrain::set_starter(bool p_on) {
	if (p_on && !starter && !running) {
		stalled = false;
		crank_time = 0.0;
	}
	starter = p_on;
}

void Drivetrain::stop_engine() {
	running = false;
	warmup_time = -1.0;
	starter = false;
	crank_time = 0.0;
}

void Drivetrain::set_running(bool p_running) {
	running = p_running;
	stalled = false;
	starter = false;
	crank_time = 0.0;
	warmup_time = -1.0; // instantly running = already warm
	rpm = p_running ? idle_rpm : 0.0;
}

double Drivetrain::get_idle_target() const {
	if (warmup_time < 0.0 || warmup_seconds <= 0.0) {
		return idle_rpm;
	}
	// Flare up as it catches, hold a moment, then ease down to the normal idle.
	const double t = warmup_time / warmup_seconds;
	double amount = 1.0;
	if (t > 0.25) {
		const double fall = Math::clamp((t - 0.25) / 0.75, 0.0, 1.0);
		amount = 1.0 - fall * fall * (3.0 - 2.0 * fall);
	}
	return Math::lerp(idle_rpm, Math::max(warmup_rpm, idle_rpm), amount);
}

double Drivetrain::torque_at(double p_rpm) const {
	const int count = torque_curve.size();
	if (count == 0) {
		return 0.0;
	}
	if (p_rpm <= torque_curve[0].x) {
		return torque_curve[0].y;
	}
	for (int i = 1; i < count; i++) {
		if (p_rpm <= torque_curve[i].x) {
			const Vector2 a = torque_curve[i - 1];
			const Vector2 b = torque_curve[i];
			return Math::lerp(double(a.y), double(b.y), (p_rpm - a.x) / (b.x - a.x));
		}
	}
	return torque_curve[count - 1].y;
}

double Drivetrain::_ratio(int p_gear) const {
	if (p_gear < 0) {
		return -reverse_ratio;
	}
	if (p_gear == 0 || p_gear > gear_ratios.size()) {
		return 0.0;
	}
	return gear_ratios[p_gear - 1];
}

void Drivetrain::_change_gear(int p_gear, bool p_needs_clutch_check, double p_clutch) {
	p_gear = Math::clamp(p_gear, -1, int(gear_ratios.size()));
	if (p_gear == gear) {
		return;
	}
	// With a manual clutch, a gear only goes in with the pedal down (neutral always does).
	if (p_needs_clutch_check && !auto_clutch && p_gear != 0 && p_clutch < 0.6) {
		return;
	}
	pending_gear = p_gear;
	gear = 0; // through neutral while the clutch is out
	shift_timer = shift_time;
}

void Drivetrain::_automatic_shift(double p_throttle, double p_wheel_rpm) {
	if (gear < 1) {
		return;
	}
	// Shift late under full throttle, early when cruising; the gap between the two thresholds
	// keeps it from hunting between gears.
	const double upshift_rpm = sport_shifting ? Math::lerp(0.6 * redline_rpm, 0.97 * redline_rpm, p_throttle)
											  : Math::lerp(0.4 * redline_rpm, 0.9 * redline_rpm, p_throttle);
	const double rpm_in_gear = Math::abs(p_wheel_rpm) * _ratio(gear) * final_drive;
	if (gear < gear_ratios.size() && rpm_in_gear > upshift_rpm) {
		_change_gear(gear + 1, false, 1.0);
	} else if (gear > 1 && Math::abs(p_wheel_rpm) * _ratio(gear - 1) * final_drive < upshift_rpm * 0.7) {
		_change_gear(gear - 1, false, 1.0);
	}
}

double Drivetrain::update(double p_delta, const Controls &p_controls, double p_wheel_rpm, double p_wheel_radius) {
	// --- Ignition.
	if (starter && !running) {
		crank_time += p_delta;
		rpm = Math::move_toward(rpm, CRANK_RPM, REV_UP_RATE * p_delta);
		if (crank_time >= CRANK_SECONDS) {
			running = true;
			rpm = idle_rpm;
			warmup_time = 0.0; // caught: fast idle while it warms up
		}
	} else if (!running) {
		crank_time = 0.0;
		rpm = Math::move_toward(rpm, 0.0, REV_DOWN_RATE * p_delta);
	}

	if (warmup_time >= 0.0) {
		warmup_time = running ? warmup_time + p_delta : -1.0;
		if (warmup_time > warmup_seconds) {
			warmup_time = -1.0;
		}
	}

	// --- Gear selection.
	if (shift_timer > 0.0) {
		shift_timer -= p_delta;
		if (shift_timer <= 0.0) {
			gear = pending_gear;
		}
	} else {
		switch (mode) {
			case MODE_AUTOMATIC:
				// The selector: N key for neutral, then E or a gear key back into Drive.
				if (p_controls.select_gear == 0) {
					auto_neutral = true;
				} else if (auto_neutral && (p_controls.shift_up || (p_controls.select_gear != INT32_MIN && p_controls.select_gear > 0))) {
					auto_neutral = false;
				}
				if (auto_neutral) {
					if (gear != 0) {
						_change_gear(0, false, 1.0);
					}
				} else if (p_controls.want_reverse != (gear < 0) && Math::abs(p_wheel_rpm) < 60.0) {
					_change_gear(p_controls.want_reverse ? -1 : 1, false, 1.0);
				} else if (gear == 0) {
					_change_gear(1, false, 1.0);
				} else {
					_automatic_shift(p_controls.throttle, p_wheel_rpm);
				}
				break;
			case MODE_SEQUENTIAL:
				if (p_controls.shift_up) {
					_change_gear(gear + 1, false, 1.0);
				} else if (p_controls.shift_down && (gear > 0 || Math::abs(p_wheel_rpm) < 60.0)) {
					// Down to neutral any time; from neutral into reverse only when nearly stopped.
					_change_gear(gear - 1, false, 1.0);
				}
				break;
			case MODE_H_PATTERN:
				if (p_controls.select_gear != INT32_MIN) {
					const bool reverse_blocked = p_controls.select_gear < 0 && p_wheel_rpm > 60.0;
					if (!reverse_blocked) {
						_change_gear(p_controls.select_gear, true, p_controls.clutch);
					}
				}
				break;
		}
	}

	// --- Clutch. `engagement` is how much torque it passes: a slipping clutch still passes the
	// engine's torque (that is how a car pulls away), it just lets the speeds differ.
	const double ratio = _ratio(gear) * final_drive;
	const double wheel_side_rpm = p_wheel_rpm * ratio; // engine speed if the clutch were locked
	const bool player_clutch = mode == MODE_H_PATTERN && !auto_clutch;
	double target_engagement = 1.0;
	if (gear == 0 || shift_timer > 0.0) {
		target_engagement = 0.0;
	} else if (player_clutch) {
		target_engagement = 1.0 - p_controls.clutch;
	}
	engagement = Math::move_toward(engagement, target_engagement, p_delta / 0.12);

	// --- Engine speed.
	if (running) {
		const double idle = get_idle_target();
		const double free_rpm = idle + p_controls.throttle * (redline_rpm - idle);
		double target_rpm = free_rpm;
		bool locked = false;
		if (engagement > 0.01) {
			if (player_clutch) {
				// Half-clutch: the engine sits between its own speed and the wheels'.
				target_rpm = Math::lerp(free_rpm, wheel_side_rpm, engagement);
				locked = engagement > 0.95;
			} else {
				// Auto-clutch, like a driver pulling away: the revs flare, then the clutch bites
				// progressively as the car moves (revs dip, then climb with the wheels) and is
				// fully closed by CLUTCH_BITE_RPM, a few km/h in 1st.
				const double slip_rpm = idle + p_controls.throttle * LAUNCH_SLIP_RPM;
				const double bite = Math::clamp(wheel_side_rpm / CLUTCH_BITE_RPM, 0.0, 1.0);
				target_rpm = Math::max(wheel_side_rpm, Math::lerp(slip_rpm, wheel_side_rpm, bite));
				locked = bite >= 1.0 || wheel_side_rpm >= slip_rpm;
			}
		}
		const double rate = target_rpm > rpm ? REV_UP_RATE : REV_DOWN_RATE;
		rpm = locked ? target_rpm : Math::move_toward(rpm, target_rpm, rate * p_delta);
		rpm = Math::min(rpm, redline_rpm + 150.0);

		// Lugging the engine below idle with the clutch let out stalls it.
		if (player_clutch && engagement > 0.8 && wheel_side_rpm < STALL_RPM) {
			running = false;
			stalled = true;
		}
	}

	// --- Judder: a clutch slipping hard in a tall gear, or an engine labouring below
	// LUG_RPM under throttle, makes the whole car shudder.
	double target_judder = 0.0;
	if (running && gear != 0 && engagement > 0.3 && p_controls.throttle > 0.1) {
		const double gear_height = Math::clamp((Math::abs(gear) - 1) / 2.0, 0.0, 1.0); // 1st/2nd launch smoothly
		const double slipping = Math::clamp((rpm - wheel_side_rpm) / 1500.0, 0.0, 1.0);
		const double lugging = Math::clamp((LUG_RPM - wheel_side_rpm) / 700.0, 0.0, 1.0) * gear_height;
		target_judder = p_controls.throttle * Math::max(slipping * gear_height, lugging);
	}
	judder = Math::move_toward(judder, target_judder, p_delta / 0.2);

	// --- Drive force.
	if (!running || gear == 0 || engagement <= 0.0) {
		return 0.0;
	}
	double engine_torque = torque_at(rpm) * torque_scale * p_controls.throttle;
	if (rpm >= redline_rpm) {
		engine_torque = 0.0; // rev limiter cuts the fuel
	}
	// Off throttle with the wheels driving the engine (clutch closed above idle): engine braking.
	if (p_controls.throttle < 0.05 && wheel_side_rpm > idle_rpm) {
		engine_torque -= ENGINE_BRAKE_BASE + ENGINE_BRAKE_PER_RPM * rpm;
	}
	return engine_torque * ratio * efficiency * engagement / p_wheel_radius;
}
