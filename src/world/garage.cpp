#include "world/garage.h"
#include "vehicle/parking_sensors.h"
#include "cockpit/mirror_adjuster.h"
#include "ui/car_tips.h"
#include "ui/drive_mode_notice.h"
#include "world/weather.h"

#include <godot_cpp/classes/scene_tree.hpp>

#include "camera/chase_camera.h"
#include "camera/fpv_camera.h"
#include "cockpit/car_mirror.h"
#include "core/settings.h"
#include "ui/virtual_mirror.h"

using namespace godot;

void Garage::_ready() {
	// A spawn node that knows where cars start (a Road: its right-hand lane) overrides `spawn`.
	if (Node *start = get_node_or_null(spawn_node)) {
		if (start->has_method("get_start_transform")) {
			spawn = start->call("get_start_transform");
		} else if (Node3D *marker = Object::cast_to<Node3D>(start)) {
			spawn = marker->get_global_transform();
		}
	}
	// No car chosen yet: the Land Cruiser (the game's default car, also the tutorial's).
	int fallback = 0;
	for (int i = 0; i < car_names.size(); i++) {
		if (car_names[i].contains("Land Cruiser")) {
			fallback = i;
		}
	}
	const int saved = int(settings::load("garage", "car", fallback));
	select(Math::clamp(saved, 0, Math::max(0, int(cars.size()) - 1)));
	// Every map has weather: add it if the scene didn't.
	if (!get_tree()->get_first_node_in_group("weather") && get_parent()) {
		Weather *weather = memnew(Weather);
		weather->set_name("Weather");
		get_parent()->call_deferred("add_child", weather);
	}
}

void Garage::select(int p_index) {
	ERR_FAIL_INDEX(p_index, cars.size());
	if (p_index == selected && car_ref.get()) {
		return;
	}
	const Ref<PackedScene> scene = cars[p_index];
	ERR_FAIL_COND(scene.is_null());

	// The new car takes the old one's place (lifted a little, upright), or the spawn point.
	Transform3D place = spawn;
	CarController *old = car_ref.get();
	if (old) {
		const Transform3D at = old->get_global_transform();
		const Vector3 forward = Vector3(at.basis.get_column(2).x, 0, at.basis.get_column(2).z);
		place = Transform3D(forward.length() > 0.01 ? Basis::looking_at(forward.normalized(), Vector3(0, 1, 0), true) : Basis(),
				at.origin + Vector3(0, 0.3, 0));
		// Out of the way for its last frame (its components may still finish setting up), then gone.
		old->set_name("OldCar");
		old->set_global_position(at.origin + Vector3(0, -500, 0));
		old->set_process_mode(PROCESS_MODE_DISABLED);
		old->queue_free();
	}

	CarController *car = Object::cast_to<CarController>(scene->instantiate());
	ERR_FAIL_NULL_MSG(car, "Garage: a car scene's root must be a CarController.");
	car->set_name("Car");
	add_child(car);
	car->set_global_transform(place);
	car->reset_physics_interpolation();
	car_ref.set(car);
	selected = p_index;
	settings::save("garage", "car", p_index);
	_connect(car);
}

