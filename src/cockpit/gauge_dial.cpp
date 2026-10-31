#include "cockpit/gauge_dial.h"

#include <godot_cpp/classes/label3d.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/core/math.hpp>

using namespace godot;

namespace {
const Color FACE_COLOR(0.03, 0.03, 0.035);
const Color RIM_COLOR(0.45, 0.45, 0.5);
const Color TICK_COLOR(0.95, 0.95, 0.95);
const Color RED_COLOR(0.95, 0.12, 0.08);
constexpr int FACE_SEGMENTS = 48;
} // namespace

void GaugeDial::_ready() {
	Ref<ImmediateMesh> mesh;
	mesh.instantiate();

	Ref<StandardMaterial3D> material;
	material.instantiate();
	material->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED); // backlit dials
	material->set_flag(BaseMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
	material->set_cull_mode(BaseMaterial3D::CULL_DISABLED);

	mesh->surface_begin(Mesh::PRIMITIVE_TRIANGLES, material);

	// Face and rim.
	for (int i = 0; i < FACE_SEGMENTS; i++) {
		const double a0 = 360.0 * i / FACE_SEGMENTS;
		const double a1 = 360.0 * (i + 1) / FACE_SEGMENTS;
		mesh->surface_set_color(FACE_COLOR);
		mesh->surface_add_vertex(Vector3());
		mesh->surface_add_vertex(_point(a0, radius));
		mesh->surface_add_vertex(_point(a1, radius));
		mesh->surface_set_color(RIM_COLOR);
		_quad(mesh, _point(a0, radius * 0.96, 0.0005), _point(a1, radius * 0.96, 0.0005), _point(a1, radius, 0.0005), _point(a0, radius, 0.0005));
	}

	// Ticks, raised slightly off the face so they never z-fight with it.
	const int steps_per_major = minor_ticks + 1;
	const int total_steps = int(Math::round((max_value - min_value) / major_step * steps_per_major));
	for (int i = 0; i <= total_steps; i++) {
		const double value = min_value + major_step * i / steps_per_major;
		const double angle = Math::lerp(min_angle, max_angle, Math::inverse_lerp(min_value, max_value, value));
		const bool major = i % steps_per_major == 0;
		const double inner = radius * (major ? 0.74 : 0.82);
		const double half_width = Math::deg_to_rad(major ? 1.6 : 0.9) * radius;
		const Vector3 direction = _point(angle, 1.0);
		const Vector3 side = Vector3(direction.y, -direction.x, 0.0) * half_width;
		const Vector3 lift(0, 0, 0.001);

		mesh->surface_set_color(red_from >= min_value && value >= red_from ? RED_COLOR : TICK_COLOR);
		_quad(mesh, direction * inner - side + lift, direction * inner + side + lift,
				direction * radius * 0.93 + side + lift, direction * radius * 0.93 - side + lift);

		if (major && (i / steps_per_major) % label_every == 0) {
			_label(String::num_int64(int64_t(Math::round(value / label_divisor))), direction * radius * 0.55 + lift, radius * 0.2);
		}
	}
	mesh->surface_end();

	MeshInstance3D *face = memnew(MeshInstance3D);
	face->set_mesh(mesh);
	face->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	add_child(face);

	_label(unit_text, Vector3(0, -radius * 0.45, 0.001), radius * 0.13);
}

Vector3 GaugeDial::_point(double p_angle_degrees, double p_radius, double p_z) const {
	// Clockwise from 12 o'clock as seen from +Z.
	const double angle = Math::deg_to_rad(p_angle_degrees);
	return Vector3(Math::sin(angle) * p_radius, Math::cos(angle) * p_radius, p_z);
}

void GaugeDial::_quad(const Ref<ImmediateMesh> &p_mesh, const Vector3 &p_a, const Vector3 &p_b, const Vector3 &p_c, const Vector3 &p_d) const {
	p_mesh->surface_add_vertex(p_a);
	p_mesh->surface_add_vertex(p_b);
	p_mesh->surface_add_vertex(p_c);
	p_mesh->surface_add_vertex(p_a);
	p_mesh->surface_add_vertex(p_c);
	p_mesh->surface_add_vertex(p_d);
}

