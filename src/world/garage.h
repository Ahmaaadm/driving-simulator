#pragma once

#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/packed_scene.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "core/node_ref.h"
#include "vehicle/car_controller.h"

// The cars the player can drive. Spawns the chosen one (saved in user://settings.cfg) as its
// child "Car" and connects it to the scene: every node in `users` gets set_car() (HUD, menu,
// gizmos), `chase_camera` gets set_target(), `fpv_camera` set_car() + set_head(DriverHead), and
// `virtual_mirror` the car's rear-view mirror (the CarMirror nearest the car's centre line).
// select() swaps cars in place: the new one appears where the old one stood, engine off.
class Garage : public godot::Node3D {
	GDCLASS(Garage, godot::Node3D)

public:
	void _ready() override;

	void select(int p_index);
	int get_selected() const { return selected; }
	CarController *get_car() const { return car_ref.get(); }

	void set_cars(const godot::TypedArray<godot::PackedScene> &p_value) { cars = p_value; }
	godot::TypedArray<godot::PackedScene> get_cars() const { return cars; }
	void set_car_names(const godot::PackedStringArray &p_value) { car_names = p_value; }
	godot::PackedStringArray get_car_names() const { return car_names; }
	void set_users(const godot::TypedArray<godot::NodePath> &p_value) { users = p_value; }
	godot::TypedArray<godot::NodePath> get_users() const { return users; }
	void set_chase_camera(const godot::NodePath &p_value) { chase_camera = p_value; }
	godot::NodePath get_chase_camera() const { return chase_camera; }
	void set_fpv_camera(const godot::NodePath &p_value) { fpv_camera = p_value; }
	godot::NodePath get_fpv_camera() const { return fpv_camera; }
	void set_virtual_mirror(const godot::NodePath &p_value) { virtual_mirror = p_value; }
	godot::NodePath get_virtual_mirror() const { return virtual_mirror; }
	void set_spawn_node(const godot::NodePath &p_value) { spawn_node = p_value; }
	godot::NodePath get_spawn_node() const { return spawn_node; }
	void set_spawn(const godot::Transform3D &p_value) { spawn = p_value; }
	godot::Transform3D get_spawn() const { return spawn; }

protected:
	static void _bind_methods();

private:
	void _connect(CarController *p_car);

	godot::TypedArray<godot::PackedScene> cars;
	godot::PackedStringArray car_names;
	godot::TypedArray<godot::NodePath> users;
	godot::NodePath chase_camera;
	godot::NodePath fpv_camera;
	godot::NodePath virtual_mirror;
	godot::Transform3D spawn;
	godot::NodePath spawn_node; // e.g. a Road: cars start on it
	int selected = -1;
	NodeRef<CarController> car_ref;
};
