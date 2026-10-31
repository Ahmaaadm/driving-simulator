#pragma once

#include <godot_cpp/classes/vehicle_body3d.hpp>
#include <godot_cpp/classes/vehicle_wheel3d.hpp>
#include <godot_cpp/templates/local_vector.hpp>

// Plain getter/setter pair for an Inspector-tunable value.
#define CAR_PROPERTY(m_type, m_name)                         \
	void set_##m_name(m_type p_value) { m_name = p_value; } \
	m_type get_##m_name() const { return m_name; }

// Drives the VehicleWheel3D children from the input actions, plus the extra physics
// Godot's VehicleBody3D lacks: drag, anti-roll bars, downforce, Ackermann steering and
// driver assists (ABS, traction control, stability control).
// Wheels marked use_as_traction get engine force, use_as_steering get steering.
// Godot's VehicleBody3D drives along its local +Z axis; +X is the car's left side.
class CarController : public godot::VehicleBody3D {
	GDCLASS(CarController, godot::VehicleBody3D)

public:
	void _ready() override;
	void _process(double p_delta) override;
	void _physics_process(double p_delta) override;

	void reset_upright();
	void teleport_to_start();

	// The car a node belongs to: the nearest CarController among it and its ancestors.
	// Cockpit components use this, so they work when dropped anywhere inside any car model.
	static CarController *find_from(godot::Node *p_node);

	// Telemetry for the HUD and debug gizmos.
	double get_speed_kmh() const { return get_linear_velocity().length() * 3.6; }
	double get_forward_speed() const;
	double get_throttle() const { return throttle_input; }
	double get_brake() const { return brake_input; }
	double get_steer() const { return steer_input; }
	bool is_in_reverse() const { return in_reverse; }
	bool is_handbrake_on() const { return handbrake_input; }
	// Placeholder engine for the gauges until the real drivetrain (Phase 7): a 5-speed
	// automatic driven from wheel speed. Gear -1 = reverse, 1..5 = forward.
	double get_engine_rpm() const { return engine_rpm; }
	int get_gear() const { return gear; }
	double get_redline_rpm() const { return REDLINE_RPM; }
	bool is_abs_active() const { return abs_active; }
	bool is_tc_active() const { return tc_active; }
	bool is_esc_active() const { return esc_active; }
	int get_wheel_count() const { return wheels.size(); }
	godot::VehicleWheel3D *get_wheel(int p_index) const;
	double get_wheel_compression(int p_index) const; // metres, 0 = fully extended
	double get_wheel_load(int p_index) const; // N from the spring, without damping
	double get_wheel_drive_force(int p_index) const; // N, this physics step
	double get_wheel_brake_force(int p_index) const; // N, this physics step (incl. handbrake and ESC)
	godot::Vector3 get_wheel_mount(int p_index) const; // world position of the suspension mount
	godot::Vector3 get_wheel_forward(int p_index) const; // world direction the wheel points (steered)
	godot::Vector3 get_wheel_velocity(int p_index) const; // world velocity of the car at the tyre contact
	double get_wheel_slip_angle(int p_index) const; // degrees between where the wheel points and where it goes
	int get_esc_wheel() const { return esc_wheel; }
	godot::Vector3 get_center_of_mass_global() const;
	godot::Vector3 get_acceleration() const { return acceleration; } // world, m/s², smoothed
	godot::Vector3 get_local_acceleration() const; // car space: +X left, +Y up, +Z forward
	double get_body_slip_angle() const; // degrees between where the car points and where it goes

