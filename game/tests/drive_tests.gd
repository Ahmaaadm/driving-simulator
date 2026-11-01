extends SceneTree
# Automated driving tests: physics, drivetrain and drive modes against target numbers.
# Run from the project root:
#   godot --headless --fixed-fps 100 --path game --script res://tests/drive_tests.gd
# Prints one PASS/FAIL line per check and exits with code 1 if any check failed.

var car
var garage
var previous_car := 0
var failures := 0

func _init():
	var scene = load("res://scenes/sandbox.tscn").instantiate()
	root.add_child(scene)
	# A long invisible floor so the high-speed tests never run out of road.
	scene.get_node("Ground/Collision").shape.size = Vector3(500, 1, 8000)
	garage = scene.get_node("Garage")
	run.call_deferred()

# --- Helpers -------------------------------------------------------------------------------

func check(name: String, ok: bool, detail: String) -> void:
	print("%s  %-38s %s" % ["PASS" if ok else "FAIL", name, detail])
	if not ok:
		failures += 1

func wait(seconds: float) -> void:
	for i in int(round(seconds * 100)):
		await physics_frame

func tap(action: String) -> void:
	Input.action_press(action)
	await physics_frame
	Input.action_release(action)
	await physics_frame

func release_all() -> void:
	for a in ["throttle", "brake", "steer_left", "steer_right", "handbrake", "clutch"]:
		Input.action_release(a)

# Stopped on the test strip, engine running, in the given gearbox mode and drive mode.
func place(gearbox := 0, drive_mode := 0) -> void:
	release_all()
	car.apply_drive_mode(drive_mode)
	car.gearbox_mode = gearbox
	car.auto_clutch = true
	car.place_at(Transform3D(Basis(Vector3.UP, PI), Vector3(-60, 0.3, 3500)))
	car.set_engine_running(true)
	await wait(1.5)

func kmh() -> float:
	return car.get_forward_speed() * 3.6

func heading() -> Vector3:
	return car.global_basis.z

func turned(from: Vector3) -> float:
	return rad_to_deg(atan2(from.cross(heading()).y, from.dot(heading())))

func reach(speed: float) -> void:
	Input.action_press("throttle")
	while kmh() < speed:
		await physics_frame
	Input.action_release("throttle")

func shift_to(gear: int) -> void:
	while car.get_gear() < gear:
		await tap("shift_up")
		await wait(0.35)

# --- Tests ---------------------------------------------------------------------------------

