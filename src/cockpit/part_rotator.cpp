#include "cockpit/part_rotator.h"

#include "vehicle/car_controller.h"

using namespace godot;

bool PartRotator::setup(Node3D *p_part) {
	part = p_part;
	car = CarController::find_from(p_part);
	if (!part || !car) {
		return false;
	}

	const Transform3D car_inverse = car->get_global_transform().affine_inverse();
	rest = car_inverse * part->get_global_transform();
	const Node3D *parent = Object::cast_to<Node3D>(part->get_parent());
	const Transform3D parent_to_car = parent ? car_inverse * parent->get_global_transform() : car_inverse;
	parent_to_car_inverse = parent_to_car.affine_inverse();

	// Turned every rendered frame, so it must not be smoothed between physics ticks.
	part->set_physics_interpolation_mode(Node::PHYSICS_INTERPOLATION_MODE_OFF);
	return true;
}

void PartRotator::apply(const Vector3 &p_axis, double p_angle) const {
	if (!part) {
		return;
	}
	const Transform3D turned(Basis(p_axis.normalized(), p_angle) * rest.basis, rest.origin);
	part->set_transform(parent_to_car_inverse * turned);
}
