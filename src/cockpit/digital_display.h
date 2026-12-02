#pragma once

#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/font.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/classes/sub_viewport.hpp>
#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/texture2d.hpp>

class CarController;
class DigitalDisplay;

// Draws a DigitalDisplay's picture (inside its SubViewport).
class DigitalDisplayCanvas : public godot::Control {
	GDCLASS(DigitalDisplayCanvas, godot::Control)

public:
	void _draw() override;
	DigitalDisplay *owner_display = nullptr;

protected:
	static void _bind_methods() {}
};

// Cockpit component: a car's screen brought to life. Point `display` at the model's screen
// mesh (its UVs span the screen); the picture is drawn live into a SubViewport and shown on
// it, lit (unshaded), dark with the ignition off, with a welcome when it comes on.
//   Cluster:      rev ring, big speed, selector / gear, drive mode, fuel and coolant arcs,
//                 warning lamps and indicators, odometer, outside temperature and the time.
//   Infotainment: status bar (time, temperature), the radio (song, artist, time, track) and
//                 the car (drive, range, oil, battery, tyre pressures).
// `title` is the welcome text; `accent` its colour theme. `flip_x` / `flip_y` mirror the
// picture for models whose screen UVs run the other way.
class DigitalDisplay : public godot::Node3D {
	GDCLASS(DigitalDisplay, godot::Node3D)

public:
	enum Layout {
		LAYOUT_CLUSTER,
		LAYOUT_INFOTAINMENT,
	};

	void _ready() override;
	void _process(double p_delta) override;

	void set_display(const godot::NodePath &p_value) { display = p_value; }
	godot::NodePath get_display() const { return display; }
	void set_layout(Layout p_value) { layout = p_value; }
	Layout get_layout() const { return layout; }
	void set_resolution(const godot::Vector2i &p_value) { resolution = p_value; }
	godot::Vector2i get_resolution() const { return resolution; }
	void set_accent(const godot::Color &p_value) { accent = p_value; }
	godot::Color get_accent() const { return accent; }
	void set_title(const godot::String &p_value) { title = p_value; }
	godot::String get_title() const { return title; }
	void set_flip_x(bool p_value) { flip_x = p_value; }
	bool get_flip_x() const { return flip_x; }
	void set_flip_y(bool p_value) { flip_y = p_value; }
	bool get_flip_y() const { return flip_y; }
	// No `display` mesh: a screen this size (m) of our own, at this node, facing -Z (toward the
	// driver), for models whose screen is only painted on.
	void set_screen_size(const godot::Vector2 &p_value) { screen_size = p_value; }
	godot::Vector2 get_screen_size() const { return screen_size; }
	void set_brightness(double p_value) { brightness = p_value; }
	double get_brightness() const { return brightness; }
	// Infotainment: in reverse the screen shows the rear camera (mirrored, as real ones are),
	// with distance guide lines and the parking sensors' distance.
	void set_rear_camera(bool p_value) { rear_camera = p_value; }
	bool get_rear_camera() const { return rear_camera; }
	bool is_camera_showing() const { return camera_showing; }
	godot::Ref<godot::Texture2D> get_camera_texture() const;
	godot::Camera3D *get_camera() const { return camera; }
	godot::Vector2 get_camera_size() const;
	// Car-space points of the guide lines: the car's width, 0.5 / 1 / 2 / 3 m behind it.
	godot::Vector3 get_footprint_low() const { return foot_low; }
	godot::Vector3 get_footprint_high() const { return foot_high; }

	// For the canvas.
	CarController *get_car() const { return car; }
	double get_time() const { return time; }
	double get_on_time() const { return on_time; }
	double get_shown_rpm() const { return shown_rpm; }
	godot::Ref<godot::Font> get_font() const { return font; }

protected:
	static void _bind_methods();

private:
	void _setup();
	void _make_camera();

	godot::NodePath display;
	Layout layout = LAYOUT_CLUSTER;
	godot::Vector2i resolution = godot::Vector2i(1024, 384);
	godot::Color accent = godot::Color(0.35, 0.75, 1.0);
	godot::String title = "WELCOME";
	bool flip_x = false;
	bool flip_y = false;
	double brightness = 1.0;
	godot::Vector2 screen_size = godot::Vector2(0.2, 0.08);

	CarController *car = nullptr;
	godot::SubViewport *viewport = nullptr;
	DigitalDisplayCanvas *canvas = nullptr;
	godot::Ref<godot::StandardMaterial3D> material;
	godot::Ref<godot::Font> font;
	double time = 0.0;
	double on_time = -1.0; // s since the ignition came on, -1 = off
	double shown_rpm = 0.0;
	double redraw = 0.0;
	bool rear_camera = false;
	bool camera_showing = false;
	godot::SubViewport *camera_viewport = nullptr;
	godot::Camera3D *camera = nullptr;
	godot::Vector3 foot_low, foot_high;
};

VARIANT_ENUM_CAST(DigitalDisplay::Layout);
