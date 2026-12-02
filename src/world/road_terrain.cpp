#include "world/road_terrain.h"

#include <godot_cpp/classes/collision_shape3d.hpp>
#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/height_map_shape3d.hpp>
#include <godot_cpp/classes/shader.hpp>
#include <godot_cpp/classes/shader_material.hpp>
#include <godot_cpp/classes/cylinder_mesh.hpp>
#include <godot_cpp/classes/sphere_mesh.hpp>
#include <godot_cpp/classes/cylinder_shape3d.hpp>
#include <godot_cpp/classes/fast_noise_lite.hpp>
#include <godot_cpp/classes/gradient.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/multi_mesh.hpp>
#include <godot_cpp/classes/multi_mesh_instance3d.hpp>
#include <godot_cpp/classes/noise_texture2d.hpp>
#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/static_body3d.hpp>
#include <godot_cpp/classes/surface_tool.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/templates/hash_map.hpp>

#include "world/road.h"

using namespace godot;

namespace {
constexpr double EDGE_BELOW = 0.04; // m the ground lies below a verge edge where they meet
constexpr double CARVE_UNDER = 0.12; // m every grid point stays below the road's section
constexpr double CARVE_UNDER_PAVED = 0.35; // m below its asphalt, kerbs and shoulders
constexpr double BLEND = 70.0; // m from the road edge over which the hills rise
constexpr double FLAT_BLEND = 22.0; // m around a car park over which the ground eases back
constexpr double LEG_RADIUS = 90.0; // m: road legs this close all shape the ground between them

const char *GROUND_SHADER = R"(
shader_type spatial;
// Grass with natural variation (greener hollows, dry yellow-brown patches, fields), turning
// to layered rock on steep slopes and high up.
uniform sampler2D grass_texture : source_color, filter_linear_mipmap, repeat_enable;
uniform sampler2D rock_texture : source_color, filter_linear_mipmap, repeat_enable;
varying vec3 world_position;
varying vec3 world_normal;
void vertex() {
	world_position = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	world_normal = normalize((MODEL_MATRIX * vec4(NORMAL, 0.0)).xyz);
}
void fragment() {
	vec2 xz = world_position.xz;
	vec3 grass = texture(grass_texture, xz * 0.1).rgb;
	// Large patches: lush, dry and earthy ground, from the same noise at map scale.
	float macro = texture(grass_texture, xz * 0.0021).g;
	float macro2 = texture(rock_texture, xz * 0.0013 + vec2(0.37, 0.11)).r;
	vec3 lush = grass * vec3(0.82, 1.08, 0.8);
	vec3 dry = grass * vec3(1.45, 1.22, 0.62);
	vec3 earth = vec3(0.36, 0.3, 0.22) * (0.8 + 0.4 * texture(grass_texture, xz * 0.05).g);
	vec3 ground = mix(lush, dry, smoothstep(0.42, 0.62, macro));
	ground = mix(ground, earth, smoothstep(0.6, 0.72, macro2) * 0.55);
	// Rock: bands of strata across the faces.
	float strata = 0.5 + 0.5 * sin(world_position.y * 1.7 + texture(rock_texture, xz * 0.01).r * 6.0);
	vec3 rock = texture(rock_texture, vec2(xz.x + xz.y, world_position.y) * 0.06).rgb * mix(0.82, 1.12, strata);
	float slope = 1.0 - world_normal.y;
	float amount = smoothstep(0.2, 0.36, slope);
	amount = max(amount, smoothstep(190.0, 290.0, world_position.y) * 0.55);
	ALBEDO = mix(ground, rock, amount);
	ROUGHNESS = 0.95;
}
)";
} // namespace

bool RoadTerrain::_in_flat(double p_x, double p_z, double p_margin) const {
	for (const Flat &f : flats) {
		const Vector3 a = f.to_area.xform(Vector3(p_x, 0.0, p_z));
		if (Math::abs(a.x) < f.half.x + p_margin && Math::abs(a.z) < f.half.y + p_margin) {
			return true;
		}
	}
	return false;
}

void RoadTerrain::_enter_tree() {
	add_to_group("terrain"); // the mini map shades its relief from us
}

void RoadTerrain::_ready() {
	call_deferred("rebuild"); // after the road has built itself
}

