#pragma once

#include <vector>

#include <godot_cpp/classes/light3d.hpp>
#include <godot_cpp/classes/path3d.hpp>
#include <godot_cpp/classes/shader_material.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/variant/packed_float64_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>

// A road built along its curve (draw the curve in the editor; the road rebuilds as you edit).
// The road changes character along its length through `zones` ("distance:kind", e.g.
// "0:village", "650:country"), blending its cross-section over ZONE_BLEND m at each change:
//   country   7 m, gravel shoulders, grass verges, dashed centre line, reflector posts,
//             guard rails outside corners tighter than 120 m, chevron boards in tight bends.
//   highway   2+2 lanes (14 m) with paved shoulders, a double solid centre line, dashed lane
//             lines, continuous guard rails and street lamps.
//   village   a narrow 5.6 m street between kerbs and pavements, no markings, street lamps
//             and houses along both sides (their windows light up at night).
//   mountain  5.8 m, steep, rails outside most corners, chevron boards in the hairpins.
// Without zones the whole road is `width` / `shoulder` / `verge` country road.
// Corners bank by themselves (up to the zone's bank, more for tighter corners).
// Collision is one body per surface with "surface" / "grip" metadata the cars read:
// asphalt 1.0, concrete 0.9, gravel 0.65, grass 0.5.
// Street lamps and lit windows follow set_night() (TimeOfDay calls it on the "night_listeners"
// group). The curve's points are in this node's space; `closed` joins the end to the start.
class Road : public godot::Path3D {
	GDCLASS(Road, godot::Path3D)

public:
	enum Kind {
		KIND_COUNTRY,
		KIND_HIGHWAY,
		KIND_VILLAGE,
		KIND_MOUNTAIN,
		KIND_COUNT,
	};

	struct Sample {
		godot::Vector3 position; // road centre, local space
		godot::Vector3 forward;
		godot::Vector3 right;
		godot::Vector3 up; // banked
		double distance = 0.0; // m along the road
		double curvature = 0.0; // 1/m, + = turning left
		// Cross-section here (blended between zones).
		Kind kind = KIND_COUNTRY;
		double half = 3.5; // m of asphalt each side of the centre
		double shoulder = 1.0;
		double lift = 0.0; // kerb height of the shoulder above the asphalt
		double fall = -0.04; // how much lower the shoulder's outer edge is
		double verge = 3.0;
		double verge_drop = 0.6;
		double flat = 0.0; // extra m beside the road the terrain keeps level (village, highway)
		double outer() const { return half + shoulder + verge; }
		double paved() const { return half + shoulder; }
	};

	void _ready() override;
	void _enter_tree() override;

	void rebuild();
	const std::vector<Sample> &get_samples() const { return samples; }
	// Point p_e (0..7, left verge edge .. right verge edge) of a sample's cross-section:
	// (lateral m, + right; height m), in its banked frame (position + right * x + up * y).
	static godot::Vector2 section_point(const Sample &p_s, int p_e);
	// Where a car starts: on the right-hand lane at the beginning, facing along the road (global).
	godot::Transform3D get_start_transform() const;
	double get_length() const { return length; }
	// Widest cross-section anywhere: road surface (asphalt + shoulders), and with the verges.
	double get_paved_half_width() const;
	double get_half_width() const;
	// Street lamps on, windows lit.
	void set_night(bool p_night);
	// Rain: 0 dry .. 1 soaked (darker, glossy asphalt and markings). Weather calls this.
	void set_wetness(double p_value);

