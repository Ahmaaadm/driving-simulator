#include "world/road.h"
#include "world/traffic_light.h"

#include <algorithm>

#include <godot_cpp/classes/box_mesh.hpp>
#include <godot_cpp/classes/box_shape3d.hpp>
#include <godot_cpp/classes/collision_shape3d.hpp>
#include <godot_cpp/classes/concave_polygon_shape3d.hpp>
#include <godot_cpp/classes/curve3d.hpp>
#include <godot_cpp/classes/cylinder_mesh.hpp>
#include <godot_cpp/classes/fast_noise_lite.hpp>
#include <godot_cpp/classes/gradient.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/multi_mesh.hpp>
#include <godot_cpp/classes/multi_mesh_instance3d.hpp>
#include <godot_cpp/classes/noise_texture2d.hpp>
#include <godot_cpp/classes/label3d.hpp>
#include <godot_cpp/classes/omni_light3d.hpp>
#include <godot_cpp/classes/torus_mesh.hpp>
#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/classes/shader.hpp>
#include <godot_cpp/classes/spot_light3d.hpp>
#include <godot_cpp/classes/static_body3d.hpp>
#include <godot_cpp/classes/surface_tool.hpp>
#include <godot_cpp/core/math.hpp>

using namespace godot;

namespace {
const Vector3 UP(0, 1, 0);
constexpr double LINE_LIFT = 0.006; // m paint above the asphalt
constexpr double EDGE_LINE_WIDTH = 0.15;
constexpr double CENTRE_LINE_WIDTH = 0.12;
constexpr double BANK_RADIUS = 60.0; // m: corners this tight (or tighter) get the full bank
constexpr double RAIL_LOW = 0.45, RAIL_HIGH = 0.8; // m: the beam
constexpr int RAIL_EXTEND = 8; // samples the rail continues before and after a corner
constexpr double ZONE_BLEND = 30.0; // m over which one zone's cross-section turns into the next
constexpr double FLOOR_HEIGHT = 3.1; // m per storey
constexpr double SKIRT_WIDTH = 4.0; // m of grass bank beyond the verge edge
constexpr double SKIRT_SLOPE = 0.6; // its fall per m

enum Centre {
	CENTRE_NONE,
	CENTRE_DASHED,
	CENTRE_DOUBLE,
};
enum ShoulderType {
	SHOULDER_GRAVEL,
	SHOULDER_PAVED,
	SHOULDER_KERB, // a raised pavement
};

struct Surface {
	const char *name;
	double grip;
};
const Surface ASPHALT = { "asphalt", 1.0 };
const Surface CONCRETE = { "concrete", 0.9 };
const Surface GRAVEL = { "gravel", 0.65 };
const Surface GRASS = { "grass", 0.5 };

struct Profile {
	const char *name;
	double width, shoulder;
	ShoulderType shoulder_type;
	double lift, fall; // kerb height; outer edge of the shoulder relative to its inner edge
	double verge, verge_drop;
	const Surface *verge_surface;
	Centre centre;
	bool edge_lines;
	double lane_line; // m from the centre of the lane lines (2+2), 0 = none
	double dash, dash_period;
	double rail_radius; // 0 = none, < 0 = continuous both sides
	double post_spacing;
	double bank; // degrees
	double lamp_spacing; // 0 = none
	bool houses;
	double chevron_radius; // bends tighter than this get chevron boards, 0 = none
	double flat; // m beside the road the terrain keeps level
};
const Profile PROFILES[Road::KIND_COUNT] = {
	{ "country", 7.0, 1.0, SHOULDER_GRAVEL, 0.0, -0.04, 3.0, 0.6, &GRASS, CENTRE_DASHED, true, 0.0, 4.0, 12.0, 120.0, 50.0, 5.0, 0.0, false, 50.0, 0.0 },
	{ "highway", 14.0, 2.5, SHOULDER_PAVED, 0.0, -0.02, 4.0, 1.2, &GRASS, CENTRE_DOUBLE, true, 3.5, 3.0, 12.0, -1.0, 0.0, 4.0, 42.0, false, 0.0, 12.0 },
	{ "village", 5.6, 2.0, SHOULDER_KERB, 0.14, 0.0, 1.0, 0.0, &CONCRETE, CENTRE_NONE, false, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 26.0, true, 0.0, 30.0 },
	{ "mountain", 5.8, 0.6, SHOULDER_GRAVEL, 0.0, -0.04, 2.0, 0.8, &GRASS, CENTRE_DASHED, true, 0.0, 3.0, 9.0, 300.0, 25.0, 3.0, 0.0, false, 45.0, 0.0 },
};

const char *HOUSE_SHADER = R"(
shader_type spatial;
// Village houses. UV = metres (along the wall, above the street). COLOR.a says what a face is:
// > 0.9 a wall with windows (shops on some ground floors, shutters on some houses), 0.4-0.9 a
// plain wall (gables, parapets), 0.1-0.4 a tiled roof, < 0.1 a concrete roof.
// UV2.x = this house's random seed, UV2.y > 0.5 = shopfront ground floor.
uniform float night = 0.0;
varying flat float kind;
varying flat vec2 house;
void vertex() {
	kind = COLOR.a;
	house = UV2;
}
// No sin(): precise at any coordinate.
float hash(vec2 p) {
	vec3 p3 = fract(vec3(p.xyx) * 0.1031);
	p3 += dot(p3, p3.yzx + 33.33);
	return fract((p3.x + p3.y) * p3.z);
}
void fragment() {
	vec3 base = COLOR.rgb;
	float id = floor(house.x * 997.0);
	// Plaster isn't perfectly even.
	float grain = hash(floor(UV * 2.0) + id) * 0.06 + hash(floor(UV * 0.5) + id * 0.3) * 0.05;
	ALBEDO = base * (0.92 + grain);
	ROUGHNESS = 0.92;
	if (kind > 0.9) {
		float level = floor(UV.y / 3.1);
		float fy = fract(UV.y / 3.1);
		float column = floor(UV.x / 3.0);
		float fx = fract(UV.x / 3.0);
		bool window = level >= 1.0 && fx > 0.32 && fx < 0.68 && fy > 0.3 && fy < 0.82;
		bool frame = level >= 1.0 && fx > 0.29 && fx < 0.71 && fy > 0.27 && fy < 0.85 && !window;
		bool shutter = level >= 1.0 && hash(vec2(id, 7.0)) > 0.45 && ((fx > 0.18 && fx < 0.3) || (fx > 0.7 && fx < 0.82)) && fy > 0.3 && fy < 0.82;
		bool shop = level < 1.0 && house.y > 0.5 && fx > 0.08 && fx < 0.92 && fy > 0.06 && fy < 0.78;
		bool door = level < 1.0 && house.y <= 0.5 && fx > 0.38 && fx < 0.62 && fy < 0.7 && hash(vec2(column, id * 0.37)) > 0.55;
		if (fy < 0.035 && level >= 1.0) {
			ALBEDO = base * 0.8; // floor slab line
		}
		if (UV.y < 0.0) {
			ALBEDO = vec3(0.42, 0.4, 0.37); // stone plinth below the pavement
		}
		if (frame) {
			ALBEDO = vec3(0.86, 0.85, 0.82);
		}
		if (shutter) {
			float h = hash(vec2(id, 3.0));
			vec3 paint = h < 0.33 ? vec3(0.18, 0.36, 0.25) : (h < 0.66 ? vec3(0.2, 0.32, 0.48) : vec3(0.42, 0.26, 0.16));
			ALBEDO = paint * (fract(UV.y * 8.0) < 0.5 ? 0.9 : 1.0); // slats
		}
		if (window || shop) {
			ALBEDO = vec3(0.05, 0.06, 0.07);
			ROUGHNESS = 0.35;
			SPECULAR = 0.6;
			float lit = hash(vec2(column + id * 0.37, level + id * 0.11));
			if (shop) {
				lit = hash(vec2(id * 0.37, 3.0)) * 1.4;
			}
			if (lit > 0.5) {
				EMISSION = vec3(1.0, 0.75, 0.45) * night * (0.25 + 0.35 * lit);
			}
		} else if (door) {
			ALBEDO = vec3(0.3, 0.19, 0.11);
		}
	} else if (kind > 0.4) {
		// plain plaster
	} else if (kind > 0.1) {
		// Clay tiles: courses down the slope, a little uneven.
		float course = fract(UV.y * 3.2);
		float tile = hash(vec2(floor(UV.x * 4.0), floor(UV.y * 3.2)) + id);
		ALBEDO = base * (course < 0.18 ? 0.7 : 0.9 + 0.2 * tile);
		ROUGHNESS = 0.8;
	} else {
		ALBEDO = vec3(0.55, 0.54, 0.51) * (0.9 + grain);
	}
}
)";

const char *CHEVRON_SHADER = R"(
shader_type spatial;
render_mode cull_disabled;
// A bend warning board: black and yellow chevrons pointing toward -U (into the bend). Seen
// from behind it is mirrored, which is right for traffic the other way.
void fragment() {
	if (!FRONT_FACING) {
		NORMAL = -NORMAL;
	}
	vec2 p = UV - vec2(0.5);
	float d = -p.x * 1.6 + abs(p.y) * 1.2;
	vec3 c = fract(d * 2.2 + 0.25) < 0.5 ? vec3(0.95, 0.72, 0.04) : vec3(0.02);
	if (abs(p.x) > 0.45 || abs(p.y) > 0.45) {
		c = vec3(0.02);
	}
	ALBEDO = c;
	ROUGHNESS = 0.35;
	EMISSION = c * 0.12; // retroreflective sheeting
}
)";
} // namespace

void Road::_enter_tree() {
	add_to_group("night_listeners");
	add_to_group("roads"); // the mini map finds the map's road here
}

void Road::_ready() {
	if (get_curve().is_valid() && !get_curve()->is_connected("changed", callable_mp(this, &Road::_on_curve_changed))) {
		get_curve()->connect("changed", callable_mp(this, &Road::_on_curve_changed));
	}
	rebuild();
}

void Road::_on_curve_changed() {
	_queue_rebuild();
}

void Road::_queue_rebuild() {
	if (is_inside_tree() && !rebuild_queued) {
		rebuild_queued = true;
		call_deferred("rebuild");
	}
}

void Road::_parse_zones() {
	zone_list.clear();
	for (const String &entry : zones) {
		const PackedStringArray parts = entry.split(":");
		if (parts.size() != 2) {
			WARN_PRINT("Road: zone entries are \"distance:kind\", got " + entry);
			continue;
		}
		Kind kind = KIND_COUNT;
		for (int k = 0; k < KIND_COUNT; k++) {
			if (parts[1].strip_edges() == PROFILES[k].name) {
				kind = Kind(k);
			}
		}
		if (kind == KIND_COUNT) {
			WARN_PRINT("Road: unknown zone kind " + parts[1]);
			continue;
		}
		zone_list.push_back({ parts[0].to_float(), kind });
	}
	std::sort(zone_list.begin(), zone_list.end(), [](const Zone &a, const Zone &b) { return a.from < b.from; });
}

Road::Kind Road::_kind_at(double p_distance) const {
	if (zone_list.empty()) {
		return KIND_COUNTRY;
	}
	Kind kind = closed ? zone_list.back().kind : zone_list.front().kind;
	for (const Zone &zone : zone_list) {
		if (p_distance >= zone.from) {
			kind = zone.kind;
		}
	}
	return kind;
}

int Road::_index_at(double p_distance) const {
	if (samples.empty()) {
		return 0;
	}
	const double spacing = length / Math::max(1, int(samples.size()) - (closed ? 0 : 1));
	const int n = int(samples.size());
	const int i = int(Math::round(p_distance / spacing));
	return closed ? (i % n + n) % n : Math::clamp(i, 0, n - 1);
}

