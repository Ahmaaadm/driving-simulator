#include "world/weather.h"
#include <godot_cpp/classes/collision_shape3d.hpp>
#include <godot_cpp/classes/shape3d.hpp>
#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/camera3d.hpp>

#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/audio_stream_generator.hpp>
#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/particle_process_material.hpp>
#include <godot_cpp/classes/quad_mesh.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/shader.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/classes/surface_tool.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/core/math.hpp>

#include "camera/fpv_camera.h"
#include "core/settings.h"
#include "vehicle/car_controller.h"
#include "world/road.h"
#include "world/time_of_day.h"

using namespace godot;

namespace {
constexpr double CELL = 16.0; // m, puddle lookup grid
constexpr int SWEPT_BINS = 128;
constexpr double BLADE_REST = -88.0; // degrees from straight up
constexpr double BLADE_END = 80.0;
constexpr double AUDIO_RATE = 22050.0;
constexpr uint32_t SCREEN_LAYER = 1u << 18; // render layer 19: the windscreen drops

long long cell_key(int p_x, int p_z) {
	return (long long)(p_x) * 73856093LL ^ (long long)(p_z) * 19349663LL;
}

const char *PUDDLE_SHADER = R"(
shader_type spatial;
render_mode blend_mix, depth_draw_never, cull_disabled;
uniform float amount = 1.0;
float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float noise(vec2 p) {
	vec2 i = floor(p), f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y);
}
void fragment() {
	vec2 q = UV * 2.0 - 1.0;
	float edge = length(q) + (noise(UV * 7.0 + COLOR.r * 31.0) - 0.5) * 0.45;
	float a = smoothstep(1.0, 0.75, edge) * amount;
	if (a < 0.01) discard;
	// Water mirrors the grey sky at a glance, more the flatter you look across it.
	float fresnel = pow(1.0 - clamp(dot(NORMAL, VIEW), 0.0, 1.0), 3.0);
	ALBEDO = mix(vec3(0.025, 0.028, 0.03), vec3(0.42, 0.45, 0.5), fresnel * 0.7);
	ROUGHNESS = 0.03;
	SPECULAR = 0.9;
	METALLIC = 0.0;
	ALPHA = a * 0.9;
}
)";

const char *SCREEN_SHADER = R"(
shader_type spatial;
render_mode unshaded, depth_draw_never, depth_test_disabled, cull_disabled, skip_vertex_transform, fog_disabled, shadows_disabled;
uniform sampler2D screen_tex : hint_screen_texture, filter_linear_mipmap;
uniform sampler2D depth_tex : hint_depth_texture, filter_nearest;
uniform sampler2D swept : filter_nearest, repeat_disable;
uniform float now = 0.0;
uniform float period = 1000000.0;
uniform float blade = -90.0;
uniform float glass = 1.35; // m from the eye: anything nearer is the cabin, not the view through the glass
// The windscreen, in car space (+X left, +Y up, +Z forward): each pixel's view ray is followed
// to the windscreen's plane (z = screen_z); within its half width it is the windscreen, which
// the wipers sweep: an arc about a pivot at the bottom middle of the glass. Elsewhere (side
// windows) drops land but are never wiped.
uniform mat3 view_to_car;
uniform vec3 eye = vec3(0.4, 1.2, 0.0);
uniform float screen_z = 0.85;
uniform float half_width = 0.75;
uniform float bottom = 0.95;
uniform float blade_length = 0.95;

float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
vec2 hash2(vec2 p) { return vec2(hash(p), hash(p + 17.31)); }

void vertex() {
	POSITION = vec4(VERTEX.xy * 2.0, 1.0, 1.0); // a quad over the whole screen
}

float view_depth(vec2 uv, mat4 inv_projection) {
	float d = texture(depth_tex, uv).r;
	vec4 view = inv_projection * vec4(uv * 2.0 - 1.0, d, 1.0);
	return -view.z / view.w;
}

