#include "cockpit/driver_body.h"

#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/skin.hpp>
#include <godot_cpp/core/math.hpp>

#include "cockpit/pedal_mover.h"
#include "cockpit/steering_wheel_rotator.h"
#include "vehicle/car_controller.h"

using namespace godot;

namespace {
constexpr uint32_t HEAD_LAYER = 1u << 19; // render layer 20: hidden from the cockpit camera
constexpr double MAX_HAND_TURN = 100.0; // degrees: past this the hands slide round the rim
constexpr double FOOT_SWAP_SECONDS = 0.18;
constexpr double SHIFT_REACH = 0.16; // s to reach the lever
constexpr double SHIFT_HOLD = 0.45;
constexpr double SHIFT_RETURN = 0.22;
const Vector3 UP(0, 1, 0);
const Vector3 FORWARD(0, 0, 1);
const char *SIDE[2] = { "L", "R" };
} // namespace

void DriverBody::_ready() {
	car = CarController::find_from(this);
	ERR_FAIL_NULL_MSG(car, "DriverBody must be inside a CarController.");
	ERR_FAIL_COND_MSG(body.is_null(), "DriverBody needs a body scene.");
	set_transform(Transform3D()); // works in car space
	set_process_priority(100); // after the steering wheel and pedals have moved
	call_deferred("_setup"); // the car's other components (hinges, cutters) first
}

int DriverBody::_bone(const String &p_part) const {
	const String key = "Bip01_" + p_part + "_";
	for (int i = 0; i < skeleton->get_bone_count(); i++) {
		if (skeleton->get_bone_name(i).contains(key)) {
			return i;
		}
	}
	return -1;
}

DriverBody::Limb DriverBody::_limb(const String &p_upper, const String &p_lower, const String &p_end) const {
	Limb limb;
	limb.upper = _bone(p_upper);
	limb.lower = _bone(p_lower);
	limb.end = _bone(p_end);
	if (limb.upper >= 0 && limb.lower >= 0 && limb.end >= 0) {
		const Vector3 a = skeleton->get_bone_global_rest(limb.upper).origin;
		const Vector3 b = skeleton->get_bone_global_rest(limb.lower).origin;
		const Vector3 c = skeleton->get_bone_global_rest(limb.end).origin;
		limb.upper_length = a.distance_to(b);
		limb.lower_length = b.distance_to(c);
	}
	return limb;
}

void DriverBody::_setup() {
	model = Object::cast_to<Node3D>(body->instantiate());
	ERR_FAIL_NULL(model);
	model->set_name("Body");
	add_child(model);
	const TypedArray<Node> skeletons = model->find_children("*", "Skeleton3D", true, false);
	ERR_FAIL_COND_MSG(skeletons.is_empty(), "DriverBody: the body has no Skeleton3D.");
	skeleton = Object::cast_to<Skeleton3D>(skeletons[0]);
	skeleton_in_model = model->get_global_transform().affine_inverse() * skeleton->get_global_transform();

	// Some imports (Source-engine rigs via Sketchfab) carry bind poses offset from the skeleton's
	// rest: invisible at rest, but every bent joint then swings its vertices round a pivot far
	// away. Rebuild each bind pose from the rest pose and the mesh's place on the skeleton.
	const TypedArray<Node> skinned = model->find_children("*", "MeshInstance3D", true, false);
	for (int i = 0; i < skinned.size(); i++) {
		MeshInstance3D *mesh = Object::cast_to<MeshInstance3D>(skinned[i]);
		if (mesh->get_skin().is_null()) {
			continue;
		}
		Ref<Skin> skin = mesh->get_skin()->duplicate();
		const Transform3D mesh_to_skeleton = skeleton->get_global_transform().affine_inverse() * mesh->get_global_transform();
		for (int b = 0; b < skin->get_bind_count(); b++) {
			const int bone = skin->get_bind_name(b).is_empty() ? skin->get_bind_bone(b) : skeleton->find_bone(skin->get_bind_name(b));
			if (bone >= 0) {
				skin->set_bind_pose(b, skeleton->get_bone_global_rest(bone).affine_inverse() * mesh_to_skeleton);
			}
		}
		mesh->set_skin(skin);
	}

	pelvis = _bone("Pelvis");
	neck = _bone("Neck1");
	head = _bone("Head1");
	for (int s = 0; s < 2; s++) {
		const String side = SIDE[s];
		arm[s] = _limb(side + String("_UpperArm"), side + String("_Forearm"), side + String("_Hand"));
		leg[s] = _limb(side + String("_Thigh"), side + String("_Calf"), side + String("_Foot"));
		hand[s] = arm[s].end;
		foot[s] = leg[s].end;
	}
	ERR_FAIL_COND_MSG(pelvis < 0 || head < 0 || arm[0].upper < 0 || leg[0].upper < 0, "DriverBody: Valve Biped bones not found.");

	// The head's meshes (everything above the neck) only show in mirrors and outside views.
	const double neck_height = (skeleton_in_model * skeleton->get_bone_global_rest(neck)).origin.y;
	const TypedArray<Node> meshes = model->find_children("*", "MeshInstance3D", true, false);
	for (int i = 0; i < meshes.size(); i++) {
		MeshInstance3D *mesh = Object::cast_to<MeshInstance3D>(meshes[i]);
		const AABB box = (model->get_global_transform().affine_inverse() * mesh->get_global_transform()).xform(mesh->get_aabb());
		if (box.position.y > neck_height - 0.05) {
			mesh->set_layer_mask(HEAD_LAYER);
		}
	}

	const TypedArray<Node> wheels = car->find_children("*", "SteeringWheelRotator", true, false);
	if (!wheels.is_empty()) {
		wheel = Object::cast_to<SteeringWheelRotator>(wheels[0]);
		wheel_centre = Object::cast_to<Node3D>(wheel->get_parent());
	}
	// The hand nearest the gear lever shifts (car space +X is the driver's left).
	const Node3D *eyes = Object::cast_to<Node3D>(car->get_node_or_null("DriverHead"));
	shift_hand = eyes && knob.x > eyes->get_position().x ? 0 : 1;
	last_gear = car->get_gear();
}

