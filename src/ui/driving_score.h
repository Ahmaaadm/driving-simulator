#pragma once

#include <unordered_map>

#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/v_box_container.hpp>
#include <godot_cpp/templates/local_vector.hpp>

#include "core/node_ref.h"
#include "vehicle/car_controller.h"

// The driving score: points off for mistakes (a stall, a crash, grinding a gear, over-revving,
// harsh braking, speeding...), points for clean driving (every 500 m without a mistake, more
// the longer the streak, and smooth stops). Shown top right, next to the map, with each change
// popping up underneath. The best score on each map is saved.
class DrivingScore : public godot::Control {
	GDCLASS(DrivingScore, godot::Control)

public:
	void _ready() override;
	void _process(double p_delta) override;

	void set_car(CarController *p_car);
	CarController *get_car() const { return car_ref.get(); }
	void set_speed_limit(double p_kmh) { speed_limit = p_kmh; }
	double get_speed_limit() const { return speed_limit; }
	int get_score() const { return score; }
	int get_best() const { return best; }
	// Points up (+) or down (-), with the reason shown under the score.
	void add_points(int p_points, const godot::String &p_reason);

protected:
	static void _bind_methods();

private:
	enum Mistake {
		STALL,
		CRASH,
		GRIND,
		OVER_REV,
		HARSH_BRAKE,
		HARSH_CORNER,
		SPEEDING,
		HANDBRAKE,
		CLUTCH,
		LUGGING,
		OVERHEAT,
		FUEL,
		RED_LIGHT,
		MISTAKE_COUNT,
	};

	void _mistake(Mistake p_kind, int p_points, const godot::String &p_reason, double p_cooldown);
	void _reset_state(CarController *p_car);
	void _refresh();
	godot::String _best_key() const;

	NodeRef<CarController> car_ref;
	godot::ObjectID scored_car; // the car the score belongs to: a new car starts again at 0
	double speed_limit = 0.0; // km/h; 0 = none

	int score = 0;
	int best = 0;
	double cooldown[MISTAKE_COUNT] = {};

	// What the car was doing last frame.
	bool was_running = false;
	bool was_grinding = false;
	bool was_out_of_fuel = false;
	int impacts = 0;
	double last_speed = 0.0;
	godot::Vector3 last_position;
	double grace = 0.0; // s left in which nothing counts: the car settling after a spawn or a reset
	double accel = 0.0; // m/s², smoothed along the car
	// How long something has been going on.
	double rev_time = 0.0, slip_time = 0.0, judder_time = 0.0, speeding_time = 0.0, handbrake_time = 0.0;
	// Clean driving.
	double clean_distance = 0.0; // m since the last mistake or reward
	int streak = 0;
	double stop_from = 0.0; // the speed a stop began from (km/h), 0 when not stopping cleanly
	bool harsh_since_stop = false;
	std::unordered_map<uint64_t, double> stop_line_side; // traffic light -> where the car was against its stop line

	godot::Label *score_label = nullptr;
	godot::Label *best_label = nullptr;
	godot::VBoxContainer *feed = nullptr;
	struct Popup {
		godot::Label *label;
		double age;
	};
	godot::LocalVector<Popup> popups;
};
