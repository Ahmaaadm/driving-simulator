#include "vehicle/car_controller.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/core/math.hpp>

#include "camera/free_camera.h"
#include "core/settings.h"

using namespace godot;

namespace {
constexpr double AIR_DENSITY = 1.225; // kg/m³
constexpr double GRAVITY = 9.81; // m/s²

// VehicleWheel3D::get_skidinfo() is 1.0 with full grip and drops below 1.0 when the
// tyre is pushed past its grip. ABS and traction control act below this value.
constexpr double SLIP_LIMIT = 0.9;

constexpr double ESC_GAIN = 30000.0; // N of brake per rad/s of yaw-rate error
constexpr double ESC_MAX_FORCE = 8000.0; // N
constexpr double ESC_HANDBRAKE_PAUSE = 0.7; // s after the handbrake: a handbrake turn is on purpose
constexpr double JUDDER_FORCE = 900.0; // N of fore-aft shudder at full judder
constexpr double JUDDER_HZ = 11.0;

// What each drive mode changes on top of the car's own tuning.
struct ModeTuning {
	double torque_scale; // engine torque multiplier
	bool sport_shifting; // automatic revs higher before shifting
	double rear_grip_scale;
	double handbrake_grip_scale; // rear grip while the handbrake locks the rear wheels
	double extra_lock; // degrees of steering lock added at standstill
	double extra_high_speed_lock; // degrees added at speed
};
constexpr ModeTuning MODE_TUNING[] = {
	{ 1.0, false, 1.0, 0.5, 0.0, 0.0 }, // road
	{ 1.25, true, 1.0, 0.4, 0.0, 3.0 }, // sport
	{ 1.2, true, 0.85, 0.3, 12.0, 7.0 }, // drift
};
} // namespace

void CarController::_ready() {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}

	wheels.clear();
	double front_z = 0.0;
	double rear_z = 0.0;
	int front_count = 0;
	int rear_count = 0;
	double min_x = 0.0;
	double max_x = 0.0;
	for (int i = 0; i < get_child_count(); i++) {
		VehicleWheel3D *node = Object::cast_to<VehicleWheel3D>(get_child(i));
		if (!node) {
			continue;
		}
		Wheel wheel;
		wheel.node = node;
		wheel.mount = node->get_position();
		// Wheels in front of the body origin count as front axle.
		wheel.front = wheel.mount.z > 0.0;
		wheel.length = node->get_suspension_rest_length();
		wheels.push_back(wheel);

		// The tyre meshes are placed by _process, every rendered frame.
		for (int j = 0; j < node->get_child_count(); j++) {
			Node3D *visual = Object::cast_to<Node3D>(node->get_child(j));
			if (visual) {
				visual->set_physics_interpolation_mode(PHYSICS_INTERPOLATION_MODE_OFF);
			}
		}

		if (wheel.front) {
			front_z += wheel.mount.z;
			front_count++;
			min_x = Math::min(min_x, double(wheel.mount.x));
			max_x = Math::max(max_x, double(wheel.mount.x));
		} else {
			rear_z += wheel.mount.z;
			rear_count++;
		}
	}
	if (front_count > 0 && rear_count > 0) {
		wheelbase = front_z / front_count - rear_z / rear_count;
		track_width = max_x - min_x;
	}

	_apply_suspension_settings();
	start_transform = get_global_transform();
	set_engine_running(engine_running_at_start);
	_load_settings();
	if (!engine_running_at_start) {
		drivetrain.select_neutral(); // parked: engine off, gearbox in N
	}
}

void CarController::_process(double p_delta) {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}

	// VehicleBody3D places each wheel node from its mis-scaled suspension length (see
	// _apply_suspension_settings), so move the visible meshes to the real wheel centre.
	// Work in car space: with physics interpolation the wheel node is placed relative to the
	// car's interpolated transform, so any world-space position here would lag or lead it by
	// up to one physics step of travel and make the tyres shake at speed.
	for (const Wheel &wheel : wheels) {
		const Vector3 centre = wheel.mount - Vector3(0, wheel.length, 0); // suspension runs along the car's -Y
		const Vector3 local = wheel.node->get_transform().affine_inverse().xform(centre);
		for (int i = 0; i < wheel.node->get_child_count(); i++) {
			Node3D *visual = Object::cast_to<Node3D>(wheel.node->get_child(i));
			if (visual) {
				visual->set_position(local);
			}
		}
	}
}

void CarController::_physics_process(double p_delta) {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}

	_read_input(p_delta);
	_update_compression();
	_apply_wheel_forces(p_delta);
	_apply_anti_roll();
	_apply_aero();
	_update_acceleration(p_delta);
	_update_rumble();
}

CarController *CarController::find_from(Node *p_node) {
	for (Node *node = p_node; node; node = node->get_parent()) {
		if (CarController *car = Object::cast_to<CarController>(node)) {
			return car;
		}
	}
	return nullptr;
}

