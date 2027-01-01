// Grain and the darker driven line on a course's asphalt. `at`: world metres; `beside`: metres from the driven line.
// Kept in step with kOptionAsphalt and kAsphaltMark (scene_types.h). External images have their own asphalt.
bool wearsAsphalt(uint flags) { return (pc.options & 2097152u) != 0u && inCoverage > 500.0 && (flags & 16u) == 0u; }
float asphaltHash(vec2 p) {
    uvec2 q = uvec2(ivec2(p)) * uvec2(1597334673u, 3812015801u);
    uint n = (q.x ^ q.y) * 1597334673u;
    return float(n >> 8) / 16777215.0;
}
float asphaltNoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(asphaltHash(i), asphaltHash(i + vec2(1,0)), f.x), mix(asphaltHash(i + vec2(0,1)), asphaltHash(i + vec2(1,1)), f.x), f.y) - 0.5;
}
// A red and white kerb (kerb_paint.h): mark = 64 * lightness (0-7) + stripe number, even = red. `tint`: the course's own light.
float redStripes(float x) { float f = mod(x, 2.0); return floor(x / 2.0) + min(f, 1.0); } // red up to x
vec3 paintedKerb(vec3 tint, vec3 at, float mark) {
    vec2 p = at.xz;
    float reach = max(length(dFdx(p)), length(dFdy(p)));
    float level = floor(mark / 64.0) / 7.0, x = mark - 64.0 * floor(mark / 64.0) + 2.0;
    float wide = max(fwidth(mark), 0.002);
    float red = clamp((redStripes(x + 0.5 * wide) - redStripes(x - 0.5 * wide)) / wide, 0.0, 1.0);
    vec3 paint = mix(vec3(0.95, 0.94, 0.91), vec3(0.68, 0.075, 0.06), red);
    float edge = abs(fract(x + 0.5) - 0.5); // stripes from the nearest joint
    paint *= 1.0 - 0.3 * (1.0 - smoothstep(0.0, 0.03 + wide, edge)) * clamp(1.0 - 4.0 * wide, 0.0, 1.0);
    float grain = 0.16 * (1.0 - smoothstep(0.3, 0.8, reach / 0.02)) * asphaltNoise(p / 0.02)
                + 0.10 * (1.0 - smoothstep(0.3, 0.8, reach / 0.06)) * asphaltNoise(p / 0.06);
    float dirt = smoothstep(-0.1, 0.45, asphaltNoise(p / 1.3 + 5.0)) * 0.20 + smoothstep(0.0, 0.5, asphaltNoise(p / 0.27 + 3.0)) * 0.10;
    float chips = smoothstep(0.26, 0.40, asphaltNoise(p / 0.07 + 9.0)) * (1.0 - smoothstep(0.3, 0.8, reach / 0.05)); // bare concrete
    paint = mix(paint, vec3(0.42, 0.41, 0.40), 0.35 * chips);
    return clamp(paint * level * tint * (1.0 + grain) * (1.0 - dirt), 0.0, 1.0);
}
vec3 wornAsphalt(vec3 rgb, vec3 at, float beside) {
    vec2 p = at.xz;
    float reach = max(length(dFdx(p)), length(dFdy(p))); // metres per pixel, the long way
    float grain = 0.0;
    const float cell[4] = float[4](0.012, 0.028, 0.09, 0.4), power[4] = float[4](0.26, 0.13, 0.05, 0.03);
    for (int i = 0; i < 4; ++i) {
        float seen = 1.0 - smoothstep(0.3, 0.8, reach / cell[i]);
        if (seen > 0.0) grain += seen * power[i] * asphaltNoise(p / cell[i] + float(i) * 17.0);
    }
    float patches = asphaltNoise(p / 5.0) * 0.07 + asphaltNoise(p / 1.9 + 31.0) * 0.05;
    float wheels = exp(-pow((abs(beside) - 0.75) / 0.38, 2.0));
    float band = exp(-pow(beside / 2.1, 2.0));
    float rubber = (0.17 * band + 0.21 * wheels) * (1.0 + 0.8 * asphaltNoise(p / 3.0 + 7.0));
    float paint = smoothstep(0.06, 0.25, max(rgb.r, max(rgb.g, rgb.b)) - min(rgb.r, min(rgb.g, rgb.b)));
    return clamp(rgb * (1.0 + (grain + patches) * (1.0 - 0.7 * paint)) * (1.0 - rubber), 0.0, 1.0);
}
