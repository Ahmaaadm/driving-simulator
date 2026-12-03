#include "ui/driving_score.h"

#include <godot_cpp/classes/font.hpp>
#include <godot_cpp/classes/panel_container.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/core/math.hpp>

#include "core/settings.h"
#include "world/traffic_light.h"
#include "ui/menu_style.h"

using namespace godot;

namespace {
constexpr double CLEAN_STRETCH = 500.0; // m of mistake-free driving per reward
constexpr double POPUP_LIFE = 3.0; // s
constexpr int MAX_POPUPS = 5;
const Color GOOD(0.45, 0.92, 0.5);
const Color BAD(1.0, 0.36, 0.3);
} // namespace

void DrivingScore::_ready() {
	set_mouse_filter(MOUSE_FILTER_IGNORE);
	VBoxContainer *column = memnew(VBoxContainer);
	column->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
	column->set_mouse_filter(MOUSE_FILTER_IGNORE);
	column->add_theme_constant_override("separation", 6);
	add_child(column);

	PanelContainer *panel = memnew(PanelContainer);
	panel->add_theme_stylebox_override("panel", flat(Color(0.02, 0.025, 0.035, 0.62), 8, 10));
	panel->set_mouse_filter(MOUSE_FILTER_IGNORE);
	column->add_child(panel);
	VBoxContainer *box = memnew(VBoxContainer);
	box->add_theme_constant_override("separation", 0);
	panel->add_child(box);
	Label *title = memnew(Label);
	title->set_text("SCORE");
	title->add_theme_font_size_override("font_size", 13);
	title->add_theme_color_override("font_color", MENU_ACCENT);
	box->add_child(title);
	score_label = memnew(Label);
	score_label->add_theme_font_size_override("font_size", 34);
	score_label->add_theme_color_override("font_color", MENU_TEXT);
	box->add_child(score_label);
	best_label = memnew(Label);
	best_label->add_theme_font_size_override("font_size", 13);
	best_label->add_theme_color_override("font_color", MENU_DIM);
	box->add_child(best_label);

	feed = memnew(VBoxContainer);
	feed->set_mouse_filter(MOUSE_FILTER_IGNORE);
	feed->add_theme_constant_override("separation", 2);
	column->add_child(feed);
	_refresh();
}

String DrivingScore::_best_key() const {
	const Node *scene = get_tree() ? get_tree()->get_current_scene() : nullptr;
	return scene ? scene->get_scene_file_path().get_file().get_basename() : String("map");
}

void DrivingScore::set_car(CarController *p_car) {
	car_ref.set(p_car);
}

void DrivingScore::_reset_state(CarController *p_car) {
	scored_car = p_car->get_instance_id();
	score = 0;
	best = int(settings::load("best_score", _best_key(), 0));
	for (double &c : cooldown) {
		c = 0.0;
	}
	was_running = p_car->is_engine_running();
	was_grinding = false;
	was_out_of_fuel = p_car->is_out_of_fuel();
	impacts = p_car->get_impact_count();
	last_speed = p_car->get_forward_speed();
	last_position = p_car->get_global_position();
	grace = 3.0;
	accel = 0.0;
	rev_time = slip_time = judder_time = speeding_time = handbrake_time = 0.0;
	clean_distance = 0.0;
	streak = 0;
	stop_from = 0.0;
	harsh_since_stop = false;
	_refresh();
}

void DrivingScore::add_points(int p_points, const String &p_reason) {
	if (p_points == 0) {
		return;
	}
	score += p_points;
	if (score > best) {
		best = score;
		settings::save("best_score", _best_key(), best);
	}
	_refresh();
	if (!feed) {
		return;
	}
	Label *line = memnew(Label);
	line->set_text(vformat("%s%d  %s", p_points > 0 ? "+" : "", p_points, p_reason));
	line->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	line->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	line->add_theme_font_size_override("font_size", 16);
	line->add_theme_color_override("font_color", p_points > 0 ? GOOD : BAD);
	line->add_theme_color_override("font_outline_color", Color(0, 0, 0));
	line->add_theme_constant_override("outline_size", 5);
	feed->add_child(line);
	feed->move_child(line, 0); // the newest on top
	popups.push_back({ line, 0.0 });
	while (popups.size() > MAX_POPUPS) {
		popups[0].label->queue_free();
		popups.remove_at(0);
	}
}

