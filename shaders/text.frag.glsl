#version 460

layout(binding = 0) uniform sampler2D uAtlas;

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

const float kStemDarkeningGamma = 0.45;

void main() {
    float coverage = clipCoverage(vWorld);
    float blur = vBlurStep.x;

    if (blur <= 0.5) {
        float a = texture(uAtlas, vUV).r;
        outColor = vColor * pow(clamp(a, 0.0, 1.0), kStemDarkeningGamma) * coverage;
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
            float ax = texture(uAtlas, clamp(uv, uvMin, uvMax)).r * inside;
            accum += ax * w;
            wsum  += w;
        }
    }

    float a = (wsum > 0.0) ? (accum / wsum) : 0.0;
    outColor = vColor * a * coverage;
}
