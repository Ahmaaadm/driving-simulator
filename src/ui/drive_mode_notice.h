#pragma once

#include <godot_cpp/classes/canvas_layer.hpp>
#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/panel_container.hpp>

#include "core/node_ref.h"

class CarController;

// A banner at the start of every drive: how this car's gearbox is set up (automatic, or the
// manual with E / Q and your clutch or the automatic one) and its keys. Alt (drive_mode) steps
// through the three, stopped or nearly. Saved like the menu's setting. Cars only
// ever sold with one gearbox say so. Added to every car by the Garage (not in the tutorial,
// which sets its own).
class DriveModeNotice : public godot::CanvasLayer {
	GDCLASS(DriveModeNotice, godot::CanvasLayer)

public:
	void _ready() override;
	void _process(double p_delta) override;
	void _unhandled_input(const godot::Ref<godot::InputEvent> &p_event) override;

	void show_notice(const godot::String &p_extra = godot::String());

protected:
	static void _bind_methods();

private:
	void _cycle();
	int _state() const; // 0 automatic, 1 manual with your clutch, 2 manual with the automatic clutch

	NodeRef<CarController> car_ref;
	godot::PanelContainer *card = nullptr;
	godot::Label *title = nullptr;
	godot::Label *body = nullptr;
	double clock = 1000.0; // hidden until shown
	bool enabled = true;
};
