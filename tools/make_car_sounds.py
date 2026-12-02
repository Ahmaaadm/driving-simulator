#!/usr/bin/env python3
"""Builds the car sound pack in game/audio/car/ from CC0 Freesound recordings (see CREDITS.md).

    python3 tools/make_car_sounds.py [folder for the recordings]

The recordings (Freesound previews, listed in SOURCES) are downloaded into the folder first if
they are not there yet.

Engine loops: the firing frequency of a 4-cylinder (rpm / 30 Hz) is followed through a real
interior rev sweep, a short window around each target rpm is resampled so its pitch is exactly
constant, and its ends are crossfaded over whole firing cycles so it loops without a click.
Each loop also gets an "off" copy (throttle closed: the intake roar filtered away).
Needs ffmpeg and numpy.
"""
import os
import subprocess
import sys
import urllib.request
import wave

import numpy as np

RATE = 44100
AUDIO = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "game", "audio")
OUT = os.path.join(AUDIO, "car")

# Freesound id -> HQ preview. All CC0; credits in CREDITS.md.
SOURCES = {
    "333320": "https://cdn.freesound.org/previews/333/333320_2115985-hq.mp3",  # interior rev sweep
    "386793": "https://cdn.freesound.org/previews/386/386793_7236624-hq.mp3",  # idle loop
    "818292": "https://cdn.freesound.org/previews/818/818292_13610145-hq.mp3",  # starter + catch
    "818297": "https://cdn.freesound.org/previews/818/818297_13610145-hq.mp3",  # key
    "71739": "https://cdn.freesound.org/previews/71/71739_995351-hq.mp3",  # tyre squeal
    "556122": "https://cdn.freesound.org/previews/556/556122_4774366-hq.mp3",  # interior road noise
    "116598": "https://cdn.freesound.org/previews/116/116598_2073257-hq.mp3",  # gear shifts
    "322130": "https://cdn.freesound.org/previews/322/322130_2884593-hq.mp3",  # Toyota Camry horn
    "431816": "https://cdn.freesound.org/previews/431/431816_5340249-hq.mp3",  # indicator relay
    "818301": "https://cdn.freesound.org/previews/818/818301_13610145-hq.mp3",  # electric windows
    "181460": "https://cdn.freesound.org/previews/181/181460_3366310-hq.mp3",  # six-cylinder revs (Mercedes engine)
    "112075": "https://cdn.freesound.org/previews/112/112075_682033-hq.mp3",  # start and idle (Mercedes start)
    "721010": "https://cdn.freesound.org/previews/721/721010_12024110-hq.mp3",  # bus diesel drive (Rosa engine)
    "868287": "https://cdn.freesound.org/previews/868/868287_10594370-hq.mp3",  # minibus start
    "379389": "https://cdn.freesound.org/previews/379/379389_7024255-hq.mp3",  # bus engine shutdown, inside
    "197166": "https://cdn.freesound.org/previews/197/197166_389864-hq.mp3",  # truck reverse beeper
}


def download(src):
    os.makedirs(src, exist_ok=True)
    for sound_id, url in SOURCES.items():
        path = os.path.join(src, sound_id + ".mp3")
        if not os.path.exists(path):
            print(f"  downloading {sound_id}")
            request = urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0"})
            with urllib.request.urlopen(request) as response, open(path, "wb") as f:
                f.write(response.read())


def load(path, start=0.0, length=None):
    # Decode the whole file and cut here: ffmpeg's -ss on an mp3 starts with ~20 ms of silence.
    raw = subprocess.run(["ffmpeg", "-v", "quiet", "-i", path, "-ac", "1", "-ar", str(RATE), "-f", "s16le", "-"],
                         capture_output=True, check=True).stdout
    x = np.frombuffer(raw, dtype=np.int16) / 32768.0
    a = int(start * RATE)
    return x[a:a + int(length * RATE)] if length else x[a:]


def save(name, x, peak=0.7, folder=None):
    x = x / (np.max(np.abs(x)) + 1e-9) * peak
    with wave.open(os.path.join(folder or OUT, name + ".wav"), "wb") as f:
        f.setnchannels(1)
        f.setsampwidth(2)
        f.setframerate(RATE)
        f.writeframes((np.clip(x, -1, 1) * 32767).astype(np.int16).tobytes())
    print(f"  {name}.wav  {len(x) / RATE:.2f} s")


