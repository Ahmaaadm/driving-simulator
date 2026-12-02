#include "ui/debug_hud.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/vehicle_wheel3d.hpp>
#include <godot_cpp/core/math.hpp>

#include "vehicle/car_controller.h"

using namespace godot;

namespace {
constexpr double GRAVITY = 9.81;

String assist_state(bool p_enabled, bool p_active) {
	if (!p_enabled) {
		return "off";
	}
	return p_active ? "ACTIVE" : "on";
}
} // namespace

void DebugHud::_process(double p_delta) {
	CarController *car = car_ref.get();
	if (!car) {
		set_text("DebugHud: no car assigned");
		return;
	}

	const Basis basis = car->get_global_basis();
	const Vector3 acceleration = car->get_local_acceleration() / GRAVITY; // +X left, +Z forward
	const double yaw_rate = Math::rad_to_deg(car->get_angular_velocity().dot(basis.get_column(1)));
	const double roll = Math::rad_to_deg(Math::asin(Math::clamp(double(basis.get_column(0).y), -1.0, 1.0)));
	const double pitch = Math::rad_to_deg(Math::asin(Math::clamp(double(basis.get_column(2).y), -1.0, 1.0)));

	String text = vformat("%d km/h%s   %d fps\n", int(Math::round(car->get_speed_kmh())), car->is_in_reverse() ? "  [R]" : "",
			int(Engine::get_singleton()->get_frames_per_second()));
	text += vformat("throttle %.2f   brake %.2f   clutch %.2f   steer %.2f\n", car->get_throttle(), car->get_brake(), car->get_clutch_pedal(), car->get_steer());
	const int gear = car->get_gear();
	const char *gearboxes[] = { "automatic", "manual", "H-pattern" };
	const char *modes[] = { "Road", "Sport", "Drift" };
	text += vformat("engine %s %5d rpm   gear %s (%s)   mode %s\n",
			car->is_engine_running() ? "on " : (car->is_engine_cranking() ? "..." : (car->is_ignition_on() ? "ign" : "off")), int(car->get_engine_rpm()),
			gear < 0 ? String("R") : (gear == 0 ? String("N") : String::num_int64(gear)), gearboxes[car->get_gearbox_mode()], modes[car->get_drive_mode()]);
	text += vformat("ABS %s   TC %s   ESC %s\n",
			assist_state(car->get_abs_enabled(), car->is_abs_active()),
			assist_state(car->get_tc_enabled(), car->is_tc_active()),
			assist_state(car->get_esc_enabled(), car->is_esc_active()));
	// Positive lateral = pushed toward the left (turning left); positive yaw = rotating left.
	text += vformat(String::utf8("g lateral %+.2f   long %+.2f   yaw %+.0f °/s   body slip %+.1f°\n"),
			acceleration.x, acceleration.z, yaw_rate, car->get_body_slip_angle());
	text += vformat(String::utf8("roll %+.1f°   pitch %+.1f°\n"), roll, pitch);
	text += vformat(String::utf8("fuel %.1f L (%.1f L/h)   coolant %.0f °C (%.0f %%)   oil %.1f bar   engine damage %.0f %%   clutch %.0f °C, %.1f %% worn   converter %.2f%s   vacuum %.0f %%\n"),
			car->get_fuel_litres(), car->get_fuel_rate() * 3600.0, car->get_coolant_temp(), car->get_coolant_level() * 100.0, car->get_oil_pressure(),
			car->get_engine_damage() * 100.0, car->get_clutch_temp(), car->get_clutch_wear() * 100.0, car->get_converter_ratio(),
			car->is_converter_locked() ? " locked" : "", car->get_brake_vacuum() * 100.0);
	text += vformat("road wetness %.0f %%   aquaplaning %.0f %%   load %d (+%d kg)\n\n", car->get_road_wetness() * 100.0, car->get_aquaplaning() * 100.0, car->get_load(), int(car->get_load_mass()));

	// grip is 1.00 with full grip and drops below 1.00 while the tyre slides.
	// slip = angle between where the wheel points and where it travels (cornering tyres need a few degrees).
	text += "wheel  contact  grip   slip    susp     load    drive   brake   tyre      bar   tread   toe\n";
	for (int i = 0; i < car->get_wheel_count(); i++) {
		const VehicleWheel3D *wheel = car->get_wheel(i);
		text += vformat(String::utf8("%s   %s   %.2f   %+5.1f°   %4.1f cm   %5d N   %5d N   %5d N   %3d °C   %.1f   %3d %%   %+.1f°\n"), wheel->get_name(),
				wheel->is_in_contact() ? "ground" : "AIR   ", car->get_wheel_skid(i), car->get_wheel_slip_angle(i),
				car->get_wheel_compression(i) * 100.0, int(car->get_wheel_load(i)),
				int(car->get_wheel_drive_force(i)), int(car->get_wheel_brake_force(i)),
				int(car->get_tyre_temp(i)), car->get_tyre_pressure(i), int(car->get_tyre_tread(i) * 100.0), car->get_wheel_toe(i));
	}

	text += "\nEsc menu   I key (hold = start, in N)   W/S throttle/brake   A/D steer   Space handbrake   Shift clutch   E/Q shift (manual)   1-6, 0, N gears (H-pattern)\n"
			"R reset   T start   V cockpit/chase   C/Z/X look back/left/right   Click mouse look   PgUp/PgDn Home/End seat   -/= FOV\n"
			"L lights   B high beam   , . indicators   / hazards   H horn   O P windows   U bonnet   J trunk\n"
			"F1 speedometer   F5 mini map   F2 fly camera   F3 gizmos   F4 mirror quality   M on-screen mirror   K hide steering wheel";
	set_text(text);
}

void DebugHud::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_car", "car"), &DebugHud::set_car);
	ClassDB::bind_method(D_METHOD("get_car"), &DebugHud::get_car);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "car", PROPERTY_HINT_NODE_TYPE, "CarController"), "set_car", "get_car");
}
