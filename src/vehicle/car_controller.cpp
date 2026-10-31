#include "vehicle/car_controller.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/core/math.hpp>

#include "camera/free_camera.h"

using namespace godot;

namespace {
constexpr double AIR_DENSITY = 1.225; // kg/m³
constexpr double GRAVITY = 9.81; // m/s²

// VehicleWheel3D::get_skidinfo() is 1.0 with full grip and drops below 1.0 when the
// tyre is pushed past its grip. ABS and traction control act below this value.
constexpr double SLIP_LIMIT = 0.9;

constexpr double ESC_GAIN = 30000.0; // N of brake per rad/s of yaw-rate error
constexpr double ESC_MAX_FORCE = 8000.0; // N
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
	_update_placeholder_engine(p_delta);
}

void CarController::_update_placeholder_engine(double p_delta) {
	// Only drives the tachometer and gear display; Phase 7 replaces it with a real engine.
	static constexpr double RATIOS[] = { 3.6, 2.1, 1.4, 1.0, 0.8 };
	static constexpr int GEAR_COUNT = 5;
	static constexpr double REVERSE_RATIO = 3.4;
	static constexpr double FINAL_DRIVE = 3.9;

	const double radius = wheels.is_empty() ? 0.32 : double(wheels[0].node->get_radius());
	const double wheel_rpm = Math::abs(get_forward_speed()) / (Math::TAU * radius) * 60.0;

	if (in_reverse) {
		gear = -1;
	} else {
		gear = Math::max(gear, 1);
		const double rpm_in_gear = wheel_rpm * RATIOS[gear - 1] * FINAL_DRIVE;
		// Shift late under full throttle, early when cruising.
		const double upshift_rpm = Math::lerp(2500.0, 0.9 * REDLINE_RPM, throttle_input);
		if (gear < GEAR_COUNT && rpm_in_gear > upshift_rpm) {
			gear++;
		} else if (gear > 1 && wheel_rpm * RATIOS[gear - 2] * FINAL_DRIVE < upshift_rpm * 0.7) {
			gear--;
		}
	}

	const double ratio = gear < 0 ? REVERSE_RATIO : RATIOS[gear - 1];
	// Near standstill the clutch slips, so the throttle lifts the revs above idle.
	const double slip_rpm = IDLE_RPM + throttle_input * 2000.0 * Math::clamp(1.0 - wheel_rpm / 150.0, 0.0, 1.0);
	const double target = Math::clamp(Math::max(wheel_rpm * ratio * FINAL_DRIVE, slip_rpm), IDLE_RPM, REDLINE_RPM);
	engine_rpm = Math::lerp(engine_rpm, target, 1.0 - Math::exp(-p_delta / 0.08));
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
	Input *input = Input::get_singleton();

	// The debug fly camera uses the same keys, so the car ignores input while it is active.
	const bool has_control = Object::cast_to<FreeCamera>(get_viewport()->get_camera_3d()) == nullptr;

	double throttle_target = 0.0;
	double brake_target = 0.0;
	double steer_target = 0.0;
	handbrake_input = false;
	if (has_control) {
		throttle_target = input->get_action_strength("throttle");
		brake_target = input->get_action_strength("brake");
		steer_target = input->get_axis("steer_right", "steer_left");
		handbrake_input = input->is_action_pressed("handbrake");

		if (input->is_action_just_pressed("reset_car")) {
			reset_upright();
		}
		if (input->is_action_just_pressed("teleport_start")) {
			teleport_to_start();
		}
		if (input->is_action_just_pressed("toggle_abs")) {
			abs_enabled = !abs_enabled;
		}
		if (input->is_action_just_pressed("toggle_tc")) {
			tc_enabled = !tc_enabled;
		}
		if (input->is_action_just_pressed("toggle_esc")) {
			esc_enabled = !esc_enabled;
		}
	}

	throttle_input = Math::move_toward(throttle_input, throttle_target, pedal_speed * p_delta);
	brake_input = Math::move_toward(brake_input, brake_target, pedal_speed * p_delta);

	// Steering returns to centre faster than it turns in.
	const bool returning = Math::abs(steer_target) < Math::abs(steer_input) || steer_target * steer_input < 0.0;
	const double steer_rate = returning ? steer_return_speed : steer_speed;
	steer_input = Math::move_toward(steer_input, steer_target, steer_rate * p_delta);
}

void CarController::_update_compression() {
	const Transform3D transform = get_global_transform();
	const Vector3 up = transform.basis.get_column(1);
	for (Wheel &wheel : wheels) {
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
	}
}

void CarController::_apply_wheel_forces(double p_delta) {
	const double forward_speed = get_forward_speed();
	const double speed = get_linear_velocity().length();

	// Simple automatic reverse until the gearbox exists (Phase 7):
	// holding brake while stopped drives backwards, holding throttle while reversing goes forward again.
	if (!in_reverse && brake_input > 0.1 && throttle_input < 0.1 && forward_speed < 0.5) {
		in_reverse = true;
	} else if (in_reverse && throttle_input > 0.1 && brake_input < 0.1 && forward_speed > -0.5) {
		in_reverse = false;
	}
	const double drive_pedal = in_reverse ? brake_input : throttle_input;
	const double brake_pedal = in_reverse ? throttle_input : brake_input;

	// Constant force at low speed, constant power at high speed.
	double drive_force = drive_pedal * Math::min(max_drive_force, max_power / Math::max(speed, 1.0));
	if (in_reverse) {
		drive_force *= -reverse_ratio;
	}

	// Less steering lock at speed so the keyboard isn't twitchy.
	const double speed_factor = Math::clamp(speed * 3.6 / steer_reduction_speed, 0.0, 1.0);
	const double steer_angle = steer_input * Math::deg_to_rad(Math::lerp(max_steer_angle, high_speed_steer_angle, speed_factor));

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
		if (!wheel.front && handbrake_input) {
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
	if (!esc_enabled || in_reverse || p_forward_speed < 5.0) {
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

void CarController::teleport_to_start() {
	_place_at(start_transform);
}

void CarController::_place_at(const Transform3D &p_transform) {
	set_global_transform(p_transform);
	set_linear_velocity(Vector3());
	set_angular_velocity(Vector3());
	reset_physics_interpolation();
	in_reverse = false;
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

	ADD_GROUP("Drive", "");
	BIND_FLOAT(max_drive_force, "0,20000,10,suffix:N");
	BIND_FLOAT(max_power, "0,1000000,1000,suffix:W");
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
}
