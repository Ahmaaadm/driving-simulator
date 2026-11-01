#pragma once

#include <cmath>
#include <cstdint>

// Small sound-synthesis building blocks for the procedural car audio.
namespace dsp {

constexpr double TAU = 6.283185307179586;

// Fast deterministic white noise in -1..1 (xorshift).
struct Noise {
	uint32_t state = 0x9E3779B9u;
	double white() {
		state ^= state << 13;
		state ^= state >> 17;
		state ^= state << 5;
		return double(state) / 2147483648.0 - 1.0;
	}
};

// Second-order filter (RBJ cookbook), direct form II transposed.
struct Biquad {
	double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
	double z1 = 0.0, z2 = 0.0;

	void bandpass(double p_freq, double p_q, double p_rate) { _set(p_freq, p_q, p_rate, 0); }
	void lowpass(double p_freq, double p_q, double p_rate) { _set(p_freq, p_q, p_rate, 1); }
	void highpass(double p_freq, double p_q, double p_rate) { _set(p_freq, p_q, p_rate, 2); }

	double process(double p_in) {
		const double out = b0 * p_in + z1;
		z1 = b1 * p_in - a1 * out + z2;
		z2 = b2 * p_in - a2 * out;
		return out;
	}

private:
	void _set(double p_freq, double p_q, double p_rate, int p_kind) {
		const double freq = std::fmin(p_freq, p_rate * 0.45);
		const double w = TAU * freq / p_rate;
		const double alpha = std::sin(w) / (2.0 * p_q);
		const double cosw = std::cos(w);
		const double a0 = 1.0 + alpha;
		switch (p_kind) {
			case 0: // band-pass, 0 dB peak
				b0 = alpha;
				b1 = 0.0;
				b2 = -alpha;
				break;
			case 1: // low-pass
				b0 = (1.0 - cosw) * 0.5;
				b1 = 1.0 - cosw;
				b2 = b0;
				break;
			default: // high-pass
				b0 = (1.0 + cosw) * 0.5;
				b1 = -(1.0 + cosw);
				b2 = b0;
				break;
		}
		b0 /= a0;
		b1 /= a0;
		b2 /= a0;
		a1 = -2.0 * cosw / a0;
		a2 = (1.0 - alpha) / a0;
	}
};

// Exponentially decaying envelope for one-shot sounds.
struct Envelope {
	double value = 0.0;
	double factor = 0.0; // per-sample decay

	void trigger(double p_amplitude, double p_seconds, double p_rate) {
		value = std::fmax(value, p_amplitude);
		factor = std::exp(-1.0 / (p_seconds * p_rate));
	}
	double next() {
		const double out = value;
		value *= factor;
		return out;
	}
};

// Linear ramp of a control value across one audio buffer, so changes don't click.
struct Ramp {
	double current = 0.0;
	double step = 0.0;
	void to(double p_target, int p_frames) { step = p_frames > 0 ? (p_target - current) / p_frames : 0.0; }
	double next() {
		current += step;
		return current;
	}
};

} // namespace dsp
