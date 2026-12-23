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

vec4 cornerAt(vec2 p, vec2 b, vec4 rx, vec4 ry) {
    vec2 lo = b + p;
    vec2 hi = b - p;
    if (lo.x < rx.x && lo.y < ry.x) return vec4(lo.x, lo.y, rx.x, ry.x);
    if (hi.x < rx.y && lo.y < ry.y) return vec4(hi.x, lo.y, rx.y, ry.y);
    if (hi.x < rx.z && hi.y < ry.z) return vec4(hi.x, hi.y, rx.z, ry.z);
    if (lo.x < rx.w && hi.y < ry.w) return vec4(lo.x, hi.y, rx.w, ry.w);
    return vec4(0.0);
}

float sdSharpBox(vec2 p, vec2 b) {
    vec2 q = abs(p) - b;
    return min(max(q.x, q.y), 0.0) + length(max(q, vec2(0.0)));
}

float sdRoundedBoxPerCorner(vec2 p, vec2 b, vec4 radii) {
    float box = sdSharpBox(p, b);
    vec4 corner = cornerAt(p, b, radii, radii);
    if (corner.z <= 0.0) return box;
    vec2 q = corner.zw - corner.xy;
    return max(box, min(max(q.x, q.y), 0.0) + length(max(q, vec2(0.0))) - corner.z);
}

float clipShapeCoverage(vec2 world, vec4 m, vec4 o, vec4 radii) {
    vec2 p = vec2(m.x * world.x + m.z * world.y, m.y * world.x + m.w * world.y) + o.xy;
    float d = sdRoundedBoxPerCorner(p, o.zw, radii);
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
