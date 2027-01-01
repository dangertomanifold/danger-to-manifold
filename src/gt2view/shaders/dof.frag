#version 450
// The depth of field pass (RenderOptions::depthOfField): half the scene resolution. For each pixel it decodes
// the scene depth (reversed Z, z_ndc = zNear / distance) to metres, computes how far behind the followed
// car's focus distance it lies, and gathers a 12-tap Vogel disc scaled by it. Only the far distance goes soft: the
// car, the road around it and everything nearer stay sharp, so the next corner can still be read. A tap whose distance is nearer than
// the centre by more than kForegroundGate is skipped, so the sharp car never bleeds into the blurred background.
// The output alpha is the weight the composite mixes with. GT2_MS_DEPTH selects the sampler2DMS read of
// the multisampled scene depth (sample 0, like the MSAA variants of warp.frag).
layout(push_constant) uniform Dof {
    vec2 texel;   // 1 / half-res extent
    float focus;  // metres
    float zNear;
} dof;
layout(set = 0, binding = 0) uniform sampler2D sceneImage;
#ifdef GT2_MS_DEPTH
layout(set = 0, binding = 1) uniform sampler2DMS depthImage;
#else
layout(set = 0, binding = 1) uniform sampler2D depthImage;
#endif
layout(location = 0) in vec2 inUv;
layout(location = 0) out vec4 outColor;

const int kTaps = 12;
const float kMaxRadius = 1.0 / 320.0; // of the picture's height, so every resolution looks the same
const float kMinRadius = 1.5;         // half-res pixels, for small windows
const float kSharpMetres = 110.0;     // sharp behind the focus at least this far
const float kForegroundGate = 0.25;

float DistanceAt(vec2 uv) {
#ifdef GT2_MS_DEPTH
    ivec2 size = textureSize(depthImage);
    float z = texelFetch(depthImage, clamp(ivec2(uv * vec2(size)), ivec2(0), size - 1), 0).r;
#else
    float z = texture(depthImage, uv).r;
#endif
    // The scene pass draws world geometry through depth band 0 of the viewport (VkViewport depth range
    // [0, 0.5], see DepthBand in the renderer), so the stored depth is half the clip z (zNear / distance).
    return 0.5 * dof.zNear / max(z, 1e-6);
}

// 0 up to the sharp limit, then growing as a lens does it: half at twice the limit, 1 only at the horizon. A chase
// camera (focus ~7 m) is sharp to ~117 m, a trackside replay (focus ~60 m) to ~170 m.
float CircleOfConfusion(float metres) {
    float limit = dof.focus + max(dof.focus, kSharpMetres);
    return clamp(1.0 - limit / max(metres, limit), 0.0, 1.0);
}

// The nearest surface around this half-res pixel. The pass has one pixel for four of the picture, so a single read
// loses thin things: overhead wires came out dashed, and the car's outline a little soft.
float NearestAt(vec2 uv) {
    float nearest = DistanceAt(uv);
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x)
            nearest = min(nearest, DistanceAt(uv + (vec2(x, y) * 0.5 - 0.75) * dof.texel));
    return nearest;
}

void main() {
    float centre = NearestAt(inUv);
    float coc = CircleOfConfusion(centre);
    vec3 colour = texture(sceneImage, inUv).rgb;
    if (coc > 0.0) {
        float radius = max(kMaxRadius / dof.texel.y, kMinRadius) * coc;
        vec3 sum = colour;
        float weight = 1.0;
        for (int i = 0; i < kTaps; ++i) {
            float angle = float(i) * 2.39996323;              // golden angle, Vogel disc
            vec2 offset = vec2(cos(angle), sin(angle)) * sqrt((float(i) + 0.5) / float(kTaps)) * radius * dof.texel;
            float tap = DistanceAt(inUv + offset);
            float keep = tap >= centre * (1.0 - kForegroundGate) ? 1.0 : 0.0;
            sum += texture(sceneImage, inUv + offset).rgb * keep;
            weight += keep;
        }
        colour = sum / weight;
    }
    outColor = vec4(colour, smoothstep(0.0, 0.6, coc)); // the soft picture comes in slowly, so no line shows where it begins
}
