#include "camera/fpv_camera.h"

#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/input_event_mouse_button.hpp>
#include <godot_cpp/classes/input_event_mouse_motion.hpp>
#include <godot_cpp/core/math.hpp>

#include "core/settings.h"
#include "vehicle/car_controller.h"

using namespace godot;

namespace {
constexpr double GRAVITY = 9.81;

constexpr double MOUSE_SENSITIVITY = 0.12; // degrees per pixel
constexpr double RECENTER_DELAY = 1.5; // s without mouse movement (while driving) before the view recentres
constexpr double RECENTER_MIN_SPEED = 2.0; // m/s
constexpr double SEAT_STEP = 0.01; // m per key press
constexpr double SEAT_RANGE = 0.1; // m each way
constexpr double FOV_STEP = 5.0; // degrees per key press

constexpr double ROAD_SHAKE_PER_KMH = 0.00004; // m at 100% shake (0.5 = the doc's 0.00002)
constexpr double SHAKE_SPEED = 25.0; // noise samples per second
constexpr double BUMP_SUSPENSION_SPEED = 0.4; // m/s of suspension travel before a bump kick
constexpr double IMPACT_ACCELERATION = 30.0; // m/s² (~3 g) in one step before an impact kick

// Critically damped spring towards p_target (same maths as Unity's SmoothDamp).
Vector3 smooth_damp(const Vector3 &p_current, const Vector3 &p_target, Vector3 &r_velocity, double p_smooth_time, double p_delta) {
	const double omega = 2.0 / Math::max(p_smooth_time, 0.0001);
	const double x = omega * p_delta;
	const double decay = 1.0 / (1.0 + x + 0.48 * x * x + 0.235 * x * x * x);
	const Vector3 change = p_current - p_target;
	const Vector3 temp = (r_velocity + change * omega) * p_delta;
	r_velocity = (r_velocity - temp * omega) * decay;
	return p_target + (change + temp) * decay;
}

double blend(double p_delta, double p_time) {
	return 1.0 - Math::exp(-p_delta / p_time);
}
} // namespace

void FPVCamera::_ready() {
	add_to_group("fpv_camera");
	CarController *car = car_ref.get();
	// Placed every rendered frame from the car's interpolated transform.
	set_physics_interpolation_mode(PHYSICS_INTERPOLATION_MODE_OFF);
	set_near(0.05); // so a dashboard right in front of the eyes isn't clipped
	set_cull_mask_value(20, false); // the driver's own head (DriverBody): we look out of its eyes

	noise.instantiate();
	noise->set_noise_type(FastNoiseLite::TYPE_SIMPLEX_SMOOTH);
	noise->set_frequency(1.0);

	_load_settings();
	if (car) {
		last_velocity = car->get_linear_velocity();
	}
}

void FPVCamera::_unhandled_input(const Ref<InputEvent> &p_event) {
	Camera3D *alternate_camera = alternate_camera_ref.get();
	if (p_event->is_action_pressed("change_view") && alternate_camera) {
		if (is_current()) {
			alternate_camera->make_current();
		} else if (alternate_camera->is_current()) {
			make_current();
		}
		return;
	}
	if (!is_current() || focus_ref.get()) {
		return; // focused on the radio: the mouse is for its buttons
	}
	Input *input = Input::get_singleton();

	const Ref<InputEventMouseButton> button = p_event;
	if (button.is_valid() && button->is_pressed() && button->get_button_index() == MOUSE_BUTTON_LEFT) {
		input->set_mouse_mode(Input::MOUSE_MODE_CAPTURED);
		return;
	}
	if (p_event->is_action_pressed("ui_cancel")) {
		input->set_mouse_mode(Input::MOUSE_MODE_VISIBLE);
		return;
	}
	const Ref<InputEventMouseMotion> motion = p_event;
	if (motion.is_valid() && input->get_mouse_mode() == Input::MOUSE_MODE_CAPTURED) {
		const Vector2 relative = motion->get_relative();
		mouse_yaw = Math::clamp(mouse_yaw - relative.x * MOUSE_SENSITIVITY, -150.0, 150.0);
		mouse_pitch = Math::clamp(mouse_pitch - relative.y * MOUSE_SENSITIVITY, -60.0, 50.0);
		idle_time = 0.0;
		return;
	}

	// Seat and FOV adjustment, saved per car.
	Vector3 seat = seat_offset;
	if (p_event->is_action_pressed("seat_up", true)) {
		seat.y += SEAT_STEP;
	} else if (p_event->is_action_pressed("seat_down", true)) {
		seat.y -= SEAT_STEP;
	} else if (p_event->is_action_pressed("seat_forward", true)) {
		seat.z += SEAT_STEP;
	} else if (p_event->is_action_pressed("seat_back", true)) {
		seat.z -= SEAT_STEP;
	} else if (p_event->is_action_pressed("fov_up", true)) {
		set_base_fov(base_fov + FOV_STEP);
		_save_settings();
		return;
	} else if (p_event->is_action_pressed("fov_down", true)) {
		set_base_fov(base_fov - FOV_STEP);
		_save_settings();
		return;
	} else {
		return;
	}
	set_seat_offset(seat);
	_save_settings();
}

