#version 450

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 aColor;

layout(std140, set = 0, binding = 0) uniform Uniforms3D {
    mat4 uMvp;
    mat4 uModel;
    vec4 uTint;
    vec4 uAccentTint;
    vec4 uAmbient;
    vec4 uLightDir0;
    vec4 uLightCol0;
    vec4 uLightDir1;
    vec4 uLightCol1;
} u;

layout(location = 0) out vec4 vColor;

void main() {
    gl_Position = u.uMvp * vec4(aPos, 1.0);

    float wMain = step(0.75, aColor.a);
    float wAcc = step(0.25, aColor.a) * (1.0 - wMain);
    float wRaw = 1.0 - wMain - wAcc;
    vec3 baseRgb = aColor.rgb * (u.uTint.rgb * wMain + u.uAccentTint.rgb * wAcc + vec3(wRaw));

    vec3 n = normalize((u.uModel * vec4(aNormal, 0.0)).xyz);
    float d0 = max(dot(n, -u.uLightDir0.xyz), 0.0);
    float d1 = max(dot(n, -u.uLightDir1.xyz), 0.0);
    vec3 lit = baseRgb * (u.uAmbient.xyz + u.uLightCol0.xyz * d0 + u.uLightCol1.xyz * d1);
    vColor = vec4(clamp(lit, 0.0, 1.0), u.uTint.a);
}
