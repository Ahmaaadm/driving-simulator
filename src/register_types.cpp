#include "register_types.h"

#include <gdextension_interface.h>

#include <godot_cpp/core/defs.hpp>
#include <godot_cpp/godot.hpp>

#include "audio/car_audio.h"
#include "body/car_light.h"
#include "body/car_opening.h"
#include "camera/chase_camera.h"
#include "camera/fpv_camera.h"
#include "camera/free_camera.h"
#include "cockpit/cabin_light.h"
#include "cockpit/car_mirror.h"
#include "cockpit/dash_display.h"
#include "cockpit/driver_body.h"
#include "cockpit/dash_telltales.h"
#include "cockpit/ignition_key.h"
#include "cockpit/indicator_stalk.h"
#include "cockpit/part_cutter.h"
#include "cockpit/gauge_dial.h"
#include "cockpit/gear_lever.h"
#include "cockpit/pedal_mover.h"
#include "cockpit/gauge_needle.h"
#include "cockpit/steering_wheel_rotator.h"
#include "cockpit/warning_light.h"
#include "ui/debug_hud.h"
#include "ui/driving_score.h"
#include "ui/drive_mode_notice.h"
#include "ui/loading_screen.h"
#include "world/traffic_light.h"
#include "vehicle/exhaust_smoke.h"
#include "ui/g_meter.h"
#include "ui/game_menu.h"
#include "ui/mini_map.h"
#include "cockpit/car_radio.h"
#include "world/cloud_layer.h"
#include "ui/radio_panel.h"
#include "world/parking_lot.h"
#include "ui/speedometer.h"
#include "ui/status_hint.h"
#include "ui/virtual_mirror.h"
#include "ui/wheel_gizmos.h"
#include "vehicle/car_controller.h"
#include "vehicle/wheel_meshes.h"
#include "world/garage.h"
#include "world/road.h"
#include "world/road_terrain.h"
#include "world/time_of_day.h"
#include "world/weather.h"
#include "world/parking_course.h"
#include "ui/graphics_settings.h"
#include "ui/main_menu.h"
#include "cockpit/mirror_adjuster.h"
#include "ui/car_tips.h"
#include "ui/tutorial.h"
#include "vehicle/parking_sensors.h"
#include "ui/car_details.h"
#include "cockpit/digital_display.h"
#include "cockpit/wiper_arm.h"

using namespace godot;

