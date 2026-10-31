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

**V** toggles the fly camera: hold **right mouse** to look · **WASD** move · **Q/E** down/up · **Shift** fast · **mouse wheel** speed.
