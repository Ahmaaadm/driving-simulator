#!/usr/bin/env python3
"""Writes game/cars/lc250.tscn: the 2024 Toyota Land Cruiser 250 First Edition, on the Sketchfab
model in game/models/lc250 (CC-BY-NC-SA, Ddiaz Design). The model is at real scale, front +Z,
left +X, with its centreline at x = -0.255 and its axles at z = +0.56 / -2.30, so it is moved
(0.255, 0, 0.87) to centre it between the axles. Every position below is car space, measured on
the model (ray picks from the driver's eye, mesh bounds). Run from the repo root:
    python3 tools/make_lc250_scene.py"""

P = {
    "door_fl": "group1/CarPaint1/_cdea0b8b_5ed7_4c99_8440_e0bb31d930a4_/_cdea0b8b_5ed7_4c99_8440_e0bb31d930a4__CarPaint_0",
    "glass_fl": "group1/window/68101_60850_01_shell/68101_60850_01_shell_Window_0",
    "glass_fr": "group1/window/68101_60850_01_shell_001/68101_60850_01_shell_001_Window_0",
    "body": "group1/CarPaint1/_150cda98_1ce1_4669_8db6_f9db82877b7f_/_150cda98_1ce1_4669_8db6_f9db82877b7f__CarPaint_0",
    "tail_lower": "group1/CarPaint1/_2bb9de70_ef04_4377_8335_6fb345753ef4_/_2bb9de70_ef04_4377_8335_6fb345753ef4__CarPaint_0",
    "tail_strip": "group1/CarPaint1/_6c068811_0bb1_41f3_8bc7_a1089782a774_/_6c068811_0bb1_41f3_8bc7_a1089782a774__CarPaint_0",
    "tail_glass": "group1/window/68105_60520_01_shell/68105_60520_01_shell_Window_0",
    "tail_spoiler": "group1/CarPaint_2/76085_60160_01_shell/76085_60160_01_shell_CarPaint_N2_0",
    "third_brake": "group1/76085_60160_05_shell/76085_60160_05_shell_red_glasss_0",
    "mirror_l": "group1/mirrors/87940_6A490_03_shell/87940_6A490_03_shell_mirror_0",
    "mirror_r": "group1/mirrors/87910_6A620_03_shell/87910_6A620_03_shell_mirror_0",
    "mirror_rear": "group1/mirrors/_0808ab49_31b6_4118_a02d_ca8ba46db389_/_0808ab49_31b6_4118_a02d_ca8ba46db389__mirror_0",
    "cluster": "group1/83800_6CP30_04_shell/83800_6CP30_04_shell_display_1_0",
    "screen": "group1/86100_60570_03_shell/86100_60570_03_shell_display_2_0",
    "head_l": "group2/polySurface_34_001/polySurface_34_001_Light_glass_0",
    "head_r": "group2/polySurface_34/polySurface_34_Light_glass_0",
    "tail_l": "group1/Red_Glass_light/polySurface_14_003/polySurface_14_003_red_glasss_0",
    "tail_r": "group1/Red_Glass_light/polySurface_14_002/polySurface_14_002_red_glasss_0",
    "tail_emiss_l": "group1/emiss/polySurface_06_001/polySurface_06_001_Light_emiss_0",
    "tail_emiss_r": "group1/emiss/polySurface_06/polySurface_06_Light_emiss_0",
    "int_a": "group1/Plastic_1/_3b1e000f_1aa9_45c7_8edd_ef1efa0a87aa_/_3b1e000f_1aa9_45c7_8edd_ef1efa0a87aa__Plastic_R_0",
    "int_b": "group1/Plastic_1/_3b1e000f_1aa9_45c7_8edd_ef1efa0a87aa_/_3b1e000f_1aa9_45c7_8edd_ef1efa0a87aa__Plastic_R_02",
    "int_c": "group1/Plastic_1/_3b1e000f_1aa9_45c7_8edd_ef1efa0a87aa_/_3b1e000f_1aa9_45c7_8edd_ef1efa0a87aa__Plastic_R_03",
    "leather": "group1/cuero_1/_e51c2593_1671_4e8c_b7a4_ecf5852ac4fd_/_e51c2593_1671_4e8c_b7a4_ecf5852ac4fd__Cuero_1_0",
    "leather_perf": "group1/_b066e4e4_260c_433f_8244_4cf945254343_/_b066e4e4_260c_433f_8244_4cf945254343__Cuero_PErf_0",
    "sw_trim": "group1/metal_Plastic/_bc2f4dae_d66a_4aab_877f_164ad9bce4cc_/_bc2f4dae_d66a_4aab_877f_164ad9bce4cc__Met_Plastic_0",
    "sw_badge": "group1/chrome_mesh/45130_60760_03_shell/45130_60760_03_shell_chrome_0",
    "sw_chrome": "group1/Metal_mesh/_3a7d7f67_a564_4be7_a2b1_372b4a6149da_/_3a7d7f67_a564_4be7_a2b1_372b4a6149da__metal_0",  # the spokes' chrome trim
    "sw_back": "group1/Plane_002/Plane_002_chassis_0",  # the wheel's back cover (in a chassis mesh)
    "sw_metal2": "group1/Metal_mesh/_403a0df3_fe7b_45d8_9e17_4dd8f6af6440_/_403a0df3_fe7b_45d8_9e17_4dd8f6af6440__metal_0",  # the lower spoke's trim
    "chassis": "group1/_236b2604_bcc2_4892_9e5a_371133c412fc_/_236b2604_bcc2_4892_9e5a_371133c412fc__chassis_0",
    "floor": "group1/_7e89f5f1_5147_4fdd_ba3b_667e8c776024_/_7e89f5f1_5147_4fdd_ba3b_667e8c776024__floor_0",
    "ind_l1": "group2/polySurface40_001/polySurface40_001_glass_orange_0",
    "ind_l2": "group2/polySurface_12_001/polySurface_12_001_glass_orange_0",
    "ind_l3": "group2/polySurface_13_001/polySurface_13_001_glass_orange_0",
    "ind_l4": "group2/polySurface_15_001/polySurface_15_001_glass_orange_0",
    "ind_r1": "group2/polySurface40/polySurface40_glass_orange_0",
    "ind_r2": "group2/polySurface_12/polySurface_12_glass_orange_0",
    "ind_r3": "group2/polySurface_13/polySurface_13_glass_orange_0",
    "ind_r4": "group2/polySurface_15/polySurface_15_glass_orange_0",
}
def path(key):
    return f'NodePath("../Model/Sketchfab_model/FINAL_MODEL_FIRST_fbx/RootNode/{P[key]}")'
