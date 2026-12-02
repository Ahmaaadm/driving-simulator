#include "cockpit/car_mirror.h"

#include "camera/fpv_camera.h"

#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/viewport_texture.hpp>
#include <godot_cpp/core/math.hpp>

#include "core/settings.h"
#include "vehicle/car_controller.h"

using namespace godot;

namespace {
constexpr int LOW_WIDTH = 320; // px
constexpr int HIGH_WIDTH = 640;
constexpr double PASSENGER_CONVEX = 1.4; // a convex door mirror's view, x a flat one's
constexpr double REVERSE_DIP = Math::deg_to_rad(9.0); // the passenger mirror's tilt in reverse
constexpr double REFLECTANCE = 0.85;
constexpr double HOUSING_CLEARANCE = 0.12; // m past the glass before the reflection starts
constexpr int MIRROR_SURFACE_LAYER = 19; // mirror cameras don't see mirror surfaces
constexpr double SURFACE_LIFT = 0.002; // m in front of the glass
constexpr double MIN_DOOR_MIRROR_OFFSET = 0.5; // m from the centre line: further out = door mirror
constexpr double DOOR_MIRROR_OUTWARD = 0.05; // door mirrors look this far outward per metre back (the flank just in view)
} // namespace

MeshInstance3D *CarMirror::_glass() const {
	// The glass mesh is the parent, or the piece a PartCutter parent cut out of a merged mesh.
	MeshInstance3D *glass = Object::cast_to<MeshInstance3D>(get_parent());
	if (!glass && get_parent()) {
		glass = Object::cast_to<MeshInstance3D>(get_parent()->get_node_or_null("Piece"));
	}
	return glass;
}

void CarMirror::_ready() {
	if (!Object::cast_to<MeshInstance3D>(get_parent())) {
		call_deferred("_setup"); // under a PartCutter: its piece is cut after we are ready
		return;
	}
	_setup();
}

void CarMirror::_setup() {
	MeshInstance3D *glass = _glass();
	ERR_FAIL_NULL_MSG(glass, "CarMirror must be a child of the mirror glass MeshInstance3D (or of a PartCutter).");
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
	door_mirror = Math::abs(centre.x) > MIN_DOOR_MIRROR_OFFSET;
	// The passenger's side is the one away from the driver (left- or right-hand drive).
	const double driver_x = head ? head->get_position().x : 0.4;
	passenger_side = door_mirror && Math::sign(centre.x) != Math::sign(driver_x);
	convex_now = convex > 0.0 ? convex : (passenger_side ? PASSENGER_CONVEX : 1.0);

	// The mirror surface: a copy of the glass itself (so it fits the housing exactly) with
	// texture coordinates projected onto the glass plane, just in front of the original.
	surface = memnew(MeshInstance3D);
	surface->set_mesh(_build_surface(car_inverse * glass->get_global_transform()));
	surface->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	surface->set_layer_mask(1u << (MIRROR_SURFACE_LAYER - 1));
	add_child(surface);
	surface->set_transform((car_inverse * get_global_transform()).affine_inverse() * (car_inverse * glass->get_global_transform()));

	viewport = memnew(SubViewport);
	viewport->set_update_mode(SubViewport::UPDATE_DISABLED);
	add_child(viewport); // shares the main 3D world

	camera = memnew(Camera3D);
	camera->set_physics_interpolation_mode(PHYSICS_INTERPOLATION_MODE_OFF);
	camera->set_near(0.05);
	camera->set_projection(Camera3D::PROJECTION_FRUSTUM);
	camera->set_cull_mask_value(MIRROR_SURFACE_LAYER, false);
	viewport->add_child(camera);
	camera->set_current(true);

	mirror_material.instantiate();
	mirror_material->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED);
	mirror_material->set_texture(BaseMaterial3D::TEXTURE_ALBEDO, viewport->get_texture());
	mirror_material->set_albedo(Color(REFLECTANCE, REFLECTANCE, REFLECTANCE));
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
	const MeshInstance3D *glass = _glass();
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
	up = normal.cross(across);

	// Extent of the glass in its own plane; the surface sits on the front-most point.
	Vector3 lowest(1e9, 1e9, -1e9);
	Vector3 high(-1e9, -1e9, -1e9);
	for (const Vector3 &point : points) {
		const Vector3 projected(point.dot(across), point.dot(up), point.dot(normal));
		lowest.x = Math::min(lowest.x, projected.x);
		lowest.y = Math::min(lowest.y, projected.y);
		high.x = Math::max(high.x, projected.x);
		high.y = Math::max(high.y, projected.y);
		high.z = Math::max(high.z, projected.z);
	}
	low = Vector2(lowest.x, lowest.y);
	size = Vector2(high.x - lowest.x, high.y - lowest.y);
	centre = across * (lowest.x + high.x) * 0.5 + up * (lowest.y + high.y) * 0.5 + normal * high.z;
	return size.x > 0.001 && size.y > 0.001;
}

