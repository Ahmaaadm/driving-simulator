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
	// An automatic's display shows the selector (P R N D, or the hold position), like the real one.
	const String gear_text = car->get_selector_text();
	set_text(vformat("%s\n%d", gear_text, int(Math::round(car->get_speed_kmh()))));
}
