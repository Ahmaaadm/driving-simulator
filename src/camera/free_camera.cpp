#include "camera/free_camera.h"

#include <godot_cpp/classes/global_constants.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/input_event_mouse_button.hpp>
#include <godot_cpp/classes/input_event_mouse_motion.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/core/object.hpp>
#include <godot_cpp/core/math.hpp>

using namespace godot;

void FreeCamera::_ready() {
	// This camera is moved every rendered frame, so it must not be smoothed between physics ticks.
	set_physics_interpolation_mode(PHYSICS_INTERPOLATION_MODE_OFF);

	const Vector3 rotation = get_rotation_degrees();
	pitch = rotation.x;
	yaw = rotation.y;
}

void FreeCamera::_unhandled_input(const Ref<InputEvent> &p_event) {
	Input *input = Input::get_singleton();

	if (p_event->is_action_pressed("toggle_camera")) {
		if (is_current()) {
			looking = false;
			input->set_mouse_mode(Input::MOUSE_MODE_VISIBLE);
			// Hand the view back to the camera that was active before.
			Camera3D *previous = Object::cast_to<Camera3D>(ObjectDB::get_instance(previous_camera));
			if (previous) {
				previous->make_current();
			} else {
				clear_current(true);
			}
		} else {
			// Start flying from wherever the active camera is.
			const Camera3D *active = get_viewport()->get_camera_3d();
			previous_camera = active ? active->get_instance_id() : ObjectID();
			if (active) {
				set_global_transform(active->get_global_transform());
				const Vector3 rotation = get_rotation_degrees();
				pitch = rotation.x;
				yaw = rotation.y;
				set_rotation_degrees(Vector3(pitch, yaw, 0.0));
			}
			make_current();
		}
		return;
	}
	if (!is_current()) {
		return;
	}

	const Ref<InputEventMouseButton> button = p_event;
	if (button.is_valid()) {
		switch (button->get_button_index()) {
			case MOUSE_BUTTON_RIGHT:
				looking = button->is_pressed();
				input->set_mouse_mode(looking ? Input::MOUSE_MODE_CAPTURED : Input::MOUSE_MODE_VISIBLE);
				break;
			case MOUSE_BUTTON_WHEEL_UP:
				move_speed = Math::min(move_speed * 1.2, 200.0);
				break;
			case MOUSE_BUTTON_WHEEL_DOWN:
				move_speed = Math::max(move_speed / 1.2, 0.5);
				break;
			default:
				break;
		}
		return;
	}

	const Ref<InputEventMouseMotion> motion = p_event;
	if (motion.is_valid() && looking) {
		const Vector2 relative = motion->get_relative();
		yaw -= relative.x * mouse_sensitivity;
		pitch = Math::clamp(pitch - relative.y * mouse_sensitivity, -89.0, 89.0);
		set_rotation_degrees(Vector3(pitch, yaw, 0.0));
	}
}

void FreeCamera::_process(double p_delta) {
	if (!is_current()) {
		return;
	}
	Input *input = Input::get_singleton();

	// Godot's forward is -Z.
	Vector3 direction;
	if (input->is_physical_key_pressed(KEY_W)) {
		direction.z -= 1.0;
	}
	if (input->is_physical_key_pressed(KEY_S)) {
		direction.z += 1.0;
	}
	if (input->is_physical_key_pressed(KEY_A)) {
		direction.x -= 1.0;
	}
	if (input->is_physical_key_pressed(KEY_D)) {
		direction.x += 1.0;
	}
	if (input->is_physical_key_pressed(KEY_E)) {
		direction.y += 1.0;
	}
	if (input->is_physical_key_pressed(KEY_Q)) {
		direction.y -= 1.0;
	}
	if (direction == Vector3()) {
		return;
	}

	double speed = move_speed;
	if (input->is_physical_key_pressed(KEY_SHIFT)) {
		speed *= fast_multiplier;
	}
	translate(direction.normalized() * speed * p_delta);
}

void FreeCamera::set_move_speed(double p_speed) {
	move_speed = p_speed;
}

double FreeCamera::get_move_speed() const {
	return move_speed;
}

void FreeCamera::set_fast_multiplier(double p_multiplier) {
	fast_multiplier = p_multiplier;
}

double FreeCamera::get_fast_multiplier() const {
	return fast_multiplier;
}

void FreeCamera::set_mouse_sensitivity(double p_sensitivity) {
	mouse_sensitivity = p_sensitivity;
}

double FreeCamera::get_mouse_sensitivity() const {
	return mouse_sensitivity;
}

void FreeCamera::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_move_speed", "speed"), &FreeCamera::set_move_speed);
	ClassDB::bind_method(D_METHOD("get_move_speed"), &FreeCamera::get_move_speed);
	ClassDB::bind_method(D_METHOD("set_fast_multiplier", "multiplier"), &FreeCamera::set_fast_multiplier);
	ClassDB::bind_method(D_METHOD("get_fast_multiplier"), &FreeCamera::get_fast_multiplier);
	ClassDB::bind_method(D_METHOD("set_mouse_sensitivity", "sensitivity"), &FreeCamera::set_mouse_sensitivity);
	ClassDB::bind_method(D_METHOD("get_mouse_sensitivity"), &FreeCamera::get_mouse_sensitivity);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "move_speed", PROPERTY_HINT_RANGE, "0.5,200,0.5,suffix:m/s"), "set_move_speed", "get_move_speed");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "fast_multiplier", PROPERTY_HINT_RANGE, "1,10,0.1"), "set_fast_multiplier", "get_fast_multiplier");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "mouse_sensitivity", PROPERTY_HINT_RANGE, String::utf8("0.01,1,0.01,suffix:°/px")), "set_mouse_sensitivity", "get_mouse_sensitivity");
}