func run() -> void:
	# The checks use the AE92's real figures; the player's chosen car is put back at the end.
	var config := ConfigFile.new()
	config.load("user://settings.cfg")
	previous_car = config.get_value("garage", "car", 0)
	garage.select(0)
	car = garage.get_car()
	await wait(0.1)

	# Suspension holds the car's weight at rest.
	await place()
	var load_sum := 0.0
	for i in car.get_wheel_count():
		load_sum += car.get_wheel_load(i)
	var weight = car.mass * 9.81
	check("suspension carries the weight", abs(load_sum - weight) / weight < 0.03, "%.0f N vs %.0f N" % [load_sum, weight])

	# Acceleration and braking (doc Phase 3.6).
	var steps := 0
	Input.action_press("throttle")
	while kmh() < 100.0 and steps < 3000:
		await physics_frame
		steps += 1
	Input.action_release("throttle")
	check("0-100 km/h (road mode)", steps / 100.0 > 7.5 and steps / 100.0 < 12.0, "%.2f s (target 9-12, real AE92 ~8.7)" % (steps / 100.0))
	var from = car.global_position
	Input.action_press("brake")
	while kmh() > 0.5:
		await physics_frame
	Input.action_release("brake")
	var distance = (car.global_position - from).length()
	check("100-0 km/h braking", distance > 33.0 and distance < 42.0, "%.1f m (target 35-40)" % distance)

	# Full lock at 60 km/h without flipping.
	await place()
	await reach(60)
	var h0 = heading()
	var lowest_up := 1.0
	Input.action_press("steer_left")
	for i in 300:
		await physics_frame
		lowest_up = min(lowest_up, car.global_basis.y.y)
	release_all()
	check("full lock at 60 km/h, no flip", lowest_up > 0.8 and turned(h0) > 60.0, "turned %.0f deg, min up %.2f" % [turned(h0), lowest_up])

	# Double lane change at 100 km/h ends straight and stable.
	await place()
	await reach(100)
	h0 = heading()
	for step in [["steer_left", 0.5], ["steer_right", 1.0], ["steer_left", 0.5], ["", 2.0]]:
		release_all()
		if step[0] != "":
			Input.action_press(step[0])
		await wait(step[1])
	release_all()
	check("lane change at 100 km/h stays stable", abs(turned(h0)) < 10.0 and abs(car.angular_velocity.y) < 0.1, "final heading %.0f deg" % turned(h0))

	# Handbrake turn rotates the car much more than steering alone.
	var rotation := []
	for use_handbrake in [false, true]:
		await place()
		await reach(50)
		h0 = heading()
		Input.action_press("steer_left")
		if use_handbrake:
			Input.action_press("handbrake")
		await wait(1.0)
		release_all()
		await wait(0.5)
		rotation.append(turned(h0))
	check("handbrake turn", rotation[1] > rotation[0] * 1.5, "%.0f deg vs %.0f deg without" % [rotation[1], rotation[0]])

	# Engine: no drive when off, starts after a short crank.
	await place()
	car.set_engine_running(false)
	Input.action_press("throttle")
	await wait(1.0)
	release_all()
	check("engine off: no drive", kmh() < 0.5, "%.1f km/h" % kmh())
	await tap("engine_toggle")
	await wait(0.5)
	check("1st key press: ignition on, no crank", car.is_ignition_on() and not car.is_engine_cranking() and not car.is_engine_running(), "ignition %s" % car.is_ignition_on())

	# The starter only turns in neutral: holding the key in Drive does nothing.
	Input.action_press("engine_toggle")
	await wait(2.0)
	Input.action_release("engine_toggle")
	await physics_frame
	var blocked = not car.is_engine_running() and car.is_ignition_on()
	await tap("gear_neutral")
	await wait(0.5)
	# A short turn to START (let go before it catches) doesn't start it either.
	Input.action_press("engine_toggle")
	await wait(0.6)
	Input.action_release("engine_toggle")
	await wait(1.0)
	var short_turn = not car.is_engine_running() and car.is_ignition_on()
	check("starter needs N and a held key", blocked and short_turn, "in gear: blocked %s, short turn: no start %s" % [blocked, short_turn])

	Input.action_press("engine_toggle")
	var crank := 0.0
	while not car.is_engine_running() and crank < 3.0:
		await physics_frame
		crank += 0.01
	Input.action_release("engine_toggle")
	check("engine starts holding the key", car.is_engine_running() and crank > 0.9 and crank < 1.5, "%.2f s held" % crank)
	# Cold start: the idle flares to ~2000 rpm, then settles back to normal by warmup_seconds.
	await wait(0.6)
	var flare = car.get_engine_rpm()
	await wait(car.warmup_seconds * 0.6 - 0.6)
	var settling = car.get_engine_rpm()
	await wait(car.warmup_seconds * 0.4 + 0.3)
	var warm = car.get_engine_rpm()
	check("cold start fast idle", absf(flare - 2000.0) < 60.0 and settling < flare and settling > warm and absf(warm - car.idle_rpm) < 30.0, "%d -> %d -> %d rpm" % [flare, settling, warm])
	await tap("engine_toggle")
	await physics_frame
	check("key off stops the engine", not car.is_engine_running() and not car.is_ignition_on(), "")

	# Automatic: sensible shift points, top speed, never past the redline.
	await place()
	Input.action_press("throttle")
	var shifts := []
	var last = car.get_gear()
	var max_rpm := 0.0
	for i in 4500:
		await physics_frame
		max_rpm = max(max_rpm, car.get_engine_rpm())
		if car.get_gear() != last and car.get_gear() != 0:
			shifts.append(car.get_gear())
			last = car.get_gear()
	release_all()
	check("automatic shifts up once per gear", shifts == [2, 3, 4, 5], str(shifts))
	check("top speed", kmh() > 175.0 and kmh() < 215.0, "%.0f km/h (real ~195)" % kmh())
	check("rev limiter", max_rpm <= car.get_redline_rpm() + 160.0, "max %.0f rpm" % max_rpm)

	# Manual: 1st tops out on the limiter; low gears pull harder.
	await place(1)
	Input.action_press("throttle")
	await wait(6.0)
	release_all()
	check("1st gear tops out on the limiter", kmh() > 55.0 and kmh() < 66.0, "%.0f km/h at %.0f rpm" % [kmh(), car.get_engine_rpm()])
	var gain := []
	for gear in [2, 5]:
		await place(1)
		Input.action_press("throttle")
		while kmh() < 40.0:
			await physics_frame
		await shift_to(gear)
		var v0 = kmh()
		await wait(3.0)
		gain.append(kmh() - v0)
		release_all()
	check("2nd pulls harder than 5th", gain[0] > gain[1] * 2.0, "+%.1f vs +%.1f km/h in 3 s" % [gain[0], gain[1]])

	# Manual: can drop to neutral while moving, and engine braking slows the car more in gear.
	var coast := []
	for neutral in [false, true]:
		await place(1)
		Input.action_press("throttle")
		while kmh() < 60.0:
			await physics_frame
		await shift_to(3)
		while kmh() < 100.0:
			await physics_frame
		release_all()
		if neutral:
			while car.get_gear() > 0:
				await tap("shift_down")
				await wait(0.35)
		var v0 = kmh()
		await wait(3.0)
		coast.append(v0 - kmh())
	check("engine braking in gear", coast[0] > coast[1], "lost %.1f km/h in 3rd vs %.1f in neutral" % [coast[0], coast[1]])

	# H-pattern with the player's clutch: no gear without it, stall when dumped.
	await place(2)
	car.auto_clutch = false
	await tap("gear_1")
	await wait(0.4)
	check("H-pattern needs the clutch", car.get_gear() == 0, "gear %d" % car.get_gear())
	Input.action_press("clutch")
	await wait(0.3)
	await tap("gear_1")
	await wait(0.4)
	var engaged = car.get_gear()
	Input.action_release("clutch")
	await wait(1.0)
	check("H-pattern: clutch dump stalls", engaged == 1 and car.is_engine_stalled(), "gear %d, stalled %s" % [engaged, car.is_engine_stalled()])

	# Pulling away in a tall gear shudders; 1st doesn't.
	var judder := []
	for gear in [1, 5]:
		await place(1)
		await shift_to(gear)
		Input.action_press("throttle")
		var peak := 0.0
		for i in 200:
			await physics_frame
			peak = max(peak, car.get_judder())
		release_all()
		judder.append(peak)
	check("tall-gear launch judders", judder[0] < 0.1 and judder[1] > 0.5, "1st %.2f, 5th %.2f" % [judder[0], judder[1]])

	# Sport mode accelerates harder than road.
	var sprint := []
	for mode in [0, 1]:
		await place(0, mode)
		steps = 0
		Input.action_press("throttle")
		while kmh() < 100.0 and steps < 3000:
			await physics_frame
			steps += 1
		release_all()
		sprint.append(steps / 100.0)
	check("sport mode is quicker", sprint[1] < sprint[0] - 1.0, "0-100 %.2f s vs %.2f s in road" % [sprint[1], sprint[0]])

	# Pulling away: the clutch bites within a few km/h, then the revs climb with the car
	# (not stuck at one launch rpm, which also froze the engine sound).
	await place()
	Input.action_press("throttle")
	var trace := []
	for i in 300:
		await physics_frame
		if i % 10 == 0:
			trace.append([kmh(), car.get_engine_rpm()])
	release_all()
	var rpm_at := func(speed): for p in trace: if p[0] >= speed: return p[1]
	var r10 = rpm_at.call(10.0)
	var r20 = rpm_at.call(20.0)
	var r30 = rpm_at.call(30.0)
	check("launch: revs climb with speed", r10 < r20 and r20 < r30 and r30 - r10 > 1000, "%d / %d / %d rpm at 10 / 20 / 30 km/h" % [r10, r20, r30])

	# Body: lights, indicators, horn, windows, bonnet and trunk.
	await place()
	var body_ok := true
	await tap("lights")
	body_ok = body_ok and car.are_headlights_on()
	await tap("high_beam")
	body_ok = body_ok and car.is_high_beam_on()
	await tap("high_beam")
	await tap("lights")
	body_ok = body_ok and not car.are_headlights_on()
	Input.action_press("horn")
	await wait(0.05)
	body_ok = body_ok and car.is_horn_on()
	Input.action_release("horn")
	check("lights and horn", body_ok, "")

	# Indicator: 75 flashes a minute, cancelled by the steering coming back.
	await tap("indicator_left")
	var flashes := 0
	var was_lit = car.is_indicator_lit(true) # the first flash comes with the press
	for i in 400:
		await physics_frame
		var lit = car.is_indicator_lit(true)
		if lit and not was_lit:
			flashes += 1
		was_lit = lit
	var right_lit = car.is_indicator_lit(false)
	Input.action_press("steer_left")
	await wait(1.0)
	Input.action_release("steer_left")
	await wait(1.0)
	var cancelled = not car.is_indicator_lit(true)
	check("indicator blinks and self-cancels", flashes == 5 and not right_lit and cancelled, "%d flashes in 4 s, cancelled %s" % [flashes, cancelled])

	# Windows: need the ignition, down in ~2.8 s.
	car.set_engine_running(false)
	await tap("driver_window")
	await wait(0.5)
	var dead = car.get_opening(0)
	car.set_engine_running(true)
	await tap("driver_window")
	var t := 0.0
	while car.get_opening(0) < 1.0 and t < 6.0:
		await physics_frame
		t += 0.01
	check("electric window", dead == 0.0 and absf(t - 2.8) < 0.1, "dead without ignition: %s, down in %.2f s" % [dead == 0.0, t])
	await tap("driver_window")
	await wait(4.0)

	# Bonnet: refused while moving, opens when stopped.
	await reach(30.0)
	release_all()
	await tap("bonnet")
	var refused = car.get_opening(2) == 0.0
	Input.action_press("brake")
	while kmh() > 0.5:
		await physics_frame
	release_all() # (holding the brake once stopped would start reversing in automatic)
	await wait(1.0)
	await tap("bonnet")
	await tap("trunk")
	await wait(1.5)
	check("bonnet and trunk", refused and car.get_opening(2) == 1.0 and car.get_opening(3) == 1.0, "refused at speed %s, open %.1f / %.1f" % [refused, car.get_opening(2), car.get_opening(3)])
	await tap("bonnet")
	await tap("trunk")
	await wait(1.5)

	car.apply_drive_mode(0)

	# Tyre squeal: silent in a normal bend, quiet at the limit, loud only in a real slide.
	await place()
	var audio = car.find_children("*", "CarAudio", true, false)[0]
	await reach(60.0)
	Input.action_press("steer_left")
	await wait(0.15)
	Input.action_release("steer_left")
	var bend := 0.0
	for i in 100:
		await physics_frame
		bend = maxf(bend, audio.get_squeal_level())
	Input.action_press("throttle")
	while kmh() < 70.0:
		await physics_frame
	Input.action_press("steer_left")
	Input.action_press("handbrake")
	await wait(0.6)
	Input.action_release("handbrake")
	var drift := 0.0
	for i in 100:
		await physics_frame
		drift = maxf(drift, audio.get_squeal_level())
	release_all()
	check("tyre squeal only when sliding", bend < 0.05 and drift > 0.4, "bend %.2f, drift %.2f" % [bend, drift])

	# --- Mercedes S600 (W140): real car 0-100 ~6.6 s, limited to 250 km/h, 2.2 t. ---
	garage.select(1)
	car = garage.get_car()
	await place()
	load_sum = 0.0
	for i in car.get_wheel_count():
		load_sum += car.get_wheel_load(i)
	weight = car.mass * 9.81
	check("S600: suspension carries the weight", abs(load_sum - weight) / weight < 0.03, "%.0f N vs %.0f N" % [load_sum, weight])
	steps = 0
	Input.action_press("throttle")
	while kmh() < 100.0 and steps < 3000:
		await physics_frame
		steps += 1
	check("S600: 0-100 km/h", steps / 100.0 > 5.8 and steps / 100.0 < 7.6, "%.2f s (real ~6.6)" % (steps / 100.0))
	var top := 0.0
	for i in 6000:
		await physics_frame
		top = maxf(top, kmh())
	Input.action_release("throttle")
	check("S600: limited to 250 km/h", top > 244.0 and top < 252.0, "%.0f km/h" % top)
	await place()
	await reach(100.0)
	from = car.global_position
	Input.action_press("brake")
	while kmh() > 0.5:
		await physics_frame
	Input.action_release("brake")
	distance = (car.global_position - from).length()
	check("S600: 100-0 km/h braking", distance > 33.0 and distance < 43.0, "%.1f m (real ~39)" % distance)
	await place()
	await reach(60.0)
	Input.action_press("steer_left")
	var min_up := 1.0
	for i in 300:
		await physics_frame
		min_up = minf(min_up, car.global_basis.y.y)
	release_all()
	check("S600: full lock at 60 km/h, no flip", min_up > 0.8, "min up %.2f" % min_up)

	garage.select(previous_car)
	print("%d check(s) failed" % failures if failures else "All checks passed")
	quit(1 if failures else 0)
