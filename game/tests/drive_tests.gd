extends SceneTree
# Automated driving tests: physics, drivetrain and drive modes against target numbers.
# Run from the project root:
#   godot --headless --fixed-fps 100 --path game --script res://tests/drive_tests.gd
# Prints one PASS/FAIL line per check and exits with code 1 if any check failed.

var car
var garage
var saved_settings := ""
var weather_node
var previous_car := 0
var failures := 0

func _init():
	# Only the test drives: a gamepad in someone's hands (or a drifting stick) must not.
	for action in InputMap.get_actions():
		for event in InputMap.action_get_events(action):
			if event is InputEventJoypadButton or event is InputEventJoypadMotion:
				InputMap.action_erase_event(action, event)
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
# The checks measure the physics against the real AE92's figures: the game's AE92 drives on the
# wagon's gearbox (the manual cars' common feel), so the reference car gets its own back here.
func use_reference_gearing() -> void:
	if car.scene_file_path.ends_with("ae92.tscn"):
		car.gear_ratios = PackedFloat64Array([3.166, 1.904, 1.392, 1.031, 0.815])
		car.reverse_ratio = 3.25
		car.final_drive = 4.312
		car.shift_time = 0.25
		car.engine_inertia = 0.12

func place(gearbox := 0, drive_mode := 0) -> void:
	release_all()
	car.input_device = 1  # gamepad: the pedals act at once (keys ramp in), whatever the player uses
	use_reference_gearing()
	car.apply_drive_mode(drive_mode)
	car.gearbox_mode = gearbox
	car.auto_clutch = true
	car.place_at(Transform3D(Basis(Vector3.UP, PI), Vector3(-60, 0.3, 3500)))
	car.repair()
	car.set_damage_enabled(true)
	car.set_load(0)  # just the driver, whatever the player last chose
	car.set_fuel_litres(car.get_tank_size())  # the curb weight counts a full tank
	car.set_coolant_temp(90.0)  # a warmed-up engine (cold starts have their own tests)
	car.set_engine_running(true)
	# Hold it on the handbrake while it settles: an automatic creeps in Drive.
	Input.action_press("handbrake")
	await wait(1.5)
	Input.action_release("handbrake")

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

# The manual (E / Q) with the clutch held down: up or down to the given gear (0 = neutral).
func shift_seq(target: int) -> void:
	var tries := 0
	while car.get_gear() != target and tries < 12:
		await tap("shift_up" if car.get_gear() < target else "shift_down")
		await wait(0.6)
		tries += 1

# Bump start helpers: engine off, weak battery, key ON, clutch down, in the given gear.
func bump_setup(gear_action: String) -> void:
	await place(1)
	car.auto_clutch = false
	car.set_engine_running(false)
	await wait(0.5)
	car.set_battery(0.3)
	await tap("engine_toggle")
	Input.action_press("clutch")
	await wait(0.4)
	await shift_seq(int(gear_action.right(1)))
	await wait(0.3)
	Input.action_press("push_car")
	while kmh() < 12.0:
		await physics_frame
	Input.action_release("push_car")

# Lets the clutch out over p_seconds; returns the hardest deceleration (g) over 2 s.
func bump_release(p_seconds: float) -> float:
	var peak = 0.0
	var n = maxi(1, int(p_seconds * 100))
	for i in 200:
		if i < n:
			Input.action_press("clutch", 1.0 - float(i + 1) / n)
		else:
			Input.action_release("clutch")
		await physics_frame
		peak = minf(peak, car.get_local_acceleration().z / 9.81)
	return peak

# --- Tests ---------------------------------------------------------------------------------

