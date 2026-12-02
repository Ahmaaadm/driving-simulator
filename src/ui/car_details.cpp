#include "ui/car_details.h"
#include "ui/menu_style.h"

#include <godot_cpp/classes/text_server.hpp>

#include <godot_cpp/classes/center_container.hpp>
#include <godot_cpp/classes/color_rect.hpp>
#include <godot_cpp/classes/h_box_container.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/margin_container.hpp>
#include <godot_cpp/classes/panel_container.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/scroll_container.hpp>
#include <godot_cpp/classes/style_box_flat.hpp>
#include <godot_cpp/classes/vehicle_wheel3d.hpp>
#include <godot_cpp/classes/viewport.hpp>

#include "camera/fpv_camera.h"
#include "vehicle/car_controller.h"
#include "world/garage.h"

using namespace godot;

namespace {
const Color HEADING(1.0, 0.75, 0.3);
const Color DIM_TEXT(0.75, 0.8, 0.88);
const Color LIVE(0.55, 0.9, 1.0);

String wheel_name(CarController *p_car, int p_index) {
	const Vector3 mount = p_car->get_wheel(p_index)->get_position();
	return String(mount.z > 0.0 ? "front " : "rear ") + (mount.x > 0.0 ? "left" : "right");
}
} // namespace

void CarDetails::_ready() {
	set_process_mode(PROCESS_MODE_ALWAYS); // works while the game is paused
	set_layer(11);
	_build();
	root->set_visible(false);
}

void CarDetails::set_garage(Garage *p_garage) {
	garage_ref.set(p_garage);
}

CarController *CarDetails::_car() const {
	if (Garage *garage = garage_ref.get()) {
		if (CarController *car = garage->get_car()) {
			return car;
		}
	}
	FPVCamera *camera = is_inside_tree() ? Object::cast_to<FPVCamera>(get_tree()->get_first_node_in_group("fpv_camera")) : nullptr;
	return camera ? camera->get_car() : nullptr;
}

void CarDetails::_unhandled_input(const Ref<InputEvent> &p_event) {
	if (p_event->is_action_pressed("car_details") || (is_open() && p_event->is_action_pressed("pause_menu"))) {
		if (is_open()) {
			close();
		} else if (!get_tree()->is_paused()) { // not over the pause menu
			open();
		}
		get_viewport()->set_input_as_handled();
	}
}

bool CarDetails::is_open() const {
	return root && root->is_visible();
}

void CarDetails::open() {
	if (!_car()) {
		return;
	}
	_refresh_sliders();
	root->set_visible(true);
	get_tree()->set_pause(true);
	Input::get_singleton()->set_mouse_mode(Input::MOUSE_MODE_VISIBLE);
}

void CarDetails::close() {
	root->set_visible(false);
	get_tree()->set_pause(false);
	if (CarController *car = _car()) {
		car->save_condition();
	}
}

void CarDetails::_process(double p_delta) {
	if (!is_open()) {
		return;
	}
	CarController *car = _car();
	if (!car) {
		close();
		return;
	}
	refresh_timer -= p_delta;
	if (refresh_timer > 0.0) {
		return;
	}
	refresh_timer = 0.2;
	for (const Readout &readout : readouts) {
		readout.label->set_text(readout.text(car));
	}
	for (const Slider &slider : sliders) {
		slider.value->set_text(slider.text(car, slider.slider->get_value()));
	}
}

