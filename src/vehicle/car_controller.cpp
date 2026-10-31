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
} // namespace

void CarController::_ready() {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}

	for (int i = 0; i < get_child_count(); i++) {
		VehicleWheel3D *wheel = Object::cast_to<VehicleWheel3D>(get_child(i));
		if (wheel) {
			wheels.push_back(wheel);
		}
	}
	start_transform = get_global_transform();
}

void CarController::_physics_process(double p_delta) {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}

	_read_input(p_delta);
	_apply_wheel_forces(p_delta);
	_apply_resistance();
}

double CarController::get_forward_speed() const {
	return get_linear_velocity().dot(get_global_basis().get_column(2));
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
	}

	throttle_input = Math::move_toward(throttle_input, throttle_target, pedal_speed * p_delta);
	brake_input = Math::move_toward(brake_input, brake_target, pedal_speed * p_delta);

	// Steering returns to centre faster than it turns in.
	const bool returning = Math::abs(steer_target) < Math::abs(steer_input) || steer_target * steer_input < 0.0;
	const double steer_rate = returning ? steer_return_speed : steer_speed;
	steer_input = Math::move_toward(steer_input, steer_target, steer_rate * p_delta);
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
	const double steer_angle = Math::deg_to_rad(Math::lerp(max_steer_angle, high_speed_steer_angle, speed_factor));

	int driven_count = 0;
	int front_count = 0;
	int rear_count = 0;
	for (VehicleWheel3D *wheel : wheels) {
		driven_count += wheel->is_used_as_traction() ? 1 : 0;
		// Wheels in front of the body origin count as front axle.
		(wheel->get_position().z > 0.0 ? front_count : rear_count)++;
	}

	for (VehicleWheel3D *wheel : wheels) {
		const bool is_front = wheel->get_position().z > 0.0;

		double brake_force = 0.0;
		if (is_front && front_count > 0) {
			brake_force = brake_pedal * max_brake_force * brake_bias_front / front_count;
		} else if (!is_front && rear_count > 0) {
			brake_force = brake_pedal * max_brake_force * (1.0 - brake_bias_front) / rear_count;
			if (handbrake_input) {
				brake_force += handbrake_force / rear_count;
			}
		}

		// VehicleBody3D ignores brake on a wheel that has engine force, so braking cuts the drive.
		double engine_force = 0.0;
		if (wheel->is_used_as_traction() && brake_force == 0.0) {
			engine_force = drive_force / driven_count;
		}

		wheel->set_engine_force(engine_force);
		// VehicleBody3D's brake is a friction impulse per physics step, not a force.
		wheel->set_brake(brake_force * p_delta);
		if (wheel->is_used_as_steering()) {
			wheel->set_steering(steer_input * steer_angle);
		}
	}
}

void CarController::_apply_resistance() {
	const Vector3 velocity = get_linear_velocity();
	const double speed = velocity.length();
	if (speed < 0.01) {
		return;
	}

	const double drag = 0.5 * AIR_DENSITY * drag_coefficient * frontal_area * speed * speed;
	// Fade rolling resistance in near standstill so the car doesn't jitter.
	const double rolling = rolling_resistance * get_mass() * GRAVITY * Math::min(speed, 1.0);
	apply_central_force(-velocity / speed * (drag + rolling));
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
}

