#!/usr/bin/env python3
"""Writes game/cars/saveiro.tscn: the 2022 Volkswagen Saveiro 1.6 Robust (single cab pickup),
built on the Sketchfab model in game/models/saveiro (CC-BY-NC-SA, Ddiaz Design). The model is
stored at 1/100 scale with the front toward +Z and the left side toward +X (car space), so it is
used scaled x100 as is. Unlike the other cars its parts are separate meshes (doors, windows,
tailgate, steering wheel, wheels, pedals); the gear lever, handbrake, mirrors, lamps and bonnet
are cut out of the shared meshes. All positions were measured on the model (vertex fits and ray
picks). Run from the repo root: python3 tools/make_saveiro_scene.py"""

ROOT = "../Model/Sketchfab_model/FINAL_MODEL_22R_fbx/RootNode/"
P = {
    "body_paint": "EXTERIOR/EXT BODY/Ext Body#Car Paint/Ext Body#Car Paint_CarPaint_0",
    "head_bulbs": "EXTERIOR/EXT BODY/Ext Headlight#Bulbs/Ext Headlight#Bulbs_bulbs_0",
    "head_orange": "EXTERIOR/EXT BODY/Ext Headlight#Glass Orange/Ext Headlight#Glass Orange_orange_0",
    "head_drl": "EXTERIOR/EXT BODY/Ext Headlight#Glow DRL/Ext Headlight#Glow DRL_Chrome_Glow_0",
    "tail_chrome": "EXTERIOR/EXT BODY/Tailights#Chrome Squares AR/Tailights#Chrome Squares AR_SQ_Chrome_0",
    "tail_glow": "EXTERIOR/EXT BODY/Tailights#Glow Red/Tailights#Glow Red_emiss_0",
    "tail_atlas": "EXTERIOR/EXT BODY/Tailights#Material Atlas AR/Tailights#Material Atlas AR_Atlas_0",
    "door_limiter_fl": "EXTERIOR/EXT BODY/EXT DOOR LIMITER FL/Ext Door Limiter FL#Material Atlas/Ext Door Limiter FL#Material Atlas_Atlas_0",
    "door_fl_glass": "EXTERIOR/EXT DOORS/EXT DOOR FL/Ext Door FL Window#Glass Windows/Ext Door FL Window#Glass Windows_windows_0",
    "door_fl_paint": "EXTERIOR/EXT DOORS/EXT DOOR FL/Ext Door FL#Car Paint/Ext Door FL#Car Paint_CarPaint_0",
    "door_fl_atlas": "EXTERIOR/EXT DOORS/EXT DOOR FL/Ext Door FL#Material Atlas/Ext Door FL#Material Atlas_Atlas_0",
    "door_fr_glass": "EXTERIOR/EXT DOORS/EXT DOOR FR/Ext Door FR Window#Glass Windows/Ext Door FR Window#Glass Windows_windows_0",
    "door_fr_atlas": "EXTERIOR/EXT DOORS/EXT DOOR FR/Ext Door FR#Material Atlas/Ext Door FR#Material Atlas_Atlas_0",
    "lid_paint": "EXTERIOR/EXT TRUNK/EXT TRUNK LID/Ext Trunk Lid#Car Paint/Ext Trunk Lid#Car Paint_CarPaint_0",
    "lid_atlas": "EXTERIOR/EXT TRUNK/EXT TRUNK LID/Ext Trunk Lid#Material Atlas/Ext Trunk Lid#Material Atlas_Atlas_0",
    "lid_plastic": "EXTERIOR/EXT TRUNK/EXT TRUNK LID/Ext Trunk Lid#Plastic Raw/Ext Trunk Lid#Plastic Raw_plasatic_0",
    "lid_glow": "EXTERIOR/EXT TRUNK/EXT TRUNK LID/Ext Trunk#Glow DRL/Ext Trunk#Glow DRL_Chrome_Glow_0",
    "sw_rough": "INTERIOR/INT BODY/INT STEERING WHEEL/Int SW#Leather Rough/Int SW#Leather Rough_Leaather_R_0",
    "sw_smooth": "INTERIOR/INT BODY/INT STEERING WHEEL/Int SW#Leather Smooth/Int SW#Leather Smooth_Leather_S_0",
    "sw_atlas": "INTERIOR/INT BODY/INT STEERING WHEEL/Int SW#Material Atlas/Int SW#Material Atlas_Atlas_0",
    "int_rough": "INTERIOR/INT BODY/Int#Leather Rough/Int#Leather Rough_Leaather_R_0",
    "int_atlas": "INTERIOR/INT BODY/Int#Material Atlas/Int#Material Atlas_Atlas_0",
    "int_pedal": "INTERIOR/INT BODY/Int#Pedal/Int#Pedal_pedal_0",
    "int_boot": "INTERIOR/INT BODY/Int#Leather Smooth/Int#Leather Smooth_Leather_S_0",
    "int_stitching": "INTERIOR/INT BODY/Int#Stitching/Int#Stitching_st_0",
    "int_door_fl_glass": "INTERIOR/INT DOORS/INT DOOR FL/Int Door FL Window#Glass Windows/Int Door FL Window#Glass Windows_windows_0",
    "int_door_fl_accent": "INTERIOR/INT DOORS/INT DOOR FL/Int Door FL#Accent 2/Int Door FL#Accent 2_TF_0",
    "int_door_fl_rough": "INTERIOR/INT DOORS/INT DOOR FL/Int Door FL#Leather Rough/Int Door FL#Leather Rough_Leaather_R_0",
    "int_door_fl_atlas": "INTERIOR/INT DOORS/INT DOOR FL/Int Door FL#Material Atlas/Int Door FL#Material Atlas_Atlas_0",
    "int_door_fl_sound_a": "INTERIOR/INT DOORS/INT DOOR FL/Int Door FL#Sound A/Int Door FL#Sound A_Sound_0",
    "int_door_fl_sound_b": "INTERIOR/INT DOORS/INT DOOR FL/Int Door FL#Sound B/Int Door FL#Sound B_Sound_0",
    "int_door_fr_glass": "INTERIOR/INT DOORS/INT DOOR FR/Int Door FR Window#Glass Windows/Int Door FR Window#Glass Windows_windows_0",
}
def np_(key):
    return f'NodePath("{ROOT}{P[key]}")'
