#include "cockpit/gear_lever.h"

#include <vector>

#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/core/math.hpp>

#include "cockpit/mesh_split.h"
#include "vehicle/car_controller.h"

using namespace godot;

void GearLever::_ready() {
	car = CarController::find_from(this);
	ERR_FAIL_NULL_MSG(car, "GearLever must be inside a CarController.");
	// The car is still adding its children right now, so build the lever once the tree is ready.
	call_deferred("_setup");
}

void GearLever::_setup() {
	// The moving part hangs from a pivot node directly under the car, so it can be turned in car space.
	lever = memnew(Node3D);
	lever->set_name("GearLeverPivot");
	lever->set_physics_interpolation_mode(PHYSICS_INTERPOLATION_MODE_OFF);
	car->add_child(lever);
	lever->set_transform(Transform3D(Basis(), pivot));

	const Transform3D car_inverse = car->get_global_transform().affine_inverse();
	// A part is the lever's mesh, or a node holding them (a PartCutter's pieces).
	std::vector<MeshInstance3D *> meshes;
	for (int p = 0; p < parts.size(); p++) {
		Node *node = get_node_or_null(parts[p]);
		MeshInstance3D *mesh = Object::cast_to<MeshInstance3D>(node);
		if (mesh && mesh->get_mesh().is_valid()) {
			meshes.push_back(mesh);
		} else if (node) {
			const TypedArray<Node> found = node->find_children("*", "MeshInstance3D", true, false);
			for (int k = 0; k < found.size(); k++) {
				meshes.push_back(Object::cast_to<MeshInstance3D>(found[k]));
			}
		} else {
			WARN_PRINT(vformat("GearLever: %s not found.", parts[p]));
		}
	}
	for (MeshInstance3D *part : meshes) {
		if (split_height < 0.0) {
			part->reparent(lever, true);
			continue;
		}

		// Only the part above split_height moves with the lever; the boot below stays put.
		Ref<ArrayMesh> moving_mesh;
		Ref<ArrayMesh> still_mesh;
		const double height = split_height;
		split_mesh(part->get_mesh(), car_inverse * part->get_global_transform(),
				[height](const Vector3 &p_centre) { return p_centre.y > height; }, moving_mesh, still_mesh);

		MeshInstance3D *moving_part = memnew(MeshInstance3D);
		moving_part->set_name(String(part->get_name()) + "_moving");
		moving_part->set_mesh(moving_mesh);
		moving_part->set_physics_interpolation_mode(PHYSICS_INTERPOLATION_MODE_OFF);
		lever->add_child(moving_part);
		moving_part->set_global_transform(part->get_global_transform());
		part->set_mesh(still_mesh);
	}
}

Vector2 GearLever::_gate_position(int p_gear) const {
	// Names this gear can have in the pattern: "R", the number, and for an automatic's
	// selector "D" (any forward gear), "N" and "P" (neutral, parked with the engine off).
	PackedStringArray names;
	const bool automatic = car && car->get_gearbox_mode() == Drivetrain::MODE_AUTOMATIC;
	if (automatic) {
		// An automatic's lever only moves between P / R / N / D (the selector, not the gear
		// engaged, and not the hold positions, which are buttons).
		const String selector = car->get_selector_text();
		names.push_back(selector.is_valid_int() ? String("D") : selector);
		if (selector == "P") {
			names.push_back("N");
		}
	} else if (p_gear < 0) {
		names.push_back("R");
	} else if (p_gear == 0) {
		names.push_back(car && !car->is_engine_running() ? "P" : "N");
		names.push_back("N");
	} else {
		names.push_back(String::num_int64(p_gear));
		names.push_back("D");
	}
	const PackedStringArray rows = pattern.split("/");
	for (const String &name : names) {
		for (int r = 0; r < rows.size(); r++) {
			const PackedStringArray columns = rows[r].split(",");
			for (int c = 0; c < columns.size(); c++) {
				if (columns[c].strip_edges() == name) {
					// Columns centred on the neutral line; rows spread from +1 (top, pushed
					// forward) to -1 (bottom, pulled back).
					const double column = c - (columns.size() - 1) * 0.5;
					const double row = rows.size() == 1 ? 0.0 : 1.0 - 2.0 * r / (rows.size() - 1);
					return Vector2(column, row);
				}
			}
		}
	}
	return Vector2(); // neutral
}

int GearLever::_gate_row(int p_gear) const {
	const Vector2 cell = _gate_position(p_gear);
	const PackedStringArray rows = pattern.split("/");
	if (rows.size() < 2 || pattern.contains(",")) {
		return -1;
	}
	// _gate_position gives row +1 (top) .. -1 (bottom); back to an index.
	return int(Math::round((1.0 - cell.y) * 0.5 * (rows.size() - 1)));
}

