#include "world/parking_course.h"

#include <godot_cpp/classes/box_mesh.hpp>
#include <godot_cpp/classes/box_shape3d.hpp>
#include <godot_cpp/classes/collision_shape3d.hpp>
#include <godot_cpp/classes/h_box_container.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/classes/margin_container.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/omni_light3d.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/shape3d.hpp>
#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/classes/v_box_container.hpp>
#include <godot_cpp/classes/vehicle_wheel3d.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/core/math.hpp>

#include "core/settings.h"
#include "ui/game_menu.h"
#include "ui/menu_style.h"
#include "vehicle/car_controller.h"
#include "vehicle/parking_sensors.h"
#include "world/garage.h"
#include "world/props.h"

using namespace godot;

namespace {

const Vector3 UP(0, 1, 0);
constexpr double BAY_WIDTH = 2.5; // m, a real car park's bay
constexpr double BAY_LENGTH = 5.0;
constexpr double AISLE = 6.0;
constexpr double LINE = 0.1; // m of white paint
constexpr double STRAIGHT = 6.0; // degrees: parked straight enough
constexpr double SETTLE = 0.8; // s parked before it counts
constexpr double TIME_LIMIT = 240.0;

struct LevelInfo {
	const char *name;
	const char *story;
};
const LevelInfo LEVELS[] = {
	{ "Forward bay parking", "Drive nose-first into the yellow bay between the two parked cars. Swing wide first, then turn in." },
	{ "Reverse bay parking", "Drive past the yellow bay and reverse into it. Watch both door mirrors: the lines appear in them as you come in." },
	{ "Angled bays", "The bays are angled for one-way traffic: drive straight in, nose first, without touching the cars either side." },
	{ "Parallel parking", "Pull up alongside the front car, then reverse into the gap behind it. Finish within 30 cm of the kerb, straight, without climbing it." },
	{ "Reverse into a garage", "From the street, reverse into the garage. There are only ~45 cm either side: use the mirrors and go slowly." },
	{ "Underground car park", "A narrow aisle, concrete pillars and low light: reverse into the yellow bay between a pillar and a parked car." },
	{ "Tight parallel parking", "A gap only about a metre longer than the car. Several moves will be needed; don't touch either car." },
};
constexpr int LEVEL_COUNT = sizeof(LEVELS) / sizeof(LEVELS[0]);

Ref<StandardMaterial3D> material(const Color &p_colour, double p_roughness = 0.9, double p_metallic = 0.0) {
	Ref<StandardMaterial3D> m;
	m.instantiate();
	m->set_albedo(p_colour);
	m->set_roughness(p_roughness);
	m->set_metallic(p_metallic);
	return m;
}

MeshInstance3D *box_mesh(Node3D *p_parent, const Vector3 &p_size, const Transform3D &p_at, const Ref<Material> &p_material) {
	Ref<BoxMesh> mesh;
	mesh.instantiate();
	mesh->set_size(p_size);
	MeshInstance3D *instance = memnew(MeshInstance3D);
	instance->set_mesh(mesh);
	instance->set_material_override(p_material);
	instance->set_transform(p_at);
	p_parent->add_child(instance);
	return instance;
}

String stars_text(int p_stars) {
	String text;
	for (int i = 0; i < 3; i++) {
		text += i < p_stars ? String::utf8("★") : String::utf8("☆");
	}
	return text;
}

} // namespace

void ParkingCourse::_enter_tree() {
	add_to_group("parking_course"); // the menu's Parking page finds us
}

void ParkingCourse::_ready() {
	_build_ground();
	_build_hud();
	level = Math::clamp(int(settings::load("parking", "level", 0)), 0, LEVEL_COUNT - 1);
	call_deferred("start_level", level); // after the Garage has its car
}

CarController *ParkingCourse::_car() const {
	Garage *g = Object::cast_to<Garage>(get_node_or_null(garage));
	return g ? g->get_car() : nullptr;
}

int ParkingCourse::get_level_count() const {
	return LEVEL_COUNT;
}

String ParkingCourse::get_level_name(int p_index) const {
	return String::utf8(LEVELS[Math::clamp(p_index, 0, LEVEL_COUNT - 1)].name);
}

String ParkingCourse::get_level_story(int p_index) const {
	return String::utf8(LEVELS[Math::clamp(p_index, 0, LEVEL_COUNT - 1)].story);
}

int ParkingCourse::get_best_stars(int p_index) const {
	return int(settings::load("parking", "stars_" + String::num_int64(p_index), 0));
}

// --- The world -------------------------------------------------------------------------

