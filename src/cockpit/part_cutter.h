#pragma once

#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/variant/typed_array.hpp>

// Cuts a piece out of a car model whose parts are merged into a few big meshes (one mesh per
// material, as many game-ready models are): a steering wheel inside the whole interior, one
// wheel out of a mesh holding all four, the left indicator out of a lens covering both sides.
// Put it directly under the car; its position is the piece's pivot (car space: +X left, +Y up,
// +Z forward). When the game starts, every triangle of `parts` whose centre lies inside
// `cut_box` (car space) moves to a new mesh under this node, so the piece now moves with it.
// Other components then treat this node as the part: a SteeringWheelRotator or GaugeNeedle as
// its child turns it, a CarLight, CarOpening or WheelMeshes can take its "Piece" mesh.
// Cutters run in tree order, so a later cutter can cut from what an earlier one left.
class PartCutter : public godot::Node3D {
	GDCLASS(PartCutter, godot::Node3D)

public:
	void _ready() override;

	void set_parts(const godot::TypedArray<godot::NodePath> &p_value) { parts = p_value; }
	godot::TypedArray<godot::NodePath> get_parts() const { return parts; }
	void set_cut_box(const godot::AABB &p_value) { cut_box = p_value; }
	godot::AABB get_cut_box() const { return cut_box; }
	int get_cut_triangles() const { return cut_triangles; }

protected:
	static void _bind_methods();

private:
	godot::TypedArray<godot::NodePath> parts;
	godot::AABB cut_box;
	int cut_triangles = 0;
};
