#include "cockpit/car_mirror.h"

#include <godot_cpp/classes/quad_mesh.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/viewport_texture.hpp>
#include <godot_cpp/core/math.hpp>

#include "core/settings.h"
#include "vehicle/car_controller.h"

using namespace godot;

namespace {
constexpr int LOW_WIDTH = 256; // px
constexpr int HIGH_WIDTH = 512;
constexpr double SURFACE_LIFT = 0.002; // m in front of the glass
constexpr double MIN_DOOR_MIRROR_OFFSET = 0.5; // m from the centre line: further out = door mirror
constexpr double DOOR_MIRROR_OUTWARD = 0.15; // door mirrors look this far outward per metre back
} // namespace

void CarMirror::_ready() {
	MeshInstance3D *glass = Object::cast_to<MeshInstance3D>(get_parent());
	ERR_FAIL_NULL_MSG(glass, "CarMirror must be a child of the mirror glass MeshInstance3D.");
	car = CarController::find_from(this);
	const Transform3D car_inverse = car ? car->get_global_transform().affine_inverse() : Transform3D();
	ERR_FAIL_COND_MSG(!_measure_glass(car_inverse * glass->get_global_transform()), "CarMirror: the glass mesh has no backward-facing surface.");

	aim_normal = normal;
	const Node3D *head = car ? Object::cast_to<Node3D>(car->get_node_or_null("DriverHead")) : nullptr;
	if (head) {
		const Vector3 eye = head->get_position();
		const double outward = Math::abs(centre.x) > MIN_DOOR_MIRROR_OFFSET ? Math::sign(centre.x) * DOOR_MIRROR_OUTWARD : 0.0;
		const Vector3 wanted = Vector3(outward, -0.02, -1.0).normalized(); // back, slightly down
		const Vector3 incoming = (centre - eye).normalized();
		// The glass normal that reflects the eye line into the wanted direction bisects the two.
		aim_normal = (wanted - incoming).normalized();
	}

	// The mirror surface, placed over the glass. QuadMesh faces its local +Z.
	Ref<QuadMesh> quad;
	quad.instantiate();
	quad->set_size(size);
	surface = memnew(MeshInstance3D);
	surface->set_mesh(quad);
	surface->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	add_child(surface);
	const Basis surface_basis(across, normal.cross(across), normal); // columns: X, Y, Z
	const Transform3D surface_in_car(surface_basis, centre + normal * SURFACE_LIFT);
	surface->set_transform((car_inverse * get_global_transform()).affine_inverse() * surface_in_car);

	viewport = memnew(SubViewport);
	viewport->set_update_mode(SubViewport::UPDATE_DISABLED);
	add_child(viewport); // shares the main 3D world

	camera = memnew(Camera3D);
	camera->set_physics_interpolation_mode(PHYSICS_INTERPOLATION_MODE_OFF);
	camera->set_near(0.05);
	viewport->add_child(camera);
	camera->set_current(true);

	mirror_material.instantiate();
	mirror_material->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED);
	mirror_material->set_texture(BaseMaterial3D::TEXTURE_ALBEDO, viewport->get_texture());
	// A mirror shows the scene left-right reversed.
	mirror_material->set_uv1_scale(Vector3(-1, 1, 1));
	mirror_material->set_uv1_offset(Vector3(1, 0, 0));

	off_material.instantiate();
	off_material->set_albedo(Color(0.05, 0.06, 0.07));
	off_material->set_metallic(0.8);
	off_material->set_roughness(0.2);

	quality = Quality(int(settings::load("graphics", "mirror_quality", int(quality))));
	_apply_quality();
}

bool CarMirror::_measure_glass(const Transform3D &p_glass_to_car) {
	const MeshInstance3D *glass = Object::cast_to<MeshInstance3D>(get_parent());
	const Ref<Mesh> mesh = glass->get_mesh();
	if (mesh.is_null()) {
		return false;
	}
	// Normals need the inverse-transpose in case the model's nodes are scaled unevenly.
	const Basis normal_basis = p_glass_to_car.basis.inverse().transposed();

	// Facing direction: the average of the surface normals that point backward (mirrors look back).
	PackedVector3Array points;
	Vector3 normal_sum;
	for (int s = 0; s < mesh->get_surface_count(); s++) {
		const Array arrays = mesh->surface_get_arrays(s);
		const PackedVector3Array vertices = arrays[Mesh::ARRAY_VERTEX];
		const PackedVector3Array normals = arrays[Mesh::ARRAY_NORMAL];
		for (int i = 0; i < vertices.size(); i++) {
			points.push_back(p_glass_to_car.xform(vertices[i]));
			if (i < normals.size()) {
				const Vector3 n = normal_basis.xform(normals[i]).normalized();
				if (n.z < 0.0) {
					normal_sum += n;
				}
			}
		}
	}
	if (normal_sum.length_squared() < 0.0001 || points.is_empty()) {
		return false;
	}
	normal = normal_sum.normalized();
	across = Vector3(0, 1, 0).cross(normal);
	across = across.length_squared() > 0.0001 ? across.normalized() : Vector3(1, 0, 0);
	const Vector3 up = normal.cross(across);

	// Extent of the glass in its own plane; the surface sits on the front-most point.
	Vector3 low(1e9, 1e9, -1e9);
	Vector3 high(-1e9, -1e9, -1e9);
	for (const Vector3 &point : points) {
		const Vector3 projected(point.dot(across), point.dot(up), point.dot(normal));
		low.x = Math::min(low.x, projected.x);
		low.y = Math::min(low.y, projected.y);
		high.x = Math::max(high.x, projected.x);
		high.y = Math::max(high.y, projected.y);
		high.z = Math::max(high.z, projected.z);
	}
	size = Vector2(high.x - low.x, high.y - low.y);
	centre = across * (low.x + high.x) * 0.5 + up * (low.y + high.y) * 0.5 + normal * high.z;
	return size.x > 0.001 && size.y > 0.001;
}

