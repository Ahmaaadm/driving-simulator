# Driving Simulator

FPV driving simulator — Godot 4.7 + C++ (GDExtension).

## Layout

```
SConstruct          C++ build script (SCons)
src/                C++ source: vehicle/ (physics), camera/, cockpit/ (gauges, mirrors, ...), ui/, core/
godot-cpp/          Godot C++ bindings (git submodule)
game/               The Godot project — open game/project.godot in the editor
  bin/              Built C++ library (not committed)
  cars/             Car scenes: ae92.tscn (player car), box_car.tscn (simple test car)
  models/           Imported 3D models (see CREDITS.md for licences)
  scenes/           sandbox.tscn (test ground), later track01, main_menu
  materials/        Shaders and materials
docs/               Design doc
devlog.md           One line per day
```

## Build

First time after cloning:

```sh
git submodule update --init
python3 -m venv .venv && .venv/bin/pip install scons
```

Build the C++ code (repeat after every C++ change):

```sh
.venv/bin/scons -j$(nproc)
```

Then open the project: `godot -e --path game`, or run it directly with `godot --path game`.

## Sandbox controls

The game starts in the **cockpit (FPV) view**; **V** switches to the chase camera and back.

| Keys | Action |
|---|---|
| **W / S** | Throttle / brake (hold S when stopped to reverse) |
| **A / D** | Steer |
| **Space** | Handbrake |
| **R / T** | Reset upright / back to start |
| **Click**, mouse | Mouse look (both views); **Esc** releases the mouse. While driving, the view recentres after 1.5 s |
| **C / Z / X** | Look back / left / right (cockpit) |
| **PgUp / PgDn**, **Home / End** | Seat up / down, forward / back (saved per car) |
| **- / =** | Field of view 40–100° (saved) |
| **1 / 2 / 3** | ABS / traction control / stability control |
| **F4** | Mirror quality Off / Low / High (saved) |
| **M** | On-screen rear-view mirror (saved) |
| **K** | Hide the in-game steering wheel, for players with a real wheel (saved) |
| **F2** | Debug fly camera (right mouse to look, WASD, Q/E, Shift) |
| **F3** | 3D debug gizmos |

Gamepad: RT/LT throttle/brake, left stick steer, A handbrake, Y reset, right-stick click change view, left-stick click look back.

Settings are saved to `user://settings.cfg` (on Linux: `~/.local/share/godot/app_userdata/Driving Simulator/`).

FPV camera tuning (select `FPVCamera` in the Inspector): `head_movement` and `camera_shake` (0–1, default 0.5), `horizon_level`, `look_to_apex`, `speed_fov_boost`.

**F3** toggles the 3D debug gizmos:

| Gizmo | Meaning |
|---|---|
| Vertical line on each tyre | Load on that wheel; green = gripping, red = sliding |
| Blue → orange line, mount to wheel | Suspension spring; orange = compressed |
| White / yellow lines at each tyre | Where the wheel points / where it actually travels — the gap is the slip angle |
| Green / red arrows | Drive force / brake force on that wheel; magenta = stability control braking it |
| White cross, blue line, orange arrow | Centre of mass, velocity, acceleration (g-force) |
| Cyan / red trails | Path driven / skid marks (fade after 30 s) |

The g-meter (bottom-left) plots acceleration: up = accelerating, down = braking, left/right = turning.

Live tuning: run from the editor (F5), open the **Remote** tab in the Scene panel, select `BoxCar` and change values in the Inspector (Suspension, Tyres, ...). Copy good values into `src/vehicle/car_controller.h` — runtime changes are lost when the game stops.

**V** toggles the fly camera: hold **right mouse** to look · **WASD** move · **Q/E** down/up · **Shift** fast · **mouse wheel** speed.

## Using a ready-made car model

`cars/ae92.tscn` is a worked example (a Sketchfab model, CC-BY — see `CREDITS.md`).

All car logic lives in C++ nodes, so a downloaded model (e.g. `.glb` from Sketchfab, check the
licence allows games) only needs these nodes added. Cockpit components find their car
automatically (they look up the tree for the nearest `CarController`), so they need no wiring.

1. **Import** the model into `game/models/`. Check the scale (1 unit = 1 m, a family car is ~4.4 m long).
   Godot's `VehicleBody3D` drives along **+Z**, so the model's front must face +Z (rotate it 180° if not).
2. **Car scene**: a `CarController` root (copy the settings from `cars/ae92.tscn`), the model as a
   child, simple `CollisionShape3D` boxes, and four `VehicleWheel3D` above the wheel hubs
   (`use_as_steering` on the front, `use_as_traction` on the driven wheels). Give each a `WheelMeshes`
   child with `model` and `hub` (the wheel centre): it moves the model's tyre and rim onto the physics wheel.
3. **Driver's eyes**: a `Marker3D` named `DriverHead` at eye height in the driver's seat.
   Axes are in **car space**: +X left, +Y up, +Z forward — whatever rotations the model's import added.
4. **Cockpit**: right-click the model → *Editable Children*, then add as a child of each part:

   | Component | Child of | Set |
   |---|---|---|
   | `SteeringWheelRotator` | the steering wheel (origin at its centre) | `axis` along the column toward the driver, `lock_degrees` |
   | `GaugeNeedle` | each needle (origin at the gauge centre) | `source` (speed / RPM), `min/max_value`, `max_angle` to match the printed dial, `axis` out of the dial |
   | `WarningLight` | each warning-light mesh or Label3D | `kind`, `color` |
   | `CarMirror` | each mirror glass mesh | `fov` — it measures the glass, draws the image on a copy of it (exact fit) and aims itself at the `DriverHead` |
   | `DashDisplay` | anywhere (it is a Label3D) | — |
   | `GearLever` | anywhere in the car | `parts` (lever meshes), `pivot`, `pattern` like `1,3,5/2,4,R`, `split_height` if the mesh includes the boot |

5. **Level**: point `FPVCamera.car` / `head`, `ChaseCamera.target` and the HUD nodes at the new car.