void CarController::_bind_methods() {
	ClassDB::bind_method(D_METHOD("reset_upright"), &CarController::reset_upright);
	ClassDB::bind_method(D_METHOD("teleport_to_start"), &CarController::teleport_to_start);
	ClassDB::bind_method(D_METHOD("get_speed_kmh"), &CarController::get_speed_kmh);
	ClassDB::bind_method(D_METHOD("get_forward_speed"), &CarController::get_forward_speed);
	ClassDB::bind_method(D_METHOD("get_throttle"), &CarController::get_throttle);
	ClassDB::bind_method(D_METHOD("get_brake"), &CarController::get_brake);
	ClassDB::bind_method(D_METHOD("get_steer"), &CarController::get_steer);
	ClassDB::bind_method(D_METHOD("is_in_reverse"), &CarController::is_in_reverse);

	ClassDB::bind_method(D_METHOD("set_max_drive_force", "value"), &CarController::set_max_drive_force);
	ClassDB::bind_method(D_METHOD("get_max_drive_force"), &CarController::get_max_drive_force);
	ClassDB::bind_method(D_METHOD("set_max_power", "value"), &CarController::set_max_power);
	ClassDB::bind_method(D_METHOD("get_max_power"), &CarController::get_max_power);
	ClassDB::bind_method(D_METHOD("set_max_brake_force", "value"), &CarController::set_max_brake_force);
	ClassDB::bind_method(D_METHOD("get_max_brake_force"), &CarController::get_max_brake_force);
	ClassDB::bind_method(D_METHOD("set_brake_bias_front", "value"), &CarController::set_brake_bias_front);
	ClassDB::bind_method(D_METHOD("get_brake_bias_front"), &CarController::get_brake_bias_front);
	ClassDB::bind_method(D_METHOD("set_handbrake_force", "value"), &CarController::set_handbrake_force);
	ClassDB::bind_method(D_METHOD("get_handbrake_force"), &CarController::get_handbrake_force);
	ClassDB::bind_method(D_METHOD("set_max_steer_angle", "value"), &CarController::set_max_steer_angle);
	ClassDB::bind_method(D_METHOD("get_max_steer_angle"), &CarController::get_max_steer_angle);
	ClassDB::bind_method(D_METHOD("set_high_speed_steer_angle", "value"), &CarController::set_high_speed_steer_angle);
	ClassDB::bind_method(D_METHOD("get_high_speed_steer_angle"), &CarController::get_high_speed_steer_angle);
	ClassDB::bind_method(D_METHOD("set_drag_coefficient", "value"), &CarController::set_drag_coefficient);
	ClassDB::bind_method(D_METHOD("get_drag_coefficient"), &CarController::get_drag_coefficient);
	ClassDB::bind_method(D_METHOD("set_frontal_area", "value"), &CarController::set_frontal_area);
	ClassDB::bind_method(D_METHOD("get_frontal_area"), &CarController::get_frontal_area);
	ClassDB::bind_method(D_METHOD("set_rolling_resistance", "value"), &CarController::set_rolling_resistance);
	ClassDB::bind_method(D_METHOD("get_rolling_resistance"), &CarController::get_rolling_resistance);

	ADD_GROUP("Drive", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_drive_force", PROPERTY_HINT_RANGE, "0,20000,10,suffix:N"), "set_max_drive_force", "get_max_drive_force");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_power", PROPERTY_HINT_RANGE, "0,1000000,1000,suffix:W"), "set_max_power", "get_max_power");
	ADD_GROUP("Brakes", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_brake_force", PROPERTY_HINT_RANGE, "0,50000,100,suffix:N"), "set_max_brake_force", "get_max_brake_force");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "brake_bias_front", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_brake_bias_front", "get_brake_bias_front");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "handbrake_force", PROPERTY_HINT_RANGE, "0,30000,100,suffix:N"), "set_handbrake_force", "get_handbrake_force");
	ADD_GROUP("Steering", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_steer_angle", PROPERTY_HINT_RANGE, "1,60,0.5,suffix:°"), "set_max_steer_angle", "get_max_steer_angle");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "high_speed_steer_angle", PROPERTY_HINT_RANGE, "1,60,0.5,suffix:°"), "set_high_speed_steer_angle", "get_high_speed_steer_angle");
	ADD_GROUP("Resistance", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "drag_coefficient", PROPERTY_HINT_RANGE, "0,2,0.01"), "set_drag_coefficient", "get_drag_coefficient");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "frontal_area", PROPERTY_HINT_RANGE, "0,10,0.05,suffix:m²"), "set_frontal_area", "get_frontal_area");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "rolling_resistance", PROPERTY_HINT_RANGE, "0,0.1,0.001"), "set_rolling_resistance", "get_rolling_resistance");
}