void ParkingCourse::_build_ground() {
	// A big asphalt yard (the levels are built on it), grass beyond, a few buildings round it.
	StaticBody3D *ground = memnew(StaticBody3D);
	ground->set_name("Ground");
	ground->set_meta("surface", "asphalt");
	ground->set_meta("grip", 1.0);
	add_child(ground);
	Ref<BoxShape3D> shape;
	shape.instantiate();
	shape->set_size(Vector3(600, 1, 600));
	CollisionShape3D *collision = memnew(CollisionShape3D);
	collision->set_shape(shape);
	collision->set_position(Vector3(0, -0.5, 0));
	ground->add_child(collision);
	Ref<StandardMaterial3D> asphalt = material(Color(0.19, 0.19, 0.2), 0.88);
	box_mesh(ground, Vector3(140, 0.2, 140), Transform3D(Basis(), Vector3(0, -0.1, 0)), asphalt);
	box_mesh(ground, Vector3(600, 0.2, 600), Transform3D(Basis(), Vector3(0, -0.13, 0)), material(Color(0.22, 0.33, 0.14), 0.95));
	const Ref<StandardMaterial3D> walls[3] = { material(Color(0.82, 0.78, 0.7)), material(Color(0.7, 0.72, 0.74)), material(Color(0.62, 0.5, 0.42)) };
	int k = 0;
	for (const double side : { -1.0, 1.0 }) {
		for (double along = -55.0; along <= 55.0; along += 22.0) {
			const double h = 7.0 + 4.0 * ((k * 7) % 3);
			box_mesh(this, Vector3(16, h, 12), Transform3D(Basis(), Vector3(along, h * 0.5, side * 82.0)), walls[k % 3]);
			box_mesh(this, Vector3(12, h * 0.8, 16), Transform3D(Basis(), Vector3(side * 82.0, h * 0.4, along)), walls[(k + 1) % 3]);
			k++;
		}
	}
}

void ParkingCourse::_clear_level() {
	if (level_root) {
		remove_child(level_root);
		level_root->queue_free();
	}
	level_root = memnew(Node3D);
	level_root->set_name("Level");
	add_child(level_root);
	cones.clear();
	kerb_body = nullptr;
	parallel = false;
}

void ParkingCourse::_paint(const Vector3 &p_from, const Vector3 &p_to, double p_width, bool p_target) {
	static Ref<StandardMaterial3D> white, yellow;
	if (white.is_null()) {
		white = material(Color(0.86, 0.86, 0.82), 0.6);
		yellow = material(Color(0.95, 0.75, 0.1), 0.5);
		yellow->set_emission(Color(0.3, 0.22, 0.0));
		yellow->set_feature(BaseMaterial3D::FEATURE_EMISSION, true);
	}
	const Vector3 d = p_to - p_from;
	const double length = Vector2(d.x, d.z).length();
	if (length < 0.01) {
		return;
	}
	const Basis basis(UP, Math::atan2(double(d.x), double(d.z)));
	MeshInstance3D *m = box_mesh(level_root, Vector3(p_width, 0.006, length), Transform3D(basis, (p_from + p_to) * 0.5 + Vector3(0, 0.003, 0)), p_target ? yellow : white);
	m->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
}

StaticBody3D *ParkingCourse::_solid(const Vector3 &p_size, const Transform3D &p_at, const String &p_what, bool p_fail) {
	static Ref<StandardMaterial3D> concrete;
	if (concrete.is_null()) {
		concrete = material(Color(0.6, 0.59, 0.56), 0.92);
	}
	StaticBody3D *body = memnew(StaticBody3D);
	body->set_meta("surface", "concrete");
	body->set_meta("grip", 0.9);
	body->set_transform(p_at);
	level_root->add_child(body);
	box_mesh(body, p_size, Transform3D(), concrete);
	Ref<BoxShape3D> shape;
	shape.instantiate();
	shape->set_size(p_size);
	CollisionShape3D *collision = memnew(CollisionShape3D);
	collision->set_shape(shape);
	body->add_child(collision);
	if (p_fail) {
		_watch(body, p_what);
	}
	return body;
}

StaticBody3D *ParkingCourse::_car_at(const Transform3D &p_at, unsigned p_seed) {
	const props::CarShape shape = props::CarShape(p_seed % 7 == 3 ? props::SHAPE_SUV : (p_seed % 3 == 1 ? props::SHAPE_HATCH : props::SHAPE_SEDAN));
	const double length = shape == props::SHAPE_HATCH ? 4.1 : (shape == props::SHAPE_SUV ? 4.7 : 4.6);
	const double width = shape == props::SHAPE_SUV ? 1.88 : 1.78;
	const Color paint = props::car_colour(int(p_seed * 2654435761u >> 28));
	StaticBody3D *car = props::parked_car(shape, paint, length, width);
	car->set_transform(p_at);
	level_root->add_child(car);
	static const char *names[10] = { "silver car", "black car", "white car", "grey car", "blue car", "red car", "beige car", "green car", "silver car", "dark grey car" };
	_watch(car, String("the parked ") + names[(p_seed * 2654435761u >> 28) % 10]);
	return car;
}

void ParkingCourse::_watch(StaticBody3D *p_body, const String &p_what) {
	// A touch sensor just round the body's shapes: any contact with our car is a touch.
	Area3D *area = memnew(Area3D);
	area->set_monitorable(false);
	for (int i = 0; i < p_body->get_child_count(); i++) {
		CollisionShape3D *source = Object::cast_to<CollisionShape3D>(p_body->get_child(i));
		if (!source || source->get_shape().is_null()) {
			continue;
		}
		CollisionShape3D *copy = memnew(CollisionShape3D);
		Ref<BoxShape3D> as_box = source->get_shape();
		if (as_box.is_valid()) {
			Ref<BoxShape3D> grown;
			grown.instantiate();
			grown->set_size(as_box->get_size() + Vector3(0.04, 0.04, 0.04));
			copy->set_shape(grown);
		} else {
			copy->set_shape(source->get_shape());
		}
		copy->set_transform(source->get_transform());
		area->add_child(copy);
	}
	p_body->add_child(area);
	area->connect("body_entered", callable_mp(this, &ParkingCourse::_on_touch).bind(p_what));
}

