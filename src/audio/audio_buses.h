#pragma once

#include <godot_cpp/variant/string.hpp>

// The game's audio mixer (doc Phase 9.4): Engine, Effects, Ambience, UI and Music buses, all
// sent to Master, created at start-up if the project doesn't define them. Engine and Effects
// carry a low-pass filter used to muffle sound from inside the cockpit.
// Volumes are saved in user://settings.cfg, section "audio", as 0..1.
namespace audio_buses {

void ensure();
void set_volume(const godot::String &p_bus, double p_linear);
double get_volume(const godot::String &p_bus);
void apply_saved_volumes();
// Low-pass cutoff (Hz) on the Engine and Effects buses; 20 kHz = open.
void set_muffle(double p_cutoff_hz);
// The car radio heard from outside the car: through the body, muffled.
void set_radio_muffle(double p_cutoff_hz);

} // namespace audio_buses