void Road::_sample() {
	samples.clear();
	length = 0.0;
	_parse_zones();
	const Ref<Curve3D> curve = get_curve();
	if (curve.is_null() || curve->get_point_count() < 2) {
		return;
	}
	length = curve->get_baked_length();
	const int count = Math::max(4, int(Math::round(length / step)));
	const double spacing = length / count;
	const int last = closed ? count - 1 : count;
	auto at = [&](double p_distance) {
		if (closed) {
			p_distance = Math::fposmod(p_distance, length);
		} else {
			p_distance = Math::clamp(p_distance, 0.0, length);
		}
		return curve->sample_baked(p_distance, true);
	};
	for (int i = 0; i <= last; i++) {
		Sample sample;
		sample.distance = i * spacing;
		sample.position = at(sample.distance);
		sample.forward = (at(sample.distance + 0.5) - at(sample.distance - 0.5)).normalized();
		samples.push_back(sample);
	}

	// Cross-section: each zone's profile, blended across ZONE_BLEND at the changes. Without
	// zones, the road's own width / shoulder / verge.
	auto wrap = [&](double p_d) { return closed ? Math::fposmod(p_d, length) : p_d; };
	for (Sample &sample : samples) {
		sample.kind = _kind_at(sample.distance);
		const Profile &p = PROFILES[sample.kind];
		double w = zone_list.empty() ? width : p.width;
		double sh = zone_list.empty() ? shoulder : p.shoulder;
		double ve = zone_list.empty() ? verge : p.verge;
		double lift = p.lift, fall = p.fall, drop = p.verge_drop, flat = p.flat;
		// Blend toward the neighbouring zone near a change.
		for (const Zone &zone : zone_list) {
			double d = sample.distance - zone.from;
			if (closed) {
				d = Math::fposmod(d + length * 0.5, length) - length * 0.5;
			}
			if (Math::abs(d) >= ZONE_BLEND * 0.5) {
				continue;
			}
			const Profile &before = PROFILES[_kind_at(wrap(zone.from - 1.0))];
			const Profile &after = PROFILES[zone.kind];
			const double t = Math::smoothstep(-ZONE_BLEND * 0.5, ZONE_BLEND * 0.5, d);
			w = Math::lerp(before.width, after.width, t);
			sh = Math::lerp(before.shoulder, after.shoulder, t);
			ve = Math::lerp(before.verge, after.verge, t);
			lift = Math::lerp(before.lift, after.lift, t);
			fall = Math::lerp(before.fall, after.fall, t);
			drop = Math::lerp(before.verge_drop, after.verge_drop, t);
			flat = Math::lerp(before.flat, after.flat, t);
		}
		sample.half = w * 0.5;
		sample.shoulder = sh;
		sample.verge = ve;
		sample.lift = lift;
		sample.fall = fall;
		sample.verge_drop = drop;
		sample.flat = flat;
	}

	// Curvature from the change of heading (horizontal), smoothed; + = turning left.
	const int n = int(samples.size());
	auto index = [&](int p_i) { return closed ? (p_i % n + n) % n : Math::clamp(p_i, 0, n - 1); };
	std::vector<double> raw(n);
	for (int i = 0; i < n; i++) {
		Vector3 a = samples[index(i - 1)].forward;
		Vector3 b = samples[index(i + 1)].forward;
		a.y = 0;
		b.y = 0;
		const double turn = Math::atan2(double(a.normalized().cross(b.normalized()).y), double(a.normalized().dot(b.normalized())));
		raw[i] = turn / (2.0 * spacing);
	}
	for (int i = 0; i < n; i++) {
		double sum = 0.0;
		for (int k = -4; k <= 4; k++) {
			sum += raw[index(i + k)];
		}
		samples[i].curvature = sum / 9.0;
	}

	// Frames: banked into the corner, the outside edge raised.
	std::vector<double> bank(n);
	for (int i = 0; i < n; i++) {
		const double zone_bank = zone_list.empty() ? max_bank : PROFILES[samples[i].kind].bank;
		bank[i] = Math::deg_to_rad(zone_bank) * Math::clamp(samples[i].curvature * BANK_RADIUS, -1.0, 1.0);
	}
	for (int i = 0; i < n; i++) {
		double smooth = 0.0; // so the bank eases in where a zone changes
		for (int k = -5; k <= 5; k++) {
			smooth += bank[index(i + k)];
		}
		smooth /= 11.0;
		Sample &sample = samples[i];
		const Vector3 flat_right = sample.forward.cross(UP).normalized();
		const Vector3 level_up = flat_right.cross(sample.forward).normalized();
		sample.up = (level_up * Math::cos(smooth) - flat_right * Math::sin(smooth)).normalized();
		sample.right = sample.forward.cross(sample.up).normalized();
	}
}

double Road::get_paved_half_width() const {
	double widest = width * 0.5 + shoulder;
	for (const Sample &s : samples) {
		widest = Math::max(widest, s.paved());
	}
	return widest;
}

double Road::get_half_width() const {
	double widest = width * 0.5 + shoulder + verge;
	for (const Sample &s : samples) {
		widest = Math::max(widest, s.outer());
	}
	return widest;
}

void Road::set_wetness(double p_value) {
	wetness = Math::clamp(p_value, 0.0, 1.0);
	for (const WetMaterial &wet : wet_materials) {
		if (wet.shader.is_valid()) {
			wet.shader->set_shader_parameter("wetness", wetness);
			continue;
		}
		if (wet.material.is_null()) {
			continue;
		}
		// Water fills the texture's pores: darker and nearly mirror-smooth on asphalt.
		wet.material->set_roughness(Math::lerp(wet.roughness, 0.06, wetness * wet.gloss));
		wet.material->set_albedo(wet.albedo * (1.0 - wet.darken * wetness));
		wet.material->set_specular(Math::lerp(0.5, 0.8, wetness));
	}
}

const char *ASPHALT_SHADER = R"(
shader_type spatial;
// Asphalt, in road space (UV: x m across from the centre line, y m along): the grain, colour
// drifting along the road, darker polished wheel tracks in each lane, square repair patches and
// thin cracks. Wet, it darkens and turns to a mirror (the tracks first).
uniform sampler2D grain : filter_linear_mipmap, repeat_enable;
uniform float lane_centre = 1.75; // m from the centre line to each lane's middle
uniform float wetness = 0.0;
float hash(vec2 p) {
	return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}
void fragment() {
	vec2 uv = UV;
	float g = texture(grain, uv * 0.25).r;
	float g2 = texture(grain, uv * 1.3 + vec2(0.3, 0.7)).r;
	vec3 base = vec3(0.17, 0.17, 0.18) * (0.72 + 0.55 * g) * (0.9 + 0.2 * g2);
	base *= 0.86 + 0.28 * texture(grain, vec2(uv.x * 0.01, uv.y * 0.0035)).g;
	// Wheel tracks: two per lane, 0.8 m either side of its middle.
	float off = abs(abs(uv.x) - lane_centre);
	float track = smoothstep(0.42, 0.05, abs(off - 0.8)) * (0.6 + 0.4 * texture(grain, vec2(uv.x * 0.4, uv.y * 0.02)).r);
	base *= 1.0 - 0.3 * track;
	// Repairs: darker, newer rectangles here and there.
	vec2 cell = vec2(uv.x / 2.6, uv.y / 11.0);
	vec2 f = fract(cell);
	float patch = step(0.92, hash(floor(cell))) * step(0.1, f.x) * step(f.x, 0.9) * step(0.12, f.y) * step(f.y, 0.7);
	base = mix(base, vec3(0.085, 0.085, 0.095) * (0.85 + 0.3 * g), patch);
	// Cracks: thin dark lines where the old surface has given way.
	float c = texture(grain, uv * vec2(0.09, 0.05) + vec2(0.17, 0.41)).r;
	float crack = (1.0 - smoothstep(0.0, 0.018, abs(c - 0.5))) * smoothstep(0.55, 0.7, texture(grain, uv * 0.012).g) * (1.0 - patch);
	base *= 1.0 - 0.65 * crack;
	ALBEDO = base * (1.0 - 0.45 * wetness);
	ROUGHNESS = mix(0.9 - 0.15 * track, 0.06, wetness * mix(0.85, 1.0, track));
	SPECULAR = mix(0.45, 0.8, wetness);
}
)";

const char *PAINT_SHADER = R"(
shader_type spatial;
// Road paint, worn: patchy where the wheels run, scuffed through to the asphalt in places.
uniform sampler2D grain : filter_linear_mipmap, repeat_enable;
uniform float wetness = 0.0;
varying vec3 world_position;
void vertex() {
	world_position = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
}
void fragment() {
	vec2 xz = world_position.xz;
	float wear = smoothstep(0.45, 0.8, texture(grain, xz * 0.35).r) * 0.75 + texture(grain, xz * 2.5).g * 0.25;
	vec3 paint = mix(vec3(0.86, 0.86, 0.82), vec3(0.3, 0.3, 0.31), wear * 0.75);
	ALBEDO = paint * (1.0 - 0.15 * wetness);
	ROUGHNESS = mix(0.6, 0.15, wetness * 0.7);
}
)";

Ref<StandardMaterial3D> Road::_material(const Color &p_base, const Color &p_variation, double p_roughness, double p_uv_scale, int p_seed) const {
	Ref<FastNoiseLite> noise;
	noise.instantiate();
	noise->set_seed(p_seed);
	noise->set_frequency(0.05);
	noise->set_fractal_octaves(5);
	Ref<Gradient> ramp;
	ramp.instantiate();
	ramp->set_color(0, p_base);
	ramp->set_color(1, p_variation);
	Ref<NoiseTexture2D> texture;
	texture.instantiate();
	texture->set_width(512);
	texture->set_height(512);
	texture->set_seamless(true);
	texture->set_noise(noise);
	texture->set_color_ramp(ramp);
	Ref<StandardMaterial3D> material;
	material.instantiate();
	material->set_texture(BaseMaterial3D::TEXTURE_ALBEDO, texture);
	material->set_roughness(p_roughness);
	material->set_uv1_scale(Vector3(p_uv_scale, p_uv_scale, 1.0));
	return material;
}

void Road::rebuild() {
	rebuild_queued = false;
	if (Node *old = get_node_or_null("Generated")) {
		remove_child(old);
		old->queue_free();
	}
	lamp_lights.clear();
	_sample();
	if (samples.size() < 2) {
		return;
	}
	Node3D *root = memnew(Node3D);
	root->set_name("Generated");
	add_child(root); // no owner: rebuilt every time, never saved into the scene
	_build_surfaces(root);
	_build_rails(root);
	_build_posts(root);
	_build_chevrons(root);
	_build_lamps(root);
	_build_houses(root);
	_build_bumps(root);
	_build_traffic_lights(root);
	_build_signs(root);
	set_night(night);
	if (wetness > 0.0) {
		set_wetness(wetness); // the new materials start dry
	}
}

