# Devlog

One line per day: what I did, what broke.

- 2026-10-31 — Phase 1 setup: Godot 4.7 + C++ GDExtension (godot-cpp), git repo, Sandbox scene with grid floor, obstacles, ramp, speed bumps, C++ fly camera. Physics 100 Hz, Jolt, interpolation on.
- 2026-10-31 — Phase 2: C++ CarController (VehicleBody3D, RWD, power-limited drive, brake bias, handbrake, air drag + rolling resistance, speed-sensitive steering), box car prefab, chase camera, debug HUD, input actions. Test drive: 0–100 in 10.0 s, 100–0 in 38.5 m, ~200 km/h top. Gotcha: Godot's default linear damp (0.1) acted as huge drag — car now uses damp 0.
