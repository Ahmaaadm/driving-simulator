#include "ui/loading_screen.h"
#include "ui/game_menu.h"
#include "ui/menu_style.h"
#include "ui/car_details.h"
#include "world/weather.h"

#include "ui/mini_map.h"

#include <godot_cpp/classes/button.hpp>
#include <godot_cpp/classes/center_container.hpp>
#include <godot_cpp/classes/check_button.hpp>
#include <godot_cpp/classes/file_dialog.hpp>
#include <godot_cpp/classes/grid_container.hpp>
#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/v_box_container.hpp>
#include <godot_cpp/classes/color_rect.hpp>
#include <godot_cpp/classes/h_box_container.hpp>
#include <godot_cpp/classes/h_slider.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/margin_container.hpp>
#include <godot_cpp/classes/option_button.hpp>
#include <godot_cpp/classes/panel_container.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/scroll_container.hpp>
#include <godot_cpp/classes/style_box_flat.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/theme.hpp>
#include <godot_cpp/classes/text_server.hpp>

#include "audio/audio_buses.h"
#include "audio/music_library.h"
#include "cockpit/car_radio.h"
#include "cockpit/car_mirror.h"
#include "core/settings.h"
#include "vehicle/scenarios.h"
#include "ui/graphics_settings.h"
#include "ui/controls_help.h"
#include "world/parking_course.h"

using namespace godot;

void GameMenu::_ready() {
	set_process_mode(PROCESS_MODE_ALWAYS); // keeps working while the game is paused
	add_to_group("game_menu");
	set_layer(10);
	_build();
	root->set_visible(false);
	// The car details panel (F7) lives beside the menu in every map.
	CarDetails *details = memnew(CarDetails);
	details->set_name("CarDetails");
	details->set_garage(garage_ref.get());
	get_parent()->call_deferred("add_child", details);

	// Display options saved last time.
	if (Control *panel = info_panel_ref.get()) {
		panel->set_visible(settings::load("hud", "info_panel", false));
	}
	if (Node3D *gizmos = gizmos_ref.get()) {
		gizmos->call_deferred("set_visible", bool(settings::load("hud", "gizmos", false)));
	}
}

void GameMenu::_unhandled_input(const Ref<InputEvent> &p_event) {
	if (p_event->is_action_pressed("pause_menu")) {
		if (is_open()) {
			close();
		} else {
			open();
		}
		get_viewport()->set_input_as_handled();
	}
}

bool GameMenu::is_open() const {
	return root && root->is_visible();
}

void GameMenu::open() {
	_refresh();
	_fit_panel();
	root->set_visible(true);
	// The HUD would show through: hide it while we are open.
	if (CanvasLayer *hud = Object::cast_to<CanvasLayer>(get_parent() ? get_parent()->get_node_or_null("HUD") : nullptr)) {
		hud_was_visible = hud->is_visible();
		hud->set_visible(false);
	}
	get_tree()->set_pause(true);
	Input::get_singleton()->set_mouse_mode(Input::MOUSE_MODE_VISIBLE);
	if (first_focus) {
		first_focus->grab_focus();
	}
}

void GameMenu::close() {
	if (root->is_visible()) {
		if (CanvasLayer *hud = Object::cast_to<CanvasLayer>(get_parent() ? get_parent()->get_node_or_null("HUD") : nullptr)) {
			hud->set_visible(hud_was_visible);
		}
	}
	root->set_visible(false);
	get_tree()->set_pause(false);
}

// --- Building the menu -------------------------------------------------------------------


static HBoxContainer *make_row(VBoxContainer *p_list, const String &p_label, const String &p_detail = String()) {
	PanelContainer *card = memnew(PanelContainer);
	card->add_theme_stylebox_override("panel", flat(Color(1, 1, 1, 0.035), 8, 7));
	card->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	p_list->add_child(card);
	HBoxContainer *row = memnew(HBoxContainer);
	row->add_theme_constant_override("separation", 12);
	card->add_child(row);
	if (p_detail.is_empty()) {
		Label *label = memnew(Label);
		label->set_text(p_label);
		label->set_custom_minimum_size(Vector2(230, 0));
		label->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
		row->add_child(label);
		return row;
	}
	// A title with a dim line under it, filling the row.
	VBoxContainer *text = memnew(VBoxContainer);
	text->add_theme_constant_override("separation", 1);
	text->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	text->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	row->add_child(text);
	Label *label = memnew(Label);
	label->set_text(p_label);
	text->add_child(label);
	Label *detail = memnew(Label);
	detail->set_text(p_detail);
	detail->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	detail->add_theme_font_size_override("font_size", 13);
	detail->add_theme_color_override("font_color", MENU_DIM);
	text->add_child(detail);
	return row;
}

