#pragma once

#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/variant/typed_array.hpp>

class CarController;

// Cockpit component: moves a car model's gear lever with the gearbox. Give it the lever's
// meshes (`parts`, e.g. the shaft-and-knob mesh and the knob's label), the `pivot` it rocks
// around and the shift `pattern`; all positions are in car space (+X left, +Y up, +Z forward).
// If the lever mesh also contains the boot or console, `split_height` keeps everything below
// that height still and only moves the part above it.
// The pattern lists the gate as the driver sees it: rows separated by "/", top row first
// (pushed forward), columns left to right. "1,3,5/2,4,R" is the classic 5-speed H.
// Shifts travel like a real H-pattern: back to the neutral line, across, then into gear.
// An automatic's selector is one column: "P/R/N/D" (D = any forward gear, P = parked: in
// neutral with the engine off).
class GearLever : public godot::Node3D {
	GDCLASS(GearLever, godot::Node3D)

public:
	void _ready() override;
	void _process(double p_delta) override;

	void set_parts(const godot::TypedArray<godot::NodePath> &p_value) { parts = p_value; }
	godot::TypedArray<godot::NodePath> get_parts() const { return parts; }
	void set_pivot(const godot::Vector3 &p_value) { pivot = p_value; }
	godot::Vector3 get_pivot() const { return pivot; }
	void set_split_height(double p_value) { split_height = p_value; }
	double get_split_height() const { return split_height; }
	void set_pattern(const godot::String &p_value) { pattern = p_value; }
	godot::String get_pattern() const { return pattern; }
	void set_side_angle(double p_value) { side_angle = p_value; }
	double get_side_angle() const { return side_angle; }
	void set_throw_angle(double p_value) { throw_angle = p_value; }
	double get_throw_angle() const { return throw_angle; }

protected:
	static void _bind_methods();

private:
	void _setup();
	godot::Vector2 _gate_position(int p_gear) const;

	godot::TypedArray<godot::NodePath> parts;
	godot::Vector3 pivot;
	double split_height = -1.0; // m; below 0 = move the whole meshes
	godot::String pattern = "1,3,5/2,4,R";
	double side_angle = 11.0; // degrees between gate columns
	double throw_angle = 13.0; // degrees from neutral into a gear
	double move_speed = 9.0; // gate units per second

	CarController *car = nullptr;
	godot::Node3D *lever = nullptr; // pivot node carrying the moving meshes
	godot::Vector2 position; // current (column, row): column 0 = centre, row +1 = forward
	int shown_gear = 0;
};
