#!/usr/bin/env python3
"""Writes game/cars/e320.tscn: the 2002 Mercedes-Benz E320 4MATIC (W210) built on the Sketchfab
model in game/models/w210 (CC-BY-NC-SA, Ddiaz Design). The model is stored at 1/100 scale with
the front toward +Z and the left side toward +X (car space), so it is used scaled x100 as is.
All positions below were measured on the model (ray picks from the driver's eye and along the
axes). Run from the repo root: python3 tools/make_e320_scene.py"""

ROOT = "../Model/Sketchfab_model/FINAL_MODEL_02_fbx/RootNode/"
def node(base, mesh):
    return f'NodePath("{ROOT}{base}/{base}_{mesh}")'
G = "MAT_E320_W210_4matic_Sedan_2001_"
M = {
    "base_paint": node(f"m_SM_Base_0000_001_SM_Base_0000_001_{G}Metallic_Grey", f"m_{G}Metallic_Grey1_0"),
    "base_lights": node(f"m_SM_Base_0000_001_SM_Base_0000_001_{G}Metallic_Grey2", "m_MAT_Lights1_0"),
    "base_glass": node(f"m_SM_Base_0000_001_SM_Base_0000_001_{G}Metallic_Grey3", "m_MAT_Glass1_0"),
    "base_details": node(f"m_SM_Base_0000_001_SM_Base_0000_001_{G}Metallic_Grey5", "m_MAT_Details_MAT1_0"),
    "front_lights": node("m_SM_FrontKit_0000_001_SM_FrontKit_0000_001_MAT_Glass_006", "m_MAT_Lights1_0"),
    "hood_paint": node(f"m_SM_Hood_0000_001_SM_Hood_0000_001_{G}Metallic_Grey_030", f"m_{G}Metallic_Grey1_0"),
    "hood_star": node(f"m_SM_Hood_0000_001_SM_Hood_0000_001_{G}Metallic_Grey_031", "m_MAT_Details_EXT1_0"),
    "hood_details": node(f"m_SM_Hood_0000_001_SM_Hood_0000_001_{G}Metallic_Grey_032", "m_MAT_Details_MAT1_0"),
    "int_lights": node(f"m_SM_Interior_0000_001_SM_Interior_0000_001_{G}Metallic_Grey_044", "m_MAT_Lights1_0"),
    "int_details": node(f"m_SM_Interior_0000_001_SM_Interior_0000_001_{G}Metallic_Grey_045", "m_MAT_Details_MAT1_0"),
    "int_trim": node(f"m_SM_Interior_0000_001_SM_Interior_0000_001_{G}Metallic_Grey_046", "m_MAT_Details_INT1_0"),
    "rear_paint": node(f"m_SM_RearKit_0000_001_SM_RearKit_0000_001_{G}Metallic_Grey_049", f"m_{G}Metallic_Grey1_0"),
    "rear_lights": node(f"m_SM_RearKit_0000_001_SM_RearKit_0000_001_{G}Metallic_Grey_051", "m_MAT_Lights1_0"),
    "rear_badges": node(f"m_SM_RearKit_0000_001_SM_RearKit_0000_001_{G}Metallic_Grey_053", "m_MAT_Details_EXT1_0"),
    "rear_details": node(f"m_SM_RearKit_0000_001_SM_RearKit_0000_001_{G}Metallic_Grey_054", "m_MAT_Details_MAT1_0"),
    "tyres_front": 'NodePath("' + ROOT + '15_tire_map_c/15_tire_map_c_tire1_0")',
    "tyres_rear": 'NodePath("' + ROOT + '16_tire_map_c/16_tire_map_c_tire1_0")',
    "hub_fl": node("m_SM_Hub_L_0000_001_SM_Hub_L_0000_001_MAT_Tire_Hub", "m_MAT_Tire_Hub1_0"),
    "hub_fr": node("m_SM_Hub_R_0000_001_SM_Hub_R_0000_001_MAT_Tire_Hub_009", "m_MAT_Tire_Hub_010_0"),
    "disk_fl": node("m_SM_Disk_L_0000_001_SM_Disk_L_0000_001_MAT_Tire_Disk", "m_MAT_Tire_Disk1_0"),
    "disk_fr": node("m_SM_Disk_R_0000_001_SM_Disk_R_0000_001_MAT_Tire_Disk_011", "m_MAT_Tire_Disk1_0"),
    "hub_rl": 'NodePath("' + ROOT + 'SM_Hub_L_0000_001_SM_Hub_L_0000_001_MAT_Tire_Hub/SM_Hub_L_0000_001_SM_Hub_L_0000_001_MAT_Tire_Hub_m_MAT_Tire_Hub1_0")',
    "hub_rr": 'NodePath("' + ROOT + 'SM_Hub_R_0000_001_SM_Hub_R_0000_001_MAT_Tire_Hub_009/SM_Hub_R_0000_001_SM_Hub_R_0000_001_MAT_Tire_Hub_009_m_MAT_Tire_Hub_010_0")',
    "disk_rl": 'NodePath("' + ROOT + 'SM_Disk_L_0000_001_SM_Disk_L_0000_001_MAT_Tire_Disk/SM_Disk_L_0000_001_SM_Disk_L_0000_001_MAT_Tire_Disk_m_MAT_Tire_Disk1_0")',
    "disk_rr": 'NodePath("' + ROOT + 'SM_Disk_R_0000_001_SM_Disk_R_0000_001_MAT_Tire_Disk_011/SM_Disk_R_0000_001_SM_Disk_R_0000_001_MAT_Tire_Disk_011_m_MAT_Tire_Disk1_0")',
}
def parts(*keys):
    return "Array[NodePath]([" + ", ".join(M[k] for k in keys) + "])"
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
WHEEL_X, WHEEL_Y, FRONT_Z, REAR_Z, RADIUS = 0.755, 0.3265, 1.4335, -1.3885, 0.315
REST, TRAVEL = 0.24, 0.2
MOUNT_Y = WHEEL_Y + REST - 0.115  # static: springs ~11.5 cm down
STEER_CENTRE = (0.392, 0.85, 0.33)
STEER_AXIS = (0.0, 0.29, -0.957)  # out of the wheel toward the driver
CLUSTER = (0.372, 0.857, 0.628)  # the cluster face, centre
FACE_N = (0.0, 0.39, -0.921)  # the cluster face's normal, toward the driver
TILT = -0.4006  # rad: the cluster face leans back 23 degrees

