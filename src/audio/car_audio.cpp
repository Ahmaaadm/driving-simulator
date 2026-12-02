#include "audio/car_audio.h"
#include "world/weather.h"

#include <godot_cpp/classes/scene_tree.hpp>

#include <algorithm>
#include <cmath>

#include <godot_cpp/classes/audio_stream_generator.hpp>
#include <godot_cpp/classes/audio_stream_wav.hpp>
#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/vehicle_wheel3d.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include "audio/audio_buses.h"
#include "vehicle/car_controller.h"

using namespace godot;

namespace {
constexpr double ENGINE_GAIN = 0.8;
constexpr double COCKPIT_CUTOFF = 3500.0; // Hz: engine and road heard through the bulkhead
constexpr double OPEN_CUTOFF = 20000.0;
constexpr double JUDDER_HZ = 11.0;
constexpr double LIMITER_PERIOD = 0.1; // s: the ECU cuts the spark in bursts at the limiter
constexpr double LIMITER_CUT = 0.045; // s of each period without spark
constexpr double SQUEAL_SLIP_START = 7.0; // degrees of slip angle before a tyre squeals
constexpr double SQUEAL_SLIP_RANGE = 14.0; // ... and how many more until it is in a full slide
constexpr double SQUEAL_GAIN = 0.5;
constexpr double CATCH_FADE = 0.35; // s for the engine loops to come in as the engine catches

// Linear interpolation into a looping sample.
double read_loop(const PackedFloat32Array &p_data, double p_position) {
	const int64_t size = p_data.size();
	const int64_t i = int64_t(p_position);
	const double frac = p_position - double(i);
	const float *d = p_data.ptr();
	return d[i % size] * (1.0 - frac) + d[(i + 1) % size] * frac;
}

double wrap(double p_position, int64_t p_size) {
	return p_position >= double(p_size) ? p_position - double(p_size) : p_position;
}
} // namespace

void CarAudio::_ready() {
	car = CarController::find_from(this);
	ERR_FAIL_NULL_MSG(car, "CarAudio must be inside a CarController.");

	audio_buses::ensure();
	audio_buses::apply_saved_volumes();
	engine_channel = _make_channel("Engine", engine_position);
	effects_channel = _make_channel("Effects", Vector3(0, 0.5, 0.3));
	_load_pack();

	wind_band.bandpass(500.0, 0.6, rate);
	click_band.bandpass(3200.0, 2.0, rate);
	crash_low.lowpass(900.0, 0.7, rate);
	grind_band.bandpass(2400.0, 1.5, rate);
	knock_band.bandpass(1300.0, 3.0, rate);
	splash_band.bandpass(900.0, 0.8, rate);
	misfire_gain.current = 1.0;

	last_gear = car->get_gear();
	last_ignition = car->is_ignition_on();
	last_running = car->is_engine_running();
	for (int i = 0; i < CarBody::OPENING_COUNT; i++) {
		last_opening[i] = car->get_body().get_opening(CarBody::Opening(i));
	}
	last_velocity = car->get_linear_velocity();
	last_position = car->get_global_position();
	engine_fade = car->is_engine_running() ? 1.0 : 0.0;
}

CarAudio::Sample CarAudio::_load(const String &p_name, bool p_fallback) const {
	Sample sample;
	// The car's own pack first, then the shared one (tyres, road, key, horn...).
	String path = sound_folder.path_join(p_name + String(".wav"));
	if (!ResourceLoader::get_singleton()->exists(path)) {
		path = fallback_folder.path_join(p_name + String(".wav"));
		if (!p_fallback || fallback_folder.is_empty() || !ResourceLoader::get_singleton()->exists(path)) {
			return sample;
		}
	}
	Ref<AudioStreamWAV> wav = ResourceLoader::get_singleton()->load(path);
	ERR_FAIL_COND_V_MSG(wav.is_null(), sample, "Not a sound: " + path);
	// Needs plain PCM: the pack's .import files turn compression off.
	ERR_FAIL_COND_V_MSG(wav->get_format() != AudioStreamWAV::FORMAT_16_BITS, sample, "Import " + path + " uncompressed (16-bit PCM).");
	const PackedByteArray bytes = wav->get_data();
	const int channels = wav->is_stereo() ? 2 : 1;
	const int64_t frames = bytes.size() / (2 * channels);
	sample.data.resize(frames);
	float *out = sample.data.ptrw();
	for (int64_t i = 0; i < frames; i++) {
		double value = 0.0;
		for (int c = 0; c < channels; c++) {
			value += bytes.decode_s16((i * channels + c) * 2) / 32768.0;
		}
		out[i] = float(value / channels);
	}
	sample.rate = wav->get_mix_rate();
	return sample;
}

