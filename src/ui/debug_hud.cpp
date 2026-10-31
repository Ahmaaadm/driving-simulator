#include "ui/debug_hud.h"

#include <godot_cpp/classes/vehicle_wheel3d.hpp>
#include <godot_cpp/core/math.hpp>

#include "vehicle/car_controller.h"

using namespace godot;

void DebugHud::_process(double p_delta) {
	if (!car) {
		set_text("DebugHud: no car assigned");
		return;
	}

	String text = vformat("%d km/h%s\n", int(Math::round(car->get_speed_kmh())), car->is_in_reverse() ? "  [R]" : "");
	text += vformat("throttle %.2f   brake %.2f   steer %.2f\n\n", car->get_throttle(), car->get_brake(), car->get_steer());

	// skidinfo is 1.0 with full grip and drops below 1.0 while the tyre slides.
	for (int i = 0; i < car->get_child_count(); i++) {
		const VehicleWheel3D *wheel = Object::cast_to<VehicleWheel3D>(car->get_child(i));
		if (!wheel) {
			continue;
		}
		text += vformat("%s   %s   grip %.2f   %d rpm\n", wheel->get_name(), wheel->is_in_contact() ? "ground" : "AIR   ",
				wheel->get_skidinfo(), int(wheel->get_rpm()));
	}

	text += "\nW/S throttle/brake   A/D steer   Space handbrake   R reset   T start   V fly camera";
	set_text(text);
}

void DebugHud::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_car", "car"), &DebugHud::set_car);
	ClassDB::bind_method(D_METHOD("get_car"), &DebugHud::get_car);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "car", PROPERTY_HINT_NODE_TYPE, "CarController"), "set_car", "get_car");
}
