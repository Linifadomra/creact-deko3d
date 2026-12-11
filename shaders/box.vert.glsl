#version 460

layout(location = 0)  in vec2 corner;
layout(location = 1)  in vec4 instRect;
layout(location = 2)  in vec4 instFill;
layout(location = 3)  in vec4 instBorder;
layout(location = 4)  in vec4 instParams;
layout(location = 5)  in vec4 instGradDirStops;
layout(location = 6)  in vec4 instGradStops23;
layout(location = 7)  in vec4 instGradColor0;
layout(location = 8)  in vec4 instGradColor1;
layout(location = 9)  in vec4 instGradColor2;
layout(location = 10) in vec4 instGradColor3;
layout(location = 11) in vec4 instTfm2x2;
layout(location = 12) in vec4 instTfmTrans;
layout(location = 13) in vec4 instBlur;
layout(location = 14) in vec4 instRadii;

layout(std140, binding = 0) uniform Globals {
    vec2 uViewport;
    vec2 _pad;
} G;

layout(location = 0)  out vec2 vLocal;
layout(location = 1)  out vec2 vSize;
layout(location = 2)  out vec4 vFill;
layout(location = 3)  out vec4 vBorder;
layout(location = 4)  out vec2 vParams;
layout(location = 5)  out vec4 vGradDS;
layout(location = 6)  out vec4 vGradS23;
layout(location = 7)  out vec4 vGradC0;
layout(location = 8)  out vec4 vGradC1;
layout(location = 9)  out vec4 vGradC2;
layout(location = 10) out vec4 vGradC3;
layout(location = 11) out vec2 vLocalNorm;
layout(location = 12) out vec4 vBlur;
layout(location = 13) out vec4 vRadii;
layout(location = 14) out vec2 vWorld;
layout(location = 15) out vec2 vGradExtra;

void main() {
    float blur = max(instBlur.x, 0.0);
    vec2 expand = vec2(1.5 * blur, 1.5 * blur);

    vec2 expWH = instRect.zw + 2.0 * expand;
    vec2 localExp = corner * expWH;
    vec2 local = localExp - expand;

    vec2 pos = instRect.xy + local;
    vec2 px  = vec2(instTfm2x2.x * pos.x + instTfm2x2.y * pos.y,
                    instTfm2x2.z * pos.x + instTfm2x2.w * pos.y) + instTfmTrans.xy;
    vec2 ndc     = (px / G.uViewport) * 2.0 - 1.0;
    ndc.y        = -ndc.y;
    gl_Position  = vec4(ndc, 0.0, 1.0);

    vLocal     = local;
    vSize      = instRect.zw;
    vFill      = instFill;
    vBorder    = instBorder;
    vParams    = instParams.xy;
    vGradDS    = vec4(instParams.z, instParams.w,
                      instGradDirStops.x, instGradDirStops.y);
    vGradS23   = vec4(instGradDirStops.z, instGradDirStops.w,
                      instGradStops23.x,  instGradStops23.y);
    vGradC0    = instGradColor0;
    vGradC1    = instGradColor1;
    vGradC2    = instGradColor2;
    vGradC3    = instGradColor3;
    if (instRect.z > 0.0 && instRect.w > 0.0) {
        vLocalNorm = local / instRect.zw;
    } else {
        vLocalNorm = corner;
    }
    vBlur = vec4(blur, 0.0, 0.0, 0.0);
    vRadii = instRadii;
    vWorld = px;
    vGradExtra = instGradStops23.zw;
}
