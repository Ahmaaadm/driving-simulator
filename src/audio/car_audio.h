#pragma once

#include <vector>

#include <godot_cpp/classes/audio_stream_generator_playback.hpp>
#include <godot_cpp/classes/audio_stream_player3d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/variant/packed_float32_array.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>

#include "audio/dsp.h"

class CarController;

// Car sound (doc Phase 9) made from real recordings, mixed every frame from the car's state.
// Put it anywhere inside a car; it finds the car itself. `sound_folder` holds the car's pack
// (anything missing comes from `fallback_folder`)
// (tools/make_car_sounds.py builds one):
//   engine_idle_<rpm>.wav, engine_on_<rpm>.wav, engine_off_<rpm>.wav
//            seamless loops recorded at a steady rpm, on and off the throttle. The two loops
//            nearest the engine's rpm play, pitched to match it exactly and crossfaded, with
//            on/off blended by the throttle; the rev limiter cuts them and judder shakes them.
//   key_on, key_off, engine_start (fuel pump, starter crank and catch), gear_shift_<n>,
//   tyre_squeal (loop, louder and higher the more the tyres slide), road_interior (loop).
//   horn (loop while held), indicator_on / indicator_off (the relay), window_motor (loop) and
//   window_open_stop / window_closed_stop, engine_stop, reverse_beeper (own pack only: buses and
//   trucks beep when reversing). Open windows let in more wind and road noise. Reverse gears
//   whine (straight-cut teeth), pitched by the revs.
// A turbo whistles with boost (turbo_whistle). A weak battery's starter (solenoid clunk, slow
// struggling crank) and an engine turned over by the wheels (bump starting) are synthesised. Wind, suspension thumps, the handbrake ratchet, bonnet/trunk slams and crash hits are synthesised.
// Engine and Effects play on their own buses (see audio_buses), muffled while the camera is in
// the cockpit. `record_seconds` > 0 also writes the first seconds to `record_path` as a WAV
// (left engine, right effects), which lets the sound be checked without speakers.
class CarAudio : public godot::Node3D {
	GDCLASS(CarAudio, godot::Node3D)

public:
	void _ready() override;
	void _process(double p_delta) override;
	void _physics_process(double p_delta) override;

	void set_sound_folder(const godot::String &p_value) { sound_folder = p_value; }
	godot::String get_sound_folder() const { return sound_folder; }
	void set_fallback_folder(const godot::String &p_value) { fallback_folder = p_value; }
	godot::String get_fallback_folder() const { return fallback_folder; }
	void set_engine_position(const godot::Vector3 &p_value) { engine_position = p_value; }
	godot::Vector3 get_engine_position() const { return engine_position; }
	double get_squeal_level() const { return squeal_level; } // 0..1, for tests and debugging
	// 0..1: how loud the turbo whistles as boost builds (0 = no turbo, or one you can't hear).
	void set_turbo_whistle(double p_value) { turbo_whistle = p_value; }
	double get_turbo_whistle() const { return turbo_whistle; }
	void set_record_seconds(double p_value) { record_seconds = p_value; }
	double get_record_seconds() const { return record_seconds; }
	void set_record_path(const godot::String &p_value) { record_path = p_value; }
	godot::String get_record_path() const { return record_path; }

protected:
	static void _bind_methods();

private:
	struct Channel {
		godot::AudioStreamPlayer3D *player = nullptr;
		godot::Ref<godot::AudioStreamGeneratorPlayback> playback;
	};
	struct Sample {
		godot::PackedFloat32Array data; // mono
		double rate = 44100.0;
		bool valid() const { return !data.is_empty(); }
	};
	struct EngineLoop {
		double rpm = 0.0;
		Sample on;
		Sample off;
		double position = 0.0; // in source frames
	};
	struct Voice {
		const Sample *sample = nullptr;
		double position = 0.0;
		double pitch = 1.0;
		double gain = 1.0;
		bool engine = false; // plays on the Engine channel, else Effects
		bool fading = false; // stopped early: fades out over a few milliseconds
	};

	Sample _load(const godot::String &p_name, bool p_fallback = true) const;
	void _load_pack();
	void _play(const Sample &p_sample, double p_gain, bool p_engine = false, double p_pitch = 1.0);
	Channel _make_channel(const godot::StringName &p_bus, const godot::Vector3 &p_position);
	void _fill(int p_frames);
	double _engine_sample();
	double _effects_sample();
	void _record(double p_engine, double p_effects);
	void _save_recording();

