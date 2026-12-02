#pragma once

#include <vector>

#include <godot_cpp/classes/base_material3d.hpp>
#include <godot_cpp/classes/light3d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/variant/typed_array.hpp>

class CarController;

// Body component: one of the car's lights. Put it directly under the car at the bulb's
// position (car space: +X left, +Y up, +Z forward). It makes the model's lens meshes (`parts`)
// glow when lit, fading like a filament bulb, and can also cast real light: a spot along
// `direction` (headlights) or a small omni glow (brake, reverse, indicators).
//   Tail + brake: dim with the headlights on, bright when braking (one lens, two levels).
// With `glow_texture` only the light parts of the texture glow, like backlit gauge print.
// Several CarLights may share no part: put a lens in one of them only.
class CarLight : public godot::Node3D {
	GDCLASS(CarLight, godot::Node3D)

public:
	enum Kind {
		KIND_HEADLIGHT,
		KIND_HIGH_BEAM,
		KIND_TAIL_BRAKE,
		KIND_BRAKE,
		KIND_REVERSE,
		KIND_INDICATOR_LEFT,
		KIND_INDICATOR_RIGHT,
		KIND_DOME, // the interior light: on while the driver's door is open
	};
	enum Cast {
		CAST_NONE,
		CAST_SPOT,
		CAST_OMNI,
	};

	void _ready() override;
	void _process(double p_delta) override;

	void set_kind(Kind p_value) { kind = p_value; }
	Kind get_kind() const { return kind; }
	void set_parts(const godot::TypedArray<godot::NodePath> &p_value) { parts = p_value; }
	godot::TypedArray<godot::NodePath> get_parts() const { return parts; }
	void set_color(const godot::Color &p_value) { color = p_value; }
	godot::Color get_color() const { return color; }
	void set_glow(double p_value) { glow = p_value; }
	double get_glow() const { return glow; }
	void set_cast(Cast p_value) { cast = p_value; }
	Cast get_cast() const { return cast; }
	void set_direction(const godot::Vector3 &p_value) { direction = p_value; }
	godot::Vector3 get_direction() const { return direction; }
	void set_light_range(double p_value) { light_range = p_value; }
	double get_light_range() const { return light_range; }
	void set_light_energy(double p_value) { light_energy = p_value; }
	double get_light_energy() const { return light_energy; }
	void set_spot_angle(double p_value) { spot_angle = p_value; }
	double get_spot_angle() const { return spot_angle; }
	void set_glow_texture(bool p_value) { glow_texture = p_value; }
	bool get_glow_texture() const { return glow_texture; }
	void set_shadows(bool p_value) { shadows = p_value; }
	bool get_shadows() const { return shadows; }

	// 0..1: how bright this light should be now.
	double get_level() const;

protected:
	static void _bind_methods();

private:
	void _setup();

	Kind kind = KIND_HEADLIGHT;
	godot::TypedArray<godot::NodePath> parts;
	godot::Color color = godot::Color(1.0, 0.95, 0.85);
	double glow = 4.0; // emission energy of the lens when fully lit
	Cast cast = CAST_NONE;
	godot::Vector3 direction = godot::Vector3(0, -0.05, 1); // car space, for spots
	double light_range = 40.0;
	double light_energy = 3.0;
	double spot_angle = 28.0;
	bool shadows = false;
	bool glow_texture = false; // only the bright parts of the lens texture glow (backlit gauge print)

	CarController *car = nullptr;
	std::vector<godot::Ref<godot::BaseMaterial3D>> materials; // lit copies of the lens materials
	godot::Light3D *light = nullptr;
	double shown = -1.0; // smoothed level (-1 = not applied yet)
};

VARIANT_ENUM_CAST(CarLight::Kind);
VARIANT_ENUM_CAST(CarLight::Cast);