def parts(*keys):
    return "Array[NodePath]([" + ", ".join(path(k) for k in keys) + "])"
def nodes(*names):
    return "Array[NodePath]([" + ", ".join(f'NodePath("../{n}")' for n in names) + "])"
def aabb(x0, y0, z0, x1, y1, z1):
    return f"AABB({x0:.3f}, {y0:.3f}, {z0:.3f}, {x1 - x0:.3f}, {y1 - y0:.3f}, {z1 - z0:.3f})"
def at(x, y, z):
    return f"Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, {x:.4g}, {y:.4g}, {z:.4g})"

out = []
def add(text):
    out.append(text.strip("\n") + "\n")

WHEEL_X, WHEEL_Y, AXLE_Z, RADIUS = 0.835, 0.43, 1.43, 0.415
REST, TRAVEL = 0.3, 0.26
MOUNT_Y = WHEEL_Y + REST - 0.1
STEER = (0.401, 1.274, 0.31)
TILT = 22.3

add('''[gd_scene format=3]

[ext_resource type="PackedScene" path="res://models/lc250/scene.gltf" id="1_model"]

[sub_resource type="BoxShape3D" id="BoxShape3D_body"]
size = Vector3(1.94, 0.92, 4.86)

[sub_resource type="BoxShape3D" id="BoxShape3D_cabin"]
size = Vector3(1.72, 0.56, 2.9)
''')

