#version 460

layout(binding = 0) uniform sampler2D uSrc;
layout(binding = 1) uniform sampler2D uBackdrop;

layout(std140, binding = 2) uniform Effect {
    vec4 uInfo;
    vec4 uFrame;
    vec4 uOffset;
    vec4 uParams;
    vec4 uBlur;
    vec4 uClamp;
    vec4 uMatrix[5];
    vec4 uMaskMatrix;
    vec4 uMaskOffset;
    vec4 uMaskRadii;
    vec4 uPoints[16];
    vec4 uShadowColor;
    vec4 uShadowOffset;
    vec4 uClipInfo;
    vec4 uClipMatrix[2];
    vec4 uClipOffset[2];
    vec4 uClipRadii[2];
} E;

layout(location = 0) out vec4 outColor;

const int kMaxBlurTaps = 32;
const int kMaxPoints = 32;

vec4 blurPass(vec2 uv) {
    vec4 acc = textureLod(uSrc, clamp(uv, E.uClamp.xy, E.uClamp.zw), 0.0);
    float total = 1.0;
    int taps = int(E.uBlur.w + 0.5);
    for (int i = 1; i <= kMaxBlurTaps; ++i) {
        if (i > taps) break;
        float w = exp(-float(i * i) * E.uBlur.z);
        vec2 o = E.uBlur.xy * float(i);
        acc += w * textureLod(uSrc, clamp(uv + o, E.uClamp.xy, E.uClamp.zw), 0.0);
        acc += w * textureLod(uSrc, clamp(uv - o, E.uClamp.xy, E.uClamp.zw), 0.0);
        total += 2.0 * w;
    }
    return acc / total;
}

vec4 applyColorMatrix(vec4 c) {
    vec4 u = vec4(c.a > 0.0 ? c.rgb / c.a : vec3(0.0), c.a);
    vec4 r = vec4(dot(E.uMatrix[0], u), dot(E.uMatrix[1], u), dot(E.uMatrix[2], u), dot(E.uMatrix[3], u))
             + E.uMatrix[4];
    r = clamp(r, 0.0, 1.0);
    return vec4(r.rgb * r.a, r.a);
}

vec4 shadowPass(vec2 uv) {
    vec2 at = clamp(uv - E.uShadowOffset.xy, E.uClamp.xy, E.uClamp.zw);
    vec4 src = textureLod(uSrc, at, 0.0);
    bool colorMatrix = E.uParams.w > 0.5;
    bool filtersShadow = E.uShadowOffset.z > 0.5;
    if (colorMatrix && !filtersShadow) src = applyColorMatrix(src);
    vec4 shadow = E.uShadowColor * src.a;
    return colorMatrix && filtersShadow ? applyColorMatrix(shadow) : shadow;
}

vec2 maskPoint(int i) {
    vec4 pair = E.uPoints[i >> 1];
    return ((i & 1) == 0) ? pair.xy : pair.zw;
}

float polygonCoverage(vec2 p) {
    int n = int(E.uInfo.w + 0.5);
    if (n < 3) return 0.0;
    float dist = 1e20;
    int winding = 0;
    int crossings = 0;
    vec2 a = maskPoint(n - 1);
    for (int i = 0; i < kMaxPoints; ++i) {
        if (i >= n) break;
        vec2 b = maskPoint(i);
        vec2 e = b - a;
        vec2 w = p - a;
        float t = clamp(dot(w, e) / max(dot(e, e), 1e-12), 0.0, 1.0);
        dist = min(dist, length(w - e * t));
        float side = e.x * w.y - e.y * w.x;
        if (a.y <= p.y) {
            if (b.y > p.y && side > 0.0) { winding += 1; crossings += 1; }
        } else {
            if (b.y <= p.y && side < 0.0) { winding -= 1; crossings += 1; }
        }
        a = b;
    }
    bool inside = E.uInfo.z > 3.5 ? ((crossings & 1) == 1) : (winding != 0);
    vec2 fw = fwidth(p);
    float aa = max(length(fw) * 0.7071, 1e-4);
    float sd = inside ? dist : -dist;
    return clamp(0.5 + sd / aa, 0.0, 1.0);
}

vec2 toShapeSpace(vec2 world, vec4 m, vec2 offset) {
    return vec2(m.x * world.x + m.z * world.y, m.y * world.x + m.w * world.y) + offset;
}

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

float roundedRectCoverage(vec2 p, vec2 h, vec4 radii) {
    float d = sdRoundedBoxPerCorner(p, h, radii);
    return clamp(0.5 - d / max(fwidth(d), 1e-4), 0.0, 1.0);
}

float clipCoverage(vec2 world) {
    float coverage = 1.0;
    if (E.uClipInfo.x > 0.5) {
        vec2 p = toShapeSpace(world, E.uClipMatrix[0], E.uClipOffset[0].xy);
        coverage *= roundedRectCoverage(p, E.uClipOffset[0].zw, E.uClipRadii[0]);
    }
    if (E.uClipInfo.x > 1.5) {
        vec2 p = toShapeSpace(world, E.uClipMatrix[1], E.uClipOffset[1].xy);
        coverage *= roundedRectCoverage(p, E.uClipOffset[1].zw, E.uClipRadii[1]);
    }
    return coverage;
}

