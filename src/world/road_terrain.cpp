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
// Grass in two scales (no visible tiling), lush in the valleys and dry on the open hills, olive
// and earthy patches, wild flowers close by; triplanar layered rock on steep faces; snow on the
// high ground (gentle slopes only, a ragged line).
uniform sampler2D grass_texture : source_color, filter_linear_mipmap, repeat_enable;
uniform sampler2D rock_texture : source_color, filter_linear_mipmap, repeat_enable;
uniform float valley_floor = 0.0; // m: the road's mean height
uniform float snow_line = 320.0; // m above the valley floor
varying vec3 world_position;
varying vec3 world_normal;
float hash(vec2 p) {
	return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}
void vertex() {
	world_position = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	world_normal = normalize((MODEL_MATRIX * vec4(NORMAL, 0.0)).xyz);
}
void fragment() {
	vec2 xz = world_position.xz;
	float above = world_position.y - valley_floor;
	float dist = length(world_position - CAMERA_POSITION_WORLD);
	vec3 grass = mix(texture(grass_texture, xz * 0.11).rgb, texture(grass_texture, xz * 0.023 + vec2(0.5)).rgb, 0.45);
	float macro = texture(grass_texture, xz * 0.0021).g;
	float macro2 = texture(rock_texture, xz * 0.0013 + vec2(0.37, 0.11)).r;
	float hue = texture(rock_texture, xz * 0.0007 + vec2(0.13, 0.71)).g;
	vec3 lush = grass * vec3(0.78, 1.1, 0.72);
	vec3 dry = grass * vec3(1.5, 1.25, 0.6);
	vec3 olive = grass * vec3(1.12, 1.08, 0.7);
	vec3 ground = mix(lush, dry, smoothstep(0.42, 0.62, macro) * smoothstep(-20.0, 40.0, above));
	ground = mix(ground, olive, smoothstep(0.4, 0.7, hue) * 0.5);
	// Valleys: darker and greener where the water gathers.
	float valley = 1.0 - smoothstep(-10.0, 50.0, above);
	ground = mix(ground, ground * vec3(0.78, 0.96, 0.76), valley * 0.6);
	vec3 earth = vec3(0.36, 0.29, 0.21) * (0.8 + 0.4 * texture(grass_texture, xz * 0.05).g);
	ground = mix(ground, earth, smoothstep(0.6, 0.72, macro2) * 0.55);
	// Wild flowers: tiny dots in the grass near the eye.
	vec2 cell = floor(xz * 3.0);
	float h = hash(cell);
	float petal = step(length(fract(xz * 3.0) - 0.5), 0.13) * step(0.982, h) * smoothstep(70.0, 25.0, dist) * (1.0 - smoothstep(0.5, 0.62, macro));
	float pick = hash(cell + 7.0);
	vec3 flower = pick > 0.66 ? vec3(0.96, 0.86, 0.28) : (pick > 0.33 ? vec3(0.95, 0.95, 0.92) : vec3(0.66, 0.44, 0.82));
	ground = mix(ground, flower, petal);
	// Rock: triplanar (no stretching on cliffs), banded by strata.
	vec3 n = abs(world_normal);
	n /= (n.x + n.y + n.z);
	vec3 r = texture(rock_texture, world_position.zy * 0.06).rgb * n.x + texture(rock_texture, xz * 0.06).rgb * n.y + texture(rock_texture, world_position.xy * 0.06).rgb * n.z;
	// Strata: broad, soft and broken bands (not a ruled pattern), warm and cool stone.
	float wobble = texture(rock_texture, xz * 0.004).r * 18.0 + texture(rock_texture, world_position.zy * 0.02).g * 4.0;
	float strata = 0.5 + 0.5 * sin((world_position.y + wobble) * 0.35);
	vec3 rock = r * mix(0.88, 1.08, strata);
	rock = mix(rock * vec3(1.05, 0.98, 0.9), rock * vec3(0.92, 0.96, 1.02), texture(rock_texture, xz * 0.0011).r);
	float slope = 1.0 - world_normal.y;
	// Grass and scrub hold on where the slope allows, thinning out toward the cliffs.
	float hold = texture(grass_texture, xz * 0.03).g;
	float amount = smoothstep(0.24 + hold * 0.12, 0.42 + hold * 0.12, slope);
	amount = max(amount, smoothstep(190.0, 290.0, above) * 0.55);
	vec3 scrub = mix(ground, ground * vec3(0.7, 0.75, 0.6), 0.5);
	vec3 col = mix(ground, scrub, smoothstep(0.14, 0.3, slope));
	col = mix(col, rock, amount);
	// Snow on the heights, settling only where it isn't too steep.
	float ragged = texture(rock_texture, xz * 0.004).r * 80.0;
	float snow = smoothstep(snow_line - 40.0 + ragged, snow_line + 30.0 + ragged, above) * smoothstep(0.6, 0.32, slope);
	col = mix(col, vec3(0.92, 0.94, 0.97), snow);
	ALBEDO = col;
	ROUGHNESS = mix(0.95, 0.55, snow);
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
	valley_floor = mean_height;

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
	grass->set_shader_parameter("valley_floor", valley_floor);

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

	_build_far_range(root, grass);
	_build_trees(root);
}

