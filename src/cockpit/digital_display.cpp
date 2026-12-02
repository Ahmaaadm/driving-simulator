#include "cockpit/digital_display.h"

#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/collision_shape3d.hpp>
#include <godot_cpp/classes/shape3d.hpp>
#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/quad_mesh.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/system_font.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/vehicle_wheel3d.hpp>
#include <godot_cpp/classes/viewport_texture.hpp>
#include <godot_cpp/core/math.hpp>

#include "audio/music_library.h"
#include "cockpit/car_radio.h"
#include "vehicle/car_controller.h"

using namespace godot;

namespace {
const Color INK(0.93, 0.96, 1.0);
const Color FAINT(0.6, 0.68, 0.78, 0.55);
const Color TRACK(1, 1, 1, 0.08);
const Color AMBER(1.0, 0.68, 0.12);
const Color RED(1.0, 0.22, 0.18);
const Color GREEN(0.3, 0.95, 0.45);
const Color BLUE(0.35, 0.6, 1.0);

Vector2 polar(const Vector2 &p_centre, double p_radius, double p_angle) {
	return p_centre + Vector2(Math::cos(p_angle), Math::sin(p_angle)) * p_radius;
}

String clock_text() {
	const Dictionary now = Time::get_singleton()->get_time_dict_from_system();
	return vformat("%02d:%02d", int(now["hour"]), int(now["minute"]));
}

String minutes(double p_seconds) {
	const int s = int(Math::max(0.0, p_seconds));
	return vformat("%d:%02d", s / 60, s % 60);
}
} // namespace

// --- The node --------------------------------------------------------------------------------

void DigitalDisplay::_ready() {
	car = CarController::find_from(this);
	ERR_FAIL_NULL_MSG(car, "DigitalDisplay must be inside a CarController.");
	call_deferred("_setup"); // the model's meshes are ready by then
}

void DigitalDisplay::_setup() {
	MeshInstance3D *screen = display.is_empty() ? nullptr : Object::cast_to<MeshInstance3D>(get_node_or_null(display));
	if (!screen) {
		ERR_FAIL_COND_MSG(!display.is_empty(), vformat("DigitalDisplay %s: %s is not a mesh.", get_name(), display));
		// Our own screen: a quad turned to face the driver (a quad faces +Z).
		Ref<QuadMesh> quad;
		quad.instantiate();
		quad->set_size(screen_size);
		screen = memnew(MeshInstance3D);
		screen->set_name("Glass");
		screen->set_mesh(quad);
		screen->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
		add_child(screen);
		screen->set_rotation(Vector3(0, Math::PI, 0));
	}

	viewport = memnew(SubViewport);
	viewport->set_name("Screen");
	viewport->set_size(resolution);
	viewport->set_disable_3d(true);
	viewport->set_transparent_background(false);
	viewport->set_update_mode(SubViewport::UPDATE_ALWAYS);
	add_child(viewport);
	canvas = memnew(DigitalDisplayCanvas);
	canvas->owner_display = this;
	canvas->set_size(Vector2(resolution));
	viewport->add_child(canvas);

	Ref<SystemFont> system_font;
	system_font.instantiate();
	system_font->set_font_names(PackedStringArray({ "Inter", "Noto Sans", "DejaVu Sans", "sans-serif" }));
	system_font->set_font_weight(600);
	font = system_font;

	material.instantiate();
	material->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED);
	material->set_texture(BaseMaterial3D::TEXTURE_ALBEDO, viewport->get_texture());
	material->set_uv1_scale(Vector3(flip_x ? -1.0 : 1.0, flip_y ? -1.0 : 1.0, 1.0));
	material->set_uv1_offset(Vector3(flip_x ? 1.0 : 0.0, flip_y ? 1.0 : 0.0, 0.0));
	material->set_albedo(Color(brightness, brightness, brightness));
	for (int s = 0; s < screen->get_mesh()->get_surface_count(); s++) {
		screen->set_surface_override_material(s, material);
	}
}