def rms_level(x, db=-15.0):
    """Scales to an RMS level (dB), so loops crossfade at matching loudness."""
    x = x * (10 ** (db / 20) / (np.sqrt(np.mean(x ** 2)) + 1e-9))
    return x / max(1.0, np.max(np.abs(x)) / 0.98)


def save_raw(name, x, folder):
    """Saves without normalising (the level is already set)."""
    save(name, x, peak=np.max(np.abs(x)), folder=folder)


def fade(x, fade_in=0.005, fade_out=0.05):
    x = x.copy()
    a, b = int(fade_in * RATE), int(fade_out * RATE)
    if a:
        x[:a] *= np.linspace(0, 1, a)
    if b:
        x[-b:] *= np.linspace(1, 0, b)
    return x


def highpass(x, hz):
    """Zero-phase FFT high-pass (circular, so a loop stays a loop)."""
    spec = np.fft.rfft(x)
    f = np.fft.rfftfreq(len(x), 1 / RATE)
    spec *= 1 / (1 + (hz / np.maximum(f, 1e-3)) ** 4)
    return np.fft.irfft(spec, len(x))


def lowpass(x, hz):
    spec = np.fft.rfft(x)
    f = np.fft.rfftfreq(len(x), 1 / RATE)
    spec *= 1 / (1 + (f / hz) ** 4)
    return np.fft.irfft(spec, len(x))


def best_loop_length(x, shortest, longest, overlap):
    """Loop length (samples) whose end lines up in phase with the start, for tonal sounds."""
    head = x[:overlap]
    scores = [np.dot(head, x[n:n + overlap]) / (np.linalg.norm(x[n:n + overlap]) + 1e-9) for n in range(shortest, longest)]
    return shortest + int(np.argmax(scores))


def loop_crossfade(x, length, overlap):
    """First `length` samples of x, with x[length:length+overlap] blended into the start."""
    w = np.sin(np.linspace(0, np.pi / 2, overlap)) ** 2
    out = x[:length].copy()
    out[:overlap] = x[:overlap] * w + x[length:length + overlap] * (1 - w)
    return out


# --- Engine firing-frequency tracking -----------------------------------------------------------

def harmonic_score(x, t, win=0.16):
    n = int(win * RATE)
    i = int(t * RATE) - n // 2
    seg = x[max(i, 0):max(i, 0) + n]
    spec = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 1 << 16))
    freqs = np.fft.rfftfreq(1 << 16, 1 / RATE)
    return lambda g: sum(np.interp(g * h, freqs, spec) / h ** 0.3 for h in range(1, 7))


def track(x, seed_t, seed_f, t0, t1, hop=0.01):
    found = {}
    for direction in (1, -1):
        f, t = seed_f, seed_t
        while t0 <= t <= t1:
            score = harmonic_score(x, t)
            cand = np.linspace(f * 0.96, f * 1.04, 33)
            f = cand[np.argmax([score(c) for c in cand])]
            found[round(t, 3)] = f
            t += hop * direction
    ts = np.array(sorted(found))
    fs = np.array([found[t] for t in ts])
    # Smooth: a real engine cannot change pitch faster than this.
    k = 15
    fs = np.convolve(np.pad(fs, k, mode="edge"), np.ones(2 * k + 1) / (2 * k + 1), mode="same")[k:-k]
    return ts, fs


def flatten(x, ts, fs, target, seconds):
    """`seconds` of audio around the moment the engine passes `target` Hz, resampled to hold
    exactly `target` Hz: each output sample steps the source on by target / f(t) samples."""
    centre = np.interp(target, fs, ts)
    out_n = int(seconds * RATE)
    # Walk backwards and forwards from the centre so it stays centred.
    pos = np.empty(out_n)
    half = out_n // 2
    t = centre
    for i in range(half, out_n):
        pos[i] = t
        t += target / np.interp(t, ts, fs) / RATE
    t = centre
    for i in range(half - 1, -1, -1):
        t -= target / np.interp(t, ts, fs) / RATE
        pos[i] = t
    return np.interp(pos * RATE, np.arange(len(x)), x)


