#version 450
// The tyre / exhaust smoke's own pass (RenderOptions::smokeDivisor): the puffs of SmokeCloud::Geometry, camera-facing squares.
layout(push_constant) uniform Smoke {
    mat4 mvp;
    uint pictures;  // the texel address of the first picture (SceneVertex::page counts from it)
    float farClip;  // metres, 0 = none
    float divisor;  // scene pixels per smoke pixel
    float softness; // metres over which a puff fades into what stands behind it
} smoke;
layout(location = 0) in vec3 inPos;
layout(location = 1) in vec2 inTexel;
layout(location = 2) in vec3 inColor;
layout(location = 3) in uint inPage;
layout(location = 4) in float inCoverage;
layout(location = 0) out vec4 outColor; // straight colour, the puff's alpha
layout(location = 1) out vec2 outUv;
layout(location = 2) out flat uint outPicture;
void main() {
    gl_Position = smoke.mvp * vec4(inPos, 1.0);
    outColor = vec4(inColor, inCoverage);
    outUv = inTexel / 128.0;
    outPicture = (inPage - smoke.pictures) / (128u * 128u);
}
