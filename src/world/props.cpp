#include "world/props.h"

#include <godot_cpp/classes/box_shape3d.hpp>
#include <godot_cpp/classes/collision_shape3d.hpp>
#include <godot_cpp/classes/cylinder_mesh.hpp>
#include <godot_cpp/classes/cylinder_shape3d.hpp>
#include <godot_cpp/classes/geometry2d.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/classes/surface_tool.hpp>
#include <godot_cpp/core/math.hpp>

using namespace godot;

namespace props {
namespace {

Ref<StandardMaterial3D> material(const Color &p_colour, double p_roughness, double p_metallic = 0.0) {
	Ref<StandardMaterial3D> m;
	m.instantiate();
	m->set_albedo(p_colour);
	m->set_roughness(p_roughness);
	m->set_metallic(p_metallic);
	return m;
}

// One flat-shaded triangle, its normal facing away from p_inside.
void triangle(SurfaceTool *p_tool, Vector3 p_a, Vector3 p_b, Vector3 p_c, const Vector3 &p_inside) {
	Vector3 n = (p_b - p_a).cross(p_c - p_a);
	if (n.length_squared() < 1e-12) {
		return;
	}
	n.normalize();
	if (n.dot((p_a + p_b + p_c) / 3.0 - p_inside) < 0.0) {
		n = -n;
		SWAP(p_b, p_c);
	}
	// Godot's front faces wind clockwise seen from outside: emit a, c, b.
	for (const Vector3 &v : { p_a, p_c, p_b }) {
		p_tool->set_normal(n);
		p_tool->add_vertex(v);
	}
}

// A side profile (z along the car, y up), extruded across the car from -p_half to +p_half,
// with the top edges pulled in by p_tuck (a rounded shoulder) and the ends closed.
void extrude(SurfaceTool *p_tool, const PackedVector2Array &p_profile, double p_half, double p_tuck) {
	const int n = p_profile.size();
	Vector2 middle;
	double top = -1e9, bottom = 1e9;
	for (const Vector2 &p : p_profile) {
		middle += p / double(n);
		top = Math::max(top, double(p.y));
		bottom = Math::min(bottom, double(p.y));
	}
	const Vector3 inside(0, middle.y, middle.x);
	auto width_at = [&](double p_y) { return p_half - p_tuck * Math::smoothstep(bottom + (top - bottom) * 0.55, top, p_y); };
	// The two side faces.
	const PackedInt32Array triangles = Geometry2D::get_singleton()->triangulate_polygon(p_profile);
	for (const double side : { -1.0, 1.0 }) {
		for (int t = 0; t + 2 < triangles.size(); t += 3) {
			Vector3 v[3];
			for (int k = 0; k < 3; k++) {
				const Vector2 p = p_profile[triangles[t + k]];
				v[k] = Vector3(side * width_at(p.y), p.y, p.x);
			}
			triangle(p_tool, v[0], v[1], v[2], Vector3(0, v[0].y, v[0].z));
		}
	}
	// The skin round the profile: each edge a quad from side to side.
	for (int i = 0; i < n; i++) {
		const Vector2 a = p_profile[i], b = p_profile[(i + 1) % n];
		const Vector3 a0(-width_at(a.y), a.y, a.x), a1(width_at(a.y), a.y, a.x);
		const Vector3 b0(-width_at(b.y), b.y, b.x), b1(width_at(b.y), b.y, b.x);
		triangle(p_tool, a0, b0, a1, inside);
		triangle(p_tool, a1, b0, b1, inside);
	}
}

MeshInstance3D *mesh_from(SurfaceTool *p_tool, const Ref<StandardMaterial3D> &p_material) {
	MeshInstance3D *mesh = memnew(MeshInstance3D);
	mesh->set_mesh(p_tool->commit());
	mesh->set_material_override(p_material);
	return mesh;
}

MeshInstance3D *box(Node3D *p_parent, const Vector3 &p_size, const Vector3 &p_at, const Ref<StandardMaterial3D> &p_material) {
	Ref<SurfaceTool> tool;
	tool.instantiate();
	tool->begin(Mesh::PRIMITIVE_TRIANGLES);
	const Vector3 h = p_size * 0.5;
	const Vector3 c[8] = { Vector3(-h.x, -h.y, -h.z), Vector3(h.x, -h.y, -h.z), Vector3(h.x, h.y, -h.z), Vector3(-h.x, h.y, -h.z),
		Vector3(-h.x, -h.y, h.z), Vector3(h.x, -h.y, h.z), Vector3(h.x, h.y, h.z), Vector3(-h.x, h.y, h.z) };
	const int faces[6][4] = { { 0, 3, 2, 1 }, { 4, 5, 6, 7 }, { 0, 4, 7, 3 }, { 1, 2, 6, 5 }, { 3, 7, 6, 2 }, { 0, 1, 5, 4 } };
	for (const auto &f : faces) {
		triangle(tool.ptr(), c[f[0]] + p_at, c[f[1]] + p_at, c[f[2]] + p_at, p_at);
		triangle(tool.ptr(), c[f[0]] + p_at, c[f[2]] + p_at, c[f[3]] + p_at, p_at);
	}
	MeshInstance3D *mesh = mesh_from(tool.ptr(), p_material);
	p_parent->add_child(mesh);
	return mesh;
}

} // namespace

Color car_colour(int p_pick) {
	static const Color colours[] = { Color(0.72, 0.73, 0.74), Color(0.06, 0.06, 0.07), Color(0.88, 0.88, 0.86), Color(0.33, 0.34, 0.36),
		Color(0.1, 0.16, 0.32), Color(0.5, 0.06, 0.05), Color(0.55, 0.53, 0.5), Color(0.15, 0.25, 0.2), Color(0.62, 0.62, 0.64), Color(0.2, 0.2, 0.22) };
	return colours[((p_pick % 10) + 10) % 10];
}

StaticBody3D *parked_car(CarShape p_shape, const Color &p_paint, double p_length, double p_width) {
	StaticBody3D *body = memnew(StaticBody3D);
	body->set_meta("parked_car", true);
	body->set_meta("surface", "concrete");
	const double L = p_length, W = p_width, half = L * 0.5;
	// Profiles in fractions of the length (z from the back -0.5 to the front +0.5), heights in m.
	const double ride = 0.18;
	double belt = 0.92, roof = 1.42;
	PackedVector2Array lower, cabin;
	switch (p_shape) {
		case SHAPE_HATCH:
			belt = 0.9;
			roof = 1.45;
			lower = PackedVector2Array({ Vector2(-0.5, ride + 0.12), Vector2(-0.5, belt - 0.04), Vector2(-0.47, belt), Vector2(0.18, belt), Vector2(0.48, 0.72), Vector2(0.5, 0.5), Vector2(0.5, ride + 0.12), Vector2(0.44, ride), Vector2(-0.44, ride) });
			cabin = PackedVector2Array({ Vector2(-0.48, belt), Vector2(-0.42, roof), Vector2(0.02, roof + 0.02), Vector2(0.2, belt) });
			break;
		case SHAPE_SUV:
			belt = 1.12;
			roof = 1.82;
			lower = PackedVector2Array({ Vector2(-0.5, ride + 0.2), Vector2(-0.5, belt - 0.04), Vector2(-0.48, belt), Vector2(0.28, belt), Vector2(0.48, 1.0), Vector2(0.5, 0.75), Vector2(0.5, ride + 0.2), Vector2(0.44, ride + 0.06), Vector2(-0.44, ride + 0.06) });
			cabin = PackedVector2Array({ Vector2(-0.47, belt), Vector2(-0.45, roof), Vector2(0.15, roof), Vector2(0.3, belt) });
			break;
		default: // a saloon: bonnet, cabin, boot
			lower = PackedVector2Array({ Vector2(-0.5, ride + 0.14), Vector2(-0.5, 0.82), Vector2(-0.45, belt), Vector2(0.2, belt), Vector2(0.47, 0.8), Vector2(0.5, 0.6), Vector2(0.5, ride + 0.14), Vector2(0.44, ride), Vector2(-0.44, ride) });
			cabin = PackedVector2Array({ Vector2(-0.3, belt), Vector2(-0.16, roof), Vector2(0.06, roof + 0.01), Vector2(0.22, belt) });
			break;
	}
	for (int i = 0; i < lower.size(); i++) {
		lower.set(i, Vector2(lower[i].x * L, lower[i].y));
	}
	for (int i = 0; i < cabin.size(); i++) {
		cabin.set(i, Vector2(cabin[i].x * L, cabin[i].y));
	}
	const Ref<StandardMaterial3D> paint = material(p_paint, 0.32, 0.15);
	paint->set_feature(BaseMaterial3D::FEATURE_CLEARCOAT, true);
	const Ref<StandardMaterial3D> glass = material(Color(0.05, 0.07, 0.09), 0.06, 0.4);
	const Ref<StandardMaterial3D> trim = material(Color(0.04, 0.04, 0.045), 0.7);
	const Ref<StandardMaterial3D> tyre = material(Color(0.035, 0.035, 0.035), 0.92);
	const Ref<StandardMaterial3D> rim = material(Color(0.6, 0.61, 0.62), 0.35, 0.8);
	Ref<StandardMaterial3D> head = material(Color(0.9, 0.92, 0.95), 0.1, 0.2);
	Ref<StandardMaterial3D> tail = material(Color(0.5, 0.03, 0.02), 0.2);
	Ref<StandardMaterial3D> plate = material(Color(0.92, 0.92, 0.88), 0.5);

	Ref<SurfaceTool> tool;
	tool.instantiate();
	tool->begin(Mesh::PRIMITIVE_TRIANGLES);
	extrude(tool.ptr(), lower, W * 0.5, 0.06);
	body->add_child(mesh_from(tool.ptr(), paint));
	tool.instantiate();
	tool->begin(Mesh::PRIMITIVE_TRIANGLES);
	extrude(tool.ptr(), cabin, W * 0.5 - 0.06, 0.16);
	body->add_child(mesh_from(tool.ptr(), glass));
	// A roof skin over the glass (pillars and roof in the body colour), thin.
	{
		PackedVector2Array skin;
		const Vector2 a = cabin[1], b = cabin[2];
		skin.push_back(a + Vector2(-0.02, -0.03));
		skin.push_back(a + Vector2(0.0, 0.015));
		skin.push_back(b + Vector2(0.0, 0.015));
		skin.push_back(b + Vector2(0.02, -0.03));
		tool.instantiate();
		tool->begin(Mesh::PRIMITIVE_TRIANGLES);
		extrude(tool.ptr(), skin, W * 0.5 - 0.2, 0.02);
		body->add_child(mesh_from(tool.ptr(), paint));
	}
	// Bumpers, lights, plates, mirrors.
	const double bumper_y = ride + 0.3;
	box(body, Vector3(W - 0.04, 0.16, 0.08), Vector3(0, bumper_y, half - 0.02), trim);
	box(body, Vector3(W - 0.04, 0.16, 0.08), Vector3(0, bumper_y, -half + 0.02), trim);
	box(body, Vector3(0.52, 0.11, 0.02), Vector3(0, bumper_y + 0.16, half + 0.005), plate);
	box(body, Vector3(0.52, 0.11, 0.02), Vector3(0, bumper_y + 0.2, -half - 0.005), plate);
	const double light_y = lower[lower.size() - 4].y - 0.12;
	for (const double side : { -1.0, 1.0 }) {
		box(body, Vector3(0.34, 0.1, 0.04), Vector3(side * (W * 0.5 - 0.25), Math::min(light_y, 0.72), half * 0.995), head);
		box(body, Vector3(0.36, 0.12, 0.04), Vector3(side * (W * 0.5 - 0.24), belt - 0.16, -half * 0.995), tail);
		box(body, Vector3(0.16, 0.1, 0.06), Vector3(side * (W * 0.5 + 0.06), belt + 0.06, cabin[3].x - 0.12), paint);
	}
	// Wheels.
	Ref<CylinderMesh> wheel;
	wheel.instantiate();
	const double radius = p_shape == SHAPE_SUV ? 0.38 : 0.32;
	wheel->set_top_radius(radius);
	wheel->set_bottom_radius(radius);
	wheel->set_height(0.22);
	wheel->set_radial_segments(18);
	Ref<CylinderMesh> hub;
	hub.instantiate();
	hub->set_top_radius(radius * 0.62);
	hub->set_bottom_radius(radius * 0.62);
	hub->set_height(0.23);
	hub->set_radial_segments(12);
	const double axle = L * 0.5 - (p_shape == SHAPE_HATCH ? 0.68 : 0.82);
	for (const double side : { -1.0, 1.0 }) {
		for (const double end : { -1.0, 1.0 }) {
			const Transform3D at(Basis(Vector3(0, 0, 1), Math::PI * 0.5), Vector3(side * (W * 0.5 - 0.13), radius, end * axle));
			MeshInstance3D *w = memnew(MeshInstance3D);
			w->set_mesh(wheel);
			w->set_material_override(tyre);
			w->set_transform(at);
			body->add_child(w);
			MeshInstance3D *h = memnew(MeshInstance3D);
			h->set_mesh(hub);
			h->set_material_override(rim);
			h->set_transform(at);
			body->add_child(h);
		}
	}
	// Collision: the lower body and the cabin.
	Ref<BoxShape3D> lower_shape;
	lower_shape.instantiate();
	lower_shape->set_size(Vector3(W, belt - 0.08, L));
	CollisionShape3D *c1 = memnew(CollisionShape3D);
	c1->set_shape(lower_shape);
	c1->set_position(Vector3(0, 0.08 + (belt - 0.08) * 0.5, 0));
	body->add_child(c1);
	Ref<BoxShape3D> cabin_shape;
	cabin_shape.instantiate();
	cabin_shape->set_size(Vector3(W - 0.3, roof - belt, cabin[3].x - cabin[0].x));
	CollisionShape3D *c2 = memnew(CollisionShape3D);
	c2->set_shape(cabin_shape);
	c2->set_position(Vector3(0, (belt + roof) * 0.5, (cabin[3].x + cabin[0].x) * 0.5));
	body->add_child(c2);
	return body;
}

RigidBody3D *cone() {
	RigidBody3D *body = memnew(RigidBody3D);
	body->set_mass(1.2);
	body->set_meta("cone", true);
	const Ref<StandardMaterial3D> orange = material(Color(1.0, 0.33, 0.05), 0.6);
	const Ref<StandardMaterial3D> white = material(Color(0.95, 0.95, 0.95), 0.3);
	const Ref<StandardMaterial3D> black = material(Color(0.05, 0.05, 0.05), 0.9);
	Ref<CylinderMesh> shell;
	shell.instantiate();
	shell->set_top_radius(0.025);
	shell->set_bottom_radius(0.15);
	shell->set_height(0.48);
	MeshInstance3D *m = memnew(MeshInstance3D);
	m->set_mesh(shell);
	m->set_material_override(orange);
	m->set_position(Vector3(0, 0.27, 0));
	body->add_child(m);
	Ref<CylinderMesh> band;
	band.instantiate();
	band->set_top_radius(0.075);
	band->set_bottom_radius(0.1);
	band->set_height(0.09);
	MeshInstance3D *b = memnew(MeshInstance3D);
	b->set_mesh(band);
	b->set_material_override(white);
	b->set_position(Vector3(0, 0.25, 0));
	body->add_child(b);
	box(body, Vector3(0.36, 0.03, 0.36), Vector3(0, 0.015, 0), black);
	Ref<CylinderShape3D> shape;
	shape.instantiate();
	shape->set_radius(0.13);
	shape->set_height(0.5);
	CollisionShape3D *c = memnew(CollisionShape3D);
	c->set_shape(shape);
	c->set_position(Vector3(0, 0.25, 0));
	body->add_child(c);
	body->set_center_of_mass_mode(RigidBody3D::CENTER_OF_MASS_MODE_CUSTOM);
	body->set_center_of_mass(Vector3(0, 0.1, 0));
	return body;
}

} // namespace props
