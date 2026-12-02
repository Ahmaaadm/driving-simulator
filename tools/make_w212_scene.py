#!/usr/bin/env python3
"""Writes game/cars/w212.tscn: a 2014 Mercedes-Benz E 400 (W212 facelift, AMG Line), on the
Sketchfab model in game/models/w212 (CC-BY, Peter_D). The model faces -Z, so it is turned half
round and moved 5 cm back to centre it between the axles; positions below are car space
(+X left, +Y up, +Z forward), measured on the model. Its parts are mostly separate: doors,
bonnet, boot lid, wheels, steering wheel, the needles (pivoted at their dial centres), the
pedals (pivoted at their hinges) and both wipers (at their spindles). Run from the repo root:
    python3 tools/make_w212_scene.py"""

ROOT = "Sketchfab_model/fbx_merge_fbx/Object_2/RootNode/Root/Body/"
BODY = ROOT + "mesh_Body/Object_120/"
DOOR_FL = ROOT + "DoorFL/mesh_DoorFL/Object_24/"
P = {
    "gauge_speed": ROOT + "Gauge_Speed", "gauge_rpm": ROOT + "Gauge_RPM", "gauge_temp": ROOT + "Gauge_Temp", "gauge_fuel": ROOT + "Gauge_Fuel",
    "steering": ROOT + "SteeringWheel", "hood": ROOT + "Hood", "trunk": ROOT + "Trunk",
    "wiper_driver": ROOT + "Wipper1", "wiper_passenger": ROOT + "Wipper2",
    "throttle": ROOT + "Pedal001", "brake": ROOT + "Pedal002", "parking": ROOT + "Pedal003",
    "door_body": DOOR_FL + "mesh_DoorFL_mat_body_0", "door_rubber": DOOR_FL + "mesh_DoorFL_mat_rubber_0", "door_plastic": DOOR_FL + "mesh_DoorFL_mat_plastic_0",
    "door_chrome": DOOR_FL + "mesh_DoorFL_mat_chrome_0", "door_lights": DOOR_FL + "mesh_DoorFL_mat_lights_0", "door_leather": DOOR_FL + "mesh_DoorFL_mat_leather_0",
    "door_panel": DOOR_FL + "mesh_DoorFL_mat_inside_panel_0", "door_salon": DOOR_FL + "mesh_DoorFL_mat_salon_0", "glass_fl": DOOR_FL + "mesh_DoorFL_mat_glass_0",
    "glass_fr": ROOT + "DoorFR/mesh_DoorFR/Object_36/mesh_DoorFR_mat_glass_0",
    "door_fr_chrome": ROOT + "DoorFR/mesh_DoorFR/Object_36/mesh_DoorFR_mat_chrome_0",
    "door_fr_lights": ROOT + "DoorFR/mesh_DoorFR/Object_36/mesh_DoorFR_mat_lights_0",
    "lights": BODY + "mesh_Body_mat_lights_0", "lights_glass": BODY + "mesh_Body_mat_lights_glass_0", "lights_glass2": BODY + "mesh_Body_mat_lights_glass2_0",
    "trunk_lights": ROOT + "Trunk/mesh_Trunk/Object_76/mesh_Trunk_mat_lights_0",
    "trunk_glass": ROOT + "Trunk/mesh_Trunk/Object_76/mesh_Trunk_mat_lights_glass_0",
    "trunk_glass2": ROOT + "Trunk/mesh_Trunk/Object_76/mesh_Trunk_mat_lights_glass2_0",
    "inside_panel": BODY + "mesh_Body_mat_inside_panel_0", "salon": BODY + "mesh_Body_mat_salon_0", "body_glass": BODY + "mesh_Body_mat_glass_0",
    "body_chrome": BODY + "mesh_Body_mat_chrome_0", "body_plastic": BODY + "mesh_Body_mat_plastic_0",
}
def path(key):
    return f'NodePath("../Model/{P[key]}")'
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

