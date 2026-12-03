#pragma once

#include <vector>

#include <godot_cpp/classes/material.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/variant/packed_vector4_array.hpp>

class Road;

// Countryside around a Road: a square of terrain `size` m wide, flat under the road and
// rising into rolling hills (`hill_height`) away from it, so the road sits in the landscape
// rather than on it, plus trees (conifers) kept `tree_clearance` m back from the road. Trees
// near the road (within `tree_collision_distance`) are solid. The ground is grass for the cars
// ("surface" / "grip" metadata, grip 0.5), turning to rock on steep slopes.
// `peaks` raise mountains: (x, z, height, radius) each, in this node's space; the road cuts
// into their sides. Where road legs pass close (hairpins), the ground between them follows
// both, so the hillside steps up from one leg to the next.
class RoadTerrain : public godot::Node3D {
	GDCLASS(RoadTerrain, godot::Node3D)

public:
	void _enter_tree() override;
	void _ready() override;

	void rebuild();
	double get_height(double p_x, double p_z) const; // terrain height at a point (local space)
	bool is_built() const { return grid > 0; }

	void set_road(const godot::NodePath &p_value) { road = p_value; }
	godot::NodePath get_road() const { return road; }
	void set_size(double p_value) { size = p_value; }
	double get_size() const { return size; }
	void set_cell(double p_value) { cell = godot::Math::max(1.0, p_value); }
	double get_cell() const { return cell; }
	void set_hill_height(double p_value) { hill_height = p_value; }
	double get_hill_height() const { return hill_height; }
	void set_tree_count(int p_value) { tree_count = p_value; }
	int get_tree_count() const { return tree_count; }
	void set_tree_clearance(double p_value) { tree_clearance = p_value; }
	double get_tree_clearance() const { return tree_clearance; }
	void set_tree_collision_distance(double p_value) { tree_collision_distance = p_value; }
	double get_tree_collision_distance() const { return tree_collision_distance; }
	void set_peaks(const godot::PackedVector4Array &p_value) { peaks = p_value; }
	godot::PackedVector4Array get_peaks() const { return peaks; }
	void set_seed(int p_value) { seed = p_value; }
	int get_seed() const { return seed; }

protected:
	static void _bind_methods();

private:
	struct Nearest {
		double distance = 1e9; // horizontal, to the road's centre line
		double height = 0.0; // road centre height there
		double outer = 7.5; // the road's half width there (to the verge edge)
		double flat = 0.0; // extra level ground the road wants there
		double drop = 0.75; // how far below the road the ground meets it
		double blended = 0.0; // road height weighted over every leg nearby
		double side_height = 0.0; // height of the verge edge on the side we are on
	};
	void _carve(Road *p_road);
	Nearest _nearest(double p_x, double p_z) const;
	void _build_trees(godot::Node3D *p_root);
	bool _in_flat(double p_x, double p_z, double p_margin) const;
	struct Flat {
		godot::Transform3D to_area; // terrain space -> the area's own
		godot::Vector2 half;
		double top;
		godot::Vector3 origin, normal; // the slab's plane, terrain space
	};
	std::vector<Flat> flats;

	godot::NodePath road;
	double size = 1800.0;
	double cell = 4.0;
	double hill_height = 35.0;
	int tree_count = 3000;
	double tree_clearance = 12.0;
	double tree_collision_distance = 60.0;
	int seed = 7;
	double valley_floor = 0.0; // the road's mean height, for the ground's colours
	void _build_far_range(godot::Node3D *p_root, const godot::Ref<godot::Material> &p_material);
	godot::PackedVector4Array peaks;

	// Road centre line (local xz + height) in buckets for fast nearest searches.
	struct Point {
		double x, z, y;
		double outer, flat, drop;
		double rx, rz; // the road's right, horizontal unit
		double left, right; // heights of the verge edges (banking, kerbs and verges included)
	};
	std::vector<Point> line;
	std::vector<std::vector<int>> buckets;
	int bucket_count = 0;
	double bucket_size = 40.0;
	std::vector<float> heights; // the grid, (n+1)^2
	int grid = 0;
};
