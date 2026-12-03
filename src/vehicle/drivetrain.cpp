#include "vehicle/drivetrain.h"

#include <godot_cpp/core/math.hpp>

using namespace godot;

namespace {
constexpr double CRANK_SECONDS = 0.9;
constexpr double CRANK_RPM = 250.0;
constexpr double STALL_RPM = 450.0;
constexpr double REV_DOWN_RATE = 3500.0; // rpm/s the revs fall off throttle (at most rev_rate: friction and compression)
constexpr double LAUNCH_SLIP_RPM = 2000.0; // extra revs the auto-clutch allows when pulling away (at most)
constexpr double CLUTCH_BITE_RPM = 1800.0; // wheel-side rpm by which the auto-clutch is fully closed (at most)
constexpr double NA_TORQUE = 0.6; // share of a turbo engine's torque available without boost
constexpr double BOOST_SPOOL_RPM = 900.0; // rpm above idle for full boost
constexpr double GOVERNOR_GAIN = 1.0 / 250.0; // governor fuel per rpm below idle
constexpr double GOVERNOR_MAX = 0.5;
constexpr double DIESEL_STALL_SHARE = 0.45; // of idle: wheel-side speed a diesel can be lugged to
constexpr double DIESEL_STALL_SECONDS = 1.2;
constexpr double LUG_RPM = 1300.0;
// Bump starting: an engine turned over without firing.
constexpr double COMPRESSION_DRAG = 22.0; // N·m of friction and compression at rest
constexpr double COMPRESSION_DRAG_PER_RPM = 0.018; // N·m per rpm
constexpr double CLUTCH_CAPACITY = 1.6; // the clutch holds this many times the engine's peak torque
constexpr double CATCH_SECONDS_PETROL = 0.15; // s at firing speed for the first combustions to take
constexpr double CATCH_SECONDS_DIESEL = 0.3; // below this under throttle the engine labours and shakes
// Engine braking: friction and pumping torque when the throttle is closed.
constexpr double ENGINE_BRAKE_BASE = 12.0; // N·m
constexpr double ENGINE_BRAKE_PER_RPM = 0.004; // N·m per rpm
// Torque converter.
constexpr double CONVERTER_TORQUE_RATIO = 2.0; // torque multiplication at stall
constexpr double CONVERTER_COUPLING = 0.85; // speed ratio where it stops multiplying
constexpr double IMPELLER_INERTIA = 0.04; // kg m² added to the engine's
// Fuel: energy per litre and the share of it that becomes work in the cylinders.
constexpr double PETROL_J_PER_L = 34.2e6;
constexpr double DIESEL_J_PER_L = 38.6e6;
// Clutch heat.
constexpr double CLUTCH_HEAT_CAPACITY = 3500.0; // J/K: the disc and the faces it rubs on
constexpr double CLUTCH_AMBIENT = 40.0; // °C in the bellhousing

double friction_torque(double p_rpm, double p_engine_brake) {
	return (ENGINE_BRAKE_BASE + ENGINE_BRAKE_PER_RPM * Math::abs(p_rpm)) * p_engine_brake;
}
} // namespace

double Drivetrain::_random() {
	seed = seed * 1664525u + 1013904223u;
	return double(seed >> 8) / double(1u << 24);
}

void Drivetrain::repair() {
	engine_damage = 0.0;
	knock = 0.0;
	clutch_wear = 0.0;
	clutch_temp = CLUTCH_AMBIENT;
	starved = false;
	starve_time = 0.0;
	misfire = 0.0;
}

void Drivetrain::set_mode(Mode p_mode) {
	if (p_mode == mode) {
		return;
	}
	mode = p_mode;
	if (mode != MODE_AUTOMATIC || gear < 1) {
		reset_gear();
	}
}

