#include "core/settings.h"

#include <godot_cpp/classes/config_file.hpp>

using namespace godot;

namespace {
const char *SETTINGS_PATH = "user://settings.cfg";
} // namespace

namespace settings {

Variant load(const String &p_section, const String &p_key, const Variant &p_default) {
	Ref<ConfigFile> config;
	config.instantiate();
	if (config->load(SETTINGS_PATH) != OK) {
		return p_default;
	}
	return config->get_value(p_section, p_key, p_default);
}

void save(const String &p_section, const String &p_key, const Variant &p_value) {
	Ref<ConfigFile> config;
	config.instantiate();
	config->load(SETTINGS_PATH); // keep the other settings; a missing file is fine
	config->set_value(p_section, p_key, p_value);
	config->save(SETTINGS_PATH);
}

} // namespace settings
