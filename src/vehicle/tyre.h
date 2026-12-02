#pragma once

#include <cmath>

// The tyre: how much force a rolling, slipping tyre makes against the road. Plain C++.
//
// Slip is what makes tyre force. Longitudinally it is the slip ratio
//     kappa = (wheel surface speed - ground speed) / ground speed
// (+ spinning under power, -1 locked under braking); sideways it is the slip angle between
// where the tyre points and where it goes. Each is measured against the slip where the tyre
// grips best (slip_ratio_peak, slip_angle_peak) and combined into one slip, so braking or
// accelerating in a corner uses up cornering grip (the friction circle):
//     s = |(kappa / kappa_peak, tan(alpha) / tan(alpha_peak))|
// The force follows the "magic formula" shape: it builds almost linearly, peaks at s = 1
// and falls away to ~85 % once the tyre slides:
//     F = mu * Fz * sin(C * atan(B * s)),  with B, C making the peak sit at s = 1.
// mu itself drops a little as the load rises (load sensitivity: two tyres on a lightly
// loaded axle grip better than one heavily loaded one), which is why weight transfer matters.
namespace tyre {

struct Params {
	double mu = 1.0; // peak friction at the nominal load
	double slip_ratio_peak = 0.1;
	double slip_angle_peak = 0.12; // rad (~7 degrees)
	double load_sensitivity = 0.12; // mu falls this share per nominal load more on the tyre
	double nominal_load = 3500.0; // N
};

struct Force {
	double longitudinal = 0.0; // N, + = forward along the tyre
	double lateral = 0.0; // N, + = toward the tyre's left
	double used = 0.0; // combined slip: < 1 gripping, > 1 sliding
	double mu = 0.0; // the friction in play
};

constexpr double SHAPE_B = 1.25;
constexpr double SHAPE_C = 1.6; // sin(1.6 * atan(1.25)) ~ 0.99: the peak at s = 1

inline double shape(double p_s) {
	return std::sin(SHAPE_C * std::atan(SHAPE_B * p_s));
}

// p_slip_ratio: kappa; p_tan_slip_angle: tan(alpha), + = the tyre moving to its left
// (so the force pushes right).
inline Force force(const Params &p_tyre, double p_load, double p_slip_ratio, double p_tan_slip_angle) {
	Force out;
	if (p_load <= 0.0) {
		return out;
	}
	const double sx = p_slip_ratio / p_tyre.slip_ratio_peak;
	const double sy = p_tan_slip_angle / std::tan(p_tyre.slip_angle_peak);
	const double s = std::sqrt(sx * sx + sy * sy);
	double mu = p_tyre.mu * (1.0 - p_tyre.load_sensitivity * (p_load / p_tyre.nominal_load - 1.0));
	mu = std::fmax(mu, p_tyre.mu * 0.6);
	out.mu = mu;
	out.used = s;
	if (s < 1e-9) {
		return out;
	}
	const double total = mu * p_load * shape(s);
	out.longitudinal = total * sx / s;
	out.lateral = -total * sy / s;
	return out;
}

// Self-aligning torque (N·m) from the lateral force through the pneumatic trail, which
// shrinks to nothing as the tyre slides: the steering goes light at the limit.
inline double aligning_torque(const Force &p_force, double p_trail) {
	const double trail = p_trail * std::fmax(0.0, 1.0 - 0.75 * std::fmin(p_force.used, 1.33));
	return -p_force.lateral * trail;
}

} // namespace tyre
