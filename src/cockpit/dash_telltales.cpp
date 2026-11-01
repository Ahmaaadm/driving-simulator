#include "cockpit/dash_telltales.h"

#include <utility>
#include <vector>

#include <godot_cpp/classes/font.hpp>
#include <godot_cpp/classes/label3d.hpp>
#include <godot_cpp/classes/theme_db.hpp>

#include "cockpit/warning_light.h"

using namespace godot;

namespace {
struct Lamp {
	const char *name;
	WarningLight::Kind kind;
	const char *text;
	Color color;
};
const Color RED(1.0, 0.15, 0.1);
const Color AMBER(1.0, 0.62, 0.05);
const Color GREEN(0.2, 1.0, 0.3);
const Color BLUE(0.25, 0.5, 1.0);
const Lamp LAMPS[] = {
	{ "check", WarningLight::KIND_CHECK_ENGINE, "CHECK", AMBER },
	{ "charge", WarningLight::KIND_CHARGE, "CHG", RED },
	{ "oil", WarningLight::KIND_OIL, "OIL", RED },
	{ "brake", WarningLight::KIND_HANDBRAKE, "BRAKE", RED },
	{ "abs", WarningLight::KIND_ABS, "ABS", AMBER },
	{ "tc", WarningLight::KIND_TRACTION_CONTROL, "TC", AMBER },
	{ "esc", WarningLight::KIND_STABILITY_CONTROL, "ESC", AMBER },
	{ "headlights", WarningLight::KIND_HEADLIGHTS, "LIGHT", GREEN },
	{ "high_beam", WarningLight::KIND_HIGH_BEAM, "HI", BLUE },
	{ "left", WarningLight::KIND_INDICATOR_LEFT, "\xE2\x97\x80", GREEN },
	{ "right", WarningLight::KIND_INDICATOR_RIGHT, "\xE2\x96\xB6", GREEN },
};
constexpr int FONT_SIZE = 64;
constexpr double CAP_HEIGHT = 0.72; // of the font size
} // namespace

void DashTelltales::_ready() {
	// Face the driver: +Z along `normal`, text running to the driver's right.
	const Vector3 z = normal.normalized();
	const Vector3 up_hint = Math::abs(z.y) > 0.9 ? Vector3(0, 0, 1) : Vector3(0, 1, 0);
	const Vector3 x = up_hint.cross(z).normalized();
	const Vector3 y = z.cross(x);
	const Basis basis(x, y, z);

	const Ref<Font> font = ThemeDB::get_singleton()->get_fallback_font();
	const double pixel_size = text_height / (FONT_SIZE * CAP_HEIGHT);
	std::vector<std::pair<Label3D *, double>> row; // label, width (m)
	double total = 0.0;
	for (const String &name : lamps) {
		const Lamp *lamp = nullptr;
		for (const Lamp &candidate : LAMPS) {
			if (name == candidate.name) {
				lamp = &candidate;
			}
		}
		if (!lamp) {
			WARN_PRINT("DashTelltales: unknown lamp " + name);
			continue;
		}
		Label3D *label = memnew(Label3D);
		const String text = String::utf8(lamp->text);
		label->set_text(text);
		label->set_font_size(FONT_SIZE);
		label->set_outline_size(0);
		label->set_pixel_size(pixel_size);
		label->set_draw_flag(Label3D::FLAG_SHADED, false);
		label->set_draw_flag(Label3D::FLAG_DOUBLE_SIDED, false);
		label->set_modulate(Color(0.04, 0.04, 0.045));
		label->set_physics_interpolation_mode(PHYSICS_INTERPOLATION_MODE_OFF);
		add_child(label);
		WarningLight *light = memnew(WarningLight);
		light->set_kind(lamp->kind);
		light->set_color(lamp->color);
		label->add_child(light);
		const double width = (font.is_valid() ? font->get_string_size(text, HORIZONTAL_ALIGNMENT_LEFT, -1, FONT_SIZE).x : text.length() * FONT_SIZE * 0.6) * pixel_size;
		row.push_back({ label, width });
		total += width;
	}
	total += gap * Math::max(0, int(row.size()) - 1);

	// Lay them out centred on this node, a hair in front of the cluster face.
	double along = -total * 0.5;
	for (const std::pair<Label3D *, double> &entry : row) {
		const Vector3 centre = x * (along + entry.second * 0.5) + z * 0.0015;
		entry.first->set_transform(Transform3D(basis, centre));
		along += entry.second + gap;
	}
}

void DashTelltales::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_lamps", "lamps"), &DashTelltales::set_lamps);
	ClassDB::bind_method(D_METHOD("get_lamps"), &DashTelltales::get_lamps);
	ClassDB::bind_method(D_METHOD("set_normal", "normal"), &DashTelltales::set_normal);
	ClassDB::bind_method(D_METHOD("get_normal"), &DashTelltales::get_normal);
	ClassDB::bind_method(D_METHOD("set_text_height", "height"), &DashTelltales::set_text_height);
	ClassDB::bind_method(D_METHOD("get_text_height"), &DashTelltales::get_text_height);
	ClassDB::bind_method(D_METHOD("set_gap", "gap"), &DashTelltales::set_gap);
	ClassDB::bind_method(D_METHOD("get_gap"), &DashTelltales::get_gap);

	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "lamps"), "set_lamps", "get_lamps");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "normal"), "set_normal", "get_normal");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "text_height", PROPERTY_HINT_RANGE, "0.001,0.03,0.0005,suffix:m"), "set_text_height", "get_text_height");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "gap", PROPERTY_HINT_RANGE, "0,0.05,0.0005,suffix:m"), "set_gap", "get_gap");
}