RoadTerrain::Nearest RoadTerrain::_nearest(double p_x, double p_z) const {
	Nearest best;
	if (line.empty()) {
		return best;
	}
	const double half = size * 0.5;
	const int bx = Math::clamp(int((p_x + half) / bucket_size), 0, bucket_count - 1);
	const int bz = Math::clamp(int((p_z + half) / bucket_size), 0, bucket_count - 1);
	int best_index = -1;
	for (int ring = 0; ring <= bucket_count && best_index < 0; ring++) {
		// Search rings of buckets outwards until something is found, then one more ring.
		const int extra = ring + 1;
		for (int z = bz - extra; z <= bz + extra; z++) {
			for (int x = bx - extra; x <= bx + extra; x++) {
				if (x < 0 || z < 0 || x >= bucket_count || z >= bucket_count) {
					continue;
				}
				for (const int i : buckets[z * bucket_count + x]) {
					const double d = Math::sqrt((line[i].x - p_x) * (line[i].x - p_x) + (line[i].z - p_z) * (line[i].z - p_z));
					if (d < best.distance) {
						best.distance = d;
						best.height = line[i].y;
						best.outer = line[i].outer;
						best.flat = line[i].flat;
						best.drop = line[i].drop;
						const double u = (p_x - line[i].x) * line[i].rx + (p_z - line[i].z) * line[i].rz;
						best.side_height = u < 0.0 ? line[i].left : line[i].right;
						best_index = i;
					}
				}
			}
		}
	}
	// Every leg within LEG_RADIUS shapes the ground: a height weighted strongly toward the nearest.
	best.blended = best.height;
	if (best.distance < LEG_RADIUS) {
		const int reach = int(Math::ceil(LEG_RADIUS / bucket_size));
		double sum = 0.0, weight = 0.0;
		for (int z = bz - reach; z <= bz + reach; z++) {
			for (int x = bx - reach; x <= bx + reach; x++) {
				if (x < 0 || z < 0 || x >= bucket_count || z >= bucket_count) {
					continue;
				}
				for (const int i : buckets[z * bucket_count + x]) {
					const double d = Math::sqrt((line[i].x - p_x) * (line[i].x - p_x) + (line[i].z - p_z) * (line[i].z - p_z));
					if (d < LEG_RADIUS) {
						const double w = 1.0 / Math::pow(d + 2.0, 4.0);
						sum += w * line[i].y;
						weight += w;
					}
				}
			}
		}
		if (weight > 0.0) {
			best.blended = sum / weight;
		}
	}
	return best;
}

void RoadTerrain::_carve(Road *p_road) {
	// Push every grid point near the road below its actual cross-section (asphalt, kerbs,
	// shoulders, verges and the grass skirts beyond, banked), so the heightmap's triangles never
	// show through it: grid points under the paved road and verges stay CARVE_UNDER below the
	// section straight above them, those under the grass skirts no higher than the verge edge.
	const Transform3D to_local = get_global_transform().affine_inverse() * p_road->get_global_transform();
	const std::vector<Road::Sample> &samples = p_road->get_samples();
	const int w = grid + 1;
	const double half = size * 0.5;
	const double spacing = samples.size() > 1 ? samples[1].distance - samples[0].distance : 2.0;
	Vector2 section[10];
	Vector3 points[10];
	for (const Road::Sample &s : samples) {
		for (int e = 0; e < 10; e++) {
			const Vector2 xy = Road::section_point(s, e - 1);
			points[e] = to_local.xform(s.position + s.right * xy.x + s.up * xy.y);
		}
		const Vector3 centre = to_local.xform(s.position);
		Vector3 across = to_local.basis.xform(s.right);
		across.y = 0.0;
		across = across.normalized();
		const Vector3 along = Vector3(-across.z, 0.0, across.x); // horizontal, either way
		for (int e = 0; e < 10; e++) {
			const Vector3 d = points[e] - centre;
			section[e] = Vector2(d.x * across.x + d.z * across.z, points[e].y);
		}
		const double reach = Math::max(Math::abs(section[0].x), Math::abs(section[9].x));
		const int x0 = Math::max(0, int(Math::floor((centre.x - reach + half) / cell)));
		const int x1 = Math::min(grid, int(Math::ceil((centre.x + reach + half) / cell)));
		const int z0 = Math::max(0, int(Math::floor((centre.z - reach + half) / cell)));
		const int z1 = Math::min(grid, int(Math::ceil((centre.z + reach + half) / cell)));
		for (int z = z0; z <= z1; z++) {
			for (int x = x0; x <= x1; x++) {
				const double px = -half + x * cell - centre.x, pz = -half + z * cell - centre.z;
				const double v = px * along.x + pz * along.z;
				if (Math::abs(v) > spacing * 0.5 + 0.6) {
					continue;
				}
				const double u = px * across.x + pz * across.z;
				if (u < section[0].x || u > section[9].x) {
					continue; // past the skirt's foot the ground is free
				}
				double top;
				if (u < section[1].x) {
					top = section[1].y - EDGE_BELOW; // under a skirt: no higher than the verge edge
				} else if (u > section[8].x) {
					top = section[8].y - EDGE_BELOW;
				} else {
					top = section[8].y;
					for (int e = 1; e < 8; e++) {
						if (u <= section[e + 1].x) {
							const double span = section[e + 1].x - section[e].x;
							top = span < 1e-4 ? Math::min(double(section[e].y), double(section[e + 1].y)) : Math::lerp(double(section[e].y), double(section[e + 1].y), (u - section[e].x) / span);
							break;
						}
					}
					// Deeper under the paved part: the grid's straight chords cut corners where the
					// road dips (speed humps, sags), so a few cm would not do.
					top -= u > section[2].x && u < section[7].x ? CARVE_UNDER_PAVED : CARVE_UNDER;
				}
				float &h = heights[z * w + x];
				h = float(Math::min(double(h), top));
			}
		}
	}
}

