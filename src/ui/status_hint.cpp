#include "ui/status_hint.h"

#include <godot_cpp/classes/scene_tree.hpp>

#include "cockpit/car_radio.h"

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
	} else if (car->is_grinding_gears()) {
		text = String::utf8("Crunch! The gears grind — clutch fully down (or match the revs) to change gear");
	} else if (car->get_drivetrain().is_clutch_refused()) {
		text = String::utf8("Press the clutch (Shift / pad ○ B) to change gear");
	} else if (car->is_refuelling()) {
		text = vformat(String::utf8("Refuelling… %d / %d L"), int(car->get_fuel_litres()), int(car->get_tank_size()));
	} else if (car->is_engine_seized()) {
		text = String::utf8("The engine has seized — it's wrecked. T: recover the car (repaired and refuelled)");
	} else if (car->is_out_of_fuel() && !car->is_engine_running()) {
		text = String::utf8("Out of fuel! Coast to the fuel station (stop, engine off to fill up) — or T to recover");
	} else if (car->is_start_blocked()) {
		text = to_neutral + String(": the starter only works in neutral");
	} else if (car->is_bump_started()) {
		text = String::utf8("It started! Clutch down and keep the revs up");
	} else if (car->is_cranking_weak()) {
		const bool manual = !automatic && !car->get_auto_clutch();
		text = car->get_starter_strength() < 0.1 ? String::utf8("Click… the battery is flat") : String::utf8("The battery is too weak to start it");
		text += manual ? String::utf8(": bump start — roll in 2nd with the clutch down (Y = push), then let it out")
					   : String::utf8(": a bump start needs a manual gearbox with the automatic clutch off");
	} else if (car->is_engine_motoring() && car->is_ignition_on()) {
		text = String::utf8("Turning the engine over… keep it rolling");
	} else if (car->is_being_pushed() && !car->is_engine_running()) {
		text = String::utf8("Pushing… clutch down, 2nd gear, then let the clutch out");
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
	if (text.is_empty() && car->is_engine_running()) {
		// The car being worked too hard.
		int punctured = -1;
		for (int i = 0; i < car->get_wheel_count(); i++) {
			if (car->is_tyre_punctured(i)) {
				punctured = i;
			}
		}
		const Drivetrain &drivetrain = car->get_drivetrain();
		if (drivetrain.get_over_rev() > 0.0 && car->get_engine_rpm() > car->get_redline_rpm() * 1.1) {
			text = String::utf8("Over-revving! Too low a gear for this speed — clutch in!");
		} else if (car->get_aquaplaning() > 0.5) {
			text = String::utf8("Aquaplaning! Ease off gently — don't brake or steer hard");
		} else if (punctured >= 0) {
			const Vector3 mount = car->get_wheel(punctured)->get_position();
			const String where = String(mount.z > 0.0 ? "front" : "rear") + (mount.x > 0.0 ? "-left" : "-right");
			text = vformat(String::utf8("Puncture! The %s tyre is losing air (%.1f bar) — T repairs"), where, car->get_tyre_pressure(punctured));
		} else if (car->get_oil_pressure() < 0.35 && car->get_engine_rpm() > 300.0) {
			text = String::utf8("NO OIL PRESSURE! Stop the engine now — top up the oil (F7)");
		} else if (car->is_oil_leaking()) {
			text = vformat(String::utf8("Oil leaking — the sump is damaged (%.1f L left). T repairs"), car->get_oil_litres());
		} else if (car->get_oil_level() < 0.7) {
			text = vformat(String::utf8("Engine oil low: %.1f of %.1f L — top it up in the car details (F7)"), car->get_oil_litres(), car->get_oil_capacity());
		} else if (car->is_coolant_boiling()) {
			text = String::utf8("Steam from the bonnet — the coolant is boiling over! Stop and switch off");
		} else if (car->get_coolant_leak() > 0.0) {
			text = vformat(String::utf8("Coolant leaking — the radiator is cracked (%d %% left); it will overheat"), int(car->get_coolant_level() * 100.0));
		} else if (car->get_coolant_level() < 0.6) {
			text = vformat(String::utf8("Coolant low (%d %%) — top it up in the car details (F7)"), int(car->get_coolant_level() * 100.0));
		} else if (car->is_clutch_slipping() || car->get_clutch_temp() > 280.0) {
			text = String::utf8("Smell of burning clutch — it's slipping. Ease off and let it cool");
		} else if (car->get_engine_knock() > 0.3) {
			text = String::utf8("The engine is knocking — damaged (over-revved). Go easy on it");
		} else if (car->get_brake_fade() < 0.85) {
			text = String::utf8("Brakes fading! Ease off and use a lower gear to hold the speed downhill");
		} else if (car->get_coolant_temp() > 112.0) {
			text = String::utf8("Engine overheating: it's losing power — ease off and let it cool");
		} else if (car->get_oil_age_km() > 15000.0) {
			text = String::utf8("The engine oil is worn out — time for an oil change (F7)");
		} else if (car->get_fuel_litres() < 5.0) {
			text = vformat(String::utf8("Low fuel: %.1f L left — fill up at Highland Fuel"), car->get_fuel_litres());
		}
	}
	if (text.is_empty()) {
		// Least important: what the radio just did.
		if (CarRadio *radio = Object::cast_to<CarRadio>(get_tree()->get_first_node_in_group("car_radio"))) {
			text = radio->get_toast();
		}
	}
	set_text(text);
}

void StatusHint::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_car", "car"), &StatusHint::set_car);
	ClassDB::bind_method(D_METHOD("get_car"), &StatusHint::get_car);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "car", PROPERTY_HINT_NODE_TYPE, "CarController"), "set_car", "get_car");
}