void GameMenu::_build() {
	root = memnew(Control);
	root->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	root->set_theme(menu_theme());
	add_child(root);

	// Nearly opaque: the game (and its HUD, hidden while we are open) stays a faint backdrop.
	ColorRect *shade = memnew(ColorRect);
	shade->set_color(Color(0.01, 0.012, 0.02, 0.88));
	shade->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	root->add_child(shade);

	CenterContainer *centre = memnew(CenterContainer);
	centre->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	root->add_child(centre);

	panel = memnew(PanelContainer);
	panel->add_theme_stylebox_override("panel", flat(Color(0.075, 0.082, 0.1, 1.0), 14));
	panel->set_clip_contents(true);
	centre->add_child(panel);
	HBoxContainer *split = memnew(HBoxContainer);
	split->add_theme_constant_override("separation", 0);
	panel->add_child(split);

	// --- Sidebar: the title, one tab per page, then resume / reset / quit.
	PanelContainer *sidebar = memnew(PanelContainer);
	Ref<StyleBoxFlat> side_style = flat(Color(0.05, 0.055, 0.07, 1.0), 14, 18);
	side_style->set_corner_radius(CORNER_TOP_RIGHT, 0);
	side_style->set_corner_radius(CORNER_BOTTOM_RIGHT, 0);
	sidebar->add_theme_stylebox_override("panel", side_style);
	sidebar->set_custom_minimum_size(Vector2(210, 0));
	split->add_child(sidebar);
	VBoxContainer *side = memnew(VBoxContainer);
	side->add_theme_constant_override("separation", 4);
	sidebar->add_child(side);
	Label *title = memnew(Label);
	title->set_text("PAUSED");
	title->add_theme_font_size_override("font_size", 24);
	title->add_theme_color_override("font_color", MENU_ACCENT);
	side->add_child(title);
	Control *gap = memnew(Control);
	gap->set_custom_minimum_size(Vector2(0, 16));
	side->add_child(gap);

	// --- Content: the page's name, then the page (scrolling only if it must).
	MarginContainer *content_margin = memnew(MarginContainer);
	content_margin->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	for (const char *margin_side : { "margin_left", "margin_right", "margin_top", "margin_bottom" }) {
		content_margin->add_theme_constant_override(margin_side, 24);
	}
	split->add_child(content_margin);
	VBoxContainer *content = memnew(VBoxContainer);
	content->add_theme_constant_override("separation", 12);
	content_margin->add_child(content);
	page_title = memnew(Label);
	page_title->add_theme_font_size_override("font_size", 22);
	content->add_child(page_title);
	Control *page_stack = memnew(Control);
	page_stack->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	content->add_child(page_stack);

	auto add_page = [&](const String &p_name) {
		ScrollContainer *scroll = memnew(ScrollContainer);
		scroll->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
		scroll->set_horizontal_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
		page_stack->add_child(scroll);
		VBoxContainer *list = memnew(VBoxContainer);
		list->set_h_size_flags(Control::SIZE_EXPAND_FILL);
		list->add_theme_constant_override("separation", 5);
		scroll->add_child(list);
		const int index = pages.size();
		pages.push_back(scroll);
		page_names.push_back(p_name);
		Button *tab = memnew(Button);
		tab->set_text(p_name);
		tab->set_text_alignment(HORIZONTAL_ALIGNMENT_LEFT);
		tab->set_toggle_mode(true);
		tab->add_theme_stylebox_override("normal", flat(Color(0, 0, 0, 0), 6, 10));
		tab->add_theme_stylebox_override("hover", flat(Color(1, 1, 1, 0.06), 6, 10));
		Ref<StyleBoxFlat> selected = flat(Color(MENU_ACCENT, 0.18), 6, 10);
		selected->set_border_width(SIDE_LEFT, 3);
		selected->set_border_color(MENU_ACCENT);
		tab->add_theme_stylebox_override("pressed", selected);
		tab->add_theme_stylebox_override("hover_pressed", selected);
		tab->connect("pressed", callable_mp(this, &GameMenu::_show_page).bind(index));
		side->add_child(tab);
		tabs.push_back(tab);
		return list;
	};

	// --- Drive: where, in what, and how it starts.
	VBoxContainer *list = add_page("Drive");
	if (!maps.is_empty()) {
		_option(list, "Map", map_names.size() == maps.size() ? map_names : maps, "map");
	}
	if (Garage *garage = garage_ref.get()) {
		_option(list, "Car", garage->get_car_names(), "car");
	}
	_option(list, "Time of day", PackedStringArray({ "Day", "Dusk", "Night" }), "time_of_day");
	_option(list, "Weather", PackedStringArray({ "Dry", "Light rain", "Heavy rain" }), "weather");
	{
		HBoxContainer *row = memnew(HBoxContainer);
		row->add_theme_constant_override("separation", 8);
		Button *details = memnew(Button);
		details->set_text(String::utf8("Car details  (F7)"));
		details->set_tooltip_text("Specs and condition: oil, coolant, fuel, battery, tyres, wear");
		details->connect("pressed", callable_mp(this, &GameMenu::_on_details));
		row->add_child(details);
		Button *recover = memnew(Button);
		recover->set_text("Recover to start  (T)");
		recover->set_tooltip_text("Tows the car back to the start, repaired and refuelled");
		recover->connect("pressed", callable_mp(this, &GameMenu::_on_recover));
		row->add_child(recover);
		list->add_child(row);
	}
	_heading(list, "When the car spawns");
	_option(list, "Battery", PackedStringArray({ "Healthy", "Weak", "Flat" }), "battery");
	_option(list, "Fuel", PackedStringArray({ "Full", "Half", String::utf8("Reserve (~4 L)") }), "fuel");
	_option(list, "Load", PackedStringArray({ "Just the driver", "Half full", "Fully loaded" }), "load");
	_toggle(list, "Mechanical damage", "damage");

	// --- Assists and the gearbox.
	list = add_page("Assists");
	_option(list, "Drive mode", PackedStringArray({ "Road", "Sport (no ESC)", "Drift (all off)" }), "drive_mode");
	_toggle(list, "ABS", "abs");
	_toggle(list, "Traction control", "traction_control");
	_toggle(list, "Stability control (ESC)", "stability_control");
	_heading(list, "Gearbox");
	_option(list, "Gearbox", PackedStringArray({ "Automatic", "Manual (E / Q)" }), "gearbox");
	_toggle(list, "Automatic clutch", "auto_clutch");

	// --- Scenarios: one compact row each; the whole story in the tooltip.
	list = add_page("Scenarios");
	scenario_status = memnew(Label);
	scenario_status->add_theme_color_override("font_color", MENU_ACCENT);
	scenario_status->add_theme_font_size_override("font_size", 14);
	scenario_status->set_text(String::utf8("Each starts from a healthy, warm car and breaks one thing."));
	list->add_child(scenario_status);
	{
		String group;
		for (int i = 0; i < scenarios::count(); i++) {
			const scenarios::Scenario &scenario = scenarios::get(i);
			if (group != String::utf8(scenario.group)) {
				group = String::utf8(scenario.group);
				if (i > 0) {
					_heading(list, group);
				}
			}
			const String story = String::utf8(scenario.story);
			const int stop = story.find(". ");
			HBoxContainer *row = make_row(list, String::utf8(scenario.name), stop > 0 ? story.substr(0, stop + 1) : story);
			row->get_parent()->call("set_tooltip_text", story);
			Button *start = memnew(Button);
			start->set_text(i == 0 ? "Restore" : "Start");
			start->set_custom_minimum_size(Vector2(84, 0));
			start->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
			start->set_tooltip_text(story);
			start->connect("pressed", callable_mp(this, &GameMenu::_on_scenario).bind(i));
			row->add_child(start);
		}
	}

	// --- Parking (only on a map with a parking course).
	if (ParkingCourse *course = Object::cast_to<ParkingCourse>(get_tree()->get_first_node_in_group("parking_course"))) {
		list = add_page("Parking");
		Label *intro = memnew(Label);
		intro->set_text(String::utf8("Park in the yellow space: the whole car inside, straight, stopped, handbrake on (or P). Touching a car, wall or pillar fails the level."));
		intro->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
		intro->add_theme_color_override("font_color", MENU_DIM);
		intro->add_theme_font_size_override("font_size", 14);
		list->add_child(intro);
		for (int i = 0; i < course->get_level_count(); i++) {
			HBoxContainer *row = make_row(list, vformat("%d.  ", i + 1) + course->get_level_name(i), course->get_level_story(i));
			Label *stars = memnew(Label);
			stars->add_theme_color_override("font_color", Color(1.0, 0.8, 0.2));
			stars->add_theme_font_size_override("font_size", 20);
			stars->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
			row->add_child(stars);
			parking_stars.push_back(stars);
			Button *start = memnew(Button);
			start->set_text("Start");
			start->set_custom_minimum_size(Vector2(84, 0));
			start->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
			start->connect("pressed", callable_mp(this, &GameMenu::_on_parking_level).bind(i));
			row->add_child(start);
		}
	}

	// --- Controls: the device, the wheel, and the keys as a table.
	list = add_page("Controls");
	_option(list, "Controller", PackedStringArray({ "Keyboard", "Gamepad", "Steering wheel" }), "device");
	_toggle(list, "Wheel pedals report -1 pressed", "pedals_inverted");
	_slider(list, "Force feedback", 0, 100, 5, "ffb_strength");
	_toggle(list, "Reverse force feedback", "ffb_inverted");
	_heading(list, "Keys");
	controls_help::build(list);

	// --- View: camera and what is on screen.
	list = add_page("View");
	_slider(list, "Field of view", 40, 100, 1, "fov");
	_slider(list, "Head movement", 0, 100, 5, "head_movement");
	_slider(list, "Camera shake", 0, 100, 5, "camera_shake");
	_toggle(list, "Look into corners", "look_to_apex");
	_heading(list, "Screen");
	_option(list, "Speedometer (F1)", PackedStringArray({ "Full", "Minimal", "Off" }), "speedometer");
	_option(list, "Mini map (F5)", PackedStringArray({ "Around the car", "Whole route", "Off" }), "minimap");
	_option(list, "Speed unit", PackedStringArray({ "km/h", "mph" }), "speed_unit");
	_toggle(list, "On-screen rear mirror", "virtual_mirror");
	_toggle(list, "Driving info panel", "info_panel");
	_toggle(list, "3D physics gizmos", "gizmos");

	// --- Graphics: shared with the start menu.
	list = add_page("Graphics");
	graphics_page = memnew(GraphicsPage);
	graphics_page->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	list->add_child(graphics_page);

	// --- Sound and the radio's music.
	list = add_page("Sound");
	_slider(list, "Master", 0, 100, 5, "volume_master");
	_slider(list, "Engine", 0, 100, 5, "volume_engine");
	_slider(list, "Effects", 0, 100, 5, "volume_effects");
	_slider(list, "Music", 0, 100, 5, "volume_music");
	_heading(list, "Car radio");
	_toggle(list, "Radio on", "radio_power");
	_slider(list, "Radio volume", 0, 30, 1, "radio_volume");
	{
		HBoxContainer *row = memnew(HBoxContainer);
		row->add_theme_constant_override("separation", 8);
		Button *add = memnew(Button);
		add->set_text(String::utf8("Add music…"));
		add->connect("pressed", callable_mp(this, &GameMenu::_on_add_music));
		row->add_child(add);
		Button *open_folder = memnew(Button);
		open_folder->set_text("Open folder");
		open_folder->connect("pressed", callable_mp(this, &GameMenu::_on_open_music_folder));
		row->add_child(open_folder);
		music_status = memnew(Label);
		music_status->add_theme_color_override("font_color", MENU_DIM);
		music_status->add_theme_font_size_override("font_size", 14);
		music_status->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
		row->add_child(music_status);
		list->add_child(row);
		song_list = memnew(VBoxContainer);
		list->add_child(song_list);
		// The computer's own file picker where there is one; several files at once.
		music_dialog = memnew(FileDialog);
		music_dialog->set_title("Add music to the car radio");
		music_dialog->set_file_mode(FileDialog::FILE_MODE_OPEN_FILES);
		music_dialog->set_access(FileDialog::ACCESS_FILESYSTEM);
		music_dialog->set_use_native_dialog(true);
		music_dialog->set_filters(PackedStringArray({ "*.mp3, *.ogg, *.wav ; Music (MP3, Ogg, WAV)" }));
		music_dialog->set_current_dir(OS::get_singleton()->get_system_dir(OS::SYSTEM_DIR_MUSIC));
		music_dialog->connect("files_selected", callable_mp(this, &GameMenu::_on_music_chosen));
		add_child(music_dialog);
	}

	// Sidebar foot: resume, reset, quit.
	Control *spacer = memnew(Control);
	spacer->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	side->add_child(spacer);
	struct ButtonSpec {
		const char *text;
		void (GameMenu::*handler)();
	};
	for (const ButtonSpec &spec : { ButtonSpec{ "Resume  (Esc)", &GameMenu::_on_resume }, ButtonSpec{ "Reset car", &GameMenu::_on_reset }, ButtonSpec{ "Main menu", &GameMenu::_on_main_menu }, ButtonSpec{ "Quit", &GameMenu::_on_quit } }) {
		Button *button = memnew(Button);
		button->set_text(spec.text);
		button->connect("pressed", callable_mp(this, spec.handler));
		side->add_child(button);
		if (!first_focus) {
			first_focus = button;
			button->add_theme_stylebox_override("normal", flat(Color(MENU_ACCENT, 0.85), 6, 8));
			button->add_theme_stylebox_override("hover", flat(MENU_ACCENT, 6, 8));
			button->add_theme_color_override("font_color", Color(0.05, 0.05, 0.06));
			button->add_theme_color_override("font_hover_color", Color(0, 0, 0));
		}
	}
	_fit_panel();
	_show_page(Math::clamp(int(settings::load("hud", "menu_page", 0)), 0, int(pages.size()) - 1));
}

