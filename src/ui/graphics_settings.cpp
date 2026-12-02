#include "ui/graphics_settings.h"

#include <godot_cpp/classes/directional_light3d.hpp>
#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/environment.hpp>
#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/classes/h_box_container.hpp>
#include <godot_cpp/classes/panel_container.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/classes/world_environment.hpp>

#include "cockpit/car_mirror.h"
#include "core/settings.h"
#include "ui/menu_style.h"

using namespace godot;

namespace graphics {
namespace {

// Defaults = the High preset.
struct Values {
	int scale; // % of the window's resolution rendered in 3D
	int upscaler; // 0 bilinear, 1 FSR 1, 2 FSR 2
	int antialiasing; // 0 off, 1 FXAA, 2 MSAA 2x, 3 MSAA 4x, 4 TAA
	int shadows; // 0 off, 1 low, 2 medium, 3 high, 4 ultra
	bool ambient_occlusion;
	bool indirect_light;
	int mirrors; // 0 off, 1 low, 2 high
};
const Values PRESETS[4] = {
	{ 67, 1, 1, 1, false, false, 1 }, // low: an older laptop
	{ 85, 1, 2, 2, true, false, 1 }, // medium
	{ 100, 0, 2, 3, true, true, 2 }, // high (the game's own look)
	{ 100, 0, 3, 4, true, true, 2 }, // ultra
};

Variant default_of(const String &p_key) {
	const Values &v = PRESETS[PRESET_HIGH];
	if (p_key == "preset") {
		return int(PRESET_HIGH);
	} else if (p_key == "window_mode") {
		return 1; // full screen
	} else if (p_key == "vsync") {
		return true;
	} else if (p_key == "fps_limit") {
		return 0;
	} else if (p_key == "scale") {
		return v.scale;
	} else if (p_key == "upscaler") {
		return v.upscaler;
	} else if (p_key == "antialiasing") {
		return v.antialiasing;
	} else if (p_key == "shadows") {
		return v.shadows;
	} else if (p_key == "ambient_occlusion") {
		return v.ambient_occlusion;
	} else if (p_key == "indirect_light") {
		return v.indirect_light;
	} else if (p_key == "mirror_quality") {
		return v.mirrors;
	}
	return Variant();
}

const int FPS_LIMITS[6] = { 0, 30, 60, 120, 144, 165 };

} // namespace

Variant get(const String &p_key) {
	return settings::load("graphics", p_key, default_of(p_key));
}

void set(const String &p_key, const Variant &p_value) {
	settings::save("graphics", p_key, p_value);
}

void apply_preset(int p_preset) {
	set("preset", p_preset);
	if (p_preset < 0 || p_preset >= PRESET_CUSTOM) {
		return;
	}
	const Values &v = PRESETS[p_preset];
	set("scale", v.scale);
	set("upscaler", v.upscaler);
	set("antialiasing", v.antialiasing);
	set("shadows", v.shadows);
	set("ambient_occlusion", v.ambient_occlusion);
	set("indirect_light", v.indirect_light);
	set("mirror_quality", v.mirrors);
}

void apply_global(Node *p_node) {
	if (!p_node || !p_node->is_inside_tree()) {
		return;
	}
	DisplayServer *display = DisplayServer::get_singleton();
	if (display->get_name() != "headless") {
		static const DisplayServer::WindowMode modes[3] = { DisplayServer::WINDOW_MODE_WINDOWED, DisplayServer::WINDOW_MODE_FULLSCREEN, DisplayServer::WINDOW_MODE_EXCLUSIVE_FULLSCREEN };
		const DisplayServer::WindowMode mode = modes[CLAMP(int(get("window_mode")), 0, 2)];
		if (display->window_get_mode() != mode && !(mode == DisplayServer::WINDOW_MODE_WINDOWED && display->window_get_mode() == DisplayServer::WINDOW_MODE_MAXIMIZED)) {
			display->window_set_mode(mode);
		}
		display->window_set_vsync_mode(bool(get("vsync")) ? DisplayServer::VSYNC_ENABLED : DisplayServer::VSYNC_DISABLED);
	}
	Engine::get_singleton()->set_max_fps(FPS_LIMITS[CLAMP(int(get("fps_limit")), 0, 5)]);

	Viewport *root = p_node->get_tree()->get_root();
	const double scale = CLAMP(int(get("scale")), 50, 100) / 100.0;
	static const Viewport::Scaling3DMode upscalers[3] = { Viewport::SCALING_3D_MODE_BILINEAR, Viewport::SCALING_3D_MODE_FSR, Viewport::SCALING_3D_MODE_FSR2 };
	root->set_scaling_3d_mode(scale >= 0.999 ? Viewport::SCALING_3D_MODE_BILINEAR : upscalers[CLAMP(int(get("upscaler")), 0, 2)]);
	root->set_scaling_3d_scale(scale);
	const int aa = CLAMP(int(get("antialiasing")), 0, 4);
	root->set_screen_space_aa(aa == 1 ? Viewport::SCREEN_SPACE_AA_FXAA : Viewport::SCREEN_SPACE_AA_DISABLED);
	root->set_msaa_3d(aa == 2 ? Viewport::MSAA_2X : (aa == 3 ? Viewport::MSAA_4X : Viewport::MSAA_DISABLED));
	root->set_use_taa(aa == 4);

	const int shadows = CLAMP(int(get("shadows")), 0, 4);
	static const int atlas[5] = { 1024, 2048, 4096, 4096, 8192 };
	static const RenderingServer::ShadowQuality filters[5] = { RenderingServer::SHADOW_QUALITY_HARD, RenderingServer::SHADOW_QUALITY_HARD, RenderingServer::SHADOW_QUALITY_SOFT_LOW,
		RenderingServer::SHADOW_QUALITY_SOFT_MEDIUM, RenderingServer::SHADOW_QUALITY_SOFT_HIGH };
	RenderingServer *rs = RenderingServer::get_singleton();
	rs->directional_shadow_atlas_set_size(atlas[shadows], true);
	rs->directional_soft_shadow_filter_set_quality(filters[shadows]);
	rs->positional_soft_shadow_filter_set_quality(filters[shadows]);
	root->set_positional_shadow_atlas_size(shadows <= 1 ? 2048 : 4096);
}

void apply_node(Node *p_node) {
	if (DirectionalLight3D *sun = Object::cast_to<DirectionalLight3D>(p_node)) {
		// Only lights the map gave shadows keep them (and only if shadows are on).
		if (!sun->has_meta("graphics_shadow")) {
			sun->set_meta("graphics_shadow", sun->has_shadow());
		}
		const int shadows = int(get("shadows"));
		sun->set_shadow(bool(sun->get_meta("graphics_shadow")) && shadows > 0);
		static const int splits[5] = { 1, 2, 4, 4, 4 };
		sun->set_shadow_mode(splits[CLAMP(shadows, 0, 4)] == 1 ? DirectionalLight3D::SHADOW_ORTHOGONAL : (splits[CLAMP(shadows, 0, 4)] == 2 ? DirectionalLight3D::SHADOW_PARALLEL_2_SPLITS : DirectionalLight3D::SHADOW_PARALLEL_4_SPLITS));
	} else if (WorldEnvironment *world = Object::cast_to<WorldEnvironment>(p_node)) {
		Ref<Environment> environment = world->get_environment();
		if (environment.is_valid()) {
			// Effects the map uses can be turned off; ones it doesn't stay off.
			if (!environment->has_meta("graphics_ssao")) {
				environment->set_meta("graphics_ssao", environment->is_ssao_enabled());
				environment->set_meta("graphics_ssil", environment->is_ssil_enabled());
			}
			environment->set_ssao_enabled(bool(environment->get_meta("graphics_ssao")) && bool(get("ambient_occlusion")));
			environment->set_ssil_enabled(bool(environment->get_meta("graphics_ssil")) && bool(get("indirect_light")));
		}
	} else if (CarMirror *mirror = Object::cast_to<CarMirror>(p_node)) {
		mirror->set_quality(CarMirror::Quality(CLAMP(int(get("mirror_quality")), 0, 2)));
	}
}

void apply_all(Node *p_node) {
	apply_global(p_node);
	if (!p_node || !p_node->is_inside_tree()) {
		return;
	}
	Node *root = p_node->get_tree()->get_root();
	for (const char *type : { "DirectionalLight3D", "WorldEnvironment", "CarMirror" }) {
		const TypedArray<Node> found = root->find_children("*", type, true, false);
		for (int i = 0; i < found.size(); i++) {
			apply_node(Object::cast_to<Node>(found[i]));
		}
	}
}

} // namespace graphics

