#include "vehicle/exhaust_smoke.h"

#include <godot_cpp/classes/collision_shape3d.hpp>
#include <godot_cpp/classes/curve.hpp>
#include <godot_cpp/classes/curve_texture.hpp>
#include <godot_cpp/classes/gradient.hpp>
#include <godot_cpp/classes/gradient_texture1_d.hpp>
#include <godot_cpp/classes/gradient_texture2d.hpp>
#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/quad_mesh.hpp>
#include <godot_cpp/classes/shape3d.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/core/math.hpp>

#include "vehicle/car_controller.h"

using namespace godot;

void ExhaustSmoke::_ready() {
	CarController *car = CarController::find_from(this);
	car_ref.set(car);
	if (!car) {
		return;
	}
	// The tailpipe: low at the back, toward the right (car space: +X is left, +Z forward).
	Vector3 low(1e9, 1e9, 1e9), high = -low;
	for (int i = 0; i < car->get_child_count(); i++) {
		CollisionShape3D *collision = Object::cast_to<CollisionShape3D>(car->get_child(i));
		if (collision && collision->get_shape().is_valid()) {
			const AABB box = collision->get_transform().xform(collision->get_shape()->get_debug_mesh()->get_aabb());
			low = low.min(box.position);
			high = high.max(box.position + box.size);
		}
	}
	if (low.x > high.x) {
		low = Vector3(-0.9, 0.2, -2.3);
		high = Vector3(0.9, 1.4, 2.3);
	}
	set_position(Vector3(low.x + (high.x - low.x) * 0.25, low.y + 0.08, low.z - 0.05));

	// Puffs leave backwards and a little down, then drift up, spread and thin out in the air.
	process.instantiate();
	process->set_direction(Vector3(0, -0.15, -1));
	process->set_spread(14.0);
	process->set_param_min(ParticleProcessMaterial::PARAM_INITIAL_LINEAR_VELOCITY, 0.8);
	process->set_param_max(ParticleProcessMaterial::PARAM_INITIAL_LINEAR_VELOCITY, 1.6);
	process->set_gravity(Vector3(0, 0.35, 0));
	process->set_param_min(ParticleProcessMaterial::PARAM_DAMPING, 0.8);
	process->set_param_max(ParticleProcessMaterial::PARAM_DAMPING, 1.4);
	process->set_param_min(ParticleProcessMaterial::PARAM_ANGLE, 0.0);
	process->set_param_max(ParticleProcessMaterial::PARAM_ANGLE, 360.0);
	process->set_param_min(ParticleProcessMaterial::PARAM_SCALE, 0.7);
	process->set_param_max(ParticleProcessMaterial::PARAM_SCALE, 1.2);
	Ref<Curve> grow;
	grow.instantiate();
	grow->add_point(Vector2(0.0, 0.25));
	grow->add_point(Vector2(1.0, 1.0));
	Ref<CurveTexture> grow_texture;
	grow_texture.instantiate();
	grow_texture->set_curve(grow);
	process->set_param_texture(ParticleProcessMaterial::PARAM_SCALE, grow_texture);
	Ref<Gradient> fade;
	fade.instantiate();
	fade->set_color(0, Color(1, 1, 1, 0.0));
	fade->set_color(1, Color(1, 1, 1, 0.0));
	fade->add_point(0.08, Color(1, 1, 1, 1.0));
	fade->add_point(0.4, Color(1, 1, 1, 0.55));
	Ref<GradientTexture1D> fade_texture;
	fade_texture.instantiate();
	fade_texture->set_gradient(fade);
	process->set_color_ramp(fade_texture);
	set_process_material(process);

	// Each puff: a soft round billboard, lit by the scene.
	Ref<Gradient> soft;
	soft.instantiate();
	soft->set_color(0, Color(1, 1, 1, 1));
	soft->set_color(1, Color(1, 1, 1, 0));
	Ref<GradientTexture2D> blob;
	blob.instantiate();
	blob->set_gradient(soft);
	blob->set_fill(GradientTexture2D::FILL_RADIAL);
	blob->set_fill_from(Vector2(0.5, 0.5));
	blob->set_fill_to(Vector2(0.5, 0.0));
	blob->set_width(64);
	blob->set_height(64);
	Ref<StandardMaterial3D> material;
	material.instantiate();
	material->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA);
	material->set_billboard_mode(BaseMaterial3D::BILLBOARD_PARTICLES);
	material->set_flag(BaseMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
	material->set_texture(BaseMaterial3D::TEXTURE_ALBEDO, blob);
	material->set_shading_mode(BaseMaterial3D::SHADING_MODE_PER_VERTEX);
	material->set_flag(BaseMaterial3D::FLAG_DONT_RECEIVE_SHADOWS, true);
	Ref<QuadMesh> quad;
	quad.instantiate();
	quad->set_size(Vector2(0.45, 0.45));
	quad->set_material(material);
	set_draw_pass_mesh(0, quad);
	set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);

	set_amount(64);
	set_lifetime(2.6);
	set_use_local_coordinates(false); // the smoke stays behind in the air as the car moves on
	set_visibility_aabb(AABB(Vector3(-15, -3, -15), Vector3(30, 10, 30)));
	set_emitting(false);
}