void FPVCamera::_physics_process(double p_delta) {
	CarController *car = car_ref.get();
	if (!car) {
		return;
	}

	// Impacts: a sudden change of velocity (several g within one step) kicks the camera.
	const Vector3 velocity = car->get_linear_velocity();
	const double impact = (velocity - last_velocity).length() / p_delta;
	last_velocity = velocity;
	if (impact > IMPACT_ACCELERATION) {
		bump_energy += (impact - IMPACT_ACCELERATION) * 0.0004;
	}

	// Bumps: suspension moving fast.
	const int count = car->get_wheel_count();
	if (int(last_compression.size()) != count) {
		last_compression.resize(count);
		for (int i = 0; i < count; i++) {
			last_compression[i] = car->get_wheel_compression(i);
		}
	}
	double suspension_speed = 0.0;
	for (int i = 0; i < count; i++) {
		const double compression = car->get_wheel_compression(i);
		suspension_speed = Math::max(suspension_speed, Math::abs(compression - last_compression[i]) / p_delta);
		last_compression[i] = compression;
	}
	if (suspension_speed > BUMP_SUSPENSION_SPEED) {
		bump_energy += (suspension_speed - BUMP_SUSPENSION_SPEED) * 0.004;
	}
	bump_energy = Math::min(bump_energy, 0.05);
}

void FPVCamera::_process(double p_delta) {
	CarController *car = car_ref.get();
	Node3D *head = head_ref.get();
	if (!car || !head) {
		return;
	}

	_update_head_offset(p_delta);
	_update_look(p_delta);
	const Vector3 shake = _shake(p_delta);

	const Transform3D car_transform = car->get_global_transform_interpolated();
	steady_eye = head->get_position() + seat_offset + head_offset;
	steady_eye_valid = true;
	Vector3 eye = car_transform.xform(steady_eye + shake);

	// The car drives along its +Z, a camera looks along its -Z: turn the car's basis around.
	Basis basis = car_transform.basis.orthonormalized() * Basis(Vector3(0, 1, 0), Math::PI);
	const double yaw = apex_yaw + mouse_yaw + glance_yaw + reverse_yaw;
	const double pitch = mouse_pitch + nod;
	basis = basis * Basis::from_euler(Vector3(Math::deg_to_rad(pitch), Math::deg_to_rad(yaw), 0.0));

	// Keep the horizon partly level while the body rolls, like real eyes do.
	const Vector3 forward = -basis.get_column(2);
	const Vector3 level_right = forward.cross(Vector3(0, 1, 0));
	if (level_right.length_squared() > 0.01) {
		const double roll = basis.get_column(0).signed_angle_to(level_right.normalized(), forward);
		basis = Basis(forward.normalized(), roll * horizon_level) * basis;
	}

	double fov = base_fov + speed_fov_boost * Math::clamp(car->get_speed_kmh() / 200.0, 0.0, 1.0);

	// Looking at a point of the car from the seat (the tutorial): turn the head to it, zoom in.
	look_amount = Math::move_toward(look_amount, has_look ? 1.0 : 0.0, p_delta / 0.6);
	if (look_amount > 0.0) {
		const double k = look_amount * look_amount * (3.0 - 2.0 * look_amount);
		const Vector3 up = car_transform.basis.get_column(1).normalized();
		const Vector3 target = car_transform.xform(look_point);
		const Basis look_basis = Basis::looking_at(target - eye, up);
		basis = Basis(basis.get_rotation_quaternion().slerp(look_basis.get_rotation_quaternion(), k));
		fov = Math::lerp(fov, look_fov, k);
	}

	// Focus on a cockpit part: lean in front of it and look at it.
	Node3D *focus = focus_ref.get();
	focus_amount = Math::move_toward(focus_amount, focus ? 1.0 : 0.0, p_delta / 0.45);
	if (focus) {
		// Kept relative to the car (both from the physics transforms), then placed with the
		// interpolated transform the car is drawn with: at speed the physics position runs a
		// step ahead of the picture, which shook the view, and a world position would be left
		// behind as the car drives on.
		focus_last = car->get_global_transform().affine_inverse() * focus->get_global_transform();
	}
	if (focus_amount > 0.0) {
		const double k = focus_amount * focus_amount * (3.0 - 2.0 * focus_amount);
		const Transform3D focus_world = car_transform * focus_last;
		const Vector3 target = focus_world.origin;
		const Vector3 front = -focus_world.basis.get_column(2).normalized(); // the part's face looks down its -Z
		const Vector3 up = car_transform.basis.get_column(1).normalized();
		// From nearly level in front of it (a radio tilted back under a dash lip is still seen
		// whole), aimed a little below it: it sits in the upper half of the screen, above the
		// radio card. "Level" and "up" are the car's, so the view rides with the car.
		Vector3 level = front - up * front.dot(up);
		level = level.length_squared() > 0.001 ? level.normalized() : front;
		const Vector3 approach = (front * 0.35 + level * 0.65).normalized();
		const Vector3 focus_eye = target + approach * 0.33;
		const Basis focus_basis = Basis::looking_at(target - up * 0.07 - focus_eye, up);
		eye = eye.lerp(focus_eye, k);
		basis = Basis(basis.get_rotation_quaternion().slerp(focus_basis.get_rotation_quaternion(), k));
		fov = Math::lerp(fov, 50.0, k);
	}

	set_global_transform(Transform3D(basis, eye));
	set_fov(fov);
}

