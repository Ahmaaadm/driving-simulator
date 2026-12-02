#pragma once

#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/input_event.hpp>

#include "core/node_ref.h"

// Temporary third-person camera that follows the car (replaced by the FPV camera in Phase 4).
// Click to capture the mouse and orbit around the car, Esc releases it. While driving, the
// view swings back behind the car after a moment without mouse movement.
class ChaseCamera : public godot::Camera3D {
	GDCLASS(ChaseCamera, godot::Camera3D)

public:
	void _ready() override;
	void _process(double p_delta) override;
	void _unhandled_input(const godot::Ref<godot::InputEvent> &p_event) override;

	void set_target(godot::Node3D *p_target) { target_ref.set(p_target); }
	godot::Node3D *get_target() const { return target_ref.get(); }
	void set_distance(double p_value) { distance = p_value; }
	double get_distance() const { return distance; }
	void set_height(double p_value) { height = p_value; }
	double get_height() const { return height; }
	void set_follow_speed(double p_value) { follow_speed = p_value; }
	double get_follow_speed() const { return follow_speed; }
	void set_mouse_sensitivity(double p_value) { mouse_sensitivity = p_value; }
	double get_mouse_sensitivity() const { return mouse_sensitivity; }
	void set_recenter_delay(double p_value) { recenter_delay = p_value; }
	double get_recenter_delay() const { return recenter_delay; }

protected:
	static void _bind_methods();

private:
	void _place(const godot::Transform3D &p_target);
	static double _heading(const godot::Transform3D &p_target);

	NodeRef<godot::Node3D> target_ref;
	double distance = 6.5; // m behind the target
	double height = 2.2; // m above the target
	double look_height = 1.0; // m above the target origin
	double follow_speed = 6.0; // how fast the view turns to follow the car; higher = tighter
	double mouse_sensitivity = 0.15; // degrees per pixel
	double recenter_delay = 1.5; // s without mouse movement before the view swings back
	double recenter_speed = 2.5;

	double follow_yaw = 0.0; // smoothed car heading, radians
	double reverse_yaw = 0.0; // swung round to the front while reversing
	double orbit_yaw = 0.0; // mouse offset around the car, radians
	double orbit_pitch = 0.0; // mouse offset up/down, radians
	double idle_time = 0.0;
};
