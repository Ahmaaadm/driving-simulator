#pragma once

#include <godot_cpp/classes/gpu_particles3d.hpp>
#include <godot_cpp/classes/particle_process_material.hpp>

#include "core/node_ref.h"

class CarController;

// Smoke from the tailpipe, at the back of the car on the right. What comes out follows the
// engine: white steam from a cold engine (more on a cold day), a dark puff when a diesel is
// floored before its turbo spools, blue-grey smoke from a worn engine burning oil, and only a
// faint haze from a healthy warm one. Nothing with the engine off. Added to every car.
class ExhaustSmoke : public godot::GPUParticles3D {
	GDCLASS(ExhaustSmoke, godot::GPUParticles3D)

public:
	void _ready() override;
	void _process(double p_delta) override;

protected:
	static void _bind_methods() {}

private:
	NodeRef<CarController> car_ref;
	godot::Ref<godot::ParticleProcessMaterial> process;
	double puff = 0.0; // the diesel's black puff, decays after a stab of throttle
	double last_throttle = 0.0;
};
