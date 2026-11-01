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

## Sound

Car sound is made from **real recordings** (all CC0, see CREDITS.md), mixed in C++ every frame from the
physics (`src/audio/`, the `CarAudio` node in a car scene). Each car has a sound pack folder
(`game/audio/car/` for the AE92):

- **Engine:** seamless loops at a steady 858, 2600, 3000, 3500, 4000 and 4500 rpm, cut from a real interior
  rev sweep, each with an on-throttle and off-throttle version. The two loops nearest the engine's rpm play,
  pitched to match it exactly and crossfaded; the rev limiter and clutch judder act on them.
- **Key and starter:** key click (ignition on/off), then the real fuel pump, starter crank and catch.
- **Tyres:** a real tyre squeal loop, louder and higher the more the tyres slide. Road: real interior rolling noise.
- **Gearstick** clunks; **horn** (a real Toyota horn, looped while held), the **indicator relay** tick/tock,
  the **window motor** and its end stops. Open windows let in more wind and road noise.
- Wind, suspension thumps, handbrake ratchet, bonnet/trunk slams and crashes are synthesised.

`tools/make_car_sounds.py` downloads the recordings and rebuilds the pack: it follows the engine's pitch
(rpm / 30 Hz for a 4-cylinder), resamples a window to a constant rpm and crossfades whole firing cycles so
the loop has no click. The pack's `.wav.import` files keep the sounds uncompressed (CarAudio needs PCM).
Engine and effects are muffled from the cockpit. Buses: Master, Engine, Effects, Ambience, UI, Music; volumes
in the Esc menu. Set `record_seconds` on `CarAudio` to also write the sound to a WAV file (checking it
without speakers).

## Tests

Automated driving tests (physics, engine, gearboxes, drive modes) against target numbers:

```sh
godot --headless --fixed-fps 100 --path game --script res://tests/drive_tests.gd
```

Each check prints PASS / FAIL; the exit code is 1 if any failed. Run it after every physics change.

## Sandbox controls

The game starts in the **cockpit (FPV) view** with the **engine off** and the gearbox in **N**. The key in the
steering column works like a real one: press **I** to turn it to ON (dash bulb check), then **hold I** to turn
it to START — the starter cranks while you hold it and the engine catches after about a second (let go too
early and it doesn't start). A cold start flares to ~2000 rpm and settles to idle over 6 s (warm-up fast idle;
`warmup_rpm` / `warmup_seconds` on the car). The starter only works in **neutral**. Press **I** while running to switch off.
The automatic has a selector: **N** for neutral, **E** (or **1**) for Drive.
**Cars:** a 1989 Toyota Corolla Levin AE92 (1.6 4A-GE, FWD, 5-speed) and a 1995 Mercedes-Benz S600 W140
(6.0 V12, RWD, 5-speed automatic, limited to 250 km/h). Pick one in **Esc → Car** (remembered); the new car
appears where you are. The `Garage` node in the sandbox lists them and connects the chosen car to the
cameras, HUD and menu — add a car by adding its scene there.

**Esc** opens the menu (drive mode, ABS/TC/ESC, gearbox, controller, camera, mirrors, HUD; all saved).

