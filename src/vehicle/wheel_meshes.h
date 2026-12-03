#pragma once

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/node3d.hpp>

#include "core/node_ref.h"

// Put it under a VehicleWheel3D to use a car model's own wheel. When the game starts it takes
// every mesh of `model` whose centre is within `search_radius` of `hub` (the wheel centre in
// car space: +X left, +Y up, +Z forward) and moves it onto the physics wheel, so the tyre, rim
// and hub spin, steer and follow the suspension. Brake calipers a little off-centre stay put.
class WheelMeshes : public godot::Node {
	GDCLASS(WheelMeshes, godot::Node)

public:
	void _ready() override;

	void set_model(godot::Node3D *p_model) { model_ref.set(p_model); }
	godot::Node3D *get_model() const { return model_ref.get(); }
	void set_hub(const godot::Vector3 &p_value) { hub = p_value; }
	godot::Vector3 get_hub() const { return hub; }
	void set_search_radius(double p_value) { search_radius = p_value; }
	double get_search_radius() const { return search_radius; }
	// The model's wheel is modelled steered (or off-centre): turn it straight and centre it on
	// the axle at load, or it wobbles as it spins.
	void set_straighten(bool p_value) { straighten = p_value; }
	bool get_straighten() const { return straighten; }

protected:
	static void _bind_methods();

private:
	void _collect();

	NodeRef<godot::Node3D> model_ref;
	godot::Vector3 hub;
	double search_radius = 0.12; // m
	bool straighten = false;
	void _straighten(godot::Node3D *p_pivot);
};