void ParkingCourse::_on_touch(Node3D *p_body, const String &p_what) {
	if (state != STATE_DRIVING || CarController::find_from(p_body) != _car() || !_car()) {
		return;
	}
	_finish(false, String::utf8("You touched ") + p_what + String::utf8(". In a test that is a fail."));
}

void ParkingCourse::_bays(int p_from, int p_to, const Transform3D &p_row, double p_width, double p_length, double p_spacing, int p_target, bool p_occupied_neighbours, unsigned p_seed) {
	// A row of bays along the row's +X, each running along its +Z from the aisle edge (z = 0).
	// p_spacing: distance between bay starts along X (angled bays are wider apart).
	const Vector3 axis = p_row.basis.get_column(2).normalized();
	const Vector3 along = p_row.basis.get_column(0).normalized();
	for (int k = p_from; k <= p_to + 1; k++) {
		const Vector3 start = p_row.origin + along * ((k - 0.5) * p_spacing);
		_paint(start, start + axis * p_length, LINE, (k == p_target || k == p_target + 1) && p_target >= p_from);
	}
	for (int k = p_from; k <= p_to; k++) {
		const Vector3 a = p_row.origin + along * ((k - 0.5) * p_spacing) + axis * p_length;
		_paint(a, a + along * p_spacing, LINE, k == p_target);
		if (k == p_target) {
			_paint(p_row.origin + along * ((k - 0.5) * p_spacing), p_row.origin + along * ((k + 0.5) * p_spacing), LINE * 0.6, true);
			continue;
		}
		const unsigned s = p_seed * 31u + unsigned(k + 50) * 7919u;
		const bool neighbour = Math::abs(k - p_target) == 1;
		if (!(neighbour && p_occupied_neighbours) && (s % 10) < 4) {
			continue; // an empty bay
		}
		const double jitter_x = ((s >> 3) % 100) / 100.0 * 0.3 - 0.15;
		const double jitter_yaw = ((s >> 9) % 100) / 100.0 * 0.06 - 0.03;
		const bool nose_out = (s >> 5) % 2 == 0;
		Vector3 centre = p_row.origin + along * (k * p_spacing + jitter_x) + axis * (p_length * 0.5 + 0.1);
		const Basis basis = Basis::looking_at(nose_out ? -axis : axis, UP, true).rotated(UP, jitter_yaw);
		_car_at(Transform3D(basis, centre), s);
	}
}

void ParkingCourse::_measure_car() {
	car_low = Vector3(-0.9, 0.2, -2.3);
	car_high = Vector3(0.9, 1.4, 2.3);
	CarController *car = _car();
	if (!car) {
		return;
	}
	Vector3 low(1e9, 1e9, 1e9), high = -low;
	for (int i = 0; i < car->get_child_count(); i++) {
		CollisionShape3D *collision = Object::cast_to<CollisionShape3D>(car->get_child(i));
		if (!collision || collision->get_shape().is_null()) {
			continue;
		}
		const AABB box = collision->get_transform().xform(collision->get_shape()->get_debug_mesh()->get_aabb());
		low = low.min(box.position);
		high = high.max(box.position + box.size);
	}
	if (low.x < high.x) {
		car_low = low;
		car_high = high;
	}
}