// Where this pixel's view meets the windscreen: (x, y) in car space relative to the wiper
// pivot; z = 1 on the glass, 0 off it (a side window, or looking back).
vec3 on_windscreen(vec2 uv, mat4 inv_projection) {
	vec4 view = inv_projection * vec4(uv * 2.0 - 1.0, 0.0, 1.0);
	vec3 dir = view_to_car * normalize(view.xyz / view.w);
	if (dir.z < 0.05) return vec3(0.0);
	vec3 hit = eye + dir * ((screen_z - eye.z) / dir.z);
	float on = 1.0 - smoothstep(half_width - 0.06, half_width, abs(hit.x));
	return vec3(hit.x, hit.y - bottom, on);
}

float wiped_at(vec2 uv, mat4 inv_projection) {
	vec3 w = on_windscreen(uv, inv_projection);
	if (w.z < 0.5 || length(w.xy) > blade_length || w.y < -0.05) return -1.0; // off the swept glass
	float angle = degrees(atan(w.x, w.y));
	return texture(swept, vec2((angle + 90.0) / 180.0, 0.5)).r;
}

void fragment() {
	vec2 uv = SCREEN_UV;
	float aspect = VIEWPORT_SIZE.x / VIEWPORT_SIZE.y;
	float through = smoothstep(glass, glass + 0.2, view_depth(uv, INV_PROJECTION_MATRIX));
	vec2 offset = vec2(0.0);
	float cover = 0.0;
	float rim = 0.0;
	float shine = 0.0;
	for (int layer = 0; layer < 3; layer++) {
		float cells = 11.0 + float(layer) * 9.0;
		vec2 grid = vec2(cells * aspect, cells);
		vec2 p = uv * grid;
		vec2 id = floor(p);
		vec2 h = hash2(id + float(layer) * 31.0);
		vec2 centre = id + 0.3 + 0.4 * h;
		float r = (0.07 + 0.13 * hash(id * 1.7 + 3.0 + float(layer))) * (1.0 - 0.15 * float(layer));
		vec2 d = p - centre;
		float dist = length(d * vec2(1.0, 0.85));
		if (dist < r) {
			float phase = hash(id + 91.0 + float(layer) * 7.0) * period;
			float landed = floor((now - phase) / period) * period + phase;
			if (landed > 0.0 && landed > wiped_at(centre / grid, INV_PROJECTION_MATRIX)) {
				float k = dist / r;
				vec2 n = d / r;
				offset -= n * (1.0 - k * k) * r / grid * 1.8; // each drop is a tiny lens: the view flips inside it
				cover = max(cover, smoothstep(1.0, 0.85, k));
				rim = max(rim, smoothstep(0.75, 1.0, k) * 0.25);
				shine = max(shine, smoothstep(0.3, 0.0, length(n - vec2(-0.35, -0.4))) * 0.35);
			}
		}
	}
	vec3 col = textureLod(screen_tex, uv + offset, 0.0).rgb * (1.0 - rim) + vec3(shine) * 0.3;
	float alpha = cover * through;
	// The wiper blade, on the windscreen: hidden behind the dash and pillars like the drops.
	vec3 w = on_windscreen(uv, INV_PROJECTION_MATRIX);
	float angle = degrees(atan(w.x, w.y));
	float off_line = abs(sin(radians(angle - blade))) * length(w.xy);
	if (blade > -87.0 && w.z > 0.5 && length(w.xy) < blade_length && w.y > 0.0 && abs(angle - blade) < 30.0 && off_line < 0.008 && through > 0.5) {
		col = vec3(0.015);
		alpha = 1.0;
	}
	ALBEDO = col;
	ALPHA = alpha;
}
)";
} // namespace

double Weather::_random() {
	seed = seed * 1664525u + 1013904223u;
	return double(seed >> 8) / double(1u << 24);
}

