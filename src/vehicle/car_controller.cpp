#include "vehicle/car_controller.h"
#include "vehicle/exhaust_smoke.h"

#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/viewport.hpp>

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/core/math.hpp>

#include "camera/free_camera.h"
#include "core/settings.h"
#include "vehicle/tyre.h"
#include "world/parking_lot.h"
#include "world/weather.h"

#include <godot_cpp/classes/scene_tree.hpp>

#include <vector>

using namespace godot;

namespace {
constexpr double AIR_DENSITY = 1.225; // kg/m³
constexpr double GRAVITY = 9.81; // m/s²
constexpr double TYRE_SET_TEMP = 25.0; // °C the tyre pressures are set at
constexpr double PETROL_J_PER_L = 34.2e6;
constexpr double DIESEL_J_PER_L = 38.6e6;

// VehicleWheel3D::get_skidinfo() is 1.0 with full grip and drops below 1.0 when the
// tyre is pushed past its grip. ABS and traction control act below this value.
constexpr double SLIP_LIMIT = 0.9;

constexpr double ESC_GAIN = 30000.0; // N of brake per rad/s of yaw-rate error
constexpr double ESC_MAX_FORCE = 8000.0; // N
constexpr double STEER_ASSIST_GRIP = 1.0; // g of cornering a full key press asks for
constexpr double STEER_ASSIST_SLIP = 3.5; // degrees: front tyre slip angle near peak grip
constexpr double STEER_RATE = 25.0; // degrees/s the road wheels turn (x ~14 at the steering wheel)
constexpr double STEER_RETURN_RATE = 40.0; // hands turning it back toward straight
constexpr double STEER_STATIC_EFFORT = 0.45; // standing on asphalt the wheel turns at 55 % of the rolling rate (power steering)
constexpr double STEER_FREE_SPEED = 2.5; // m/s (9 km/h): rolling fast enough for the tyres not to scrub
constexpr double SELF_ALIGN_START = 0.7; // m/s: below this a released wheel stays put
constexpr double SELF_ALIGN_FULL = 8.0; // m/s more until the full self-centring pull (~30 km/h)
constexpr double SELF_ALIGN_BASE = 3.5; // degrees/s of road-wheel angle
constexpr double SELF_ALIGN_PER_DEGREE = 1.6; // more pull the more lock is on
constexpr double ESC_HANDBRAKE_PAUSE = 0.7; // s after the handbrake: a handbrake turn is on purpose
constexpr double JUDDER_FORCE = 900.0; // N of fore-aft shudder at full judder
constexpr double JUDDER_HZ = 11.0;

// What each drive mode changes on top of the car's own tuning.
struct ModeTuning {
	double torque_scale; // engine torque multiplier
	bool sport_shifting; // automatic revs higher before shifting
	double rear_grip_scale;
	double handbrake_grip_scale; // rear grip while the handbrake locks the rear wheels
	double extra_lock; // degrees of steering lock added at standstill
	double extra_high_speed_lock; // degrees added at speed
};
constexpr ModeTuning MODE_TUNING[] = {
	{ 1.0, false, 1.0, 0.5, 0.0, 0.0 }, // road
	{ 1.25, true, 1.0, 0.4, 0.0, 3.0 }, // sport
	{ 1.2, true, 0.85, 0.3, 12.0, 7.0 }, // drift
};
} // namespace

void CarController::_ready() {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	if (!has_node("ExhaustSmoke")) {
		ExhaustSmoke *smoke = memnew(ExhaustSmoke);
		smoke->set_name("ExhaustSmoke");
		add_child(smoke);
	}

	wheels.clear();
	double front_z = 0.0;
	double rear_z = 0.0;
	int front_count = 0;
	int rear_count = 0;
	double min_x = 0.0;
	double max_x = 0.0;
	for (int i = 0; i < get_child_count(); i++) {
		VehicleWheel3D *node = Object::cast_to<VehicleWheel3D>(get_child(i));
		if (!node) {
			continue;
		}
		Wheel wheel;
		wheel.node = node;
		wheel.mount = node->get_position();
		// Wheels in front of the body origin count as front axle.
		wheel.front = wheel.mount.z > 0.0;
		wheel.length = node->get_suspension_rest_length();
		wheels.push_back(wheel);

		// The tyre meshes are placed by _process, every rendered frame.
		for (int j = 0; j < node->get_child_count(); j++) {
			Node3D *visual = Object::cast_to<Node3D>(node->get_child(j));
			if (visual) {
				visual->set_physics_interpolation_mode(PHYSICS_INTERPOLATION_MODE_OFF);
			}
		}

		if (wheel.front) {
			front_z += wheel.mount.z;
			front_count++;
			min_x = Math::min(min_x, double(wheel.mount.x));
			max_x = Math::max(max_x, double(wheel.mount.x));
		} else {
			rear_z += wheel.mount.z;
			rear_count++;
		}
	}
	if (front_count > 0 && rear_count > 0) {
		wheelbase = front_z / front_count - rear_z / rear_count;
		track_width = max_x - min_x;
	}

	for (Wheel &wheel : wheels) {
		wheel.base_radius = wheel.node->get_radius();
	}
	base_mass = get_mass();
	base_com = get_center_of_mass();
	applied_mass = base_mass;
	_apply_suspension_settings();
	start_transform = get_global_transform();
	set_engine_running(engine_running_at_start);
	_load_settings();
	oil_litres = oil_capacity;
	_load_condition();
	if (!engine_running_at_start) {
		drivetrain.select_neutral(); // parked: engine off, gearbox in N
	}
}

void CarController::_process(double p_delta) {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}

	// VehicleBody3D places each wheel node from its mis-scaled suspension length (see
	// _apply_suspension_settings), so move the visible meshes to the real wheel centre.
	// Work in car space: with physics interpolation the wheel node is placed relative to the
	// car's interpolated transform, so any world-space position here would lag or lead it by
	// up to one physics step of travel and make the tyres shake at speed.
	for (const Wheel &wheel : wheels) {
		const Vector3 centre = wheel.mount - Vector3(0, wheel.length, 0); // suspension runs along the car's -Y
		const Vector3 local = wheel.node->get_transform().affine_inverse().xform(centre);
		for (int i = 0; i < wheel.node->get_child_count(); i++) {
			Node3D *visual = Object::cast_to<Node3D>(wheel.node->get_child(i));
			if (visual) {
				visual->set_position(local);
			}
		}
	}
}

void CarController::_physics_process(double p_delta) {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}

	_read_input(p_delta);
	_update_battery(p_delta);
	_update_fuel(p_delta);
	_update_oil(p_delta);
	_update_compression();
	_apply_wheel_forces(p_delta);
	_apply_anti_roll();
	_apply_aero();
	_update_acceleration(p_delta);
	_update_rumble();
}

CarController *CarController::find_from(Node *p_node) {
	for (Node *node = p_node; node; node = node->get_parent()) {
		if (CarController *car = Object::cast_to<CarController>(node)) {
			return car;
		}
	}
	return nullptr;
}

const double CarController::BATTERY_CONDITIONS[3] = { 1.0, 0.3, 0.06 };

double CarController::get_camera_distance(const Vector3 &p_car_space) const {
	const Viewport *viewport = get_viewport();
	const Camera3D *camera = viewport ? viewport->get_camera_3d() : nullptr;
	if (!camera) {
		return 1e9;
	}
	// get_global_transform_interpolated() isn't const in the bindings, though it only reads.
	return camera->get_global_position().distance_to(const_cast<CarController *>(this)->get_global_transform_interpolated().xform(p_car_space));
}

double CarController::get_starter_strength() const {
	// Cranking speed falls off steeply as the battery's voltage sags under the starter's load;
	// an old battery sags more (higher internal resistance).
	// Cold: the battery's chemistry is slow (at -18 °C it gives ~60 % of its cranking power)
	// and thick oil drags the engine.
	const double cold_battery = Math::lerp(0.6, 1.0, Math::smoothstep(-25.0, 20.0, ambient_temp));
	const double drag = Math::lerp(0.75, 1.0, Math::smoothstep(-25.0, 25.0, oil_temp));
	return Math::smoothstep(0.12, 0.55, battery * Math::lerp(0.55, 1.0, get_battery_health()) * cold_battery) * drag;
}

double CarController::get_battery_voltage() const {
	if (drivetrain.is_running()) {
		return 14.1 - (body.are_headlights_on() ? 0.15 : 0.0); // the alternator charging
	}
	const double rest = 11.7 + 1.0 * battery - (ignition ? 0.1 : 0.0);
	if (drivetrain.is_cranking()) {
		return rest - (1.8 + 1.6 * (1.0 - get_battery_health())) * Math::smoothstep(0.05, 0.4, battery); // sags under the starter
	}
	return rest;
}

void CarController::_update_battery(double p_delta) {
	constexpr double ALTERNATOR = 1.0 / 1800.0; // per s: a flat battery takes half an hour's driving
	constexpr double STARTER_DRAW = 0.006; // per s cranking
	constexpr double IGNITION_DRAW = 0.0002; // per s with the key on and the engine off
	constexpr double LIGHTS_DRAW = 0.0008; // per s with the headlights on and the engine off
	constexpr double PUSH_FORCE = 750.0; // N: three people pushing
	constexpr double PUSH_SPEED = 4.2; // m/s: as fast as they can run with it
	// An old battery holds less: the same draw empties it sooner.
	const double capacity = Math::lerp(0.3, 1.0, get_battery_health());
	if (drivetrain.is_running()) {
		battery += ALTERNATOR * p_delta / capacity;
	} else {
		if (drivetrain.is_cranking()) {
			battery -= STARTER_DRAW * p_delta / capacity;
		}
		if (ignition) {
			battery -= IGNITION_DRAW * p_delta / capacity;
		}
		if (body.are_headlights_on()) {
			battery -= LIGHTS_DRAW * p_delta / capacity;
		}
	}
	battery = Math::clamp(battery, 0.0, 1.0);
	// Caught without the starter: the wheels started it.
	bump_hint = Math::max(0.0, bump_hint - p_delta);
	if (drivetrain.is_running() && !was_running && !was_cranking) {
		bump_hint = 3.0;
	}
	was_running = drivetrain.is_running();
	was_cranking = drivetrain.is_cranking();
	drivetrain.ignition = ignition;
	drivetrain.starter_strength = get_starter_strength();
	drivetrain.spark = battery > 0.03;

	// Helpers pushing from behind (bump starting): only up to running speed, on the ground.
	pushed = controls.push && Math::abs(get_forward_speed()) < PUSH_SPEED;
	if (pushed) {
		bool grounded = false;
		for (const Wheel &wheel : wheels) {
			grounded = grounded || wheel.node->is_in_contact();
		}
		pushed = grounded;
	}
	if (pushed) {
		const Vector3 forward = get_global_basis().get_column(2);
		const double fade = Math::clamp((PUSH_SPEED - get_forward_speed()) / 1.0, 0.0, 1.0);
		apply_central_force(Vector3(forward.x, 0.0, forward.z).normalized() * PUSH_FORCE * fade);
	}
}

void CarController::_update_acceleration(double p_delta) {
	// Velocity differences are noisy at 100 Hz, so smooth over roughly 0.1 s.
	const Vector3 velocity = get_linear_velocity();
	const Vector3 raw = (velocity - last_velocity) / p_delta;
	acceleration = acceleration.lerp(raw, 1.0 - Math::exp(-p_delta / 0.1));
	last_velocity = velocity;

	// Crashes: a sudden change of speed across the ground far beyond what tyres can do
	// (> 6 g) is something hit. Sum it over the steps of the hit, then judge it.
	settle_time = Math::max(0.0, settle_time - p_delta);
	Vector3 local = get_global_basis().xform_inv(raw);
	local.y = 0.0; // landings are the suspension's business
	if (settle_time <= 0.0 && local.length() > 6.0 * GRAVITY) {
		impact_dv += local * p_delta;
	} else if (impact_dv.length_squared() > 0.0) {
		_on_impact(impact_dv);
		impact_dv = Vector3();
	}
}

double CarController::_damage_random() {
	damage_seed = damage_seed * 1664525u + 1013904223u;
	return double(damage_seed >> 8) / double(1u << 24);
}

void CarController::_on_impact(const Vector3 &p_local_dv) {
	const double hit = p_local_dv.length();
	last_impact = hit;
	impact_count++;
	if (!damage_enabled || hit < 2.5) {
		return;
	}
	// The car's speed jumped away from what it hit: the hit is toward -dv.
	const Vector3 toward = -p_local_dv / hit;
	// Head-on: the radiator cracks and leaks; hard enough, the engine itself is hurt.
	if (hit > 8.0) {
		oil_leak += (hit - 8.0) * 0.0004; // the sump cracks
	}
	if (toward.z > 0.6) {
		coolant_leak += (hit - 2.5) * 0.0012;
		if (hit > 13.0) {
			drivetrain.set_engine_damage(drivetrain.get_engine_damage() + (hit - 13.0) * 0.04);
		}
	}
	// The wheel nearest the hit takes it: knocked out of line, maybe a burst tyre.
	int nearest = -1;
	double best = -2.0;
	for (int i = 0; i < int(wheels.size()); i++) {
		Vector3 mount = wheels[i].mount;
		mount.y = 0.0;
		const double score = mount.normalized().dot(toward);
		if (score > best) {
			best = score;
			nearest = i;
		}
	}
	if (nearest >= 0 && hit > 4.0 && best > 0.3) {
		Wheel &wheel = wheels[nearest];
		const double sign = _damage_random() < 0.5 ? -1.0 : 1.0;
		wheel.toe = Math::clamp(wheel.toe + sign * (hit - 4.0) * 0.002, -0.08, 0.08);
		if (hit > 6.0 && _damage_random() < 0.04 * (hit - 6.0)) {
			wheel.leak = Math::max(wheel.leak, 0.25);
		}
	}
}

double CarController::get_load_mass() const {
	// People at 75 kg in the seats beside / behind the driver, and the luggage.
	const double share = load == 0 ? 0.0 : (load == 1 ? 0.5 : 1.0);
	return Math::round((seats - 1) * share) * 75.0 + cargo_capacity * share;
}

