#include "cockpit/part_cutter.h"

#include <godot_cpp/classes/mesh_instance3d.hpp>

#include "cockpit/mesh_split.h"
#include "vehicle/car_controller.h"

using namespace godot;

void PartCutter::_ready() {
	CarController *car = CarController::find_from(this);
	ERR_FAIL_NULL_MSG(car, "PartCutter must be inside a CarController.");
	set_physics_interpolation_mode(PHYSICS_INTERPOLATION_MODE_OFF);

	// Now, not deferred: the components that use the piece look for it in their own setup.
	const Transform3D car_inverse = car->get_global_transform().affine_inverse();
	const AABB box = cut_box;
	for (int i = 0; i < parts.size(); i++) {
		MeshInstance3D *mesh = Object::cast_to<MeshInstance3D>(get_node_or_null(parts[i]));
		if (!mesh || mesh->get_mesh().is_null()) {
			WARN_PRINT(vformat("PartCutter %s: %s is not a mesh.", get_name(), parts[i]));
			continue;
		}
		Ref<ArrayMesh> piece_mesh;
		Ref<ArrayMesh> rest_mesh;
		split_mesh(mesh->get_mesh(), car_inverse * mesh->get_global_transform(),
				[box](const Vector3 &p_centre) { return box.has_point(p_centre); }, piece_mesh, rest_mesh);
		if (piece_mesh.is_null() || piece_mesh->get_surface_count() == 0) {
			continue;
		}
		for (int s = 0; s < piece_mesh->get_surface_count(); s++) {
			cut_triangles += piece_mesh->surface_get_array_index_len(s) / 3;
		}
		MeshInstance3D *piece = memnew(MeshInstance3D);
		piece->set_name(i == 0 ? String("Piece") : vformat("Piece%d", i + 1));
		piece->set_mesh(piece_mesh);
		// Keep any material overrides the model mesh had.
		for (int s = 0; s < mesh->get_surface_override_material_count() && s < piece_mesh->get_surface_count(); s++) {
			piece->set_surface_override_material(s, mesh->get_surface_override_material(s));
		}
		piece->set_physics_interpolation_mode(PHYSICS_INTERPOLATION_MODE_OFF);
		add_child(piece);
		piece->set_global_transform(mesh->get_global_transform());
		mesh->set_mesh(rest_mesh);
	}
	if (cut_triangles == 0) {
		WARN_PRINT(vformat("PartCutter %s: nothing inside the cut box.", get_name()));
	}
}

void PartCutter::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_parts", "parts"), &PartCutter::set_parts);
	ClassDB::bind_method(D_METHOD("get_parts"), &PartCutter::get_parts);
	ClassDB::bind_method(D_METHOD("set_cut_box", "box"), &PartCutter::set_cut_box);
	ClassDB::bind_method(D_METHOD("get_cut_box"), &PartCutter::get_cut_box);
	ClassDB::bind_method(D_METHOD("get_cut_triangles"), &PartCutter::get_cut_triangles);

	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "parts", PROPERTY_HINT_ARRAY_TYPE, "NodePath"), "set_parts", "get_parts");
	ADD_PROPERTY(PropertyInfo(Variant::AABB, "cut_box", PROPERTY_HINT_NONE, "suffix:m"), "set_cut_box", "get_cut_box");
}
