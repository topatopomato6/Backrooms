#version 330 core
// 场景顶点着色器：世界坐标直通，所有几何已在世界空间中生成
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aUV;
layout (location = 3) in vec3 aTint;
layout (location = 4) in vec2 aAux;   // x: 潮湿度(0..1)  y: 灯管索引+1（0 表示非灯管）

uniform mat4 uProjection;
uniform mat4 uView;

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUV;
out vec3 vTint;
out vec2 vAux;

void main()
{
    vWorldPos = aPos;
    vNormal   = aNormal;
    vUV       = aUV;
    vTint     = aTint;
    vAux      = aAux;
    gl_Position = uProjection * uView * vec4(aPos, 1.0);
}
