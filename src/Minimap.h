// Minimap.h - 窗口右上角的俯视小地图
#pragma once
#include "Level.h"
#include "Shader.h"
#include <glm/glm.hpp>
#include <vector>

class Minimap {
public:
    void init(const Level& level);
    // camYaw：相机 yaw（度，与 Camera.h 约定一致）
    void draw(const Shader& flat, const glm::vec3& camPos, float camYaw, int winW, int winH,
              const std::vector<float>& lampBright);
    bool visible = true;

private:
    const Level* lvl_ = nullptr;
    GLuint vao_ = 0, vbo_ = 0;
    std::vector<float> buf_;   // x, y, r, g, b, a（裁剪空间）
    void quad(float x0, float y0, float x1, float y1, float r, float g, float b, float a);
    void tri(float x0, float y0, float x1, float y1, float x2, float y2, float r, float g, float b, float a);
};
