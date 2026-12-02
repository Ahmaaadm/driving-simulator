#pragma once

#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/variant/typed_array.hpp>

class CarController;

// Body component: moves a car model's window glass, bonnet or trunk lid (its meshes, `parts`)
// as CarBody opens and closes it. All values are in car space (+X left, +Y up, +Z forward):
//   a window slides by `slide` (down into the door), a lid turns `angle` degrees about
//   `axis` through its hinge `pivot`. Both can be used together. `rest_offset` moves the part
//   when closed (a model shipped with a window half down); `follow` rides on another opening
//   (a door's window moves with the door).
// Lids move with an ease (lifted and let down by hand), windows at the motor's steady speed.
class CarOpening : public godot::Node3D {
	GDCLASS(CarOpening, godot::Node3D)

public:
	enum Kind {
		KIND_DRIVER_WINDOW,
		KIND_PASSENGER_WINDOW,
		KIND_BONNET,
		KIND_TRUNK,
		KIND_DRIVER_DOOR,
	};

	void _ready() override;
	void _process(double p_delta) override;

	void set_kind(Kind p_value) { kind = p_value; }
	Kind get_kind() const { return kind; }
	void set_parts(const godot::TypedArray<godot::NodePath> &p_value) { parts = p_value; }
	godot::TypedArray<godot::NodePath> get_parts() const { return parts; }
	void set_pivot(const godot::Vector3 &p_value) { pivot = p_value; }
	godot::Vector3 get_pivot() const { return pivot; }
	void set_axis(const godot::Vector3 &p_value) { axis = p_value; }
	godot::Vector3 get_axis() const { return axis; }
	void set_angle(double p_value) { angle = p_value; }
	double get_angle() const { return angle; }
	void set_slide(const godot::Vector3 &p_value) { slide = p_value; }
	godot::Vector3 get_slide() const { return slide; }
	void set_rest_offset(const godot::Vector3 &p_value) { rest_offset = p_value; }
	godot::Vector3 get_rest_offset() const { return rest_offset; }
	void set_follow(const godot::NodePath &p_value) { follow = p_value; }
	godot::NodePath get_follow() const { return follow; }
	godot::Node3D *get_hinge() const { return hinge; }

protected:
	static void _bind_methods();

private:
	void _setup();

	Kind kind = KIND_DRIVER_WINDOW;
	godot::TypedArray<godot::NodePath> parts;
	godot::Vector3 pivot;
	godot::Vector3 axis = godot::Vector3(1, 0, 0);
	double angle = 0.0; // degrees when fully open
	godot::Vector3 slide; // m when fully open
	godot::Vector3 rest_offset; // m: where the part sits when closed, from its place in the model
	godot::NodePath follow; // another CarOpening this one rides on (a window in a door)
	godot::Vector3 base; // car-space origin of the hinge's parent (follow's pivot)

	CarController *car = nullptr;
	godot::Node3D *hinge = nullptr;
	double shown = -1.0;
};

VARIANT_ENUM_CAST(CarOpening::Kind);
