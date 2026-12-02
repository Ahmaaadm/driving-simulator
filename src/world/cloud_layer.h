#pragma once

#include <godot_cpp/classes/directional_light3d.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/shader_material.hpp>

#include "core/node_ref.h"

// A layer of clouds high over the map: soft fbm-noise clouds on a huge plane that follows the
// camera (so they never end), drifting with the wind, fading toward the horizon, and lit by
// the `sun`'s colour and strength (white by day, warm at dusk, dark at night).
class CloudLayer : public godot::Node3D {
	GDCLASS(CloudLayer, godot::Node3D)

public:
	void _ready() override;
	void _process(double p_delta) override;

	void set_sun(godot::DirectionalLight3D *p_value) { sun_ref.set(p_value); }
	godot::DirectionalLight3D *get_sun() const { return sun_ref.get(); }
	void set_altitude(double p_value) { altitude = p_value; }
	double get_altitude() const { return altitude; }
	void set_coverage(double p_value);
	double get_coverage() const { return coverage; }
	// Rain: 0 = the authored sky .. 1 = a solid grey blanket (Weather calls this on "clouds").
	void set_overcast(double p_value);

protected:
	static void _bind_methods();

private:
	NodeRef<godot::DirectionalLight3D> sun_ref;
	double altitude = 1100.0; // m above the camera
	double coverage = 0.5; // 0 = overcast .. 1 = clear
	double overcast = 0.0;
	godot::MeshInstance3D *plane = nullptr;
	godot::Ref<godot::ShaderMaterial> material;
};
