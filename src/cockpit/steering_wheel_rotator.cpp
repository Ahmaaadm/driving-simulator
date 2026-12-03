#include "cockpit/steering_wheel_rotator.h"

#include <godot_cpp/core/math.hpp>

#include "core/settings.h"
#include "vehicle/car_controller.h"

using namespace godot;

void SteeringWheelRotator::_ready() {
	ERR_FAIL_COND_MSG(!rotator.setup(Object::cast_to<Node3D>(get_parent())),
			"SteeringWheelRotator must be the child of a steering wheel node inside a CarController.");
	rotator.get_part()->set_visible(settings::load("cockpit", "show_steering_wheel", true));
	corrections = settings::load("cockpit", "steering_corrections", true);
	correction_seed = uint32_t(get_instance_id()) | 1u;
}

double SteeringWheelRotator::_random() {
	correction_seed ^= correction_seed << 13;
	correction_seed ^= correction_seed >> 17;
	correction_seed ^= correction_seed << 5;
	return double(correction_seed) / 2147483647.5 - 1.0;
}

double SteeringWheelRotator::_correction(const CarController *p_car, double p_delta) {
	// How much the hands are correcting: none at a crawl, full from about 30 km/h; none while
	// really steering (a corner, a lane change); a little smaller at speed, where they're finer.
	const double speed = p_car->get_speed_kmh();
	const double steer = Math::abs(p_car->get_steer_angle()) / Math::max(p_car->get_max_steer_angle(), 1.0);
	double amount = 0.0;
	if (corrections && speed > 8.0) {
		amount = Math::smoothstep(8.0, 30.0, speed) * (1.0 - Math::smoothstep(0.03, 0.12, steer));
		amount *= Math::lerp(3.0, 1.6, Math::smoothstep(40.0, 120.0, speed)); // degrees
	}
	// Every 0.3 - 1.2 s the hands go for a new small angle, now and then back to centre.
	correction_hold -= p_delta;
	if (correction_hold <= 0.0) {
		correction_hold = 0.3 + 0.45 * (_random() + 1.0);
		correction_target = _random() > 0.6 ? 0.0 : _random();
	}
	// Eased there like a hand would (a damped spring), never a snap.
	const double stiffness = 28.0, damping = 2.0 * Math::sqrt(stiffness) * 0.9;
	correction_rate += ((correction_target * amount) - correction) * stiffness * p_delta - correction_rate * damping * p_delta;
	correction += correction_rate * p_delta;
	return correction;
}

void SteeringWheelRotator::_unhandled_input(const Ref<InputEvent> &p_event) {
	Node3D *wheel = rotator.get_part();
	if (wheel && p_event->is_action_pressed("toggle_steering_wheel")) {
		wheel->set_visible(!wheel->is_visible());
		settings::save("cockpit", "show_steering_wheel", wheel->is_visible());
	}
}

void SteeringWheelRotator::_process(double p_delta) {
	const CarController *car = rotator.get_car();
	if (car) {
		// A fixed steering ratio: the wheel turns with the road wheels (full lock = lock_degrees / 2),
		// so it moves only as much as the car actually steers.
		const double ratio = lock_degrees * 0.5 / Math::max(car->get_max_steer_angle(), 1.0);
		const double hands = _correction(car, Math::min(p_delta, 0.05));
		rotator.apply(axis, Math::deg_to_rad(car->get_steer_angle() * ratio + centre_degrees + hands));
	}
}

void SteeringWheelRotator::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_lock_degrees", "degrees"), &SteeringWheelRotator::set_lock_degrees);
	ClassDB::bind_method(D_METHOD("get_lock_degrees"), &SteeringWheelRotator::get_lock_degrees);
	ClassDB::bind_method(D_METHOD("set_axis", "axis"), &SteeringWheelRotator::set_axis);
	ClassDB::bind_method(D_METHOD("get_axis"), &SteeringWheelRotator::get_axis);
	ClassDB::bind_method(D_METHOD("set_centre_degrees", "degrees"), &SteeringWheelRotator::set_centre_degrees);
	ClassDB::bind_method(D_METHOD("get_centre_degrees"), &SteeringWheelRotator::get_centre_degrees);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "lock_degrees", PROPERTY_HINT_RANGE, String::utf8("90,1440,10,suffix:°")), "set_lock_degrees", "get_lock_degrees");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "axis"), "set_axis", "get_axis");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "centre_degrees", PROPERTY_HINT_RANGE, String::utf8("-180,180,0.1,suffix:°")), "set_centre_degrees", "get_centre_degrees");
}