double GearLever::_row_y(int p_row) const {
	const int count = pattern.split("/").size();
	return count < 2 ? 0.0 : 1.0 - 2.0 * p_row / (count - 1);
}

void GearLever::_process(double p_delta) {
	if (!car || !lever) {
		return;
	}

	// A one-column automatic selector with a stepped gate: travel along the rows, each step
	// back (or forward) then sideways into that row's notch.
	const int target_row = _gate_row(car->get_gear());
	if (target_row >= 0 && stagger.size() > 0) {
		if (row_position < 0.0) {
			row_position = target_row;
		}
		row_position = Math::move_toward(row_position, double(target_row), move_speed * 0.5 * p_delta);
		const int from = int(Math::floor(row_position));
		const double t = row_position - from;
		auto offset = [this](int p_row) { return p_row >= 0 && p_row < stagger.size() ? double(stagger[p_row]) : 0.0; };
		// Within a step: the first 60 % is the pull along the slot, the rest the slide sideways.
		const double along = Math::min(t / 0.6, 1.0);
		const double across = Math::clamp((t - 0.6) / 0.4, 0.0, 1.0);
		position.y = Math::lerp(_row_y(from), _row_y(from + 1), along);
		position.x = Math::lerp(offset(from), offset(from + 1), across);
		const Basis lean = Basis(Vector3(0, 0, 1), Math::deg_to_rad(position.x * side_angle)) *
				Basis(Vector3(1, 0, 0), Math::deg_to_rad(position.y * throw_angle));
		lever->set_basis(lean);
		return;
	}

	// Like a real H-pattern: to change column, come back to the neutral line first.
	const Vector2 target = _gate_position(car->get_gear());
	const double step = move_speed * p_delta;
	if (Math::abs(position.x - target.x) > 0.001) {
		if (Math::abs(position.y) > 0.001) {
			position.y = Math::move_toward(double(position.y), 0.0, step);
		} else {
			position.x = Math::move_toward(double(position.x), double(target.x), step);
		}
	} else {
		position.y = Math::move_toward(double(position.y), double(target.y), step);
	}

	// Columns to the driver's left lean the knob toward +X; forward rows toward +Z.
	const Basis lean = Basis(Vector3(0, 0, 1), Math::deg_to_rad(position.x * side_angle)) *
			Basis(Vector3(1, 0, 0), Math::deg_to_rad(position.y * throw_angle));
	lever->set_basis(lean);
}

void GearLever::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_parts", "parts"), &GearLever::set_parts);
	ClassDB::bind_method(D_METHOD("get_parts"), &GearLever::get_parts);
	ClassDB::bind_method(D_METHOD("set_pivot", "pivot"), &GearLever::set_pivot);
	ClassDB::bind_method(D_METHOD("get_pivot"), &GearLever::get_pivot);
	ClassDB::bind_method(D_METHOD("set_split_height", "height"), &GearLever::set_split_height);
	ClassDB::bind_method(D_METHOD("get_split_height"), &GearLever::get_split_height);
	ClassDB::bind_method(D_METHOD("set_pattern", "pattern"), &GearLever::set_pattern);
	ClassDB::bind_method(D_METHOD("get_pattern"), &GearLever::get_pattern);
	ClassDB::bind_method(D_METHOD("set_side_angle", "degrees"), &GearLever::set_side_angle);
	ClassDB::bind_method(D_METHOD("get_side_angle"), &GearLever::get_side_angle);
	ClassDB::bind_method(D_METHOD("set_stagger", "columns"), &GearLever::set_stagger);
	ClassDB::bind_method(D_METHOD("get_stagger"), &GearLever::get_stagger);
	ClassDB::bind_method(D_METHOD("set_throw_angle", "degrees"), &GearLever::set_throw_angle);
	ClassDB::bind_method(D_METHOD("get_throw_angle"), &GearLever::get_throw_angle);
	ClassDB::bind_method(D_METHOD("_setup"), &GearLever::_setup);

	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "parts", PROPERTY_HINT_ARRAY_TYPE, "NodePath"), "set_parts", "get_parts");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "pivot", PROPERTY_HINT_NONE, "suffix:m"), "set_pivot", "get_pivot");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "split_height", PROPERTY_HINT_RANGE, "-1,3,0.005,suffix:m"), "set_split_height", "get_split_height");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "pattern"), "set_pattern", "get_pattern");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "side_angle", PROPERTY_HINT_RANGE, String::utf8("0,45,0.5,suffix:°")), "set_side_angle", "get_side_angle");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_FLOAT64_ARRAY, "stagger"), "set_stagger", "get_stagger");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "throw_angle", PROPERTY_HINT_RANGE, String::utf8("0,45,0.5,suffix:°")), "set_throw_angle", "get_throw_angle");
}
