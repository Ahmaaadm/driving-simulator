#pragma once

#include <godot_cpp/classes/canvas_layer.hpp>
#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/progress_bar.hpp>
#include <godot_cpp/classes/scene_tree.hpp>

// A loading screen for changing scenes without the game freezing: a dark cover with the
// place's name, a progress bar and a rotating tip, while the scene loads on a thread. It sits
// on the root (so it outlives the old scene), swaps the scene in when it's ready and fades out
// once the new one is up. Use LoadingScreen::change_scene() instead of change_scene_to_file().
class LoadingScreen : public godot::CanvasLayer {
	GDCLASS(LoadingScreen, godot::CanvasLayer)

public:
	static void change_scene(godot::SceneTree *p_tree, const godot::String &p_path, const godot::String &p_title);

	void _ready() override;
	void _process(double p_delta) override;

protected:
	static void _bind_methods() {}

private:
	void _next_hint();

	godot::String path;
	godot::String title_text;
	godot::Label *hint = nullptr;
	godot::ProgressBar *bar = nullptr;
	godot::Control *cover = nullptr;
	int hint_index = 0;
	double hint_time = 0.0;
	bool swapped = false;
	int frames_after = 0;
	int build_wait = 0; // frames shown with the build message before the swap
	double fade = 1.0;
};

// The tips shown while loading (the main menu's loading screen shows them too).
namespace loading_hints {
int count();
godot::String get(int p_index);
} // namespace loading_hints