void CarAudio::_load_pack() {
	const PackedStringArray files = ResourceLoader::get_singleton()->list_directory(sound_folder);
	for (const String &file : files) {
		if (!file.ends_with(".wav")) {
			continue;
		}
		const String name = file.get_basename();
		const bool idle = name.begins_with("engine_idle_");
		if (!idle && !name.begins_with("engine_on_")) {
			continue;
		}
		EngineLoop loop;
		loop.rpm = name.get_slice("_", 2).to_float();
		loop.on = _load(name);
		loop.off = idle ? loop.on : _load("engine_off_" + name.get_slice("_", 2));
		if (!loop.off.valid()) {
			loop.off = loop.on;
		}
		if (loop.rpm > 0.0 && loop.on.valid()) {
			loops.push_back(loop);
		}
	}
	std::sort(loops.begin(), loops.end(), [](const EngineLoop &a, const EngineLoop &b) { return a.rpm < b.rpm; });
	if (loops.empty()) {
		WARN_PRINT("CarAudio: no engine loops in " + sound_folder);
	}

	key_on = _load("key_on");
	key_off = _load("key_off");
	engine_start = _load("engine_start");
	tyre_squeal = _load("tyre_squeal");
	road = _load("road_interior");
	horn = _load("horn");
	engine_stop = _load("engine_stop", false);
	reverse_beeper = _load("reverse_beeper", false);
	indicator_on = _load("indicator_on");
	indicator_off = _load("indicator_off");
	window_motor = _load("window_motor");
	window_open_stop = _load("window_open_stop");
	window_closed_stop = _load("window_closed_stop");
	for (int i = 1;; i++) {
		Sample shift = _load(vformat("gear_shift_%d", i));
		if (!shift.valid()) {
			break;
		}
		gear_shifts.push_back(shift);
	}
}

void CarAudio::_play(const Sample &p_sample, double p_gain, bool p_engine, double p_pitch) {
	if (!p_sample.valid()) {
		return;
	}
	Voice voice;
	voice.sample = &p_sample;
	voice.gain = p_gain;
	voice.pitch = p_pitch;
	voice.engine = p_engine;
	voices.push_back(voice);
}

CarAudio::Channel CarAudio::_make_channel(const StringName &p_bus, const Vector3 &p_position) {
	Ref<AudioStreamGenerator> generator;
	generator.instantiate();
	generator->set_mix_rate(rate);
	generator->set_buffer_length(0.12);

	Channel channel;
	channel.player = memnew(AudioStreamPlayer3D);
	channel.player->set_stream(generator);
	channel.player->set_bus(p_bus);
	channel.player->set_unit_size(4.0);
	channel.player->set_position(p_position); // CarAudio sits at the car's origin: car space
	add_child(channel.player);
	channel.player->play();
	channel.playback = channel.player->get_stream_playback();
	return channel;
}