void DriverBody::_rotate_global(int p_bone, const Basis &p_rotation) {
	const int parent = skeleton->get_bone_parent(p_bone);
	const Basis parent_basis = parent >= 0 ? skeleton->get_bone_global_pose(parent).basis.orthonormalized() : Basis();
	const Basis current = parent_basis * Basis(skeleton->get_bone_pose_rotation(p_bone));
	const Basis local = parent_basis.inverse() * (p_rotation * current);
	skeleton->set_bone_pose_rotation(p_bone, local.orthonormalized().get_rotation_quaternion());
}

void DriverBody::_aim(int p_bone, const Vector3 &p_x, const Vector3 &p_y_hint) {
	const int parent = skeleton->get_bone_parent(p_bone);
	const Basis parent_basis = parent >= 0 ? skeleton->get_bone_global_pose(parent).basis.orthonormalized() : Basis();
	const Basis current = parent_basis * Basis(skeleton->get_bone_pose_rotation(p_bone));
	const Vector3 x = p_x.normalized();
	Basis desired;
	const Vector3 y = p_y_hint - x * x.dot(p_y_hint);
	if (y.length() < 1e-4) {
		// Shortest turn of the bone's length axis (+X) onto the wanted direction: keeps its twist.
		desired = Basis(Quaternion(current.get_column(0).normalized(), x)) * current;
	} else {
		const Vector3 yn = y.normalized();
		desired = Basis(x, yn, x.cross(yn));
	}
	const Basis local = parent_basis.inverse() * desired;
	skeleton->set_bone_pose_rotation(p_bone, local.orthonormalized().get_rotation_quaternion());
}

void DriverBody::_solve(const Limb &p_limb, const Vector3 &p_target, const Vector3 &p_pole) {
	const Vector3 root = skeleton->get_bone_global_pose(p_limb.upper).origin;
	const double a = p_limb.upper_length;
	const double b = p_limb.lower_length;
	Vector3 to_target = p_target - root;
	const double distance = Math::clamp(double(to_target.length()), Math::abs(a - b) + 1e-4, (a + b) * 0.999);
	const Vector3 direction = to_target.normalized();
	Vector3 bend = (p_pole - root) - direction * direction.dot(p_pole - root);
	bend = bend.length() > 1e-5 ? bend.normalized() : UP;
	// Law of cosines: the angle at the root between the target and the middle joint.
	const double cos_root = Math::clamp((a * a + distance * distance - b * b) / (2.0 * a * distance), -1.0, 1.0);
	const double angle = Math::acos(cos_root);
	const Vector3 middle = root + direction * (cos_root * a) + bend * (Math::sin(angle) * a);
	const Vector3 end = root + direction * distance;
	_aim(p_limb.upper, middle - root, Vector3());
	_aim(p_limb.lower, end - middle, Vector3());
}