void CarController::_update_acceleration(double p_delta) {
	// Velocity differences are noisy at 100 Hz, so smooth over roughly 0.1 s.
	const Vector3 velocity = get_linear_velocity();
	const Vector3 raw = (velocity - last_velocity) / p_delta;
	acceleration = acceleration.lerp(raw, 1.0 - Math::exp(-p_delta / 0.1));
	last_velocity = velocity;
}

double CarController::get_forward_speed() const {
	return get_linear_velocity().dot(get_global_basis().get_column(2));
}

VehicleWheel3D *CarController::get_wheel(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, int(wheels.size()), nullptr);
	return wheels[p_index].node;
}

double CarController::get_wheel_compression(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, int(wheels.size()), 0.0);
	return wheels[p_index].compression;
}

double CarController::get_wheel_load(int p_index) const {
	return get_wheel_compression(p_index) * spring_rate;
}

double CarController::get_wheel_drive_force(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, int(wheels.size()), 0.0);
	return wheels[p_index].drive_force;
}

double CarController::get_wheel_brake_force(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, int(wheels.size()), 0.0);
	return wheels[p_index].brake_force;
}

Vector3 CarController::get_wheel_mount(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, int(wheels.size()), Vector3());
	return get_global_transform().xform(wheels[p_index].mount);
}

Vector3 CarController::get_wheel_forward(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, int(wheels.size()), Vector3());
	const Basis basis = get_global_basis();
	return basis.get_column(2).rotated(basis.get_column(1).normalized(), wheels[p_index].node->get_steering());
}

Vector3 CarController::get_wheel_velocity(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, int(wheels.size()), Vector3());
	const Wheel &wheel = wheels[p_index];
	const Vector3 point = wheel.node->is_in_contact() ? wheel.node->get_contact_point() : get_global_transform().xform(wheel.mount);
	return get_linear_velocity() + get_angular_velocity().cross(point - get_center_of_mass_global());
}

double CarController::get_wheel_slip_angle(int p_index) const {
	const Vector3 velocity = get_wheel_velocity(p_index);
	const Vector3 forward = get_wheel_forward(p_index);
	const Vector3 side = get_global_basis().get_column(1).cross(forward); // points left
	const double along = velocity.dot(forward);
	const double across = velocity.dot(side);
	if (Math::abs(along) + Math::abs(across) < 1.0) {
		return 0.0; // too slow to mean anything
	}
	return Math::rad_to_deg(Math::atan2(across, Math::abs(along)));
}

Vector3 CarController::get_center_of_mass_global() const {
	return get_global_transform().xform(get_center_of_mass());
}

Vector3 CarController::get_local_acceleration() const {
	return get_global_basis().xform_inv(acceleration);
}

double CarController::get_body_slip_angle() const {
	const Vector3 velocity = get_linear_velocity();
	if (velocity.length() < 1.0) {
		return 0.0;
	}
	const Basis basis = get_global_basis();
	return Math::rad_to_deg(Math::atan2(velocity.dot(basis.get_column(0)), Math::abs(velocity.dot(basis.get_column(2)))));
}

void CarController::_read_input(double p_delta) {
	// The debug fly camera uses the same keys, so the car ignores input while it is active.
	const bool has_control = Object::cast_to<FreeCamera>(get_viewport()->get_camera_3d()) == nullptr;
	input.update(p_delta, has_control);
	controls = input.get_state();

	if (controls.reset) {
		reset_upright();
	}
	if (controls.teleport) {
		teleport_to_start();
	}
	_update_key(p_delta);
	handbrake_release_time = controls.handbrake ? 0.0 : handbrake_release_time + p_delta;
	ignition_time = ignition ? ignition_time + p_delta : 0.0;
	// Coolant: the thermostat holds ~90 °C once warm; a running engine gets there in a few
	// minutes (faster when worked hard), a stopped one cools back toward the air temperature.
	if (drivetrain.is_running()) {
		const double heat = 1.0 + 2.0 * Math::clamp(drivetrain.get_rpm() / 4000.0, 0.0, 1.0);
		coolant_temp = Math::move_toward(coolant_temp, 90.0, heat * 0.35 * p_delta);
	} else {
		coolant_temp = Math::move_toward(coolant_temp, 20.0, 0.05 * p_delta);
	}
	_update_body(p_delta, controls);
}

void CarController::_update_body(double p_delta, const CarInput::State &p_controls) {
	CarBody::Inputs inputs;
	inputs.ignition = ignition;
	inputs.steer = p_controls.steer;
	inputs.brake = p_controls.brake;
	inputs.reverse_gear = drivetrain.get_gear() < 0;
	inputs.speed = get_linear_velocity().length();
	body.update(p_delta, p_controls, inputs);
}

void CarController::toggle_opening(int p_opening) {
	CarInput::State press;
	press.driver_window = p_opening == CarBody::OPENING_DRIVER_WINDOW;
	press.passenger_window = p_opening == CarBody::OPENING_PASSENGER_WINDOW;
	press.bonnet = p_opening == CarBody::OPENING_BONNET;
	press.trunk = p_opening == CarBody::OPENING_TRUNK;
	press.steer = controls.steer;
	press.brake = controls.brake;
	press.horn = controls.horn;
	_update_body(0.0, press);
}

