#pragma once

namespace axolotl {

// 3D Lit Vertex-Color Shader (GLES 2.0)
// vColor.a encodes tint channel:
//   > 0.75: multiply by uTint (primary body / tintable mesh)
//   0.25..0.75: multiply by uAccentTint (axolotl feathery gills)
//   <= 0.25: raw vertex color (eyes, mouth, cave moss, baked voxel lighting)
inline const char* getVert3DShader() {
    return R"(
attribute vec3 aPos;
attribute vec3 aNormal;
attribute vec4 aColor;

uniform mat4 uMvp;
uniform mat4 uModel;
uniform vec4 uTint;
uniform vec4 uAccentTint;
uniform vec3 uAmbient;
uniform vec3 uLightDir0;
uniform vec3 uLightCol0;
uniform vec3 uLightDir1;
uniform vec3 uLightCol1;
uniform float uUseLighting;

varying vec4 vColor;

void main() {
    gl_Position = uMvp * vec4(aPos, 1.0);

    vec3 baseRgb = aColor.rgb;
    if (aColor.a > 0.75) {
        baseRgb *= uTint.rgb;
    } else if (aColor.a > 0.25) {
        baseRgb *= uAccentTint.rgb;
    }

    vec3 lit = baseRgb;
    if (uUseLighting > 0.5) {
        vec3 n = normalize((uModel * vec4(aNormal, 0.0)).xyz);
        float d0 = max(dot(n, -uLightDir0), 0.0);
        float d1 = max(dot(n, -uLightDir1), 0.0);
        lit = baseRgb * (uAmbient + uLightCol0 * d0 + uLightCol1 * d1);
    }
    vColor = vec4(clamp(lit, 0.0, 1.0), uTint.a);
}
)";
}

inline const char* getFrag3DShader() {
    return R"(
precision mediump float;
varying vec4 vColor;
void main() {
    gl_FragColor = vColor;
}
)";
}

// 2D Sprite / 9-Patch / Font Batch Shader (GLES 2.0)
inline const char* getVert2DShader() {
    return R"(
attribute vec2 aPos;
attribute vec2 aUv;
attribute vec4 aColor;

uniform mat4 uProj;
varying vec2 vUv;
varying vec4 vColor;

void main() {
    gl_Position = uProj * vec4(aPos, 0.0, 1.0);
    vUv = aUv;
    vColor = aColor;
}
)";
}

inline const char* getFrag2DShader() {
    return R"(
precision mediump float;
uniform sampler2D uTex;
varying vec2 vUv;
varying vec4 vColor;

void main() {
    gl_FragColor = texture2D(uTex, vUv) * vColor;
}
)";
}

}  // namespace axolotl
