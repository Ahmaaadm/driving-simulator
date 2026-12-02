#include "body/car_opening.h"

#include <godot_cpp/core/math.hpp>

#include "vehicle/car_controller.h"

using namespace godot;

void CarOpening::_ready() {
	car = CarController::find_from(this);
	ERR_FAIL_NULL_MSG(car, "CarOpening must be inside a CarController.");
	// The car is still adding its children right now, so move the meshes once the tree is ready.
	call_deferred("_setup");
}

void CarOpening::_setup() {
	// A hinge node directly under the car, so the part moves in car space.
	hinge = memnew(Node3D);
	hinge->set_name(String(get_name()) + "Hinge");
	hinge->set_physics_interpolation_mode(PHYSICS_INTERPOLATION_MODE_OFF);
	CarOpening *carrier = Object::cast_to<CarOpening>(get_node_or_null(follow));
	if (carrier && carrier->get_hinge()) {
		base = carrier->get_pivot();
		carrier->get_hinge()->add_child(hinge);
	} else {
		car->add_child(hinge);
	}
	hinge->set_transform(Transform3D(Basis(), pivot - base));
	for (int i = 0; i < parts.size(); i++) {
		Node3D *part = Object::cast_to<Node3D>(get_node_or_null(parts[i]));
		if (!part) {
			WARN_PRINT(vformat("CarOpening: %s not found.", parts[i]));
			continue;
		}
		part->reparent(hinge, true);
		part->set_physics_interpolation_mode(PHYSICS_INTERPOLATION_MODE_OFF);
	}
	shown = -1.0;
}

void CarOpening::_process(double p_delta) {
	if (!car || !hinge) {
		return;
	}
	const double open = car->get_opening(int(kind));
	if (open == shown) {
		return;
	}
	shown = open;
	const bool lid = kind == KIND_BONNET || kind == KIND_TRUNK || kind == KIND_DRIVER_DOOR;
	const double amount = lid ? open * open * (3.0 - 2.0 * open) : open; // smoothstep for lids
	Basis basis;
	if (angle != 0.0) {
		basis = Basis(axis.normalized(), Math::deg_to_rad(angle * amount));
	}
	hinge->set_transform(Transform3D(basis, pivot - base + rest_offset + slide * amount));
}

void CarOpening::_bind_methods() {
	ClassDB::bind_method(D_METHOD("_setup"), &CarOpening::_setup);
	ClassDB::bind_method(D_METHOD("set_kind", "kind"), &CarOpening::set_kind);
	ClassDB::bind_method(D_METHOD("get_kind"), &CarOpening::get_kind);
	ClassDB::bind_method(D_METHOD("set_parts", "parts"), &CarOpening::set_parts);
	ClassDB::bind_method(D_METHOD("get_parts"), &CarOpening::get_parts);
	ClassDB::bind_method(D_METHOD("set_pivot", "pivot"), &CarOpening::set_pivot);
	ClassDB::bind_method(D_METHOD("get_pivot"), &CarOpening::get_pivot);
	ClassDB::bind_method(D_METHOD("set_axis", "axis"), &CarOpening::set_axis);
	ClassDB::bind_method(D_METHOD("get_axis"), &CarOpening::get_axis);
	ClassDB::bind_method(D_METHOD("set_angle", "degrees"), &CarOpening::set_angle);
	ClassDB::bind_method(D_METHOD("get_angle"), &CarOpening::get_angle);
	ClassDB::bind_method(D_METHOD("set_rest_offset", "offset"), &CarOpening::set_rest_offset);
	ClassDB::bind_method(D_METHOD("get_rest_offset"), &CarOpening::get_rest_offset);
	ClassDB::bind_method(D_METHOD("set_follow", "path"), &CarOpening::set_follow);
	ClassDB::bind_method(D_METHOD("get_follow"), &CarOpening::get_follow);
	ClassDB::bind_method(D_METHOD("set_slide", "offset"), &CarOpening::set_slide);
	ClassDB::bind_method(D_METHOD("get_slide"), &CarOpening::get_slide);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "kind", PROPERTY_HINT_ENUM, "Driver window,Passenger window,Bonnet,Trunk,Driver door"), "set_kind", "get_kind");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "parts", PROPERTY_HINT_ARRAY_TYPE, "NodePath"), "set_parts", "get_parts");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "pivot", PROPERTY_HINT_NONE, "suffix:m"), "set_pivot", "get_pivot");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "axis"), "set_axis", "get_axis");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "angle", PROPERTY_HINT_RANGE, String::utf8("-120,120,0.5,suffix:°")), "set_angle", "get_angle");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "slide", PROPERTY_HINT_NONE, "suffix:m"), "set_slide", "get_slide");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "rest_offset", PROPERTY_HINT_NONE, "suffix:m"), "set_rest_offset", "get_rest_offset");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "follow"), "set_follow", "get_follow");

	BIND_ENUM_CONSTANT(KIND_DRIVER_WINDOW);
	BIND_ENUM_CONSTANT(KIND_PASSENGER_WINDOW);
	BIND_ENUM_CONSTANT(KIND_BONNET);
	BIND_ENUM_CONSTANT(KIND_TRUNK);
	BIND_ENUM_CONSTANT(KIND_DRIVER_DOOR);
}
