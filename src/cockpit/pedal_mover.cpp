#include "cockpit/pedal_mover.h"

#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/core/math.hpp>

#include "cockpit/mesh_split.h"
#include "vehicle/car_controller.h"

using namespace godot;

void PedalMover::_ready() {
	car = CarController::find_from(this);
	ERR_FAIL_NULL_MSG(car, "PedalMover must be inside a CarController.");
	// The car is still adding its children right now, so move the meshes once the tree is ready.
	call_deferred("_setup");
}

void PedalMover::_setup() {
	// A hinge node directly under the car, so the pedal turns in car space.
	hinge = memnew(Node3D);
	hinge->set_name(String(get_name()) + "Hinge");
	hinge->set_physics_interpolation_mode(PHYSICS_INTERPOLATION_MODE_OFF);
	car->add_child(hinge);
	hinge->set_transform(Transform3D(Basis(), pivot));

	Ref<StandardMaterial3D> paint;
	if (color.a > 0.0) {
		paint.instantiate();
		paint->set_albedo(color);
		paint->set_metallic(0.6);
		paint->set_roughness(0.35);
	}

	const Transform3D car_inverse = car->get_global_transform().affine_inverse();
	for (int i = 0; i < parts.size(); i++) {
		Node3D *part = Object::cast_to<Node3D>(get_node_or_null(parts[i]));
		if (!part) {
			WARN_PRINT(vformat("PedalMover: %s not found.", parts[i]));
			continue;
		}
		MeshInstance3D *mesh = Object::cast_to<MeshInstance3D>(part);
		if (cut_box.has_volume() && mesh && mesh->get_mesh().is_valid()) {
			// Cut the control out of the bigger mesh; the rest of it stays where it is.
			Ref<ArrayMesh> moving_mesh;
			Ref<ArrayMesh> still_mesh;
			const AABB box = cut_box;
			split_mesh(mesh->get_mesh(), car_inverse * mesh->get_global_transform(),
					[box](const Vector3 &p_centre) { return box.has_point(p_centre); }, moving_mesh, still_mesh);
			MeshInstance3D *moving = memnew(MeshInstance3D);
			moving->set_name(String(mesh->get_name()) + "_moving");
			moving->set_mesh(moving_mesh);
			moving->set_physics_interpolation_mode(PHYSICS_INTERPOLATION_MODE_OFF);
			hinge->add_child(moving);
			moving->set_global_transform(mesh->get_global_transform());
			mesh->set_mesh(still_mesh);
			part = moving;
		} else {
			part->reparent(hinge, true);
			part->set_physics_interpolation_mode(PHYSICS_INTERPOLATION_MODE_OFF);
		}
		if (paint.is_valid()) {
			TypedArray<Node> meshes = part->find_children("*", "MeshInstance3D", true, false);
			meshes.push_back(part);
			for (int m = 0; m < meshes.size(); m++) {
				if (MeshInstance3D *instance = Object::cast_to<MeshInstance3D>(meshes[m])) {
					instance->set_material_override(paint);
				}
			}
		}
	}
}

void PedalMover::_process(double p_delta) {
	if (!car || !hinge) {
		return;
	}
	double pressed = 0.0;
	switch (source) {
		case SOURCE_THROTTLE:
			pressed = car->get_throttle();
			break;
		case SOURCE_BRAKE:
			pressed = car->get_brake();
			break;
		case SOURCE_CLUTCH:
			pressed = car->get_clutch_pedal();
			break;
		case SOURCE_HANDBRAKE:
			pressed = car->is_handbrake_on() ? 1.0 : 0.0;
			break;
	}
	// Pedals already arrive smoothed; the on/off handbrake gets a quick pull.
	shown = Math::move_toward(shown, Math::clamp(pressed, 0.0, 1.0), p_delta / 0.15);
	if (source != SOURCE_HANDBRAKE) {
		shown = Math::clamp(pressed, 0.0, 1.0);
	}
	hinge->set_basis(Basis(axis.normalized(), Math::deg_to_rad(travel * shown)));
}

void PedalMover::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_source", "source"), &PedalMover::set_source);
	ClassDB::bind_method(D_METHOD("get_source"), &PedalMover::get_source);
	ClassDB::bind_method(D_METHOD("set_parts", "parts"), &PedalMover::set_parts);
	ClassDB::bind_method(D_METHOD("get_parts"), &PedalMover::get_parts);
	ClassDB::bind_method(D_METHOD("set_pivot", "pivot"), &PedalMover::set_pivot);
	ClassDB::bind_method(D_METHOD("get_pivot"), &PedalMover::get_pivot);
	ClassDB::bind_method(D_METHOD("set_axis", "axis"), &PedalMover::set_axis);
	ClassDB::bind_method(D_METHOD("get_axis"), &PedalMover::get_axis);
	ClassDB::bind_method(D_METHOD("set_travel", "degrees"), &PedalMover::set_travel);
	ClassDB::bind_method(D_METHOD("get_travel"), &PedalMover::get_travel);
	ClassDB::bind_method(D_METHOD("_setup"), &PedalMover::_setup);

	ClassDB::bind_method(D_METHOD("set_cut_box", "box"), &PedalMover::set_cut_box);
	ClassDB::bind_method(D_METHOD("get_cut_box"), &PedalMover::get_cut_box);
	ClassDB::bind_method(D_METHOD("set_color", "color"), &PedalMover::set_color);
	ClassDB::bind_method(D_METHOD("get_color"), &PedalMover::get_color);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "source", PROPERTY_HINT_ENUM, "Throttle,Brake,Clutch,Handbrake"), "set_source", "get_source");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "parts", PROPERTY_HINT_ARRAY_TYPE, "NodePath"), "set_parts", "get_parts");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "pivot", PROPERTY_HINT_NONE, "suffix:m"), "set_pivot", "get_pivot");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "axis"), "set_axis", "get_axis");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "travel", PROPERTY_HINT_RANGE, String::utf8("-60,60,0.5,suffix:°")), "set_travel", "get_travel");
	ADD_PROPERTY(PropertyInfo(Variant::AABB, "cut_box", PROPERTY_HINT_NONE, "suffix:m"), "set_cut_box", "get_cut_box");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "color"), "set_color", "get_color");

	BIND_ENUM_CONSTANT(SOURCE_THROTTLE);
	BIND_ENUM_CONSTANT(SOURCE_BRAKE);
	BIND_ENUM_CONSTANT(SOURCE_CLUTCH);
	BIND_ENUM_CONSTANT(SOURCE_HANDBRAKE);
}