void GameMenu::_fit_panel() {
	// A fixed size for every page (no jumping), scaled to the window.
	if (!panel) {
		return;
	}
	const Vector2 screen = get_viewport() ? get_viewport()->get_visible_rect().size : Vector2(1600, 900);
	panel->set_custom_minimum_size(Vector2(Math::clamp(screen.x * 0.72, 900.0, 1240.0), Math::clamp(screen.y * 0.8, 560.0, 780.0)).min(screen * 0.96));
}

void GameMenu::_show_page(int p_index) {
	for (int i = 0; i < int(pages.size()); i++) {
		pages[i]->set_visible(i == p_index);
		tabs[i]->set_pressed_no_signal(i == p_index);
	}
	page_title->set_text(page_names[p_index]);
	settings::save("hud", "menu_page", p_index);
}

void GameMenu::_on_details() {
	close();
	if (CarDetails *details = Object::cast_to<CarDetails>(get_parent()->get_node_or_null("CarDetails"))) {
		details->open();
	}
}

void GameMenu::_on_recover() {
	if (CarController *car = car_ref.get()) {
		car->teleport_to_start();
	}
	close();
}

void GameMenu::_on_scenario(int p_index) {
	CarController *car = car_ref.get();
	if (!car) {
		return;
	}
	scenarios::apply(car, p_index);
	if (scenario_status) {
		scenario_status->set_text(p_index == 0 ? String::utf8("Each starts from a healthy, warm car and breaks one thing.") : String::utf8("Now driving: ") + String::utf8(scenarios::get(p_index).name));
	}
	_on_resume(); // straight into it
}