def parts(*keys):
    return "Array[NodePath]([" + ", ".join(np_(k) for k in keys) + "])"
def aabb(x0, y0, z0, x1, y1, z1):
    return f"AABB({x0:.3f}, {y0:.3f}, {z0:.3f}, {x1 - x0:.3f}, {y1 - y0:.3f}, {z1 - z0:.3f})"
def v3(x, y, z):
    return f"Vector3({x:.4g}, {y:.4g}, {z:.4g})"
def at(x, y, z):
    return f"Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, {x:.4g}, {y:.4g}, {z:.4g})"

out = []
def add(text):
    out.append(text.strip("\n") + "\n")

# --- Measured geometry -------------------------------------------------------------------
# Steel 15" wheels (the Robust's), 0.595 m tyres. Front track 1.426, rear 1.486, wheelbase 2.752.
FRONT_X, REAR_X, WHEEL_Y, FRONT_Z, REAR_Z, RADIUS = 0.713, 0.743, 0.296, 1.376, -1.376, 0.2975
REST, TRAVEL = 0.22, 0.18
MOUNT_Y = WHEEL_Y + REST - 0.1  # static: springs ~10 cm down
STEER_CENTRE = (0.3343, 0.9192, 0.5156)  # the rim's centre (plane fit)
STEER_AXIS = (0.005, 0.418, -0.908)  # out of the wheel toward the driver: the column is raked 24.7 degrees
CLUSTER = (0.3335, 0.9238, 0.7942)  # between the two dials, on the dial face
FACE_N = (0.0, 0.43, -0.903)  # the dial face's normal, toward the driver
TILT = -0.4445  # rad: the dial face leans back 25.5 degrees