	void set_width(double p_value) { width = p_value; _queue_rebuild(); }
	double get_width() const { return width; }
	void set_shoulder(double p_value) { shoulder = p_value; _queue_rebuild(); }
	double get_shoulder() const { return shoulder; }
	void set_verge(double p_value) { verge = p_value; _queue_rebuild(); }
	double get_verge() const { return verge; }
	void set_step(double p_value) { step = godot::Math::max(0.5, p_value); _queue_rebuild(); }
	double get_step() const { return step; }
	void set_max_bank(double p_value) { max_bank = p_value; _queue_rebuild(); }
	double get_max_bank() const { return max_bank; }
	void set_rail_radius(double p_value) { rail_radius = p_value; _queue_rebuild(); }
	double get_rail_radius() const { return rail_radius; }
	void set_post_spacing(double p_value) { post_spacing = p_value; _queue_rebuild(); }
	double get_post_spacing() const { return post_spacing; }
	void set_closed(bool p_value) { closed = p_value; _queue_rebuild(); }
	bool get_closed() const { return closed; }
	void set_zones(const godot::PackedStringArray &p_value) { zones = p_value; _queue_rebuild(); }
	godot::PackedStringArray get_zones() const { return zones; }
	void set_seed(int p_value) { seed = p_value; _queue_rebuild(); }
	// (distance, half length) stretches kept clear of rails, posts, lamps and houses: where a
	// side road or a car park opens onto the road.
	void set_clear_spots(const godot::PackedVector2Array &p_value) { clear_spots = p_value; _queue_rebuild(); }
	godot::PackedVector2Array get_clear_spots() const { return clear_spots; }
	// Speed humps at these distances (village streets get them every 80 m anyway).
	void set_speed_bumps(const godot::PackedFloat64Array &p_value) { speed_bumps = p_value; _queue_rebuild(); }
	godot::PackedFloat64Array get_speed_bumps() const { return speed_bumps; }
	// The village this road's village zones belong to (signs, the mini map).
	void set_village_name(const godot::String &p_value) { village_name = p_value; _queue_rebuild(); }
	godot::String get_village_name() const { return village_name; }
	const std::vector<double> &get_bumps() const { return bump_list; }
	godot::PackedFloat64Array get_bump_distances() const;
	// The cross-section here (global): position, right, up, half, shoulder, lift, fall, verge,
	// verge_drop, kind. For tools and tests.
	godot::Dictionary get_section(double p_distance) const;
	int get_seed() const { return seed; }

protected:
	static void _bind_methods();

private:
	struct Zone {
		double from;
		Kind kind;
	};
	void _queue_rebuild();
	void _on_curve_changed();
	void _parse_zones();
	Kind _kind_at(double p_distance) const;
	void _sample();
	void _build_surfaces(godot::Node3D *p_root);
	void _build_rails(godot::Node3D *p_root);
	void _build_posts(godot::Node3D *p_root);
	void _build_chevrons(godot::Node3D *p_root);
	void _build_lamps(godot::Node3D *p_root);
	void _build_houses(godot::Node3D *p_root);
	void _build_bumps(godot::Node3D *p_root);
	void _build_traffic_lights(godot::Node3D *p_root);
	bool _cleared(double p_distance) const;
	Sample _sample_at(double p_distance) const;
	void _build_signs(godot::Node3D *p_root);
	int _index_at(double p_distance) const;
	godot::Ref<godot::StandardMaterial3D> _material(const godot::Color &p_base, const godot::Color &p_variation, double p_roughness, double p_uv_scale, int p_seed) const;

	double width = 7.0; // m of asphalt: two 3.5 m lanes (no zones)
	double shoulder = 1.0; // m of gravel each side
	double verge = 3.0; // m of grass sloping down each side
	double step = 2.0; // m between cross-sections
	double max_bank = 5.0; // degrees
	double rail_radius = 120.0; // m: corners tighter than this get guard rails outside
	double post_spacing = 50.0; // m between reflector posts
	bool closed = true;
	godot::PackedStringArray zones;
	int seed = 3;
	godot::PackedVector2Array clear_spots;
	godot::PackedFloat64Array speed_bumps;
	godot::String village_name = "Ain Zahra";
	std::vector<double> bump_list;

	std::vector<Zone> zone_list;
	std::vector<Sample> samples;
	double length = 0.0;
	bool rebuild_queued = false;

	bool night = false;
	std::vector<godot::ObjectID> lamp_lights;
	godot::Ref<godot::StandardMaterial3D> lamp_glass;
	godot::Ref<godot::ShaderMaterial> house_material;
	struct WetMaterial {
		godot::Ref<godot::StandardMaterial3D> material;
		godot::Ref<godot::ShaderMaterial> shader; // or a shader with a "wetness" uniform
		double roughness;
		double darken; // how much darker it gets soaked
		double gloss; // how far towards a mirror it goes soaked (0..1)
		godot::Color albedo;
	};
	std::vector<WetMaterial> wet_materials;
	godot::Ref<godot::Texture2D> paint_grain; // the asphalt's noise, for the worn paint
	double wetness = 0.0;
};

VARIANT_ENUM_CAST(Road::Kind);