void Weather::_ready() {
	add_to_group("weather");
	kind = Kind(Math::clamp(int(settings::load("graphics", "weather", int(KIND_DRY))), 0, 2));
	rain = kind == KIND_DRY ? 0.0 : (kind == KIND_LIGHT_RAIN ? 0.35 : 1.0);
	wetness = kind == KIND_DRY ? 0.0 : (kind == KIND_LIGHT_RAIN ? 0.6 : 1.0); // a session starts with the road already wet
	_build_rain();
	_build_screen();
	call_deferred("_build_puddles"); // after the roads have built themselves
}

double Weather::get_wiper_sweep() const {
	return Math::clamp((blade - BLADE_REST) / (BLADE_END - BLADE_REST), 0.0, 1.0);
}

void Weather::set_kind(Kind p_kind) {
	kind = p_kind;
	settings::save("graphics", "weather", int(kind));
}

void Weather::set_wetness(double p_value) {
	wetness = Math::clamp(p_value, 0.0, 1.0);
}

double Weather::_puddle_fill() const {
	// Puddles fill as the road soaks and stay a while as it dries; light rain fills them less.
	return Math::smoothstep(0.3, 1.0, wetness) * (kind == KIND_LIGHT_RAIN ? 0.55 : 1.0);
}

Vector3 Weather::get_puddle_position(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, int(puddles.size()), Vector3());
	return puddles[p_index].centre;
}

void Weather::add_puddle(const Vector3 &p_centre, double p_half_length, double p_half_width, double p_depth_mm) {
	Puddle puddle;
	puddle.centre = p_centre;
	puddle.along = Vector3(0, 0, 1);
	puddle.across = Vector3(1, 0, 0);
	puddle.up = Vector3(0, 1, 0);
	puddle.half_length = p_half_length;
	puddle.half_width = p_half_width;
	puddle.depth = p_depth_mm;
	const int index = int(puddles.size());
	puddles.push_back(puddle);
	const double reach = Math::max(p_half_length, p_half_width);
	for (int x = int(Math::floor((p_centre.x - reach) / CELL)); x <= int(Math::floor((p_centre.x + reach) / CELL)); x++) {
		for (int z = int(Math::floor((p_centre.z - reach) / CELL)); z <= int(Math::floor((p_centre.z + reach) / CELL)); z++) {
			grid[cell_key(x, z)].push_back(index);
		}
	}
}

double Weather::get_water_depth(const Vector3 &p_position) const {
	if (wetness <= 0.0) {
		return 0.0;
	}
	double depth = wetness * (kind == KIND_HEAVY_RAIN ? 2.0 : 0.6); // the film on the asphalt
	const double fill = _puddle_fill();
	if (fill > 0.0) {
		const auto found = grid.find(cell_key(int(Math::floor(p_position.x / CELL)), int(Math::floor(p_position.z / CELL))));
		if (found != grid.end()) {
			for (const int index : found->second) {
				const Puddle &puddle = puddles[index];
				const Vector3 d = p_position - puddle.centre;
				if (Math::abs(d.dot(puddle.up)) > 0.6) {
					continue;
				}
				const double a = d.dot(puddle.along) / puddle.half_length;
				const double b = d.dot(puddle.across) / puddle.half_width;
				const double r = a * a + b * b;
				if (r < 1.0) {
					depth = Math::max(depth, puddle.depth * fill * (1.0 - r));
				}
			}
		}
	}
	return depth;
}