void initialize_driving_sim_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}

	// RUNTIME classes only run their logic in the game, not inside the editor.
	GDREGISTER_RUNTIME_CLASS(FreeCamera);
	GDREGISTER_RUNTIME_CLASS(ChaseCamera);
	GDREGISTER_RUNTIME_CLASS(FPVCamera);
	GDREGISTER_RUNTIME_CLASS(DebugHud);
	GDREGISTER_RUNTIME_CLASS(WheelGizmos);
	GDREGISTER_RUNTIME_CLASS(GMeter);
	GDREGISTER_RUNTIME_CLASS(VirtualMirror);
	GDREGISTER_RUNTIME_CLASS(GameMenu);
	GDREGISTER_RUNTIME_CLASS(CarAudio);
	GDREGISTER_RUNTIME_CLASS(StatusHint);
	GDREGISTER_RUNTIME_CLASS(Speedometer);
	GDREGISTER_RUNTIME_CLASS(MiniMap);
	GDREGISTER_RUNTIME_CLASS(CarRadio);
	GDREGISTER_RUNTIME_CLASS(CloudLayer);
	GDREGISTER_RUNTIME_CLASS(RadioPanel);
	GDREGISTER_RUNTIME_CLASS(ParkingLot);
	GDREGISTER_RUNTIME_CLASS(TimeOfDay);
	GDREGISTER_RUNTIME_CLASS(Weather);
	GDREGISTER_RUNTIME_CLASS(ParkingSensors);
	GDREGISTER_RUNTIME_CLASS(ParkingCourse);
	GDREGISTER_RUNTIME_CLASS(GraphicsSettings);
	GDREGISTER_RUNTIME_CLASS(GraphicsPage);
	GDREGISTER_RUNTIME_CLASS(MainMenu);
	GDREGISTER_RUNTIME_CLASS(MirrorAdjuster);
	GDREGISTER_RUNTIME_CLASS(CarTips);
	GDREGISTER_RUNTIME_CLASS(DrivingScore);
	GDREGISTER_RUNTIME_CLASS(DriveModeNotice);
	GDREGISTER_RUNTIME_CLASS(LoadingScreen);
	GDREGISTER_RUNTIME_CLASS(TrafficLight);
	GDREGISTER_RUNTIME_CLASS(ExhaustSmoke);
	GDREGISTER_RUNTIME_CLASS(Tutorial);
	GDREGISTER_RUNTIME_CLASS(CarDetails);
	GDREGISTER_CLASS(DigitalDisplayCanvas);
	GDREGISTER_RUNTIME_CLASS(DigitalDisplay);
	GDREGISTER_RUNTIME_CLASS(WiperArm);
	GDREGISTER_RUNTIME_CLASS(Garage);

	// Cockpit components. They move or restyle their parent node while the game runs,
	// so they are runtime-only and never touch a car model in the editor.
	GDREGISTER_RUNTIME_CLASS(SteeringWheelRotator);
	GDREGISTER_RUNTIME_CLASS(GaugeNeedle);
	GDREGISTER_RUNTIME_CLASS(WarningLight);
	GDREGISTER_RUNTIME_CLASS(DashDisplay);
	GDREGISTER_RUNTIME_CLASS(CarMirror);
	GDREGISTER_RUNTIME_CLASS(GearLever);
	GDREGISTER_RUNTIME_CLASS(PedalMover);
	GDREGISTER_RUNTIME_CLASS(DashTelltales);
	GDREGISTER_RUNTIME_CLASS(IgnitionKey);
	GDREGISTER_RUNTIME_CLASS(IndicatorStalk);
	GDREGISTER_RUNTIME_CLASS(PartCutter);
	GDREGISTER_RUNTIME_CLASS(CabinLight);
	GDREGISTER_RUNTIME_CLASS(DriverBody);
	// Body components: lights that glow and shine, windows / bonnet / trunk that open.
	GDREGISTER_RUNTIME_CLASS(CarLight);
	GDREGISTER_RUNTIME_CLASS(CarOpening);
	// Builds its own geometry, so the dial is visible in the editor too.
	GDREGISTER_CLASS(GaugeDial);
	// A normal class so the editor still sees a real VehicleBody3D (VehicleWheel3D checks its parent);
	// it skips its own logic in the editor instead.
	GDREGISTER_CLASS(CarController);
	// Builds its mesh from its curve, so the road shows (and updates) in the editor too.
	GDREGISTER_CLASS(Road);
	GDREGISTER_RUNTIME_CLASS(RoadTerrain);
	// Moves a model's wheel meshes onto the physics wheel when the game starts.
	GDREGISTER_RUNTIME_CLASS(WheelMeshes);
}

void uninitialize_driving_sim_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}

extern "C" {
// Must match entry_symbol in game/driving_sim.gdextension.
GDExtensionBool GDE_EXPORT driving_sim_library_init(GDExtensionInterfaceGetProcAddress p_get_proc_address, GDExtensionClassLibraryPtr p_library, GDExtensionInitialization *r_initialization) {
	GDExtensionBinding::InitObject init_obj(p_get_proc_address, p_library, r_initialization);

	init_obj.register_initializer(initialize_driving_sim_module);
	init_obj.register_terminator(uninitialize_driving_sim_module);
	init_obj.set_minimum_library_initialization_level(MODULE_INITIALIZATION_LEVEL_SCENE);

	return init_obj.init();
}
}
