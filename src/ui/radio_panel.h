#pragma once

#include <godot_cpp/classes/button.hpp>
#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/color_rect.hpp>
#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/h_slider.hpp>
#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/panel_container.hpp>

#include <vector>

class CarRadio;
class FPVCamera;

// HUD: the car radio up close. Tab (radio_focus) eases the cockpit camera onto the car's
// radio and shows a clean "now playing" card: the song and the artist, the time and a seek
// bar, and the controls to click (power, previous, play / pause, next, volume). Tab or Esc
// goes back to the road. Put it in the HUD; it finds the radio ("car_radio" group) and the
// cockpit camera ("fpv_camera" group) itself.
class RadioPanel : public godot::Control {
	GDCLASS(RadioPanel, godot::Control)

public:
	void _ready() override;
	void _process(double p_delta) override;
	void _unhandled_input(const godot::Ref<godot::InputEvent> &p_event) override;

	void open();
	void close();
	bool is_open() const { return focused; }

protected:
	static void _bind_methods();

private:
	CarRadio *_radio() const;
	FPVCamera *_camera() const;
	void _on_power();
	void _on_previous();
	void _on_play();
	void _on_next();
	void _on_seek(double p_value);
	void _on_volume(double p_value);
	void _on_seek_started();
	void _on_seek_ended(bool p_changed);
	godot::Button *_button(const godot::String &p_text, const godot::String &p_tip, int p_size);

	bool focused = false;
	bool seeking = false;
	bool syncing = false;
	godot::Camera3D *previous_camera = nullptr;
	int previous_mouse_mode = 0;
	godot::PanelContainer *card = nullptr;
	godot::ColorRect *cover = nullptr;
	godot::Label *cover_glyph = nullptr;
	godot::Label *song = nullptr;
	godot::Label *artist = nullptr;
	godot::Label *count = nullptr;
	godot::Label *elapsed = nullptr;
	godot::Label *total = nullptr;
	godot::HSlider *progress = nullptr;
	godot::HSlider *volume = nullptr;
	godot::Button *power = nullptr;
	godot::Button *play = nullptr;
	godot::Label *hint = nullptr;
	std::vector<godot::ObjectID> hidden_hud; // the driving HUD put away while looking at the radio
};
