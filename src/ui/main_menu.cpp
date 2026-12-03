#include "ui/loading_screen.h"
#include "ui/main_menu.h"

#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/classes/audio_stream_player.hpp>
#include <godot_cpp/classes/http_request.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/audio_stream_mp3.hpp>
#include <godot_cpp/classes/audio_stream_player3d.hpp>
#include <godot_cpp/classes/collision_shape3d.hpp>
#include <godot_cpp/classes/cylinder_mesh.hpp>
#include <godot_cpp/classes/directional_light3d.hpp>
#include <godot_cpp/classes/environment.hpp>
#include <godot_cpp/classes/h_box_container.hpp>
#include <godot_cpp/classes/h_slider.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/margin_container.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/panel_container.hpp>
#include <godot_cpp/classes/plane_mesh.hpp>
#include <godot_cpp/classes/shader.hpp>
#include <godot_cpp/classes/shader_material.hpp>
#include <godot_cpp/classes/color_rect.hpp>
#include <godot_cpp/classes/font_variation.hpp>
#include <godot_cpp/classes/system_font.hpp>
#include <godot_cpp/classes/gradient.hpp>
#include <godot_cpp/classes/gradient_texture2d.hpp>
#include <godot_cpp/classes/texture_rect.hpp>
#include <godot_cpp/classes/h_flow_container.hpp>
#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/classes/multi_mesh_instance3d.hpp>
#include <godot_cpp/classes/multi_mesh.hpp>
#include <godot_cpp/classes/sphere_mesh.hpp>
#include <godot_cpp/classes/surface_tool.hpp>
#include <godot_cpp/classes/omni_light3d.hpp>
#include <godot_cpp/classes/box_mesh.hpp>
#include <godot_cpp/classes/noise_texture2d.hpp>
#include <godot_cpp/classes/fast_noise_lite.hpp>
#include <godot_cpp/classes/sky.hpp>
#include <godot_cpp/classes/procedural_sky_material.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/scroll_container.hpp>
#include <godot_cpp/classes/spot_light3d.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/classes/static_body3d.hpp>
#include <godot_cpp/classes/box_shape3d.hpp>
#include <godot_cpp/classes/tab_container.hpp>
#include <godot_cpp/classes/vehicle_wheel3d.hpp>
#include <godot_cpp/classes/world_environment.hpp>
#include <godot_cpp/core/math.hpp>

#include <godot_cpp/classes/viewport.hpp>
#include "audio/audio_buses.h"
#include "core/settings.h"
#include "ui/graphics_settings.h"
#include "ui/controls_help.h"
#include "ui/tutorial.h"
#include <godot_cpp/classes/center_container.hpp>
#include "ui/menu_style.h"
#include "vehicle/car_controller.h"
#include "cockpit/car_mirror.h"
#include <godot_cpp/classes/shape3d.hpp>
#include <godot_cpp/classes/array_mesh.hpp>

using namespace godot;

namespace {
constexpr double ORBIT_SPEED = 0.12; // rad/s
constexpr double PLATFORM_RADIUS = 4.2;
constexpr double HINT_TIME = 5.0; // s each loading hint stays up
const char *LATEST_RELEASE = "https://api.github.com/repos/Ahmaaadm/driving-simulator/releases/latest";
const char *RELEASES_PAGE = "https://github.com/Ahmaaadm/driving-simulator/releases/latest";

// "v0.10.2" -> {0, 10, 2}; compared number by number.
bool newer_version(const String &p_latest, const String &p_current) {
	const PackedStringArray a = p_latest.trim_prefix("v").trim_prefix("V").split(".");
	const PackedStringArray b = p_current.trim_prefix("v").trim_prefix("V").split(".");
	for (int i = 0; i < Math::max(a.size(), b.size()); i++) {
		const int64_t x = i < a.size() ? a[i].to_int() : 0;
		const int64_t y = i < b.size() ? b[i].to_int() : 0;
		if (x != y) {
			return x > y;
		}
	}
	return false;
}

} // namespace

void MainMenu::_ready() {
	audio_buses::ensure();
	Input::get_singleton()->set_mouse_mode(Input::MOUSE_MODE_VISIBLE);
	get_tree()->set_pause(false);
	int fallback = 0; // the Land Cruiser is the default car
	for (int i = 0; i < car_scenes.size(); i++) {
		if (car_scenes[i].contains("lc250")) {
			fallback = i;
		}
	}
	car = Math::clamp(int(settings::load("garage", "car", fallback)), 0, Math::max(0, int(car_scenes.size()) - 1));
	map = Math::clamp(int(settings::load("menu", "map", 0)), 0, Math::max(0, int(maps.size()) - 1));
	_build_showroom();
	_build_ui();
	// Background music, looping, faded in (through the Music volume).
	if (!music.is_empty()) {
		Ref<AudioStream> stream = ResourceLoader::get_singleton()->load(music);
		if (Ref<AudioStreamMP3> mp3 = stream; mp3.is_valid()) {
			mp3->set_loop(true);
		}
		music_player = memnew(AudioStreamPlayer);
		music_player->set_stream(stream);
		music_player->set_bus("Music");
		music_player->set_volume_db(-60.0);
		add_child(music_player);
		music_player->play();
	}
	select_car(car);
	_show(PAGE_HOME);
	_clear_old_update();
	_check_for_update();
}

// --- The showroom ----------------------------------------------------------------------------

