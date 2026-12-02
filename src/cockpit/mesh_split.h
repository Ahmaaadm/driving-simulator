#pragma once

#include <functional>
#include <vector>

#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/mesh.hpp>

// Splits a model mesh in two by triangle, so one part of it can move: a gear lever above its
// boot, a handbrake fused into the console. p_selected gets each triangle's centre in car space
// (p_to_car maps mesh space to car space); selected triangles go to r_selected, the rest to
// r_rest. Materials are kept per surface.
void split_mesh(const godot::Ref<godot::Mesh> &p_mesh, const godot::Transform3D &p_to_car,
		const std::function<bool(const godot::Vector3 &)> &p_selected,
		godot::Ref<godot::ArrayMesh> &r_selected, godot::Ref<godot::ArrayMesh> &r_rest);

// Same, but p_selected gets (surface, triangle index, triangle centre in car space).
void split_mesh_triangles(const godot::Ref<godot::Mesh> &p_mesh, const godot::Transform3D &p_to_car,
		const std::function<bool(int, int, const godot::Vector3 &)> &p_selected,
		godot::Ref<godot::ArrayMesh> &r_selected, godot::Ref<godot::ArrayMesh> &r_rest);

// For each triangle of a surface, the car-space bounds of the connected part it belongs to
// (triangles sharing vertex positions, welded at 1 mm): lets a cut take whole parts only.
std::vector<godot::AABB> part_bounds(const godot::Ref<godot::Mesh> &p_mesh, int p_surface, const godot::Transform3D &p_to_car);
