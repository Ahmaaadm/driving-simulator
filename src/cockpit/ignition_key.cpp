#include "cockpit/ignition_key.h"

#include <godot_cpp/classes/box_mesh.hpp>
#include <godot_cpp/classes/cylinder_mesh.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/classes/torus_mesh.hpp>
#include <godot_cpp/core/math.hpp>

#include "vehicle/car_controller.h"

using namespace godot;

namespace {
constexpr double TURN_SPEED = 900.0; // degrees per second: a quick flick of the wrist

Ref<StandardMaterial3D> material(const Color &p_color, double p_metallic, double p_roughness) {
	Ref<StandardMaterial3D> m;
	m.instantiate();
	m->set_albedo(p_color);
	m->set_metallic(p_metallic);
	m->set_roughness(p_roughness);
	return m;
}

MeshInstance3D *part(Node3D *p_parent, const Ref<Mesh> &p_mesh, const Ref<Material> &p_material, const Transform3D &p_transform) {
	MeshInstance3D *instance = memnew(MeshInstance3D);
	instance->set_mesh(p_mesh);
	instance->set_material_override(p_material);
	instance->set_transform(p_transform);
	instance->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	p_parent->add_child(instance);
	return instance;
}
} // namespace

void IgnitionKey::_ready() {
	car = CarController::find_from(this);
	ERR_FAIL_NULL_MSG(car, "IgnitionKey must be inside a CarController.");
	set_physics_interpolation_mode(PHYSICS_INTERPOLATION_MODE_OFF);

	// Local frame: +Z out of the barrel toward the driver, +Y up (the key's head stands upright at OFF).
	const Vector3 z = axis.normalized();
	const Vector3 up_hint = Math::abs(z.y) > 0.9 ? Vector3(0, 0, 1) : Vector3(0, 1, 0);
	const Vector3 x = up_hint.cross(z).normalized();
	const Vector3 y = z.cross(x);
	set_basis(Basis(x, y, z));

	pivot = memnew(Node3D);
	pivot->set_scale(Vector3(size, size, size));
	add_child(pivot);

	const Ref<StandardMaterial3D> plastic = material(Color(0.03, 0.03, 0.035), 0.0, 0.45);
	const Ref<StandardMaterial3D> steel = material(Color(0.78, 0.78, 0.76), 1.0, 0.25);

	// Blade: mostly inside the barrel, a few millimetres showing.
	Ref<BoxMesh> blade;
	blade.instantiate();
	blade->set_size(Vector3(0.0022, 0.0075, 0.03));
	part(pivot, blade, steel, Transform3D(Basis(), Vector3(0, 0, -0.008)));
	// Head: a flat plastic grip standing upright, with a metal collar where it meets the blade.
	Ref<BoxMesh> head;
	head.instantiate();
	head->set_size(Vector3(0.0065, 0.026, 0.024));
	part(pivot, head, plastic, Transform3D(Basis(), Vector3(0, 0, 0.019)));
	Ref<CylinderMesh> collar;
	collar.instantiate();
	collar->set_top_radius(0.0045);
	collar->set_bottom_radius(0.0045);
	collar->set_height(0.004);
	part(pivot, collar, steel, Transform3D(Basis(Vector3(1, 0, 0), Math::PI * 0.5), Vector3(0, 0, 0.007)));
	// Key ring through a hole at the end of the head, hanging down.
	Ref<TorusMesh> ring;
	ring.instantiate();
	ring->set_inner_radius(0.0085);
	ring->set_outer_radius(0.0105);
	part(pivot, ring, steel, Transform3D(Basis(Vector3(0, 0, 1), Math::PI * 0.5), Vector3(0, -0.006, 0.036)));
}

void IgnitionKey::_process(double p_delta) {
	if (!car || !pivot) {
		return;
	}
	double target = 0.0;
	switch (car->get_key_position()) {
		case CarController::KEY_OFF:
			target = 0.0;
			break;
		case CarController::KEY_ON:
			target = on_angle;
			break;
		case CarController::KEY_START:
			target = start_angle;
			break;
	}
	shown = Math::move_toward(shown, target, TURN_SPEED * p_delta);
	// Clockwise as the driver sees it: negative about the axis pointing at the driver.
	pivot->set_basis(Basis(Vector3(0, 0, 1), Math::deg_to_rad(-shown)).scaled(Vector3(size, size, size)));
}

void IgnitionKey::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_axis", "axis"), &IgnitionKey::set_axis);
	ClassDB::bind_method(D_METHOD("get_axis"), &IgnitionKey::get_axis);
	ClassDB::bind_method(D_METHOD("set_on_angle", "degrees"), &IgnitionKey::set_on_angle);
	ClassDB::bind_method(D_METHOD("get_on_angle"), &IgnitionKey::get_on_angle);
	ClassDB::bind_method(D_METHOD("set_start_angle", "degrees"), &IgnitionKey::set_start_angle);
	ClassDB::bind_method(D_METHOD("get_start_angle"), &IgnitionKey::get_start_angle);
	ClassDB::bind_method(D_METHOD("set_size", "scale"), &IgnitionKey::set_size);
	ClassDB::bind_method(D_METHOD("get_size"), &IgnitionKey::get_size);

	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "axis"), "set_axis", "get_axis");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "on_angle", PROPERTY_HINT_RANGE, String::utf8("0,180,1,suffix:°")), "set_on_angle", "get_on_angle");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "start_angle", PROPERTY_HINT_RANGE, String::utf8("0,180,1,suffix:°")), "set_start_angle", "get_start_angle");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "size", PROPERTY_HINT_RANGE, "0.2,3,0.05"), "set_size", "get_size");
}