double RoadTerrain::get_height(double p_x, double p_z) const {
	if (grid == 0) {
		return 0.0;
	}
	const double half = size * 0.5;
	const double gx = Math::clamp((p_x + half) / cell, 0.0, double(grid) - 1e-6);
	const double gz = Math::clamp((p_z + half) / cell, 0.0, double(grid) - 1e-6);
	const int x = int(gx), z = int(gz);
	const double fx = gx - x, fz = gz - z;
	const int w = grid + 1;
	const double a = heights[z * w + x], b = heights[z * w + x + 1];
	const double c = heights[(z + 1) * w + x], d = heights[(z + 1) * w + x + 1];
	return Math::lerp(Math::lerp(a, b, fx), Math::lerp(c, d, fx), fz);
}

void RoadTerrain::rebuild() {
	if (Node *old = get_node_or_null("Generated")) {
		remove_child(old);
		old->queue_free();
	}
	Road *source = Object::cast_to<Road>(get_node_or_null(road));
	ERR_FAIL_NULL_MSG(source, "RoadTerrain needs its road.");

	// Every road's centre line in this node's space, bucketed: the main road first, then any
	// side roads (the "roads" group).
	line.clear();
	auto add_road = [&](Road *p_road) {
		const Transform3D to_local = get_global_transform().affine_inverse() * p_road->get_global_transform();
		const std::vector<Road::Sample> &samples = p_road->get_samples();
		for (int i = 0; i < int(samples.size()); i += 2) {
			const Road::Sample &s = samples[i];
			const Vector3 p = to_local.xform(s.position);
			const Vector2 l = Road::section_point(s, 0), r = Road::section_point(s, 7);
			const Vector3 left = to_local.xform(s.position + s.right * l.x + s.up * l.y);
			const Vector3 right = to_local.xform(s.position + s.right * r.x + s.up * r.y);
			Vector3 across = to_local.basis.xform(s.right);
			across.y = 0.0;
			across = across.normalized();
			line.push_back({ p.x, p.z, p.y, s.outer(), s.flat, s.verge_drop + 0.15, across.x, across.z, left.y, right.y });
		}
	};
	add_road(source);
	const int main_points = int(line.size());
	for (Variant node : get_tree()->get_nodes_in_group("roads")) {
		Road *other = Object::cast_to<Road>(node);
		if (other && other != source) {
			add_road(other);
		}
	}
	// Level ground under car parks and squares ("flat_areas"): their rectangles here.
	flats.clear();
	for (Variant node : get_tree()->get_nodes_in_group("flat_areas")) {
		Node3D *area = Object::cast_to<Node3D>(node);
		if (!area) {
			continue;
		}
		const Transform3D to_area = (get_global_transform().affine_inverse() * area->get_global_transform()).affine_inverse();
		const Vector2 half_size = area->call("get_half_size");
		const Transform3D here = get_global_transform().affine_inverse() * area->get_global_transform();
		flats.push_back({ to_area, half_size, here.origin.y, here.origin, here.basis.get_column(1).normalized() });
	}
	bucket_count = Math::max(1, int(Math::ceil(size / bucket_size)));
	buckets.assign(bucket_count * bucket_count, {});
	const double half = size * 0.5;
	for (int i = 0; i < int(line.size()); i++) {
		const int bx = Math::clamp(int((line[i].x + half) / bucket_size), 0, bucket_count - 1);
		const int bz = Math::clamp(int((line[i].z + half) / bucket_size), 0, bucket_count - 1);
		buckets[bz * bucket_count + bx].push_back(i);
	}
	// A smooth "valley floor" that follows the road's height across the whole map.
	double mean_height = 0.0;
	for (int i = 0; i < main_points; i++) {
		mean_height += line[i].y;
	}
	mean_height /= Math::max(1, main_points);

	Ref<FastNoiseLite> noise;
	noise.instantiate();
	noise->set_seed(seed);
	noise->set_frequency(0.0035);
	noise->set_fractal_octaves(4);

	Ref<FastNoiseLite> ridges;
	ridges.instantiate();
	ridges->set_seed(seed + 2);
	ridges->set_frequency(0.008);
	ridges->set_fractal_octaves(4);
	ridges->set_fractal_type(FastNoiseLite::FRACTAL_RIDGED);

	grid = int(Math::ceil(size / cell));
	const int w = grid + 1;
	heights.assign(w * w, 0.0f);
	for (int z = 0; z <= grid; z++) {
		for (int x = 0; x <= grid; x++) {
			const double px = -half + x * cell, pz = -half + z * cell;
			const Nearest near = _nearest(px, pz);
			// Hills: noise, mostly above the valley floor, rising with distance from the road.
			double natural = mean_height + (noise->get_noise_2d(px, pz) * 0.5 + 0.35) * hill_height;
			// Mountains: broad domes with rocky ridges on them.
			for (const Vector4 &peak : peaks) {
				const double d2 = ((px - peak.x) * (px - peak.x) + (pz - peak.y) * (pz - peak.y)) / (peak.w * peak.w);
				const double dome = peak.z * Math::exp(-d2);
				natural += dome * (0.88 + 0.2 * ridges->get_noise_2d(px, pz));
			}
			const double edge = near.outer + near.flat;
			const double t = Math::smoothstep(edge, edge + BLEND, near.distance);
			// Beside the road the ground meets its verge edge (that side's, banking included; where
			// other legs are near, shifted by how they pull the ground); under it, it hides below.
			// _carve() then makes sure no grid point pokes through the road's real section.
			const double shift = near.blended - near.height;
			const double road_height = near.distance < near.outer ? near.height : near.side_height + shift;
			const double low = near.distance < near.outer ? Math::min(near.height, near.side_height) - CARVE_UNDER : road_height - EDGE_BELOW;
			double h = Math::lerp(low, Math::lerp(road_height, natural, t), t);
			// Car parks: level just under their slab, easing back over FLAT_BLEND m.
			for (const Flat &f : flats) {
				const Vector3 a = f.to_area.xform(Vector3(px, 0.0, pz));
				const double dx = Math::max(double(Math::abs(a.x) - f.half.x), 0.0), dz = Math::max(double(Math::abs(a.z) - f.half.y), 0.0);
				const double out = Math::sqrt(dx * dx + dz * dz);
				if (out < FLAT_BLEND) {
					// The slab's plane (it may follow a road's grade) above this point.
					const double top = f.origin.y - (f.normal.x * (px - f.origin.x) + f.normal.z * (pz - f.origin.z)) / Math::max(0.2, double(f.normal.y));
					h = Math::lerp(h, top - 0.3, 1.0 - Math::smoothstep(0.0, FLAT_BLEND, out));
				}
			}
			heights[z * w + x] = float(h);
		}
	}

	_carve(source);
	for (Variant node : get_tree()->get_nodes_in_group("roads")) {
		Road *other = Object::cast_to<Road>(node);
		if (other && other != source) {
			_carve(other);
		}
	}

	// Mesh straight from the grid (indexed, normals from the heights), and a height map to
	// collide with.
	PackedVector3Array vertices;
	PackedVector3Array normals;
	PackedVector2Array uvs;
	PackedInt32Array indices;
	vertices.resize(w * w);
	normals.resize(w * w);
	uvs.resize(w * w);
	for (int z = 0; z <= grid; z++) {
		for (int x = 0; x <= grid; x++) {
			const int i = z * w + x;
			vertices.set(i, Vector3(-half + x * cell, heights[i], -half + z * cell));
			const double hl = heights[z * w + Math::max(x - 1, 0)], hr = heights[z * w + Math::min(x + 1, grid)];
			const double hd = heights[Math::max(z - 1, 0) * w + x], hu = heights[Math::min(z + 1, grid) * w + x];
			normals.set(i, Vector3(hl - hr, 2.0 * cell, hd - hu).normalized());
			uvs.set(i, Vector2(-half + x * cell, -half + z * cell));
		}
	}
	indices.resize(grid * grid * 6);
	int k = 0;
	for (int z = 0; z < grid; z++) {
		for (int x = 0; x < grid; x++) {
			const int a = z * w + x, b = a + 1, c = a + w, d = c + 1;
			const int quad[6] = { a, b, c, c, b, d };
			for (const int q : quad) {
				indices.set(k++, q);
			}
		}
	}
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = vertices;
	arrays[Mesh::ARRAY_NORMAL] = normals;
	arrays[Mesh::ARRAY_TEX_UV] = uvs;
	arrays[Mesh::ARRAY_INDEX] = indices;
	Ref<ArrayMesh> ground_mesh;
	ground_mesh.instantiate();
	ground_mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);

	Ref<FastNoiseLite> grass_noise;
	grass_noise.instantiate();
	grass_noise->set_seed(seed + 1);
	grass_noise->set_frequency(0.05);
	grass_noise->set_fractal_octaves(5);
	Ref<Gradient> ramp;
	ramp.instantiate();
	ramp->set_color(0, Color(0.15, 0.24, 0.08));
	ramp->set_color(1, Color(0.3, 0.4, 0.14));
	Ref<NoiseTexture2D> texture;
	texture.instantiate();
	texture->set_width(512);
	texture->set_height(512);
	texture->set_seamless(true);
	texture->set_noise(grass_noise);
	texture->set_color_ramp(ramp);
	Ref<FastNoiseLite> rock_noise;
	rock_noise.instantiate();
	rock_noise->set_seed(seed + 3);
	rock_noise->set_frequency(0.04);
	rock_noise->set_fractal_octaves(5);
	Ref<Gradient> rock_ramp;
	rock_ramp.instantiate();
	rock_ramp->set_color(0, Color(0.27, 0.25, 0.23));
	rock_ramp->set_color(1, Color(0.55, 0.52, 0.48));
	Ref<NoiseTexture2D> rock_texture;
	rock_texture.instantiate();
	rock_texture->set_width(512);
	rock_texture->set_height(512);
	rock_texture->set_seamless(true);
	rock_texture->set_noise(rock_noise);
	rock_texture->set_color_ramp(rock_ramp);
	Ref<Shader> shader;
	shader.instantiate();
	shader->set_code(GROUND_SHADER);
	Ref<ShaderMaterial> grass;
	grass.instantiate();
	grass->set_shader(shader);
	grass->set_shader_parameter("grass_texture", texture);
	grass->set_shader_parameter("rock_texture", rock_texture);

	Node3D *root = memnew(Node3D);
	root->set_name("Generated");
	add_child(root);
	MeshInstance3D *mesh = memnew(MeshInstance3D);
	mesh->set_name("Ground");
	mesh->set_mesh(ground_mesh);
	mesh->set_material_override(grass);
	root->add_child(mesh);
	StaticBody3D *body = memnew(StaticBody3D);
	body->set_name("GroundBody");
	body->set_meta("surface", "grass");
	body->set_meta("grip", 0.5);
	Ref<HeightMapShape3D> shape;
	shape.instantiate();
	shape->set_map_width(w);
	shape->set_map_depth(w);
	PackedFloat32Array map;
	map.resize(w * w);
	for (int i = 0; i < w * w; i++) {
		map.set(i, heights[i]);
	}
	shape->set_map_data(map);
	CollisionShape3D *collision = memnew(CollisionShape3D);
	collision->set_shape(shape);
	collision->set_scale(Vector3(cell, 1.0, cell)); // the height map is 1 m per sample
	body->add_child(collision);
	root->add_child(body);

	_build_trees(root);
}

