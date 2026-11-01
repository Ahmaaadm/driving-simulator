#pragma once

#include <godot_cpp/classes/label.hpp>

#include "core/node_ref.h"
#include "vehicle/car_controller.h"

// One-line driving hint shown when the player needs to do something: start the engine,
// restart after a stall, or pick a gear. Empty the rest of the time.
class StatusHint : public godot::Label {
	GDCLASS(StatusHint, godot::Label)

public:
	void _process(double p_delta) override;

	void set_car(CarController *p_car) { car_ref.set(p_car); }
	CarController *get_car() const { return car_ref.get(); }

protected:
	static void _bind_methods();

private:
	NodeRef<CarController> car_ref;
};