def track_peak(x, segments, span=0.08, win=0.25, hop=0.02):
    """Follows the strongest spectral line from each (seed time, seed Hz, start, end) segment."""
    found = {}
    for seed_t, seed_f, t0, t1 in segments:
        for direction in (1, -1):
            f, t = seed_f, seed_t
            while t0 <= t <= t1:
                n = int(win * RATE)
                i = int(t * RATE) - n // 2
                seg = x[max(i, 0):max(i, 0) + n]
                spec = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 1 << 17))
                freqs = np.fft.rfftfreq(1 << 17, 1 / RATE)
                cand = np.linspace(f * (1 - span), f * (1 + span), 81)
                f = cand[np.argmax(np.interp(cand, freqs, spec))]
                found[round(t, 3)] = f
                t += hop * direction
    ts = np.array(sorted(found))
    return ts, np.array([found[t] for t in ts])


def flatten_at(x, ts, fs, centre, target, seconds):
    """Like flatten, around a given moment (for tracks that go up and down)."""
    out_n = int(seconds * RATE)
    pos = np.empty(out_n)
    half = out_n // 2
    t = centre
    for i in range(half, out_n):
        pos[i] = t
        t += target / np.interp(t, ts, fs) / RATE
    t = centre
    for i in range(half - 1, -1, -1):
        t -= target / np.interp(t, ts, fs) / RATE
        pos[i] = t
    return np.interp(pos * RATE, np.arange(len(x)), x)