void FPVCamera::look_at_car_point(const Vector3 &p_point, double p_fov) {
	look_point = p_point;
	look_fov = p_fov;
	has_look = true;
}

void FPVCamera::clear_look() {
	has_look = false;
}

void FPVCamera::set_focus(Node3D *p_target) {
	focus_ref.set(p_target);
}

void FPVCamera::_update_head_offset(double p_delta) {
	CarController *car = car_ref.get();
	Node3D *head = head_ref.get();
	// The head is pushed opposite to the car's acceleration: back when accelerating,
	// forward when braking, toward the outside of a turn.
	const Vector3 acceleration = car->get_local_acceleration();
	Vector3 target = (-acceleration * metres_per_acceleration * head_movement).limit_length(max_offset);
	target.y = Math::clamp(double(target.y), -0.02, 0.02);
	head_offset = smooth_damp(head_offset, target, head_velocity, head_smooth_time, p_delta);

	// A slight nod: looking down under braking, up under acceleration.
	const double nod_target = Math::clamp(acceleration.z / GRAVITY, -1.2, 1.2) * nod_per_g * head_movement;
	nod = Math::lerp(nod, nod_target, blend(p_delta, head_smooth_time));
}

void FPVCamera::_update_look(double p_delta) {
	CarController *car = car_ref.get();
	Input *input = Input::get_singleton();

	// Look-to-apex: turn the view a little toward where the car is steering.
	apex_yaw = Math::lerp(apex_yaw, car->get_steer() * look_to_apex, blend(p_delta, 0.25));

	// Quick glances to check traffic.
	double glance_target = 0.0;
	if (is_current()) {
		if (input->is_action_pressed("look_back")) {
			glance_target = 180.0;
		} else if (input->is_action_pressed("look_left")) {
			glance_target = 80.0;
		} else if (input->is_action_pressed("look_right")) {
			glance_target = -80.0;
		}
	}
	glance_yaw = Math::lerp(glance_yaw, glance_target, blend(p_delta, 0.04));

	// Reversing: turn round to look out of the rear window, over the shoulder away from the
	// driver's door (the mouse still works on top). Not in a car with a rear camera: its
	// driver watches the screen.
	double reverse_target = 0.0;
	if (car->is_in_reverse() && !rear_camera_car) {
		const Node3D *head = Object::cast_to<Node3D>(car->get_node_or_null("DriverHead"));
		const bool left_hand_drive = !head || head->get_position().x >= 0.0; // +X is the car's left
		reverse_target = left_hand_drive ? -150.0 : 150.0;
	}
	reverse_yaw = Math::lerp(reverse_yaw, reverse_target, blend(p_delta, 0.12));

	// Mouse look drifts back to centre once the player lets go while driving.
	idle_time += p_delta;
	if (idle_time > RECENTER_DELAY && car->get_linear_velocity().length() > RECENTER_MIN_SPEED) {
		const double weight = blend(p_delta, 0.4);
		mouse_yaw = Math::lerp(mouse_yaw, 0.0, weight);
		mouse_pitch = Math::lerp(mouse_pitch, 0.0, weight);
	}
}