void CarController::_update_compression() {
	const Transform3D transform = get_global_transform();
	const Vector3 up = transform.basis.get_column(1);
	const double delta = get_physics_process_delta_time();
	max_suspension_speed = 0.0;
	for (Wheel &wheel : wheels) {
		const double previous = wheel.compression;
		const double rest = wheel.node->get_suspension_rest_length();
		if (!wheel.node->is_in_contact()) {
			wheel.compression = 0.0;
			wheel.length = rest;
			continue;
		}
		// The suspension ray runs from the mount point down to the ground, rest length + radius long.
		const double length = (transform.xform(wheel.mount) - wheel.node->get_contact_point()).dot(up) - wheel.node->get_radius();
		wheel.compression = Math::clamp(rest - length, 0.0, double(wheel.node->get_suspension_travel()));
		wheel.length = rest - wheel.compression;
		max_suspension_speed = Math::max(max_suspension_speed, Math::abs(wheel.compression - previous) / delta);
	}
}

void CarController::_apply_wheel_forces(double p_delta) {
	const double forward_speed = get_forward_speed();
	const double speed = get_linear_velocity().length();

	const ModeTuning &mode = MODE_TUNING[drive_mode];

	// Automatic: holding brake while stopped backs up, holding throttle while reversing goes
	// forward again. Manual gearboxes simply have a reverse gear.
	const bool automatic = drivetrain.mode == Drivetrain::MODE_AUTOMATIC;
	if (!automatic || drivetrain.is_selector_neutral()) {
		in_reverse = drivetrain.get_gear() < 0;
	} else if (!in_reverse && controls.brake > 0.1 && controls.throttle < 0.1 && forward_speed < 0.5) {
		in_reverse = true;
	} else if (in_reverse && controls.throttle > 0.1 && controls.brake < 0.1 && forward_speed > -0.5) {
		in_reverse = false;
	}
	const bool pedals_swapped = automatic && in_reverse;
	double drive_pedal = pedals_swapped ? controls.brake : controls.throttle;
	if (speed_limit_kmh > 0.0 && forward_speed > 0.0) {
		drive_pedal *= Math::clamp((speed_limit_kmh - forward_speed * 3.6) / 4.0, 0.0, 1.0);
	}
	const double brake_pedal = pedals_swapped ? controls.throttle : controls.brake;

	// Engine and gearbox.
	Drivetrain::Controls drive_controls;
	// While the automatic is still swapping between D and R, don't drive the wrong way.
	drive_controls.throttle = automatic && in_reverse != (drivetrain.get_gear() < 0) ? 0.0 : drive_pedal;
	drive_controls.clutch = controls.clutch;
	drive_controls.shift_up = controls.shift_up;
	drive_controls.shift_down = controls.shift_down;
	drive_controls.select_gear = controls.select_gear;
	drive_controls.want_reverse = in_reverse;
	const double radius = wheels.is_empty() ? 0.3 : double(wheels[0].node->get_radius());
	const double wheel_rpm = forward_speed / (Math::TAU * radius) * 60.0;
	drivetrain.torque_scale = mode.torque_scale;
	drivetrain.sport_shifting = mode.sport_shifting;
	double drive_force = drivetrain.update(p_delta, drive_controls, wheel_rpm, radius);

	// Drivetrain shudder (pulling away in a tall gear, lugging): shake the body fore and aft.
	judder_phase = Math::fmod(judder_phase + Math::TAU * JUDDER_HZ * p_delta, Math::TAU);
	if (drivetrain.get_judder() > 0.01) {
		const Basis basis = get_global_basis();
		apply_central_force(basis.get_column(2) * drivetrain.get_judder() * JUDDER_FORCE * Math::sin(judder_phase));
		apply_force(basis.get_column(1) * drivetrain.get_judder() * JUDDER_FORCE * 0.4 * Math::sin(judder_phase * 1.7),
				basis.xform(Vector3(0, 0, 1.5)));
	}

	// Less steering lock at speed so keyboard and gamepad aren't twitchy; a real wheel stays 1:1.
	const double lock = max_steer_angle + mode.extra_lock;
	const double high_speed_lock = high_speed_steer_angle + mode.extra_high_speed_lock;
	const double speed_factor = input.device == CarInput::DEVICE_WHEEL ? 0.0 : Math::clamp(speed * 3.6 / steer_reduction_speed, 0.0, 1.0);
	const double steer_angle = controls.steer * Math::deg_to_rad(Math::lerp(lock, high_speed_lock, speed_factor));

	// The handbrake locks the rear wheels: a locked tyre has almost no sideways grip left,
	// which is what lets the rear swing out into a slide.
	const bool rear_locked = controls.handbrake && speed > 3.0;
	for (const Wheel &wheel : wheels) {
		if (!wheel.front) {
			wheel.node->set_friction_slip(rear_grip * mode.rear_grip_scale * (rear_locked ? mode.handbrake_grip_scale : 1.0));
		}
	}

	_stability_control(steer_angle, forward_speed);
	// Like a real ESC, take engine power away while it corrects a slide.
	if (esc_active) {
		drive_force *= esc_wheel >= 0 && wheels[esc_wheel].front ? 0.0 : 0.5;
	}

	int driven_count = 0;
	int front_count = 0;
	int rear_count = 0;
	for (const Wheel &wheel : wheels) {
		driven_count += wheel.node->is_used_as_traction() ? 1 : 0;
		(wheel.front ? front_count : rear_count)++;
	}

	abs_active = false;
	tc_active = false;
	for (int i = 0; i < int(wheels.size()); i++) {
		Wheel &wheel = wheels[i];
		const bool slipping = wheel.node->get_skidinfo() < SLIP_LIMIT;

		// Brakes, with ABS easing off any wheel that slides and letting it grip again.
		double brake_force = brake_pedal * max_brake_force * (wheel.front ? brake_bias_front / front_count : (1.0 - brake_bias_front) / rear_count);
		if (abs_enabled && brake_force > 0.0 && speed > 2.0) {
			wheel.abs_factor = slipping ? Math::max(wheel.abs_factor * 0.6, 0.2) : Math::min(wheel.abs_factor + 5.0 * p_delta, 1.0);
		} else {
			wheel.abs_factor = 1.0;
		}
		abs_active = abs_active || wheel.abs_factor < 1.0;
		brake_force *= wheel.abs_factor;
		if (!wheel.front && controls.handbrake) {
			brake_force += handbrake_force / rear_count;
		}
		if (i == esc_wheel) {
			brake_force += esc_force;
		}

		// Drive, with traction control cutting it on a wheel that spins.
		// VehicleBody3D ignores brake on a wheel that has engine force, so braking cuts the drive.
		double engine_force = 0.0;
		if (wheel.node->is_used_as_traction() && brake_force == 0.0 && drive_force != 0.0) {
			if (tc_enabled) {
				wheel.tc_factor = slipping ? Math::max(wheel.tc_factor * 0.7, 0.1) : Math::min(wheel.tc_factor + 2.0 * p_delta, 1.0);
			} else {
				wheel.tc_factor = 1.0;
			}
			tc_active = tc_active || wheel.tc_factor < 1.0;
			engine_force = drive_force / driven_count * wheel.tc_factor;
		}

		wheel.drive_force = engine_force;
		wheel.brake_force = brake_force;
		wheel.node->set_engine_force(engine_force);
		// VehicleBody3D's brake is a friction impulse per physics step, not a force.
		wheel.node->set_brake(brake_force * p_delta);

		if (wheel.node->is_used_as_steering()) {
			double wheel_angle = steer_angle;
			// Ackermann: the inner wheel turns on a tighter circle than the outer one.
			if (Math::abs(steer_angle) > 0.001) {
				const double radius = wheelbase / Math::tan(Math::abs(steer_angle));
				const bool inner = (steer_angle > 0.0) == (wheel.mount.x > 0.0);
				const double offset = inner ? -track_width * 0.5 : track_width * 0.5;
				const double geometric = Math::sign(steer_angle) * Math::atan(wheelbase / (radius + offset));
				wheel_angle = Math::lerp(steer_angle, geometric, ackermann);
			}
			wheel.node->set_steering(wheel_angle);
		}
	}
}

