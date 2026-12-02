#include "cockpit/mesh_split.h"

#include <godot_cpp/templates/hash_map.hpp>

using namespace godot;

namespace {
// The custom channels' formats of a surface (float or byte): a rebuilt surface must say so, or
// Godot assumes bytes and rejects float data.
BitField<Mesh::ArrayFormat> custom_format(const Ref<Mesh> &p_mesh, int p_surface) {
	const Ref<ArrayMesh> array_mesh = p_mesh;
	if (array_mesh.is_null()) {
		return 0;
	}
	int64_t mask = 0;
	for (int c = 0; c < 4; c++) {
		mask |= int64_t(Mesh::ARRAY_FORMAT_CUSTOM_MASK) << (Mesh::ARRAY_FORMAT_CUSTOM_BASE + c * Mesh::ARRAY_FORMAT_CUSTOM_BITS);
	}
	return int64_t(array_mesh->surface_get_format(p_surface)) & mask;
}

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
	split_mesh_triangles(p_mesh, p_to_car, [&p_selected](int, int, const Vector3 &p_centre) { return p_selected(p_centre); }, r_selected, r_rest);
}

std::vector<AABB> part_bounds(const Ref<Mesh> &p_mesh, int p_surface, const Transform3D &p_to_car) {
	const Array arrays = p_mesh->surface_get_arrays(p_surface);
	const PackedVector3Array vertices = arrays[Mesh::ARRAY_VERTEX];
	PackedInt32Array indices = arrays[Mesh::ARRAY_INDEX];
	if (indices.is_empty()) {
		for (int i = 0; i < vertices.size(); i++) {
			indices.push_back(i);
		}
	}
	// Weld vertices by position, then union-find over triangles.
	HashMap<Vector3i, int> welded;
	std::vector<int> weld(vertices.size());
	for (int i = 0; i < vertices.size(); i++) {
		const Vector3 v = vertices[i];
		const Vector3i key(int(Math::round(v.x * 1000.0)), int(Math::round(v.y * 1000.0)), int(Math::round(v.z * 1000.0)));
		HashMap<Vector3i, int>::Iterator found = welded.find(key);
		if (found) {
			weld[i] = found->value;
		} else {
			weld[i] = welded.size();
			welded.insert(key, weld[i]);
		}
	}
	std::vector<int> parent(welded.size());
	for (int i = 0; i < int(parent.size()); i++) {
		parent[i] = i;
	}
	auto find = [&parent](int p_i) {
		while (parent[p_i] != p_i) {
			parent[p_i] = parent[parent[p_i]];
			p_i = parent[p_i];
		}
		return p_i;
	};
	for (int t = 0; t + 2 < indices.size(); t += 3) {
		const int a = find(weld[indices[t]]);
		parent[find(weld[indices[t + 1]])] = a;
		parent[find(weld[indices[t + 2]])] = a;
	}
	HashMap<int, AABB> boxes;
	for (int i = 0; i < vertices.size(); i++) {
		const int root = find(weld[i]);
		const Vector3 p = p_to_car.xform(vertices[i]);
		HashMap<int, AABB>::Iterator box = boxes.find(root);
		if (box) {
			box->value.expand_to(p);
		} else {
			boxes.insert(root, AABB(p, Vector3()));
		}
	}
	std::vector<AABB> result;
	for (int t = 0; t + 2 < indices.size(); t += 3) {
		result.push_back(boxes[find(weld[indices[t]])]);
	}
	return result;
}

void split_mesh_triangles(const Ref<Mesh> &p_mesh, const Transform3D &p_to_car, const std::function<bool(int, int, const Vector3 &)> &p_selected,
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
			PackedInt32Array &target = p_selected(s, t / 3, centre) ? selected : rest;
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
			target->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, surface, Array(), Dictionary(), custom_format(p_mesh, s));
			target->surface_set_material(target->get_surface_count() - 1, p_mesh->surface_get_material(s));
		}
	}
}
