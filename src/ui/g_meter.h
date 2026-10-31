#pragma once

#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/templates/local_vector.hpp>

#include "core/node_ref.h"
#include "vehicle/car_controller.h"

// Friction-circle style g-meter: the dot shows the car's horizontal acceleration
// (up = accelerating, down = braking, right/left = turning right/left) with a short trail.
// Rings are drawn at 0.5 g and 1 g; road tyres top out around 0.8–1 g.
class GMeter : public godot::Control {
	GDCLASS(GMeter, godot::Control)

public:
	void _process(double p_delta) override;
	void _draw() override;

	void set_car(CarController *p_car) { car_ref.set(p_car); }
	CarController *get_car() const { return car_ref.get(); }

protected:
	static void _bind_methods();

private:
	NodeRef<CarController> car_ref;
	godot::LocalVector<godot::Vector2> trail; // g values, oldest first
	godot::Vector2 current; // g
};