# 2024 Land Cruiser 250 First Edition (US): i-FORCE MAX 2.4 turbo hybrid, 243 kW / 630 N·m
# (the motor fills in low down), 8-speed automatic, full-time 4WD (Torsen centre, 40:60),
# 265/70 R18 all-terrain tyres, ~2230 kg, 0-100 ~7.5 s, governed ~170 km/h, 68 L tank.
add('''
[node name="LandCruiser" type="CarController"]
mass = 2230.0
center_of_mass_mode = 1
center_of_mass = Vector3(0, 0.78, 0.08)
continuous_cd = true
linear_damp_mode = 1
angular_damp_mode = 1
angular_damp = 0.05
idle_rpm = 750.0
warmup_rpm = 1300.0
redline_rpm = 6000.0
engine_inertia = 0.2
torque_curve = PackedVector2Array(800, 400, 1700, 510, 3600, 510, 4600, 480, 5400, 425, 6000, 370)
gear_ratios = PackedFloat64Array(4.923, 3.153, 2.349, 1.879, 1.519, 1.247, 1.0, 0.775)
reverse_ratio = 4.0
final_drive = 3.583
turbo_lag = 0.25
max_brake_force = 23000.0
handbrake_force = 9000.0
max_steer_angle = 34.0
spring_rate = 52000.0
damper_bump = 4200.0
damper_rebound = 5600.0
anti_roll_front = 26000.0
anti_roll_rear = 14000.0
drag_coefficient = 0.41
frontal_area = 3.05
front_grip = 0.95
rear_grip = 1.02
wheel_inertia = 2.4
brake_mass = 9.0
converter_stall_rpm = 1900.0
front_drive_share = 0.4
speed_limit_kmh = 170.0
mirror_reverse_dip = true
parking_sensors = true
radiator = 800.0
engine_heat_capacity = 80000.0
tank_size = 68.0
tyre_pressure = 2.4
seats = 5
cargo_capacity = 250.0
oil_capacity = 5.7
automatic_only = true

[node name="Model" parent="." instance=ExtResource("1_model")]
transform = Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, 0.255, 0, 0.87)

[node name="BodyCollision" type="CollisionShape3D" parent="."]
position = Vector3(0, 0.86, -0.1)
shape = SubResource("BoxShape3D_body")

[node name="CabinCollision" type="CollisionShape3D" parent="."]
position = Vector3(0, 1.6, -0.45)
shape = SubResource("BoxShape3D_cabin")
''')

# Steering wheel: rim, spokes, airbag and badge, cut by a box turned to the wheel's plane.
add(f'''
[node name="SteeringWheel" type="PartCutter" parent="."]
transform = {at(*STEER)}
parts = {parts("int_a", "int_b", "int_c", "leather", "leather_perf", "sw_trim", "sw_badge", "sw_chrome", "sw_back", "sw_metal2")}
cut_box = {aabb(STEER[0] - 0.2, STEER[1] - 0.2, STEER[2] - 0.08, STEER[0] + 0.2, STEER[1] + 0.2, STEER[2] + 0.15)}
cut_tilt = Vector3({TILT}, 0, 0)
cut_radius = 0.205

[node name="SteeringWheelRotator" type="SteeringWheelRotator" parent="SteeringWheel"]
lock_degrees = 1000.0
axis = Vector3(0, 0.379, -0.925)
''')

# Mirrors: the door mirrors' and the rear-view mirror's glass are meshes of their own.
for name, key, fov in [("MirrorLeftCut", "mirror_l", 18.0), ("MirrorRightCut", "mirror_r", 18.0), ("RearViewMirrorCut", "mirror_rear", 12.0)]:
    add(f'''
[node name="{name}" type="PartCutter" parent="."]
parts = {parts(key)}
cut_box = {aabb(-1.3, 0.5, -0.5, 1.3, 2.2, 1.5)}
whole_parts = true

[node name="CarMirror" type="CarMirror" parent="{name}"]
fov = {fov}
''')

# Tail lamps: the red lens and its lit inner are one tall unit; stacked, the top is the tail /
# brake light, the middle the indicator, the bottom the reversing light.
bands = [("Tail", 1.15, 1.27), ("Indicator", 1.04, 1.15), ("Reverse", 0.92, 1.04)]
for side, sx, lens, inner in [("Left", 1, "tail_l", "tail_emiss_l"), ("Right", -1, "tail_r", "tail_emiss_r")]:
    for band, y0, y1 in bands:
        x0, x1 = (0.6, 0.86) if sx > 0 else (-0.86, -0.6)
        add(f'''
[node name="Rear{band}{side}Cut" type="PartCutter" parent="."]
parts = {parts(lens, inner)}
cut_box = {aabb(x0, y0, -2.5, x1, y1, -2.2)}
''')

