#include "ui/speedometer.h"

#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/system_font.hpp>
#include <godot_cpp/classes/theme_db.hpp>
#include <godot_cpp/core/math.hpp>

#include "core/settings.h"

using namespace godot;

namespace {
constexpr double ARC_START = Math::PI * 0.75; // bottom-left, sweeping clockwise over the top
constexpr double ARC_SWEEP = Math::PI * 1.5;
constexpr double NEEDLE_SECONDS = 0.06;
const Color BACKGROUND(0.02, 0.02, 0.03, 0.62);
const Color DIM(1, 1, 1, 0.12);
const Color TEXT(1, 1, 1, 0.95);
const Color ACCENT(1.0, 0.45, 0.1);
const Color GREEN(0.25, 0.95, 0.35);
const Color AMBER(1.0, 0.7, 0.1);
const Color RED(1.0, 0.18, 0.15);
const Color BLUE(0.3, 0.55, 1.0);

double rpm_angle(double p_fraction) {
	return ARC_START + Math::clamp(p_fraction, 0.0, 1.0) * ARC_SWEEP;
}

Vector2 polar(const Vector2 &p_centre, double p_radius, double p_angle) {
	return p_centre + Vector2(Math::cos(p_angle), Math::sin(p_angle)) * p_radius;
}
} // namespace

void Speedometer::_ready() {
	set_mouse_filter(MOUSE_FILTER_IGNORE);
	Ref<SystemFont> font;
	font.instantiate();
	font->set_font_names(PackedStringArray({ "Rajdhani", "Orbitron", "DejaVu Sans", "Noto Sans", "sans-serif" }));
	font->set_font_weight(700);
	font->set_font_italic(true);
	bold = font;
	style = Style(int(settings::load("hud", "speedometer", int(STYLE_FULL))));
	mph = bool(settings::load("hud", "mph", false));
	set_visible(style != STYLE_OFF);
}

void Speedometer::set_style(Style p_value) {
	style = p_value;
	set_visible(style != STYLE_OFF);
	settings::save("hud", "speedometer", int(style));
	queue_redraw();
}

void Speedometer::set_mph(bool p_value) {
	mph = p_value;
	settings::save("hud", "mph", mph);
	queue_redraw();
}

void Speedometer::_unhandled_input(const Ref<InputEvent> &p_event) {
	if (p_event->is_action_pressed("toggle_speedometer")) {
		set_style(Style((int(style) + 1) % 3));
	}
}

void Speedometer::_process(double p_delta) {
	time += p_delta;
	CarController *car = car_ref.get();
	if (!car || style == STYLE_OFF) {
		return;
	}
	shown_rpm = Math::lerp(shown_rpm, car->get_engine_rpm(), 1.0 - Math::exp(-p_delta / NEEDLE_SECONDS));
	queue_redraw();
}

