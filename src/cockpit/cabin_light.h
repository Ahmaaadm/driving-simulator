#pragma once

#include <godot_cpp/classes/directional_light3d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/omni_light3d.hpp>

#include "core/node_ref.h"

// Cockpit component: daylight bouncing around inside the cabin. Without global illumination a
// car's interior only gets the sky's ambient light and is far too dark; real cabins are filled
// by light reflected through the windows. Put it directly under the car in the middle of the
// cabin (car space). It is a soft shadowless light that follows the scene's sun: full in
// daylight, fading at dusk, off at night (the dash lights take over).
class CabinLight : public godot::Node3D {
	GDCLASS(CabinLight, godot::Node3D)

public:
	void _ready() override;
	void _process(double p_delta) override;

	void set_energy(double p_value) { energy = p_value; }
	double get_energy() const { return energy; }
	void set_light_range(double p_value) { light_range = p_value; }
	double get_light_range() const { return light_range; }
	void set_color(const godot::Color &p_value) { color = p_value; }
	godot::Color get_color() const { return color; }

protected:
	static void _bind_methods();

private:
	double energy = 0.6; // in full daylight
	double light_range = 1.6; // m
	godot::Color color = godot::Color(1.0, 0.97, 0.92);

	godot::OmniLight3D *light = nullptr;
	NodeRef<godot::DirectionalLight3D> sun_ref;
	double search_timer = 0.0;
};