void CarAudio::_physics_process(double p_delta) {
	if (!car) {
		return;
	}

	// The gearstick going into each gear.
	const int gear = car->get_gear();
	if (gear != last_gear) {
		if (gear != 0 && !gear_shifts.empty()) {
			_play(gear_shifts[next_shift], 0.7, false, 0.95 + 0.1 * UtilityFunctions::randf());
			next_shift = (next_shift + 1) % int(gear_shifts.size());
		}
		last_gear = gear;
	}

	// Handbrake: a quick ratchet going up, one clack going down.
	const bool handbrake = car->is_handbrake_on();
	if (handbrake && !last_handbrake) {
		ratchet_clicks = 4;
		ratchet_timer = 0.0;
	} else if (!handbrake && last_handbrake) {
		click.trigger(0.6, 0.02, rate);
	}
	last_handbrake = handbrake;

	// The key: ignition on and off, then the starter.
	const bool ignition = car->is_ignition_on();
	if (ignition != last_ignition) {
		_play(ignition ? key_on : key_off, 0.8);
		last_ignition = ignition;
	}
	// Body: the indicator relay clicks on and off, windows stop with a thud at each end, and
	// the bonnet / trunk click open and slam shut.
	const CarBody &body = car->get_body();
	const bool indicator = car->is_indicator_lit(true) || car->is_indicator_lit(false);
	if (indicator != last_indicator) {
		_play(indicator ? indicator_on : indicator_off, 0.6);
		last_indicator = indicator;
	}
	motor_on = false;
	for (int i = 0; i < CarBody::OPENING_COUNT; i++) {
		const CarBody::Opening opening = CarBody::Opening(i);
		const double now = body.get_opening(opening);
		const bool window = i == CarBody::OPENING_DRIVER_WINDOW || i == CarBody::OPENING_PASSENGER_WINDOW;
		const bool moving = body.is_opening_moving(opening);
		if (window) {
			if (moving) {
				motor_on = true;
				motor_pitch = body.is_opening_wanted_open(opening) ? 1.0 : 0.94; // harder work going up
			}
			if (now != last_opening[i] && !moving) {
				_play(now >= 1.0 ? window_open_stop : window_closed_stop, 0.6);
			}
		} else {
			if (last_opening[i] == 0.0 && now > 0.0) {
				click.trigger(0.7, 0.02, rate); // the latch lets go
			} else if (last_opening[i] > 0.0 && now == 0.0) {
				thump.trigger(0.6, 0.18, rate); // slammed shut
				click.trigger(0.5, 0.03, rate);
			}
		}
		last_opening[i] = now;
	}
	horn_on = car->is_horn_on();
	beeper_on = car->is_ignition_on() && car->get_gear() < 0;
	// The engine stopping (key off or a stall): the pack's shutdown sound.
	const bool running_now = car->is_engine_running();
	if (last_running && !running_now) {
		_play(engine_stop, 0.9, true);
	}
	last_running = running_now;

	const bool now_cranking = car->is_engine_cranking();
	if (now_cranking && !last_cranking) {
		if (car->is_cranking_weak()) {
			click.trigger(0.9, 0.035, rate); // the solenoid clunks in; the starter can only grind
		} else {
			_play(engine_start, 1.0, true);
		}
	} else if (!now_cranking && last_cranking && !car->is_engine_running()) {
		// Key let go before the engine caught: the starter stops (cut the start recording).
		for (Voice &voice : voices) {
			if (voice.sample == &engine_start) {
				voice.fading = true;
			}
		}
	}
	last_cranking = now_cranking;

	// Spawning or teleporting drops the car onto its springs: that's not a bump or a crash.
	const Vector3 velocity = car->get_linear_velocity();
	const Vector3 position = car->get_global_position();
	if (position.distance_to(last_position) > 2.0) {
		settle_time = 1.0;
	}
	settle_time -= p_delta;
	// Impacts: a sudden sideways or fore-aft change of velocity of several g (landings are thumps).
	Vector3 velocity_change = velocity - last_velocity;
	const Vector3 up = car->get_global_basis().get_column(1);
	velocity_change -= up * velocity_change.dot(up);
	const double impact = velocity_change.length() / p_delta;
	last_velocity = velocity;
	last_position = position;
	if (settle_time > 0.0) {
		return;
	}

	// Suspension hitting a bump.
	const double suspension_speed = car->get_suspension_speed();
	if (suspension_speed > 0.5) {
		thump.trigger(Math::min(0.7, (suspension_speed - 0.4) * 1.2), 0.12, rate);
	}
	if (impact > 30.0) {
		crash.trigger(Math::min(1.0, (impact - 30.0) / 150.0), 0.35, rate);
	}
}