Ref<ArrayMesh> CarMirror::_build_surface(const Transform3D &p_glass_to_car) const {
	const MeshInstance3D *glass = _glass();
	const Ref<Mesh> source = glass->get_mesh();
	// The lift is in car metres; the glass's own space may be scaled.
	const Vector3 lift = p_glass_to_car.affine_inverse().basis.xform(normal * SURFACE_LIFT);

	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	for (int s = 0; s < source->get_surface_count(); s++) {
		Array arrays = source->surface_get_arrays(s);
		PackedVector3Array vertices = arrays[Mesh::ARRAY_VERTEX];
		PackedVector2Array uvs;
		uvs.resize(vertices.size());
		for (int i = 0; i < vertices.size(); i++) {
			const Vector3 point = p_glass_to_car.xform(vertices[i]);
			// Texture top-left is the glass's top-left as the driver sees it.
			uvs.set(i, Vector2((point.dot(across) - low.x) / size.x, 1.0 - (point.dot(up) - low.y) / size.y));
			vertices.set(i, vertices[i] + lift);
		}
		arrays[Mesh::ARRAY_VERTEX] = vertices;
		arrays[Mesh::ARRAY_TEX_UV] = uvs;
		mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
	}
	return mesh;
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

	// The passenger mirror dips toward the kerb while reversing (cars with the feature).
	const bool dip_now = passenger_side && car && car->get_mirror_reverse_dip() && car->is_in_reverse();
	dip = Math::move_toward(dip, dip_now ? REVERSE_DIP : 0.0, p_delta * REVERSE_DIP / 1.2); // its motor takes ~1 s
	Vector3 aim = aim_normal;
	if (adjust != Vector2()) {
		// The driver's adjustment: turned about the car's up (left / right) and the glass's
		// horizontal (up / down). The glass turns half the angle the view does.
		const Vector3 hinge = Vector3(0, 1, 0).cross(aim).normalized();
		aim = aim.rotated(Vector3(0, 1, 0), adjust.x * 0.5).rotated(hinge, adjust.y * 0.5).normalized();
	}
	if (dip > 0.0) {
		// Tilt the glass about its horizontal axis, whichever way makes the view look lower.
		const Vector3 hinge = Vector3(0, 1, 0).cross(aim_normal).normalized();
		const Vector3 incoming = (centre - car_transform.affine_inverse().xform(_head_position(car_transform))).normalized();
		const Vector3 a1 = aim.rotated(hinge, dip), a2 = aim.rotated(hinge, -dip);
		aim = incoming.bounce(a1).y < incoming.bounce(a2).y ? a1 : a2;
	}
	const Vector3 n = car_transform.basis.xform(aim).normalized();

	// A true reflection: the eye mirrored through the glass plane looks back through the glass,
	// whose outline is the frustum's window (the near plane lies on the glass).
	// The driver's eye without the camera's shake, placed with this frame's car transform: the
	// camera's own position carries road and engine vibration (and may be a frame old), which
	// made the reflection tremble in the glass.
	Vector3 eye_position = _head_position(car_transform);
	if (in_cockpit) {
		const FPVCamera *fpv = Object::cast_to<FPVCamera>(eye);
		eye_position = fpv && fpv->has_steady_eye() ? car_transform.xform(fpv->get_steady_eye()) : eye->get_global_position();
	}
	const double d = (eye_position - world_centre).dot(n);
	if (d < 0.02) {
		viewport->set_update_mode(SubViewport::UPDATE_DISABLED); // behind the glass: nothing to see
		return;
	}
	const Vector3 reflected = eye_position - n * (2.0 * d);
	const Vector3 forward = n; // the reflected eye looks toward the driver's side, through the glass
	Vector3 glass_up = car_transform.basis.xform(up).normalized();
	glass_up = (glass_up - forward * glass_up.dot(forward)).normalized();
	const Vector3 z_axis = -forward;
	const Vector3 x_axis = glass_up.cross(z_axis).normalized();
	const Vector3 y_axis = z_axis.cross(x_axis);
	const Basis basis(x_axis, y_axis, z_axis);
	camera->set_global_transform(Transform3D(basis, reflected));
	const Vector3 local = basis.transposed().xform(world_centre - reflected); // the glass centre seen from there
	// The near plane a little past the glass: the housing's lip and the glass itself never show.
	const double glass_depth = Math::max(double(-local.z), 0.02);
	const double near = glass_depth + HOUSING_CLEARANCE;
	const double k = near / glass_depth; // the window, scaled out to the near plane
	camera->set_frustum(size.y * convex_now * k, Vector2(local.x, local.y) * k, near, draw_distance);

	if (quality == QUALITY_HIGH) {
		viewport->set_update_mode(SubViewport::UPDATE_ALWAYS);
	} else if (frame++ % 2 == 0) {
		viewport->set_update_mode(SubViewport::UPDATE_ONCE);
	}
}

