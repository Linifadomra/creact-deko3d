#version 460

layout(binding = 0) uniform sampler2D uImage;

layout(location = 0) in vec2 vUV;
layout(location = 1) in vec4 vTint;
layout(location = 2) in vec2 vWorld;
layout(location = 3) in float vPremultiplied;

layout(location = 0) out vec4 outColor;

layout(std140, binding = 0) uniform Clip {
    vec4 uClipInfo;
    vec4 uClipMatrix[2];
    vec4 uClipOffset[2];
    vec4 uClipRadii[2];
} C;

float clipShapeCoverage(vec2 world, vec4 m, vec4 o, vec4 radii) {
    vec2 p = vec2(m.x * world.x + m.z * world.y, m.y * world.x + m.w * world.y) + o.xy;
    float r = (p.x > 0.0) ? ((p.y > 0.0) ? radii.z : radii.y) : ((p.y > 0.0) ? radii.w : radii.x);
    vec2 q = abs(p) - o.zw + vec2(r, r);
    float d = min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;
    return clamp(0.5 - d / max(fwidth(d), 1e-4), 0.0, 1.0);
}

float clipCoverage(vec2 world) {
    float coverage = 1.0;
    if (C.uClipInfo.x > 0.5) {
        coverage *= clipShapeCoverage(world, C.uClipMatrix[0], C.uClipOffset[0], C.uClipRadii[0]);
    }
    if (C.uClipInfo.x > 1.5) {
        coverage *= clipShapeCoverage(world, C.uClipMatrix[1], C.uClipOffset[1], C.uClipRadii[1]);
    }
    return coverage;
}

void main() {
    float coverage = clipCoverage(vWorld);
    vec4 c = texture(uImage, vUV);
    if (vPremultiplied < 0.5) {
        c.rgb *= c.a;
    }
    outColor = c * vTint * coverage;
}
