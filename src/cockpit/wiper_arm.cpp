#include "cockpit/wiper_arm.h"

#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/core/math.hpp>

#include "camera/fpv_camera.h"
#include "vehicle/car_controller.h"
#include "world/weather.h"

using namespace godot;

void WiperArm::_ready() {
	car = CarController::find_from(this);
	ERR_FAIL_NULL_MSG(car, "WiperArm must be inside a CarController.");
	call_deferred("_setup");
}

void WiperArm::_setup() {
	const Transform3D car_inverse = car->get_global_transform().affine_inverse();
	for (int i = 0; i < parts.size(); i++) {
		Node3D *part = Object::cast_to<Node3D>(get_node_or_null(parts[i]));
		if (!part) {
			WARN_PRINT(vformat("WiperArm: %s not found.", parts[i]));
			continue;
		}
		nodes.push_back(part);
		rest.push_back(car_inverse * part->get_global_transform());
	}
}

void WiperArm::_process(double p_delta) {
	if (!car || nodes.empty()) {
		return;
	}
	// Only the car being driven wipes (the weather's wipers are the player's).
	double sweep = 0.0;
	FPVCamera *camera = Object::cast_to<FPVCamera>(get_tree()->get_first_node_in_group("fpv_camera"));
	Weather *weather = Object::cast_to<Weather>(get_tree()->get_first_node_in_group("weather"));
	if (weather && camera && camera->get_car() == car) {
		sweep = weather->get_wiper_sweep();
	}
	if (Math::abs(sweep - shown) < 1e-4 && shown == 0.0) {
		return;
	}
	shown = sweep;
	const Transform3D turn = Transform3D(Basis(axis.normalized(), Math::deg_to_rad(angle * sweep)), Vector3()).translated_local(-pivot).translated(pivot);
	const Transform3D car_transform = car->get_global_transform();
	for (size_t i = 0; i < nodes.size(); i++) {
		nodes[i]->set_global_transform(car_transform * turn * rest[i]);
	}
}

void WiperArm::_bind_methods() {
	ClassDB::bind_method(D_METHOD("_setup"), &WiperArm::_setup);
	ClassDB::bind_method(D_METHOD("set_parts", "parts"), &WiperArm::set_parts);
	ClassDB::bind_method(D_METHOD("get_parts"), &WiperArm::get_parts);
	ClassDB::bind_method(D_METHOD("set_pivot", "pivot"), &WiperArm::set_pivot);
	ClassDB::bind_method(D_METHOD("get_pivot"), &WiperArm::get_pivot);
	ClassDB::bind_method(D_METHOD("set_axis", "axis"), &WiperArm::set_axis);
	ClassDB::bind_method(D_METHOD("get_axis"), &WiperArm::get_axis);
	ClassDB::bind_method(D_METHOD("set_angle", "degrees"), &WiperArm::set_angle);
	ClassDB::bind_method(D_METHOD("get_angle"), &WiperArm::get_angle);
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "parts", PROPERTY_HINT_ARRAY_TYPE, "NodePath"), "set_parts", "get_parts");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "pivot", PROPERTY_HINT_NONE, "suffix:m"), "set_pivot", "get_pivot");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "axis"), "set_axis", "get_axis");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "angle", PROPERTY_HINT_RANGE, "-180,180,0.5"), "set_angle", "get_angle");
}