void MainMenu::_build_showroom() {
	// Golden hour on a wet plaza: a sunset sky, the sun low behind distant hills, street lamps
	// coming on along a road, village lights on the hills, the car on its glowing platform.
	WorldEnvironment *world = memnew(WorldEnvironment);
	Ref<ProceduralSkyMaterial> sky_material;
	sky_material.instantiate();
	sky_material->set_sky_top_color(Color(0.11, 0.14, 0.3));
	sky_material->set_sky_horizon_color(Color(0.98, 0.56, 0.32));
	sky_material->set_sky_curve(0.12);
	sky_material->set_ground_horizon_color(Color(0.55, 0.32, 0.22));
	sky_material->set_ground_bottom_color(Color(0.04, 0.04, 0.05));
	sky_material->set_sun_angle_max(18.0);
	sky_material->set_sun_curve(0.08);
	Ref<Sky> sky;
	sky.instantiate();
	sky->set_material(sky_material);
	Ref<Environment> environment;
	environment.instantiate();
	environment->set_background(Environment::BG_SKY);
	environment->set_sky(sky);
	environment->set_ambient_source(Environment::AMBIENT_SOURCE_SKY);
	environment->set_ambient_light_energy(0.75);
	environment->set_reflection_source(Environment::REFLECTION_SOURCE_SKY);
	environment->set_tonemapper(Environment::TONE_MAPPER_FILMIC);
	environment->set_tonemap_exposure(1.05);
	// No SSR: with the car's mirrors rendering it hangs the GPU on some drivers (NVIDIA 620).
	environment->set_ssao_enabled(true);
	environment->set_glow_enabled(true);
	environment->set_glow_intensity(0.7);
	environment->set_glow_bloom(0.08);
	environment->set_fog_enabled(true);
	environment->set_fog_light_color(Color(0.7, 0.5, 0.42));
	environment->set_fog_density(0.0016);
	environment->set_fog_sun_scatter(0.2);
	environment->set_fog_aerial_perspective(0.5);
	// The car's mirrors see the same world without the screen-space effects: SSR through a
	// mirror's off-centre frustum can hang some GPU drivers, and they'd hardly show anyway.
	mirror_environment = environment->duplicate();
	mirror_environment->set_ssr_enabled(false);
	mirror_environment->set_ssao_enabled(false);
	world->set_environment(environment);
	add_child(world);

	// The sun, low and warm, off to the side (it rims the car as the camera goes round).
	DirectionalLight3D *sun = memnew(DirectionalLight3D);
	sun->set_rotation_degrees(Vector3(-9, -150, 0));
	sun->set_color(Color(1.0, 0.66, 0.42));
	sun->set_param(Light3D::PARAM_ENERGY, 1.5);
	sun->set_shadow(true);
	add_child(sun);
	// A soft fill from the sky side, and a key light on the car.
	SpotLight3D *key = memnew(SpotLight3D);
	key->look_at_from_position(Vector3(4.5, 6.0, 5.5), Vector3(0, 0.5, 0), Vector3(0, 1, 0));
	key->set_param(Light3D::PARAM_RANGE, 16.0);
	key->set_param(Light3D::PARAM_SPOT_ANGLE, 34.0);
	key->set_param(Light3D::PARAM_ENERGY, 5.0);
	key->set_color(Color(0.8, 0.86, 1.0));
	add_child(key);

	// The wet plaza: dark asphalt, glossy in patches (puddles), reflecting the sky and lights.
	StaticBody3D *floor = memnew(StaticBody3D);
	add_child(floor);
	Ref<BoxShape3D> shape;
	shape.instantiate();
	shape->set_size(Vector3(80, 1, 80));
	CollisionShape3D *collision = memnew(CollisionShape3D);
	collision->set_shape(shape);
	collision->set_position(Vector3(0, -0.5 + 0.08, 0));
	floor->add_child(collision);
	Ref<FastNoiseLite> puddle_noise;
	puddle_noise.instantiate();
	puddle_noise->set_frequency(0.02);
	puddle_noise->set_fractal_octaves(3);
	Ref<NoiseTexture2D> puddles;
	puddles.instantiate();
	puddles->set_noise(puddle_noise);
	puddles->set_seamless(true);
	puddles->set_width(512);
	puddles->set_height(512);
	Ref<FastNoiseLite> grain_noise;
	grain_noise.instantiate();
	grain_noise->set_frequency(0.3);
	Ref<NoiseTexture2D> grain;
	grain.instantiate();
	grain->set_noise(grain_noise);
	grain->set_seamless(true);
	grain->set_width(256);
	grain->set_height(256);
	Ref<PlaneMesh> plane;
	plane.instantiate();
	plane->set_size(Vector2(1400, 1400));
	// Asphalt: fine grain; puddles in big patches (glossy, a touch darker), the rest damp.
	Ref<Shader> shader;
	shader.instantiate();
	shader->set_code(R"(
shader_type spatial;
uniform sampler2D grain : filter_linear_mipmap, repeat_enable;
uniform sampler2D puddles : filter_linear_mipmap, repeat_enable;
varying vec3 world;
void vertex() { world = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz; }
void fragment() {
	float g = texture(grain, world.xz * 0.6).r;
	float p = smoothstep(0.52, 0.62, texture(puddles, world.xz * 0.012).r);
	ALBEDO = vec3(0.075, 0.075, 0.082) * (0.75 + 0.5 * g) * mix(1.0, 0.6, p);
	ROUGHNESS = mix(0.72 + 0.2 * g, 0.06, p);
	SPECULAR = 0.5;
}
)");
	Ref<ShaderMaterial> asphalt;
	asphalt.instantiate();
	asphalt->set_shader(shader);
	asphalt->set_shader_parameter("grain", grain);
	asphalt->set_shader_parameter("puddles", puddles);
	MeshInstance3D *floor_mesh = memnew(MeshInstance3D);
	floor_mesh->set_mesh(plane);
	floor_mesh->set_material_override(asphalt);
	floor->add_child(floor_mesh);

	// A road crossing behind the plaza, with its markings, and street lamps along it.
	Ref<StandardMaterial3D> paint;
	paint.instantiate();
	paint->set_albedo(Color(0.85, 0.85, 0.8));
	paint->set_roughness(0.4);
	auto strip = [&](const Vector3 &p_at, const Vector3 &p_size, const Ref<Material> &p_material) {
		Ref<BoxMesh> box;
		box.instantiate();
		box->set_size(p_size);
		MeshInstance3D *m = memnew(MeshInstance3D);
		m->set_mesh(box);
		m->set_material_override(p_material);
		m->set_position(p_at);
		m->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
		add_child(m);
		return m;
	};
	for (const double z : { -16.0, -26.0 }) {
		strip(Vector3(0, 0.005, z), Vector3(900, 0.01, 0.18), paint);
	}
	for (double x = -450.0; x < 450.0; x += 9.0) {
		strip(Vector3(x, 0.005, -21.0), Vector3(4.0, 0.01, 0.14), paint);
	}
	Ref<StandardMaterial3D> pole;
	pole.instantiate();
	pole->set_albedo(Color(0.12, 0.12, 0.13));
	pole->set_metallic(0.6);
	pole->set_roughness(0.4);
	Ref<StandardMaterial3D> bulb;
	bulb.instantiate();
	bulb->set_albedo(Color(1.0, 0.8, 0.5));
	bulb->set_emission(Color(1.0, 0.72, 0.42));
	bulb->set_emission_energy_multiplier(6.0);
	bulb->set_feature(BaseMaterial3D::FEATURE_EMISSION, true);
	int lamp = 0;
	for (double x = -140.0; x <= 140.0; x += 20.0) {
		for (const double z : { -14.5, -27.5 }) {
			strip(Vector3(x, 3.5, z), Vector3(0.14, 7.0, 0.14), pole);
			strip(Vector3(x, 7.0, z + (z > -20.0 ? -0.8 : 0.8)), Vector3(0.5, 0.12, 1.6), pole);
			strip(Vector3(x, 6.92, z + (z > -20.0 ? -1.3 : 1.3)), Vector3(0.35, 0.05, 0.5), bulb);
			if (Math::abs(x) < 70.0 && lamp++ % 2 == 0) {
				OmniLight3D *light = memnew(OmniLight3D);
				light->set_position(Vector3(x, 6.4, z + (z > -20.0 ? -1.3 : 1.3)));
				light->set_color(Color(1.0, 0.72, 0.45));
				light->set_param(Light3D::PARAM_RANGE, 16.0);
				light->set_param(Light3D::PARAM_ENERGY, 2.2);
				add_child(light);
			}
		}
	}

	// Hills all round in the haze, and village lights scattered at their feet.
	Ref<FastNoiseLite> ridge;
	ridge.instantiate();
	ridge->set_frequency(0.9);
	ridge->set_fractal_octaves(4);
	Ref<SurfaceTool> hills;
	hills.instantiate();
	hills->begin(Mesh::PRIMITIVE_TRIANGLES);
	const int segments = 240;
	for (int i = 0; i < segments; i++) {
		for (int ring_index = 0; ring_index < 2; ring_index++) {
			const double radius = ring_index == 0 ? 380.0 : 560.0;
			const double lift = ring_index == 0 ? 0.0 : 30.0;
			const double a0 = Math::TAU * i / segments, a1 = Math::TAU * (i + 1) / segments;
			auto height = [&](double p_a) { return lift + 25.0 + 70.0 * (0.5 + 0.5 * ridge->get_noise_2d(Math::cos(p_a) * 3.0 + ring_index * 7.0, Math::sin(p_a) * 3.0)); };
			const Vector3 b0(Math::cos(a0) * radius, -2.0, Math::sin(a0) * radius), b1(Math::cos(a1) * radius, -2.0, Math::sin(a1) * radius);
			const Vector3 t0(Math::cos(a0) * (radius + 60.0), height(a0), Math::sin(a0) * (radius + 60.0));
			const Vector3 t1(Math::cos(a1) * (radius + 60.0), height(a1), Math::sin(a1) * (radius + 60.0));
			for (const Vector3 &v : { b0, t0, b1, b1, t0, t1 }) {
				hills->add_vertex(v);
			}
		}
	}
	hills->generate_normals();
	Ref<StandardMaterial3D> hill_material;
	hill_material.instantiate();
	hill_material->set_albedo(Color(0.1, 0.1, 0.14));
	hill_material->set_roughness(1.0);
	hill_material->set_cull_mode(BaseMaterial3D::CULL_DISABLED);
	MeshInstance3D *hill_mesh = memnew(MeshInstance3D);
	hill_mesh->set_mesh(hills->commit());
	hill_mesh->set_material_override(hill_material);
	hill_mesh->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	add_child(hill_mesh);
	Ref<SphereMesh> dot;
	dot.instantiate();
	dot->set_radius(0.6);
	dot->set_height(1.2);
	dot->set_radial_segments(6);
	dot->set_rings(3);
	Ref<StandardMaterial3D> window_light;
	window_light.instantiate();
	window_light->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED);
	window_light->set_albedo(Color(1.0, 0.78, 0.5));
	Ref<MultiMesh> lights;
	lights.instantiate();
	lights->set_transform_format(MultiMesh::TRANSFORM_3D);
	lights->set_mesh(dot);
	lights->set_instance_count(260);
	Ref<RandomNumberGenerator> random;
	random.instantiate();
	random->set_seed(11);
	for (int i = 0; i < 260; i++) {
		const double a = random->randf_range(0.0, Math::TAU);
		const double r = random->randf_range(150.0, 360.0);
		lights->set_instance_transform(i, Transform3D(Basis(), Vector3(Math::cos(a) * r, random->randf_range(0.5, 6.0), Math::sin(a) * r)));
	}
	MultiMeshInstance3D *light_dots = memnew(MultiMeshInstance3D);
	light_dots->set_multimesh(lights);
	light_dots->set_material_override(window_light);
	light_dots->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	add_child(light_dots);

	// The platform: brushed metal, with its glowing ring.
	Ref<CylinderMesh> disc;
	disc.instantiate();
	disc->set_top_radius(PLATFORM_RADIUS);
	disc->set_bottom_radius(PLATFORM_RADIUS + 0.05);
	disc->set_height(0.08);
	disc->set_radial_segments(96);
	Ref<StandardMaterial3D> disc_material;
	disc_material.instantiate();
	disc_material->set_albedo(Color(0.16, 0.165, 0.18));
	disc_material->set_roughness(0.25);
	disc_material->set_metallic(0.7);
	MeshInstance3D *platform = memnew(MeshInstance3D);
	platform->set_mesh(disc);
	platform->set_material_override(disc_material);
	platform->set_position(Vector3(0, 0.04, 0));
	floor->add_child(platform);
	Ref<CylinderMesh> ring;
	ring.instantiate();
	ring->set_top_radius(PLATFORM_RADIUS + 0.06);
	ring->set_bottom_radius(PLATFORM_RADIUS + 0.06);
	ring->set_height(0.02);
	ring->set_radial_segments(96);
	Ref<StandardMaterial3D> glow;
	glow.instantiate();
	glow->set_albedo(MENU_ACCENT);
	glow->set_emission(MENU_ACCENT);
	glow->set_emission_energy_multiplier(2.2);
	glow->set_feature(BaseMaterial3D::FEATURE_EMISSION, true);
	MeshInstance3D *ring_mesh = memnew(MeshInstance3D);
	ring_mesh->set_mesh(ring);
	ring_mesh->set_material_override(glow);
	ring_mesh->set_position(Vector3(0, 0.005, 0));
	floor->add_child(ring_mesh);

	stage = memnew(Node3D);
	stage->set_name("Stage");
	add_child(stage);
	camera = memnew(Camera3D);
	camera->set_fov(40.0);
	camera->set_far(2000.0);
	add_child(camera);
	camera->set_current(true);
}