void CarController::_stability_control(double p_steer_angle, double p_forward_speed) {
	esc_active = false;
	esc_wheel = -1;
	esc_force = 0.0;
	if (!esc_enabled || in_reverse || p_forward_speed < 5.0 || handbrake_release_time < ESC_HANDBRAKE_PAUSE) {
		return;
	}

	// Yaw rate the driver is asking for (bicycle model), capped at what the tyres can hold.
	const double grip_limit = 0.9 * GRAVITY / p_forward_speed;
	const double wanted = Math::clamp(p_forward_speed * Math::tan(p_steer_angle) / wheelbase, -grip_limit, grip_limit);
	const double actual = get_angular_velocity().dot(get_global_basis().get_column(1)); // + = turning left
	const double error = actual - wanted;
	const double tolerance = 0.03 + 0.05 * Math::abs(wanted);
	if (Math::abs(error) <= tolerance) {
		return;
	}

	// Too much rotation (oversteer) is corrected on the front axle, too little (understeer) on the rear.
	// Braking a left-side wheel (+X) turns the car left, a right-side wheel turns it right.
	const bool oversteer = actual * wanted < 0.0 || Math::abs(actual) > Math::abs(wanted);
	const double side = error > 0.0 ? -1.0 : 1.0;
	for (int i = 0; i < int(wheels.size()); i++) {
		if (wheels[i].front == oversteer && Math::sign(wheels[i].mount.x) == side) {
			esc_wheel = i;
			esc_force = Math::min(ESC_GAIN * (Math::abs(error) - tolerance), ESC_MAX_FORCE);
			esc_active = true;
			return;
		}
	}
}

