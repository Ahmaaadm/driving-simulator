#pragma once

#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/classes/sub_viewport.hpp>
#include <godot_cpp/classes/texture2d.hpp>

class CarController;

// Cockpit component: put it under a car model's mirror glass mesh. It measures the glass
// (which way it faces, from the mesh normals that point backward, and its size in that plane)
// and lays a copy of the glass just in front of it with texture coordinates projected onto that
// plane, so the image fits the housing exactly whatever the model's orientation or UVs. The
// image comes from a camera in a SubViewport looking along the driver's eye line reflected off
// the glass (aimed from DriverHead like an adjusted mirror), so moving your head changes what
// you see, like a real mirror.
// Quality (cycled by the mirror_quality action, F4, and saved): Off / Low = 256 px wide,
// redrawn every 2nd frame / High = 512 px every frame. Mirrors only render while the active
// camera is in the cockpit (within `eye_range`), unless `always_render` is set (the on-screen
// mirror does that).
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

protected:
	static void _bind_methods();

private:
	void _setup();
	godot::MeshInstance3D *_glass() const;
	bool _measure_glass(const godot::Transform3D &p_glass_to_car);
	godot::Ref<godot::ArrayMesh> _build_surface(const godot::Transform3D &p_glass_to_car) const;
	void _apply_quality();

	Quality quality = QUALITY_LOW;
	double fov = 15.0; // vertical degrees
	double draw_distance = 400.0; // m
	double eye_range = 3.0; // m
	bool always_render = false;

	CarController *car = nullptr;
	godot::SubViewport *viewport = nullptr;
	godot::Camera3D *camera = nullptr;
	godot::MeshInstance3D *surface = nullptr;
	godot::Ref<godot::StandardMaterial3D> mirror_material;
	godot::Ref<godot::StandardMaterial3D> off_material;

	// Glass in car space (+X left, +Y up, +Z forward).
	godot::Vector3 centre;
	godot::Vector3 normal;
	// Like a driver adjusting the mirror: the glass angle that, seen from the DriverHead marker,
	// shows straight back (rear-view) or back and a little outward (door mirrors).
	godot::Vector3 aim_normal;
	godot::Vector3 across; // horizontal direction in the glass plane
	godot::Vector3 up; // vertical direction in the glass plane
	godot::Vector2 low; // glass extent along across/up: lowest values
	godot::Vector2 size; // width, height
	int64_t frame = 0;
};

VARIANT_ENUM_CAST(CarMirror::Quality);