void MainMenu::_show_car(Node *p_scene_root) {
	if (shown) {
		shown->queue_free();
		shown = nullptr;
	}
	CarController *car_node = Object::cast_to<CarController>(p_scene_root);
	if (!car_node) {
		if (p_scene_root) {
			memdelete(p_scene_root);
		}
		return;
	}
	// On show only: no driving, no sounds, no radio; its suspension still settles it.
	car_node->set_physics_process(false);
	car_node->set_process(false);
	car_node->set_process_unhandled_input(false);
	car_node->set_process_input(false);
	for (int i = 0; i < car_node->get_child_count(); i++) {
		Node *child = car_node->get_child(i);
		if (!Object::cast_to<VehicleWheel3D>(child) && !Object::cast_to<CollisionShape3D>(child)) {
			child->set_process_mode(PROCESS_MODE_DISABLED);
		}
	}
	car_node->set_position(Vector3(0, 0.9, 0));
	car_node->set_rotation(Vector3(0, Math::deg_to_rad(-25.0), 0));
	stage->add_child(car_node);
	for (const char *type : { "AudioStreamPlayer", "AudioStreamPlayer3D" }) {
		const TypedArray<Node> players = car_node->find_children("*", type, true, false);
		for (int i = 0; i < players.size(); i++) {
			Node *player = Object::cast_to<Node>(players[i]);
			player->call("stop");
			player->set("volume_db", -80.0);
		}
	}
	// Its mirrors keep working (from the driver's seat), so they show real reflections.
	const TypedArray<Node> mirrors = car_node->find_children("*", "CarMirror", true, false);
	for (int i = 0; i < mirrors.size(); i++) {
		if (CarMirror *mirror = Object::cast_to<CarMirror>(mirrors[i])) {
			mirror->set_process_mode(PROCESS_MODE_ALWAYS);
			// Not always rendering: from the orbit camera, live mirrors hang the GPU on some drivers.
			const TypedArray<Node> cameras = mirror->find_children("*", "Camera3D", true, false);
			for (int j = 0; j < cameras.size(); j++) {
				Object::cast_to<Camera3D>(cameras[j])->set_environment(mirror_environment);
			}
		}
	}
	shown = car_node;
	// Its length, from its collision shapes (a minibus needs the camera further back).
	double low = 1e9, high = -1e9;
	for (int i = 0; i < car_node->get_child_count(); i++) {
		if (CollisionShape3D *collision = Object::cast_to<CollisionShape3D>(car_node->get_child(i))) {
			if (collision->get_shape().is_valid()) {
				const AABB box = collision->get_transform().xform(collision->get_shape()->get_debug_mesh()->get_aabb());
				low = Math::min(low, double(box.position.z));
				high = Math::max(high, double(box.position.z + box.size.z));
			}
		}
	}
	car_length = high > low ? high - low : 4.6;
	_update_specs();
}

void MainMenu::_process(double p_delta) {
	// Music: in over 2 s, out over 1 s while a map loads.
	if (music_player) {
		music_fade = Math::move_toward(music_fade, loading_map.is_empty() && !loading->is_visible() ? 1.0 : 0.0, p_delta / (loading->is_visible() ? 1.0 : 2.0));
		music_player->set_volume_db(Math::linear_to_db(Math::max(music_fade, 0.001)) - 4.0);
	}
	// The camera circles the car slowly; the car sits to the right of the menu.
	orbit += ORBIT_SPEED * p_delta;
	const double distance = 9.2 + (Math::clamp(car_length, 4.0, 8.0) - 4.6) * 1.1;
	camera->look_at_from_position(Vector3(Math::sin(orbit) * distance, 1.65, Math::cos(orbit) * distance), Vector3(0, 0.55, 0), Vector3(0, 1, 0));
	camera->set_h_offset(-1.9);

	// Background loads: the showroom car, then the map on Drive.
	ResourceLoader *loader = ResourceLoader::get_singleton();
	if (!loading_car.is_empty()) {
		const ResourceLoader::ThreadLoadStatus status = loader->load_threaded_get_status(loading_car);
		if (status == ResourceLoader::THREAD_LOAD_LOADED) {
			Ref<PackedScene> scene = loader->load_threaded_get(loading_car);
			const String done = loading_car;
			loading_car = String();
			car_loading->set_visible(false);
			if (scene.is_valid() && done == car_scenes[car]) {
				_show_car(scene->instantiate());
			}
		} else if (status != ResourceLoader::THREAD_LOAD_IN_PROGRESS) {
			loading_car = String();
			car_loading->set_visible(false);
		}
	}
	if (!loading_map.is_empty()) {
		hint_time += p_delta;
		if (hint_time >= HINT_TIME) {
			_next_hint();
		}
		Array progress;
		const ResourceLoader::ThreadLoadStatus status = loader->load_threaded_get_status(loading_map, progress);
		if (progress.size() > 0) {
			loading_bar->set_value(double(progress[0]) * 100.0);
		}
		if (status == ResourceLoader::THREAD_LOAD_LOADED) {
			Ref<PackedScene> scene = loader->load_threaded_get(loading_map);
			loading_map = String();
			get_tree()->change_scene_to_packed(scene);
		} else if (status != ResourceLoader::THREAD_LOAD_IN_PROGRESS) {
			loading_label->set_text(String::utf8("Couldn't load the map."));
			loading_map = String();
		}
	}
}

// --- Choices ---------------------------------------------------------------------------------

void MainMenu::select_car(int p_index) {
	if (car_scenes.is_empty()) {
		return;
	}
	car = Math::clamp(p_index, 0, int(car_scenes.size()) - 1);
	settings::save("garage", "car", car);
	_update_summary();
	_update_specs();
	// Load it in the background; the showroom shows it when it's ready.
	loading_car = car_scenes[car];
	car_loading->set_visible(true);
	ResourceLoader::get_singleton()->load_threaded_request(loading_car, "PackedScene", true);
}

void MainMenu::select_map(int p_index) {
	map = Math::clamp(p_index, 0, Math::max(0, int(maps.size()) - 1));
	settings::save("menu", "map", map);
	for (int i = 0; i < int(map_buttons.size()); i++) {
		map_buttons[i]->set_pressed_no_signal(i == map);
	}
	_update_summary();
	if (page == PAGE_MAP) {
		_show(PAGE_HOME);
	}
}

void MainMenu::drive() {
	if (maps.is_empty()) {
		return;
	}
	_load(maps[map], map < map_names.size() ? map_names[map] : maps[map]);
}

void MainMenu::tutorial() {
	if (!course_choice) {
		start_tutorial(false);
		return;
	}
	course_choice->set_visible(true);
	course_button->grab_focus();
}

void MainMenu::start_tutorial(bool p_manual) {
	settings::save("tutorial", "course", p_manual ? "manual" : "automatic");
	if (course_choice) {
		course_choice->set_visible(false);
	}
	_load("res://scenes/tutorial.tscn", p_manual ? "Tutorial · manual" : "Tutorial · automatic");
}

void MainMenu::_next_hint() {
	hint_time = 0.0;
	hint_index = (hint_index + 1) % loading_hints::count();
	loading_hint->set_text(String::utf8("TIP  ·  ") + loading_hints::get(hint_index));
}

void MainMenu::_load(const String &p_scene, const String &p_title) {
	if (!loading_map.is_empty()) {
		return;
	}
	loading->set_visible(true);
	loading_label->set_text(p_title.to_upper());
	loading_bar->set_value(0.0);
	hint_index = int(UtilityFunctions::randi_range(0, loading_hints::count() - 1));
	_next_hint();
	loading_map = p_scene;
	ResourceLoader::get_singleton()->load_threaded_request(loading_map, "PackedScene", true);
}

void MainMenu::_update_summary() {
	if (!summary) {
		return;
	}
	String car_name = car < car_names.size() ? car_names[car] : String();
	if (car_name.find(" (") > 0) {
		car_name = car_name.substr(0, car_name.find(" ("));
	}
	String map_name = map < map_names.size() ? map_names[map] : String();
	if (map_name.find(" (") > 0) {
		map_name = map_name.substr(0, map_name.find(" ("));
	}
	summary->set_text(map_name + String::utf8("  ·  ") + car_name);
}

