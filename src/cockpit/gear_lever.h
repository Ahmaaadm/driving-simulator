#pragma once

#include <vector>
#include <godot_cpp/classes/material.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>

#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/variant/packed_float64_array.hpp>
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
// neutral with the engine off), optionally with hold positions "P/R/N/D/4/3/2/1" (the gearbox
// goes no higher than that gear). `stagger` gives each row of a one-column gate a sideways
// offset (in columns), for Mercedes' stepped gate: the lever is pulled back, then slid
// sideways into the next notch. An automatic's lever moves only between P / R / N / D.
class GearLever : public godot::Node3D {
	GDCLASS(GearLever, godot::Node3D)

public:
	void _ready() override;
	void _process(double p_delta) override;

	void set_parts(const godot::TypedArray<godot::NodePath> &p_value) { parts = p_value; }
	godot::TypedArray<godot::NodePath> get_parts() const { return parts; }
	void set_pivot(const godot::Vector3 &p_value) { pivot = p_value; }
	godot::Vector3 get_pivot() const { return pivot; }
	// The boot: meshes bent with the lever, not turned with it: 0 at flex_bottom (its base on
	// the console) rising smoothly to the lever's full lean at flex_top (its neck), so the
	// leather follows the shaft like the real one.
	void set_flex_parts(const godot::TypedArray<godot::NodePath> &p_value) { flex_parts = p_value; }
	godot::TypedArray<godot::NodePath> get_flex_parts() const { return flex_parts; }
	void set_flex_bottom(double p_value) { flex_bottom = p_value; }
	double get_flex_bottom() const { return flex_bottom; }
	void set_flex_top(double p_value) { flex_top = p_value; }
	double get_flex_top() const { return flex_top; }
	void set_split_height(double p_value) { split_height = p_value; }
	double get_split_height() const { return split_height; }
	void set_pattern(const godot::String &p_value) { pattern = p_value; }
	godot::String get_pattern() const { return pattern; }
	void set_side_angle(double p_value) { side_angle = p_value; }
	double get_side_angle() const { return side_angle; }
	void set_stagger(const godot::PackedFloat64Array &p_value) { stagger = p_value; }
	godot::PackedFloat64Array get_stagger() const { return stagger; }
	void set_throw_angle(double p_value) { throw_angle = p_value; }
	double get_throw_angle() const { return throw_angle; }

protected:
	static void _bind_methods();

private:
	void _setup();
	godot::Vector2 _gate_position(int p_gear) const;
	int _gate_row(int p_gear) const; // automatic, one column: the row the selector is in, -1 = none
	double _row_y(int p_row) const;

	godot::TypedArray<godot::NodePath> parts;
	godot::Vector3 pivot;
	double split_height = -1.0; // m; below 0 = move the whole meshes
	godot::TypedArray<godot::NodePath> flex_parts;
	double flex_bottom = 0.0;
	double flex_top = 0.0;
	struct Flex {
		godot::MeshInstance3D *mesh = nullptr;
		godot::Transform3D to_car; // mesh space -> car space
		std::vector<godot::Array> surfaces; // the boot as modelled (car space vertices / normals)
		std::vector<godot::Ref<godot::Material>> materials;
	};
	std::vector<Flex> flexes;
	godot::Basis last_lean;
	void _apply(const godot::Basis &p_lean);
	godot::String pattern = "1,3,5/2,4,R";
	double side_angle = 11.0; // degrees between gate columns
	double throw_angle = 13.0; // degrees from neutral into a gear
	double move_speed = 9.0; // gate units per second
	godot::PackedFloat64Array stagger;
	double row_position = -1.0; // automatic stepped gate: where along the rows the lever is

	CarController *car = nullptr;
	godot::Node3D *lever = nullptr; // pivot node carrying the moving meshes
	godot::Vector2 position; // current (column, row): column 0 = centre, row +1 = forward
	int shown_gear = 0;
};