void CarAudio::_process(double p_delta) {
	if (!car) {
		return;
	}

	// Targets for this buffer.
	const bool running = car->is_engine_running();
	const double engine_rpm = car->get_engine_rpm();
	const double throttle = car->get_throttle();
	limiter = running && throttle > 0.5 && engine_rpm >= car->get_redline_rpm() - 40.0;

	// How hard the tyres are sliding, weighted by the load each one carries: a light inside
	// wheel slipping makes no noise, a loaded outside tyre past its limit does. Sideways, a tyre
	// only starts to squeal past ~7° of slip angle; spinning or locked tyres add a little.
	double slide_sum = 0.0;
	double load_sum = 0.0;
	for (int i = 0; i < car->get_wheel_count(); i++) {
		const VehicleWheel3D *wheel = car->get_wheel(i);
		if (!wheel->is_in_contact()) {
			continue;
		}
		const double load = Math::max(car->get_wheel_load(i), 0.0);
		const double sideways = Math::clamp((Math::abs(car->get_wheel_slip_angle(i)) - SQUEAL_SLIP_START) / SQUEAL_SLIP_RANGE, 0.0, 1.0);
		// Spinning up or locking: the slip ratio well past the tyre's peak.
		const double spin = Math::clamp((Math::abs(car->get_wheel_slip_ratio(i)) - 0.2) / 0.3, 0.0, 1.0) * 0.5;
		slide_sum += Math::max(sideways, spin) * load;
		load_sum += load;
	}
	const double tyre_slide = load_sum > 0.0 ? slide_sum / load_sum : 0.0;
	const double car_speed = car->get_linear_velocity().length();

	// Muffle engine and road while the camera is in the cockpit.
	const Node3D *head = Object::cast_to<Node3D>(car->get_node_or_null("DriverHead"));
	const bool in_cockpit = car->get_camera_distance(head ? head->get_position() : Vector3()) < 1.2;
	const CarBody &body = car->get_body();
	cabin_open = Math::max(body.get_opening(CarBody::OPENING_DRIVER_WINDOW), body.get_opening(CarBody::OPENING_PASSENGER_WINDOW));
	const double cockpit_cutoff = Math::lerp(COCKPIT_CUTOFF, 9000.0, cabin_open * 0.85);
	muffle = Math::lerp(muffle, in_cockpit ? cockpit_cutoff : OPEN_CUTOFF, 1.0 - Math::exp(-p_delta / 0.1));
	audio_buses::set_muffle(muffle);

	// Quiet at the edge of grip, full only in a real slide (curved, so it doesn't jump in).
	const double slide = Math::pow(tyre_slide, 1.6) * Math::clamp((car_speed - 3.0) / 6.0, 0.0, 1.0);
	squeal_level = Math::lerp(squeal_level, slide, 1.0 - Math::exp(-p_delta / (slide > squeal_level ? 0.08 : 0.18)));

	// How many frames to make: what the players can take, or real time while recording.
	int frames = engine_channel.playback.is_valid() ? engine_channel.playback->get_frames_available() : 0;
	const bool recording_now = record_seconds > 0.0 && recording.size() < int(record_seconds * rate);
	if (recording_now) {
		frames = int(Math::round(rate * p_delta));
	}
	if (frames <= 0) {
		return;
	}

	// The loops come in as the engine catches (the start sample covers the cranking), and die
	// away with the revs when it stops.
	engine_fade = running ? Math::min(1.0, engine_fade + p_delta / CATCH_FADE) : Math::min(engine_fade, Math::clamp(engine_rpm / 500.0, 0.0, 1.0));
	// Sliding tyres: in fast, out a little slower, like rubber letting go and gripping again.

	rpm.to(Math::max(engine_rpm, 1.0), frames);
	load.to(running ? throttle : 0.0, frames);
	engine_level.to(engine_fade, frames);
	judder.to(car->get_judder(), frames);
	speed.to(car_speed, frames);
	squeal.to(squeal_level, frames);
	{
		// Loud in a manual reverse (straight-cut idler gear), faint in an automatic.
		const bool reversing = car->get_gear() < 0 && running && car->get_clutch_pedal() < 0.5;
		const double moving = Math::clamp(car_speed / 2.0, 0.0, 1.0);
		const double amount = car->get_gearbox_mode() == Drivetrain::MODE_AUTOMATIC ? 0.25 : 1.0;
		whine.to(reversing ? 0.05 * amount * (0.3 + 0.7 * moving) * (0.6 + 0.4 * throttle) : 0.0, frames);
		whine_hz.to(Math::max(engine_rpm, 300.0) / 60.0 * 17.0, frames);
	}
	{
		// A dead engine turning over: slowly on a weak starter, or driven by the wheels.
		const bool weak_crank = car->is_cranking_weak();
		const bool motoring = car->is_engine_motoring();
		const double turning = Math::clamp(Math::abs(engine_rpm) / 150.0, 0.0, 1.0);
		turnover.to(!running && (weak_crank || motoring) ? (weak_crank ? 0.32 : 0.26) * turning : 0.0, frames);
		turnover_rpm.to(Math::abs(engine_rpm), frames);
		starter_whine.to(weak_crank ? 0.05 * Math::clamp(engine_rpm / 40.0, 0.0, 1.0) : 0.0, frames);
		turnover_band.lowpass(380.0, 0.9, rate);
	}
	{
		// The turbo: a thin whistle that climbs with shaft speed (boost and revs), and sighs
		// away when the throttle closes.
		const double boost = running ? car->get_boost() : 0.0;
		const double revs = Math::clamp(engine_rpm / Math::max(car->get_redline_rpm(), 1.0), 0.0, 1.0);
		turbo.to(turbo_whistle * 0.018 * Math::pow(boost, 1.5) * (0.4 + 0.6 * revs), frames);
		const double whistle_hz = 1600.0 + 4400.0 * boost * (0.35 + 0.65 * revs);
		turbo_hz.to(whistle_hz, frames);
		turbo_band.bandpass(whistle_hz, 6.0, rate);
	}

	{
		// Gears clashing: a harsh, buzzing grind at the dog teeth's meshing rate.
		grind.to(car->is_grinding_gears() ? 0.35 : 0.0, frames);
		grind_hz.to(Math::clamp(Math::abs(engine_rpm) / 60.0 * 12.0, 120.0, 900.0), frames);
		// A damaged engine knocks once a turn; it misfires with a stumble and an exhaust pop.
		knock_level.to(running ? car->get_engine_knock() * 0.5 : 0.0, frames);
		knock_rpm.to(Math::max(engine_rpm, 100.0), frames);
		const bool misfiring = running && car->is_misfiring();
		misfire_gain.to(misfiring ? 0.35 : 1.0, frames);
		if (misfiring && !last_misfire) {
			click.trigger(0.5, 0.025, rate);
		}
		last_misfire = misfiring;
		// A flat tyre: its sidewall slaps the road once a turn; in a puddle, a splash.
		double flat = 0.0, turns = 0.0, water = 0.0;
		for (int i = 0; i < car->get_wheel_count(); i++) {
			const double pressure = car->get_tyre_pressure(i) / Math::max(car->get_tyre_pressure_setting(), 0.1);
			if (pressure < 0.5) {
				flat = Math::max(flat, 1.0 - pressure / 0.5);
				turns = Math::abs(car->get_wheel_spin(i)) / Math::TAU;
			}
		}
		flap.to(Math::min(1.0, car_speed / 4.0) * flat * 0.6, frames);
		flap_hz.to(turns, frames);
		if (Weather *weather = Object::cast_to<Weather>(car->get_tree()->get_first_node_in_group("weather"))) {
			for (int i = 0; i < car->get_wheel_count(); i++) {
				if (car->get_wheel(i)->is_in_contact()) {
					water = Math::max(water, weather->get_water_depth(car->get_wheel(i)->get_contact_point()));
				}
			}
		}
		if (water > 4.0 && car_speed > 3.0 && (water > last_water + 2.0 || UtilityFunctions::randf() < 0.05)) {
			splash.trigger(Math::min(1.0, water / 20.0 * car_speed / 15.0), 0.35, rate);
		}
		last_water = water;
	}

	wind_band.bandpass(300.0 + car_speed * 10.0, 0.7, rate);
	squeal_wobble = Math::clamp(squeal_wobble + noise.white() * 0.01, -0.04, 0.04);

	_fill(frames);
}