Vector2 Road::section_point(const Sample &p_s, int p_e) {
	if (p_e < 0 || p_e > 7) {
		// The skirt: a bank of grass on from the verge edge, down into the terrain, so the road
		// never ends in a step or a gap whatever the ground does beside it.
		const Vector2 edge = section_point(p_s, p_e < 0 ? 0 : 7);
		double width = SKIRT_WIDTH;
		const double side = p_e < 0 ? -1.0 : 1.0;
		if (p_s.curvature * side < -1e-6) {
			width = Math::clamp(0.8 / Math::abs(p_s.curvature) - Math::abs(edge.x), 0.0, SKIRT_WIDTH);
		}
		return Vector2(edge.x + side * width, edge.y - width * SKIRT_SLOPE);
	}
	// Cross-section points (lateral m, height m in the banked frame), left to right:
	// verge edge, shoulder outer, kerb top, asphalt edge | asphalt edge, kerb top, shoulder outer, verge edge.
	const double side = p_e < 4 ? -1.0 : 1.0;
	const int k = p_e < 4 ? 3 - p_e : p_e - 4; // 0 = asphalt edge .. 3 = verge edge
	double x = p_s.half, y = 0.0;
	if (k >= 1) {
		// Kerbs are splayed (a 45 degree face), so a wheel climbs them rather than snagging.
		y = p_s.lift;
		x += Math::min(p_s.lift, p_s.shoulder * 0.5);
	}
	if (k >= 2) {
		x = p_s.half + p_s.shoulder;
		y += p_s.fall;
	}
	if (k >= 3) {
		x += p_s.verge;
		y -= p_s.verge_drop;
	}
	// On the inside of a tight bend the section must not reach past the bend's centre (it would
	// fold over itself): squeeze it in.
	if (p_s.curvature * side < -1e-6) { // curvature + = turning left, the inside is the left (-)
		const double radius = 1.0 / Math::abs(p_s.curvature);
		const double limit = radius * 0.8;
		if (x > limit * 0.5) {
			x = limit * 0.5 + (limit * 0.5) * Math::tanh((x - limit * 0.5) / (limit * 0.5));
		}
	}
	return Vector2(x * side, y);
}

void Road::_build_surfaces(Node3D *p_root) {
	const int n = int(samples.size());
	const int segments = closed ? n : n - 1;
	// Cross-section points (lateral m, height m in the banked frame), left to right:
	// verge edge, shoulder outer, kerb top, asphalt edge | asphalt edge, kerb top, shoulder outer, verge edge.
	auto edge = [&](int p_i, int p_e) { return section_point(samples[p_i % n], p_e - 1); }; // 0 = left skirt foot
	auto point = [&](int p_i, const Vector2 &p_xy) {
		const Sample &s = samples[p_i % n];
		return s.position + s.right * p_xy.x + s.up * p_xy.y;
	};
	auto distance_at = [&](int p_i) { return p_i < n ? samples[p_i].distance : length; };

	// Which surface each strip of the section is in a zone.
	auto strip_surface = [&](int p_strip, Kind p_kind) -> const Surface * {
		if (p_strip == 0 || p_strip == 8) {
			return &GRASS; // the skirts
		}
		p_strip -= 1;
		const Profile &p = PROFILES[p_kind];
		const int k = p_strip < 3 ? 2 - p_strip : p_strip - 4; // 0 = kerb face, 1 = shoulder, 2 = verge; strip 3 = asphalt
		if (p_strip == 3) {
			return &ASPHALT;
		}
		if (k == 2) {
			return zone_list.empty() ? &GRASS : p.verge_surface;
		}
		switch (p.shoulder_type) {
			case SHOULDER_PAVED:
				return &ASPHALT;
			case SHOULDER_KERB:
				return &CONCRETE;
			default:
				return &GRAVEL;
		}
	};

	const Ref<StandardMaterial3D> asphalt = _material(Color(0.13, 0.13, 0.14), Color(0.24, 0.24, 0.25), 0.85, 0.25, 11);
	const Ref<StandardMaterial3D> concrete = _material(Color(0.5, 0.49, 0.46), Color(0.64, 0.62, 0.58), 0.9, 0.4, 17);
	const Ref<StandardMaterial3D> gravel = _material(Color(0.32, 0.29, 0.25), Color(0.5, 0.46, 0.4), 0.95, 0.5, 23);
	const Ref<StandardMaterial3D> grass = _material(Color(0.16, 0.25, 0.08), Color(0.3, 0.42, 0.15), 0.95, 0.1, 37);
	wet_materials.clear();
	// The asphalt's own shader: wear, wheel tracks, patches and cracks (grain from the same noise).
	Ref<Shader> asphalt_code;
	asphalt_code.instantiate();
	asphalt_code->set_code(ASPHALT_SHADER);
	Ref<ShaderMaterial> asphalt_shader;
	asphalt_shader.instantiate();
	asphalt_shader->set_shader(asphalt_code);
	asphalt_shader->set_shader_parameter("grain", asphalt->get_texture(BaseMaterial3D::TEXTURE_ALBEDO));
	asphalt_shader->set_shader_parameter("lane_centre", width * 0.25);
	paint_grain = asphalt->get_texture(BaseMaterial3D::TEXTURE_ALBEDO);
	wet_materials.push_back({ Ref<StandardMaterial3D>(), asphalt_shader, 0.85, 0.45, 0.88, Color(1, 1, 1) });
	wet_materials.push_back({ concrete, Ref<ShaderMaterial>(), 0.9, 0.35, 0.75, Color(1, 1, 1) });
	wet_materials.push_back({ gravel, Ref<ShaderMaterial>(), 0.95, 0.3, 0.4, Color(1, 1, 1) });
	wet_materials.push_back({ grass, Ref<ShaderMaterial>(), 0.95, 0.15, 0.2, Color(1, 1, 1) });

	for (const Surface *surface : { &ASPHALT, &CONCRETE, &GRAVEL, &GRASS }) {
		Ref<SurfaceTool> tool;
		tool.instantiate();
		tool->begin(Mesh::PRIMITIVE_TRIANGLES);
		PackedVector3Array faces;
		for (int strip = 0; strip < 9; strip++) {
			for (int i = 0; i < segments; i++) {
				if (strip_surface(strip, samples[i].kind) != surface) {
					continue;
				}
				const Vector2 a0 = edge(i, strip), b0 = edge(i, strip + 1);
				const Vector2 a1 = edge(i + 1, strip), b1 = edge(i + 1, strip + 1);
				if (a0.distance_to(b0) < 0.005 && a1.distance_to(b1) < 0.005) {
					continue; // no kerb here
				}
				const Vector3 p00 = point(i, a0), p01 = point(i, b0), p10 = point(i + 1, a1), p11 = point(i + 1, b1);
				const double v0 = distance_at(i), v1 = distance_at(i + 1);
				const Vector3 quad[6] = { p00, p10, p01, p01, p10, p11 };
				const Vector2 uv[6] = { Vector2(a0.x, v0), Vector2(a1.x, v1), Vector2(b0.x, v0), Vector2(b0.x, v0), Vector2(a1.x, v1), Vector2(b1.x, v1) };
				for (int k = 0; k < 6; k++) {
					tool->set_uv(uv[k]);
					tool->add_vertex(quad[k]);
					faces.push_back(quad[k]);
				}
			}
		}
		if (faces.is_empty()) {
			continue;
		}
		tool->generate_normals();
		MeshInstance3D *mesh = memnew(MeshInstance3D);
		mesh->set_name(String(surface->name).capitalize());
		mesh->set_mesh(tool->commit());
		if (surface == &ASPHALT) {
			mesh->set_material_override(asphalt_shader);
		} else {
			mesh->set_material_override(surface == &CONCRETE ? concrete : (surface == &GRAVEL ? gravel : grass));
		}
		p_root->add_child(mesh);

		StaticBody3D *body = memnew(StaticBody3D);
		body->set_name(String(surface->name).capitalize() + "Body");
		body->set_meta("surface", surface->name);
		body->set_meta("grip", surface->grip);
		Ref<ConcavePolygonShape3D> shape;
		shape.instantiate();
		shape->set_faces(faces);
		shape->set_backface_collision_enabled(true); // kerb faces
		CollisionShape3D *collision = memnew(CollisionShape3D);
		collision->set_shape(shape);
		body->add_child(collision);
		p_root->add_child(body);
	}

	// Paint, by zone: edge lines, the centre line (dashed or double solid), 2+2 lane lines.
	Ref<SurfaceTool> paint;
	paint.instantiate();
	paint->begin(Mesh::PRIMITIVE_TRIANGLES);
	auto line = [&](int p_i, double p_centre, double p_width) {
		const double l = p_centre - p_width * 0.5, r = p_centre + p_width * 0.5;
		const Vector3 quad[6] = { point(p_i, Vector2(l, LINE_LIFT)), point(p_i + 1, Vector2(l, LINE_LIFT)), point(p_i, Vector2(r, LINE_LIFT)),
			point(p_i, Vector2(r, LINE_LIFT)), point(p_i + 1, Vector2(l, LINE_LIFT)), point(p_i + 1, Vector2(r, LINE_LIFT)) };
		for (const Vector3 &v : quad) {
			paint->set_normal(samples[p_i % n].up);
			paint->add_vertex(v);
		}
	};
	for (int i = 0; i < segments; i++) {
		const Sample &s = samples[i];
		const Profile &p = PROFILES[s.kind];
		const bool on_dash = Math::fposmod(s.distance, p.dash_period) < p.dash;
		if (p.edge_lines || zone_list.empty()) {
			line(i, -(s.half - 0.25), EDGE_LINE_WIDTH);
			line(i, s.half - 0.25, EDGE_LINE_WIDTH);
		}
		switch (zone_list.empty() ? CENTRE_DASHED : p.centre) {
			case CENTRE_DASHED:
				if (on_dash) {
					line(i, 0.0, CENTRE_LINE_WIDTH);
				}
				break;
			case CENTRE_DOUBLE:
				line(i, -0.13, CENTRE_LINE_WIDTH);
				line(i, 0.13, CENTRE_LINE_WIDTH);
				break;
			default:
				break;
		}
		if (p.lane_line > 0.0 && on_dash && !zone_list.empty()) {
			line(i, -p.lane_line, CENTRE_LINE_WIDTH);
			line(i, p.lane_line, CENTRE_LINE_WIDTH);
		}
	}
	Ref<Shader> paint_code;
	paint_code.instantiate();
	paint_code->set_code(PAINT_SHADER);
	Ref<ShaderMaterial> white;
	white.instantiate();
	white->set_shader(paint_code);
	white->set_shader_parameter("grain", paint_grain);
	wet_materials.push_back({ Ref<StandardMaterial3D>(), white, 0.6, 0.15, 0.7, Color(1, 1, 1) });
	MeshInstance3D *lines = memnew(MeshInstance3D);
	lines->set_name("Lines");
	lines->set_mesh(paint->commit());
	lines->set_material_override(white);
	lines->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	p_root->add_child(lines);
}