void Speedometer::_draw() {
	CarController *car = car_ref.get();
	if (!car || bold.is_null()) {
		return;
	}
	const Vector2 size = get_size();
	const double speed = car->get_speed_kmh() * (mph ? 0.621371 : 1.0);
	const int gear = car->get_gear();
	const String gear_text = gear < 0 ? String("R") : (gear == 0 ? String("N") : String::num_int64(gear));

	if (style == STYLE_MINIMAL) {
		const Vector2 corner = size - Vector2(190, 92);
		draw_rect(Rect2(corner, Vector2(180, 82)), BACKGROUND);
		draw_string(bold, corner + Vector2(10, 58), String::num_int64(int(Math::round(speed))), HORIZONTAL_ALIGNMENT_RIGHT, 110, 54, TEXT);
		draw_string(bold, corner + Vector2(124, 30), gear_text, HORIZONTAL_ALIGNMENT_CENTER, 46, 30, ACCENT);
		draw_string(bold, corner + Vector2(124, 70), mph ? "MPH" : "KM/H", HORIZONTAL_ALIGNMENT_CENTER, 46, 13, Color(1, 1, 1, 0.6));
		return;
	}

	const double radius = 128.0;
	const Vector2 centre(size.x - radius - 26.0, size.y - radius - 18.0);
	_draw_tach(centre, radius, car);
	_draw_pedals(Vector2(centre.x - radius - 70.0, centre.y + radius * 0.62), radius * 1.15, car);
	_draw_telltales(centre + Vector2(0, -radius - 30.0), car);

	// Centre: gear above, big speed, unit.
	const bool shift_now = gear > 0 && car->is_engine_running() && shown_rpm > car->get_redline_rpm() - 450.0;
	const bool flash = shift_now && Math::fmod(time * 8.0, 1.0) < 0.5;
	const Rect2 gear_box(centre + Vector2(-25, -radius * 0.5), Vector2(50, 48));
	draw_rect(gear_box, flash ? RED : Color(0, 0, 0, 0.5));
	draw_rect(gear_box, flash ? RED : Color(1, 1, 1, 0.25), false, 1.5);
	draw_string(bold, gear_box.position + Vector2(0, 40), gear_text, HORIZONTAL_ALIGNMENT_CENTER, gear_box.size.x, 38, flash ? TEXT : ACCENT);
	draw_string(bold, centre + Vector2(-110, radius * 0.38), String::num_int64(int(Math::round(speed))), HORIZONTAL_ALIGNMENT_CENTER, 220, 62, TEXT);
	draw_string(bold, centre + Vector2(-60, radius * 0.58), mph ? "MPH" : "KM/H", HORIZONTAL_ALIGNMENT_CENTER, 120, 15, Color(1, 1, 1, 0.6));
}

void Speedometer::_draw_tach(const Vector2 &p_centre, double p_radius, CarController *p_car) {
	const double redline = p_car->get_redline_rpm();
	const double top = Math::ceil((redline + 400.0) / 1000.0) * 1000.0;
	const Ref<Font> font = bold;

	draw_circle(p_centre, p_radius + 14.0, BACKGROUND);
	draw_arc(p_centre, p_radius + 14.0, 0, Math::TAU, 96, Color(1, 1, 1, 0.08), 2.0, true);

	// Track, redline zone and the lit part up to the current revs.
	draw_arc(p_centre, p_radius - 4.0, rpm_angle(0.0), rpm_angle(1.0), 96, DIM, 9.0, true);
	draw_arc(p_centre, p_radius - 4.0, rpm_angle(redline / top), rpm_angle(1.0), 24, Color(RED, 0.75), 9.0, true);
	const double fraction = Math::clamp(shown_rpm / top, 0.0, 1.0);
	const int segments = 48;
	for (int i = 0; i < segments; i++) {
		const double a = double(i) / segments;
		if (a >= fraction) {
			break;
		}
		const double b = Math::min(double(i + 1) / segments, fraction);
		const double rpm_here = a * top;
		Color color = Color(0.85, 0.9, 1.0);
		if (rpm_here > redline - 1500.0) {
			color = ACCENT;
		}
		if (rpm_here > redline - 300.0) {
			color = RED;
		}
		draw_arc(p_centre, p_radius - 4.0, rpm_angle(a), rpm_angle(b) + 0.002, 4, color, 9.0, true);
	}

	// Ticks every 500 rpm, numbers every 1000.
	for (int rpm = 0; rpm <= int(top); rpm += 500) {
		const double angle = rpm_angle(rpm / top);
		const bool major = rpm % 1000 == 0;
		const Color color = rpm >= redline ? RED : Color(1, 1, 1, major ? 0.9 : 0.45);
		draw_line(polar(p_centre, p_radius - 12.0, angle), polar(p_centre, p_radius - (major ? 26.0 : 19.0), angle), color, major ? 3.0 : 1.5, true);
		if (major) {
			const Vector2 at = polar(p_centre, p_radius - 42.0, angle);
			draw_string(font, at + Vector2(-15, 7), String::num_int64(rpm / 1000), HORIZONTAL_ALIGNMENT_CENTER, 30, 19, color);
		}
	}
	draw_string(font, p_centre + Vector2(-50, p_radius * 0.82), "x1000 RPM", HORIZONTAL_ALIGNMENT_CENTER, 100, 11, Color(1, 1, 1, 0.45));

	// Needle.
	const double angle = rpm_angle(fraction);
	draw_line(polar(p_centre, -14.0, angle), polar(p_centre, p_radius - 6.0, angle), Color(ACCENT, 0.35), 8.0, true);
	draw_line(polar(p_centre, -14.0, angle), polar(p_centre, p_radius - 6.0, angle), ACCENT, 3.0, true);
	draw_circle(p_centre, 9.0, Color(0.1, 0.1, 0.12));
	draw_arc(p_centre, 9.0, 0, Math::TAU, 24, ACCENT, 2.0, true);
}

