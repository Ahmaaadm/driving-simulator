#pragma once

#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/geometry_instance3d.hpp>
#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/classes/sub_viewport.hpp>
#include <godot_cpp/classes/texture2d.hpp>

// Cockpit component: put it under a car model's mirror glass mesh. It renders the view
// behind into a texture (a camera in a SubViewport) and shows it, flipped, on the glass.
// The view is the driver's eye line reflected off the glass, so moving your head changes
// what you see, like a real mirror. `surface_normal` is the glass's facing direction in
// its own local space (+Z for a QuadMesh).
// Quality (cycled by the mirror_quality action, F4, and saved): Off / Low = 256 px wide,
// redrawn every 2nd frame / High = 512 px every frame. Mirrors only render while the
// active camera is in the cockpit (within `eye_range`), unless `always_render` is set
// (the virtual HUD mirror does that).
class CarMirror : public godot::Node3D {
	GDCLASS(CarMirror, godot::Node3D)

public:
	enum Quality {
		QUALITY_OFF,
		QUALITY_LOW,
		QUALITY_HIGH,
	};

	void _ready() override;
	void _process(double p_delta) override;
	void _unhandled_input(const godot::Ref<godot::InputEvent> &p_event) override;

	godot::Ref<godot::Texture2D> get_texture() const;
	void set_always_render(bool p_value) { always_render = p_value; }
	bool get_always_render() const { return always_render; }

	void set_quality(Quality p_value);
	Quality get_quality() const { return quality; }
	void set_fov(double p_value) { fov = p_value; }
	double get_fov() const { return fov; }
	void set_draw_distance(double p_value) { draw_distance = p_value; }
	double get_draw_distance() const { return draw_distance; }
	void set_surface_normal(const godot::Vector3 &p_value) { surface_normal = p_value; }
	godot::Vector3 get_surface_normal() const { return surface_normal; }

protected:
	static void _bind_methods();

private:
	void _apply_quality();

	Quality quality = QUALITY_LOW;
	double fov = 15.0; // vertical degrees
	double draw_distance = 400.0; // m
	double eye_range = 3.0; // m
	godot::Vector3 surface_normal = godot::Vector3(0, 0, 1);
	bool always_render = false;

	godot::GeometryInstance3D *glass = nullptr;
	godot::SubViewport *viewport = nullptr;
	godot::Camera3D *camera = nullptr;
	godot::Ref<godot::StandardMaterial3D> mirror_material;
	godot::Ref<godot::StandardMaterial3D> off_material;
	double aspect = 2.0; // glass width / height
	int64_t frame = 0;
};

VARIANT_ENUM_CAST(CarMirror::Quality);