void DigitalDisplay::_make_camera() {
	// Above the number plate, looking back and down, wide.
	foot_low = Vector3(-0.9, 0.2, -2.3);
	foot_high = Vector3(0.9, 1.4, 2.3);
	Vector3 low(1e9, 1e9, 1e9), high = -low;
	for (int i = 0; i < car->get_child_count(); i++) {
		CollisionShape3D *collision = Object::cast_to<CollisionShape3D>(car->get_child(i));
		if (collision && collision->get_shape().is_valid()) {
			const AABB box = collision->get_transform().xform(collision->get_shape()->get_debug_mesh()->get_aabb());
			low = low.min(box.position);
			high = high.max(box.position + box.size);
		}
	}
	if (low.x < high.x) {
		foot_low = low;
		foot_high = high;
	}
	camera_viewport = memnew(SubViewport);
	camera_viewport->set_name("RearCamera");
	camera_viewport->set_size(Vector2i(640, 360));
	camera_viewport->set_update_mode(SubViewport::UPDATE_DISABLED);
	add_child(camera_viewport); // shares the world
	camera = memnew(Camera3D);
	camera->set_fov(105.0);
	camera->set_near(0.05);
	camera->set_far(120.0);
	camera->set_physics_interpolation_mode(PHYSICS_INTERPOLATION_MODE_OFF);
	camera_viewport->add_child(camera);
	camera->set_current(true);
}

Ref<Texture2D> DigitalDisplay::get_camera_texture() const {
	return camera_viewport ? Ref<Texture2D>(camera_viewport->get_texture()) : Ref<Texture2D>();
}

Vector2 DigitalDisplay::get_camera_size() const {
	return camera_viewport ? Vector2(camera_viewport->get_size()) : Vector2(1, 1);
}

void DigitalDisplay::_process(double p_delta) {
	if (!car || !canvas) {
		return;
	}
	time += p_delta;
	on_time = car->is_ignition_on() ? (on_time < 0.0 ? 0.0 : on_time + p_delta) : -1.0;
	// The rear camera: on in R (once the screen is up), off otherwise.
	camera_showing = rear_camera && layout == LAYOUT_INFOTAINMENT && on_time > 1.6 && car->is_in_reverse();
	if (camera_showing) {
		if (!camera) {
			_make_camera();
		}
		const Transform3D t = car->get_global_transform_interpolated();
		const Vector3 mount((foot_low.x + foot_high.x) * 0.5, foot_low.y + 0.85, foot_low.z + 0.02);
		const Basis look = Basis::looking_at(Vector3(0, -Math::tan(Math::deg_to_rad(32.0)), -1.0).normalized(), Vector3(0, 1, 0));
		camera->set_global_transform(t * Transform3D(look, mount));
		camera_viewport->set_update_mode(SubViewport::UPDATE_ALWAYS);
	} else if (camera_viewport) {
		camera_viewport->set_update_mode(SubViewport::UPDATE_DISABLED);
	}
	shown_rpm = Math::lerp(shown_rpm, car->get_engine_rpm(), 1.0 - Math::exp(-p_delta / 0.08));
	// About 30 pictures a second is plenty for a screen.
	redraw -= p_delta;
	if (redraw <= 0.0) {
		redraw = 1.0 / 30.0;
		canvas->queue_redraw();
	}
}