void CarController::_apply_anti_roll() {
	const Basis basis = get_global_basis();
	const Vector3 up = basis.get_column(1);
	for (const bool front : { true, false }) {
		const Wheel *left = nullptr;
		const Wheel *right = nullptr;
		for (const Wheel &wheel : wheels) {
			if (wheel.front == front) {
				(wheel.mount.x > 0.0 ? left : right) = &wheel;
			}
		}
		if (!left || !right) {
			continue;
		}

		// The bar pushes the more compressed side up and pulls the other side down.
		const double force = (left->compression - right->compression) * (front ? anti_roll_front : anti_roll_rear);
		if (left->node->is_in_contact()) {
			apply_force(up * force, basis.xform(left->mount));
		}
		if (right->node->is_in_contact()) {
			apply_force(up * -force, basis.xform(right->mount));
		}
	}
}

void CarController::_apply_aero() {
	const Vector3 velocity = get_linear_velocity();
	const double speed = velocity.length();
	if (speed < 0.01) {
		return;
	}

	const double drag = 0.5 * AIR_DENSITY * drag_coefficient * frontal_area * speed * speed;
	// Fade rolling resistance in near standstill so the car doesn't jitter.
	const double rolling = rolling_resistance * get_mass() * GRAVITY * Math::min(speed, 1.0);
	apply_central_force(-velocity / speed * (drag + rolling));

	const double forward_speed = get_forward_speed();
	apply_central_force(-get_global_basis().get_column(1) * downforce * forward_speed * forward_speed);
}

void CarController::_apply_suspension_settings() {
	// VehicleBody3D multiplies stiffness and damping by the car's total mass,
	// so per-wheel N/m and N·s/m are divided by it.
	const double mass = get_mass();
	for (Wheel &wheel : wheels) {
		// Godot bug: VehicleBody3D starts the suspension ray one radius above the mount but scales
		// the hit by the shorter ray length, so it sees only (rest + r) / (rest + 2r) of the real
		// compression. Stiffen the spring by the inverse to get the real rate.
		const double rest = wheel.node->get_suspension_rest_length();
		const double radius = wheel.node->get_radius();
		const double compression_scale = (rest + radius) / (rest + 2.0 * radius);
		wheel.node->set_suspension_stiffness(spring_rate / mass / compression_scale);
		wheel.node->set_damping_compression(damper_bump / mass);
		wheel.node->set_damping_relaxation(damper_rebound / mass);
		wheel.node->set_friction_slip(wheel.front ? front_grip : rear_grip);
	}
}

void CarController::set_spring_rate(double p_value) {
	spring_rate = p_value;
	_apply_suspension_settings();
}

void CarController::set_damper_bump(double p_value) {
	damper_bump = p_value;
	_apply_suspension_settings();
}

void CarController::set_damper_rebound(double p_value) {
	damper_rebound = p_value;
	_apply_suspension_settings();
}

void CarController::set_front_grip(double p_value) {
	front_grip = p_value;
	_apply_suspension_settings();
}

void CarController::set_rear_grip(double p_value) {
	rear_grip = p_value;
	_apply_suspension_settings();
}

void CarController::reset_upright() {
	Vector3 forward = get_global_basis().get_column(2);
	forward.y = 0.0;
	if (forward.length_squared() < 0.001) {
		forward = Vector3(0, 0, 1);
	}
	const Basis upright = Basis::looking_at(forward.normalized(), Vector3(0, 1, 0), true);
	_place_at(Transform3D(upright, get_global_position() + Vector3(0, 1, 0)));
}

void CarController::_update_key(double p_delta) {
	constexpr double START_HOLD = 0.25; // s held before the key goes past ON to START
	if (controls.engine_toggle) {
		if (key_position == KEY_OFF) {
			key_position = KEY_ON;
			ignition = true;
			ignition_time = 0.0;
		} else if (drivetrain.is_running()) {
			key_position = KEY_OFF;
		} else {
			key_turning = true;
			key_hold_time = 0.0;
		}
	}
	if (key_turning) {
		if (controls.key_held) {
			key_hold_time += p_delta;
			if (key_hold_time >= START_HOLD) {
				key_position = KEY_START;
			}
		} else {
			// Released: back to ON from START (spring), or a quick tap turned it OFF.
			key_position = key_position == KEY_START ? KEY_ON : KEY_OFF;
			key_turning = false;
		}
	}
	if (key_position == KEY_OFF) {
		ignition = false;
		drivetrain.stop_engine();
	}
	// The starter only turns in neutral (the interlock): in gear the car would lurch forward.
	start_blocked = key_position == KEY_START && !drivetrain.is_running() && !drivetrain.is_in_neutral();
	drivetrain.set_starter(key_position == KEY_START && !start_blocked);
}

void CarController::set_engine_running(bool p_running) {
	drivetrain.set_running(p_running);
	if (p_running && drivetrain.is_in_neutral()) {
		drivetrain.reset_gear(); // ready to drive: Drive / 1st (an H-pattern stays in neutral)
	}
	ignition = p_running;
	ignition_time = 0.0;
	key_position = p_running ? KEY_ON : KEY_OFF;
	key_turning = false;
	start_blocked = false;
}