add('''[gd_scene format=3]

[ext_resource type="PackedScene" path="res://models/saveiro/scene.gltf" id="1_model"]

[sub_resource type="BoxShape3D" id="BoxShape3D_body"]
size = Vector3(1.68, 0.68, 4.4)

[sub_resource type="BoxShape3D" id="BoxShape3D_cabin"]
size = Vector3(1.34, 0.46, 1.3)

[sub_resource type="QuadMesh" id="QuadMesh_cluster"]
size = Vector2(0.29, 0.112)

[sub_resource type="StandardMaterial3D" id="Material_cluster"]
albedo_color = Color(0.012, 0.012, 0.015, 1)
roughness = 0.55

[sub_resource type="BoxMesh" id="BoxMesh_needle"]
size = Vector3(0.0022, 0.04, 0.0012)

[sub_resource type="CylinderMesh" id="CylinderMesh_hub"]
top_radius = 0.0045
bottom_radius = 0.0045
height = 0.003

[sub_resource type="StandardMaterial3D" id="Material_needle"]
albedo_color = Color(1, 0.12, 0.08, 1)
emission_enabled = true
emission = Color(1, 0.1, 0.06, 1)
emission_energy_multiplier = 0.6

[sub_resource type="StandardMaterial3D" id="Material_hub"]
albedo_color = Color(0.05, 0.05, 0.05, 1)
roughness = 0.4
''')

# --- The car ---------------------------------------------------------------------------
# 2022 Saveiro Robust 1.6 MSI (EA211, 16V): 110 hp at 5750, 161 N·m at 4000; front-wheel drive,
# open diff; ~1100 kg empty, 715 kg payload, 2 seats; 55 L tank; ABS, no stability control; steel
# wheels, drum brakes at the back; hydraulic power steering. Its 5-speed, clutch and flywheel
# are set like the old station wagon's (the manual cars' reference launch: a tall first gear
# that wants a careful balance of clutch and throttle).
add('''
[node name="Saveiro" type="CarController"]
mass = 1100.0
center_of_mass_mode = 1
center_of_mass = Vector3(0, 0.54, 0.28)
continuous_cd = true
linear_damp_mode = 1
angular_damp_mode = 1
angular_damp = 0.05
idle_rpm = 850.0
warmup_rpm = 1300.0
redline_rpm = 6250.0
engine_inertia = 0.13
engine_shake = 0.15
shift_time = 0.35
torque_curve = PackedVector2Array(1000, 112, 2000, 135, 3000, 150, 4000, 161, 5000, 156, 5750, 140, 6250, 122)
gear_ratios = PackedFloat64Array(3.29, 2.08, 1.45, 1.04, 0.72)
reverse_ratio = 3.14
final_drive = 2.78
max_brake_force = 11500.0
handbrake_force = 6000.0
max_steer_angle = 35.0
spring_rate = 30000.0
damper_bump = 2900.0
damper_rebound = 3800.0
anti_roll_front = 12000.0
anti_roll_rear = 4000.0
drag_coefficient = 0.36
frontal_area = 2.05
rear_grip = 1.12
wheel_inertia = 0.9
brake_mass = 5.0
radiator = 320.0
tank_size = 55.0
tyre_pressure = 2.2
seats = 2
cargo_capacity = 715.0
oil_capacity = 4.0

[node name="Model" parent="." instance=ExtResource("1_model")]
transform = Transform3D(100, 0, 0, 0, 100, 0, 0, 0, 100, 0, 0, 0)

[node name="BodyCollision" type="CollisionShape3D" parent="."]
position = Vector3(0, 0.62, -0.04)
shape = SubResource("BoxShape3D_body")

[node name="CabinCollision" type="CollisionShape3D" parent="."]
position = Vector3(0, 1.19, 0.2)
shape = SubResource("BoxShape3D_cabin")
''')

