#include "ui/mini_map.h"

#include <functional>

#include <godot_cpp/classes/font.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/theme_db.hpp>
#include <godot_cpp/core/math.hpp>

#include "core/settings.h"
#include "world/road.h"
#include "world/road_terrain.h"

#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/style_box_flat.hpp>

using namespace godot;

namespace {
constexpr double NEAR_RADIUS = 110.0; // m to the rim when slow
constexpr double FAR_RADIUS = 380.0; // m to the rim at speed
constexpr double ZOOM_SPEED = 33.0; // m/s at which it is fully zoomed out

Color zone_color(int p_kind) {
	switch (p_kind) {
		case Road::KIND_VILLAGE:
			return Color(0.92, 0.9, 0.85);
		case Road::KIND_HIGHWAY:
			return Color(0.62, 0.74, 0.9);
		case Road::KIND_MOUNTAIN:
			return Color(0.95, 0.78, 0.55);
		default:
			return Color(0.85, 0.86, 0.82);
	}
}

// The part of segment a-b inside a circle of radius r round the origin; false if none.
bool clip_to_circle(Vector2 &r_a, Vector2 &r_b, double p_r) {
	const Vector2 d = r_b - r_a;
	const double a = d.dot(d);
	if (a < 1e-12) {
		return r_a.length() <= p_r;
	}
	const double b = 2.0 * r_a.dot(d);
	const double c = r_a.dot(r_a) - p_r * p_r;
	const double disc = b * b - 4.0 * a * c;
	if (disc <= 0.0) {
		return false;
	}
	const double s = Math::sqrt(disc);
	const double t0 = Math::max(0.0, (-b - s) / (2.0 * a));
	const double t1 = Math::min(1.0, (-b + s) / (2.0 * a));
	if (t0 >= t1) {
		return false;
	}
	const Vector2 start = r_a;
	r_a = start + d * t0;
	r_b = start + d * t1;
	return true;
}
} // namespace

void MiniMap::_enter_tree() {
	add_to_group("minimap");
}

void MiniMap::_ready() {
	set_mouse_filter(MOUSE_FILTER_IGNORE);
	style = Style(int(settings::load("hud", "minimap", int(STYLE_LOCAL))));
}

void MiniMap::set_style(Style p_value) {
	style = p_value;
	settings::save("hud", "minimap", int(style));
	queue_redraw();
}

void MiniMap::_unhandled_input(const Ref<InputEvent> &p_event) {
	if (p_event->is_action_pressed("toggle_minimap")) {
		set_style(Style((int(style) + 1) % 3));
		get_viewport()->set_input_as_handled();
	}
}

bool MiniMap::_refresh_road() {
	// Every road on the map (the "roads" group), each its own line; built once they exist.
	if (!points.empty()) {
		return true;
	}
	village_names.clear();
	for (Variant node : get_tree()->get_nodes_in_group("roads")) {
		Road *road = Object::cast_to<Road>(node);
		if (!road || road->get_samples().empty()) {
			continue;
		}
		if (!road_ref.get()) {
			road_ref.set(road);
		}
		const int index = int(village_names.size());
		village_names.push_back(road->get_village_name());
		const std::vector<Road::Sample> &samples = road->get_samples();
		const Transform3D to_world = road->get_global_transform();
		const int first = int(points.size());
		// Every other cross-section is plenty at map scale.
		for (int i = 0; i < int(samples.size()); i += 2) {
			const Vector3 p = to_world.xform(samples[i].position);
			points.push_back({ Vector2(p.x, p.z), float(samples[i].paved() * 2.0), int(samples[i].kind), i == 0, index });
		}
		if (road->get_closed()) {
			Point closing = points[first];
			closing.start = false;
			points.push_back(closing);
		} else {
			const Vector3 p = to_world.xform(samples.back().position);
			points.push_back({ Vector2(p.x, p.z), float(samples.back().paved() * 2.0), int(samples.back().kind), false, index });
		}
	}
	if (points.empty()) {
		return false;
	}
	route_bounds = Rect2(points[0].position, Vector2());
	for (const Point &point : points) {
		route_bounds.expand_to(point.position);
	}
	return true;
}