void MainMenu::_update_specs() {
	if (!spec_title) {
		return;
	}
	const String name = car < car_names.size() ? car_names[car] : String();
	const int split = name.find(" (");
	const String shown_name = (split > 0 ? name.substr(0, split) : name).to_upper();
	spec_title->set_text(shown_name);
	// Long names step the size down so they fit on one line.
	spec_title->add_theme_font_size_override("font_size", Math::clamp(int(700.0 / Math::max(1.0, double(shown_name.length()))), 16, 30));
	spec_subtitle->set_text(split > 0 ? name.substr(split + 2).trim_suffix(")") : String());
	spec_counter->set_text(vformat("%02d / %02d", car + 1, int(car_scenes.size())));
	for (int i = chips->get_child_count() - 1; i >= 0; i--) {
		Node *chip = chips->get_child(i);
		chips->remove_child(chip);
		chip->queue_free();
	}
	if (!shown) {
		for (int i = 0; i < 3; i++) {
			stat_bars[i]->set_value(0.0);
			stat_values[i]->set_text(String::utf8("–"));
		}
		return;
	}
	// Figures straight from the car's simulation.
	const PackedVector2Array curve = shown->get_torque_curve();
	double torque = 0.0, power = 0.0;
	for (const Vector2 &point : curve) {
		torque = Math::max(torque, double(point.y));
		power = Math::max(power, double(point.y * point.x * Math::TAU / 60.0));
	}
	const double hp = power / 745.7, mass = shown->get_mass();
	stat_bars[0]->set_value(Math::clamp(hp / 420.0, 0.05, 1.0) * 100.0);
	stat_bars[1]->set_value(Math::clamp(torque / 650.0, 0.05, 1.0) * 100.0);
	stat_bars[2]->set_value(Math::clamp(mass / 4500.0, 0.05, 1.0) * 100.0);
	stat_values[0]->set_text(vformat("%d hp", int(Math::round(hp))));
	stat_values[1]->set_text(vformat(String::utf8("%d N·m"), int(Math::round(torque))));
	stat_values[2]->set_text(vformat("%d kg", int(Math::round(mass))));
	bool front = false, rear = false;
	for (int i = 0; i < shown->get_child_count(); i++) {
		if (VehicleWheel3D *wheel = Object::cast_to<VehicleWheel3D>(shown->get_child(i))) {
			if (wheel->is_used_as_traction()) {
				(wheel->get_position().z > 0.0 ? front : rear) = true;
			}
		}
	}
	PackedStringArray tags;
	tags.push_back(front && rear ? "AWD" : (front ? "FWD" : "RWD"));
	tags.push_back(vformat("%d-SPEED %s", int(shown->get_gear_ratios().size()), shown->get_automatic_only() ? "AUTO" : "MANUAL"));
	tags.push_back(shown->get_diesel() ? "DIESEL" : "PETROL");
	tags.push_back(vformat("%d SEATS", shown->get_seats()));
	if (shown->get_parking_sensors()) {
		tags.push_back("PARK SENSORS");
	}
	if (!shown->get_power_steering()) {
		tags.push_back("NO POWER STEERING");
	}
	for (const String &tag : tags) {
		Label *chip = memnew(Label);
		chip->set_text(tag);
		chip->add_theme_font_size_override("font_size", 12);
		chip->add_theme_color_override("font_color", MENU_TEXT);
		Ref<StyleBoxFlat> box = flat(Color(1, 1, 1, 0.08), 3, 0);
		box->set_content_margin(SIDE_LEFT, 8);
		box->set_content_margin(SIDE_RIGHT, 8);
		box->set_content_margin(SIDE_TOP, 3);
		box->set_content_margin(SIDE_BOTTOM, 3);
		box->set_skew(Vector2(0.25, 0));
		chip->add_theme_stylebox_override("normal", box);
		chips->add_child(chip);
	}
}

// --- The interface ---------------------------------------------------------------------------

// A racing-game look: slanted (skewed) shapes, an oblique heavy face for titles and buttons.
static Ref<StyleBoxFlat> slant(const Color &p_colour, int p_margin_x = 18, int p_margin_y = 10) {
	Ref<StyleBoxFlat> box = flat(p_colour, 2, 0);
	box->set_skew(Vector2(0.28, 0));
	box->set_content_margin(SIDE_LEFT, p_margin_x);
	box->set_content_margin(SIDE_RIGHT, p_margin_x);
	box->set_content_margin(SIDE_TOP, p_margin_y);
	box->set_content_margin(SIDE_BOTTOM, p_margin_y);
	return box;
}

static Ref<Font> oblique_font(int p_weight, int p_spacing) {
	Ref<SystemFont> base;
	base.instantiate();
	base->set_font_names(PackedStringArray({ "Inter", "Noto Sans", "DejaVu Sans", "sans-serif" }));
	base->set_font_weight(p_weight);
	Ref<FontVariation> face;
	face.instantiate();
	face->set_base_font(base);
	face->set_variation_transform(Transform2D(1.0, 0.0, 0.18, 1.0, 0.0, 0.0));
	face->set_spacing(TextServer::SPACING_GLYPH, p_spacing);
	return face;
}

Button *MainMenu::_menu_button(VBoxContainer *p_parent, const String &p_text, bool p_main) {
	Button *button = memnew(Button);
	button->set_text(p_text.to_upper());
	button->set_text_alignment(HORIZONTAL_ALIGNMENT_LEFT);
	button->set_custom_minimum_size(Vector2(p_main ? 330 : 300, p_main ? 64 : 46));
	button->add_theme_font_override("font", menu_font);
	button->add_theme_font_size_override("font_size", p_main ? 28 : 21);
	if (p_main) {
		button->add_theme_stylebox_override("normal", slant(Color(MENU_ACCENT, 0.92), 24, 12));
		button->add_theme_stylebox_override("hover", slant(Color(1.0, 0.72, 0.32), 24, 12));
		button->add_theme_stylebox_override("pressed", slant(Color(0.9, 0.5, 0.12), 24, 12));
		button->add_theme_stylebox_override("focus", slant(Color(1, 1, 1, 0), 24, 12));
		for (const char *state : { "font_color", "font_hover_color", "font_focus_color", "font_pressed_color" }) {
			button->add_theme_color_override(state, Color(0.06, 0.05, 0.04));
		}
	} else {
		Ref<StyleBoxFlat> hover = slant(Color(MENU_ACCENT, 0.14), 22, 8);
		hover->set_border_width(SIDE_LEFT, 4);
		hover->set_border_color(MENU_ACCENT);
		button->add_theme_stylebox_override("normal", slant(Color(0, 0, 0, 0), 22, 8));
		button->add_theme_stylebox_override("hover", hover);
		button->add_theme_stylebox_override("focus", hover);
		button->add_theme_stylebox_override("pressed", hover);
		button->add_theme_color_override("font_color", Color(MENU_TEXT, 0.82));
		button->add_theme_color_override("font_hover_color", Color(1, 1, 1));
		button->add_theme_color_override("font_focus_color", Color(1, 1, 1));
	}
	p_parent->add_child(button);
	return button;
}

static PanelContainer *side_panel(Control *p_root, double p_width) {
	PanelContainer *panel = memnew(PanelContainer);
	Ref<StyleBoxFlat> box = flat(Color(0.04, 0.042, 0.055, 0.86), 4, 20);
	box->set_border_width(SIDE_TOP, 3);
	box->set_border_color(MENU_ACCENT);
	panel->add_theme_stylebox_override("panel", box);
	// Top right, as tall as its contents.
	panel->set_anchors_preset(Control::PRESET_TOP_RIGHT);
	panel->set_offset(SIDE_LEFT, -p_width - 48);
	panel->set_offset(SIDE_RIGHT, -48);
	panel->set_offset(SIDE_TOP, 56);
	panel->set_offset(SIDE_BOTTOM, 56);
	p_root->add_child(panel);
	return panel;
}

static Label *text_label(Control *p_parent, const String &p_text, int p_size, const Color &p_colour, bool p_wrap = false) {
	Label *label = memnew(Label);
	label->set_text(p_text);
	label->add_theme_font_size_override("font_size", p_size);
	label->add_theme_color_override("font_color", p_colour);
	if (p_wrap) {
		label->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	}
	p_parent->add_child(label);
	return label;
}

static Control *big_panel(Control *p_root, const String &p_title, const Ref<Font> &p_font, VBoxContainer **p_body) {
	// A large panel to the right of the menu, with a slanted title and an accent rule.
	PanelContainer *panel = memnew(PanelContainer);
	Ref<StyleBoxFlat> box = flat(Color(0.04, 0.042, 0.055, 0.9), 4, 24);
	box->set_border_width(SIDE_TOP, 3);
	box->set_border_color(MENU_ACCENT);
	panel->add_theme_stylebox_override("panel", box);
	panel->set_anchors_preset(Control::PRESET_FULL_RECT);
	panel->set_offset(SIDE_LEFT, 560);
	panel->set_offset(SIDE_RIGHT, -48);
	panel->set_offset(SIDE_TOP, 56);
	panel->set_offset(SIDE_BOTTOM, -56);
	p_root->add_child(panel);
	VBoxContainer *wrap = memnew(VBoxContainer);
	wrap->add_theme_constant_override("separation", 12);
	panel->add_child(wrap);
	Label *title = text_label(wrap, p_title.to_upper(), 30, MENU_TEXT);
	title->add_theme_font_override("font", p_font);
	*p_body = wrap;
	return panel;
}