void Garage::_connect(CarController *p_car) {
	// Every car: mirror adjustment and its tips card. Cars with parking sensors get them.
	if (!p_car->get_node_or_null("MirrorAdjuster")) {
		MirrorAdjuster *adjuster = memnew(MirrorAdjuster);
		adjuster->set_name("MirrorAdjuster");
		p_car->add_child(adjuster);
	}
	if (!p_car->get_node_or_null("CarTips")) {
		CarTips *tips = memnew(CarTips);
		tips->set_name("CarTips");
		tips->set_car_name(selected >= 0 && selected < car_names.size() ? car_names[selected].get_slice(" (", 0) : String());
		p_car->add_child(tips);
	}
	if (!p_car->get_node_or_null("DriveModeNotice")) {
		DriveModeNotice *notice = memnew(DriveModeNotice);
		notice->set_name("DriveModeNotice");
		p_car->add_child(notice);
	}
	if (p_car->get_parking_sensors() && !p_car->get_node_or_null("ParkingSensors")) {
		ParkingSensors *sensors = memnew(ParkingSensors);
		sensors->set_name("ParkingSensors");
		p_car->add_child(sensors);
	}
	for (int i = 0; i < users.size(); i++) {
		if (Node *user = get_node_or_null(users[i])) {
			user->call("set_car", p_car);
		}
	}
	if (ChaseCamera *chase = Object::cast_to<ChaseCamera>(get_node_or_null(chase_camera))) {
		chase->set_target(p_car);
	}
	if (FPVCamera *fpv = Object::cast_to<FPVCamera>(get_node_or_null(fpv_camera))) {
		fpv->set_car(p_car);
		fpv->set_head(Object::cast_to<Node3D>(p_car->get_node_or_null("DriverHead")));
	}
	if (VirtualMirror *on_screen = Object::cast_to<VirtualMirror>(get_node_or_null(virtual_mirror))) {
		// The rear-view mirror: the car's mirror nearest its centre line.
		CarMirror *best = nullptr;
		double best_offset = 1e9;
		const Transform3D car_inverse = p_car->get_global_transform().affine_inverse();
		const TypedArray<Node> mirrors = p_car->find_children("*", "CarMirror", true, false);
		for (int i = 0; i < mirrors.size(); i++) {
			CarMirror *mirror = Object::cast_to<CarMirror>(mirrors[i]);
			const double offset = Math::abs(car_inverse.xform(mirror->get_global_position()).x);
			if (offset < best_offset) {
				best = mirror;
				best_offset = offset;
			}
		}
		on_screen->set_mirror(best);
		on_screen->call_deferred("_set_shown", on_screen->is_visible());
	}
}

void Garage::_bind_methods() {
	ClassDB::bind_method(D_METHOD("select", "index"), &Garage::select);
	ClassDB::bind_method(D_METHOD("get_selected"), &Garage::get_selected);
	ClassDB::bind_method(D_METHOD("get_car"), &Garage::get_car);
	ClassDB::bind_method(D_METHOD("set_cars", "cars"), &Garage::set_cars);
	ClassDB::bind_method(D_METHOD("get_cars"), &Garage::get_cars);
	ClassDB::bind_method(D_METHOD("set_car_names", "names"), &Garage::set_car_names);
	ClassDB::bind_method(D_METHOD("get_car_names"), &Garage::get_car_names);
	ClassDB::bind_method(D_METHOD("set_users", "users"), &Garage::set_users);
	ClassDB::bind_method(D_METHOD("get_users"), &Garage::get_users);
	ClassDB::bind_method(D_METHOD("set_chase_camera", "path"), &Garage::set_chase_camera);
	ClassDB::bind_method(D_METHOD("get_chase_camera"), &Garage::get_chase_camera);
	ClassDB::bind_method(D_METHOD("set_fpv_camera", "path"), &Garage::set_fpv_camera);
	ClassDB::bind_method(D_METHOD("get_fpv_camera"), &Garage::get_fpv_camera);
	ClassDB::bind_method(D_METHOD("set_virtual_mirror", "path"), &Garage::set_virtual_mirror);
	ClassDB::bind_method(D_METHOD("get_virtual_mirror"), &Garage::get_virtual_mirror);
	ClassDB::bind_method(D_METHOD("set_spawn_node", "path"), &Garage::set_spawn_node);
	ClassDB::bind_method(D_METHOD("get_spawn_node"), &Garage::get_spawn_node);
	ClassDB::bind_method(D_METHOD("set_spawn", "transform"), &Garage::set_spawn);
	ClassDB::bind_method(D_METHOD("get_spawn"), &Garage::get_spawn);

	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "cars", PROPERTY_HINT_ARRAY_TYPE, "PackedScene"), "set_cars", "get_cars");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "car_names"), "set_car_names", "get_car_names");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "users", PROPERTY_HINT_ARRAY_TYPE, "NodePath"), "set_users", "get_users");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "chase_camera"), "set_chase_camera", "get_chase_camera");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "fpv_camera"), "set_fpv_camera", "get_fpv_camera");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "virtual_mirror"), "set_virtual_mirror", "get_virtual_mirror");
	ADD_PROPERTY(PropertyInfo(Variant::TRANSFORM3D, "spawn"), "set_spawn", "get_spawn");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "spawn_node"), "set_spawn_node", "get_spawn_node");
}