	CAR_PROPERTY(double, max_drive_force)
	CAR_PROPERTY(double, max_power)
	CAR_PROPERTY(double, max_brake_force)
	CAR_PROPERTY(double, brake_bias_front)
	CAR_PROPERTY(double, handbrake_force)
	CAR_PROPERTY(double, max_steer_angle)
	CAR_PROPERTY(double, high_speed_steer_angle)
	CAR_PROPERTY(double, ackermann)
	CAR_PROPERTY(double, anti_roll_front)
	CAR_PROPERTY(double, anti_roll_rear)
	CAR_PROPERTY(double, downforce)
	CAR_PROPERTY(double, drag_coefficient)
	CAR_PROPERTY(double, frontal_area)
	CAR_PROPERTY(double, rolling_resistance)
	CAR_PROPERTY(bool, abs_enabled)
	CAR_PROPERTY(bool, tc_enabled)
	CAR_PROPERTY(bool, esc_enabled)

	// These push their values to the wheels, so they can be tuned while driving.
	void set_spring_rate(double p_value);
	double get_spring_rate() const { return spring_rate; }
	void set_damper_bump(double p_value);
	double get_damper_bump() const { return damper_bump; }
	void set_damper_rebound(double p_value);
	double get_damper_rebound() const { return damper_rebound; }
	void set_front_grip(double p_value);
	double get_front_grip() const { return front_grip; }
	void set_rear_grip(double p_value);
	double get_rear_grip() const { return rear_grip; }

protected:
	static void _bind_methods();

private:
	struct Wheel {
		godot::VehicleWheel3D *node = nullptr;
		godot::Vector3 mount; // suspension mount point in car space (the wheel's scene position)
		bool front = false;
		double compression = 0.0;
		double length = 0.0; // real suspension length, mount point to wheel centre
		double abs_factor = 1.0; // brake multiplier, lowered by ABS
		double tc_factor = 1.0; // drive multiplier, lowered by traction control
		double drive_force = 0.0; // N applied this step
		double brake_force = 0.0; // N applied this step
	};

	void _read_input(double p_delta);
	void _update_compression();
	void _apply_wheel_forces(double p_delta);
	void _apply_anti_roll();
	void _apply_aero();
	void _update_acceleration(double p_delta);
	void _update_placeholder_engine(double p_delta);
	void _stability_control(double p_steer_angle, double p_forward_speed);
	void _apply_suspension_settings();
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
	double ackermann = 1.0; // 0 = both front wheels parallel, 1 = full Ackermann geometry
	double spring_rate = 35000.0; // N/m per wheel
	double damper_bump = 3500.0; // N·s/m per wheel, compressing
	double damper_rebound = 4500.0; // N·s/m per wheel, extending
	double front_grip = 1.0; // tyre friction coefficient
	double rear_grip = 1.1; // a little more than the front = mild understeer, like most road cars
	double anti_roll_front = 15000.0; // N/m of left/right compression difference
	double anti_roll_rear = 8000.0;
	double downforce = 0.15; // N per (m/s)²
	double drag_coefficient = 0.30;
	double frontal_area = 2.2; // m²
	double rolling_resistance = 0.012;
	bool abs_enabled = true;
	bool tc_enabled = true;
	bool esc_enabled = true;

	// Keyboard keys are on/off, so inputs ramp instead of jumping (units per second).
	double steer_speed = 3.0;
	double steer_return_speed = 6.0;
	double pedal_speed = 4.0;

	double throttle_input = 0.0;
	double brake_input = 0.0;
	double steer_input = 0.0; // -1 right .. +1 left (VehicleBody3D convention)
	bool handbrake_input = false;
	bool in_reverse = false;
	bool abs_active = false;
	bool tc_active = false;
	bool esc_active = false;
	int esc_wheel = -1; // wheel index stability control is braking, -1 = none
	double esc_force = 0.0; // N

	godot::LocalVector<Wheel> wheels;
	double wheelbase = 2.6; // measured from the wheels in _ready
	double track_width = 1.55;
	godot::Transform3D start_transform;
	godot::Vector3 last_velocity;
	godot::Vector3 acceleration;

	static constexpr double IDLE_RPM = 800.0;
	static constexpr double REDLINE_RPM = 6500.0;
	double engine_rpm = IDLE_RPM;
	int gear = 1;
};
