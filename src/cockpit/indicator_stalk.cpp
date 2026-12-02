#include "cockpit/indicator_stalk.h"

#include <godot_cpp/core/math.hpp>

#include "vehicle/car_controller.h"

using namespace godot;

namespace {
constexpr double FLICK_SECONDS = 0.05;
} // namespace

void IndicatorStalk::_ready() {
	car = CarController::find_from(this);
	stalk = Object::cast_to<Node3D>(get_parent());
	ERR_FAIL_COND_MSG(!car || !stalk, "IndicatorStalk must be the child of the stalk's node inside a CarController.");
	stalk->set_physics_interpolation_mode(PHYSICS_INTERPOLATION_MODE_OFF);
	rest = stalk->get_basis();
}

void IndicatorStalk::_process(double p_delta) {
	if (!car || !stalk) {
		return;
	}
	const CarBody &body = car->get_body();
	// The stalk shows the indicator chosen, not the hazards (a separate switch).
	double wanted = 0.0;
	if (!body.are_hazards_on()) {
		wanted = body.is_indicating_left() ? -1.0 : (body.is_indicating_right() ? 1.0 : 0.0);
	}
	const double follow = 1.0 - Math::exp(-p_delta / FLICK_SECONDS);
	turn = Math::lerp(turn, wanted, follow);
	beam = Math::lerp(beam, car->is_high_beam_on() ? 1.0 : 0.0, follow);
	// Rotations in car space, applied around the stalk's own origin (its parent is the car).
	const Basis tilt = Basis(axis.normalized(), Math::deg_to_rad(turn_angle * turn)) *
			Basis(beam_axis.normalized(), Math::deg_to_rad(beam_angle * beam));
	stalk->set_basis(tilt * rest);
}

void IndicatorStalk::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_axis", "axis"), &IndicatorStalk::set_axis);
	ClassDB::bind_method(D_METHOD("get_axis"), &IndicatorStalk::get_axis);
	ClassDB::bind_method(D_METHOD("set_turn_angle", "degrees"), &IndicatorStalk::set_turn_angle);
	ClassDB::bind_method(D_METHOD("get_turn_angle"), &IndicatorStalk::get_turn_angle);
	ClassDB::bind_method(D_METHOD("set_beam_axis", "axis"), &IndicatorStalk::set_beam_axis);
	ClassDB::bind_method(D_METHOD("get_beam_axis"), &IndicatorStalk::get_beam_axis);
	ClassDB::bind_method(D_METHOD("set_beam_angle", "degrees"), &IndicatorStalk::set_beam_angle);
	ClassDB::bind_method(D_METHOD("get_beam_angle"), &IndicatorStalk::get_beam_angle);

	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "axis"), "set_axis", "get_axis");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "turn_angle", PROPERTY_HINT_RANGE, String::utf8("-30,30,0.5,suffix:°")), "set_turn_angle", "get_turn_angle");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "beam_axis"), "set_beam_axis", "get_beam_axis");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "beam_angle", PROPERTY_HINT_RANGE, String::utf8("-30,30,0.5,suffix:°")), "set_beam_angle", "get_beam_angle");
}