void DriverBody::_curl(const String &p_side, double p_amount) {
	// Fingers 1-4 bend at three knuckles; the thumb (0) a little.
	static const double KNUCKLE[3] = { 70.0, 80.0, 45.0 };
	for (int finger = 0; finger <= 4; finger++) {
		for (int segment = 0; segment < 3; segment++) {
			const String part = p_side + String("_Finger") + String::num_int64(finger) + (segment == 0 ? String() : String::num_int64(segment));
			const int bone = _bone(part);
			if (bone < 0) {
				continue;
			}
			const double degrees = (finger == 0 ? 10.0 : KNUCKLE[segment]) * p_amount;
			const Quaternion rest = skeleton->get_bone_rest(bone).basis.get_rotation_quaternion();
			// The left hand is the right one mirrored: its bones curl the other way about their Z.
			const double sign = p_side == "L" ? 1.0 : -1.0;
			skeleton->set_bone_pose_rotation(bone, rest * Quaternion(Vector3(0, 0, 1), Math::deg_to_rad(sign * degrees)));
		}
	}
}

Vector3 DriverBody::_follow(const String &p_hinge, const Vector3 &p_point) const {
	// A point on a moving part (pedal, lever): its hinge node sits under the car at the pivot.
	const Node3D *hinge = Object::cast_to<Node3D>(car->get_node_or_null(NodePath(p_hinge)));
	return hinge ? hinge->get_transform().xform(p_point - hinge->get_position()) : p_point;
}

Vector3 DriverBody::_grip(double p_angle_from_top, Vector3 &r_radial, Vector3 &r_toward_driver) const {
	const Transform3D to_car = car->get_global_transform().affine_inverse() * wheel_centre->get_global_transform();
	const Vector3 centre = to_car.origin;
	const Vector3 n = wheel->get_axis().normalized(); // toward the driver
	const Vector3 up = (UP - n * n.dot(UP)).normalized();
	const Vector3 left = n.cross(up);
	const double angle = Math::deg_to_rad(p_angle_from_top);
	r_radial = up * Math::cos(angle) + left * Math::sin(angle);
	r_toward_driver = n;
	return centre + r_radial * wheel_radius;
}

