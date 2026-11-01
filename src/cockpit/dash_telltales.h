#pragma once

#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

// Cockpit component: a row of warning lamps printed on the instrument cluster, for car models
// whose cluster has none (or not all) of its own. Put it directly under the car at the middle
// of the row (car space); `normal` is the cluster face's direction toward the driver. It builds
// one Label3D + WarningLight per entry of `lamps`, centred and evenly spaced:
//   check, charge, oil, brake (handbrake), abs, tc, esc, headlights, high_beam,
//   left, right (indicator arrows).
// Unlit lamps are nearly invisible, like the black print of a real dash.
class DashTelltales : public godot::Node3D {
	GDCLASS(DashTelltales, godot::Node3D)

public:
	void _ready() override;

	void set_lamps(const godot::PackedStringArray &p_value) { lamps = p_value; }
	godot::PackedStringArray get_lamps() const { return lamps; }
	void set_normal(const godot::Vector3 &p_value) { normal = p_value; }
	godot::Vector3 get_normal() const { return normal; }
	void set_text_height(double p_value) { text_height = p_value; }
	double get_text_height() const { return text_height; }
	void set_gap(double p_value) { gap = p_value; }
	double get_gap() const { return gap; }

protected:
	static void _bind_methods();

private:
	godot::PackedStringArray lamps = godot::PackedStringArray({ "check", "charge", "oil", "brake", "abs", "tc", "esc" });
	godot::Vector3 normal = godot::Vector3(0, 0.3, -0.95); // toward the driver
	double text_height = 0.0045; // m, capital letters
	double gap = 0.005; // m between lamps
};
