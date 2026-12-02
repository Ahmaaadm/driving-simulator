#include "audio/audio_buses.h"

#include <godot_cpp/classes/audio_effect_hard_limiter.hpp>
#include <godot_cpp/classes/audio_effect_low_pass_filter.hpp>
#include <godot_cpp/classes/audio_server.hpp>
#include <godot_cpp/core/math.hpp>

#include "core/settings.h"

using namespace godot;

namespace {
const char *BUSES[] = { "Engine", "Effects", "Ambience", "UI", "Music", "Radio" };
const char *MUFFLED[] = { "Engine", "Effects" };
} // namespace

namespace audio_buses {

void ensure() {
	AudioServer *server = AudioServer::get_singleton();
	for (const char *name : BUSES) {
		if (server->get_bus_index(name) >= 0) {
			continue;
		}
		const int index = server->get_bus_count();
		server->add_bus(index);
		server->set_bus_name(index, name);
		// The car radio plays through the music volume.
		server->set_bus_send(index, String(name) == "Radio" ? "Music" : "Master");
	}
	{
		// Never past full scale on the way out: engine, wind and music together at speed.
		const int master = server->get_bus_index("Master");
		bool limited = false;
		for (int i = 0; i < server->get_bus_effect_count(master); i++) {
			limited = limited || Object::cast_to<AudioEffectHardLimiter>(server->get_bus_effect(master, i).ptr()) != nullptr;
		}
		if (!limited) {
			Ref<AudioEffectHardLimiter> limiter;
			limiter.instantiate();
			limiter->set_ceiling_db(-0.5);
			server->add_bus_effect(master, limiter);
		}
	}
	{
		const int index = server->get_bus_index("Radio");
		if (server->get_bus_effect_count(index) == 0) {
			Ref<AudioEffectLowPassFilter> filter;
			filter.instantiate();
			filter->set_cutoff(20000.0);
			server->add_bus_effect(index, filter);
		}
	}
	for (const char *name : MUFFLED) {
		const int index = server->get_bus_index(name);
		if (server->get_bus_effect_count(index) == 0) {
			Ref<AudioEffectLowPassFilter> filter;
			filter.instantiate();
			filter->set_cutoff(20000.0);
			server->add_bus_effect(index, filter);
		}
	}
}

void set_volume(const String &p_bus, double p_linear) {
	AudioServer *server = AudioServer::get_singleton();
	const int index = server->get_bus_index(p_bus);
	if (index >= 0) {
		server->set_bus_volume_db(index, p_linear <= 0.001 ? -80.0 : Math::linear_to_db(p_linear));
	}
}

double get_volume(const String &p_bus) {
	AudioServer *server = AudioServer::get_singleton();
	const int index = server->get_bus_index(p_bus);
	return index < 0 ? 1.0 : Math::db_to_linear(server->get_bus_volume_db(index));
}

void apply_saved_volumes() {
	for (const char *name : { "Master", "Engine", "Effects", "Ambience", "UI", "Music" }) {
		set_volume(name, settings::load("audio", String(name).to_lower(), 0.8));
	}
}

void set_muffle(double p_cutoff_hz) {
	AudioServer *server = AudioServer::get_singleton();
	for (const char *name : MUFFLED) {
		const int index = server->get_bus_index(name);
		if (index < 0 || server->get_bus_effect_count(index) == 0) {
			continue;
		}
		Ref<AudioEffectLowPassFilter> filter = server->get_bus_effect(index, 0);
		if (filter.is_valid()) {
			filter->set_cutoff(p_cutoff_hz);
		}
	}
}

void set_radio_muffle(double p_cutoff_hz) {
	AudioServer *server = AudioServer::get_singleton();
	const int index = server->get_bus_index("Radio");
	if (index < 0 || server->get_bus_effect_count(index) == 0) {
		return;
	}
	Ref<AudioEffectLowPassFilter> filter = server->get_bus_effect(index, 0);
	if (filter.is_valid()) {
		filter->set_cutoff(p_cutoff_hz);
	}
}

} // namespace audio_buses
