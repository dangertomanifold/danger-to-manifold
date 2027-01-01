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


def crackle(cracks, apart, front, sharp):  # a few cracks, no two alike; one even burst of noise would be a snare drum
    x = np.zeros(int(.21 * R))
    at = .0008
    for k in range(cracks):
        size = 1 if k == 0 else .2 + .65 * rng.random() ** 2
        n = int(min(.03, .2 - at) * R)
        t = np.arange(n) / R
        fall = front * rng.uniform(.7, 1.6)
        blast = rng.choice([-1, 1]) * (1 - t / fall) * np.exp(-t / fall) + sharp * rng.normal(size=n) * np.exp(-t * .42 / fall) * .4
        x[int(at * R): int(at * R) + n] += size * blast * np.minimum(1, t / 3e-4)
        at += .0025 + min(rng.exponential(apart), .045)
        if at > .16:
            break
    x += .015 * ring(np.abs(x), rng.uniform(90, 130), .012) + .03 * ring(x, rng.uniform(210, 330), .006)
    x = np.tanh(1.6 * x / np.abs(x).max())
    n = int(.03 * R)
    x[-n:] *= np.linspace(1, 0, n)
    return np.rint(x / np.abs(x).max() * 32767 * .74).astype(int)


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
    shots = [crackle(3, .011, .0006, 2.6), crackle(5, .015, .0009, 2.2), crackle(4, .013, .0011, 1.9), crackle(5, .013, .0018, 1.4), crackle(6, .013, .0023, 1.2)]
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
