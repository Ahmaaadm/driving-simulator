#pragma once

#include <godot_cpp/classes/immediate_mesh.hpp>
#include <godot_cpp/classes/node3d.hpp>

// A round gauge face built from its settings: dark disc, tick marks (red from `red_from`),
// numbers and a unit label. Drawn in the node's XY plane, readable from +Z, with the same
// angle convention as GaugeNeedle (clockwise from 12 o'clock). For the box car only —
// a downloaded car model brings its own textured dials and just needs GaugeNeedles.
class GaugeDial : public godot::Node3D {
	GDCLASS(GaugeDial, godot::Node3D)

public:
	void _ready() override;

	void set_radius(double p_value) { radius = p_value; }
	double get_radius() const { return radius; }
	void set_min_value(double p_value) { min_value = p_value; }
	double get_min_value() const { return min_value; }
	void set_max_value(double p_value) { max_value = p_value; }
	double get_max_value() const { return max_value; }
	void set_min_angle(double p_value) { min_angle = p_value; }
	double get_min_angle() const { return min_angle; }
	void set_max_angle(double p_value) { max_angle = p_value; }
	double get_max_angle() const { return max_angle; }
	void set_major_step(double p_value) { major_step = p_value; }
	double get_major_step() const { return major_step; }
	void set_minor_ticks(int p_value) { minor_ticks = p_value; }
	int get_minor_ticks() const { return minor_ticks; }
	void set_label_every(int p_value) { label_every = p_value; }
	int get_label_every() const { return label_every; }
	void set_label_divisor(double p_value) { label_divisor = p_value; }
	double get_label_divisor() const { return label_divisor; }
	void set_red_from(double p_value) { red_from = p_value; }
	double get_red_from() const { return red_from; }
	void set_unit_text(const godot::String &p_value) { unit_text = p_value; }
	godot::String get_unit_text() const { return unit_text; }

protected:
	static void _bind_methods();

private:
	godot::Vector3 _point(double p_angle_degrees, double p_radius, double p_z = 0.0) const;
	void _quad(const godot::Ref<godot::ImmediateMesh> &p_mesh, const godot::Vector3 &p_a, const godot::Vector3 &p_b,
			const godot::Vector3 &p_c, const godot::Vector3 &p_d) const;
	void _label(const godot::String &p_text, const godot::Vector3 &p_position, double p_height);

	double radius = 0.06; // m
	double min_value = 0.0;
	double max_value = 240.0;
	double min_angle = -135.0;
	double max_angle = 135.0;
	double major_step = 20.0;
	int minor_ticks = 1; // extra ticks between major ones
	int label_every = 2; // number every Nth major tick
	double label_divisor = 1.0; // e.g. 1000 to print "6" for 6000 rpm
	double red_from = -1.0; // value where the red zone starts, < min_value = none
	godot::String unit_text = "km/h";
};
