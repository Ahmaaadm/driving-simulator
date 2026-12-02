#pragma once

#include <godot_cpp/classes/directional_light3d.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/world_environment.hpp>

#include "core/node_ref.h"

// Sets the scene's lighting for a time of day: the sun's height, colour and strength, the sky
// colours and the ambient light. Day keeps the scene as it was authored; Dusk is a low orange
// sun; Night is a faint blue moonlight, dark enough for the car's lights to matter.
// Saved in user://settings.cfg (graphics/time_of_day).
class TimeOfDay : public godot::Node {
	GDCLASS(TimeOfDay, godot::Node)

public:
	enum Time {
		TIME_DAY,
		TIME_DUSK,
		TIME_NIGHT,
	};

	void _ready() override;

	void set_time(Time p_value);
	Time get_time() const { return time; }
	void set_sun(godot::DirectionalLight3D *p_value) { sun_ref.set(p_value); }
	godot::DirectionalLight3D *get_sun() const { return sun_ref.get(); }
	void set_world(godot::WorldEnvironment *p_value) { world_ref.set(p_value); }
	godot::WorldEnvironment *get_world() const { return world_ref.get(); }
	// Rain clouds: 0 = clear .. 1 = heavy rain (dim grey light, a grey sky, thicker haze).
	void set_overcast(double p_value);
	double get_overcast() const { return overcast; }

protected:
	static void _bind_methods();

private:
	void _apply();

	Time time = TIME_DAY;
	NodeRef<godot::DirectionalLight3D> sun_ref;
	NodeRef<godot::WorldEnvironment> world_ref;
	bool captured = false;
	// The authored (day) values, restored for Day.
	godot::Transform3D day_sun_transform;
	godot::Color day_sun_color;
	double day_sun_energy = 1.0;
	godot::Color day_sky_top, day_sky_horizon, day_ground_horizon, day_ground_bottom;
	double day_sky_energy = 1.0;
	godot::Color day_fog_color;
	double day_ambient_energy = 1.0;
	double day_fog_density = 0.0;
	double overcast = 0.0;
};

VARIANT_ENUM_CAST(TimeOfDay::Time);
