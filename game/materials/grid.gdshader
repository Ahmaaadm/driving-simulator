// World-space prototype grid: thin lines every metre, bold lines every 10 m.
// Lines are drawn in world space, so they line up across every object that uses it.
shader_type spatial;

uniform vec3 base_color : source_color = vec3(0.30, 0.32, 0.34);
uniform vec3 minor_line_color : source_color = vec3(0.55, 0.57, 0.60);
uniform vec3 major_line_color : source_color = vec3(0.95, 0.70, 0.20);
uniform float cell_size = 1.0;       // metres between thin lines
uniform float major_every = 10.0;    // thin cells per bold line
uniform float line_width_px = 1.5;   // line thickness on screen

varying vec3 world_pos;

void vertex() {
	world_pos = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
}

// 1.0 on a grid line, 0.0 between lines; anti-aliased with screen-space derivatives.
float grid_lines(vec2 p, float size) {
	vec2 coord = p / size;
	vec2 width = fwidth(coord);
	vec2 dist = abs(fract(coord - 0.5) - 0.5) / width;
	float line = 1.0 - clamp(min(dist.x, dist.y) - line_width_px * 0.5 + 0.5, 0.0, 1.0);
	// Fade lines out where they get denser than a few pixels apart (avoids moiré far away).
	float fade = 1.0 - smoothstep(0.15, 0.5, max(width.x, width.y));
	return line * fade;
}

void fragment() {
	vec2 p = world_pos.xz;
	float minor = grid_lines(p, cell_size);
	float major = grid_lines(p, cell_size * major_every);

	vec3 color = mix(base_color, minor_line_color, minor);
	ALBEDO = mix(color, major_line_color, major);
	ROUGHNESS = 0.9;
}
