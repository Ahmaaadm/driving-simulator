#pragma once

#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/packed_scene.hpp>
#include <godot_cpp/classes/skeleton3d.hpp>

class CarController;
class SteeringWheelRotator;

// Cockpit component: the driver, a rigged character model (`body`) sitting in the car and
// driving it. Put it directly under the car. Every frame it poses the skeleton:
//   - seated, leaning back `recline` degrees, eyes exactly at the car's DriverHead (where the
//     cockpit camera is), head turning a little into the steering;
//   - both hands on the steering wheel rim at `grip_angle` (9 and 3 o'clock = 90), turning with
//     it, fingers wrapped round the rim; on a gear change the hand nearest the gear lever goes
//     to the knob (`knob`) and back;
//   - right foot on the throttle, crossing to the brake when braking; left foot on the clutch
//     while it is used, otherwise on the footrest. Pedals are followed as they move.
// Arms and legs use two-bone IK (shoulder-elbow-wrist, hip-knee-ankle). Positions are in car
// space (+X left, +Y up, +Z forward). The skeleton must have Valve Biped style bone names
// (Bip01_Pelvis, Bip01_R_UpperArm, ...), each limb bone's +X pointing along it.
// The head's meshes go on render layer 20, which the cockpit camera does not draw (you look
// out through the driver's eyes) but mirrors and outside cameras do.
class DriverBody : public godot::Node3D {
	GDCLASS(DriverBody, godot::Node3D)

public:
	void _ready() override;
	void _process(double p_delta) override;

	void set_body(const godot::Ref<godot::PackedScene> &p_value) { body = p_value; }
	godot::Ref<godot::PackedScene> get_body() const { return body; }
	void set_body_scale(double p_value) { body_scale = p_value; }
	double get_body_scale() const { return body_scale; }
	void set_recline(double p_value) { recline = p_value; }
	double get_recline() const { return recline; }
	void set_wheel_radius(double p_value) { wheel_radius = p_value; }
	double get_wheel_radius() const { return wheel_radius; }
	void set_grip_angle(double p_value) { grip_angle = p_value; }
	double get_grip_angle() const { return grip_angle; }
	void set_throttle_pad(const godot::Vector3 &p_value) { throttle_pad = p_value; }
	godot::Vector3 get_throttle_pad() const { return throttle_pad; }
	void set_brake_pad(const godot::Vector3 &p_value) { brake_pad = p_value; }
	godot::Vector3 get_brake_pad() const { return brake_pad; }
	void set_clutch_pad(const godot::Vector3 &p_value) { clutch_pad = p_value; }
	godot::Vector3 get_clutch_pad() const { return clutch_pad; }
	void set_foot_rest(const godot::Vector3 &p_value) { foot_rest = p_value; }
	godot::Vector3 get_foot_rest() const { return foot_rest; }
	void set_knob(const godot::Vector3 &p_value) { knob = p_value; }
	godot::Vector3 get_knob() const { return knob; }
	void set_seat_offset(const godot::Vector3 &p_value) { seat_offset = p_value; }
	godot::Vector3 get_seat_offset() const { return seat_offset; }

protected:
	static void _bind_methods();

private:
	struct Limb {
		int upper = -1, lower = -1, end = -1;
		double upper_length = 0.0, lower_length = 0.0; // skeleton units
	};

	void _setup();
	int _bone(const godot::String &p_part) const;
	Limb _limb(const godot::String &p_upper, const godot::String &p_lower, const godot::String &p_end) const;
	void _aim(int p_bone, const godot::Vector3 &p_x, const godot::Vector3 &p_y_hint);
	void _rotate_global(int p_bone, const godot::Basis &p_rotation);
	void _solve(const Limb &p_limb, const godot::Vector3 &p_target, const godot::Vector3 &p_pole);
	void _curl(const godot::String &p_side, double p_amount);
	godot::Vector3 _follow(const godot::String &p_hinge, const godot::Vector3 &p_point) const;
	godot::Vector3 _grip(double p_angle_from_top, godot::Vector3 &r_radial, godot::Vector3 &r_toward_driver) const;

	godot::Ref<godot::PackedScene> body;
	double body_scale = 1.15;
	double recline = 15.0; // degrees the torso leans back
	double wheel_radius = 0.18; // m, to the middle of the rim
	double grip_angle = 85.0; // degrees from the top of the wheel each side
	godot::Vector3 throttle_pad;
	godot::Vector3 brake_pad;
	godot::Vector3 clutch_pad;
	godot::Vector3 foot_rest;
	godot::Vector3 knob;
	godot::Vector3 seat_offset; // extra shift of the whole body, car space

	CarController *car = nullptr;
	godot::Node3D *model = nullptr;
	godot::Skeleton3D *skeleton = nullptr;
	SteeringWheelRotator *wheel = nullptr;
	godot::Node3D *wheel_centre = nullptr;
	godot::Transform3D skeleton_in_model; // the skeleton's place inside the model, unscaled
	godot::Transform3D car_to_skeleton;
	Limb arm[2], leg[2]; // 0 = left, 1 = right
	int pelvis = -1, neck = -1, head = -1, hand[2] = { -1, -1 }, foot[2] = { -1, -1 };

	// Animation state.
	double right_foot = 0.0; // 0 throttle .. 1 brake
	double left_foot = 0.0; // 0 rest .. 1 clutch
	int last_gear = 0;
	double shift_time = 10.0; // s since the last gear change the hand follows
	int shift_hand = 1; // the hand that shifts (nearest the lever)
};