void ExhaustSmoke::_process(double p_delta) {
	CarController *car = car_ref.get();
	if (!car || process.is_null()) {
		return;
	}
	if (!car->is_engine_running()) {
		set_emitting(false);
		puff = 0.0;
		return;
	}
	const double throttle = car->get_throttle();
	const double load = Math::clamp(throttle * 0.7 + car->get_engine_rpm() / Math::max(car->get_redline_rpm(), 1000.0) * 0.3, 0.0, 1.0);

	// Steam: water from the burnt fuel condensing in a cold exhaust. Lasts until the engine
	// warms; on a freezing day a warm engine still breathes a little.
	const double cold_engine = Math::clamp((65.0 - car->get_coolant_temp()) / 45.0, 0.0, 1.0);
	const double cold_air = Math::clamp((12.0 - car->get_ambient_temp()) / 22.0, 0.0, 1.0);
	const double steam = Math::clamp(cold_engine * (0.45 + 0.55 * cold_air) + cold_air * 0.25, 0.0, 1.0);
	// The diesel's dark puff: a stab of throttle before the boost builds.
	if (car->get_diesel()) {
		const double stab = Math::max(0.0, throttle - last_throttle) / Math::max(p_delta, 1e-4);
		if (stab > 2.0 && throttle > 0.5) {
			puff = 1.0;
		}
		puff = Math::max(puff - p_delta / 1.2, throttle > 0.8 ? 0.35 * (1.0 - car->get_boost()) : 0.0);
	} else {
		puff = 0.0;
	}
	last_throttle = throttle;
	// Oil burnt by a worn engine (rings, valve seals): blue-grey, worse on the throttle.
	const double oil = Math::clamp((car->get_engine_damage() - 0.2) * 1.6, 0.0, 1.0);
	const double haze = 0.12; // a healthy warm engine: just a shimmer

	const double steam_a = steam * 0.42, soot_a = puff * 0.7, oil_a = oil * (0.3 + 0.35 * load), haze_a = haze * (0.5 + load);
	const double total = steam_a + soot_a + oil_a + haze_a;
	Color colour = (Color(0.93, 0.94, 0.96) * steam_a + Color(0.12, 0.11, 0.1) * soot_a + Color(0.55, 0.6, 0.7) * oil_a + Color(0.75, 0.75, 0.75) * haze_a) / total;
	colour.a = Math::clamp(total, 0.0, 0.85);
	process->set_color(colour);
	// More gas, faster, at load.
	set_amount_ratio(Math::clamp(0.35 + 0.65 * load + puff * 0.5, 0.0, 1.0));
	process->set_param_min(ParticleProcessMaterial::PARAM_INITIAL_LINEAR_VELOCITY, 0.6 + 2.0 * load);
	process->set_param_max(ParticleProcessMaterial::PARAM_INITIAL_LINEAR_VELOCITY, 1.2 + 3.5 * load);
	set_emitting(true);
}
