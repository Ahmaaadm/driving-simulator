#pragma once

#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/input_event.hpp>

// Debug fly camera for the Sandbox scene. The toggle_camera action (F2) switches it on and off.
// Hold right mouse to look, WASD to move, Q/E down/up, Shift = fast, mouse wheel = change speed.
class FreeCamera : public godot::Camera3D {
	GDCLASS(FreeCamera, godot::Camera3D)

public:
	void _ready() override;
	void _process(double p_delta) override;
	void _unhandled_input(const godot::Ref<godot::InputEvent> &p_event) override;

	void set_move_speed(double p_speed);
	double get_move_speed() const;
	void set_fast_multiplier(double p_multiplier);
	double get_fast_multiplier() const;
	void set_mouse_sensitivity(double p_sensitivity);
	double get_mouse_sensitivity() const;

protected:
	static void _bind_methods();

private:
	double move_speed = 10.0; // m/s
	double fast_multiplier = 4.0;
	double mouse_sensitivity = 0.15; // degrees per pixel

	double yaw = 0.0; // degrees
	double pitch = 0.0; // degrees
	bool looking = false;
	godot::ObjectID previous_camera; // restored when the fly camera is switched off
};
