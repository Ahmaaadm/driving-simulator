#pragma once

#include <vector>

#include <godot_cpp/classes/light3d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/classes/static_body3d.hpp>

#include "core/node_ref.h"

class Road;

// A paved place beside a road: a car park, a petrol station, a viewpoint or a village square.
// It places itself from its `road`: `along` m down it, on `side` (+1 right, -1 left of the
// road's direction), `size` = (length along the road, depth away from it) m; side 0 puts it
// straight ahead of the road's end (a square at a dead end). Level with the road where it
// meets it; RoadTerrain levels the ground under it ("flat_areas" group).
// It builds the slab (asphalt for the cars), kerbs, painted bays along the far side, a few
// parked cars, a blue P sign with its `title`, and a lamp that lights at dusk. Styles add:
//   fuel       a canopy over two pump islands and a shop;
//   viewpoint  a railing along the far edge and benches;
//   square     a fountain in the middle.
class ParkingLot : public godot::Node3D {
	GDCLASS(ParkingLot, godot::Node3D)

public:
	enum Style {
		STYLE_PARKING,
		STYLE_FUEL,
		STYLE_VIEWPOINT,
		STYLE_SQUARE,
	};

	void _enter_tree() override;
	void _ready() override;

	void set_road(const godot::NodePath &p_value) { road = p_value; }
	godot::NodePath get_road() const { return road; }
	void set_along(double p_value) { along = p_value; }
	double get_along() const { return along; }
	void set_side(int p_value) { side = p_value; }
	int get_side() const { return side; }
	void set_size(const godot::Vector2 &p_value) { size = p_value; }
	godot::Vector2 get_size() const { return size; }
	void set_style(Style p_value) { style = p_value; }
	Style get_style() const { return style; }
	void set_title(const godot::String &p_value) { title = p_value; }
	godot::String get_title() const { return title; }
	void set_cars(int p_value) { cars = p_value; }
	int get_cars() const { return cars; }
	void set_seed(int p_value) { seed = p_value; }
	int get_seed() const { return seed; }

	// For the terrain and the map: the lot's level rectangle (global transform, half size).
	godot::Vector2 get_half_size() const { return size * 0.5; }
	void set_night(bool p_night);

protected:
	static void _bind_methods();

private:
	void _place();
	void _build();
	godot::Node3D *_box(godot::Node3D *p_parent, const godot::Vector3 &p_size, const godot::Transform3D &p_at, const godot::Ref<godot::Material> &p_material, bool p_solid);

	godot::NodePath road;
	double along = 0.0;
	int side = 1;
	godot::Vector2 size = godot::Vector2(30.0, 16.0);
	Style style = STYLE_PARKING;
	godot::String title;
	int cars = 4;
	int seed = 1;

	godot::Node3D *built = nullptr;
	godot::StaticBody3D *body = nullptr;
	std::vector<godot::ObjectID> lights;
	godot::Ref<godot::StandardMaterial3D> glow;
	bool night = false;
};

VARIANT_ENUM_CAST(ParkingLot::Style);
