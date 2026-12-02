#pragma once

#include <godot_cpp/classes/style_box_flat.hpp>
#include <godot_cpp/classes/theme.hpp>

// The shared look of the pause menu and the car details panel: dark panels, an orange accent,
// rounded corners.
inline const godot::Color MENU_ACCENT(1.0, 0.62, 0.2);
inline const godot::Color MENU_TEXT(0.92, 0.94, 0.97);
inline const godot::Color MENU_DIM(0.62, 0.67, 0.75);

inline godot::Ref<godot::StyleBoxFlat> flat(const godot::Color &p_color, int p_radius, int p_margin = 0) {
	godot::Ref<godot::StyleBoxFlat> style;
	style.instantiate();
	style->set_bg_color(p_color);
	style->set_corner_radius_all(p_radius);
	if (p_margin > 0) {
		style->set_content_margin_all(p_margin);
	}
	return style;
}

// The look of every control in the menu: dark panels, an orange accent, rounded corners.
inline godot::Ref<godot::Theme> menu_theme() {
	godot::Ref<godot::Theme> theme;
	theme.instantiate();
	theme->set_default_font_size(16);
	theme->set_color("font_color", "Label", MENU_TEXT);
	for (const char *type : { "Button", "OptionButton", "CheckButton" }) {
		theme->set_stylebox("normal", type, flat(godot::Color(1, 1, 1, 0.06), 6, 8));
		theme->set_stylebox("hover", type, flat(godot::Color(1, 1, 1, 0.12), 6, 8));
		theme->set_stylebox("pressed", type, flat(godot::Color(MENU_ACCENT, 0.35), 6, 8));
		theme->set_stylebox("focus", type, flat(godot::Color(0, 0, 0, 0), 6, 8));
		theme->set_color("font_color", type, MENU_TEXT);
		theme->set_color("font_hover_color", type, godot::Color(1, 1, 1));
		theme->set_color("font_pressed_color", type, godot::Color(1, 1, 1));
	}
	godot::Ref<godot::StyleBoxFlat> track = flat(godot::Color(1, 1, 1, 0.1), 3);
	track->set_content_margin(godot::SIDE_TOP, 3);
	track->set_content_margin(godot::SIDE_BOTTOM, 3);
	theme->set_stylebox("slider", "HSlider", track);
	theme->set_stylebox("grabber_area", "HSlider", flat(godot::Color(MENU_ACCENT, 0.85), 3));
	theme->set_stylebox("grabber_area_highlight", "HSlider", flat(MENU_ACCENT, 3));
	theme->set_stylebox("panel", "PopupMenu", flat(godot::Color(0.13, 0.14, 0.17, 0.99), 6, 6));
	return theme;
}
