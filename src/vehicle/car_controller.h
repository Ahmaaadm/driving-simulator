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
	// Fixes everything worn or broken (engine, clutch, tyres, alignment, radiator) and fills the tank.
	void repair();
	void teleport_to_start();
	void place_at(const godot::Transform3D &p_transform) { _place_at(p_transform); } // stopped, gearbox reset
	void set_start_transform(const godot::Transform3D &p_transform) { start_transform = p_transform; } // where T recovers to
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
	// for the driving gear (Drive / 1st; with the player's clutch it stays in N).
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
	double get_steer() const { return controls.steer; } // the player's input, -1..1
	// The road wheels' steering angle (degrees, + = left), what the steering wheel follows.
	double get_steer_angle() const { return steer_angle_degrees; }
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
	// Battery charge 0..1: the starter cranks slowly below ~0.5 and only clicks when flat.
	// The alternator recharges it while running; the ignition and lights drain it when not.
	void set_battery(double p_value) { battery = godot::Math::clamp(p_value, 0.0, 1.0); }
	double get_battery() const { return battery; }
	static const double BATTERY_CONDITIONS[3]; // the menu's healthy / weak / flat charge
	double get_starter_strength() const;
	bool is_cranking_weak() const { return drivetrain.is_cranking_weak(); }
	// Turned over by the wheels through the clutch, not running (bump starting).
	bool is_engine_motoring() const { return drivetrain.is_motoring(); }
	bool is_being_pushed() const { return pushed; }
	bool is_bump_started() const { return bump_hint > 0.0; } // fired by the wheels a moment ago
	// How far the current camera is from a point in car space, measured the way the camera
	// itself sees the car (interpolated): at speed the physics position runs ahead of what
	// is drawn, which would make "is the camera inside the car?" flicker. Huge if no camera.
	double get_camera_distance(const godot::Vector3 &p_car_space) const;
	void set_engine_inertia(double p_value) { drivetrain.engine_inertia = p_value; }
	double get_engine_inertia() const { return drivetrain.engine_inertia; }
	// Simulated engine state for the gauges: coolant warms from cold to ~90 °C over a few
	// minutes of running and cools slowly when off; oil pressure follows the revs.
	double get_coolant_temp() const { return coolant_temp; }
	void set_coolant_temp(double p_value) { coolant_temp = p_value; } // tests: a warm engine
	double get_oil_pressure() const; // bar
	double get_fuel_level() const { return fuel_level; }
	double get_judder() const { return drivetrain.get_judder(); } // 0..1 drivetrain shudder
	double get_suspension_speed() const { return max_suspension_speed; } // m/s, fastest wheel this step
	bool is_abs_active() const { return abs_active; }
	bool is_tc_active() const { return tc_active; }
	// Lights, indicators, horn, windows, bonnet and trunk (see CarBody).
	const CarBody &get_body() const { return body; }
	const Drivetrain &get_drivetrain() const { return drivetrain; }
	// 0..1: how hard the engine shakes the cab right now (rough diesel idle, the jolt as it
	// catches or dies, revving), times engine_shake. The camera and mirrors feel it.
	double get_engine_vibration() const { return engine_vibration; }
	double get_boost() const { return drivetrain.get_boost(); }
	void set_engine_shake(double p_value) { engine_shake = p_value; }
	double get_engine_shake() const { return engine_shake; }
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
	double get_wheel_slip_angle(int p_index) const;
	// The ground under a tyre: its "surface" and "grip" metadata (set by Road / RoadTerrain).
	godot::String get_wheel_surface(int p_index) const; // "asphalt", "gravel", "grass"; empty in the air
	double get_wheel_surface_grip(int p_index) const; // 1.0 = asphalt // degrees between where the wheel points and where it goes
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
	// Tyres, differential, brakes and engine cooling (see tyre.h and _apply_wheel_forces).
	CAR_PROPERTY(double, wheel_inertia) // kg m² per wheel (tyre, rim, hub, disc)
	CAR_PROPERTY(double, tyre_slip_angle_peak) // degrees where the tyres corner hardest
	CAR_PROPERTY(int, differential) // 0 open, 1 limited slip, 2 locked
	CAR_PROPERTY(double, front_drive_share) // all-wheel drive: share of the torque to the front axle
	CAR_PROPERTY(double, lsd_preload) // N·m a limited-slip diff always resists with
	CAR_PROPERTY(double, lsd_lock) // share of the drive torque it can send to the slower wheel
	CAR_PROPERTY(double, brake_mass) // kg of disc / drum per wheel (how fast brakes heat)
	CAR_PROPERTY(double, brake_cooling) // W/K a brake sheds standing still (more with speed)
	CAR_PROPERTY(double, brake_fade_temp) // °C where braking starts to fade
	CAR_PROPERTY(double, engine_heat_capacity) // J/K of engine and coolant
	CAR_PROPERTY(double, radiator) // W/K the radiator sheds in full airflow
	// Per wheel, for the HUD, sound and tests.
	double get_wheel_spin(int p_index) const; // rad/s
	double get_tyre_load(int p_index) const; // N the tyre presses on the road (spring, damper, bar)
	double get_wheel_slip_ratio(int p_index) const;
	double get_wheel_grip_used(int p_index) const; // combined slip: < 1 gripping, > 1 sliding
	double get_wheel_skid(int p_index) const; // 1 gripping .. 0 fully sliding
	double get_brake_temp(int p_index) const; // °C
	double get_brake_fade() const; // 1 = full braking, lower when the hottest brake fades
	double get_front_aligning_torque() const { return aligning_torque; } // N·m through the steering
	void set_ffb_strength(double p_value) { ffb_strength = p_value; }
	double get_ffb_strength() const { return ffb_strength; }
	// Off on cars built before them (no ABS, traction or stability control): always disabled.
	void set_driver_aids(bool p_value) { driver_aids = p_value; _enforce_aids(); }
	bool get_driver_aids() const { return driver_aids; }
	void set_abs_enabled(bool p_value) { abs_enabled = p_value && driver_aids; }
	bool get_abs_enabled() const { return abs_enabled; }
	void set_tc_enabled(bool p_value) { tc_enabled = p_value && driver_aids; }
	bool get_tc_enabled() const { return tc_enabled; }
	void set_esc_enabled(bool p_value) { esc_enabled = p_value && driver_aids; }
	bool get_esc_enabled() const { return esc_enabled; }
	CAR_PROPERTY(bool, engine_running_at_start)

	// --- Running costs, wear and damage.
	CAR_PROPERTY(double, tank_size) // litres
	void set_tyre_pressure_setting(double p_value) { tyre_pressure = p_value; } // bar, cold, as set at the pump
	double get_tyre_pressure_setting() const { return tyre_pressure; }
	CAR_PROPERTY(bool, power_steering) // hydraulic: only assists with the engine running
	CAR_PROPERTY(bool, mirror_reverse_dip) // the passenger door mirror tilts down in reverse
	CAR_PROPERTY(bool, parking_sensors) // ultrasonic sensors in the bumpers beep near obstacles
	CAR_PROPERTY(int, seats) // incl. the driver, for the load setting
	CAR_PROPERTY(double, cargo_capacity) // kg of luggage / cargo when fully loaded
	double get_fuel_litres() const { return fuel_level * tank_size; }
	void set_fuel_litres(double p_value) { fuel_level = godot::Math::clamp(p_value / godot::Math::max(tank_size, 1.0), 0.0, 1.0); }
	double get_fuel_rate() const { return drivetrain.get_fuel_rate(); } // L/s
	bool is_out_of_fuel() const { return drivetrain.is_out_of_fuel(); }
	bool is_refuelling() const { return refuelling; }
	// Load: 0 = the driver alone, 1 = half the seats taken and some luggage, 2 = full.
	void set_load(int p_value);
	int get_load() const { return load; }
	double get_load_mass() const;
	// Mechanical damage on/off (over-revving, the clutch, punctures, crashes); off = a car that can't break.
	void set_damage_enabled(bool p_value) { damage_enabled = p_value; drivetrain.damage_enabled = p_value; }
	bool get_damage_enabled() const { return damage_enabled; }
	double get_engine_damage() const { return drivetrain.get_engine_damage(); }
	void set_engine_damage(double p_value) { drivetrain.set_engine_damage(p_value); }
	bool is_engine_seized() const { return drivetrain.is_seized(); }
	double get_engine_knock() const { return drivetrain.get_knock(); }
	bool is_misfiring() const { return drivetrain.is_misfiring(); }
	double get_clutch_temp() const { return drivetrain.get_clutch_temp(); }
	double get_clutch_wear() const { return drivetrain.get_clutch_wear(); }
	bool is_clutch_slipping() const { return drivetrain.is_clutch_slipping(); }
	bool is_grinding_gears() const { return drivetrain.is_grinding(); }
	double get_converter_ratio() const { return drivetrain.get_converter_ratio(); }
	bool is_converter_locked() const { return drivetrain.is_converter_locked(); }
	double get_coolant_level() const { return coolant_level; } // 1 full; a cracked radiator drains it
	double get_brake_vacuum() const { return brake_vacuum; } // the brake booster's reserve, 0..1
	bool has_steering_assist() const { return power_steering && drivetrain.is_running(); }
	// Tyres.
	double get_tyre_temp(int p_index) const; // °C
	double get_tyre_pressure(int p_index) const; // bar, now (rises as the tyre warms)
	double get_tyre_tread(int p_index) const; // 1 new .. 0 bald
	bool is_tyre_punctured(int p_index) const; // losing air
	void puncture_tyre(int p_index, double p_leak_per_second); // tests
	double get_wheel_toe(int p_index) const; // degrees knocked out of line (+ = toe left)
	void set_wheel_toe(int p_index, double p_degrees);
	double get_aquaplaning() const { return aquaplaning; } // 0..1, the worst tyre
	double get_road_wetness() const { return wetness; }
	// The last crash: how hard (m/s of sudden speed change), for the HUD and tests.
	double get_last_impact() const { return last_impact; }
	int get_impact_count() const { return impact_count; } // hits so far, for the driving score

	// --- Engine oil: level (burnt slowly, faster by a worn engine; a cracked sump leaks), age
	// (km since the change: old oil thins out) and temperature. Low or old oil means low
	// pressure; with no pressure the bearings fail.
	CAR_PROPERTY(double, oil_capacity) // litres, up to the dipstick's max mark
	double get_oil_litres() const { return oil_litres; }
	void set_oil_litres(double p_value) { oil_litres = godot::Math::clamp(p_value, 0.0, oil_capacity * 1.3); }
	double get_oil_level() const { return oil_litres / godot::Math::max(oil_capacity, 0.1); } // 1 = the max mark
	void add_oil(double p_litres) { set_oil_litres(oil_litres + p_litres); }
	double get_oil_temp() const { return oil_temp; }
	double get_oil_age_km() const { return oil_age_km; }
	void set_oil_age_km(double p_value) { oil_age_km = godot::Math::max(0.0, p_value); }
	bool is_oil_leaking() const { return oil_leak > 0.0; }
	// --- Battery: its age (years) lowers its capacity and how hard it can crank.
	void set_battery_age(double p_value) { battery_age = godot::Math::clamp(p_value, 0.0, 15.0); }
	double get_battery_age() const { return battery_age; }
	double get_battery_health() const { return godot::Math::clamp(1.0 - battery_age / 12.0, 0.1, 1.0); }
	double get_battery_voltage() const;
	// Workshop jobs (the car details panel).
	void set_coolant_level(double p_value) { coolant_level = godot::Math::clamp(p_value, 0.0, 1.0); }
	void fix_radiator() { coolant_leak = 0.0; }

	// --- Cooling system. Heat: ~32 % of the fuel's energy goes into the coolant (none on the
	// overrun's fuel cut). A wax thermostat opens 88 -> 100 °C; the engine-driven water pump
	// moves the coolant (it cavitates and stops circulating when the level is low); the
	// radiator sheds heat with the air through it (speed, or the electric fan: on at 102 °C,
	// off at 96, running on after the key is off when hot). The pressure cap (~1 bar) lifts the
	// boiling point to ~124 °C (~108 with a weak cap); above it the coolant boils out through
	// the cap. After a hard run, a stopped engine heat-soaks a few degrees hotter.
	// The dashboard gauge is buffered (it sits on the middle from ~80 to ~104 °C, as real ones
	// do) and reads low when its sensor is out of the coolant.
	enum ThermostatFault { THERMOSTAT_OK, THERMOSTAT_STUCK_OPEN, THERMOSTAT_STUCK_CLOSED };
	void set_ambient_temp(double p_value) { ambient_temp = godot::Math::clamp(p_value, -40.0, 50.0); }
	double get_ambient_temp() const { return ambient_temp; }
	double get_coolant_leak() const { return coolant_leak; }
	void set_coolant_leak(double p_value) { coolant_leak = godot::Math::max(0.0, p_value); } // level per s
	double get_thermostat_opening() const { return thermostat; }
	void set_thermostat_fault(int p_value) { thermostat_fault = godot::Math::clamp(p_value, 0, 2); }
	int get_thermostat_fault() const { return thermostat_fault; }
	bool is_fan_on() const { return fan_on; }
	void set_fan_fault(bool p_value) { fan_fault = p_value; }
	bool get_fan_fault() const { return fan_fault; }
	void set_cap_fault(bool p_value) { cap_fault = p_value; }
	bool get_cap_fault() const { return cap_fault; }
	double get_boiling_point() const;
	bool is_coolant_boiling() const { return boiling; }
	double get_coolant_pressure() const; // bar above the air
	double get_coolant_circulation() const { return circulation; } // 0..1+
	double get_coolant_gauge_temp() const; // what the dashboard needle shows
	// Oil: heated by friction and the pistons, cooled into the coolant and by air past the sump.
	void set_oil_temp(double p_value) { oil_temp = p_value; }
	double get_oil_leak() const { return oil_leak; }
	void set_oil_leak(double p_value) { oil_leak = godot::Math::max(0.0, p_value); } // L/s
	double get_oil_viscosity() const; // relative to hot (100 °C) oil
	// The fuel gauge: the tank's float, heavily damped (it barely moves in corners).
	double get_fuel_gauge() const { return fuel_gauge; }
	// The whole engine at the outside temperature (a car that has stood overnight).
	void cool_down();
	void set_tyre_tread(int p_index, double p_value);
	void inflate_tyres(); // back to the set pressure (a burst tyre stays flat)
	void replace_tyres(); // new tyres all round
	void set_clutch_wear(double p_value);
	double get_odometer_km() const { return odometer / 1000.0; }
	void save_condition() const; // oil, battery, wear, odometer... per car in the settings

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
	// Two gearboxes: automatic, or the manual worked with E / Q (an old saved H-pattern is the manual).
	void set_gearbox_mode(Drivetrain::Mode p_mode) { drivetrain.set_mode(automatic_only ? Drivetrain::MODE_AUTOMATIC : (manual_only || p_mode != Drivetrain::MODE_AUTOMATIC ? Drivetrain::MODE_SEQUENTIAL : Drivetrain::MODE_AUTOMATIC)); }
	// A car only ever built with an automatic (its selector is all its cockpit has): the
	// gearbox setting can't make it a manual; E / Q work the selector (limit / Touch Shift).
	void set_automatic_only(bool p_value) { automatic_only = p_value; if (p_value) { drivetrain.set_mode(Drivetrain::MODE_AUTOMATIC); } }
	bool get_automatic_only() const { return automatic_only; }
	// A car sold only with a manual gearbox: always the manual, with the player's clutch choice.
	void set_manual_only(bool p_value) { manual_only = p_value; if (p_value) { drivetrain.set_mode(Drivetrain::MODE_SEQUENTIAL); } }
	bool get_manual_only() const { return manual_only; }
	int get_auto_limit() const { return drivetrain.get_auto_limit(); }
	// What the selector shows: P / R / N / D, or the hold position (4, 3, ...); a manual's gear.
	godot::String get_selector_text() const;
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
	// Diesel idle governor, turbo lag, shift time (drivetrain) and brake build-up time.
	void set_diesel(bool p_value) { drivetrain.diesel = p_value; }
	bool get_diesel() const { return drivetrain.diesel; }
	void set_rev_rate(double p_value) { drivetrain.rev_rate = p_value; }
	double get_rev_rate() const { return drivetrain.rev_rate; }
	void set_engine_brake(double p_value) { drivetrain.engine_brake = p_value; }
	double get_engine_brake() const { return drivetrain.engine_brake; }
	void set_turbo_lag(double p_value) { drivetrain.turbo_lag = p_value; }
	double get_turbo_lag() const { return drivetrain.turbo_lag; }
	void set_converter_stall_rpm(double p_value) { drivetrain.converter_stall_rpm = p_value; }
	double get_converter_stall_rpm() const { return drivetrain.converter_stall_rpm; }
	void set_shift_time(double p_value) { drivetrain.shift_time = p_value; }
	double get_shift_time() const { return drivetrain.shift_time; }
	void set_brake_response(double p_value) { brake_response = p_value; }
	double get_brake_response() const { return brake_response; }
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
		// The tyre model's state.
		double spin = 0.0; // rad/s, + rolling forward
		double slip_ratio = 0.0;
		double tan_slip = 0.0; // tan(slip angle), relaxed over a short rolling distance
		double used = 0.0;
		double load = 0.0; // N on the tyre
		double last_compression = 0.0;
		double bar_load = 0.0; // N the anti-roll bar adds
		double brake_temp = 25.0; // °C
		double fx = 0.0, fy = 0.0;
		// Tyre condition.
		double tyre_temp = 25.0; // °C
		double air = 1.0; // air left, as a share of what was pumped in
		double leak = 0.0; // share of the air lost per second (a puncture)
		double tread = 1.0;
		double toe = 0.0; // rad, knocked out of line by a crash or a kerb
		double strike_rest = 0.0; // s until another hit can hurt this wheel (one kerb, one hit)
		double base_radius = 0.3;
	};

	void _read_input(double p_delta);
	void _update_body(double p_delta, const CarInput::State &p_controls);
	void _update_key(double p_delta);
	void _enforce_aids() {
		abs_enabled = abs_enabled && driver_aids;
		tc_enabled = tc_enabled && driver_aids;
		esc_enabled = esc_enabled && driver_aids;
	}
	void _update_compression();
	void _apply_wheel_forces(double p_delta);
	void _apply_anti_roll();
	void _apply_aero();
	void _update_acceleration(double p_delta);
	void _update_rumble();
	void _update_force_feedback();
	void _stability_control(double p_steer_angle, double p_forward_speed);
	void _apply_suspension_settings();
	void _load_settings();
	void _place_at(const godot::Transform3D &p_transform);
	void _update_fuel(double p_delta);
	void _update_mass();
	void _on_impact(const godot::Vector3 &p_local_dv);
	double _pressure_ratio(const Wheel &p_wheel) const; // pressure now / the set pressure
	class Weather *_weather() const;

	// Int versions for the editor (the enums live in plain C++ classes).
	int _get_gearbox_mode_int() const { return drivetrain.mode; }
	void _set_gearbox_mode_int(int p_value) { set_gearbox_mode(Drivetrain::Mode(p_value)); }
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
	double wheel_inertia = 1.0;
	double tyre_slip_angle_peak = 7.0;
	int differential = 0;
	double front_drive_share = 0.5;
	bool automatic_only = false;
	bool manual_only = false;
	double lsd_preload = 60.0;
	double lsd_lock = 0.3;
	double brake_mass = 6.0;
	double brake_cooling = 8.0;
	double brake_fade_temp = 550.0;
	double engine_heat_capacity = 50000.0;
	double radiator = 220.0;
	double aligning_torque = 0.0;
	double ffb_strength = 0.7;
	double ffb_last_steer = 0.0;
	double ffb_last_bump = 0.0;
	double front_used = 0.0; // the front tyres' combined slip (steering goes light past 1)
	bool abs_enabled = true;
	bool tc_enabled = true;
	bool esc_enabled = true;
	bool engine_running_at_start = false;
	bool driver_aids = true;
	double speed_limit_kmh = 0.0;
	double steer_angle_degrees = 0.0;
	double brake_response = 0.0; // s
	double brake_applied = 0.0;
	double coolant_temp = 20.0; // °C, a cold start
	double fuel_level = 0.72;
	double tank_size = 50.0;
	double tyre_pressure = 2.2;
	bool power_steering = true;
	bool mirror_reverse_dip = false;
	bool parking_sensors = false;
	int seats = 5;
	double cargo_capacity = 80.0;
	int load = 0;
	bool damage_enabled = true;
	bool refuelling = false;
	double station_check = 0.0;
	bool at_station = false;
	double base_mass = 0.0;
	godot::Vector3 base_com;
	double applied_mass = 0.0;
	double coolant_level = 1.0;
	double oil_capacity = 4.5;
	double oil_litres = 4.5;
	double oil_age_km = 3000.0;
	double oil_temp = 25.0;
	double oil_leak = 0.0; // L/s
	double battery_age = 2.0;
	double odometer = 0.0; // m
	double condition_save = 0.0;
	void _update_oil(double p_delta);
	void _load_condition();
	godot::String _condition_section() const;
	double coolant_leak = 0.0; // per s
	double ambient_temp = 25.0; // °C outside
	double thermostat = 0.0; // 0 shut .. 1 open
	int thermostat_fault = THERMOSTAT_OK;
	bool fan_on = false;
	bool fan_fault = false;
	bool cap_fault = false;
	bool boiling = false;
	double circulation = 0.0;
	double heat_soak = 0.0; // W still flowing out of the hot metal after the engine stopped
	double last_heat = 0.0;
	double fuel_gauge = -1.0;
	void _update_cooling(double p_delta, double p_speed);
	double brake_vacuum = 1.0;
	double last_brake_pedal = 0.0;
	double aquaplaning = 0.0;
	double wetness = 0.0;
	godot::Vector3 impact_dv; // car space, summed over the steps of one crash
	double last_impact = 0.0;
	int impact_count = 0;
	double settle_time = 0.5; // s after a teleport in which nothing counts as a crash
	unsigned int damage_seed = 777u;
	double _damage_random();
	mutable godot::ObjectID weather_id;
	bool ignition = false;
	double ignition_time = 0.0;
	double battery = 1.0;
	bool pushed = false;
	double bump_hint = 0.0;
	bool was_running = false;
	bool was_cranking = false;
	void _update_battery(double p_delta);
	KeyPosition key_position = KEY_OFF;
	bool key_turning = false; // pressed at ON with the engine off: tap = OFF, hold = START
	double key_hold_time = 0.0;
	bool start_blocked = false; // at START but not in neutral
	DriveMode drive_mode = DRIVE_MODE_ROAD;

	CarInput input;
	CarInput::State controls; // this step's inputs
	Drivetrain drivetrain;
	double engine_shake = 0.0; // 0 = smooth (petrol in a car), 1 = cab-over diesel under the seat
	double engine_vibration = 0.0;
	double engine_jolt = 0.0; // start / stop rock, decays
	double last_engine_rpm = 0.0;
	bool last_engine_running = false;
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

VARIANT_ENUM_CAST(CarController::ThermostatFault);
VARIANT_ENUM_CAST(CarController::DriveMode);
VARIANT_ENUM_CAST(CarController::KeyPosition);