// --- The autoload -----------------------------------------------------------------------------

void GraphicsSettings::_ready() {
	set_process_mode(PROCESS_MODE_ALWAYS);
	graphics::apply_all(this);
	get_tree()->connect("node_added", callable_mp(this, &GraphicsSettings::_on_node_added));
}

void GraphicsSettings::_unhandled_input(const Ref<InputEvent> &p_event) {
	// F11: full screen <-> window, anywhere in the game.
	const Ref<InputEventKey> key = p_event;
	if (key.is_valid() && key->is_pressed() && !key->is_echo() && key->get_keycode() == KEY_F11) {
		graphics::set("window_mode", int(graphics::get("window_mode")) == 0 ? 1 : 0);
		graphics::apply_global(this);
		get_viewport()->set_input_as_handled();
	}
}

void GraphicsSettings::_on_node_added(Node *p_node) {
	if (Object::cast_to<DirectionalLight3D>(p_node) || Object::cast_to<WorldEnvironment>(p_node)) {
		call_deferred("_apply_deferred", p_node); // once its own properties are set
	}
	// Mirrors read the setting themselves when they set up.
}

void GraphicsSettings::_apply_deferred(Node *p_node) {
	if (p_node && p_node->is_inside_tree()) {
		graphics::apply_node(p_node);
	}
}