void GameMenu::_on_parking_level(int p_index) {
	if (ParkingCourse *course = Object::cast_to<ParkingCourse>(get_tree()->get_first_node_in_group("parking_course"))) {
		close();
		course->start_level(p_index);
	}
}

void GameMenu::show_page_named(const String &p_name) {
	for (int i = 0; i < int(page_names.size()); i++) {
		if (page_names[i] == p_name) {
			_show_page(i);
		}
	}
}

void GameMenu::_note(VBoxContainer *p_list, const String &p_text) {
	Label *label = memnew(Label);
	label->set_text(p_text);
	label->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	label->add_theme_color_override("font_color", MENU_DIM);
	label->add_theme_font_size_override("font_size", 14);
	p_list->add_child(label);
}

void GameMenu::_heading(VBoxContainer *p_list, const String &p_text) {
	if (p_list->get_child_count() > 0) {
		Control *gap = memnew(Control);
		gap->set_custom_minimum_size(Vector2(0, 8));
		p_list->add_child(gap);
	}
	Label *label = memnew(Label);
	label->set_text(p_text.to_upper());
	label->add_theme_font_size_override("font_size", 13);
	label->add_theme_color_override("font_color", MENU_ACCENT);
	p_list->add_child(label);
}

void GameMenu::_option(VBoxContainer *p_list, const String &p_label, const PackedStringArray &p_items, const String &p_key) {
	OptionButton *option = memnew(OptionButton);
	for (const String &item : p_items) {
		option->add_item(item);
	}
	option->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	option->set_clip_text(true); // long car / map names stay inside the panel
	option->set_custom_minimum_size(Vector2(200, 0));
	option->connect("item_selected", callable_mp(this, &GameMenu::_on_option).bind(p_key));
	make_row(p_list, p_label)->add_child(option);
	controls.insert(p_key, option);
}

