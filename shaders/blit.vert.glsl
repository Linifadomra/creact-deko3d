#version 460

layout(std140, binding = 1) uniform BlitRect {
    vec4 uRect;
} R;

layout(location = 0) out vec2 vUV;

void main() {
    vec2 uv = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    vUV = R.uRect.xy + uv * R.uRect.zw;
    vec2 ndc = uv * 2.0 - 1.0;
    ndc.y = -ndc.y;
    gl_Position = vec4(ndc, 0.0, 1.0);
}