void MainMenu::_build_ui() {
	title_font = oblique_font(800, 4);
	menu_font = oblique_font(700, 2);
	ui = memnew(CanvasLayer);
	add_child(ui);
	Control *root = memnew(Control);
	root->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	root->set_theme(menu_theme());
	root->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	ui->add_child(root);

	// --- Shade: dark at the left (behind the menu) and at the bottom, clear over the car.
	for (int side = 0; side < 2; side++) {
		Ref<Gradient> gradient;
		gradient.instantiate();
		gradient->set_offsets(PackedFloat32Array({ 0.0f, 0.55f, 1.0f }));
		gradient->set_colors(PackedColorArray({ Color(0.02, 0.02, 0.03, side == 0 ? 0.92f : 0.75f), Color(0.02, 0.02, 0.03, side == 0 ? 0.6f : 0.25f), Color(0.02, 0.02, 0.03, 0.0) }));
		Ref<GradientTexture2D> texture;
		texture.instantiate();
		texture->set_gradient(gradient);
		texture->set_width(64);
		texture->set_height(64);
		texture->set_fill_from(side == 0 ? Vector2(0, 0) : Vector2(0, 1));
		texture->set_fill_to(side == 0 ? Vector2(1, 0) : Vector2(0, 0));
		TextureRect *shade = memnew(TextureRect);
		shade->set_texture(texture);
		shade->set_expand_mode(TextureRect::EXPAND_IGNORE_SIZE);
		shade->set_stretch_mode(TextureRect::STRETCH_SCALE);
		shade->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
		if (side == 0) {
			shade->set_anchors_preset(Control::PRESET_LEFT_WIDE);
			shade->set_offset(SIDE_RIGHT, 760);
		} else {
			shade->set_anchors_preset(Control::PRESET_BOTTOM_WIDE);
			shade->set_offset(SIDE_TOP, -300);
		}
		root->add_child(shade);
	}

	// --- Left: the logo and the menu.
	MarginContainer *margin = memnew(MarginContainer);
	margin->set_anchors_preset(Control::PRESET_LEFT_WIDE);
	margin->set_offset(SIDE_RIGHT, 520);
	margin->add_theme_constant_override("margin_left", 72);
	margin->add_theme_constant_override("margin_top", 72);
	margin->add_theme_constant_override("margin_bottom", 56);
	margin->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	root->add_child(margin);
	VBoxContainer *column = memnew(VBoxContainer);
	column->add_theme_constant_override("separation", 2);
	margin->add_child(column);
	ColorRect *bar = memnew(ColorRect);
	bar->set_color(MENU_ACCENT);
	bar->set_custom_minimum_size(Vector2(64, 5));
	bar->set_h_size_flags(Control::SIZE_SHRINK_BEGIN);
	column->add_child(bar);
	Label *line1 = text_label(column, "DRIVING", 64, Color(1, 1, 1));
	line1->add_theme_font_override("font", title_font);
	line1->add_theme_constant_override("line_spacing", -14);
	Label *line2 = text_label(column, "SIMULATOR", 64, MENU_ACCENT);
	line2->add_theme_font_override("font", title_font);
	Label *tagline = text_label(column, String::utf8("REAL ENGINES  ·  REAL ROADS  ·  FROM THE DRIVER'S SEAT"), 13, Color(MENU_TEXT, 0.6));
	tagline->add_theme_font_override("font", menu_font);
	Control *gap = memnew(Control);
	gap->set_custom_minimum_size(Vector2(0, 64));
	column->add_child(gap);
	drive_button = _menu_button(column, String::utf8("Drive"), true);
	drive_button->connect("pressed", callable_mp(this, &MainMenu::drive));
	summary = text_label(column, String(), 14, Color(MENU_TEXT, 0.7), true);
	summary->add_theme_font_override("font", menu_font);
	Control *gap2 = memnew(Control);
	gap2->set_custom_minimum_size(Vector2(0, 26));
	column->add_child(gap2);
	_menu_button(column, "Tutorial")->connect("pressed", callable_mp(this, &MainMenu::tutorial));
	_menu_button(column, "Map")->connect("pressed", callable_mp(this, &MainMenu::_show).bind(int(PAGE_MAP)));
	_menu_button(column, "Settings")->connect("pressed", callable_mp(this, &MainMenu::_show).bind(int(PAGE_SETTINGS)));
	_menu_button(column, "Controls")->connect("pressed", callable_mp(this, &MainMenu::_show).bind(int(PAGE_HELP)));
	_menu_button(column, "Credits")->connect("pressed", callable_mp(this, &MainMenu::_show).bind(int(PAGE_CREDITS)));
	_menu_button(column, "Quit")->connect("pressed", callable_mp(this, &MainMenu::_on_quit));
	Control *spacer = memnew(Control);
	spacer->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	column->add_child(spacer);
	// The key hints along the bottom, like a console game.
	HBoxContainer *keys = memnew(HBoxContainer);
	keys->add_theme_constant_override("separation", 18);
	column->add_child(keys);
	for (const char *pair : { "ENTER|Drive", "<  >|Car", "ESC|Back" }) {
		const String text = pair;
		HBoxContainer *item = memnew(HBoxContainer);
		item->add_theme_constant_override("separation", 6);
		keys->add_child(item);
		Label *cap = text_label(item, text.get_slice("|", 0), 12, Color(0.06, 0.05, 0.04));
		cap->add_theme_stylebox_override("normal", slant(Color(1, 1, 1, 0.85), 6, 1));
		text_label(item, text.get_slice("|", 1), 13, Color(MENU_TEXT, 0.75));
	}

	// --- The car carousel, bottom right: < name >, the figures as bars, features as chips.
	PanelContainer *card = memnew(PanelContainer);
	card->add_theme_stylebox_override("panel", flat(Color(0, 0, 0, 0), 0, 0));
	card->set_anchors_preset(Control::PRESET_BOTTOM_RIGHT);
	card->set_offset(SIDE_LEFT, -700);
	card->set_offset(SIDE_RIGHT, -56);
	card->set_offset(SIDE_TOP, -250);
	card->set_offset(SIDE_BOTTOM, -48);
	root->add_child(card);
	spec_card = card;
	VBoxContainer *specs = memnew(VBoxContainer);
	specs->add_theme_constant_override("separation", 6);
	card->add_child(specs);
	HBoxContainer *heading = memnew(HBoxContainer);
	heading->add_theme_constant_override("separation", 12);
	specs->add_child(heading);
	auto arrow = [&](const String &p_text, int p_step) {
		Button *b = memnew(Button);
		b->set_text(p_text);
		b->set_custom_minimum_size(Vector2(44, 44));
		b->add_theme_font_override("font", menu_font);
		b->add_theme_font_size_override("font_size", 22);
		b->add_theme_stylebox_override("normal", slant(Color(1, 1, 1, 0.1), 10, 4));
		b->add_theme_stylebox_override("hover", slant(Color(MENU_ACCENT, 0.9), 10, 4));
		b->add_theme_stylebox_override("pressed", slant(MENU_ACCENT, 10, 4));
		b->add_theme_color_override("font_hover_color", Color(0.06, 0.05, 0.04));
		b->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
		b->connect("pressed", callable_mp(this, &MainMenu::_step_car).bind(p_step));
		return b;
	};
	heading->add_child(arrow("<", -1));
	VBoxContainer *names = memnew(VBoxContainer);
	names->add_theme_constant_override("separation", -2);
	names->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	heading->add_child(names);
	spec_counter = text_label(names, String(), 12, MENU_ACCENT);
	spec_counter->add_theme_font_override("font", menu_font);
	spec_title = text_label(names, String(), 30, Color(1, 1, 1));
	spec_title->add_theme_font_override("font", title_font);
	spec_title->set_clip_text(true);
	spec_subtitle = text_label(names, String(), 14, Color(MENU_TEXT, 0.75));
	spec_subtitle->add_theme_font_override("font", menu_font);
	heading->add_child(arrow(">", 1));
	const char *stat_names[3] = { "POWER", "TORQUE", "WEIGHT" };
	for (int i = 0; i < 3; i++) {
		HBoxContainer *row = memnew(HBoxContainer);
		row->add_theme_constant_override("separation", 12);
		specs->add_child(row);
		Label *label = text_label(row, stat_names[i], 12, Color(MENU_TEXT, 0.65));
		label->add_theme_font_override("font", menu_font);
		label->set_custom_minimum_size(Vector2(76, 0));
		stat_bars[i] = memnew(ProgressBar);
		stat_bars[i]->set_show_percentage(false);
		stat_bars[i]->set_custom_minimum_size(Vector2(0, 8));
		stat_bars[i]->set_h_size_flags(Control::SIZE_EXPAND_FILL);
		stat_bars[i]->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
		stat_bars[i]->add_theme_stylebox_override("background", slant(Color(1, 1, 1, 0.1), 0, 0));
		stat_bars[i]->add_theme_stylebox_override("fill", slant(MENU_ACCENT, 0, 0));
		row->add_child(stat_bars[i]);
		stat_values[i] = text_label(row, String(), 14, Color(1, 1, 1));
		stat_values[i]->add_theme_font_override("font", menu_font);
		stat_values[i]->set_custom_minimum_size(Vector2(96, 0));
		stat_values[i]->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	}
	HFlowContainer *flow = memnew(HFlowContainer);
	flow->add_theme_constant_override("h_separation", 8);
	flow->add_theme_constant_override("v_separation", 6);
	specs->add_child(flow);
	chips = flow;
	car_loading = text_label(root, String::utf8("LOADING THE CAR…"), 14, Color(MENU_TEXT, 0.8));
	car_loading->add_theme_font_override("font", menu_font);
	car_loading->set_anchors_preset(Control::PRESET_CENTER);
	car_loading->set_visible(false);

	// --- Map: every map, as slanted cards.
	{
		PanelContainer *panel = side_panel(root, 480);
		map_page = panel;
		VBoxContainer *list = memnew(VBoxContainer);
		list->add_theme_constant_override("separation", 10);
		panel->add_child(list);
		Label *heading_label = text_label(list, "CHOOSE A MAP", 24, Color(1, 1, 1));
		heading_label->add_theme_font_override("font", title_font);
		for (int i = 0; i < maps.size(); i++) {
			Button *button = memnew(Button);
			button->set_toggle_mode(true);
			button->set_custom_minimum_size(Vector2(0, 88));
			Ref<StyleBoxFlat> normal = slant(Color(1, 1, 1, 0.05), 16, 10);
			Ref<StyleBoxFlat> hover = slant(Color(1, 1, 1, 0.1), 16, 10);
			Ref<StyleBoxFlat> selected = slant(Color(MENU_ACCENT, 0.22), 16, 10);
			selected->set_border_width(SIDE_LEFT, 4);
			selected->set_border_color(MENU_ACCENT);
			button->add_theme_stylebox_override("normal", normal);
			button->add_theme_stylebox_override("hover", hover);
			button->add_theme_stylebox_override("pressed", selected);
			button->add_theme_stylebox_override("hover_pressed", selected);
			button->connect("pressed", callable_mp(this, &MainMenu::select_map).bind(i));
			list->add_child(button);
			MarginContainer *inner = memnew(MarginContainer);
			inner->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
			inner->add_theme_constant_override("margin_left", 22);
			inner->add_theme_constant_override("margin_right", 14);
			inner->add_theme_constant_override("margin_top", 10);
			inner->add_theme_constant_override("margin_bottom", 10);
			inner->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
			button->add_child(inner);
			VBoxContainer *text = memnew(VBoxContainer);
			text->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
			inner->add_child(text);
			String name = i < map_names.size() ? map_names[i] : maps[i];
			Label *title = text_label(text, (name.find(" (") > 0 ? name.substr(0, name.find(" (")) : name).to_upper(), 19, MENU_TEXT);
			title->add_theme_font_override("font", menu_font);
			title->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
			Label *about = text_label(text, i < map_descriptions.size() ? map_descriptions[i] : String(), 13, MENU_DIM, true);
			about->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
			map_buttons.push_back(button);
		}
	}
	// --- Settings: graphics and sound.
	{
		VBoxContainer *wrap = nullptr;
		settings_page = big_panel(root, "Settings", title_font, &wrap);
		TabContainer *tabs = memnew(TabContainer);
		tabs->set_v_size_flags(Control::SIZE_EXPAND_FILL);
		wrap->add_child(tabs);
		ScrollContainer *graphics_scroll = memnew(ScrollContainer);
		graphics_scroll->set_name("Graphics");
		graphics_scroll->set_horizontal_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
		tabs->add_child(graphics_scroll);
		graphics_page = memnew(GraphicsPage);
		graphics_page->set_h_size_flags(Control::SIZE_EXPAND_FILL);
		graphics_scroll->add_child(graphics_page);
		VBoxContainer *sound = memnew(VBoxContainer);
		sound->set_name("Sound");
		sound->add_theme_constant_override("separation", 6);
		tabs->add_child(sound);
		for (const char *bus : { "Master", "Engine", "Effects", "Music" }) {
			PanelContainer *row_card = memnew(PanelContainer);
			row_card->add_theme_stylebox_override("panel", flat(Color(1, 1, 1, 0.035), 4, 7));
			sound->add_child(row_card);
			HBoxContainer *row = memnew(HBoxContainer);
			row->add_theme_constant_override("separation", 12);
			row_card->add_child(row);
			Label *label = text_label(row, String(bus), 16, MENU_TEXT);
			label->set_custom_minimum_size(Vector2(230, 0));
			HSlider *slider = memnew(HSlider);
			slider->set_min(0);
			slider->set_max(100);
			slider->set_step(5);
			slider->set_value_no_signal(audio_buses::get_volume(bus) * 100.0);
			slider->set_h_size_flags(Control::SIZE_EXPAND_FILL);
			slider->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
			slider->connect("value_changed", callable_mp(this, &MainMenu::_on_volume).bind(String(bus)));
			row->add_child(slider);
		}
	}
	// --- Controls: what every key does (from the input map).
	{
		VBoxContainer *wrap = nullptr;
		help_page = big_panel(root, "Controls", title_font, &wrap);
		ScrollContainer *scroll = memnew(ScrollContainer);
		scroll->set_horizontal_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
		scroll->set_v_size_flags(Control::SIZE_EXPAND_FILL);
		wrap->add_child(scroll);
		VBoxContainer *list = memnew(VBoxContainer);
		list->set_h_size_flags(Control::SIZE_EXPAND_FILL);
		list->add_theme_constant_override("separation", 6);
		scroll->add_child(list);
		controls_help::build(list);
	}
	// --- A newer version on GitHub (hidden until the check finds one).
	{
		PanelContainer *panel = memnew(PanelContainer);
		Ref<StyleBoxFlat> box = flat(Color(0.04, 0.042, 0.055, 0.92), 4, 12);
		box->set_border_width(SIDE_LEFT, 4);
		box->set_border_color(MENU_ACCENT);
		panel->add_theme_stylebox_override("panel", box);
		panel->set_anchors_preset(Control::PRESET_TOP_RIGHT);
		panel->set_offset(SIDE_LEFT, -520);
		panel->set_offset(SIDE_RIGHT, -48);
		panel->set_offset(SIDE_TOP, 8);
		panel->set_offset(SIDE_BOTTOM, 48);
		panel->set_h_grow_direction(Control::GROW_DIRECTION_BEGIN);
		root->add_child(panel);
		HBoxContainer *row = memnew(HBoxContainer);
		row->add_theme_constant_override("separation", 14);
		panel->add_child(row);
		update_label = text_label(row, String(), 16, MENU_TEXT);
		update_label->set_h_size_flags(Control::SIZE_EXPAND_FILL);
		update_label->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
		Button *get = memnew(Button);
		get->set_text(String::utf8("DOWNLOAD"));
		get->add_theme_font_override("font", menu_font);
		get->add_theme_font_size_override("font_size", 16);
		get->add_theme_stylebox_override("normal", slant(Color(MENU_ACCENT, 0.92), 16, 6));
		get->add_theme_stylebox_override("hover", slant(Color(1.0, 0.72, 0.32), 16, 6));
		get->add_theme_stylebox_override("focus", slant(Color(1.0, 0.72, 0.32), 16, 6));
		for (const char *state : { "font_color", "font_hover_color", "font_focus_color", "font_pressed_color" }) {
			get->add_theme_color_override(state, Color(0.06, 0.05, 0.04));
		}
		get->connect("pressed", callable_mp(this, &MainMenu::_open_release));
		update_button = get;
		row->add_child(get);
		panel->set_visible(false);
		update_banner = panel;
	}
	// --- Credits & licences.
	{
		VBoxContainer *wrap = nullptr;
		credits_page = big_panel(root, "Credits", title_font, &wrap);
		ScrollContainer *scroll = memnew(ScrollContainer);
		scroll->set_horizontal_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
		scroll->set_v_size_flags(Control::SIZE_EXPAND_FILL);
		wrap->add_child(scroll);
		VBoxContainer *list = memnew(VBoxContainer);
		list->set_h_size_flags(Control::SIZE_EXPAND_FILL);
		list->add_theme_constant_override("separation", 4);
		scroll->add_child(list);
		const auto heading = [&](const char *p_text) {
			Control *gap = memnew(Control);
			gap->set_custom_minimum_size(Vector2(0, 8));
			list->add_child(gap);
			Label *h = text_label(list, String::utf8(p_text), 15, MENU_ACCENT);
			h->add_theme_font_override("font", menu_font);
		};
		const auto line = [&](const char *p_text) {
			text_label(list, String::utf8(p_text), 14, Color(MENU_TEXT, 0.85), true);
		};
		heading("DRIVING SIMULATOR");
		line("Created by malloc  ·  Discord: mallloc");
		line("A free, non-commercial project made to share the real driving experience.");
		heading("ENGINE");
		line("Godot Engine 4.7 (godotengine.org), MIT License. Copyright (c) 2014-present Godot Engine contributors, (c) 2007-2014 Juan Linietsky, Ariel Manzur.");
		line("godot-cpp (GDExtension C++ bindings), MIT License.");
		heading("CARS AND MODELS (Sketchfab)");
		line("Toyota Corolla Levin AE92 GT APEX Kouki by Nix_Dektara, CC BY 4.0.");
		line("Mitsubishi Fuso Rosa by Jean-llace cars, CC BY 4.0.");
		line("Truck Wheels by HGowl, CC BY 4.0.");
		line("Car Radio by Nohal, CC BY-SA 4.0.");
		line("Some Mercedes...? (the 1982 Station Wagon) by Barbo, CC BY 4.0.");
		line("2002 Mercedes-Benz E320 W210 4Matic by Ddiaz Design, CC BY-NC-SA 4.0 (non-commercial).");
		line("2024 Toyota Land Cruiser 250 First Edition by Ddiaz Design, CC BY-NC-SA 4.0 (non-commercial).");
		line("Mercedes E Class W212 by Peter_D, CC BY 4.0.");
		line("2022 Volkswagen Saveiro 1.6 Robust by Ddiaz Design, CC BY-NC-SA 4.0 (non-commercial).");
		line("Driver character by its Sketchfab author, CC BY 4.0.");
		heading("SOUNDS (Freesound, CC0)");
		line("producerdan, RichieMcMullen, microman502, audible-edge, rockittt, mrmccormack, vacuumfan7072, Audy_Leonard, erik90, chungus43A, Mihacappy, 13FPanska_Sychra_Petr, Disasteradio, cheesepuff.");
		heading("MUSIC");
		line("Menu: \"Cool Hip Hop Loop\" by sergequadrado (Pixabay Content License).");
		line("Radio: Hussin Aldeek (حسين الديك) \"لما بضمك\"; Nancy Ajram (نانسي عجرم) \"Betfakar Fi Eih\"; Nassif Zeytoun & Abu Wardeh \"Kazdoura\"; Ragheb Alama (راغب علامة) \"Trekni Lahali\"; Childish Gambino \"Heartbeat\"; Lana Del Rey \"Off To The Races\"; علي محمد فاضل \"حب علي\"; Bassam Shams (المنشد بسام شمص) \"دعي قلبي\". All rights belong to the artists and their labels.");
		heading("LICENCES");
		line("The game's own code is under the MIT License. The models keep their own licences above: CC BY needs credit, CC BY-SA and CC BY-NC-SA changes must keep the same licence, and NC models may not be used commercially, so this game is free and not for sale.");
		line("Car makes and model names belong to their owners. This game is not affiliated with or endorsed by any car maker.");
		line("Full texts: creativecommons.org/licenses  ·  opensource.org/license/mit");
	}
	// --- First time: the tutorial before anything else.
	if (!Tutorial::is_done()) {
		PanelContainer *cover = memnew(PanelContainer);
		cover->add_theme_stylebox_override("panel", flat(Color(0.02, 0.022, 0.03, 0.8), 0, 0));
		cover->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
		root->add_child(cover);
		welcome = cover;
		CenterContainer *centre = memnew(CenterContainer);
		cover->add_child(centre);
		PanelContainer *card_box = memnew(PanelContainer);
		Ref<StyleBoxFlat> style = flat(Color(0.05, 0.052, 0.065, 0.97), 4, 34);
		style->set_border_width(SIDE_TOP, 4);
		style->set_border_color(MENU_ACCENT);
		card_box->add_theme_stylebox_override("panel", style);
		card_box->set_custom_minimum_size(Vector2(640, 0));
		centre->add_child(card_box);
		VBoxContainer *box = memnew(VBoxContainer);
		box->add_theme_constant_override("separation", 14);
		card_box->add_child(box);
		Label *hello = text_label(box, "WELCOME", 40, Color(1, 1, 1));
		hello->add_theme_font_override("font", title_font);
		text_label(box, String::utf8("Before your first drive, the tutorial takes you through the Land Cruiser 250: the key, the selector, the pedals, steering, indicators, lights, wipers, mirrors, reversing with the camera, the radio and the views. About five minutes; you can skip any step."), 16, MENU_TEXT, true);
		Button *go = memnew(Button);
		go->set_text(String::utf8("START THE TUTORIAL"));
		go->add_theme_font_override("font", menu_font);
		go->add_theme_font_size_override("font_size", 24);
		go->set_custom_minimum_size(Vector2(0, 60));
		go->add_theme_stylebox_override("normal", slant(Color(MENU_ACCENT, 0.92), 24, 12));
		go->add_theme_stylebox_override("hover", slant(Color(1.0, 0.72, 0.32), 24, 12));
		go->add_theme_stylebox_override("focus", slant(Color(1.0, 0.72, 0.32), 24, 12));
		for (const char *state : { "font_color", "font_hover_color", "font_focus_color", "font_pressed_color" }) {
			go->add_theme_color_override(state, Color(0.06, 0.05, 0.04));
		}
		go->connect("pressed", callable_mp(this, &MainMenu::tutorial));
		box->add_child(go);
		welcome_button = go;
	}

	// --- The tutorial's course: an automatic (the Land Cruiser) or a manual (the Saveiro).
	{
		PanelContainer *cover = memnew(PanelContainer);
		cover->add_theme_stylebox_override("panel", flat(Color(0.02, 0.022, 0.03, 0.88), 0, 0));
		cover->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
		root->add_child(cover);
		course_choice = cover;
		CenterContainer *centre = memnew(CenterContainer);
		cover->add_child(centre);
		PanelContainer *card_box = memnew(PanelContainer);
		Ref<StyleBoxFlat> style = flat(Color(0.05, 0.052, 0.065, 0.97), 4, 34);
		style->set_border_width(SIDE_TOP, 4);
		style->set_border_color(MENU_ACCENT);
		card_box->add_theme_stylebox_override("panel", style);
		card_box->set_custom_minimum_size(Vector2(700, 0));
		centre->add_child(card_box);
		VBoxContainer *box = memnew(VBoxContainer);
		box->add_theme_constant_override("separation", 14);
		card_box->add_child(box);
		Label *title = text_label(box, "WHICH GEARBOX?", 38, Color(1, 1, 1));
		title->add_theme_font_override("font", title_font);
		text_label(box, String::utf8("Learn to drive the car you will drive in real life."), 17, MENU_TEXT, true);
		const auto choice = [&](const String &p_title, const String &p_text, bool p_manual) {
			Button *button = memnew(Button);
			button->set_text(p_title + String("\n") + p_text);
			button->set_text_alignment(HORIZONTAL_ALIGNMENT_LEFT);
			button->add_theme_font_override("font", menu_font);
			button->add_theme_font_size_override("font_size", 20);
			button->set_custom_minimum_size(Vector2(0, 84));
			button->add_theme_stylebox_override("normal", slant(Color(1, 1, 1, 0.06), 28, 12));
			button->add_theme_stylebox_override("hover", slant(Color(MENU_ACCENT, 0.92), 28, 12));
			button->add_theme_stylebox_override("focus", slant(Color(MENU_ACCENT, 0.92), 28, 12));
			button->add_theme_color_override("font_color", MENU_TEXT);
			for (const char *state : { "font_hover_color", "font_focus_color", "font_pressed_color" }) {
				button->add_theme_color_override(state, Color(0.06, 0.05, 0.04));
			}
			button->connect("pressed", callable_mp(this, &MainMenu::start_tutorial).bind(p_manual));
			box->add_child(button);
			return button;
		};
		course_button = choice(String::utf8("AUTOMATIC  ·  Toyota Land Cruiser 250"), String::utf8("Two pedals: the selector, driving, braking, every control."), false);
		choice(String::utf8("MANUAL  ·  Volkswagen Saveiro"), String::utf8("Clutch and gears: pulling away, changing gear, stopping, reversing, every control."), true);
		text_label(box, String::utf8("Esc: back"), 13, MENU_DIM);
		cover->set_visible(false);
	}

	// --- First launch: what this game is and who made it, before the tutorial.
	if (!bool(settings::load("about", "seen", false))) {
		PanelContainer *cover = memnew(PanelContainer);
		cover->add_theme_stylebox_override("panel", flat(Color(0.02, 0.022, 0.03, 0.88), 0, 0));
		cover->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
		root->add_child(cover);
		about = cover;
		CenterContainer *centre = memnew(CenterContainer);
		cover->add_child(centre);
		PanelContainer *card_box = memnew(PanelContainer);
		Ref<StyleBoxFlat> style = flat(Color(0.05, 0.052, 0.065, 0.97), 4, 36);
		style->set_border_width(SIDE_TOP, 4);
		style->set_border_color(MENU_ACCENT);
		card_box->add_theme_stylebox_override("panel", style);
		card_box->set_custom_minimum_size(Vector2(680, 0));
		centre->add_child(card_box);
		VBoxContainer *box = memnew(VBoxContainer);
		box->add_theme_constant_override("separation", 14);
		card_box->add_child(box);
		Label *title = text_label(box, "DRIVING SIMULATOR", 42, Color(1, 1, 1));
		title->add_theme_font_override("font", title_font);
		text_label(box, String::utf8("The goal of this game is to simulate the real driving experience: real clutch, gears and engine behaviour, real mirrors, faults like a weak battery, overheating or a puncture, and the mistakes a driving examiner would mark you down for."), 17, MENU_TEXT, true);
		text_label(box, String::utf8("Drive like you would in real life. Every mistake costs points, and clean driving earns them."), 17, Color(MENU_TEXT, 0.8), true);
		Label *by = text_label(box, String::utf8("Created by malloc  ·  Discord: mallloc"), 18, MENU_ACCENT);
		by->add_theme_font_override("font", menu_font);
		Button *go = memnew(Button);
		go->set_text(String::utf8("CONTINUE"));
		go->add_theme_font_override("font", menu_font);
		go->add_theme_font_size_override("font_size", 24);
		go->set_custom_minimum_size(Vector2(0, 60));
		go->add_theme_stylebox_override("normal", slant(Color(MENU_ACCENT, 0.92), 24, 12));
		go->add_theme_stylebox_override("hover", slant(Color(1.0, 0.72, 0.32), 24, 12));
		go->add_theme_stylebox_override("focus", slant(Color(1.0, 0.72, 0.32), 24, 12));
		for (const char *state : { "font_color", "font_hover_color", "font_focus_color", "font_pressed_color" }) {
			go->add_theme_color_override(state, Color(0.06, 0.05, 0.04));
		}
		go->connect("pressed", callable_mp(this, &MainMenu::_close_about));
		box->add_child(go);
		about_button = go;
		if (welcome) {
			welcome->set_visible(false); // after this card
		}
	}

	// --- Loading: the map's and the car's names over a dark screen, a slanted bar.
	{
		PanelContainer *cover = memnew(PanelContainer);
		cover->add_theme_stylebox_override("panel", flat(Color(0.02, 0.022, 0.03, 1.0), 0, 0));
		cover->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
		root->add_child(cover);
		loading = cover;
		VBoxContainer *box = memnew(VBoxContainer);
		box->set_alignment(BoxContainer::ALIGNMENT_CENTER);
		box->add_theme_constant_override("separation", 16);
		cover->add_child(box);
		loading_label = text_label(box, String(), 34, Color(1, 1, 1));
		loading_label->add_theme_font_override("font", title_font);
		loading_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
		loading_bar = memnew(ProgressBar);
		loading_bar->set_custom_minimum_size(Vector2(560, 10));
		loading_bar->set_h_size_flags(Control::SIZE_SHRINK_CENTER);
		loading_bar->set_show_percentage(false);
		loading_bar->add_theme_stylebox_override("background", slant(Color(1, 1, 1, 0.08), 0, 0));
		loading_bar->add_theme_stylebox_override("fill", slant(MENU_ACCENT, 0, 0));
		box->add_child(loading_bar);
		loading_hint = text_label(box, String(), 18, Color(MENU_TEXT, 0.85));
		loading_hint->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
		loading_hint->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
		loading_hint->set_custom_minimum_size(Vector2(720, 0));
		loading_hint->set_h_size_flags(Control::SIZE_SHRINK_CENTER);
		cover->set_visible(false);
	}

	for (int i = 0; i < int(map_buttons.size()); i++) {
		map_buttons[i]->set_pressed_no_signal(i == map);
	}
	_update_summary();
}

