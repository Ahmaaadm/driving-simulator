#include "world/parking_lot.h"

#include <godot_cpp/classes/box_mesh.hpp>
#include <godot_cpp/classes/box_shape3d.hpp>
#include <godot_cpp/classes/collision_shape3d.hpp>
#include <godot_cpp/classes/cylinder_mesh.hpp>
#include <godot_cpp/classes/cylinder_shape3d.hpp>
#include <godot_cpp/classes/label3d.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/omni_light3d.hpp>
#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/classes/static_body3d.hpp>
#include <godot_cpp/core/math.hpp>

#include "world/road.h"

using namespace godot;

namespace {
const Vector3 UP(0, 1, 0);

Ref<StandardMaterial3D> make_material(const Color &p_colour, double p_roughness = 0.8, double p_metallic = 0.0) {
	Ref<StandardMaterial3D> m;
	m.instantiate();
	m->set_albedo(p_colour);
	m->set_roughness(p_roughness);
	m->set_metallic(p_metallic);
	return m;
}
} // namespace

void ParkingLot::_enter_tree() {
	add_to_group("flat_areas"); // the terrain levels the ground under us
	add_to_group("parkings"); // the mini map shows us
	add_to_group("night_listeners");
}

void ParkingLot::_ready() {
	_place(); // now: the terrain reads where we are when it builds, a frame later
	_build();
}

void ParkingLot::_place() {
	Road *source = Object::cast_to<Road>(get_node_or_null(road));
	ERR_FAIL_NULL_MSG(source, "ParkingLot needs its road.");
	const std::vector<Road::Sample> &samples = source->get_samples();
	ERR_FAIL_COND(samples.size() < 2);
	const Transform3D to_global = source->get_global_transform();
	const double spacing = source->get_length() / Math::max(1, int(samples.size()) - (source->get_closed() ? 0 : 1));
	Basis basis;
	Vector3 origin;
	if (side == 0) {
		// Straight ahead of the road's end.
		const Road::Sample &end = samples.back();
		const Vector3 forward = Vector3(end.forward.x, 0, end.forward.z).normalized();
		const Vector3 x = UP.cross(forward).normalized();
		basis = Basis(x, UP, forward);
		origin = end.position + forward * (size.y * 0.5 - 0.6);
	} else {
		const int n = int(samples.size());
		int i = int(Math::round(along / spacing));
		i = source->get_closed() ? (i % n + n) % n : Math::clamp(i, 0, n - 1);
		const Road::Sample &s = samples[i];
		const Vector3 forward = Vector3(s.forward.x, 0, s.forward.z).normalized();
		const Vector3 away = forward.cross(UP).normalized() * double(side);
		// Along the road it follows the road's grade (a long lot on a hill would otherwise float
		// at one end and sink at the other); across, it is level, at the height of the road's
		// paved edge on its side (banking, kerb and shoulder fall included).
		Vector3 x = UP.cross(away).normalized();
		const Vector3 slope = s.forward.normalized() * (x.dot(s.forward) < 0.0 ? -1.0 : 1.0);
		x = (slope - away * slope.dot(away)).normalized();
		basis = Basis(x, away.cross(x).normalized(), away);
		const Vector2 edge = Road::section_point(s, side > 0 ? 6 : 1);
		const double edge_height = (s.position + s.right * edge.x + s.up * edge.y).y;
		origin = s.position + away * (s.paved() + 0.3 + size.y * 0.5);
		origin.y = edge_height;
	}
	set_global_transform(to_global * Transform3D(basis, origin));
}

Node3D *ParkingLot::_box(Node3D *p_parent, const Vector3 &p_size, const Transform3D &p_at, const Ref<Material> &p_material, bool p_solid) {
	Ref<BoxMesh> mesh;
	mesh.instantiate();
	mesh->set_size(p_size);
	MeshInstance3D *instance = memnew(MeshInstance3D);
	instance->set_mesh(mesh);
	instance->set_material_override(p_material);
	instance->set_transform(p_at);
	p_parent->add_child(instance);
	if (p_solid) {
		Ref<BoxShape3D> shape;
		shape.instantiate();
		shape->set_size(p_size);
		CollisionShape3D *collision = memnew(CollisionShape3D);
		collision->set_shape(shape);
		collision->set_transform(p_at);
		body->add_child(collision);
	}
	return instance;
}

