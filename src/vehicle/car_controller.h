#pragma once

#include <godot_cpp/classes/vehicle_body3d.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/classes/vehicle_wheel3d.hpp>
#include <godot_cpp/templates/local_vector.hpp>

#include "vehicle/car_input.h"
#include "vehicle/car_body.h"
#include "vehicle/drivetrain.h"

// Plain getter/setter pair for an Inspector-tunable value.
#define CAR_PROPERTY(m_type, m_name)                         \
	void set_##m_name(m_type p_value) { m_name = p_value; } \
	m_type get_##m_name() const { return m_name; }

// Drives the VehicleWheel3D children from CarInput through the Drivetrain (engine, clutch,
// gearbox), plus the extra physics Godot's VehicleBody3D lacks: drag, anti-roll bars,
// downforce, Ackermann steering and driver assists (ABS, traction control, stability control).
// Wheels marked use_as_traction get engine force, use_as_steering get steering.
// Godot's VehicleBody3D drives along its local +Z axis; +X is the car's left side.
class CarController : public godot::VehicleBody3D {
	GDCLASS(CarController, godot::VehicleBody3D)

public:
	// Presets for how the car behaves; picking one in the menu also sets the assists.
	enum DriveMode {
		DRIVE_MODE_ROAD, // all assists, normal grip
		DRIVE_MODE_SPORT, // stability control off, a little more steering at speed
		DRIVE_MODE_DRIFT, // TC/ESC off, looser rear, handbrake breaks the rear away easily
	};

	void _ready() override;
	void _process(double p_delta) override;
	void _physics_process(double p_delta) override;

	void reset_upright();
	void teleport_to_start();
	void place_at(const godot::Transform3D &p_transform) { _place_at(p_transform); } // stopped, gearbox reset
	// The ignition key (engine_toggle action, I), like a real one: OFF -> ON -> START.
	//   OFF: a press turns it to ON (electrics, dash bulb check).
	//   ON, engine off: HOLD it to turn the key to START; the starter cranks while held and the
	//                   engine catches after ~0.9 s. Let go too early and it doesn't start.
	//                   The starter only works in neutral (N). A quick tap turns the key OFF.
	//   ON, engine running: a press turns it OFF.
	// After a stall the key stays at ON, so holding it again restarts.
	enum KeyPosition {
		KEY_OFF,
		KEY_ON,
		KEY_START,
	};
	// Instantly, no cranking (tests, respawn); the key follows. Running also leaves neutral
	// for the driving gear (Drive / 1st; an H-pattern stays in N).
	void set_engine_running(bool p_running);
	KeyPosition get_key_position() const { return key_position; }
	// Why the starter didn't turn (for the on-screen hint), empty if it did.
	bool is_start_blocked() const { return start_blocked; }
	// Sets the mode and its assist preset (the menu uses this; set_drive_mode keeps the assists).
	void apply_drive_mode(DriveMode p_mode);

	// The car a node belongs to: the nearest CarController among it and its ancestors.
	// Cockpit components use this, so they work when dropped anywhere inside any car model.
	static CarController *find_from(godot::Node *p_node);

	// Telemetry for the HUD, cockpit and debug gizmos.
	double get_speed_kmh() const { return get_linear_velocity().length() * 3.6; }
	double get_forward_speed() const;
	double get_throttle() const { return controls.throttle; }
	double get_brake() const { return controls.brake; }
	double get_steer() const { return controls.steer; }
	double get_clutch_pedal() const; // 0..1 down; the auto-clutch moves it during shifts too
	bool is_in_reverse() const { return in_reverse; }
	bool is_handbrake_on() const { return controls.handbrake; }
	double get_engine_rpm() const { return drivetrain.get_rpm(); }
	int get_gear() const { return drivetrain.get_gear(); } // -1 reverse, 0 neutral
	double get_redline_rpm() const { return drivetrain.redline_rpm; }
	bool is_ignition_on() const { return ignition; }
	double get_ignition_time() const { return ignition_time; } // s since the ignition came on
	bool is_engine_running() const { return drivetrain.is_running(); }
	bool is_engine_cranking() const { return drivetrain.is_cranking(); }
	bool is_engine_stalled() const { return drivetrain.is_stalled(); }
	// Simulated engine state for the gauges: coolant warms from cold to ~90 °C over a few
	// minutes of running and cools slowly when off; oil pressure follows the revs.
	double get_coolant_temp() const { return coolant_temp; }
	double get_oil_pressure() const { return drivetrain.is_running() ? 1.2 + 3.8 * godot::Math::clamp(get_engine_rpm() / 4000.0, 0.0, 1.0) : 0.0; }
	double get_fuel_level() const { return fuel_level; }
	double get_judder() const { return drivetrain.get_judder(); } // 0..1 drivetrain shudder
	double get_suspension_speed() const { return max_suspension_speed; } // m/s, fastest wheel this step
	bool is_abs_active() const { return abs_active; }
	bool is_tc_active() const { return tc_active; }
	// Lights, indicators, horn, windows, bonnet and trunk (see CarBody).
	const CarBody &get_body() const { return body; }
	bool are_headlights_on() const { return body.are_headlights_on(); }
	bool is_high_beam_on() const { return body.is_high_beam_on(); }
	bool is_indicator_lit(bool p_left) const { return body.is_indicator_lit(p_left); }
	bool is_horn_on() const { return body.is_horn_on(); }
	double get_opening(int p_opening) const { return body.get_opening(CarBody::Opening(p_opening)); }
	void toggle_opening(int p_opening); // as if its button was pressed (tests, menu)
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
	CAR_PROPERTY(bool, engine_running_at_start)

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