void MainMenu::_show(int p_page) {
	page = p_page;
	map_page->set_visible(page == PAGE_MAP);
	settings_page->set_visible(page == PAGE_SETTINGS);
	help_page->set_visible(page == PAGE_HELP);
	credits_page->set_visible(page == PAGE_CREDITS);
	spec_card->set_visible(page == PAGE_HOME);
	if (page == PAGE_SETTINGS && graphics_page) {
		graphics_page->refresh();
	}
	if (about_button) {
		about_button->grab_focus();
	} else if (welcome_button) {
		welcome_button->grab_focus();
	} else if (page == PAGE_HOME && drive_button) {
		drive_button->grab_focus();
	}
}

void MainMenu::_close_about() {
	settings::save("about", "seen", true);
	about->queue_free();
	about = nullptr;
	about_button = nullptr;
	if (welcome) {
		welcome->set_visible(true);
	}
	_show(page);
}

void MainMenu::_on_volume(double p_value, const String &p_bus) {
	audio_buses::set_volume(p_bus, p_value / 100.0);
}

void MainMenu::_check_for_update() {
	HTTPRequest *request = memnew(HTTPRequest);
	request->set_timeout(8.0);
	add_child(request);
	request->connect("request_completed", callable_mp(this, &MainMenu::_on_release_checked));
	const PackedStringArray headers({ "User-Agent: DrivingSimulator", "Accept: application/vnd.github+json" });
	if (request->request(LATEST_RELEASE, headers) != OK) {
		request->queue_free();
	}
}