void ParkingCourse::_build_level(Kind p_kind) {
	const double L = car_high.z - car_low.z, W = car_high.x - car_low.x;
	// Real bay sizes, widened only if this car physically wouldn't fit.
	const double bw = Math::max(BAY_WIDTH, W + 0.7), bl = Math::max(BAY_LENGTH, L + 0.5);
	const unsigned seed = 1000u + unsigned(p_kind) * 97u;
	Transform3D start;
	auto heading = [](const Vector3 &p_forward, const Vector3 &p_at) { return Transform3D(Basis::looking_at(p_forward, UP, true), p_at + Vector3(0, 0.9, 0)); };

	switch (p_kind) {
		case BAY_FORWARD:
		case BAY_REVERSE: {
			// Bays both sides of a 6 m aisle; the target in the middle of the far row.
			_bays(-4, 4, Transform3D(), bw, bl, bw, 0, true, seed);
			_bays(-4, 4, Transform3D(Basis(UP, Math::PI), Vector3(0, 0, -AISLE)), bw, bl, bw, 99, false, seed + 5);
			// Wheel stops and a low wall behind the far row.
			_solid(Vector3(bw * 9, 0.9, 0.25), Transform3D(Basis(), Vector3(0, 0.45, bl + 0.6)), "the wall");
			target = Transform3D(Basis(), Vector3(0, 0, bl * 0.5));
			target_half = Vector2(bw * 0.5 + 0.05, bl * 0.5 + 0.05);
			facing = p_kind == BAY_FORWARD ? 1 : -1;
			allowed_moves = p_kind == BAY_FORWARD ? 1 : 2;
			par_time = p_kind == BAY_FORWARD ? 40.0 : 60.0;
			start = heading(Vector3(1, 0, 0), Vector3(-bw * 4.5 - 8.0, 0, -AISLE * 0.5));
			break;
		}
		case ANGLED: {
			// 60-degree bays (their axis turned 30 degrees toward the way in).
			const double angle = Math::deg_to_rad(30.0);
			const double spacing = bw / Math::cos(angle);
			const Basis row(UP, angle);
			// The row's X must stay along the aisle: build the row frame from the aisle and axis.
			const Vector3 axis = row.xform(Vector3(0, 0, 1));
			Basis frame;
			frame.set_column(0, Vector3(1, 0, 0));
			frame.set_column(1, UP);
			frame.set_column(2, axis);
			_bays(-4, 4, Transform3D(frame, Vector3()), bw, bl, spacing, 0, true, seed);
			_solid(Vector3(spacing * 10, 0.9, 0.25), Transform3D(Basis(), Vector3(axis.x * bl, 0.45, axis.z * bl + 0.8)), "the wall");
			target = Transform3D(Basis::looking_at(axis, UP, true), axis * (bl * 0.5));
			target_half = Vector2(bw * 0.5 + 0.05, bl * 0.5 + 0.05);
			facing = 1;
			allowed_moves = 1;
			par_time = 35.0;
			start = heading(Vector3(1, 0, 0), Vector3(-spacing * 4.5 - 10.0, 0, -AISLE * 0.5));
			break;
		}
		case PARALLEL:
		case PARALLEL_TIGHT: {
			// A street along +X; the kerb's face at z = 0, the pavement beyond (+Z), traffic
			// (and this car) driving +X on the right.
			parallel = true;
			const double gap = L + (p_kind == PARALLEL ? 1.9 : 1.1);
			const Ref<StandardMaterial3D> paving = material(Color(0.62, 0.61, 0.58), 0.95);
			kerb_body = _solid(Vector3(120, 0.13, 0.3), Transform3D(Basis(), Vector3(0, 0.065, 0.15)), "the kerb", false);
			StaticBody3D *pavement = _solid(Vector3(120, 0.13, 3.5), Transform3D(Basis(), Vector3(0, 0.065, 2.05)), "the pavement", false);
			pavement->set_meta("surface", "concrete");
			kerb_point = Vector3(0, 0, 0);
			kerb_normal = Vector3(0, 0, -1);
			const double lane = -(1.78 * 0.5 + 0.2);
			// The two cars either side of the gap, more along the street.
			const double rear_x = -gap * 0.5 - 2.3, front_x = gap * 0.5 + 2.3;
			_car_at(Transform3D(Basis(UP, Math::PI * 0.5), Vector3(rear_x, 0, lane)), seed + 1);
			_car_at(Transform3D(Basis(UP, Math::PI * 0.5), Vector3(front_x, 0, lane - 0.05)), seed + 2);
			_car_at(Transform3D(Basis(UP, Math::PI * 0.5), Vector3(front_x + 6.2, 0, lane + 0.03)), seed + 3);
			_car_at(Transform3D(Basis(UP, Math::PI * 0.5), Vector3(rear_x - 6.0, 0, lane)), seed + 4);
			_car_at(Transform3D(Basis(UP, Math::PI * 0.5), Vector3(rear_x - 12.5, 0, lane + 0.04)), seed + 5);
			// Road markings: the parking lane's edge, the centre line.
			for (double x = -50.0; x < 50.0; x += 6.0) {
				_paint(Vector3(x, 0, -6.2), Vector3(x + 3.0, 0, -6.2), 0.12);
			}
			_paint(Vector3(-50, 0, -2.3), Vector3(50, 0, -2.3), 0.1);
			// Lamp posts on the pavement (watch the mirror on that side).
			for (double x = -40.0; x <= 40.0; x += 16.0) {
				_solid(Vector3(0.14, 4.5, 0.14), Transform3D(Basis(), Vector3(x + 3.0, 2.25, 0.9)), "a lamp post");
			}
			target = Transform3D(Basis(UP, Math::PI * 0.5), Vector3(0, 0, -(W + 0.5) * 0.5));
			target_half = Vector2((W + 0.5) * 0.5, gap * 0.5);
			facing = 1;
			allowed_moves = p_kind == PARALLEL ? 2 : 4;
			par_time = p_kind == PARALLEL ? 60.0 : 90.0;
			start = heading(Vector3(1, 0, 0), Vector3(rear_x - 14.0, 0, lane - W - 1.2));
			break;
		}
		case GARAGE: {
			// A single garage: inside 45 cm either side of the car (but at least 2.6 m), door to -Z.
			const double gw = Math::max(2.6, W + 0.9), gl = Math::max(5.5, L + 0.9), height = 2.3;
			const Ref<StandardMaterial3D> render = material(Color(0.86, 0.84, 0.78), 0.95);
			_solid(Vector3(0.2, height, gl + 0.2), Transform3D(Basis(), Vector3(-(gw * 0.5 + 0.1), height * 0.5, gl * 0.5)), "the garage wall");
			_solid(Vector3(0.2, height, gl + 0.2), Transform3D(Basis(), Vector3(gw * 0.5 + 0.1, height * 0.5, gl * 0.5)), "the garage wall");
			_solid(Vector3(gw + 0.4, height, 0.2), Transform3D(Basis(), Vector3(0, height * 0.5, gl + 0.1)), "the back wall");
			_solid(Vector3(gw + 0.4, 0.3, 0.25), Transform3D(Basis(), Vector3(0, height - 0.15, -0.05)), "the door frame");
			_solid(Vector3(gw + 0.6, 0.15, gl + 0.6), Transform3D(Basis(), Vector3(0, height + 0.075, gl * 0.5)), "the roof", false);
			// Shelves and bins along the back, a light inside.
			_solid(Vector3(gw - 0.2, 1.6, 0.35), Transform3D(Basis(), Vector3(0, 0.8, gl - 0.2)), "the shelves");
			OmniLight3D *light = memnew(OmniLight3D);
			light->set_position(Vector3(0, height - 0.3, gl * 0.5));
			light->set_param(Light3D::PARAM_RANGE, 6.0);
			light->set_param(Light3D::PARAM_ENERGY, 1.2);
			level_root->add_child(light);
			// The house beside it and the driveway.
			StaticBody3D *house = _solid(Vector3(9, 6, 9), Transform3D(Basis(), Vector3(gw * 0.5 + 4.9, 3, gl * 0.5 - 1.0)), "the house");
			Object::cast_to<MeshInstance3D>(house->get_child(0))->set_material_override(render);
			_paint(Vector3(-gw * 0.5 - 0.5, 0, -9.0), Vector3(-gw * 0.5 - 0.5, 0, 0), 0.1);
			_paint(Vector3(gw * 0.5 + 0.5, 0, -9.0), Vector3(gw * 0.5 + 0.5, 0, 0), 0.1);
			target = Transform3D(Basis(), Vector3(0, 0, gl * 0.5));
			target_half = Vector2(gw * 0.5, gl * 0.5);
			facing = -1;
			allowed_moves = 3;
			par_time = 75.0;
			start = heading(Vector3(1, 0, 0), Vector3(-16.0, 0, -12.0));
			break;
		}
		case UNDERGROUND: {
			// A concrete box: bays both sides of a 5.5 m aisle, pillars between pairs of bays,
			// a low ceiling and strip lights.
			const double tight_bw = Math::max(2.45, W + 0.65);
			const double aisle = 5.5;
			const double half_x = tight_bw * 6.5;
			_bays(-5, 5, Transform3D(), tight_bw, bl, tight_bw, 0, true, seed);
			_bays(-5, 5, Transform3D(Basis(UP, Math::PI), Vector3(0, 0, -aisle)), tight_bw, bl, tight_bw, 99, true, seed + 9);
			const double ceiling = 2.5;
			_solid(Vector3(half_x * 2 + 1, 0.3, bl * 2 + aisle + 2), Transform3D(Basis(), Vector3(0, ceiling + 0.15, -aisle * 0.5)), "the ceiling", false);
			_solid(Vector3(half_x * 2 + 1, ceiling, 0.3), Transform3D(Basis(), Vector3(0, ceiling * 0.5, bl + 0.9)), "the wall");
			_solid(Vector3(half_x * 2 + 1, ceiling, 0.3), Transform3D(Basis(), Vector3(0, ceiling * 0.5, -aisle - bl - 0.9)), "the wall");
			_solid(Vector3(0.3, ceiling, bl * 2 + aisle + 2), Transform3D(Basis(), Vector3(half_x + 0.5, ceiling * 0.5, -aisle * 0.5)), "the end wall");
			// Pillars between every second bay, set a metre into the rows (the target has one on its right).
			for (int k = -5; k <= 5; k += 2) {
				const double x = (k + 0.5) * tight_bw;
				_solid(Vector3(0.5, ceiling, 0.5), Transform3D(Basis(), Vector3(x, ceiling * 0.5, 1.2)), "a pillar");
				_solid(Vector3(0.5, ceiling, 0.5), Transform3D(Basis(), Vector3(x, ceiling * 0.5, -aisle - 1.2)), "a pillar");
			}
			for (double x = -half_x + 3.0; x < half_x; x += 7.0) {
				OmniLight3D *light = memnew(OmniLight3D);
				light->set_position(Vector3(x, ceiling - 0.2, -aisle * 0.5));
				light->set_param(Light3D::PARAM_RANGE, 9.0);
				light->set_param(Light3D::PARAM_ENERGY, 1.4);
				light->set_color(Color(0.95, 0.97, 1.0));
				level_root->add_child(light);
				box_mesh(level_root, Vector3(1.2, 0.05, 0.12), Transform3D(Basis(), Vector3(x, ceiling - 0.03, -aisle * 0.5)), material(Color(1, 1, 1), 0.3))->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
			}
			target = Transform3D(Basis(), Vector3(0, 0, bl * 0.5));
			target_half = Vector2(tight_bw * 0.5 + 0.05, bl * 0.5 + 0.05);
			facing = -1;
			allowed_moves = 3;
			par_time = 80.0;
			start = heading(Vector3(1, 0, 0), Vector3(-half_x + 3.5, 0, -aisle * 0.5));
			break;
		}
	}
	// Cones at the corners of the street levels' approach: knock one and it's a fault.
	if (parallel) {
		for (const double x : { -30.0, -26.0 }) {
			RigidBody3D *c = props::cone();
			c->set_position(Vector3(x, 0.02, -6.0));
			level_root->add_child(c);
			cones.push_back({ c, c->get_position(), false });
		}
	}

	if (CarController *car = _car()) {
		car->set_engine_running(true);
		car->place_at(start);
		car->set_start_transform(start);
	}
}