	void set_drive_mode(DriveMode p_mode) { drive_mode = p_mode; }
	DriveMode get_drive_mode() const { return drive_mode; }
	void set_input_device(CarInput::Device p_device) { input.device = p_device; }
	CarInput::Device get_input_device() const { return input.device; }
	CarInput &get_input() { return input; }

	// Drivetrain spec and settings.
	void set_gearbox_mode(Drivetrain::Mode p_mode) { drivetrain.set_mode(p_mode); }
	Drivetrain::Mode get_gearbox_mode() const { return drivetrain.mode; }
	void set_auto_clutch(bool p_value) { drivetrain.auto_clutch = p_value; }
	bool get_auto_clutch() const { return drivetrain.auto_clutch; }
	void set_gear_ratios(const godot::PackedFloat64Array &p_value) { drivetrain.gear_ratios = p_value; }
	godot::PackedFloat64Array get_gear_ratios() const { return drivetrain.gear_ratios; }
	void set_reverse_ratio(double p_value) { drivetrain.reverse_ratio = p_value; }
	double get_reverse_ratio() const { return drivetrain.reverse_ratio; }
	void set_final_drive(double p_value) { drivetrain.final_drive = p_value; }
	double get_final_drive() const { return drivetrain.final_drive; }
	void set_idle_rpm(double p_value) { drivetrain.idle_rpm = p_value; }
	double get_idle_rpm() const { return drivetrain.idle_rpm; }
	// Electronic top-speed limiter (km/h, 0 = none): the throttle fades out over the last 4 km/h.
	void set_speed_limit_kmh(double p_value) { speed_limit_kmh = p_value; }
	double get_speed_limit_kmh() const { return speed_limit_kmh; }
	void set_warmup_rpm(double p_value) { drivetrain.warmup_rpm = p_value; }
	double get_warmup_rpm() const { return drivetrain.warmup_rpm; }
	void set_warmup_seconds(double p_value) { drivetrain.warmup_seconds = p_value; }
	double get_warmup_seconds() const { return drivetrain.warmup_seconds; }
	void set_redline_rpm(double p_value) { drivetrain.redline_rpm = p_value; }
	void set_torque_curve(const godot::PackedVector2Array &p_value) { drivetrain.torque_curve = p_value; }
	godot::PackedVector2Array get_torque_curve() const { return drivetrain.torque_curve; }

	// Saves the player-facing driving and control settings (the menu calls this).
	void save_settings() const;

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
	void _update_body(double p_delta, const CarInput::State &p_controls);
	void _update_key(double p_delta);
	void _update_compression();
	void _apply_wheel_forces(double p_delta);
	void _apply_anti_roll();
	void _apply_aero();
	void _update_acceleration(double p_delta);
	void _update_rumble();
	void _stability_control(double p_steer_angle, double p_forward_speed);
	void _apply_suspension_settings();
	void _load_settings();
	void _place_at(const godot::Transform3D &p_transform);

	// Int versions for the editor (the enums live in plain C++ classes).
	int _get_gearbox_mode_int() const { return drivetrain.mode; }
	void _set_gearbox_mode_int(int p_value) { drivetrain.set_mode(Drivetrain::Mode(p_value)); }
	int _get_input_device_int() const { return input.device; }
	void _set_input_device_int(int p_value) { input.device = CarInput::Device(p_value); }

	// Tuning (real-world units; see the cheat sheet in the dev to-do doc).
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
	bool engine_running_at_start = false;
	double speed_limit_kmh = 0.0;
	double coolant_temp = 20.0; // °C, a cold start
	double fuel_level = 0.72;
	bool ignition = false;
	double ignition_time = 0.0;
	KeyPosition key_position = KEY_OFF;
	bool key_turning = false; // pressed at ON with the engine off: tap = OFF, hold = START
	double key_hold_time = 0.0;
	bool start_blocked = false; // at START but not in neutral
	DriveMode drive_mode = DRIVE_MODE_ROAD;

	CarInput input;
	CarInput::State controls; // this step's inputs
	Drivetrain drivetrain;
	CarBody body;

	bool in_reverse = false;
	bool abs_active = false;
	bool tc_active = false;
	bool esc_active = false;
	int esc_wheel = -1; // wheel index stability control is braking, -1 = none
	double esc_force = 0.0; // N
	double handbrake_release_time = 0.0; // s since the handbrake was let go (ESC waits a moment)

	godot::LocalVector<Wheel> wheels;
	double wheelbase = 2.6; // measured from the wheels in _ready
	double track_width = 1.55;
	godot::Transform3D start_transform;
	godot::Vector3 last_velocity;
	godot::Vector3 acceleration;
	double max_suspension_speed = 0.0; // m/s this step, for rumble
	double judder_phase = 0.0; // radians, for the shudder force
};

VARIANT_ENUM_CAST(CarController::DriveMode);
VARIANT_ENUM_CAST(CarController::KeyPosition);
