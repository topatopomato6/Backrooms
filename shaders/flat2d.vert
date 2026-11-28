#version 330 core
// 2D 着色器（小地图 / HUD 文字）：顶点已换算到裁剪空间
layout (location = 0) in vec2 aPos;
layout (location = 1) in vec4 aColor;

out vec4 vColor;

void main()
{
    vColor = aColor;
    gl_Position = vec4(aPos, 0.0, 1.0);
}