add(f'''
[node name="HeadlightLeft" type="CarLight" parent="."]
transform = {at(0.58, 1.02, 2.2)}
kind = 0
parts = {parts("head_l", "head_r")}
cast = 1
light_range = 65.0
light_energy = 4.5
spot_angle = 34.0
direction = Vector3(0, -0.06, 1)
shadows = true
color = Color(0.95, 0.97, 1, 1)
glow = 3.0

[node name="HeadlightRight" type="CarLight" parent="."]
transform = {at(-0.58, 1.02, 2.2)}
kind = 0
cast = 1
light_range = 65.0
light_energy = 4.5
spot_angle = 34.0
direction = Vector3(0, -0.06, 1)
shadows = true
color = Color(0.95, 0.97, 1, 1)

[node name="HighBeam" type="CarLight" parent="."]
transform = {at(0, 1.02, 2.25)}
kind = 1
cast = 1
light_range = 150.0
light_energy = 6.5
spot_angle = 20.0
direction = Vector3(0, -0.015, 1)
color = Color(0.95, 0.97, 1, 1)

[node name="TailBrakeLights" type="CarLight" parent="."]
transform = {at(0, 1.2, -2.45)}
kind = 2
parts = {nodes("RearTailLeftCut/Piece", "RearTailLeftCut/Piece2", "RearTailRightCut/Piece", "RearTailRightCut/Piece2")}
color = Color(1, 0.06, 0.03, 1)
glow = 5.0
cast = 2
light_range = 3.0
light_energy = 1.3

[node name="ThirdBrakeLight" type="CarLight" parent="."]
transform = {at(0, 1.77, -2.4)}
kind = 3
parts = {parts("third_brake")}
color = Color(1, 0.05, 0.03, 1)
glow = 5.0

[node name="ReverseLights" type="CarLight" parent="."]
transform = {at(0, 0.98, -2.45)}
kind = 4
parts = {nodes("RearReverseLeftCut/Piece", "RearReverseLeftCut/Piece2", "RearReverseRightCut/Piece", "RearReverseRightCut/Piece2")}
color = Color(1, 1, 0.95, 1)
glow = 4.0
cast = 1
direction = Vector3(0, -0.3, -1)
light_range = 11.0
light_energy = 1.8
spot_angle = 55.0
''')
for side, s, kind, keys in [("Left", 1, 5, ("ind_l1", "ind_l2", "ind_l3", "ind_l4")), ("Right", -1, 6, ("ind_r1", "ind_r2", "ind_r3", "ind_r4"))]:
    add(f'''
[node name="FrontIndicator{side}" type="CarLight" parent="."]
transform = {at(s * 0.74, 1.02, 2.12)}
kind = {kind}
parts = {parts(*keys)}
color = Color(1, 0.55, 0.05, 1)
glow = 6.0
cast = 2
light_range = 1.6
light_energy = 1.0

[node name="RearIndicator{side}" type="CarLight" parent="."]
transform = {at(s * 0.74, 1.1, -2.45)}
kind = {kind}
parts = {nodes(f"RearIndicator{side}Cut/Piece", f"RearIndicator{side}Cut/Piece2")}
color = Color(1, 0.55, 0.05, 1)
glow = 6.0
cast = 2
light_range = 1.6
light_energy = 0.9
''')

# Openings: the driver's door (its skin, the door's side of the interior trim and the mirror;
# its window rides in it), both front windows, the bonnet (cut from the body) and the
# top-hinged tailgate with its glass, spoiler and third brake light.
add(f'''
[node name="DoorTrimCut" type="PartCutter" parent="."]
parts = {parts("int_a", "int_b", "int_c", "leather", "leather_perf")}
cut_box = {aabb(0.7, 0.38, -0.33, 0.97, 1.4, 0.8)}

[node name="BonnetCut" type="PartCutter" parent="."]
transform = {at(0, 1.34, 1.0)}
parts = {parts("body")}
cut_box = {aabb(-0.84, 1.17, 1.02, 0.84, 1.46, 2.33)}

[node name="TailgateTrimCut" type="PartCutter" parent="."]
parts = {parts("int_a", "int_b", "int_c", "body")}
cut_box = {aabb(-0.66, 0.78, -2.62, 0.66, 1.9, -2.3)}

[node name="DriverDoor" type="CarOpening" parent="."]
kind = 4
parts = Array[NodePath]([{path("door_fl")}, NodePath("../DoorTrimCut"), NodePath("../MirrorLeftCut")])
pivot = Vector3(0.9, 1.0, 0.79)
axis = Vector3(0, 1, 0)
angle = -64.0

[node name="DriverWindow" type="CarOpening" parent="."]
kind = 0
parts = {parts("glass_fl")}
follow = NodePath("../DriverDoor")
slide = Vector3(0.02, -0.46, 0)

[node name="PassengerWindow" type="CarOpening" parent="."]
kind = 1
parts = {parts("glass_fr")}
slide = Vector3(-0.02, -0.46, 0)

[node name="Bonnet" type="CarOpening" parent="."]
kind = 2
parts = {nodes("BonnetCut/Piece")}
pivot = Vector3(0, 1.34, 1.0)
angle = -55.0

[node name="Tailgate" type="CarOpening" parent="."]
kind = 3
parts = Array[NodePath]([{path("tail_lower")}, {path("tail_strip")}, {path("tail_glass")}, {path("tail_spoiler")}, {path("third_brake")}, NodePath("../TailgateTrimCut")])
pivot = Vector3(0, 1.9, -2.27)
angle = 75.0
''')

