#version 460

layout(location = 0) in vec2 corner;
layout(location = 1) in vec4 instRect;
layout(location = 2) in vec4 instUV;
layout(location = 3) in vec4 instColor;
layout(location = 4) in vec4 instBlur;
layout(location = 5) in vec4 instTfm2x2;
layout(location = 6) in vec4 instTfmTrans;

layout(std140, binding = 0) uniform Globals {
    vec2 uViewport;
    vec2 uOrigin;
} G;

layout(location = 0) out vec2 vUV;
layout(location = 1) out vec4 vColor;
layout(location = 2) out vec4 vUVRect;
layout(location = 3) out vec4 vBlurStep;
layout(location = 4) out vec2 vWorld;

void main() {
    float blur = max(instBlur.x, 0.0);
    float expandPx = blur * 1.5;
    vec2 expand = vec2(expandPx, expandPx);

    vec2 rectXY = instRect.xy - expand;
    vec2 rectWH = instRect.zw + 2.0 * expand;

    vec2 uvPerPx = vec2(0.0, 0.0);
    if (instRect.z > 0.0 && instRect.w > 0.0) {
        uvPerPx = vec2(instUV.z / instRect.z, instUV.w / instRect.w);
    }
    vec2 uvXY = instUV.xy - expand * uvPerPx;
    vec2 uvWH = instUV.zw + 2.0 * expand * uvPerPx;

    vec2 local = corner * rectWH;
    vec2 pos   = rectXY + local;
    vec2 px    = vec2(instTfm2x2.x * pos.x + instTfm2x2.y * pos.y,
                      instTfm2x2.z * pos.x + instTfm2x2.w * pos.y) + instTfmTrans.xy;
    vec2 ndc   = ((px - G.uOrigin) / G.uViewport) * 2.0 - 1.0;
    ndc.y      = -ndc.y;
    gl_Position = vec4(ndc, 0.0, 1.0);

    vUV       = uvXY + corner * uvWH;
    vColor    = instColor;
    vUVRect   = instUV;
    vBlurStep = vec4(blur, uvPerPx.x, uvPerPx.y, instBlur.y);
    vWorld    = px;
}