void DrivingScore::_mistake(Mistake p_kind, int p_points, const String &p_reason, double p_cooldown) {
	if (cooldown[p_kind] > 0.0) {
		return;
	}
	cooldown[p_kind] = p_cooldown;
	add_points(-p_points, p_reason);
	// A mistake ends the clean streak and spoils the stop in progress.
	clean_distance = 0.0;
	streak = 0;
	harsh_since_stop = true;
}

void DrivingScore::_refresh() {
	if (!score_label) {
		return;
	}
	score_label->set_text(String::num_int64(score));
	score_label->add_theme_color_override("font_color", score < 0 ? BAD : MENU_TEXT);
	best_label->set_text(vformat("BEST %d", best));
}

void DrivingScore::_process(double p_delta) {
	// The popups rise and fade.
	for (int i = int(popups.size()) - 1; i >= 0; i--) {
		popups[i].age += p_delta;
		const double left = POPUP_LIFE - popups[i].age;
		if (left <= 0.0) {
			popups[i].label->queue_free();
			popups.remove_at(i);
		} else {
			popups[i].label->set_modulate(Color(1, 1, 1, Math::min(1.0, left / 0.6)));
		}
	}

	CarController *car = car_ref.get();
	set_visible(car != nullptr);
	if (!car || p_delta <= 0.0) {
		return;
	}
	if (ObjectID(car->get_instance_id()) != scored_car) {
		_reset_state(car);
		return;
	}
	for (double &c : cooldown) {
		c = Math::max(0.0, c - p_delta);
	}
	// A reset or teleport jumps the car: let it settle again before anything counts.
	const Vector3 position = car->get_global_position();
	if (position.distance_to(last_position) > 10.0) {
		grace = 3.0;
	}
	last_position = position;
	if (grace > 0.0) {
		grace -= p_delta;
		was_running = car->is_engine_running();
		was_grinding = car->is_grinding_gears();
		was_out_of_fuel = car->is_out_of_fuel();
		impacts = car->get_impact_count();
		last_speed = car->get_forward_speed();
		accel = 0.0;
		rev_time = slip_time = judder_time = speeding_time = handbrake_time = 0.0;
		return;
	}

	const double speed = car->get_forward_speed(); // m/s, - backwards
	const double kmh = Math::abs(speed) * 3.6;
	// Acceleration along the car, smoothed (a bump in the road isn't harsh braking).
	const double raw_accel = (speed - last_speed) / p_delta;
	last_speed = speed;
	accel = Math::lerp(accel, raw_accel, Math::min(1.0, p_delta / 0.25));
	const double lateral = Math::abs(car->get_linear_velocity().length() * car->get_angular_velocity().y);

	// --- Mistakes.
	const bool running = car->is_engine_running();
	if (was_running && !running && car->is_engine_stalled()) {
		_mistake(STALL, 50, String::utf8("Stalled the engine"), 2.0);
	}
	was_running = running;

	if (car->get_impact_count() != impacts) {
		impacts = car->get_impact_count();
		const double hit = car->get_last_impact();
		// The hit itself decelerates the car: that isn't harsh braking or cornering.
		cooldown[HARSH_BRAKE] = Math::max(cooldown[HARSH_BRAKE], 2.0);
		cooldown[HARSH_CORNER] = Math::max(cooldown[HARSH_CORNER], 2.0);
		if (hit >= 8.0) {
			_mistake(CRASH, 300, String::utf8("Heavy crash"), 1.0);
		} else if (hit >= 4.0) {
			_mistake(CRASH, 150, String::utf8("Crash"), 1.0);
		} else if (hit >= 1.5) {
			_mistake(CRASH, 50, String::utf8("Hit something"), 1.0);
		}
	}

	const bool grinding = car->is_grinding_gears();
	if (grinding && !was_grinding) {
		_mistake(GRIND, 15, String::utf8("Ground the gears: clutch fully down"), 1.5);
	}
	was_grinding = grinding;

	rev_time = running && car->get_engine_rpm() > car->get_redline_rpm() * 0.98 ? rev_time + p_delta : 0.0;
	if (rev_time > 0.6) {
		_mistake(OVER_REV, 20, String::utf8("Over-revving"), 6.0);
	}

	if (accel < -7.0 && kmh > 15.0) {
		_mistake(HARSH_BRAKE, 10, String::utf8("Harsh braking"), 5.0);
	}
	if (lateral > 6.5 && kmh > 20.0) {
		_mistake(HARSH_CORNER, 10, String::utf8("Cornering too fast"), 5.0);
	}

	speeding_time = speed_limit > 0.0 && kmh > speed_limit + 5.0 ? speeding_time + p_delta : 0.0;
	if (speeding_time > 2.0) {
		_mistake(SPEEDING, 10, vformat(String::utf8("Speeding: the limit is %d km/h"), int(speed_limit)), 4.0);
	}

	handbrake_time = car->is_handbrake_on() && kmh > 10.0 && car->get_throttle() > 0.2 ? handbrake_time + p_delta : 0.0;
	if (handbrake_time > 1.0) {
		_mistake(HANDBRAKE, 15, String::utf8("Driving with the handbrake on"), 6.0);
	}

	slip_time = car->is_clutch_slipping() && car->get_gearbox_mode() != Drivetrain::MODE_AUTOMATIC ? slip_time + p_delta : 0.0;
	if (slip_time > 4.0) {
		_mistake(CLUTCH, 10, String::utf8("Riding the clutch"), 8.0);
	}

	judder_time = running && car->get_judder() > 0.35 ? judder_time + p_delta : 0.0;
	if (judder_time > 1.0) {
		_mistake(LUGGING, 5, String::utf8("Lugging the engine: change down"), 8.0);
	}

	if (car->get_coolant_temp() > 115.0) {
		_mistake(OVERHEAT, 25, String::utf8("Engine overheating: stop and let it cool"), 60.0);
	}

	const bool out_of_fuel = car->is_out_of_fuel();
	if (out_of_fuel && !was_out_of_fuel) {
		_mistake(FUEL, 30, String::utf8("Ran out of fuel"), 10.0);
	}
	was_out_of_fuel = out_of_fuel;

	// Red lights: crossing a stop line, in its lane and its direction, while the light is red.
	const Vector3 car_at = car->get_global_position();
	for (Variant node : get_tree()->get_nodes_in_group("traffic_lights")) {
		TrafficLight *light = Object::cast_to<TrafficLight>(node);
		if (!light) {
			continue;
		}
		const Vector3 rel = car_at - light->get_stop_point();
		if (rel.length_squared() > 60.0 * 60.0) {
			continue;
		}
		const Vector3 dir = light->get_stop_direction();
		const double along = rel.dot(dir);
		const Vector3 side = rel - dir * along;
		const double lateral = Vector2(side.x, side.z).length();
		const uint64_t id = light->get_instance_id();
		const auto before = stop_line_side.find(id);
		if (before != stop_line_side.end() && before->second < 0.0 && along >= 0.0 && lateral < light->get_stop_half_width() && light->is_red() && speed * dir.dot(car->get_global_basis().get_column(2)) > 0.5) {
			_mistake(RED_LIGHT, 150, String::utf8("Ran a red light"), 3.0);
		}
		stop_line_side[id] = along;
	}

	// --- Clean driving: every 500 m without a mistake, worth more the longer the streak.
	if (speed > 1.5) {
		clean_distance += speed * p_delta;
	}
	if (clean_distance >= CLEAN_STRETCH) {
		clean_distance -= CLEAN_STRETCH;
		streak++;
		const int points = Math::min(10 + 5 * (streak - 1), 50);
		add_points(points, streak > 1 ? vformat(String::utf8("Clean driving ×%d"), streak) : String::utf8("Clean driving"));
	}

	// A smooth stop: down from over 25 km/h to rest without harsh braking or a mistake.
	if (kmh > 25.0) {
		stop_from = kmh;
		harsh_since_stop = false;
	} else if (kmh < 0.5 && stop_from > 0.0) {
		if (!harsh_since_stop) {
			add_points(5, String::utf8("Smooth stop"));
		}
		stop_from = 0.0;
	}
	if (accel < -5.0) {
		harsh_since_stop = true;
	}
}

void DrivingScore::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_car", "car"), &DrivingScore::set_car);
	ClassDB::bind_method(D_METHOD("get_car"), &DrivingScore::get_car);
	ClassDB::bind_method(D_METHOD("set_speed_limit", "kmh"), &DrivingScore::set_speed_limit);
	ClassDB::bind_method(D_METHOD("get_speed_limit"), &DrivingScore::get_speed_limit);
	ClassDB::bind_method(D_METHOD("get_score"), &DrivingScore::get_score);
	ClassDB::bind_method(D_METHOD("get_best"), &DrivingScore::get_best);
	ClassDB::bind_method(D_METHOD("add_points", "points", "reason"), &DrivingScore::add_points);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "car", PROPERTY_HINT_NODE_TYPE, "CarController"), "set_car", "get_car");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "speed_limit", PROPERTY_HINT_RANGE, "0,200,5,suffix:km/h"), "set_speed_limit", "get_speed_limit");
}
