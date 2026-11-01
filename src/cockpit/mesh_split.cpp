#include "cockpit/mesh_split.h"

#include <godot_cpp/templates/hash_map.hpp>

using namespace godot;

namespace {
// Keeps only the vertices `p_triangles` use (each per-vertex array, whatever its stride), so a
// small piece cut from a big mesh has its own small bounds, not the whole original's.
Array compact(const Array &p_arrays, const PackedInt32Array &p_triangles, PackedInt32Array &r_indices) {
	const int vertex_count = PackedVector3Array(p_arrays[Mesh::ARRAY_VERTEX]).size();
	HashMap<int, int> remap;
	PackedInt32Array used; // old index of each new vertex
	r_indices.resize(p_triangles.size());
	for (int i = 0; i < p_triangles.size(); i++) {
		const int old = p_triangles[i];
		HashMap<int, int>::Iterator found = remap.find(old);
		int index;
		if (found) {
			index = found->value;
		} else {
			index = used.size();
			remap.insert(old, index);
			used.push_back(old);
		}
		r_indices.set(i, index);
	}
	Array result;
	result.resize(Mesh::ARRAY_MAX);
	for (int a = 0; a < Mesh::ARRAY_MAX; a++) {
		const Variant value = p_arrays[a];
		if (a == Mesh::ARRAY_INDEX || value.get_type() == Variant::NIL) {
			continue;
		}
		switch (value.get_type()) {
			case Variant::PACKED_VECTOR3_ARRAY: {
				const PackedVector3Array source = value;
				PackedVector3Array out;
				out.resize(used.size());
				for (int i = 0; i < used.size(); i++) {
					out.set(i, source[used[i]]);
				}
				result[a] = out;
			} break;
			case Variant::PACKED_VECTOR2_ARRAY: {
				const PackedVector2Array source = value;
				PackedVector2Array out;
				out.resize(used.size());
				for (int i = 0; i < used.size(); i++) {
					out.set(i, source[used[i]]);
				}
				result[a] = out;
			} break;
			case Variant::PACKED_COLOR_ARRAY: {
				const PackedColorArray source = value;
				PackedColorArray out;
				out.resize(used.size());
				for (int i = 0; i < used.size(); i++) {
					out.set(i, source[used[i]]);
				}
				result[a] = out;
			} break;
			case Variant::PACKED_FLOAT32_ARRAY: { // tangents (4 per vertex), weights, custom
				const PackedFloat32Array source = value;
				const int stride = vertex_count > 0 ? source.size() / vertex_count : 0;
				PackedFloat32Array out;
				out.resize(used.size() * stride);
				for (int i = 0; i < used.size(); i++) {
					for (int k = 0; k < stride; k++) {
						out.set(i * stride + k, source[used[i] * stride + k]);
					}
				}
				result[a] = out;
			} break;
			case Variant::PACKED_INT32_ARRAY: { // bones
				const PackedInt32Array source = value;
				const int stride = vertex_count > 0 ? source.size() / vertex_count : 0;
				PackedInt32Array out;
				out.resize(used.size() * stride);
				for (int i = 0; i < used.size(); i++) {
					for (int k = 0; k < stride; k++) {
						out.set(i * stride + k, source[used[i] * stride + k]);
					}
				}
				result[a] = out;
			} break;
			case Variant::PACKED_BYTE_ARRAY: { // custom channels in byte formats
				const PackedByteArray source = value;
				const int stride = vertex_count > 0 ? source.size() / vertex_count : 0;
				PackedByteArray out;
				out.resize(used.size() * stride);
				for (int i = 0; i < used.size(); i++) {
					for (int k = 0; k < stride; k++) {
						out.set(i * stride + k, source[used[i] * stride + k]);
					}
				}
				result[a] = out;
			} break;
			default:
				result[a] = value;
				break;
		}
	}
	return result;
}
} // namespace

void split_mesh(const Ref<Mesh> &p_mesh, const Transform3D &p_to_car, const std::function<bool(const Vector3 &)> &p_selected,
		Ref<ArrayMesh> &r_selected, Ref<ArrayMesh> &r_rest) {
	r_selected.instantiate();
	r_rest.instantiate();
	for (int s = 0; s < p_mesh->get_surface_count(); s++) {
		const Array arrays = p_mesh->surface_get_arrays(s);
		const PackedVector3Array vertices = arrays[Mesh::ARRAY_VERTEX];
		PackedInt32Array indices = arrays[Mesh::ARRAY_INDEX];
		if (indices.is_empty()) {
			for (int i = 0; i < vertices.size(); i++) {
				indices.push_back(i);
			}
		}

		PackedInt32Array selected;
		PackedInt32Array rest;
		for (int t = 0; t + 2 < indices.size(); t += 3) {
			const Vector3 centre = (p_to_car.xform(vertices[indices[t]]) + p_to_car.xform(vertices[indices[t + 1]]) +
										   p_to_car.xform(vertices[indices[t + 2]])) /
					3.0;
			PackedInt32Array &target = p_selected(centre) ? selected : rest;
			target.push_back(indices[t]);
			target.push_back(indices[t + 1]);
			target.push_back(indices[t + 2]);
		}

		for (const bool is_selected : { true, false }) {
			const PackedInt32Array &triangles = is_selected ? selected : rest;
			if (triangles.is_empty()) {
				continue;
			}
			PackedInt32Array indices_out;
			Array surface = compact(arrays, triangles, indices_out);
			surface[Mesh::ARRAY_INDEX] = indices_out;
			Ref<ArrayMesh> &target = is_selected ? r_selected : r_rest;
			target->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, surface);
			target->surface_set_material(target->get_surface_count() - 1, p_mesh->surface_get_material(s));
		}
	}
}
