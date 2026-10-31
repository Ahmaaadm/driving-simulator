#include "cockpit/gear_lever.h"

#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/core/math.hpp>

#include "vehicle/car_controller.h"

using namespace godot;

void GearLever::_ready() {
	car = CarController::find_from(this);
	ERR_FAIL_NULL_MSG(car, "GearLever must be inside a CarController.");
	// The car is still adding its children right now, so build the lever once the tree is ready.
	call_deferred("_setup");
}

void GearLever::_setup() {
	// The moving part hangs from a pivot node directly under the car, so it can be turned in car space.
	lever = memnew(Node3D);
	lever->set_name("GearLeverPivot");
	lever->set_physics_interpolation_mode(PHYSICS_INTERPOLATION_MODE_OFF);
	car->add_child(lever);
	lever->set_transform(Transform3D(Basis(), pivot));

	const Transform3D car_inverse = car->get_global_transform().affine_inverse();
	for (int p = 0; p < parts.size(); p++) {
		MeshInstance3D *part = Object::cast_to<MeshInstance3D>(get_node_or_null(parts[p]));
		if (!part || part->get_mesh().is_null()) {
			WARN_PRINT(vformat("GearLever: %s is not a MeshInstance3D with a mesh.", parts[p]));
			continue;
		}
		if (split_height < 0.0) {
			part->reparent(lever, true);
			continue;
		}

		// Split the mesh by triangle: above split_height moves with the lever, below stays put.
		const Ref<Mesh> source = part->get_mesh();
		const Transform3D to_car = car_inverse * part->get_global_transform();
		Ref<ArrayMesh> moving_mesh;
		moving_mesh.instantiate();
		Ref<ArrayMesh> still_mesh;
		still_mesh.instantiate();
		for (int s = 0; s < source->get_surface_count(); s++) {
			const Array arrays = source->surface_get_arrays(s);
			const PackedVector3Array vertices = arrays[Mesh::ARRAY_VERTEX];
			PackedInt32Array indices = arrays[Mesh::ARRAY_INDEX];
			if (indices.is_empty()) {
				for (int i = 0; i < vertices.size(); i++) {
					indices.push_back(i);
				}
			}
			PackedInt32Array upper;
			PackedInt32Array lower;
			for (int t = 0; t + 2 < indices.size(); t += 3) {
				const double centre_height = (to_car.xform(vertices[indices[t]]).y + to_car.xform(vertices[indices[t + 1]]).y +
													 to_car.xform(vertices[indices[t + 2]]).y) / 3.0;
				PackedInt32Array &target = centre_height > split_height ? upper : lower;
				target.push_back(indices[t]);
				target.push_back(indices[t + 1]);
				target.push_back(indices[t + 2]);
			}
			for (const bool moving : { true, false }) {
				const PackedInt32Array &triangles = moving ? upper : lower;
				if (triangles.is_empty()) {
					continue;
				}
				Array surface = arrays.duplicate();
				surface[Mesh::ARRAY_INDEX] = triangles;
				Ref<ArrayMesh> &target = moving ? moving_mesh : still_mesh;
				target->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, surface);
				target->surface_set_material(target->get_surface_count() - 1, source->surface_get_material(s));
			}
		}

		MeshInstance3D *moving_part = memnew(MeshInstance3D);
		moving_part->set_name(String(part->get_name()) + "_moving");
		moving_part->set_mesh(moving_mesh);
		moving_part->set_physics_interpolation_mode(PHYSICS_INTERPOLATION_MODE_OFF);
		lever->add_child(moving_part);
		moving_part->set_global_transform(part->get_global_transform());
		part->set_mesh(still_mesh);
	}
}

Vector2 GearLever::_gate_position(int p_gear) const {
	const String name = p_gear < 0 ? String("R") : String::num_int64(p_gear);
	const PackedStringArray rows = pattern.split("/");
	for (int r = 0; r < rows.size(); r++) {
		const PackedStringArray columns = rows[r].split(",");
		for (int c = 0; c < columns.size(); c++) {
			if (columns[c].strip_edges() == name) {
				// Columns centred on the neutral line; the top row is pushed forward.
				const double column = c - (columns.size() - 1) * 0.5;
				const double row = rows.size() == 1 ? 0.0 : (r == 0 ? 1.0 : (r == rows.size() - 1 ? -1.0 : 0.0));
				return Vector2(column, row);
			}
		}
	}
	return Vector2(); // neutral
}

void GearLever::_process(double p_delta) {
	if (!car || !lever) {
		return;
	}

	// Like a real H-pattern: to change column, come back to the neutral line first.
	const Vector2 target = _gate_position(car->get_gear());
	const double step = move_speed * p_delta;
	if (Math::abs(position.x - target.x) > 0.001) {
		if (Math::abs(position.y) > 0.001) {
			position.y = Math::move_toward(double(position.y), 0.0, step);
		} else {
			position.x = Math::move_toward(double(position.x), double(target.x), step);
		}
	} else {
		position.y = Math::move_toward(double(position.y), double(target.y), step);
	}

	// Columns to the driver's left lean the knob toward +X; forward rows toward +Z.
	const Basis lean = Basis(Vector3(0, 0, 1), Math::deg_to_rad(position.x * side_angle)) *
			Basis(Vector3(1, 0, 0), Math::deg_to_rad(position.y * throw_angle));
	lever->set_basis(lean);
}

void GearLever::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_parts", "parts"), &GearLever::set_parts);
	ClassDB::bind_method(D_METHOD("get_parts"), &GearLever::get_parts);
	ClassDB::bind_method(D_METHOD("set_pivot", "pivot"), &GearLever::set_pivot);
	ClassDB::bind_method(D_METHOD("get_pivot"), &GearLever::get_pivot);
	ClassDB::bind_method(D_METHOD("set_split_height", "height"), &GearLever::set_split_height);
	ClassDB::bind_method(D_METHOD("get_split_height"), &GearLever::get_split_height);
	ClassDB::bind_method(D_METHOD("set_pattern", "pattern"), &GearLever::set_pattern);
	ClassDB::bind_method(D_METHOD("get_pattern"), &GearLever::get_pattern);
	ClassDB::bind_method(D_METHOD("set_side_angle", "degrees"), &GearLever::set_side_angle);
	ClassDB::bind_method(D_METHOD("get_side_angle"), &GearLever::get_side_angle);
	ClassDB::bind_method(D_METHOD("set_throw_angle", "degrees"), &GearLever::set_throw_angle);
	ClassDB::bind_method(D_METHOD("get_throw_angle"), &GearLever::get_throw_angle);
	ClassDB::bind_method(D_METHOD("_setup"), &GearLever::_setup);

	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "parts", PROPERTY_HINT_ARRAY_TYPE, "NodePath"), "set_parts", "get_parts");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "pivot", PROPERTY_HINT_NONE, "suffix:m"), "set_pivot", "get_pivot");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "split_height", PROPERTY_HINT_RANGE, "-1,3,0.005,suffix:m"), "set_split_height", "get_split_height");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "pattern"), "set_pattern", "get_pattern");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "side_angle", PROPERTY_HINT_RANGE, String::utf8("0,45,0.5,suffix:°")), "set_side_angle", "get_side_angle");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "throw_angle", PROPERTY_HINT_RANGE, String::utf8("0,45,0.5,suffix:°")), "set_throw_angle", "get_throw_angle");
}