void MiniMap::_build_relief() {
	RoadTerrain *terrain = Object::cast_to<RoadTerrain>(get_tree()->get_first_node_in_group("terrain"));
	if (!terrain) {
		relief_tried = true; // a map without terrain: plain disc
		return;
	}
	if (!terrain->is_built() || points.empty()) {
		return; // try again next frame
	}
	relief_tried = true;
	// The route's surroundings, at a few metres a pixel.
	const double margin = 600.0;
	relief_rect = route_bounds.grow(margin);
	const int size = 1536;
	const double step_x = relief_rect.size.x / size, step_z = relief_rect.size.y / size;
	const Transform3D to_local = terrain->get_global_transform().affine_inverse();
	std::vector<float> height(size * size);
	for (int j = 0; j < size; j++) {
		for (int i = 0; i < size; i++) {
			const Vector3 local = to_local.xform(Vector3(relief_rect.position.x + (i + 0.5) * step_x, 0.0, relief_rect.position.y + (j + 0.5) * step_z));
			height[j * size + i] = float(terrain->get_height(local.x, local.z));
		}
	}
	Ref<Image> image = Image::create_empty(size, size, false, Image::FORMAT_RGBA8);
	// Light from the north-west, high: north is +Z, west is +X.
	const Vector3 light = Vector3(0.6, 1.2, 0.6).normalized();
	for (int j = 0; j < size; j++) {
		for (int i = 0; i < size; i++) {
			const double h = height[j * size + i];
			const double hx = height[j * size + Math::min(i + 1, size - 1)] - height[j * size + Math::max(i - 1, 0)];
			const double hz = height[Math::min(j + 1, size - 1) * size + i] - height[Math::max(j - 1, 0) * size + i];
			const Vector3 normal = Vector3(-hx / (2.0 * step_x), 1.0, -hz / (2.0 * step_z)).normalized();
			const double shade = Math::clamp(0.55 + 0.75 * (normal.dot(light) - 0.55), 0.35, 1.25);
			const double slope = 1.0 - normal.y;
			// Height tints: valley green, upland tan, rock grey.
			Color land = Color(0.3, 0.45, 0.26).lerp(Color(0.52, 0.5, 0.34), Math::clamp((h - 30.0) / 150.0, 0.0, 1.0));
			land = land.lerp(Color(0.55, 0.54, 0.52), Math::clamp((slope - 0.18) / 0.15, 0.0, 1.0));
			image->set_pixel(i, j, Color(land.r * shade, land.g * shade, land.b * shade, 1.0));
		}
	}
	relief = ImageTexture::create_from_image(image);
}

String MiniMap::_zone_name() const {
	CarController *car = car_ref.get();
	if (!car || points.empty()) {
		return String();
	}
	const Vector3 p = car->get_global_position();
	const Vector2 at(p.x, p.z);
	int best = 0;
	double best_d = 1e18;
	for (int i = 0; i < int(points.size()); i++) {
		const double d = points[i].position.distance_squared_to(at);
		if (d < best_d) {
			best_d = d;
			best = i;
		}
	}
	if (best_d > 60.0 * 60.0) {
		return "Off road";
	}
	switch (points[best].kind) {
		case Road::KIND_VILLAGE:
			return points[best].road < int(village_names.size()) ? village_names[points[best].road] : String("Village");
		case Road::KIND_HIGHWAY:
			return "Highway";
		case Road::KIND_MOUNTAIN:
			return "Mountain pass";
		default:
			return "Country road";
	}
}

void MiniMap::_process(double p_delta) {
	CarController *car = car_ref.get();
	if (car) {
		const double t = Math::clamp(car->get_linear_velocity().length() / ZOOM_SPEED, 0.0, 1.0);
		const double target = Math::lerp(NEAR_RADIUS, FAR_RADIUS, t * t * (3.0 - 2.0 * t));
		view_radius = Math::lerp(view_radius, target, 1.0 - Math::exp(-p_delta / 1.2));
	}
	queue_redraw();
}