void RoadTerrain::_build_trees(Node3D *p_root) {
	// Vegetation by altitude and ground: leafy trees in the valleys, pines higher up, bushes
	// along the roads and in clearings, boulders on the mountainsides. Woods come in patches.
	Ref<RandomNumberGenerator> random;
	random.instantiate();
	random->set_seed(seed);
	Ref<FastNoiseLite> woods;
	woods.instantiate();
	woods->set_seed(seed + 5);
	woods->set_frequency(0.004);
	woods->set_fractal_octaves(3);
	const double half = size * 0.5 - cell;

	struct Instance {
		Transform3D transform;
		Color color;
	};
	std::vector<Instance> trunks, cones, broad_crowns, bushes, rocks;
	StaticBody3D *solid = memnew(StaticBody3D);
	solid->set_name("TreeBodies");
	solid->set_meta("surface", "wood");
	Ref<CylinderShape3D> trunk_shape;
	trunk_shape.instantiate();
	trunk_shape->set_radius(0.3);
	trunk_shape->set_height(4.0);
	auto spin = [&](double p_scale) { return Basis(Vector3(0, 1, 0), random->randf_range(0.0, Math::TAU)).scaled(Vector3(p_scale, p_scale, p_scale)); };
	auto green = [&](double p_base_r, double p_base_g, double p_base_b) {
		const double v = random->randf_range(0.75, 1.2);
		return Color(p_base_r * v * random->randf_range(0.85, 1.15), p_base_g * v, p_base_b * v * random->randf_range(0.8, 1.2));
	};

	int trees = 0;
	int attempts = 0;
	while (trees < tree_count && attempts < tree_count * 25) {
		attempts++;
		const double x = random->randf_range(-half, half);
		const double z = random->randf_range(-half, half);
		const Nearest near = _nearest(x, z);
		if (near.distance < near.outer + near.flat + tree_clearance || _in_flat(x, z, 4.0)) {
			continue;
		}
		const double ground = get_height(x, z);
		const double steep = Math::max(Math::abs(get_height(x + 3.0, z) - ground), Math::abs(get_height(x, z + 3.0) - ground)) / 3.0;
		if (steep > 0.73) {
			continue; // rock faces
		}
		// Woods: dense in patches, scattered elsewhere; denser along the road's own valley.
		const double patch = woods->get_noise_2d(x, z) * 0.5 + 0.5;
		if (random->randf() > Math::lerp(0.22, 1.0, Math::smoothstep(0.35, 0.6, patch))) {
			continue;
		}
		trees++;
		const double scale = random->randf_range(0.75, 1.45);
		const double pine_share = Math::clamp((ground - 40.0) / 140.0, 0.2, 0.92);
		if (random->randf() < pine_share) {
			// A pine: trunk and two stacked cones.
			trunks.push_back({ Transform3D(spin(scale), Vector3(x, ground + 1.5 * scale, z)), Color(0.32, 0.23, 0.16) });
			const Color needles = green(0.09, 0.2, 0.1);
			const Basis b = spin(scale);
			cones.push_back({ Transform3D(b, Vector3(x, ground + 5.2 * scale, z)), needles });
			cones.push_back({ Transform3D(b.scaled(Vector3(0.72, 0.62, 0.72)), Vector3(x, ground + 8.4 * scale, z)), needles });
		} else {
			// A leafy tree: shorter trunk, a broad round crown (two lumps).
			trunks.push_back({ Transform3D(spin(scale * 0.9), Vector3(x, ground + 1.35 * scale, z)), Color(0.36, 0.27, 0.19) });
			const Color leaves = random->randf() < 0.25 ? green(0.36, 0.42, 0.16) : green(0.17, 0.33, 0.12);
			const Basis crown = Basis(Vector3(0, 1, 0), random->randf_range(0.0, Math::TAU)).scaled(Vector3(2.6, 2.1, 2.6) * scale);
			broad_crowns.push_back({ Transform3D(crown, Vector3(x, ground + 4.6 * scale, z)), leaves });
			broad_crowns.push_back({ Transform3D(crown.scaled(Vector3(0.7, 0.7, 0.7)), Vector3(x + 1.2 * scale, ground + 5.6 * scale, z - 0.6 * scale)), leaves.lightened(0.06) });
		}
		if (near.distance < near.outer + tree_collision_distance) {
			CollisionShape3D *collision = memnew(CollisionShape3D);
			collision->set_shape(trunk_shape);
			collision->set_position(Vector3(x, ground + 2.0, z));
			solid->add_child(collision);
		}
	}
	// Bushes: hugging the roadside and scattered through clearings.
	for (int i = 0; i < int(tree_count * 0.9); i++) {
		const double x = random->randf_range(-half, half);
		const double z = random->randf_range(-half, half);
		const Nearest near = _nearest(x, z);
		const double clear = near.outer + near.flat + 2.5;
		if (near.distance < clear || _in_flat(x, z, 2.0) || (near.distance > clear + 60.0 && random->randf() < 0.6)) {
			continue;
		}
		const double ground = get_height(x, z);
		const double s = random->randf_range(0.5, 1.4);
		const Basis b = Basis(Vector3(0, 1, 0), random->randf_range(0.0, Math::TAU)).scaled(Vector3(1.3, 0.85, 1.1) * s);
		bushes.push_back({ Transform3D(b, Vector3(x, ground + 0.45 * s, z)), green(0.2, 0.32, 0.12) });
	}
	// Boulders: on the mountain, more where it is steep and high.
	for (int i = 0; i < int(tree_count * 0.6); i++) {
		const double x = random->randf_range(-half, half);
		const double z = random->randf_range(-half, half);
		const Nearest near = _nearest(x, z);
		if (near.distance < near.outer + 9.0 || _in_flat(x, z, 6.0)) {
			continue;
		}
		const double ground = get_height(x, z);
		if (ground < 60.0 + random->randf() * 80.0) {
			continue;
		}
		const double s = random->randf_range(0.4, 2.2);
		const Basis b = Basis::from_euler(Vector3(random->randf_range(-0.4, 0.4), random->randf_range(0.0, Math::TAU), random->randf_range(-0.4, 0.4))).scaled(Vector3(random->randf_range(1.0, 1.8), random->randf_range(0.6, 1.0), random->randf_range(0.9, 1.5)) * s);
		const double g = random->randf_range(0.22, 0.36);
		rocks.push_back({ Transform3D(b, Vector3(x, ground + 0.15 * s, z)), Color(g, g * 0.95, g * 0.88) });
	}
	p_root->add_child(solid);

	// Drawn in tiles, each only out to `p_range` m (beyond that the haze hides it anyway), so
	// the GPU never handles the whole map's vegetation at once.
	constexpr double TILE = 500.0;
	auto forest = [&](const char *p_name, const Ref<Mesh> &p_mesh, double p_roughness, const std::vector<Instance> &p_instances, double p_range, bool p_shadows) {
		Ref<StandardMaterial3D> material;
		material.instantiate();
		material->set_flag(BaseMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
		material->set_roughness(p_roughness);
		HashMap<Vector2i, std::vector<int>> tiles;
		for (int i = 0; i < int(p_instances.size()); i++) {
			const Vector3 o = p_instances[i].transform.origin;
			const Vector2i key(int(Math::floor(o.x / TILE)), int(Math::floor(o.z / TILE)));
			if (!tiles.has(key)) {
				tiles.insert(key, std::vector<int>());
			}
			tiles[key].push_back(i);
		}
		Node3D *group = memnew(Node3D);
		group->set_name(p_name);
		p_root->add_child(group);
		for (const KeyValue<Vector2i, std::vector<int>> &tile : tiles) {
			Ref<MultiMesh> multi;
			multi.instantiate();
			multi->set_transform_format(MultiMesh::TRANSFORM_3D);
			multi->set_use_colors(true);
			multi->set_mesh(p_mesh);
			multi->set_instance_count(int(tile.value.size()));
			for (int k = 0; k < int(tile.value.size()); k++) {
				multi->set_instance_transform(k, p_instances[tile.value[k]].transform);
				multi->set_instance_color(k, p_instances[tile.value[k]].color);
			}
			MultiMeshInstance3D *node = memnew(MultiMeshInstance3D);
			node->set_multimesh(multi);
			node->set_material_override(material);
			// Ranges are measured to the tile's centre: add half a tile's diagonal.
			node->set_visibility_range_end(p_range + TILE * 0.7);
			node->set_visibility_range_end_margin(60.0);
			node->set_visibility_range_fade_mode(GeometryInstance3D::VISIBILITY_RANGE_FADE_SELF);
			node->set_cast_shadows_setting(p_shadows ? GeometryInstance3D::SHADOW_CASTING_SETTING_ON : GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
			group->add_child(node);
		}
	};
	Ref<CylinderMesh> trunk;
	trunk.instantiate();
	trunk->set_top_radius(0.15);
	trunk->set_bottom_radius(0.25);
	trunk->set_height(3.0);
	trunk->set_radial_segments(7);
	Ref<CylinderMesh> cone;
	cone.instantiate();
	cone->set_top_radius(0.0);
	cone->set_bottom_radius(2.3);
	cone->set_height(6.5);
	cone->set_radial_segments(9);
	Ref<SphereMesh> crown;
	crown.instantiate();
	crown->set_radius(1.0);
	crown->set_height(2.0);
	crown->set_radial_segments(8);
	crown->set_rings(5);
	Ref<SphereMesh> boulder;
	boulder.instantiate();
	boulder->set_radius(1.0);
	boulder->set_height(2.0);
	boulder->set_radial_segments(6);
	boulder->set_rings(4);
	forest("Trunks", trunk, 0.9, trunks, 900.0, false);
	forest("Pines", cone, 0.85, cones, 1400.0, true);
	forest("LeafyCrowns", crown, 0.8, broad_crowns, 1400.0, true);
	forest("Bushes", crown, 0.85, bushes, 450.0, false);
	forest("Boulders", boulder, 0.95, rocks, 900.0, false);
}

void RoadTerrain::_bind_methods() {
	ClassDB::bind_method(D_METHOD("rebuild"), &RoadTerrain::rebuild);
	ClassDB::bind_method(D_METHOD("get_height", "x", "z"), &RoadTerrain::get_height);
	ClassDB::bind_method(D_METHOD("set_road", "road"), &RoadTerrain::set_road);
	ClassDB::bind_method(D_METHOD("get_road"), &RoadTerrain::get_road);
	ClassDB::bind_method(D_METHOD("set_size", "size"), &RoadTerrain::set_size);
	ClassDB::bind_method(D_METHOD("get_size"), &RoadTerrain::get_size);
	ClassDB::bind_method(D_METHOD("set_cell", "cell"), &RoadTerrain::set_cell);
	ClassDB::bind_method(D_METHOD("get_cell"), &RoadTerrain::get_cell);
	ClassDB::bind_method(D_METHOD("set_hill_height", "height"), &RoadTerrain::set_hill_height);
	ClassDB::bind_method(D_METHOD("get_hill_height"), &RoadTerrain::get_hill_height);
	ClassDB::bind_method(D_METHOD("set_tree_count", "count"), &RoadTerrain::set_tree_count);
	ClassDB::bind_method(D_METHOD("get_tree_count"), &RoadTerrain::get_tree_count);
	ClassDB::bind_method(D_METHOD("set_tree_clearance", "metres"), &RoadTerrain::set_tree_clearance);
	ClassDB::bind_method(D_METHOD("get_tree_clearance"), &RoadTerrain::get_tree_clearance);
	ClassDB::bind_method(D_METHOD("set_tree_collision_distance", "metres"), &RoadTerrain::set_tree_collision_distance);
	ClassDB::bind_method(D_METHOD("get_tree_collision_distance"), &RoadTerrain::get_tree_collision_distance);
	ClassDB::bind_method(D_METHOD("set_peaks", "peaks"), &RoadTerrain::set_peaks);
	ClassDB::bind_method(D_METHOD("get_peaks"), &RoadTerrain::get_peaks);
	ClassDB::bind_method(D_METHOD("set_seed", "seed"), &RoadTerrain::set_seed);
	ClassDB::bind_method(D_METHOD("get_seed"), &RoadTerrain::get_seed);

	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "road", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Road"), "set_road", "get_road");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "size", PROPERTY_HINT_RANGE, "100,8000,10,suffix:m"), "set_size", "get_size");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cell", PROPERTY_HINT_RANGE, "1,20,0.5,suffix:m"), "set_cell", "get_cell");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "hill_height", PROPERTY_HINT_RANGE, "0,300,1,suffix:m"), "set_hill_height", "get_hill_height");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "tree_count", PROPERTY_HINT_RANGE, "0,50000,1"), "set_tree_count", "get_tree_count");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "tree_clearance", PROPERTY_HINT_RANGE, "0,100,0.5,suffix:m"), "set_tree_clearance", "get_tree_clearance");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "tree_collision_distance", PROPERTY_HINT_RANGE, "0,500,1,suffix:m"), "set_tree_collision_distance", "get_tree_collision_distance");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_VECTOR4_ARRAY, "peaks"), "set_peaks", "get_peaks");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "seed"), "set_seed", "get_seed");
}