void CarAudio::_fill(int p_frames) {
	PackedVector2Array engine_buffer;
	PackedVector2Array effects_buffer;
	engine_buffer.resize(p_frames);
	effects_buffer.resize(p_frames);
	Vector2 *engine_out = engine_buffer.ptrw();
	Vector2 *effects_out = effects_buffer.ptrw();
	for (int i = 0; i < p_frames; i++) {
		double engine = _engine_sample();
		double effects = _effects_sample();
		// One-shot samples.
		for (Voice &voice : voices) {
			const PackedFloat32Array &data = voice.sample->data;
			if (voice.position < double(data.size() - 1)) {
				if (voice.fading) {
					voice.gain = Math::max(0.0, voice.gain - 1.0 / (0.04 * rate));
				}
				const double value = read_loop(data, voice.position) * voice.gain;
				(voice.engine ? engine : effects) += value;
				voice.position += voice.pitch * voice.sample->rate / rate;
			}
		}
		// A single NaN reaching a bus would latch its filters and silence it until restart.
		if (!std::isfinite(engine) || !std::isfinite(effects)) {
			bad_samples++;
			engine = std::isfinite(engine) ? engine : 0.0;
			effects = std::isfinite(effects) ? effects : 0.0;
		}
		engine = Math::clamp(engine, -1.0, 1.0);
		effects = Math::clamp(effects, -1.0, 1.0);
		engine_out[i] = Vector2(engine, engine);
		effects_out[i] = Vector2(effects, effects);
		_record(engine, effects);
	}
	if (bad_samples > 0) {
		if (!bad_reported) {
			WARN_PRINT(vformat("CarAudio: %d invalid samples (rpm %f, load %f, speed %f, squeal %f); filters reset.", bad_samples, rpm.current, load.current, speed.current, squeal.current));
			bad_reported = true;
		}
		bad_samples = 0;
		wind_band.z1 = wind_band.z2 = click_band.z1 = click_band.z2 = crash_low.z1 = crash_low.z2 = 0.0;
	}
	voices.erase(std::remove_if(voices.begin(), voices.end(), [](const Voice &v) { return v.position >= double(v.sample->data.size() - 1) || (v.fading && v.gain <= 0.0); }), voices.end());

	// While recording more frames are made than the players can take; give them what fits.
	for (Channel *channel : { &engine_channel, &effects_channel }) {
		if (channel->playback.is_null()) {
			continue;
		}
		const PackedVector2Array &buffer = channel == &engine_channel ? engine_buffer : effects_buffer;
		const int room = channel->playback->get_frames_available();
		channel->playback->push_buffer(room >= p_frames ? buffer : buffer.slice(0, room));
	}
}