add('''[gd_scene format=3]

[ext_resource type="PackedScene" path="res://models/w210/scene.gltf" id="1_model"]

[sub_resource type="BoxShape3D" id="BoxShape3D_body"]
size = Vector3(1.8, 0.66, 4.72)

[sub_resource type="BoxShape3D" id="BoxShape3D_cabin"]
size = Vector3(1.44, 0.42, 2.45)

[sub_resource type="QuadMesh" id="QuadMesh_cluster"]
size = Vector2(0.262, 0.088)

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
albedo_color = Color(1, 0.45, 0.1, 1)
emission_enabled = true
emission = Color(1, 0.4, 0.08, 1)
emission_energy_multiplier = 0.6

[sub_resource type="StandardMaterial3D" id="Material_hub"]
albedo_color = Color(0.05, 0.05, 0.05, 1)
roughness = 0.4
''')

# --- The car ---------------------------------------------------------------------------
# 2002 E320 4MATIC: M112 3.2 V6 165 kW at 5700, 315 N·m 3000-4600; 722.6 5-speed automatic;
# 4MATIC permanent all-wheel drive, 35:65 front:rear, open diffs (4ETS brakes a spinning wheel);
# 1690 kg; 0-100 ~7.9 s; 240 km/h; 80 L tank.
add('''
[node name="E320" type="CarController"]
mass = 1690.0
center_of_mass_mode = 1
center_of_mass = Vector3(0, 0.52, 0.12)
continuous_cd = true
linear_damp_mode = 1
angular_damp_mode = 1
angular_damp = 0.05
idle_rpm = 650.0
warmup_rpm = 1300.0
redline_rpm = 6000.0
engine_inertia = 0.18
torque_curve = PackedVector2Array(1000, 245, 2000, 285, 3000, 315, 4600, 315, 5200, 300, 5700, 277, 6000, 255)
gear_ratios = PackedFloat64Array(3.932, 2.408, 1.486, 1.0, 0.833)
reverse_ratio = 3.1
final_drive = 3.07
max_brake_force = 17500.0
handbrake_force = 7500.0
max_steer_angle = 37.0
spring_rate = 38000.0
damper_bump = 3000.0
damper_rebound = 4100.0
anti_roll_front = 17000.0
anti_roll_rear = 9000.0
drag_coefficient = 0.29
frontal_area = 2.2
rear_grip = 1.08
wheel_inertia = 1.1
brake_mass = 7.0
converter_stall_rpm = 2300.0
front_drive_share = 0.35
mirror_reverse_dip = true
parking_sensors = true
radiator = 600.0
engine_heat_capacity = 60000.0
tank_size = 80.0
tyre_pressure = 2.3
seats = 5
cargo_capacity = 100.0
oil_capacity = 8.0
automatic_only = true

[node name="Model" parent="." instance=ExtResource("1_model")]
transform = Transform3D(100, 0, 0, 0, 100, 0, 0, 0, 100, 0, 0, 0)

[node name="BodyCollision" type="CollisionShape3D" parent="."]
position = Vector3(0, 0.56, -0.12)
shape = SubResource("BoxShape3D_body")

[node name="CabinCollision" type="CollisionShape3D" parent="."]
position = Vector3(0, 1.1, -0.4)
shape = SubResource("BoxShape3D_cabin")
''')

