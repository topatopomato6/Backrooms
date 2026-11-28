// HudText.h - 由代码内置的 3x5 像素字体渲染的 HUD 文字（无外部字体文件）
#pragma once
#include "Shader.h"
#include <string>
#include <vector>

class HudText {
public:
    void init();
    // 在像素坐标 (x, y)（y 向下）处绘制文本；scale 为每个字体像素的边长
    void draw(const Shader& flat, const std::string& text, float x, float y, float scale,
              float r, float g, float b, float a, int winW, int winH);
    static float textWidth(const std::string& text, float scale) { return (float)text.size() * 4.f * scale; }
private:
    GLuint vao_ = 0, vbo_ = 0;
    std::vector<float> buf_;
};