void CarController::set_load(int p_value) {
	load = Math::clamp(p_value, 0, 2);
	_update_mass();
}

void CarController::_update_mass() {
	if (base_mass <= 0.0) {
		return;
	}
	// The car's mass is its curb weight, which counts a full tank: lighter as it burns fuel.
	const double fuel_kg = (get_fuel_litres() - tank_size) * (drivetrain.diesel ? 0.84 : 0.74);
	const double carried = get_load_mass();
	const double mass = base_mass + fuel_kg + carried;
	if (Math::abs(mass - applied_mass) < 2.0) {
		return;
	}
	applied_mass = mass;
	// Passengers and luggage sit behind and a little above the car's own centre of mass.
	const Vector3 load_centre = base_com + Vector3(0.0, 0.12, -0.45);
	set_center_of_mass(base_com.lerp(load_centre, carried / mass));
	set_mass(mass);
	_apply_suspension_settings();
}

Weather *CarController::_weather() const {
	Weather *weather = Object::cast_to<Weather>(ObjectDB::get_instance(weather_id));
	if (!weather && is_inside_tree()) {
		weather = Object::cast_to<Weather>(get_tree()->get_first_node_in_group("weather"));
		weather_id = weather ? ObjectID(weather->get_instance_id()) : ObjectID();
	}
	return weather;
}

void CarController::_update_fuel(double p_delta) {
	double litres = get_fuel_litres();
	litres = Math::max(0.0, litres - drivetrain.get_fuel_rate() * p_delta);
	// The pump draws from the bottom of the tank: with the last few litres, hard cornering or
	// braking throws the fuel away from the pickup and the engine stumbles; empty, it dies.
	double supply = Math::clamp(litres / 0.4, 0.0, 1.0);
	if (litres < 5.0) {
		const Vector3 local = get_local_acceleration();
		const double slosh = Vector2(local.x, local.z).length() / GRAVITY;
		const double holds = 0.25 + 0.65 * litres / 5.0; // g the fuel stays put to
		supply *= 1.0 - Math::smoothstep(holds, holds + 0.2, slosh);
	}
	drivetrain.fuel_supply = supply;
	// The gauge's float: damped hard (half a minute), it still nods a little under g.
	{
		const Vector3 local = get_local_acceleration();
		const double nod = Math::clamp(-local.z / GRAVITY, -1.0, 1.0) * 0.03 * (1.0 - Math::abs(fuel_level - 0.5) * 2.0 * 0.5);
		const double reading = Math::clamp(litres / Math::max(tank_size, 1.0) + nod, 0.0, 1.0);
		fuel_gauge = fuel_gauge < 0.0 ? reading : fuel_gauge + (reading - fuel_gauge) * Math::min(1.0, p_delta / 30.0);
	}
	drivetrain.engine_temp = coolant_temp;

	// At a fuel station's pumps: stopped with the engine off, the tank fills (~0.6 L/s) and
	// the tyres get topped up with air.
	station_check -= p_delta;
	if (station_check <= 0.0 && is_inside_tree()) {
		station_check = 0.5;
		at_station = false;
		TypedArray<Node> lots = get_tree()->get_nodes_in_group("parkings");
		for (int i = 0; i < lots.size(); i++) {
			const ParkingLot *lot = Object::cast_to<ParkingLot>(lots[i]);
			if (!lot || lot->get_style() != ParkingLot::STYLE_FUEL) {
				continue;
			}
			const Vector3 local = lot->get_global_transform().affine_inverse().xform(get_global_position());
			const Vector2 half = lot->get_half_size();
			if (Math::abs(local.x) < half.x + 2.0 && Math::abs(local.z) < half.y + 2.0 && Math::abs(local.y) < 4.0) {
				at_station = true;
			}
		}
	}
	refuelling = at_station && !drivetrain.is_running() && get_linear_velocity().length() < 0.3 && litres < tank_size - 0.05;
	if (refuelling) {
		litres = Math::min(tank_size, litres + 0.6 * p_delta);
	}
	if (at_station && !drivetrain.is_running() && get_linear_velocity().length() < 0.3) {
		for (Wheel &wheel : wheels) {
			if (wheel.leak < 0.05) { // a slow leak can be pumped up; a burst tyre can't
				wheel.air = Math::min(1.0, wheel.air + 0.05 * p_delta);
			}
		}
	}
	set_fuel_litres(litres);
	_update_mass();
}

double CarController::get_tyre_temp(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, int(wheels.size()), 25.0);
	return wheels[p_index].tyre_temp;
}

double CarController::_pressure_ratio(const Wheel &p_wheel) const {
	// Gauge pressure follows the air left and the temperature (the gas law, in absolute terms).
	const double absolute = (tyre_pressure + 1.0) * p_wheel.air * (p_wheel.tyre_temp + 273.0) / (TYRE_SET_TEMP + 273.0);
	return Math::max(0.0, absolute - 1.0) / Math::max(tyre_pressure, 0.1);
}

double CarController::get_tyre_pressure(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, int(wheels.size()), 0.0);
	return _pressure_ratio(wheels[p_index]) * tyre_pressure;
}

double CarController::get_tyre_tread(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, int(wheels.size()), 1.0);
	return wheels[p_index].tread;
}

bool CarController::is_tyre_punctured(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, int(wheels.size()), false);
	return wheels[p_index].leak > 0.0;
}

void CarController::puncture_tyre(int p_index, double p_leak_per_second) {
	ERR_FAIL_INDEX(p_index, int(wheels.size()));
	wheels[p_index].leak = p_leak_per_second;
}

double CarController::get_wheel_toe(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, int(wheels.size()), 0.0);
	return Math::rad_to_deg(wheels[p_index].toe);
}

void CarController::set_wheel_toe(int p_index, double p_degrees) {
	ERR_FAIL_INDEX(p_index, int(wheels.size()));
	wheels[p_index].toe = Math::deg_to_rad(p_degrees);
}

double CarController::get_forward_speed() const {
	return get_linear_velocity().dot(get_global_basis().get_column(2));
}

VehicleWheel3D *CarController::get_wheel(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, int(wheels.size()), nullptr);
	return wheels[p_index].node;
}

double CarController::get_wheel_compression(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, int(wheels.size()), 0.0);
	return wheels[p_index].compression;
}

double CarController::get_wheel_load(int p_index) const {
	return get_wheel_compression(p_index) * spring_rate;
}

double CarController::get_tyre_load(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, int(wheels.size()), 0.0);
	return wheels[p_index].load;
}

double CarController::get_wheel_spin(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, int(wheels.size()), 0.0);
	return wheels[p_index].spin;
}

double CarController::get_wheel_slip_ratio(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, int(wheels.size()), 0.0);
	return wheels[p_index].slip_ratio;
}

double CarController::get_wheel_grip_used(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, int(wheels.size()), 0.0);
	return wheels[p_index].used;
}

double CarController::get_wheel_skid(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, int(wheels.size()), 1.0);
	return 1.0 - Math::clamp(wheels[p_index].used - 1.0, 0.0, 1.0);
}

double CarController::get_brake_temp(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, int(wheels.size()), 25.0);
	return wheels[p_index].brake_temp;
}

double CarController::get_brake_fade() const {
	double hottest = ambient_temp;
	for (const Wheel &wheel : wheels) {
		hottest = Math::max(hottest, wheel.brake_temp);
	}
	return 1.0 - 0.55 * Math::smoothstep(brake_fade_temp, brake_fade_temp + 250.0, hottest);
}

double CarController::get_wheel_drive_force(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, int(wheels.size()), 0.0);
	return wheels[p_index].drive_force;
}

double CarController::get_wheel_brake_force(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, int(wheels.size()), 0.0);
	return wheels[p_index].brake_force;
}

Vector3 CarController::get_wheel_mount(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, int(wheels.size()), Vector3());
	return get_global_transform().xform(wheels[p_index].mount);
}

Vector3 CarController::get_wheel_forward(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, int(wheels.size()), Vector3());
	const Basis basis = get_global_basis();
	return basis.get_column(2).rotated(basis.get_column(1).normalized(), wheels[p_index].node->get_steering());
}

Vector3 CarController::get_wheel_velocity(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, int(wheels.size()), Vector3());
	const Wheel &wheel = wheels[p_index];
	const Vector3 point = wheel.node->is_in_contact() ? wheel.node->get_contact_point() : get_global_transform().xform(wheel.mount);
	return get_linear_velocity() + get_angular_velocity().cross(point - get_center_of_mass_global());
}

double CarController::get_wheel_surface_grip(int p_index) const {
	const Object *ground = wheels[p_index].node->get_contact_body();
	if (!ground || !wheels[p_index].node->is_in_contact()) {
		return 1.0;
	}
	// Ground bodies say how grippy they are with a "grip" metadata (asphalt 1.0 when missing).
	const Variant grip = ground->get_meta("grip", 1.0);
	return grip.get_type() == Variant::FLOAT || grip.get_type() == Variant::INT ? double(grip) : 1.0;
}

String CarController::get_wheel_surface(int p_index) const {
	const Object *ground = wheels[p_index].node->get_contact_body();
	return ground && wheels[p_index].node->is_in_contact() ? String(ground->get_meta("surface", "asphalt")) : String();
}

double CarController::get_wheel_slip_angle(int p_index) const {
	ERR_FAIL_INDEX_V(p_index, int(wheels.size()), 0.0);
	if (get_linear_velocity().length() > 1.0) {
		return Math::rad_to_deg(Math::atan(wheels[p_index].tan_slip));
	}
	const Vector3 velocity = get_wheel_velocity(p_index);
	const Vector3 forward = get_wheel_forward(p_index);
	const Vector3 side = get_global_basis().get_column(1).cross(forward); // points left
	const double along = velocity.dot(forward);
	const double across = velocity.dot(side);
	if (Math::abs(along) + Math::abs(across) < 1.0) {
		return 0.0; // too slow to mean anything
	}
	return Math::rad_to_deg(Math::atan2(across, Math::abs(along)));
}

Vector3 CarController::get_center_of_mass_global() const {
	return get_global_transform().xform(get_center_of_mass());
}

Vector3 CarController::get_local_acceleration() const {
	return get_global_basis().xform_inv(acceleration);
}

double CarController::get_body_slip_angle() const {
	const Vector3 velocity = get_linear_velocity();
	if (velocity.length() < 1.0) {
		return 0.0;
	}
	const Basis basis = get_global_basis();
	return Math::rad_to_deg(Math::atan2(velocity.dot(basis.get_column(0)), Math::abs(velocity.dot(basis.get_column(2)))));
}

void CarController::_read_input(double p_delta) {
	// The debug fly camera uses the same keys, so the car ignores input while it is active.
	const bool has_control = Object::cast_to<FreeCamera>(get_viewport()->get_camera_3d()) == nullptr;
	input.pulling_away = Math::abs(get_forward_speed()) < 8.0 / 3.6;
	input.update(p_delta, has_control);
	controls = input.get_state();

	if (controls.reset) {
		reset_upright();
	}
	if (controls.teleport) {
		teleport_to_start();
	}
	_update_key(p_delta);
	handbrake_release_time = controls.handbrake ? 0.0 : handbrake_release_time + p_delta;
	ignition_time = ignition ? ignition_time + p_delta : 0.0;
	_update_body(p_delta, controls);
}

void CarController::_update_body(double p_delta, const CarInput::State &p_controls) {
	CarBody::Inputs inputs;
	inputs.ignition = ignition;
	inputs.steer = p_controls.steer;
	inputs.brake = p_controls.brake;
	inputs.reverse_gear = drivetrain.get_gear() < 0;
	inputs.speed = get_linear_velocity().length();
	body.update(p_delta, p_controls, inputs);
}

void CarController::toggle_opening(int p_opening) {
	CarInput::State press;
	press.driver_window = p_opening == CarBody::OPENING_DRIVER_WINDOW;
	press.passenger_window = p_opening == CarBody::OPENING_PASSENGER_WINDOW;
	press.bonnet = p_opening == CarBody::OPENING_BONNET;
	press.trunk = p_opening == CarBody::OPENING_TRUNK;
	press.driver_door = p_opening == CarBody::OPENING_DRIVER_DOOR;
	press.steer = controls.steer;
	press.brake = controls.brake;
	press.horn = controls.horn;
	_update_body(0.0, press);
}

void CarController::_update_compression() {
	const Transform3D transform = get_global_transform();
	const Vector3 up = transform.basis.get_column(1);
	const double delta = get_physics_process_delta_time();
	max_suspension_speed = 0.0;
	for (Wheel &wheel : wheels) {
		const double previous = wheel.compression;
		const double rest = wheel.node->get_suspension_rest_length();
		if (!wheel.node->is_in_contact()) {
			wheel.compression = 0.0;
			wheel.length = rest;
			continue;
		}
		// The suspension ray runs from the mount point down to the ground, rest length + radius long.
		const double length = (transform.xform(wheel.mount) - wheel.node->get_contact_point()).dot(up) - wheel.node->get_radius();
		wheel.compression = Math::clamp(rest - length, 0.0, double(wheel.node->get_suspension_travel()));
		wheel.length = rest - wheel.compression;
		const double strike = Math::abs(wheel.compression - previous) / delta;
		max_suspension_speed = Math::max(max_suspension_speed, strike);
		// A kerb or pothole hit hard at speed can bend the steering or pinch the tyre, but only
		// a real blow: fast (> 50 km/h), sharp, and with the suspension bottoming out. Tyres and
		// wheels are tough; driving over a kerb or a speed hump does nothing. One hit per wheel
		// per second (a kerb is one event, however many frames it spans).
		wheel.strike_rest = Math::max(0.0, wheel.strike_rest - delta);
		const bool bottomed = wheel.compression > 0.92 * double(wheel.node->get_suspension_travel());
		if (damage_enabled && settle_time <= 0.0 && wheel.strike_rest <= 0.0 && bottomed && strike > 7.0 && get_linear_velocity().length() > 14.0) {
			wheel.strike_rest = 1.0;
			wheel.toe = Math::clamp(wheel.toe + (_damage_random() - 0.5) * 0.002 * (strike - 7.0), -0.04, 0.04);
			if (_damage_random() < Math::min(0.25, 0.04 * (strike - 8.0))) {
				wheel.leak = Math::max(wheel.leak, 0.03); // a pinch cut: a slow leak
			}
			if (strike > 9.0 && _damage_random() < 0.05) {
				oil_leak = Math::max(oil_leak, 0.001); // grounded hard: the sump hit the road
			}
		}
	}
}

