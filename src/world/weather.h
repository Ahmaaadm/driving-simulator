#pragma once

#include <unordered_map>
#include <vector>

#include <godot_cpp/classes/audio_stream_generator_playback.hpp>
#include <godot_cpp/classes/audio_stream_player.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/gpu_particles3d.hpp>
#include <godot_cpp/classes/gpu_particles_collision_box3d.hpp>
#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/image_texture.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/shader_material.hpp>

class CarController;

// Rain: what it does to the road, the car and what you see and hear. One per map (the Garage
// adds one if the scene has none); the menu picks Dry / Light rain / Heavy rain (saved).
//   The road gets wet over a minute of rain (darker, glossy) and dries over a few minutes.
//   Tyres: wet asphalt grips less (worn tread much less); standing water lifts a tyre off the
//   road above a speed set by the water's depth and the tread (aquaplaning). Puddles collect
//   along the roads, deeper in dips: one wheel through one drags the car toward it.
//   Rain streaks fall round the camera (not through the car), the sky greys over, rain hisses
//   outside and drums on the roof inside, and drops land on the windscreen until the wipers
//   (F6: off / intermittent / normal / fast) sweep them away: only the windscreen (the view ray
//   traced to the car's windscreen plane), never the side windows.
// CarController asks get_wetness() and get_water_depth() for each tyre ("weather" group).
class Weather : public godot::Node3D {
	GDCLASS(Weather, godot::Node3D)

public:
	enum Kind {
		KIND_DRY,
		KIND_LIGHT_RAIN,
		KIND_HEAVY_RAIN,
	};

	void _ready() override;
	void _process(double p_delta) override;

	void set_kind(Kind p_kind);
	Kind get_kind() const { return kind; }
	double get_rain() const { return rain; } // falling now, 0..1
	double get_wetness() const { return wetness; } // the road, 0 dry .. 1 soaked
	void set_wetness(double p_value); // tests: soaked (or dry) at once
	// Water standing on the road here (global), mm: the film on a wet road plus any puddle.
	double get_water_depth(const godot::Vector3 &p_position) const;
	int get_puddle_count() const { return int(puddles.size()); }
	godot::Vector3 get_puddle_position(int p_index) const; // tests
	// A puddle here (global, lying flat): for tests, or a spot a map wants one.
	void add_puddle(const godot::Vector3 &p_centre, double p_half_length, double p_half_width, double p_depth_mm);
	int get_wiper_mode() const { return wiper_mode; }
	// Where the wiper blades are: 0 parked .. 1 the top of the stroke (WiperArm follows it).
	double get_wiper_sweep() const;
	void set_wiper_mode(int p_mode) { wiper_mode = godot::Math::clamp(p_mode, 0, 3); }

protected:
	static void _bind_methods();

private:
	struct Puddle {
		godot::Vector3 centre;
		godot::Vector3 along; // unit, along the road
		godot::Vector3 across; // unit
		godot::Vector3 up;
		double half_length = 2.0;
		double half_width = 1.0;
		double depth = 15.0; // mm when full
	};

	void _build_puddles();
	void _build_rain();
	void _build_screen();
	void _update_screen(double p_delta, CarController *p_car, bool p_inside);
	void _update_audio(bool p_inside);
	void _apply_world();
	void _hide_from_mirrors();
	double _puddle_fill() const;
	double _random();

	Kind kind = KIND_DRY;
	double rain = 0.0;
	double wetness = 0.0;
	double applied_wetness = -1.0;
	double applied_rain = -1.0;
	unsigned int seed = 4242u;

	std::vector<Puddle> puddles;
	std::unordered_map<long long, std::vector<int>> grid; // 16 m cells -> puddles
	bool puddles_built = false;
	godot::Ref<godot::ShaderMaterial> puddle_material;

	godot::GPUParticles3D *drops = nullptr;
	godot::GPUParticlesCollisionBox3D *car_shield = nullptr;
	godot::ObjectID shield_car;

	godot::AudioStreamPlayer *audio = nullptr;
	godot::Ref<godot::AudioStreamGeneratorPlayback> playback;
	double noise_low = 0.0, noise_band = 0.0, drum = 0.0, drum_phase = 0.0;
	double audio_inside = 0.0;

	godot::MeshInstance3D *screen = nullptr;
	double mirror_check = 0.0;
	godot::Ref<godot::ShaderMaterial> screen_material;
	godot::Ref<godot::Image> swept_image;
	godot::Ref<godot::ImageTexture> swept_texture;
	double clock = 0.0;
	int wiper_mode = 0;
	godot::ObjectID windscreen_car; // the car the windscreen sizes were measured for
	double wiper_time = 0.0; // s into the current wipe cycle (intermittent: incl. the pause)
	double blade = -90.0; // degrees, -90 = parked
};

VARIANT_ENUM_CAST(Weather::Kind);