void MainMenu::_on_release_checked(int p_result, int p_code, const PackedStringArray &p_headers, const PackedByteArray &p_body) {
	// Offline, rate-limited or no release yet: say nothing.
	if (p_result != HTTPRequest::RESULT_SUCCESS || p_code != 200 || !update_banner) {
		return;
	}
	const Dictionary release = JSON::parse_string(p_body.get_string_from_utf8());
	const String latest = release.get("tag_name", String());
	const String current = ProjectSettings::get_singleton()->get_setting("application/config/version", "0");
	if (latest.is_empty() || !newer_version(latest, current)) {
		return;
	}
	release_url = release.get("html_url", String(RELEASES_PAGE));
	if (!release_url.begins_with("https://github.com/")) {
		release_url = RELEASES_PAGE; // only ever open the project's own page
	}
	latest_version = latest;
	// On Windows the release's installer updates the game in place.
	if (OS::get_singleton()->get_name() == "Windows") {
		const Array assets = release.get("assets", Array());
		for (int i = 0; i < assets.size(); i++) {
			const Dictionary asset = assets[i];
			const String name = asset.get("name", String());
			const String url = asset.get("browser_download_url", String());
			if (name.ends_with(".exe") && name.contains("Setup") && url.begins_with(String(RELEASES_PAGE).get_base_dir())) {
				installer_url = url;
			}
		}
	}
	update_label->set_text(vformat(String::utf8("New version %s available (you have v%s)"), latest, current));
	if (update_button) {
		update_button->set_text(installer_url.is_empty() ? String::utf8("DOWNLOAD") : String::utf8("UPDATE"));
	}
	update_banner->set_visible(true);
}