void GraphicsSettings::_bind_methods() {
	ClassDB::bind_method(D_METHOD("_apply_deferred", "node"), &GraphicsSettings::_apply_deferred);
}

// --- The settings page ------------------------------------------------------------------------

void GraphicsPage::_heading(const String &p_text) {
	if (get_child_count() > 0) {
		Control *gap = memnew(Control);
		gap->set_custom_minimum_size(Vector2(0, 6));
		add_child(gap);
	}
	Label *label = memnew(Label);
	label->set_text(p_text.to_upper());
	label->add_theme_font_size_override("font_size", 13);
	label->add_theme_color_override("font_color", MENU_ACCENT);
	add_child(label);
}

static HBoxContainer *graphics_row(VBoxContainer *p_list, const String &p_label) {
	PanelContainer *card = memnew(PanelContainer);
	card->add_theme_stylebox_override("panel", flat(Color(1, 1, 1, 0.035), 8, 7));
	p_list->add_child(card);
	HBoxContainer *row = memnew(HBoxContainer);
	row->add_theme_constant_override("separation", 12);
	card->add_child(row);
	Label *label = memnew(Label);
	label->set_text(p_label);
	label->set_custom_minimum_size(Vector2(230, 0));
	label->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
	row->add_child(label);
	return row;
}

void GraphicsPage::_option(const String &p_label, const PackedStringArray &p_items, const String &p_key) {
	OptionButton *option = memnew(OptionButton);
	for (const String &item : p_items) {
		option->add_item(item);
	}
	option->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	option->set_clip_text(true);
	option->connect("item_selected", callable_mp(this, &GraphicsPage::_on_option).bind(p_key));
	graphics_row(this, p_label)->add_child(option);
	controls.insert(p_key, option);
}

void GraphicsPage::_toggle(const String &p_label, const String &p_key) {
	CheckButton *toggle = memnew(CheckButton);
	toggle->set_h_size_flags(Control::SIZE_EXPAND | Control::SIZE_SHRINK_END);
	toggle->connect("toggled", callable_mp(this, &GraphicsPage::_on_toggle).bind(p_key));
	graphics_row(this, p_label)->add_child(toggle);
	controls.insert(p_key, toggle);
}

