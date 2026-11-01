#include "ui/status_hint.h"

using namespace godot;

void StatusHint::_process(double p_delta) {
	CarController *car = car_ref.get();
	if (!car) {
		set_text("");
		return;
	}

	String text;
	const bool automatic = car->get_gearbox_mode() == Drivetrain::MODE_AUTOMATIC;
	const bool neutral = car->get_gear() == 0;
	const String to_neutral = automatic ? "Select N (press N)" : (car->get_gearbox_mode() == Drivetrain::MODE_SEQUENTIAL ? "Shift down to N (Q)" : "Shift to neutral (N)");
	if (car->get_body().get_refusal()[0] != '\0') {
		text = car->get_body().get_refusal();
	} else if (car->is_start_blocked()) {
		text = to_neutral + String(": the starter only works in neutral");
	} else if (car->is_engine_cranking()) {
		text = String::utf8("Starting… keep holding I");
	} else if (car->is_engine_stalled()) {
		text = neutral ? String("Stalled! Hold I to restart") : to_neutral + String(", then hold I to restart");
	} else if (!car->is_ignition_on()) {
		text = "Engine off: press I to turn the key to ON";
	} else if (!car->is_engine_running()) {
		text = neutral ? String("Ignition on: hold I to start the engine") : to_neutral + String(", then hold I to start");
	} else if (neutral && car->get_throttle() > 0.2) {
		if (automatic) {
			text = "Neutral: press E (or 1) for Drive";
		} else {
			text = car->get_gearbox_mode() == Drivetrain::MODE_SEQUENTIAL ? "Neutral: press E for first gear" : String::utf8("Neutral: pick a gear (1–6, 0 = reverse)");
		}
	}
	set_text(text);
}

void StatusHint::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_car", "car"), &StatusHint::set_car);
	ClassDB::bind_method(D_METHOD("get_car"), &StatusHint::get_car);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "car", PROPERTY_HINT_NODE_TYPE, "CarController"), "set_car", "get_car");
}