void ParkingLot::_build() {
	if (built) {
		built->queue_free();
	}
	lights.clear();
	built = memnew(Node3D);
	built->set_name("Built");
	add_child(built);
	Ref<RandomNumberGenerator> random;
	random.instantiate();
	random->set_seed(seed);

	const double L = size.x, D = size.y;
	const Ref<StandardMaterial3D> asphalt = make_material(Color(0.15, 0.15, 0.16), 0.9);
	const Ref<StandardMaterial3D> concrete = make_material(Color(0.62, 0.61, 0.58), 0.9);
	const Ref<StandardMaterial3D> paint = make_material(Color(0.88, 0.88, 0.85), 0.6);
	const Ref<StandardMaterial3D> metal = make_material(Color(0.5, 0.52, 0.54), 0.45, 0.6);
	const Ref<StandardMaterial3D> blue = make_material(Color(0.08, 0.28, 0.72), 0.4);
	glow.instantiate();
	glow->set_albedo(Color(0.95, 0.9, 0.75));
	glow->set_feature(BaseMaterial3D::FEATURE_EMISSION, true);
	glow->set_emission(Color(1.0, 0.85, 0.6));

	// The ground: a slab you drive onto (asphalt grip), the solid things on the kerb body.
	StaticBody3D *ground = memnew(StaticBody3D);
	ground->set_name("Ground");
	ground->set_meta("surface", "asphalt");
	ground->set_meta("grip", 1.0);
	built->add_child(ground);
	{
		Ref<BoxShape3D> shape;
		shape.instantiate();
		shape->set_size(Vector3(L, 1.0, D));
		CollisionShape3D *collision = memnew(CollisionShape3D);
		collision->set_shape(shape);
		collision->set_position(Vector3(0, -0.48, 0));
		ground->add_child(collision);
		Ref<BoxMesh> slab;
		slab.instantiate();
		slab->set_size(Vector3(L, 1.0, D));
		MeshInstance3D *mesh = memnew(MeshInstance3D);
		mesh->set_mesh(slab);
		mesh->set_material_override(asphalt);
		mesh->set_position(Vector3(0, -0.48, 0));
		built->add_child(mesh);
	}
	body = memnew(StaticBody3D);
	body->set_name("Solid");
	body->set_meta("surface", "concrete");
	built->add_child(body);

	// Kerbs on the three sides away from the road.
	_box(built, Vector3(L, 0.15, 0.25), Transform3D(Basis(), Vector3(0, 0.07, D * 0.5 - 0.125)), concrete, true);
	for (const double sx : { -1.0, 1.0 }) {
		_box(built, Vector3(0.25, 0.15, D), Transform3D(Basis(), Vector3(sx * (L * 0.5 - 0.125), 0.07, 0)), concrete, true);
	}

	// Bays along the far side (the fuel station's shop and the viewpoint's benches keep a part).
	double bays_from = -L * 0.5 + 1.0, bays_to = L * 0.5 - 1.0;
	if (style == STYLE_FUEL) {
		bays_to = L * 0.5 - 13.0;
	} else if (style == STYLE_VIEWPOINT) {
		bays_to = 0.0;
	}
	const double bay_w = 2.6, bay_d = 5.0;
	const double row_z = D * 0.5 - 0.4 - bay_d * 0.5;
	const int bays = Math::max(0, int((bays_to - bays_from) / bay_w));
	for (int k = 0; k <= bays; k++) {
		_box(built, Vector3(0.12, 0.012, bay_d), Transform3D(Basis(), Vector3(bays_from + k * bay_w, 0.03, row_z)), paint, false);
	}
	if (bays > 0) {
		_box(built, Vector3(bays * bay_w, 0.012, 0.12), Transform3D(Basis(), Vector3(bays_from + bays * bay_w * 0.5, 0.03, row_z - bay_d * 0.5)), paint, false);
	}

	// Parked cars: simple shapes in random bays, random colours.
	const Color colours[] = { Color(0.75, 0.75, 0.74), Color(0.1, 0.1, 0.11), Color(0.55, 0.08, 0.06), Color(0.12, 0.22, 0.45),
		Color(0.9, 0.9, 0.88), Color(0.35, 0.36, 0.38), Color(0.6, 0.5, 0.3), Color(0.2, 0.35, 0.25) };
	std::vector<int> free_bays;
	for (int k = 0; k < bays; k++) {
		free_bays.push_back(k);
	}
	const Ref<StandardMaterial3D> glass = make_material(Color(0.06, 0.08, 0.1), 0.1, 0.3);
	const Ref<StandardMaterial3D> tyre = make_material(Color(0.05, 0.05, 0.05), 0.9);
	Ref<CylinderMesh> wheel;
	wheel.instantiate();
	wheel->set_top_radius(0.32);
	wheel->set_bottom_radius(0.32);
	wheel->set_height(0.22);
	wheel->set_radial_segments(12);
	for (int c = 0; c < cars && !free_bays.empty(); c++) {
		const int pick = random->randi_range(0, int(free_bays.size()) - 1);
		const int bay = free_bays[pick];
		free_bays.erase(free_bays.begin() + pick);
		const double x = bays_from + (bay + 0.5) * bay_w;
		const double dir = random->randf() < 0.5 ? 1.0 : -1.0; // nose in or out
		const Transform3D car(Basis(UP, dir > 0 ? 0.0 : Math::PI).rotated(UP, random->randf_range(-0.04, 0.04)), Vector3(x, 0, row_z + random->randf_range(-0.2, 0.2)));
		const Ref<StandardMaterial3D> paint_car = make_material(colours[random->randi_range(0, 7)], 0.35, 0.4);
		_box(built, Vector3(1.75, 0.62, 4.2), car * Transform3D(Basis(), Vector3(0, 0.6, 0)), paint_car, false);
		_box(built, Vector3(1.55, 0.5, 2.1), car * Transform3D(Basis(), Vector3(0, 1.14, -0.25)), glass, false);
		_box(built, Vector3(1.57, 0.06, 2.0), car * Transform3D(Basis(), Vector3(0, 1.41, -0.25)), paint_car, false);
		for (const double wx : { -0.8, 0.8 }) {
			for (const double wz : { -1.35, 1.35 }) {
				MeshInstance3D *w = memnew(MeshInstance3D);
				w->set_mesh(wheel);
				w->set_material_override(tyre);
				w->set_transform(car * Transform3D(Basis(Vector3(0, 0, 1), Math::PI * 0.5), Vector3(wx, 0.32, wz)));
				built->add_child(w);
			}
		}
		Ref<BoxShape3D> shape;
		shape.instantiate();
		shape->set_size(Vector3(1.8, 1.4, 4.3));
		CollisionShape3D *collision = memnew(CollisionShape3D);
		collision->set_shape(shape);
		collision->set_transform(car * Transform3D(Basis(), Vector3(0, 0.72, 0)));
		body->add_child(collision);
	}

	// The P sign at the entrance, with the place's name; readable from both ways.
	{
		const Vector3 at(-L * 0.5 + 1.0, 0, -D * 0.5 + 0.8);
		_box(built, Vector3(0.08, 2.6, 0.08), Transform3D(Basis(), at + Vector3(0, 1.3, 0)), metal, false);
		_box(built, Vector3(0.04, 1.05, 0.85), Transform3D(Basis(), at + Vector3(0, 2.15, 0)), blue, false);
		for (const double face : { -1.0, 1.0 }) {
			const Basis facing(UP, face * Math::PI * 0.5); // a label faces +Z: turn it to +-X
			Label3D *p = memnew(Label3D);
			p->set_text(style == STYLE_FUEL ? String::utf8("P ⛽") : String("P"));
			p->set_font_size(56);
			p->set_pixel_size(0.01);
			p->set_outline_size(0);
			p->set_draw_flag(Label3D::FLAG_DOUBLE_SIDED, false);
			p->set_transform(Transform3D(facing, at + Vector3(face * 0.03, 2.35, 0)));
			built->add_child(p);
			if (!title.is_empty()) {
				Label3D *name = memnew(Label3D);
				name->set_text(title.to_upper());
				name->set_font_size(12);
				name->set_pixel_size(0.01);
				name->set_outline_size(0);
				name->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
				name->set_width(78);
				name->set_draw_flag(Label3D::FLAG_DOUBLE_SIDED, false);
				name->set_transform(Transform3D(facing, at + Vector3(face * 0.03, 1.85, 0)));
				built->add_child(name);
			}
		}
	}

	// A lamp over the far side.
	auto lamp = [&](const Vector3 &p_at, double p_height, double p_range, bool p_post = true) {
		if (p_post) {
			_box(built, Vector3(0.12, p_height, 0.12), Transform3D(Basis(), p_at + Vector3(0, p_height * 0.5, 0)), metal, true);
			_box(built, Vector3(0.5, 0.15, 0.5), Transform3D(Basis(), p_at + Vector3(0, p_height, 0)), glow, false);
		}
		OmniLight3D *light = memnew(OmniLight3D);
		light->set_param(Light3D::PARAM_RANGE, p_range);
		light->set_param(Light3D::PARAM_ENERGY, 1.6);
		light->set_param(Light3D::PARAM_ATTENUATION, 1.2);
		light->set_color(Color(1.0, 0.8, 0.55));
		light->set_position(p_at + Vector3(0, p_height - 0.3, 0));
		light->set_visible(false);
		light->set_enable_distance_fade(true);
		light->set_distance_fade_begin(150.0);
		light->set_distance_fade_length(40.0);
		built->add_child(light);
		lights.push_back(ObjectID(light->get_instance_id()));
	};
	if (style != STYLE_FUEL) {
		lamp(Vector3(0, 0, D * 0.5 - 0.6), 6.0, 22.0);
	}

	if (style == STYLE_FUEL) {
		// The forecourt: a canopy on four pillars over two pump islands, the shop behind.
		const Vector3 c(-L * 0.12, 0, -D * 0.5 + 6.5);
		const Vector2 roof(Math::min(14.0, L * 0.4), 8.0);
		const Ref<StandardMaterial3D> white = make_material(Color(0.92, 0.92, 0.9), 0.5);
		const Ref<StandardMaterial3D> red = make_material(Color(0.75, 0.1, 0.08), 0.5);
		_box(built, Vector3(roof.x, 0.5, roof.y), Transform3D(Basis(), c + Vector3(0, 5.2, 0)), white, false);
		_box(built, Vector3(roof.x + 0.05, 0.25, roof.y + 0.05), Transform3D(Basis(), c + Vector3(0, 5.2, 0)), red, false);
		_box(built, Vector3(roof.x - 1.0, 0.05, roof.y - 1.0), Transform3D(Basis(), c + Vector3(0, 4.93, 0)), glow, false);
		for (const double sx : { -1.0, 1.0 }) {
			for (const double sz : { -1.0, 1.0 }) {
				_box(built, Vector3(0.35, 5.0, 0.35), Transform3D(Basis(), c + Vector3(sx * (roof.x * 0.5 - 0.8), 2.5, sz * (roof.y * 0.5 - 0.8))), white, true);
			}
			_box(built, Vector3(4.0, 0.18, 1.1), Transform3D(Basis(), c + Vector3(sx * 3.0, 0.09, 0)), make_material(Color(0.7, 0.7, 0.68)), true);
			for (const double px : { -1.0, 1.0 }) {
				_box(built, Vector3(0.7, 1.8, 0.5), Transform3D(Basis(), c + Vector3(sx * 3.0 + px * 1.0, 1.08, 0)), red, true);
				_box(built, Vector3(0.5, 0.35, 0.52), Transform3D(Basis(), c + Vector3(sx * 3.0 + px * 1.0, 1.6, 0)), make_material(Color(0.1, 0.15, 0.2), 0.2), false);
			}
		}
		for (const double sx : { -1.0, 1.0 }) {
			lamp(c + Vector3(sx * 3.0, 0, 0), 4.9, 16.0, false); // lights in the canopy's ceiling
		}
		// The shop.
		const Vector3 shop(L * 0.5 - 6.5, 0, D * 0.5 - 4.2);
		_box(built, Vector3(10.0, 3.6, 6.5), Transform3D(Basis(), shop + Vector3(0, 1.8, 0)), make_material(Color(0.9, 0.88, 0.82)), true);
		_box(built, Vector3(7.0, 2.2, 0.06), Transform3D(Basis(), shop + Vector3(-0.8, 1.3, -3.26)), make_material(Color(0.08, 0.1, 0.12), 0.1, 0.3), false);
		_box(built, Vector3(10.1, 0.6, 6.6), Transform3D(Basis(), shop + Vector3(0, 3.6, 0)), red, false);
		Label3D *sign = memnew(Label3D);
		sign->set_text(title.is_empty() ? String("FUEL & SHOP") : title.to_upper());
		sign->set_font_size(40);
		sign->set_pixel_size(0.01);
		sign->set_outline_size(0);
		sign->set_modulate(Color(1, 1, 1));
		sign->set_transform(Transform3D(Basis(UP, Math::PI), shop + Vector3(0, 3.6, -3.32)));
		built->add_child(sign);
	} else if (style == STYLE_VIEWPOINT) {
		// A railing along the drop, and benches looking out over it.
		for (double x = -L * 0.5 + 0.5; x <= L * 0.5 - 0.4; x += 2.0) {
			_box(built, Vector3(0.08, 1.05, 0.08), Transform3D(Basis(), Vector3(x, 0.52, D * 0.5 - 0.3)), metal, false);
		}
		_box(built, Vector3(L - 0.8, 0.07, 0.07), Transform3D(Basis(), Vector3(0, 1.02, D * 0.5 - 0.3)), metal, false);
		_box(built, Vector3(L - 0.8, 0.05, 0.05), Transform3D(Basis(), Vector3(0, 0.55, D * 0.5 - 0.3)), metal, false);
		Ref<BoxShape3D> rail;
		rail.instantiate();
		rail->set_size(Vector3(L - 0.8, 1.1, 0.25));
		CollisionShape3D *collision = memnew(CollisionShape3D);
		collision->set_shape(rail);
		collision->set_position(Vector3(0, 0.55, D * 0.5 - 0.3));
		body->add_child(collision);
		const Ref<StandardMaterial3D> wood = make_material(Color(0.42, 0.28, 0.16));
		for (const double x : { L * 0.18, L * 0.36 }) {
			const Vector3 b(x, 0, D * 0.5 - 2.0);
			_box(built, Vector3(1.8, 0.07, 0.45), Transform3D(Basis(), b + Vector3(0, 0.45, 0)), wood, true);
			_box(built, Vector3(1.8, 0.4, 0.06), Transform3D(Basis(), b + Vector3(0, 0.75, -0.24)), wood, false);
			for (const double lx : { -0.75, 0.75 }) {
				_box(built, Vector3(0.07, 0.45, 0.4), Transform3D(Basis(), b + Vector3(lx, 0.22, 0)), metal, false);
			}
		}
	} else if (style == STYLE_SQUARE) {
		// A stone fountain in the middle of the square.
		const Ref<StandardMaterial3D> stone = make_material(Color(0.72, 0.68, 0.6));
		Ref<CylinderMesh> basin;
		basin.instantiate();
		basin->set_top_radius(2.6);
		basin->set_bottom_radius(2.7);
		basin->set_height(0.6);
		MeshInstance3D *b = memnew(MeshInstance3D);
		b->set_mesh(basin);
		b->set_material_override(stone);
		b->set_position(Vector3(0, 0.3, -1.0));
		built->add_child(b);
		Ref<CylinderMesh> water;
		water.instantiate();
		water->set_top_radius(2.35);
		water->set_bottom_radius(2.35);
		water->set_height(0.04);
		Ref<StandardMaterial3D> wet = make_material(Color(0.2, 0.42, 0.5), 0.05, 0.2);
		MeshInstance3D *w = memnew(MeshInstance3D);
		w->set_mesh(water);
		w->set_material_override(wet);
		w->set_position(Vector3(0, 0.56, -1.0));
		built->add_child(w);
		Ref<CylinderMesh> column;
		column.instantiate();
		column->set_top_radius(0.25);
		column->set_bottom_radius(0.4);
		column->set_height(1.8);
		MeshInstance3D *col = memnew(MeshInstance3D);
		col->set_mesh(column);
		col->set_material_override(stone);
		col->set_position(Vector3(0, 0.9, -1.0));
		built->add_child(col);
		Ref<CylinderShape3D> shape;
		shape.instantiate();
		shape->set_radius(2.7);
		shape->set_height(0.6);
		CollisionShape3D *collision = memnew(CollisionShape3D);
		collision->set_shape(shape);
		collision->set_position(Vector3(0, 0.3, -1.0));
		body->add_child(collision);
	}
	set_night(night);
}