double CarAudio::_engine_sample() {
	const double engine_rpm = rpm.next();
	const double engine_load = Math::clamp(load.next(), 0.0, 1.0); // the ramp can land a hair below 0: sqrt would give NaN
	const double level = engine_level.next();
	const double shudder = judder.next();
	time += 1.0 / rate;
	limiter_clock += 1.0 / rate;
	if (loops.empty() || level <= 0.0) {
		return 0.0;
	}

	// The two loops either side of the rpm, crossfaded on a log scale (equal power).
	const int count = int(loops.size());
	int upper = 0;
	while (upper < count && loops[upper].rpm < engine_rpm) {
		upper++;
	}
	const int lower = Math::max(upper - 1, 0);
	upper = Math::min(upper, count - 1);
	double mix = 0.0;
	if (upper != lower) {
		mix = Math::clamp(Math::log(engine_rpm / loops[lower].rpm) / Math::log(loops[upper].rpm / loops[lower].rpm), 0.0, 1.0);
	}
	// On the throttle: the "on" recording; closed: the "off" one (equal-power blend).
	const double on = Math::sin(Math::PI * 0.5 * Math::sqrt(engine_load));
	const double off = Math::cos(Math::PI * 0.5 * Math::sqrt(engine_load)) * 0.9;

	double out = 0.0;
	const int indices[2] = { lower, upper };
	const double gains[2] = { Math::cos(Math::PI * 0.5 * mix), Math::sin(Math::PI * 0.5 * mix) };
	for (int k = 0; k < (upper == lower ? 1 : 2); k++) {
		EngineLoop &loop = loops[indices[k]];
		const double gain = upper == lower ? 1.0 : gains[k];
		if (gain < 0.001) {
			continue;
		}
		out += (read_loop(loop.on.data, loop.position) * on + read_loop(loop.off.data, loop.position) * off) * gain;
		loop.position = wrap(loop.position + engine_rpm / loop.rpm * loop.on.rate / rate, loop.on.data.size());
	}

	if (limiter && Math::fmod(limiter_clock, LIMITER_PERIOD) < LIMITER_CUT) {
		out *= 0.25; // spark cut
	}
	// Lugging / clutch judder: the whole sound pulses.
	out *= 1.0 + shudder * 0.6 * Math::sin(dsp::TAU * JUDDER_HZ * time);
	out *= misfire_gain.next(); // a cylinder missing: the note stumbles
	// Knocking: a hard metallic tap once per turn of the crank.
	const double knocking = knock_level.next();
	const double knock_turn = knock_rpm.next() / 60.0;
	knock_phase += knock_turn / rate;
	if (knock_phase >= 1.0) {
		knock_phase -= 1.0;
		if (knocking > 0.01) {
			knock_hit.trigger(knocking, 0.012, rate);
		}
	}
	const double tap = knock_hit.next();
	out += (knock_band.process(noise.white()) * 1.5 + Math::sin(dsp::TAU * 1300.0 * time) * 0.5) * tap;
	const double volume = (0.6 + 0.4 * engine_load) * (0.75 + 0.25 * Math::min(1.0, engine_rpm / 6000.0));
	return out * volume * level * ENGINE_GAIN;
}

