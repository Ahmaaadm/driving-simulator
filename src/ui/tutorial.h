#pragma once

#include <godot_cpp/classes/button.hpp>
#include <godot_cpp/classes/canvas_layer.hpp>
#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/marker3d.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/panel_container.hpp>
#include <godot_cpp/classes/progress_bar.hpp>

class CarController;

// The tutorial (tutorial.tscn), in the Land Cruiser: step by step through the car's controls,
// the view gliding to each part it talks about (the wheel, the cluster, the selector, the
// pedals, a mirror, the screen). Most steps wait for you to do the thing (turn the key,
// start the engine, select D, drive, steer, brake, indicate, lights, wipers, mirrors, reverse
// with the camera, park, radio, views) and move on by themselves; Enter skips a step,
// Backspace ends the tutorial. After it, M starts an optional second course in the AE92: the
// manual gearbox (clutch, H-pattern gears, moving off, changing up, stopping, neutral, reverse). Finishing (or ending) it marks it done in the settings; the
// start menu insists on it once, the first time the game is played.
class Tutorial : public godot::Node {
	GDCLASS(Tutorial, godot::Node)

public:
	void _ready() override;
	void _process(double p_delta) override;
	void _unhandled_input(const godot::Ref<godot::InputEvent> &p_event) override;

	void set_garage(const godot::NodePath &p_value) { garage = p_value; }
	godot::NodePath get_garage() const { return garage; }

	void start(); // the automatic course (Land Cruiser)
	void start_manual(); // the optional manual gearbox course (AE92)
	void next_step();
	void finish(bool p_drive_on);
	int get_step() const { return step; }
	int get_step_count() const;

	static bool is_done();

protected:
	static void _bind_methods();

private:
	void _build_ui();
	void _begin(bool p_manual);
	void _show_step();
	bool _step_done(double p_delta);
	void _focus_on(const godot::String &p_part);
	CarController *_car() const;

	godot::NodePath garage;
	int step = -1;
	bool manual = false;
	double step_time = 0.0;
	double done_time = -1.0; // s since this step's task was done (then it moves on)
	double counter = 0.0; // a step's own measure (e.g. seconds of steering)
	// The seat step: what the player has adjusted so far, from where it started.
	bool seat_height_done = false;
	bool seat_fov_done = false;
	godot::Vector3 seat_start;
	double seat_start_fov = -1.0;
	void _update_seat();

	godot::CanvasLayer *layer = nullptr;
	godot::Label *counter_label = nullptr;
	godot::Label *title = nullptr;
	godot::Label *body = nullptr;
	godot::Label *task = nullptr;
	godot::Label *footer = nullptr;
	godot::ProgressBar *progress = nullptr;
};
