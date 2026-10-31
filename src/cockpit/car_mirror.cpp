#include "cockpit/car_mirror.h"

#include <godot_cpp/classes/geometry_instance3d.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/viewport_texture.hpp>
#include <godot_cpp/core/math.hpp>

#include "core/settings.h"
#include "vehicle/car_controller.h"

using namespace godot;

namespace {
constexpr int LOW_WIDTH = 256; // px
constexpr int HIGH_WIDTH = 512;
} // namespace

void CarMirror::_ready() {
	glass = Object::cast_to<GeometryInstance3D>(get_parent());
	ERR_FAIL_NULL_MSG(glass, "CarMirror must be a child of the mirror glass mesh.");

	// Texture aspect from the glass's two largest dimensions.
	const Vector3 size = glass->get_aabb().size;
	const double largest = Math::max(size.x, Math::max(size.y, size.z));
	const double smallest = Math::min(size.x, Math::min(size.y, size.z));
	const double middle = size.x + size.y + size.z - largest - smallest;
	aspect = middle > 0.0 ? largest / middle : 2.0;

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
	Transform3D glass_transform = glass->get_global_transform();
	CarController *car = CarController::find_from(this);
	if (car) {
		glass_transform = car->get_global_transform_interpolated() * car->get_global_transform().affine_inverse() * glass_transform;
	}
	const Vector3 centre = glass_transform.origin;

	const Camera3D *eye = get_viewport()->get_camera_3d();
	const bool in_cockpit = eye && eye->get_global_position().distance_to(centre) < eye_range;
	if (!in_cockpit && !always_render) {
		viewport->set_update_mode(SubViewport::UPDATE_DISABLED);
		return;
	}

	// Look where the driver's line of sight bounces off the glass.
	const Vector3 normal = glass_transform.basis.xform(surface_normal).normalized();
	Vector3 direction = normal;
	if (in_cockpit) {
		direction = (centre - eye->get_global_position()).normalized().bounce(normal);
	}
	const Vector3 up = car ? car->get_global_transform_interpolated().basis.get_column(1) : Vector3(0, 1, 0);
	const Vector3 from = centre + normal * 0.01;
	camera->look_at_from_position(from, from + direction, up);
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
		glass->set_material_override(off_material);
		viewport->set_update_mode(SubViewport::UPDATE_DISABLED);
		return;
	}
	const int width = quality == QUALITY_HIGH ? HIGH_WIDTH : LOW_WIDTH;
	viewport->set_size(Vector2i(width, Math::max(8, int(width / aspect))));
	glass->set_material_override(mirror_material);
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
	ClassDB::bind_method(D_METHOD("set_surface_normal", "normal"), &CarMirror::set_surface_normal);
	ClassDB::bind_method(D_METHOD("get_surface_normal"), &CarMirror::get_surface_normal);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "quality", PROPERTY_HINT_ENUM, "Off,Low,High"), "set_quality", "get_quality");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "fov", PROPERTY_HINT_RANGE, String::utf8("5,60,0.5,suffix:°")), "set_fov", "get_fov");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "draw_distance", PROPERTY_HINT_RANGE, "10,2000,10,suffix:m"), "set_draw_distance", "get_draw_distance");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "surface_normal"), "set_surface_normal", "get_surface_normal");

	BIND_ENUM_CONSTANT(QUALITY_OFF);
	BIND_ENUM_CONSTANT(QUALITY_LOW);
	BIND_ENUM_CONSTANT(QUALITY_HIGH);
}