# Steering wheel: rim, spokes, airbag and its back cover (three meshes of their own), cut by a
# box turned to the wheel's plane so its origin is the wheel's centre.
cx, cy, cz = STEER_CENTRE
add(f'''
[node name="SteeringWheel" type="PartCutter" parent="."]
transform = {at(*STEER_CENTRE)}
parts = {parts("sw_rough", "sw_smooth", "sw_atlas")}
cut_box = {aabb(cx - 0.215, cy - 0.215, cz - 0.04, cx + 0.215, cy + 0.215, cz + 0.13)}
cut_tilt = Vector3(24.7, 0, 0)

[node name="SteeringWheelRotator" type="SteeringWheelRotator" parent="SteeringWheel"]
lock_degrees = 1080.0
axis = {v3(*STEER_AXIS)}
''')

# Mirrors: the door mirrors' glass is recessed 1 cm inside the housing's rim and turned 15
# degrees out, so it is cut by a thin box turned to the glass (the rim and the housing stay).
# Measured by a grid of ray picks across the glass: flat to 1 mm over 16 x 11 cm.
import math
GLASS_N = (-0.26, 0.064, -0.963)  # left glass normal, toward the driver
GLASS_C = (0.8694, 1.0098, 0.7138)
def glass_box(side):
    nx, ny, nz = GLASS_N[0] * side, GLASS_N[1], GLASS_N[2]
    cx, cy, cz = GLASS_C[0] * side, GLASS_C[1], GLASS_C[2]
    # in-plane axes: across (car's right-ish) and up
    rx, ry, rz = nz, 0.0, -nx
    rl = math.sqrt(rx * rx + rz * rz); rx, rz = rx / rl, rz / rl
    ux, uy, uz = ny * rz - nz * ry, nz * rx - nx * rz, nx * ry - ny * rx
    a, b = 0.004 * side, -0.008  # the glass's middle, from the fit
    x, y, z = cx + rx * a + ux * b, cy + ry * a + uy * b, cz + rz * a + uz * b
    hx, hy, hz = 0.081, 0.053, 0.0025
    tilt = f"Vector3({math.degrees(math.asin(ny)):.1f}, {math.degrees(math.atan2(-nx, -nz)):.1f}, 0)"
    if side < 0:
        # The right door's mirror isn't the left's mirror image: its glass sits 3 cm further in
        # and back and is turned 23 degrees, not 15 (measured by its own grid of ray picks:
        # 7.3 cm deeper across its 17 cm).
        x, y, z = -0.8401, 1.0029, 0.6896
        hx, hy, hz = 0.096, 0.053, 0.0065
        tilt = "Vector3(3.2, -23.3, 0)"
    return aabb(x - hx, y - hy, z - hz, x + hx, y + hy, z + hz), tilt
box_l, tilt_l = glass_box(1)
box_r, tilt_r = glass_box(-1)
add(f'''
[node name="MirrorLeftCut" type="PartCutter" parent="."]
parts = {parts("door_fl_atlas")}
cut_box = {box_l}
cut_tilt = {tilt_l}

[node name="CarMirror" type="CarMirror" parent="MirrorLeftCut"]
fov = 18.0

[node name="MirrorRightCut" type="PartCutter" parent="."]
parts = {parts("door_fr_atlas")}
cut_box = {box_r}
cut_tilt = {tilt_r}

[node name="CarMirror" type="CarMirror" parent="MirrorRightCut"]
fov = 18.0

[node name="RearViewMirrorCut" type="PartCutter" parent="."]
parts = {parts("int_atlas")}
cut_box = {aabb(-0.105, 1.215, 0.572, 0.105, 1.288, 0.586)}

[node name="CarMirror" type="CarMirror" parent="RearViewMirrorCut"]
fov = 12.0
''')

