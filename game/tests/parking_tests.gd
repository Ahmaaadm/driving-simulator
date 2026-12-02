extends SceneTree
# Parking course checks: every level accepts a perfect park (3 stars), and touching a parked
# car fails the level. Run:
#   godot --headless --fixed-fps 100 --path game --script res://tests/parking_tests.gd

var failures := 0
var saved_settings := ""

func check(name: String, ok: bool, detail: String) -> void:
	print("%s  %-42s %s" % ["PASS" if ok else "FAIL", name, detail])
	if not ok:
		failures += 1

func wait(seconds: float) -> void:
	for i in int(seconds * Engine.physics_ticks_per_second):
		await physics_frame

func _init() -> void:
	for action in InputMap.get_actions():
		for event in InputMap.action_get_events(action):
			if event is InputEventJoypadButton or event is InputEventJoypadMotion:
				InputMap.action_erase_event(action, event)
	if FileAccess.file_exists("user://settings.cfg"):
		saved_settings = FileAccess.get_file_as_string("user://settings.cfg")
	var scene = load("res://scenes/parking.tscn").instantiate()
	root.add_child(scene)
	run.call_deferred(scene)

func run(scene: Node) -> void:
	var garage = scene.get_node("Garage")
	var course = scene.get_node("ParkingCourse")
	var menu = scene.get_node("GameMenu")
	await wait(1.0)
	menu.close()
	for car_index in [0, 5]:  # a small old coupe and a modern saloon
		garage.select(car_index)
		await wait(0.5)
		var car = garage.get_car()
		for i in course.get_level_count():
			course.start_level(i)
			await wait(0.3)
			Input.action_press("handbrake")
			car.place_at(course.get_ideal_transform())
			await wait(2.5)
			Input.action_release("handbrake")
			check("%s: %s" % [["AE92", "", "", "", "", "E 400"][car_index], course.get_level_name(i)],
					course.get_state() == 1 and course.get_result_stars() == 3, "state %d, %d stars" % [course.get_state(), course.get_result_stars()])
	# Bump into the neighbour: failed.
	var car = garage.get_car()
	course.start_level(0)
	await wait(0.3)
	var ideal: Transform3D = course.get_ideal_transform()
	car.place_at(Transform3D(ideal.basis, ideal.origin + ideal.basis.x * 1.4))
	await wait(1.5)
	check("Touching a parked car fails", course.get_state() == 2, "state %d" % course.get_state())
	course.start_level(0)
	if saved_settings != "":
		var file = FileAccess.open("user://settings.cfg", FileAccess.WRITE)
		file.store_string(saved_settings)
		file.close()
	print("%d check(s) failed" % failures if failures else "All checks passed")
	quit(1 if failures else 0)
