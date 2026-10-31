#pragma once

#include <godot_cpp/classes/label3d.hpp>

class CarController;

// Digital dashboard readout (a Label3D): gear on top, speed below.
// Place it anywhere inside a car; it finds the car itself.
class DashDisplay : public godot::Label3D {
	GDCLASS(DashDisplay, godot::Label3D)

public:
	void _ready() override;
	void _process(double p_delta) override;

protected:
	static void _bind_methods() {}

private:
	CarController *car = nullptr;
};