# The shift lever on the console (P R N D, the S gate to the side: Q / E in D), the pedals.
add(f'''
[node name="SelectorCut" type="PartCutter" parent="."]
transform = {at(0.03, 0.99, 0.25)}
parts = {parts("int_b", "int_c")}
cut_box = {aabb(-0.005, 1.025, 0.2, 0.095, 1.17, 0.32)}

[node name="GearLever" type="GearLever" parent="."]
parts = {nodes("SelectorCut/Piece", "SelectorCut/Piece2")}
pivot = Vector3(0.03, 0.99, 0.25)
pattern = "P/R/N/D"
side_angle = 9.0
throw_angle = 10.0

[node name="BrakePedal" type="PedalMover" parent="."]
source = 1
parts = {parts("chassis", "floor")}
cut_box = {aabb(0.34, 0.66, 0.9, 0.46, 0.8, 1.02)}
pivot = Vector3(0.4, 1.02, 1.06)
travel = -16.0

[node name="ThrottlePedal" type="PedalMover" parent="."]
source = 0
parts = {parts("int_c", "floor", "chassis")}
cut_box = {aabb(0.19, 0.68, 0.8, 0.27, 0.84, 0.97)}
pivot = Vector3(0.23, 1.0, 1.0)
travel = -12.0
''')

# The screens: the digital cluster and the centre touchscreen (which is also the radio).
add(f'''
[node name="ClusterDisplay" type="DigitalDisplay" parent="."]
display = {path("cluster")}
layout = 0
resolution = Vector2i(1056, 400)
accent = Color(0.95, 0.7, 0.35, 1)
title = "LAND CRUISER"
flip_y = true

[node name="CentreDisplay" type="DigitalDisplay" parent="."]
display = {path("screen")}
layout = 1
resolution = Vector2i(1056, 400)
accent = Color(0.3, 0.85, 0.8, 1)
title = "TOYOTA"
flip_y = true
rear_camera = true

[node name="CarRadio" type="CarRadio" parent="."]
position = Vector3(0.011, 1.348, 0.5)
rotation = Vector3(0.171, 0, 0)
head_unit = false

[node name="CarAudio" type="CarAudio" parent="."]
sound_folder = "res://audio/car"
engine_position = Vector3(0, 0.95, 1.8)
turbo_whistle = 0.35

[node name="CabinLightFront" type="CabinLight" parent="."]
transform = {at(0, 1.45, 0.0)}
energy = 0.8

[node name="CabinLightRear" type="CabinLight" parent="."]
transform = {at(0, 1.45, -1.2)}
energy = 0.5

[node name="DriverHead" type="Marker3D" parent="."]
position = Vector3(0.4, 1.45, -0.23)
''')

for name, side, z, steer in [("FL", 1, AXLE_Z, True), ("FR", -1, AXLE_Z, True), ("RL", 1, -AXLE_Z, False), ("RR", -1, -AXLE_Z, False)]:
    add(f'''
[node name="{name}" type="VehicleWheel3D" parent="."]
position = Vector3({side * WHEEL_X:.4g}, {MOUNT_Y:.4g}, {z:.4g})
use_as_traction = true
{"use_as_steering = true" if steer else ""}
wheel_radius = {RADIUS}
wheel_rest_length = {REST}
suspension_travel = {TRAVEL}
suspension_max_force = 34000.0

[node name="WheelMeshes" type="WheelMeshes" parent="{name}" node_paths=PackedStringArray("model")]
model = NodePath("../../Model")
hub = Vector3({side * WHEEL_X:.4g}, {WHEEL_Y:.4g}, {z:.4g})
search_radius = 0.12
''')

open("game/cars/lc250.tscn", "w").write("\n".join(out))
print("wrote game/cars/lc250.tscn")