void Speedometer::_draw_pedals(const Vector2 &p_origin, double p_height, CarController *p_car) {
	struct Bar {
		const char *label;
		double value;
		Color color;
	};
	const Bar bars[] = {
		{ "C", p_car->get_clutch_pedal(), BLUE },
		{ "B", p_car->get_brake(), RED },
		{ "T", p_car->get_throttle(), GREEN },
		{ "HB", p_car->is_handbrake_on() ? 1.0 : 0.0, AMBER },
	};
	const double width = 11.0;
	const double gap = 6.0;
	draw_rect(Rect2(p_origin + Vector2(-8, -p_height - 8), Vector2(4 * (width + gap) + 10, p_height + 30)), BACKGROUND);
	for (int i = 0; i < 4; i++) {
		const Vector2 base = p_origin + Vector2(i * (width + gap), 0);
		draw_rect(Rect2(base - Vector2(0, p_height), Vector2(width, p_height)), DIM);
		const double fill = Math::clamp(bars[i].value, 0.0, 1.0) * p_height;
		draw_rect(Rect2(base - Vector2(0, fill), Vector2(width, fill)), bars[i].color);
		draw_string(bold, base + Vector2(-4, 16), bars[i].label, HORIZONTAL_ALIGNMENT_CENTER, width + 8, 11, Color(1, 1, 1, 0.7));
	}
}

void Speedometer::_arrow(const Vector2 &p_centre, bool p_left, const Color &p_color) {
	const double s = p_left ? -1.0 : 1.0;
	PackedVector2Array points;
	points.push_back(p_centre + Vector2(s * 13, 0));
	points.push_back(p_centre + Vector2(s * 1, -11));
	points.push_back(p_centre + Vector2(s * 1, -5));
	points.push_back(p_centre + Vector2(s * -12, -5));
	points.push_back(p_centre + Vector2(s * -12, 5));
	points.push_back(p_centre + Vector2(s * 1, 5));
	points.push_back(p_centre + Vector2(s * 1, 11));
	draw_colored_polygon(points, p_color);
}

void Speedometer::_badge(const Vector2 &p_position, const String &p_text, const Color &p_color) {
	const double width = 12.0 + p_text.length() * 8.0;
	draw_rect(Rect2(p_position, Vector2(width, 18)), Color(p_color, p_color.a * 0.18));
	draw_rect(Rect2(p_position, Vector2(width, 18)), p_color, false, 1.2);
	draw_string(bold, p_position + Vector2(0, 14), p_text, HORIZONTAL_ALIGNMENT_CENTER, width, 12, p_color);
}

