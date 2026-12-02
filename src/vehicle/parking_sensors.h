#pragma once

#include <godot_cpp/classes/audio_stream_generator_playback.hpp>
#include <godot_cpp/classes/audio_stream_player.hpp>
#include <godot_cpp/classes/node3d.hpp>

class CarController;

// Ultrasonic parking sensors (Parktronic / PDC), added by the Garage to cars that have them
// (CarController.parking_sensors). Four sensors in each bumper (two straight, two on the
// corners angled out) measure up to 1.5 m; below 15 km/h with the ignition on, the front ones
// work all the time and the rear ones in reverse. The beeps come faster as the nearest
// obstacle closes in, a steady tone inside 30 cm; the front and rear speakers have their own
// pitch. The car's own body and the ground are ignored.
class ParkingSensors : public godot::Node3D {
	GDCLASS(ParkingSensors, godot::Node3D)

public:
	static constexpr double RANGE = 1.5; // m
	static constexpr double STEADY = 0.3; // m: closer, the tone is continuous

	void _ready() override;
	void _physics_process(double p_delta) override;
	void _process(double p_delta) override;

	double get_front_distance() const { return front; } // m, RANGE + = nothing
	double get_rear_distance() const { return rear; }
	bool is_active() const { return front_active || rear_active; }
	bool is_front_active() const { return front_active; }
	bool is_rear_active() const { return rear_active; }

protected:
	static void _bind_methods();

private:
	double _measure(bool p_front) const;

	CarController *car = nullptr;
	godot::Vector3 low, high; // the car's footprint (car space)
	double front = 10.0, rear = 10.0;
	bool front_active = false, rear_active = false;
	godot::AudioStreamPlayer *player = nullptr;
	godot::Ref<godot::AudioStreamGeneratorPlayback> playback;
	double phase = 0.0;
	double cycle = 0.0; // s into the current beep + gap
};
