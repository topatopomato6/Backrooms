#version 330 core
// 2D 片元着色器：直接输出顶点色（带 alpha，用于半透明面板）
in vec4 vColor;
out vec4 FragColor;

void main()
{
    FragColor = vColor;
}
