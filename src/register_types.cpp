#include "register_types.h"

#include <gdextension_interface.h>

#include <godot_cpp/core/defs.hpp>
#include <godot_cpp/godot.hpp>

#include "camera/chase_camera.h"
#include "camera/fpv_camera.h"
#include "camera/free_camera.h"
#include "ui/debug_hud.h"
#include "ui/g_meter.h"
#include "ui/wheel_gizmos.h"
#include "vehicle/car_controller.h"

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
	// A normal class so the editor still sees a real VehicleBody3D (VehicleWheel3D checks its parent);
	// it skips its own logic in the editor instead.
	GDREGISTER_CLASS(CarController);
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
