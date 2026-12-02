#pragma once

#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/fast_noise_lite.hpp>
#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/templates/local_vector.hpp>

#include "core/node_ref.h"
#include "vehicle/car_controller.h"

// Driver's-eye camera (Phase 4). Not parented to the car: every frame it is placed at the
// car's head anchor (DriverHead) from the car's interpolated transform, then adds
//   - head movement: the head acts like a mass on a spring, pushed by the car's acceleration
//     (back when accelerating, forward when braking, outward in turns) with a slight nod,
//   - horizon levelling against body roll, like real eyes do,
//   - road vibration growing with speed, kicks over bumps and on impacts,
//   - look-to-apex (view turns slightly toward the steering), mouse free look, and
//     look left / right / back,
//   - FOV and seat position, adjustable in game and saved per car.
// change_view (V) switches to and from `alternate_camera` (the chase camera).
class FPVCamera : public godot::Camera3D {
	GDCLASS(FPVCamera, godot::Camera3D)

public:
	void _ready() override;
	void _process(double p_delta) override;
	// Ease the view onto a cockpit part (the radio): from the head to just in front of `p_target`'s
	// -Z face, looking at it. nullptr eases back.
	void set_focus(godot::Node3D *p_target);
	// Turn the view (from the seat) to a point in car space and zoom to this field of view,
	// easing there and back (the tutorial points things out with it).
	void look_at_car_point(const godot::Vector3 &p_point, double p_fov);
	void clear_look();
	bool is_focused() const { return focus_ref.get() != nullptr; }
	void _physics_process(double p_delta) override;
	void _unhandled_input(const godot::Ref<godot::InputEvent> &p_event) override;

	void set_car(CarController *p_car); // also loads that car's saved seat position
	CarController *get_car() const { return car_ref.get(); }
	void set_head(godot::Node3D *p_head) { head_ref.set(p_head); }
	godot::Node3D *get_head() const { return head_ref.get(); }
	void set_alternate_camera(godot::Camera3D *p_camera) { alternate_camera_ref.set(p_camera); }
	godot::Camera3D *get_alternate_camera() const { return alternate_camera_ref.get(); }

	// Saves FOV, head movement, shake, look-to-apex and the seat position (the menu calls this).
	void save_settings() const { _save_settings(); }
	void set_base_fov(double p_value);
	double get_base_fov() const { return base_fov; }
	void set_seat_offset(const godot::Vector3 &p_value);
	godot::Vector3 get_seat_offset() const { return seat_offset; }
	// The eye in car space without the shake: mirrors reflect from here, so the image holds
	// still in the glass the way a driver's eyes steady it.
	godot::Vector3 get_steady_eye() const { return steady_eye; }
	bool has_steady_eye() const { return steady_eye_valid; }
	void set_head_movement(double p_value) { head_movement = p_value; }
	double get_head_movement() const { return head_movement; }
	void set_camera_shake(double p_value) { camera_shake = p_value; }
	double get_camera_shake() const { return camera_shake; }
	void set_horizon_level(double p_value) { horizon_level = p_value; }
	double get_horizon_level() const { return horizon_level; }
	void set_look_to_apex(double p_value) { look_to_apex = p_value; }
	double get_look_to_apex() const { return look_to_apex; }
	void set_speed_fov_boost(double p_value) { speed_fov_boost = p_value; }
	double get_speed_fov_boost() const { return speed_fov_boost; }

protected:
	static void _bind_methods();

private:
	void _update_head_offset(double p_delta);
	godot::Vector3 _shake(double p_delta);
	void _update_look(double p_delta);
	void _load_settings();
	void _save_settings() const;
	godot::String _settings_section() const;

	NodeRef<CarController> car_ref;
	NodeRef<godot::Node3D> head_ref;
	NodeRef<godot::Camera3D> alternate_camera_ref;

	// Player settings (0..1 sliders are "intensity", 0.5 = the doc's recommended default).
	double base_fov = 100.0; // vertical degrees (the widest: it shows the mirrors and the road together)
	godot::Vector3 seat_offset; // m, ±0.1 on each axis, car space (+X left, +Y up, +Z forward)
	double head_movement = 0.5;
	double camera_shake = 0.5;
	double horizon_level = 0.3; // 0 = horizon rolls with the car, 1 = always level
	double look_to_apex = 10.0; // degrees at full steering
	double speed_fov_boost = 4.0; // extra degrees at 200 km/h, 0 = off

	// Head movement at 100% intensity.
	double metres_per_acceleration = 0.008; // m per m/s²
	double max_offset = 0.05; // m
	double head_smooth_time = 0.12; // s
	double nod_per_g = 2.0; // degrees of pitch per g of braking/acceleration

	godot::Vector3 _default_seat() const;
	godot::Vector3 head_offset; // car space
	godot::Vector3 steady_eye; // car space
	bool steady_eye_valid = false;
	godot::Vector3 head_velocity; // for the spring-damper
	double nod = 0.0; // degrees

	// Shake.
	godot::Ref<godot::FastNoiseLite> noise;
	double noise_time = 0.0;
	double engine_time = 0.0;
	NodeRef<godot::Node3D> focus_ref;
	godot::Transform3D focus_last; // where the focus was, to ease back from
	double focus_amount = 0.0;
	godot::Vector3 look_point;
	double look_fov = 40.0;
	bool has_look = false;
	double look_amount = 0.0;
	double bump_energy = 0.0;
	godot::Vector3 last_velocity;
	godot::LocalVector<double> last_compression;

	// Look: total yaw/pitch offsets in degrees.
	double apex_yaw = 0.0;
	double mouse_yaw = 0.0;
	double mouse_pitch = 0.0;
	double glance_yaw = 0.0; // look left / right / back
	double reverse_yaw = 0.0; // turned round while reversing
	bool rear_camera_car = false; // the car has a rear camera screen: no need to turn round
	double idle_time = 0.0;
};
