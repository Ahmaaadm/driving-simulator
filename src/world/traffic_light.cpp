#include "world/traffic_light.h"

#include <godot_cpp/classes/box_mesh.hpp>
#include <godot_cpp/classes/cylinder_mesh.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/omni_light3d.hpp>
#include <godot_cpp/classes/sphere_mesh.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/math.hpp>

using namespace godot;

namespace {
const Color LAMP_COLORS[3] = { Color(0.15, 1.0, 0.35), Color(1.0, 0.62, 0.08), Color(1.0, 0.08, 0.05) };
} // namespace

void TrafficLight::_ready() {
	add_to_group("traffic_lights");
	// The pole, the head on top facing the traffic (this node's +Z), the three lamps in it.
	Ref<StandardMaterial3D> metal;
	metal.instantiate();
	metal->set_albedo(Color(0.18, 0.19, 0.2));
	metal->set_roughness(0.5);
	metal->set_metallic(0.6);
	Ref<CylinderMesh> pole_mesh;
	pole_mesh.instantiate();
	pole_mesh->set_top_radius(0.06);
	pole_mesh->set_bottom_radius(0.07);
	pole_mesh->set_height(3.0);
	pole_mesh->set_radial_segments(10);
	MeshInstance3D *pole = memnew(MeshInstance3D);
	pole->set_mesh(pole_mesh);
	pole->set_material_override(metal);
	pole->set_position(Vector3(0, 1.5, 0));
	add_child(pole);
	Ref<BoxMesh> head_mesh;
	head_mesh.instantiate();
	head_mesh->set_size(Vector3(0.34, 0.92, 0.22));
	MeshInstance3D *head = memnew(MeshInstance3D);
	head->set_mesh(head_mesh);
	head->set_material_override(metal);
	head->set_position(Vector3(0, 3.35, 0));
	add_child(head);
	Ref<SphereMesh> lamp_mesh;
	lamp_mesh.instantiate();
	lamp_mesh->set_radius(0.1);
	lamp_mesh->set_height(0.12);
	lamp_mesh->set_radial_segments(14);
	lamp_mesh->set_rings(6);
	for (int i = 0; i < 3; i++) {
		lamps[i].instantiate();
		lamps[i]->set_albedo(LAMP_COLORS[i] * 0.15);
		lamps[i]->set_emission(LAMP_COLORS[i]);
		lamps[i]->set_feature(BaseMaterial3D::FEATURE_EMISSION, true);
		lamps[i]->set_emission_energy_multiplier(0.0);
		MeshInstance3D *lamp = memnew(MeshInstance3D);
		lamp->set_mesh(lamp_mesh);
		lamp->set_material_override(lamps[i]);
		// Red on top, amber, green at the bottom; just proud of the head's face.
		lamp->set_position(Vector3(0, 3.35 + 0.28 * (i - 1), 0.11));
		add_child(lamp);
		// A visor over each lamp.
		Ref<BoxMesh> visor_mesh;
		visor_mesh.instantiate();
		visor_mesh->set_size(Vector3(0.24, 0.015, 0.14));
		MeshInstance3D *visor = memnew(MeshInstance3D);
		visor->set_mesh(visor_mesh);
		visor->set_material_override(metal);
		visor->set_position(Vector3(0, 3.35 + 0.28 * (i - 1) + 0.11, 0.17));
		add_child(visor);
	}
	set_process(!Engine::get_singleton()->is_editor_hint());
}

void TrafficLight::_show(State p_state) {
	if (shown && p_state == state) {
		return;
	}
	state = p_state;
	shown = true;
	const int lit = p_state == GREEN ? 0 : (p_state == AMBER ? 1 : 2);
	for (int i = 0; i < 3; i++) {
		lamps[i]->set_emission_energy_multiplier(i == lit ? 4.0 : 0.0);
		lamps[i]->set_albedo(LAMP_COLORS[i] * (i == lit ? 0.8f : 0.12f));
	}
}

void TrafficLight::_process(double p_delta) {
	const double cycle = GREEN_TIME + AMBER_TIME + RED_TIME;
	const double t = Math::fposmod(Time::get_singleton()->get_ticks_msec() / 1000.0 + phase, cycle);
	_show(t < GREEN_TIME ? GREEN : (t < GREEN_TIME + AMBER_TIME ? AMBER : RED));
}

Vector3 TrafficLight::get_stop_point() const {
	return get_global_transform().xform(stop_local);
}

Vector3 TrafficLight::get_stop_direction() const {
	return -get_global_basis().get_column(2).normalized(); // the traffic drives toward the head's face, so along -Z
}

void TrafficLight::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_phase", "seconds"), &TrafficLight::set_phase);
	ClassDB::bind_method(D_METHOD("get_phase"), &TrafficLight::get_phase);
	ClassDB::bind_method(D_METHOD("is_red"), &TrafficLight::is_red);
	ClassDB::bind_method(D_METHOD("get_stop_point"), &TrafficLight::get_stop_point);
	ClassDB::bind_method(D_METHOD("get_stop_direction"), &TrafficLight::get_stop_direction);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "phase", PROPERTY_HINT_NONE, "suffix:s"), "set_phase", "get_phase");
}
