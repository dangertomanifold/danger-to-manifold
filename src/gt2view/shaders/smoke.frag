#version 450
// One puff into the smoke target: a hardware-filtered picture, premultiplied, faded where it meets the scene. The scene's depth is
// read once per smoke pixel, at the scene pixel the upsampling (smoke_composite.frag) compares with too.
layout(push_constant) uniform Smoke { mat4 mvp; uint pictures; float farClip; float divisor; float softness; } smoke;
layout(set = 0, binding = 0) uniform sampler2DArray pictures;
#ifdef GT2_MS_DEPTH
layout(set = 0, binding = 1) uniform sampler2DMS depthImage;
#else
layout(set = 0, binding = 1) uniform sampler2D depthImage;
#endif
layout(location = 0) in vec4 inColor;
layout(location = 1) in vec2 inUv;
layout(location = 2) in flat uint inPicture;
layout(location = 0) out vec4 outColor;
void main() {
    vec4 c = texture(pictures, vec3(inUv, float(inPicture)));
    int step = int(smoke.divisor);
    ivec2 at = min(ivec2(gl_FragCoord.xy) * step + step / 2, textureSize(depthImage
#ifndef GT2_MS_DEPTH
        , 0
#endif
        ) - 1);
    float scene = texelFetch(depthImage, at, 0).r; // reversed Z, near plane / distance: the ratio of two is one of distances
    float metres = 1.0 / gl_FragCoord.w;
    float behind = metres * (gl_FragCoord.z / max(scene, 1e-9) - 1.0);
    float a = inColor.a * clamp(behind / smoke.softness, 0.0, 1.0);
    if (smoke.farClip > 0.0 && metres > smoke.farClip) a = 0.0;
    outColor = vec4(c.rgb * inColor.rgb, c.a) * a;
}