void Road::_build_rails(Node3D *p_root) {
	const int n = int(samples.size());
	// Which side needs a rail at each sample: the outside of a tight corner (+1 right, -1 left),
	// both (2) where the zone has continuous rails.
	std::vector<int> side(n, 0);
	for (int i = 0; i < n; i++) {
		const double radius = zone_list.empty() ? rail_radius : PROFILES[samples[i].kind].rail_radius;
		if (radius < 0.0) {
			side[i] = 2;
			continue;
		}
		if (radius > 0.0 && Math::abs(samples[i].curvature) > 1.0 / radius) {
			const int outside = samples[i].curvature > 0.0 ? 1 : -1; // turning left: rail on the right
			for (int k = -RAIL_EXTEND; k <= RAIL_EXTEND; k++) {
				const int j = closed ? ((i + k) % n + n) % n : Math::clamp(i + k, 0, n - 1);
				if (!zone_list.empty() && PROFILES[samples[j].kind].rail_radius == 0.0) {
					continue;
				}
				side[j] = side[j] == 0 || side[j] == outside ? outside : 2;
			}
		}
	}
	for (int i = 0; i < n; i++) {
		if (_cleared(samples[i].distance)) {
			side[i] = 0; // a junction or a car park opens here
		}
	}

	Ref<SurfaceTool> beam;
	beam.instantiate();
	beam->begin(Mesh::PRIMITIVE_TRIANGLES);
	PackedVector3Array faces;
	std::vector<Transform3D> posts;
	for (const int wanted : { 1, -1 }) {
		for (int i = 0; i < n; i++) {
			const int next = i + 1;
			if (!closed && next >= n) {
				break;
			}
			const bool here = side[i] == wanted || side[i] == 2;
			const bool there = side[next % n] == wanted || side[next % n] == 2;
			if (!here) {
				continue;
			}
			const Sample &a = samples[i];
			const Sample &b = samples[next % n];
			const Vector3 base_a = a.position + a.right * ((a.paved() + 0.4) * wanted) + a.up * (a.lift + a.fall);
			const Vector3 base_b = b.position + b.right * ((b.paved() + 0.4) * wanted) + b.up * (b.lift + b.fall);
			if (i % 2 == 0) {
				posts.push_back(Transform3D(Basis(a.right, a.up, a.forward), base_a + a.up * (RAIL_HIGH * 0.5)));
			}
			if (!there) {
				continue;
			}
			const Vector3 a0 = base_a + a.up * RAIL_LOW, a1 = base_a + a.up * RAIL_HIGH;
			const Vector3 b0 = base_b + b.up * RAIL_LOW, b1 = base_b + b.up * RAIL_HIGH;
			// Both faces of the beam, so it shows and collides from either side.
			const Vector3 quad[12] = { a0, a1, b0, b0, a1, b1, a0, b0, a1, a1, b0, b1 };
			for (int k = 0; k < 12; k++) {
				beam->add_vertex(quad[k]);
				faces.push_back(quad[k]);
			}
		}
	}
	if (faces.is_empty()) {
		return;
	}
	beam->generate_normals();
	Ref<StandardMaterial3D> steel;
	steel.instantiate();
	steel->set_albedo(Color(0.7, 0.72, 0.74));
	steel->set_metallic(0.8);
	steel->set_roughness(0.35);
	steel->set_cull_mode(BaseMaterial3D::CULL_DISABLED);
	MeshInstance3D *rails = memnew(MeshInstance3D);
	rails->set_name("GuardRails");
	rails->set_mesh(beam->commit());
	rails->set_material_override(steel);
	p_root->add_child(rails);

	StaticBody3D *body = memnew(StaticBody3D);
	body->set_name("GuardRailBody");
	body->set_meta("surface", "metal");
	Ref<ConcavePolygonShape3D> shape;
	shape.instantiate();
	shape->set_faces(faces);
	shape->set_backface_collision_enabled(true);
	CollisionShape3D *collision = memnew(CollisionShape3D);
	collision->set_shape(shape);
	body->add_child(collision);
	p_root->add_child(body);

	Ref<BoxMesh> post_mesh;
	post_mesh.instantiate();
	post_mesh->set_size(Vector3(0.08, RAIL_HIGH + 0.1, 0.08));
	Ref<MultiMesh> multi;
	multi.instantiate();
	multi->set_transform_format(MultiMesh::TRANSFORM_3D);
	multi->set_mesh(post_mesh);
	multi->set_instance_count(int(posts.size()));
	for (int i = 0; i < int(posts.size()); i++) {
		multi->set_instance_transform(i, posts[i]);
	}
	MultiMeshInstance3D *post_instances = memnew(MultiMeshInstance3D);
	post_instances->set_name("RailPosts");
	post_instances->set_multimesh(multi);
	post_instances->set_material_override(steel);
	p_root->add_child(post_instances);
}

void Road::_build_posts(Node3D *p_root) {
	std::vector<Transform3D> posts;
	std::vector<Transform3D> reflectors;
	double next = 0.0;
	for (const Sample &s : samples) {
		if (_cleared(s.distance)) {
			continue;
		}
		const double spacing = zone_list.empty() ? post_spacing : PROFILES[s.kind].post_spacing;
		if (spacing <= 0.0) {
			next = s.distance;
			continue;
		}
		if (s.distance < next) {
			continue;
		}
		next = s.distance + spacing;
		const double offset = s.paved() + 1.0;
		for (const int side : { -1, 1 }) {
			const Vector3 base = s.position + s.right * (offset * side) - UP * 0.15;
			const Vector3 flat_forward = Vector3(s.forward.x, 0, s.forward.z).normalized();
			const Basis basis(UP.cross(flat_forward), UP, flat_forward); // posts stand upright
			posts.push_back(Transform3D(basis, base + UP * 0.5));
			// The reflector faces oncoming traffic on its side of the road.
			reflectors.push_back(Transform3D(basis, base + UP * 0.85 - s.forward * (0.051 * side)));
		}
	}
	if (posts.empty()) {
		return;
	}
	auto instances = [&](const char *p_name, const Vector3 &p_size, const Color &p_color, double p_emission, const std::vector<Transform3D> &p_transforms) {
		Ref<BoxMesh> box;
		box.instantiate();
		box->set_size(p_size);
		Ref<MultiMesh> multi;
		multi.instantiate();
		multi->set_transform_format(MultiMesh::TRANSFORM_3D);
		multi->set_mesh(box);
		multi->set_instance_count(int(p_transforms.size()));
		for (int i = 0; i < int(p_transforms.size()); i++) {
			multi->set_instance_transform(i, p_transforms[i]);
		}
		Ref<StandardMaterial3D> material;
		material.instantiate();
		material->set_albedo(p_color);
		material->set_roughness(0.5);
		if (p_emission > 0.0) {
			material->set_feature(BaseMaterial3D::FEATURE_EMISSION, true);
			material->set_emission(p_color);
			material->set_emission_energy_multiplier(p_emission);
		}
		MultiMeshInstance3D *node = memnew(MultiMeshInstance3D);
		node->set_name(p_name);
		node->set_multimesh(multi);
		node->set_material_override(material);
		p_root->add_child(node);
	};
	instances("Posts", Vector3(0.1, 1.0, 0.1), Color(0.9, 0.9, 0.88), 0.0, posts);
	instances("Reflectors", Vector3(0.06, 0.12, 0.004), Color(1.0, 0.55, 0.1), 0.15, reflectors);
}

void Road::_build_chevrons(Node3D *p_root) {
	// Boards on the outside of tight bends, every ~10 m round the bend, facing the traffic
	// that comes into it (and, mirrored on the back, the traffic the other way).
	Ref<SurfaceTool> boards;
	boards.instantiate();
	boards->begin(Mesh::PRIMITIVE_TRIANGLES);
	std::vector<Transform3D> posts;
	double next = -1e9;
	for (const Sample &s : samples) {
		if (_cleared(s.distance)) {
			continue;
		}
		const double radius = zone_list.empty() ? 50.0 : PROFILES[s.kind].chevron_radius;
		if (radius <= 0.0 || Math::abs(s.curvature) < 1.0 / radius || s.distance < next) {
			continue;
		}
		next = s.distance + 10.0;
		const int outside = s.curvature > 0.0 ? 1 : -1;
		const Vector3 flat_forward = Vector3(s.forward.x, 0, s.forward.z).normalized();
		const Vector3 flat_right = flat_forward.cross(UP).normalized();
		const Vector3 centre = s.position + s.right * ((s.paved() + 1.1) * outside) + UP * (s.lift + 1.35);
		// U runs toward the inside of the bend as the driver sees it: arrows point into it.
		const Vector3 u = flat_right * (-0.3 * outside);
		const Vector3 v = UP * 0.36;
		const Vector3 corners[4] = { centre - u - v, centre + u - v, centre + u + v, centre - u + v };
		const Vector2 uvs[4] = { Vector2(1, 1), Vector2(0, 1), Vector2(0, 0), Vector2(1, 0) };
		const int order[6] = { 0, 1, 2, 0, 2, 3 };
		for (const int k : order) {
			boards->set_normal(-flat_forward);
			boards->set_uv(uvs[k]);
			boards->add_vertex(corners[k]);
		}
		const Basis basis(flat_right, UP, flat_forward);
		posts.push_back(Transform3D(basis, s.position + s.right * ((s.paved() + 1.1) * outside) + UP * (s.lift + 0.55) + flat_forward * 0.03));
	}
	if (posts.empty()) {
		return;
	}
	Ref<Shader> shader;
	shader.instantiate();
	shader->set_code(CHEVRON_SHADER);
	Ref<ShaderMaterial> material;
	material.instantiate();
	material->set_shader(shader);
	MeshInstance3D *mesh = memnew(MeshInstance3D);
	mesh->set_name("Chevrons");
	mesh->set_mesh(boards->commit());
	mesh->set_material_override(material);
	p_root->add_child(mesh);

	Ref<BoxMesh> post_mesh;
	post_mesh.instantiate();
	post_mesh->set_size(Vector3(0.06, 1.2, 0.06));
	Ref<MultiMesh> multi;
	multi.instantiate();
	multi->set_transform_format(MultiMesh::TRANSFORM_3D);
	multi->set_mesh(post_mesh);
	multi->set_instance_count(int(posts.size()));
	for (int i = 0; i < int(posts.size()); i++) {
		multi->set_instance_transform(i, posts[i]);
	}
	Ref<StandardMaterial3D> grey;
	grey.instantiate();
	grey->set_albedo(Color(0.55, 0.56, 0.57));
	grey->set_metallic(0.6);
	MultiMeshInstance3D *node = memnew(MultiMeshInstance3D);
	node->set_name("ChevronPosts");
	node->set_multimesh(multi);
	node->set_material_override(grey);
	p_root->add_child(node);
}