void DigitalDisplay::_bind_methods() {
	ClassDB::bind_method(D_METHOD("_setup"), &DigitalDisplay::_setup);
	ClassDB::bind_method(D_METHOD("get_on_time"), &DigitalDisplay::get_on_time);
	ClassDB::bind_method(D_METHOD("set_display", "path"), &DigitalDisplay::set_display);
	ClassDB::bind_method(D_METHOD("get_display"), &DigitalDisplay::get_display);
	ClassDB::bind_method(D_METHOD("set_layout", "layout"), &DigitalDisplay::set_layout);
	ClassDB::bind_method(D_METHOD("get_layout"), &DigitalDisplay::get_layout);
	ClassDB::bind_method(D_METHOD("set_resolution", "pixels"), &DigitalDisplay::set_resolution);
	ClassDB::bind_method(D_METHOD("get_resolution"), &DigitalDisplay::get_resolution);
	ClassDB::bind_method(D_METHOD("set_accent", "color"), &DigitalDisplay::set_accent);
	ClassDB::bind_method(D_METHOD("get_accent"), &DigitalDisplay::get_accent);
	ClassDB::bind_method(D_METHOD("set_title", "text"), &DigitalDisplay::set_title);
	ClassDB::bind_method(D_METHOD("get_title"), &DigitalDisplay::get_title);
	ClassDB::bind_method(D_METHOD("set_flip_x", "on"), &DigitalDisplay::set_flip_x);
	ClassDB::bind_method(D_METHOD("get_flip_x"), &DigitalDisplay::get_flip_x);
	ClassDB::bind_method(D_METHOD("set_flip_y", "on"), &DigitalDisplay::set_flip_y);
	ClassDB::bind_method(D_METHOD("get_flip_y"), &DigitalDisplay::get_flip_y);
	ClassDB::bind_method(D_METHOD("set_screen_size", "size"), &DigitalDisplay::set_screen_size);
	ClassDB::bind_method(D_METHOD("get_screen_size"), &DigitalDisplay::get_screen_size);
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "screen_size", PROPERTY_HINT_NONE, "suffix:m"), "set_screen_size", "get_screen_size");
	ClassDB::bind_method(D_METHOD("set_brightness", "value"), &DigitalDisplay::set_brightness);
	ClassDB::bind_method(D_METHOD("get_brightness"), &DigitalDisplay::get_brightness);
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "display"), "set_display", "get_display");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "layout", PROPERTY_HINT_ENUM, "Cluster,Infotainment"), "set_layout", "get_layout");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2I, "resolution"), "set_resolution", "get_resolution");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "accent"), "set_accent", "get_accent");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "title"), "set_title", "get_title");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "flip_x"), "set_flip_x", "get_flip_x");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "flip_y"), "set_flip_y", "get_flip_y");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "brightness", PROPERTY_HINT_RANGE, "0,2,0.05"), "set_brightness", "get_brightness");
	BIND_ENUM_CONSTANT(LAYOUT_CLUSTER);
	BIND_ENUM_CONSTANT(LAYOUT_INFOTAINMENT);
	ClassDB::bind_method(D_METHOD("set_rear_camera", "on"), &DigitalDisplay::set_rear_camera);
	ClassDB::bind_method(D_METHOD("get_rear_camera"), &DigitalDisplay::get_rear_camera);
	ClassDB::bind_method(D_METHOD("is_camera_showing"), &DigitalDisplay::is_camera_showing);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "rear_camera"), "set_rear_camera", "get_rear_camera");
}

// --- The picture -----------------------------------------------------------------------------

