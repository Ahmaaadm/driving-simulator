#pragma once

#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/font.hpp>
#include <godot_cpp/classes/input_event.hpp>

#include "core/node_ref.h"
#include "vehicle/car_controller.h"

// Racing-game style speedometer in the bottom-right corner (toggle_speedometer action, F1):
// a tachometer arc with the redline, a needle that sweeps with the revs, the gear, big digital
// speed, a shift light, the pedal bars (throttle / brake / clutch / handbrake) and a row of
// tell-tales: indicators, headlights, high beam, hazards, ABS / TC / ESC, handbrake, charge,
// oil pressure, check engine, coolant temperature, low fuel, tyre pressure, brake system and
// oil level. Full also shows the revs as a number and an engine panel: oil pressure,
// temperature and level, coolant, fuel, battery voltage, boost (turbo), clutch and brake
// temperatures, and the four tyres (pressure, temperature by colour). Styles: Full, Minimal
// (speed and gear), Off; saved with the speed unit in user://settings.cfg.
class Speedometer : public godot::Control {
	GDCLASS(Speedometer, godot::Control)

public:
	enum Style {
		STYLE_FULL,
		STYLE_MINIMAL,
		STYLE_OFF,
	};

	void _ready() override;
	void _process(double p_delta) override;
	void _draw() override;
	void _unhandled_input(const godot::Ref<godot::InputEvent> &p_event) override;

	void set_car(CarController *p_car) { car_ref.set(p_car); }
	CarController *get_car() const { return car_ref.get(); }
	void set_style(Style p_value);
	Style get_style() const { return style; }
	void set_mph(bool p_value);
	bool get_mph() const { return mph; }

protected:
	static void _bind_methods();

private:
	void _draw_tach(const godot::Vector2 &p_centre, double p_radius, CarController *p_car);
	void _draw_pedals(const godot::Vector2 &p_origin, double p_height, CarController *p_car);
	void _draw_telltales(const godot::Vector2 &p_centre, CarController *p_car);
	void _draw_engine_panel(const godot::Vector2 &p_top_left, double p_height, CarController *p_car);
	void _draw_tyres(const godot::Vector2 &p_centre, CarController *p_car);
	void _arrow(const godot::Vector2 &p_centre, bool p_left, const godot::Color &p_color);
	void _badge(const godot::Vector2 &p_position, const godot::String &p_text, const godot::Color &p_color);

	NodeRef<CarController> car_ref;
	Style style = STYLE_FULL;
	bool mph = false;
	godot::Ref<godot::Font> bold;
	double shown_rpm = 0.0; // the needle, smoothed like a real gauge
	double time = 0.0;
};

VARIANT_ENUM_CAST(Speedometer::Style);