void ParkingCourse::start_level(int p_index) {
	level = Math::clamp(p_index, 0, LEVEL_COUNT - 1);
	settings::save("parking", "level", level);
	_measure_car();
	_clear_level();
	CarController *car = _car();
	car_id = car ? car->get_instance_id() : ObjectID();
	_build_level(Kind(level));
	state = STATE_DRIVING;
	clock = 0.0;
	started = false;
	moves = 0;
	last_direction = 0;
	faults = 0;
	settled = 0.0;
	for (bool &w : wheel_on_kerb) {
		w = false;
	}
	result_panel->set_visible(false);
	title_label->set_text(vformat(String::utf8("Level %d of %d · "), level + 1, LEVEL_COUNT) + get_level_name(level));
	goal_label->set_text(get_level_story(level));
	if (car) {
		Input::get_singleton()->set_mouse_mode(Input::MOUSE_MODE_CAPTURED);
	}
}

Transform3D ParkingCourse::get_ideal_transform() const {
	// The car's footprint centred in the space, facing the way it must; parallel: 20 cm off the kerb.
	const Vector3 centre_local((car_low.x + car_high.x) * 0.5, 0, (car_low.z + car_high.z) * 0.5);
	Basis basis = target.basis;
	if (facing < 0) {
		basis = basis.rotated(UP, Math::PI);
	}
	Vector3 at = target.origin;
	if (parallel) {
		at = at + (-kerb_normal) * (target_half.x - (car_high.x - car_low.x) * 0.5 - 0.2);
	}
	return Transform3D(basis, at - basis.xform(centre_local) + Vector3(0, 0.6, 0));
}