WHEEL_X, WHEEL_Y, AXLE_Z, RADIUS = 0.80, 0.33, 1.43, 0.33
REST, TRAVEL = 0.22, 0.18
MOUNT_Y = WHEEL_Y + REST - 0.1

add('''[gd_scene format=3]

[ext_resource type="PackedScene" path="res://models/w212/scene.gltf" id="1_model"]

[sub_resource type="BoxShape3D" id="BoxShape3D_body"]
size = Vector3(1.84, 0.7, 4.84)

[sub_resource type="BoxShape3D" id="BoxShape3D_cabin"]
size = Vector3(1.46, 0.44, 2.5)
''')

# 2014 E 400 (W212 facelift): M276 3.0 V6 biturbo 245 kW at 5250-6000, 480 N·m 1600-4000,
# 7G-TRONIC PLUS, rear-wheel drive, ~1770 kg, 0-100 5.2 s, governed 250 km/h, 80 L.
add('''
[node name="E400" type="CarController"]
mass = 1770.0
center_of_mass_mode = 1
center_of_mass = Vector3(0, 0.47, 0.08)
continuous_cd = true
linear_damp_mode = 1
angular_damp_mode = 1
angular_damp = 0.05
idle_rpm = 650.0
warmup_rpm = 1250.0
redline_rpm = 6300.0
engine_inertia = 0.17
torque_curve = PackedVector2Array(1000, 330, 1600, 480, 4000, 480, 5250, 445, 6000, 390, 6300, 360)
gear_ratios = PackedFloat64Array(4.377, 2.859, 1.921, 1.368, 1.0, 0.82, 0.728)
reverse_ratio = 3.416
final_drive = 2.65
turbo_lag = 0.35
max_brake_force = 19500.0
handbrake_force = 7500.0
max_steer_angle = 36.0
spring_rate = 42000.0
damper_bump = 3400.0
damper_rebound = 4600.0
anti_roll_front = 22000.0
anti_roll_rear = 12000.0
drag_coefficient = 0.26
frontal_area = 2.25
front_grip = 1.1
rear_grip = 1.3
shift_time = 0.18
wheel_inertia = 1.2
brake_mass = 8.0
converter_stall_rpm = 2200.0
speed_limit_kmh = 250.0
mirror_reverse_dip = true
parking_sensors = true
radiator = 800.0
engine_heat_capacity = 65000.0
tank_size = 80.0
tyre_pressure = 2.5
seats = 5
cargo_capacity = 110.0
oil_capacity = 6.5
automatic_only = true

[node name="Model" parent="." instance=ExtResource("1_model")]
transform = Transform3D(-1, 0, 0, 0, 1, 0, 0, 0, -1, 0, 0, -0.05)

[node name="BodyCollision" type="CollisionShape3D" parent="."]
position = Vector3(0, 0.57, -0.1)
shape = SubResource("BoxShape3D_body")

[node name="CabinCollision" type="CollisionShape3D" parent="."]
position = Vector3(0, 1.13, -0.4)
shape = SubResource("BoxShape3D_cabin")
''')

# The model's own steering wheel turns about its node's origin, along the raked column.
add(f'''
[node name="SteeringWheelRotator" type="SteeringWheelRotator" parent="Model/{P["steering"]}"]
lock_degrees = 900.0
axis = Vector3(0, 0.37, -0.93)
''')

# The needles, each pivoted at its dial's centre (resting at zero): speedometer 0-260 km/h,
# rev counter 0-8000, fuel (empty -> full upward on the left half) and coolant (40 -> 120
# upward on the right half) of the left dial.
for key, source, maxv, angle, minv in [("gauge_speed", 0, 260.0, 235.0, 0.0), ("gauge_rpm", 1, 8000.0, 225.0, 0.0), ("gauge_fuel", 3, 1.0, 62.0, 0.0), ("gauge_temp", 2, 120.0, -62.0, 40.0)]:
    add(f'''
[node name="GaugeNeedle" type="GaugeNeedle" parent="Model/{P[key]}"]
source = {source}
min_value = {minv}
max_value = {maxv}
min_angle = 0.0
max_angle = {angle}
axis = Vector3(0, 0, -1)
''')

