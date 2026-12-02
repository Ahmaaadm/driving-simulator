#pragma once

#include <godot_cpp/classes/canvas_layer.hpp>
#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/templates/local_vector.hpp>

class CarController;
class CarMirror;

// Lets the driver adjust the car's mirrors, as with a real mirror switch: F9 (mirror_adjust)
// picks the driver's door mirror, then the passenger's, then the rear-view mirror, then done.
// While one is picked, the mouse (or numpad 8 / 4 / 6 / 2) aims it, Backspace puts it back to
// the default. Each car's adjustments are kept in the settings. Added to every car by the Garage.
class MirrorAdjuster : public godot::Node {
	GDCLASS(MirrorAdjuster, godot::Node)

public:
	void _ready() override;
	void _process(double p_delta) override;
	void _input(const godot::Ref<godot::InputEvent> &p_event) override;

protected:
	static void _bind_methods() {}

private:
	void _collect();
	void _save();
	godot::String _label(CarMirror *p_mirror) const;

	CarController *car = nullptr;
	godot::LocalVector<CarMirror *> mirrors; // driver's door, passenger's door, rear-view
	int selected = -1; // -1 = not adjusting
	bool loaded = false;
	godot::CanvasLayer *layer = nullptr;
	godot::Label *hint = nullptr;
};