| Keys | Action |
|---|---|
| **I** | Ignition key: press = ON, hold = START (in N), press while running = OFF |
| **W / S** | Throttle / brake (automatic: hold S when stopped to reverse) |
| **A / D** | Steer |
| **Space** | Handbrake (locks the rear wheels; slides the car at speed) |
| **E / Q** | Shift up / down (manual gearbox) |
| **1–6, 0, N** | Pick a gear: 0 = reverse, N = neutral (H-pattern gearbox) |
| **Shift** | Clutch (H-pattern with automatic clutch off) |
| **R / T** | Reset upright / back to start |
| **V** | Cockpit / chase camera |
| **Click**, mouse | Mouse look; while driving, the view recentres after 1.5 s |
| **C / Z / X** | Look back / left / right (cockpit) |
| **PgUp / PgDn**, **Home / End** | Seat up / down, forward / back (saved per car) |
| **- / =** | Field of view 40–100° (saved) |
| **F4 / M / K** | Mirror quality / on-screen mirror / hide steering wheel (saved) |
| **L / B** | Headlights on / off, high beam |
| **, / .** | Left / right indicator (cancels itself when the wheel comes back); **/** hazards |
| **H** | Horn |
| **O / P** | Driver / passenger electric window (ignition on) |
| **U / J** | Bonnet / trunk (only when stopped) |
| **F1** | Speedometer: full / minimal / off (saved) |
| **F2 / F3** | Debug fly camera / 3D debug gizmos |

Gamepad: d-pad up lights, left / right indicators, down horn.
The Esc menu's Display section also sets the speed unit (km/h / mph) and the time of day (Day / Dusk / Night).

Drive modes (menu): **Road** = all assists; **Sport** = +25 % engine torque, the automatic revs higher,
no stability control; **Drift** = +20 % torque, traction and stability control off, looser rear, handbrake
breaks the rear away easily.
Pulling away in a tall gear (or lugging the engine below ~1,300 rpm) makes the car shudder: camera,
body and gamepad rumble.
Gearboxes: **Automatic**, **Manual** (E / Q, clutch automatic), **H-pattern** (1–6, 0, N; turn off
the automatic clutch to work the clutch yourself, and it can stall).

Gamepad: RT/LT throttle/brake, left stick steer, A handbrake, LB/RB shift, X engine, Start menu, Y reset, right-stick click change view, left-stick click look back. Pick **Gamepad** in the menu for the steering curve and rumble.

Steering wheel: pick **Steering wheel** in the menu (1:1 steering, no speed-sensitive lock). Pedal axes are read from the first joypad (defaults: steer 0, throttle 2, brake 3, clutch 1 in `user://settings.cfg`); a calibration screen comes later.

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
   | `CarLight` | directly under the car, at the bulb | `kind` (headlight, high beam, tail + brake, brake, reverse, indicator L/R), `parts` (lens meshes that glow), `color`, `glow`; `cast` a spot (along `direction`) or omni light with `light_range` / `light_energy` |
   | `CarOpening` | anywhere in the car | `kind` (driver / passenger window, bonnet, trunk), `parts`; windows `slide` (car space), lids turn `angle` about `axis` through `pivot` |
   | `DashTelltales` | directly under the car, on the cluster face | `lamps` (check, charge, oil, brake, abs, tc, esc, headlights, high_beam, left, right), `normal` (toward the driver), `text_height`, `gap` |
   | `IgnitionKey` | directly under the car, at the ignition barrel | `axis` (out of the barrel), `on_angle`, `start_angle`, `size` |
   | `CabinLight` | directly under the car, mid-cabin | `energy`, `light_range`: soft fill light for the interior that follows the sun (daylight bouncing through the windows; off at night) |
   | `DriverBody` | directly under the car | `body` (a rigged character, Valve Biped bone names), `body_scale`, `recline`, `wheel_radius`, `grip_angle`, pedal pads `throttle_pad` / `brake_pad` / `clutch_pad`, `foot_rest`, `knob` (car space). Sits the driver with the eyes at DriverHead; two-bone IK puts the hands on the rim (turning with it, fingers wrapped) and the feet on the pedals (right foot crosses to the brake, left works the clutch); the hand nearest the lever goes to the knob on shifts. The head is on render layer 20, hidden from the cockpit camera but seen in mirrors |
   | `PartCutter` | directly under the car, at the piece's pivot | `parts`, `cut_box` (car space): cuts that piece out of merged meshes (one mesh per material); its "Piece" then moves with this node — children like SteeringWheelRotator / CarMirror use it, CarLight / CarOpening / WheelMeshes can take it |
   | `PedalMover` | anywhere in the car | `source` (throttle / brake / clutch / handbrake), `parts`, `pivot` (hinge), `travel`; `cut_box` to cut a control out of a bigger mesh, `color` to repaint it |
   | `CarAudio` | anywhere in the car | `sound_folder` (the car's sound pack), `engine_position` (car space) |
   | `GearLever` | anywhere in the car | `parts` (lever meshes), `pivot`, `pattern` like `1,3,5/2,4,R`, `split_height` if the mesh includes the boot |

5. **Level**: point `FPVCamera.car` / `head`, `ChaseCamera.target` and the HUD nodes at the new car.