void Road::_build_lamps(Node3D *p_root) {
	// Street lamps: a pole at the back of the pavement (village) or behind the rail (highway),
	// an arm over the road and a sodium lamp that lights the street at night.
	std::vector<Transform3D> poles, arms, heads;
	lamp_glass.instantiate();
	lamp_glass->set_albedo(Color(0.9, 0.85, 0.7));
	lamp_glass->set_feature(BaseMaterial3D::FEATURE_EMISSION, true);
	lamp_glass->set_emission(Color(1.0, 0.72, 0.4));
	double next = 0.0;
	int count = 0;
	for (const Sample &s : samples) {
		if (zone_list.empty()) {
			break;
		}
		const Profile &p = PROFILES[s.kind];
		if (p.lamp_spacing <= 0.0) {
			next = s.distance;
			continue;
		}
		if (s.distance < next || Math::abs(s.curvature) > 1.0 / 20.0 || _cleared(s.distance)) {
			continue;
		}
		next = s.distance + p.lamp_spacing;
		const bool highway = s.kind == KIND_HIGHWAY;
		const int side = (count++ % 2 == 0) ? 1 : -1;
		const double height = highway ? 9.0 : 6.5;
		const double arm = highway ? 2.2 : 1.4;
		const double offset = highway ? s.paved() + 1.0 : s.paved() - 0.35;
		const Vector3 flat_forward = Vector3(s.forward.x, 0, s.forward.z).normalized();
		const Vector3 flat_right = flat_forward.cross(UP).normalized();
		const Vector3 base = s.position + s.right * (offset * side) + UP * s.lift;
		const Basis upright(flat_right, UP, flat_forward);
		poles.push_back(Transform3D(upright, base + UP * (height * 0.5)));
		const Vector3 over = -flat_right * (side * arm * 0.5);
		arms.push_back(Transform3D(Basis(flat_forward, Math::PI * 0.5) * upright, base + UP * height + over));
		const Vector3 head = base + UP * (height - 0.12) + over * 2.0;
		heads.push_back(Transform3D(upright, head));
		Light3D *light = nullptr;
		if (highway) {
			SpotLight3D *spot = memnew(SpotLight3D);
			spot->set_param(Light3D::PARAM_RANGE, 26.0);
			spot->set_param(Light3D::PARAM_SPOT_ANGLE, 72.0);
			spot->set_param(Light3D::PARAM_ENERGY, 9.0);
			spot->set_basis(Basis::looking_at(Vector3(0, -1, 0), Vector3(0, 0, 1)));
			light = spot;
		} else {
			OmniLight3D *omni = memnew(OmniLight3D);
			omni->set_param(Light3D::PARAM_RANGE, 15.0);
			omni->set_param(Light3D::PARAM_ENERGY, 1.6);
			omni->set_param(Light3D::PARAM_ATTENUATION, 1.3);
			light = omni;
		}
		light->set_color(Color(1.0, 0.76, 0.48)); // sodium
		light->set_position(head - UP * 0.25);
		light->set_visible(false);
		light->set_enable_distance_fade(true);
		light->set_distance_fade_begin(140.0);
		light->set_distance_fade_length(40.0);
		p_root->add_child(light);
		lamp_lights.push_back(ObjectID(light->get_instance_id()));
	}
	if (poles.empty()) {
		return;
	}
	Ref<StandardMaterial3D> metal;
	metal.instantiate();
	metal->set_albedo(Color(0.45, 0.47, 0.48));
	metal->set_metallic(0.7);
	metal->set_roughness(0.45);
	auto instances = [&](const char *p_name, const Ref<Mesh> &p_mesh, const Ref<Material> &p_material, const std::vector<Transform3D> &p_transforms) {
		Ref<MultiMesh> multi;
		multi.instantiate();
		multi->set_transform_format(MultiMesh::TRANSFORM_3D);
		multi->set_mesh(p_mesh);
		multi->set_instance_count(int(p_transforms.size()));
		for (int i = 0; i < int(p_transforms.size()); i++) {
			multi->set_instance_transform(i, p_transforms[i]);
		}
		MultiMeshInstance3D *node = memnew(MultiMeshInstance3D);
		node->set_name(p_name);
		node->set_multimesh(multi);
		node->set_material_override(p_material);
		p_root->add_child(node);
	};
	Ref<CylinderMesh> pole;
	pole.instantiate();
	pole->set_top_radius(0.06);
	pole->set_bottom_radius(0.1);
	pole->set_height(1.0);
	pole->set_radial_segments(8);
	// A unit pole and arm, stretched per lamp.
	std::vector<Transform3D> scaled_poles;
	for (int i = 0; i < int(poles.size()); i++) {
		const double h = (heads[i].origin.y + 0.12 - poles[i].origin.y) * 2.0; // the pole's centre is half way up
		scaled_poles.push_back(Transform3D(poles[i].basis.scaled_local(Vector3(1, h, 1)), poles[i].origin));
	}
	instances("LampPoles", pole, metal, scaled_poles);
	Ref<CylinderMesh> arm_mesh;
	arm_mesh.instantiate();
	arm_mesh->set_top_radius(0.04);
	arm_mesh->set_bottom_radius(0.05);
	arm_mesh->set_height(1.0);
	arm_mesh->set_radial_segments(6);
	std::vector<Transform3D> scaled_arms;
	for (int i = 0; i < int(arms.size()); i++) {
		const Vector3 from(poles[i].origin.x, heads[i].origin.y + 0.12, poles[i].origin.z);
		const Vector3 to(heads[i].origin.x, from.y, heads[i].origin.z);
		scaled_arms.push_back(Transform3D(arms[i].basis.scaled_local(Vector3(1, from.distance_to(to), 1)), (from + to) * 0.5));
	}
	instances("LampArms", arm_mesh, metal, scaled_arms);
	Ref<BoxMesh> head_mesh;
	head_mesh.instantiate();
	head_mesh->set_size(Vector3(0.35, 0.12, 0.6));
	instances("LampHeads", head_mesh, lamp_glass, heads);
}

