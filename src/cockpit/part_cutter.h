#pragma once

#include <godot_cpp/classes/material.hpp>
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
	// Only parts of the model that lie entirely inside the box (a seat or dashboard that merely
	// passes through it is left alone). Off: every triangle whose centre is inside.
	// The box turned about its centre (degrees, Euler XYZ like a node's rotation): for parts
	// that sit at an angle, e.g. a steering wheel on a raked column. Not with whole_parts.
	void set_cut_tilt(const godot::Vector3 &p_value) { cut_tilt = p_value; }
	godot::Vector3 get_cut_tilt() const { return cut_tilt; }
	// > 0: cut a round disc / cylinder of this radius about the box's centre, its length the
	// box's Z (tilted with it), e.g. a steering wheel without the dashboard at the box's corners.
	void set_cut_radius(double p_value) { cut_radius = p_value; }
	double get_cut_radius() const { return cut_radius; }
	void set_whole_parts(bool p_value) { whole_parts = p_value; }
	bool get_whole_parts() const { return whole_parts; }
	// Optional material for the piece cut from each of `parts` (same order; null keeps the model's).
	void set_piece_materials(const godot::TypedArray<godot::Material> &p_value) { piece_materials = p_value; }
	godot::TypedArray<godot::Material> get_piece_materials() const { return piece_materials; }

protected:
	static void _bind_methods();

private:
	godot::TypedArray<godot::NodePath> parts;
	godot::AABB cut_box;
	bool whole_parts = false;
	godot::Vector3 cut_tilt;
	double cut_radius = 0.0;
	godot::TypedArray<godot::Material> piece_materials;
	int cut_triangles = 0;
};
