#pragma once

#include <godot_cpp/classes/v_box_container.hpp>

// The key list ("what each key does"), built from the project's input map so it always shows
// the real bindings (keyboard, and the gamepad button where there is one), grouped: driving,
// gears and engine, lights, the car's body, views, radio, the game. Used by the start menu's
// Controls page and the pause menu's Controls page.
namespace controls_help {

void build(godot::VBoxContainer *p_list);
// The keyboard key(s) of an action as shown to the player ("W", "E · Q"...).
godot::String keys_for(const godot::String &p_actions);

} // namespace controls_help
