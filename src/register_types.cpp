#include "register_types.h"

#include <gdextension_interface.h>

#include <godot_cpp/core/defs.hpp>
#include <godot_cpp/godot.hpp>

#include "camera/chase_camera.h"
#include "camera/fpv_camera.h"
#include "camera/free_camera.h"
#include "cockpit/car_mirror.h"
#include "cockpit/dash_display.h"
#include "cockpit/gauge_dial.h"
#include "cockpit/gear_lever.h"
#include "cockpit/gauge_needle.h"
#include "cockpit/steering_wheel_rotator.h"
#include "cockpit/warning_light.h"
#include "ui/debug_hud.h"
#include "ui/g_meter.h"
#include "ui/virtual_mirror.h"
#include "ui/wheel_gizmos.h"
#include "vehicle/car_controller.h"
#include "vehicle/wheel_meshes.h"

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

	// Cockpit components. They move or restyle their parent node while the game runs,
	// so they are runtime-only and never touch a car model in the editor.
	GDREGISTER_RUNTIME_CLASS(SteeringWheelRotator);
	GDREGISTER_RUNTIME_CLASS(GaugeNeedle);
	GDREGISTER_RUNTIME_CLASS(WarningLight);
	GDREGISTER_RUNTIME_CLASS(DashDisplay);
	GDREGISTER_RUNTIME_CLASS(CarMirror);
	GDREGISTER_RUNTIME_CLASS(GearLever);
	// Builds its own geometry, so the dial is visible in the editor too.
	GDREGISTER_CLASS(GaugeDial);
	// A normal class so the editor still sees a real VehicleBody3D (VehicleWheel3D checks its parent);
	// it skips its own logic in the editor instead.
	GDREGISTER_CLASS(CarController);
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
