#pragma once

#include <godot_cpp/classes/label.hpp>

#include "core/node_ref.h"
#include "vehicle/car_controller.h"

// On-screen debug text: speed, inputs and per-wheel state (Phase 3.5 grows this).
class DebugHud : public godot::Label {
	GDCLASS(DebugHud, godot::Label)

public:
	void _process(double p_delta) override;

	void set_car(CarController *p_car) { car_ref.set(p_car); }
	CarController *get_car() const { return car_ref.get(); }

protected:
	static void _bind_methods();

private:
	NodeRef<CarController> car_ref;
};
