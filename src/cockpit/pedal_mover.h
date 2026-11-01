#pragma once

#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/variant/typed_array.hpp>

class CarController;

// Cockpit component: swings a car model's pedal or handbrake lever (its meshes, `parts`) around
// its hinge as the control is used. `pivot` and `axis` are in car space (+X left, +Y up,
// +Z forward); `travel` is the angle when fully applied (negative pushes a hanging pedal forward).
// The clutch follows the player's pedal, or the auto-clutch while it shifts.
// If the control is fused into a bigger mesh (a handbrake in the console), set `cut_box`
// (car space): only the triangles inside it are cut out and moved. `color` (alpha > 0)
// repaints the moving part, e.g. to make dark pedals stand out.
class PedalMover : public godot::Node3D {
	GDCLASS(PedalMover, godot::Node3D)

public:
	enum Source {
		SOURCE_THROTTLE,
		SOURCE_BRAKE,
		SOURCE_CLUTCH,
		SOURCE_HANDBRAKE,
	};

	void _ready() override;
	void _process(double p_delta) override;

	void set_source(Source p_value) { source = p_value; }
	Source get_source() const { return source; }
	void set_parts(const godot::TypedArray<godot::NodePath> &p_value) { parts = p_value; }
	godot::TypedArray<godot::NodePath> get_parts() const { return parts; }
	void set_pivot(const godot::Vector3 &p_value) { pivot = p_value; }
	godot::Vector3 get_pivot() const { return pivot; }
	void set_axis(const godot::Vector3 &p_value) { axis = p_value; }
	godot::Vector3 get_axis() const { return axis; }
	void set_travel(double p_value) { travel = p_value; }
	double get_travel() const { return travel; }
	void set_cut_box(const godot::AABB &p_value) { cut_box = p_value; }
	godot::AABB get_cut_box() const { return cut_box; }
	void set_color(const godot::Color &p_value) { color = p_value; }
	godot::Color get_color() const { return color; }

protected:
	static void _bind_methods();

private:
	void _setup();

	Source source = SOURCE_THROTTLE;
	godot::TypedArray<godot::NodePath> parts;
	godot::Vector3 pivot;
	godot::Vector3 axis = godot::Vector3(1, 0, 0);
	double travel = -14.0; // degrees at full press
	godot::AABB cut_box; // car space; empty = move the whole parts
	godot::Color color = godot::Color(0, 0, 0, 0); // alpha 0 = keep the model's materials
	double shown = 0.0; // smoothed position, 0..1

	CarController *car = nullptr;
	godot::Node3D *hinge = nullptr;
};

VARIANT_ENUM_CAST(PedalMover::Source);
