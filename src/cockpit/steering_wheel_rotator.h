#pragma once

#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/node3d.hpp>

#include "cockpit/part_rotator.h"

// Cockpit component: put it under a car model's steering wheel node (its origin must be the
// wheel's centre). It turns its parent with the road wheels through a fixed steering ratio:
// full lock = half of `lock_degrees` each way (900° total for road cars, 360–540° for race cars).
// `axis` is in car space (+X left, +Y up, +Z forward) and points from the wheel toward the
// driver, along the steering column; steering left turns the wheel counter-clockwise as the
// driver sees it. The toggle_steering_wheel action (K) hides it, for players with a real wheel.
// Driving straight, the wheel also makes the small left / right corrections a real driver's
// hands do (looks only: the car's steering isn't touched). Setting cockpit/steering_corrections.
class SteeringWheelRotator : public godot::Node3D {
	GDCLASS(SteeringWheelRotator, godot::Node3D)

public:
	void _ready() override;
	void _process(double p_delta) override;
	void _unhandled_input(const godot::Ref<godot::InputEvent> &p_event) override;

	void set_lock_degrees(double p_value) { lock_degrees = p_value; }
	double get_lock_degrees() const { return lock_degrees; }
	void set_axis(const godot::Vector3 &p_value) { axis = p_value; }
	// Turns the wheel this much (about `axis`) when driving straight: for models whose wheel
	// isn't modelled centred.
	void set_centre_degrees(double p_value) { centre_degrees = p_value; }
	double get_centre_degrees() const { return centre_degrees; }
	godot::Vector3 get_axis() const { return axis; }

protected:
	static void _bind_methods();

private:
	double centre_degrees = 0.0;
	double lock_degrees = 900.0;
	godot::Vector3 axis = godot::Vector3(0, 0.34, -0.94);

	PartRotator rotator;

	// The hands' small corrections on a straight: where they're heading, where they are, how fast.
	bool corrections = true;
	double correction_target = 0.0, correction = 0.0, correction_rate = 0.0;
	double correction_hold = 0.0; // s until a new target
	uint32_t correction_seed = 12345;
	double _random(); // -1..1
	double _correction(const class CarController *p_car, double p_delta);
};
