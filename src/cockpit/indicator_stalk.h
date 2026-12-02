#pragma once

#include <godot_cpp/classes/node3d.hpp>

class CarController;

// Cockpit component: the indicator stalk on the steering column. Put it under the stalk's node
// (a PartCutter piece cut out at the stalk's root, or the model's own stalk node; its origin is
// the pivot). It tilts the stalk `turn_angle` degrees about `axis` (car space) for the indicators
// (down = left, up = right, like real cars) and pulls it `beam_angle` degrees about `beam_axis`
// toward the driver with the high beam. It moves with a quick, springy flick.
class IndicatorStalk : public godot::Node3D {
	GDCLASS(IndicatorStalk, godot::Node3D)

public:
	void _ready() override;
	void _process(double p_delta) override;

	void set_axis(const godot::Vector3 &p_value) { axis = p_value; }
	godot::Vector3 get_axis() const { return axis; }
	void set_turn_angle(double p_value) { turn_angle = p_value; }
	double get_turn_angle() const { return turn_angle; }
	void set_beam_axis(const godot::Vector3 &p_value) { beam_axis = p_value; }
	godot::Vector3 get_beam_axis() const { return beam_axis; }
	void set_beam_angle(double p_value) { beam_angle = p_value; }
	double get_beam_angle() const { return beam_angle; }

protected:
	static void _bind_methods();

private:
	godot::Vector3 axis = godot::Vector3(0, 0, 1);
	double turn_angle = 10.0;
	godot::Vector3 beam_axis = godot::Vector3(0, 1, 0);
	double beam_angle = 6.0;

	CarController *car = nullptr;
	godot::Node3D *stalk = nullptr;
	godot::Basis rest;
	double turn = 0.0; // -1 left .. +1 right, smoothed
	double beam = 0.0;
};