# Lamps: cut per side and function. The headlamp: projector (low beam) outboard, the DRL light
# guide around it (high beam), the orange indicator strip inboard. The vertical tail lamps:
# red tail / brake above, the reverse lamp (inner) and the indicator (outer) below.
def lamp_cut(name, mesh, box):
    add(f'''
[node name="{name}" type="PartCutter" parent="."]
parts = {parts(*mesh)}
cut_box = {aabb(*box)}
''')
for s, n in [(1, "Left"), (-1, "Right")]:
    def mx(a, b):
        return (a, b) if s > 0 else (-b, -a)
    x0, x1 = mx(0.5, 0.76)
    lamp_cut(f"LowBeam{n}Cut", ("head_bulbs",), (x0, 0.6, 1.7, x1, 0.8, 2.0))
    x0, x1 = mx(0.5, 0.76)
    lamp_cut(f"HighBeam{n}Cut", ("head_drl",), (x0, 0.6, 1.7, x1, 0.8, 2.0))
    x0, x1 = mx(0.36, 0.5)
    lamp_cut(f"FrontIndicator{n}Cut", ("head_orange",), (x0, 0.68, 1.9, x1, 0.76, 2.0))
    x0, x1 = mx(0.6, 0.79)
    lamp_cut(f"Tail{n}Cut", ("tail_glow",), (x0, 0.82, -2.2, x1, 1.0, -1.95))
    x0, x1 = mx(0.6, 0.69)
    lamp_cut(f"Reverse{n}Cut", ("tail_chrome",), (x0, 0.72, -2.2, x1, 0.82, -1.95))
    x0, x1 = mx(0.69, 0.79)
    lamp_cut(f"RearIndicator{n}Cut", ("tail_chrome",), (x0, 0.72, -2.2, x1, 0.82, -1.95))

add(f'''
[node name="HeadlightLeft" type="CarLight" parent="."]
transform = {at(0.63, 0.7, 1.85)}
kind = 0
parts = Array[NodePath]([NodePath("../LowBeamLeftCut/Piece"), NodePath("../LowBeamRightCut/Piece")])
cast = 1
light_range = 55.0
light_energy = 3.6
spot_angle = 32.0
direction = Vector3(0, -0.06, 1)
shadows = true
color = Color(1, 0.94, 0.82, 1)
glow = 3.0

[node name="HeadlightRight" type="CarLight" parent="."]
transform = {at(-0.63, 0.7, 1.85)}
kind = 0
cast = 1
light_range = 55.0
light_energy = 3.6
spot_angle = 32.0
direction = Vector3(0, -0.06, 1)
shadows = true
color = Color(1, 0.94, 0.82, 1)

[node name="HighBeam" type="CarLight" parent="."]
transform = {at(0, 0.7, 1.95)}
kind = 1
parts = Array[NodePath]([NodePath("../HighBeamLeftCut/Piece"), NodePath("../HighBeamRightCut/Piece")])
cast = 1
light_range = 130.0
light_energy = 5.5
spot_angle = 20.0
direction = Vector3(0, -0.015, 1)
color = Color(1, 0.95, 0.85, 1)
glow = 3.0

[node name="TailBrakeLights" type="CarLight" parent="."]
transform = {at(0, 0.9, -2.15)}
kind = 2
parts = Array[NodePath]([NodePath("../TailLeftCut/Piece"), NodePath("../TailRightCut/Piece")])
color = Color(1, 0.06, 0.03, 1)
glow = 5.0
cast = 2
light_range = 2.8
light_energy = 1.2

[node name="ReverseLights" type="CarLight" parent="."]
transform = {at(0, 0.77, -2.15)}
kind = 4
parts = Array[NodePath]([NodePath("../ReverseLeftCut/Piece"), NodePath("../ReverseRightCut/Piece")])
color = Color(1, 1, 0.95, 1)
glow = 4.0
cast = 1
direction = Vector3(0, -0.3, -1)
light_range = 10.0
light_energy = 1.6
spot_angle = 55.0
''')
for s, n, kind in [(1, "Left", 5), (-1, "Right", 6)]:
    add(f'''
[node name="FrontIndicator{n}" type="CarLight" parent="."]
transform = {at(s * 0.43, 0.72, 1.96)}
kind = {kind}
parts = Array[NodePath]([NodePath("../FrontIndicator{n}Cut/Piece")])
color = Color(1, 0.55, 0.05, 1)
glow = 6.0
cast = 2
light_range = 1.4
light_energy = 1.0

[node name="RearIndicator{n}" type="CarLight" parent="."]
transform = {at(s * 0.74, 0.77, -2.13)}
kind = {kind}
parts = Array[NodePath]([NodePath("../RearIndicator{n}Cut/Piece")])
color = Color(1, 0.55, 0.05, 1)
glow = 6.0
cast = 2
light_range = 1.4
light_energy = 0.9
''')

