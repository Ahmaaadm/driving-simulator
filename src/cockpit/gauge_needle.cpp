#include "cockpit/gauge_needle.h"

#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/math.hpp>

#include "vehicle/car_controller.h"

using namespace godot;

void GaugeNeedle::_ready() {
	ERR_FAIL_COND_MSG(!rotator.setup(Object::cast_to<Node3D>(get_parent())),
			"GaugeNeedle must be the child of a needle node inside a CarController.");
	shown_angle = min_angle;
}

void GaugeNeedle::_process(double p_delta) {
	const CarController *car = rotator.get_car();
	if (!car) {
		return;
	}

	double value = 0.0;
	switch (source) {
		case SOURCE_SPEED_KMH:
			value = car->get_speed_kmh();
			break;
		case SOURCE_ENGINE_RPM:
			value = car->get_engine_rpm();
			break;
		case SOURCE_COOLANT_TEMP:
			value = car->get_coolant_gauge_temp();
			break;
		case SOURCE_FUEL:
			value = car->is_ignition_on() ? car->get_fuel_gauge() : 0.0; // the gauge needs power
			break;
		case SOURCE_OIL_PRESSURE:
			value = car->get_oil_pressure();
			break;
		case SOURCE_CLOCK_HOURS:
		case SOURCE_CLOCK_MINUTES: {
			const Dictionary now = Time::get_singleton()->get_time_dict_from_system();
			const double minutes = int(now["minute"]) + int(now["second"]) / 60.0;
			value = source == SOURCE_CLOCK_MINUTES ? minutes : Math::fmod(double(int(now["hour"])), 12.0) + minutes / 60.0;
		} break;
	}
	const double t = Math::clamp(Math::inverse_lerp(min_value, max_value, value), 0.0, 1.0);
	shown_angle = Math::lerp(shown_angle, Math::lerp(min_angle, max_angle, t), 1.0 - Math::exp(-p_delta / smooth_time));
	// Clockwise as seen from the +axis side is a negative rotation around the axis.
	rotator.apply(axis, -Math::deg_to_rad(shown_angle));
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

	ADD_PROPERTY(PropertyInfo(Variant::INT, "source", PROPERTY_HINT_ENUM, "Speed (km/h),Engine RPM,Coolant temperature,Fuel,Oil pressure,Clock hours,Clock minutes"), "set_source", "get_source");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "min_value"), "set_min_value", "get_min_value");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_value"), "set_max_value", "get_max_value");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "min_angle", PROPERTY_HINT_RANGE, String::utf8("-360,360,1,suffix:°")), "set_min_angle", "get_min_angle");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_angle", PROPERTY_HINT_RANGE, String::utf8("-360,360,1,suffix:°")), "set_max_angle", "get_max_angle");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "axis"), "set_axis", "get_axis");

	BIND_ENUM_CONSTANT(SOURCE_SPEED_KMH);
	BIND_ENUM_CONSTANT(SOURCE_ENGINE_RPM);
	BIND_ENUM_CONSTANT(SOURCE_COOLANT_TEMP);
	BIND_ENUM_CONSTANT(SOURCE_FUEL);
	BIND_ENUM_CONSTANT(SOURCE_OIL_PRESSURE);
	BIND_ENUM_CONSTANT(SOURCE_CLOCK_HOURS);
	BIND_ENUM_CONSTANT(SOURCE_CLOCK_MINUTES);
}