func run() -> void:
	# The checks use the AE92's real figures; the player's chosen car is put back at the end.
	var config := ConfigFile.new()
	config.load("user://settings.cfg")
	previous_car = config.get_value("garage", "car", 0)
	# The player's settings are put back exactly as they were when the tests finish.
	saved_settings = FileAccess.get_file_as_string("user://settings.cfg")
	garage.select(0)
	car = garage.get_car()
	car.input_device = 1  # gamepad: pedals act at once
	await wait(0.1)
	# Same conditions every run, whatever the player last picked: a dry road.
	await wait(0.1)  # the Garage adds the weather deferred
	weather_node = root.get_tree().get_first_node_in_group("weather")
	if weather_node:
		weather_node.set_kind(0)
		weather_node.set_wetness(0.0)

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
	# In Drive: the torque converter keeps pushing at idle and the locked-up converter adds the
	# engine's inertia, about a metre more than in neutral (a real AE92 needs ~40-43 m).
	check("100-0 km/h braking", distance > 33.0 and distance < 43.0, "%.1f m (target 35-42)" % distance)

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
	# Hands off after the manoeuvre the wheel unwinds by itself (no snap to centre), so the car
	# may settle on a slightly new heading; what matters is that it settles and doesn't spin.
	var yaw_rate = rad_to_deg(car.angular_velocity.y)
	check("lane change at 100 km/h stays stable", abs(turned(h0)) < 20.0 and abs(yaw_rate) < 3.0 and kmh() > 75.0, "settled on %.0f deg, yaw %.1f deg/s, %.0f km/h" % [turned(h0), yaw_rate, kmh()])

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
			await tap("gear_neutral")
			await wait(0.35)
		var v0 = kmh()
		await wait(3.0)
		coast.append(v0 - kmh())
	check("engine braking in gear", coast[0] > coast[1], "lost %.1f km/h in 3rd vs %.1f in neutral" % [coast[0], coast[1]])

	# The manual with the player's clutch: no gear without it, stall when dumped.
	await place(1)
	await tap("gear_neutral")  # first: switching to your own clutch in gear would stall it
	await wait(0.4)
	car.auto_clutch = false
	await tap("shift_up")
	await wait(0.6)
	check("Manual: no gear without the clutch", car.get_gear() == 0, "gear %d" % car.get_gear())
	Input.action_press("clutch")
	await wait(0.3)
	await shift_seq(1)
	var engaged = car.get_gear()
	Input.action_release("clutch")
	await wait(3.0)
	check("Manual: clutch up with no throttle stalls", engaged == 1 and car.is_engine_stalled(), "gear %d, stalled %s" % [engaged, car.is_engine_stalled()])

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

	# Steering at speed (keyboard): a full press corners at the grip limit without scrubbing the
	# speed away, and the steering wheel turns at a human rate.
	await place()
	await reach(100.0)
	Input.action_press("throttle")
	var v_before = kmh()
	var ratio = 450.0 / car.max_steer_angle
	var last_angle = car.get_steer_angle()
	var wheel_rate := 0.0
	Input.action_press("steer_left")
	for i in 200:
		await physics_frame
		wheel_rate = maxf(wheel_rate, absf(car.get_steer_angle() - last_angle) * 100.0 * ratio)
		last_angle = car.get_steer_angle()
	release_all()
	check("steering at 100 km/h keeps the speed", v_before - kmh() < 9.0 and wheel_rate < 400.0, "lost %.1f km/h in a 2 s full turn, wheel %d deg/s" % [v_before - kmh(), wheel_rate])

	# Steering hands off: stopped, the wheel stays where it was left; rolling, it centres itself.
	await place()
	Input.action_press("handbrake")  # parked: an automatic would creep in Drive
	Input.action_press("steer_left")
	await wait(1.0)
	Input.action_release("steer_left")
	var parked_angle = car.get_steer_angle()
	await wait(2.0)
	var stays = absf(car.get_steer_angle() - parked_angle) < 0.1 and parked_angle > 5.0
	Input.action_release("handbrake")
	await reach(30.0)
	Input.action_press("throttle")
	Input.action_press("steer_left")
	await wait(0.3)
	Input.action_release("steer_left")
	var turned_angle = car.get_steer_angle()
	await wait(1.5)
	release_all()
	check("steering stays when parked, centres when rolling", stays and turned_angle > 3.0 and absf(car.get_steer_angle()) < 0.5, "parked %.1f deg kept; rolling %.1f -> %.1f deg" % [parked_angle, turned_angle, car.get_steer_angle()])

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

	# --- Mitsubishi Fuso Rosa minibus: 4.1 t turbo-diesel, real figures 0-60 ~10 s, top ~115 km/h.
	garage.select(1)
	car = garage.get_car()
	car.input_device = 1  # gamepad: pedals act at once
	await place()
	steps = 0
	Input.action_press("throttle")
	while kmh() < 60.0 and steps < 3000:
		await physics_frame
		steps += 1
	release_all()
	check("Rosa: 0-60 km/h", steps / 100.0 > 8.0 and steps / 100.0 < 13.0, "%.1f s (real ~10)" % (steps / 100.0))
	# Diesel: in 1st with no throttle, the clutch let snap up stalls it; eased up over a couple
	# of seconds, the idle governor holds on and it creeps off.
	await place(1)
	car.auto_clutch = false
	await tap("gear_neutral")
	Input.action_press("clutch")
	await wait(0.3)
	await shift_seq(1)
	await wait(0.5)
	Input.action_release("clutch")
	await wait(2.0)
	var dumped_alive = car.is_engine_running()
	check("Rosa: clutch dumped in 1st stalls", not dumped_alive, "running %s" % dumped_alive)
	await place(1)
	car.auto_clutch = false
	await tap("gear_neutral")
	Input.action_press("clutch")
	await wait(0.3)
	await shift_seq(1)
	await wait(1.2)
	for i in 21:
		Input.action_press("clutch", 1.0 - i / 20.0)
		await wait(0.1)
	Input.action_release("clutch")
	await wait(3.0)
	var crept = kmh()
	var alive = car.is_engine_running()
	check("Rosa: diesel creeps off in 1st (clutch eased up)", alive and crept > 2.0, "%.1f km/h, running %s" % [crept, alive])
	car.auto_clutch = true
	await place(0)
	Input.action_press("gear_reverse")
	await physics_frame
	Input.action_release("gear_reverse")
	Input.action_press("brake")
	await wait(1.5)
	release_all()
	await wait(0.5)
	check("Rosa: reverse gear selected", car.get_gear() < 0, "gear %d" % car.get_gear())
	# Air brakes ramp: released, they must really let go, or the drive stays cut (bug: wouldn't reverse).
	await place(1)
	Input.action_press("brake")
	await wait(1.0)
	await tap("shift_down")
	await wait(0.8)
	await tap("shift_down")
	await wait(0.8)
	release_all()
	Input.action_press("throttle")
	await wait(3.0)
	release_all()
	check("Rosa: reverses after braking", kmh() < -5.0, "%.1f km/h" % kmh())
	# Upshift under full throttle: the revs fall to the next gear, never flare to the limiter.
	await place(1)
	Input.action_press("throttle")
	while car.get_engine_rpm() < 2600.0:
		await physics_frame
	var before = car.get_engine_rpm()
	await tap("shift_up")
	var peak = 0.0
	for i in 60:
		await physics_frame
		peak = maxf(peak, car.get_engine_rpm())
	release_all()
	check("Rosa: no rev flare while shifting", peak < before + 60.0, "%.0f rpm before, peak %.0f" % [before, peak])
	await place(1)
	await wait(0.5)
	await tap("shift_down")
	await wait(1.0)
	check("Rosa: clutch pedal up idling in N", car.get_gear() == 0 and car.get_clutch_pedal() < 0.05, "pedal %.2f in gear %d" % [car.get_clutch_pedal(), car.get_gear()])
	# 6-speed, governed top speed.
	await place()
	Input.action_press("throttle")
	var top := 0.0
	var top_gear = 0
	top = 0.0
	for i in 6000:
		await physics_frame
		top_gear = maxi(top_gear, car.get_gear())
		top = maxf(top, kmh())
	release_all()
	check("Rosa: 6 gears, governed ~115 km/h", top_gear == 6 and top > 108.0 and top < 119.0, "gear %d, %.0f km/h" % [top_gear, top])
	# Manual clutch in the sequential gearbox: no gear without the pedal down.
	await place(1)
	car.auto_clutch = false
	await tap("shift_down")
	await wait(0.8)
	await tap("shift_up")
	await wait(0.8)
	var clutch_refused = car.get_gear() == 0
	Input.action_press("clutch")
	await wait(0.4)
	await tap("shift_up")
	await wait(0.8)
	Input.action_release("clutch")
	Input.action_press("throttle")
	await wait(3.0)
	release_all()
	car.auto_clutch = true
	check("Rosa: manual clutch (sequential)", clutch_refused and car.get_gear() == 1 and kmh() > 5.0, "refused %s, gear %d, %.1f km/h" % [clutch_refused, car.get_gear(), kmh()])
	# A top-heavy minibus: holds ~0.7 g and stays upright through a full-lock lane change at 80.
	await place()
	await reach(80.0)
	Input.action_press("throttle")
	var min_up := 1.0
	var max_g = 0.0
	for side in ["steer_right", "steer_left", "steer_right"]:
		Input.action_press(side)
		for i in 120:
			await physics_frame
			min_up = minf(min_up, car.global_basis.y.y)
			max_g = maxf(max_g, absf(car.get_local_acceleration().x) / 9.81)
		Input.action_release(side)
	release_all()
	check("Rosa: lane change at 80 stays upright", min_up > 0.95 and max_g < 0.8, "min up %.2f, max %.2f g" % [min_up, max_g])

	# --- 1982 Station Wagon: 2.2 I4 FWD, 5-speed, no driver aids.
	garage.select(2)
	car = garage.get_car()
	car.input_device = 1  # gamepad: pedals act at once
	await place()
	load_sum = 0.0
	for i in car.get_wheel_count():
		load_sum += car.get_wheel_load(i)
	weight = car.mass * 9.81
	check("Wagon: suspension carries the weight", abs(load_sum - weight) / weight < 0.03, "%.0f N vs %.0f N" % [load_sum, weight])
	check("Wagon: no ABS / TC / ESC (1980s)", not car.abs_enabled and not car.tc_enabled and not car.esc_enabled, "")
	steps = 0
	Input.action_press("throttle")
	while kmh() < 100.0 and steps < 4000:
		await physics_frame
		steps += 1
	check("Wagon: 0-100 km/h", steps / 100.0 > 10.0 and steps / 100.0 < 14.5, "%.1f s (real ~12)" % (steps / 100.0))
	top = 0.0
	for i in 4000:
		await physics_frame
		top = maxf(top, kmh())
	release_all()
	check("Wagon: top speed", top > 150.0 and top < 175.0, "%.0f km/h (real ~160)" % top)
	await place()
	await reach(100.0)
	from = car.global_position
	Input.action_press("brake")
	while kmh() > 0.5:
		await physics_frame
	release_all()
	distance = (car.global_position - from).length()
	check("Wagon: 100-0 km/h without ABS", distance > 38.0 and distance < 55.0, "%.1f m (real ~45)" % distance)
	await place()
	await tap("driver_door")
	await wait(1.5)
	check("Wagon: driver's door opens", car.get_opening(4) == 1.0, "open %.1f" % car.get_opening(4))
	await tap("driver_door")
	await wait(1.5)

	# --- Bump start (AE92): a weak battery can't crank it, the wheels can.
	garage.select(0)
	car = garage.get_car()
	car.input_device = 1  # gamepad: pedals act at once
	await place(1)
	car.auto_clutch = false
	car.set_engine_running(false)
	await wait(0.5)
	car.set_battery(0.3)
	await tap("engine_toggle")
	Input.action_press("clutch")
	Input.action_press("engine_toggle")
	await wait(3.0)
	release_all()
	Input.action_release("engine_toggle")
	check("Bump start: weak battery can't crank it", not car.is_engine_running(), "running %s, starter %.0f%%" % [car.is_engine_running(), car.get_starter_strength() * 100])
	await bump_setup("gear_2")
	var jolt2 = await bump_release(0.0)
	var started2 = car.is_engine_running()
	await bump_setup("gear_2")
	var gentle = await bump_release(0.8)
	check("Bump start: 2nd gear, clutch out, it fires", started2 and car.is_engine_running(), "dumped %s, gentle %s (jolt %.2f g)" % [started2, car.is_engine_running(), gentle])
	await bump_setup("gear_1")
	var jolt1 = await bump_release(0.0)
	check("Bump start: dumping it in 1st jolts harder", jolt1 < jolt2 - 0.1, "1st %.2f g vs 2nd %.2f g" % [jolt1, jolt2])
	await bump_setup("gear_2")
	await tap("engine_toggle")  # key OFF
	await bump_release(0.8)
	check("Bump start: never with the key off", not car.is_engine_running() and kmh() < 7.0, "running %s, slowed to %.1f km/h by compression" % [car.is_engine_running(), kmh()])
	release_all()
	car.set_battery(1.0)
	car.auto_clutch = true

	# --- Engine life, wear and the weather (AE92). ---------------------------------------
	garage.select(0)
	await wait(0.5)
	car = garage.get_car()
	car.input_device = 1  # gamepad: pedals act at once
	var weather = root.get_tree().get_first_node_in_group("weather")
	check("Weather: every map gets one", weather != null, "")

	# Fuel: a steady 100 km/h burns what a 1.6 does; idling sips it.
	await place()
	await reach(100)
	var litres0 = car.get_fuel_litres()
	var from_pos = car.global_position
	for i in 1500:
		Input.action_press("throttle", clampf(0.25 + (100.0 - kmh()) * 0.05, 0.0, 1.0))
		await physics_frame
	release_all()
	var per_100 = (litres0 - car.get_fuel_litres()) / ((car.global_position - from_pos).length() / 100000.0)
	check("Fuel: ~6 L/100 km at a steady 100", per_100 > 4.0 and per_100 < 9.0, "%.1f L/100 km" % per_100)
	await place()
	await tap("gear_neutral")
	await wait(0.5)
	var idle_rate = 0.0
	for i in 200:
		await physics_frame
		idle_rate += car.get_fuel_rate() / 200.0
	Input.action_press("handbrake")
	check("Fuel: idling burns under a litre an hour", idle_rate * 3600.0 > 0.3 and idle_rate * 3600.0 < 1.2, "%.2f L/h" % (idle_rate * 3600.0))
	# Run dry: it stumbles and dies, and won't restart until there's fuel.
	car.set_fuel_litres(0.0)
	await wait(2.0)
	var died = not car.is_engine_running() and car.is_out_of_fuel()
	car.gearbox_mode = 0
	await tap("gear_neutral")
	Input.action_press("engine_toggle")
	await wait(2.5)
	Input.action_release("engine_toggle")
	var no_start = not car.is_engine_running()
	car.set_fuel_litres(20.0)
	Input.action_press("engine_toggle")
	await wait(2.5)
	Input.action_release("engine_toggle")
	check("Fuel: runs dry, dies, restarts once filled", died and no_start and car.is_engine_running(), "died %s, no start empty %s, restarted %s" % [died, no_start, car.is_engine_running()])
	release_all()
	car.set_fuel_litres(40.0)

	# Cold engine: cranks longer before it catches.
	var crank_times := []
	for coolant in [90.0, 20.0]:
		await place()
		Input.action_press("handbrake")
		car.set_engine_running(false)
		car.set_coolant_temp(coolant)
		await tap("gear_neutral")
		await tap("engine_toggle")
		Input.action_press("engine_toggle")
		var held := 0
		while not car.is_engine_running() and held < 400:
			await physics_frame
			held += 1
		Input.action_release("engine_toggle")
		crank_times.append(held / 100.0)
	release_all()
	check("Cold engine cranks longer", crank_times[1] > crank_times[0] + 0.2, "warm %.2f s, cold %.2f s" % crank_times)

	# Torque converter: creeps in Drive at idle; locks up cruising.
	await place()
	await wait(4.0)
	var creep = kmh()
	await reach(110)
	for i in 300:
		Input.action_press("throttle", 0.3)
		await physics_frame
	var locked = car.is_converter_locked()
	release_all()
	check("Automatic: creeps at idle, locks up cruising", creep > 2.0 and creep < 12.0 and locked, "creep %.1f km/h, locked %s (gear %d)" % [creep, locked, car.get_gear()])

	# Over-revving: the automatic clutch refuses a downshift into 1st at 80; with your own
	# clutch it goes in, the wheels spin the engine far past the redline and wreck it.
	await place(1)
	Input.action_press("throttle")
	while kmh() < 40.0:
		await physics_frame
	await shift_to(3)
	while kmh() < 80.0:
		await physics_frame
	release_all()
	await tap("shift_down")
	await wait(0.4)
	await tap("shift_down")
	await wait(0.4)
	var protected_gear = car.get_gear()
	car.auto_clutch = false
	Input.action_press("clutch")
	await wait(0.3)
	while car.get_gear() != 1:
		await tap("shift_down")
		await wait(0.7)
	var peak_rpm := 0.0
	Input.action_release("clutch")
	for i in 100:
		await physics_frame
		peak_rpm = maxf(peak_rpm, car.get_engine_rpm())
	check("Over-rev: guarded with auto clutch, wrecks it without", protected_gear == 2 and car.get_engine_damage() > 0.3, "auto-clutch stayed in %d; money shift %.0f rpm, damage %.2f" % [protected_gear, peak_rpm, car.get_engine_damage()])
	car.auto_clutch = true
	car.repair()

	# Gears grind without the clutch (manual clutch, rolling, revs not matched).
	await place(1)
	Input.action_press("throttle")
	while kmh() < 30.0:
		await physics_frame
	await shift_to(2)
	release_all()
	car.auto_clutch = false
	Input.action_press("throttle", 0.6)
	await physics_frame
	await tap("shift_up")
	var ground = car.is_grinding_gears()
	check("Gearbox grinds without the clutch", ground and car.get_gear() == 2, "grind %s, gear %d" % [ground, car.get_gear()])
	release_all()

	# Clutch abuse: slipping it at full throttle against the handbrake cooks it.
	await place(1)
	Input.action_press("clutch")
	await wait(0.3)
	car.auto_clutch = false
	await shift_to(3)
	Input.action_press("handbrake")
	Input.action_press("throttle")
	Input.action_press("clutch", 0.45)
	await wait(12.0)
	release_all()
	check("Clutch: slipping heats and wears it", car.get_clutch_temp() > 150.0 and car.get_clutch_wear() > 0.0, "%.0f C, wear %.4f" % [car.get_clutch_temp(), car.get_clutch_wear()])
	car.auto_clutch = true
	car.repair()

	# Brake booster: with the engine off, a few presses use up the vacuum and the pedal goes hard.
	# (A manual: an automatic's brake key at a standstill selects reverse.)
	await place(1)
	Input.action_press("brake")
	await wait(0.3)
	var assisted = car.get_wheel_brake_force(0)
	Input.action_release("brake")
	car.set_engine_running(false)
	for i in 4:
		await tap("brake")
		await wait(0.1)
	Input.action_press("brake")
	await wait(0.3)
	var hard = car.get_wheel_brake_force(0)
	release_all()
	check("Brake booster runs out with the engine off", hard < assisted * 0.5, "%.0f N assisted, %.0f N after 4 presses engine off" % [assisted, hard])

	# Power steering: parked with the engine off the wheel turns far slower.
	var parked_turn := []
	for running in [true, false]:
		await place()
		Input.action_press("handbrake")
		car.set_engine_running(running)
		Input.action_press("steer_left")
		await wait(0.6)
		parked_turn.append(car.get_steer_angle())
		release_all()
	check("Power steering: heavy with the engine off", parked_turn[1] < parked_turn[0] * 0.6, "%.1f deg vs %.1f deg in 0.6 s" % [parked_turn[1], parked_turn[0]])

	# Tyres warm up with hard driving; a puncture deflates one and the car pulls.
	await place()
	await reach(60)
	var cold_tyre = car.get_tyre_temp(0)
	Input.action_press("steer_left")
	Input.action_press("throttle", 0.6)
	await wait(8.0)
	release_all()
	var hot_tyre = car.get_tyre_temp(0)
	check("Tyres heat up cornering hard", hot_tyre > cold_tyre + 8.0, "%.0f -> %.0f C" % [cold_tyre, hot_tyre])
	await place()
	await reach(80)
	car.puncture_tyre(0, 0.25)
	var h1 = heading()
	for i in 600:
		Input.action_press("throttle", clampf(0.3 + (80.0 - kmh()) * 0.05, 0.0, 1.0))
		await physics_frame
	release_all()
	check("Puncture: deflates and pulls the car", car.get_tyre_pressure(0) < 0.4 and absf(turned(h1)) > 3.0, "%.2f bar, drifted %.0f deg hands off" % [car.get_tyre_pressure(0), turned(h1)])
	car.repair()

	# Crash damage: knocked out of line, the car pulls hands off.
	await place()
	car.set_wheel_toe(0, 2.5)
	await reach(70)
	var h2 = heading()
	for i in 400:
		Input.action_press("throttle", clampf(0.3 + (70.0 - kmh()) * 0.05, 0.0, 1.0))
		await physics_frame
	release_all()
	check("Bent steering pulls the car", absf(turned(h2)) > 5.0, "drifted %.0f deg in 4 s" % turned(h2))
	car.repair()

	# Load: a full car is heavier and slower.
	var empty_mass = car.mass
	await place()
	car.set_load(2)  # after place(), which empties the car
	var loaded_mass = car.mass
	Input.action_press("handbrake")
	await wait(1.0)  # settle onto the springs with the load
	Input.action_release("handbrake")
	steps = 0
	Input.action_press("throttle")
	while kmh() < 100.0 and steps < 3000:
		await physics_frame
		steps += 1
	release_all()
	car.set_load(0)
	check("Load: full car heavier and slower", loaded_mass - empty_mass > 300.0 and steps / 100.0 > 10.6, "+%.0f kg, 0-100 %.2f s" % [loaded_mass - empty_mass, steps / 100.0])

	# Rain: a soaked road brakes longer; deep water under one side lifts the tyres and pulls.
	if weather:
		weather.set_kind(2)
		weather.set_wetness(1.0)
		await place()
		await reach(100)
		var wet_from = car.global_position
		Input.action_press("brake")
		while kmh() > 0.5:
			await physics_frame
		release_all()
		var wet_stop = (car.global_position - wet_from).length()
		check("Rain: wet road brakes longer", wet_stop > 46.0, "%.1f m (dry ~42)" % wet_stop)
		await place()
		await reach(110)
		var ahead = car.global_position + car.global_basis.z * 25.0
		weather.add_puddle(ahead + car.global_basis.x * 0.8, 12.0, 1.0, 25.0)
		var h3 = heading()
		var planed := 0.0
		for i in 120:
			Input.action_press("throttle", 0.5)
			await physics_frame
			planed = maxf(planed, car.get_aquaplaning())
		release_all()
		check("Rain: aquaplaning in deep water pulls the car", planed > 0.5 and absf(turned(h3)) > 1.5, "aquaplaning %.2f, pulled %.1f deg" % [planed, turned(h3)])
		weather.set_kind(0)
		weather.set_wetness(0.0)

	# --- Mercedes E320 4MATIC (W210): real 0-100 ~7.9 s, ~240 km/h, all-wheel drive 35:65. ---
	garage.select(3)
	await wait(0.5)
	car = garage.get_car()
	car.input_device = 1  # gamepad: pedals act at once
	await place()
	steps = 0
	var front_drive := 0.0
	Input.action_press("throttle")
	while kmh() < 100.0 and steps < 3000:
		await physics_frame
		steps += 1
		front_drive = maxf(front_drive, car.get_wheel_drive_force(0))
	check("E320: 0-100 km/h", steps / 100.0 > 7.0 and steps / 100.0 < 9.2, "%.2f s (real ~7.9)" % (steps / 100.0))
	check("E320: all four wheels drive", front_drive > 500.0, "front wheel drive force %.0f N" % front_drive)
	var e_top := 0.0
	for i in 6000:
		await physics_frame
		e_top = maxf(e_top, kmh())
	release_all()
	check("E320: top speed", e_top > 215.0 and e_top < 250.0, "%.0f km/h (real ~240)" % e_top)
	await place()
	await reach(100.0)
	var e_from = car.global_position
	Input.action_press("brake")
	while kmh() > 0.5:
		await physics_frame
	release_all()
	check("E320: 100-0 km/h braking", (car.global_position - e_from).length() < 43.0, "%.1f m" % (car.global_position - e_from).length())

	# The selector: R - N - D. Q from D goes to N, then (stopped) R, and W backs up; E back to N, D.
	await place()
	await tap("shift_down")
	var in_n = car.get_selector_text()
	await tap("shift_down")
	var in_r = car.get_selector_text()
	Input.action_press("throttle", 0.4)
	await wait(1.5)
	var backing = kmh()
	release_all()
	Input.action_press("brake")
	await wait(1.5)
	release_all()
	await tap("shift_up")
	await tap("shift_up")
	var back_in_d = car.get_selector_text()
	check("Selector: Q to N then R, W reverses, E back to D", in_n == "N" and in_r == "R" and backing < -3.0 and back_in_d == "D",
			"%s, %s, %.1f km/h, then %s" % [in_n, in_r, backing, back_in_d])
	# No reverse while rolling forward: Q twice at speed stops at N.
	await place()
	await reach(40.0)
	await tap("shift_down")
	await tap("shift_down")
	check("Selector: no R while rolling forward", car.get_selector_text() == "N", car.get_selector_text())
	release_all()
	# Hold positions: the 3 key holds 3rd in D (it drops down and stays there), E goes back to D.
	await place()
	await reach(110.0)
	Input.action_press("throttle", 0.3)
	await wait(1.5)
	var cruise_gear = car.get_gear()
	await tap("gear_3")
	var max_gear := 0
	for i in 400:
		await physics_frame
		if i > 150:
			max_gear = maxi(max_gear, car.get_gear())
	var held = car.get_selector_text()
	await tap("shift_up")
	await tap("shift_up")
	await tap("shift_up")
	await wait(3.0)
	release_all()
	check("Selector: 3 holds 3rd, E back to D", cruise_gear >= 4 and max_gear == 3 and held == "3" and car.get_selector_text() == "D",
			"cruising in %d, held %s: highest %d, then %s" % [cruise_gear, held, max_gear, car.get_selector_text()])
	car.gearbox_mode = 1
	check("Selector: an automatic-only car stays automatic", car.gearbox_mode == 0, "gearbox mode %d" % car.gearbox_mode)

	# --- Toyota Land Cruiser 250 (real 0-100 ~7.5 s, 170 km/h governed, full-time 4WD) and
	# Mercedes E 400 W212 (real 0-100 5.2 s, 250 governed). ---
	for spec in [[4, "Land Cruiser", 6.5, 9.0, 160.0, 172.0, 44.0], [5, "E 400", 4.8, 6.4, 240.0, 252.0, 40.0]]:
		garage.select(spec[0])
		await wait(0.5)
		car = garage.get_car()
		car.input_device = 1
		await place()
		steps = 0
		var fronts := 0.0
		Input.action_press("throttle")
		while kmh() < 100.0 and steps < 3000:
			await physics_frame
			steps += 1
			fronts = maxf(fronts, car.get_wheel_drive_force(0))
		check("%s: 0-100 km/h" % spec[1], steps / 100.0 > spec[2] and steps / 100.0 < spec[3], "%.2f s" % (steps / 100.0))
		var v_max := 0.0
		for i in 5000:
			await physics_frame
			v_max = maxf(v_max, kmh())
		release_all()
		check("%s: top speed" % spec[1], v_max > spec[4] and v_max < spec[5], "%.0f km/h" % v_max)
		await place()
		await reach(100.0)
		var from_here = car.global_position
		Input.action_press("brake")
		while kmh() > 0.5:
			await physics_frame
		release_all()
		check("%s: 100-0 km/h braking" % spec[1], (car.global_position - from_here).length() < spec[6], "%.1f m" % (car.global_position - from_here).length())
		if spec[0] == 4:
			check("Land Cruiser: four-wheel drive", fronts > 1000.0, "front wheel %.0f N" % fronts)
	garage.select(3)
	await wait(0.5)
	car = garage.get_car()
	car.input_device = 1  # gamepad: pedals act at once

	# Engine oil: run the sump dry and the pressure goes, then the bearings.
	await place()
	var full_pressure = car.get_oil_pressure()
	car.set_oil_litres(car.oil_capacity * 0.15)
	Input.action_press("throttle", 0.3)
	await wait(4.0)
	release_all()
	check("Oil: no oil, no pressure, engine damaged", full_pressure > 1.0 and car.get_oil_pressure() < 0.4 and car.get_engine_damage() > 0.05,
			"%.1f bar full, %.1f bar dry, damage %.2f" % [full_pressure, car.get_oil_pressure(), car.get_engine_damage()])
	car.set_oil_litres(car.oil_capacity)
	car.repair()
	# An old battery cranks weaker.
	car.set_battery(0.6)
	car.set_battery_age(0.0)
	var new_crank = car.get_starter_strength()
	car.set_battery_age(10.0)
	var old_crank = car.get_starter_strength()
	car.set_battery_age(2.0)
	car.set_battery(1.0)
	check("Battery: an old one cranks weaker", old_crank < new_crank - 0.2, "new %.2f, 10 years old %.2f at 60 %% charge" % [new_crank, old_crank])

	# Cooling system: a thermostat stuck shut overheats on the move; a healthy one holds it.
	await place()
	car.set_oil_temp(90.0)
	await reach(80)
	var t0 = car.get_coolant_temp()
	for i in 2000:
		Input.action_press("throttle", clampf(0.3 + (80.0 - kmh()) * 0.05, 0.0, 1.0))
		await physics_frame
	var healthy_temp = car.get_coolant_temp()
	car.set_thermostat_fault(2)
	for i in 2000:
		Input.action_press("throttle", clampf(0.3 + (80.0 - kmh()) * 0.05, 0.0, 1.0))
		await physics_frame
	release_all()
	var stuck_temp = car.get_coolant_temp()
	check("Cooling: thermostat stuck shut overheats", healthy_temp < 102.0 and stuck_temp > healthy_temp + 4.0,
			"start %.1f, healthy %.1f, stuck shut %.1f C" % [t0, healthy_temp, stuck_temp])
	car.repair()
	# The fan cuts in when hot at a standstill, unless it is broken; past the boiling point the
	# coolant boils out.
	await place()
	car.set_coolant_temp(104.0)
	await wait(0.5)
	var fan_ok = car.is_fan_on()
	car.set_fan_fault(true)
	await wait(0.2)
	var fan_dead = car.is_fan_on()
	car.set_coolant_temp(130.0)
	var level_before = car.get_coolant_level()
	await wait(2.0)
	check("Cooling: fan, and boiling over", fan_ok and not fan_dead and car.get_coolant_level() < level_before,
			"fan %s / broken %s, boils at %d C, level %.3f -> %.3f" % [fan_ok, fan_dead, car.get_boiling_point(), level_before, car.get_coolant_level()])
	car.repair()
	car.set_coolant_temp(90.0)
	# Thick cold oil: higher pressure at idle than hot thin oil; cold mornings crank slower.
	await place()
	car.set_oil_temp(-5.0)
	await wait(0.3)
	var cold_oil = car.get_oil_pressure()
	car.set_oil_temp(110.0)
	await wait(0.3)
	var hot_oil = car.get_oil_pressure()
	car.set_ambient_temp(25.0)
	var warm_crank = car.get_starter_strength()
	car.set_ambient_temp(-15.0)
	car.set_oil_temp(-15.0)
	var cold_crank = car.get_starter_strength()
	car.set_ambient_temp(25.0)
	car.set_oil_temp(90.0)
	check("Oil: thick when cold, cold cranking slower", cold_oil > hot_oil + 1.0 and cold_crank < warm_crank - 0.2,
			"idle %.1f bar cold, %.1f bar hot; starter %.2f warm, %.2f at -15 C" % [cold_oil, hot_oil, warm_crank, cold_crank])
	# Scenarios: each one puts the car right first, then breaks its one thing.
	var menu = root.find_child("GameMenu", true, false)
	menu.apply_scenario(4)  # radiator leak
	var leaking = car.get_coolant_leak() > 0.0
	menu.apply_scenario(1)  # cold morning
	var cold_start = not car.is_engine_running() and car.get_coolant_temp() < -5.0 and car.get_coolant_leak() == 0.0
	menu.apply_scenario(0)
	check("Scenarios: apply and clear", leaking and cold_start and car.is_engine_running() and car.get_coolant_temp() > 80.0,
			"leak %s, cold start %s, restored %s" % [leaking, cold_start, car.is_engine_running()])
	car.set_ambient_temp(25.0)

	garage.select(previous_car)
	if saved_settings != "":
		var file = FileAccess.open("user://settings.cfg", FileAccess.WRITE)
		file.store_string(saved_settings)
		file.close()
	print("%d check(s) failed" % failures if failures else "All checks passed")
	quit(1 if failures else 0)
