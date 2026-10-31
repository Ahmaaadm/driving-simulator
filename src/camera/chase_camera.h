#pragma once

#include <godot_cpp/classes/camera3d.hpp>

// Temporary third-person camera that follows the car (replaced by the FPV camera in Phase 4).
class ChaseCamera : public godot::Camera3D {
	GDCLASS(ChaseCamera, godot::Camera3D)

public:
	void _ready() override;
	void _process(double p_delta) override;

	void set_target(godot::Node3D *p_target) { target = p_target; }
	godot::Node3D *get_target() const { return target; }
	void set_distance(double p_value) { distance = p_value; }
	double get_distance() const { return distance; }
	void set_height(double p_value) { height = p_value; }
	double get_height() const { return height; }
	void set_follow_speed(double p_value) { follow_speed = p_value; }
	double get_follow_speed() const { return follow_speed; }

protected:
	static void _bind_methods();

private:
	godot::Vector3 _desired_position(const godot::Transform3D &p_target) const;

	godot::Node3D *target = nullptr;
	double distance = 6.5; // m behind the target
	double height = 2.2; // m above the target
	double look_height = 1.0; // m above the target origin
	double follow_speed = 6.0; // higher = tighter follow
};