void CarController::_apply_wheel_forces(double p_delta) {
	const double forward_speed = get_forward_speed();
	const double speed = get_linear_velocity().length();

	const ModeTuning &mode = MODE_TUNING[drive_mode];

	// Automatic: a real selector, R - N - D. E moves it toward D, Q toward R (through N); the
	// N and R keys go straight there; number keys hold a gear in D (4, 3, 2, 1). It won't go
	// into R while rolling forward, or into D while rolling back (the lockout). W drives the
	// way the selector says, S brakes.
	const bool automatic = drivetrain.mode == Drivetrain::MODE_AUTOMATIC;
	bool pass_shift_up = controls.shift_up, pass_shift_down = controls.shift_down;
	int pass_select = controls.select_gear;
	if (automatic) {
		pass_shift_up = pass_shift_down = false;
		const bool neutral = drivetrain.is_selector_neutral();
		const int position = neutral ? 0 : (in_reverse ? -1 : 1); // R -1, N 0, D 1
		int wanted = position;
		if (controls.shift_up) {
			if (position == 1 && drivetrain.get_auto_limit() > 0) {
				pass_shift_up = true; // holding a gear in D: E lets it back up toward D
			} else {
				wanted = Math::min(1, position + 1);
			}
		} else if (controls.shift_down) {
			wanted = Math::max(-1, position - 1);
		} else if (controls.select_gear == 0) {
			wanted = 0;
		} else if (controls.select_gear == -1) {
			wanted = -1;
		} else if (controls.select_gear != INT32_MIN && controls.select_gear > 0) {
			wanted = 1; // a hold position (the drivetrain sets the limit)
		}
		if (wanted == -1 && forward_speed > 1.5) {
			wanted = position; // the lockout: no reverse while rolling forward
		} else if (wanted == 1 && position != 1 && forward_speed < -1.5) {
			wanted = position;
		}
		if (wanted != position) {
			drivetrain.set_selector_neutral(wanted == 0);
		}
		in_reverse = wanted == -1;
		pass_select = controls.select_gear != INT32_MIN && controls.select_gear > 0 ? controls.select_gear : INT32_MIN;
	} else {
		in_reverse = drivetrain.get_gear() < 0;
	}
	double drive_pedal = controls.throttle;
	if (speed_limit_kmh > 0.0 && forward_speed > 0.0) {
		drive_pedal *= Math::clamp((speed_limit_kmh - forward_speed * 3.6) / 4.0, 0.0, 1.0);
	}
	// Brakes build pressure over brake_response seconds (air-assisted brakes on big vehicles).
	const double brake_wanted = controls.brake;
	brake_applied = brake_response > 0.0 ? Math::lerp(brake_applied, brake_wanted, 1.0 - Math::exp(-p_delta / brake_response)) : brake_wanted;
	if (Math::abs(brake_applied - brake_wanted) < 0.01) {
		brake_applied = brake_wanted; // the valve reaches its end: fully off really is off (else the drive stays cut)
	}
	const double brake_pedal = brake_applied;

	// Engine and gearbox.
	Drivetrain::Controls drive_controls;
	// While the automatic is still swapping between D and R, don't drive the wrong way.
	drive_controls.throttle = automatic && in_reverse != (drivetrain.get_gear() < 0) ? 0.0 : drive_pedal;
	drive_controls.clutch = controls.clutch;
	drive_controls.shift_up = pass_shift_up;
	drive_controls.shift_down = pass_shift_down;
	drive_controls.select_gear = pass_select;
	drive_controls.want_reverse = in_reverse;
	const double radius = wheels.is_empty() ? 0.3 : double(wheels[0].node->get_radius());
	// The driven wheels' own spin (wheelspin revs the engine, a locked wheel stalls it).
	double driven_spin = 0.0;
	int driven_wheels = 0;
	for (const Wheel &wheel : wheels) {
		if (wheel.node->is_used_as_traction()) {
			driven_spin += wheel.spin;
			driven_wheels++;
		}
	}
	const double wheel_rpm = driven_wheels > 0 ? driven_spin / driven_wheels * 60.0 / Math::TAU : forward_speed / (Math::TAU * radius) * 60.0;
	drivetrain.torque_scale = mode.torque_scale;
	drivetrain.sport_shifting = mode.sport_shifting;
	double drive_force = drivetrain.update(p_delta, drive_controls, wheel_rpm, radius);

	// Engine vibration felt in the cab. A diesel shakes most at idle (few, hard firing strokes)
	// and smooths out with revs; it rocks the cab as it catches and as it dies, and when revved.
	{
		const bool running = drivetrain.is_running();
		const double rpm = drivetrain.get_rpm();
		if (running != last_engine_running) {
			engine_jolt = running ? 1.0 : 0.7;
			last_engine_running = running;
		}
		engine_jolt *= Math::exp(-p_delta / 0.35);
		double vibration = 0.0;
		if (running || drivetrain.is_cranking()) {
			const double idle = drivetrain.idle_rpm;
			const double rough = Math::clamp(1.0 - (rpm - idle) / 900.0, 0.0, 1.0);
			const double high = Math::clamp((rpm - 0.8 * drivetrain.redline_rpm) / (0.2 * drivetrain.redline_rpm), 0.0, 1.0);
			const double revving = Math::clamp(Math::abs(rpm - last_engine_rpm) / p_delta / 4000.0, 0.0, 1.0);
			vibration = drivetrain.is_cranking() ? 0.6 : 0.25 + 0.45 * rough + 0.3 * high + 0.4 * revving;
		}
		last_engine_rpm = rpm;
		engine_vibration = engine_shake * Math::min(1.5, vibration + engine_jolt);
	}

	// Drivetrain shudder (pulling away in a tall gear, lugging): shake the body fore and aft.
	judder_phase = Math::fmod(judder_phase + Math::TAU * JUDDER_HZ * p_delta, Math::TAU);
	if (drivetrain.get_judder() > 0.01) {
		const Basis basis = get_global_basis();
		apply_central_force(basis.get_column(2) * drivetrain.get_judder() * JUDDER_FORCE * Math::sin(judder_phase));
		apply_force(basis.get_column(1) * drivetrain.get_judder() * JUDDER_FORCE * 0.4 * Math::sin(judder_phase * 1.7),
				basis.xform(Vector3(0, 0, 1.5)));
	}

	// Steering. A real steering wheel is 1:1. Keys and gamepads get the help a real driver's
	// hands give: a full press asks for the most the front tyres can use at this speed (the
	// angle for a corner at the grip limit plus the tyres' best slip angle), not full lock,
	// which at speed would only scrub the tyres and the speed away. The road wheels then turn
	// at a human rate, so the steering wheel never spins faster than hands can turn it.
	const double lock = max_steer_angle + mode.extra_lock;
	const bool real_wheel = input.device == CarInput::DEVICE_WHEEL;
	double limit = lock;
	if (!real_wheel) {
		// The grip the vehicle's tyres have (truck tyres on a bus hold less than a car's).
		const double tyre_grip = Math::min(1.0, Math::min(front_grip, rear_grip));
		const double corner = Math::rad_to_deg(Math::atan(wheelbase * STEER_ASSIST_GRIP * tyre_grip * GRAVITY / Math::max(speed * speed, 1.0)));
		limit = Math::min(lock, corner + STEER_ASSIST_SLIP + mode.extra_high_speed_lock);
	}
	if (real_wheel) {
		steer_angle_degrees = controls.steer * limit;
	} else if (controls.steer_held) {
		// Hands turning the wheel. Standing still, the tyres twist against the ground, so it
		// turns slowly (more slowly the grippier the surface); rolling, it turns freely.
		double front_grip = 0.0;
		int fronts = 0;
		for (int i = 0; i < int(wheels.size()); i++) {
			if (wheels[i].front) {
				front_grip += get_wheel_surface_grip(i);
				fronts++;
			}
		}
		front_grip = fronts > 0 ? front_grip / fronts : 1.0;
		const double rolling = Math::clamp(speed / STEER_FREE_SPEED, 0.0, 1.0);
		// Without power assist (engine off, or a car without it) parking is hard work.
		const bool assisted = has_steering_assist();
		const double effort = assisted ? STEER_STATIC_EFFORT : 0.85;
		const double ease = Math::lerp(1.0 - effort * front_grip, 1.0, rolling) * (assisted ? 1.0 : Math::lerp(0.55, 1.0, Math::clamp(speed / 8.0, 0.0, 1.0)));
		const double target_angle = controls.steer * limit;
		const bool returning = Math::abs(target_angle) < Math::abs(steer_angle_degrees) || target_angle * steer_angle_degrees < 0.0;
		steer_angle_degrees = Math::move_toward(steer_angle_degrees, target_angle, (returning ? STEER_RETURN_RATE : STEER_RATE * ease) * p_delta);
	} else {
		// Hands off: stopped, the wheel stays where it was left; rolling, caster and the tyres
		// pull it back to centre, harder with more speed and more lock.
		const double pull = Math::clamp((speed - SELF_ALIGN_START) / SELF_ALIGN_FULL, 0.0, 1.0);
		const double rate = (SELF_ALIGN_BASE + SELF_ALIGN_PER_DEGREE * Math::abs(steer_angle_degrees)) * pull;
		steer_angle_degrees = Math::move_toward(steer_angle_degrees, 0.0, rate * p_delta);
	}
	// Never more than the tyres can use at this speed (the limit shrinks as speed rises).
	steer_angle_degrees = Math::clamp(steer_angle_degrees, -Math::max(limit, 0.5), Math::max(limit, 0.5));
	const double steer_angle = Math::deg_to_rad(steer_angle_degrees);

	_stability_control(steer_angle, forward_speed);
	// Like a real ESC, take engine power away while it corrects a slide: only as much as the
	// slide needs (a small correction should not kill the speed).
	if (esc_active) {
		const double severity = Math::clamp(esc_force / ESC_MAX_FORCE, 0.0, 1.0);
		drive_force *= 1.0 - severity * (esc_wheel >= 0 && wheels[esc_wheel].front ? 0.9 : 0.5);
	}

	int driven_count = 0;
	int front_count = 0;
	int rear_count = 0;
	for (const Wheel &wheel : wheels) {
		driven_count += wheel.node->is_used_as_traction() ? 1 : 0;
		(wheel.front ? front_count : rear_count)++;
	}
	const int n = int(wheels.size());
	const Transform3D transform = get_global_transform();
	const Basis basis = transform.basis;
	const Vector3 car_up = basis.get_column(1).normalized();
	const Vector3 com = get_center_of_mass_global();
	const double nominal_load = get_mass() * GRAVITY / Math::max(1, n);
	const double radius_drive = wheels.is_empty() ? 0.3 : double(wheels[0].node->get_radius());
	// The engine's flywheel, felt through the gears, shared by the driven wheels.
	const double driveline_inertia = driven_count > 0 ? drivetrain.get_driveline_inertia() / driven_count : 0.0;
	// Drive torque per driven wheel, split by the differential (below).
	const double drive_torque = drive_force * radius_drive;

	// Each wheel: steering, the drive and brake torques it gets, and its tyre's force.
	abs_active = false;
	tc_active = false;
	std::vector<double> wheel_drive(n, 0.0);
	// All-wheel drive: the centre differential splits the torque between the axles
	// (front_drive_share), each axle's share then shared by its wheels.
	int driven_front = 0, driven_rear = 0;
	for (int i = 0; i < n; i++) {
		if (wheels[i].node->is_used_as_traction()) {
			(wheels[i].front ? driven_front : driven_rear)++;
		}
	}
	for (int i = 0; i < n; i++) {
		if (wheels[i].node->is_used_as_traction()) {
			double share = 1.0 / driven_count;
			if (driven_front > 0 && driven_rear > 0) {
				share = wheels[i].front ? front_drive_share / driven_front : (1.0 - front_drive_share) / driven_rear;
			}
			wheel_drive[i] = drive_torque * share * wheels[i].tc_factor;
		}
	}
	// Differential: an open one splits the torque evenly (and lets an unloaded wheel spin up);
	// a limited-slip one sends up to `lsd_lock` of it (plus a preload) to the slower wheel; a
	// locked one turns both together.
	for (const bool front_axle : { true, false }) {
		int l = -1, r = -1;
		for (int i = 0; i < n; i++) {
			if (wheels[i].front == front_axle && wheels[i].node->is_used_as_traction()) {
				(wheels[i].mount.x > 0.0 ? l : r) = i;
			}
		}
		// Drift mode fits a limited-slip differential to a car that has an open one, as
		// drifters do: both rear wheels keep driving when the inside one unloads.
		const int kind = (drive_mode == DRIVE_MODE_DRIFT && differential == 0) ? 1 : differential;
		if (l < 0 || r < 0 || kind == 0) {
			continue;
		}
		const double inertia = wheel_inertia + driveline_inertia;
		const double needed = (wheels[r].spin - wheels[l].spin) * inertia / (2.0 * p_delta); // torque that would equalise them
		const double bias = kind == 2 ? 1e9 : lsd_preload + lsd_lock * Math::abs(wheel_drive[l] + wheel_drive[r]);
		const double transfer = Math::clamp(needed, -bias, bias);
		wheel_drive[l] += transfer;
		wheel_drive[r] -= transfer;
	}

	const double fade = get_brake_fade();
	// The brake booster: engine vacuum multiplies the pedal. Each press with the engine off
	// uses up some of what's stored (an air-braked bus has a bigger reserve); after two or
	// three the pedal goes hard and the car barely stops.
	{
		const double rise = Math::max(0.0, brake_pedal - last_brake_pedal);
		last_brake_pedal = brake_pedal;
		brake_vacuum -= rise * (brake_response > 0.0 ? 0.12 : 0.3);
		if (drivetrain.is_running()) {
			brake_vacuum += 0.6 * p_delta;
		}
		brake_vacuum = Math::clamp(brake_vacuum, 0.0, 1.0);
	}
	const double brake_assist = Math::lerp(0.3, 1.0, Math::smoothstep(0.05, 0.5, brake_vacuum));
	// The weather: how wet the road is, and standing water under each tyre.
	Weather *weather = _weather();
	wetness = weather ? weather->get_wetness() : 0.0;
	aquaplaning = 0.0;
	aligning_torque = 0.0;
	front_used = 0.0;
	for (int i = 0; i < n; i++) {
		Wheel &wheel = wheels[i];
		const double radius = wheel.node->get_radius();

		// Steering angle (with Ackermann: the inner wheel turns on a tighter circle).
		double wheel_angle = 0.0;
		if (wheel.node->is_used_as_steering()) {
			wheel_angle = steer_angle;
			if (Math::abs(steer_angle) > 0.001) {
				const double turn_radius = wheelbase / Math::tan(Math::abs(steer_angle));
				const bool inner = (steer_angle > 0.0) == (wheel.mount.x > 0.0);
				const double offset = inner ? -track_width * 0.5 : track_width * 0.5;
				const double geometric = Math::sign(steer_angle) * Math::atan(wheelbase / (turn_radius + offset));
				wheel_angle = Math::lerp(steer_angle, geometric, ackermann);
			}
		}
		// A wheel knocked out of line by a crash or a kerb points a little off: the car pulls.
		// A flat front tyre's collapsed sidewall steers it toward its side too.
		wheel_angle += wheel.toe;
		if (wheel.front) {
			wheel_angle += 0.025 * Math::smoothstep(0.75, 0.1, _pressure_ratio(wheel)) * Math::sign(wheel.mount.x);
		}
		if (wheel.node->is_used_as_steering()) {
			wheel.node->set_steering(wheel_angle);
		}
		// Godot's own tyre friction is off: our tyres make the force.
		wheel.node->set_engine_force(0.0);
		wheel.node->set_brake(0.0);

		// Brake torque: the pedal (with ABS easing off a locking wheel), the handbrake on the
		// rear, ESC; all fading once the brake is too hot.
		double brake_force = brake_pedal * brake_assist * max_brake_force * (wheel.front ? brake_bias_front / front_count : (1.0 - brake_bias_front) / rear_count);
		if (i == esc_wheel) {
			// ESC brakes one wheel, never harder than that tyre can grip, and through the ABS.
			brake_force += Math::min(esc_force, 0.8 * front_grip * wheel.load);
		}
		if (abs_enabled && brake_force > 0.0 && speed > 1.5) {
			// Hold the tyre near its best slip: ease the pressure off as it passes the peak,
			// build it back while the wheel turns freely.
			if (wheel.slip_ratio < -0.12) {
				wheel.abs_factor = Math::max(0.15, wheel.abs_factor - 7.0 * p_delta);
			} else if (wheel.slip_ratio > -0.08) {
				wheel.abs_factor = Math::min(1.0, wheel.abs_factor + 4.0 * p_delta);
			}
		} else {
			wheel.abs_factor = 1.0;
		}
		abs_active = abs_active || wheel.abs_factor < 1.0;
		brake_force *= wheel.abs_factor;
		if (!wheel.front && controls.handbrake) {
			brake_force += handbrake_force / rear_count;
		}
		brake_force *= fade;
		const double brake_torque = brake_force * radius;
		// Traction control: cut the drive on a wheel that spins up.
		if (wheel.node->is_used_as_traction() && tc_enabled) {
			// Hold the tyre near its best slip, like the ABS: ease the drive off as it passes the
			// peak, give it back while it grips (a cut that halves the drive at once hunts).
			if (wheel.slip_ratio > 0.13 && wheel_drive[i] > 0.0) {
				wheel.tc_factor = Math::max(0.1, wheel.tc_factor - 6.0 * p_delta);
			} else if (wheel.slip_ratio < 0.09) {
				wheel.tc_factor = Math::min(1.0, wheel.tc_factor + 3.0 * p_delta);
			}
		} else {
			wheel.tc_factor = 1.0;
		}
		tc_active = tc_active || wheel.tc_factor < 1.0;

		// The tyre's load: its spring and damper, and the anti-roll bar.
		const double compression_speed = (wheel.compression - wheel.last_compression) / p_delta;
		wheel.last_compression = wheel.compression;
		const bool contact = wheel.node->is_in_contact();
		const double damping = compression_speed * (compression_speed > 0.0 ? damper_bump : damper_rebound);
		wheel.load = contact ? Math::max(0.0, wheel.compression * spring_rate + damping + wheel.bar_load) : 0.0;

		// Where the tyre touches the road, and how fast that point moves over it.
		const Vector3 normal = contact ? Vector3(wheel.node->get_contact_normal()).normalized() : car_up;
		const Vector3 heading = basis.get_column(2).rotated(car_up, wheel_angle);
		const Vector3 forward = (heading - normal * heading.dot(normal)).normalized();
		const Vector3 side = normal.cross(forward).normalized(); // toward the tyre's left
		const Vector3 patch = contact ? Vector3(wheel.node->get_contact_point()) : transform.xform(wheel.mount - Vector3(0, wheel.length + radius, 0));
		const Vector3 velocity = get_linear_velocity() + get_angular_velocity().cross(patch - com);
		const double vx = velocity.dot(forward);
		const double vy = velocity.dot(side);

		// Tyre parameters here: the axle's grip, the surface, the drive mode.
		tyre::Params params;
		params.mu = (wheel.front ? front_grip : rear_grip * mode.rear_grip_scale) * get_wheel_surface_grip(i);
		params.slip_angle_peak = Math::deg_to_rad(tyre_slip_angle_peak);
		params.nominal_load = nominal_load;
		// The tyre's condition: warm rubber grips best, a soft (punctured) tyre squirms and
		// drags, worn tread is fine dry but poor in the wet, and standing water lifts it off
		// the road (aquaplaning) above a speed that falls with deeper water and less tread.
		const double pressure = _pressure_ratio(wheel);
		const double soft = Math::smoothstep(0.75, 0.1, pressure);
		const String surface = get_wheel_surface(i);
		const bool paved = surface.is_empty() || surface == "asphalt" || surface == "concrete";
		double condition = 0.98 + 0.02 * Math::smoothstep(0.0, 40.0, wheel.tyre_temp) - 0.12 * Math::smoothstep(110.0, 150.0, wheel.tyre_temp);
		condition *= 1.0 + 0.02 * (1.0 - wheel.tread) - 0.15 * Math::smoothstep(0.1, 0.0, wheel.tread);
		condition *= 1.0 - 0.45 * soft;
		condition *= 1.0 - wetness * (paved ? 0.15 + 0.25 * (1.0 - wheel.tread) : 0.2);
		const double depth = weather && contact ? weather->get_water_depth(patch) : 0.0; // mm
		if (depth > 1.0 && paved) {
			const double onset = (55.0 + 55.0 * wheel.tread) * Math::clamp(Math::sqrt(6.0 / depth), 0.6, 1.4) / 3.6; // m/s
			const double plane = Math::smoothstep(onset, onset + 8.0, Math::abs(vx));
			condition *= 1.0 - 0.85 * plane;
			aquaplaning = Math::max(aquaplaning, plane);
		}
		params.mu *= condition;
		params.slip_angle_peak *= 1.0 + 1.2 * soft;
		// Lateral slip builds over a short rolling distance (relaxation), so it can't jitter.
		const double tan_target = vy / Math::max(Math::abs(vx), 2.5);
		wheel.tan_slip += (tan_target - wheel.tan_slip) * Math::clamp((Math::abs(vx) + 2.0) * p_delta / 0.5, 0.0, 1.0);

		// The wheel's spin: drive torque in, brake torque and the tyre's grip out. Solved for
		// the end of the step (the spin where torques and the change of spin balance), so it
		// can't overshoot however stiff the tyre is: the balance
		//   I (spin - spin0) / dt = drive - r Fx(spin) - brake(spin)
		// rises steadily with spin (the brake as smooth Coulomb friction), so bisection finds it.
		const double inertia = wheel_inertia + (wheel.node->is_used_as_traction() ? driveline_inertia : 0.0);
		const double v_ref = Math::max(Math::abs(vx), 2.0);
		const double spin0 = wheel.spin;
		const double drive = wheel_drive[i];
		auto balance = [&](double p_spin) {
			const double fx = contact ? tyre::force(params, wheel.load, (p_spin * radius - vx) / v_ref, wheel.tan_slip).longitudinal : 0.0;
			const double brake = brake_torque * Math::clamp(p_spin / 0.3, -1.0, 1.0);
			return inertia * (p_spin - spin0) / p_delta - drive + radius * fx + brake;
		};
		double lo = Math::min(spin0, vx / radius) - 400.0, hi = Math::max(spin0, vx / radius) + 400.0;
		for (int k = 0; k < 30; k++) {
			const double mid = 0.5 * (lo + hi);
			(balance(mid) > 0.0 ? hi : lo) = mid;
		}
		const double spin = 0.5 * (lo + hi);
		// Brake heat: the work the brake does on the spinning wheel.
		const double brake_power = brake_torque * Math::abs(wheel.spin);
		const double cooling = brake_cooling * (1.0 + 0.25 * speed) * (wheel.brake_temp - ambient_temp);
		wheel.brake_temp += (brake_power - cooling) * p_delta / (brake_mass * 460.0);
		wheel.spin = spin;

		// The tyre's force at the new spin, pushed into the body where the tyre touches.
		wheel.slip_ratio = contact ? (spin * radius - vx) / v_ref : 0.0;
		tyre::Force force = tyre::force(params, wheel.load, wheel.slip_ratio, wheel.tan_slip);
		Vector3 push = forward * force.longitudinal + side * force.lateral;
		if (contact && speed < 0.6) {
			// Standing still: the tyres hold where they are (static friction), braked or not
			// sideways, and along the road too when the wheel is held by a brake.
			const double hold = 1.0 - speed / 0.6;
			const double share = get_mass() / n;
			const double limit = force.mu * wheel.load;
			// Sideways always; along the road only while a brake holds the wheel (a driven
			// wheel pulling away keeps its own grip).
			double along = force.longitudinal;
			double across = Math::lerp(force.lateral, Math::clamp(-vy * share / p_delta * 0.5, -limit, limit), hold);
			if (brake_torque > 1.0 && Math::abs(spin) < 0.3) {
				along = Math::lerp(along, Math::clamp(-vx * share / p_delta * 0.5, -limit, limit), hold);
			}
			push = forward * along + side * across;
		}
		if (contact) {
			// A soft tyre's rolling drag, and water piling up in front of a tyre in a puddle
			// (one wheel in deep water yanks the car toward it).
			double drag = wheel.load * 0.15 * soft * Math::clamp(vx, -1.0, 1.0);
			if (depth > 3.0) {
				drag += 0.5 * 1000.0 * vx * Math::abs(vx) * 0.19 * Math::min(depth, 40.0) * 0.001;
			}
			push -= forward * drag;
			apply_force(push, patch - get_global_position());
		}
		// Tyre heat: rubber sliding over the road and the carcass flexing as it rolls warm
		// it; air flow (and rain) cool it. Sliding wears the tread.
		{
			const double rate = 3500.0 / Math::max(nominal_load, 1.0); // bigger tyres take longer
			double heat = 0.0;
			if (contact) {
				const double slip_power = Math::abs(force.longitudinal * (spin * radius - vx)) + Math::abs(force.lateral * vy);
				heat = 0.6 * slip_power + wheel.load * Math::abs(vx) * 0.01 * (1.0 + 2.0 * soft);
				wheel.tread = Math::max(0.0, wheel.tread - slip_power * p_delta * 4e-8 * rate);
				if (damage_enabled) {
					// Gravel at speed sometimes cuts a tyre (worn ones more); a bald, overheated one can burst.
					if (surface == "gravel" && Math::abs(vx) > 20.0 && _damage_random() < Math::abs(vx) * p_delta / 400000.0 * (1.0 + 3.0 * (1.0 - wheel.tread))) {
						wheel.leak = Math::max(wheel.leak, 0.02);
					}
					if (wheel.tyre_temp > 140.0 && wheel.tread < 0.15 && _damage_random() < 0.05 * p_delta) {
						wheel.leak = 1.0;
					}
				}
			}
			const double cooling = (wheel.tyre_temp - ambient_temp) * (5.0 + 3.0 * Math::abs(vx)) * (1.0 + 2.0 * wetness);
			wheel.tyre_temp += (heat - cooling) * p_delta / (2500.0 / rate); // the tread's working layer
			wheel.air = Math::max(0.0, wheel.air - wheel.leak * p_delta);
			// Flat, the wheel rides on its sidewall: the corner sits lower.
			const double target_radius = wheel.base_radius - 0.05 * Math::smoothstep(0.45, 0.02, pressure);
			if (Math::abs(target_radius - double(wheel.node->get_radius())) > 0.001) {
				wheel.node->set_radius(target_radius);
			}
		}
		wheel.fx = force.longitudinal;
		wheel.fy = force.lateral;
		wheel.used = contact ? force.used : 0.0;
		wheel.drive_force = wheel_drive[i] / radius;
		wheel.brake_force = brake_force;
		if (wheel.front) {
			aligning_torque += tyre::aligning_torque(force, 0.035);
			front_used = Math::max(front_used, wheel.used);
		}
	}

	_update_cooling(p_delta, speed);
}

