#include "camera/chase_camera.h"
#include "vehicle/car_controller.h"

#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/input_event_mouse_button.hpp>
#include <godot_cpp/classes/input_event_mouse_motion.hpp>
#include <godot_cpp/classes/rigid_body3d.hpp>
#include <godot_cpp/core/math.hpp>

using namespace godot;

namespace {
// Total camera elevation limits (base angle + mouse), so the camera never goes under the ground.
constexpr double MIN_PITCH = 0.05;
constexpr double MAX_PITCH = 1.3;
constexpr double RECENTER_MIN_SPEED = 2.0; // m/s; stay where the player left it while parked
} // namespace

void ChaseCamera::_ready() {
	Node3D *target = target_ref.get();
	// Moved every rendered frame from the target's interpolated transform.
	set_physics_interpolation_mode(PHYSICS_INTERPOLATION_MODE_OFF);

	if (target) {
		const Transform3D target_transform = target->get_global_transform();
		follow_yaw = _heading(target_transform);
		_place(target_transform);
	}
}

void ChaseCamera::_unhandled_input(const Ref<InputEvent> &p_event) {
	if (!is_current()) {
		return;
	}
	Input *input = Input::get_singleton();

	const Ref<InputEventMouseButton> button = p_event;
	if (button.is_valid() && button->is_pressed() && button->get_button_index() == MOUSE_BUTTON_LEFT) {
		input->set_mouse_mode(Input::MOUSE_MODE_CAPTURED);
		return;
	}
	if (p_event->is_action_pressed("ui_cancel")) {
		input->set_mouse_mode(Input::MOUSE_MODE_VISIBLE);
		return;
	}

	const Ref<InputEventMouseMotion> motion = p_event;
	if (motion.is_valid() && input->get_mouse_mode() == Input::MOUSE_MODE_CAPTURED) {
		const Vector2 relative = motion->get_relative();
		const double base_pitch = Math::atan2(height, distance);
		orbit_yaw = Math::wrapf(orbit_yaw - Math::deg_to_rad(relative.x * mouse_sensitivity), -Math::PI, Math::PI);
		orbit_pitch = Math::clamp(orbit_pitch + Math::deg_to_rad(relative.y * mouse_sensitivity), MIN_PITCH - base_pitch, MAX_PITCH - base_pitch);
		idle_time = 0.0;
	}
}

void ChaseCamera::_process(double p_delta) {
	Node3D *target = target_ref.get();
	if (!target) {
		return;
	}

	const Transform3D target_transform = target->get_global_transform_interpolated();
	follow_yaw = Math::lerp_angle(follow_yaw, _heading(target_transform), 1.0 - Math::exp(-follow_speed * p_delta));

	idle_time += p_delta;
	const RigidBody3D *body = Object::cast_to<RigidBody3D>(target);
	const bool moving = !body || body->get_linear_velocity().length() > RECENTER_MIN_SPEED;
	if (idle_time > recenter_delay && moving) {
		const double blend = 1.0 - Math::exp(-recenter_speed * p_delta);
		orbit_yaw = Math::lerp_angle(orbit_yaw, 0.0, blend);
		orbit_pitch = Math::lerp(orbit_pitch, 0.0, blend);
	}

	// Reversing: swing round to the front, looking back the way the car is going.
	const CarController *car = Object::cast_to<CarController>(target);
	reverse_yaw = Math::lerp(reverse_yaw, car && car->is_in_reverse() ? Math::PI : 0.0, 1.0 - Math::exp(-2.5 * p_delta));
	_place(target_transform);
}

void ChaseCamera::_place(const Transform3D &p_target) {
	// Orbit on a sphere around the target: behind its (smoothed) heading, plus the mouse offset.
	const double radius = Math::sqrt(distance * distance + height * height);
	const double pitch = Math::atan2(height, distance) + orbit_pitch;
	const double yaw = follow_yaw + orbit_yaw + reverse_yaw;
	const Vector3 behind = -Vector3(Math::sin(yaw), 0.0, Math::cos(yaw));
	const Vector3 offset = behind * Math::cos(pitch) * radius + Vector3(0, Math::sin(pitch) * radius, 0);

	set_global_position(p_target.origin + offset);
	look_at(p_target.origin + Vector3(0, look_height, 0));
}

double ChaseCamera::_heading(const Transform3D &p_target) {
	// Yaw of the target's +Z (forward for VehicleBody3D), ignoring its pitch and roll.
	const Vector3 forward = p_target.basis.get_column(2);
	return Math::atan2(forward.x, forward.z);
}

void ChaseCamera::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_target", "target"), &ChaseCamera::set_target);
	ClassDB::bind_method(D_METHOD("get_target"), &ChaseCamera::get_target);
	ClassDB::bind_method(D_METHOD("set_distance", "distance"), &ChaseCamera::set_distance);
	ClassDB::bind_method(D_METHOD("get_distance"), &ChaseCamera::get_distance);
	ClassDB::bind_method(D_METHOD("set_height", "height"), &ChaseCamera::set_height);
	ClassDB::bind_method(D_METHOD("get_height"), &ChaseCamera::get_height);
	ClassDB::bind_method(D_METHOD("set_follow_speed", "speed"), &ChaseCamera::set_follow_speed);
	ClassDB::bind_method(D_METHOD("get_follow_speed"), &ChaseCamera::get_follow_speed);
	ClassDB::bind_method(D_METHOD("set_mouse_sensitivity", "sensitivity"), &ChaseCamera::set_mouse_sensitivity);
	ClassDB::bind_method(D_METHOD("get_mouse_sensitivity"), &ChaseCamera::get_mouse_sensitivity);
	ClassDB::bind_method(D_METHOD("set_recenter_delay", "delay"), &ChaseCamera::set_recenter_delay);
	ClassDB::bind_method(D_METHOD("get_recenter_delay"), &ChaseCamera::get_recenter_delay);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "target", PROPERTY_HINT_NODE_TYPE, "Node3D"), "set_target", "get_target");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "distance", PROPERTY_HINT_RANGE, "1,30,0.1,suffix:m"), "set_distance", "get_distance");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "height", PROPERTY_HINT_RANGE, "0,10,0.1,suffix:m"), "set_height", "get_height");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "follow_speed", PROPERTY_HINT_RANGE, "0.5,30,0.1"), "set_follow_speed", "get_follow_speed");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "mouse_sensitivity", PROPERTY_HINT_RANGE, String::utf8("0.01,1,0.01,suffix:°/px")), "set_mouse_sensitivity", "get_mouse_sensitivity");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "recenter_delay", PROPERTY_HINT_RANGE, "0,10,0.1,suffix:s"), "set_recenter_delay", "get_recenter_delay");
}
