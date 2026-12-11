#version 460

layout(location = 0)  in vec2 vLocal;
layout(location = 1)  in vec2 vSize;
layout(location = 2)  in vec4 vFill;
layout(location = 3)  in vec4 vBorder;
layout(location = 4)  in vec2 vParams;
layout(location = 5)  in vec4 vGradDS;
layout(location = 6)  in vec4 vGradS23;
layout(location = 7)  in vec4 vGradC0;
layout(location = 8)  in vec4 vGradC1;
layout(location = 9)  in vec4 vGradC2;
layout(location = 10) in vec4 vGradC3;
layout(location = 11) in vec2 vLocalNorm;
layout(location = 12) in vec4 vBlur;
layout(location = 13) in vec4 vRadii;
layout(location = 14) in vec2 vWorld;
layout(location = 15) in vec2 vGradExtra;

layout(location = 0) out vec4 outColor;

layout(std140, binding = 0) uniform Clip {
    vec4 uClipInfo;
    vec4 uClipMatrix[2];
    vec4 uClipOffset[2];
    vec4 uClipRadii[2];
} C;

layout(std140, binding = 1) uniform Gradient {
    vec4 uGradInfo;
    vec4 uGradColors[32];
    vec4 uGradOffsets[8];
};

float boxModP(float a, float b) {
    return a - b * floor(a / b);
}

float cornerRadius(vec2 p, vec4 radii) {
    return (p.x > 0.0) ? ((p.y > 0.0) ? radii.z : radii.y) : ((p.y > 0.0) ? radii.w : radii.x);
}

float sdRoundedBoxPerCorner(vec2 p, vec2 b, vec4 radii) {
    float r = cornerRadius(p, radii);
    vec2 q = abs(p) - b + vec2(r);
    return min(max(q.x, q.y), 0.0) + length(max(q, vec2(0.0))) - r;
}

float sdEllipticBox(vec2 p, vec2 b, vec4 rx, vec4 ry) {
    float cx = cornerRadius(p, rx);
    float cy = cornerRadius(p, ry);
    vec2 q = abs(p) - b;
    vec2 c = q + vec2(cx, cy);
    if (c.x > 0.0 && c.y > 0.0 && cx > 0.0 && cy > 0.0) {
        float k = length(vec2(c.x / cx, c.y / cy));
        return (k - 1.0) * min(cx, cy);
    }
    return min(max(q.x, q.y), 0.0) + length(max(q, vec2(0.0)));
}

float coverageOf(float d) {
    return clamp(0.5 - d / max(fwidth(d), 1e-4), 0.0, 1.0);
}