void CarController::_update_cooling(double p_delta, double p_speed) {
	constexpr double COOLANT_SHARE = 0.32; // of the fuel's energy, into the coolant
	constexpr double BLOCK_LOSS = 0.04; // x radiator: what the block sheds by itself
	constexpr double CORE_GAIN = 3.5; // x radiator: the whole core open with full airflow
	constexpr double FAN_ON = 102.0, FAN_OFF = 96.0; // °C
	constexpr double FAN_AIR = 0.6; // the fan's airflow, as a share of a fast drive's
	constexpr double FAN_DRAW = 0.0012; // battery per s running on with the engine off
	const bool running = drivetrain.is_running();
	const double fuel_power = drivetrain.get_fuel_rate() * (drivetrain.diesel ? DIESEL_J_PER_L : PETROL_J_PER_L);
	double heat = running ? COOLANT_SHARE * fuel_power : 0.0;
	// Heat soak: just after a hard run is stopped, the hot metal keeps warming the coolant.
	if (!running && last_heat > 0.0) {
		heat_soak = Math::max(heat_soak, 0.12 * last_heat);
	}
	last_heat = running ? Math::lerp(last_heat, heat, Math::min(1.0, p_delta / 20.0)) : 0.0;
	heat_soak = running ? 0.0 : heat_soak * Math::exp(-p_delta / 90.0);
	heat += heat_soak;

	// Thermostat: a wax element, slow to move.
	double wanted = Math::smoothstep(88.0, 100.0, coolant_temp);
	if (thermostat_fault == THERMOSTAT_STUCK_OPEN) {
		wanted = 1.0;
	} else if (thermostat_fault == THERMOSTAT_STUCK_CLOSED) {
		wanted = 0.04; // only the bypass hole
	}
	thermostat += (wanted - thermostat) * Math::min(1.0, p_delta / 6.0);

	// Water pump: driven by the engine; low coolant lets it suck air and the flow collapses.
	const double pump = running ? Math::clamp(0.3 + drivetrain.get_rpm() / 3000.0, 0.0, 1.3) : 0.04; // off: a trickle by convection
	circulation = pump * Math::smoothstep(0.3, 0.65, coolant_level) * (boiling ? 0.5 : 1.0);

	// Electric fan, with hysteresis; runs on after the key is off while the engine is hot.
	const bool powered = (running || battery > 0.1) && !fan_fault;
	if (!powered) {
		fan_on = false;
	} else if (coolant_temp > FAN_ON) {
		fan_on = true;
	} else if (coolant_temp < FAN_OFF) {
		fan_on = false;
	}
	if (fan_on && !running) {
		battery = Math::max(0.0, battery - FAN_DRAW * p_delta);
	}
	const double ram = Math::min(1.0, p_speed / 25.0);
	const double air = Math::max(ram, fan_on ? FAN_AIR : 0.0);
	const double core = CORE_GAIN * thermostat * Math::min(1.0, circulation) * (0.01 + 0.99 * air);
	const double shed = radiator * (BLOCK_LOSS + core) * (coolant_temp - ambient_temp);

	// Coolant (and the metal it is in) warms; with little coolant left there is less to warm.
	// While the thermostat is shut only the block's own loop is heating (the radiator's
	// coolant waits outside it), so a cold engine warms faster than its whole mass would.
	const double capacity = engine_heat_capacity * Math::lerp(0.35, 1.0, coolant_level) * Math::lerp(0.55, 1.0, thermostat);
	coolant_level = Math::max(0.0, coolant_level - coolant_leak * p_delta);
	coolant_temp += (heat - shed) * p_delta / capacity;

	// Past the boiling point the coolant boils out through the cap (less held in, less cooling).
	boiling = coolant_level > 0.02 && coolant_temp > get_boiling_point();
	if (boiling) {
		coolant_level = Math::max(0.0, coolant_level - 0.0025 * (coolant_temp - get_boiling_point() + 1.0) * p_delta);
	}

	drivetrain.power_limit = 1.0 - 0.5 * Math::smoothstep(118.0, 130.0, coolant_temp);
	if (damage_enabled && coolant_temp > 125.0 && running) {
		// Cooked: the head gasket goes, then the engine.
		drivetrain.set_engine_damage(drivetrain.get_engine_damage() + 0.012 * p_delta * (coolant_temp - 124.0) / 5.0);
	}
}

