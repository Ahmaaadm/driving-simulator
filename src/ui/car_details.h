#pragma once

#include <functional>
#include <vector>

#include <godot_cpp/classes/button.hpp>
#include <godot_cpp/classes/canvas_layer.hpp>
#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/h_slider.hpp>
#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/v_box_container.hpp>

#include "core/node_ref.h"

class CarController;
class Garage;

// The car details panel (F7, car_details action): a workshop view of the car, separate from
// the pause menu. It shows what the car is (engine, power, weight, drive, gearbox) and its
// condition live, and lets the player set it: engine oil level and age (top up, oil change),
// coolant, fuel, battery age and charge, tyre pressure and tread, engine and clutch wear, the
// load; with one-click jobs (fill up, charge, new tyres, repair everything). The game pauses
// while it is open. The condition is saved per car.
class CarDetails : public godot::CanvasLayer {
	GDCLASS(CarDetails, godot::CanvasLayer)

public:
	void _ready() override;
	void _process(double p_delta) override;
	void _unhandled_input(const godot::Ref<godot::InputEvent> &p_event) override;

	void open();
	void close();
	bool is_open() const;
	void set_garage(Garage *p_garage);

protected:
	static void _bind_methods();

private:
	struct Slider {
		godot::HSlider *slider = nullptr;
		godot::Label *value = nullptr;
		std::function<double(CarController *)> get;
		std::function<void(CarController *, double)> set;
		std::function<godot::String(CarController *, double)> text;
	};
	struct Readout {
		godot::Label *label = nullptr;
		std::function<godot::String(CarController *)> text;
	};

	void _build();
	CarController *_car() const;
	godot::VBoxContainer *_section(godot::VBoxContainer *p_column, const godot::String &p_title);
	void _slider(godot::VBoxContainer *p_list, const godot::String &p_label, double p_min, double p_max, double p_step,
			std::function<double(CarController *)> p_get, std::function<void(CarController *, double)> p_set,
			std::function<godot::String(CarController *, double)> p_text);
	void _readout(godot::VBoxContainer *p_list, std::function<godot::String(CarController *)> p_text);
	void _buttons(godot::VBoxContainer *p_list, const std::vector<std::pair<godot::String, std::function<void(CarController *)>>> &p_jobs);
	void _on_slider(double p_value, int p_index);
	void _on_button(int p_index);
	void _refresh_sliders();
	void _show_page(int p_index);

	godot::Control *root = nullptr;
	godot::Label *title = nullptr;
	godot::Label *specs = nullptr;
	godot::Label *page_title = nullptr;
	std::vector<godot::Control *> pages;
	std::vector<godot::Button *> tabs;
	godot::PackedStringArray page_names;
	std::vector<Slider> sliders;
	std::vector<Readout> readouts;
	std::vector<std::function<void(CarController *)>> jobs;
	NodeRef<Garage> garage_ref;
	bool refreshing = false;
	double refresh_timer = 0.0;
};