def mercedes_pack(src):
    """Mercedes (E320, E 400): a smooth six's revs (the firing line is rpm / 20 Hz) for the engine loops,
    and a real V12 catching for the start."""
    folder = os.path.join(AUDIO, "mercedes")
    os.makedirs(folder, exist_ok=True)
    revs = load(os.path.join(src, "181460.mp3"))
    ts, fs = track_peak(revs, ((24.0, 165.0, 8.7, 29.5), (51.0, 165.0, 41.0, 56.0)))
    # rpm -> (window to look in) where the revs pass that rpm cleanly, slowest rises / holds.
    targets = {1100: (41.2, 44.3), 1500: (41.2, 44.3), 1900: (11.5, 13.0), 2400: (46.2, 48.0), 2800: (16.5, 18.2), 3450: (22.5, 27.2)}
    for rpm, (a, b) in targets.items():
        f0 = rpm / 20.0
        window = (ts >= a) & (ts <= b)
        centre = ts[window][np.argmin(np.abs(fs[window] - f0))]
        cycles = int(round(0.6 * f0))
        length = int(round(cycles * RATE / f0))
        overlap = int(round(max(4, cycles // 4) * RATE / f0))
        raw = flatten_at(revs, ts, fs, centre, f0, (length + overlap) / RATE + 0.01)
        loop = highpass(loop_crossfade(raw, length, overlap), 25)
        save_raw(f"engine_on_{rpm}", rms_level(loop), folder)
        save_raw(f"engine_off_{rpm}", rms_level(lowpass(loop, 900 + rpm * 0.15)), folder)
    # Idle: 620 rpm (31 Hz), steady from 4 to 7.3 s.
    idle = revs[int(4.0 * RATE):int(7.3 * RATE)]
    level = np.sqrt(np.mean(idle ** 2))
    idle = np.clip(idle, -5 * level, 5 * level)  # the recording has a few clicks
    length = best_loop_length(idle, int(2.4 * RATE), int(2.7 * RATE), int(0.3 * RATE))
    save_raw("engine_idle_620", rms_level(highpass(loop_crossfade(idle, length, int(0.3 * RATE)), 25)), folder)
    # Start: the starter cranking, then a real V12 catching and settling.
    crank = fade(highpass(load(os.path.join(src, "818292.mp3"), 4.65, 0.9), 25), 0.02, 0.08)
    catch = fade(highpass(load(os.path.join(src, "112075.mp3"), 0.55, 2.0), 25), 0.03, 0.7)
    crank = crank / (np.max(np.abs(crank)) + 1e-9) * 0.6
    catch = catch / (np.max(np.abs(catch)) + 1e-9)
    overlap = int(0.05 * RATE)
    start = np.concatenate([crank, np.zeros(len(catch) - overlap)])
    start[len(crank) - overlap:] += catch
    save("engine_start", start, peak=0.9, folder=folder)


def track_harmonics(x, t_from, t_to, f, hop=0.02, harmonics=12):
    """Follows a fundamental from (t_from, f) to t_to by its whole ladder of harmonics."""
    out = []
    step = hop if t_to > t_from else -hop
    t = t_from
    while (t <= t_to) if step > 0 else (t >= t_to):
        n = int(0.3 * RATE)
        i = int(t * RATE) - n // 2
        seg = x[max(i, 0):max(i, 0) + n]
        spec = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 1 << 18))
        freqs = np.fft.rfftfreq(1 << 18, 1 / RATE)
        cand = np.linspace(f * 0.97, f * 1.03, 61)
        f = cand[int(np.argmax([sum(np.interp(k * h, freqs, spec) / h ** 0.4 for h in range(1, harmonics + 1)) for k in cand]))]
        out.append((t, f))
        t += step
    out.sort()
    return np.array([o[0] for o in out]), np.array([o[1] for o in out])


def rosa_pack(src):
    """Mitsubishi Fuso Rosa (4.9 l turbo-diesel, idle 650 rpm): loops from a bus diesel's drive
    (an on-load sweep from idle to 3.2x and a coast-down), a minibus start, a shutdown heard
    from inside and a truck reverse beeper."""
    folder = os.path.join(AUDIO, "rosa")
    os.makedirs(folder, exist_ok=True)
    idle_rpm = 650.0
    drive = load(os.path.join(src, "721010.mp3"))
    f0 = 16.58  # the recording's idle fundamental (Hz)
    up_t, up_f = track_harmonics(drive, 16.0, 20.4, f0)
    down_t, down_f = track_harmonics(drive, 8.5, 0.2, f0)

    def loop_at(ts, fs, rpm, window):
        target = f0 * rpm / idle_rpm
        a, b = window
        sel = (ts >= a) & (ts <= b)
        centre = ts[sel][np.argmin(np.abs(fs[sel] - target))]
        cycles = int(round(0.6 * target))
        length = int(round(cycles * RATE / target))
        overlap = int(round(max(4, cycles // 4) * RATE / target))
        raw = flatten_at(drive, ts, fs, centre, target, (length + overlap) / RATE + 0.01)
        return highpass(loop_crossfade(raw, length, overlap), 25)

    for rpm in (800, 1000, 1300, 1650, 2000):
        on = loop_at(up_t, up_f, rpm, (16.0, 20.4))
        save_raw(f"engine_on_{rpm}", rms_level(on), folder)
        if rpm <= 1400:
            window = (4.2, 8.5) if rpm < 1150 else (0.2, 3.2)
            save_raw(f"engine_off_{rpm}", rms_level(loop_at(down_t, down_f, rpm, window)), folder)
        else:
            save_raw(f"engine_off_{rpm}", rms_level(lowpass(on, 700 + rpm * 0.2)), folder)
    idle = drive[int(9.0 * RATE):int(15.5 * RATE)]
    length = best_loop_length(idle, int(3.0 * RATE), int(3.5 * RATE), int(0.3 * RATE))
    save_raw("engine_idle_650", rms_level(highpass(loop_crossfade(idle, length, int(0.3 * RATE)), 25)), folder)

    save("engine_start", fade(highpass(load(os.path.join(src, "868287.mp3"), 0.0, 4.5), 25), 0.01, 0.8), peak=0.9, folder=folder)
    save("engine_stop", fade(highpass(load(os.path.join(src, "379389.mp3"), 0.45, 2.0), 25), 0.01, 0.6), peak=0.8, folder=folder)
    beeper = load(os.path.join(src, "197166.mp3"), 0.0, 1.0)
    save("reverse_beeper", loop_crossfade(beeper, int(0.6415 * RATE), int(0.01 * RATE)), peak=0.7, folder=folder)


def engine_loops(src):
    sweep = load(os.path.join(src, "333320.mp3"))
    ts, fs = track(sweep, 4.4, 84, 3.9, 9.0)
    print(f"  sweep covers {fs.min() * 30:.0f}-{fs.max() * 30:.0f} rpm")
    for rpm in (2600, 3000, 3500, 4000, 4500):
        f0 = rpm / 30
        cycles = int(round(0.55 * f0))  # ~0.55 s of whole firing cycles
        length = int(round(cycles * RATE / f0))
        overlap = int(round(max(4, cycles // 4) * RATE / f0))
        raw = flatten(sweep, ts, fs, f0, (length + overlap) / RATE + 0.01)
        loop = highpass(loop_crossfade(raw, length, overlap), 25)
        save(f"engine_on_{rpm}", loop, peak=0.7)
        save(f"engine_off_{rpm}", lowpass(loop, 1100 + rpm * 0.15), peak=0.7)

    idle = highpass(load(os.path.join(src, "386793.mp3")), 25)
    f0 = 858 / 30
    cycles = int(round(3.0 * f0))
    length = int(round(cycles * RATE / f0))
    overlap = int(round(12 * RATE / f0))
    start = int(1.0 * RATE)
    save("engine_idle_858", loop_crossfade(idle[start:], length, overlap), peak=0.7)


def effects(src):
    # Long, steady squeal of a sliding car; loop 9 s of it with a half-second crossfade.
    squeal = load(os.path.join(src, "71739.mp3"), 3.6, 10.0)
    # Softened: the top end of the recording is a harsh whistle; keep the rubber's body.
    squeal = lowpass(highpass(squeal, 250), 3200)
    save("tyre_squeal", loop_crossfade(squeal, int(9.0 * RATE), int(0.6 * RATE)), peak=0.8)

    # Interior rolling noise, used for road rumble.
    road = highpass(load(os.path.join(src, "556122.mp3"), 2.0, 26.0), 30)
    save("road_interior", loop_crossfade(road, int(25.0 * RATE), int(1.0 * RATE)), peak=0.7)

    # Key turned to ON (click), and the real start: fuel pump, starter crank, catch and flare.
    save("key_on", fade(load(os.path.join(src, "818297.mp3"), 0.53, 0.45), 0.003, 0.15), peak=0.6)
    save("key_off", fade(load(os.path.join(src, "818297.mp3"), 1.22, 0.3), 0.003, 0.12), peak=0.4)
    save("engine_start", fade(highpass(load(os.path.join(src, "818292.mp3"), 4.65, 2.3), 25), 0.02, 0.6), peak=0.9)

    # Gearstick going into gear.
    for i, (a, b) in enumerate(((0.57, 0.4), (2.52, 0.45), (5.36, 0.4))):
        save(f"gear_shift_{i + 1}", fade(load(os.path.join(src, "116598.mp3"), a, b), 0.003, 0.12), peak=0.6)


def body(src):
    # Horn: the steady middle of a real Toyota horn honk, looped while the button is held.
    horn = load(os.path.join(src, "322130.mp3"), 1.435, 0.11)
    length = best_loop_length(horn, int(0.06 * RATE), int(0.09 * RATE), int(0.015 * RATE))
    save("horn", highpass(loop_crossfade(horn, length, int(0.015 * RATE)), 150), peak=0.8)

    # Indicator relay: it clicks on (tick) and off (tock) every 0.4 s.
    save("indicator_on", fade(load(os.path.join(src, "431816.mp3"), 0.19, 0.12), 0.002, 0.04), peak=0.7)
    save("indicator_off", fade(load(os.path.join(src, "431816.mp3"), 0.59, 0.12), 0.002, 0.04), peak=0.55)

    # Electric window: the motor's hum (looped while the glass moves) and the stop at each end.
    motor = highpass(load(os.path.join(src, "818301.mp3"), 1.0, 2.0), 60)
    save("window_motor", loop_crossfade(motor, int(1.7 * RATE), int(0.3 * RATE)), peak=0.5)
    save("window_open_stop", fade(load(os.path.join(src, "818301.mp3"), 2.9, 0.35), 0.01, 0.15), peak=0.5)
    save("window_closed_stop", fade(load(os.path.join(src, "818301.mp3"), 8.4, 0.4), 0.01, 0.15), peak=0.6)


if __name__ == "__main__":
    src = sys.argv[1] if len(sys.argv) > 1 else "recordings"
    print("recordings:")
    download(src)
    os.makedirs(OUT, exist_ok=True)
    print("engine:")
    engine_loops(src)
    print("effects:")
    effects(src)
    print("body:")
    body(src)
    print("mercedes:")
    mercedes_pack(src)
    print("rosa:")
    rosa_pack(src)