double CarController::get_boiling_point() const {
	// 50 % glycol boils at ~107 °C open; the cap's ~1 bar lifts it to ~124 (a weak cap ~0.1 bar).
	// The cap only holds pressure once the system is hot and sealed (air expands with it).
	return cap_fault ? 108.0 : 124.0;
}

double CarController::get_coolant_pressure() const {
	// Expansion pressure builds as it warms, up to what the cap holds; boiling, at the cap.
	const double cap = cap_fault ? 0.1 : 1.0;
	if (boiling) {
		return cap;
	}
	return cap * Math::smoothstep(40.0, get_boiling_point(), coolant_temp) * Math::smoothstep(0.2, 0.8, coolant_level);
}

double CarController::get_coolant_gauge_temp() const {
	// Buffered: needle in the middle across the normal range, honest outside it.
	double shown;
	const double t = coolant_temp;
	if (t < 60.0) {
		shown = t;
	} else if (t < 80.0) {
		shown = Math::remap(t, 60.0, 80.0, 60.0, 86.0);
	} else if (t < 104.0) {
		shown = Math::remap(t, 80.0, 104.0, 86.0, 94.0);
	} else if (t < 115.0) {
		shown = Math::remap(t, 104.0, 115.0, 94.0, 115.0);
	} else {
		shown = t;
	}
	// A sensor out of the coolant (steam, air) reads far too low.
	const double dry = 1.0 - Math::smoothstep(0.12, 0.35, coolant_level);
	return Math::lerp(shown, ambient_temp + (shown - ambient_temp) * 0.45, dry);
}

double CarController::get_oil_viscosity() const {
	// Multigrade oil: thick cold, thin hot (relative to 100 °C); old oil has sheared thinner.
	const double aged = 1.0 - 0.3 * Math::smoothstep(8000.0, 30000.0, oil_age_km);
	return Math::exp(-0.03 * (Math::clamp(oil_temp, -40.0, 180.0) - 100.0)) * aged;
}

void CarController::cool_down() {
	coolant_temp = ambient_temp;
	oil_temp = ambient_temp;
	heat_soak = 0.0;
	last_heat = 0.0;
	thermostat = 0.0;
	fan_on = false;
	boiling = false;
	for (Wheel &wheel : wheels) {
		wheel.tyre_temp = ambient_temp;
		wheel.brake_temp = ambient_temp;
	}
}

void CarController::_stability_control(double p_steer_angle, double p_forward_speed) {
	esc_active = false;
	esc_wheel = -1;
	esc_force = 0.0;
	if (!esc_enabled || in_reverse || p_forward_speed < 5.0 || handbrake_release_time < ESC_HANDBRAKE_PAUSE) {
		return;
	}

	// Yaw rate the driver is asking for (bicycle model), capped at what the tyres can hold.
	const double grip_limit = 1.05 * Math::min(1.0, Math::min(front_grip, rear_grip)) * GRAVITY / p_forward_speed; // car tyres hold ~1 g
	const double wanted = Math::clamp(p_forward_speed * Math::tan(p_steer_angle) / wheelbase, -grip_limit, grip_limit);
	const double actual = get_angular_velocity().dot(get_global_basis().get_column(1)); // + = turning left
	const double error = actual - wanted;
	const double tolerance = 0.03 + 0.05 * Math::abs(wanted);
	if (Math::abs(error) <= tolerance) {
		return;
	}

	// Too much rotation (oversteer) is corrected on the front axle, too little (understeer) on the rear.
	// Braking a left-side wheel (+X) turns the car left, a right-side wheel turns it right.
	const bool oversteer = actual * wanted < 0.0 || Math::abs(actual) > Math::abs(wanted);
	const double side = error > 0.0 ? -1.0 : 1.0;
	for (int i = 0; i < int(wheels.size()); i++) {
		if (wheels[i].front == oversteer && Math::sign(wheels[i].mount.x) == side) {
			esc_wheel = i;
			esc_force = Math::min(ESC_GAIN * (Math::abs(error) - tolerance), ESC_MAX_FORCE);
			esc_active = true;
			return;
		}
	}
}

void CarController::_apply_anti_roll() {
	const Basis basis = get_global_basis();
	const Vector3 up = basis.get_column(1);
	for (const bool front : { true, false }) {
		const Wheel *left = nullptr;
		const Wheel *right = nullptr;
		for (const Wheel &wheel : wheels) {
			if (wheel.front == front) {
				(wheel.mount.x > 0.0 ? left : right) = &wheel;
			}
		}
		if (!left || !right) {
			continue;
		}

		// The bar pushes the more compressed side up and pulls the other side down.
		const double force = (left->compression - right->compression) * (front ? anti_roll_front : anti_roll_rear);
		const_cast<Wheel *>(left)->bar_load = force;
		const_cast<Wheel *>(right)->bar_load = -force;
		if (left->node->is_in_contact()) {
			apply_force(up * force, basis.xform(left->mount));
		}
		if (right->node->is_in_contact()) {
			apply_force(up * -force, basis.xform(right->mount));
		}
	}
}

void CarController::_apply_aero() {
	const Vector3 velocity = get_linear_velocity();
	const double speed = velocity.length();
	if (speed < 0.01) {
		return;
	}

	const double drag = 0.5 * AIR_DENSITY * drag_coefficient * frontal_area * speed * speed;
	// Fade rolling resistance in near standstill so the car doesn't jitter.
	const double rolling = rolling_resistance * get_mass() * GRAVITY * Math::min(speed, 1.0);
	apply_central_force(-velocity / speed * (drag + rolling));

	const double forward_speed = get_forward_speed();
	apply_central_force(-get_global_basis().get_column(1) * downforce * forward_speed * forward_speed);
}

void CarController::_apply_suspension_settings() {
	// VehicleBody3D multiplies stiffness and damping by the car's total mass,
	// so per-wheel N/m and N·s/m are divided by it.
	const double mass = get_mass();
	for (Wheel &wheel : wheels) {
		// Godot bug: VehicleBody3D starts the suspension ray one radius above the mount but scales
		// the hit by the shorter ray length, so it sees only (rest + r) / (rest + 2r) of the real
		// compression. Stiffen the spring by the inverse to get the real rate.
		const double rest = wheel.node->get_suspension_rest_length();
		const double radius = wheel.node->get_radius();
		const double compression_scale = (rest + radius) / (rest + 2.0 * radius);
		wheel.node->set_suspension_stiffness(spring_rate / mass / compression_scale);
		wheel.node->set_damping_compression(damper_bump / mass);
		wheel.node->set_damping_relaxation(damper_rebound / mass);
		wheel.node->set_friction_slip(0.0); // our tyre model makes all the tyre force
	}
}

void CarController::set_spring_rate(double p_value) {
	spring_rate = p_value;
	_apply_suspension_settings();
}

void CarController::set_damper_bump(double p_value) {
	damper_bump = p_value;
	_apply_suspension_settings();
}

void CarController::set_damper_rebound(double p_value) {
	damper_rebound = p_value;
	_apply_suspension_settings();
}

void CarController::set_front_grip(double p_value) {
	front_grip = p_value;
	_apply_suspension_settings();
}

void CarController::set_rear_grip(double p_value) {
	rear_grip = p_value;
	_apply_suspension_settings();
}

void CarController::reset_upright() {
	Vector3 forward = get_global_basis().get_column(2);
	forward.y = 0.0;
	if (forward.length_squared() < 0.001) {
		forward = Vector3(0, 0, 1);
	}
	const Basis upright = Basis::looking_at(forward.normalized(), Vector3(0, 1, 0), true);
	_place_at(Transform3D(upright, get_global_position() + Vector3(0, 1, 0)));
}

void CarController::_update_oil(double p_delta) {
	const double speed = get_linear_velocity().length();
	odometer += speed * p_delta;
	// Oil heat: friction (rising with the revs squared) and the pistons' undersides (a share of
	// the fuel burnt) heat it; it gives heat to the coolant through the block and the oil
	// cooler, and to the air past the sump. Thermal mass: the oil and the sump around it.
	{
		const bool running = drivetrain.is_running();
		const double rpm_share = Math::clamp(drivetrain.get_rpm() / 6000.0, 0.0, 1.5);
		const double fuel_power = drivetrain.get_fuel_rate() * (drivetrain.diesel ? DIESEL_J_PER_L : PETROL_J_PER_L);
		const double heat = running ? 0.06 * fuel_power + 6000.0 * rpm_share * rpm_share : 0.0;
		const double to_coolant = (running ? 200.0 : 25.0) * Math::smoothstep(0.1, 0.4, get_oil_level() + 0.3) * (oil_temp - coolant_temp);
		const double to_air = (10.0 + 30.0 * Math::min(1.0, speed / 25.0)) * (oil_temp - ambient_temp);
		const double capacity = 8000.0 + 1800.0 * Math::max(oil_litres, 0.3);
		oil_temp += (heat - to_coolant - to_air) * p_delta / capacity;
		// The coolant gets what the oil gave it.
		coolant_temp += to_coolant * p_delta / Math::max(engine_heat_capacity, 1000.0);
	}
	if (drivetrain.is_running()) {
		// Burnt a little all the time: past the rings and valve guides, more at high revs, hot,
		// by a worn engine, and much more overfilled (the crank whips it into the breather).
		const double overfill = Math::smoothstep(1.05, 1.25, get_oil_level());
		const double revs = Math::clamp(drivetrain.get_rpm() / 6000.0, 0.0, 1.5);
		const double hot = Math::smoothstep(115.0, 150.0, oil_temp);
		oil_litres -= speed * p_delta * 2.0e-7 * (1.0 + 2.0 * revs * revs + 2.0 * hot + 6.0 * drivetrain.get_engine_damage() + 5.0 * overfill);
		// Ageing: by distance, by engine hours (an hour idling ~ 30 km), and much faster cooked
		// or run cold (fuel and water in the oil on short trips).
		const double stress = 1.0 + 3.0 * Math::smoothstep(120.0, 150.0, oil_temp) + 1.0 * (1.0 - Math::smoothstep(40.0, 70.0, oil_temp));
		oil_age_km += (speed * p_delta / 1000.0 + p_delta / 3600.0 * 30.0) * stress;
		// No oil pressure: the bearings run dry. Cooked oil (> 150 °C) stops protecting them too.
		if (damage_enabled && get_oil_pressure() < 0.35 && drivetrain.get_rpm() > drivetrain.idle_rpm * 0.8) {
			drivetrain.set_engine_damage(drivetrain.get_engine_damage() + 0.05 * p_delta);
		}
		if (damage_enabled && oil_temp > 150.0) {
			drivetrain.set_engine_damage(drivetrain.get_engine_damage() + 0.002 * p_delta * (oil_temp - 150.0) / 10.0);
		}
	}
	oil_litres = Math::max(0.0, oil_litres - oil_leak * p_delta);
	// Keep the car's condition: now and then, quietly.
	condition_save -= p_delta;
	if (condition_save <= 0.0) {
		condition_save = 20.0;
		save_condition();
	}
}