void Weather::_build_puddles() {
	if (puddles_built || !is_inside_tree()) {
		return;
	}
	TypedArray<Node> roads = get_tree()->get_nodes_in_group("roads");
	bool any = false;
	for (int r = 0; r < roads.size(); r++) {
		const Road *road = Object::cast_to<Road>(roads[r]);
		if (!road || road->get_samples().size() < 10) {
			continue;
		}
		any = true;
		const std::vector<Road::Sample> &samples = road->get_samples();
		const Transform3D to_world = road->get_global_transform();
		const int count = int(samples.size());
		double next = 30.0;
		for (int i = 5; i < count - 5; i++) {
			const Road::Sample &s = samples[i];
			// Water gathers in dips: the lowest point for 20 m either way always gets a puddle.
			bool dip = true;
			for (int k = Math::max(0, i - 10); k <= Math::min(count - 1, i + 10); k++) {
				if (samples[k].position.y < s.position.y - 0.01) {
					dip = false;
					break;
				}
			}
			if (!dip && s.distance < next) {
				continue;
			}
			next = s.distance + 35.0 + _random() * 40.0;
			if (!dip && _random() > 0.45) {
				continue;
			}
			Puddle puddle;
			puddle.along = to_world.basis.xform(s.forward).normalized();
			puddle.up = to_world.basis.xform(s.up).normalized();
			puddle.across = puddle.up.cross(puddle.along).normalized();
			// Along the edges (where the camber sheds the water), in the wheel tracks, or across a dip.
			const double side = _random() < 0.5 ? -1.0 : 1.0;
			const double lateral = dip ? (_random() - 0.5) * s.half : side * Math::lerp(0.35, 0.85, _random()) * s.half;
			puddle.centre = to_world.xform(s.position + s.right * lateral + s.up * 0.012);
			puddle.half_length = dip ? 3.0 + _random() * 3.0 : 1.2 + _random() * 3.0;
			puddle.half_width = dip ? Math::min(s.half, 1.5 + _random() * 1.5) : 0.7 + _random() * 1.0;
			puddle.depth = dip ? 20.0 + _random() * 15.0 : 6.0 + _random() * 16.0;
			const int index = int(puddles.size());
			puddles.push_back(puddle);
			const double reach = Math::max(puddle.half_length, puddle.half_width);
			for (int x = int(Math::floor((puddle.centre.x - reach) / CELL)); x <= int(Math::floor((puddle.centre.x + reach) / CELL)); x++) {
				for (int z = int(Math::floor((puddle.centre.z - reach) / CELL)); z <= int(Math::floor((puddle.centre.z + reach) / CELL)); z++) {
					grid[cell_key(x, z)].push_back(index);
				}
			}
		}
	}
	if (!any) {
		return; // no roads (yet): _process tries again for a few seconds
	}
	puddles_built = true;

	// One mesh for all of them, in world space under this (untransformed) node.
	Ref<SurfaceTool> tool;
	tool.instantiate();
	tool->begin(Mesh::PRIMITIVE_TRIANGLES);
	const Transform3D to_local = get_global_transform().affine_inverse();
	for (int i = 0; i < int(puddles.size()); i++) {
		const Puddle &p = puddles[i];
		const Vector3 a = p.along * p.half_length, b = p.across * p.half_width;
		const Vector3 corners[4] = { p.centre - a - b, p.centre + a - b, p.centre + a + b, p.centre - a + b };
		const Vector2 uvs[4] = { Vector2(0, 0), Vector2(1, 0), Vector2(1, 1), Vector2(0, 1) };
		const int order[6] = { 0, 1, 2, 0, 2, 3 };
		for (const int k : order) {
			tool->set_color(Color(float(i % 97) / 97.0f, 0, 0));
			tool->set_uv(uvs[k]);
			tool->set_normal(p.up);
			tool->add_vertex(to_local.xform(corners[k]));
		}
	}
	if (puddles.empty()) {
		return;
	}
	Ref<Shader> shader;
	shader.instantiate();
	shader->set_code(PUDDLE_SHADER);
	puddle_material.instantiate();
	puddle_material->set_shader(shader);
	MeshInstance3D *mesh = memnew(MeshInstance3D);
	mesh->set_name("Puddles");
	mesh->set_mesh(tool->commit());
	mesh->set_material_override(puddle_material);
	mesh->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	add_child(mesh);
	applied_wetness = -1.0;
}