void MainMenu::_open_release() {
	if (installer_url.is_empty()) {
		OS::get_singleton()->shell_open(release_url.is_empty() ? String(RELEASES_PAGE) : release_url);
		return;
	}
	if (installer_download) {
		return; // already downloading
	}
	DirAccess::make_dir_recursive_absolute("user://update");
	installer_download = memnew(HTTPRequest);
	installer_download->set_use_threads(true);
	installer_download->set_download_file("user://update/DrivingSimulator-Setup.exe");
	add_child(installer_download);
	installer_download->connect("request_completed", callable_mp(this, &MainMenu::_on_installer_downloaded));
	if (installer_download->request(installer_url, PackedStringArray({ "User-Agent: DrivingSimulator" })) != OK) {
		installer_download->queue_free();
		installer_download = nullptr;
		OS::get_singleton()->shell_open(release_url);
		return;
	}
	update_button->set_disabled(true);
	update_label->set_text(vformat(String::utf8("Downloading %s…"), latest_version));
}

void MainMenu::_on_installer_downloaded(int p_result, int p_code, const PackedStringArray &p_headers, const PackedByteArray &p_body) {
	const String file = "user://update/DrivingSimulator-Setup.exe";
	if (p_result != HTTPRequest::RESULT_SUCCESS || p_code != 200 || !FileAccess::file_exists(file)) {
		// Couldn't download: the release page instead.
		update_label->set_text(String::utf8("The download failed: opening the download page."));
		OS::get_singleton()->shell_open(release_url);
		installer_download->queue_free();
		installer_download = nullptr;
		update_button->set_disabled(false);
		return;
	}
	// The installer replaces this version and starts the new one: close to let it.
	update_label->set_text(String::utf8("Installing the update…"));
	const String path = ProjectSettings::get_singleton()->globalize_path(file);
	if (OS::get_singleton()->create_process(path, PackedStringArray({ "/S", "/UPDATE" })) < 0) {
		OS::get_singleton()->shell_open(release_url);
		return;
	}
	get_tree()->quit();
}

void MainMenu::_clear_old_update() {
	// The installer from the last update, once it has done its job.
	const String file = "user://update/DrivingSimulator-Setup.exe";
	if (FileAccess::file_exists(file)) {
		DirAccess::remove_absolute(file);
	}
}

void MainMenu::_on_quit() {
	get_tree()->quit();
}

void MainMenu::_unhandled_input(const Ref<InputEvent> &p_event) {
	if (course_choice && course_choice->is_visible()) {
		if (p_event->is_action_pressed("ui_cancel") || p_event->is_action_pressed("pause_menu")) {
			course_choice->set_visible(false);
			_show(page);
			get_viewport()->set_input_as_handled();
		}
		return;
	}
	if (welcome || about) {
		return; // the tutorial first
	}
	if (page == PAGE_HOME && loading_map.is_empty()) {
		if (p_event->is_action_pressed("ui_left", true)) {
			_step_car(-1);
			get_viewport()->set_input_as_handled();
			return;
		}
		if (p_event->is_action_pressed("ui_right", true)) {
			_step_car(1);
			get_viewport()->set_input_as_handled();
			return;
		}
	}
	if (p_event->is_action_pressed("ui_cancel") || p_event->is_action_pressed("pause_menu")) {
		if (page != PAGE_HOME) {
			_show(PAGE_HOME);
			get_viewport()->set_input_as_handled();
		}
	}
}

void MainMenu::_bind_methods() {
	ClassDB::bind_method(D_METHOD("drive"), &MainMenu::drive);
	ClassDB::bind_method(D_METHOD("tutorial"), &MainMenu::tutorial);
	ClassDB::bind_method(D_METHOD("start_tutorial", "manual"), &MainMenu::start_tutorial);
	ClassDB::bind_method(D_METHOD("select_car", "index"), &MainMenu::select_car);
	ClassDB::bind_method(D_METHOD("select_map", "index"), &MainMenu::select_map);
	ClassDB::bind_method(D_METHOD("set_car_scenes", "paths"), &MainMenu::set_car_scenes);
	ClassDB::bind_method(D_METHOD("get_car_scenes"), &MainMenu::get_car_scenes);
	ClassDB::bind_method(D_METHOD("set_car_names", "names"), &MainMenu::set_car_names);
	ClassDB::bind_method(D_METHOD("get_car_names"), &MainMenu::get_car_names);
	ClassDB::bind_method(D_METHOD("set_maps", "maps"), &MainMenu::set_maps);
	ClassDB::bind_method(D_METHOD("get_maps"), &MainMenu::get_maps);
	ClassDB::bind_method(D_METHOD("set_map_names", "names"), &MainMenu::set_map_names);
	ClassDB::bind_method(D_METHOD("get_map_names"), &MainMenu::get_map_names);
	ClassDB::bind_method(D_METHOD("set_map_descriptions", "descriptions"), &MainMenu::set_map_descriptions);
	ClassDB::bind_method(D_METHOD("get_map_descriptions"), &MainMenu::get_map_descriptions);
	ClassDB::bind_method(D_METHOD("set_music", "path"), &MainMenu::set_music);
	ClassDB::bind_method(D_METHOD("get_music"), &MainMenu::get_music);
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "car_scenes", PROPERTY_HINT_TYPE_STRING, String::num_int64(Variant::STRING) + "/" + String::num_int64(PROPERTY_HINT_FILE) + ":*.tscn"), "set_car_scenes", "get_car_scenes");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "car_names"), "set_car_names", "get_car_names");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "maps"), "set_maps", "get_maps");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "map_names"), "set_map_names", "get_map_names");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "map_descriptions"), "set_map_descriptions", "get_map_descriptions");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "music", PROPERTY_HINT_FILE, "*.mp3,*.ogg,*.wav"), "set_music", "get_music");
}