void Road::_build_houses(Node3D *p_root) {
	if (zone_list.empty()) {
		return;
	}
	Ref<RandomNumberGenerator> random;
	random.instantiate();
	random->set_seed(seed);

	// Footprints placed so far (2D oriented rectangles), to keep houses apart.
	struct Footprint {
		Vector2 centre, axis_u, axis_v; // unit axes
		double half_u, half_v;
	};
	std::vector<Footprint> placed;
	auto overlaps = [](const Footprint &a, const Footprint &b) {
		const Vector2 axes[4] = { a.axis_u, a.axis_v, b.axis_u, b.axis_v };
		const Vector2 d = b.centre - a.centre;
		for (const Vector2 &axis : axes) {
			const double ra = a.half_u * Math::abs(a.axis_u.dot(axis)) + a.half_v * Math::abs(a.axis_v.dot(axis));
			const double rb = b.half_u * Math::abs(b.axis_u.dot(axis)) + b.half_v * Math::abs(b.axis_v.dot(axis));
			if (Math::abs(d.dot(axis)) > ra + rb + 0.4) {
				return false;
			}
		}
		return true;
	};
	// Clear of every road: no corner or edge midpoint over any road's pavement.
	auto clear_of_road = [&](const Footprint &f) {
		Vector2 points[9];
		int k = 0;
		for (const double a : { -1.0, 0.0, 1.0 }) {
			for (const double b : { -1.0, 0.0, 1.0 }) {
				points[k++] = f.centre + f.axis_u * (f.half_u * a) + f.axis_v * (f.half_v * b);
			}
		}
		for (const Sample &s : samples) {
			const Vector2 c(s.position.x, s.position.z);
			if (c.distance_squared_to(f.centre) > (f.half_u + f.half_v + 20.0) * (f.half_u + f.half_v + 20.0)) {
				continue;
			}
			const double keep = s.paved() + 0.1;
			for (const Vector2 &p : points) {
				if (p.distance_squared_to(c) < keep * keep) {
					return false;
				}
			}
		}
		return true;
	};

	// Mediterranean plaster and stone.
	const Color palette[] = { Color(0.93, 0.88, 0.76), Color(0.95, 0.93, 0.87), Color(0.87, 0.72, 0.5), Color(0.92, 0.8, 0.62),
		Color(0.8, 0.62, 0.48), Color(0.88, 0.84, 0.66), Color(0.74, 0.8, 0.82), Color(0.84, 0.76, 0.64), Color(0.9, 0.7, 0.6),
		Color(0.78, 0.74, 0.66) };
	const Color tiles[] = { Color(0.66, 0.3, 0.2), Color(0.58, 0.26, 0.18), Color(0.72, 0.38, 0.24) };
	struct Prop {
		Transform3D transform;
		Color color;
	};
	std::vector<Prop> slabs, railings, awnings, tanks, panels;

	Ref<SurfaceTool> tool;
	tool.instantiate();
	tool->begin(Mesh::PRIMITIVE_TRIANGLES);
	StaticBody3D *body = memnew(StaticBody3D);
	body->set_name("HouseBodies");
	body->set_meta("surface", "concrete");
	int built = 0;

	auto quad = [&](const Vector3 &a, const Vector3 &b, const Vector3 &c, const Vector3 &d, const Vector2 &ua, const Vector2 &ub, const Vector2 &uc, const Vector2 &ud,
						const Color &color, const Vector2 &uv2) {
		// Godot's front faces wind clockwise: for a front-facing a, b, c, d this points out.
		const Vector3 normal = (d - a).cross(b - a).normalized();
		const Vector3 v[6] = { a, b, c, a, c, d };
		const Vector2 u[6] = { ua, ub, uc, ua, uc, ud };
		for (int k = 0; k < 6; k++) {
			tool->set_color(color);
			tool->set_uv2(uv2);
			tool->set_normal(normal);
			tool->set_uv(u[k]);
			tool->add_vertex(v[k]);
		}
	};

	for (int row = 0; row < 2; row++) {
	for (const int side : { 1, -1 }) {
		double d = row * 4.0;
		while (d < length) {
			const Sample &s = samples[_index_at(d)];
			if (s.kind != KIND_VILLAGE || Math::abs(s.curvature) > 1.0 / 30.0) {
				d += 3.0;
				continue;
			}
			const double frontage = random->randf_range(7.0, 13.0);
			const double depth = random->randf_range(8.0, 12.0);
			const int floors = 1 + int(random->randi_range(0, 3) + random->randi_range(0, 1)) / 2 + (random->randf() < 0.3 ? 1 : 0);
			const Sample &mid = samples[_index_at(d + frontage * 0.5)];
			const double here = d;
			d += frontage + random->randf_range(0.0, 2.5);
			if (mid.kind != KIND_VILLAGE || _cleared(here) || _cleared(here + frontage * 0.5) || _cleared(here + frontage)) {
				continue;
			}
			const Vector3 flat_forward = Vector3(mid.forward.x, 0, mid.forward.z).normalized();
			const Vector3 flat_right = flat_forward.cross(UP).normalized();
			// The second row stands behind the first, across a yard.
			const double front = mid.paved() + 0.15 + (row == 0 ? 0.0 : 14.0 + random->randf_range(0.0, 5.0));
			if (row == 1 && random->randf() < 0.3) {
				continue;
			}
			const Vector3 centre3 = mid.position + flat_right * ((front + depth * 0.5) * side);
			Footprint f;
			f.centre = Vector2(centre3.x, centre3.z);
			f.axis_u = Vector2(flat_forward.x, flat_forward.z);
			f.axis_v = Vector2(flat_right.x, flat_right.z);
			f.half_u = frontage * 0.5;
			f.half_v = depth * 0.5;
			bool free = clear_of_road(f);
			for (const Footprint &other : placed) {
				if (!free) {
					break;
				}
				free = !overlaps(f, other);
			}
			if (!free) {
				continue;
			}
			placed.push_back(f);
			built++;

			const double street = mid.position.y + mid.lift;
			const double bottom = street - 3.0;
			const bool pitched = random->randf() < 0.45;
			const double eaves = street + floors * FLOOR_HEIGHT + 0.2;
			const double top = pitched ? eaves : street + floors * FLOOR_HEIGHT + 0.6; // flat roofs: a parapet
			const double roof_level = pitched ? eaves : top - 0.6;
			const Color color = palette[random->randi_range(0, 9)];
			const Vector2 uv2(random->randf(), random->randf() < 0.45 ? 1.0 : 0.0);
			const Vector3 fu = Vector3(f.axis_u.x, 0, f.axis_u.y) * f.half_u;
			const Vector3 fv = Vector3(f.axis_v.x, 0, f.axis_v.y) * f.half_v;
			const Vector3 c = Vector3(f.centre.x, 0, f.centre.y);
			// Corners on the ground plane, counter-clockwise seen from above.
			const Vector3 corner[4] = { c - fu - fv, c + fu - fv, c + fu + fv, c - fu + fv };
			const double lengths[4] = { frontage, depth, frontage, depth };
			Color wall = color;
			wall.a = 1.0;
			for (int e = 0; e < 4; e++) {
				const Vector3 a = corner[e], b = corner[(e + 1) % 4];
				const Vector3 a0(a.x, bottom, a.z), b0(b.x, bottom, b.z), b1(b.x, top, b.z), a1(a.x, top, a.z);
				const double l = lengths[e];
				// Wound clockwise seen from outside, so the face shows from the street.
				quad(a0, b0, b1, a1, Vector2(0, bottom - street), Vector2(l, bottom - street), Vector2(l, top - street), Vector2(0, top - street), wall, uv2);
			}
			const Vector3 U = Vector3(f.axis_u.x, 0, f.axis_u.y);
			const Vector3 V = Vector3(f.axis_v.x, 0, f.axis_v.y);
			const Vector3 toward_road = V * double(-side); // the street side of the house
			if (pitched) {
				// A clay-tiled gable roof, ridge along the street, eaves overhanging 0.4 m.
				Color tile = tiles[random->randi_range(0, 2)];
				tile.a = 0.25;
				const double over = 0.4;
				const double rise = depth * 0.33;
				const Vector3 ridge_a = c - U * (f.half_u + over) + Vector3(0, eaves + rise, 0);
				const Vector3 ridge_b = c + U * (f.half_u + over) + Vector3(0, eaves + rise, 0);
				const double slope = Math::sqrt((f.half_v + over) * (f.half_v + over) + rise * rise);
				for (const double sv : { -1.0, 1.0 }) {
					const Vector3 eave_a = c - U * (f.half_u + over) + V * ((f.half_v + over) * sv) + Vector3(0, eaves - over * 0.33, 0);
					const Vector3 eave_b = c + U * (f.half_u + over) + V * ((f.half_v + over) * sv) + Vector3(0, eaves - over * 0.33, 0);
					// Wound to face up and out on each side.
					if (sv > 0) {
						quad(eave_a, ridge_a, ridge_b, eave_b, Vector2(0, slope), Vector2(0, 0), Vector2(frontage + 2 * over, 0), Vector2(frontage + 2 * over, slope), tile, uv2);
					} else {
						quad(eave_b, ridge_b, ridge_a, eave_a, Vector2(0, slope), Vector2(0, 0), Vector2(frontage + 2 * over, 0), Vector2(frontage + 2 * over, slope), tile, uv2);
					}
				}
				// Gable ends: plain plaster triangles.
				Color gable = color;
				gable.a = 0.6;
				for (const double su : { -1.0, 1.0 }) {
					const Vector3 g0 = c + U * (f.half_u * su) - V * f.half_v + Vector3(0, eaves, 0);
					const Vector3 g1 = c + U * (f.half_u * su) + V * f.half_v + Vector3(0, eaves, 0);
					const Vector3 apex = c + U * (f.half_u * su) + Vector3(0, eaves + rise, 0);
					const Vector3 n = U * su;
					const Vector3 tri[3] = { g0, apex, g1 };
					const Vector3 order[3] = { tri[0], su > 0 ? tri[2] : tri[1], su > 0 ? tri[1] : tri[2] };
					for (const Vector3 &v : order) {
						tool->set_color(gable);
						tool->set_uv2(uv2);
						tool->set_normal(n);
						tool->set_uv(Vector2());
						tool->add_vertex(v);
					}
				}
			} else {
				// A flat concrete roof inside a parapet, with a water tank and often a solar heater.
				Color concrete(0.55, 0.54, 0.51, 0.0);
				const Vector3 r[4] = { Vector3(corner[0].x, roof_level, corner[0].z), Vector3(corner[1].x, roof_level, corner[1].z), Vector3(corner[2].x, roof_level, corner[2].z), Vector3(corner[3].x, roof_level, corner[3].z) };
				quad(r[0], r[1], r[2], r[3], Vector2(), Vector2(), Vector2(), Vector2(), concrete, uv2); // facing up
				Color parapet = color;
				parapet.a = 0.6;
				for (int e = 0; e < 4; e++) {
					const Vector3 a = corner[e], b = corner[(e + 1) % 4];
					const Vector3 a0(a.x, roof_level, a.z), b0(b.x, roof_level, b.z), b1(b.x, top, b.z), a1(a.x, top, a.z);
					quad(a0, a1, b1, b0, Vector2(), Vector2(), Vector2(), Vector2(), parapet, uv2); // the inner face
				}
				const Vector3 back = c - toward_road * (f.half_v * 0.45);
				if (random->randf() < 0.8) {
					const Vector3 at = back + U * random->randf_range(-f.half_u * 0.5, f.half_u * 0.5) + Vector3(0, roof_level + 0.75, 0);
					tanks.push_back({ Transform3D(Basis(), at), random->randf() < 0.5 ? Color(0.9, 0.9, 0.88) : Color(0.25, 0.35, 0.55) });
				}
				if (random->randf() < 0.55) {
					const Vector3 at = c + U * random->randf_range(-f.half_u * 0.4, f.half_u * 0.4) + Vector3(0, roof_level + 0.7, 0);
					// Tilted to the sky: about the frontage axis.
					const Basis tilt = Basis(U, V.cross(U).normalized(), V) * Basis(Vector3(1, 0, 0), Math::deg_to_rad(35.0));
					panels.push_back({ Transform3D(tilt, at), Color(0.12, 0.16, 0.26) });
				}
			}
			// Balconies on the street side, upper floors.
			if (floors >= 2 && random->randf() < 0.6) {
				const Color slab_colour(0.88, 0.87, 0.84);
				for (int level = 1; level < floors; level++) {
					for (double x = 1.5; x < frontage - 1.0; x += 3.0) {
						if (random->randf() < 0.45) {
							continue;
						}
						// The window columns start from the street face's first corner.
						const Vector3 start = side > 0 ? corner[0] : corner[2];
						const Vector3 along = side > 0 ? U : -U;
						const Vector3 at = start + along * x + toward_road * 0.5 + Vector3(0, street + level * FLOOR_HEIGHT, 0);
						const Basis frame(along, Vector3(0, 1, 0), toward_road);
						slabs.push_back({ Transform3D(frame, at), slab_colour });
						railings.push_back({ Transform3D(frame, at + toward_road * 0.46 + Vector3(0, 0.5, 0)), Color(0.15, 0.15, 0.16) });
					}
				}
			}
			// Shops: a striped awning over the window.
			if (uv2.y > 0.5) {
				const Color stripes[] = { Color(0.7, 0.15, 0.12), Color(0.15, 0.4, 0.25), Color(0.2, 0.3, 0.55), Color(0.8, 0.55, 0.12) };
				const Basis frame = Basis(U, Vector3(0, 1, 0), toward_road) * Basis(Vector3(1, 0, 0), Math::deg_to_rad(22.0)); // sloping down toward the street
				const Vector3 at = c + toward_road * (f.half_v + 0.6) + Vector3(0, street + 2.6, 0);
				awnings.push_back({ Transform3D(frame.scaled_local(Vector3(frontage - 0.8, 1.0, 1.0)), at), stripes[random->randi_range(0, 3)] });
			}

			Ref<BoxShape3D> box;
			box.instantiate();
			box->set_size(Vector3(frontage, top - bottom, depth));
			CollisionShape3D *collision = memnew(CollisionShape3D);
			collision->set_shape(box);
			collision->set_transform(Transform3D(Basis(Vector3(f.axis_u.x, 0, f.axis_u.y), UP, Vector3(f.axis_v.x, 0, f.axis_v.y)), Vector3(c.x, (top + bottom) * 0.5, c.z)));
			body->add_child(collision);
		}
	}
	}
	if (built == 0) {
		memdelete(body);
		return;
	}
	p_root->add_child(body);
	auto props = [&](const char *p_name, const Ref<Mesh> &p_mesh, double p_roughness, double p_metallic, const std::vector<Prop> &p_props) {
		if (p_props.empty()) {
			return;
		}
		Ref<MultiMesh> multi;
		multi.instantiate();
		multi->set_transform_format(MultiMesh::TRANSFORM_3D);
		multi->set_use_colors(true);
		multi->set_mesh(p_mesh);
		multi->set_instance_count(int(p_props.size()));
		for (int i = 0; i < int(p_props.size()); i++) {
			multi->set_instance_transform(i, p_props[i].transform);
			multi->set_instance_color(i, p_props[i].color);
		}
		Ref<StandardMaterial3D> material;
		material.instantiate();
		material->set_flag(BaseMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
		material->set_roughness(p_roughness);
		material->set_metallic(p_metallic);
		material->set_cull_mode(BaseMaterial3D::CULL_DISABLED);
		MultiMeshInstance3D *node = memnew(MultiMeshInstance3D);
		node->set_name(p_name);
		node->set_multimesh(multi);
		node->set_material_override(material);
		p_root->add_child(node);
	};
	Ref<BoxMesh> slab_mesh;
	slab_mesh.instantiate();
	slab_mesh->set_size(Vector3(2.4, 0.14, 1.0));
	Ref<BoxMesh> railing_mesh;
	railing_mesh.instantiate();
	railing_mesh->set_size(Vector3(2.4, 0.95, 0.05));
	Ref<BoxMesh> awning_mesh;
	awning_mesh.instantiate();
	awning_mesh->set_size(Vector3(1.0, 0.05, 1.3));
	Ref<CylinderMesh> tank_mesh;
	tank_mesh.instantiate();
	tank_mesh->set_top_radius(0.55);
	tank_mesh->set_bottom_radius(0.55);
	tank_mesh->set_height(1.5);
	tank_mesh->set_radial_segments(12);
	Ref<BoxMesh> panel_mesh;
	panel_mesh.instantiate();
	panel_mesh->set_size(Vector3(2.0, 0.08, 1.1));
	props("Balconies", slab_mesh, 0.9, 0.0, slabs);
	props("Railings", railing_mesh, 0.5, 0.6, railings);
	props("Awnings", awning_mesh, 0.85, 0.0, awnings);
	props("WaterTanks", tank_mesh, 0.5, 0.1, tanks);
	props("SolarHeaters", panel_mesh, 0.2, 0.5, panels);

	Ref<Shader> shader;
	shader.instantiate();
	shader->set_code(HOUSE_SHADER);
	house_material.instantiate();
	house_material->set_shader(shader);
	MeshInstance3D *mesh = memnew(MeshInstance3D);
	mesh->set_name("Houses");
	mesh->set_mesh(tool->commit());
	mesh->set_material_override(house_material);
	p_root->add_child(mesh);
}

PackedFloat64Array Road::get_bump_distances() const {
	PackedFloat64Array out;
	for (const double d : bump_list) {
		out.push_back(d);
	}
	return out;
}

bool Road::_cleared(double p_distance) const {
	for (const Vector2 &spot : clear_spots) {
		double d = p_distance - spot.x;
		if (closed && length > 0.0) {
			d = Math::fposmod(d + length * 0.5, length) - length * 0.5;
		}
		if (Math::abs(d) < spot.y) {
			return true;
		}
	}
	return false;
}

Dictionary Road::get_section(double p_distance) const {
	const Sample s = _sample_at(p_distance);
	const Transform3D to_world = get_global_transform();
	Dictionary out;
	out["position"] = to_world.xform(s.position);
	out["right"] = to_world.basis.xform(s.right).normalized();
	out["up"] = to_world.basis.xform(s.up).normalized();
	out["half"] = s.half;
	out["shoulder"] = s.shoulder;
	out["lift"] = s.lift;
	out["fall"] = s.fall;
	out["verge"] = s.verge;
	out["verge_drop"] = s.verge_drop;
	out["kind"] = int(s.kind);
	out["curvature"] = s.curvature;
	return out;
}

Road::Sample Road::_sample_at(double p_distance) const {
	// Between the two nearest cross-sections, linearly.
	const int n = int(samples.size());
	const double spacing = length / Math::max(1, n - (closed ? 0 : 1));
	double d = closed ? Math::fposmod(p_distance, length) : Math::clamp(p_distance, 0.0, length);
	int i = int(Math::floor(d / spacing));
	const double t = d / spacing - i;
	const int a = closed ? (i % n + n) % n : Math::clamp(i, 0, n - 1);
	const int b = closed ? ((i + 1) % n + n) % n : Math::clamp(i + 1, 0, n - 1);
	Sample s = samples[a];
	s.position = samples[a].position.lerp(samples[b].position, t);
	s.distance = d;
	return s;
}

void Road::_build_traffic_lights(Node3D *p_root) {
	// Village pedestrian crossings with traffic lights: on straight village stretches about every
	// CROSSING_SPACING m, clear of the speed humps. A zebra across the road, a stop line before it
	// for each direction and a light on that lane's right; neighbouring crossings out of step.
	constexpr double CROSSING_SPACING = 350.0;
	if (zone_list.empty()) {
		return;
	}
	std::vector<double> sites;
	double next = 120.0;
	for (const Sample &s : samples) {
		if (s.kind != KIND_VILLAGE || s.distance < next || s.distance < 60.0 || s.distance > length - 60.0 || _cleared(s.distance)) {
			continue;
		}
		bool fine = true;
		for (double k = -30.0; k <= 30.0 && fine; k += 5.0) {
			const Sample &near = samples[_index_at(s.distance + k)];
			fine = near.kind == KIND_VILLAGE && Math::abs(near.curvature) < 1.0 / 80.0;
		}
		for (const double bump : bump_list) {
			fine = fine && Math::abs(bump - s.distance) > 30.0;
		}
		if (fine) {
			sites.push_back(s.distance);
			next = s.distance + CROSSING_SPACING;
		}
	}
	if (sites.empty()) {
		return;
	}
	Ref<SurfaceTool> tool;
	tool.instantiate();
	tool->begin(Mesh::PRIMITIVE_TRIANGLES);
	auto stripe = [&](double p_along0, double p_along1, double p_x0, double p_x1) {
		const Sample a = _sample_at(p_along0), b = _sample_at(p_along1);
		const Vector3 lift_a = a.up * 0.012, lift_b = b.up * 0.012;
		const Vector3 p00 = a.position + a.right * p_x0 + lift_a, p01 = a.position + a.right * p_x1 + lift_a;
		const Vector3 p10 = b.position + b.right * p_x0 + lift_b, p11 = b.position + b.right * p_x1 + lift_b;
		for (const Vector3 &v : { p00, p10, p01, p01, p10, p11 }) {
			tool->add_vertex(v);
		}
	};
	int index = 0;
	for (const double d : sites) {
		const Sample c = _sample_at(d);
		// The zebra: 0.5 m stripes across the asphalt, 4 m long.
		for (double x = -c.half + 0.3; x + 0.5 <= c.half - 0.3; x += 1.0) {
			stripe(d - 2.0, d + 2.0, x, x + 0.5);
		}
		for (int dir = 0; dir < 2; dir++) {
			const double sign = dir == 0 ? 1.0 : -1.0; // + along the road (right lane), - against it
			const double stop_d = d - sign * 3.5;
			const Sample at = _sample_at(stop_d);
			// The stop line across this direction's lane (right of the centre line as it drives).
			if (dir == 0) {
				stripe(stop_d - 0.15, stop_d + 0.15, 0.05, at.half - 0.2);
			} else {
				stripe(stop_d - 0.15, stop_d + 0.15, -(at.half - 0.2), -0.05);
			}
			// The light on that lane's right, a little before the line, its face to the traffic.
			const Sample pole_at = _sample_at(d - sign * 4.2);
			const Vector3 travel = pole_at.forward * sign;
			// On the pavement just behind the kerb, clear of the shop fronts and awnings.
			const Vector3 base = pole_at.position + pole_at.right * (sign * (pole_at.half + Math::min(0.55, pole_at.shoulder * 0.5))) + pole_at.up * pole_at.lift;
			const Vector3 z_axis = -travel.normalized();
			const Vector3 y_axis(0, 1, 0);
			const Vector3 x_axis = y_axis.cross(z_axis).normalized();
			const Transform3D frame(Basis(x_axis, y_axis, x_axis.cross(y_axis)), base);
			TrafficLight *light = memnew(TrafficLight);
			light->set_name(vformat("TrafficLight%d", index * 2 + dir));
			light->set_phase(index * 9.0);
			const Vector3 lane_middle = at.position + at.right * (sign * at.half * 0.5);
			light->set_stop(frame.affine_inverse().xform(lane_middle), at.half * 0.5 + 0.3);
			p_root->add_child(light);
			light->set_transform(frame);
		}
		index++;
	}
	Ref<StandardMaterial3D> white;
	white.instantiate();
	white->set_albedo(Color(0.88, 0.88, 0.85));
	white->set_roughness(0.6);
	wet_materials.push_back({ white, Ref<ShaderMaterial>(), 0.6, 0.15, 0.7, white->get_albedo() });
	tool->generate_normals();
	MeshInstance3D *mesh = memnew(MeshInstance3D);
	mesh->set_name("Crossings");
	mesh->set_mesh(tool->commit());
	mesh->set_material_override(white);
	mesh->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	p_root->add_child(mesh);
}

void Road::_build_bumps(Node3D *p_root) {
	// Speed humps: listed ones, and every BUMP_SPACING m along village streets (clear of
	// corners, zone changes and junctions). 3.8 m long, 10 cm high, a smooth rise and fall
	// across the whole carriageway, painted in yellow and black stripes.
	constexpr double BUMP_SPACING = 80.0;
	constexpr double LENGTH = 3.8;
	constexpr double HEIGHT = 0.10;
	bump_list.clear();
	for (const double d : speed_bumps) {
		bump_list.push_back(d);
	}
	if (!zone_list.empty()) {
		double next = 0.0;
		for (const Sample &s : samples) {
			if (s.kind != KIND_VILLAGE || s.distance < next) {
				continue;
			}
			// Not where cars start (the road's beginning) or its very end.
			bool fine = !_cleared(s.distance) && s.distance > 40.0 && s.distance < length - 40.0;
			for (double k = -25.0; k <= 25.0 && fine; k += 5.0) {
				const Sample &near = samples[_index_at(s.distance + k)];
				fine = near.kind == KIND_VILLAGE && Math::abs(near.curvature) < 1.0 / 40.0;
			}
			if (fine) {
				bump_list.push_back(s.distance);
				next = s.distance + BUMP_SPACING;
			}
		}
	}
	if (bump_list.empty()) {
		return;
	}
	Ref<SurfaceTool> tool;
	tool.instantiate();
	tool->begin(Mesh::PRIMITIVE_TRIANGLES);
	PackedVector3Array faces;
	constexpr int STEPS = 12;
	for (const double centre : bump_list) {
		const Sample mid = _sample_at(centre);
		const double half = mid.half;
		const int stripes = int(Math::ceil(half * 2.0 / 0.6));
		for (int k = 0; k < STEPS; k++) {
			const double t0 = double(k) / STEPS, t1 = double(k + 1) / STEPS;
			const Sample a = _sample_at(centre - LENGTH * 0.5 + t0 * LENGTH);
			const Sample b = _sample_at(centre - LENGTH * 0.5 + t1 * LENGTH);
			const double h0 = HEIGHT * 0.5 * (1.0 - Math::cos(Math::TAU * t0)) + 0.004;
			const double h1 = HEIGHT * 0.5 * (1.0 - Math::cos(Math::TAU * t1)) + 0.004;
			for (int j = 0; j < stripes; j++) {
				const double x0 = -half + j * (half * 2.0 / stripes), x1 = -half + (j + 1) * (half * 2.0 / stripes);
				const Color colour = (j % 2 == 0) ? Color(0.95, 0.78, 0.08) : Color(0.08, 0.08, 0.08);
				const Vector3 p00 = a.position + a.right * x0 + a.up * h0, p01 = a.position + a.right * x1 + a.up * h0;
				const Vector3 p10 = b.position + b.right * x0 + b.up * h1, p11 = b.position + b.right * x1 + b.up * h1;
				const Vector3 quad[6] = { p00, p10, p01, p01, p10, p11 };
				for (const Vector3 &v : quad) {
					tool->set_color(colour);
					tool->add_vertex(v);
					faces.push_back(v);
				}
			}
		}
	}
	tool->generate_normals();
	Ref<StandardMaterial3D> paint;
	paint.instantiate();
	paint->set_flag(BaseMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
	paint->set_roughness(0.7);
	MeshInstance3D *mesh = memnew(MeshInstance3D);
	mesh->set_name("SpeedBumps");
	mesh->set_mesh(tool->commit());
	mesh->set_material_override(paint);
	p_root->add_child(mesh);
	StaticBody3D *body = memnew(StaticBody3D);
	body->set_name("SpeedBumpBody");
	body->set_meta("surface", "asphalt");
	body->set_meta("grip", 1.0);
	Ref<ConcavePolygonShape3D> shape;
	shape.instantiate();
	shape->set_faces(faces);
	CollisionShape3D *collision = memnew(CollisionShape3D);
	collision->set_shape(shape);
	body->add_child(collision);
	p_root->add_child(body);
}

void Road::_build_signs(Node3D *p_root) {
	// At each zone change: the speed limit for each direction, the village's name where it
	// begins and ends, a direction sign onto the highway, a warning before the mountain.
	const int limits[KIND_COUNT] = { 80, 100, 50, 50 };
	Node3D *signs = memnew(Node3D);
	signs->set_name("Signs");
	p_root->add_child(signs);

	auto material = [](const Color &p_color, double p_emission) {
		Ref<StandardMaterial3D> m;
		m.instantiate();
		m->set_albedo(p_color);
		m->set_roughness(0.45);
		if (p_emission > 0.0) { // retroreflective sheeting
			m->set_feature(BaseMaterial3D::FEATURE_EMISSION, true);
			m->set_emission(p_color);
			m->set_emission_energy_multiplier(p_emission);
		}
		return m;
	};
	const Ref<StandardMaterial3D> metal = material(Color(0.55, 0.56, 0.58), 0.0);
	const Ref<StandardMaterial3D> white = material(Color(0.92, 0.92, 0.9), 0.08);
	const Ref<StandardMaterial3D> red = material(Color(0.78, 0.08, 0.06), 0.08);
	const Ref<StandardMaterial3D> green = material(Color(0.05, 0.38, 0.2), 0.06);
	const Ref<StandardMaterial3D> yellow = material(Color(0.95, 0.75, 0.05), 0.08);

	// A frame standing beside the road at distance `p_d`, on `p_side` (+1 right), facing the
	// traffic going `p_dir` (+1 along the road): +Z toward that traffic.
	auto frame_at = [&](double p_d, int p_side, int p_dir, double p_height) {
		const Sample &s = samples[_index_at(p_d)];
		const Vector3 flat_forward = Vector3(s.forward.x, 0, s.forward.z).normalized();
		const Vector3 toward = -flat_forward * double(p_dir);
		const Vector3 x = Vector3(0, 1, 0).cross(toward).normalized();
		const Vector3 base = s.position + s.right * ((s.paved() + 1.4) * p_side) + UP * s.lift;
		// The post.
		Ref<CylinderMesh> post;
		post.instantiate();
		post->set_top_radius(0.04);
		post->set_bottom_radius(0.04);
		post->set_height(p_height + 0.4);
		MeshInstance3D *pole = memnew(MeshInstance3D);
		pole->set_mesh(post);
		pole->set_material_override(metal);
		pole->set_position(base + UP * ((p_height + 0.4) * 0.5 - 0.4));
		signs->add_child(pole);
		return Transform3D(Basis(x, Vector3(0, 1, 0), toward), base + UP * p_height + toward * 0.05);
	};
	auto board = [&](const Transform3D &p_at, const Vector2 &p_size, const Ref<StandardMaterial3D> &p_face) {
		Ref<BoxMesh> box;
		box.instantiate();
		box->set_size(Vector3(p_size.x, p_size.y, 0.03));
		MeshInstance3D *mesh = memnew(MeshInstance3D);
		mesh->set_mesh(box);
		mesh->set_material_override(p_face);
		mesh->set_transform(p_at);
		signs->add_child(mesh);
	};
	auto text = [&](const Transform3D &p_at, const String &p_text, const Color &p_color, int p_size, const Vector3 &p_offset) {
		Label3D *label = memnew(Label3D);
		label->set_text(p_text);
		label->set_font_size(p_size);
		label->set_pixel_size(0.01);
		label->set_outline_size(0);
		label->set_modulate(p_color);
		label->set_draw_flag(Label3D::FLAG_DOUBLE_SIDED, false);
		label->set_draw_flag(Label3D::FLAG_SHADED, true);
		label->set_transform(p_at * Transform3D(Basis(), p_offset + Vector3(0, 0, 0.02)));
		signs->add_child(label);
	};
	auto speed_limit = [&](double p_d, int p_side, int p_dir, int p_limit) {
		const Transform3D at = frame_at(p_d, p_side, p_dir, 2.1);
		const Basis disc_up = at.basis * Basis(Vector3(1, 0, 0), Math::PI * 0.5); // a cylinder's axis to face the traffic
		Ref<CylinderMesh> disc;
		disc.instantiate();
		disc->set_top_radius(0.34);
		disc->set_bottom_radius(0.34);
		disc->set_height(0.025);
		disc->set_radial_segments(24);
		MeshInstance3D *face = memnew(MeshInstance3D);
		face->set_mesh(disc);
		face->set_material_override(white);
		face->set_transform(Transform3D(disc_up, at.origin));
		signs->add_child(face);
		Ref<TorusMesh> ring;
		ring.instantiate();
		ring->set_inner_radius(0.26);
		ring->set_outer_radius(0.35);
		ring->set_rings(24);
		ring->set_ring_segments(6);
		MeshInstance3D *rim = memnew(MeshInstance3D);
		rim->set_mesh(ring);
		rim->set_material_override(red);
		rim->set_transform(Transform3D(disc_up.scaled_local(Vector3(1, 0.3, 1)), at.origin + at.basis.get_column(2) * 0.012));
		signs->add_child(rim);
		text(at, String::num_int64(p_limit), Color(0.05, 0.05, 0.05), 30, Vector3(0, 0, 0.0));
	};
	auto place_name = [&](double p_d, int p_side, int p_dir, bool p_leaving) {
		const Transform3D at = frame_at(p_d, p_side, p_dir, 2.0);
		board(at, Vector2(1.9, 0.6), white);
		text(at, village_name.to_upper(), Color(0.05, 0.05, 0.05), 34, Vector3());
		if (p_leaving) {
			// Crossed out: you're leaving.
			Ref<BoxMesh> bar;
			bar.instantiate();
			bar->set_size(Vector3(2.0, 0.07, 0.01));
			MeshInstance3D *mesh = memnew(MeshInstance3D);
			mesh->set_mesh(bar);
			mesh->set_material_override(red);
			mesh->set_transform(at * Transform3D(Basis(Vector3(0, 0, 1), Math::deg_to_rad(-16.0)), Vector3(0, 0, 0.04)));
			signs->add_child(mesh);
		}
	};

	for (int z = 0; z < int(zone_list.size()); z++) {
		const Zone &zone = zone_list[z];
		const Kind before = zone_list[(z - 1 + zone_list.size()) % zone_list.size()].kind;
		const Kind after = zone.kind;
		if (before == after) {
			continue;
		}
		const double d = zone.from;
		// Speed limits: going on, on the right; coming back, on the other side.
		speed_limit(d + 14.0, 1, 1, limits[after]);
		speed_limit(d - 14.0, -1, -1, limits[before]);
		if (after == KIND_VILLAGE) {
			place_name(d + 4.0, 1, 1, false);
			place_name(d - 4.0, -1, -1, true);
		} else if (before == KIND_VILLAGE) {
			place_name(d + 4.0, 1, 1, true);
			place_name(d - 4.0, -1, -1, false);
		}
		if (after == KIND_HIGHWAY) {
			// Where the highway leads: the next mountain zone, this far.
			double ahead = -1.0;
			for (int k = 1; k < int(zone_list.size()); k++) {
				const Zone &next = zone_list[(z + k) % zone_list.size()];
				if (next.kind == KIND_MOUNTAIN) {
					ahead = Math::fposmod(next.from - d, length);
					break;
				}
			}
			const Transform3D at = frame_at(d + 60.0, 1, 1, 3.0);
			board(at, Vector2(3.2, 1.3), green);
			text(at, String::utf8("↑  MOUNTAIN PASS"), Color(0.95, 0.95, 0.95), 36, Vector3(0, 0.25, 0));
			if (ahead > 0.0) {
				text(at, vformat("%d km", int(Math::round(ahead / 1000.0))), Color(0.95, 0.95, 0.95), 36, Vector3(0, -0.3, 0));
			}
		}
		if (after == KIND_MOUNTAIN) {
			// A diamond warning: steep and winding.
			const Transform3D at = frame_at(d + 30.0, 1, 1, 2.3);
			board(at * Transform3D(Basis(Vector3(0, 0, 1), Math::PI * 0.25), Vector3()), Vector2(0.75, 0.75), yellow);
			text(at, "9%", Color(0.05, 0.05, 0.05), 30, Vector3(0, 0.08, 0));
			text(at, "HAIRPINS", Color(0.05, 0.05, 0.05), 13, Vector3(0, -0.17, 0));
		}
	}
	// Speed humps: a warning 35 m before each, for both directions.
	for (const double d : bump_list) {
		for (const int dir : { 1, -1 }) {
			const double at_d = d - 35.0 * dir;
			if (_cleared(at_d)) {
				continue;
			}
			const Transform3D at = frame_at(at_d, dir, dir, 2.1);
			board(at * Transform3D(Basis(Vector3(0, 0, 1), Math::PI * 0.25), Vector3()), Vector2(0.6, 0.6), yellow);
			text(at, String::utf8("⏜"), Color(0.05, 0.05, 0.05), 40, Vector3(0, 0.04, 0));
			text(at, "BUMP", Color(0.05, 0.05, 0.05), 12, Vector3(0, -0.14, 0));
		}
	}
}

void Road::set_night(bool p_night) {
	night = p_night;
	for (const ObjectID &id : lamp_lights) {
		if (Light3D *light = Object::cast_to<Light3D>(ObjectDB::get_instance(id))) {
			light->set_visible(night);
		}
	}
	if (lamp_glass.is_valid()) {
		lamp_glass->set_emission_energy_multiplier(night ? 4.0 : 0.0);
	}
	if (house_material.is_valid()) {
		house_material->set_shader_parameter("night", night ? 1.0 : 0.0);
	}
}

Transform3D Road::get_start_transform() const {
	if (samples.empty()) {
		return get_global_transform();
	}
	const Sample &s = samples[0];
	// Car space: +X left, +Y up, +Z forward. Drive on the right-hand lane.
	const Basis basis(-s.right, s.up, s.forward);
	return get_global_transform() * Transform3D(basis, s.position + s.right * (s.half * 0.5) + s.up * 0.6);
}

void Road::_bind_methods() {
	ClassDB::bind_method(D_METHOD("rebuild"), &Road::rebuild);
	ClassDB::bind_method(D_METHOD("set_wetness", "wetness"), &Road::set_wetness);
	ClassDB::bind_method(D_METHOD("get_section", "distance"), &Road::get_section);
	ClassDB::bind_method(D_METHOD("get_start_transform"), &Road::get_start_transform);
	ClassDB::bind_method(D_METHOD("get_length"), &Road::get_length);
	ClassDB::bind_method(D_METHOD("set_night", "night"), &Road::set_night);
	ClassDB::bind_method(D_METHOD("set_width", "width"), &Road::set_width);
	ClassDB::bind_method(D_METHOD("get_width"), &Road::get_width);
	ClassDB::bind_method(D_METHOD("set_shoulder", "width"), &Road::set_shoulder);
	ClassDB::bind_method(D_METHOD("get_shoulder"), &Road::get_shoulder);
	ClassDB::bind_method(D_METHOD("set_verge", "width"), &Road::set_verge);
	ClassDB::bind_method(D_METHOD("get_verge"), &Road::get_verge);
	ClassDB::bind_method(D_METHOD("set_step", "metres"), &Road::set_step);
	ClassDB::bind_method(D_METHOD("get_step"), &Road::get_step);
	ClassDB::bind_method(D_METHOD("set_max_bank", "degrees"), &Road::set_max_bank);
	ClassDB::bind_method(D_METHOD("get_max_bank"), &Road::get_max_bank);
	ClassDB::bind_method(D_METHOD("set_rail_radius", "metres"), &Road::set_rail_radius);
	ClassDB::bind_method(D_METHOD("get_rail_radius"), &Road::get_rail_radius);
	ClassDB::bind_method(D_METHOD("set_post_spacing", "metres"), &Road::set_post_spacing);
	ClassDB::bind_method(D_METHOD("get_post_spacing"), &Road::get_post_spacing);
	ClassDB::bind_method(D_METHOD("set_closed", "closed"), &Road::set_closed);
	ClassDB::bind_method(D_METHOD("get_closed"), &Road::get_closed);
	ClassDB::bind_method(D_METHOD("set_zones", "zones"), &Road::set_zones);
	ClassDB::bind_method(D_METHOD("get_zones"), &Road::get_zones);
	ClassDB::bind_method(D_METHOD("set_seed", "seed"), &Road::set_seed);
	ClassDB::bind_method(D_METHOD("get_bump_distances"), &Road::get_bump_distances);
	ClassDB::bind_method(D_METHOD("set_clear_spots", "spots"), &Road::set_clear_spots);
	ClassDB::bind_method(D_METHOD("get_clear_spots"), &Road::get_clear_spots);
	ClassDB::bind_method(D_METHOD("set_speed_bumps", "distances"), &Road::set_speed_bumps);
	ClassDB::bind_method(D_METHOD("get_speed_bumps"), &Road::get_speed_bumps);
	ClassDB::bind_method(D_METHOD("set_village_name", "name"), &Road::set_village_name);
	ClassDB::bind_method(D_METHOD("get_village_name"), &Road::get_village_name);
	ClassDB::bind_method(D_METHOD("get_seed"), &Road::get_seed);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "width", PROPERTY_HINT_RANGE, "3,20,0.1,suffix:m"), "set_width", "get_width");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "shoulder", PROPERTY_HINT_RANGE, "0,5,0.1,suffix:m"), "set_shoulder", "get_shoulder");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "verge", PROPERTY_HINT_RANGE, "0,10,0.1,suffix:m"), "set_verge", "get_verge");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "step", PROPERTY_HINT_RANGE, "0.5,10,0.1,suffix:m"), "set_step", "get_step");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_bank", PROPERTY_HINT_RANGE, String::utf8("0,15,0.5,suffix:°")), "set_max_bank", "get_max_bank");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "rail_radius", PROPERTY_HINT_RANGE, "0,1000,1,suffix:m"), "set_rail_radius", "get_rail_radius");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "post_spacing", PROPERTY_HINT_RANGE, "0,200,1,suffix:m"), "set_post_spacing", "get_post_spacing");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "closed"), "set_closed", "get_closed");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "zones"), "set_zones", "get_zones");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "seed"), "set_seed", "get_seed");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_VECTOR2_ARRAY, "clear_spots"), "set_clear_spots", "get_clear_spots");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_FLOAT64_ARRAY, "speed_bumps"), "set_speed_bumps", "get_speed_bumps");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "village_name"), "set_village_name", "get_village_name");

	BIND_ENUM_CONSTANT(KIND_COUNTRY);
	BIND_ENUM_CONSTANT(KIND_HIGHWAY);
	BIND_ENUM_CONSTANT(KIND_VILLAGE);
	BIND_ENUM_CONSTANT(KIND_MOUNTAIN);
	BIND_ENUM_CONSTANT(KIND_COUNT);
}
