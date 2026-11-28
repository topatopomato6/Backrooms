#version 330 core
// 场景片元着色器：程序化纹理 + 最多 8 个按距离衰减的点光源（与荧光灯位置对应）+ 线性/指数雾
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
in vec3 vTint;
in vec2 vAux;

out vec4 FragColor;

uniform sampler2D uTex;
uniform vec3  uCamPos;
uniform int   uLightCount;
uniform vec3  uLightPos[8];
uniform vec3  uLightColor[8];     // 颜色 * 强度 * 当前亮度（闪烁/压暗已包含）
uniform vec2  uUVScale;           // 纹理平铺比例（1 / 米）
uniform float uEmissive;          // > 0：发光面，直接输出 纹理 * uEmissive
uniform float uIsWall;            // 1：墙面，绘制踢脚线与顶角线
uniform vec3  uAmbient;
uniform vec3  uFogColor;
uniform float uFogDensity;        // 指数雾密度
uniform float uFogStart;          // 线性雾起点
uniform float uFogEnd;            // 线性雾终点
uniform int   uFogMode;           // 0 指数雾, 1 线性雾

void main()
{
    vec2 uv = vUV * uUVScale;
    vec3 albedo = texture(uTex, uv).rgb * vTint;
    float wet = clamp(vAux.x, 0.0, 1.0);

    if (uIsWall > 0.5)
    {
        float h = vUV.y;   // 离地高度（米）
        if (h < 0.11)       albedo = vec3(0.13, 0.12, 0.10);   // 踢脚线
        else if (h < 0.125) albedo = vec3(0.30, 0.27, 0.20);   // 踢脚线上沿
        if (h > 2.955)      albedo = vec3(0.58, 0.57, 0.50);   // 顶角线
    }

    // 潮湿的地面：颜色变暗、高光更强更锐
    albedo *= mix(1.0, 0.58, wet);
    float specStrength = mix(0.06, 0.55, wet);
    float shininess    = mix(32.0, 110.0, wet);

    vec3 N = normalize(vNormal);
    vec3 V = normalize(uCamPos - vWorldPos);
    vec3 color;

    if (uEmissive > 0.0)
    {
        color = albedo * uEmissive;
    }
    else
    {
        color = uAmbient * albedo;
        for (int i = 0; i < 8; ++i)
        {
            if (i >= uLightCount) break;
            vec3 L = uLightPos[i] - vWorldPos;
            float d = length(L);
            L /= max(d, 1e-4);
            // 按距离衰减：1 / (1 + c1 d + c2 d^2)
            float att = 1.0 / (1.0 + 0.12 * d + 0.07 * d * d);
            float diff = max(dot(N, L), 0.0);
            vec3 H = normalize(L + V);
            float spec = pow(max(dot(N, H), 0.0), shininess) * specStrength;
            color += uLightColor[i] * att * (diff * albedo + spec);
        }
    }

    // 雾：以相机到片元的距离计算，远处逐渐没入雾色
    float dist = length(uCamPos - vWorldPos);
    float fog = (uFogMode == 0)
        ? 1.0 - exp(-uFogDensity * uFogDensity * dist * dist)
        : clamp((dist - uFogStart) / (uFogEnd - uFogStart), 0.0, 1.0);
    color = mix(color, uFogColor, fog);

    // 色调映射：压缩高光，避免过曝与刺眼
    color = vec3(1.0) - exp(-color);
    FragColor = vec4(color, 1.0);
}
