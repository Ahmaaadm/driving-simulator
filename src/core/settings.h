#pragma once

#include <godot_cpp/variant/variant.hpp>

// Player settings stored in user://settings.cfg (sections and keys like an INI file).
namespace settings {

godot::Variant load(const godot::String &p_section, const godot::String &p_key, const godot::Variant &p_default);
void save(const godot::String &p_section, const godot::String &p_key, const godot::Variant &p_value);

} // namespace settings
