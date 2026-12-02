#pragma once

#include <godot_cpp/classes/canvas_layer.hpp>
#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/panel_container.hpp>

class CarController;

// A small card in the top right corner when you get into a car: how to work this car (its
// gearbox, windows, doors, lights, radio, mirrors...) and what is special about it (parking
// sensors, a rear camera, a dipping mirror, air brakes...), using your actual keys. It shows
// a few tips at a time, turning over every few seconds, then fades away; F8 (car_tips) brings
// it back. Added to every car by the Garage.
class CarTips : public godot::CanvasLayer {
	GDCLASS(CarTips, godot::CanvasLayer)

public:
	void _ready() override;
	void _process(double p_delta) override;
	void _unhandled_input(const godot::Ref<godot::InputEvent> &p_event) override;

	void set_car_name(const godot::String &p_value) { car_name = p_value; }
	void show_tips();

protected:
	static void _bind_methods();

private:
	void _build_tips();

	CarController *car = nullptr;
	godot::String car_name;
	godot::PackedStringArray tips;
	int page = 0;
	double clock = 0.0;
	bool showing = false;
	godot::PanelContainer *card = nullptr;
	godot::Label *title = nullptr;
	godot::Label *body = nullptr;
	godot::Label *footer = nullptr;
};