void Weather::_build_rain() {
	drops = memnew(GPUParticles3D);
	drops->set_name("Rain");
	drops->set_amount(9000);
	drops->set_lifetime(1.5);
	drops->set_use_local_coordinates(false);
	drops->set_visibility_aabb(AABB(Vector3(-40, -40, -40), Vector3(80, 60, 80)));
	drops->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	Ref<ParticleProcessMaterial> process;
	process.instantiate();
	process->set_emission_shape(ParticleProcessMaterial::EMISSION_SHAPE_BOX);
	process->set_emission_box_extents(Vector3(28, 1, 28));
	process->set_direction(Vector3(0.08, -1, 0.03));
	process->set_spread(2.0);
	process->set_param_min(ParticleProcessMaterial::PARAM_INITIAL_LINEAR_VELOCITY, 13.0);
	process->set_param_max(ParticleProcessMaterial::PARAM_INITIAL_LINEAR_VELOCITY, 15.0);
	process->set_gravity(Vector3(0, 0, 0));
	process->set_collision_mode(ParticleProcessMaterial::COLLISION_HIDE_ON_CONTACT);
	drops->set_process_material(process);
	drops->set_collision_base_size(0.02);
	Ref<QuadMesh> streak;
	streak.instantiate();
	streak->set_size(Vector2(0.012, 0.5));
	Ref<StandardMaterial3D> water;
	water.instantiate();
	water->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED);
	water->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA);
	water->set_albedo(Color(0.72, 0.76, 0.82, 0.32));
	water->set_billboard_mode(BaseMaterial3D::BILLBOARD_FIXED_Y);
	water->set_flag(BaseMaterial3D::FLAG_BILLBOARD_KEEP_SCALE, true);
	streak->set_material(water);
	drops->set_draw_pass_mesh(0, streak);
	drops->set_emitting(rain > 0.0);
	add_child(drops);

	// A box round the player's car the drops stop at: no rain falls through the roof.
	car_shield = memnew(GPUParticlesCollisionBox3D);
	car_shield->set_name("CarShield");
	add_child(car_shield);

	audio = memnew(AudioStreamPlayer);
	audio->set_name("RainSound");
	Ref<AudioStreamGenerator> generator;
	generator.instantiate();
	generator->set_mix_rate(AUDIO_RATE);
	generator->set_buffer_length(0.25);
	audio->set_stream(generator);
	audio->set_bus("Effects");
	add_child(audio);
}

void Weather::_build_screen() {
	// A quad drawn over the whole view, masked by depth to what's seen through the glass.
	Ref<QuadMesh> quad;
	quad.instantiate();
	quad->set_size(Vector2(1, 1));
	Ref<Shader> shader;
	shader.instantiate();
	shader->set_code(SCREEN_SHADER);
	screen_material.instantiate();
	screen_material->set_shader(shader);
	screen_material->set_render_priority(100); // after everything else see-through
	swept_image = Image::create(SWEPT_BINS, 1, false, Image::FORMAT_RF);
	swept_image->fill(Color(0, 0, 0));
	swept_texture = ImageTexture::create_from_image(swept_image);
	screen_material->set_shader_parameter("swept", swept_texture);
	screen = memnew(MeshInstance3D);
	screen->set_name("Windscreen");
	screen->set_mesh(quad);
	screen->set_material_override(screen_material);
	screen->set_extra_cull_margin(16384.0);
	screen->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	screen->set_layer_mask(SCREEN_LAYER); // only the cockpit camera draws it, not the mirrors
	screen->set_visible(false);
	add_child(screen);
}

void Weather::_hide_from_mirrors() {
	// Every camera but the cockpit's leaves the windscreen layer out (mirrors, other views).
	const TypedArray<Node> cameras = get_tree()->get_root()->find_children("*", "Camera3D", true, false);
	for (int i = 0; i < cameras.size(); i++) {
		Camera3D *camera = Object::cast_to<Camera3D>(cameras[i]);
		if (camera && !Object::cast_to<FPVCamera>(camera)) {
			camera->set_cull_mask(camera->get_cull_mask() & ~SCREEN_LAYER);
		}
	}
}

