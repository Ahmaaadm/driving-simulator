#include "audio/music_library.h"
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/file_access.hpp>

#include <godot_cpp/classes/audio_stream_mp3.hpp>
#include <godot_cpp/classes/audio_stream_ogg_vorbis.hpp>
#include <godot_cpp/classes/audio_stream_wav.hpp>
#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/reg_ex.hpp>

using namespace godot;

namespace music_library {

String folder() {
	const String path = "user://music";
	if (!DirAccess::dir_exists_absolute(path)) {
		DirAccess::make_dir_recursive_absolute(path);
	}
	return path;
}

String folder_on_disk() {
	return ProjectSettings::get_singleton()->globalize_path(folder());
}

bool is_supported(const String &p_path) {
	const String extension = p_path.get_extension().to_lower();
	return extension == "mp3" || extension == "ogg" || extension == "wav";
}

// Songs that come with the game (res://audio/radio): always there, can't be removed.
static const char *BUILTIN_FOLDER = "res://audio/radio";

PackedStringArray builtin() {
	PackedStringArray names;
	for (const String &file : DirAccess::get_files_at(BUILTIN_FOLDER)) {
		// Exported games keep the imported stream; its name is the original's plus ".import".
		const String name = file.trim_suffix(".import");
		if (is_supported(name) && !names.has(name)) {
			names.push_back(name);
		}
	}
	return names;
}

bool is_builtin(const String &p_name) {
	return builtin().has(p_name) && !FileAccess::file_exists(folder().path_join(p_name));
}

PackedStringArray list() {
	PackedStringArray names;
	for (const String &name : DirAccess::get_files_at(folder())) {
		if (is_supported(name)) {
			names.push_back(name);
		}
	}
	for (const String &name : builtin()) {
		if (!names.has(name)) {
			names.push_back(name);
		}
	}
	names.sort();
	return names;
}

int import(const PackedStringArray &p_paths) {
	const String target = folder();
	int added = 0;
	for (const String &path : p_paths) {
		if (!is_supported(path)) {
			continue;
		}
		if (DirAccess::copy_absolute(path, target.path_join(path.get_file())) == OK) {
			added++;
		}
	}
	return added;
}

bool remove(const String &p_name) {
	if (p_name.is_empty() || p_name.contains("/") || p_name.contains("\\")) {
		return false; // only files in the music folder
	}
	return DirAccess::remove_absolute(folder().path_join(p_name)) == OK;
}

Ref<AudioStream> load(const String &p_name) {
	if (is_builtin(p_name)) {
		return ResourceLoader::get_singleton()->load(String(BUILTIN_FOLDER).path_join(p_name)); // imported with the game
	}
	const String path = folder().path_join(p_name);
	const String extension = p_name.get_extension().to_lower();
	Ref<AudioStream> stream;
	if (extension == "mp3") {
		Ref<AudioStreamMP3> mp3 = AudioStreamMP3::load_from_file(path);
		stream = mp3;
	} else if (extension == "ogg") {
		Ref<AudioStreamOggVorbis> ogg = AudioStreamOggVorbis::load_from_file(path);
		stream = ogg;
	} else if (extension == "wav") {
		Ref<AudioStreamWAV> wav = AudioStreamWAV::load_from_file(path);
		stream = wav;
	}
	return stream;
}

String title(const String &p_name) {
	String name = p_name.get_basename().replace("_", " ").strip_edges();
	// Leading track numbers ("03 ", "03 - ", "3.") say nothing on a radio display.
	Ref<RegEx> number = RegEx::create_from_string("^\\d{1,3}\\s*[-._)]?\\s+");
	name = number->sub(name, "");
	// Upload tags say nothing about the song: "(Official Audio)", "[Lyrics]", "(HD)"...
	Ref<RegEx> tags = RegEx::create_from_string("(?i)\\s*[\\(\\[](official[^\\)\\]]*|lyrics?[^\\)\\]]*|audio|video|music video|hd|hq|4k|visuali[sz]er)[\\)\\]]");
	name = tags->sub(name, "", true).strip_edges();
	return name.is_empty() ? p_name : name;
}

String song(const String &p_name) {
	const String full = title(p_name);
	const int dash = full.find(" - ");
	return dash < 0 ? full : full.substr(dash + 3).strip_edges();
}

String artist(const String &p_name) {
	const String full = title(p_name);
	const int dash = full.find(" - ");
	return dash < 0 ? String() : full.substr(0, dash).strip_edges();
}

} // namespace music_library
