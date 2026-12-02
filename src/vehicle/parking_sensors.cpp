#include "vehicle/parking_sensors.h"

#include <godot_cpp/classes/audio_stream_generator.hpp>
#include <godot_cpp/classes/collision_shape3d.hpp>
#include <godot_cpp/classes/physics_direct_space_state3d.hpp>
#include <godot_cpp/classes/physics_ray_query_parameters3d.hpp>
#include <godot_cpp/classes/shape3d.hpp>
#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/world3d.hpp>
#include <godot_cpp/core/math.hpp>

#include "vehicle/car_controller.h"

using namespace godot;

namespace {
constexpr double RATE = 22050.0;
constexpr double ACTIVE_SPEED = 15.0 / 3.6; // m/s
constexpr double SENSOR_HEIGHT = 0.5; // m above the car's lowest point
constexpr double BEEP = 0.07; // s of tone per beep
} // namespace

void ParkingSensors::_ready() {
	car = CarController::find_from(this);
	ERR_FAIL_NULL_MSG(car, "ParkingSensors must be inside a car.");
	// The footprint from the car's collision shapes.
	low = Vector3(1e9, 1e9, 1e9);
	high = -low;
	for (int i = 0; i < car->get_child_count(); i++) {
		CollisionShape3D *collision = Object::cast_to<CollisionShape3D>(car->get_child(i));
		if (!collision || collision->get_shape().is_null()) {
			continue;
		}
		const AABB box = collision->get_transform().xform(collision->get_shape()->get_debug_mesh()->get_aabb());
		low = low.min(box.position);
		high = high.max(box.position + box.size);
	}
	if (low.x > high.x) {
		low = Vector3(-0.9, 0.2, -2.3);
		high = Vector3(0.9, 1.4, 2.3);
	}
	player = memnew(AudioStreamPlayer);
	Ref<AudioStreamGenerator> generator;
	generator.instantiate();
	generator->set_mix_rate(RATE);
	generator->set_buffer_length(0.1);
	player->set_stream(generator);
	player->set_bus("UI");
	player->set_volume_db(-8.0);
	add_child(player);
	player->play();
	playback = player->get_stream_playback();
}

double ParkingSensors::_measure(bool p_front) const {
	PhysicsDirectSpaceState3D *space = car->get_world_3d()->get_direct_space_state();
	const Transform3D t = car->get_global_transform();
	const double z = p_front ? high.z : low.z;
	const double dir = p_front ? 1.0 : -1.0;
	const double y = low.y + SENSOR_HEIGHT;
	const double w = (high.x - low.x) * 0.5, mid = (high.x + low.x) * 0.5;
	// Two straight ahead at a third of the width, two on the corners angled out 40 degrees.
	struct Sensor {
		double x, angle;
	};
	const Sensor sensors[4] = { { mid - w * 0.35, 0.0 }, { mid + w * 0.35, 0.0 }, { mid - w * 0.85, -0.7 }, { mid + w * 0.85, 0.7 } };
	double nearest = RANGE + 1.0;
	TypedArray<RID> exclude;
	exclude.push_back(car->get_rid());
	for (const Sensor &s : sensors) {
		const Vector3 from_local(s.x, y, z);
		const Vector3 direction_local = Vector3(Math::sin(s.angle), 0.0, Math::cos(s.angle) * dir).normalized();
		const Vector3 from = t.xform(from_local);
		const Vector3 to = t.xform(from_local + direction_local * RANGE);
		Ref<PhysicsRayQueryParameters3D> query = PhysicsRayQueryParameters3D::create(from, to);
		query->set_exclude(exclude);
		const Dictionary hit = space->intersect_ray(query);
		if (!hit.is_empty()) {
			// Not the ground (a ray tilted by the body's pitch can touch it).
			const Vector3 normal = hit["normal"];
			if (normal.dot(t.basis.get_column(1)) > 0.8) {
				continue;
			}
			nearest = Math::min(nearest, double(from.distance_to(Vector3(hit["position"]))));
		}
	}
	return nearest;
}

void ParkingSensors::_physics_process(double p_delta) {
	if (!car) {
		return;
	}
	const bool slow = Math::abs(car->get_forward_speed()) < ACTIVE_SPEED;
	const bool on = car->is_ignition_on() && slow;
	front_active = on;
	rear_active = on && car->is_in_reverse();
	front = front_active ? _measure(true) : 10.0;
	rear = rear_active ? _measure(false) : 10.0;
}

void ParkingSensors::_process(double p_delta) {
	if (playback.is_null()) {
		return;
	}
	// The nearer side beeps (its own pitch): the period shrinks with the distance.
	const bool use_front = front <= rear;
	const double d = use_front ? front : rear;
	double period = -1.0; // silent
	if (d <= STEADY) {
		period = 0.0; // continuous
	} else if (d <= RANGE) {
		period = Math::lerp(0.12, 0.75, (d - STEADY) / (RANGE - STEADY));
	}
	const double pitch = use_front ? 2300.0 : 1900.0;
	const int frames = playback->get_frames_available();
	PackedVector2Array buffer;
	buffer.resize(frames);
	for (int i = 0; i < frames; i++) {
		double sample = 0.0;
		if (period >= 0.0) {
			cycle += 1.0 / RATE;
			if (period > 0.0 && cycle > BEEP + period) {
				cycle = 0.0;
			}
			const bool sounding = period == 0.0 || cycle < BEEP;
			if (sounding) {
				phase = Math::fmod(phase + pitch / RATE, 1.0);
				// A softened square-ish beep, like a piezo buzzer.
				sample = 0.35 * Math::tanh(3.0 * Math::sin(phase * Math::TAU));
			}
		} else {
			cycle = 0.0;
		}
		buffer.set(i, Vector2(sample, sample));
	}
	playback->push_buffer(buffer);
}

void ParkingSensors::_bind_methods() {
	ClassDB::bind_method(D_METHOD("get_front_distance"), &ParkingSensors::get_front_distance);
	ClassDB::bind_method(D_METHOD("get_rear_distance"), &ParkingSensors::get_rear_distance);
	ClassDB::bind_method(D_METHOD("is_active"), &ParkingSensors::is_active);
}
