#pragma once

#include <godot_cpp/classes/node3d.hpp>

class CarController;

// Turns a part of a car model around an axis given in car space (+X left, +Y up, +Z forward),
// through the part's own origin (its pivot). All maths stays relative to the car, so it works
// whatever scales and rotations the model's import added, and never fights physics interpolation.
class PartRotator {
public:
	// Remembers the part's rest pose. Returns false if the part isn't inside a car.
	bool setup(godot::Node3D *p_part);
	// Sets the part to its rest pose turned by p_angle radians around p_axis (car space).
	void apply(const godot::Vector3 &p_axis, double p_angle) const;

	CarController *get_car() const { return car; }
	godot::Node3D *get_part() const { return part; }

private:
	CarController *car = nullptr;
	godot::Node3D *part = nullptr;
	godot::Transform3D rest; // part relative to the car
	godot::Transform3D parent_to_car_inverse; // car space -> the part's parent space
};
