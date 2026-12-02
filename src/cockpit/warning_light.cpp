#include "cockpit/warning_light.h"

#include <godot_cpp/classes/geometry_instance3d.hpp>
#include <godot_cpp/classes/label3d.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/core/math.hpp>

#include "vehicle/car_controller.h"

using namespace godot;

namespace {
constexpr double BULB_CHECK_SECONDS = 1.5;
constexpr double SEATBELT_SECONDS = 6.0; // the 1970s-80s buckle-up reminder
constexpr double BLINK_HZ = 4.0;
const Color DARK(0.12, 0.12, 0.12);
const Color DARK_LABEL(0.04, 0.04, 0.045); // an unlit lamp's print is barely visible
} // namespace

void WarningLight::_ready() {
	car = CarController::find_from(this);
	ERR_FAIL_NULL_MSG(car, "WarningLight must be inside a CarController.");
	// Under a PartCutter the lamp is the piece it cuts, which exists only once it is ready.
	if (!Object::cast_to<GeometryInstance3D>(get_parent()) && !Object::cast_to<Label3D>(get_parent())) {
		call_deferred("_setup");
		return;
	}
	_setup();
}

void WarningLight::_setup() {
	target = get_parent();
	if (!Object::cast_to<GeometryInstance3D>(target) && !Object::cast_to<Label3D>(target) && target) {
		target = target->get_node_or_null("Piece");
	}

	// A model's own lamp with its symbol printed in a texture (e.g. indicator arrows): keep the
	// texture and make the symbol glow. Plain meshes get a flat glowing colour instead.
	if (MeshInstance3D *mesh = Object::cast_to<MeshInstance3D>(target)) {
		Ref<StandardMaterial3D> original = mesh->get_active_material(0);
		if (original.is_valid() && original->get_texture(BaseMaterial3D::TEXTURE_ALBEDO).is_valid()) {
			lit_material = original->duplicate();
			lit_material->set_feature(BaseMaterial3D::FEATURE_EMISSION, true);
			lit_material->set_emission(color);
			lit_material->set_texture(BaseMaterial3D::TEXTURE_EMISSION, original->get_texture(BaseMaterial3D::TEXTURE_ALBEDO));
			lit_material->set_emission_energy_multiplier(1.6);
			keep_texture = true;
			return;
		}
	}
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
	// These run off the lighting circuit, so they work without the ignition.
	switch (kind) {
		case KIND_INDICATOR_LEFT:
			return car->is_indicator_lit(true);
		case KIND_INDICATOR_RIGHT:
			return car->is_indicator_lit(false);
		case KIND_HEADLIGHTS:
			return car->are_headlights_on() && !car->is_high_beam_on();
		case KIND_HIGH_BEAM:
			return car->is_high_beam_on();
		default:
			break;
	}
	// Dark with the ignition off; every bulb lights for a moment when it comes on.
	if (!car->is_ignition_on()) {
		return false;
	}
	if (car->get_ignition_time() < BULB_CHECK_SECONDS) {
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
		case KIND_SEATBELT:
			return car->get_ignition_time() < SEATBELT_SECONDS;
		case KIND_CHARGE:
			return !car->is_engine_running(); // no alternator charge
		case KIND_OIL:
			// No pressure with the engine stopped; thin hot oil (or worn bearings) can let it
			// flicker at idle.
			return !car->is_engine_running() || car->get_oil_pressure() < 0.85;
		case KIND_CHECK_ENGINE:
			return !car->is_engine_running() || car->get_engine_damage() > 0.15 || car->is_misfiring() || car->get_coolant_temp() > 118.0;
		default:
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
		label->set_modulate(p_lit ? color : DARK_LABEL);
	} else if (GeometryInstance3D *geometry = Object::cast_to<GeometryInstance3D>(target)) {
		// With the model's texture kept, unlit simply means its own material.
		geometry->set_material_override(p_lit ? lit_material : (keep_texture ? Ref<StandardMaterial3D>() : dark_material));
	}
}

void WarningLight::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_kind", "kind"), &WarningLight::set_kind);
	ClassDB::bind_method(D_METHOD("get_kind"), &WarningLight::get_kind);
	ClassDB::bind_method(D_METHOD("set_color", "color"), &WarningLight::set_color);
	ClassDB::bind_method(D_METHOD("get_color"), &WarningLight::get_color);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "kind", PROPERTY_HINT_ENUM, "Handbrake,ABS,Traction control,Stability control,Indicator left,Indicator right,Headlights,High beam,Charge (battery),Oil pressure,Check engine,Seat belt"), "set_kind", "get_kind");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "color"), "set_color", "get_color");

	BIND_ENUM_CONSTANT(KIND_HANDBRAKE);
	BIND_ENUM_CONSTANT(KIND_ABS);
	BIND_ENUM_CONSTANT(KIND_TRACTION_CONTROL);
	BIND_ENUM_CONSTANT(KIND_STABILITY_CONTROL);
	BIND_ENUM_CONSTANT(KIND_INDICATOR_LEFT);
	BIND_ENUM_CONSTANT(KIND_INDICATOR_RIGHT);
	BIND_ENUM_CONSTANT(KIND_HEADLIGHTS);
	BIND_ENUM_CONSTANT(KIND_HIGH_BEAM);
	BIND_ENUM_CONSTANT(KIND_CHARGE);
	BIND_ENUM_CONSTANT(KIND_OIL);
	BIND_ENUM_CONSTANT(KIND_CHECK_ENGINE);
	BIND_ENUM_CONSTANT(KIND_SEATBELT);
	ClassDB::bind_method(D_METHOD("_setup"), &WarningLight::_setup);
}
