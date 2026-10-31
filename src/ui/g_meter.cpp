#include "ui/g_meter.h"

#include <godot_cpp/classes/font.hpp>
#include <godot_cpp/classes/theme_db.hpp>

#include "vehicle/car_controller.h"

using namespace godot;

namespace {
constexpr double GRAVITY = 9.81;
constexpr double FULL_SCALE_G = 1.2; // g at the edge of the meter
constexpr uint32_t TRAIL_LENGTH = 90; // frames
} // namespace

void GMeter::_process(double p_delta) {
	CarController *car = car_ref.get();
	if (!car) {
		return;
	}
	// Car space is +X left, +Z forward; on screen right is +x and up is -y.
	const Vector3 local = car->get_local_acceleration();
	current = Vector2(-local.x, -local.z) / GRAVITY;

	trail.push_back(current);
	if (trail.size() > TRAIL_LENGTH) {
		trail.remove_at(0);
	}
	queue_redraw();
}

void GMeter::_draw() {
	const Vector2 centre = get_size() * 0.5;
	const double radius = Math::min(get_size().x, get_size().y) * 0.5 - 2.0;
	const double pixels_per_g = radius / FULL_SCALE_G;

	draw_circle(centre, radius, Color(0, 0, 0, 0.45));
	draw_arc(centre, pixels_per_g * 0.5, 0, Math::TAU, 48, Color(1, 1, 1, 0.25), 1.0, true);
	draw_arc(centre, pixels_per_g * 1.0, 0, Math::TAU, 64, Color(1, 1, 1, 0.5), 1.5, true);
	draw_line(centre - Vector2(radius, 0), centre + Vector2(radius, 0), Color(1, 1, 1, 0.2));
	draw_line(centre - Vector2(0, radius), centre + Vector2(0, radius), Color(1, 1, 1, 0.2));

	const Ref<Font> font = ThemeDB::get_singleton()->get_fallback_font();
	draw_string(font, centre + Vector2(pixels_per_g + 3, -3), "1g", HORIZONTAL_ALIGNMENT_LEFT, -1, 11, Color(1, 1, 1, 0.6));
	draw_string(font, centre + Vector2(-14, -radius + 13), "acc", HORIZONTAL_ALIGNMENT_LEFT, -1, 11, Color(1, 1, 1, 0.6));
	draw_string(font, centre + Vector2(-16, radius - 4), "brake", HORIZONTAL_ALIGNMENT_LEFT, -1, 11, Color(1, 1, 1, 0.6));

	for (uint32_t i = 1; i < trail.size(); i++) {
		const double alpha = double(i) / trail.size();
		const Vector2 from = centre + (trail[i - 1] * pixels_per_g).limit_length(radius);
		const Vector2 to = centre + (trail[i] * pixels_per_g).limit_length(radius);
		draw_line(from, to, Color(1, 0.6, 0.1, alpha * 0.8), 2.0, true);
	}
	draw_circle(centre + (current * pixels_per_g).limit_length(radius), 5.0, Color(1, 0.6, 0.1));
	draw_string(font, Vector2(4, get_size().y - 4), vformat("%.2f g", current.length()), HORIZONTAL_ALIGNMENT_LEFT, -1, 13, Color(1, 1, 1));
}

void GMeter::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_car", "car"), &GMeter::set_car);
	ClassDB::bind_method(D_METHOD("get_car"), &GMeter::get_car);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "car", PROPERTY_HINT_NODE_TYPE, "CarController"), "set_car", "get_car");
}
