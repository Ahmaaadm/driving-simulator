#include "cockpit/cabin_light.h"

#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/core/math.hpp>

using namespace godot;

void CabinLight::_ready() {
	light = memnew(OmniLight3D);
	light->set_param(Light3D::PARAM_RANGE, light_range);
	light->set_param(Light3D::PARAM_ATTENUATION, 0.5); // soft: fills the cabin evenly
	light->set_param(Light3D::PARAM_SPECULAR, 0.15); // bounce light makes no sharp highlights
	light->set_shadow(false);
	light->set_color(color);
	light->set_param(Light3D::PARAM_ENERGY, 0.0);
	add_child(light);
}

void CabinLight::_process(double p_delta) {
	if (!light) {
		return;
	}
	DirectionalLight3D *sun = sun_ref.get();
	search_timer -= p_delta;
	if (!sun && search_timer <= 0.0) {
		search_timer = 1.0;
		const TypedArray<Node> suns = get_tree()->get_root()->find_children("*", "DirectionalLight3D", true, false);
		if (!suns.is_empty()) {
			sun = Object::cast_to<DirectionalLight3D>(suns[0]);
			sun_ref.set(sun);
		}
	}
	// As bright as the daylight outside: the sun's strength, less when it is low.
	double daylight = 0.0;
	if (sun && sun->is_visible_in_tree()) {
		const double height = Math::clamp(double(-sun->get_global_basis().get_column(2).y), 0.0, 1.0); // sun shines along -Z
		daylight = Math::clamp(double(sun->get_param(Light3D::PARAM_ENERGY)), 0.0, 1.5) * (0.35 + 0.65 * height);
	}
	light->set_param(Light3D::PARAM_ENERGY, energy * daylight);
	light->set_visible(daylight > 0.01);
}

void CabinLight::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_energy", "energy"), &CabinLight::set_energy);
	ClassDB::bind_method(D_METHOD("get_energy"), &CabinLight::get_energy);
	ClassDB::bind_method(D_METHOD("set_light_range", "range"), &CabinLight::set_light_range);
	ClassDB::bind_method(D_METHOD("get_light_range"), &CabinLight::get_light_range);
	ClassDB::bind_method(D_METHOD("set_color", "color"), &CabinLight::set_color);
	ClassDB::bind_method(D_METHOD("get_color"), &CabinLight::get_color);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "energy", PROPERTY_HINT_RANGE, "0,4,0.01"), "set_energy", "get_energy");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "light_range", PROPERTY_HINT_RANGE, "0.2,5,0.05,suffix:m"), "set_light_range", "get_light_range");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "color"), "set_color", "get_color");
}