void Weather::_process(double p_delta) {
	clock += p_delta;
	if (!puddles_built && clock < 5.0 && Math::fmod(clock, 0.5) < p_delta) {
		_build_puddles();
	}
	// Rain comes and goes gradually; the road soaks in about a minute and dries in a few.
	const double target_rain = kind == KIND_DRY ? 0.0 : (kind == KIND_LIGHT_RAIN ? 0.35 : 1.0);
	rain = Math::move_toward(rain, target_rain, p_delta / 6.0);
	const double soak = kind == KIND_DRY ? 0.0 : (kind == KIND_LIGHT_RAIN ? 0.6 : 1.0);
	wetness = wetness < soak ? Math::min(soak, wetness + p_delta / 50.0 * Math::max(rain, 0.2)) : Math::max(soak, wetness - p_delta / 300.0);

	if (Input::get_singleton()->is_action_just_pressed("wipers")) {
		wiper_mode = (wiper_mode + 1) % 4;
	}

	Viewport *viewport = get_viewport();
	Camera3D *camera = viewport ? viewport->get_camera_3d() : nullptr;
	FPVCamera *fpv = Object::cast_to<FPVCamera>(get_tree()->get_first_node_in_group("fpv_camera"));
	CarController *car = fpv ? fpv->get_car() : nullptr;
	const bool inside = car && camera && camera == fpv && car->get_camera_distance(car->get_center_of_mass()) < 2.6;

	// Rain round the camera, a little ahead of where it's going.
	if (drops) {
		drops->set_emitting(rain > 0.01);
		drops->set_amount_ratio(Math::clamp(rain, 0.05, 1.0));
		if (camera) {
			Vector3 ahead;
			if (car) {
				ahead = car->get_linear_velocity() * 0.9;
				ahead.y = 0.0;
			}
			drops->set_global_position(camera->get_global_position() + ahead + Vector3(0, 16, 0));
		}
	}
	if (car_shield && car) {
		if (shield_car != ObjectID(car->get_instance_id())) {
			shield_car = ObjectID(car->get_instance_id());
			// Size it from the car's wheels: the body overhangs them a little.
			Vector3 lo(1e9, 1e9, 1e9), hi(-1e9, -1e9, -1e9);
			for (int i = 0; i < car->get_wheel_count(); i++) {
				const Vector3 p = car->get_wheel(i)->get_position();
				lo = lo.min(p);
				hi = hi.max(p);
			}
			const Vector3 centre = (lo + hi) * 0.5;
			const double height = car->get_mass() > 3000.0 ? 2.9 : 1.6;
			car_shield->set_size(Vector3(hi.x - lo.x + 0.6, height, hi.z - lo.z + 1.8));
			car_shield->set_meta("centre", Vector3(centre.x, centre.y - 0.3 + height * 0.5, centre.z));
		}
		const Vector3 centre = car_shield->get_meta("centre", Vector3());
		car_shield->set_global_transform(car->get_global_transform_interpolated() * Transform3D(Basis(), centre));
	}

	_apply_world();
	_update_audio(inside);
	_update_screen(p_delta, car, inside);
}

void Weather::_apply_world() {
	if (Math::abs(wetness - applied_wetness) > 0.01 || (applied_wetness != wetness && (wetness == 0.0 || wetness == 1.0))) {
		applied_wetness = wetness;
		get_tree()->call_group("roads", "set_wetness", wetness);
		if (puddle_material.is_valid()) {
			puddle_material->set_shader_parameter("amount", _puddle_fill());
		}
	}
	if (Math::abs(rain - applied_rain) > 0.02 || (applied_rain != rain && (rain == 0.0 || rain == 1.0))) {
		applied_rain = rain;
		const double overcast = Math::max(rain, wetness * 0.4);
		get_tree()->call_group("time_of_day", "set_overcast", overcast);
		get_tree()->call_group("clouds", "set_overcast", overcast);
	}
}