String CarController::_condition_section() const {
	String file = get_scene_file_path().get_file().get_basename();
	return "vehicle_" + (file.is_empty() ? String(get_name()) : file);
}

void CarController::save_condition() const {
	if (!is_inside_tree() || Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	const String section = _condition_section();
	settings::save(section, "oil_litres", oil_litres);
	settings::save(section, "oil_age_km", oil_age_km);
	settings::save(section, "battery_age", battery_age);
	settings::save(section, "odometer_km", odometer / 1000.0);
	settings::save(section, "engine_wear", drivetrain.get_engine_damage());
	settings::save(section, "clutch_wear", drivetrain.get_clutch_wear());
	PackedFloat64Array treads;
	for (const Wheel &wheel : wheels) {
		treads.push_back(wheel.tread);
	}
	settings::save(section, "tyre_tread", treads);
}

void CarController::_load_condition() {
	const String section = _condition_section();
	oil_litres = settings::load(section, "oil_litres", oil_capacity);
	oil_age_km = settings::load(section, "oil_age_km", oil_age_km);
	battery_age = settings::load(section, "battery_age", battery_age);
	odometer = double(settings::load(section, "odometer_km", 0.0)) * 1000.0;
	drivetrain.set_engine_damage(settings::load(section, "engine_wear", 0.0));
	drivetrain.set_clutch_wear(settings::load(section, "clutch_wear", 0.0));
	const PackedFloat64Array treads = settings::load(section, "tyre_tread", PackedFloat64Array());
	for (int i = 0; i < int(wheels.size()) && i < treads.size(); i++) {
		wheels[i].tread = Math::clamp(treads[i], 0.0, 1.0);
	}
}

void CarController::set_tyre_tread(int p_index, double p_value) {
	ERR_FAIL_INDEX(p_index, int(wheels.size()));
	wheels[p_index].tread = Math::clamp(p_value, 0.0, 1.0);
}

void CarController::inflate_tyres() {
	for (Wheel &wheel : wheels) {
		if (wheel.leak < 0.05) {
			wheel.air = 1.0;
			wheel.leak = 0.0;
		}
	}
}

void CarController::replace_tyres() {
	for (Wheel &wheel : wheels) {
		wheel.air = 1.0;
		wheel.leak = 0.0;
		wheel.tread = 1.0;
		wheel.tyre_temp = ambient_temp;
	}
}

void CarController::set_clutch_wear(double p_value) {
	drivetrain.set_clutch_wear(p_value);
}

String CarController::get_selector_text() const {
	const int gear = drivetrain.get_gear();
	if (drivetrain.mode != Drivetrain::MODE_AUTOMATIC) {
		return gear < 0 ? String("R") : (gear == 0 ? String("N") : String::num_int64(gear));
	}
	// The selector's position (not the gear engaged at this instant: it passes through 0 while
	// R or D engages).
	if (drivetrain.is_selector_neutral()) {
		return drivetrain.is_running() ? "N" : "P";
	}
	if (in_reverse) {
		return "R";
	}
	return drivetrain.get_auto_limit() > 0 ? String::num_int64(drivetrain.get_auto_limit()) : String("D");
}

void CarController::repair() {
	drivetrain.repair();
	for (Wheel &wheel : wheels) {
		wheel.air = 1.0;
		wheel.leak = 0.0;
		wheel.tread = 1.0;
		wheel.toe = 0.0;
		wheel.tyre_temp = ambient_temp;
		wheel.brake_temp = ambient_temp;
		if (wheel.base_radius > 0.0) {
			wheel.node->set_radius(wheel.base_radius);
		}
	}
	coolant_level = 1.0;
	coolant_leak = 0.0;
	thermostat_fault = THERMOSTAT_OK;
	fan_fault = false;
	cap_fault = false;
	brake_vacuum = 1.0;
	oil_leak = 0.0;
	oil_litres = Math::max(oil_litres, oil_capacity * 0.9);
}

double CarController::get_oil_pressure() const {
	if (!drivetrain.is_running()) {
		return 0.0;
	}
	// The pump's flow through the bearings: pressure follows the revs and the oil's thickness
	// (cold oil reads high until the relief valve opens, ~5.5 bar; hot thin oil at idle reads
	// low, and the lamp may flicker); worn bearings leak it away.
	const double rpm_share = Math::clamp(get_engine_rpm() / 4000.0, 0.0, 1.0);
	const double wobble = 0.06 * Math::sin(get_engine_rpm() * 0.01 + coolant_temp);
	const double thickness = Math::clamp(Math::pow(get_oil_viscosity(), 0.35), 0.45, 2.6);
	// Low oil lets the pump suck air, worse when the oil surges away from the pickup under g.
	const double level = get_oil_level();
	const Vector3 g = get_local_acceleration() / GRAVITY;
	const double surge = level < 0.65 ? Math::smoothstep((level - 0.15) * 1.6, (level - 0.15) * 1.6 + 0.25, double(Vector2(g.x, g.z).length())) : 0.0;
	const double supply = Math::smoothstep(0.12, 0.35, level) * (1.0 - 0.85 * surge); // below ~a third the pickup sucks air
	const double flow = (0.9 + 3.6 * rpm_share) * thickness * (1.0 - 0.6 * drivetrain.get_engine_damage());
	const double pressure = Math::min(5.5, flow) * supply + wobble * supply;
	return Math::max(0.0, pressure);
}

void CarController::_update_key(double p_delta) {
	constexpr double START_HOLD = 0.25; // s held before the key goes past ON to START
	if (controls.engine_toggle) {
		if (key_position == KEY_OFF) {
			key_position = KEY_ON;
			ignition = true;
			ignition_time = 0.0;
		} else if (drivetrain.is_running()) {
			key_position = KEY_OFF;
		} else {
			key_turning = true;
			key_hold_time = 0.0;
		}
	}
	if (key_turning) {
		if (controls.key_held) {
			key_hold_time += p_delta;
			if (key_hold_time >= START_HOLD) {
				key_position = KEY_START;
			}
		} else {
			// Released: back to ON from START (spring), or a quick tap turned it OFF.
			key_position = key_position == KEY_START ? KEY_ON : KEY_OFF;
			key_turning = false;
		}
	}
	if (key_position == KEY_OFF) {
		ignition = false;
		drivetrain.stop_engine();
	}
	// The starter only turns in neutral (the interlock): in gear the car would lurch forward.
	start_blocked = key_position == KEY_START && !drivetrain.is_running() && !drivetrain.is_in_neutral();
	drivetrain.set_starter(key_position == KEY_START && !start_blocked);
}

void CarController::set_engine_running(bool p_running) {
	drivetrain.set_running(p_running);
	was_running = p_running;
	if (p_running && drivetrain.is_in_neutral()) {
		drivetrain.reset_gear(); // ready to drive: Drive / 1st (with the player's clutch, neutral)
	}
	ignition = p_running;
	ignition_time = 0.0;
	key_position = p_running ? KEY_ON : KEY_OFF;
	key_turning = false;
	start_blocked = false;
}

void CarController::apply_drive_mode(DriveMode p_mode) {
	drive_mode = p_mode;
	abs_enabled = true;
	tc_enabled = p_mode != DRIVE_MODE_DRIFT;
	esc_enabled = p_mode == DRIVE_MODE_ROAD;
	_enforce_aids();
}

double CarController::get_clutch_pedal() const {
	if (drivetrain.mode != Drivetrain::MODE_AUTOMATIC && !drivetrain.auto_clutch) {
		return controls.clutch;
	}
	// The auto-clutch, as a driver's foot would work it: down while shifting, up in neutral,
	// fully down standing in gear, at the bite point while pulling away, up once rolling.
	double pedal = 0.0;
	if (drivetrain.is_shifting()) {
		pedal = 1.0;
	} else if (drivetrain.get_gear() != 0) {
		const double slip = drivetrain.get_clutch_slip();
		pedal = Math::max(1.0 - drivetrain.get_clutch_engagement(), slip * (0.5 + 0.5 * (1.0 - controls.throttle)));
	}
	return Math::max(pedal, controls.clutch);
}

void CarController::_update_rumble() {
	double weak = Math::min(max_suspension_speed * 0.6, 0.6); // bumps
	if (drivetrain.get_rpm() > 0.95 * drivetrain.redline_rpm) {
		weak += 0.25; // near the limiter
	}
	double strong = abs_active ? 0.5 : 0.0; // ABS pulsing
	strong += drivetrain.get_judder() * 0.8; // clutch judder / lugging
	for (const Wheel &wheel : wheels) {
		if (wheel.node->is_in_contact() && wheel.used > 1.1) {
			strong += 0.1; // tyres sliding
		}
	}
	input.rumble(weak, strong);
	_update_force_feedback();
}

void CarController::_update_force_feedback() {
	if (input.device != CarInput::DEVICE_WHEEL) {
		input.force_feedback(0.0);
		return;
	}
	const double delta = 1.0 / double(Engine::get_singleton()->get_physics_ticks_per_second());
	// The front tyres' aligning torque (+ = toward the left) pulls the wheel back to centre
	// while they grip and fades as they slide (the light steering of understeer); scaled so
	// ~0.6 g of cornering is about half force.
	const double full_scale = Math::max(get_mass() * 9.81 * 0.5 * 0.025, 1.0);
	double force = aligning_torque / full_scale * (has_steering_assist() ? 1.0 : 1.6);
	// Power steering damping (the wheel doesn't flick) and the tyres scrubbing at a standstill.
	const double steer_rate = (controls.steer - ffb_last_steer) / delta;
	ffb_last_steer = controls.steer;
	const double speed = get_linear_velocity().length();
	force -= steer_rate * (0.02 + (has_steering_assist() ? 0.05 : 0.2) * Math::max(0.0, 1.0 - speed / 3.0));
	// Road feel: the front wheels hitting bumps unevenly kick the rim.
	if (wheels.size() >= 2) {
		const double difference = wheels[0].compression - wheels[1].compression;
		force += Math::clamp((difference - ffb_last_bump) / delta * 0.03, -0.3, 0.3);
		ffb_last_bump = difference;
	}
	input.force_feedback(Math::clamp(force * ffb_strength, -1.0, 1.0));
}

void CarController::_load_settings() {
	abs_enabled = settings::load("driving", "abs", abs_enabled);
	tc_enabled = settings::load("driving", "traction_control", tc_enabled);
	esc_enabled = settings::load("driving", "stability_control", esc_enabled);
	_enforce_aids();
	drive_mode = DriveMode(int(settings::load("driving", "drive_mode", int(drive_mode))));
	drivetrain.auto_clutch = settings::load("driving", "auto_clutch", drivetrain.auto_clutch); // first: it decides the starting gear
	set_gearbox_mode(Drivetrain::Mode(int(settings::load("driving", "gearbox", int(drivetrain.mode)))));
	battery = BATTERY_CONDITIONS[Math::clamp(int(settings::load("driving", "battery", 0)), 0, 2)];
	set_damage_enabled(settings::load("driving", "damage", damage_enabled));
	set_load(settings::load("driving", "load", load));
	const int fuel_choice = settings::load("driving", "fuel", -1);
	if (fuel_choice >= 0) {
		set_fuel_litres(fuel_choice == 0 ? tank_size : (fuel_choice == 1 ? tank_size * 0.5 : 4.0));
	}
	input.device = CarInput::Device(int(settings::load("controls", "device", int(input.device))));
	input.wheel_steer_axis = settings::load("controls", "wheel_steer_axis", input.wheel_steer_axis);
	input.wheel_throttle_axis = settings::load("controls", "wheel_throttle_axis", input.wheel_throttle_axis);
	input.wheel_brake_axis = settings::load("controls", "wheel_brake_axis", input.wheel_brake_axis);
	input.wheel_clutch_axis = settings::load("controls", "wheel_clutch_axis", input.wheel_clutch_axis);
	input.wheel_pedals_inverted = settings::load("controls", "wheel_pedals_inverted", input.wheel_pedals_inverted);
	ffb_strength = settings::load("controls", "ffb_strength", ffb_strength);
	input.get_force_feedback().inverted = settings::load("controls", "ffb_inverted", false);
}

void CarController::save_settings() const {
	// A car without driver aids keeps the player's choice for the cars that have them.
	if (driver_aids) {
		settings::save("driving", "abs", abs_enabled);
		settings::save("driving", "traction_control", tc_enabled);
		settings::save("driving", "stability_control", esc_enabled);
	}
	settings::save("driving", "drive_mode", int(drive_mode));
	if (!automatic_only && !manual_only) {
		settings::save("driving", "gearbox", int(drivetrain.mode)); // a one-gearbox car keeps the player's choice for the others
	}
	settings::save("driving", "auto_clutch", drivetrain.auto_clutch);
	settings::save("driving", "damage", damage_enabled);
	settings::save("driving", "load", load);
	settings::save("controls", "device", int(input.device));
	settings::save("controls", "wheel_steer_axis", input.wheel_steer_axis);
	settings::save("controls", "wheel_throttle_axis", input.wheel_throttle_axis);
	settings::save("controls", "wheel_brake_axis", input.wheel_brake_axis);
	settings::save("controls", "wheel_clutch_axis", input.wheel_clutch_axis);
	settings::save("controls", "wheel_pedals_inverted", input.wheel_pedals_inverted);
	settings::save("controls", "ffb_strength", ffb_strength);
	settings::save("controls", "ffb_inverted", const_cast<CarInput &>(input).get_force_feedback().inverted);
}

void CarController::teleport_to_start() {
	// Recovered to the start: towed, repaired and refuelled.
	_place_at(start_transform);
	repair();
	set_fuel_litres(tank_size);
}

void CarController::_place_at(const Transform3D &p_transform) {
	set_global_transform(p_transform);
	set_linear_velocity(Vector3());
	set_angular_velocity(Vector3());
	reset_physics_interpolation();
	in_reverse = false;
	steer_angle_degrees = 0.0;
	drivetrain.reset_gear();
	if (!drivetrain.is_running()) {
		drivetrain.select_neutral();
	}
	last_velocity = Vector3();
	acceleration = Vector3();
	impact_dv = Vector3();
	settle_time = 0.5;
	// Teleported: the wheels stop with the car (a wheel still spinning would drive it off).
	for (Wheel &wheel : wheels) {
		wheel.spin = 0.0;
		wheel.slip_ratio = 0.0;
		wheel.tan_slip = 0.0;
		wheel.abs_factor = 1.0;
		wheel.tc_factor = 1.0;
	}
}

#define BIND_FLOAT(m_name, m_hint)                                                              \
	ClassDB::bind_method(D_METHOD("set_" #m_name, "value"), &CarController::set_##m_name);     \
	ClassDB::bind_method(D_METHOD("get_" #m_name), &CarController::get_##m_name);              \
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, #m_name, PROPERTY_HINT_RANGE, String::utf8(m_hint)), "set_" #m_name, "get_" #m_name);

#define BIND_BOOL(m_name)                                                                        \
	ClassDB::bind_method(D_METHOD("set_" #m_name, "value"), &CarController::set_##m_name);     \
	ClassDB::bind_method(D_METHOD("get_" #m_name), &CarController::get_##m_name);              \
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, #m_name), "set_" #m_name, "get_" #m_name);

void CarController::_bind_methods() {
	ClassDB::bind_method(D_METHOD("reset_upright"), &CarController::reset_upright);
	ClassDB::bind_method(D_METHOD("repair"), &CarController::repair);
	ClassDB::bind_method(D_METHOD("get_auto_limit"), &CarController::get_auto_limit);
	ClassDB::bind_method(D_METHOD("get_selector_text"), &CarController::get_selector_text);
	ClassDB::bind_method(D_METHOD("set_automatic_only", "value"), &CarController::set_automatic_only);
	ClassDB::bind_method(D_METHOD("get_automatic_only"), &CarController::get_automatic_only);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "automatic_only"), "set_automatic_only", "get_automatic_only");
	ClassDB::bind_method(D_METHOD("set_manual_only", "value"), &CarController::set_manual_only);
	ClassDB::bind_method(D_METHOD("get_manual_only"), &CarController::get_manual_only);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "manual_only"), "set_manual_only", "get_manual_only");
	ClassDB::bind_method(D_METHOD("get_fuel_litres"), &CarController::get_fuel_litres);
	ClassDB::bind_method(D_METHOD("set_fuel_litres", "litres"), &CarController::set_fuel_litres);
	ClassDB::bind_method(D_METHOD("get_fuel_rate"), &CarController::get_fuel_rate);
	ClassDB::bind_method(D_METHOD("is_out_of_fuel"), &CarController::is_out_of_fuel);
	ClassDB::bind_method(D_METHOD("is_refuelling"), &CarController::is_refuelling);
	ClassDB::bind_method(D_METHOD("set_load", "load"), &CarController::set_load);
	ClassDB::bind_method(D_METHOD("get_load"), &CarController::get_load);
	ClassDB::bind_method(D_METHOD("get_load_mass"), &CarController::get_load_mass);
	ClassDB::bind_method(D_METHOD("set_damage_enabled", "enabled"), &CarController::set_damage_enabled);
	ClassDB::bind_method(D_METHOD("get_damage_enabled"), &CarController::get_damage_enabled);
	ClassDB::bind_method(D_METHOD("get_engine_damage"), &CarController::get_engine_damage);
	ClassDB::bind_method(D_METHOD("set_engine_damage", "damage"), &CarController::set_engine_damage);
	ClassDB::bind_method(D_METHOD("is_engine_seized"), &CarController::is_engine_seized);
	ClassDB::bind_method(D_METHOD("get_engine_knock"), &CarController::get_engine_knock);
	ClassDB::bind_method(D_METHOD("is_misfiring"), &CarController::is_misfiring);
	ClassDB::bind_method(D_METHOD("get_clutch_temp"), &CarController::get_clutch_temp);
	ClassDB::bind_method(D_METHOD("get_clutch_wear"), &CarController::get_clutch_wear);
	ClassDB::bind_method(D_METHOD("is_clutch_slipping"), &CarController::is_clutch_slipping);
	ClassDB::bind_method(D_METHOD("is_grinding_gears"), &CarController::is_grinding_gears);
	ClassDB::bind_method(D_METHOD("get_converter_ratio"), &CarController::get_converter_ratio);
	ClassDB::bind_method(D_METHOD("is_converter_locked"), &CarController::is_converter_locked);
	ClassDB::bind_method(D_METHOD("get_coolant_level"), &CarController::get_coolant_level);
	ClassDB::bind_method(D_METHOD("get_coolant_temp"), &CarController::get_coolant_temp);
	ClassDB::bind_method(D_METHOD("set_coolant_temp", "celsius"), &CarController::set_coolant_temp);
	ClassDB::bind_method(D_METHOD("get_oil_pressure"), &CarController::get_oil_pressure);
	ClassDB::bind_method(D_METHOD("get_brake_vacuum"), &CarController::get_brake_vacuum);
	ClassDB::bind_method(D_METHOD("has_steering_assist"), &CarController::has_steering_assist);
	ClassDB::bind_method(D_METHOD("get_tyre_temp", "index"), &CarController::get_tyre_temp);
	ClassDB::bind_method(D_METHOD("get_tyre_pressure", "index"), &CarController::get_tyre_pressure);
	ClassDB::bind_method(D_METHOD("get_tyre_tread", "index"), &CarController::get_tyre_tread);
	ClassDB::bind_method(D_METHOD("is_tyre_punctured", "index"), &CarController::is_tyre_punctured);
	ClassDB::bind_method(D_METHOD("puncture_tyre", "index", "leak_per_second"), &CarController::puncture_tyre);
	ClassDB::bind_method(D_METHOD("get_wheel_toe", "index"), &CarController::get_wheel_toe);
	ClassDB::bind_method(D_METHOD("set_wheel_toe", "index", "degrees"), &CarController::set_wheel_toe);
	ClassDB::bind_method(D_METHOD("get_aquaplaning"), &CarController::get_aquaplaning);
	ClassDB::bind_method(D_METHOD("get_road_wetness"), &CarController::get_road_wetness);
	ClassDB::bind_method(D_METHOD("get_last_impact"), &CarController::get_last_impact);
	ClassDB::bind_method(D_METHOD("get_impact_count"), &CarController::get_impact_count);
	ClassDB::bind_method(D_METHOD("get_oil_litres"), &CarController::get_oil_litres);
	ClassDB::bind_method(D_METHOD("set_oil_litres", "litres"), &CarController::set_oil_litres);
	ClassDB::bind_method(D_METHOD("get_oil_level"), &CarController::get_oil_level);
	ClassDB::bind_method(D_METHOD("add_oil", "litres"), &CarController::add_oil);
	ClassDB::bind_method(D_METHOD("get_oil_temp"), &CarController::get_oil_temp);
	ClassDB::bind_method(D_METHOD("get_oil_age_km"), &CarController::get_oil_age_km);
	ClassDB::bind_method(D_METHOD("set_oil_age_km", "km"), &CarController::set_oil_age_km);
	ClassDB::bind_method(D_METHOD("is_oil_leaking"), &CarController::is_oil_leaking);
	ClassDB::bind_method(D_METHOD("set_battery_age", "years"), &CarController::set_battery_age);
	ClassDB::bind_method(D_METHOD("get_battery_age"), &CarController::get_battery_age);
	ClassDB::bind_method(D_METHOD("get_battery_health"), &CarController::get_battery_health);
	ClassDB::bind_method(D_METHOD("get_battery_voltage"), &CarController::get_battery_voltage);
	ClassDB::bind_method(D_METHOD("set_coolant_level", "level"), &CarController::set_coolant_level);
	ClassDB::bind_method(D_METHOD("fix_radiator"), &CarController::fix_radiator);
	ClassDB::bind_method(D_METHOD("set_ambient_temp", "celsius"), &CarController::set_ambient_temp);
	ClassDB::bind_method(D_METHOD("get_ambient_temp"), &CarController::get_ambient_temp);
	ClassDB::bind_method(D_METHOD("set_coolant_leak", "per_second"), &CarController::set_coolant_leak);
	ClassDB::bind_method(D_METHOD("get_coolant_leak"), &CarController::get_coolant_leak);
	ClassDB::bind_method(D_METHOD("get_thermostat_opening"), &CarController::get_thermostat_opening);
	ClassDB::bind_method(D_METHOD("set_thermostat_fault", "fault"), &CarController::set_thermostat_fault);
	ClassDB::bind_method(D_METHOD("get_thermostat_fault"), &CarController::get_thermostat_fault);
	ClassDB::bind_method(D_METHOD("is_fan_on"), &CarController::is_fan_on);
	ClassDB::bind_method(D_METHOD("set_fan_fault", "broken"), &CarController::set_fan_fault);
	ClassDB::bind_method(D_METHOD("get_fan_fault"), &CarController::get_fan_fault);
	ClassDB::bind_method(D_METHOD("set_cap_fault", "weak"), &CarController::set_cap_fault);
	ClassDB::bind_method(D_METHOD("get_cap_fault"), &CarController::get_cap_fault);
	ClassDB::bind_method(D_METHOD("get_boiling_point"), &CarController::get_boiling_point);
	ClassDB::bind_method(D_METHOD("is_coolant_boiling"), &CarController::is_coolant_boiling);
	ClassDB::bind_method(D_METHOD("get_coolant_pressure"), &CarController::get_coolant_pressure);
	ClassDB::bind_method(D_METHOD("get_coolant_circulation"), &CarController::get_coolant_circulation);
	ClassDB::bind_method(D_METHOD("get_coolant_gauge_temp"), &CarController::get_coolant_gauge_temp);
	ClassDB::bind_method(D_METHOD("set_oil_temp", "celsius"), &CarController::set_oil_temp);
	ClassDB::bind_method(D_METHOD("set_oil_leak", "litres_per_second"), &CarController::set_oil_leak);
	ClassDB::bind_method(D_METHOD("get_oil_leak"), &CarController::get_oil_leak);
	ClassDB::bind_method(D_METHOD("get_oil_viscosity"), &CarController::get_oil_viscosity);
	ClassDB::bind_method(D_METHOD("get_fuel_gauge"), &CarController::get_fuel_gauge);
	ClassDB::bind_method(D_METHOD("cool_down"), &CarController::cool_down);
	ClassDB::bind_method(D_METHOD("set_tyre_tread", "index", "tread"), &CarController::set_tyre_tread);
	ClassDB::bind_method(D_METHOD("inflate_tyres"), &CarController::inflate_tyres);
	ClassDB::bind_method(D_METHOD("replace_tyres"), &CarController::replace_tyres);
	ClassDB::bind_method(D_METHOD("set_clutch_wear", "wear"), &CarController::set_clutch_wear);
	ClassDB::bind_method(D_METHOD("get_odometer_km"), &CarController::get_odometer_km);
	ClassDB::bind_method(D_METHOD("save_condition"), &CarController::save_condition);
	ClassDB::bind_method(D_METHOD("get_tank_size"), &CarController::get_tank_size);
	ClassDB::bind_method(D_METHOD("set_tank_size", "litres"), &CarController::set_tank_size);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "tank_size", PROPERTY_HINT_RANGE, "10,400,1,suffix:L"), "set_tank_size", "get_tank_size");
	ClassDB::bind_method(D_METHOD("get_tyre_pressure_setting"), &CarController::get_tyre_pressure_setting);
	ClassDB::bind_method(D_METHOD("set_tyre_pressure_setting", "bar"), &CarController::set_tyre_pressure_setting);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "tyre_pressure", PROPERTY_HINT_RANGE, "1,9,0.1,suffix:bar"), "set_tyre_pressure_setting", "get_tyre_pressure_setting");
	ClassDB::bind_method(D_METHOD("set_power_steering", "value"), &CarController::set_power_steering);
	ClassDB::bind_method(D_METHOD("get_power_steering"), &CarController::get_power_steering);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "power_steering"), "set_power_steering", "get_power_steering");
	ClassDB::bind_method(D_METHOD("set_seats", "value"), &CarController::set_seats);
	ClassDB::bind_method(D_METHOD("get_seats"), &CarController::get_seats);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "seats", PROPERTY_HINT_RANGE, "1,60"), "set_seats", "get_seats");
	ClassDB::bind_method(D_METHOD("set_cargo_capacity", "value"), &CarController::set_cargo_capacity);
	ClassDB::bind_method(D_METHOD("get_cargo_capacity"), &CarController::get_cargo_capacity);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cargo_capacity", PROPERTY_HINT_RANGE, "0,3000,1,suffix:kg"), "set_cargo_capacity", "get_cargo_capacity");
	ClassDB::bind_method(D_METHOD("place_at", "transform"), &CarController::place_at);
	ClassDB::bind_method(D_METHOD("get_key_position"), &CarController::get_key_position);
	ClassDB::bind_method(D_METHOD("is_start_blocked"), &CarController::is_start_blocked);
	ClassDB::bind_method(D_METHOD("set_engine_running", "running"), &CarController::set_engine_running);
	ClassDB::bind_method(D_METHOD("apply_drive_mode", "mode"), &CarController::apply_drive_mode);
	ClassDB::bind_method(D_METHOD("save_settings"), &CarController::save_settings);
	ClassDB::bind_method(D_METHOD("is_ignition_on"), &CarController::is_ignition_on);
	ClassDB::bind_method(D_METHOD("get_steer_angle"), &CarController::get_steer_angle);
	ClassDB::bind_method(D_METHOD("get_wheel_surface", "index"), &CarController::get_wheel_surface);
	ClassDB::bind_method(D_METHOD("get_wheel_surface_grip", "index"), &CarController::get_wheel_surface_grip);
	ClassDB::bind_method(D_METHOD("are_headlights_on"), &CarController::are_headlights_on);
	ClassDB::bind_method(D_METHOD("is_high_beam_on"), &CarController::is_high_beam_on);
	ClassDB::bind_method(D_METHOD("is_indicator_lit", "left"), &CarController::is_indicator_lit);
	ClassDB::bind_method(D_METHOD("is_horn_on"), &CarController::is_horn_on);
	ClassDB::bind_method(D_METHOD("get_opening", "opening"), &CarController::get_opening);
	ClassDB::bind_method(D_METHOD("toggle_opening", "opening"), &CarController::toggle_opening);
	ClassDB::bind_method(D_METHOD("is_engine_running"), &CarController::is_engine_running);
	ClassDB::bind_method(D_METHOD("is_engine_cranking"), &CarController::is_engine_cranking);
	ClassDB::bind_method(D_METHOD("is_engine_stalled"), &CarController::is_engine_stalled);
	ClassDB::bind_method(D_METHOD("get_clutch_pedal"), &CarController::get_clutch_pedal);
	ClassDB::bind_method(D_METHOD("get_engine_vibration"), &CarController::get_engine_vibration);
	ClassDB::bind_method(D_METHOD("get_starter_strength"), &CarController::get_starter_strength);
	ClassDB::bind_method(D_METHOD("is_cranking_weak"), &CarController::is_cranking_weak);
	ClassDB::bind_method(D_METHOD("is_engine_motoring"), &CarController::is_engine_motoring);
	ClassDB::bind_method(D_METHOD("is_being_pushed"), &CarController::is_being_pushed);
	ClassDB::bind_method(D_METHOD("is_bump_started"), &CarController::is_bump_started);
	ClassDB::bind_method(D_METHOD("get_boost"), &CarController::get_boost);
	ClassDB::bind_method(D_METHOD("get_judder"), &CarController::get_judder);
	ClassDB::bind_method(D_METHOD("get_redline_rpm"), &CarController::get_redline_rpm);
	ClassDB::bind_method(D_METHOD("teleport_to_start"), &CarController::teleport_to_start);
	ClassDB::bind_method(D_METHOD("get_speed_kmh"), &CarController::get_speed_kmh);
	ClassDB::bind_method(D_METHOD("get_forward_speed"), &CarController::get_forward_speed);
	ClassDB::bind_method(D_METHOD("get_throttle"), &CarController::get_throttle);
	ClassDB::bind_method(D_METHOD("get_brake"), &CarController::get_brake);
	ClassDB::bind_method(D_METHOD("get_steer"), &CarController::get_steer);
	ClassDB::bind_method(D_METHOD("is_in_reverse"), &CarController::is_in_reverse);
	ClassDB::bind_method(D_METHOD("is_handbrake_on"), &CarController::is_handbrake_on);
	ClassDB::bind_method(D_METHOD("get_engine_rpm"), &CarController::get_engine_rpm);
	ClassDB::bind_method(D_METHOD("get_gear"), &CarController::get_gear);
	ClassDB::bind_method(D_METHOD("is_abs_active"), &CarController::is_abs_active);
	ClassDB::bind_method(D_METHOD("is_tc_active"), &CarController::is_tc_active);
	ClassDB::bind_method(D_METHOD("is_esc_active"), &CarController::is_esc_active);
	ClassDB::bind_method(D_METHOD("get_wheel_count"), &CarController::get_wheel_count);
	ClassDB::bind_method(D_METHOD("get_wheel", "index"), &CarController::get_wheel);
	ClassDB::bind_method(D_METHOD("get_wheel_compression", "index"), &CarController::get_wheel_compression);
	ClassDB::bind_method(D_METHOD("get_wheel_load", "index"), &CarController::get_wheel_load);
	ClassDB::bind_method(D_METHOD("get_wheel_drive_force", "index"), &CarController::get_wheel_drive_force);
	ClassDB::bind_method(D_METHOD("get_wheel_spin", "index"), &CarController::get_wheel_spin);
	ClassDB::bind_method(D_METHOD("get_wheel_slip_ratio", "index"), &CarController::get_wheel_slip_ratio);
	ClassDB::bind_method(D_METHOD("get_wheel_grip_used", "index"), &CarController::get_wheel_grip_used);
	ClassDB::bind_method(D_METHOD("get_wheel_skid", "index"), &CarController::get_wheel_skid);
	ClassDB::bind_method(D_METHOD("get_tyre_load", "index"), &CarController::get_tyre_load);
	ClassDB::bind_method(D_METHOD("get_brake_temp", "index"), &CarController::get_brake_temp);
	ClassDB::bind_method(D_METHOD("get_brake_fade"), &CarController::get_brake_fade);
	ClassDB::bind_method(D_METHOD("get_front_aligning_torque"), &CarController::get_front_aligning_torque);
	ClassDB::bind_method(D_METHOD("get_wheel_brake_force", "index"), &CarController::get_wheel_brake_force);
	ClassDB::bind_method(D_METHOD("get_wheel_mount", "index"), &CarController::get_wheel_mount);
	ClassDB::bind_method(D_METHOD("get_wheel_forward", "index"), &CarController::get_wheel_forward);
	ClassDB::bind_method(D_METHOD("get_wheel_velocity", "index"), &CarController::get_wheel_velocity);
	ClassDB::bind_method(D_METHOD("get_wheel_slip_angle", "index"), &CarController::get_wheel_slip_angle);
	ClassDB::bind_method(D_METHOD("get_esc_wheel"), &CarController::get_esc_wheel);
	ClassDB::bind_method(D_METHOD("get_center_of_mass_global"), &CarController::get_center_of_mass_global);
	ClassDB::bind_method(D_METHOD("get_acceleration"), &CarController::get_acceleration);
	ClassDB::bind_method(D_METHOD("get_local_acceleration"), &CarController::get_local_acceleration);
	ClassDB::bind_method(D_METHOD("get_body_slip_angle"), &CarController::get_body_slip_angle);

	ADD_GROUP("Engine & gearbox", "");
	BIND_FLOAT(idle_rpm, "300,3000,10,suffix:rpm");
	BIND_FLOAT(warmup_rpm, "300,4000,10,suffix:rpm");
	BIND_FLOAT(speed_limit_kmh, "0,500,1,suffix:km/h");
	BIND_FLOAT(turbo_lag, "0,3,0.05,suffix:s");
	BIND_FLOAT(rev_rate, "500,20000,100,suffix:rpm/s");
	BIND_FLOAT(engine_shake, "0,1,0.05");
	BIND_FLOAT(engine_inertia, "0.02,5,0.01,suffix:kg m²");
	BIND_FLOAT(battery, "0,1,0.01");
	BIND_FLOAT(engine_brake, "0,10,0.1");
	BIND_FLOAT(shift_time, "0.05,2,0.05,suffix:s");
	BIND_FLOAT(brake_response, "0,1,0.01,suffix:s");
	ClassDB::bind_method(D_METHOD("set_driver_aids", "available"), &CarController::set_driver_aids);
	ClassDB::bind_method(D_METHOD("get_driver_aids"), &CarController::get_driver_aids);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "driver_aids"), "set_driver_aids", "get_driver_aids");
	ClassDB::bind_method(D_METHOD("set_diesel", "diesel"), &CarController::set_diesel);
	ClassDB::bind_method(D_METHOD("get_diesel"), &CarController::get_diesel);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "diesel"), "set_diesel", "get_diesel");
	BIND_FLOAT(warmup_seconds, "0,60,0.5,suffix:s");
	ClassDB::bind_method(D_METHOD("set_redline_rpm", "value"), &CarController::set_redline_rpm);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "redline_rpm", PROPERTY_HINT_RANGE, "1000,20000,10,suffix:rpm"), "set_redline_rpm", "get_redline_rpm");
	ClassDB::bind_method(D_METHOD("set_torque_curve", "points"), &CarController::set_torque_curve);
	ClassDB::bind_method(D_METHOD("get_torque_curve"), &CarController::get_torque_curve);
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_VECTOR2_ARRAY, "torque_curve"), "set_torque_curve", "get_torque_curve");
	ClassDB::bind_method(D_METHOD("set_gear_ratios", "ratios"), &CarController::set_gear_ratios);
	ClassDB::bind_method(D_METHOD("get_gear_ratios"), &CarController::get_gear_ratios);
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_FLOAT64_ARRAY, "gear_ratios"), "set_gear_ratios", "get_gear_ratios");
	BIND_FLOAT(reverse_ratio, "0.5,10,0.001");
	BIND_FLOAT(final_drive, "1,10,0.001");
	ClassDB::bind_method(D_METHOD("_set_gearbox_mode_int", "mode"), &CarController::_set_gearbox_mode_int);
	ClassDB::bind_method(D_METHOD("_get_gearbox_mode_int"), &CarController::_get_gearbox_mode_int);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "gearbox_mode", PROPERTY_HINT_ENUM, "Automatic,Manual (E / Q)"), "_set_gearbox_mode_int", "_get_gearbox_mode_int");
	BIND_BOOL(auto_clutch);
	BIND_BOOL(engine_running_at_start);
	BIND_BOOL(mirror_reverse_dip);
	BIND_BOOL(parking_sensors);
	ADD_GROUP("Driving", "");
	ClassDB::bind_method(D_METHOD("set_drive_mode", "mode"), &CarController::set_drive_mode);
	ClassDB::bind_method(D_METHOD("get_drive_mode"), &CarController::get_drive_mode);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "drive_mode", PROPERTY_HINT_ENUM, "Road,Sport,Drift"), "set_drive_mode", "get_drive_mode");
	ClassDB::bind_method(D_METHOD("_set_input_device_int", "device"), &CarController::_set_input_device_int);
	ClassDB::bind_method(D_METHOD("_get_input_device_int"), &CarController::_get_input_device_int);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "input_device", PROPERTY_HINT_ENUM, "Keyboard,Gamepad,Steering wheel"), "_set_input_device_int", "_get_input_device_int");
	ADD_GROUP("Brakes", "");
	BIND_FLOAT(max_brake_force, "0,50000,100,suffix:N");
	BIND_FLOAT(brake_bias_front, "0,1,0.01");
	BIND_FLOAT(handbrake_force, "0,30000,100,suffix:N");
	ADD_GROUP("Steering", "");
	BIND_FLOAT(max_steer_angle, "1,60,0.5,suffix:°");
	BIND_FLOAT(high_speed_steer_angle, "1,60,0.5,suffix:°");
	BIND_FLOAT(ackermann, "0,1,0.05");
	ADD_GROUP("Suspension", "");
	BIND_FLOAT(spring_rate, "1000,200000,500,suffix:N/m");
	BIND_FLOAT(damper_bump, "0,20000,50,suffix:N·s/m");
	BIND_FLOAT(damper_rebound, "0,20000,50,suffix:N·s/m");
	BIND_FLOAT(anti_roll_front, "0,100000,500,suffix:N/m");
	BIND_FLOAT(anti_roll_rear, "0,100000,500,suffix:N/m");
	ADD_GROUP("Tyres", "");
	BIND_FLOAT(front_grip, "0,3,0.01");
	BIND_FLOAT(rear_grip, "0,3,0.01");
	ADD_GROUP("Aerodynamics", "");
	BIND_FLOAT(downforce, "0,10,0.01,suffix:N/(m/s)²");
	BIND_FLOAT(drag_coefficient, "0,2,0.01");
	BIND_FLOAT(frontal_area, "0,10,0.05,suffix:m²");
	BIND_FLOAT(rolling_resistance, "0,0.1,0.001");
	BIND_FLOAT(wheel_inertia, "0.1,20,0.1,suffix:kg m²");
	BIND_FLOAT(tyre_slip_angle_peak, "2,15,0.1,suffix:°");
	ClassDB::bind_method(D_METHOD("set_differential", "kind"), &CarController::set_differential);
	ClassDB::bind_method(D_METHOD("get_differential"), &CarController::get_differential);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "differential", PROPERTY_HINT_ENUM, "Open,Limited slip,Locked"), "set_differential", "get_differential");
	BIND_FLOAT(lsd_preload, "0,1000,1,suffix:N·m");
	BIND_FLOAT(lsd_lock, "0,1,0.01");
	BIND_FLOAT(brake_mass, "1,50,0.5,suffix:kg");
	BIND_FLOAT(brake_cooling, "1,50,0.5,suffix:W/K");
	BIND_FLOAT(brake_fade_temp, "150,900,10,suffix:°C");
	BIND_FLOAT(engine_heat_capacity, "5000,500000,1000,suffix:J/K");
	BIND_FLOAT(radiator, "20,2000,10,suffix:W/K");
	BIND_FLOAT(front_drive_share, "0,1,0.01");
	BIND_FLOAT(oil_capacity, "1,40,0.1,suffix:L");
	BIND_FLOAT(converter_stall_rpm, "1000,4000,50,suffix:rpm");
	BIND_FLOAT(ffb_strength, "0,1,0.05");
	ADD_GROUP("Assists", "");
	BIND_BOOL(abs_enabled);
	BIND_BOOL(tc_enabled);
	BIND_BOOL(esc_enabled);

	BIND_ENUM_CONSTANT(DRIVE_MODE_ROAD);
	BIND_ENUM_CONSTANT(KEY_OFF);
	BIND_ENUM_CONSTANT(KEY_ON);
	BIND_ENUM_CONSTANT(KEY_START);
	BIND_ENUM_CONSTANT(DRIVE_MODE_SPORT);
	BIND_ENUM_CONSTANT(DRIVE_MODE_DRIFT);
}
