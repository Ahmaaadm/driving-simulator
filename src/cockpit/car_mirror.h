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
// plane, so the image fits the housing exactly whatever the model's orientation or UVs.
// The image is a true reflection: a camera at the driver's eye mirrored through the glass plane,
// with an off-axis frustum through the glass's own outline (near plane on the glass). So what
// you see depends on where your head is, how far the glass is and how big it is, as in a real
// mirror: lean toward a door mirror and you see more. The glass is aimed (like a driver adjusting
// it from DriverHead) straight back for the rear-view mirror, back and a little outward for door
// mirrors. The passenger's door mirror is convex (a wider view, things look smaller and further
// away, `convex`); on cars with the feature (CarController.mirror_reverse_dip) it dips toward
// the kerb in reverse. Glass reflects ~85 % of the light.
// Quality (cycled by the mirror_quality action, F4, and saved): Off / Low = 320 px wide,
// redrawn every 2nd frame / High = 640 px every frame. Mirrors only render while the active
// camera is in the cockpit (within `eye_range`), unless `always_render` is set (the on-screen
// mirror does that; it reflects the DriverHead marker's eye).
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
	// Old fixed field of view: no longer used (the view comes from the eye and the glass); kept
	// so the car scenes that set it still load.
	void set_fov(double p_value) { fov = p_value; }
	double get_fov() const { return fov; }
	// How much wider a convex glass shows than a flat one of its size; < 0 = automatic (the
	// passenger's door mirror 1.4, others flat).
	void set_convex(double p_value) { convex = p_value; }
	double get_convex() const { return convex; }
	// The driver's adjustment (radians: x = left / right, y = up / down) on top of the default
	// aim; MirrorAdjuster sets it (F9). Limited to +-15 degrees, like the glass's motor.
	void set_adjust(const godot::Vector2 &p_value);
	godot::Vector2 get_adjust() const { return adjust; }
	bool is_door_mirror() const { return door_mirror; }
	bool is_passenger_side() const { return passenger_side; }
	bool is_ready_to_adjust() const { return viewport != nullptr; }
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
	godot::Vector3 _head_position(const godot::Transform3D &p_car) const;

	Quality quality = QUALITY_LOW;
	double fov = 15.0; // vertical degrees (unused)
	double convex = -1.0;
	double convex_now = 1.0;
	bool passenger_side = false;
	bool door_mirror = false;
	double dip = 0.0; // rad the glass has tilted down for reversing
	godot::Vector2 adjust;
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
