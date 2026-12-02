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
		const Transform3D to_car = car_inverse * mesh->get_global_transform();
		if (whole_parts) {
			std::vector<std::vector<AABB>> bounds;
			for (int s = 0; s < mesh->get_mesh()->get_surface_count(); s++) {
				bounds.push_back(part_bounds(mesh->get_mesh(), s, to_car));
			}
			const AABB inside = box.grow(0.002);
			split_mesh_triangles(mesh->get_mesh(), to_car, [&bounds, inside](int p_surface, int p_triangle, const Vector3 &) {
				return inside.encloses(bounds[p_surface][p_triangle]);
			}, piece_mesh, rest_mesh);
		} else {
			// A tilted box: test each triangle in the box's own frame (turned about its centre).
			const Vector3 centre = box.get_center();
			const Basis untilt = Basis::from_euler(cut_tilt * (Math::PI / 180.0)).inverse();
			// With cut_radius: a cylinder along the box's (tilted) Z instead of the box's X / Y.
			const double radius = cut_radius;
			split_mesh(mesh->get_mesh(), to_car, [box, centre, untilt, radius](const Vector3 &p_centre) {
				const Vector3 local = untilt.xform(p_centre - centre);
				if (radius > 0.0) {
					return Math::abs(local.z) <= box.size.z * 0.5 && Vector2(local.x, local.y).length() <= radius;
				}
				return box.has_point(centre + local);
			}, piece_mesh, rest_mesh);
		}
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
		if (i < piece_materials.size() && Object::cast_to<Material>(piece_materials[i])) {
			piece->set_material_override(piece_materials[i]);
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
	ClassDB::bind_method(D_METHOD("set_cut_tilt", "degrees"), &PartCutter::set_cut_tilt);
	ClassDB::bind_method(D_METHOD("get_cut_tilt"), &PartCutter::get_cut_tilt);
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "cut_tilt", PROPERTY_HINT_NONE, "suffix:°"), "set_cut_tilt", "get_cut_tilt");
	ClassDB::bind_method(D_METHOD("set_cut_radius", "metres"), &PartCutter::set_cut_radius);
	ClassDB::bind_method(D_METHOD("get_cut_radius"), &PartCutter::get_cut_radius);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cut_radius", PROPERTY_HINT_RANGE, "0,1,0.005,suffix:m"), "set_cut_radius", "get_cut_radius");
	ClassDB::bind_method(D_METHOD("set_whole_parts", "on"), &PartCutter::set_whole_parts);
	ClassDB::bind_method(D_METHOD("get_whole_parts"), &PartCutter::get_whole_parts);
	ClassDB::bind_method(D_METHOD("set_piece_materials", "materials"), &PartCutter::set_piece_materials);
	ClassDB::bind_method(D_METHOD("get_piece_materials"), &PartCutter::get_piece_materials);

	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "parts", PROPERTY_HINT_ARRAY_TYPE, "NodePath"), "set_parts", "get_parts");
	ADD_PROPERTY(PropertyInfo(Variant::AABB, "cut_box", PROPERTY_HINT_NONE, "suffix:m"), "set_cut_box", "get_cut_box");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "whole_parts"), "set_whole_parts", "get_whole_parts");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "piece_materials", PROPERTY_HINT_ARRAY_TYPE, "Material"), "set_piece_materials", "get_piece_materials");
}
