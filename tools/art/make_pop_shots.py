# Exhaust shots without a recording: a pressure front, a few rings of the pipe and a tail of noise.  make_pop_shots.py <out header>
import sys, numpy as np
RATE = 31183
def low(x, hz, order=2):
    k = 1 - np.exp(-2 * np.pi * hz / RATE)
    for _ in range(order):
        y = np.empty_like(x); s = 0.
        for i, v in enumerate(x): s += k * (v - s); y[i] = s
        x = y
    return x
def shot(seed, ms, peak, pipe, bright, fall, echoes):
    r = np.random.default_rng(seed); n = int(ms * RATE / 1000); t = np.arange(n) / RATE; out = np.zeros(n)
    for at, size in [(0., 1.)] + echoes:
        i = int(at * RATE); u = t[:n - i]
        front = (1 - np.exp(-u / .0006)) * np.exp(-u / (fall * .35))
        ring = sum(a * np.sin(2 * np.pi * pipe * f * u * (1 + .25 * np.exp(-u / .01)) + p) * np.exp(-u / (fall * d)) for f, a, d, p in ((1, 1, .8, 0), (2.03, .6, .55, 1), (3.1, .4, .4, 2), (4.9, .25, .25, .5)))
        noise = low(r.standard_normal(n - i), bright); noise /= np.abs(noise).max()
        body = low(r.standard_normal(n - i), bright * .3); body /= np.abs(body).max()
        out[i:] += size * (front * (.9 * noise + ring) + np.exp(-u / fall) * (.35 * body + .15 * noise) * (1 - np.exp(-u / .001)))
    out = np.tanh(out * 1.6 / np.abs(out).max() * 1.4); out = low(out, 9000, 1)
    out *= np.clip((n - np.arange(n)) / (n * .3), 0, 1) ** 2; out[:12] *= np.linspace(0, 1, 12)
    return np.round(out / np.abs(out).max() * peak * 32767).astype(int)
SHOTS = [shot(11, 92, .70, 260, 11000, .016, []), shot(12, 150, .72, 210, 9000, .026, [(.021, .35)]), shot(13, 100, .74, 240, 9500, .020, []),      # crackles, brightest first
         shot(14, 125, .74, 180, 8000, .028, []), shot(15, 190, .76, 150, 7000, .040, [(.018, .4)]),                                                  # a bang
         *(shot(20 + k, 230 + 18 * k, .8, 105 + 9 * (k * 3 % 7), 6000 + 300 * (k * 5 % 7), .045 + .004 * k, [(.02 + .006 * k, .55), (.05 + .007 * k, .3)]) for k in range(7))]  # an antilag's double bangs
o = '#pragma once\n// Exhaust shots computed by make_pop_shots.py, no recording in them. Mono, 31183 Hz.\n#include <cstdint>\n\nnamespace gt2::audio::pop_recordings {\n'
for i, s in enumerate(SHOTS): o += f'inline constexpr int16_t kShot{i}[] = {{\n' + ''.join('    ' + ','.join(map(str, s[k:k + 28])) + ',\n' for k in range(0, len(s), 28)) + '};\n'
o += 'struct Shot {\n    const int16_t* data;\n    int size;\n};\ninline constexpr int kPops = 5, kAntilag = 7;\ninline constexpr Shot kShots[] = {\n' + ''.join(f'    {{kShot{i}, {len(s)}}},\n' for i, s in enumerate(SHOTS)) + '};\n\n} // namespace gt2::audio::pop_recordings\n'
open(sys.argv[1], 'w').write(o); print([len(s) for s in SHOTS])