void Weather::_update_audio(bool p_inside) {
	if (!audio) {
		return;
	}
	if (rain <= 0.001) {
		if (audio->is_playing()) {
			audio->stop();
			playback.unref();
		}
		return;
	}
	if (!audio->is_playing()) {
		audio->play();
		playback = audio->get_stream_playback();
	}
	if (playback.is_null()) {
		return;
	}
	audio_inside = Math::lerp(audio_inside, p_inside ? 1.0 : 0.0, 0.1);
	// Outside: the hiss of a million drops. Inside: that muffled, plus drops drumming on the roof.
	int frames = playback->get_frames_available();
	PackedVector2Array buffer;
	buffer.resize(frames);
	const double level = Math::sqrt(rain) * 0.5;
	for (int i = 0; i < frames; i++) {
		const double white = _random() * 2.0 - 1.0;
		noise_low += (white - noise_low) * 0.08;
		noise_band += (white - noise_band) * 0.55;
		const double hiss = Math::lerp(noise_band - noise_low * 0.5, noise_low * 1.6, audio_inside);
		if (_random() < rain * (p_inside ? 0.004 : 0.0015)) {
			drum = 0.4 + _random() * 0.6; // a drop
		}
		drum *= p_inside ? 0.993 : 0.97;
		drum_phase += (p_inside ? 180.0 : 900.0) / AUDIO_RATE;
		const double tick = drum * Math::sin(drum_phase * Math::TAU) * (p_inside ? 0.6 : 0.25);
		const double sample = (hiss * 0.6 + tick) * level;
		buffer.set(i, Vector2(sample, sample * 0.97));
	}
	playback->push_buffer(buffer);
}

void Weather::_update_screen(double p_delta, CarController *p_car, bool p_inside) {
	if (!screen) {
		return;
	}
	// The wipers: a sweep across and back each cycle; intermittent waits between sweeps.
	const double cycle = wiper_mode == 3 ? 0.8 : 1.25;
	const double pause = wiper_mode == 1 ? 3.5 : 0.0;
	const double previous_blade = blade;
	if (wiper_mode > 0 || blade > BLADE_REST + 0.5) {
		wiper_time += p_delta;
		const double total = cycle + (wiper_mode == 0 ? 0.0 : pause);
		if (wiper_time >= total) {
			wiper_time = wiper_mode == 0 ? cycle : Math::fmod(wiper_time, total);
		}
		const double t = Math::min(wiper_time / cycle, 1.0);
		const double swing = 0.5 - 0.5 * Math::cos(t * Math::TAU); // 0 -> 1 -> 0
		blade = Math::lerp(BLADE_REST, BLADE_END, swing);
		if (wiper_mode == 0 && t >= 1.0) {
			blade = BLADE_REST;
			wiper_time = 0.0;
		}
	} else {
		wiper_time = 0.0;
	}
	// Mark the angles the blade passed this frame as wiped now.
	const double lo = Math::min(previous_blade, blade), hi = Math::max(previous_blade, blade);
	if (hi - lo > 0.01) {
		for (int bin = 0; bin < SWEPT_BINS; bin++) {
			const double angle = -90.0 + (bin + 0.5) * 180.0 / SWEPT_BINS;
			if (angle >= lo - 1.0 && angle <= hi + 1.0) {
				swept_image->set_pixel(bin, 0, Color(float(clock), 0, 0));
			}
		}
		swept_texture->update(swept_image);
	}

	const bool show = p_inside && (rain > 0.01 || wiper_mode > 0);
	screen->set_visible(show);
	if (!show) {
		return;
	}
	mirror_check -= p_delta;
	if (mirror_check <= 0.0) {
		mirror_check = 2.0;
		_hide_from_mirrors();
	}
	screen_material->set_shader_parameter("glass", p_car && p_car->get_mass() > 3000.0 ? 1.9 : 1.35);
	// The windscreen in car space, from the car's size and the driver's eye.
	if (p_car) {
		const Camera3D *eye_camera = get_viewport()->get_camera_3d();
		const Transform3D car_transform = p_car->get_global_transform_interpolated();
		if (eye_camera) {
			const Basis to_car = car_transform.basis.orthonormalized().transposed();
			screen_material->set_shader_parameter("view_to_car", to_car * eye_camera->get_global_basis().orthonormalized());
			screen_material->set_shader_parameter("eye", car_transform.affine_inverse().xform(eye_camera->get_global_position()));
		}
		if (windscreen_car != ObjectID(p_car->get_instance_id())) {
			windscreen_car = ObjectID(p_car->get_instance_id());
			double half = 0.9;
			for (int i = 0; i < p_car->get_child_count(); i++) {
				if (CollisionShape3D *collision = Object::cast_to<CollisionShape3D>(p_car->get_child(i))) {
					if (collision->get_shape().is_valid()) {
						const AABB box = collision->get_transform().xform(collision->get_shape()->get_debug_mesh()->get_aabb());
						half = Math::max(Math::abs(double(box.position.x)), Math::abs(double(box.position.x + box.size.x)));
					}
				}
			}
			const Node3D *head = Object::cast_to<Node3D>(p_car->get_node_or_null("DriverHead"));
			const Vector3 eye_rest = head ? head->get_position() : Vector3(0.4, 1.2, -0.3);
			const bool big = p_car->get_mass() > 3000.0; // a bus: the glass is further and taller
			const double half_width = half - 0.12;
			screen_material->set_shader_parameter("screen_z", float(eye_rest.z + (big ? 1.25 : 0.85)));
			screen_material->set_shader_parameter("half_width", float(half_width));
			screen_material->set_shader_parameter("bottom", float(eye_rest.y - (big ? 0.55 : 0.3)));
			screen_material->set_shader_parameter("blade_length", float(half_width * 1.05));
		}
	}
	screen_material->set_shader_parameter("now", float(clock));
	// Seconds between drops landing on each spot of glass: more rain, more drops (and more at speed).
	const double speed = p_car ? p_car->get_linear_velocity().length() : 0.0;
	const double intensity = rain * (1.0 + speed / 25.0);
	screen_material->set_shader_parameter("period", intensity > 0.01 ? float(Math::clamp(5.0 / intensity, 1.0, 60.0)) : 1.0e6f);
	screen_material->set_shader_parameter("blade", float(blade));
}