// --- Judging ---------------------------------------------------------------------------------

void ParkingCourse::_physics_process(double p_delta) {
	CarController *car = _car();
	if (!car || !level_root) {
		return;
	}
	if (ObjectID(car->get_instance_id()) != car_id) {
		start_level(level); // a different car: rebuild round its size
		return;
	}
	if (state == STATE_DRIVING) {
		_evaluate(p_delta);
	}
	// The panel: time, moves, faults, what's still missing; the sensors if the car has them.
	String sensors;
	if (ParkingSensors *pdc = Object::cast_to<ParkingSensors>(car->get_node_or_null("ParkingSensors"))) {
		auto show = [](double d) { return d <= ParkingSensors::RANGE ? vformat("%.2f m", d) : String::utf8("–"); };
		if (pdc->is_active()) {
			sensors = String::utf8("   ·   Sensors front ") + show(pdc->get_front_distance()) + String::utf8(" · rear ") + show(pdc->get_rear_distance());
		}
	}
	stats_label->set_text(vformat(String::utf8("Time %d:%02d   ·   Moves %d (%d ok)   ·   Faults %d"), int(clock) / 60, int(clock) % 60, moves, allowed_moves, faults) + sensors);
	status_label->set_text(status);
}

void ParkingCourse::_evaluate(double p_delta) {
	CarController *car = _car();
	const Transform3D t = car->get_global_transform();
	const double speed = car->get_forward_speed();
	if (!started && Math::abs(speed) > 0.3) {
		started = true;
	}
	if (started) {
		clock += p_delta;
	}
	if (clock > TIME_LIMIT) {
		_finish(false, String::utf8("Out of time (4 minutes)."));
		return;
	}
	// Moves: each change between forward and reverse.
	if (Math::abs(speed) > 0.25) {
		const int direction = speed > 0.0 ? 1 : -1;
		if (last_direction != 0 && direction != last_direction) {
			moves++;
		}
		last_direction = direction;
	}
	// Faults: a wheel up on the kerb, a cone knocked over or out of place.
	if (kerb_body) {
		for (int i = 0; i < car->get_wheel_count() && i < 8; i++) {
			VehicleWheel3D *wheel = car->get_wheel(i);
			const bool on = wheel && wheel->is_in_contact() && wheel->get_contact_body() == kerb_body;
			if (on && !wheel_on_kerb[i]) {
				faults++;
				status = String::utf8("A wheel went up the kerb (fault).");
			}
			wheel_on_kerb[i] = on;
		}
	}
	for (Cone &cone : cones) {
		if (!cone.knocked && (cone.body->get_position().distance_to(cone.home) > 0.15 || cone.body->get_global_basis().get_column(1).y < 0.9)) {
			cone.knocked = true;
			faults++;
			status = String::utf8("You knocked a cone (fault).");
		}
	}

	// Where the car is: its footprint's corners in the space's frame.
	const Transform3D to_target = target.affine_inverse();
	int inside = 0;
	double kerb = 1e9;
	double max_out = 0.0;
	for (const double x : { double(car_low.x), double(car_high.x) }) {
		for (const double z : { double(car_low.z), double(car_high.z) }) {
			const Vector3 corner = t.xform(Vector3(x, 0, z));
			const Vector3 local = to_target.xform(corner);
			const double out = Math::max(Math::abs(local.x) - target_half.x, Math::abs(local.z) - target_half.y);
			max_out = Math::max(max_out, out);
			if (out <= 0.0) {
				inside++;
			}
			if (parallel) {
				kerb = Math::min(kerb, double((corner - kerb_point).dot(kerb_normal)));
			}
		}
	}
	Vector3 forward = t.basis.get_column(2);
	forward.y = 0.0;
	forward.normalize();
	Vector3 wanted = target.basis.get_column(2) * double(facing);
	wanted.y = 0.0;
	wanted.normalize();
	const double angle = Math::rad_to_deg(Math::acos(Math::clamp(double(forward.dot(wanted)), -1.0, 1.0)));
	const bool stopped = Math::abs(speed) < 0.05 && car->get_linear_velocity().length() < 0.08;
	const String selector = car->get_selector_text();
	const bool secured = car->is_handbrake_on() || selector == "P";

	if (inside < 4) {
		settled = 0.0;
		if (stopped && started && max_out < 1.5) {
			status = vformat(String::utf8("Not fully in the space yet (%d of 4 corners in)."), inside);
		} else if (!stopped) {
			status = String();
		}
		return;
	}
	if (angle > 90.0) {
		status = facing > 0 ? String::utf8("Wrong way round: this one goes in nose first.") : String::utf8("Wrong way round: reverse into this one.");
		settled = 0.0;
		return;
	}
	if (angle > STRAIGHT) {
		status = vformat(String::utf8("In the space, but not straight (%d°)."), int(Math::round(angle)));
		settled = 0.0;
		return;
	}
	if (parallel && kerb > 0.5) {
		status = vformat(String::utf8("Too far from the kerb (%.2f m): within 30 cm, 50 at most."), kerb);
		settled = 0.0;
		return;
	}
	if (!stopped) {
		status = String::utf8("In the space: stop.");
		settled = 0.0;
		return;
	}
	if (!secured) {
		status = String::utf8("Secure it: handbrake on (Space) or P.");
		settled = 0.0;
		return;
	}
	status = String::utf8("Parked…");
	settled += p_delta;
	if (settled >= SETTLE) {
		result_angle = angle;
		if (parallel) {
			result_offset = kerb;
		} else {
			// How far off centre (across the space).
			const Vector3 centre = to_target.xform(t.xform(Vector3((car_low.x + car_high.x) * 0.5, 0, (car_low.z + car_high.z) * 0.5)));
			result_offset = Math::abs(centre.x);
		}
		_finish(true, String());
	}
}