void RoadTerrain::_build_far_range(Node3D *p_root, const Ref<Material> &p_material) {
	// Mountains all round beyond the map's edge, so the horizon is never flat: a ring that starts
	// at the ground's own edge height and climbs to ranges 500-900 m high, snow-capped (the same
	// ground material), fading into the haze.
	Ref<FastNoiseLite> range;
	range.instantiate();
	range->set_seed(seed + 11);
	range->set_frequency(0.0009);
	range->set_fractal_octaves(5);
	range->set_fractal_type(FastNoiseLite::FRACTAL_RIDGED);
	const double half = size * 0.5 - cell * 0.5;
	constexpr int AROUND = 360;
	const double rings[] = { 0.0, 60.0, 200.0, 450.0, 800.0, 1300.0, 2000.0, 2900.0, 4000.0 };
	constexpr int RINGS = int(sizeof(rings) / sizeof(rings[0]));
	PackedVector3Array vertices;
	PackedInt32Array indices;
	for (int a = 0; a <= AROUND; a++) {
		const double angle = Math::TAU * a / AROUND;
		const Vector2 dir(Math::cos(angle), Math::sin(angle));
		const double to_edge = half / Math::max(Math::abs(dir.x), Math::abs(dir.y)); // out to the square's edge
		const Vector2 edge = dir * to_edge;
		const double edge_height = get_height(edge.x, edge.y);
		for (int r = 0; r < RINGS; r++) {
			const Vector2 p = edge + dir * rings[r];
			const double t = Math::smoothstep(0.0, 1.0, rings[r] / 2200.0);
			const double ridge = range->get_noise_2d(p.x, p.y) * 0.5 + 0.5;
			const double height = edge_height - (r == 0 ? 0.3 : 0.0) + t * (250.0 + 650.0 * ridge);
			vertices.push_back(Vector3(p.x, height, p.y));
		}
	}
	for (int a = 0; a < AROUND; a++) {
		for (int r = 0; r < RINGS - 1; r++) {
			const int i = a * RINGS + r, j = (a + 1) * RINGS + r;
			indices.append_array(PackedInt32Array({ i, j, i + 1, i + 1, j, j + 1 }));
		}
	}
	Ref<SurfaceTool> tool;
	tool.instantiate();
	tool->begin(Mesh::PRIMITIVE_TRIANGLES);
	for (const int index : indices) {
		tool->add_vertex(vertices[index]);
	}
	tool->generate_normals();
	MeshInstance3D *mesh = memnew(MeshInstance3D);
	mesh->set_name("FarRange");
	mesh->set_mesh(tool->commit());
	mesh->set_material_override(p_material);
	mesh->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	p_root->add_child(mesh);
}

