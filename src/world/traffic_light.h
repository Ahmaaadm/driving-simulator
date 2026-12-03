#pragma once

#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>

// A traffic light at a village pedestrian crossing: a pole with a red / amber / green head
// facing the traffic it stops, and that lane's stop line (`stop_point`, `stop_direction`, half
// the lane's width). The lights cycle on a timer (`phase` staggers neighbours). The driving score
// asks is_red() and where the stop line is, to mark running a red. Group "traffic_lights".
class TrafficLight : public godot::Node3D {
	GDCLASS(TrafficLight, godot::Node3D)

public:
	enum State {
		GREEN,
		AMBER,
		RED,
	};

	void _ready() override;
	void _process(double p_delta) override;

	void set_phase(double p_value) { phase = p_value; }
	double get_phase() const { return phase; }
	State get_state() const { return state; }
	bool is_red() const { return state == RED; }
	// The stop line in world space: a point on it, the way the traffic it stops travels, and how
	// far across (each side of the point) it reaches.
	godot::Vector3 get_stop_point() const;
	godot::Vector3 get_stop_direction() const;
	double get_stop_half_width() const { return stop_half_width; }
	void set_stop(const godot::Vector3 &p_local_point, double p_half_width) {
		stop_local = p_local_point;
		stop_half_width = p_half_width;
	}

	static constexpr double GREEN_TIME = 24.0;
	static constexpr double AMBER_TIME = 4.0;
	static constexpr double RED_TIME = 14.0;

protected:
	static void _bind_methods();

private:
	void _show(State p_state);

	double phase = 0.0;
	State state = GREEN;
	bool shown = false;
	godot::Vector3 stop_local; // in this node's space (its -Z faces the traffic)
	double stop_half_width = 1.75;
	godot::Ref<godot::StandardMaterial3D> lamps[3];
};
