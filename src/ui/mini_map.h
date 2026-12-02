#pragma once

#include <vector>

#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/image_texture.hpp>
#include <godot_cpp/classes/input_event.hpp>

#include "core/node_ref.h"
#include "vehicle/car_controller.h"

class Road;

// HUD mini map: a round map of the road around the car, drawn from the map's Road (the
// first node in the "roads" group). Styles (F5 cycles, saved in the settings):
//   around the car  heading-up, zooming out with speed, like a car's navigation screen;
//   whole route     the full loop north-up with the car on it;
//   off.
// Under the roads, the land in shaded relief (from the map's RoadTerrain, "terrain" group):
// green valleys, tan slopes, grey rock, lit from the north-west. The road is drawn by zone
// (village streets pale, highway wider and blue-grey, mountain roads warm), the car as an
// arrow, a compass ring round the rim, and below it the zone, altitude and heading.
class MiniMap : public godot::Control {
	GDCLASS(MiniMap, godot::Control)

public:
	enum Style {
		STYLE_LOCAL,
		STYLE_ROUTE,
		STYLE_OFF,
	};

	void _enter_tree() override;
	void _ready() override;
	void _process(double p_delta) override;
	void _draw() override;
	void _unhandled_input(const godot::Ref<godot::InputEvent> &p_event) override;

	void set_car(CarController *p_car) { car_ref.set(p_car); }
	CarController *get_car() const { return car_ref.get(); }
	void set_style(Style p_value);
	Style get_style() const { return style; }

protected:
	static void _bind_methods();

private:
	struct Point {
		godot::Vector2 position; // world x, z
		float width; // m of road surface
		int kind;
		bool start = false; // the first point of a road
		int road = 0; // which road (its village name)
	};
	std::vector<godot::String> village_names;
	bool _refresh_road();
	void _build_relief();
	godot::String _zone_name() const;
	void draw_style_box_rect(const godot::Rect2 &p_rect);

	NodeRef<CarController> car_ref;
	NodeRef<Road> road_ref;
	Style style = STYLE_LOCAL;
	std::vector<Point> points;
	godot::Rect2 route_bounds;
	double view_radius = 150.0; // m shown from the centre to the rim (local style)
	godot::Ref<godot::ImageTexture> relief;
	godot::Rect2 relief_rect; // world x, z covered by the relief image
	bool relief_tried = false;
};

VARIANT_ENUM_CAST(MiniMap::Style);
