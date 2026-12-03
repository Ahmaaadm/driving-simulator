#include "ui/loading_screen.h"

#include <godot_cpp/classes/packed_scene.hpp>
#include <godot_cpp/classes/panel_container.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/style_box_flat.hpp>
#include <godot_cpp/classes/v_box_container.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include "ui/menu_style.h"

using namespace godot;

namespace {
constexpr double HINT_TIME = 5.0; // s each tip stays up

const char *HINTS[] = {
	"Mistakes cost points: stalling, crashing, grinding gears, over-revving, harsh braking and speeding.",
	"Every 500 m without a mistake earns points, and more the longer your clean streak lasts.",
	"Brake early and gently: a smooth stop from over 25 km/h is worth points.",
	"Manual car: press the clutch all the way down before changing gear, or the gears grind.",
	"Pulling away in a manual: ease the clutch up slowly while you add a little throttle.",
	"Let the clutch up in first gear without throttle and the engine stalls, like a real car.",
	"Engine shuddering at low revs? Change down a gear.",
	"Automatics: W drives, S brakes, E and Q move the selector between R, N and D.",
	"Alt changes the driving mode: automatic, or the manual with your clutch or the automatic one.",
	"F8 shows tips for the car you are driving: windows, lights, wipers and more.",
	"F9 lets you adjust the mirrors. Set them before you drive off.",
	"Put it in reverse and the view turns round to look behind you.",
	"Watch the temperature gauge: an overheating engine loses power, then the head gasket goes.",
	"Low on fuel? Stop at a fuel station with the engine off to fill up.",
	"In the rain, bald tyres aquaplane early. Slow down on wet roads.",
	"The parking sensors beep faster as you get closer. A steady tone means stop.",
	"Release the handbrake before you drive off, or it costs you points.",
	"F11 switches between fullscreen and a window.",
	"Your best score on each map is saved. Try to beat it.",
};
constexpr int HINT_COUNT = int(sizeof(HINTS) / sizeof(HINTS[0]));
} // namespace

namespace loading_hints {
int count() {
	return HINT_COUNT;
}
String get(int p_index) {
	return String::utf8(HINTS[Math::posmod(p_index, HINT_COUNT)]);
}
} // namespace loading_hints

void LoadingScreen::change_scene(SceneTree *p_tree, const String &p_path, const String &p_title) {
	ERR_FAIL_NULL(p_tree);
	LoadingScreen *screen = memnew(LoadingScreen);
	screen->path = p_path;
	screen->title_text = p_title;
	p_tree->set_pause(false);
	p_tree->get_root()->call_deferred("add_child", screen);
}

void LoadingScreen::_ready() {
	set_layer(100);
	set_process_mode(PROCESS_MODE_ALWAYS);
	PanelContainer *panel = memnew(PanelContainer);
	panel->add_theme_stylebox_override("panel", flat(Color(0.02, 0.022, 0.03, 1.0), 0, 0));
	panel->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	panel->set_mouse_filter(Control::MOUSE_FILTER_STOP); // nothing clicks through while loading
	add_child(panel);
	cover = panel;
	VBoxContainer *box = memnew(VBoxContainer);
	box->set_alignment(BoxContainer::ALIGNMENT_CENTER);
	box->add_theme_constant_override("separation", 16);
	panel->add_child(box);
	Label *title = memnew(Label);
	title->set_text(title_text.to_upper());
	title->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	title->add_theme_font_size_override("font_size", 34);
	title->add_theme_color_override("font_color", Color(1, 1, 1));
	box->add_child(title);
	bar = memnew(ProgressBar);
	bar->set_custom_minimum_size(Vector2(560, 10));
	bar->set_h_size_flags(Control::SIZE_SHRINK_CENTER);
	bar->set_show_percentage(false);
	bar->add_theme_stylebox_override("background", flat(Color(1, 1, 1, 0.08), 0, 0));
	bar->add_theme_stylebox_override("fill", flat(MENU_ACCENT, 0, 0));
	box->add_child(bar);
	hint = memnew(Label);
	hint->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	hint->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	hint->set_custom_minimum_size(Vector2(720, 0));
	hint->set_h_size_flags(Control::SIZE_SHRINK_CENTER);
	hint->add_theme_font_size_override("font_size", 18);
	hint->add_theme_color_override("font_color", Color(MENU_TEXT, 0.85));
	box->add_child(hint);
	hint_index = int(UtilityFunctions::randi_range(0, HINT_COUNT - 1));
	_next_hint();
	if (ResourceLoader::get_singleton()->load_threaded_request(path, "PackedScene", true) != OK) {
		ERR_PRINT("LoadingScreen: couldn't start loading " + path);
		queue_free();
	}
}

void LoadingScreen::_next_hint() {
	hint_time = 0.0;
	hint_index = (hint_index + 1) % HINT_COUNT;
	hint->set_text(String::utf8("TIP  ·  ") + loading_hints::get(hint_index));
}

void LoadingScreen::_process(double p_delta) {
	if (swapped) {
		// Keep covering the first frames of the new scene (it settles), then fade away.
		frames_after++;
		if (frames_after > 3) {
			fade = Math::max(0.0, fade - p_delta / 0.4);
			cover->set_modulate(Color(1, 1, 1, fade));
			if (fade <= 0.0) {
				queue_free();
			}
		}
		return;
	}
	hint_time += p_delta;
	if (hint_time >= HINT_TIME) {
		_next_hint();
	}
	ResourceLoader *loader = ResourceLoader::get_singleton();
	Array progress;
	const ResourceLoader::ThreadLoadStatus status = loader->load_threaded_get_status(path, progress);
	if (progress.size() > 0) {
		bar->set_value(double(progress[0]) * 100.0);
	}
	if (status == ResourceLoader::THREAD_LOAD_LOADED) {
		// The map then builds itself (roads, terrain, trees) on the main thread for a few
		// seconds: say so, and let two frames show it before the swap.
		bar->set_value(100.0);
		if (build_wait == 0) {
			hint->set_text(String::utf8("Building the roads, hills and trees…"));
		}
		if (++build_wait < 3) {
			return;
		}
		Ref<PackedScene> scene = loader->load_threaded_get(path);
		swapped = true;
		get_tree()->change_scene_to_packed(scene);
	} else if (status != ResourceLoader::THREAD_LOAD_IN_PROGRESS) {
		ERR_PRINT("LoadingScreen: couldn't load " + path);
		queue_free();
	}
}
