#pragma once

#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/texture_rect.hpp>

#include "cockpit/car_mirror.h"
#include "core/node_ref.h"

// On-screen rear-view mirror for players using a narrow FOV, showing a CarMirror's image.
// Toggled with the virtual_mirror action (M) and remembered.
class VirtualMirror : public godot::TextureRect {
	GDCLASS(VirtualMirror, godot::TextureRect)

public:
	void _ready() override;
	void _unhandled_input(const godot::Ref<godot::InputEvent> &p_event) override;

	void set_mirror(CarMirror *p_mirror) { mirror_ref.set(p_mirror); }
	CarMirror *get_mirror() const { return mirror_ref.get(); }

protected:
	static void _bind_methods();

private:
	void _set_shown(bool p_shown);

	NodeRef<CarMirror> mirror_ref;
};