void Weather::_bind_methods() {
	ClassDB::bind_method(D_METHOD("_build_puddles"), &Weather::_build_puddles);
	ClassDB::bind_method(D_METHOD("set_kind", "kind"), &Weather::set_kind);
	ClassDB::bind_method(D_METHOD("get_kind"), &Weather::get_kind);
	ClassDB::bind_method(D_METHOD("get_rain"), &Weather::get_rain);
	ClassDB::bind_method(D_METHOD("get_wetness"), &Weather::get_wetness);
	ClassDB::bind_method(D_METHOD("set_wetness", "wetness"), &Weather::set_wetness);
	ClassDB::bind_method(D_METHOD("get_water_depth", "position"), &Weather::get_water_depth);
	ClassDB::bind_method(D_METHOD("get_puddle_count"), &Weather::get_puddle_count);
	ClassDB::bind_method(D_METHOD("get_puddle_position", "index"), &Weather::get_puddle_position);
	ClassDB::bind_method(D_METHOD("add_puddle", "centre", "half_length", "half_width", "depth_mm"), &Weather::add_puddle);
	ClassDB::bind_method(D_METHOD("get_wiper_mode"), &Weather::get_wiper_mode);
	ClassDB::bind_method(D_METHOD("get_wiper_sweep"), &Weather::get_wiper_sweep);
	ClassDB::bind_method(D_METHOD("set_wiper_mode", "mode"), &Weather::set_wiper_mode);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "kind", PROPERTY_HINT_ENUM, "Dry,Light rain,Heavy rain"), "set_kind", "get_kind");

	BIND_ENUM_CONSTANT(KIND_DRY);
	BIND_ENUM_CONSTANT(KIND_LIGHT_RAIN);
	BIND_ENUM_CONSTANT(KIND_HEAVY_RAIN);
}