float clipShapeCoverage(vec2 world, vec4 m, vec4 o, vec4 radii) {
    vec2 p = vec2(m.x * world.x + m.z * world.y, m.y * world.x + m.w * world.y) + o.xy;
    return coverageOf(sdRoundedBoxPerCorner(p, o.zw, radii));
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

vec4 sampleStops4(float t, vec4 stops, int count, vec4 c0, vec4 c1, vec4 c2, vec4 c3) {
    vec4 from = c0;
    vec4 to = c1;
    float start = stops.x;
    float end = stops.y;
    if (count >= 3 && t > stops.y) {
        from = c1;
        to = c2;
        start = stops.y;
        end = stops.z;
    }
    if (count >= 4 && t > stops.z) {
        from = c2;
        to = c3;
        start = stops.z;
        end = stops.w;
    }
    float u = clamp((t - start) / max(end - start, 1e-6), 0.0, 1.0);
    return mix(from, to, u);
}

float gradOffsetN(int i) {
    vec4 o = uGradOffsets[i / 4];
    int k = i - (i / 4) * 4;
    return (k == 0) ? o.x : ((k == 1) ? o.y : ((k == 2) ? o.z : o.w));
}

vec4 sampleStopsN(float t, int count) {
    vec4 color = uGradColors[0];
    float lastStop = gradOffsetN(0);
    vec4 prevColor = uGradColors[0];
    for (int i = 1; i < 32; i++) {
        if (i >= count) {
            break;
        }
        float off = gradOffsetN(i);
        vec4 c = uGradColors[i];
        if (t > lastStop) {
            float u = clamp((t - lastStop) / max(off - lastStop, 1e-6), 0.0, 1.0);
            color = mix(prevColor, c, u);
        }
        lastStop = off;
        prevColor = c;
    }
    return color;
}

vec4 gradientColor(vec2 p, float mode, float countSigned, vec2 dir, vec2 extra, vec4 stops,
                   vec4 c0, vec4 c1, vec4 c2, vec4 c3) {
    float t = 0.0;
    if (mode > 2.5) {
        vec2 q = p - extra;
        float a = atan(q.x, -q.y) - dir.x;
        t = boxModP(a, 6.28318530718) / 6.28318530718;
    } else if (mode > 1.5) {
        t = length((p - extra) * dir);
    } else {
        t = dot(p, dir) + 0.5;
    }
    int count = int(abs(countSigned) + 0.5);
    bool table = count > 4;
    float first = table ? gradOffsetN(0) : stops.x;
    float last = table ? gradOffsetN(count - 1)
                       : ((count >= 4) ? stops.w : ((count == 3) ? stops.z : stops.y));
    if (countSigned < 0.0 && last - first > 1e-5) {
        t = first + boxModP(t - first, last - first);
    }
    if (table) {
        return sampleStopsN(t, count) * c0;
    }
    return sampleStops4(t, stops, count, c0, c1, c2, c3);
}

vec2 boxErf2(vec2 x) {
    vec2 s = sign(x);
    vec2 a = abs(x);
    vec2 r = vec2(1.0) + (vec2(0.278393) + (vec2(0.230389) + 0.078108 * (a * a)) * a) * a;
    r = r * r;
    return s - s / (r * r);
}

float boxGaussian(float x, float sigma) {
    return exp(-(x * x) / (2.0 * sigma * sigma)) / (2.50662827463 * sigma);
}

float boxShadowX(float x, float y, float sigma, float corner, vec2 halfSize) {
    float delta = min(halfSize.y - corner - abs(y), 0.0);
    float curved = halfSize.x - corner + sqrt(max(0.0, corner * corner - delta * delta));
    vec2 integral = vec2(0.5) + 0.5 * boxErf2((vec2(x) + vec2(-curved, curved)) * (0.70710678 / sigma));
    return integral.y - integral.x;
}

float blurredBox(vec2 p, vec2 center, vec2 halfSize, float sigma, vec4 radii) {
    vec2 q = p - center;
    float corner = min(cornerRadius(q, radii), min(halfSize.x, halfSize.y));
    float low = q.y - halfSize.y;
    float high = q.y + halfSize.y;
    float start = clamp(-3.0 * sigma, low, high);
    float end = clamp(3.0 * sigma, low, high);
    float stepY = (end - start) / 4.0;
    float y = start + stepY * 0.5;
    float value = 0.0;
    for (int i = 0; i < 4; i++) {
        value += boxShadowX(q.x, q.y - y, sigma, corner, halfSize) * boxGaussian(y, sigma) * stepY;
        y += stepY;
    }
    return clamp(value, 0.0, 1.0);
}

int borderStyleOf(float packedStyle, int side) {
    float shifted = floor(packedStyle / ((side == 0) ? 1.0 : ((side == 1) ? 16.0 : ((side == 2) ? 256.0 : 4096.0))));
    return int(shifted - 16.0 * floor(shifted / 16.0) + 0.5);
}

float dashCoverage(vec2 pt, vec2 hs, float rl, float rr, float w, float u, bool dotted) {
    float xa = -hs.x + rl;
    float xb = hs.x - rr;
    float rml = max(rl - 0.5 * w, 0.0);
    float rmr = max(rr - 0.5 * w, 0.0);
    float s = pt.x;
    if (pt.x < xa && rl > 0.0) {
        float phi = atan(xa - pt.x, (-hs.y + rl) - pt.y);
        s = xa - phi * rml;
    } else if (pt.x > xb && rr > 0.0) {
        float phi = atan(pt.x - xb, (-hs.y + rr) - pt.y);
        s = xb + phi * rmr;
    }
    float sStart = (rl > 0.0) ? xa - 0.78539816 * rml : -hs.x;
    float sEnd = (rr > 0.0) ? xb + 0.78539816 * rmr : hs.x;
    float len = max(sEnd - sStart, 1e-3);
    float period = dotted ? 2.0 * w : 6.0 * w;
    float n = max(1.0, floor(len / period + 0.5));
    float P = len / n;
    float phase = (s - sStart) / P;
    float aa = max(fwidth(s), 1e-3);
    if (dotted) {
        float along = (fract(phase + 0.5) - 0.5) * P;
        float across = (u - 0.5) * w;
        float d = length(vec2(along, across)) - 0.5 * w;
        return clamp(0.5 - d / aa, 0.0, 1.0);
    }
    float f = fract(phase);
    float edge = min(abs(f - 0.25), abs(f - 0.75)) * P;
    float inside = (f < 0.25 || f > 0.75) ? 1.0 : -1.0;
    return clamp(0.5 + inside * edge / aa, 0.0, 1.0);
}

vec4 styledBorder(vec2 p, vec2 hs, vec4 radii, vec4 widths, float packedStyles,
                  vec4 cTop, vec4 cRight, vec4 cBottom, vec4 cLeft) {
    float dOuter = sdRoundedBoxPerCorner(p, hs, radii);
    vec2 innerMin = vec2(-hs.x + widths.w, -hs.y + widths.x);
    vec2 innerMax = vec2(hs.x - widths.y, hs.y - widths.z);
    vec2 ic = (innerMin + innerMax) * 0.5;
    vec2 ih = max((innerMax - innerMin) * 0.5, vec2(0.0));
    vec4 irx = max(radii - vec4(widths.w, widths.y, widths.y, widths.w), vec4(0.0));
    vec4 iry = max(radii - vec4(widths.x, widths.x, widths.z, widths.z), vec4(0.0));
    float dInner = sdEllipticBox(p - ic, ih, irx, iry);
    float ring = coverageOf(dOuter) * (1.0 - coverageOf(dInner));
    if (ring <= 0.0) {
        return vec4(0.0);
    }

    float big = 1e9;
    float nt = (widths.x > 0.0) ? (p.y + hs.y) / widths.x : big;
    float nr = (widths.y > 0.0) ? (hs.x - p.x) / widths.y : big;
    float nb = (widths.z > 0.0) ? (hs.y - p.y) / widths.z : big;
    float nl = (widths.w > 0.0) ? (p.x + hs.x) / widths.w : big;
    int side = 0;
    float best = nt;
    if (nr < best) { side = 1; best = nr; }
    if (nb < best) { side = 2; best = nb; }
    if (nl < best) { side = 3; best = nl; }

    vec4 color = (side == 0) ? cTop : ((side == 1) ? cRight : ((side == 2) ? cBottom : cLeft));
    float w = (side == 0) ? widths.x : ((side == 1) ? widths.y : ((side == 2) ? widths.z : widths.w));
    int style = borderStyleOf(packedStyles, side);
    float u = clamp(-dOuter / max(w, 1e-4), 0.0, 1.0);
    float cov = ring;

    if (style == 2 || style == 3) {
        vec2 pt = p;
        vec2 hsr = hs;
        float rl = radii.x;
        float rr = radii.y;
        if (side == 1) { pt = vec2(p.y, -p.x); hsr = vec2(hs.y, hs.x); rl = radii.y; rr = radii.z; }
        if (side == 2) { pt = vec2(-p.x, -p.y); rl = radii.z; rr = radii.w; }
        if (side == 3) { pt = vec2(-p.y, p.x); hsr = vec2(hs.y, hs.x); rl = radii.w; rr = radii.x; }
        cov *= dashCoverage(pt, hsr, rl, rr, w, u, style == 3);
    } else if (style == 4 && w >= 3.0) {
        float aa = max(fwidth(dOuter), 1e-4) / max(w, 1e-4);
        float outerBand = clamp((1.0 / 3.0 - u) / aa + 0.5, 0.0, 1.0);
        float innerBand = clamp((u - 2.0 / 3.0) / aa + 0.5, 0.0, 1.0);
        cov *= max(outerBand, innerBand);
    } else if (style >= 5) {
        bool topLeft = side == 0 || side == 3;
        bool outerHalf = u < 0.5;
        bool dark = false;
        if (style == 7) dark = topLeft;
        if (style == 8) dark = !topLeft;
        if (style == 5) dark = outerHalf ? topLeft : !topLeft;
        if (style == 6) dark = outerHalf ? !topLeft : topLeft;
        if (dark) {
            color = vec4(color.rgb * 0.5, color.a);
        }
    }
    return color * cov;
}

vec4 shadeBox(vec2 local, vec2 size, vec4 fill, vec4 border, float borderWidth, vec4 gradDS, vec4 gradS23,
              vec4 c0, vec4 c1, vec4 c2, vec4 c3, vec2 extra, float blur, vec4 radiiIn, vec2 fragCoord) {
    vec2 halfSize = size * 0.5;
    vec2 p = local - halfSize;
    float maxR = min(halfSize.x, halfSize.y);
    vec4 radii = min(radiiIn, vec4(maxR));
    float mode = gradDS.x;

    if (mode > 11.5) {
        return styledBorder(p, halfSize, radii, gradS23, gradDS.z, c0, c1, c2, c3);
    }

    if (mode > 10.5) {
        float inside = coverageOf(sdRoundedBoxPerCorner(p, halfSize, radii));
        float spread = gradS23.x;
        float sigma = 0.5 * gradS23.y;
        vec2 holeHalf = max(halfSize - vec2(spread), vec2(0.0));
        vec4 holeRadii = max(radii - vec4(spread), vec4(0.0));
        float hole = 0.0;
        if (holeHalf.x > 0.0 && holeHalf.y > 0.0) {
            hole = (sigma > 0.25) ? blurredBox(p, gradDS.zw, holeHalf, sigma, holeRadii)
                                  : coverageOf(sdRoundedBoxPerCorner(p - gradDS.zw, holeHalf, holeRadii));
        }
        return fill * inside * (1.0 - hole);
    }

    if (mode > 9.5) {
        if (blur > 0.5) {
            return fill * blurredBox(p, vec2(0.0), halfSize, 0.5 * blur, radii);
        }
        return fill * coverageOf(sdRoundedBoxPerCorner(p, halfSize, radii));
    }

    float d = sdRoundedBoxPerCorner(p, halfSize, radii);
    float aa = max(fwidth(d), 1e-4);
    float fillMix = clamp(0.5 - d / aa, 0.0, 1.0);
    vec4 fillColor = fill;
    if (mode > 0.5) {
        vec4 g = gradientColor(p, mode, gradDS.y, gradDS.zw, extra, gradS23, c0, c1, c2, c3);
        fillColor = g + fill * (1.0 - g.a);
    }

    vec4 color = fillColor * fillMix;
    float bw = max(borderWidth, 0.0);
    if (bw > 0.0) {
        float borderMix = clamp(0.5 + (d + bw) / aa, 0.0, 1.0);
        color = mix(color, border, borderMix * fillMix);
    }
    float dither = fract(sin(dot(fragCoord, vec2(12.9898, 78.233))) * 43758.5453) - 0.5;
    color.rgb += vec3(dither) / 255.0;
    return color;
}

void main() {
    float coverage = clipCoverage(vWorld);
    outColor = shadeBox(vLocal, vSize, vFill, vBorder, vParams.y, vGradDS, vGradS23, vGradC0, vGradC1,
                        vGradC2, vGradC3, vGradExtra, vBlur.x, vRadii, gl_FragCoord.xy) * coverage;
}
