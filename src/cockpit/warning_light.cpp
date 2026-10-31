#include "cockpit/warning_light.h"

#include <godot_cpp/classes/geometry_instance3d.hpp>
#include <godot_cpp/classes/label3d.hpp>
#include <godot_cpp/core/math.hpp>

#include "vehicle/car_controller.h"

using namespace godot;

namespace {
constexpr double BULB_CHECK_SECONDS = 1.5;
constexpr double BLINK_HZ = 4.0;
const Color DARK(0.12, 0.12, 0.12);
} // namespace

void WarningLight::_ready() {
	car = CarController::find_from(this);
	target = get_parent();
	ERR_FAIL_NULL_MSG(car, "WarningLight must be inside a CarController.");

	lit_material.instantiate();
	lit_material->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED);
	lit_material->set_albedo(color);
	dark_material.instantiate();
	dark_material->set_albedo(DARK);
}

void WarningLight::_process(double p_delta) {
	time += p_delta;
	if (car) {
		_show(_is_lit());
	}
}

bool WarningLight::_is_lit() const {
	if (time < BULB_CHECK_SECONDS) {
		return true;
	}

	bool enabled = true;
	bool active = false;
	switch (kind) {
		case KIND_HANDBRAKE:
			return car->is_handbrake_on();
		case KIND_ABS:
			enabled = car->get_abs_enabled();
			active = car->is_abs_active();
			break;
		case KIND_TRACTION_CONTROL:
			enabled = car->get_tc_enabled();
			active = car->is_tc_active();
			break;
		case KIND_STABILITY_CONTROL:
			enabled = car->get_esc_enabled();
			active = car->is_esc_active();
			break;
	}
	if (!enabled) {
		return true;
	}
	return active && Math::fmod(time * BLINK_HZ, 1.0) < 0.5;
}

void WarningLight::_show(bool p_lit) {
	if (int(p_lit) == shown) {
		return;
	}
	shown = int(p_lit);

	if (Label3D *label = Object::cast_to<Label3D>(target)) {
		label->set_modulate(p_lit ? color : DARK);
	} else if (GeometryInstance3D *geometry = Object::cast_to<GeometryInstance3D>(target)) {
		geometry->set_material_override(p_lit ? lit_material : dark_material);
	}
}

void WarningLight::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_kind", "kind"), &WarningLight::set_kind);
	ClassDB::bind_method(D_METHOD("get_kind"), &WarningLight::get_kind);
	ClassDB::bind_method(D_METHOD("set_color", "color"), &WarningLight::set_color);
	ClassDB::bind_method(D_METHOD("get_color"), &WarningLight::get_color);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "kind", PROPERTY_HINT_ENUM, "Handbrake,ABS,Traction control,Stability control"), "set_kind", "get_kind");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "color"), "set_color", "get_color");

	BIND_ENUM_CONSTANT(KIND_HANDBRAKE);
	BIND_ENUM_CONSTANT(KIND_ABS);
	BIND_ENUM_CONSTANT(KIND_TRACTION_CONTROL);
	BIND_ENUM_CONSTANT(KIND_STABILITY_CONTROL);
}
