#include "ui/virtual_mirror.h"

#include "cockpit/car_mirror.h"
#include "core/settings.h"

using namespace godot;

void VirtualMirror::_ready() {
	CarMirror *mirror = mirror_ref.get();
	ERR_FAIL_NULL_MSG(mirror, "VirtualMirror needs a CarMirror to show.");
	set_expand_mode(EXPAND_IGNORE_SIZE);
	set_stretch_mode(STRETCH_SCALE);
	set_flip_h(true); // a mirror shows the scene reversed
	// Wait a frame so the mirror has created its viewport.
	call_deferred("_set_shown", bool(settings::load("hud", "virtual_mirror", false)));
}

void VirtualMirror::_unhandled_input(const Ref<InputEvent> &p_event) {
	if (p_event->is_action_pressed("virtual_mirror")) {
		_set_shown(!is_visible());
		settings::save("hud", "virtual_mirror", is_visible());
	}
}

void VirtualMirror::_set_shown(bool p_shown) {
	CarMirror *mirror = mirror_ref.get();
	set_visible(p_shown);
	if (mirror) {
		set_texture(mirror->get_texture());
		mirror->set_always_render(p_shown);
	}
}

void VirtualMirror::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_mirror", "mirror"), &VirtualMirror::set_mirror);
	ClassDB::bind_method(D_METHOD("get_mirror"), &VirtualMirror::get_mirror);
	ClassDB::bind_method(D_METHOD("_set_shown", "shown"), &VirtualMirror::_set_shown);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "mirror", PROPERTY_HINT_NODE_TYPE, "CarMirror"), "set_mirror", "get_mirror");
}