void CarController::apply_drive_mode(DriveMode p_mode) {
	drive_mode = p_mode;
	abs_enabled = true;
	tc_enabled = p_mode != DRIVE_MODE_DRIFT;
	esc_enabled = p_mode == DRIVE_MODE_ROAD;
}

double CarController::get_clutch_pedal() const {
	if (drivetrain.mode == Drivetrain::MODE_H_PATTERN && !drivetrain.auto_clutch) {
		return controls.clutch;
	}
	// The auto-clutch: down while shifting or in neutral, up when driving.
	return 1.0 - drivetrain.get_clutch_engagement();
}

void CarController::_update_rumble() {
	double weak = Math::min(max_suspension_speed * 0.6, 0.6); // bumps
	if (drivetrain.get_rpm() > 0.95 * drivetrain.redline_rpm) {
		weak += 0.25; // near the limiter
	}
	double strong = abs_active ? 0.5 : 0.0; // ABS pulsing
	strong += drivetrain.get_judder() * 0.8; // clutch judder / lugging
	for (const Wheel &wheel : wheels) {
		if (wheel.node->is_in_contact() && wheel.node->get_skidinfo() < SLIP_LIMIT) {
			strong += 0.1; // tyres sliding
		}
	}
	input.rumble(weak, strong);
}

void CarController::_load_settings() {
	abs_enabled = settings::load("driving", "abs", abs_enabled);
	tc_enabled = settings::load("driving", "traction_control", tc_enabled);
	esc_enabled = settings::load("driving", "stability_control", esc_enabled);
	drive_mode = DriveMode(int(settings::load("driving", "drive_mode", int(drive_mode))));
	drivetrain.set_mode(Drivetrain::Mode(int(settings::load("driving", "gearbox", int(drivetrain.mode)))));
	drivetrain.auto_clutch = settings::load("driving", "auto_clutch", drivetrain.auto_clutch);
	input.device = CarInput::Device(int(settings::load("controls", "device", int(input.device))));
	input.wheel_steer_axis = settings::load("controls", "wheel_steer_axis", input.wheel_steer_axis);
	input.wheel_throttle_axis = settings::load("controls", "wheel_throttle_axis", input.wheel_throttle_axis);
	input.wheel_brake_axis = settings::load("controls", "wheel_brake_axis", input.wheel_brake_axis);
	input.wheel_clutch_axis = settings::load("controls", "wheel_clutch_axis", input.wheel_clutch_axis);
	input.wheel_pedals_inverted = settings::load("controls", "wheel_pedals_inverted", input.wheel_pedals_inverted);
}

void CarController::save_settings() const {
	settings::save("driving", "abs", abs_enabled);
	settings::save("driving", "traction_control", tc_enabled);
	settings::save("driving", "stability_control", esc_enabled);
	settings::save("driving", "drive_mode", int(drive_mode));
	settings::save("driving", "gearbox", int(drivetrain.mode));
	settings::save("driving", "auto_clutch", drivetrain.auto_clutch);
	settings::save("controls", "device", int(input.device));
	settings::save("controls", "wheel_steer_axis", input.wheel_steer_axis);
	settings::save("controls", "wheel_throttle_axis", input.wheel_throttle_axis);
	settings::save("controls", "wheel_brake_axis", input.wheel_brake_axis);
	settings::save("controls", "wheel_clutch_axis", input.wheel_clutch_axis);
	settings::save("controls", "wheel_pedals_inverted", input.wheel_pedals_inverted);
}

void CarController::teleport_to_start() {
	_place_at(start_transform);
}

void CarController::_place_at(const Transform3D &p_transform) {
	set_global_transform(p_transform);
	set_linear_velocity(Vector3());
	set_angular_velocity(Vector3());
	reset_physics_interpolation();
	in_reverse = false;
	drivetrain.reset_gear();
	if (!drivetrain.is_running()) {
		drivetrain.select_neutral();
	}
	last_velocity = Vector3();
	acceleration = Vector3();
}