# Openings. The bonnet's shut lines run along the wings and narrow toward the lamps, so it is
# cut in two boxes. The driver's door is its own meshes (outside, trim, window, mirror); it swings on
# hinges at its front edge. Crank windows (the Robust's), the bonnet (cut out of the body paint,
# hinged at the screen) and the tailgate, which drops down on its bottom hinges.
add(f'''
[node name="BonnetCut" type="PartCutter" parent="."]
transform = {at(0, 0.975, 1.235)}
parts = {parts("body_paint")}
cut_box = {aabb(-0.665, 0.7, 1.235, 0.665, 1.06, 1.72)}

[node name="BonnetNoseCut" type="PartCutter" parent="."]
transform = {at(0, 0.975, 1.235)}
parts = {parts("body_paint")}
cut_box = {aabb(-0.59, 0.7, 1.72, 0.59, 1.06, 2.13)}

[node name="DriverDoor" type="CarOpening" parent="."]
kind = 4
parts = Array[NodePath]([{np_("door_fl_paint")}, {np_("door_fl_atlas")}, {np_("int_door_fl_accent")}, {np_("int_door_fl_rough")}, {np_("int_door_fl_atlas")}, {np_("int_door_fl_sound_a")}, {np_("int_door_fl_sound_b")}, {np_("door_limiter_fl")}, NodePath("../MirrorLeftCut")])
pivot = Vector3(0.79, 0.8, 0.95)
axis = Vector3(0, 1, 0)
angle = -64.0

[node name="DriverWindow" type="CarOpening" parent="."]
kind = 0
parts = Array[NodePath]([{np_("door_fl_glass")}, {np_("int_door_fl_glass")}])
follow = NodePath("../DriverDoor")
slide = Vector3(0.02, -0.42, 0)

[node name="PassengerWindow" type="CarOpening" parent="."]
kind = 1
parts = Array[NodePath]([{np_("door_fr_glass")}, {np_("int_door_fr_glass")}])
slide = Vector3(-0.02, -0.42, 0)

[node name="Bonnet" type="CarOpening" parent="."]
kind = 2
parts = Array[NodePath]([NodePath("../BonnetCut/Piece"), NodePath("../BonnetNoseCut/Piece")])
pivot = Vector3(0, 0.975, 1.235)
axis = Vector3(1, 0, 0)
angle = -52.0

[node name="Trunk" type="CarOpening" parent="."]
kind = 3
parts = Array[NodePath]([{np_("lid_paint")}, {np_("lid_atlas")}, {np_("lid_plastic")}, {np_("lid_glow")}])
pivot = Vector3(0, 0.53, -2.18)
axis = Vector3(1, 0, 0)
angle = -88.0
''')