void DriverBody::_process(double p_delta) {
	if (!car || !skeleton || pelvis < 0) {
		return;
	}
	skeleton->reset_bone_poses();

	// --- Seated: lean back, head level and turning a little into the steering.
	const double steer = car->get_steer();
	_rotate_global(pelvis, Basis(Vector3(1, 0, 0), Math::deg_to_rad(-recline)));
	if (neck >= 0) {
		_rotate_global(neck, Basis(Vector3(1, 0, 0), Math::deg_to_rad(recline * 0.5)));
	}
	_rotate_global(head, Basis(UP, Math::deg_to_rad(steer * 12.0)) * Basis(Vector3(1, 0, 0), Math::deg_to_rad(recline * 0.5)));

	// --- Place the body so its eyes are where the cockpit camera looks from.
	const Node3D *eyes = Object::cast_to<Node3D>(car->get_node_or_null("DriverHead"));
	const Vector3 eye_point = eyes ? eyes->get_position() : Vector3(0.35, 1.1, 0.0);
	const Vector3 eye_in_skeleton = skeleton->get_bone_global_pose(head).origin + Vector3(0, 0.04, 0.08);
	const Vector3 eye_in_model = skeleton_in_model.xform(eye_in_skeleton);
	model->set_transform(Transform3D(Basis().scaled(Vector3(body_scale, body_scale, body_scale)), eye_point + seat_offset - eye_in_model * body_scale));
	car_to_skeleton = (model->get_transform() * skeleton_in_model).affine_inverse();
	const Basis car_to_skeleton_basis = car_to_skeleton.basis.orthonormalized();

	// --- Gear changes: the hand nearest the lever goes to the knob. An automatic only for
	// selector moves (P/R/N/D), not its own shifts.
	const int gear = car->get_gear();
	if (gear != last_gear) {
		const bool automatic = car->get_gearbox_mode() == Drivetrain::MODE_AUTOMATIC;
		if (!automatic || gear <= 0 || last_gear <= 0) {
			shift_time = 0.0;
		}
		last_gear = gear;
	}
	shift_time += p_delta;
	double on_lever = 0.0;
	if (shift_time < SHIFT_REACH) {
		on_lever = shift_time / SHIFT_REACH;
	} else if (shift_time < SHIFT_REACH + SHIFT_HOLD) {
		on_lever = 1.0;
	} else if (shift_time < SHIFT_REACH + SHIFT_HOLD + SHIFT_RETURN) {
		on_lever = 1.0 - (shift_time - SHIFT_REACH - SHIFT_HOLD) / SHIFT_RETURN;
	}
	on_lever = on_lever * on_lever * (3.0 - 2.0 * on_lever);

	// --- Hands on the wheel at 9 and 3, turning with it.
	if (wheel && wheel_centre) {
		const double turn = Math::clamp(steer * wheel->get_lock_degrees() * 0.5, -MAX_HAND_TURN, MAX_HAND_TURN);
		for (int s = 0; s < 2; s++) {
			const double side = s == 0 ? 1.0 : -1.0; // +X is the driver's left
			Vector3 radial, toward_driver;
			const Vector3 grip = _grip(side * grip_angle + turn, radial, toward_driver);
			// A real grip: wrist just behind and outside the rim, fingers reaching forward round
			// it, knuckles toward the driver, thumb along the rim.
			Vector3 wrist = grip + toward_driver * 0.07 + radial * 0.025;
			Vector3 hand_x = -toward_driver - radial * 0.25;
			Vector3 back_of_hand = radial * 0.6 + toward_driver * 0.8;
			double curl = 1.0;
			if (s == shift_hand && on_lever > 0.0 && knob != Vector3()) {
				const Vector3 knob_point = _follow("GearLeverPivot", knob);
				const Vector3 knob_wrist = knob_point + UP * 0.06 - FORWARD * 0.05;
				wrist = wrist.lerp(knob_wrist, on_lever);
				hand_x = hand_x.lerp(FORWARD - UP * 0.6, on_lever);
				back_of_hand = back_of_hand.lerp(UP + Vector3(side * 0.3, 0, 0), on_lever);
				curl = Math::lerp(1.0, 0.75, on_lever);
			}
			const Vector3 shoulder_side(side, 0, 0);
			const Vector3 target = car_to_skeleton.xform(wrist);
			const Vector3 elbow_pole = car_to_skeleton.xform(wrist + shoulder_side * 0.5 - UP * 0.9 + toward_driver * 0.6);
			_solve(arm[s], target, elbow_pole);
			_aim(hand[s], car_to_skeleton_basis.xform(hand_x), car_to_skeleton_basis.xform(back_of_hand));
			_curl(SIDE[s], curl);
		}
	}

	// --- Feet: right on the throttle or brake, left on the clutch or the footrest.
	right_foot = Math::move_toward(right_foot, car->get_brake() > 0.05 && car->get_throttle() < 0.05 ? 1.0 : 0.0, p_delta / FOOT_SWAP_SECONDS);
	const bool has_clutch = clutch_pad != Vector3();
	left_foot = Math::move_toward(left_foot, has_clutch && car->get_clutch_pedal() > 0.03 ? 1.0 : 0.0, p_delta / FOOT_SWAP_SECONDS);
	const Vector3 throttle_point = _follow("ThrottlePedalHinge", throttle_pad);
	const Vector3 brake_point = _follow("BrakePedalHinge", brake_pad);
	const Vector3 clutch_point = has_clutch ? _follow("ClutchPedalHinge", clutch_pad) : foot_rest;
	const Vector3 balls[2] = {
		foot_rest.lerp(clutch_point, left_foot) + UP * (0.05 * Math::sin(Math::PI * left_foot)),
		throttle_point.lerp(brake_point, right_foot) + UP * (0.06 * Math::sin(Math::PI * right_foot)),
	};
	const Vector3 foot_x = Vector3(0, 0.55, 0.85).normalized(); // toes forward and up the pedal face
	for (int s = 0; s < 2; s++) {
		const double side = s == 0 ? 1.0 : -1.0;
		const Vector3 ankle = balls[s] - foot_x * 0.12 + UP * 0.015;
		// Knees forward under the steering wheel, a little apart.
		const Vector3 knee_pole = ankle + UP * 0.5 + FORWARD * 0.6 + Vector3(side * 0.15, 0, 0);
		_solve(leg[s], car_to_skeleton.xform(ankle), car_to_skeleton.xform(knee_pole));
		_aim(foot[s], car_to_skeleton_basis.xform(foot_x), car_to_skeleton_basis.xform(Vector3(0, -foot_x.z, foot_x.y)));
	}
}

