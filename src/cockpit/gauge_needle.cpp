#include "cockpit/gauge_needle.h"

#include <godot_cpp/core/math.hpp>

#include "vehicle/car_controller.h"

using namespace godot;

void GaugeNeedle::_ready() {
	car = CarController::find_from(this);
	needle = Object::cast_to<Node3D>(get_parent());
	ERR_FAIL_NULL_MSG(car, "GaugeNeedle must be inside a CarController.");
	ERR_FAIL_NULL_MSG(needle, "GaugeNeedle must be a child of the needle node.");

	rest_basis = needle->get_basis();
	// Turned every rendered frame, so it must not be smoothed between physics ticks.
	needle->set_physics_interpolation_mode(PHYSICS_INTERPOLATION_MODE_OFF);
	shown_angle = min_angle;
}

void GaugeNeedle::_process(double p_delta) {
	if (!car || !needle) {
		return;
	}

	const double value = source == SOURCE_ENGINE_RPM ? car->get_engine_rpm() : car->get_speed_kmh();
	const double t = Math::clamp(Math::inverse_lerp(min_value, max_value, value), 0.0, 1.0);
	shown_angle = Math::lerp(shown_angle, Math::lerp(min_angle, max_angle, t), 1.0 - Math::exp(-p_delta / smooth_time));
	// Clockwise as seen from the +axis side is a negative rotation around the axis.
	needle->set_basis(rest_basis * Basis(axis.normalized(), -Math::deg_to_rad(shown_angle)));
}

void GaugeNeedle::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_source", "source"), &GaugeNeedle::set_source);
	ClassDB::bind_method(D_METHOD("get_source"), &GaugeNeedle::get_source);
	ClassDB::bind_method(D_METHOD("set_min_value", "value"), &GaugeNeedle::set_min_value);
	ClassDB::bind_method(D_METHOD("get_min_value"), &GaugeNeedle::get_min_value);
	ClassDB::bind_method(D_METHOD("set_max_value", "value"), &GaugeNeedle::set_max_value);
	ClassDB::bind_method(D_METHOD("get_max_value"), &GaugeNeedle::get_max_value);
	ClassDB::bind_method(D_METHOD("set_min_angle", "degrees"), &GaugeNeedle::set_min_angle);
	ClassDB::bind_method(D_METHOD("get_min_angle"), &GaugeNeedle::get_min_angle);
	ClassDB::bind_method(D_METHOD("set_max_angle", "degrees"), &GaugeNeedle::set_max_angle);
	ClassDB::bind_method(D_METHOD("get_max_angle"), &GaugeNeedle::get_max_angle);
	ClassDB::bind_method(D_METHOD("set_axis", "axis"), &GaugeNeedle::set_axis);
	ClassDB::bind_method(D_METHOD("get_axis"), &GaugeNeedle::get_axis);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "source", PROPERTY_HINT_ENUM, "Speed (km/h),Engine RPM"), "set_source", "get_source");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "min_value"), "set_min_value", "get_min_value");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_value"), "set_max_value", "get_max_value");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "min_angle", PROPERTY_HINT_RANGE, String::utf8("-360,360,1,suffix:°")), "set_min_angle", "get_min_angle");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_angle", PROPERTY_HINT_RANGE, String::utf8("-360,360,1,suffix:°")), "set_max_angle", "get_max_angle");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "axis"), "set_axis", "get_axis");

	BIND_ENUM_CONSTANT(SOURCE_SPEED_KMH);
	BIND_ENUM_CONSTANT(SOURCE_ENGINE_RPM);
}
