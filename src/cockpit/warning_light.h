#pragma once

#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>

class CarController;

// Cockpit component: put it under a dashboard warning light — either a mesh (its material
// is swapped for a glowing one) or a Label3D (its colour changes). Like a real car, they are
// dark with the ignition off and all come on for a moment when it is switched on (bulb check). Assist lights (ABS/TC/ESC) blink
// while the assist is working and stay on when it is switched off.
class WarningLight : public godot::Node3D {
	GDCLASS(WarningLight, godot::Node3D)

public:
	enum Kind {
		KIND_HANDBRAKE,
		KIND_ABS,
		KIND_TRACTION_CONTROL,
		KIND_STABILITY_CONTROL,
		KIND_INDICATOR_LEFT,
		KIND_INDICATOR_RIGHT,
		KIND_HEADLIGHTS,
		KIND_HIGH_BEAM,
		KIND_CHARGE,
		KIND_OIL,
		KIND_CHECK_ENGINE,
		KIND_SEATBELT, // the first SEATBELT_SECONDS after the ignition comes on
	};

	void _ready() override;
	void _process(double p_delta) override;

	void set_kind(Kind p_value) { kind = p_value; }
	Kind get_kind() const { return kind; }
	void set_color(const godot::Color &p_value) { color = p_value; }
	godot::Color get_color() const { return color; }

protected:
	static void _bind_methods();

private:
	bool _is_lit() const;
	void _show(bool p_lit);
	void _setup();

	Kind kind = KIND_HANDBRAKE;
	godot::Color color = godot::Color(1.0, 0.65, 0.0);

	CarController *car = nullptr;
	godot::Node *target = nullptr;
	godot::Ref<godot::StandardMaterial3D> lit_material;
	godot::Ref<godot::StandardMaterial3D> dark_material;
	double time = 0.0;
	int shown = -1; // last state applied, -1 = none yet
	bool keep_texture = false; // lighting up the model's own textured lamp
};

VARIANT_ENUM_CAST(WarningLight::Kind);
