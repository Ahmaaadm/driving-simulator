#pragma once

#include <godot_cpp/classes/node3d.hpp>

class CarController;

// Cockpit component: the ignition key, sitting in the model's ignition barrel. Put it directly
// under the car at the barrel's face (car space); `axis` points out of the barrel toward the
// driver. It builds a simple key (plastic head, metal blade, key ring) and turns it clockwise
// with the car's key position: OFF, ON (`on_angle`) and START (`start_angle`, springs back).
class IgnitionKey : public godot::Node3D {
	GDCLASS(IgnitionKey, godot::Node3D)

public:
	void _ready() override;
	void _process(double p_delta) override;

	void set_axis(const godot::Vector3 &p_value) { axis = p_value; }
	godot::Vector3 get_axis() const { return axis; }
	void set_on_angle(double p_value) { on_angle = p_value; }
	double get_on_angle() const { return on_angle; }
	void set_start_angle(double p_value) { start_angle = p_value; }
	double get_start_angle() const { return start_angle; }
	void set_size(double p_value) { size = p_value; }
	double get_size() const { return size; }

protected:
	static void _bind_methods();

private:
	godot::Vector3 axis = godot::Vector3(0, 0.25, -0.97);
	double on_angle = 80.0; // degrees clockwise from OFF
	double start_angle = 115.0;
	double size = 1.0; // scale of the key

	CarController *car = nullptr;
	godot::Node3D *pivot = nullptr;
	double shown = 0.0; // degrees
};