double CarAudio::_effects_sample() {
	const double car_speed = speed.next();
	const double slide = Math::clamp(squeal.next(), 0.0, 1.0);
	double out = 0.0;

	// Tyres rolling on the road (a real interior recording, sped up with the car), and wind.
	if (road.valid()) {
		const double amount = Math::min(1.0, car_speed / 25.0);
		if (amount > 0.001) {
			out += read_loop(road.data, road_position) * amount * 0.45 * (1.0 + 0.8 * cabin_open);
		}
		road_position = wrap(road_position + (0.75 + Math::min(car_speed, 50.0) / 50.0 * 0.5) * road.rate / rate, road.data.size());
	}
	out += wind_band.process(noise.white()) * Math::min(1.5, Math::pow(car_speed / 40.0, 2.0)) * 0.4 * (1.0 + 2.5 * cabin_open);

	// Reverse gear whine: straight-cut teeth sing at a pitch set by the revs.
	const double whine_level = whine.next();
	const double whine_freq = whine_hz.next();
	if (whine_level > 0.0005) {
		whine_phase = Math::fmod(whine_phase + whine_freq / rate, 1.0);
		out += (Math::sin(dsp::TAU * whine_phase) + 0.35 * Math::sin(dsp::TAU * 2.0 * whine_phase)) * whine_level;
	}
	// Turning over: one compression stroke per half turn (four cylinders), each a dull puff
	// that also bogs the starter motor down.
	const double turn_level = turnover.next();
	const double turn_rpm = turnover_rpm.next();
	const double whine_starter = starter_whine.next();
	if (turn_level > 0.0005 || whine_starter > 0.0005) {
		turnover_phase = Math::fmod(turnover_phase + turn_rpm / 60.0 * 2.0 / rate, 1.0);
		const double puff = Math::exp(-turnover_phase * 7.0);
		out += turnover_band.process(noise.white()) * puff * turn_level * 2.2 + Math::sin(dsp::TAU * turnover_phase) * puff * turn_level * 0.35;
		const double motor_hz = Math::max(turn_rpm, 20.0) * 2.6 * (1.0 - 0.25 * puff);
		starter_phase = Math::fmod(starter_phase + motor_hz / rate, 1.0);
		out += (Math::sin(dsp::TAU * starter_phase) + 0.5 * Math::sin(dsp::TAU * 3.0 * starter_phase)) * whine_starter * (0.6 + 0.4 * (1.0 - puff));
	}
	const double turbo_level = turbo.next();
	const double turbo_freq = turbo_hz.next();
	if (turbo_level > 0.0002) {
		turbo_phase = Math::fmod(turbo_phase + turbo_freq / rate, 1.0);
		// A pure tone with a breath of air around it.
		out += (Math::sin(dsp::TAU * turbo_phase) * 0.8 + turbo_band.process(noise.white()) * 0.6) * turbo_level;
	}
	// Reverse beeper (buses, trucks): its loop while in reverse.
	beeper_level = Math::move_toward(beeper_level, beeper_on ? 1.0 : 0.0, 1.0 / (0.01 * rate));
	if (reverse_beeper.valid() && beeper_level > 0.0) {
		out += read_loop(reverse_beeper.data, beeper_position) * beeper_level * 0.55;
		beeper_position = wrap(beeper_position + reverse_beeper.rate / rate, reverse_beeper.data.size());
	} else {
		beeper_position = 0.0; // each time it starts with a beep
	}

	// Horn (held) and window motor: loops faded in and out over a few milliseconds.
	horn_level = Math::move_toward(horn_level, horn_on ? 1.0 : 0.0, 1.0 / (0.012 * rate));
	if (horn.valid() && horn_level > 0.0) {
		out += read_loop(horn.data, horn_position) * horn_level * 0.9;
		horn_position = wrap(horn_position + horn.rate / rate, horn.data.size());
	}
	motor_level = Math::move_toward(motor_level, motor_on ? 1.0 : 0.0, 1.0 / (0.03 * rate));
	if (window_motor.valid() && motor_level > 0.0) {
		out += read_loop(window_motor.data, motor_position) * motor_level * 0.5;
		motor_position = wrap(motor_position + motor_pitch * window_motor.rate / rate, window_motor.data.size());
	}

	// Tyre squeal: a real recording, a little higher and louder the harder the tyres slide.
	if (tyre_squeal.valid() && slide > 0.001) {
		// Lower and softer as it starts (scrubbing), rising to the full squeal.
		out += read_loop(tyre_squeal.data, squeal_position) * slide * SQUEAL_GAIN;
		squeal_position = wrap(squeal_position + (0.84 + 0.14 * slide + squeal_wobble) * tyre_squeal.rate / rate, tyre_squeal.data.size());
	}

	// Handbrake ratchet: a run of quick clicks.
	if (ratchet_clicks > 0) {
		ratchet_timer -= 1.0 / rate;
		if (ratchet_timer <= 0.0) {
			click.trigger(0.5, 0.006, rate);
			ratchet_clicks--;
			ratchet_timer = 0.045;
		}
	}

	// Gears grinding, a flat tyre slapping, splashes.
	const double grinding = grind.next();
	const double grind_freq = grind_hz.next();
	if (grinding > 0.001) {
		grind_phase = Math::fmod(grind_phase + grind_freq / rate, 1.0);
		const double teeth = grind_phase < 0.5 ? 1.0 : -1.0; // a buzzing square
		out += (grind_band.process(noise.white()) * 0.8 + teeth * 0.25) * grinding * (0.6 + 0.4 * Math::sin(dsp::TAU * 23.0 * time));
	}
	const double flapping = flap.next();
	const double flap_freq = flap_hz.next();
	if (flapping > 0.001) {
		flap_phase += flap_freq / rate;
		if (flap_phase >= 1.0) {
			flap_phase -= 1.0;
			flap_hit.trigger(flapping, 0.04, rate);
		}
	}
	const double slap = flap_hit.next();
	out += (Math::sin(dsp::TAU * 90.0 * time) * 0.8 + crash_low.process(noise.white()) * 0.4) * slap;
	out += splash_band.process(noise.white()) * splash.next() * 1.4;

	// Suspension thump, clicks and crashes.
	const double thud = thump.next();
	const double clicks = click.next();
	const double hit = crash.next();
	out += Math::sin(dsp::TAU * 70.0 * time) * thud * 0.9;
	out += click_band.process(noise.white() * clicks) * 1.6;
	out += crash_low.process(noise.white()) * hit * 1.8 + Math::sin(dsp::TAU * 55.0 * time) * hit * 0.6;
	return out;
}

