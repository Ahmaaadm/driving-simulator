#include "vehicle/force_feedback.h"

#include <cmath>

#ifdef __linux__
// Godot first: linux/input.h defines KEY_* macros that would break its key enums.
#include <godot_cpp/variant/utility_functions.hpp>

#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <cstring>
#include <string>

namespace {
constexpr int BITS_PER_LONG = sizeof(long) * 8;
bool test_bit(int p_bit, const unsigned long *p_bits) {
	return (p_bits[p_bit / BITS_PER_LONG] >> (p_bit % BITS_PER_LONG)) & 1UL;
}

void send(int p_fd, int p_code, int p_value) {
	input_event event{};
	event.type = EV_FF;
	event.code = p_code;
	event.value = p_value;
	(void)!write(p_fd, &event, sizeof(event));
}
} // namespace

bool ForceFeedback::_open() {
	DIR *dir = opendir("/dev/input");
	if (!dir) {
		return false;
	}
	while (dirent *entry = readdir(dir)) {
		if (std::strncmp(entry->d_name, "event", 5) != 0) {
			continue;
		}
		const std::string path = std::string("/dev/input/") + entry->d_name;
		const int candidate = ::open(path.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
		if (candidate < 0) {
			continue;
		}
		unsigned long features[(FF_MAX + BITS_PER_LONG) / BITS_PER_LONG] = {};
		if (ioctl(candidate, EVIOCGBIT(EV_FF, sizeof(features)), features) < 0 || !test_bit(FF_CONSTANT, features)) {
			::close(candidate);
			continue;
		}
		ff_effect constant{};
		constant.type = FF_CONSTANT;
		constant.id = -1;
		constant.direction = 0x4000;
		constant.u.constant.level = 0;
		constant.replay.length = 0; // endless
		if (ioctl(candidate, EVIOCSFF, &constant) < 0) {
			::close(candidate);
			continue;
		}
		char name[128] = "?";
		ioctl(candidate, EVIOCGNAME(sizeof(name)), name);
		fd = candidate;
		effect = constant.id;
		level = 0;
		if (test_bit(FF_AUTOCENTER, features)) {
			send(fd, FF_AUTOCENTER, 0); // the car centres the wheel itself
		}
		if (test_bit(FF_GAIN, features)) {
			send(fd, FF_GAIN, 0xFFFF);
		}
		send(fd, effect, 1); // play
		godot::UtilityFunctions::print("Force feedback on ", name, " (", path.c_str(), ")");
		break;
	}
	closedir(dir);
	return fd >= 0;
}

void ForceFeedback::set_force(double p_force) {
	if (fd < 0) {
		if (retry > 0.0) {
			retry -= 1.0;
			return;
		}
		if (!_open()) {
			retry = 300.0; // look again in a few seconds (a wheel plugged in later)
			if (!searched) {
				godot::UtilityFunctions::print("Force feedback: no wheel that can play a constant force (or no access to /dev/input)");
			}
			searched = true;
			return;
		}
	}
	const double force = std::fmax(-1.0, std::fmin(1.0, inverted ? -p_force : p_force));
	const int target = int(std::lround(force * 32767.0));
	if (std::abs(target - level) < 64) {
		return;
	}
	ff_effect constant{};
	constant.type = FF_CONSTANT;
	constant.id = effect;
	constant.direction = 0x4000;
	constant.u.constant.level = target;
	constant.replay.length = 0;
	if (ioctl(fd, EVIOCSFF, &constant) < 0) {
		close(); // unplugged
		return;
	}
	level = target;
}

void ForceFeedback::close() {
	if (fd < 0) {
		return;
	}
	if (effect >= 0) {
		send(fd, effect, 0);
		ioctl(fd, EVIOCRMFF, effect);
	}
	::close(fd);
	fd = -1;
	effect = -1;
}

#else

void ForceFeedback::set_force(double) {}
void ForceFeedback::close() {}
bool ForceFeedback::_open() { return false; }

#endif