	godot::String sound_folder = "res://audio/car";
	godot::String fallback_folder = "res://audio/car"; // for any sound the car's pack lacks
	godot::Vector3 engine_position = godot::Vector3(0, 0.6, 1.4); // car space
	double record_seconds = 0.0;
	double turbo_whistle = 0.0;
	godot::String record_path = "user://car_audio.wav";

	CarController *car = nullptr;
	Channel engine_channel;
	Channel effects_channel;
	double rate = 44100.0;
	double muffle = 20000.0;

	// The sound pack.
	std::vector<EngineLoop> loops; // by rpm
	Sample key_on, key_off, engine_start, tyre_squeal, road;
	Sample horn, indicator_on, indicator_off, window_motor, window_open_stop, window_closed_stop;
	Sample engine_stop, reverse_beeper; // the beeper only from the vehicle's own pack
	std::vector<Sample> gear_shifts;
	std::vector<Voice> voices;
	double squeal_position = 0.0;
	double road_position = 0.0;
	int next_shift = 0;
	double horn_position = 0.0;
	double horn_level = 0.0;
	double motor_position = 0.0;
	double motor_level = 0.0;
	bool horn_on = false;
	bool motor_on = false;
	double motor_pitch = 1.0;
	double cabin_open = 0.0; // 0 sealed .. 1 windows down: more wind and road, less muffling

	// Control values, ramped across each buffer.
	dsp::Ramp rpm;
	dsp::Ramp load; // throttle as the engine feels it
	dsp::Ramp engine_level;
	dsp::Ramp judder;
	dsp::Ramp speed; // m/s
	dsp::Ramp squeal;
	double engine_fade = 0.0; // smoothed engine loop level: fades in as the engine catches
	double squeal_level = 0.0;
	bool limiter = false;

	// Synthesis state.
	dsp::Noise noise;
	double time = 0.0;
	double limiter_clock = 0.0;
	double squeal_wobble = 0.0;
	dsp::Biquad wind_band;
	dsp::Envelope thump;
	dsp::Envelope click;
	dsp::Envelope crash;
	int ratchet_clicks = 0; // handbrake ratchet clicks still to play
	double ratchet_timer = 0.0;
	dsp::Biquad click_band;
	dsp::Biquad crash_low;

	// Event detection (physics rate).
	int last_gear = 0;
	bool last_handbrake = false;
	bool last_cranking = false;
	bool last_ignition = false;
	bool last_running = false;
	bool beeper_on = false;
	double beeper_position = 0.0;
	double beeper_level = 0.0;
	double whine_phase = 0.0;
	dsp::Ramp whine; // reverse gear whine level
	dsp::Ramp whine_hz;
	dsp::Ramp turbo; // whistle level
	dsp::Ramp turnover; // a dead engine turned over (weak starter, or the wheels): its compression chuffs
	dsp::Ramp turnover_rpm;
	dsp::Ramp starter_whine;
	double turnover_phase = 0.0;
	double starter_phase = 0.0;
	dsp::Biquad turnover_band;
	dsp::Ramp turbo_hz;
	double turbo_phase = 0.0;
	dsp::Biquad turbo_band;
	// Trouble: gears clashing, a damaged engine knocking, misfires, a flat tyre flapping and
	// splashing through puddles (all synthesised).
	dsp::Ramp grind, grind_hz, knock_level, knock_rpm, flap, flap_hz, misfire_gain;
	dsp::Envelope knock_hit, flap_hit, splash;
	dsp::Biquad grind_band, knock_band, splash_band;
	double grind_phase = 0.0, knock_phase = 0.0, flap_phase = 0.0;
	bool last_misfire = false;
	double last_water = 0.0;
	bool last_indicator = false;
	double last_opening[8] = {}; // >= CarBody::OPENING_COUNT
	godot::Vector3 last_velocity;
	godot::Vector3 last_position;
	double settle_time = 1.0; // s left in which bumps and impacts are ignored (spawn, teleport)

	int bad_samples = 0;
	bool bad_reported = false;

	godot::PackedVector2Array recording;
};
