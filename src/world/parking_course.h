#pragma once

#include <vector>

#include <godot_cpp/classes/area3d.hpp>
#include <godot_cpp/classes/button.hpp>
#include <godot_cpp/classes/canvas_layer.hpp>
#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/panel_container.hpp>
#include <godot_cpp/classes/rigid_body3d.hpp>
#include <godot_cpp/classes/static_body3d.hpp>

#include "core/node_ref.h"

class CarController;
class Garage;

// A parking course: a car park, a street and a garage where you park the car you are driving,
// one level at a time, judged the way a driving examiner would.
//   Levels: forward bay, reverse bay, angled bay, parallel parking, reversing into a garage,
//   an underground car park between pillars, and tight parallel parking. Bays are real sizes
//   (2.5 x 5 m), widened only when the car could not physically fit.
//   Rules: touch a parked car, a wall or a pillar and the level is failed (as in a test).
//   Knocked cones and wheels up on the kerb are faults. Finished = the whole car inside the
//   marked space, straight (within 6 degrees), facing the right way, stopped, and secured
//   (handbrake on, or P). Then the result: stars for direction changes ("moves"), how
//   straight and centred (or how close to the kerb) it is, the time and any faults. The best
//   stars per level are kept.
// The level is rebuilt round the car's size when you change cars. The menu's Parking page
// picks a level; after a result, Enter = next level, Backspace = try again.
class ParkingCourse : public godot::Node3D {
	GDCLASS(ParkingCourse, godot::Node3D)

public:
	void _enter_tree() override;
	void _ready() override;
	void _physics_process(double p_delta) override;
	void _unhandled_input(const godot::Ref<godot::InputEvent> &p_event) override;

	void set_garage(const godot::NodePath &p_value) { garage = p_value; }
	godot::NodePath get_garage() const { return garage; }

	int get_level_count() const;
	godot::String get_level_name(int p_index) const;
	godot::String get_level_story(int p_index) const;
	int get_best_stars(int p_index) const;
	int get_level() const { return level; }
	void start_level(int p_index);
	void retry() { start_level(level); }
	void next_level() { start_level((level + 1) % get_level_count()); }
	// Tests: where a perfectly parked car's origin would be (centred, facing the right way), and
	// the outcome so far (0 driving, 1 parked, 2 failed) with its stars.
	godot::Transform3D get_ideal_transform() const;
	int get_state() const { return state; }
	int get_result_stars() const { return result_stars; }

protected:
	static void _bind_methods();

private:
	enum Kind {
		BAY_FORWARD,
		BAY_REVERSE,
		ANGLED,
		PARALLEL,
		GARAGE,
		UNDERGROUND,
		PARALLEL_TIGHT,
	};
	enum State {
		STATE_DRIVING,
		STATE_DONE,
		STATE_FAILED,
	};

	void _build_ground();
	void _build_hud();
	void _clear_level();
	void _build_level(Kind p_kind);
	void _bays(int p_from, int p_to, const godot::Transform3D &p_row, double p_width, double p_length, double p_spacing, int p_target, bool p_occupied_neighbours, unsigned p_seed);
	godot::StaticBody3D *_car_at(const godot::Transform3D &p_at, unsigned p_seed);
	godot::StaticBody3D *_solid(const godot::Vector3 &p_size, const godot::Transform3D &p_at, const godot::String &p_what, bool p_fail = true);
	void _paint(const godot::Vector3 &p_from, const godot::Vector3 &p_to, double p_width, bool p_target = false);
	void _watch(godot::StaticBody3D *p_body, const godot::String &p_what);
	void _on_touch(godot::Node3D *p_body, const godot::String &p_what);
	void _measure_car();
	void _evaluate(double p_delta);
	void _finish(bool p_success, const godot::String &p_reason);
	void _show_result();
	void _on_retry() { retry(); }
	void _on_next() { next_level(); }
	void _on_levels();
	CarController *_car() const;

	godot::NodePath garage;
	godot::Node3D *level_root = nullptr;
	int level = 0;
	godot::ObjectID car_id;

	// The space to park in.
	godot::Transform3D target; // +Z along the space
	godot::Vector2 target_half; // across, along
	int facing = 1; // +1: the car must face the target's +Z, -1: its -Z (reversed in)
	bool parallel = false;
	godot::Vector3 kerb_point, kerb_normal; // parallel: the kerb's face, normal toward the road
	godot::StaticBody3D *kerb_body = nullptr;
	int allowed_moves = 2;
	double par_time = 60.0;
	godot::Vector3 car_low, car_high; // the car's footprint, car space

	struct Cone {
		godot::RigidBody3D *body;
		godot::Vector3 home;
		bool knocked;
	};
	std::vector<Cone> cones;

	// The attempt.
	State state = STATE_DRIVING;
	double clock = 0.0;
	bool started = false;
	int moves = 0;
	int last_direction = 0;
	int faults = 0;
	bool wheel_on_kerb[8] = {};
	double settled = 0.0;
	double result_angle = 0.0, result_offset = 0.0;
	int result_stars = 0;
	godot::String status;
	godot::String fail_reason;

	// On screen.
	godot::CanvasLayer *hud = nullptr;
	godot::Label *title_label = nullptr;
	godot::Label *goal_label = nullptr;
	godot::Label *stats_label = nullptr;
	godot::Label *status_label = nullptr;
	godot::PanelContainer *result_panel = nullptr;
	godot::Label *result_title = nullptr;
	godot::Label *result_stars_label = nullptr;
	godot::Label *result_text = nullptr;
	godot::Button *next_button = nullptr;
};
