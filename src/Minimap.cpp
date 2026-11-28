// Minimap.cpp
#include "Minimap.h"
#include <cmath>

void Minimap::init(const Level& level) {
    lvl_ = &level;
    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, 256 * 1024, nullptr, GL_STREAM_DRAW);
    // aPos = location 0 (vec2), aColor = location 1 (vec4)
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(2 * sizeof(float)));
    glBindVertexArray(0);
}

void Minimap::quad(float x0, float y0, float x1, float y1, float r, float g, float b, float a) {
    // 裁剪空间中 y 向上为正；这里传入的是"屏幕像素坐标"（y 向下），由调用者换算
    float v[6 * 6] = {
        x0, y0, r, g, b, a,  x1, y0, r, g, b, a,  x1, y1, r, g, b, a,
        x0, y0, r, g, b, a,  x1, y1, r, g, b, a,  x0, y1, r, g, b, a };
    buf_.insert(buf_.end(), v, v + 36);
}

void Minimap::tri(float x0, float y0, float x1, float y1, float x2, float y2, float r, float g, float b, float a) {
    float v[18] = { x0, y0, r, g, b, a,  x1, y1, r, g, b, a,  x2, y2, r, g, b, a };
    buf_.insert(buf_.end(), v, v + 18);
}

void Minimap::draw(const Shader& flat, const glm::vec3& camPos, float camYaw, int winW, int winH,
                   const std::vector<float>& lampBright) {
    if (!visible || !lvl_) return;
    buf_.clear();
    // ---- 像素坐标系（y 向下）----
    float worldW = lvl_->boundsMax.x - lvl_->boundsMin.x;
    float worldH = lvl_->boundsMax.y - lvl_->boundsMin.y;
    float margin = 16.f;
    float panelW = std::max(180.f, 0.28f * winW);
    float panelH = panelW * (worldH / worldW);
    float maxH = 0.55f * winH - margin;
    if (panelH > maxH) { panelH = maxH; panelW = panelH * (worldW / worldH); }
    float pad = 8.f;
    float px0 = winW - margin - panelW, py0 = margin;           // 面板外框左上（含 pad）
    float mx0 = px0 + pad, my0 = py0 + pad;                       // 地图区域左上
    float mw = panelW - 2 * pad, mh = panelH - 2 * pad;
    auto toPxX = [&](float wx) { return mx0 + (wx - lvl_->boundsMin.x) / worldW * mw; };
    auto toPxY = [&](float wz) { return my0 + (wz - lvl_->boundsMin.y) / worldH * mh; };

    // 背景（半透明暗底）与边框
    quad(px0, py0, px0 + panelW, py0 + panelH, 0.02f, 0.02f, 0.02f, 0.60f);
    float bw = 1.5f;
    quad(px0, py0, px0 + panelW, py0 + bw, 0.75f, 0.72f, 0.55f, 0.9f);
    quad(px0, py0 + panelH - bw, px0 + panelW, py0 + panelH, 0.75f, 0.72f, 0.55f, 0.9f);
    quad(px0, py0, px0 + bw, py0 + panelH, 0.75f, 0.72f, 0.55f, 0.9f);
    quad(px0 + panelW - bw, py0, px0 + panelW, py0 + panelH, 0.75f, 0.72f, 0.55f, 0.9f);

    // 可行走区域
    for (int i = 0; i < lvl_->nx; ++i) for (int j = 0; j < lvl_->nz; ++j) {
        int ri = lvl_->cellRect[(size_t)i * lvl_->nz + j];
        if (ri < 0) continue;
        const Rect& R = lvl_->rects[ri];
        float r = 0.60f, g = 0.57f, b = 0.40f;
        if (R.room >= 0) { r = 0.72f; g = 0.68f; b = 0.48f; }
        // 坡道稍暗，用于区分上下坡
        if (R.kind != 0) { r *= 0.82f; g *= 0.82f; b *= 0.82f; }
        quad(toPxX(lvl_->xs[i]), toPxY(lvl_->zs[j]), toPxX(lvl_->xs[i + 1]), toPxY(lvl_->zs[j + 1]), r, g, b, 0.92f);
    }
    // 灯管（亮度对应颜色）
    for (size_t k = 0; k < lvl_->lamps.size(); ++k) {
        const Lamp& L = lvl_->lamps[k];
        float br = (k < lampBright.size()) ? lampBright[k] : 1.f;
        float cx = toPxX(L.c.x), cy = toPxY(L.c.y);
        float s = 2.2f;
        if (L.type == 2) quad(cx - s, cy - s, cx + s, cy + s, 0.25f, 0.22f, 0.18f, 0.95f);
        else quad(cx - s, cy - s, cx + s, cy + s, 0.35f + 0.65f * br, 0.30f + 0.60f * br, 0.15f + 0.35f * br, 0.95f);
    }
    // 玩家朝向扇形（半透明）与箭头
    {
        float cx = toPxX(camPos.x), cy = toPxY(camPos.z);
        float yaw = camYaw * 3.14159265f / 180.f;
        float dx = cosf(yaw), dy = sinf(yaw);          // 世界 x,z → 屏幕 x,y（z 向下）
        float fov = 0.55f, len = 22.f;
        tri(cx, cy, cx + len * cosf(yaw - fov), cy + len * sinf(yaw - fov), cx + len * cosf(yaw + fov), cy + len * sinf(yaw + fov), 0.45f, 0.95f, 0.85f, 0.18f);
        float px = -dy, py = dx;
        tri(cx + dx * 7.f, cy + dy * 7.f, cx - dx * 4.f + px * 4.5f, cy - dy * 4.f + py * 4.5f, cx - dx * 4.f - px * 4.5f, cy - dy * 4.f - py * 4.5f, 0.55f, 1.0f, 0.9f, 1.0f);
    }
    // 像素坐标 → 裁剪空间
    for (size_t i = 0; i < buf_.size(); i += 6) {
        buf_[i] = (buf_[i] / winW) * 2.f - 1.f;
        buf_[i + 1] = 1.f - (buf_[i + 1] / winH) * 2.f;
    }
    flat.use();
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferSubData(GL_ARRAY_BUFFER, 0, buf_.size() * sizeof(float), buf_.data());
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)(buf_.size() / 6));
    glBindVertexArray(0);
}
