#include "body/car_light.h"

#include <vector>

#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/omni_light3d.hpp>
#include <godot_cpp/classes/spot_light3d.hpp>
#include <godot_cpp/core/math.hpp>

#include "vehicle/car_controller.h"

using namespace godot;

namespace {
constexpr double FILAMENT_SECONDS = 0.04; // incandescent bulbs fade in and out, they don't snap
constexpr double TAIL_LEVEL = 0.3; // tail lights next to the brake lights
} // namespace

void CarLight::_ready() {
	car = CarController::find_from(this);
	ERR_FAIL_NULL_MSG(car, "CarLight must be inside a CarController.");
	// Now, not deferred: a lens may sit on a part that CarOpening moves to its hinge (third
	// brake light on the trunk lid), which would break the path. The material stays with it.
	_setup();
}

void CarLight::_setup() {
	// Lit copies of each lens material: the model's look, plus emission we can turn up.
	// A part is a lens mesh, or a node holding them (a PartCutter's cut-out pieces).
	std::vector<MeshInstance3D *> lenses;
	for (int i = 0; i < parts.size(); i++) {
		Node *node = get_node_or_null(parts[i]);
		MeshInstance3D *mesh = Object::cast_to<MeshInstance3D>(node);
		if (mesh && mesh->get_mesh().is_valid()) {
			lenses.push_back(mesh);
		} else if (node) {
			const TypedArray<Node> found = node->find_children("*", "MeshInstance3D", true, false);
			for (int k = 0; k < found.size(); k++) {
				lenses.push_back(Object::cast_to<MeshInstance3D>(found[k]));
			}
			if (found.is_empty()) {
				WARN_PRINT(vformat("CarLight: %s has no lens meshes.", parts[i]));
			}
		} else {
			WARN_PRINT(vformat("CarLight: %s not found.", parts[i]));
		}
	}
	for (MeshInstance3D *mesh : lenses) {
		for (int s = 0; s < mesh->get_surface_override_material_count(); s++) {
			Ref<BaseMaterial3D> original = mesh->get_active_material(s);
			Ref<BaseMaterial3D> lit;
			if (original.is_valid()) {
				lit = original->duplicate();
			} else {
				lit.instantiate();
			}
			lit->set_feature(BaseMaterial3D::FEATURE_EMISSION, true);
			lit->set_emission(color);
			lit->set_emission_energy_multiplier(0.0);
			if (glow_texture && lit->get_texture(BaseMaterial3D::TEXTURE_ALBEDO).is_valid()) {
				lit->set_texture(BaseMaterial3D::TEXTURE_EMISSION, lit->get_texture(BaseMaterial3D::TEXTURE_ALBEDO));
			}
			mesh->set_surface_override_material(s, lit);
			materials.push_back(lit);
		}
	}

	if (cast == CAST_SPOT) {
		SpotLight3D *spot = memnew(SpotLight3D);
		spot->set_param(Light3D::PARAM_RANGE, light_range);
		spot->set_param(Light3D::PARAM_SPOT_ANGLE, spot_angle);
		spot->set_param(Light3D::PARAM_SPOT_ATTENUATION, 0.6);
		spot->set_param(Light3D::PARAM_ATTENUATION, 0.6);
		light = spot;
	} else if (cast == CAST_OMNI) {
		OmniLight3D *omni = memnew(OmniLight3D);
		omni->set_param(Light3D::PARAM_RANGE, light_range);
		light = omni;
	}
	if (light) {
		light->set_color(color);
		light->set_shadow(shadows);
		light->set_param(Light3D::PARAM_ENERGY, 0.0);
		light->set_visible(false);
		add_child(light);
		// A light shines along its -Z; point that along `direction` (car space, we sit in car space).
		const Vector3 forward = direction.normalized();
		const Vector3 up = Math::abs(forward.y) > 0.9 ? Vector3(0, 0, 1) : Vector3(0, 1, 0);
		light->set_basis(Basis::looking_at(forward, up));
	}
}

double CarLight::get_level() const {
	if (!car) {
		return 0.0;
	}
	switch (kind) {
		case KIND_HEADLIGHT:
			return car->are_headlights_on() ? 1.0 : 0.0;
		case KIND_HIGH_BEAM:
			return car->is_high_beam_on() ? 1.0 : 0.0;
		case KIND_TAIL_BRAKE:
			return car->get_body().are_brake_lights_on() ? 1.0 : (car->are_headlights_on() ? TAIL_LEVEL : 0.0);
		case KIND_BRAKE:
			return car->get_body().are_brake_lights_on() ? 1.0 : 0.0;
		case KIND_REVERSE:
			return car->get_body().are_reverse_lights_on() ? 1.0 : 0.0;
		case KIND_INDICATOR_LEFT:
			return car->is_indicator_lit(true) ? 1.0 : 0.0;
		case KIND_INDICATOR_RIGHT:
			return car->is_indicator_lit(false) ? 1.0 : 0.0;
		case KIND_DOME:
			return car->get_opening(CarBody::OPENING_DRIVER_DOOR) > 0.02 ? 1.0 : 0.0;
	}
	return 0.0;
}