# Mirrors: both door mirrors' glass (the doors' chrome meshes), the rear-view mirror's face.
add(f'''
[node name="MirrorLeftCut" type="PartCutter" parent="."]
parts = {parts("door_chrome")}
cut_box = {aabb(0.89, 0.95, 0.4, 1.08, 1.08, 0.5)}

[node name="CarMirror" type="CarMirror" parent="MirrorLeftCut"]
fov = 18.0

[node name="MirrorRightCut" type="PartCutter" parent="."]
parts = {parts("door_fr_chrome")}
cut_box = {aabb(-1.08, 0.95, 0.4, -0.89, 1.08, 0.5)}

[node name="CarMirror" type="CarMirror" parent="MirrorRightCut"]
fov = 18.0

[node name="RearViewMirrorCut" type="PartCutter" parent="."]
parts = {parts("inside_panel", "body_glass", "body_chrome", "body_plastic")}
cut_box = {aabb(-0.115, 1.19, 0.226, 0.145, 1.285, 0.256)}

[node name="CarMirror" type="CarMirror" parent="RearViewMirrorCut"]
fov = 12.0
''')

# Lamps, cut by function from the body's and the boot lid's light meshes.
def cut(name, keys, box):
    add(f'''
[node name="{name}" type="PartCutter" parent="."]
parts = {parts(*keys)}
cut_box = {aabb(*box)}
''')
for side, s in [("Left", 1), ("Right", -1)]:
    def x(a, b):
        return (a, b) if s > 0 else (-b, -a)
    cut(f"Headlamp{side}Cut", ("lights", "lights_glass"), (x(0.42, 0.9)[0], 0.52, 1.85, x(0.42, 0.9)[1], 0.725, 2.5))
    cut(f"FrontIndicator{side}Cut", ("lights", "lights_glass"), (x(0.42, 0.9)[0], 0.725, 1.85, x(0.42, 0.9)[1], 0.83, 2.5))
    cut(f"TailOuter{side}Cut", ("lights", "lights_glass", "lights_glass2"), (x(0.62, 0.92)[0], 0.785, -2.6, x(0.62, 0.92)[1], 0.96, -2.05))
    cut(f"RearIndicator{side}Cut", ("lights", "lights_glass", "lights_glass2"), (x(0.62, 0.92)[0], 0.68, -2.6, x(0.62, 0.92)[1], 0.785, -2.05))
    cut(f"TailInner{side}Cut", ("trunk_lights", "trunk_glass", "trunk_glass2"), (x(0.38, 0.66)[0], 0.785, -2.6, x(0.38, 0.66)[1], 0.96, -2.2))
    cut(f"Reverse{side}Cut", ("trunk_lights", "trunk_glass", "trunk_glass2"), (x(0.38, 0.66)[0], 0.68, -2.6, x(0.38, 0.66)[1], 0.785, -2.2))
cut("ThirdBrakeCut", ("lights",), (-0.4, 1.0, -2.1, 0.4, 1.16, -1.6))