void ParkingCourse::_finish(bool p_success, const String &p_reason) {
	state = p_success ? STATE_DONE : STATE_FAILED;
	fail_reason = p_reason;
	if (p_success) {
		int stars = 3;
		stars -= moves > allowed_moves ? 1 : 0;
		stars -= (result_angle > 3.0 || result_offset > 0.3) ? 1 : 0;
		stars -= clock > par_time ? 1 : 0;
		stars -= faults;
		result_stars = Math::clamp(stars, 1, 3);
		const String key = "stars_" + String::num_int64(level);
		if (result_stars > get_best_stars(level)) {
			settings::save("parking", key, result_stars);
		}
	} else {
		result_stars = 0;
	}
	_show_result();
}

void ParkingCourse::_show_result() {
	result_panel->set_visible(true);
	next_button->set_visible(state == STATE_DONE);
	Input::get_singleton()->set_mouse_mode(Input::MOUSE_MODE_VISIBLE);
	if (state == STATE_FAILED) {
		result_title->set_text(String::utf8("Failed"));
		result_title->add_theme_color_override("font_color", Color(1.0, 0.4, 0.35));
		result_stars_label->set_text(String());
		result_text->set_text(fail_reason + String::utf8("\n\nBackspace or Retry to try again."));
		return;
	}
	result_title->set_text(String::utf8("Parked"));
	result_title->add_theme_color_override("font_color", Color(0.5, 0.9, 0.5));
	result_stars_label->set_text(stars_text(result_stars));
	String text;
	text += vformat(String::utf8("Time  %d:%02d  (par %d s)%s\n"), int(clock) / 60, int(clock) % 60, int(par_time), clock > par_time ? String::utf8("  –1") : String());
	text += vformat(String::utf8("Moves  %d  (%d expected)%s\n"), moves, allowed_moves, moves > allowed_moves ? String::utf8("  –1") : String());
	text += vformat(String::utf8("Straight to  %.1f°\n"), result_angle);
	text += parallel ? vformat(String::utf8("From the kerb  %.2f m\n"), result_offset) : vformat(String::utf8("Off centre  %.2f m\n"), result_offset);
	if (result_angle > 3.0 || result_offset > 0.3) {
		text += String::utf8("Neatness: aim for under 3° and 30 cm  –1\n");
	}
	if (faults > 0) {
		text += vformat(String::utf8("Faults  %d  –%d\n"), faults, faults);
	}
	text += vformat(String::utf8("\nBest  %s   ·   Enter = next level, Backspace = again"), stars_text(get_best_stars(level)));
	result_text->set_text(text);
}

void ParkingCourse::_on_levels() {
	if (GameMenu *menu = Object::cast_to<GameMenu>(get_tree()->get_first_node_in_group("game_menu"))) {
		menu->open();
		menu->call("show_page_named", "Parking");
	}
}

void ParkingCourse::_unhandled_input(const Ref<InputEvent> &p_event) {
	const Ref<InputEventKey> key = p_event;
	if (key.is_null() || !key->is_pressed() || key->is_echo() || state == STATE_DRIVING) {
		return;
	}
	if (key->get_keycode() == KEY_ENTER || key->get_keycode() == KEY_KP_ENTER) {
		if (state == STATE_DONE) {
			next_level();
		} else {
			retry();
		}
		get_viewport()->set_input_as_handled();
	} else if (key->get_keycode() == KEY_BACKSPACE) {
		retry();
		get_viewport()->set_input_as_handled();
	}
}