void DigitalDisplayCanvas::_draw() {
	DigitalDisplay *d = owner_display;
	CarController *car = d ? d->get_car() : nullptr;
	const Vector2 size = get_size();
	draw_rect(Rect2(Vector2(), size), Color(0, 0, 0)); // a dark screen
	if (!car || d->get_on_time() < 0.0) {
		return;
	}
	const Ref<Font> font = d->get_font();
	const Color accent = d->get_accent();
	const double w = size.x, h = size.y;
	const double u = h / 384.0; // layout unit: designed for 384 px high
	auto text = [&](const Vector2 &p_at, const String &p_text, int p_size, const Color &p_color, HorizontalAlignment p_align = HORIZONTAL_ALIGNMENT_CENTER, double p_width = 0.0) {
		const double width = p_width > 0.0 ? p_width : w;
		const double x = p_align == HORIZONTAL_ALIGNMENT_CENTER ? p_at.x - width * 0.5 : (p_align == HORIZONTAL_ALIGNMENT_RIGHT ? p_at.x - width : p_at.x);
		draw_string(font, Vector2(x, p_at.y), p_text, p_align, width, int(p_size * u), p_color);
	};

	// The welcome: the name glows up, then the screen fills in.
	const double on = d->get_on_time();
	if (on < 1.6) {
		const double a = Math::smoothstep(0.0, 0.5, on) * (1.0 - Math::smoothstep(1.2, 1.6, on));
		draw_rect(Rect2(Vector2(), size), Color(accent.r * 0.08, accent.g * 0.08, accent.b * 0.08));
		text(Vector2(w * 0.5, h * 0.55), d->get_title(), 44, Color(INK, a));
		draw_line(Vector2(w * 0.5 - 160 * u * a, h * 0.62), Vector2(w * 0.5 + 160 * u * a, h * 0.62), Color(accent, a), 3.0 * u);
		return;
	}
	const double fade = Math::smoothstep(1.6, 2.1, on);
	const bool blink = Math::fmod(d->get_time() * 2.6, 1.0) < 0.55;

	// A soft vignette in the theme colour.
	draw_rect(Rect2(Vector2(), size), Color(accent.r * 0.05, accent.g * 0.05, accent.b * 0.07));

	if (d->get_layout() == DigitalDisplay::LAYOUT_CLUSTER) {
		const double redline = car->get_redline_rpm();
		const double top = Math::ceil((redline + 500.0) / 1000.0) * 1000.0;
		const double r = h * 0.38;
		const Vector2 left(w * 0.2, h * 0.5), right(w * 0.8, h * 0.5);
		// Left ring: the revs (x1000), redline in red.
		const double start = Math::PI * 0.75, sweep = Math::PI * 1.5;
		const double rpm_share = Math::clamp(d->get_shown_rpm() / top, 0.0, 1.0);
		draw_arc(left, r, start, start + sweep, 96, TRACK, 10 * u, true);
		draw_arc(left, r, start + sweep * redline / top, start + sweep, 32, Color(RED, 0.6), 10 * u, true);
		if (rpm_share > 0.002) {
			draw_arc(left, r, start, start + sweep * rpm_share, 96, Color(d->get_shown_rpm() > redline - 400.0 ? RED : accent, fade), 10 * u, true);
		}
		for (int k = 0; k <= int(top / 1000.0); k++) {
			const double a = start + sweep * k * 1000.0 / top;
			draw_line(polar(left, r - 14 * u, a), polar(left, r - 26 * u, a), Color(INK, 0.7 * fade), 2.5 * u, true);
			text(polar(left, r - 44 * u, a) + Vector2(0, 8 * u), String::num_int64(k), 20, Color(INK, 0.75 * fade));
		}
		text(left + Vector2(0, 14 * u), String::num_int64(int(Math::round(d->get_shown_rpm() / 50.0) * 50.0)), 34, Color(INK, fade));
		text(left + Vector2(0, 44 * u), "RPM", 16, FAINT);

		// Right ring: fuel (lower half) and coolant (upper half).
		draw_arc(right, r, Math::PI * 0.55, Math::PI * 1.45, 48, TRACK, 10 * u, true);
		draw_arc(right, r, -Math::PI * 0.45, Math::PI * 0.45, 48, TRACK, 10 * u, true);
		const double fuel = car->get_fuel_gauge();
		draw_arc(right, r, Math::PI * 1.45 - Math::PI * 0.9 * fuel, Math::PI * 1.45, 48, Color(fuel < 0.12 ? AMBER : INK, fade), 10 * u, true);
		const double heat = Math::clamp((car->get_coolant_gauge_temp() - 40.0) / 90.0, 0.0, 1.0);
		draw_arc(right, r, -Math::PI * 0.45, -Math::PI * 0.45 + Math::PI * 0.9 * heat, 48, Color(car->get_coolant_gauge_temp() > 112.0 ? RED : BLUE, fade), 10 * u, true);
		text(right + Vector2(0, -12 * u), vformat(String::utf8("%d °C"), int(car->get_coolant_gauge_temp())), 22, Color(INK, fade));
		text(right + Vector2(0, 34 * u), vformat("%d L", int(car->get_fuel_litres())), 22, Color(INK, fade));
		const double rate = car->get_fuel_rate() * 3600.0; // L/h
		const double speed_kmh = car->get_speed_kmh();
		const double per_100 = speed_kmh > 8.0 ? rate / speed_kmh * 100.0 : 0.0;
		text(right + Vector2(0, 62 * u), speed_kmh > 8.0 ? vformat("%.1f L/100", per_100) : vformat("%.1f L/h", rate), 15, FAINT);

		// Centre: the speed, the selector and gear, the drive mode.
		const Vector2 centre(w * 0.5, h * 0.5);
		text(centre + Vector2(0, 30 * u), String::num_int64(int(Math::round(car->get_speed_kmh()))), 110, Color(INK, fade));
		text(centre + Vector2(0, 62 * u), "km/h", 18, FAINT);
		const String selector = car->get_selector_text();
		const int gear = car->get_gear();
		const String gear_text = car->get_gearbox_mode() == Drivetrain::MODE_AUTOMATIC && gear > 0 ? selector + String::num_int64(gear) : selector;
		text(centre + Vector2(0, -78 * u), gear_text, 40, Color(accent, fade));
		const char *modes[] = { "COMFORT", "SPORT", "DRIFT" };
		text(centre + Vector2(0, 108 * u), modes[Math::clamp(int(car->get_drive_mode()), 0, 2)], 16, FAINT);

		// Lamps across the top, indicators either side.
		struct Lamp {
			const char *name;
			bool lit;
			Color color;
		};
		const bool engine_off = !car->is_engine_running();
		bool tyre_low = false;
		for (int i = 0; i < car->get_wheel_count(); i++) {
			tyre_low = tyre_low || car->get_tyre_pressure(i) < car->get_tyre_pressure_setting() * 0.75;
		}
		const Lamp lamps[] = {
			{ "CHECK", engine_off || car->get_engine_damage() > 0.15, AMBER },
			{ "OIL", engine_off || car->get_oil_pressure() < 0.85, RED },
			{ "BATT", engine_off || car->get_battery_voltage() < 13.0, RED },
			{ "(P)", car->is_handbrake_on(), RED },
			{ "ABS", !car->get_abs_enabled() || car->is_abs_active(), AMBER },
			{ "VSC", !car->get_esc_enabled() || car->is_esc_active() || car->is_tc_active(), AMBER },
			{ "TPMS", tyre_low, AMBER },
			{ "FUEL", car->get_fuel_litres() < 7.0, AMBER },
		};
		double x = w * 0.5 - 4 * 64 * u;
		for (const Lamp &lamp : lamps) {
			const bool lit = lamp.lit && (on < 4.0 || true);
			text(Vector2(x + 30 * u, 34 * u), lamp.name, 16, lit ? lamp.color : Color(1, 1, 1, 0.08), HORIZONTAL_ALIGNMENT_CENTER, 60 * u);
			x += 64 * u;
		}
		for (const bool is_left : { true, false }) {
			const bool lit = car->is_indicator_lit(is_left);
			const double s = is_left ? -1.0 : 1.0;
			const Vector2 at(w * 0.5 + s * w * 0.42, 34 * u);
			PackedVector2Array arrow;
			arrow.push_back(at + Vector2(s * 16, -4) * u);
			arrow.push_back(at + Vector2(0, -16) * u);
			arrow.push_back(at + Vector2(0, 8) * u);
			draw_colored_polygon(arrow, lit ? GREEN : Color(1, 1, 1, 0.06));
		}
		if (car->are_headlights_on()) {
			text(Vector2(w * 0.5 - 4 * 64 * u - 40 * u, 34 * u), car->is_high_beam_on() ? "HI" : "LO", 16, car->is_high_beam_on() ? BLUE : GREEN, HORIZONTAL_ALIGNMENT_CENTER, 40 * u);
		}

		// Bottom line: odometer, outside air, the time.
		const double base = h - 18 * u;
		text(Vector2(w * 0.08, base), vformat("%d km", int(car->get_odometer_km())), 17, FAINT, HORIZONTAL_ALIGNMENT_LEFT, w * 0.3);
		text(Vector2(w * 0.5, base), String::utf8("25 °C"), 17, FAINT);
		text(Vector2(w * 0.92, base), clock_text(), 17, FAINT, HORIZONTAL_ALIGNMENT_RIGHT, w * 0.3);
		return;
	}

	// --- Infotainment, in reverse with a camera: the picture (mirrored), guide lines, sensors.
	if (d->is_camera_showing() && d->get_camera_texture().is_valid()) {
		const Ref<Texture2D> picture = d->get_camera_texture();
		draw_set_transform(Vector2(w, 0), 0.0, Vector2(-1, 1));
		draw_texture_rect(picture, Rect2(0, 0, w, h), false);
		draw_set_transform(Vector2(), 0.0, Vector2(1, 1));
		Camera3D *camera = d->get_camera();
		const Vector2 picture_size = d->get_camera_size();
		const Transform3D t = car->get_global_transform_interpolated();
		const Vector3 low = d->get_footprint_low(), high = d->get_footprint_high();
		auto screen = [&](double p_x, double p_back) {
			// A ground point (car space) on the display, mirrored like the picture.
			const Vector3 world = t.xform(Vector3(p_x, low.y - 0.2, low.z - p_back));
			const Vector2 at = camera->unproject_position(world);
			return Vector2(w - at.x * w / picture_size.x, at.y * h / picture_size.y);
		};
		const double steps[4] = { 0.5, 1.0, 2.0, 3.0 };
		const Color colours[4] = { Color(1.0, 0.25, 0.2), Color(1.0, 0.85, 0.2), Color(0.3, 0.95, 0.4), Color(0.3, 0.95, 0.4) };
		const double half = (high.x - low.x) * 0.5 + 0.05, mid = (high.x + low.x) * 0.5;
		Vector2 last_l = screen(mid + half, 0.1), last_r = screen(mid - half, 0.1);
		for (int i = 0; i < 4; i++) {
			const Vector2 l = screen(mid + half, steps[i]), r = screen(mid - half, steps[i]);
			draw_line(last_l, l, colours[i], 4.0 * u, true);
			draw_line(last_r, r, colours[i], 4.0 * u, true);
			draw_line(l, l.lerp(r, 0.18), colours[i], 4.0 * u, true);
			draw_line(r, r.lerp(l, 0.18), colours[i], 4.0 * u, true);
			last_l = l;
			last_r = r;
		}
		draw_rect(Rect2(0, h - 40 * u, w, 40 * u), Color(0, 0, 0, 0.55));
		String note = String::utf8("Check the surroundings directly for safety.");
		if (Node *sensors = car->get_node_or_null("ParkingSensors")) {
			const double rear = sensors->call("get_rear_distance");
			if (rear <= 1.5) {
				note = vformat(String::utf8("Rear  %.2f m   ·   "), rear) + note;
			}
		}
		text(Vector2(w * 0.5, h - 13 * u), note, 18, INK);
		return;
	}

	// --- Infotainment: status bar, the radio, the car.
	draw_rect(Rect2(0, 0, w, 44 * u), Color(1, 1, 1, 0.05));
	text(Vector2(24 * u, 31 * u), clock_text(), 22, INK, HORIZONTAL_ALIGNMENT_LEFT, 200 * u);
	text(Vector2(w - 24 * u, 31 * u), String::utf8("25 °C   ●●●●"), 18, FAINT, HORIZONTAL_ALIGNMENT_RIGHT, 300 * u);
	text(Vector2(w * 0.5, 31 * u), d->get_title(), 18, Color(accent, 0.9));

	// The radio card.
	const Rect2 card(24 * u, 64 * u, w * 0.6 - 36 * u, h - 88 * u);
	draw_rect(card, Color(1, 1, 1, 0.05));
	CarRadio *radio = Object::cast_to<CarRadio>(get_tree()->get_first_node_in_group("car_radio"));
	const Rect2 cover(card.position + Vector2(20, 20) * u, Vector2(card.size.y - 40 * u, card.size.y - 40 * u));
	const double content_x = cover.position.x + cover.size.x + 24 * u;
	const double content_w = card.position.x + card.size.x - content_x - 20 * u;
	if (radio && radio->has_power() && !radio->get_track().is_empty()) {
		const String track = radio->get_track();
		// A cover in a colour made from the song's name.
		const double hue = double(uint32_t(track.hash()) % 1000) / 1000.0;
		draw_rect(cover, Color::from_hsv(hue, 0.55, 0.55));
		draw_rect(Rect2(cover.position + cover.size * 0.25, cover.size * 0.5), Color::from_hsv(hue, 0.4, 0.85, 0.5));
		text(Vector2(content_x, card.position.y + 44 * u), vformat("TRACK %d OF %d", radio->get_track_number(), radio->get_library().size()), 15, FAINT, HORIZONTAL_ALIGNMENT_LEFT, content_w);
		text(Vector2(content_x, card.position.y + 92 * u), music_library::song(track), 30, INK, HORIZONTAL_ALIGNMENT_LEFT, content_w);
		text(Vector2(content_x, card.position.y + 128 * u), music_library::artist(track), 20, Color(accent, 0.95), HORIZONTAL_ALIGNMENT_LEFT, content_w);
		const double length = Math::max(radio->get_length(), 1.0);
		const double at = radio->get_position();
		const Rect2 bar(content_x, card.position.y + card.size.y - 62 * u, content_w, 6 * u);
		draw_rect(bar, TRACK);
		draw_rect(Rect2(bar.position, Vector2(bar.size.x * Math::clamp(at / length, 0.0, 1.0), bar.size.y)), accent);
		text(Vector2(content_x, bar.position.y + 30 * u), minutes(at), 15, FAINT, HORIZONTAL_ALIGNMENT_LEFT, 100 * u);
		text(Vector2(content_x + content_w, bar.position.y + 30 * u), minutes(length), 15, FAINT, HORIZONTAL_ALIGNMENT_RIGHT, 100 * u);
		text(Vector2(content_x + content_w * 0.5, bar.position.y + 30 * u), radio->is_paused() ? String::utf8("❚❚ paused") : vformat("VOL %d", int(Math::round(radio->get_volume() * 30.0))), 15, FAINT);
	} else {
		draw_rect(cover, Color(1, 1, 1, 0.06));
		text(Vector2(content_x, card.position.y + 92 * u), radio && radio->has_power() ? String("No music") : String("Audio off"), 28, FAINT, HORIZONTAL_ALIGNMENT_LEFT, content_w);
		text(Vector2(content_x, card.position.y + 128 * u), String::utf8("Esc → Sound & radio to add songs · F to switch on"), 15, FAINT, HORIZONTAL_ALIGNMENT_LEFT, content_w);
	}

	// The car panel.
	const Rect2 panel(w * 0.6, 64 * u, w * 0.4 - 24 * u, h - 88 * u);
	draw_rect(panel, Color(1, 1, 1, 0.05));
	double y = panel.position.y + 36 * u;
	auto row = [&](const String &p_name, const String &p_value, const Color &p_color) {
		text(Vector2(panel.position.x + 20 * u, y), p_name, 16, FAINT, HORIZONTAL_ALIGNMENT_LEFT, panel.size.x * 0.5);
		text(Vector2(panel.position.x + panel.size.x - 20 * u, y), p_value, 18, p_color, HORIZONTAL_ALIGNMENT_RIGHT, panel.size.x * 0.5);
		y += 34 * u;
	};
	int front_driven = 0, rear_driven = 0;
	for (int i = 0; i < car->get_wheel_count(); i++) {
		if (car->get_wheel(i)->is_used_as_traction()) {
			(car->get_wheel(i)->get_position().z > 0.0 ? front_driven : rear_driven)++;
		}
	}
	const char *modes[] = { "Normal", "Sport", "Drift" };
	row("Drive", vformat(String::utf8("%s · %s"), front_driven && rear_driven ? "4WD" : (front_driven ? "FWD" : "RWD"), modes[Math::clamp(int(car->get_drive_mode()), 0, 2)]), INK);
	const double rate = car->get_fuel_rate() * 3600.0;
	const double kmh = car->get_speed_kmh();
	const double range = kmh > 8.0 && rate > 0.01 ? car->get_fuel_litres() / rate * kmh : car->get_fuel_litres() / 0.1;
	row("Range", vformat("%d km", int(Math::min(range, 1500.0))), car->get_fuel_litres() < 7.0 ? AMBER : INK);
	row("Oil", vformat(String::utf8("%.1f bar · %d %%"), car->get_oil_pressure(), int(car->get_oil_level() * 100.0)), car->get_oil_level() < 0.7 ? AMBER : INK);
	row("Battery", vformat("%.1f V", car->get_battery_voltage()), car->get_battery_voltage() < 12.0 ? AMBER : INK);
	String tyres;
	for (int i = 0; i < car->get_wheel_count() && i < 4; i++) {
		tyres += (i ? String::utf8(" · ") : String()) + vformat("%.1f", car->get_tyre_pressure(i));
	}
	row("Tyres (bar)", tyres, INK);
}