# Wheels: tyre, rim and brake disc cut out of the merged tyre meshes, moved onto the physics
# wheels (the calipers stay on the knuckle).
for name, side, z, tyres, hub, disk in [("FL", 1, FRONT_Z, "tyres_front", "hub_fl", "disk_fl"), ("FR", -1, FRONT_Z, "tyres_front", "hub_fr", "disk_fr"),
                                         ("RL", 1, REAR_Z, "tyres_rear", "hub_rl", "disk_rl"), ("RR", -1, REAR_Z, "tyres_rear", "hub_rr", "disk_rr")]:
    x0, x1 = (0.55, 0.95) if side > 0 else (-0.95, -0.55)
    add(f'''
[node name="Wheel{name}Cut" type="PartCutter" parent="."]
transform = {at(side * WHEEL_X, WHEEL_Y, z)}
parts = {parts(tyres, hub, disk)}
cut_box = {aabb(x0, -0.05, z - 0.38, x1, 0.7, z + 0.38)}
''')

# Steering wheel: rim (details mesh) and the hub with the star (trim mesh), cut by a box turned
# to the wheel's plane (the column is raked 16.6 degrees): the column and the dash stay put.
add(f'''
[node name="SteeringWheel" type="PartCutter" parent="."]
transform = {at(*STEER_CENTRE)}
parts = {parts("int_details", "int_trim")}
cut_box = {aabb(STEER_CENTRE[0] - 0.205, STEER_CENTRE[1] - 0.205, STEER_CENTRE[2] - 0.05, STEER_CENTRE[0] + 0.205, STEER_CENTRE[1] + 0.205, STEER_CENTRE[2] + 0.055)}
cut_tilt = Vector3(16.6, 0, 0)

[node name="SteeringWheelRotator" type="SteeringWheelRotator" parent="SteeringWheel"]
lock_degrees = 990.0
axis = {v3(*STEER_AXIS)}
''')

# Mirrors: the door mirrors' glass faces and the rear-view mirror's.
add(f'''
[node name="MirrorLeftCut" type="PartCutter" parent="."]
parts = {parts("base_details")}
cut_box = {aabb(0.78, 0.91, 0.45, 0.985, 1.03, 0.535)}

[node name="CarMirror" type="CarMirror" parent="MirrorLeftCut"]
fov = 18.0

[node name="MirrorRightCut" type="PartCutter" parent="."]
parts = {parts("base_details")}
cut_box = {aabb(-0.985, 0.91, 0.45, -0.78, 1.03, 0.535)}

[node name="CarMirror" type="CarMirror" parent="MirrorRightCut"]
fov = 18.0

[node name="RearViewMirrorCut" type="PartCutter" parent="."]
parts = {parts("int_details")}
cut_box = {aabb(-0.13, 1.225, 0.275, 0.08, 1.315, 0.296)}

[node name="CarMirror" type="CarMirror" parent="RearViewMirrorCut"]
fov = 12.0
''')

