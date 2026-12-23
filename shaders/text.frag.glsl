#version 460

layout(binding = 0) uniform sampler2D uAtlas;
layout(binding = 1) uniform sampler2D uColorAtlas;

layout(location = 0) in vec2 vUV;
layout(location = 1) in vec4 vColor;
layout(location = 2) in vec4 vUVRect;
layout(location = 3) in vec4 vBlurStep;
layout(location = 4) in vec2 vWorld;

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

const float kStemDarkeningGamma = 0.45;

float glyphCoverage(vec2 uv, float paint) {
    return paint > 0.5 ? textureLod(uColorAtlas, uv, 0.0).a : textureLod(uAtlas, uv, 0.0).r;
}

void main() {
    float coverage = clipCoverage(vWorld);
    float blur = vBlurStep.x;
    float paint = vBlurStep.w;

    if (blur <= 0.5) {
        if (paint > 0.5 && paint < 1.5) {
            outColor = textureLod(uColorAtlas, vUV, 0.0) * vColor * coverage;
            return;
        }
        float a = clamp(glyphCoverage(vUV, paint), 0.0, 1.0);
        float shaped = paint > 0.5 ? a : pow(a, kStemDarkeningGamma);
        outColor = vColor * shaped * coverage;
        return;
    }

    vec2 uvPerPx = vBlurStep.yz;
    vec2 uvMin = vUVRect.xy;
    vec2 uvMax = vUVRect.xy + vUVRect.zw;

    float sigma = max(blur * 0.5, 1.0);
    float twoSigma2 = 2.0 * sigma * sigma;
    float stepPx = max(blur * 0.25, 0.5);
    vec2 stepUV = uvPerPx * stepPx;

    float accum = 0.0;
    float wsum  = 0.0;
    for (int j = -6; j <= 6; ++j) {
        for (int i = -6; i <= 6; ++i) {
            float dx = float(i) * stepPx;
            float dy = float(j) * stepPx;
            float w = exp(-(dx * dx + dy * dy) / twoSigma2);
            vec2 uv = vUV + vec2(float(i), float(j)) * stepUV;
            float inside = (uv.x >= uvMin.x && uv.x <= uvMax.x &&
                            uv.y >= uvMin.y && uv.y <= uvMax.y) ? 1.0 : 0.0;
            float ax = glyphCoverage(clamp(uv, uvMin, uvMax), paint) * inside;
            accum += ax * w;
            wsum  += w;
        }
    }

    float a = (wsum > 0.0) ? (accum / wsum) : 0.0;
    outColor = vColor * a * coverage;
}