void DriverBody::_bind_methods() {
	ClassDB::bind_method(D_METHOD("_setup"), &DriverBody::_setup);
	ClassDB::bind_method(D_METHOD("set_body", "scene"), &DriverBody::set_body);
	ClassDB::bind_method(D_METHOD("get_body"), &DriverBody::get_body);
	ClassDB::bind_method(D_METHOD("set_body_scale", "scale"), &DriverBody::set_body_scale);
	ClassDB::bind_method(D_METHOD("get_body_scale"), &DriverBody::get_body_scale);
	ClassDB::bind_method(D_METHOD("set_recline", "degrees"), &DriverBody::set_recline);
	ClassDB::bind_method(D_METHOD("get_recline"), &DriverBody::get_recline);
	ClassDB::bind_method(D_METHOD("set_wheel_radius", "radius"), &DriverBody::set_wheel_radius);
	ClassDB::bind_method(D_METHOD("get_wheel_radius"), &DriverBody::get_wheel_radius);
	ClassDB::bind_method(D_METHOD("set_grip_angle", "degrees"), &DriverBody::set_grip_angle);
	ClassDB::bind_method(D_METHOD("get_grip_angle"), &DriverBody::get_grip_angle);
	ClassDB::bind_method(D_METHOD("set_throttle_pad", "point"), &DriverBody::set_throttle_pad);
	ClassDB::bind_method(D_METHOD("get_throttle_pad"), &DriverBody::get_throttle_pad);
	ClassDB::bind_method(D_METHOD("set_brake_pad", "point"), &DriverBody::set_brake_pad);
	ClassDB::bind_method(D_METHOD("get_brake_pad"), &DriverBody::get_brake_pad);
	ClassDB::bind_method(D_METHOD("set_clutch_pad", "point"), &DriverBody::set_clutch_pad);
	ClassDB::bind_method(D_METHOD("get_clutch_pad"), &DriverBody::get_clutch_pad);
	ClassDB::bind_method(D_METHOD("set_foot_rest", "point"), &DriverBody::set_foot_rest);
	ClassDB::bind_method(D_METHOD("get_foot_rest"), &DriverBody::get_foot_rest);
	ClassDB::bind_method(D_METHOD("set_knob", "point"), &DriverBody::set_knob);
	ClassDB::bind_method(D_METHOD("get_knob"), &DriverBody::get_knob);
	ClassDB::bind_method(D_METHOD("set_seat_offset", "offset"), &DriverBody::set_seat_offset);
	ClassDB::bind_method(D_METHOD("get_seat_offset"), &DriverBody::get_seat_offset);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "body", PROPERTY_HINT_RESOURCE_TYPE, "PackedScene"), "set_body", "get_body");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "body_scale", PROPERTY_HINT_RANGE, "0.5,2,0.01"), "set_body_scale", "get_body_scale");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "recline", PROPERTY_HINT_RANGE, String::utf8("0,40,0.5,suffix:°")), "set_recline", "get_recline");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "wheel_radius", PROPERTY_HINT_RANGE, "0.1,0.3,0.005,suffix:m"), "set_wheel_radius", "get_wheel_radius");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "grip_angle", PROPERTY_HINT_RANGE, String::utf8("30,130,1,suffix:°")), "set_grip_angle", "get_grip_angle");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "throttle_pad", PROPERTY_HINT_NONE, "suffix:m"), "set_throttle_pad", "get_throttle_pad");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "brake_pad", PROPERTY_HINT_NONE, "suffix:m"), "set_brake_pad", "get_brake_pad");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "clutch_pad", PROPERTY_HINT_NONE, "suffix:m"), "set_clutch_pad", "get_clutch_pad");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "foot_rest", PROPERTY_HINT_NONE, "suffix:m"), "set_foot_rest", "get_foot_rest");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "knob", PROPERTY_HINT_NONE, "suffix:m"), "set_knob", "get_knob");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "seat_offset", PROPERTY_HINT_NONE, "suffix:m"), "set_seat_offset", "get_seat_offset");
}