void Speedometer::_draw_telltales(const Vector2 &p_centre, CarController *p_car) {
	const CarBody &body = p_car->get_body();
	const bool ignition = p_car->is_ignition_on();
	const bool blink = Math::fmod(time * 4.0, 1.0) < 0.5;

	// Top row: indicators either side, lights and hazards between.
	_arrow(p_centre + Vector2(-110, 0), true, p_car->is_indicator_lit(true) ? GREEN : DIM);
	_arrow(p_centre + Vector2(110, 0), false, p_car->is_indicator_lit(false) ? GREEN : DIM);

	// Headlights: a lamp with rays (dipped: slanted down, green; high beam: straight, blue).
	const Vector2 lamp = p_centre + Vector2(-38, 0);
	const bool high = p_car->is_high_beam_on();
	const Color lamp_color = high ? BLUE : (p_car->are_headlights_on() ? GREEN : DIM);
	draw_arc(lamp + Vector2(6, 0), 9.0, Math::PI * 0.5, Math::PI * 1.5, 12, lamp_color, 2.5, true);
	draw_line(lamp + Vector2(6, -9), lamp + Vector2(6, 9), lamp_color, 2.5);
	for (int i = -1; i <= 1; i++) {
		const Vector2 from = lamp + Vector2(10, i * 6.0);
		draw_line(from, from + Vector2(11, high ? 0.0 : 4.0), lamp_color, 2.0, true);
	}

	// Hazards: a red double triangle.
	const Vector2 hazard = p_centre + Vector2(16, 2);
	const Color hazard_color = body.are_hazards_on() ? (p_car->is_indicator_lit(true) ? RED : Color(RED, 0.4)) : DIM;
	for (double r : { 13.0, 7.0 }) {
		PackedVector2Array tri;
		tri.push_back(hazard + Vector2(0, -r));
		tri.push_back(hazard + Vector2(r * 0.95, r * 0.6));
		tri.push_back(hazard + Vector2(-r * 0.95, r * 0.6));
		tri.push_back(hazard + Vector2(0, -r));
		draw_polyline(tri, hazard_color, 2.0, true);
	}

	// Second row: warning lamps, like the real dash (lit with the ignition, assists blink when working).
	if (!ignition) {
		return;
	}
	const double row = 26.0;
	Vector2 at = p_centre + Vector2(-118, row);
	auto lamp_badge = [&](const String &p_text, bool p_lit, const Color &p_color) {
		_badge(at, p_text, p_lit ? p_color : DIM);
		at.x += 12.0 + p_text.length() * 8.0 + 5.0;
	};
	lamp_badge("ABS", !p_car->get_abs_enabled() || (p_car->is_abs_active() && blink), AMBER);
	lamp_badge("TC", !p_car->get_tc_enabled() || (p_car->is_tc_active() && blink), AMBER);
	lamp_badge("ESC", !p_car->get_esc_enabled() || (p_car->is_esc_active() && blink), AMBER);
	lamp_badge("(P)", p_car->is_handbrake_on(), RED);
	const bool engine_off = !p_car->is_engine_running();
	lamp_badge("BAT", engine_off, RED);
	lamp_badge("OIL", engine_off, RED);
}

void Speedometer::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_car", "car"), &Speedometer::set_car);
	ClassDB::bind_method(D_METHOD("get_car"), &Speedometer::get_car);
	ClassDB::bind_method(D_METHOD("set_style", "style"), &Speedometer::set_style);
	ClassDB::bind_method(D_METHOD("get_style"), &Speedometer::get_style);
	ClassDB::bind_method(D_METHOD("set_mph", "mph"), &Speedometer::set_mph);
	ClassDB::bind_method(D_METHOD("get_mph"), &Speedometer::get_mph);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "car", PROPERTY_HINT_NODE_TYPE, "CarController"), "set_car", "get_car");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "style", PROPERTY_HINT_ENUM, "Full,Minimal,Off"), "set_style", "get_style");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "mph"), "set_mph", "get_mph");

	BIND_ENUM_CONSTANT(STYLE_FULL);
	BIND_ENUM_CONSTANT(STYLE_MINIMAL);
	BIND_ENUM_CONSTANT(STYLE_OFF);
}
