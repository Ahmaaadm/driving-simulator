#include "cockpit/dash_display.h"

#include <godot_cpp/core/math.hpp>

#include "vehicle/car_controller.h"

using namespace godot;

void DashDisplay::_ready() {
	car = CarController::find_from(this);
	ERR_FAIL_NULL_MSG(car, "DashDisplay must be inside a CarController.");
}

void DashDisplay::_process(double p_delta) {
	if (!car) {
		return;
	}
	if (!car->is_ignition_on()) {
		set_text(""); // the display has no power
		return;
	}
	const int gear = car->get_gear();
	const String gear_text = gear < 0 ? String("R") : String::num_int64(gear);
	set_text(vformat("%s\n%d", gear_text, int(Math::round(car->get_speed_kmh()))));
}
