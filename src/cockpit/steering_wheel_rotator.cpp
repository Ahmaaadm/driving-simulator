#include "cockpit/steering_wheel_rotator.h"

#include <godot_cpp/core/math.hpp>

#include "core/settings.h"
#include "vehicle/car_controller.h"

using namespace godot;

void SteeringWheelRotator::_ready() {
	car = CarController::find_from(this);
	wheel = Object::cast_to<Node3D>(get_parent());
	ERR_FAIL_NULL_MSG(car, "SteeringWheelRotator must be inside a CarController.");
	ERR_FAIL_NULL_MSG(wheel, "SteeringWheelRotator must be a child of the steering wheel node.");

	rest_basis = wheel->get_basis();
	// Turned every rendered frame, so it must not be smoothed between physics ticks.
	wheel->set_physics_interpolation_mode(PHYSICS_INTERPOLATION_MODE_OFF);
	wheel->set_visible(settings::load("cockpit", "show_steering_wheel", true));
}

void SteeringWheelRotator::_unhandled_input(const Ref<InputEvent> &p_event) {
	if (wheel && p_event->is_action_pressed("toggle_steering_wheel")) {
		wheel->set_visible(!wheel->is_visible());
		settings::save("cockpit", "show_steering_wheel", wheel->is_visible());
	}
}

void SteeringWheelRotator::_process(double p_delta) {
	if (!car || !wheel) {
		return;
	}
	const double angle = car->get_steer() * Math::deg_to_rad(lock_degrees * 0.5);
	wheel->set_basis(rest_basis * Basis(axis.normalized(), angle));
}

void SteeringWheelRotator::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_lock_degrees", "degrees"), &SteeringWheelRotator::set_lock_degrees);
	ClassDB::bind_method(D_METHOD("get_lock_degrees"), &SteeringWheelRotator::get_lock_degrees);
	ClassDB::bind_method(D_METHOD("set_axis", "axis"), &SteeringWheelRotator::set_axis);
	ClassDB::bind_method(D_METHOD("get_axis"), &SteeringWheelRotator::get_axis);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "lock_degrees", PROPERTY_HINT_RANGE, String::utf8("90,1440,10,suffix:°")), "set_lock_degrees", "get_lock_degrees");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "axis"), "set_axis", "get_axis");
}