# Lamps: cut out of the light meshes behind the clear covers, one piece per function.
def lamp_cut(name, mesh, box):
    add(f'''
[node name="{name}" type="PartCutter" parent="."]
parts = {parts(mesh)}
cut_box = {aabb(*box)}
''')
for s, n in [(1, "Left"), (-1, "Right")]:
    def mx(a, b):
        return (a, b) if s > 0 else (-b, -a)
    lamp_cut(f"LowBeam{n}Cut", "front_lights", (*mx(0.56, 0.81)[:1], 0.54, 1.85, mx(0.56, 0.81)[1], 0.79, 2.18))
    lamp_cut(f"HighBeam{n}Cut", "front_lights", (mx(0.395, 0.57)[0], 0.535, 1.9, mx(0.395, 0.57)[1], 0.71, 2.2))
    lamp_cut(f"FrontMarker{n}Cut", "front_lights", (mx(0.77, 0.91)[0], 0.39, 1.8, mx(0.77, 0.91)[1], 0.53, 2.05))
    lamp_cut(f"MirrorRepeater{n}Cut", "base_lights", (mx(0.8, 1.1)[0], 0.9, 0.4, mx(0.8, 1.1)[1], 1.1, 0.6))
    lamp_cut(f"RearIndicator{n}Cut", "rear_lights", (mx(0.58, 0.81)[0], 0.775, -2.48, mx(0.58, 0.81)[1], 0.875, -2.2))
    lamp_cut(f"Reverse{n}Cut", "rear_lights", (mx(0.34, 0.58)[0], 0.775, -2.48, mx(0.34, 0.58)[1], 0.875, -2.2))
    lamp_cut(f"Tail{n}Cut", "rear_lights", (mx(0.32, 0.82)[0], 0.65, -2.48, mx(0.32, 0.82)[1], 0.775, -2.2))
lamp_cut("ThirdBrakeCut", "int_lights", (-0.17, 0.98, -2.02, 0.17, 1.18, -1.8))

add(f'''
[node name="HeadlightLeft" type="CarLight" parent="."]
transform = {at(0.686, 0.661, 2.1)}
kind = 0
parts = Array[NodePath]([NodePath("../LowBeamLeftCut/Piece"), NodePath("../LowBeamRightCut/Piece")])
cast = 1
light_range = 60.0
light_energy = 4.0
spot_angle = 32.0
direction = Vector3(0, -0.06, 1)
shadows = true
color = Color(1, 0.94, 0.82, 1)
glow = 3.0

[node name="HeadlightRight" type="CarLight" parent="."]
transform = {at(-0.686, 0.661, 2.1)}
kind = 0
cast = 1
light_range = 60.0
light_energy = 4.0
spot_angle = 32.0
direction = Vector3(0, -0.06, 1)
shadows = true
color = Color(1, 0.94, 0.82, 1)

[node name="HighBeam" type="CarLight" parent="."]
transform = {at(0, 0.62, 2.18)}
kind = 1
parts = Array[NodePath]([NodePath("../HighBeamLeftCut/Piece"), NodePath("../HighBeamRightCut/Piece")])
cast = 1
light_range = 140.0
light_energy = 6.0
spot_angle = 20.0
direction = Vector3(0, -0.015, 1)
color = Color(1, 0.95, 0.85, 1)
glow = 3.0

[node name="TailBrakeLights" type="CarLight" parent="."]
transform = {at(0, 0.72, -2.5)}
kind = 2
parts = Array[NodePath]([NodePath("../TailLeftCut/Piece"), NodePath("../TailRightCut/Piece")])
color = Color(1, 0.06, 0.03, 1)
glow = 5.0
cast = 2
light_range = 2.8
light_energy = 1.2

[node name="ThirdBrakeLight" type="CarLight" parent="."]
transform = {at(0, 1.07, -1.95)}
kind = 3
parts = Array[NodePath]([NodePath("../ThirdBrakeCut/Piece")])
color = Color(1, 0.05, 0.03, 1)
glow = 5.0

[node name="ReverseLights" type="CarLight" parent="."]
transform = {at(0, 0.82, -2.5)}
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
transform = {at(s * 0.84, 0.46, 1.95)}
kind = {kind}
parts = Array[NodePath]([NodePath("../FrontMarker{n}Cut/Piece"), NodePath("../MirrorRepeater{n}Cut/Piece")])
color = Color(1, 0.55, 0.05, 1)
glow = 6.0
cast = 2
light_range = 1.4
light_energy = 1.0

[node name="RearIndicator{n}" type="CarLight" parent="."]
transform = {at(s * 0.69, 0.82, -2.45)}
kind = {kind}
parts = Array[NodePath]([NodePath("../RearIndicator{n}Cut/Piece")])
color = Color(1, 0.55, 0.05, 1)
glow = 6.0
cast = 2
light_range = 1.4
light_energy = 0.9
''')