add(f'''
[node name="HeadlightLeft" type="CarLight" parent="."]
transform = {at(0.68, 0.64, 2.2)}
kind = 0
parts = {nodes("HeadlampLeftCut", "HeadlampRightCut")}
cast = 1
light_range = 65.0
light_energy = 4.5
spot_angle = 33.0
direction = Vector3(0, -0.06, 1)
shadows = true
color = Color(0.95, 0.97, 1, 1)
glow = 3.0

[node name="HeadlightRight" type="CarLight" parent="."]
transform = {at(-0.68, 0.64, 2.2)}
kind = 0
cast = 1
light_range = 65.0
light_energy = 4.5
spot_angle = 33.0
direction = Vector3(0, -0.06, 1)
shadows = true
color = Color(0.95, 0.97, 1, 1)

[node name="HighBeam" type="CarLight" parent="."]
transform = {at(0, 0.66, 2.3)}
kind = 1
cast = 1
light_range = 150.0
light_energy = 6.5
spot_angle = 20.0
direction = Vector3(0, -0.015, 1)
color = Color(0.95, 0.97, 1, 1)

[node name="TailBrakeLights" type="CarLight" parent="."]
transform = {at(0, 0.86, -2.4)}
kind = 2
parts = {nodes("TailOuterLeftCut", "TailOuterRightCut", "TailInnerLeftCut", "TailInnerRightCut")}
color = Color(1, 0.06, 0.03, 1)
glow = 5.0
cast = 2
light_range = 2.8
light_energy = 1.2

[node name="ThirdBrakeLight" type="CarLight" parent="."]
transform = {at(0, 1.08, -1.9)}
kind = 3
parts = {nodes("ThirdBrakeCut")}
color = Color(1, 0.05, 0.03, 1)
glow = 5.0

[node name="ReverseLights" type="CarLight" parent="."]
transform = {at(0, 0.74, -2.45)}
kind = 4
parts = {nodes("ReverseLeftCut", "ReverseRightCut")}
color = Color(1, 1, 0.95, 1)
glow = 4.0
cast = 1
direction = Vector3(0, -0.3, -1)
light_range = 10.0
light_energy = 1.6
spot_angle = 55.0
''')
for side, s, kind, mirror in [("Left", 1, 5, "door_lights"), ("Right", -1, 6, "door_fr_lights")]:
    add(f'''
[node name="FrontIndicator{side}" type="CarLight" parent="."]
transform = {at(s * 0.75, 0.77, 2.15)}
kind = {kind}
parts = Array[NodePath]([NodePath("../FrontIndicator{side}Cut"), {path(mirror)}])
color = Color(1, 0.55, 0.05, 1)
glow = 6.0
cast = 2
light_range = 1.4
light_energy = 1.0

[node name="RearIndicator{side}" type="CarLight" parent="."]
transform = {at(s * 0.75, 0.73, -2.4)}
kind = {kind}
parts = {nodes(f"RearIndicator{side}Cut")}
color = Color(1, 0.55, 0.05, 1)
glow = 6.0
cast = 2
light_range = 1.4
light_energy = 0.9
''')

# Openings: the driver's door (the model's door, with its mirror; its window rides in it),
# the front windows, the bonnet (hinged at the screen) and the boot lid (with its lamps).
add(f'''
[node name="DriverDoor" type="CarOpening" parent="."]
kind = 4
parts = Array[NodePath]([{path("door_body")}, {path("door_rubber")}, {path("door_plastic")}, {path("door_chrome")}, {path("door_lights")}, {path("door_leather")}, {path("door_panel")}, {path("door_salon")}, NodePath("../MirrorLeftCut")])
pivot = Vector3(0.93, 0.7, 0.83)
axis = Vector3(0, 1, 0)
angle = -64.0

[node name="DriverWindow" type="CarOpening" parent="."]
kind = 0
parts = {parts("glass_fl")}
follow = NodePath("../DriverDoor")
slide = Vector3(0.02, -0.42, 0)

[node name="PassengerWindow" type="CarOpening" parent="."]
kind = 1
parts = {parts("glass_fr")}
slide = Vector3(-0.02, -0.42, 0)

[node name="Bonnet" type="CarOpening" parent="."]
kind = 2
parts = {parts("hood")}
pivot = Vector3(0, 0.95, 0.79)
angle = -55.0

[node name="Trunk" type="CarOpening" parent="."]
kind = 3
parts = Array[NodePath]([{path("trunk")}, NodePath("../ReverseLeftCut"), NodePath("../ReverseRightCut"), NodePath("../TailInnerLeftCut"), NodePath("../TailInnerRightCut")])
pivot = Vector3(0, 1.03, -1.84)
angle = 62.0
''')