void CarAudio::_record(double p_engine, double p_effects) {
	if (record_seconds <= 0.0 || recording.size() >= int(record_seconds * rate)) {
		return;
	}
	recording.push_back(Vector2(p_engine, p_effects)); // left = engine, right = effects
	if (recording.size() == int(record_seconds * rate)) {
		_save_recording();
	}
}

void CarAudio::_save_recording() {
	PackedByteArray data;
	data.resize(recording.size() * 4);
	for (int i = 0; i < recording.size(); i++) {
		data.encode_s16(i * 4, int(Math::clamp(double(recording[i].x), -1.0, 1.0) * 32767.0));
		data.encode_s16(i * 4 + 2, int(Math::clamp(double(recording[i].y), -1.0, 1.0) * 32767.0));
	}
	Ref<AudioStreamWAV> wav;
	wav.instantiate();
	wav->set_format(AudioStreamWAV::FORMAT_16_BITS);
	wav->set_stereo(true);
	wav->set_mix_rate(int(rate));
	wav->set_data(data);
	wav->save_to_wav(record_path);
}

void CarAudio::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_sound_folder", "folder"), &CarAudio::set_sound_folder);
	ClassDB::bind_method(D_METHOD("get_sound_folder"), &CarAudio::get_sound_folder);
	ClassDB::bind_method(D_METHOD("set_fallback_folder", "folder"), &CarAudio::set_fallback_folder);
	ClassDB::bind_method(D_METHOD("get_fallback_folder"), &CarAudio::get_fallback_folder);
	ClassDB::bind_method(D_METHOD("set_engine_position", "position"), &CarAudio::set_engine_position);
	ClassDB::bind_method(D_METHOD("get_engine_position"), &CarAudio::get_engine_position);
	ClassDB::bind_method(D_METHOD("get_squeal_level"), &CarAudio::get_squeal_level);
	ClassDB::bind_method(D_METHOD("set_turbo_whistle", "level"), &CarAudio::set_turbo_whistle);
	ClassDB::bind_method(D_METHOD("get_turbo_whistle"), &CarAudio::get_turbo_whistle);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "turbo_whistle", PROPERTY_HINT_RANGE, "0,1,0.05"), "set_turbo_whistle", "get_turbo_whistle");
	ClassDB::bind_method(D_METHOD("set_record_seconds", "seconds"), &CarAudio::set_record_seconds);
	ClassDB::bind_method(D_METHOD("get_record_seconds"), &CarAudio::get_record_seconds);
	ClassDB::bind_method(D_METHOD("set_record_path", "path"), &CarAudio::set_record_path);
	ClassDB::bind_method(D_METHOD("get_record_path"), &CarAudio::get_record_path);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "sound_folder", PROPERTY_HINT_DIR), "set_sound_folder", "get_sound_folder");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "fallback_folder", PROPERTY_HINT_DIR), "set_fallback_folder", "get_fallback_folder");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "engine_position", PROPERTY_HINT_NONE, "suffix:m"), "set_engine_position", "get_engine_position");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "record_seconds", PROPERTY_HINT_RANGE, "0,120,0.5,suffix:s"), "set_record_seconds", "get_record_seconds");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "record_path", PROPERTY_HINT_SAVE_FILE, "*.wav"), "set_record_path", "get_record_path");
}