void Drivetrain::reset_gear() {
	// Ready to drive: an automatic (or an automatic clutch) sits in Drive / 1st. A gearbox worked
	// with the player's own clutch waits in neutral: the clutch goes down before 1st goes in.
	const bool own_clutch = mode == MODE_SEQUENTIAL && !auto_clutch;
	gear = own_clutch ? 0 : 1;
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

double Drivetrain::peak_torque() const {
	double peak = 0.0;
	for (const Vector2 &point : torque_curve) {
		peak = Math::max(peak, double(point.y));
	}
	return peak;
}

double Drivetrain::get_driveline_inertia() const {
	if (gear == 0 || shift_timer > 0.0) {
		return 0.0;
	}
	const double ratio = _ratio(gear) * final_drive;
	if (mode == MODE_AUTOMATIC) {
		// Through a slipping converter the wheels only feel its turbine; locked, the engine too.
		return (converter_locked ? engine_inertia + IMPELLER_INERTIA : 0.03) * ratio * ratio;
	}
	return engine_inertia * ratio * ratio * engagement;
}

double Drivetrain::get_catch_rpm() const {
	// A petrol engine fires once it turns over briskly (and above the speed it would stall
	// at); a diesel's compression ignition needs less speed but more cycles.
	return diesel ? 0.55 * idle_rpm : Math::max(STALL_RPM + 60.0, 0.55 * idle_rpm);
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

void Drivetrain::_change_gear(int p_gear, bool p_needs_clutch_check, double p_clutch, double p_wheel_rpm) {
	p_gear = Math::clamp(p_gear, -1, int(gear_ratios.size()));
	if (p_gear == gear) {
		return;
	}
	double extra_time = 0.0;
	if (p_needs_clutch_check && !auto_clutch && p_gear != 0) {
		// The gearbox's input shaft turns with the engine unless the clutch is down; the
		// synchromesh can only match small differences. Without the clutch a gear goes in only
		// when the revs already match it (a clutchless, rev-matched shift); otherwise it grinds.
		const double target = Math::abs(p_wheel_rpm * _ratio(p_gear) * final_drive);
		const double mismatch = Math::abs(rpm - target);
		if (p_clutch < 0.6) {
			if (mismatch > 250.0) {
				clutch_refused = 2.0;
				grind = 0.45;
				return;
			}
			extra_time = 0.15;
		} else if (p_clutch < 0.9 && running && mismatch > 1200.0) {
			// The clutch isn't all the way down: it drags, and the synchros fight it.
			grind = 0.2;
			extra_time = 0.15;
		}
	}
	pending_gear = p_gear;
	gear = 0; // through neutral while the clutch is out
	shift_timer = shift_time + extra_time;
}

void Drivetrain::_automatic_shift(double p_throttle, double p_wheel_rpm) {
	if (gear < 1) {
		return;
	}
	// Shift late under full throttle, early when cruising; the gap between the two thresholds
	// keeps it from hunting between gears.
	double upshift_rpm = sport_shifting ? Math::lerp(0.6 * redline_rpm, 0.97 * redline_rpm, p_throttle)
										: Math::lerp(0.4 * redline_rpm, 0.9 * redline_rpm, p_throttle);
	// A diesel's torque is low down: never shift so early that the next gear drops it below
	// where the torque comes in (the governed idle band), and hold it to near the governor.
	if (diesel) {
		upshift_rpm = Math::max(upshift_rpm, Math::lerp(0.55, 0.93, p_throttle) * redline_rpm);
	}
	const double rpm_in_gear = Math::abs(p_wheel_rpm) * _ratio(gear) * final_drive;
	const int cap = auto_limit > 0 ? auto_limit : gear_ratios.size();
	if (gear > cap) {
		// The selector was moved down: drop a gear as soon as it won't over-rev.
		if (Math::abs(p_wheel_rpm) * _ratio(gear - 1) * final_drive < 0.95 * redline_rpm) {
			_change_gear(gear - 1, false, 1.0);
		}
		return;
	}
	if (p_throttle > 0.9) {
		// Kickdown: the pedal to the floor drops straight to the lowest gear that won't over-rev.
		for (int g = 1; g < gear - 1; g++) {
			if (Math::abs(p_wheel_rpm) * _ratio(g) * final_drive < 0.82 * redline_rpm) {
				_change_gear(g, false, 1.0);
				return;
			}
		}
	}
	if (gear < cap && rpm_in_gear > upshift_rpm) {
		_change_gear(gear + 1, false, 1.0);
	} else if (gear > 1 && Math::abs(p_wheel_rpm) * _ratio(gear - 1) * final_drive < upshift_rpm * 0.7) {
		_change_gear(gear - 1, false, 1.0);
	}
}

double Drivetrain::update(double p_delta, const Controls &p_controls, double p_wheel_rpm, double p_wheel_radius) {
	// --- Ignition.
	const double to_rad = Math::TAU / 60.0;
	const double warm = Math::smoothstep(20.0, 75.0, engine_temp); // 0 stone cold .. 1 warm
	const bool seized = is_seized();
	grind = Math::max(0.0, grind - p_delta);
	misfire = Math::max(0.0, misfire - p_delta);
	if (fuel_supply > 0.5) {
		starved = false;
	}
	if (starter && !running) {
		// The starter turns the engine as fast as the battery lets it. A weak battery turns it
		// too slowly to fire (and a flat one only clicks the solenoid); cold, thick oil slows
		// it more, and a cold engine needs longer to catch. A seized one doesn't turn at all.
		const double strength = seized ? 0.0 : starter_strength * Math::lerp(0.9, 1.0, warm);
		rpm = Math::move_toward(rpm, CRANK_RPM * strength, 9000.0 * p_delta);
		if (strength >= STRONG_CRANK && ignition && fuel_supply > 0.3) {
			crank_time += p_delta;
		}
		starved = fuel_supply <= 0.3;
		if (crank_time >= CRANK_SECONDS * (1.0 + 0.6 * (1.0 - warm))) {
			running = true;
			rpm = idle_rpm;
			warmup_time = 0.0; // caught: fast idle while it warms up
		}
	} else if (!running) {
		crank_time = 0.0;
	}

	if (warmup_time >= 0.0) {
		warmup_time = running ? warmup_time + p_delta : -1.0;
		if (warmup_time > warmup_seconds) {
			warmup_time = -1.0;
		}
	}

	clutch_refused = Math::max(0.0, clutch_refused - p_delta);

	// --- The automatic's hold positions, any time (also while it is changing gear): a gear key
	// picks a limit (the top gear's key is D), E steps it back up toward D.
	limit_change = 0;
	if (mode == MODE_AUTOMATIC && !auto_neutral && (shift_timer > 0.0 ? pending_gear : gear) > 0) {
		const int top = gear_ratios.size();
		if (p_controls.shift_down) {
			auto_limit = auto_limit == 0 ? top - 1 : Math::max(1, auto_limit - 1);
			limit_change = -1;
		} else if (p_controls.shift_up && auto_limit != 0) {
			auto_limit = auto_limit + 1 >= top ? 0 : auto_limit + 1;
			limit_change = 1;
		} else if (p_controls.select_gear != INT32_MIN && p_controls.select_gear > 0) {
			const int wanted = p_controls.select_gear >= top ? 0 : p_controls.select_gear;
			limit_change = (wanted == 0 ? top : wanted) > (auto_limit == 0 ? top : auto_limit) ? 1 : -1;
			auto_limit = wanted;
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
				// The selector (R / N / D) is set by the car (set_selector_neutral, want_reverse).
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
				// With the clutch worked by the player, a gear only goes in with the pedal down.
				// N (select neutral) goes straight to neutral, as a sequential box's neutral button does.
				if (p_controls.select_gear == 0) {
					_change_gear(0, false, 1.0);
				} else if (p_controls.shift_up) {
					_change_gear(gear + 1, true, p_controls.clutch, p_wheel_rpm);
				} else if (p_controls.shift_down && (gear > 0 || Math::abs(p_wheel_rpm) < 60.0)) {
					// The automatic clutch's controller refuses a downshift that would over-rev the
					// engine (like a robotised gearbox); with your own foot on the clutch it's on you.
					if (auto_clutch && gear > 1 && Math::abs(p_wheel_rpm * _ratio(gear - 1) * final_drive) > redline_rpm) {
						clutch_refused = 0.0;
						break;
					}
					// Down to neutral any time; from neutral into reverse only when nearly stopped.
					_change_gear(gear - 1, true, p_controls.clutch, p_wheel_rpm);
				}
				break;
		}
	}

	// --- Clutch. `engagement` is how much torque it passes: a slipping clutch still passes the
	// engine's torque (that is how a car pulls away), it just lets the speeds differ.
	const double ratio = _ratio(gear) * final_drive;
	const double wheel_side_rpm = p_wheel_rpm * ratio; // engine speed if the clutch were locked
	const bool player_clutch = mode != MODE_AUTOMATIC && !auto_clutch;
	double target_engagement = 1.0;
	if (gear == 0 || shift_timer > 0.0) {
		target_engagement = 0.0;
	} else if (player_clutch) {
		target_engagement = 1.0 - p_controls.clutch;
	}
	// Taking the clutch over from the automatic one: it is where the pedal is, at once.
	if (player_clutch != was_player_clutch) {
		engagement = target_engagement;
		was_player_clutch = player_clutch;
	}
	engagement = Math::move_toward(engagement, target_engagement, p_delta / 0.12);
	// How long since the clutch was last down: a pedal let snap up bites within a fraction of a second.
	release_clock = engagement < 0.3 ? 0.0 : release_clock + p_delta;

	// --- The throttle as the engine gets it: air takes a moment to fill the manifold (a
	// diesel's injection pump and a cold engine are lazier still).
	const double throttle_time = (diesel ? 0.12 : 0.07) * (1.0 + 0.6 * (1.0 - warm));
	throttle_body = Math::lerp(throttle_body, p_controls.throttle, 1.0 - Math::exp(-p_delta / throttle_time));
	const double throttle = throttle_body;

	// --- Fuel: the pedal, plus an idle governor holding idle under load (a diesel's in gear,
	// and every engine's behind a torque converter).
	const double idle_now = get_idle_target();
	const int active_gear = shift_timer > 0.0 ? pending_gear : gear;
	const bool converter = mode == MODE_AUTOMATIC && running && active_gear != 0;
	double fuel = throttle;
	if (diesel && running && gear != 0) {
		fuel = Math::max(fuel, Math::clamp((idle_now * 1.02 - rpm) * GOVERNOR_GAIN, 0.0, GOVERNOR_MAX));
	}
	if (converter) {
		fuel = Math::max(fuel, Math::clamp((idle_now * 1.01 - rpm) / 150.0, 0.0, 0.6));
	}
	// Turbo boost builds with load and revs, and lags behind the pedal.
	if (turbo_lag > 0.0) {
		// Revved with no load (neutral, clutch down) a turbo hardly spools: there's little exhaust.
		const double load_share = Math::lerp(0.15, 1.0, gear != 0 ? engagement : 0.0);
		const double target_boost = fuel * load_share * Math::clamp((rpm - idle_now) / BOOST_SPOOL_RPM, 0.15, 1.0);
		const double time = target_boost > boost ? turbo_lag : turbo_lag * 0.3;
		boost = Math::lerp(boost, target_boost, 1.0 - Math::exp(-p_delta / time));
	}
	const double boost_share = turbo_lag > 0.0 ? NA_TORQUE + (1.0 - NA_TORQUE) * Math::clamp(boost / Math::max(fuel, 0.05), 0.0, 1.0) : 1.0;

	// --- Fuel starvation: the pump sucking air (an empty tank, or the last litres sloshing
	// away from the pickup in corners) - the engine stumbles, then dies.
	if (running) {
		starve_time = fuel_supply < 0.08 ? starve_time + p_delta : Math::max(0.0, starve_time - p_delta);
		if (starve_time > 1.0) {
			running = false;
			stalled = true;
			starved = true;
			starve_time = 0.0;
		}
	}

	// --- Misfires: a cylinder that doesn't fire for a cycle or two. A lugged engine, a cold one
	// at idle, a damaged one or one short of fuel stumbles; the car feels each as a hesitation.
	const double lug = (gear != 0 && throttle > 0.4 && engagement > 0.8) ? Math::clamp((LUG_RPM * 0.85 - rpm) / 400.0, 0.0, 1.0) : 0.0;
	const double misfire_rate = lug * 5.0 + (1.0 - warm) * (rpm < idle_now * 1.3 ? 0.6 : 0.0) + engine_damage * 5.0 + (1.0 - fuel_supply) * 12.0;
	if (running && misfire <= 0.0 && _random() < misfire_rate * p_delta) {
		misfire = 120.0 / Math::max(rpm, 300.0) * (1.0 + 2.0 * _random());
	}
	// What the engine can make right now, as a share of its healthy torque.
	const double health = (1.0 - 0.45 * engine_damage) * Math::lerp(0.96, 1.0, warm) * Math::clamp(fuel_supply * 1.25, 0.0, 1.0) * (misfire > 0.0 ? 0.45 : 1.0);
	auto combustion = [&](double p_rpm, double p_fuel) {
		return p_rpm >= redline_rpm ? 0.0 : torque_at(p_rpm) * torque_scale * power_limit * health * boost_share * p_fuel;
	};
	// Launch and bite revs scale with the engine: a diesel that stops at 3000 can't slip at 2850.
	const double launch_slip = Math::min(LAUNCH_SLIP_RPM, 0.45 * (redline_rpm - idle_rpm));
	const double bite_rpm = Math::min(CLUTCH_BITE_RPM, idle_rpm + 0.4 * (redline_rpm - idle_rpm));
	// How much the clutch can pass: worn or overheated, less than the engine makes.
	const double clutch_grip = (1.0 - 0.55 * clutch_wear) * (1.0 - 0.45 * Math::smoothstep(260.0, 380.0, clutch_temp));
	const double clutch_capacity = engagement * CLUTCH_CAPACITY * peak_torque() * clutch_grip;
	clutch_overpowered = false;
	double clutch_jolt = 0.0; // N·m: the flywheel's speed forced onto the wheels as the clutch grabs
	double converter_torque = 0.0;
	const double rpm_before = rpm;

	// --- Engine speed.
	converter_locked = converter_locked && converter;
	if (converter) {
		// Automatic: the engine drives the converter's impeller, the turbine the gearbox. The
		// impeller's drag grows with the square of the speed difference (K factor from the
		// stall speed), the engine's speed is integrated from its torque against that drag, and
		// the turbine gets it multiplied while the converter slips hard.
		const double r = _ratio(active_gear) * final_drive;
		const double turbine_rpm = p_wheel_rpm * r;
		const double friction = friction_torque(rpm, engine_brake) * (1.0 - fuel);
		const double net = combustion(rpm, fuel) - friction;
		const bool can_lock = active_gear >= 3 && shift_timer <= 0.0 && turbine_rpm > idle_now * 1.4;
		converter_locked = can_lock && (converter_locked || converter_ratio > CONVERTER_COUPLING);
		if (converter_locked) {
			rpm = turbine_rpm;
			converter_torque = net;
			converter_ratio = 1.0;
		} else {
			const double stall_torque = Math::max(torque_at(converter_stall_rpm) * torque_scale, 1.0);
			const double k2 = Math::pow(converter_stall_rpm * to_rad, 2.0) / stall_torque;
			const double we = rpm * to_rad;
			const double wt = turbine_rpm * to_rad;
			const double impeller = (we * Math::abs(we) - wt * Math::abs(wt)) / k2;
			const double slope = 2.0 * Math::abs(we) / k2;
			const double inertia = engine_inertia + IMPELLER_INERTIA;
			const double we_new = Math::max(0.0, we + p_delta * (net - impeller) / (inertia + p_delta * slope));
			rpm = Math::min(we_new / to_rad, redline_rpm + 150.0);
			const double w = rpm * to_rad;
			const double pump = (w * w - wt * Math::abs(wt)) / k2;
			converter_ratio = w > 1.0 ? wt / w : 0.0;
			const double multiply = pump > 0.0 ? 1.0 + (CONVERTER_TORQUE_RATIO - 1.0) * Math::clamp(1.0 - converter_ratio / CONVERTER_COUPLING, 0.0, 1.0) : 1.0;
			converter_torque = pump * multiply;
		}
		if (shift_timer > 0.0) {
			converter_torque *= 0.6; // the gearbox eases the torque while the clutches swap
		}
		clutch_slip = 0.0;
	} else if (running) {
		const double idle = idle_now;
		const double free_rpm = idle + throttle * (redline_rpm - idle);
		double target_rpm = free_rpm;
		bool locked = false;
		clutch_slip = 0.0;
		if (shift_timer > 0.0 && pending_gear != 0 && !player_clutch) {
			// Auto-clutch / automatic shift: the throttle is lifted and the revs fall (or are
			// blipped) to the next gear's speed, never flared to the limiter.
			target_rpm = Math::max(idle, Math::abs(p_wheel_rpm * _ratio(pending_gear) * final_drive));
		} else if (engagement > 0.01) {
			if (player_clutch) {
				// Half-clutch: the engine sits between its own speed and the wheels'.
				target_rpm = Math::lerp(free_rpm, wheel_side_rpm, engagement);
				if (diesel) {
					target_rpm = Math::max(target_rpm, idle * (1.0 - 0.25 * engagement)); // the governor fights the load
				}
				locked = engagement > 0.95 && (!diesel || wheel_side_rpm > idle * DIESEL_STALL_SHARE);
			} else {
				// Auto-clutch, like a driver pulling away: the revs flare, then the clutch bites
				// progressively as the car moves (revs dip, then climb with the wheels) and is
				// fully closed by CLUTCH_BITE_RPM, a few km/h in 1st.
				const double slip_rpm = idle + throttle * launch_slip;
				const double bite = Math::clamp(wheel_side_rpm / bite_rpm, 0.0, 1.0);
				target_rpm = Math::max(wheel_side_rpm, Math::lerp(slip_rpm, wheel_side_rpm, bite));
				locked = bite >= 1.0 || wheel_side_rpm >= slip_rpm;
				clutch_slip = locked ? 0.0 : 1.0 - bite;
			}
			// A worn or cooked clutch can't hold the engine: the revs flare, the car doesn't pull.
			if (locked && gear != 0 && combustion(rpm, fuel) > clutch_capacity) {
				locked = false;
				clutch_overpowered = true;
				target_rpm = Math::max(wheel_side_rpm, free_rpm);
			}
		}
		const double rate = (target_rpm > rpm ? rev_rate : Math::min(REV_DOWN_RATE, rev_rate)) * Math::lerp(0.8, 1.0, warm);
		if (locked) {
			// The clutch grabbing a flywheel at another speed: its momentum jolts the car.
			if (!was_locked && player_clutch) {
				clutch_jolt = Math::clamp(engine_inertia * (rpm - target_rpm) * to_rad / p_delta, -clutch_capacity, clutch_capacity);
			}
			rpm = target_rpm; // the wheels set the speed - past the redline if they force it
		} else {
			rpm = Math::move_toward(rpm, target_rpm, rate * p_delta);
			rpm = Math::min(rpm, redline_rpm + 150.0);
		}
		was_locked = locked;

		// Lugging the engine below idle with the clutch let out stalls it. A diesel's governor
		// holds on for a moment (long enough to creep off in a low gear).
		if (player_clutch && engagement > 0.8) {
			if (!diesel) {
				if (wheel_side_rpm < STALL_RPM) {
					running = false;
					stalled = true;
				}
			} else {
				lug_time = wheel_side_rpm < idle * DIESEL_STALL_SHARE && engagement > 0.9 ? lug_time + p_delta : 0.0;
				// The governor needs the load to come on gently: the clutch let snap up at a
				// standstill without throttle stalls even a diesel (eased up, it creeps off).
				const bool dumped = engagement > 0.9 && release_clock < 0.35 && wheel_side_rpm < idle * 0.3 && p_controls.throttle < 0.15;
				if (lug_time > DIESEL_STALL_SECONDS || dumped) {
					running = false;
					stalled = true;
					lug_time = 0.0;
				}
			}
		} else {
			lug_time = 0.0;
		}
	}
	if (!running) {
		was_locked = false;
	}

	// --- Over-revving: the wheels forcing the engine past its redline (a missed downshift)
	// float and then hit the valves. Short trips are survivable; far past it, bent valves.
	over_rev = running && rpm > redline_rpm * 1.04 ? over_rev + p_delta : 0.0;
	if (damage_enabled && running) {
		const double past = Math::max(0.0, rpm / redline_rpm - 1.12) / 0.2;
		engine_damage += 5.0 * past * past * p_delta;
		limiter_time = rpm >= redline_rpm - 50.0 && throttle > 0.5 ? limiter_time + p_delta : 0.0;
		if (limiter_time > 5.0) {
			engine_damage += 0.002 * p_delta; // bouncing off the limiter for ages
		}
		engine_damage = Math::min(engine_damage, 1.0);
		if (engine_damage >= 1.0) {
			running = false; // seized
			stalled = true;
		}
	}
	knock = Math::smoothstep(0.12, 0.8, engine_damage);

	// --- Clutch heat: slipping turns the engine's torque into heat in the disc. Hot, it grips
	// less (and smells); past ~400 °C it wears fast.
	if (mode != MODE_AUTOMATIC && gear != 0 && engagement > 0.01 && running) {
		const double slip_rad = Math::abs(rpm - wheel_side_rpm) * to_rad;
		const double torque = Math::min(clutch_capacity, Math::abs(combustion(rpm, fuel)) + friction_torque(rpm, engine_brake));
		const double heat = slip_rad > 3.0 ? torque * slip_rad : 0.0;
		clutch_temp += heat * p_delta / CLUTCH_HEAT_CAPACITY;
		if (damage_enabled) {
			clutch_wear = Math::min(1.0, clutch_wear + heat * p_delta / 2.5e8 * (1.0 + 6.0 * Math::smoothstep(250.0, 420.0, clutch_temp)));
		}
	}
	clutch_temp -= (12.0 + 0.004 * rpm) * (clutch_temp - CLUTCH_AMBIENT) * p_delta / CLUTCH_HEAT_CAPACITY;

	// --- Not running: the engine is a dead weight on the clutch. Turned by the wheels it spins
	// up against its own inertia and compression; with the ignition on it fires once it is
	// turned fast enough for long enough (a bump start), and the wheels feel all of it.
	double motoring_force = 0.0;
	motoring = false;
	if (!running && !starter) {
		const bool coupled = player_clutch && gear != 0 && engagement > 0.01;
		if (coupled) {
			motoring = true;
			// Friction and compression oppose the crank's turning (smoothly through zero).
			// A seized engine doesn't turn at all: the clutch can only slip against it.
			const double drag = seized ? 1e5 * Math::clamp(rpm / 5.0 + Math::sign(wheel_side_rpm) * 0.5, -1.0, 1.0)
									   : (COMPRESSION_DRAG + COMPRESSION_DRAG_PER_RPM * Math::abs(rpm)) * engine_brake * Math::clamp(rpm / 20.0, -1.0, 1.0);
			const double capacity = engagement * CLUTCH_CAPACITY * peak_torque();
			// The torque that would make the engine follow the wheels this step: within the
			// clutch's capacity it locks, otherwise it slips at full capacity.
			const double needed = engine_inertia * (wheel_side_rpm - rpm) * to_rad / p_delta + drag;
			double clutch_torque;
			if (Math::abs(needed) <= capacity) {
				clutch_torque = needed;
				rpm = wheel_side_rpm;
			} else {
				clutch_torque = capacity * Math::sign(needed);
				rpm += (clutch_torque - drag) / engine_inertia / to_rad * p_delta;
			}
			rpm = Math::max(rpm, -150.0); // it can be rocked backwards a little, not run backwards
			motoring_force = -clutch_torque * ratio * efficiency / p_wheel_radius;
			// Combustion: needs the key at ON (and some battery for a petrol engine's spark).
			// A touch of throttle (more fuel) helps it take.
			if (ignition && (diesel || spark) && !seized && fuel_supply > 0.3 && rpm >= get_catch_rpm()) {
				catch_time += p_delta * (1.0 + Math::clamp(p_controls.throttle, 0.0, 0.5) * 2.0);
			} else {
				catch_time = Math::max(0.0, catch_time - p_delta * 2.0);
			}
			if (catch_time >= (diesel ? CATCH_SECONDS_DIESEL : CATCH_SECONDS_PETROL)) {
				running = true;
				stalled = false;
				catch_time = 0.0;
				warmup_time = 0.0;
			}
		} else {
			catch_time = 0.0;
			rpm = Math::move_toward(rpm, 0.0, Math::min(REV_DOWN_RATE, rev_rate) * p_delta);
		}
	} else if (running) {
		catch_time = 0.0;
	}

	// --- Judder: a clutch slipping hard in a tall gear, or an engine labouring below
	// LUG_RPM under throttle, makes the whole car shudder.
	double target_judder = 0.0;
	if (running && gear != 0 && engagement > 0.3 && p_controls.throttle > 0.1 && !converter) {
		const double gear_height = Math::clamp((Math::abs(gear) - 1) / 2.0, 0.0, 1.0); // 1st/2nd launch smoothly
		const double slipping = Math::clamp((rpm - wheel_side_rpm) / 1500.0, 0.0, 1.0);
		const double lugging = Math::clamp((LUG_RPM - wheel_side_rpm) / 700.0, 0.0, 1.0) * gear_height;
		target_judder = p_controls.throttle * Math::max(slipping * gear_height, lugging);
	}
	if (motoring && !running) {
		// Each compression stroke kicks back through the drivetrain.
		target_judder = Math::clamp(Math::abs(rpm) / 300.0, 0.0, 1.0) * 0.45 * engagement;
	}
	judder = Math::move_toward(judder, target_judder, p_delta / 0.2);

	// --- Drive force, and the fuel it burns.
	const double friction_now = running ? friction_torque(rpm, engine_brake) : 0.0;
	engine_torque_out = 0.0;
	fuel_rate = 0.0;
	if (!running) {
		return motoring_force;
	}
	const double made = combustion(rpm, fuel);
	{
		// Work in the cylinders = what comes out + the engine's own friction and pumping;
		// burning fuel turns ~32 % (petrol) / ~40 % (diesel) of its energy into that work,
		// a little more under load.
		// Coasting in gear above idle the injection cuts off entirely (overrun fuel cut).
		const bool burning = fuel > 0.02 || rpm < idle_now * 1.15;
		const double indicated = (Math::max(made, 0.0) + (burning ? friction_now : 0.0)) * rpm * to_rad;
		const double efficiency_now = (diesel ? 0.38 : 0.31) + 0.07 * Math::clamp(fuel, 0.0, 1.0);
		fuel_rate = Math::max(0.0, indicated) / (efficiency_now * (diesel ? DIESEL_J_PER_L : PETROL_J_PER_L));
	}
	if (converter) {
		engine_torque_out = Math::max(made, 0.0);
		return converter_torque * _ratio(active_gear) * final_drive * efficiency / p_wheel_radius;
	}
	if (gear == 0 || engagement <= 0.0) {
		return 0.0;
	}
	double engine_torque = made;
	// Off throttle with the wheels driving the engine (clutch closed above idle): engine braking.
	if (fuel < 0.05 && wheel_side_rpm > idle_rpm) {
		engine_torque -= friction_now;
	}
	engine_torque_out = Math::max(engine_torque, 0.0);
	double transmitted = engine_torque * engagement;
	if (clutch_overpowered) {
		transmitted = Math::min(transmitted, clutch_capacity);
	}
	return (transmitted + clutch_jolt) * ratio * efficiency / p_wheel_radius;
}