# DIRECT SELECT: the selector is the stalk right of the column (up R, down D, P a button),
# cut from the dash; the pedals and the foot parking brake on their hinges; the wipers.
add(f'''
[node name="SelectorCut" type="PartCutter" parent="."]
transform = {at(0.25, 0.85, 0.46)}
parts = {parts("inside_panel", "salon")}
cut_box = {aabb(0.07, 0.815, 0.4, 0.245, 0.885, 0.53)}

[node name="GearLever" type="GearLever" parent="."]
parts = {nodes("SelectorCut")}
pivot = Vector3(0.270, 0.835, 0.450)
pattern = "R,N,D"
side_angle = 9.0
throw_angle = 0.0

[node name="ThrottlePedal" type="PedalMover" parent="."]
source = 0
parts = {parts("throttle")}
pivot = Vector3(0.245, 0.271, 0.792)
travel = 13.0

[node name="BrakePedal" type="PedalMover" parent="."]
source = 1
parts = {parts("brake")}
pivot = Vector3(0.399, 0.555, 0.924)
travel = -18.0

[node name="ParkingBrakePedal" type="PedalMover" parent="."]
source = 3
parts = {parts("parking")}
pivot = Vector3(0.669, 0.546, 1.0)
travel = -22.0

[node name="WiperDriver" type="WiperArm" parent="."]
parts = {parts("wiper_driver")}
pivot = Vector3(0.666, 0.917, 0.878)
axis = Vector3(0, 0.88, 0.47)
angle = -78.0

[node name="WiperPassenger" type="WiperArm" parent="."]
parts = {parts("wiper_passenger")}
pivot = Vector3(-0.031, 0.975, 0.945)
axis = Vector3(0, 0.88, 0.47)
angle = -78.0
''')

# The COMAND screen is printed on the dash: a live one goes over it; the radio plays through it.
add(f'''
[node name="CentreDisplay" type="DigitalDisplay" parent="."]
transform = {at(-0.004, 0.928, 0.588)}
layout = 1
resolution = Vector2i(960, 384)
screen_size = Vector2(0.172, 0.069)
accent = Color(0.55, 0.75, 1, 1)
title = "Mercedes-Benz"

[node name="CarRadio" type="CarRadio" parent="."]
position = Vector3(-0.004, 0.928, 0.585)
head_unit = false

[node name="CarAudio" type="CarAudio" parent="."]
sound_folder = "res://audio/mercedes"
engine_position = Vector3(0, 0.6, 1.7)
turbo_whistle = 0.2

[node name="CabinLightFront" type="CabinLight" parent="."]
transform = {at(0, 1.05, 0.0)}
energy = 0.75

[node name="CabinLightRear" type="CabinLight" parent="."]
transform = {at(0, 1.05, -1.0)}
energy = 0.45

[node name="DriverHead" type="Marker3D" parent="."]
position = Vector3(0.36, 1.15, -0.18)
''')

for name, side, z, steer in [("FL", 1, AXLE_Z, True), ("FR", -1, AXLE_Z, True), ("RL", 1, -AXLE_Z, False), ("RR", -1, -AXLE_Z, False)]:
    traction = "" if steer else "use_as_traction = true\n"
    add(f'''
[node name="{name}" type="VehicleWheel3D" parent="."]
position = Vector3({side * WHEEL_X:.4g}, {MOUNT_Y:.4g}, {z:.4g})
{traction}{"use_as_steering = true" if steer else ""}
wheel_radius = {RADIUS}
wheel_rest_length = {REST}
suspension_travel = {TRAVEL}
suspension_max_force = 26000.0

[node name="WheelMeshes" type="WheelMeshes" parent="{name}" node_paths=PackedStringArray("model")]
model = NodePath("../../Model")
hub = Vector3({side * WHEEL_X:.4g}, {WHEEL_Y:.4g}, {z:.4g})
search_radius = 0.1
''')

open("game/cars/w212.tscn", "w").write("\n".join(out))
print("wrote game/cars/w212.tscn")
