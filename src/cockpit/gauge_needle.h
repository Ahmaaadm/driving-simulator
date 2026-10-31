#pragma once

#include <godot_cpp/classes/node3d.hpp>

class CarController;

// Cockpit component: put it under a car model's needle node (pivot at the gauge centre).
// It turns its parent around `axis` from `min_angle` at `min_value` to `max_angle` at
// `max_value`. Angles are clockwise as seen looking at the gauge face from the +axis side
// (from the driver), measured from the needle's rest pose in the model.
class GaugeNeedle : public godot::Node3D {
	GDCLASS(GaugeNeedle, godot::Node3D)

public:
	enum Source {
		SOURCE_SPEED_KMH,
		SOURCE_ENGINE_RPM,
	};

	void _ready() override;
	void _process(double p_delta) override;

	void set_source(Source p_value) { source = p_value; }
	Source get_source() const { return source; }
	void set_min_value(double p_value) { min_value = p_value; }
	double get_min_value() const { return min_value; }
	void set_max_value(double p_value) { max_value = p_value; }
	double get_max_value() const { return max_value; }
	void set_min_angle(double p_value) { min_angle = p_value; }
	double get_min_angle() const { return min_angle; }
	void set_max_angle(double p_value) { max_angle = p_value; }
	double get_max_angle() const { return max_angle; }
	void set_axis(const godot::Vector3 &p_value) { axis = p_value; }
	godot::Vector3 get_axis() const { return axis; }

protected:
	static void _bind_methods();

private:
	Source source = SOURCE_SPEED_KMH;
	double min_value = 0.0;
	double max_value = 240.0;
	double min_angle = -135.0; // degrees
	double max_angle = 135.0;
	godot::Vector3 axis = godot::Vector3(0, 0, 1);
	double smooth_time = 0.06; // s; a little damping so the needle doesn't jitter

	CarController *car = nullptr;
	godot::Node3D *needle = nullptr;
	godot::Basis rest_basis;
	double shown_angle = 0.0;
};

VARIANT_ENUM_CAST(GaugeNeedle::Source);
