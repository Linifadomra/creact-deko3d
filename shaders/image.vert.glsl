#version 460

layout(location = 0) in vec2 corner;
layout(location = 1) in vec4 instRect;
layout(location = 2) in vec4 instUV;
layout(location = 3) in vec4 instTint;
layout(location = 4) in vec4 instTfm2x2;
layout(location = 5) in vec4 instTfmTrans;

layout(std140, binding = 0) uniform Globals {
    vec2 uViewport;
    vec2 uOrigin;
} G;

layout(location = 0) out vec2 vUV;
layout(location = 1) out vec4 vTint;
layout(location = 2) out vec2 vWorld;
layout(location = 3) out float vPremultiplied;

void main() {
    vec2 local   = corner * instRect.zw;
    vec2 pos     = instRect.xy + local;
    vec2 px      = vec2(instTfm2x2.x * pos.x + instTfm2x2.y * pos.y,
                        instTfm2x2.z * pos.x + instTfm2x2.w * pos.y) + instTfmTrans.xy;
    vec2 ndc     = ((px - G.uOrigin) / G.uViewport) * 2.0 - 1.0;
    ndc.y        = -ndc.y;
    gl_Position  = vec4(ndc, 0.0, 1.0);

    vUV          = instUV.xy + corner * instUV.zw;
    vTint        = instTint;
    vWorld       = px;
    vPremultiplied = instTfmTrans.z;
}
