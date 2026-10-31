#include "ui/wheel_gizmos.h"

#include <godot_cpp/classes/vehicle_wheel3d.hpp>

#include "vehicle/car_controller.h"

using namespace godot;

namespace {
constexpr double METRES_PER_NEWTON_LOAD = 1.0 / 4000.0;
constexpr double METRES_PER_NEWTON_FORCE = 1.0 / 2000.0;
constexpr double HEADING_LENGTH = 1.2; // m
constexpr double VELOCITY_SCALE = 0.1; // m per m/s
constexpr double ACCELERATION_SCALE = 0.15; // m per m/s² (1 g ≈ 1.5 m)
constexpr double TRAIL_SECONDS = 30.0;
constexpr double PATH_STEP = 0.5; // m between path trail points
constexpr uint32_t PATH_CAPACITY = 4000;
constexpr uint32_t SKID_CAPACITY = 8000;
constexpr double SKID_GRIP = 0.9; // skidinfo below this leaves a skid mark
constexpr double TRAIL_LIFT = 0.03; // m above the ground so trails don't flicker into it

const Color GRIP_COLOR(0.2, 1, 0.3);
const Color SLIDE_COLOR(1, 0.15, 0.1);
const Color SPRING_EXTENDED(0.3, 0.5, 1);
const Color SPRING_COMPRESSED(1, 0.55, 0.1);
const Color HEADING_COLOR(1, 1, 1);
const Color TRAVEL_COLOR(1, 0.9, 0.1);
const Color DRIVE_COLOR(0.2, 1, 0.3);
const Color BRAKE_COLOR(1, 0.2, 0.2);
const Color ESC_COLOR(1, 0.2, 1);
const Color VELOCITY_COLOR(0.3, 0.6, 1);
const Color ACCELERATION_COLOR(1, 0.6, 0.1);
const Color PATH_COLOR(0.2, 0.9, 1);
const Color SKID_COLOR(1, 0.1, 0.1);
} // namespace

void WheelGizmos::Trail::add(const Segment &p_segment, uint32_t p_capacity) {
	if (segments.size() < p_capacity) {
		segments.push_back(p_segment);
	} else {
		segments[next] = p_segment;
		next = (next + 1) % p_capacity;
	}
}

void WheelGizmos::_ready() {
	// Vertices are written in world space every frame.
	set_as_top_level(true);
	set_global_transform(Transform3D());
	set_physics_interpolation_mode(PHYSICS_INTERPOLATION_MODE_OFF);
	set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);

	lines.instantiate();
	set_mesh(lines);

	material.instantiate();
	material->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED);
	material->set_flag(BaseMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
	material->set_flag(BaseMaterial3D::FLAG_DISABLE_DEPTH_TEST, true); // visible through the body
	material->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA); // trails fade out
	set_visible(false);
}

void WheelGizmos::_unhandled_input(const Ref<InputEvent> &p_event) {
	if (p_event->is_action_pressed("toggle_debug")) {
		set_visible(!is_visible());
	}
}

void WheelGizmos::_process(double p_delta) {
	CarController *car = car_ref.get();
	time += p_delta;
	lines->clear_surfaces();
	if (!car) {
		return;
	}
	// Trails record while hidden too, so F3 shows the recent history.
	_record_trails();
	if (!is_visible()) {
		return;
	}

	lines->surface_begin(Mesh::PRIMITIVE_LINES, material);

	const Vector3 up = car->get_global_basis().get_column(1).normalized();

	for (int i = 0; i < car->get_wheel_count(); i++) {
		const VehicleWheel3D *wheel = car->get_wheel(i);
		const Vector3 mount = car->get_wheel_mount(i);
		const double compression = car->get_wheel_compression(i);
		const Vector3 centre = mount - up * (wheel->get_suspension_rest_length() - compression);

		// Spring: mount to wheel centre.
		const double squeeze = Math::clamp(compression / Math::max(double(wheel->get_suspension_travel()), 0.01), 0.0, 1.0);
		_line(mount, centre, SPRING_EXTENDED.lerp(SPRING_COMPRESSED, squeeze));

		if (!wheel->is_in_contact()) {
			continue;
		}
		const Vector3 contact = wheel->get_contact_point() + up * TRAIL_LIFT;

		// Load.
		const double grip = Math::clamp(double(wheel->get_skidinfo()), 0.0, 1.0);
		_line(contact, contact + up * car->get_wheel_load(i) * METRES_PER_NEWTON_LOAD, SLIDE_COLOR.lerp(GRIP_COLOR, grip));

		// Where the wheel points vs where it travels: the angle between them is the slip angle.
		const Vector3 forward = car->get_wheel_forward(i);
		Vector3 travel = car->get_wheel_velocity(i);
		travel -= up * travel.dot(up);
		const bool moving_backwards = travel.dot(forward) < 0.0;
		_line(contact, contact + (moving_backwards ? -forward : forward) * HEADING_LENGTH, HEADING_COLOR);
		if (travel.length() > 1.0) {
			_line(contact, contact + travel.normalized() * HEADING_LENGTH, TRAVEL_COLOR);
		}

		// Drive and brake forces along the wheel.
		const Vector3 force_base = contact + up * 0.1;
		const double drive = car->get_wheel_drive_force(i);
		if (Math::abs(drive) > 1.0) {
			_arrow(force_base, force_base + forward * drive * METRES_PER_NEWTON_FORCE, up, DRIVE_COLOR);
		}
		const double brake = car->get_wheel_brake_force(i);
		if (brake > 1.0) {
			// Brakes act against the direction of travel.
			const Vector3 against = moving_backwards ? forward : -forward;
			_arrow(force_base, force_base + against * brake * METRES_PER_NEWTON_FORCE, up, i == car->get_esc_wheel() ? ESC_COLOR : BRAKE_COLOR);
		}
		if (i == car->get_esc_wheel()) {
			_cross(centre, 0.45, ESC_COLOR);
		}
	}

	// Centre of mass, velocity and acceleration.
	const Vector3 centre_of_mass = car->get_center_of_mass_global();
	_cross(centre_of_mass, 0.3, Color(1, 1, 1));
	_line(centre_of_mass, centre_of_mass + car->get_linear_velocity() * VELOCITY_SCALE, VELOCITY_COLOR);
	Vector3 acceleration = car->get_acceleration();
	acceleration -= up * acceleration.dot(up);
	if (acceleration.length() > 0.2) {
		_arrow(centre_of_mass, centre_of_mass + acceleration * ACCELERATION_SCALE, up, ACCELERATION_COLOR);
	}

	_draw_trail(path, PATH_COLOR);
	_draw_trail(skids, SKID_COLOR);
	lines->surface_end();
}