void GameMenu::_toggle(VBoxContainer *p_list, const String &p_label, const String &p_key) {
	CheckButton *toggle = memnew(CheckButton);
	toggle->set_h_size_flags(Control::SIZE_EXPAND | Control::SIZE_SHRINK_END);
	toggle->connect("toggled", callable_mp(this, &GameMenu::_on_toggle).bind(p_key));
	make_row(p_list, p_label)->add_child(toggle);
	controls.insert(p_key, toggle);
}

void GameMenu::_slider(VBoxContainer *p_list, const String &p_label, double p_min, double p_max, double p_step, const String &p_key) {
	HBoxContainer *row = make_row(p_list, p_label);
	HSlider *slider = memnew(HSlider);
	slider->set_min(p_min);
	slider->set_max(p_max);
	slider->set_step(p_step);
	slider->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	slider->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
	slider->connect("value_changed", callable_mp(this, &GameMenu::_on_slider).bind(p_key));
	row->add_child(slider);
	Label *value = memnew(Label);
	value->set_custom_minimum_size(Vector2(64, 0));
	value->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	value->add_theme_color_override("font_color", MENU_ACCENT);
	row->add_child(value);
	controls.insert(p_key, slider);
	value_labels.insert(p_key, value);
}

// --- The radio's music ---------------------------------------------------------------------

CarRadio *GameMenu::_radio() const {
	return Object::cast_to<CarRadio>(get_tree()->get_first_node_in_group("car_radio"));
}

void GameMenu::_refresh_songs() {
	if (!song_list) {
		return;
	}
	for (int i = song_list->get_child_count() - 1; i >= 0; i--) {
		Node *child = song_list->get_child(i);
		song_list->remove_child(child);
		child->queue_free();
	}
	const PackedStringArray songs = music_library::list();
	CarRadio *radio = _radio();
	if (songs.is_empty()) {
		Label *empty = memnew(Label);
		empty->set_text(String::utf8("No songs yet: add MP3, Ogg or WAV files from your computer. The game keeps its own copy."));
		empty->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
		song_list->add_child(empty);
		return;
	}
	for (const String &song : songs) {
		HBoxContainer *row = memnew(HBoxContainer);
		Button *play = memnew(Button);
		play->set_text(String::utf8("▶"));
		play->set_tooltip_text("Play on the radio");
		play->connect("pressed", callable_mp(this, &GameMenu::_on_play_song).bind(song));
		row->add_child(play);
		Label *name = memnew(Label);
		const bool current = radio && radio->get_track() == song;
		name->set_text((current ? String::utf8("♪ ") : String("   ")) + music_library::title(song));
		name->set_h_size_flags(Control::SIZE_EXPAND_FILL);
		name->set_clip_text(true);
		if (current) {
			name->add_theme_color_override("font_color", Color(1, 0.75, 0.3));
		}
		row->add_child(name);
		if (music_library::is_builtin(song)) {
			song_list->add_child(row);
			continue; // comes with the game: nothing to remove
		}
		Button *remove = memnew(Button);
		remove->set_text(String::utf8("✕"));
		remove->set_tooltip_text("Remove from the game (your original file stays)");
		remove->connect("pressed", callable_mp(this, &GameMenu::_on_remove_song).bind(song));
		row->add_child(remove);
		song_list->add_child(row);
	}
}

void GameMenu::_on_add_music() {
	if (music_dialog) {
		music_dialog->popup_centered_ratio(0.7);
	}
}

void GameMenu::_on_music_chosen(const PackedStringArray &p_paths) {
	const int added = music_library::import(p_paths);
	music_status->set_text(added == 1 ? String("Added 1 song.") : vformat("Added %d songs.", added));
	if (CarRadio *radio = _radio()) {
		radio->reload_library();
	}
	_refresh_songs();
}

void GameMenu::_on_open_music_folder() {
	OS::get_singleton()->shell_open(music_library::folder_on_disk());
}

void GameMenu::_on_play_song(const String &p_name) {
	if (CarRadio *radio = _radio()) {
		if (!radio->get_power()) {
			radio->set_power(true);
		}
		radio->play_track(p_name);
		set_toggle_radio_on();
	}
	_refresh_songs();
}

void GameMenu::_on_remove_song(const String &p_name) {
	if (music_library::remove(p_name)) {
		music_status->set_text(String::utf8("Removed ") + music_library::title(p_name) + ".");
	}
	if (CarRadio *radio = _radio()) {
		radio->reload_library();
	}
	_refresh_songs();
}

void GameMenu::set_toggle_radio_on() {
	refreshing = true;
	if (CheckButton *toggle = Object::cast_to<CheckButton>(controls.has("radio_power") ? controls["radio_power"] : nullptr)) {
		toggle->set_pressed(true);
	}
	refreshing = false;
}