Vector3 FPVCamera::_shake(double p_delta) {
	CarController *car = car_ref.get();
	noise_time += p_delta * SHAKE_SPEED;
	bump_energy *= Math::exp(-p_delta / 0.12);

	// Road vibration: barely visible at 50 km/h, small at 150 km/h.
	const double road = car->get_speed_kmh() * ROAD_SHAKE_PER_KMH * camera_shake;
	const double bump = bump_energy * camera_shake * 2.0;
	// Drivetrain shudder (tall-gear launch, lugging): a strong low rumble, felt even with little shake.
	const double judder = car->get_judder() * (0.3 + camera_shake) * 0.006;
	// Engine shake through the seat (a diesel under the cab): fast, small, mostly vertical.
	const double engine = car->get_engine_vibration() * (0.3 + camera_shake) * 0.0022;
	engine_time += p_delta * (12.0 + car->get_engine_rpm() / 60.0);
	return Vector3(noise->get_noise_2d(400.0, engine_time) * engine * 0.5, noise->get_noise_2d(500.0, engine_time) * engine, 0.0) + Vector3(
			noise->get_noise_2d(noise_time, 0.0) * road,
			noise->get_noise_2d(0.0, noise_time) * road + noise->get_noise_2d(100.0, noise_time * 1.6) * bump +
					noise->get_noise_2d(200.0, noise_time * 0.5) * judder,
			noise->get_noise_2d(300.0, noise_time * 0.5) * judder);
}

void FPVCamera::set_base_fov(double p_value) {
	base_fov = Math::clamp(p_value, 40.0, 100.0);
	set_fov(base_fov);
}

void FPVCamera::set_seat_offset(const Vector3 &p_value) {
	seat_offset = p_value.clamp(Vector3(-SEAT_RANGE, -SEAT_RANGE, -SEAT_RANGE), Vector3(SEAT_RANGE, SEAT_RANGE, SEAT_RANGE));
}

void FPVCamera::set_car(CarController *p_car) {
	car_ref.set(p_car);
	// Does it have a rear camera screen? (Then reversing doesn't turn the view round.)
	rear_camera_car = false;
	if (p_car) {
		const TypedArray<Node> displays = p_car->find_children("*", "DigitalDisplay", true, false);
		for (int i = 0; i < displays.size(); i++) {
			const Node *display = Object::cast_to<Node>(displays[i]);
			rear_camera_car = rear_camera_car || bool(display->get("rear_camera"));
		}
	}
	if (is_inside_tree()) {
		// Another car (the garage swapped it): its own seat position, fresh head motion.
		seat_offset = _default_seat();
		set_seat_offset(settings::load(_settings_section(), "offset", seat_offset));
		head_offset = Vector3();
		if (p_car) {
			last_velocity = p_car->get_linear_velocity();
		}
	}
}

String FPVCamera::_settings_section() const {
	CarController *car = car_ref.get();
	// Per car model: the car's scene file name (e.g. "seat_ae92"), else its node name.
	if (!car) {
		return "seat_default";
	}
	const String scene = car->get_scene_file_path();
	return "seat_" + (scene.is_empty() ? String(car->get_name()) : scene.get_file().get_basename());
}

void FPVCamera::_load_settings() {
	set_base_fov(settings::load("camera", "fov", base_fov));
	head_movement = settings::load("camera", "head_movement", head_movement);
	camera_shake = settings::load("camera", "camera_shake", camera_shake);
	look_to_apex = settings::load("camera", "look_to_apex", look_to_apex);
	set_seat_offset(settings::load(_settings_section(), "offset", _default_seat()));
}

Vector3 FPVCamera::_default_seat() const {
	// A car can set where a typical driver sits (metadata "default_seat"), until the player adjusts it.
	const CarController *car = car_ref.get();
	return car ? Vector3(car->get_meta("default_seat", Vector3())) : Vector3();
}