# The gear lever: knob (its cap and leather sleeve) and shaft turn on the pivot deep in the
# console; the leather boot bends with them (fixed at its base, following fully at its neck); VW's MQ200 gate,
# reverse down to the right of 4th. The handbrake lever between the seats, the three pedals.
add(f'''
[node name="LeverCut" type="PartCutter" parent="."]
transform = {at(-0.007, 0.47, 0.447)}
parts = {parts("int_atlas", "int_rough")}
cut_box = {aabb(-0.045, 0.598, 0.4, 0.033, 0.70, 0.495)}

[node name="BootCut" type="PartCutter" parent="."]
parts = {parts("int_boot", "int_stitching")}
cut_box = {aabb(-0.075, 0.48, 0.36, 0.075, 0.625, 0.55)}

[node name="GearLever" type="GearLever" parent="."]
parts = Array[NodePath]([NodePath("../LeverCut/Piece"), NodePath("../LeverCut/Piece2")])
pivot = Vector3(-0.007, 0.47, 0.447)
pattern = "1,3,5/2,4,R"
side_angle = 9.0
throw_angle = 12.0
flex_parts = Array[NodePath]([NodePath("../BootCut")])
flex_bottom = 0.505
flex_top = 0.61

[node name="HandbrakeLever" type="PedalMover" parent="."]
source = 3
parts = {parts("int_rough", "int_atlas")}
cut_box = {aabb(-0.037, 0.402, 0.18, 0.037, 0.52, 0.385)}
pivot = Vector3(0, 0.405, 0.17)
travel = -16.0

[node name="ClutchPedal" type="PedalMover" parent="."]
source = 2
parts = {parts("int_pedal", "int_atlas")}
cut_box = {aabb(0.335, 0.38, 0.93, 0.405, 0.53, 1.01)}
pivot = Vector3(0.37, 0.74, 0.97)
travel = -24.0

[node name="BrakePedal" type="PedalMover" parent="."]
source = 1
parts = {parts("int_pedal", "int_atlas")}
cut_box = {aabb(0.225, 0.38, 0.94, 0.295, 0.53, 1.01)}
pivot = Vector3(0.26, 0.74, 0.97)
travel = -18.0

[node name="ThrottlePedal" type="PedalMover" parent="."]
source = 0
parts = {parts("int_pedal", "int_atlas")}
cut_box = {aabb(0.115, 0.385, 0.98, 0.178, 0.48, 1.075)}
pivot = Vector3(0.146, 0.74, 1.02)
travel = -13.0
''')

# The instrument cluster: the model's dials are painted (needles included), so working dials go
# over them in the same layout: rev counter left, speedometer right, coolant and fuel in the
# middle display, warning lamps under, arrows over.
cx, cy, cz = CLUSTER
nx, ny, nz = FACE_N
off = 0.0025
add(f'''
[node name="Cluster" type="Node3D" parent="."]
position = {v3(cx + nx * off, cy + ny * off, cz + nz * off)}
rotation = Vector3({TILT}, 3.14159, 0)

[node name="Backing" type="MeshInstance3D" parent="Cluster"]
position = Vector3(0, 0.004, -0.0005)
mesh = SubResource("QuadMesh_cluster")
surface_material_override/0 = SubResource("Material_cluster")
''')
def dial(name, pos, radius, maxv, step, label_every, unit, source, red=None, divisor=None, minv=0.0, min_angle=-135.0, max_angle=135.0, needle_scale=1.0):
    extra = ""
    if red is not None:
        extra += f"red_from = {red}\n"
    if divisor is not None:
        extra += f"label_divisor = {divisor}\n"
    add(f'''
[node name="{name}" type="GaugeDial" parent="Cluster"]
position = {v3(pos[0], pos[1], 0.001)}
radius = {radius}
min_value = {minv}
max_value = {maxv}
min_angle = {min_angle}
max_angle = {max_angle}
major_step = {step}
label_every = {label_every}
unit_text = "{unit}"
{extra}
[node name="NeedlePivot" type="Node3D" parent="Cluster/{name}"]
position = Vector3(0, 0, 0.003)

[node name="GaugeNeedle" type="GaugeNeedle" parent="Cluster/{name}/NeedlePivot"]
source = {source}
min_value = {minv}
max_value = {maxv}
min_angle = {min_angle}
max_angle = {max_angle}
axis = {v3(*FACE_N)}

[node name="Needle" type="MeshInstance3D" parent="Cluster/{name}/NeedlePivot"]
position = Vector3(0, {0.02 * needle_scale:.4f}, 0)
scale = Vector3(1, {needle_scale:.3f}, 1)
mesh = SubResource("BoxMesh_needle")
surface_material_override/0 = SubResource("Material_needle")

[node name="Hub" type="MeshInstance3D" parent="Cluster/{name}/NeedlePivot"]
transform = Transform3D(1, 0, 0, 0, 0, -1, 0, 1, 0, 0, 0, 0.002)
mesh = SubResource("CylinderMesh_hub")
surface_material_override/0 = SubResource("Material_hub")
''')
# Cluster space: +X is the car's right (the node is turned round), +Y up the face.
dial("Tachometer", (-0.0878, 0.0), 0.046, 8000.0, 1000.0, 1, "1/min x1000", 1, red=6250.0, divisor=1000.0, min_angle=-130.0, max_angle=130.0, needle_scale=1.05)
dial("Speedometer", (0.0879, 0.0), 0.046, 240.0, 20.0, 2, "km/h", 0, min_angle=-130.0, max_angle=130.0, needle_scale=1.05)
dial("Coolant", (0.0, 0.031), 0.0135, 130.0, 30.0, 1, "°C", 2, minv=40.0, min_angle=-110.0, max_angle=110.0, needle_scale=0.36)
dial("Fuel", (0.0, -0.006), 0.0135, 1.0, 0.5, 1, "FUEL", 3, minv=0.0, min_angle=-110.0, max_angle=110.0, needle_scale=0.36)
add(f'''
[node name="ClusterLamps" type="DashTelltales" parent="."]
position = {v3(cx + nx * 0.004, cy - 0.043, cz - 0.019)}
normal = {v3(*FACE_N)}
lamps = PackedStringArray("check", "charge", "oil", "brake", "abs", "tc", "esc", "headlights", "high_beam")
text_height = 0.0036

[node name="ArrowLamps" type="DashTelltales" parent="."]
position = {v3(cx + nx * 0.004, cy + 0.045, cz + 0.02)}
normal = {v3(*FACE_N)}
lamps = PackedStringArray("left", "right")
text_height = 0.006
gap = 0.1

[node name="DashIllumination" type="CarLight" parent="."]
transform = {at(cx, cy + 0.04, cz - 0.08)}
kind = 0
cast = 2
light_range = 0.12
light_energy = 0.04
color = Color(1, 0.4, 0.3, 1)

[node name="IgnitionKey" type="IgnitionKey" parent="."]
transform = {at(0.165, 0.802, 0.676)}
axis = Vector3(0.1, 0.34, -0.935)
''')

