# Credits

## 3D models

- **Toyota Corolla Levin AE92 GT APEX Kouki** by [Nix_Dektara](https://sketchfab.com/Nix_Dektara)
  — https://sketchfab.com/3d-models/toyota-corolla-levin-ae92-gt-apex-kouki-66dcbaf822ae47468655a604a83af703
  — licensed under [CC-BY-4.0](http://creativecommons.org/licenses/by/4.0/).
  Used as the player car (`game/models/ae92/`); the car's physics, cockpit animation and mirrors were added in this project.

## Sounds

All from [Freesound](https://freesound.org), released under [CC0](https://creativecommons.org/publicdomain/zero/1.0/)
(no attribution required, credited anyway). Cut and looped by `tools/make_car_sounds.py` into `game/audio/car/`.

- Engine loops: "Auto Interior: Start, Shift & Accelerate" by producerdan — https://freesound.org/s/333320/
- Idle loop: "engine_idle_loop_1" by RichieMcMullen — https://freesound.org/s/386793/
- Starter and catch: "Engine Ignition Outside" by microman502 — https://freesound.org/s/818292/
- Key click: "Key Ignition" by microman502 — https://freesound.org/s/818297/
- Tyre squeal: "Chrysler LHS tire squeal 04" by audible-edge — https://freesound.org/s/71739/
- Road noise: "Vehicle interior in motion repeatable" by rockittt — https://freesound.org/s/556122/
- Gear shifts: "MrM_ElantraGearShfit" by mrmccormack — https://freesound.org/s/116598/
- Horn: "camry horn.wav" by vacuumfan7072 — https://freesound.org/s/322130/
- Indicator relay: "Car blinker" by Audy_Leonard — https://freesound.org/s/431816/
- Electric windows: "Car Windows Down, Up" by microman502 — https://freesound.org/s/818301/
- S600 engine loops: "car rev.wav" by erik90 — https://freesound.org/s/181460/
- S600 start (V12 catching): "Lambo idle and rev.mp3" by cheesepuff — https://freesound.org/s/112075/

- **Mercedes S-Class** by [dmas](https://sketchfab.com/dmastero)
  — https://sketchfab.com/3d-models/mercedes-s-class-581e6ce2ba48448a96dc3512d9385bc2
  — licensed under [CC-BY-4.0](http://creativecommons.org/licenses/by/4.0/).
  Used as the second car, a 1995 W140 S600 (`game/models/s_class/`); wheels, steering wheel, selector, windows,
  bonnet, trunk, lights and mirrors are cut out of its merged meshes at runtime; the cluster, pedals and key were added.

- **Putin** (driver character) by คⓇℝ𝐎𝐠𝓐ⓝ𝐓𝐚ŜＰ３𝐃➆ ([Sketchfab](https://sketchfab.com/whutdaheckisgoingononyouon))
  — https://sketchfab.com/3d-models/putin-b588a486cbcf45c6b98a3c6575d6a6b3
  — licensed under [CC-BY-4.0](http://creativecommons.org/licenses/by/4.0/).
  Used as the driver (`game/models/driver/`), posed at runtime by DriverBody; its skin bind poses are rebuilt on load.

> Before a public release: real brand names, badges and number plates (Toyota, "LEVIN") should be
> removed or replaced with invented ones (see "Common mistakes" in the dev to-do).
