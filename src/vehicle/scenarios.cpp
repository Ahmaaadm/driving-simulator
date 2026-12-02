#include "vehicle/scenarios.h"

#include "vehicle/car_controller.h"

using namespace godot;

namespace scenarios {
namespace {

// A healthy car on a mild day, warmed up, engine running, nothing worn.
void baseline(CarController *p_car) {
	p_car->repair();
	p_car->set_engine_damage(0.0);
	p_car->set_clutch_wear(0.0);
	p_car->set_oil_litres(p_car->get_oil_capacity());
	p_car->set_oil_age_km(3000.0);
	p_car->set_oil_leak(0.0);
	p_car->set_coolant_level(1.0);
	p_car->set_coolant_leak(0.0);
	p_car->set_thermostat_fault(CarController::THERMOSTAT_OK);
	p_car->set_fan_fault(false);
	p_car->set_cap_fault(false);
	p_car->set_fuel_litres(p_car->get_tank_size() * 0.7);
	p_car->set_battery(1.0);
	p_car->set_battery_age(2.0);
	p_car->set_load(0);
	p_car->replace_tyres();
	p_car->set_ambient_temp(20.0);
	p_car->cool_down();
	p_car->set_coolant_temp(90.0);
	p_car->set_oil_temp(92.0);
	p_car->set_engine_running(true);
}

// Stood all night: everything at the outside temperature, engine off.
void parked_overnight(CarController *p_car, double p_ambient) {
	p_car->set_ambient_temp(p_ambient);
	p_car->cool_down();
	p_car->set_engine_running(false);
}

const Scenario LIST[] = {
	{ "Normal", "Everything normal",
			"A healthy, warmed-up car on a mild 20 °C day. Use it to clear any other scenario.",
			[](CarController *) {} },
	{ "Starting", "Cold winter morning (-12 °C)",
			"The car stood outside all night. The oil is like syrup and the four-year-old battery has lost a third of its power to the cold, so it cranks slowly; give it a few tries. Once it runs, the oil pressure reads high, the gauge takes a long time to move and the tyres are soft until they warm.",
			[](CarController *c) { c->set_battery_age(4.0); c->set_battery(0.8); parked_overnight(c, -12.0); } },
	{ "Starting", "Weak battery",
			"A seven-year-old battery at a quarter charge: the starter turns slowly and may not catch. Bump start it: second gear, clutch down, push (hold Y), then let the clutch up. Driving charges it again.",
			[](CarController *c) { c->set_battery_age(7.0); c->set_battery(0.25); parked_overnight(c, 12.0); } },
	{ "Starting", "Flat battery",
			"Left the lights on: the starter only clicks. Push start it (hold Y, second gear, clutch up at running speed), or charge it in the car details.",
			[](CarController *c) { c->set_battery(0.03); parked_overnight(c, 15.0); } },
	{ "Cooling", "Radiator leak",
			"A stone cracked the radiator. The coolant drains away over a quarter of an hour; the temperature creeps up, the coolant boils out through the cap and the engine cuts power to protect itself. Stop before 125 °C or the head gasket goes. Refill and fix it in the car details.",
			[](CarController *c) { c->set_coolant_level(0.85); c->set_coolant_leak(0.0006); } },
	{ "Cooling", "Low coolant",
			"Topped up long ago: 40 % left. The water pump sucks air and stops moving the coolant, so it overheats under load. And watch it: with the sensor out of the coolant, the gauge reads lower than the engine really is.",
			[](CarController *c) { c->set_coolant_level(0.4); } },
	{ "Cooling", "Thermostat stuck shut",
			"The thermostat will not open, so the radiator never gets the hot coolant. The engine warms normally, then keeps on heating up a few minutes into the drive, and the fan does not help.",
			[](CarController *c) { c->set_thermostat_fault(CarController::THERMOSTAT_STUCK_CLOSED); c->set_coolant_temp(70.0); } },
	{ "Cooling", "Thermostat stuck open (2 °C)",
			"The thermostat stays open on a cold day: on the move the radiator cools the engine too well, so it hardly warms up. It runs cold, rich and rough, and the oil never gets hot enough to thin out.",
			[](CarController *c) { c->set_thermostat_fault(CarController::THERMOSTAT_STUCK_OPEN); parked_overnight(c, 2.0); } },
	{ "Cooling", "Dead radiator fan, hot day (38 °C)",
			"The fan's motor has burnt out. At speed the air through the grille cools the engine as usual, but in traffic or idling it heats up and doesn't come back down. Keep moving, or switch off and let it cool.",
			[](CarController *c) { c->set_fan_fault(true); c->set_ambient_temp(38.0); } },
	{ "Cooling", "Weak radiator cap (33 °C)",
			"The cap's seal no longer holds pressure, so the coolant boils at about 108 °C instead of about 124. Push it hard uphill on this warm day and it boils over well before the gauge looks alarming.",
			[](CarController *c) { c->set_cap_fault(true); c->set_ambient_temp(33.0); } },
	{ "Oil", "Low oil",
			"Under half on the dipstick. On the straight the pressure is fine, but in long corners and under hard braking the oil surges away from the pickup and the light flickers. Ignore it and the bearings go. Top it up in the car details.",
			[](CarController *c) { c->set_oil_litres(c->get_oil_capacity() * 0.42); } },
	{ "Oil", "Neglected oil (28,000 km)",
			"Never changed: sheared thin and dirty. Pressure is low when hot, especially at idle, and it wears out faster still if it gets cooked.",
			[](CarController *c) { c->set_oil_age_km(28000.0); } },
	{ "Oil", "Oil leak (cracked sump)",
			"Grounded on a rock: the sump drips about a litre every ten minutes. Watch the level and the pressure, and top it up before it runs dry.",
			[](CarController *c) { c->set_oil_leak(0.0017); } },
	{ "Fuel", "Running on fumes",
			"2.5 litres left and the warning light is on. In hard corners and under braking the fuel sloshes away from the pump and the engine stumbles. Find a fuel station (stop with the engine off at the pumps).",
			[](CarController *c) { c->set_fuel_litres(2.5); } },
	{ "Tyres & clutch", "Slow puncture (front left)",
			"A nail in the tread: the tyre loses air over a few minutes. The car starts to pull to the left and squirms in corners. A slow leak can be pumped up at a fuel station.",
			[](CarController *c) { c->puncture_tyre(0, 0.0025); } },
	{ "Tyres & clutch", "Bald tyres",
			"Under 10 % tread left. Grip is fine on a dry road, but in the rain they aquaplane early and stopping distances double.",
			[](CarController *c) {
				for (int i = 0; i < c->get_wheel_count(); i++) {
					c->set_tyre_tread(i, 0.08);
				}
			} },
	{ "Tyres & clutch", "Worn-out clutch",
			"Nearly through the friction material. In a high gear at full throttle the revs flare but the car doesn't pull: it slips, gets hot and smells. Go easy, short-shift. (Manual gearboxes.)",
			[](CarController *c) { c->set_clutch_wear(0.9); } },
	{ "Tyres & clutch", "Tired old engine",
			"300,000 km and never rebuilt: worn rings and bearings. Less power, low oil pressure, misfires when cold or lugged, and it burns oil.",
			[](CarController *c) { c->set_engine_damage(0.4); c->set_oil_age_km(9000.0); c->set_oil_litres(c->get_oil_capacity() * 0.8); } },
	{ "Tyres & clutch", "Fully loaded on a hot day (36 °C)",
			"Every seat taken and the boot full on a hot afternoon: slower, longer to stop, softer in corners, and climbing works the cooling hard.",
			[](CarController *c) { c->set_load(2); c->set_ambient_temp(36.0); } },
};

} // namespace

int count() {
	return int(sizeof(LIST) / sizeof(LIST[0]));
}

const Scenario &get(int p_index) {
	return LIST[CLAMP(p_index, 0, count() - 1)];
}

void apply(CarController *p_car, int p_index) {
	if (!p_car || p_index < 0 || p_index >= count()) {
		return;
	}
	baseline(p_car);
	LIST[p_index].apply(p_car);
	p_car->save_condition();
}

} // namespace scenarios
