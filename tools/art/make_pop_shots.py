"""Exhaust shots without a recording: python3 make_pop_shots.py <exhaust_pop_recordings.h>
Fuel that lights up in a hot pipe does not go off once: it tears along the pipe in many small explosions, some milliseconds apart.
Five shots of the exhaust, brightest first, and seven of an antilag, whose bangs follow each other and leave the pipe ringing."""
import sys
import numpy as np

R = 31183
rng = np.random.default_rng(1986)
HZ = [30, 80, 160, 315, 630, 1250, 2500, 5000, 11000]


def explosion(x, at, size, fall):  # the pressure jumps up, falls and undershoots, and the gas hisses behind it
    n = int(.02 * R)
    i = int(at * R)
    if i >= len(x):
        return
    t = np.arange(n) / R
    wave = (1 - 1.35 * t / fall) * np.exp(-t / fall) * np.minimum(1, t / 6e-5)
    hiss = rng.normal(size=n) * np.exp(-t / (fall * 1.6)) * .55
    end = min(len(x), i + n)
    x[i:end] += (size * rng.choice([-1, 1]) * (wave + hiss))[: end - i]


def ring(x, hz, seconds):  # one note of the pipe
    a, w = np.exp(-1 / (seconds * R)), 2 * np.pi * hz / R
    y = np.zeros(len(x))
    y1 = y2 = 0.0
    for i, v in enumerate(x):
        y0 = v * np.sin(w) + 2 * a * np.cos(w) * y1 - a * a * y2
        y[i], y2, y1 = y0, y1, y0
    return y


def shape(x, level):  # so much in each band, dB
    f = np.fft.rfftfreq(len(x), 1 / R)
    middle = np.sqrt(np.array(HZ[:-1]) * np.array(HZ[1:]))
    gain = np.zeros(len(level))
    for _ in range(12):
        s = np.fft.rfft(x) * 10 ** (np.interp(np.log(f + 1), np.log(middle), gain) / 20)
        p = np.abs(s) ** 2
        now = [10 * np.log10(p[(f >= a) & (f < b)].sum() / p.sum() + 1e-9) for a, b in zip(HZ, HZ[1:])]
        gain += .7 * (np.array(level) - now)
    s[f < 25] = 0
    s *= 1 / (1 + (f / 11000) ** 8)
    return np.fft.irfft(s, len(x))


def finish(x, hard, fade, peak):
    x = np.tanh(hard * x / np.sqrt((x[: int(.06 * R)] ** 2).mean()) * .55)
    n = int(fade * R)
    x[-n:] *= np.linspace(1, 0, n) ** 1.5
    return np.rint(x / np.abs(x).max() * 32767 * peak).astype(int)


def crackle(seconds, rate, fall, level, second=0.0):
    x = np.zeros(int(seconds * R))
    t = .0005
    while t < seconds:
        loud = np.exp(-(t / (seconds * .62)) ** 2.2)
        if second:
            loud = max(loud * np.exp(-t / .07), .42 * np.exp(-((t - second) / .022) ** 2))
        explosion(x, t, loud * (.35 + .65 * rng.random() ** 1.5), fall * (.6 + .8 * rng.random()))
        t += rng.exponential(1 / rate)
    x += .5 * ring(x, rng.uniform(210, 330), .006)
    return finish(shape(x, level), 1.5, min(.025, seconds * .25), .61)


def antilag(seconds, level, hz):
    bangs = np.zeros(int(seconds * R))
    end, t = seconds - .06, .002
    while t < end:
        size = .55 + .45 * rng.random()
        for k in range(rng.integers(2, 6)):  # none of them alone
            explosion(bangs, t + k * rng.uniform(.001, .004), size * .75 ** k, rng.uniform(.0007, .0022))
        t += rng.choice([rng.uniform(.014, .026), rng.uniform(.028, .046), rng.uniform(.046, .064)], p=[.25, .4, .35])
    n = np.arange(len(bangs)) / R
    roar = np.convolve(rng.normal(size=len(bangs)), np.ones(9) / 9, 'same') * (n < end) * .12
    x = bangs + roar
    x = x + .30 * ring(x, hz, .030) + .16 * ring(x, hz * 2.7, .010)
    return finish(shape(x, level), 1.1, .06, .56)


def main():
    shots = [crackle(.092, 520, .0008, [-20, -11, -9, -6, -6, -9, -12, -13]),
             crackle(.215, 420, .0011, [-17, -10, -7, -5, -7, -10, -13, -15], .118),
             crackle(.094, 460, .0010, [-16, -11, -6, -7, -7, -8, -11, -15]),
             crackle(.104, 380, .0010, [-12, -9, -7, -9, -9, -8, -10, -12]),
             crackle(.110, 340, .0016, [-17, -9, -5, -7, -8, -11, -12, -16])]
    for seconds, hz in ((.24, 205), (.30, 190), (.33, 215), (.32, 180), (.30, 225), (.35, 200), (.25, 170)):
        tilt = rng.uniform(-1.5, 1.5)
        shots.append(antilag(seconds, [-17, -6, -5, -9 + tilt, -8, -12, -20 + tilt, -19 + tilt], hz))
    text = '#pragma once\n// Exhaust shots computed by make_pop_shots.py, no recording in them. Mono, 31183 Hz.\n#include <cstdint>\n\nnamespace gt2::audio::pop_recordings {\n'
    for i, x in enumerate(shots):
        text += f'inline constexpr int16_t kShot{i}[] = {{\n' + ''.join('    ' + ','.join(map(str, x[k:k + 28])) + ',\n' for k in range(0, len(x), 28)) + '};\n'
    text += ('struct Shot {\n    const int16_t* data;\n    int size;\n};\ninline constexpr int kPops = 5, kAntilag = 7;\ninline constexpr Shot kShots[] = {\n'
             + ''.join(f'    {{kShot{i}, {len(x)}}},\n' for i, x in enumerate(shots)) + '};\n\n} // namespace gt2::audio::pop_recordings\n')
    return shots, text


if __name__ == '__main__':
    shots, text = main()
    with open(sys.argv[1], 'w') as f:
        f.write(text)