void WheelGizmos::_record_trails() {
	CarController *car = car_ref.get();
	// Path of the car, one point every PATH_STEP metres; a big jump (reset/teleport) starts a new line.
	const Vector3 position = car->get_center_of_mass_global();
	const double moved = position.distance_to(last_path_point);
	if (moved > 5.0) {
		last_path_point = position;
	} else if (moved >= PATH_STEP) {
		path.add({ last_path_point, position, time }, PATH_CAPACITY);
		last_path_point = position;
	}

	// Skid marks wherever a tyre is sliding.
	const int count = car->get_wheel_count();
	if (int(last_contacts.size()) != count) {
		last_contacts.resize(count);
		was_skidding.resize(count);
		for (int i = 0; i < count; i++) {
			was_skidding[i] = false;
		}
	}
	const Vector3 up = car->get_global_basis().get_column(1).normalized();
	for (int i = 0; i < count; i++) {
		const VehicleWheel3D *wheel = car->get_wheel(i);
		const bool skidding = wheel->is_in_contact() && wheel->get_skidinfo() < SKID_GRIP && car->get_linear_velocity().length() > 1.0;
		const Vector3 contact = wheel->get_contact_point() + up * TRAIL_LIFT;
		if (skidding && was_skidding[i] && contact.distance_to(last_contacts[i]) < 5.0) {
			skids.add({ last_contacts[i], contact, time }, SKID_CAPACITY);
		}
		last_contacts[i] = contact;
		was_skidding[i] = skidding;
	}
}

void WheelGizmos::_draw_trail(const Trail &p_trail, const Color &p_color) {
	for (const Segment &segment : p_trail.segments) {
		const double age = time - segment.time;
		if (age > TRAIL_SECONDS) {
			continue;
		}
		Color color = p_color;
		color.a = 1.0 - age / TRAIL_SECONDS;
		_line(segment.from, segment.to, color);
	}
}

void WheelGizmos::_line(const Vector3 &p_from, const Vector3 &p_to, const Color &p_color) {
	lines->surface_set_color(p_color);
	lines->surface_add_vertex(p_from);
	lines->surface_add_vertex(p_to);
}

void WheelGizmos::_arrow(const Vector3 &p_from, const Vector3 &p_to, const Vector3 &p_up, const Color &p_color) {
	_line(p_from, p_to, p_color);
	const Vector3 direction = p_to - p_from;
	const double length = direction.length();
	if (length < 0.01) {
		return;
	}
	const Vector3 back = -direction / length * Math::min(0.25, length * 0.4);
	const Vector3 side = direction.cross(p_up).normalized() * Math::min(0.12, length * 0.2);
	_line(p_to, p_to + back + side, p_color);
	_line(p_to, p_to + back - side, p_color);
}

void WheelGizmos::_cross(const Vector3 &p_at, double p_size, const Color &p_color) {
	const double half = p_size * 0.5;
	_line(p_at - Vector3(half, 0, 0), p_at + Vector3(half, 0, 0), p_color);
	_line(p_at - Vector3(0, half, 0), p_at + Vector3(0, half, 0), p_color);
	_line(p_at - Vector3(0, 0, half), p_at + Vector3(0, 0, half), p_color);
}

void WheelGizmos::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_car", "car"), &WheelGizmos::set_car);
	ClassDB::bind_method(D_METHOD("get_car"), &WheelGizmos::get_car);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "car", PROPERTY_HINT_NODE_TYPE, "CarController"), "set_car", "get_car");
}
