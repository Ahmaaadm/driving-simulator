# Credits

## Game icon

- `game/icon.png` / `icon.ico`: generated for this project by the project owner (an AI image prompt), rounded corners cut out.

## Music

- Start menu loop: "Cool Hip Hop Loop" by sergequadrado (Pixabay, file id 275527), under the
  [Pixabay Content License](https://pixabay.com/service/license-summary/): free to use in a game, no attribution
  required (credited anyway); not to be redistributed on its own. `game/audio/menu/menu_loop.mp3`.

- Radio songs (`game/audio/radio/`), supplied by the project owner; all rights belong to the artists and
  their labels, and their rights must be cleared before the game is distributed publicly:
  Hussin Aldeek "لما بضمك" (the default song), Nancy Ajram "Betfakar Fi Eih", Nassif Zeytoun & Abu Wardeh
  "Kazdoura", Ragheb Alama "Trekni Lahali", Childish Gambino "Heartbeat", Lana Del Rey "Off To The Races",
  علي محمد فاضل "حب علي", Bassam Shams "دعي قلبي".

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
- Mercedes engine loops (E320, E 400; `game/audio/mercedes/`): "car rev.wav" by erik90 — https://freesound.org/s/181460/
- Minibus engine loops: "International 3800 bus engine" by chungus43A — https://freesound.org/s/721010/
- Minibus start: "minibus_start.wav" by Mihacappy — https://freesound.org/s/868287/
- Minibus shutdown: "bus_engine_shutdown_inside.wav" by 13FPanska_Sychra_Petr — https://freesound.org/s/379389/
- Reverse beeper: "Truck Reverse Beeper.wav" by Disasteradio — https://freesound.org/s/197166/
- Mercedes start (catching): "Lambo idle and rev.mp3" by cheesepuff — https://freesound.org/s/112075/

- **Mitsubishi_fuso_rosa** by Jean-llace cars™ ([Sketchfab](https://sketchfab.com/JeanWallace10))
  — https://sketchfab.com/3d-models/mitsubishi-fuso-rosa-ad25f3eee0dd4049a1a949d3f356980d
  — licensed under [CC-BY-4.0](http://creativecommons.org/licenses/by/4.0/).
  Used as the minibus (`game/models/rosa/`), repainted white; wheels, steering wheel, gear lever and pedals are cut out at runtime.

- **Truck Wheels** by HGowl ([Sketchfab](https://sketchfab.com/hgowl22))
  — https://sketchfab.com/3d-models/truck-wheels-43876b554e364239baff169fbb40548c
  — licensed under [CC-BY-4.0](http://creativecommons.org/licenses/by/4.0/).
  The Rosa's wheels (`game/models/truck_wheels/`): the single front wheel and the rear duals, split, centred
  and scaled to the Rosa's tyres by `tools/make_rosa_wheels.gd`.

- **Car Radio** by [Nohal](https://sketchfab.com/nohal)
  — https://sketchfab.com/3d-models/car-radio-174423542ed8409aaac4ebefcaa8d0ae
  — licensed under [CC-BY-SA-4.0](http://creativecommons.org/licenses/by-sa/4.0/).
  The head unit in every car (`game/models/car_radio/`, unmodified files); its printed display is covered at
  runtime by a live one and its volume knob turns. As CC-BY-SA, modified versions of the model must keep that license.

- **Some Mercedes...?** by [Barbo](https://sketchfab.com/barbo-autos)
  — https://sketchfab.com/3d-models/some-mercedes-45a93d390c8442b0b5972081aa421322
  — licensed under [CC-BY-4.0](http://creativecommons.org/licenses/by/4.0/).
  Used as the 1982 Station Wagon (`game/models/mercedes2/`; its steering wheel is turned 20 degrees to sit centred); its gauges, lamps, pedals, shifter, stalk, mirrors, doors, bonnet and tailgate are made to work at runtime.

- **2002 Mercedes-Benz E320 W210 4Matic Sedan** by Ddiaz Design ([Sketchfab](https://sketchfab.com/ddiaz-design))
  — https://sketchfab.com/3d-models/2002-mercedes-benz-e320-w210-4matic-sedan-5ddd3b440cf0496782948d765b8ef0c4
  — licensed under [CC-BY-NC-SA-4.0](http://creativecommons.org/licenses/by-nc-sa/4.0/): **non-commercial only**, and
  changes must be shared under the same licence. Used as the E320 (`game/models/w210/`); its wheels, steering wheel,
  mirrors, lamps, selector, pedals, windows, bonnet and boot lid are cut out and made to work at runtime.

- **2024 Toyota Land Cruiser 250 First Edition** by Ddiaz Design ([Sketchfab](https://sketchfab.com/ddiaz-design))
  — https://sketchfab.com/3d-models/2024-toyota-land-cruiser-250-first-edition-26458d2f6450404d84dd70d42cd41ac4
  — licensed under [CC-BY-NC-SA-4.0](http://creativecommons.org/licenses/by-nc-sa/4.0/): **non-commercial only**, share
  alike. Used as the Land Cruiser (`game/models/lc250/`); its screens are drawn live, its wheel, lever, pedals, mirrors,
  lamps, door, windows, bonnet and tailgate made to work at runtime.

- **Mercedes E Class W212** by Peter_D ([Sketchfab](https://sketchfab.com/better_peter))
  — https://sketchfab.com/3d-models/mercedes-e-class-w212-119c5e10733142b197aa53b86f6aeb04
  — licensed under [CC-BY-4.0](http://creativecommons.org/licenses/by/4.0/).
  Used as the E 400 (`game/models/w212/`); its needles, wheel, stalk, pedals, wipers, mirrors, lamps, door, windows,
  bonnet and boot lid are made to work at runtime.

- **2022 Volkswagen Saveiro 1.6 Robust** by Ddiaz Design ([Sketchfab](https://sketchfab.com/ddiaz-design))
  — https://sketchfab.com/3d-models/2022-volkswagen-saveiro-16-robust-bd312f832dd64eb8acb01923b85283de
  — licensed under [CC-BY-NC-SA-4.0](http://creativecommons.org/licenses/by-nc-sa/4.0/): **non-commercial only**, share
  alike. Used as the Saveiro pickup (`game/models/saveiro/`, built by `tools/make_saveiro_scene.py`); its gear lever,
  handbrake, pedals, mirrors, lamps, bonnet, door, windows and tailgate are made to work at runtime, and its painted dials
  are covered by working ones.

- **Putin** (driver character) by คⓇℝ𝐎𝐠𝓐ⓝ𝐓𝐚ŜＰ３𝐃➆ ([Sketchfab](https://sketchfab.com/whutdaheckisgoingononyouon))
  — https://sketchfab.com/3d-models/putin-b588a486cbcf45c6b98a3c6575d6a6b3
  — licensed under [CC-BY-4.0](http://creativecommons.org/licenses/by/4.0/).
  Used as the driver (`game/models/driver/`), posed at runtime by DriverBody; its skin bind poses are rebuilt on load.

> Before a public release: real brand names, badges and number plates (Toyota, "LEVIN") should be
> removed or replaced with invented ones (see "Common mistakes" in the dev to-do).