void MiniMap::_draw() {
	CarController *car = car_ref.get();
	if (style == STYLE_OFF || !car || !_refresh_road()) {
		return;
	}
	const Vector2 size = get_size();
	const double radius = size.x * 0.5 - 2.0; // the disc at the top; the info bar below it
	const Vector2 centre(size.x * 0.5, size.x * 0.5);
	if (!relief_tried) {
		_build_relief();
	}
	const Vector3 car_position = car->get_global_position();
	const Vector2 car_xz(car_position.x, car_position.z);
	const Basis basis = car->get_global_basis();
	// Car space: +Z forward, +X left. On screen: forward up, the car's right to the right.
	Vector2 forward(basis.get_column(2).x, basis.get_column(2).z);
	Vector2 right(-basis.get_column(0).x, -basis.get_column(0).z);
	forward = forward.normalized();
	right = right.normalized();

	// World (x, z) -> screen offset from the centre.
	double scale;
	Vector2 origin;
	std::function<Vector2(const Vector2 &)> project;
	if (style == STYLE_LOCAL) {
		scale = radius / view_radius;
		project = [&](const Vector2 &p_world) {
			const Vector2 rel = p_world - car_xz;
			return Vector2(rel.dot(right), -rel.dot(forward)) * scale;
		};
	} else {
		// North (+Z) up, east (-X) to the right, the whole route fitted in the circle.
		const Vector2 mid = route_bounds.get_center();
		const double extent = Math::max(route_bounds.size.x, route_bounds.size.y) * 0.5 * 1.42;
		scale = radius / Math::max(extent, 1.0);
		project = [&, mid](const Vector2 &p_world) {
			const Vector2 rel = p_world - mid;
			return Vector2(-rel.x, -rel.y) * scale;
		};
	}

	// Disc: the land in relief (clipped to the circle by drawing it as a textured circle),
	// or plain dark where there is none.
	draw_circle(centre, radius, Color(0.05, 0.07, 0.08, 0.8));
	if (relief.is_valid()) {
		// Screen offset -> world (x, z): the inverse of `project`.
		auto unproject = [&](const Vector2 &p_offset) {
			if (style == STYLE_LOCAL) {
				return car_xz + (right * p_offset.x - forward * p_offset.y) / scale;
			}
			return route_bounds.get_center() - p_offset / scale;
		};
		PackedVector2Array outline;
		PackedVector2Array uvs;
		for (int i = 0; i < 64; i++) {
			const double a = Math::TAU * i / 64.0;
			const Vector2 offset = Vector2(Math::cos(a), Math::sin(a)) * radius;
			outline.push_back(centre + offset);
			const Vector2 world = unproject(offset);
			uvs.push_back((world - relief_rect.position) / relief_rect.size);
		}
		draw_polygon(outline, PackedColorArray({ Color(1.0, 1.0, 1.0, 0.95) }), uvs, relief);
	}
	// Compass ring: ticks every 15 degrees, letters at the cardinal points.
	draw_arc(centre, radius, 0.0, Math::TAU, 96, Color(0.04, 0.05, 0.06, 0.9), 7.0, true);
	draw_arc(centre, radius - 4.0, 0.0, Math::TAU, 96, Color(0.85, 0.88, 0.9, 0.6), 1.2, true);

	// The road: runs of points inside the circle, an outline then the zone colour on top.
	const double cull = radius + 40.0;
	for (int pass = 0; pass < 2; pass++) {
		PackedVector2Array run;
		int run_kind = -1;
		float run_width = 0.0f;
		auto flush = [&]() {
			if (run.size() >= 2) {
				const double px = Math::clamp(run_width * scale, style == STYLE_LOCAL ? 3.0 : 2.0, 12.0);
				if (pass == 0) {
					draw_polyline(run, Color(0.0, 0.0, 0.0, 0.6), px + 3.0, true);
				} else {
					draw_polyline(run, zone_color(run_kind), px, true);
				}
			}
			run.clear();
		};
		for (int i = 0; i + 1 < int(points.size()); i++) {
			if (points[i + 1].start) {
				flush(); // the next road begins: don't join them
				continue;
			}
			Vector2 a = project(points[i].position);
			Vector2 b = project(points[i + 1].position);
			if (a.length() > cull && b.length() > cull) {
				flush();
				continue;
			}
			const bool whole = a.length() <= radius && b.length() <= radius;
			if (!clip_to_circle(a, b, radius)) {
				flush();
				continue;
			}
			if (points[i].kind != run_kind) {
				if (!run.is_empty()) {
					const Vector2 last = run[run.size() - 1];
					flush();
					run.push_back(last); // keep the line joined across the zone change
				}
				run_kind = points[i].kind;
				run_width = points[i].width;
			}
			if (run.is_empty() || run[run.size() - 1].distance_to(centre + a) > 0.5) {
				if (!run.is_empty()) {
					flush();
				}
				run.push_back(centre + a);
			}
			run.push_back(centre + b);
			if (!whole) {
				flush(); // left the circle here
			}
		}
		flush();
	}

	// North on the rim.
	// Car parks and squares: a small blue P.
	for (Variant node : get_tree()->get_nodes_in_group("parkings")) {
		Node3D *lot = Object::cast_to<Node3D>(node);
		if (!lot) {
			continue;
		}
		const Vector3 g = lot->get_global_position();
		const Vector2 at = project(Vector2(g.x, g.z));
		if (at.length() > radius - 14.0) {
			continue;
		}
		const double s = style == STYLE_LOCAL ? 8.0 : 5.5;
		const Rect2 box(centre + at - Vector2(s, s), Vector2(s, s) * 2.0);
		Ref<StyleBoxFlat> icon;
		icon.instantiate();
		icon->set_bg_color(Color(0.1, 0.35, 0.85));
		icon->set_corner_radius_all(3);
		icon->set_border_width_all(1);
		icon->set_border_color(Color(1, 1, 1, 0.9));
		draw_style_box(icon, box);
		if (style == STYLE_LOCAL) {
			draw_string(ThemeDB::get_singleton()->get_fallback_font(), box.position + Vector2(4.0, 13.0), "P", HORIZONTAL_ALIGNMENT_LEFT, -1, 12, Color(1, 1, 1));
		}
	}

	// World north (+Z) and east (-X) on screen.
	const Vector2 north = style == STYLE_LOCAL ? Vector2(Vector2(0, 1).dot(right), -Vector2(0, 1).dot(forward)).normalized() : Vector2(0.0, -1.0);
	const Vector2 east = style == STYLE_LOCAL ? Vector2(Vector2(-1, 0).dot(right), -Vector2(-1, 0).dot(forward)).normalized() : Vector2(1.0, 0.0);
	for (int t = 0; t < 24; t++) {
		const double a = Math::TAU * t / 24.0;
		const Vector2 dir = (north * Math::cos(a) + east * Math::sin(a)).normalized();
		const double inner = t % 6 == 0 ? 11.0 : 7.0;
		draw_line(centre + dir * (radius - inner), centre + dir * (radius - 3.0), Color(0.9, 0.92, 0.94, t % 6 == 0 ? 0.9 : 0.5), t % 6 == 0 ? 2.0 : 1.0, true);
	}
	const Ref<Font> font = ThemeDB::get_singleton()->get_fallback_font();
	const char *letters[4] = { "N", "E", "S", "W" };
	for (int k = 0; k < 4; k++) {
		const double a = Math::TAU * k / 4.0;
		const Vector2 dir = (north * Math::cos(a) + east * Math::sin(a)).normalized();
		const Vector2 at = centre + dir * (radius - 19.0);
		draw_circle(at, 8.5, Color(0.04, 0.05, 0.06, 0.85));
		draw_string(font, at + Vector2(k == 3 ? -6.5 : -5.0, 5.0), letters[k], HORIZONTAL_ALIGNMENT_LEFT, -1, 13, k == 0 ? Color(1.0, 0.42, 0.3) : Color(0.9, 0.92, 0.94));
	}

	// The car: an arrow (in the middle, pointing up; on the route map, where it is).
	Vector2 at = centre;
	Vector2 up(0.0, -1.0);
	if (style == STYLE_ROUTE) {
		at = centre + project(car_xz);
		up = Vector2(-forward.x, -forward.y).normalized();
	}
	const Vector2 side(-up.y, up.x);
	const double s = style == STYLE_LOCAL ? 9.0 : 7.0;
	const PackedVector2Array arrow({ at + up * s, at - up * (s * 0.7) + side * (s * 0.7), at - up * (s * 0.35), at - up * (s * 0.7) - side * (s * 0.7) });
	draw_colored_polygon(arrow, Color(1.0, 0.55, 0.15));
	PackedVector2Array outline = arrow;
	outline.push_back(arrow[0]);
	draw_polyline(outline, Color(0, 0, 0, 0.8), 1.5, true);

	// The info bar: where (zone), how high, which way.
	const double heading = Math::fposmod(double(Math::rad_to_deg(Math::atan2(-forward.x, forward.y))), 360.0); // 0 = north, 90 = east
	const char *points8[8] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
	const String direction = points8[int(Math::round(heading / 45.0)) % 8];
	const Rect2 bar(Vector2(size.x * 0.08, size.x + 4.0), Vector2(size.x * 0.84, 26.0));
	draw_style_box_rect(bar);
	const String info = _zone_name() + String::utf8("  ·  ") + vformat("%d m", int(Math::round(car_position.y))) + String::utf8("  ·  ") + direction;
	draw_string(font, bar.position + Vector2(0.0, 18.0), info, HORIZONTAL_ALIGNMENT_CENTER, bar.size.x, 13, Color(0.92, 0.94, 0.96));
}

void MiniMap::draw_style_box_rect(const Rect2 &p_rect) {
	// A rounded dark pill.
	Ref<StyleBoxFlat> box;
	box.instantiate();
	box->set_bg_color(Color(0.04, 0.05, 0.06, 0.78));
	box->set_corner_radius_all(int(p_rect.size.y * 0.5));
	box->set_anti_aliased(true);
	draw_style_box(box, p_rect);
}

void MiniMap::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_car", "car"), &MiniMap::set_car);
	ClassDB::bind_method(D_METHOD("get_car"), &MiniMap::get_car);
	ClassDB::bind_method(D_METHOD("set_style", "style"), &MiniMap::set_style);
	ClassDB::bind_method(D_METHOD("get_style"), &MiniMap::get_style);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "car", PROPERTY_HINT_NODE_TYPE, "CarController", PROPERTY_USAGE_NONE), "set_car", "get_car");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "style", PROPERTY_HINT_ENUM, "Around the car,Whole route,Off"), "set_style", "get_style");

	BIND_ENUM_CONSTANT(STYLE_LOCAL);
	BIND_ENUM_CONSTANT(STYLE_ROUTE);
	BIND_ENUM_CONSTANT(STYLE_OFF);
}
