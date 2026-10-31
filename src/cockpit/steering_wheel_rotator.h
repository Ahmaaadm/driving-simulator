#pragma once

#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/node3d.hpp>

class CarController;

// Cockpit component: put it under a car model's steering wheel node (pivot at the wheel's
// centre). It turns its parent around `axis` with the steering input: full steering =
// half of `lock_degrees` each way (900° total for road cars, 360–540° for race cars).
// `axis` points from the wheel toward the driver; positive steering (left) turns the wheel
// counter-clockwise as the driver sees it. The toggle_steering_wheel action (K) hides it,
// for players with a real wheel.
class SteeringWheelRotator : public godot::Node3D {
	GDCLASS(SteeringWheelRotator, godot::Node3D)

public:
	void _ready() override;
	void _process(double p_delta) override;
	void _unhandled_input(const godot::Ref<godot::InputEvent> &p_event) override;

	void set_lock_degrees(double p_value) { lock_degrees = p_value; }
	double get_lock_degrees() const { return lock_degrees; }
	void set_axis(const godot::Vector3 &p_value) { axis = p_value; }
	godot::Vector3 get_axis() const { return axis; }

protected:
	static void _bind_methods();

private:
	double lock_degrees = 900.0;
	godot::Vector3 axis = godot::Vector3(0, 1, 0);

	CarController *car = nullptr;
	godot::Node3D *wheel = nullptr;
	godot::Basis rest_basis;
};