# Openings: front door windows, the bonnet (its own mesh, hinged at the screen) and the boot lid
# (top and the face between the lamps, with its badges).
add(f'''
[node name="DriverGlass" type="PartCutter" parent="."]
parts = {parts("base_glass")}
cut_box = {aabb(0.6, 0.9, -0.36, 0.86, 1.36, 0.47)}

[node name="PassengerGlass" type="PartCutter" parent="."]
parts = {parts("base_glass")}
cut_box = {aabb(-0.86, 0.9, -0.36, -0.6, 1.36, 0.47)}

[node name="BonnetCut" type="PartCutter" parent="."]
transform = {at(0, 0.95, 0.83)}
parts = {parts("hood_paint", "hood_star", "hood_details")}
cut_box = {aabb(-0.8, 0.5, 0.78, 0.8, 1.0, 2.25)}

[node name="TrunkTopCut" type="PartCutter" parent="."]
transform = {at(0, 1.07, -1.98)}
parts = {parts("rear_paint", "rear_details", "rear_badges")}
cut_box = {aabb(-0.64, 0.88, -2.56, 0.64, 1.09, -1.99)}

[node name="TrunkFaceCut" type="PartCutter" parent="."]
transform = {at(0, 1.07, -1.98)}
parts = {parts("rear_paint", "rear_details", "rear_badges")}
cut_box = {aabb(-0.345, 0.45, -2.58, 0.345, 0.88, -2.3)}

[node name="DriverWindow" type="CarOpening" parent="."]
kind = 0
parts = Array[NodePath]([NodePath("../DriverGlass/Piece")])
slide = Vector3(0.03, -0.42, 0)

[node name="PassengerWindow" type="CarOpening" parent="."]
kind = 1
parts = Array[NodePath]([NodePath("../PassengerGlass/Piece")])
slide = Vector3(-0.03, -0.42, 0)

[node name="Bonnet" type="CarOpening" parent="."]
kind = 2
parts = Array[NodePath]([NodePath("../BonnetCut/Piece"), NodePath("../BonnetCut/Piece2"), NodePath("../BonnetCut/Piece3")])
pivot = Vector3(0, 0.95, 0.83)
angle = -52.0

[node name="Trunk" type="CarOpening" parent="."]
kind = 3
parts = Array[NodePath]([NodePath("../TrunkTopCut/Piece"), NodePath("../TrunkTopCut/Piece2"), NodePath("../TrunkTopCut/Piece3"), NodePath("../TrunkFaceCut/Piece"), NodePath("../TrunkFaceCut/Piece2"), NodePath("../TrunkFaceCut/Piece3")])
pivot = Vector3(0, 1.07, -1.98)
angle = 55.0
''')

# The selector lever in its wooden gate: Mercedes' stepped gate (each position a notch to one
# side), and Touch Shift in D (tap it left for a lower gear limit, right to go back up: Q / E).
add(f'''
[node name="SelectorCut" type="PartCutter" parent="."]
transform = {at(0.002, 0.49, 0.3)}
parts = {parts("int_details")}
cut_box = {aabb(-0.035, 0.5, 0.28, 0.04, 0.63, 0.4)}

[node name="GearLever" type="GearLever" parent="."]
parts = Array[NodePath]([NodePath("../SelectorCut/Piece")])
pivot = Vector3(0.002, 0.49, 0.3)
pattern = "P/R/N/D"
stagger = PackedFloat64Array(-0.25, 0.25, -0.25, 0.25)
side_angle = 10.0
throw_angle = 11.0
''')