namespace {
// Vegetation meshes, built once: vertex colours carry the shading (darker inside, lighter tips),
// the instance colour the species' and the tree's own tint.
Ref<ArrayMesh> make_conifer(double p_radius, double p_height, int p_tiers, uint32_t p_seed) {
	// A pine / fir: drooping tiers of jagged branches up a trunk.
	Ref<SurfaceTool> tool;
	tool.instantiate();
	tool->begin(Mesh::PRIMITIVE_TRIANGLES);
	uint32_t state = p_seed;
	auto rnd = [&]() { state = state * 1664525u + 1013904223u; return double(state >> 8) / double(1u << 24); };
	constexpr int SIDES = 11;
	for (int tier = 0; tier < p_tiers; tier++) {
		const double f = double(tier) / p_tiers;
		const double base = p_height * (0.18 + 0.68 * f);
		const double top = base + p_height * (0.42 - 0.12 * f);
		const double radius = p_radius * (1.0 - 0.78 * f);
		const Color inner(0.55, 0.6, 0.55), tip(1.08, 1.12, 1.0);
		for (int k = 0; k < SIDES; k++) {
			const double a0 = Math::TAU * k / SIDES, a1 = Math::TAU * (k + 1) / SIDES;
			const double r0 = radius * (0.8 + 0.4 * rnd()), r1 = radius * (0.8 + 0.4 * rnd());
			const double droop = -0.12 * radius;
			const Vector3 p0(Math::cos(a0) * r0, base + droop, Math::sin(a0) * r0);
			const Vector3 p1(Math::cos(a1) * r1, base + droop, Math::sin(a1) * r1);
			const Vector3 apex(0, top, 0), hub(0, base + 0.15 * radius, 0);
			tool->set_color(tip);
			tool->add_vertex(p0);
			tool->set_color(inner);
			tool->add_vertex(apex);
			tool->set_color(tip);
			tool->add_vertex(p1);
			// The underside, darker.
			tool->set_color(inner * 0.7);
			tool->add_vertex(p1);
			tool->add_vertex(hub);
			tool->add_vertex(p0);
		}
	}
	tool->generate_normals();
	return tool->commit();
}

Ref<ArrayMesh> make_blobs(int p_count, double p_spread, double p_lift, uint32_t p_seed) {
	// A leafy crown or a bush: a cluster of lumpy spheres, shaded darker underneath.
	Ref<SurfaceTool> tool;
	tool.instantiate();
	tool->begin(Mesh::PRIMITIVE_TRIANGLES);
	uint32_t state = p_seed;
	auto rnd = [&]() { state = state * 1664525u + 1013904223u; return double(state >> 8) / double(1u << 24); };
	constexpr int RINGS = 5, SEGMENTS = 8;
	for (int b = 0; b < p_count; b++) {
		const double angle = Math::TAU * b / Math::max(1, p_count) + rnd();
		const Vector3 centre = b == 0 ? Vector3(0, p_lift, 0) : Vector3(Math::cos(angle) * p_spread, p_lift + (rnd() - 0.4) * p_spread, Math::sin(angle) * p_spread);
		const double radius = b == 0 ? 1.0 : 0.55 + 0.35 * rnd();
		auto point = [&](int ring, int seg) {
			const double v = Math::PI * ring / RINGS, u = Math::TAU * seg / SEGMENTS;
			const double lump = 1.0 + 0.16 * Math::sin(u * 3.0 + b) * Math::sin(v * 2.0);
			return centre + Vector3(Math::sin(v) * Math::cos(u), Math::cos(v) * 0.85, Math::sin(v) * Math::sin(u)) * radius * lump;
		};
		for (int ring = 0; ring < RINGS; ring++) {
			for (int seg = 0; seg < SEGMENTS; seg++) {
				const Vector3 q[4] = { point(ring, seg), point(ring, seg + 1), point(ring + 1, seg + 1), point(ring + 1, seg) };
				const int order[6] = { 0, 1, 2, 0, 2, 3 };
				for (const int o : order) {
					const double up = (q[o].y - centre.y) / radius; // -1 underside .. 1 top
					tool->set_color(Color(1, 1, 1) * float(0.62 + 0.45 * (up * 0.5 + 0.5)));
					tool->add_vertex(q[o]);
				}
			}
		}
	}
	tool->generate_normals();
	return tool->commit();
}

Ref<ArrayMesh> make_tuft() {
	// A clump of grass: thin blades leaning out from a point, pale tips.
	Ref<SurfaceTool> tool;
	tool.instantiate();
	tool->begin(Mesh::PRIMITIVE_TRIANGLES);
	constexpr int BLADES = 7;
	for (int k = 0; k < BLADES; k++) {
		const double a = Math::TAU * k / BLADES;
		const Vector3 out(Math::cos(a), 0, Math::sin(a));
		const Vector3 side(-out.z, 0, out.x);
		const double h = 0.35 + 0.25 * ((k * 37) % 7) / 7.0;
		tool->set_color(Color(0.55, 0.6, 0.45));
		tool->add_vertex(side * 0.03);
		tool->set_color(Color(1.15, 1.1, 0.85));
		tool->add_vertex(out * 0.22 + Vector3(0, h, 0));
		tool->set_color(Color(0.55, 0.6, 0.45));
		tool->add_vertex(-side * 0.03);
	}
	tool->generate_normals();
	return tool->commit();
}

const char *FOLIAGE_SHADER = R"(
shader_type spatial;
render_mode cull_disabled;
// Leaves and needles: the vertex colour's shading times the tree's tint; they sway in the wind
// (more at the top, each tree on its own beat).
uniform float sway = 1.0;
uniform float roughness_value = 0.85;
void vertex() {
	vec3 origin = MODEL_MATRIX[3].xyz;
	float t = TIME * 1.3 + origin.x * 0.05 + origin.z * 0.07;
	float h = max(VERTEX.y, 0.0);
	VERTEX.x += sin(t) * 0.018 * h * sway;
	VERTEX.z += cos(t * 0.83) * 0.013 * h * sway;
}
void fragment() {
	ALBEDO = COLOR.rgb;
	ROUGHNESS = roughness_value;
	BACKLIGHT = COLOR.rgb * 0.25;
}
)";
} // namespace