# Radio in the centre bezel; audio (a 1.6 four), cabin light, the driver's head.
add('''
[node name="CarRadio" type="CarRadio" parent="."]
position = Vector3(0, 0.855, 0.631)
rotation = Vector3(0.56, 0, 0)
width = 0.18
fascia = Vector2(0.21, 0.075)

[node name="CarAudio" type="CarAudio" parent="."]
sound_folder = "res://audio/car"
engine_position = Vector3(0, 0.65, 1.7)
turbo_whistle = 0.0

[node name="CabinLightFront" type="CabinLight" parent="."]
transform = Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 1.32, 0.3)
energy = 0.7

[node name="DriverHead" type="Marker3D" parent="."]
position = Vector3(0.33, 1.13, 0.0)
''')

for name, side, x, z, steer in [("FL", 1, FRONT_X, FRONT_Z, True), ("FR", -1, FRONT_X, FRONT_Z, True), ("RL", 1, REAR_X, REAR_Z, False), ("RR", -1, REAR_X, REAR_Z, False)]:
    add(f'''
[node name="{name}" type="VehicleWheel3D" parent="."]
position = {v3(side * x, MOUNT_Y, z)}
{"use_as_steering = true" if steer else ""}
{"use_as_traction = true" if steer else ""}
wheel_radius = {RADIUS}
wheel_rest_length = {REST}
suspension_travel = {TRAVEL}
suspension_max_force = 16000.0

[node name="WheelMeshes" type="WheelMeshes" parent="{name}" node_paths=PackedStringArray("model")]
model = NodePath("../../Model")
hub = {v3(side * x, WHEEL_Y, z)}
search_radius = 0.1
''')

open("game/cars/saveiro.tscn", "w").write("\n".join(out))
print("wrote game/cars/saveiro.tscn")
