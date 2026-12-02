#pragma once

#include <godot_cpp/classes/check_button.hpp>
#include <godot_cpp/classes/h_slider.hpp>
#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/option_button.hpp>
#include <godot_cpp/classes/v_box_container.hpp>
#include <godot_cpp/templates/hash_map.hpp>

// Graphics settings, saved in the settings file ("graphics" section) and applied everywhere:
//   window mode, v-sync, frame-rate cap; render scale with its upscaler (bilinear / FSR 1 /
//   FSR 2); anti-aliasing (off, FXAA, MSAA 2x / 4x, TAA); sun shadows (off .. ultra: atlas size
//   and soft filtering); ambient occlusion and indirect light (screen space, where the map
//   uses them); mirror quality. A preset (Low / Medium / High / Ultra) sets them all; changing
//   one makes it Custom.
namespace graphics {

enum Preset {
	PRESET_LOW,
	PRESET_MEDIUM,
	PRESET_HIGH,
	PRESET_ULTRA,
	PRESET_CUSTOM,
};

// One setting: its key, label, choices (empty = a 0..100 slider or an on/off), default.
godot::Variant get(const godot::String &p_key);
void set(const godot::String &p_key, const godot::Variant &p_value); // saves; not applied
void apply_preset(int p_preset); // saves every value of the preset
// Window, frame rate, the main viewport and the shadow atlas.
void apply_global(godot::Node *p_any_node_in_tree);
// One node of a scene: a WorldEnvironment, a DirectionalLight3D or a CarMirror.
void apply_node(godot::Node *p_node);
// Everything: global plus every node of the current scene.
void apply_all(godot::Node *p_any_node_in_tree);

} // namespace graphics

// The autoload that applies the graphics settings at start-up and to every scene as it loads
// (lights, environments and mirrors are adjusted as they enter the tree).
class GraphicsSettings : public godot::Node {
	GDCLASS(GraphicsSettings, godot::Node)

public:
	void _ready() override;
	void _unhandled_input(const godot::Ref<godot::InputEvent> &p_event) override;

protected:
	static void _bind_methods();

private:
	void _on_node_added(godot::Node *p_node);
	void _apply_deferred(godot::Node *p_node);
};

// The Graphics settings page (in the pause menu and the start menu): one row per setting,
// applied at once.
class GraphicsPage : public godot::VBoxContainer {
	GDCLASS(GraphicsPage, godot::VBoxContainer)

public:
	void _ready() override;
	void refresh();

protected:
	static void _bind_methods();

private:
	void _option(const godot::String &p_label, const godot::PackedStringArray &p_items, const godot::String &p_key);
	void _toggle(const godot::String &p_label, const godot::String &p_key);
	void _slider(const godot::String &p_label, double p_min, double p_max, double p_step, const godot::String &p_key);
	void _heading(const godot::String &p_text);
	void _on_option(int p_index, const godot::String &p_key);
	void _on_toggle(bool p_on, const godot::String &p_key);
	void _on_slider(double p_value, const godot::String &p_key);
	void _changed(const godot::String &p_key, const godot::Variant &p_value);

	godot::HashMap<godot::String, godot::Control *> controls;
	godot::HashMap<godot::String, godot::Label *> values;
	bool refreshing = false;
};