void RoadTerrain::_build_trees(Node3D *p_root) {
	// Vegetation by altitude and ground: oaks and birches in the valleys, pines and firs higher
	// up, bushes along the roads and in clearings, grass tufts and stones on the verges, boulders
	// on the mountainsides. Woods come in patches; every tree has its own size, tint and lean.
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
	std::vector<Instance> trunks, birch_trunks, pines, firs, oaks, birches, bushes, tufts, stones, rocks;
	StaticBody3D *solid = memnew(StaticBody3D);
	solid->set_name("TreeBodies");
	solid->set_meta("surface", "wood");
	Ref<CylinderShape3D> trunk_shape;
	trunk_shape.instantiate();
	trunk_shape->set_radius(0.3);
	trunk_shape->set_height(4.0);
	// Upright, turned at random, leaning a few degrees.
	auto stand = [&](double p_scale, double p_lean) {
		return Basis::from_euler(Vector3(random->randf_range(-p_lean, p_lean), random->randf_range(0.0, Math::TAU), random->randf_range(-p_lean, p_lean))).scaled(Vector3(p_scale, p_scale, p_scale));
	};
	auto tint = [&](double p_r, double p_g, double p_b) {
		const double v = random->randf_range(0.78, 1.18);
		return Color(p_r * v * random->randf_range(0.88, 1.12), p_g * v, p_b * v * random->randf_range(0.85, 1.15));
	};
	const double lean = Math::deg_to_rad(4.0);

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
		const double above = ground - valley_floor;
		if (above > 300.0 + random->randf() * 60.0) {
			continue; // the tree line
		}
		const double patch = woods->get_noise_2d(x, z) * 0.5 + 0.5;
		if (random->randf() > Math::lerp(0.22, 1.0, Math::smoothstep(0.35, 0.6, patch))) {
			continue;
		}
		trees++;
		const double scale = random->randf_range(0.7, 1.5);
		const Vector3 at(x, ground - 0.1, z);
		const double conifer_share = Math::clamp((above + 20.0) / 160.0, 0.2, 0.95);
		const double pick = random->randf();
		if (pick < conifer_share) {
			const bool fir = random->randf() < 0.35;
			const Basis b = stand(scale * (fir ? 1.1 : 1.0), lean);
			trunks.push_back({ Transform3D(b, at), Color(0.3, 0.22, 0.15) });
			(fir ? firs : pines).push_back({ Transform3D(b, at), fir ? tint(0.07, 0.17, 0.1) : tint(0.1, 0.21, 0.1) });
		} else if (random->randf() < 0.22) {
			// A birch: pale trunk, a light airy crown.
			const Basis b = stand(scale * 0.9, lean * 1.5);
			birch_trunks.push_back({ Transform3D(b.scaled(Vector3(0.7, 1.5, 0.7)), at), Color(0.85, 0.83, 0.78) });
			birches.push_back({ Transform3D(b.scaled(Vector3(1.4, 2.0, 1.4)), at + b.xform(Vector3(0, 3.0, 0))), tint(0.32, 0.45, 0.16) });
		} else {
			// An oak: a thick trunk and a broad lumpy crown, sometimes autumn-tinged.
			const Basis b = stand(scale, lean);
			trunks.push_back({ Transform3D(b.scaled(Vector3(1.4, 1.1, 1.4)), at), Color(0.34, 0.26, 0.18) });
			const Color leaves = random->randf() < 0.18 ? tint(0.42, 0.4, 0.13) : tint(0.16, 0.31, 0.11);
			oaks.push_back({ Transform3D(b.scaled(Vector3(2.4, 2.0, 2.4)), at + b.xform(Vector3(0, 2.6, 0))), leaves });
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
		const double s = random->randf_range(0.5, 1.4);
		bushes.push_back({ Transform3D(stand(s, lean).scaled(Vector3(1.2, 0.8, 1.1)), Vector3(x, get_height(x, z) - 0.15, z)), tint(0.2, 0.32, 0.12) });
	}
	// The verges: grass tufts and stones from just off the road out to the field.
	for (int i = 0; i < int(tree_count * 4); i++) {
		const double x = random->randf_range(-half, half);
		const double z = random->randf_range(-half, half);
		const Nearest near = _nearest(x, z);
		const double clear = near.outer + near.flat + 0.4;
		if (near.distance < clear || near.distance > clear + 14.0 || _in_flat(x, z, 1.0)) {
			continue;
		}
		const double ground = get_height(x, z);
		if (random->randf() < 0.9) {
			const double s = random->randf_range(0.7, 1.5);
			tufts.push_back({ Transform3D(stand(s, lean * 2.0), Vector3(x, ground - 0.02, z)), random->randf() < 0.3 ? tint(0.42, 0.4, 0.2) : tint(0.25, 0.36, 0.14) });
		} else {
			const double s = random->randf_range(0.12, 0.45);
			const Basis b = Basis::from_euler(Vector3(random->randf_range(-0.5, 0.5), random->randf_range(0.0, Math::TAU), random->randf_range(-0.5, 0.5))).scaled(Vector3(random->randf_range(1.0, 1.6), random->randf_range(0.5, 0.9), random->randf_range(0.9, 1.4)) * s);
			const double g = random->randf_range(0.3, 0.45);
			stones.push_back({ Transform3D(b, Vector3(x, ground + 0.05 * s, z)), Color(g, g * 0.96, g * 0.9) });
		}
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

	Ref<Shader> foliage_shader;
	foliage_shader.instantiate();
	foliage_shader->set_code(FOLIAGE_SHADER);
	// Drawn in tiles, each only out to `p_range` m (beyond that the haze hides it anyway), so
	// the GPU never handles the whole map's vegetation at once.
	constexpr double TILE = 500.0;
	auto forest = [&](const char *p_name, const Ref<Mesh> &p_mesh, double p_roughness, const std::vector<Instance> &p_instances, double p_range, bool p_shadows, double p_sway) {
		Ref<ShaderMaterial> material;
		material.instantiate();
		material->set_shader(foliage_shader);
		material->set_shader_parameter("sway", p_sway);
		material->set_shader_parameter("roughness_value", p_roughness);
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
	trunk->set_top_radius(0.12);
	trunk->set_bottom_radius(0.24);
	trunk->set_height(4.0);
	trunk->set_radial_segments(7);
	Ref<ArrayMesh> trunk_mesh;
	trunk_mesh.instantiate();
	{
		// Standing on the ground (the cylinder's origin is its middle).
		Array arrays = trunk->get_mesh_arrays();
		PackedVector3Array v = arrays[Mesh::ARRAY_VERTEX];
		for (int i = 0; i < v.size(); i++) {
			v.set(i, v[i] + Vector3(0, 2.0, 0));
		}
		arrays[Mesh::ARRAY_VERTEX] = v;
		trunk_mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
	}
	Ref<SphereMesh> boulder;
	boulder.instantiate();
	boulder->set_radius(1.0);
	boulder->set_height(2.0);
	boulder->set_radial_segments(6);
	boulder->set_rings(4);
	forest("Trunks", trunk_mesh, 0.9, trunks, 900.0, false, 0.15);
	forest("BirchTrunks", trunk_mesh, 0.8, birch_trunks, 700.0, false, 0.3);
	forest("Pines", make_conifer(2.4, 10.0, 4, 3u), 0.85, pines, 1400.0, true, 0.6);
	forest("Firs", make_conifer(1.7, 12.0, 5, 9u), 0.85, firs, 1400.0, true, 0.5);
	forest("Oaks", make_blobs(6, 1.0, 0.0, 5u), 0.8, oaks, 1400.0, true, 1.0);
	forest("Birches", make_blobs(4, 0.7, 0.0, 17u), 0.75, birches, 1000.0, true, 1.3);
	forest("Bushes", make_blobs(3, 0.6, 0.35, 23u), 0.85, bushes, 450.0, false, 0.8);
	forest("GrassTufts", make_tuft(), 0.9, tufts, 110.0, false, 2.0);
	forest("Stones", boulder, 0.95, stones, 160.0, false, 0.0);
	forest("Boulders", boulder, 0.95, rocks, 900.0, false, 0.0);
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
