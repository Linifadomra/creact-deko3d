#version 460

layout(binding = 0) uniform sampler2D uSrc;

layout(std140, binding = 2) uniform BlurParams {
    vec2 uTexel;
    vec2 uDir;
    float uStepPx;
    float uPad0;
    float uPad1;
    float uPad2;
} P;

layout(location = 0) out vec4 outColor;

const float kW0 = 0.122581;
const float kW1 = 0.117215;
const float kW2 = 0.102060;
const float kW3 = 0.080840;
const float kW4 = 0.058318;
const float kW5 = 0.038380;
const float kW6 = 0.022980;
const float kW7 = 0.012529;
const float kW8 = 0.006236;

void main() {
    vec2 uv = gl_FragCoord.xy * P.uTexel;
    vec2 stepUV = P.uDir * P.uTexel * P.uStepPx;
    vec4 acc = texture(uSrc, uv) * kW0;
    acc += texture(uSrc, uv + stepUV * 1.0) * kW1;
    acc += texture(uSrc, uv - stepUV * 1.0) * kW1;
    acc += texture(uSrc, uv + stepUV * 2.0) * kW2;
    acc += texture(uSrc, uv - stepUV * 2.0) * kW2;
    acc += texture(uSrc, uv + stepUV * 3.0) * kW3;
    acc += texture(uSrc, uv - stepUV * 3.0) * kW3;
    acc += texture(uSrc, uv + stepUV * 4.0) * kW4;
    acc += texture(uSrc, uv - stepUV * 4.0) * kW4;
    acc += texture(uSrc, uv + stepUV * 5.0) * kW5;
    acc += texture(uSrc, uv - stepUV * 5.0) * kW5;
    acc += texture(uSrc, uv + stepUV * 6.0) * kW6;
    acc += texture(uSrc, uv - stepUV * 6.0) * kW6;
    acc += texture(uSrc, uv + stepUV * 7.0) * kW7;
    acc += texture(uSrc, uv - stepUV * 7.0) * kW7;
    acc += texture(uSrc, uv + stepUV * 8.0) * kW8;
    acc += texture(uSrc, uv - stepUV * 8.0) * kW8;
    outColor = acc;
}