void CarDetails::_refresh_sliders() {
	CarController *car = _car();
	if (!car) {
		return;
	}
	refreshing = true;
	for (Slider &slider : sliders) {
		slider.slider->set_value(slider.get(car));
		slider.value->set_text(slider.text(car, slider.slider->get_value()));
	}
	refreshing = false;

	// What the car is.
	String name = car->get_name();
	if (Garage *garage = garage_ref.get()) {
		const PackedStringArray names = garage->get_car_names();
		if (garage->get_selected() >= 0 && garage->get_selected() < names.size()) {
			name = names[garage->get_selected()];
		}
	}
	title->set_text(name);
	const PackedVector2Array curve = car->get_torque_curve();
	double peak_torque = 0.0, peak_power = 0.0, torque_rpm = 0.0, power_rpm = 0.0;
	for (int rpm = 500; rpm <= int(car->get_redline_rpm()); rpm += 50) {
		double torque = 0.0;
		for (int i = 1; i < curve.size(); i++) {
			if (rpm <= curve[i].x || i == curve.size() - 1) {
				const double t = Math::clamp((rpm - curve[i - 1].x) / Math::max(1.0f, curve[i].x - curve[i - 1].x), 0.0f, 1.0f);
				torque = Math::lerp(double(curve[i - 1].y), double(curve[i].y), t);
				break;
			}
		}
		if (torque > peak_torque) {
			peak_torque = torque;
			torque_rpm = rpm;
		}
		const double power = torque * rpm * Math::TAU / 60.0 / 1000.0;
		if (power > peak_power) {
			peak_power = power;
			power_rpm = rpm;
		}
	}
	int front_driven = 0, rear_driven = 0;
	for (int i = 0; i < car->get_wheel_count(); i++) {
		if (car->get_wheel(i)->is_used_as_traction()) {
			(car->get_wheel(i)->get_position().z > 0.0 ? front_driven : rear_driven)++;
		}
	}
	String drive = front_driven && rear_driven ? vformat("all-wheel drive (%d %% front)", int(Math::round(car->get_front_drive_share() * 100.0)))
											   : (front_driven ? String("front-wheel drive") : String("rear-wheel drive"));
	const char *gearbox_modes[] = { "automatic", "sequential manual", "H-pattern manual" };
	specs->set_text(vformat(String::utf8("%s engine · %d kW (%d hp) at %d rpm · %d N·m at %d rpm · redline %d\n%s · %d gears (%s now) · %d kg (%d kg with fuel and load) · %d L tank · %d km on the clock"),
			car->get_diesel() ? "Diesel" : "Petrol", int(peak_power), int(peak_power * 1.341), int(power_rpm), int(peak_torque), int(torque_rpm), int(car->get_redline_rpm()),
			drive, car->get_gear_ratios().size(), gearbox_modes[Math::clamp(int(car->get_gearbox_mode()), 0, 2)],
			int(car->get_mass() - car->get_load_mass()), int(car->get_mass()), int(car->get_tank_size()), int(car->get_odometer_km())));
}

void CarDetails::_on_slider(double p_value, int p_index) {
	if (refreshing) {
		return;
	}
	if (CarController *car = _car()) {
		Slider &slider = sliders[p_index];
		slider.set(car, p_value);
		slider.value->set_text(slider.text(car, p_value));
	}
}

void CarDetails::_on_button(int p_index) {
	if (CarController *car = _car()) {
		jobs[p_index](car);
		car->save_condition();
		_refresh_sliders();
	}
}

// --- Building -----------------------------------------------------------------------------

VBoxContainer *CarDetails::_section(VBoxContainer *p_column, const String &p_title) {
	PanelContainer *box = memnew(PanelContainer);
	Ref<StyleBoxFlat> style;
	style.instantiate();
	style->set_bg_color(Color(1, 1, 1, 0.035));
	style->set_corner_radius_all(8);
	style->set_content_margin_all(14);
	box->add_theme_stylebox_override("panel", style);
	p_column->add_child(box);
	VBoxContainer *list = memnew(VBoxContainer);
	list->add_theme_constant_override("separation", 4);
	box->add_child(list);
	Label *heading = memnew(Label);
	heading->set_text(p_title.to_upper());
	heading->add_theme_font_size_override("font_size", 13);
	heading->add_theme_color_override("font_color", MENU_ACCENT);
	list->add_child(heading);
	return list;
}

void CarDetails::_slider(VBoxContainer *p_list, const String &p_label, double p_min, double p_max, double p_step,
		std::function<double(CarController *)> p_get, std::function<void(CarController *, double)> p_set,
		std::function<String(CarController *, double)> p_text) {
	HBoxContainer *row = memnew(HBoxContainer);
	row->add_theme_constant_override("separation", 10);
	Label *label = memnew(Label);
	label->set_text(p_label);
	label->set_custom_minimum_size(Vector2(190, 0));
	label->add_theme_color_override("font_color", MENU_TEXT);
	row->add_child(label);
	HSlider *slider = memnew(HSlider);
	slider->set_min(p_min);
	slider->set_max(p_max);
	slider->set_step(p_step);
	slider->set_custom_minimum_size(Vector2(200, 0));
	slider->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	slider->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
	slider->connect("value_changed", callable_mp(this, &CarDetails::_on_slider).bind(int(sliders.size())));
	row->add_child(slider);
	Label *value = memnew(Label);
	value->set_custom_minimum_size(Vector2(210, 0));
	value->add_theme_color_override("font_color", MENU_ACCENT);
	row->add_child(value);
	p_list->add_child(row);
	sliders.push_back({ slider, value, p_get, p_set, p_text });
}

