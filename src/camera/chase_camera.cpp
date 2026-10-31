#include "camera/chase_camera.h"

#include <godot_cpp/core/math.hpp>

using namespace godot;

void ChaseCamera::_ready() {
	// Moved every rendered frame from the target's interpolated transform.
	set_physics_interpolation_mode(PHYSICS_INTERPOLATION_MODE_OFF);

	if (target) {
		const Transform3D target_transform = target->get_global_transform();
		set_global_position(_desired_position(target_transform));
		look_at(target_transform.origin + Vector3(0, look_height, 0));
	}
}

void ChaseCamera::_process(double p_delta) {
	if (!target) {
		return;
	}

	const Transform3D target_transform = target->get_global_transform_interpolated();
	const double blend = 1.0 - Math::exp(-follow_speed * p_delta);
	set_global_position(get_global_position().lerp(_desired_position(target_transform), blend));
	look_at(target_transform.origin + Vector3(0, look_height, 0));
}

Vector3 ChaseCamera::_desired_position(const Transform3D &p_target) const {
	// Stay behind the target's heading, ignoring its pitch and roll.
	Vector3 forward = p_target.basis.get_column(2);
	forward.y = 0.0;
	if (forward.length_squared() < 0.001) {
		forward = Vector3(0, 0, 1);
	}
	return p_target.origin - forward.normalized() * distance + Vector3(0, height, 0);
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

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "target", PROPERTY_HINT_NODE_TYPE, "Node3D"), "set_target", "get_target");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "distance", PROPERTY_HINT_RANGE, "1,30,0.1,suffix:m"), "set_distance", "get_distance");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "height", PROPERTY_HINT_RANGE, "0,10,0.1,suffix:m"), "set_height", "get_height");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "follow_speed", PROPERTY_HINT_RANGE, "0.5,30,0.1"), "set_follow_speed", "get_follow_speed");
}