void FPVCamera::_save_settings() const {
	settings::save("camera", "fov", base_fov);
	settings::save("camera", "head_movement", head_movement);
	settings::save("camera", "camera_shake", camera_shake);
	settings::save("camera", "look_to_apex", look_to_apex);
	settings::save(_settings_section(), "offset", seat_offset);
}

void FPVCamera::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_car", "car"), &FPVCamera::set_car);
	ClassDB::bind_method(D_METHOD("get_car"), &FPVCamera::get_car);
	ClassDB::bind_method(D_METHOD("set_head", "head"), &FPVCamera::set_head);
	ClassDB::bind_method(D_METHOD("get_head"), &FPVCamera::get_head);
	ClassDB::bind_method(D_METHOD("set_alternate_camera", "camera"), &FPVCamera::set_alternate_camera);
	ClassDB::bind_method(D_METHOD("get_alternate_camera"), &FPVCamera::get_alternate_camera);
	ClassDB::bind_method(D_METHOD("save_settings"), &FPVCamera::save_settings);
	ClassDB::bind_method(D_METHOD("set_base_fov", "fov"), &FPVCamera::set_base_fov);
	ClassDB::bind_method(D_METHOD("get_base_fov"), &FPVCamera::get_base_fov);
	ClassDB::bind_method(D_METHOD("set_seat_offset", "offset"), &FPVCamera::set_seat_offset);
	ClassDB::bind_method(D_METHOD("get_seat_offset"), &FPVCamera::get_seat_offset);
	ClassDB::bind_method(D_METHOD("set_head_movement", "intensity"), &FPVCamera::set_head_movement);
	ClassDB::bind_method(D_METHOD("get_head_movement"), &FPVCamera::get_head_movement);
	ClassDB::bind_method(D_METHOD("set_focus", "target"), &FPVCamera::set_focus);
	ClassDB::bind_method(D_METHOD("look_at_car_point", "point", "fov"), &FPVCamera::look_at_car_point);
	ClassDB::bind_method(D_METHOD("clear_look"), &FPVCamera::clear_look);
	ClassDB::bind_method(D_METHOD("is_focused"), &FPVCamera::is_focused);
	ClassDB::bind_method(D_METHOD("set_camera_shake", "intensity"), &FPVCamera::set_camera_shake);
	ClassDB::bind_method(D_METHOD("get_camera_shake"), &FPVCamera::get_camera_shake);
	ClassDB::bind_method(D_METHOD("set_horizon_level", "amount"), &FPVCamera::set_horizon_level);
	ClassDB::bind_method(D_METHOD("get_horizon_level"), &FPVCamera::get_horizon_level);
	ClassDB::bind_method(D_METHOD("set_look_to_apex", "degrees"), &FPVCamera::set_look_to_apex);
	ClassDB::bind_method(D_METHOD("get_look_to_apex"), &FPVCamera::get_look_to_apex);
	ClassDB::bind_method(D_METHOD("set_speed_fov_boost", "degrees"), &FPVCamera::set_speed_fov_boost);
	ClassDB::bind_method(D_METHOD("get_speed_fov_boost"), &FPVCamera::get_speed_fov_boost);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "car", PROPERTY_HINT_NODE_TYPE, "CarController"), "set_car", "get_car");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "head", PROPERTY_HINT_NODE_TYPE, "Node3D"), "set_head", "get_head");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "alternate_camera", PROPERTY_HINT_NODE_TYPE, "Camera3D"), "set_alternate_camera", "get_alternate_camera");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "base_fov", PROPERTY_HINT_RANGE, String::utf8("40,100,1,suffix:°")), "set_base_fov", "get_base_fov");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "seat_offset", PROPERTY_HINT_NONE, "suffix:m"), "set_seat_offset", "get_seat_offset");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "head_movement", PROPERTY_HINT_RANGE, "0,1,0.05"), "set_head_movement", "get_head_movement");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "camera_shake", PROPERTY_HINT_RANGE, "0,1,0.05"), "set_camera_shake", "get_camera_shake");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "horizon_level", PROPERTY_HINT_RANGE, "0,1,0.05"), "set_horizon_level", "get_horizon_level");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "look_to_apex", PROPERTY_HINT_RANGE, String::utf8("0,20,0.5,suffix:°")), "set_look_to_apex", "get_look_to_apex");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "speed_fov_boost", PROPERTY_HINT_RANGE, String::utf8("0,10,0.5,suffix:°")), "set_speed_fov_boost", "get_speed_fov_boost");
}
