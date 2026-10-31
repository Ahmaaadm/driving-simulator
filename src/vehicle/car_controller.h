#pragma once

#include <godot_cpp/classes/vehicle_body3d.hpp>
#include <godot_cpp/classes/vehicle_wheel3d.hpp>
#include <godot_cpp/templates/local_vector.hpp>

// Phase 2 car: reads the input actions and drives the VehicleWheel3D children.
// Wheels marked use_as_traction get engine force, use_as_steering get steering.
// Godot's VehicleBody3D drives along its local +Z axis.
class CarController : public godot::VehicleBody3D {
	GDCLASS(CarController, godot::VehicleBody3D)

public:
	void _ready() override;
	void _physics_process(double p_delta) override;

	void reset_upright();
	void teleport_to_start();

	double get_speed_kmh() const { return get_linear_velocity().length() * 3.6; }
	double get_forward_speed() const;
	double get_throttle() const { return throttle_input; }
	double get_brake() const { return brake_input; }
	double get_steer() const { return steer_input; }
	bool is_in_reverse() const { return in_reverse; }

	void set_max_drive_force(double p_value) { max_drive_force = p_value; }
	double get_max_drive_force() const { return max_drive_force; }
	void set_max_power(double p_value) { max_power = p_value; }
	double get_max_power() const { return max_power; }
	void set_max_brake_force(double p_value) { max_brake_force = p_value; }
	double get_max_brake_force() const { return max_brake_force; }
	void set_brake_bias_front(double p_value) { brake_bias_front = p_value; }
	double get_brake_bias_front() const { return brake_bias_front; }
	void set_handbrake_force(double p_value) { handbrake_force = p_value; }
	double get_handbrake_force() const { return handbrake_force; }
	void set_max_steer_angle(double p_value) { max_steer_angle = p_value; }
	double get_max_steer_angle() const { return max_steer_angle; }
	void set_high_speed_steer_angle(double p_value) { high_speed_steer_angle = p_value; }
	double get_high_speed_steer_angle() const { return high_speed_steer_angle; }
	void set_drag_coefficient(double p_value) { drag_coefficient = p_value; }
	double get_drag_coefficient() const { return drag_coefficient; }
	void set_frontal_area(double p_value) { frontal_area = p_value; }
	double get_frontal_area() const { return frontal_area; }
	void set_rolling_resistance(double p_value) { rolling_resistance = p_value; }
	double get_rolling_resistance() const { return rolling_resistance; }

protected:
	static void _bind_methods();

private:
	void _read_input(double p_delta);
	void _apply_wheel_forces(double p_delta);
	void _apply_resistance();
	void _place_at(const godot::Transform3D &p_transform);

	// Tuning (real-world units; see the cheat sheet in the dev to-do doc).
	double max_drive_force = 4000.0; // N at the wheels, all driven wheels together
	double max_power = 90000.0; // W at the wheels; limits force at speed
	double reverse_ratio = 0.4; // fraction of drive force available in reverse
	double max_brake_force = 14000.0; // N, all wheels together
	double brake_bias_front = 0.65;
	double handbrake_force = 8000.0; // N, rear wheels together
	double max_steer_angle = 32.0; // degrees at standstill
	double high_speed_steer_angle = 9.0; // degrees at steer_reduction_speed
	double steer_reduction_speed = 150.0; // km/h
	double drag_coefficient = 0.30;
	double frontal_area = 2.2; // m²
	double rolling_resistance = 0.012;

	// Keyboard keys are on/off, so inputs ramp instead of jumping (units per second).
	double steer_speed = 3.0;
	double steer_return_speed = 6.0;
	double pedal_speed = 4.0;

	double throttle_input = 0.0;
	double brake_input = 0.0;
	double steer_input = 0.0; // -1 right .. +1 left (VehicleBody3D convention)
	bool handbrake_input = false;
	bool in_reverse = false;

	godot::LocalVector<godot::VehicleWheel3D *> wheels;
	godot::Transform3D start_transform;
};