void CarDetails::_readout(VBoxContainer *p_list, std::function<String(CarController *)> p_text) {
	Label *label = memnew(Label);
	label->add_theme_color_override("font_color", LIVE);
	label->add_theme_font_size_override("font_size", 14);
	p_list->add_child(label);
	readouts.push_back({ label, p_text });
}

void CarDetails::_buttons(VBoxContainer *p_list, const std::vector<std::pair<String, std::function<void(CarController *)>>> &p_jobs) {
	HBoxContainer *row = memnew(HBoxContainer);
	row->add_theme_constant_override("separation", 8);
	for (const auto &job : p_jobs) {
		Button *button = memnew(Button);
		button->set_text(job.first);
		button->connect("pressed", callable_mp(this, &CarDetails::_on_button).bind(int(jobs.size())));
		jobs.push_back(job.second);
		row->add_child(button);
	}
	p_list->add_child(row);
}

void CarDetails::_build() {
	root = memnew(Control);
	root->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	root->set_theme(menu_theme());
	add_child(root);
	ColorRect *shade = memnew(ColorRect);
	shade->set_color(Color(0.01, 0.015, 0.025, 0.72));
	shade->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	root->add_child(shade);
	CenterContainer *centre = memnew(CenterContainer);
	centre->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	root->add_child(centre);
	PanelContainer *panel = memnew(PanelContainer);
	panel->add_theme_stylebox_override("panel", flat(Color(0.075, 0.082, 0.1, 0.98), 14));
	panel->set_custom_minimum_size(Vector2(1040, 640));
	centre->add_child(panel);
	HBoxContainer *split = memnew(HBoxContainer);
	split->add_theme_constant_override("separation", 0);
	panel->add_child(split);

	// Sidebar: the car's name, one button per page, Done.
	PanelContainer *sidebar = memnew(PanelContainer);
	Ref<StyleBoxFlat> side_style = flat(Color(0.05, 0.055, 0.07, 1.0), 14, 18);
	side_style->set_corner_radius(CORNER_TOP_RIGHT, 0);
	side_style->set_corner_radius(CORNER_BOTTOM_RIGHT, 0);
	sidebar->add_theme_stylebox_override("panel", side_style);
	sidebar->set_custom_minimum_size(Vector2(230, 0));
	split->add_child(sidebar);
	VBoxContainer *side = memnew(VBoxContainer);
	side->add_theme_constant_override("separation", 6);
	sidebar->add_child(side);
	Label *heading = memnew(Label);
	heading->set_text("CAR DETAILS");
	heading->add_theme_font_size_override("font_size", 24);
	heading->add_theme_color_override("font_color", MENU_ACCENT);
	side->add_child(heading);
	Label *hint = memnew(Label);
	hint->set_text("F7 or Esc to close");
	hint->add_theme_color_override("font_color", MENU_DIM);
	hint->add_theme_font_size_override("font_size", 13);
	side->add_child(hint);
	Control *gap = memnew(Control);
	gap->set_custom_minimum_size(Vector2(0, 14));
	side->add_child(gap);

	MarginContainer *content_margin = memnew(MarginContainer);
	content_margin->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	for (const char *margin_side : { "margin_left", "margin_right", "margin_top", "margin_bottom" }) {
		content_margin->add_theme_constant_override(margin_side, 26);
	}
	split->add_child(content_margin);
	VBoxContainer *content = memnew(VBoxContainer);
	content->add_theme_constant_override("separation", 12);
	content_margin->add_child(content);
	title = memnew(Label);
	title->add_theme_font_size_override("font_size", 24);
	content->add_child(title);
	page_title = memnew(Label);
	page_title->add_theme_font_size_override("font_size", 14);
	page_title->add_theme_color_override("font_color", MENU_ACCENT);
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
		list->add_theme_constant_override("separation", 12);
		scroll->add_child(list);
		const int index = int(pages.size());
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
		tab->connect("pressed", callable_mp(this, &CarDetails::_show_page).bind(index));
		side->add_child(tab);
		tabs.push_back(tab);
		return list;
	};

	// --- Overview: what the car is, and how it is right now.
	VBoxContainer *overview = add_page("Overview");
	VBoxContainer *about = _section(overview, "The car");
	specs = memnew(Label);
	specs->add_theme_color_override("font_color", MENU_TEXT);
	specs->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	about->add_child(specs);
	VBoxContainer *now = _section(overview, "Condition now");
	_readout(now, [](CarController *c) {
		return vformat(String::utf8("Oil  %.1f of %.1f L · %.1f bar · %d °C · %d km old"), c->get_oil_litres(), c->get_oil_capacity(), c->get_oil_pressure(), int(c->get_oil_temp()), int(c->get_oil_age_km()));
	});
	_readout(now, [](CarController *c) { return vformat(String::utf8("Coolant  %d %% · %d °C"), int(c->get_coolant_level() * 100.0), int(c->get_coolant_temp())); });
	_readout(now, [](CarController *c) { return vformat(String::utf8("Fuel  %.0f of %.0f L"), c->get_fuel_litres(), c->get_tank_size()); });
	_readout(now, [](CarController *c) { return vformat(String::utf8("Battery  %d %% · %.1f V · %.1f years old"), int(c->get_battery() * 100.0), c->get_battery_voltage(), c->get_battery_age()); });
	_readout(now, [](CarController *c) {
		double tread = 1.0;
		bool punctured = false;
		for (int i = 0; i < c->get_wheel_count(); i++) {
			tread = Math::min(tread, c->get_tyre_tread(i));
			punctured = punctured || c->is_tyre_punctured(i);
		}
		return vformat(String::utf8("Tyres  %.1f bar set · worst tread %d %%%s"), c->get_tyre_pressure_setting(), int(tread * 100.0), punctured ? String::utf8(" · PUNCTURE") : String());
	});
	_readout(now, [](CarController *c) { return vformat(String::utf8("Engine wear %d %% · clutch wear %d %%"), int(c->get_engine_damage() * 100.0), int(c->get_clutch_wear() * 100.0)); });
	_buttons(now, { { "Service everything", [](CarController *c) {
						 c->repair();
						 c->set_engine_damage(0.0);
						 c->set_clutch_wear(0.0);
						 c->set_oil_litres(c->get_oil_capacity());
						 c->set_oil_age_km(0.0);
						 c->set_fuel_litres(c->get_tank_size());
						 c->set_battery(1.0);
						 c->replace_tyres();
					 } } });

	// --- Engine oil.
	VBoxContainer *oil = _section(add_page("Engine oil"), "Level and age");
	_slider(oil, "Level", 0.0, 1.3, 0.01,
			[](CarController *c) { return c->get_oil_level(); },
			[](CarController *c, double v) { c->set_oil_litres(v * c->get_oil_capacity()); },
			[](CarController *c, double v) { return vformat(String::utf8("%.1f of %.1f L%s"), v * c->get_oil_capacity(), c->get_oil_capacity(), v > 1.05 ? " (overfilled)" : (v < 0.7 ? " (low!)" : "")); });
	_slider(oil, "Since the oil change", 0.0, 30000.0, 500.0,
			[](CarController *c) { return c->get_oil_age_km(); },
			[](CarController *c, double v) { c->set_oil_age_km(v); },
			[](CarController *, double v) { return vformat("%d km%s", int(v), v > 15000.0 ? " (worn out)" : ""); });
	_readout(oil, [](CarController *c) {
		return vformat(String::utf8("Pressure %.1f bar · %d °C · %.1f× as thick as hot oil%s"), c->get_oil_pressure(), int(c->get_oil_temp()), c->get_oil_viscosity(), c->is_oil_leaking() ? String::utf8(" · LEAKING (sump damaged)") : String());
	});
	_buttons(oil, { { "Top up to max", [](CarController *c) { c->set_oil_litres(c->get_oil_capacity()); } },
						  { String::utf8("Oil change (fresh oil)"), [](CarController *c) { c->set_oil_litres(c->get_oil_capacity()); c->set_oil_age_km(0.0); } },
						  { String::utf8("Fix the sump"), [](CarController *c) { c->set_oil_leak(0.0); } } });

	// --- Cooling.
	VBoxContainer *cooling = _section(add_page("Cooling"), "Coolant");
	_slider(cooling, "Coolant level", 0.0, 1.0, 0.01,
			[](CarController *c) { return c->get_coolant_level(); },
			[](CarController *c, double v) { c->set_coolant_level(v); },
			[](CarController *, double v) { return vformat("%d %%", int(v * 100.0)); });
	_readout(cooling, [](CarController *c) {
		return vformat(String::utf8("Coolant %d °C (gauge shows %d) · outside %d °C%s%s"), int(c->get_coolant_temp()), int(c->get_coolant_gauge_temp()), int(c->get_ambient_temp()),
				c->get_coolant_leak() > 0.0 ? String::utf8(" · LEAKING") : String(), c->is_coolant_boiling() ? String::utf8(" · BOILING OVER") : String());
	});
	_readout(cooling, [](CarController *c) {
		static const char *faults[3] = { "", " (stuck open)", " (stuck shut)" };
		return vformat(String::utf8("Thermostat %d %% open%s · pump flow %d %% · fan %s"), int(c->get_thermostat_opening() * 100.0), faults[Math::clamp(c->get_thermostat_fault(), 0, 2)],
				int(Math::min(1.0, c->get_coolant_circulation()) * 100.0), c->get_fan_fault() ? "BROKEN" : (c->is_fan_on() ? "on" : "off"));
	});
	_readout(cooling, [](CarController *c) {
		return vformat(String::utf8("Pressure %.2f bar · boils at %d °C%s"), c->get_coolant_pressure(), int(c->get_boiling_point()), c->get_cap_fault() ? String::utf8(" (cap not sealing)") : String());
	});
	_buttons(cooling, { { String::utf8("Refill, fix the radiator"), [](CarController *c) { c->set_coolant_level(1.0); c->fix_radiator(); } },
							  { String::utf8("New thermostat, fan and cap"), [](CarController *c) { c->set_thermostat_fault(0); c->set_fan_fault(false); c->set_cap_fault(false); } } });

	// --- Fuel.
	VBoxContainer *energy = add_page(String::utf8("Fuel & battery"));
	VBoxContainer *fuel = _section(energy, "Fuel");
	_slider(fuel, "In the tank", 0.0, 1.0, 0.01,
			[](CarController *c) { return c->get_fuel_litres() / Math::max(c->get_tank_size(), 1.0); },
			[](CarController *c, double v) { c->set_fuel_litres(v * c->get_tank_size()); },
			[](CarController *c, double v) { return vformat("%.0f of %.0f L", v * c->get_tank_size(), c->get_tank_size()); });
	_readout(fuel, [](CarController *c) { return vformat(String::utf8("Gauge shows %d %% · burning %.1f L/h"), int(c->get_fuel_gauge() * 100.0), c->get_fuel_rate() * 3600.0); });
	_buttons(fuel, { { "Fill up", [](CarController *c) { c->set_fuel_litres(c->get_tank_size()); } } });

	// --- Battery.
	VBoxContainer *battery = _section(energy, "Battery");
	_slider(battery, "Age", 0.0, 12.0, 0.5,
			[](CarController *c) { return c->get_battery_age(); },
			[](CarController *c, double v) { c->set_battery_age(v); },
			[](CarController *c, double v) { return vformat("%.1f years (%d %% health)", v, int(Math::clamp(1.0 - v / 12.0, 0.1, 1.0) * 100.0)); });
	_slider(battery, "Charge", 0.0, 1.0, 0.01,
			[](CarController *c) { return c->get_battery(); },
			[](CarController *c, double v) { c->set_battery(v); },
			[](CarController *, double v) { return vformat("%d %%", int(v * 100.0)); });
	_readout(battery, [](CarController *c) { return vformat("%.1f V%s", c->get_battery_voltage(), c->is_engine_running() ? " (charging)" : ""); });
	_buttons(battery, { { "Charge it", [](CarController *c) { c->set_battery(1.0); } },
							  { "New battery", [](CarController *c) { c->set_battery(1.0); c->set_battery_age(0.0); } } });

	// --- Tyres.
	VBoxContainer *tyres = _section(add_page("Tyres"), "Pressure and tread");
	_slider(tyres, "Pressure (cold)", 1.0, 7.0, 0.1,
			[](CarController *c) { return c->get_tyre_pressure_setting(); },
			[](CarController *c, double v) { c->set_tyre_pressure_setting(v); },
			[](CarController *, double v) { return vformat("%.1f bar", v); });
	for (int i = 0; i < 4; i++) {
		_slider(tyres, String("Tread ") + String::num_int64(i + 1), 0.0, 1.0, 0.01,
				[i](CarController *c) { return i < c->get_wheel_count() ? c->get_tyre_tread(i) : 0.0; },
				[i](CarController *c, double v) { if (i < c->get_wheel_count()) { c->set_tyre_tread(i, v); } },
				[i](CarController *c, double v) { return i < c->get_wheel_count() ? vformat("%s %d %%", wheel_name(c, i), int(v * 100.0)) : String(); });
	}
	_readout(tyres, [](CarController *c) {
		String text;
		for (int i = 0; i < c->get_wheel_count(); i++) {
			text += vformat(String::utf8("%s%s %.1f bar %d °C%s"), i % 2 ? String::utf8("  ·  ") : String(), wheel_name(c, i), c->get_tyre_pressure(i), int(c->get_tyre_temp(i)), c->is_tyre_punctured(i) ? " PUNCTURED" : "");
			if (i == 1) {
				text += "\n";
			}
		}
		return text;
	});
	_buttons(tyres, { { "Pump them up", [](CarController *c) { c->inflate_tyres(); } },
							{ "New tyres", [](CarController *c) { c->replace_tyres(); } } });

	// --- Wear and the load.
	VBoxContainer *wear = _section(add_page(String::utf8("Wear & load")), "Engine, clutch, load");
	_slider(wear, "Engine wear", 0.0, 0.95, 0.01,
			[](CarController *c) { return c->get_engine_damage(); },
			[](CarController *c, double v) { c->set_engine_damage(v); },
			[](CarController *, double v) { return vformat("%d %%%s", int(v * 100.0), v > 0.3 ? " (knocking)" : ""); });
	_slider(wear, "Clutch wear", 0.0, 1.0, 0.01,
			[](CarController *c) { return c->get_clutch_wear(); },
			[](CarController *c, double v) { c->set_clutch_wear(v); },
			[](CarController *, double v) { return vformat("%d %%%s", int(v * 100.0), v > 0.5 ? " (slips)" : ""); });
	_slider(wear, "Load", 0.0, 2.0, 1.0,
			[](CarController *c) { return double(c->get_load()); },
			[](CarController *c, double v) { c->set_load(int(v)); c->save_settings(); },
			[](CarController *c, double v) {
				const char *names[] = { "just the driver", "half full", "fully loaded" };
				return vformat("%s (+%d kg)", names[Math::clamp(int(v), 0, 2)], int(c->get_load_mass()));
			});
	_readout(wear, [](CarController *c) {
		return vformat(String::utf8("Clutch %d °C · brakes %d °C · %s"), int(c->get_clutch_temp()), int(c->get_brake_temp(0)),
				c->get_damage_enabled() ? String("mechanical damage on") : String("mechanical damage off"));
	});
	_buttons(wear, { { "Repair everything", [](CarController *c) { c->repair(); c->set_engine_damage(0.0); c->set_clutch_wear(0.0); } } });

	Control *spacer = memnew(Control);
	spacer->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	side->add_child(spacer);
	Button *done = memnew(Button);
	done->set_text("Done");
	done->add_theme_stylebox_override("normal", flat(Color(MENU_ACCENT, 0.85), 6, 8));
	done->add_theme_stylebox_override("hover", flat(MENU_ACCENT, 6, 8));
	done->add_theme_color_override("font_color", Color(0.05, 0.05, 0.06));
	done->add_theme_color_override("font_hover_color", Color(0, 0, 0));
	done->connect("pressed", callable_mp(this, &CarDetails::close));
	side->add_child(done);
	_show_page(0);
}

void CarDetails::_show_page(int p_index) {
	for (int i = 0; i < int(pages.size()); i++) {
		pages[i]->set_visible(i == p_index);
		tabs[i]->set_pressed_no_signal(i == p_index);
	}
	page_title->set_text(page_names[p_index].to_upper());
}

void CarDetails::_bind_methods() {
	ClassDB::bind_method(D_METHOD("open"), &CarDetails::open);
	ClassDB::bind_method(D_METHOD("show_page", "index"), &CarDetails::_show_page);
	ClassDB::bind_method(D_METHOD("close"), &CarDetails::close);
	ClassDB::bind_method(D_METHOD("is_open"), &CarDetails::is_open);
}
