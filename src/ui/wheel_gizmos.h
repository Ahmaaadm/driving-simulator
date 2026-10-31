#pragma once

#include <godot_cpp/classes/immediate_mesh.hpp>
#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/templates/local_vector.hpp>

#include "core/node_ref.h"
#include "vehicle/car_controller.h"

// 3D debug lines drawn through the car (toggle with the toggle_debug action, F3). Per wheel:
//   load       vertical line as long as the load, green = gripping, red = sliding
//   spring     mount to wheel centre, blue = extended, orange = compressed
//   heading    white = where the wheel points, yellow = where it actually travels (gap = slip angle)
//   forces     green arrow = drive, red arrow = brake, magenta cross = stability control braking here
// For the car: white cross = centre of mass, blue = velocity, orange = acceleration (g-force),
// cyan trail = path driven, red trail = skid marks. Trails fade out over TRAIL_SECONDS.
class WheelGizmos : public godot::MeshInstance3D {
	GDCLASS(WheelGizmos, godot::MeshInstance3D)

public:
	void _ready() override;
	void _process(double p_delta) override;
	void _unhandled_input(const godot::Ref<godot::InputEvent> &p_event) override;

	void set_car(CarController *p_car) { car_ref.set(p_car); }
	CarController *get_car() const { return car_ref.get(); }

protected:
	static void _bind_methods();

private:
	struct Segment {
		godot::Vector3 from;
		godot::Vector3 to;
		double time = 0.0;
	};

	// Fixed-size ring buffer of trail segments; the oldest is overwritten when full.
	struct Trail {
		godot::LocalVector<Segment> segments;
		uint32_t next = 0;
		void add(const Segment &p_segment, uint32_t p_capacity);
	};

	void _record_trails();
	void _draw_trail(const Trail &p_trail, const godot::Color &p_color);
	void _line(const godot::Vector3 &p_from, const godot::Vector3 &p_to, const godot::Color &p_color);
	void _arrow(const godot::Vector3 &p_from, const godot::Vector3 &p_to, const godot::Vector3 &p_up, const godot::Color &p_color);
	void _cross(const godot::Vector3 &p_at, double p_size, const godot::Color &p_color);

	NodeRef<CarController> car_ref;
	godot::Ref<godot::ImmediateMesh> lines;
	godot::Ref<godot::StandardMaterial3D> material;

	double time = 0.0;
	Trail path;
	Trail skids;
	godot::Vector3 last_path_point;
	godot::LocalVector<godot::Vector3> last_contacts; // per wheel, for skid segments
	godot::LocalVector<bool> was_skidding;
};
