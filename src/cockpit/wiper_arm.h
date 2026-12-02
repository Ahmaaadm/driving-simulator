#pragma once

#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include <vector>

class CarController;

// Body component: swings a car model's windscreen wiper (its meshes / nodes, `parts`) about
// its spindle as the wipers run (Weather's F6 wipers): `pivot` and `axis` in car space
// (+X left, +Y up, +Z forward; the axis roughly the glass's normal), `angle` the sweep in
// degrees from parked to the top of the stroke (its sign picks the direction). Only the
// player's car wipes.
class WiperArm : public godot::Node3D {
	GDCLASS(WiperArm, godot::Node3D)

public:
	void _ready() override;
	void _process(double p_delta) override;

	void set_parts(const godot::TypedArray<godot::NodePath> &p_value) { parts = p_value; }
	godot::TypedArray<godot::NodePath> get_parts() const { return parts; }
	void set_pivot(const godot::Vector3 &p_value) { pivot = p_value; }
	godot::Vector3 get_pivot() const { return pivot; }
	void set_axis(const godot::Vector3 &p_value) { axis = p_value; }
	godot::Vector3 get_axis() const { return axis; }
	void set_angle(double p_value) { angle = p_value; }
	double get_angle() const { return angle; }

protected:
	static void _bind_methods();

private:
	void _setup();

	godot::TypedArray<godot::NodePath> parts;
	godot::Vector3 pivot;
	godot::Vector3 axis = godot::Vector3(0, 0.88, 0.47);
	double angle = -80.0;

	CarController *car = nullptr;
	std::vector<godot::Node3D *> nodes;
	std::vector<godot::Transform3D> rest; // each part, in car space, parked
	double shown = 0.0;
};
