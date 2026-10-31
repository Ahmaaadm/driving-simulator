#include "vehicle/wheel_meshes.h"

#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/vehicle_wheel3d.hpp>

#include "vehicle/car_controller.h"

using namespace godot;

void WheelMeshes::_ready() {
	// The wheel is still adding its children right now, so move the meshes once the tree is ready.
	call_deferred("_collect");
}

void WheelMeshes::_collect() {
	Node3D *model = model_ref.get();
	VehicleWheel3D *wheel = Object::cast_to<VehicleWheel3D>(get_parent());
	const CarController *car = CarController::find_from(this);
	ERR_FAIL_NULL_MSG(wheel, "WheelMeshes must be a child of a VehicleWheel3D.");
	ERR_FAIL_NULL_MSG(car, "WheelMeshes must be inside a CarController.");
	ERR_FAIL_NULL_MSG(model, "WheelMeshes needs the car model to take the wheel from.");

	const Transform3D car_transform = car->get_global_transform();
	const Vector3 hub_world = car_transform.xform(hub);

	// A pivot at the hub: CarController moves the wheel's children to the real wheel centre each
	// frame, and the meshes keep their offsets from the hub.
	Node3D *pivot = memnew(Node3D);
	pivot->set_name("ModelWheel");
	pivot->set_physics_interpolation_mode(PHYSICS_INTERPOLATION_MODE_OFF);
	wheel->add_child(pivot);
	pivot->set_global_transform(Transform3D(car_transform.basis, hub_world));

	int taken = 0;
	const TypedArray<Node> meshes = model->find_children("*", "MeshInstance3D", true, false);
	for (int i = 0; i < meshes.size(); i++) {
		MeshInstance3D *mesh = Object::cast_to<MeshInstance3D>(meshes[i]);
		const AABB box = mesh->get_global_transform().xform(mesh->get_aabb());
		if (box.get_center().distance_to(hub_world) < search_radius) {
			mesh->reparent(pivot, true);
			taken++;
		}
	}
	if (taken == 0) {
		WARN_PRINT(vformat("WheelMeshes on %s found no model meshes near hub %s.", wheel->get_name(), hub));
	}
}

void WheelMeshes::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_model", "model"), &WheelMeshes::set_model);
	ClassDB::bind_method(D_METHOD("get_model"), &WheelMeshes::get_model);
	ClassDB::bind_method(D_METHOD("set_hub", "hub"), &WheelMeshes::set_hub);
	ClassDB::bind_method(D_METHOD("get_hub"), &WheelMeshes::get_hub);
	ClassDB::bind_method(D_METHOD("set_search_radius", "radius"), &WheelMeshes::set_search_radius);
	ClassDB::bind_method(D_METHOD("get_search_radius"), &WheelMeshes::get_search_radius);
	ClassDB::bind_method(D_METHOD("_collect"), &WheelMeshes::_collect);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "model", PROPERTY_HINT_NODE_TYPE, "Node3D"), "set_model", "get_model");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "hub", PROPERTY_HINT_NONE, "suffix:m"), "set_hub", "get_hub");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "search_radius", PROPERTY_HINT_RANGE, "0.01,1,0.01,suffix:m"), "set_search_radius", "get_search_radius");
}
