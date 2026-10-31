# Driving Simulator

FPV driving simulator — Godot 4.7 + C++ (GDExtension).

## Layout

```
SConstruct          C++ build script (SCons)
src/                C++ source (one folder per system: camera/, vehicle/, input/, ...)
godot-cpp/          Godot C++ bindings (git submodule)
game/               The Godot project — open game/project.godot in the editor
  bin/              Built C++ library (not committed)
  cars/             Car prefabs (box_car.tscn)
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

Driving: **W/S** throttle/brake (hold S when stopped to reverse) · **A/D** steer · **Space** handbrake · **R** reset upright · **T** back to start.
Gamepad: RT/LT throttle/brake, left stick steer, A handbrake, Y reset.

Mouse look (chase camera): **click** in the game to capture the mouse and move it to orbit around the car; **Esc** releases it. While driving, the view swings back behind the car after 1.5 s without mouse movement.

Assists: **1** ABS · **2** traction control · **3** stability control (ESC). **F3** toggles the 3D debug gizmos:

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