void CarLight::_process(double p_delta) {
	if (!car) {
		return;
	}
	const double level = get_level();
	const double before = shown;
	shown = shown < 0.0 ? level : Math::move_toward(shown, level, p_delta / FILAMENT_SECONDS);
	if (shown == before) {
		return;
	}
	for (const Ref<BaseMaterial3D> &material : materials) {
		material->set_emission_energy_multiplier(glow * shown);
	}
	if (light) {
		// Tail + brake: the lens glows dimly for the tail light, but only braking lights the road.
		const double cast_level = kind == KIND_TAIL_BRAKE ? Math::max(0.0, (shown - TAIL_LEVEL) / (1.0 - TAIL_LEVEL)) : shown;
		light->set_visible(cast_level > 0.001);
		light->set_param(Light3D::PARAM_ENERGY, light_energy * cast_level);
	}
}

void CarLight::_bind_methods() {
	ClassDB::bind_method(D_METHOD("_setup"), &CarLight::_setup);
	ClassDB::bind_method(D_METHOD("get_level"), &CarLight::get_level);
	ClassDB::bind_method(D_METHOD("set_kind", "kind"), &CarLight::set_kind);
	ClassDB::bind_method(D_METHOD("get_kind"), &CarLight::get_kind);
	ClassDB::bind_method(D_METHOD("set_parts", "parts"), &CarLight::set_parts);
	ClassDB::bind_method(D_METHOD("get_parts"), &CarLight::get_parts);
	ClassDB::bind_method(D_METHOD("set_color", "color"), &CarLight::set_color);
	ClassDB::bind_method(D_METHOD("get_color"), &CarLight::get_color);
	ClassDB::bind_method(D_METHOD("set_glow", "energy"), &CarLight::set_glow);
	ClassDB::bind_method(D_METHOD("get_glow"), &CarLight::get_glow);
	ClassDB::bind_method(D_METHOD("set_cast", "cast"), &CarLight::set_cast);
	ClassDB::bind_method(D_METHOD("get_cast"), &CarLight::get_cast);
	ClassDB::bind_method(D_METHOD("set_direction", "direction"), &CarLight::set_direction);
	ClassDB::bind_method(D_METHOD("get_direction"), &CarLight::get_direction);
	ClassDB::bind_method(D_METHOD("set_light_range", "range"), &CarLight::set_light_range);
	ClassDB::bind_method(D_METHOD("get_light_range"), &CarLight::get_light_range);
	ClassDB::bind_method(D_METHOD("set_light_energy", "energy"), &CarLight::set_light_energy);
	ClassDB::bind_method(D_METHOD("get_light_energy"), &CarLight::get_light_energy);
	ClassDB::bind_method(D_METHOD("set_spot_angle", "degrees"), &CarLight::set_spot_angle);
	ClassDB::bind_method(D_METHOD("get_spot_angle"), &CarLight::get_spot_angle);
	ClassDB::bind_method(D_METHOD("set_glow_texture", "on"), &CarLight::set_glow_texture);
	ClassDB::bind_method(D_METHOD("get_glow_texture"), &CarLight::get_glow_texture);
	ClassDB::bind_method(D_METHOD("set_shadows", "on"), &CarLight::set_shadows);
	ClassDB::bind_method(D_METHOD("get_shadows"), &CarLight::get_shadows);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "kind", PROPERTY_HINT_ENUM, "Headlight,High beam,Tail + brake,Brake,Reverse,Indicator left,Indicator right,Dome (door open)"), "set_kind", "get_kind");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "parts", PROPERTY_HINT_ARRAY_TYPE, "NodePath"), "set_parts", "get_parts");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "color"), "set_color", "get_color");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "glow", PROPERTY_HINT_RANGE, "0,32,0.1"), "set_glow", "get_glow");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "cast", PROPERTY_HINT_ENUM, "None,Spot,Omni"), "set_cast", "get_cast");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "direction"), "set_direction", "get_direction");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "light_range", PROPERTY_HINT_RANGE, "0.1,300,0.1,suffix:m"), "set_light_range", "get_light_range");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "light_energy", PROPERTY_HINT_RANGE, "0,32,0.1"), "set_light_energy", "get_light_energy");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "spot_angle", PROPERTY_HINT_RANGE, String::utf8("1,89,0.5,suffix:°")), "set_spot_angle", "get_spot_angle");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "glow_texture"), "set_glow_texture", "get_glow_texture");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "shadows"), "set_shadows", "get_shadows");

	BIND_ENUM_CONSTANT(KIND_HEADLIGHT);
	BIND_ENUM_CONSTANT(KIND_HIGH_BEAM);
	BIND_ENUM_CONSTANT(KIND_TAIL_BRAKE);
	BIND_ENUM_CONSTANT(KIND_BRAKE);
	BIND_ENUM_CONSTANT(KIND_REVERSE);
	BIND_ENUM_CONSTANT(KIND_INDICATOR_LEFT);
	BIND_ENUM_CONSTANT(KIND_INDICATOR_RIGHT);
	BIND_ENUM_CONSTANT(KIND_DOME);
	BIND_ENUM_CONSTANT(CAST_NONE);
	BIND_ENUM_CONSTANT(CAST_SPOT);
	BIND_ENUM_CONSTANT(CAST_OMNI);
}
