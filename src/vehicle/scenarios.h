#pragma once

#include <godot_cpp/variant/string.hpp>

class CarController;

// Ready-made situations for the current car (the menu's Scenarios page): a cold morning, a
// weak battery, a leaking radiator, a stuck thermostat... Each first puts the car back to a
// healthy, warm, ordinary state, then breaks what the scenario is about, so they never stack.
namespace scenarios {

struct Scenario {
	const char *group; // the menu heading it sits under
	const char *name;
	const char *story; // what is wrong, and what to watch for / how to deal with it
	void (*apply)(CarController *p_car);
};

int count();
const Scenario &get(int p_index);
void apply(CarController *p_car, int p_index);

} // namespace scenarios
