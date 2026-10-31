#pragma once

#include <godot_cpp/classes/label.hpp>

class CarController;

// On-screen debug text: speed, inputs and per-wheel state (Phase 3.5 grows this).
class DebugHud : public godot::Label {
	GDCLASS(DebugHud, godot::Label)

public:
	void _process(double p_delta) override;

	void set_car(CarController *p_car) { car = p_car; }
	CarController *get_car() const { return car; }

protected:
	static void _bind_methods();

private:
	CarController *car = nullptr;
};