void GraphicsPage::_slider(const String &p_label, double p_min, double p_max, double p_step, const String &p_key) {
	HBoxContainer *row = graphics_row(this, p_label);
	HSlider *slider = memnew(HSlider);
	slider->set_min(p_min);
	slider->set_max(p_max);
	slider->set_step(p_step);
	slider->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	slider->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
	slider->connect("value_changed", callable_mp(this, &GraphicsPage::_on_slider).bind(p_key));
	row->add_child(slider);
	Label *value = memnew(Label);
	value->set_custom_minimum_size(Vector2(64, 0));
	value->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	value->add_theme_color_override("font_color", MENU_ACCENT);
	row->add_child(value);
	controls.insert(p_key, slider);
	values.insert(p_key, value);
}

void GraphicsPage::_ready() {
	add_theme_constant_override("separation", 5);
	_option("Quality preset", PackedStringArray({ "Low", "Medium", "High", "Ultra", "Custom" }), "preset");
	_heading("Display");
	_option("Window", PackedStringArray({ "Windowed", "Fullscreen", "Exclusive fullscreen" }), "window_mode");
	_toggle("V-sync", "vsync");
	_option("Frame rate limit", PackedStringArray({ "Unlimited", "30", "60", "120", "144", "165" }), "fps_limit");
	_heading("Rendering");
	_slider("Render scale", 50, 100, 1, "scale");
	_option("Upscaler (below 100 %)", PackedStringArray({ "Bilinear", "AMD FSR 1", "AMD FSR 2" }), "upscaler");
	_option("Anti-aliasing", PackedStringArray({ "Off", "FXAA (fast)", "MSAA 2x", "MSAA 4x", "TAA" }), "antialiasing");
	_option("Shadows", PackedStringArray({ "Off", "Low", "Medium", "High", "Ultra" }), "shadows");
	_toggle("Ambient occlusion", "ambient_occlusion");
	_toggle("Indirect light", "indirect_light");
	_option("Mirrors (F4)", PackedStringArray({ "Off", "Low", "High" }), "mirror_quality");
	refresh();
}

void GraphicsPage::refresh() {
	refreshing = true;
	for (const KeyValue<String, Control *> &entry : controls) {
		const Variant value = graphics::get(entry.key);
		if (OptionButton *option = Object::cast_to<OptionButton>(entry.value)) {
			option->select(int(value));
		} else if (CheckButton *toggle = Object::cast_to<CheckButton>(entry.value)) {
			toggle->set_pressed_no_signal(bool(value));
		} else if (HSlider *slider = Object::cast_to<HSlider>(entry.value)) {
			slider->set_value_no_signal(double(value));
			values[entry.key]->set_text(vformat("%d %%", int(value)));
		}
	}
	refreshing = false;
}

void GraphicsPage::_changed(const String &p_key, const Variant &p_value) {
	if (refreshing) {
		return;
	}
	if (p_key == "preset") {
		graphics::apply_preset(int(p_value));
	} else {
		graphics::set(p_key, p_value);
		static const char *preset_keys[] = { "scale", "upscaler", "antialiasing", "shadows", "ambient_occlusion", "indirect_light", "mirror_quality" };
		for (const char *key : preset_keys) {
			if (p_key == key) {
				graphics::set("preset", int(graphics::PRESET_CUSTOM));
			}
		}
	}
	graphics::apply_all(this);
	refresh();
}

void GraphicsPage::_on_option(int p_index, const String &p_key) {
	_changed(p_key, p_index);
}

void GraphicsPage::_on_toggle(bool p_on, const String &p_key) {
	_changed(p_key, p_on);
}

void GraphicsPage::_on_slider(double p_value, const String &p_key) {
	values[p_key]->set_text(vformat("%d %%", int(p_value)));
	_changed(p_key, int(p_value));
}

void GraphicsPage::_bind_methods() {
	ClassDB::bind_method(D_METHOD("refresh"), &GraphicsPage::refresh);
}
