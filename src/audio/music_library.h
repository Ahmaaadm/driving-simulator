#pragma once

#include <godot_cpp/classes/audio_stream.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

// Music for the car radios: songs that come with the game (res://audio/radio), and the
// player's own: files they pick on their computer are copied into the game's folder
// (user://music), so they keep working if the originals move.
// MP3, Ogg Vorbis and WAV, played in name order.
namespace music_library {

godot::String folder(); // user://music, created on demand
godot::String folder_on_disk(); // the same, as an OS path (to show or open)
godot::PackedStringArray list(); // file names, sorted: the player's and the game's own
// The songs that come with the game (res://audio/radio); they can't be removed.
godot::PackedStringArray builtin();
bool is_builtin(const godot::String &p_name);
// The song a new player's radio starts with.
inline const char *DEFAULT_SONG = "Hussin Aldeek حـسين الديك لما بضمك.mp3";
// Copies the given files (absolute paths) in; returns how many were added. Files of the same
// name are replaced; anything not a supported audio file is skipped.
int import(const godot::PackedStringArray &p_paths);
bool remove(const godot::String &p_name);
godot::Ref<godot::AudioStream> load(const godot::String &p_name);
// "03 - Artist - Title.mp3" -> "Artist - Title"
godot::String title(const godot::String &p_name);
// From the title "Artist - Song": the song, and the artist (empty if the name has none).
godot::String song(const godot::String &p_name);
godot::String artist(const godot::String &p_name);
bool is_supported(const godot::String &p_path);

} // namespace music_library