// --- On screen ---------------------------------------------------------------------------------

void ParkingCourse::_build_hud() {
	hud = memnew(CanvasLayer);
	hud->set_layer(5);
	add_child(hud);
	Control *root = memnew(Control);
	root->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	root->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	root->set_theme(menu_theme());
	hud->add_child(root);

	// The level panel, top left under the info panel's usual place... kept compact.
	PanelContainer *panel = memnew(PanelContainer);
	panel->add_theme_stylebox_override("panel", flat(Color(0.05, 0.055, 0.07, 0.82), 10, 12));
	panel->set_anchors_preset(Control::PRESET_CENTER_TOP);
	panel->set_offset(SIDE_LEFT, -300);
	panel->set_offset(SIDE_RIGHT, 300);
	panel->set_offset(SIDE_TOP, 124);
	panel->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	root->add_child(panel);
	VBoxContainer *list = memnew(VBoxContainer);
	list->add_theme_constant_override("separation", 2);
	panel->add_child(list);
	title_label = memnew(Label);
	title_label->add_theme_color_override("font_color", MENU_ACCENT);
	title_label->add_theme_font_size_override("font_size", 17);
	list->add_child(title_label);
	goal_label = memnew(Label);
	goal_label->add_theme_color_override("font_color", MENU_DIM);
	goal_label->add_theme_font_size_override("font_size", 13);
	goal_label->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	list->add_child(goal_label);
	stats_label = memnew(Label);
	stats_label->add_theme_font_size_override("font_size", 14);
	list->add_child(stats_label);
	status_label = memnew(Label);
	status_label->add_theme_font_size_override("font_size", 14);
	status_label->add_theme_color_override("font_color", Color(1.0, 0.85, 0.5));
	list->add_child(status_label);

	// The result, in the middle.
	result_panel = memnew(PanelContainer);
	result_panel->add_theme_stylebox_override("panel", flat(Color(0.06, 0.065, 0.08, 0.95), 14, 22));
	result_panel->set_anchors_preset(Control::PRESET_CENTER);
	result_panel->set_offset(SIDE_LEFT, -230);
	result_panel->set_offset(SIDE_RIGHT, 230);
	result_panel->set_offset(SIDE_TOP, -170);
	result_panel->set_offset(SIDE_BOTTOM, 170);
	result_panel->set_visible(false);
	root->add_child(result_panel);
	VBoxContainer *box = memnew(VBoxContainer);
	box->add_theme_constant_override("separation", 8);
	result_panel->add_child(box);
	result_title = memnew(Label);
	result_title->add_theme_font_size_override("font_size", 30);
	result_title->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	box->add_child(result_title);
	result_stars_label = memnew(Label);
	result_stars_label->add_theme_font_size_override("font_size", 40);
	result_stars_label->add_theme_color_override("font_color", Color(1.0, 0.8, 0.2));
	result_stars_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	box->add_child(result_stars_label);
	result_text = memnew(Label);
	result_text->add_theme_font_size_override("font_size", 15);
	result_text->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	result_text->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	box->add_child(result_text);
	HBoxContainer *buttons = memnew(HBoxContainer);
	buttons->add_theme_constant_override("separation", 8);
	buttons->set_alignment(BoxContainer::ALIGNMENT_CENTER);
	box->add_child(buttons);
	Button *again = memnew(Button);
	again->set_text("Retry");
	again->connect("pressed", callable_mp(this, &ParkingCourse::_on_retry));
	buttons->add_child(again);
	next_button = memnew(Button);
	next_button->set_text("Next level");
	next_button->connect("pressed", callable_mp(this, &ParkingCourse::_on_next));
	buttons->add_child(next_button);
	Button *levels = memnew(Button);
	levels->set_text("Levels");
	levels->connect("pressed", callable_mp(this, &ParkingCourse::_on_levels));
	buttons->add_child(levels);
}

void ParkingCourse::_bind_methods() {
	ClassDB::bind_method(D_METHOD("start_level", "index"), &ParkingCourse::start_level);
	ClassDB::bind_method(D_METHOD("retry"), &ParkingCourse::retry);
	ClassDB::bind_method(D_METHOD("next_level"), &ParkingCourse::next_level);
	ClassDB::bind_method(D_METHOD("get_level"), &ParkingCourse::get_level);
	ClassDB::bind_method(D_METHOD("get_level_count"), &ParkingCourse::get_level_count);
	ClassDB::bind_method(D_METHOD("get_level_name", "index"), &ParkingCourse::get_level_name);
	ClassDB::bind_method(D_METHOD("get_best_stars", "index"), &ParkingCourse::get_best_stars);
	ClassDB::bind_method(D_METHOD("get_ideal_transform"), &ParkingCourse::get_ideal_transform);
	ClassDB::bind_method(D_METHOD("get_state"), &ParkingCourse::get_state);
	ClassDB::bind_method(D_METHOD("get_result_stars"), &ParkingCourse::get_result_stars);
	ClassDB::bind_method(D_METHOD("set_garage", "path"), &ParkingCourse::set_garage);
	ClassDB::bind_method(D_METHOD("get_garage"), &ParkingCourse::get_garage);
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "garage", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Garage"), "set_garage", "get_garage");
}
