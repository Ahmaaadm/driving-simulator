#include "world/time_of_day.h"

#include <godot_cpp/classes/environment.hpp>
#include <godot_cpp/classes/procedural_sky_material.hpp>
#include <godot_cpp/classes/sky.hpp>
#include <godot_cpp/core/math.hpp>

#include "core/settings.h"

using namespace godot;

namespace {
Ref<ProceduralSkyMaterial> sky_material(WorldEnvironment *p_world) {
	if (!p_world || p_world->get_environment().is_null() || p_world->get_environment()->get_sky().is_null()) {
		return Ref<ProceduralSkyMaterial>();
	}
	return p_world->get_environment()->get_sky()->get_material();
}
} // namespace

void TimeOfDay::_ready() {
	time = Time(int(settings::load("graphics", "time_of_day", int(TIME_DAY))));
	call_deferred("_apply"); // after the sun and environment are ready
}

void TimeOfDay::set_time(Time p_value) {
	time = p_value;
	settings::save("graphics", "time_of_day", int(time));
	if (is_inside_tree()) {
		_apply();
	}
}

void TimeOfDay::_apply() {
	DirectionalLight3D *sun = sun_ref.get();
	WorldEnvironment *world = world_ref.get();
	const Ref<ProceduralSkyMaterial> sky = sky_material(world);
	const Ref<Environment> environment = world ? world->get_environment() : Ref<Environment>();
	if (!captured) {
		captured = true;
		if (sun) {
			day_sun_transform = sun->get_transform();
			day_sun_color = sun->get_color();
			day_sun_energy = sun->get_param(Light3D::PARAM_ENERGY);
		}
		if (sky.is_valid()) {
			day_sky_top = sky->get_sky_top_color();
			day_sky_horizon = sky->get_sky_horizon_color();
			day_ground_horizon = sky->get_ground_horizon_color();
			day_ground_bottom = sky->get_ground_bottom_color();
			day_sky_energy = sky->get_sky_energy_multiplier();
		}
		if (environment.is_valid()) {
			day_ambient_energy = environment->get_ambient_light_energy();
		}
	}

	// Sun: elevation and heading, colour, strength.
	double elevation = 0.0;
	Color sun_color = day_sun_color;
	double sun_energy = day_sun_energy;
	Color top = day_sky_top, horizon = day_sky_horizon, ground_horizon = day_ground_horizon, ground_bottom = day_ground_bottom;
	double sky_energy = day_sky_energy;
	double ambient = day_ambient_energy;
	switch (time) {
		case TIME_DAY:
			break;
		case TIME_DUSK:
			elevation = 6.0;
			sun_color = Color(1.0, 0.55, 0.3);
			sun_energy = 0.6;
			top = Color(0.2, 0.25, 0.45);
			horizon = Color(0.95, 0.5, 0.3);
			ground_horizon = Color(0.5, 0.3, 0.25);
			ground_bottom = Color(0.08, 0.06, 0.06);
			sky_energy = 0.7;
			ambient = 0.5;
			break;
		case TIME_NIGHT:
			elevation = 35.0; // the moon
			sun_color = Color(0.55, 0.65, 1.0);
			sun_energy = 0.04;
			top = Color(0.004, 0.006, 0.016);
			horizon = Color(0.02, 0.025, 0.05);
			ground_horizon = Color(0.015, 0.015, 0.025);
			ground_bottom = Color(0.0, 0.0, 0.0);
			sky_energy = 0.3;
			ambient = 0.05;
			break;
	}
	if (sun) {
		if (time == TIME_DAY) {
			sun->set_transform(day_sun_transform);
		} else {
			const Vector3 position = day_sun_transform.origin;
			sun->set_transform(Transform3D(Basis::from_euler(Vector3(Math::deg_to_rad(-elevation), Math::deg_to_rad(210.0), 0.0)), position));
		}
		sun->set_color(sun_color);
		sun->set_param(Light3D::PARAM_ENERGY, sun_energy);
	}
	if (sky.is_valid()) {
		sky->set_sky_top_color(top);
		sky->set_sky_horizon_color(horizon);
		sky->set_ground_horizon_color(ground_horizon);
		sky->set_ground_bottom_color(ground_bottom);
		sky->set_sky_energy_multiplier(sky_energy);
	}
	if (environment.is_valid()) {
		environment->set_ambient_light_energy(ambient);
	}
}

void TimeOfDay::_bind_methods() {
	ClassDB::bind_method(D_METHOD("_apply"), &TimeOfDay::_apply);
	ClassDB::bind_method(D_METHOD("set_time", "time"), &TimeOfDay::set_time);
	ClassDB::bind_method(D_METHOD("get_time"), &TimeOfDay::get_time);
	ClassDB::bind_method(D_METHOD("set_sun", "sun"), &TimeOfDay::set_sun);
	ClassDB::bind_method(D_METHOD("get_sun"), &TimeOfDay::get_sun);
	ClassDB::bind_method(D_METHOD("set_world", "world"), &TimeOfDay::set_world);
	ClassDB::bind_method(D_METHOD("get_world"), &TimeOfDay::get_world);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "sun", PROPERTY_HINT_NODE_TYPE, "DirectionalLight3D"), "set_sun", "get_sun");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "world", PROPERTY_HINT_NODE_TYPE, "WorldEnvironment"), "set_world", "get_world");

	BIND_ENUM_CONSTANT(TIME_DAY);
	BIND_ENUM_CONSTANT(TIME_DUSK);
	BIND_ENUM_CONSTANT(TIME_NIGHT);
}