void CarMirror::_unhandled_input(const Ref<InputEvent> &p_event) {
	// Every mirror receives the key, so they all cycle together.
	if (p_event->is_action_pressed("mirror_quality")) {
		set_quality(Quality((quality + 1) % 3));
		settings::save("graphics", "mirror_quality", int(quality));
	}
}

void CarMirror::_process(double p_delta) {
	if (!viewport || quality == QUALITY_OFF) {
		return;
	}

	// Follow the car's interpolated transform so the mirror image doesn't shake at speed.
	const Transform3D car_transform = car ? car->get_global_transform_interpolated() : Transform3D();
	const Vector3 world_centre = car_transform.xform(centre);
	const Vector3 world_normal = car_transform.basis.xform(aim_normal).normalized();

	const Camera3D *eye = get_viewport()->get_camera_3d();
	const bool in_cockpit = eye && eye->get_global_position().distance_to(world_centre) < eye_range;
	if (!in_cockpit && !always_render) {
		viewport->set_update_mode(SubViewport::UPDATE_DISABLED);
		return;
	}

	// Look where the driver's line of sight bounces off the glass.
	Vector3 direction = world_normal;
	if (in_cockpit) {
		direction = (world_centre - eye->get_global_position()).normalized().bounce(world_normal);
	}
	const Vector3 from = world_centre + world_normal * 0.01;
	camera->look_at_from_position(from, from + direction, car_transform.basis.get_column(1));
	camera->set_fov(fov);
	camera->set_far(draw_distance);

	if (quality == QUALITY_HIGH) {
		viewport->set_update_mode(SubViewport::UPDATE_ALWAYS);
	} else if (frame++ % 2 == 0) {
		viewport->set_update_mode(SubViewport::UPDATE_ONCE);
	}
}

Ref<Texture2D> CarMirror::get_texture() const {
	return viewport ? Ref<Texture2D>(viewport->get_texture()) : Ref<Texture2D>();
}

void CarMirror::set_quality(Quality p_value) {
	quality = p_value;
	if (viewport) {
		_apply_quality();
	}
}

void CarMirror::_apply_quality() {
	if (quality == QUALITY_OFF) {
		surface->set_material_override(off_material);
		viewport->set_update_mode(SubViewport::UPDATE_DISABLED);
		return;
	}
	const int width = quality == QUALITY_HIGH ? HIGH_WIDTH : LOW_WIDTH;
	viewport->set_size(Vector2i(width, Math::max(8, int(width * size.y / size.x))));
	surface->set_material_override(mirror_material);
}

void CarMirror::_bind_methods() {
	ClassDB::bind_method(D_METHOD("get_texture"), &CarMirror::get_texture);
	ClassDB::bind_method(D_METHOD("set_always_render", "enabled"), &CarMirror::set_always_render);
	ClassDB::bind_method(D_METHOD("get_always_render"), &CarMirror::get_always_render);
	ClassDB::bind_method(D_METHOD("set_quality", "quality"), &CarMirror::set_quality);
	ClassDB::bind_method(D_METHOD("get_quality"), &CarMirror::get_quality);
	ClassDB::bind_method(D_METHOD("set_fov", "fov"), &CarMirror::set_fov);
	ClassDB::bind_method(D_METHOD("get_fov"), &CarMirror::get_fov);
	ClassDB::bind_method(D_METHOD("set_draw_distance", "distance"), &CarMirror::set_draw_distance);
	ClassDB::bind_method(D_METHOD("get_draw_distance"), &CarMirror::get_draw_distance);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "quality", PROPERTY_HINT_ENUM, "Off,Low,High"), "set_quality", "get_quality");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "fov", PROPERTY_HINT_RANGE, String::utf8("5,60,0.5,suffix:°")), "set_fov", "get_fov");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "draw_distance", PROPERTY_HINT_RANGE, "10,2000,10,suffix:m"), "set_draw_distance", "get_draw_distance");

	BIND_ENUM_CONSTANT(QUALITY_OFF);
	BIND_ENUM_CONSTANT(QUALITY_LOW);
	BIND_ENUM_CONSTANT(QUALITY_HIGH);
}