// --- Syncing and applying ----------------------------------------------------------------

void GameMenu::_refresh() {
	if (ParkingCourse *course = Object::cast_to<ParkingCourse>(get_tree()->get_first_node_in_group("parking_course"))) {
		for (int i = 0; i < int(parking_stars.size()); i++) {
			const int stars = course->get_best_stars(i);
			String text;
			for (int k = 0; k < 3; k++) {
				text += k < stars ? String::utf8("★") : String::utf8("☆");
			}
			parking_stars[i]->set_text(text);
		}
	}
	refreshing = true;
	CarController *car = car_ref.get();
	FPVCamera *camera = fpv_camera_ref.get();
	auto set_option = [this](const String &p_key, int p_index) {
		Object::cast_to<OptionButton>(controls[p_key])->select(p_index);
	};
	auto set_toggle = [this](const String &p_key, bool p_on) {
		Object::cast_to<CheckButton>(controls[p_key])->set_pressed_no_signal(p_on);
	};
	auto set_slider = [this](const String &p_key, double p_value, const String &p_text) {
		Object::cast_to<HSlider>(controls[p_key])->set_value_no_signal(p_value);
		value_labels[p_key]->set_text(p_text);
	};

	if (car) {
		set_option("drive_mode", car->get_drive_mode());
		set_toggle("abs", car->get_abs_enabled());
		set_toggle("traction_control", car->get_tc_enabled());
		set_toggle("stability_control", car->get_esc_enabled());
		set_option("gearbox", car->get_gearbox_mode());
		if (OptionButton *gearbox = Object::cast_to<OptionButton>(controls.has("gearbox") ? controls["gearbox"] : nullptr)) {
			// This car was only ever built with its automatic: Q / E work its selector.
			gearbox->set_disabled(car->get_automatic_only() || car->get_manual_only());
			gearbox->set_tooltip_text(car->get_automatic_only() ? String::utf8("This car only came with an automatic — Q / E move its selector")
							: (car->get_manual_only() ? String::utf8("This car only came with a manual gearbox") : String()));
		}
		set_toggle("auto_clutch", car->get_auto_clutch());
		set_option("battery", int(settings::load("driving", "battery", 0)));
		set_option("fuel", int(settings::load("driving", "fuel", 0)));
		set_option("load", car->get_load());
		set_toggle("damage", car->get_damage_enabled());
		set_option("device", car->get_input_device());
		set_toggle("pedals_inverted", car->get_input().wheel_pedals_inverted);
		set_toggle("ffb_inverted", car->get_input().get_force_feedback().inverted);
		set_slider("ffb_strength", car->get_ffb_strength() * 100.0, vformat("%d%%", int(Math::round(car->get_ffb_strength() * 100.0))));
	}
	if (camera) {
		set_slider("fov", camera->get_base_fov(), vformat(String::utf8("%d°"), int(camera->get_base_fov())));
		set_slider("head_movement", camera->get_head_movement() * 100.0, vformat("%d%%", int(Math::round(camera->get_head_movement() * 100.0))));
		set_slider("camera_shake", camera->get_camera_shake() * 100.0, vformat("%d%%", int(Math::round(camera->get_camera_shake() * 100.0))));
		set_toggle("look_to_apex", camera->get_look_to_apex() > 0.0);
	}
	for (const char *bus : { "Master", "Engine", "Effects", "Music" }) {
		const double volume = audio_buses::get_volume(bus) * 100.0;
		set_slider(String("volume_") + String(bus).to_lower(), volume, vformat("%d%%", int(Math::round(volume))));
	}
	if (Garage *garage = garage_ref.get()) {
		set_option("car", garage->get_selected());
	}
	if (!maps.is_empty()) {
		set_option("map", Math::max(0, int(maps.find(get_tree()->get_current_scene() ? get_tree()->get_current_scene()->get_scene_file_path() : String()))));
	}
	if (CarRadio *radio = _radio()) {
		set_toggle("radio_power", radio->get_power());
		if (HSlider *slider = Object::cast_to<HSlider>(controls.has("radio_volume") ? controls["radio_volume"] : nullptr)) {
			slider->set_value(Math::round(radio->get_volume() * 30.0));
		}
	}
	_refresh_songs();
	if (MiniMap *minimap = Object::cast_to<MiniMap>(get_tree()->get_first_node_in_group("minimap"))) {
		set_option("minimap", minimap->get_style());
	}
	if (Speedometer *speedometer = speedometer_ref.get()) {
		set_option("speedometer", speedometer->get_style());
		set_option("speed_unit", speedometer->get_mph() ? 1 : 0);
	}
	if (TimeOfDay *time_of_day = time_of_day_ref.get()) {
		set_option("time_of_day", time_of_day->get_time());
	}
	if (Weather *weather = Object::cast_to<Weather>(get_tree()->get_first_node_in_group("weather"))) {
		set_option("weather", weather->get_kind());
	}
	if (graphics_page) {
		graphics_page->refresh(); // F4 may have changed the mirrors
	}
	if (VirtualMirror *mirror = virtual_mirror_ref.get()) {
		set_toggle("virtual_mirror", mirror->is_visible());
	}
	if (Control *panel = info_panel_ref.get()) {
		set_toggle("info_panel", panel->is_visible());
	}
	if (Node3D *gizmos = gizmos_ref.get()) {
		set_toggle("gizmos", gizmos->is_visible());
	}
	refreshing = false;
}