#define BIND_FLOAT(m_name, m_hint)                                                              \
	ClassDB::bind_method(D_METHOD("set_" #m_name, "value"), &CarController::set_##m_name);     \
	ClassDB::bind_method(D_METHOD("get_" #m_name), &CarController::get_##m_name);              \
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, #m_name, PROPERTY_HINT_RANGE, String::utf8(m_hint)), "set_" #m_name, "get_" #m_name);

#define BIND_BOOL(m_name)                                                                        \
	ClassDB::bind_method(D_METHOD("set_" #m_name, "value"), &CarController::set_##m_name);     \
	ClassDB::bind_method(D_METHOD("get_" #m_name), &CarController::get_##m_name);              \
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, #m_name), "set_" #m_name, "get_" #m_name);

void CarController::_bind_methods() {
	ClassDB::bind_method(D_METHOD("reset_upright"), &CarController::reset_upright);
	ClassDB::bind_method(D_METHOD("place_at", "transform"), &CarController::place_at);
	ClassDB::bind_method(D_METHOD("get_key_position"), &CarController::get_key_position);
	ClassDB::bind_method(D_METHOD("is_start_blocked"), &CarController::is_start_blocked);
	ClassDB::bind_method(D_METHOD("set_engine_running", "running"), &CarController::set_engine_running);
	ClassDB::bind_method(D_METHOD("apply_drive_mode", "mode"), &CarController::apply_drive_mode);
	ClassDB::bind_method(D_METHOD("save_settings"), &CarController::save_settings);
	ClassDB::bind_method(D_METHOD("is_ignition_on"), &CarController::is_ignition_on);
	ClassDB::bind_method(D_METHOD("are_headlights_on"), &CarController::are_headlights_on);
	ClassDB::bind_method(D_METHOD("is_high_beam_on"), &CarController::is_high_beam_on);
	ClassDB::bind_method(D_METHOD("is_indicator_lit", "left"), &CarController::is_indicator_lit);
	ClassDB::bind_method(D_METHOD("is_horn_on"), &CarController::is_horn_on);
	ClassDB::bind_method(D_METHOD("get_opening", "opening"), &CarController::get_opening);
	ClassDB::bind_method(D_METHOD("toggle_opening", "opening"), &CarController::toggle_opening);
	ClassDB::bind_method(D_METHOD("is_engine_running"), &CarController::is_engine_running);
	ClassDB::bind_method(D_METHOD("is_engine_cranking"), &CarController::is_engine_cranking);
	ClassDB::bind_method(D_METHOD("is_engine_stalled"), &CarController::is_engine_stalled);
	ClassDB::bind_method(D_METHOD("get_clutch_pedal"), &CarController::get_clutch_pedal);
	ClassDB::bind_method(D_METHOD("get_judder"), &CarController::get_judder);
	ClassDB::bind_method(D_METHOD("get_redline_rpm"), &CarController::get_redline_rpm);
	ClassDB::bind_method(D_METHOD("teleport_to_start"), &CarController::teleport_to_start);
	ClassDB::bind_method(D_METHOD("get_speed_kmh"), &CarController::get_speed_kmh);
	ClassDB::bind_method(D_METHOD("get_forward_speed"), &CarController::get_forward_speed);
	ClassDB::bind_method(D_METHOD("get_throttle"), &CarController::get_throttle);
	ClassDB::bind_method(D_METHOD("get_brake"), &CarController::get_brake);
	ClassDB::bind_method(D_METHOD("get_steer"), &CarController::get_steer);
	ClassDB::bind_method(D_METHOD("is_in_reverse"), &CarController::is_in_reverse);
	ClassDB::bind_method(D_METHOD("is_handbrake_on"), &CarController::is_handbrake_on);
	ClassDB::bind_method(D_METHOD("get_engine_rpm"), &CarController::get_engine_rpm);
	ClassDB::bind_method(D_METHOD("get_gear"), &CarController::get_gear);
	ClassDB::bind_method(D_METHOD("is_abs_active"), &CarController::is_abs_active);
	ClassDB::bind_method(D_METHOD("is_tc_active"), &CarController::is_tc_active);
	ClassDB::bind_method(D_METHOD("is_esc_active"), &CarController::is_esc_active);
	ClassDB::bind_method(D_METHOD("get_wheel_count"), &CarController::get_wheel_count);
	ClassDB::bind_method(D_METHOD("get_wheel", "index"), &CarController::get_wheel);
	ClassDB::bind_method(D_METHOD("get_wheel_compression", "index"), &CarController::get_wheel_compression);
	ClassDB::bind_method(D_METHOD("get_wheel_load", "index"), &CarController::get_wheel_load);
	ClassDB::bind_method(D_METHOD("get_wheel_drive_force", "index"), &CarController::get_wheel_drive_force);
	ClassDB::bind_method(D_METHOD("get_wheel_brake_force", "index"), &CarController::get_wheel_brake_force);
	ClassDB::bind_method(D_METHOD("get_wheel_mount", "index"), &CarController::get_wheel_mount);
	ClassDB::bind_method(D_METHOD("get_wheel_forward", "index"), &CarController::get_wheel_forward);
	ClassDB::bind_method(D_METHOD("get_wheel_velocity", "index"), &CarController::get_wheel_velocity);
	ClassDB::bind_method(D_METHOD("get_wheel_slip_angle", "index"), &CarController::get_wheel_slip_angle);
	ClassDB::bind_method(D_METHOD("get_esc_wheel"), &CarController::get_esc_wheel);
	ClassDB::bind_method(D_METHOD("get_center_of_mass_global"), &CarController::get_center_of_mass_global);
	ClassDB::bind_method(D_METHOD("get_acceleration"), &CarController::get_acceleration);
	ClassDB::bind_method(D_METHOD("get_local_acceleration"), &CarController::get_local_acceleration);
	ClassDB::bind_method(D_METHOD("get_body_slip_angle"), &CarController::get_body_slip_angle);

	ADD_GROUP("Engine & gearbox", "");
	BIND_FLOAT(idle_rpm, "300,3000,10,suffix:rpm");
	BIND_FLOAT(warmup_rpm, "300,4000,10,suffix:rpm");
	BIND_FLOAT(speed_limit_kmh, "0,500,1,suffix:km/h");
	BIND_FLOAT(warmup_seconds, "0,60,0.5,suffix:s");
	ClassDB::bind_method(D_METHOD("set_redline_rpm", "value"), &CarController::set_redline_rpm);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "redline_rpm", PROPERTY_HINT_RANGE, "1000,20000,10,suffix:rpm"), "set_redline_rpm", "get_redline_rpm");
	ClassDB::bind_method(D_METHOD("set_torque_curve", "points"), &CarController::set_torque_curve);
	ClassDB::bind_method(D_METHOD("get_torque_curve"), &CarController::get_torque_curve);
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_VECTOR2_ARRAY, "torque_curve"), "set_torque_curve", "get_torque_curve");
	ClassDB::bind_method(D_METHOD("set_gear_ratios", "ratios"), &CarController::set_gear_ratios);
	ClassDB::bind_method(D_METHOD("get_gear_ratios"), &CarController::get_gear_ratios);
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_FLOAT64_ARRAY, "gear_ratios"), "set_gear_ratios", "get_gear_ratios");
	BIND_FLOAT(reverse_ratio, "0.5,10,0.001");
	BIND_FLOAT(final_drive, "1,10,0.001");
	ClassDB::bind_method(D_METHOD("_set_gearbox_mode_int", "mode"), &CarController::_set_gearbox_mode_int);
	ClassDB::bind_method(D_METHOD("_get_gearbox_mode_int"), &CarController::_get_gearbox_mode_int);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "gearbox_mode", PROPERTY_HINT_ENUM, "Automatic,Manual (sequential),H-pattern"), "_set_gearbox_mode_int", "_get_gearbox_mode_int");
	BIND_BOOL(auto_clutch);
	BIND_BOOL(engine_running_at_start);
	ADD_GROUP("Driving", "");
	ClassDB::bind_method(D_METHOD("set_drive_mode", "mode"), &CarController::set_drive_mode);
	ClassDB::bind_method(D_METHOD("get_drive_mode"), &CarController::get_drive_mode);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "drive_mode", PROPERTY_HINT_ENUM, "Road,Sport,Drift"), "set_drive_mode", "get_drive_mode");
	ClassDB::bind_method(D_METHOD("_set_input_device_int", "device"), &CarController::_set_input_device_int);
	ClassDB::bind_method(D_METHOD("_get_input_device_int"), &CarController::_get_input_device_int);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "input_device", PROPERTY_HINT_ENUM, "Keyboard,Gamepad,Steering wheel"), "_set_input_device_int", "_get_input_device_int");
	ADD_GROUP("Brakes", "");
	BIND_FLOAT(max_brake_force, "0,50000,100,suffix:N");
	BIND_FLOAT(brake_bias_front, "0,1,0.01");
	BIND_FLOAT(handbrake_force, "0,30000,100,suffix:N");
	ADD_GROUP("Steering", "");
	BIND_FLOAT(max_steer_angle, "1,60,0.5,suffix:°");
	BIND_FLOAT(high_speed_steer_angle, "1,60,0.5,suffix:°");
	BIND_FLOAT(ackermann, "0,1,0.05");
	ADD_GROUP("Suspension", "");
	BIND_FLOAT(spring_rate, "1000,200000,500,suffix:N/m");
	BIND_FLOAT(damper_bump, "0,20000,50,suffix:N·s/m");
	BIND_FLOAT(damper_rebound, "0,20000,50,suffix:N·s/m");
	BIND_FLOAT(anti_roll_front, "0,100000,500,suffix:N/m");
	BIND_FLOAT(anti_roll_rear, "0,100000,500,suffix:N/m");
	ADD_GROUP("Tyres", "");
	BIND_FLOAT(front_grip, "0,3,0.01");
	BIND_FLOAT(rear_grip, "0,3,0.01");
	ADD_GROUP("Aerodynamics", "");
	BIND_FLOAT(downforce, "0,10,0.01,suffix:N/(m/s)²");
	BIND_FLOAT(drag_coefficient, "0,2,0.01");
	BIND_FLOAT(frontal_area, "0,10,0.05,suffix:m²");
	BIND_FLOAT(rolling_resistance, "0,0.1,0.001");
	ADD_GROUP("Assists", "");
	BIND_BOOL(abs_enabled);
	BIND_BOOL(tc_enabled);
	BIND_BOOL(esc_enabled);

	BIND_ENUM_CONSTANT(DRIVE_MODE_ROAD);
	BIND_ENUM_CONSTANT(KEY_OFF);
	BIND_ENUM_CONSTANT(KEY_ON);
	BIND_ENUM_CONSTANT(KEY_START);
	BIND_ENUM_CONSTANT(DRIVE_MODE_SPORT);
	BIND_ENUM_CONSTANT(DRIVE_MODE_DRIFT);
}