float maskCoverage(vec2 world) {
    float kind = E.uInfo.z;
    if (kind < 0.5) return 1.0;
    vec2 p = toShapeSpace(world, E.uMaskMatrix, E.uMaskOffset.xy);
    if (kind < 1.5) return roundedRectCoverage(p, E.uMaskOffset.zw, E.uMaskRadii);
    if (kind < 2.5) {
        vec2 q = p / max(E.uMaskOffset.zw, vec2(1e-4));
        float f = dot(q, q) - 1.0;
        return clamp(0.5 - f / max(fwidth(f), 1e-4), 0.0, 1.0);
    }
    return polygonCoverage(p);
}

float lum(vec3 c) {
    return dot(c, vec3(0.3, 0.59, 0.11));
}

vec3 clipColor(vec3 c) {
    float l = lum(c);
    float n = min(c.r, min(c.g, c.b));
    float x = max(c.r, max(c.g, c.b));
    if (n < 0.0) c = l + (c - l) * l / max(l - n, 1e-6);
    if (x > 1.0) c = l + (c - l) * (1.0 - l) / max(x - l, 1e-6);
    return c;
}

vec3 setLum(vec3 c, float l) {
    return clipColor(c + (l - lum(c)));
}

float sat(vec3 c) {
    return max(c.r, max(c.g, c.b)) - min(c.r, min(c.g, c.b));
}

vec3 setSat(vec3 c, float s) {
    float mn = min(c.r, min(c.g, c.b));
    float range = max(c.r, max(c.g, c.b)) - mn;
    return range > 0.0 ? (c - mn) * s / range : vec3(0.0);
}

vec3 hardLight(vec3 b, vec3 s) {
    vec3 m = b * 2.0 * s;
    vec3 sc = b + (2.0 * s - 1.0) - b * (2.0 * s - 1.0);
    return mix(m, sc, vec3(greaterThan(s, vec3(0.5))));
}

float dodge(float b, float s) {
    if (b <= 0.0) return 0.0;
    if (s >= 1.0) return 1.0;
    return min(1.0, b / (1.0 - s));
}

float burn(float b, float s) {
    if (b >= 1.0) return 1.0;
    if (s <= 0.0) return 0.0;
    return 1.0 - min(1.0, (1.0 - b) / s);
}

float softLight(float b, float s) {
    if (s <= 0.5) return b - (1.0 - 2.0 * s) * b * (1.0 - b);
    float d = b <= 0.25 ? ((16.0 * b - 12.0) * b + 4.0) * b : sqrt(b);
    return b + (2.0 * s - 1.0) * (d - b);
}

vec3 blendColor(vec3 b, vec3 s, int mode) {
    if (mode == 1) return b + s - b * s;
    if (mode == 2) return b * s;
    if (mode == 3) return min(b + s, vec3(1.0));
    if (mode == 4) return hardLight(s, b);
    if (mode == 5) return min(b, s);
    if (mode == 6) return max(b, s);
    if (mode == 7) return vec3(dodge(b.r, s.r), dodge(b.g, s.g), dodge(b.b, s.b));
    if (mode == 8) return vec3(burn(b.r, s.r), burn(b.g, s.g), burn(b.b, s.b));
    if (mode == 9) return hardLight(b, s);
    if (mode == 10) return vec3(softLight(b.r, s.r), softLight(b.g, s.g), softLight(b.b, s.b));
    if (mode == 11) return abs(b - s);
    if (mode == 12) return b + s - 2.0 * b * s;
    if (mode == 13) return setLum(setSat(s, sat(b)), lum(b));
    if (mode == 14) return setLum(setSat(b, sat(s)), lum(b));
    if (mode == 15) return setLum(s, lum(b));
    if (mode == 16) return setLum(b, lum(s));
    return s;
}

vec4 blendOver(vec4 src, vec4 dst, int mode) {
    float as = src.a;
    float ab = dst.a;
    vec3 cs = as > 0.0 ? src.rgb / as : vec3(0.0);
    vec3 cb = ab > 0.0 ? dst.rgb / ab : vec3(0.0);
    vec3 mixed = clamp(blendColor(cb, cs, mode), 0.0, 1.0);
    vec3 rgb = src.rgb * (1.0 - ab) + dst.rgb * (1.0 - as) + as * ab * mixed;
    return vec4(rgb, as + ab - as * ab);
}

void main() {
    vec2 uv = (gl_FragCoord.xy + E.uOffset.xy) * E.uFrame.xy;
    if (E.uInfo.x < 0.5) {
        outColor = blurPass(uv);
        return;
    }

    vec2 device = gl_FragCoord.xy;
    if (E.uFrame.w > 0.5) device.y = E.uFrame.z - device.y;
    device += E.uOffset.zw;
    vec2 world = device * E.uParams.xy;
    float coverage = maskCoverage(world) * clipCoverage(world);
    if (E.uInfo.x > 1.5) {
        outColor = shadowPass(uv) * coverage * E.uParams.z;
        return;
    }

    vec4 src = textureLod(uSrc, uv, 0.0);
    if (E.uParams.w > 0.5) src = applyColorMatrix(src);
    src *= coverage * E.uParams.z;

    int mode = int(E.uInfo.y + 0.5);
    if (mode == 0) {
        outColor = src;
        return;
    }

    outColor = blendOver(src, textureLod(uBackdrop, uv, 0.0), mode);
}
