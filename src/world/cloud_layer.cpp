#include "world/cloud_layer.h"

#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/plane_mesh.hpp>
#include <godot_cpp/classes/shader.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/core/math.hpp>

using namespace godot;

namespace {
const char *CLOUD_SHADER = R"(
shader_type spatial;
render_mode unshaded, cull_disabled, depth_draw_never, shadows_disabled, fog_disabled;
uniform vec3 tint = vec3(1.0);
uniform vec3 shadow = vec3(0.62, 0.66, 0.74);
uniform float coverage = 0.5;
uniform vec2 wind = vec2(6.0, 2.0);
varying vec3 world_position;
// A hash without sin(): stays precise at large coordinates (sin-based ones turn blocky).
float hash(vec2 p) {
	vec3 p3 = fract(vec3(p.xyx) * 0.1031);
	p3 += dot(p3, p3.yzx + 33.33);
	return fract((p3.x + p3.y) * p3.z);
}
float noise(vec2 p) {
	vec2 i = floor(p);
	vec2 f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	return mix(mix(hash(i), hash(i + vec2(1.0, 0.0)), f.x), mix(hash(i + vec2(0.0, 1.0)), hash(i + vec2(1.0, 1.0)), f.x), f.y);
}
float fbm(vec2 p) {
	float v = 0.0;
	float a = 0.5;
	for (int i = 0; i < 6; i++) {
		v += a * noise(p);
		p = p * 2.03 + vec2(1.7, 9.2);
		a *= 0.5;
	}
	return v;
}
void vertex() {
	world_position = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
}
void fragment() {
	vec2 p = (world_position.xz + wind * TIME) * 0.00075 + vec2(31.7, 12.3);
	float n = fbm(p);
	float cloud = smoothstep(coverage, coverage + 0.22, n);
	// Thicker parts are darker underneath.
	float thick = smoothstep(coverage + 0.05, coverage + 0.4, fbm(p * 1.6 + vec2(4.0, 1.0)));
	float edge = 1.0 - smoothstep(0.35, 0.5, length(UV - vec2(0.5)));
	ALBEDO = tint * mix(vec3(1.0), shadow, thick * 0.8);
	ALPHA = cloud * edge * 0.92;
}
)";
} // namespace

void CloudLayer::_ready() {
	add_to_group("clouds");
	Ref<Shader> shader;
	shader.instantiate();
	shader->set_code(CLOUD_SHADER);
	material.instantiate();
	material->set_shader(shader);
	material->set_shader_parameter("coverage", coverage);
	Ref<PlaneMesh> mesh;
	mesh.instantiate();
	mesh->set_size(Vector2(16000.0, 16000.0));
	mesh->set_subdivide_width(1);
	mesh->set_subdivide_depth(1);
	plane = memnew(MeshInstance3D);
	plane->set_name("Clouds");
	plane->set_mesh(mesh);
	plane->set_material_override(material);
	plane->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	add_child(plane);
}

void CloudLayer::set_coverage(double p_value) {
	coverage = p_value;
	set_overcast(overcast);
}

void CloudLayer::set_overcast(double p_value) {
	overcast = Math::clamp(p_value, 0.0, 1.0);
	if (material.is_valid()) {
		material->set_shader_parameter("coverage", Math::lerp(coverage, -0.1, overcast));
		const double grey = Math::lerp(1.0, 0.55, overcast);
		material->set_shader_parameter("tint", Vector3(grey, grey, grey * 1.02));
		material->set_shader_parameter("shadow", Vector3(0.62, 0.66, 0.74) * Math::lerp(1.0, 0.7, overcast));
	}
}

void CloudLayer::_process(double p_delta) {
	if (!plane) {
		return;
	}
	if (Camera3D *camera = get_viewport()->get_camera_3d()) {
		const Vector3 c = camera->get_global_position();
		plane->set_global_position(Vector3(c.x, c.y + altitude, c.z));
	}
	// Lit by the sun: its colour, scaled by how strong it is (the moon barely lights them).
	if (DirectionalLight3D *sun = sun_ref.get()) {
		const double strength = Math::clamp(double(sun->get_param(Light3D::PARAM_ENERGY)), 0.0, 1.0);
		const Color night(0.05, 0.06, 0.09);
		const Color lit = sun->get_color();
		const Color tint = night.lerp(lit, Math::clamp(strength * 1.15, 0.0, 1.0));
		material->set_shader_parameter("tint", Vector3(tint.r, tint.g, tint.b));
		material->set_shader_parameter("shadow", Vector3(0.62, 0.66, 0.74) * (0.5 + 0.5 * strength));
	}
}

void CloudLayer::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_sun", "sun"), &CloudLayer::set_sun);
	ClassDB::bind_method(D_METHOD("get_sun"), &CloudLayer::get_sun);
	ClassDB::bind_method(D_METHOD("set_altitude", "metres"), &CloudLayer::set_altitude);
	ClassDB::bind_method(D_METHOD("get_altitude"), &CloudLayer::get_altitude);
	ClassDB::bind_method(D_METHOD("set_coverage", "coverage"), &CloudLayer::set_coverage);
	ClassDB::bind_method(D_METHOD("get_coverage"), &CloudLayer::get_coverage);
	ClassDB::bind_method(D_METHOD("set_overcast", "overcast"), &CloudLayer::set_overcast);
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "sun", PROPERTY_HINT_NODE_TYPE, "DirectionalLight3D"), "set_sun", "get_sun");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "altitude", PROPERTY_HINT_RANGE, "100,5000,10,suffix:m"), "set_altitude", "get_altitude");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "coverage", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_coverage", "get_coverage");
}