# The instrument cluster: the model's dials are painted (needles included, in mph), so crisp
# working dials go over them in the same layout: coolant + fuel left, speedometer centre,
# rev counter right with the trip display, warning lamps under, arrows over.
cx, cy, cz = CLUSTER
nx, ny, nz = FACE_N
off = 0.0025
add(f'''
[node name="Cluster" type="Node3D" parent="."]
position = {v3(cx + nx * off, cy + ny * off, cz + nz * off)}
rotation = Vector3({TILT}, 3.14159, 0)

[node name="Backing" type="MeshInstance3D" parent="Cluster"]
position = Vector3(0, -0.002, -0.0005)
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
dial("Speedometer", (0.0, 0.0), 0.04, 260.0, 20.0, 2, "km/h", 0, needle_scale=0.95)
dial("Tachometer", (0.088, -0.009), 0.03, 7000.0, 1000.0, 1, "1/min x1000", 1, red=6000.0, divisor=1000.0, needle_scale=0.72)
dial("Coolant", (-0.104, -0.006), 0.016, 130.0, 30.0, 1, "°C", 2, minv=40.0, min_angle=-120.0, max_angle=120.0, needle_scale=0.42)
dial("Fuel", (-0.066, -0.006), 0.016, 1.0, 0.5, 1, "FUEL", 3, minv=0.0, min_angle=-120.0, max_angle=120.0, needle_scale=0.42)
add('''
[node name="DashDisplay" type="DashDisplay" parent="Cluster"]
transform = Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, 0.088, -0.03, 0.004)
pixel_size = 0.00016
font_size = 64
outline_size = 0
modulate = Color(1, 0.55, 0.15, 1)
''')
add(f'''
[node name="ClusterLamps" type="DashTelltales" parent="."]
position = {v3(cx + nx * 0.004, cy - 0.035, cz - 0.014)}
normal = {v3(*FACE_N)}
lamps = PackedStringArray("check", "charge", "oil", "brake", "abs", "tc", "esc", "headlights", "high_beam")
text_height = 0.0038

[node name="ArrowLamps" type="DashTelltales" parent="."]
position = {v3(cx + nx * 0.004, cy + 0.04, cz + 0.016)}
normal = {v3(*FACE_N)}
lamps = PackedStringArray("left", "right")
text_height = 0.006
gap = 0.12

[node name="DashIllumination" type="CarLight" parent="."]
transform = {at(cx, cy + 0.04, cz - 0.08)}
kind = 0
cast = 2
light_range = 0.12
light_energy = 0.04
color = Color(1, 0.6, 0.3, 1)

[node name="IgnitionKey" type="IgnitionKey" parent="."]
transform = {at(0.182, 0.792, 0.528)}
axis = Vector3(0.11, 0.36, -0.926)
''')

# Pedals: the model's own, cut out of the trim mesh and swung on their hinges.
add('''
[node name="BrakePedal" type="PedalMover" parent="."]
source = 1
parts = Array[NodePath]([''' + M["int_trim"] + '''])
cut_box = AABB(0.3, 0.26, 0.66, 0.15, 0.2, 0.17)
pivot = Vector3(0.38, 0.62, 0.86)
travel = -18.0

[node name="ThrottlePedal" type="PedalMover" parent="."]
source = 0
parts = Array[NodePath]([''' + M["int_trim"] + '''])
cut_box = AABB(0.15, 0.25, 0.64, 0.1, 0.16, 0.13)
pivot = Vector3(0.2, 0.6, 0.86)
travel = -14.0
''')

# Radio in the slot under the centre vents; audio, cabin light, the driver's head.
add('''
[node name="CarRadio" type="CarRadio" parent="."]
position = Vector3(-0.012, 0.829, 0.535)
rotation = Vector3(0.512, 0, 0)
width = 0.172
fascia = Vector2(0.2, 0.06)

[node name="CarAudio" type="CarAudio" parent="."]
sound_folder = "res://audio/mercedes"
engine_position = Vector3(0, 0.6, 1.7)
turbo_whistle = 0.0

[node name="CabinLightFront" type="CabinLight" parent="."]
transform = Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 0)
energy = 0.75

[node name="CabinLightRear" type="CabinLight" parent="."]
transform = Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 1, -1)
energy = 0.45

[node name="DriverHead" type="Marker3D" parent="."]
position = Vector3(0.37, 1.13, -0.04)
''')

for name, side, z, steer in [("FL", 1, FRONT_Z, True), ("FR", -1, FRONT_Z, True), ("RL", 1, REAR_Z, False), ("RR", -1, REAR_Z, False)]:
    add(f'''
[node name="{name}" type="VehicleWheel3D" parent="."]
position = {v3(side * WHEEL_X, MOUNT_Y, z)}
use_as_traction = true
{"use_as_steering = true" if steer else ""}
wheel_radius = {RADIUS}
wheel_rest_length = {REST}
suspension_travel = {TRAVEL}
suspension_max_force = 24000.0

[node name="WheelMeshes" type="WheelMeshes" parent="{name}" node_paths=PackedStringArray("model")]
model = NodePath("../../Wheel{name}Cut")
hub = {v3(side * WHEEL_X, WHEEL_Y, z)}
search_radius = 0.22
''')

open("game/cars/e320.tscn", "w").write("\n".join(out))
print("wrote game/cars/e320.tscn")
