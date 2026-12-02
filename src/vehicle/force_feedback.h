#pragma once

// Steering wheel force feedback through Linux evdev (Godot only offers gamepad rumble).
// It finds the first input device that can play a constant force (FF_CONSTANT: wheels can,
// gamepads only rumble), turns its own centring spring off and plays one endless constant
// force whose level follows set_force(). It needs read/write access to /dev/input/event*
// (desktop sessions give it for game controllers); without a device it does nothing.
// Other platforms: a stub that does nothing.
class ForceFeedback {
public:
	~ForceFeedback() { close(); }

	// -1..+1: + turns the wheel left (our steer convention). Opens the device on first use.
	void set_force(double p_force);
	void close();
	bool is_active() const { return fd >= 0; }
	bool inverted = false; // for wheels whose drivers take the direction the other way

private:
	bool _open();

	int fd = -1;
	int effect = -1;
	int level = 0; // last level sent
	double retry = 0.0; // calls until the next device search after a failure
	bool searched = false;
};