void GaugeDial::_label(const String &p_text, const Vector3 &p_position, double p_height) {
	Label3D *label = memnew(Label3D);
	label->set_text(p_text);
	label->set_font_size(48);
	label->set_outline_size(0);
	label->set_pixel_size(p_height / 48.0);
	label->set_draw_flag(Label3D::FLAG_SHADED, false);
	label->set_draw_flag(Label3D::FLAG_DOUBLE_SIDED, false);
	label->set_modulate(TICK_COLOR);
	label->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	label->set_position(p_position);
	add_child(label);
}

void GaugeDial::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_radius", "value"), &GaugeDial::set_radius);
	ClassDB::bind_method(D_METHOD("get_radius"), &GaugeDial::get_radius);
	ClassDB::bind_method(D_METHOD("set_min_value", "value"), &GaugeDial::set_min_value);
	ClassDB::bind_method(D_METHOD("get_min_value"), &GaugeDial::get_min_value);
	ClassDB::bind_method(D_METHOD("set_max_value", "value"), &GaugeDial::set_max_value);
	ClassDB::bind_method(D_METHOD("get_max_value"), &GaugeDial::get_max_value);
	ClassDB::bind_method(D_METHOD("set_min_angle", "value"), &GaugeDial::set_min_angle);
	ClassDB::bind_method(D_METHOD("get_min_angle"), &GaugeDial::get_min_angle);
	ClassDB::bind_method(D_METHOD("set_max_angle", "value"), &GaugeDial::set_max_angle);
	ClassDB::bind_method(D_METHOD("get_max_angle"), &GaugeDial::get_max_angle);
	ClassDB::bind_method(D_METHOD("set_major_step", "value"), &GaugeDial::set_major_step);
	ClassDB::bind_method(D_METHOD("get_major_step"), &GaugeDial::get_major_step);
	ClassDB::bind_method(D_METHOD("set_minor_ticks", "value"), &GaugeDial::set_minor_ticks);
	ClassDB::bind_method(D_METHOD("get_minor_ticks"), &GaugeDial::get_minor_ticks);
	ClassDB::bind_method(D_METHOD("set_label_every", "value"), &GaugeDial::set_label_every);
	ClassDB::bind_method(D_METHOD("get_label_every"), &GaugeDial::get_label_every);
	ClassDB::bind_method(D_METHOD("set_label_divisor", "value"), &GaugeDial::set_label_divisor);
	ClassDB::bind_method(D_METHOD("get_label_divisor"), &GaugeDial::get_label_divisor);
	ClassDB::bind_method(D_METHOD("set_red_from", "value"), &GaugeDial::set_red_from);
	ClassDB::bind_method(D_METHOD("get_red_from"), &GaugeDial::get_red_from);
	ClassDB::bind_method(D_METHOD("set_unit_text", "text"), &GaugeDial::set_unit_text);
	ClassDB::bind_method(D_METHOD("get_unit_text"), &GaugeDial::get_unit_text);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "radius", PROPERTY_HINT_RANGE, "0.01,0.5,0.005,suffix:m"), "set_radius", "get_radius");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "min_value"), "set_min_value", "get_min_value");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_value"), "set_max_value", "get_max_value");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "min_angle", PROPERTY_HINT_RANGE, String::utf8("-360,360,1,suffix:°")), "set_min_angle", "get_min_angle");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_angle", PROPERTY_HINT_RANGE, String::utf8("-360,360,1,suffix:°")), "set_max_angle", "get_max_angle");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "major_step"), "set_major_step", "get_major_step");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "minor_ticks", PROPERTY_HINT_RANGE, "0,9"), "set_minor_ticks", "get_minor_ticks");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "label_every", PROPERTY_HINT_RANGE, "1,10"), "set_label_every", "get_label_every");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "label_divisor"), "set_label_divisor", "get_label_divisor");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "red_from"), "set_red_from", "get_red_from");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "unit_text"), "set_unit_text", "get_unit_text");
}