void CarMirror::set_adjust(const Vector2 &p_value) {
	const double limit = Math::deg_to_rad(15.0);
	adjust = Vector2(Math::clamp(double(p_value.x), -limit, limit), Math::clamp(double(p_value.y), -limit, limit));
}

Vector3 CarMirror::_head_position(const Transform3D &p_car) const {
	const Node3D *head = car ? Object::cast_to<Node3D>(car->get_node_or_null("DriverHead")) : nullptr;
	// Without a head marker: a driver's eye 0.6 m behind the glass, in line with it.
	return head ? p_car.xform(head->get_position()) : p_car.xform(centre + aim_normal * 0.6);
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
	ClassDB::bind_method(D_METHOD("_setup"), &CarMirror::_setup);
	ClassDB::bind_method(D_METHOD("get_texture"), &CarMirror::get_texture);
	ClassDB::bind_method(D_METHOD("set_always_render", "enabled"), &CarMirror::set_always_render);
	ClassDB::bind_method(D_METHOD("get_always_render"), &CarMirror::get_always_render);
	ClassDB::bind_method(D_METHOD("set_quality", "quality"), &CarMirror::set_quality);
	ClassDB::bind_method(D_METHOD("get_quality"), &CarMirror::get_quality);
	ClassDB::bind_method(D_METHOD("set_fov", "fov"), &CarMirror::set_fov);
	ClassDB::bind_method(D_METHOD("get_fov"), &CarMirror::get_fov);
	ClassDB::bind_method(D_METHOD("set_convex", "factor"), &CarMirror::set_convex);
	ClassDB::bind_method(D_METHOD("set_adjust", "radians"), &CarMirror::set_adjust);
	ClassDB::bind_method(D_METHOD("get_adjust"), &CarMirror::get_adjust);
	ClassDB::bind_method(D_METHOD("get_convex"), &CarMirror::get_convex);
	ClassDB::bind_method(D_METHOD("set_draw_distance", "distance"), &CarMirror::set_draw_distance);
	ClassDB::bind_method(D_METHOD("get_draw_distance"), &CarMirror::get_draw_distance);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "quality", PROPERTY_HINT_ENUM, "Off,Low,High"), "set_quality", "get_quality");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "fov", PROPERTY_HINT_RANGE, String::utf8("5,60,0.5,suffix:°")), "set_fov", "get_fov");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "convex", PROPERTY_HINT_RANGE, "-1,3,0.05"), "set_convex", "get_convex");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "draw_distance", PROPERTY_HINT_RANGE, "10,2000,10,suffix:m"), "set_draw_distance", "get_draw_distance");

	BIND_ENUM_CONSTANT(QUALITY_OFF);
	BIND_ENUM_CONSTANT(QUALITY_LOW);
	BIND_ENUM_CONSTANT(QUALITY_HIGH);
}
