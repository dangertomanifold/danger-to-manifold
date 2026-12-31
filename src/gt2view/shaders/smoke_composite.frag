#version 450
// The smoke target over the scene, once per scene pixel whatever the number of puffs. At a reduced size the four smoke pixels around
// are weighted by how close their depth is to this pixel's, so smoke behind a car does not bleed over its outline.
layout(push_constant) uniform Smoke { mat4 mvp; uint pictures; float farClip; float divisor; float softness; } smoke;
layout(set = 0, binding = 0) uniform sampler2D smokeImage;
#ifdef GT2_MS_DEPTH
layout(set = 0, binding = 1) uniform sampler2DMS depthImage;
#define DEPTH_SIZE textureSize(depthImage)
#else
layout(set = 0, binding = 1) uniform sampler2D depthImage;
#define DEPTH_SIZE textureSize(depthImage, 0)
#endif
layout(location = 0) out vec4 outColor;
void main() {
    int step = int(smoke.divisor);
    if (step == 1) {
        outColor = texelFetch(smokeImage, ivec2(gl_FragCoord.xy), 0);
        if (outColor.a == 0.0) discard;
        return;
    }
    vec2 at = gl_FragCoord.xy / smoke.divisor - 0.5;
    ivec2 low = ivec2(floor(at)), last = textureSize(smokeImage, 0) - 1;
    vec2 f = at - vec2(low);
    vec4 s[4];
    ivec2 p[4];
    for (int i = 0; i < 4; i++) {
        p[i] = clamp(low + ivec2(i & 1, i >> 1), ivec2(0), last);
        s[i] = texelFetch(smokeImage, p[i], 0);
    }
    if (s[0].a + s[1].a + s[2].a + s[3].a == 0.0) discard;
    float own = texelFetch(depthImage, ivec2(gl_FragCoord.xy), 0).r;
    vec4 sum = vec4(0);
    float weight = 0.0;
    for (int i = 0; i < 4; i++) {
        float z = texelFetch(depthImage, min(p[i] * step + step / 2, DEPTH_SIZE - 1), 0).r;
        float apart = abs(z - own) / max(max(z, own), 1e-7);
        float w = ((i & 1) == 1 ? f.x : 1.0 - f.x) * (i > 1 ? f.y : 1.0 - f.y) + 0.001;
        w /= 0.0025 + apart * apart; // 5 % of the distance apart halves it
        sum += s[i] * w;
        weight += w;
    }
    outColor = sum / weight;
}
