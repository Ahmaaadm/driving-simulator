#pragma once

#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/rigid_body3d.hpp>
#include <godot_cpp/classes/static_body3d.hpp>
#include <godot_cpp/variant/color.hpp>

// Scenery shared by the maps: parked cars and traffic cones.
namespace props {

enum CarShape {
	SHAPE_SEDAN,
	SHAPE_HATCH,
	SHAPE_SUV,
};

// A parked car (a solid StaticBody3D, its origin on the ground at the middle, facing +Z):
// a low-poly body drawn from a side profile (bonnet, windscreen, roof, boot) with glass,
// bumpers, lights, mirrors and four wheels; `p_length` x `p_width` m. Meta "parked_car" = true.
godot::StaticBody3D *parked_car(CarShape p_shape, const godot::Color &p_paint, double p_length = 4.5, double p_width = 1.8);
// A random everyday colour (silver, black, white, grey, dark blue, red...).
godot::Color car_colour(int p_pick);

// A 50 cm traffic cone (orange with reflective bands) that can be knocked over.
godot::RigidBody3D *cone();

} // namespace props