void GameMenu::_on_option(int p_index, const String &p_key) {
	if (refreshing) {
		return;
	}
	CarController *car = car_ref.get();
	if (p_key == "map" && p_index < maps.size()) {
		// Another map: unpause and load it (the car choice and all settings carry over).
		LoadingScreen::change_scene(get_tree(), maps[p_index], p_index < map_names.size() ? map_names[p_index] : String("Loading"));
		return;
	}
	if (p_key == "car" && garage_ref.get()) {
		// The garage swaps the car and hands the new one to everyone (this menu too).
		garage_ref.get()->select(p_index);
		_refresh();
		return;
	}
	if (car && p_key == "drive_mode") {
		car->apply_drive_mode(CarController::DriveMode(p_index));
		car->save_settings();
		_refresh(); // the mode also changed the assists
	} else if (car && p_key == "gearbox") {
		car->set_gearbox_mode(Drivetrain::Mode(p_index));
		car->save_settings();
	} else if (car && p_key == "device") {
		car->set_input_device(CarInput::Device(p_index));
		car->save_settings();
	} else if (p_key == "battery") {
		settings::save("driving", "battery", p_index);
		if (car_ref.get()) {
			car_ref.get()->set_battery(CarController::BATTERY_CONDITIONS[Math::clamp(p_index, 0, 2)]);
		}
	} else if (p_key == "fuel") {
		settings::save("driving", "fuel", p_index);
		if (CarController *c = car_ref.get()) {
			c->set_fuel_litres(p_index == 0 ? c->get_tank_size() : (p_index == 1 ? c->get_tank_size() * 0.5 : 4.0));
		}
	} else if (car && p_key == "load") {
		car->set_load(p_index);
		car->save_settings();
	} else if (p_key == "weather") {
		if (Weather *weather = Object::cast_to<Weather>(get_tree()->get_first_node_in_group("weather"))) {
			weather->set_kind(Weather::Kind(p_index));
		}
	} else if (p_key == "minimap") {
		if (MiniMap *minimap = Object::cast_to<MiniMap>(get_tree()->get_first_node_in_group("minimap"))) {
			minimap->set_style(MiniMap::Style(p_index));
		}
	} else if (p_key == "speedometer" && speedometer_ref.get()) {
		speedometer_ref.get()->set_style(Speedometer::Style(p_index));
	} else if (p_key == "speed_unit" && speedometer_ref.get()) {
		speedometer_ref.get()->set_mph(p_index == 1);
	} else if (p_key == "time_of_day" && time_of_day_ref.get()) {
		time_of_day_ref.get()->set_time(TimeOfDay::Time(p_index));
	}
}

void GameMenu::_on_toggle(bool p_on, const String &p_key) {
	if (refreshing) {
		return;
	}
	CarController *car = car_ref.get();
	FPVCamera *camera = fpv_camera_ref.get();
	if (car && p_key == "abs") {
		car->set_abs_enabled(p_on);
	} else if (car && p_key == "traction_control") {
		car->set_tc_enabled(p_on);
	} else if (car && p_key == "stability_control") {
		car->set_esc_enabled(p_on);
	} else if (car && p_key == "auto_clutch") {
		car->set_auto_clutch(p_on);
	} else if (p_key == "radio_power") {
		if (CarRadio *radio = _radio()) {
			radio->set_power(p_on);
		}
	} else if (car && p_key == "pedals_inverted") {
		car->get_input().wheel_pedals_inverted = p_on;
	} else if (car && p_key == "damage") {
		car->set_damage_enabled(p_on);
	} else if (car && p_key == "ffb_inverted") {
		car->get_input().get_force_feedback().inverted = p_on;
	} else if (camera && p_key == "look_to_apex") {
		camera->set_look_to_apex(p_on ? 10.0 : 0.0);
		camera->save_settings();
	} else if (p_key == "virtual_mirror") {
		if (VirtualMirror *mirror = virtual_mirror_ref.get()) {
			mirror->call("_set_shown", p_on);
		}
		settings::save("hud", "virtual_mirror", p_on);
	} else if (p_key == "info_panel") {
		if (Control *panel = info_panel_ref.get()) {
			panel->set_visible(p_on);
		}
		settings::save("hud", "info_panel", p_on);
	} else if (p_key == "gizmos") {
		if (Node3D *gizmos = gizmos_ref.get()) {
			gizmos->set_visible(p_on);
		}
		settings::save("hud", "gizmos", p_on);
	}
	if (car) {
		car->save_settings();
	}
}