void ParkingLot::set_night(bool p_night) {
	night = p_night;
	for (const ObjectID &id : lights) {
		if (Light3D *light = Object::cast_to<Light3D>(ObjectDB::get_instance(id))) {
			light->set_visible(night);
		}
	}
	if (glow.is_valid()) {
		glow->set_emission_energy_multiplier(night ? 3.0 : 0.0);
	}
}

void ParkingLot::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_road", "road"), &ParkingLot::set_road);
	ClassDB::bind_method(D_METHOD("get_road"), &ParkingLot::get_road);
	ClassDB::bind_method(D_METHOD("set_along", "metres"), &ParkingLot::set_along);
	ClassDB::bind_method(D_METHOD("get_along"), &ParkingLot::get_along);
	ClassDB::bind_method(D_METHOD("set_side", "side"), &ParkingLot::set_side);
	ClassDB::bind_method(D_METHOD("get_side"), &ParkingLot::get_side);
	ClassDB::bind_method(D_METHOD("set_size", "size"), &ParkingLot::set_size);
	ClassDB::bind_method(D_METHOD("get_size"), &ParkingLot::get_size);
	ClassDB::bind_method(D_METHOD("set_style", "style"), &ParkingLot::set_style);
	ClassDB::bind_method(D_METHOD("get_style"), &ParkingLot::get_style);
	ClassDB::bind_method(D_METHOD("set_title", "title"), &ParkingLot::set_title);
	ClassDB::bind_method(D_METHOD("get_title"), &ParkingLot::get_title);
	ClassDB::bind_method(D_METHOD("set_cars", "count"), &ParkingLot::set_cars);
	ClassDB::bind_method(D_METHOD("get_cars"), &ParkingLot::get_cars);
	ClassDB::bind_method(D_METHOD("set_seed", "seed"), &ParkingLot::set_seed);
	ClassDB::bind_method(D_METHOD("get_seed"), &ParkingLot::get_seed);
	ClassDB::bind_method(D_METHOD("get_half_size"), &ParkingLot::get_half_size);
	ClassDB::bind_method(D_METHOD("set_night", "night"), &ParkingLot::set_night);

	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "road", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Road"), "set_road", "get_road");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "along", PROPERTY_HINT_RANGE, "0,20000,0.1,suffix:m"), "set_along", "get_along");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "side", PROPERTY_HINT_RANGE, "-1,1,1"), "set_side", "get_side");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "size", PROPERTY_HINT_NONE, "suffix:m"), "set_size", "get_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "style", PROPERTY_HINT_ENUM, "Parking,Fuel station,Viewpoint,Village square"), "set_style", "get_style");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "title"), "set_title", "get_title");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "cars", PROPERTY_HINT_RANGE, "0,40,1"), "set_cars", "get_cars");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "seed"), "set_seed", "get_seed");

	BIND_ENUM_CONSTANT(STYLE_PARKING);
	BIND_ENUM_CONSTANT(STYLE_FUEL);
	BIND_ENUM_CONSTANT(STYLE_VIEWPOINT);
	BIND_ENUM_CONSTANT(STYLE_SQUARE);
}
