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

## Start menu and graphics

**Tutorial** (start menu -> Tutorial; on the first launch the menu offers nothing else): in the Land Cruiser
250 (the game's default car), 21 steps through every control, the view turning from the seat to each part it
talks about (the wheel, the instruments, the selector, a mirror, the screen, the radio). Most steps wait for you
to do the thing (key, start, D, drive, steer, brake, indicators, lights, wipers, mirrors, R with the camera,
back up, park, radio, outside view) and go on by themselves; Enter skips a step, Backspace ends it. At the end,
**M** starts an optional second course in the AE92: the manual gearbox (clutch, H-pattern gears, moving off,
changing up, stopping without stalling, neutral, reverse). On a keyboard or gamepad the clutch comes up over
about 0.6 s when pulling away with the throttle held (a key can't feather it); let go with no throttle and it
snaps up and stalls the engine, as in a real car; on the move it comes up quickly.

The game opens on a **start menu**: a golden-hour scene (a sunset sky, a wet plaza with puddles reflecting
it, street lamps along a road, hills and village lights in the haze) with the chosen car on a glowing
platform, the camera circling it; a car carousel (< > or the arrow keys) with its figures from the simulation
as bars (power, torque, weight) and its features as chips; and Drive, Map, Settings, Controls (every key and gamepad button, read from the input map) and Quit; a music loop
plays (Music volume). The game starts full screen; **F11** switches between full screen and a window (saved). Choices are saved; maps load in the background
with a progress bar. Esc -> Main menu returns to it from a drive.

**Graphics** (start menu -> Settings, or Esc -> Graphics; saved, applied at once and to every scene as it
loads by the `Graphics` autoload): a preset (Low / Medium / High / Ultra, changing anything makes it Custom),
window / fullscreen / exclusive fullscreen, v-sync, a frame-rate limit, render scale 50-100 % with bilinear,
FSR 1 or FSR 2 upscaling, anti-aliasing (off, FXAA, MSAA 2x / 4x, TAA), sun shadows (off .. ultra: atlas size,
cascades and soft filtering), ambient occlusion and indirect light (where the map uses them), and mirrors.

## Tests

Automated driving tests (physics, engine, gearboxes, drive modes) against target numbers:

```sh
godot --headless --fixed-fps 100 --path game --script res://tests/drive_tests.gd
```

Each check prints PASS / FAIL; the exit code is 1 if any failed. Run it after every physics change.
The parking course has its own checks (every level accepts a perfect park, touching a car fails):

```sh
godot --headless --fixed-fps 100 --path game --script res://tests/parking_tests.gd
```

## Sandbox controls

The game starts in the **cockpit (FPV) view** with the **engine off** and the gearbox in **N**. The key in the
steering column works like a real one: press **I** to turn it to ON (dash bulb check), then **hold I** to turn
it to START — the starter cranks while you hold it and the engine catches after about a second (let go too
early and it doesn't start). A cold start flares to ~2000 rpm and settles to idle over 6 s (warm-up fast idle;
`warmup_rpm` / `warmup_seconds` on the car). The starter only works in **neutral**. Press **I** while running to switch off.
The automatic has a selector: **N** for neutral, **E** (or **1**) for Drive.
**Radio:** every car has an MP3 head unit in its dashboard radio slot. **Esc → Sound → Add music…**
opens your computer's file picker (MP3, Ogg, WAV, several at once); the game copies the songs into its own
music folder (`user://music`, **Open music folder** shows it), so they keep working if the originals move. It plays
them in name order on the radio's live display (track, clock, volume), with accessory power from the key
(it cuts out while the starter cranks); clear in the car, muffled outside, louder with the windows down. ▶ plays
a song, ✕ removes the game's copy. The song and position carry on between cars and drives.

**Battery and bump starting:** the battery charges while the engine runs and drains when the key or the lights
are on with it off. A weak one cranks the starter too slowly to fire, a flat one only clicks (**Esc → Drive →
Battery** to try it). A manual with the automatic clutch off can be **bump started**: key at ON, clutch down, 2nd
gear, get rolling (downhill, or **Y**: helpers push), then let the clutch out. The wheels turn the engine through
the clutch against its flywheel and compression; once it turns fast enough for a moment it fires (a touch of
throttle helps). Dump the clutch in 1st and the car jolts and loses half its speed before it catches; with the
key off it never fires and the compression just brakes the car.
**Maps:** the game starts on the **Highlands**, a 12.2 km loop:
- the village of **Ain Zahra**: narrow 5.6 m streets with right-angle corners between two rows of houses (red tile
  or flat roofs with water tanks and solar heaters, balconies, shutters, shop awnings), kerbs, pavements, street
  lamps, and windows that light up at dusk;
- a **country road** out to a small **2+2 highway** (double centre line, lane dashes, paved shoulders, continuous
  guard rails, sodium lamps);
- a **mountain pass**: switchbacks with 13 m hairpins up a rocky hillside at up to 11 %, chevron boards and rails,
  over a 228 m pass and down a twisting descent back through the country to the village;
- side roads: from the pass a zigzag climbs to **Jabal Nour**, a village on the summit plateau (~320 m) around a
  square with a fountain; the **forest road** cuts through the valley from the highway to the country road
  (a shorter second loop);
- places to stop: Ain Zahra parking, the **Highland Fuel** rest area on the highway (canopy, pumps, shop), the pass
  **viewpoint** (railing, benches), Jabal Nour square, a forest picnic area — lit at night, with parked cars;
- **speed bumps** on the village streets (every 140 m, signed), which you feel in the suspension.

**Parking course** (Esc → Drive → Map, then Esc → Parking for the levels): seven levels with real bay
sizes (2.5 x 5 m, widened only if the car couldn't fit): forward bay, reverse bay, angled bays, parallel
parking, reversing into a garage (~45 cm either side), an underground car park between pillars, and tight
parallel parking. Park in the yellow space: the whole car inside, within 6 degrees of straight, facing the
right way, stopped, handbrake on (or P). Touching a parked car, wall or pillar fails it, as in a test; a
wheel up the kerb or a knocked cone is a fault. Stars for moves (forward/reverse changes), neatness (under
3 degrees and 30 cm off centre, or from the kerb), time and faults; the best per level is kept. Enter = next
level, Backspace = again. Changing car rebuilds the level round its size.

**Mirrors** can be adjusted in every car: **F9** picks the driver's door mirror, then the passenger's,
then the rear-view mirror, then done; the mouse (or numpad 8 / 4 / 6 / 2) aims it, Backspace resets it; kept
per car. The Land Cruiser's centre screen shows the **rear camera** in R (mirrored, with distance lines and the
sensors' distance). Every car shows a small **tips card** (top right) when you get in: its controls with
your keys, and what's special about it; **F8** shows it again. **Mirrors** are true reflections: each is rendered from your eye mirrored through the glass, through the
glass's own outline, so what you see depends on where your head is (lean toward a door mirror to see more).
The passenger door mirror is convex (wider view, things look further away). The E320, E 400 and Land
Cruiser dip the passenger mirror toward the kerb in reverse and have **parking sensors**: beeps that speed up
from 1.5 m to a steady tone at 30 cm (front below 15 km/h, rear in reverse; their distances show on the
parking course's panel).

The test ground (sandbox) is still there: **Esc → Drive → Map**. Roads are built by the
`Road` node from a curve you draw in the editor; its `zones` ("distance:kind": country, highway, village,
mountain) change the road's character along it, blending between them. `ParkingLot` places a car park / fuel station / viewpoint / square beside a road; side roads are more `Road`s
(open, joined at the loop's `clear_spots`). Each road's edge ends in a grass bank sloping down into the ground,
village kerbs are splayed so a wheel climbs them, and on tight bends the inside of the cross-section is squeezed so
it never folds over itself. `RoadTerrain` meets every road's verge edge on each side (banking included), carves
itself below the road's actual cross-section so it never shows through the asphalt or pavements, and follows each
car park's slope (car parks follow the road's grade and meet its edge height). It also grows hills, `peaks`, woods
(leafy trees in the valleys, pines higher up), bushes and boulders around it, with grass that varies and layered
rock on steep slopes; `CloudLayer` drifts clouds overhead. Signs mark each zone: speed limits, the village's name,
the highway's direction sign, a steep-grade warning. `tools/make_highland_route.py` designs the Highlands alignment (waypoints
with corner radii and heights). Each surface has its own grip: asphalt 100 %, concrete 90 %, gravel 65 %, grass 50 %.

**Driving physics:** each tyre is a real tyre model (plain C++ in `src/vehicle/tyre.h`): force comes from slip
(slip ratio along, slip angle across) on a "magic formula" curve that peaks and falls away once it slides,
combined so braking or accelerating in a corner uses up cornering grip, with grip falling a little as load rises
(so weight transfer matters). Every wheel's spin is simulated (drive torque in, brake and tyre out; driveline
inertia through the gearbox), so wheelspin, lock-ups, ABS and traction control are real. Differentials: open,
limited slip or locked per car (drift mode fits an LSD). Brakes heat up with every stop and cool with speed; past
their fade temperature they lose bite (the Rosa's drums first, on long descents: use a lower gear). The engine's
coolant is a real heat balance: about a third of the fuel's energy goes into it (none on the overrun's fuel cut); a
wax thermostat opens from 88 to 100 °C; the engine-driven water pump circulates it (it sucks air when the coolant is
low); the radiator sheds heat with the air through it, from the car's speed or the electric fan (on at 102 °C, off at
96, running on after the key is off). The cap's ~1 bar lifts the boiling point to ~124 °C (108 with a weak cap);
past it the coolant boils out. Worked hard and slow on a hot day it overheats and cuts power; with the thermostat
shut the engine warms twice as fast (only the block's loop). The dashboard gauge is buffered like a real one: it
sits in the middle from ~80 to ~104 °C, and reads low if the sensor is out of the coolant. The outside temperature
matters: cold weakens the battery and thickens the oil, so a winter start cranks slowly.
Force feedback for steering wheels (Linux): the front tyres' aligning torque, going light as they slide, plus
damping and road kicks; **Esc → Controls → Force feedback** (strength, reverse direction).

**The car's life:** engines burn fuel by the work they do (~7 L/100 km for the AE92 at 100, ~0.5 L/h idling);
the gauge falls, the car gets lighter, and with the last litres hard cornering sloshes fuel away from the pump
(it stumbles); empty, it dies. Fill up at Highland Fuel: stop by the pumps, engine off (it also tops up the tyres).
Esc → Drive → Fuel / Load / Mechanical damage. A cold engine cranks longer, is lazier and idles rough; thin hot
oil can flicker the oil lamp at idle. The throttle takes a moment to fill the manifold. A lugged, cold, starved or
damaged engine misfires (a stumble and a pop). Automatics have a real torque converter: it creeps in D, flares to
its stall speed when floored from rest, multiplies torque, kicks down, and locks up when cruising. Manual: dropping
the clutch on a gear too low for the speed spins the engine past the redline (bent valves: knocking, power loss,
at worst seized) - the automatic clutch refuses such downshifts; slipping the clutch heats it (it smells, then
slips and wears); a gear without the clutch grinds unless the revs match. Engine off, the brake booster has two
or three presses left and power steering is gone. Tyres warm up, gain pressure as they heat, wear, and can be
punctured (a hard blow above 50 km/h that bottoms the suspension, sharp gravel at speed, crashes: it deflates,
drags and pulls). Ordinary kerbs and speed humps do no harm. Crashes knock wheels out of line (the car
pulls) and crack radiators (coolant leaks, it overheats, then the engine cooks). Load (passengers, luggage) adds
mass and moves the centre of mass back. **Weather** (Esc → Drive): light or heavy rain greys the sky, soaks the
road (darker, glossy, less grip - worn tyres much less), fills puddles (deeper in dips) that drag a wheel and make
tyres aquaplane at speed; drops land on the windscreen (only the glass) until the wipers sweep them off; the rain
hisses outside and drums on the roof inside. The F3 debug panel shows all of it.

**Engine oil and the battery:** each engine has its oil (AE92 3.7 L ... Rosa 9.5 L): it burns a little (more
at high revs, hot, worn or overfilled), ages with the kilometres and engine hours (faster cooked or run cold), and
has its own heat balance: friction and the pistons heat it, while the oil cooler and the air past the sump cool it
(~100 °C cruising, ~145 flat out). Its thickness follows its temperature (about 11 times thicker at 20 °C than
at 100), so the pressure reads high cold (up to the relief valve's 5.5 bar) and low at a hot idle. A cracked sump
(crash, grounding hard) leaks it. Low oil starves the pump (worse under g), the pressure drops, the OIL lamp lights,
and without pressure the bearings fail. An old battery (age in F7) holds less and cranks weaker; the voltage shows
it (12.7 V full, sagging while cranking, 14.1 V charging). The car's condition (oil, battery, wear, tyres,
odometer) is kept per car. **Scenarios (Esc → Scenarios):** ready-made situations for the current car, each from a
healthy warm car with one thing broken: a cold winter morning (-12 °C), weak or flat battery, radiator leak, low
coolant, thermostat stuck shut or open, dead radiator fan on a hot day, weak radiator cap, low, neglected or leaking
oil, running on fumes, a slow puncture, bald tyres, a worn-out clutch, a tired old engine, fully loaded on a hot
day. The F7 cooling page shows the thermostat, pump flow, fan, pressure and boiling point. **HUD (F1, Full):** the rev counter with the revs as a number, the pedals, and an
engine panel: CHECK / TEMP / FUEL / TPMS / BRAKE / OIL LV lamps, oil pressure, oil temperature and level, coolant,
fuel, battery voltage, boost (turbo cars), clutch (manuals) and brake temperatures, and the four tyres
(pressure, temperature by colour).

**Automatic selectors:** the Mercedes only came with automatics, so their gearbox can't be switched to a manual.
Every automatic has a real selector, R - N - D: **E** moves it toward D (R -> N -> D), **Q** toward R
(D -> N -> R); it won't go into R while rolling forward or into D while rolling back. **W** drives the way it
points, **S** only brakes. **N** / **0** go straight to N / R; a number key holds a gear in D (4, 3, 2, 1: the
gearbox goes no higher), **E** lets it back up to D. The
E320's lever follows Mercedes' stepped gate (each position a notch to one side). The lever moves only between
P / R / N / D (hold positions are buttons). In R the cockpit view turns round over the shoulder (the mouse still
works), except in the Land Cruiser, which has its camera; the outside view swings to the front, looking back.
The cluster display and the HUD show the selector
(P R N D, or D·3).

**Cars:** a 1989 Toyota Corolla Levin AE92 (1.6 4A-GE, FWD, 5-speed), a white left-hand-drive Mitsubishi Fuso Rosa minibus
(4.1 t, 4.9 l turbo-diesel, RWD, 6-speed manual: idle governor that creeps off in 1st, turbo lag and whistle,
a heavy diesel flywheel, engine shake through the seat, slow heavy shifts, air-assisted brakes, reverse beeper
and gear whine, truck-tyre grip and body roll, governed to 115 km/h; working gauges and lamps on the real lenses), and the 1982 Station Wagon, a weathered
1980s station wagon (2.2 l four-cylinder, FWD, 5-speed manual, front bench, no ABS/TC/ESC): every part of
its interior works — speedometer and fuel needles, the cluster's own lamps (with a 6 s seat-belt reminder),
indicator stalk, key, three pedals plus a foot parking brake, the floor shifter, all three mirrors; the
driver's door opens (**G**, dome light comes on) with its window riding in it, plus bonnet and tailgate; and a 2002
Mercedes-Benz E320 4MATIC (W210: 3.2 V6, 165 kW / 315 N·m, 5-speed automatic with torque converter, permanent
all-wheel drive 35:65, 1690 kg, 0-100 7.8 s, 234 km/h): quad headlamps, indicators in the corners and the mirrors,
tail / brake / reverse lamps and a third brake light on the model's own lenses, both door mirrors and the rear-view
mirror, a working cluster (coolant, fuel, speedometer, rev counter, trip display, lamps) over the model's painted one,
its own steering wheel, selector lever and pedals moving, key, radio, front windows, bonnet and boot lid
(`tools/make_e320_scene.py` writes the scene); a 2024 Toyota Land Cruiser 250 First Edition (2.4 turbo hybrid,
8-speed automatic, full-time 4WD 40:60, all-terrain tyres, 2230 kg, governed 170 km/h): live digital screens drawn on
the model's own displays (DigitalDisplay: a cluster with rev ring, speed, selector and gear, fuel / coolant arcs,
lamps, odometer and clock; the centre screen shows the radio, drive mode, range, oil, battery and tyre pressures,
and is the radio, Tab looks at it), its steering wheel, shift lever, pedals, three mirrors, LED lamps, driver's door,
windows, bonnet and top-hinged tailgate (`tools/make_lc250_scene.py`); and a 2014 Mercedes-Benz E 400 W212 (AMG
Line: 3.0 V6 biturbo, 7G-TRONIC PLUS, RWD, 0-100 ~5.9 s, 250 km/h): the model's own needles on the speedometer,
rev counter, fuel and coolant dials, its steering wheel, DIRECT SELECT stalk, pedals and foot parking brake,
wipers that sweep with F6 (WiperArm), mirrors, LED lamps on the body and boot lid, driver's door, windows, bonnet,
boot, and a live COMAND screen (`tools/make_w212_scene.py`). Pick one in **Esc → Drive → Car** (remembered); the new car
appears where you are. The `Garage` node in the sandbox lists them and connects the chosen car to the
cameras, HUD and menu — add a car by adding its scene there.

**Esc** opens the menu (drive mode, ABS/TC/ESC, gearbox, controller, camera, mirrors, HUD; all saved).

| Keys | Action |
|---|---|
| **I** | Ignition key: press = ON, hold = START (in N), press while running = OFF |
| **W / S** | Throttle / brake |
| **A / D** | Steer |
| **Space** | Handbrake (locks the rear wheels; slides the car at speed) |
| **E / Q** | Shift up / down; automatic: selector toward D / toward R (R - N - D) |
| **1–6, 0, N** | Pick a gear: 0 = reverse, N = neutral (H-pattern gearbox) |
| **Shift** (pad ○ / B) | Clutch (Manual or H-pattern with automatic clutch off) |
| **R / T** | Reset upright / recovered to the start (repaired and refuelled) |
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
| **U / J / G** | Bonnet / trunk / driver's door (only when stopped) |
| **F1** | Speedometer: full / minimal / off (saved) |
| **F6** | Wipers: off / intermittent / normal / fast |
| **F7** | Car details: the car's specs and condition; set oil level and age, coolant, fuel, battery age and charge, tyre pressure and tread, engine and clutch wear, load; top up, oil change, charge, new tyres, repair (pauses the game) |
| **F5** | Mini map (shaded relief, compass, zone · altitude · heading): around the car (heading-up, zooms out with speed) / whole route / off |
| **Y** | Helpers push the car (up to a running pace, for a bump start) |
| **F** / **[** **]** / **;** **'** | Radio on/off / previous, next track / volume down, up |
| **Tab** | Look at the radio: the camera leans in and a "now playing" card shows the song, artist, a seek bar and clickable controls (Tab or Esc to go back) |
| **F2 / F3** | Debug fly camera / 3D debug gizmos |

Gamepad: d-pad up lights, left / right indicators, down horn.
The Esc menu's Display section also sets the speed unit (km/h / mph) and the time of day (Day / Dusk / Night).

Drive modes (menu): **Road** = all assists; **Sport** = +25 % engine torque, the automatic revs higher,
no stability control; **Drift** = +20 % torque, traction and stability control off, looser rear, handbrake
breaks the rear away easily.
Pulling away in a tall gear (or lugging the engine below ~1,300 rpm) makes the car shudder: camera,
body and gamepad rumble.
Gearboxes: **Automatic**, **Manual** (E / Q) and **H-pattern** (1–6, 0, N). In both manuals, turn off
**Automatic clutch** to work the clutch yourself: a gear only goes in with the pedal down, and it can stall.

Gamepad: RT/LT throttle/brake, left stick steer, A handbrake, LB/RB shift, X engine, Start menu, Y reset, right-stick click change view, left-stick click look back. Pick **Gamepad** in the menu for the steering curve and rumble.

Steering wheel: pick **Steering wheel** in the menu (1:1 steering, no speed-sensitive lock; force feedback through `/dev/input/event*` on any device that can play a constant force). Pedal axes are read from the first joypad (defaults: steer 0, throttle 2, brake 3, clutch 1 in `user://settings.cfg`); a calibration screen comes later.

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
   | `Road` (world) | a node of its own, extends Path3D | draw its curve; `width`, `shoulder`, `verge`, `max_bank`, `rail_radius`, `post_spacing`, `closed`. Rebuilds live in the editor |
   | `RoadTerrain` (world) | a node of its own | `road`, `size`, `cell`, `hill_height`, `tree_count`, `tree_clearance` |
   | `IndicatorStalk` | under the stalk's node (e.g. a PartCutter piece) | `axis`, `turn_angle` (down = left), `beam_axis`, `beam_angle` (pulled for high beam) |
   | `PartCutter` | directly under the car, at the piece's pivot | `parts`, `cut_box` (car space): cuts that piece out of merged meshes (one mesh per material); its "Piece" then moves with this node — children like SteeringWheelRotator / CarMirror use it, CarLight / CarOpening / WheelMeshes can take it |
   | `PedalMover` | anywhere in the car | `source` (throttle / brake / clutch / handbrake), `parts`, `pivot` (hinge), `travel`; `cut_box` to cut a control out of a bigger mesh, `color` to repaint it |
   | `CarAudio` | anywhere in the car | `sound_folder` (the car's sound pack), `engine_position` (car space) |
   | `GearLever` | anywhere in the car | `parts` (lever meshes), `pivot`, `pattern` like `1,3,5/2,4,R`, `split_height` if the mesh includes the boot |

5. **Level**: point `FPVCamera.car` / `head`, `ChaseCamera.target` and the HUD nodes at the new car.