void GameMenu::_on_slider(double p_value, const String &p_key) {
	if (refreshing) {
		return;
	}
	if (p_key == "radio_volume") {
		if (CarRadio *radio = _radio()) {
			radio->set_volume(p_value / 30.0);
		}
		if (value_labels.has(p_key)) {
			value_labels[p_key]->set_text(String::num_int64(int(p_value)));
		}
		return;
	}
	if (p_key == "ffb_strength") {
		if (CarController *car = car_ref.get()) {
			car->set_ffb_strength(p_value / 100.0);
			car->save_settings();
		}
		value_labels[p_key]->set_text(vformat("%d%%", int(p_value)));
		return;
	}
	if (p_key.begins_with("volume_")) {
		const String bus = p_key.trim_prefix("volume_");
		audio_buses::set_volume(bus.capitalize(), p_value / 100.0);
		settings::save("audio", bus, p_value / 100.0);
		value_labels[p_key]->set_text(vformat("%d%%", int(p_value)));
		return;
	}
	FPVCamera *camera = fpv_camera_ref.get();
	if (!camera) {
		return;
	}
	if (p_key == "fov") {
		camera->set_base_fov(p_value);
		value_labels[p_key]->set_text(vformat(String::utf8("%d°"), int(p_value)));
	} else if (p_key == "head_movement") {
		camera->set_head_movement(p_value / 100.0);
		value_labels[p_key]->set_text(vformat("%d%%", int(p_value)));
	} else if (p_key == "camera_shake") {
		camera->set_camera_shake(p_value / 100.0);
		value_labels[p_key]->set_text(vformat("%d%%", int(p_value)));
	}
	camera->save_settings();
}

void GameMenu::_on_resume() {
	close();
}

void GameMenu::_on_reset() {
	if (CarController *car = car_ref.get()) {
		car->reset_upright();
	}
	close();
}

void GameMenu::_on_main_menu() {
	if (CarController *car = car_ref.get()) {
		car->save_condition();
	}
	LoadingScreen::change_scene(get_tree(), "res://scenes/main_menu.tscn", "Main menu");
}

void GameMenu::_on_quit() {
	get_tree()->quit();
}

void GameMenu::_bind_methods() {
	ClassDB::bind_method(D_METHOD("show_page", "index"), &GameMenu::_show_page);
	ClassDB::bind_method(D_METHOD("open"), &GameMenu::open);
	ClassDB::bind_method(D_METHOD("close"), &GameMenu::close);
	ClassDB::bind_method(D_METHOD("is_open"), &GameMenu::is_open);
	ClassDB::bind_method(D_METHOD("set_car", "car"), &GameMenu::set_car);
	ClassDB::bind_method(D_METHOD("apply_scenario", "index"), &GameMenu::_on_scenario);
	ClassDB::bind_method(D_METHOD("show_page_named", "name"), &GameMenu::show_page_named);
	ClassDB::bind_method(D_METHOD("get_car"), &GameMenu::get_car);
	ClassDB::bind_method(D_METHOD("set_fpv_camera", "camera"), &GameMenu::set_fpv_camera);
	ClassDB::bind_method(D_METHOD("get_fpv_camera"), &GameMenu::get_fpv_camera);
	ClassDB::bind_method(D_METHOD("set_info_panel", "panel"), &GameMenu::set_info_panel);
	ClassDB::bind_method(D_METHOD("get_info_panel"), &GameMenu::get_info_panel);
	ClassDB::bind_method(D_METHOD("set_gizmos", "gizmos"), &GameMenu::set_gizmos);
	ClassDB::bind_method(D_METHOD("get_gizmos"), &GameMenu::get_gizmos);
	ClassDB::bind_method(D_METHOD("set_virtual_mirror", "mirror"), &GameMenu::set_virtual_mirror);
	ClassDB::bind_method(D_METHOD("get_virtual_mirror"), &GameMenu::get_virtual_mirror);
	ClassDB::bind_method(D_METHOD("set_speedometer", "speedometer"), &GameMenu::set_speedometer);
	ClassDB::bind_method(D_METHOD("get_speedometer"), &GameMenu::get_speedometer);
	ClassDB::bind_method(D_METHOD("set_maps", "paths"), &GameMenu::set_maps);
	ClassDB::bind_method(D_METHOD("get_maps"), &GameMenu::get_maps);
	ClassDB::bind_method(D_METHOD("set_map_names", "names"), &GameMenu::set_map_names);
	ClassDB::bind_method(D_METHOD("get_map_names"), &GameMenu::get_map_names);
	ClassDB::bind_method(D_METHOD("set_garage", "garage"), &GameMenu::set_garage);
	ClassDB::bind_method(D_METHOD("get_garage"), &GameMenu::get_garage);
	ClassDB::bind_method(D_METHOD("set_time_of_day", "time_of_day"), &GameMenu::set_time_of_day);
	ClassDB::bind_method(D_METHOD("get_time_of_day"), &GameMenu::get_time_of_day);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "car", PROPERTY_HINT_NODE_TYPE, "CarController"), "set_car", "get_car");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "fpv_camera", PROPERTY_HINT_NODE_TYPE, "FPVCamera"), "set_fpv_camera", "get_fpv_camera");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "info_panel", PROPERTY_HINT_NODE_TYPE, "Control"), "set_info_panel", "get_info_panel");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "gizmos", PROPERTY_HINT_NODE_TYPE, "Node3D"), "set_gizmos", "get_gizmos");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "virtual_mirror", PROPERTY_HINT_NODE_TYPE, "VirtualMirror"), "set_virtual_mirror", "get_virtual_mirror");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "speedometer", PROPERTY_HINT_NODE_TYPE, "Speedometer"), "set_speedometer", "get_speedometer");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "time_of_day", PROPERTY_HINT_NODE_TYPE, "TimeOfDay"), "set_time_of_day", "get_time_of_day");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "garage", PROPERTY_HINT_NODE_TYPE, "Garage"), "set_garage", "get_garage");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "maps", PROPERTY_HINT_TYPE_STRING, "4/13:*.tscn"), "set_maps", "get_maps");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "map_names"), "set_map_names", "get_map_names");
}
