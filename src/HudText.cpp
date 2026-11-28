// HudText.cpp - 3x5 像素字体（每字形 5 行，每行低 3 位有效，高位在左）
#include "HudText.h"

static const unsigned char FONT[96][5] = {
    {0,0,0,0,0},{2,2,2,0,2},{5,5,0,0,0},{5,7,5,7,5},{7,6,7,3,7},{5,1,2,4,5},{2,5,2,5,3},{2,2,0,0,0},
    {1,2,2,2,1},{4,2,2,2,4},{0,5,2,5,0},{0,2,7,2,0},{0,0,0,2,4},{0,0,7,0,0},{0,0,0,0,2},{1,1,2,4,4},
    {7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,3,1,7},{5,5,7,1,1},{7,4,7,1,7},{7,4,7,5,7},{7,1,1,2,2},
    {7,5,7,5,7},{7,5,7,1,7},{0,2,0,2,0},{0,2,0,2,4},{1,2,4,2,1},{0,7,0,7,0},{4,2,1,2,4},{7,1,3,0,2},
    {7,5,7,4,7},{2,5,7,5,5},{6,5,6,5,6},{3,4,4,4,3},{6,5,5,5,6},{7,4,6,4,7},{7,4,6,4,4},{3,4,5,5,3},
    {5,5,7,5,5},{7,2,2,2,7},{1,1,1,5,2},{5,6,4,6,5},{4,4,4,4,7},{5,7,7,5,5},{6,5,5,5,5},{2,5,5,5,2},
    {6,5,6,4,4},{2,5,5,6,3},{6,5,6,5,5},{3,4,2,1,6},{7,2,2,2,2},{5,5,5,5,7},{5,5,5,5,2},{5,5,7,7,5},
    {5,5,2,5,5},{5,5,2,2,2},{7,1,2,4,7},{6,4,4,4,6},{4,4,2,1,1},{3,1,1,1,3},{2,5,0,0,0},{0,0,0,0,7},
    {4,2,0,0,0},{2,5,7,5,5},{6,5,6,5,6},{3,4,4,4,3},{6,5,5,5,6},{7,4,6,4,7},{7,4,6,4,4},{3,4,5,5,3},
    {5,5,7,5,5},{7,2,2,2,7},{1,1,1,5,2},{5,6,4,6,5},{4,4,4,4,7},{5,7,7,5,5},{6,5,5,5,5},{2,5,5,5,2},
    {6,5,6,4,4},{2,5,5,6,3},{6,5,6,5,5},{3,4,2,1,6},{7,2,2,2,2},{5,5,5,5,7},{5,5,5,5,2},{5,5,7,7,5},
    {5,5,2,5,5},{5,5,2,2,2},{3,2,4,2,3},{2,2,2,2,2},{6,2,1,2,6},{0,0,2,5,0},{0,0,0,0,0}
};

void HudText::init() {
    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, 512 * 1024, nullptr, GL_STREAM_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(2 * sizeof(float)));
    glBindVertexArray(0);
}

void HudText::draw(const Shader& flat, const std::string& text, float x, float y, float scale,
                   float r, float g, float b, float a, int winW, int winH) {
    buf_.clear();
    float cx = x;
    for (unsigned char ch : text) {
        if (ch < 32 || ch > 127) { cx += 4.f * scale; continue; }
        if (ch >= 'a' && ch <= 'z') ch = (unsigned char)(ch - 32);
        const unsigned char* glyph = FONT[ch - 32];
        for (int row = 0; row < 5; ++row) {
            unsigned char bits = glyph[row];
            for (int col = 0; col < 3; ++col) {
                if (bits & (4 >> col)) {
                    float x0 = cx + col * scale, y0 = y + row * scale;
                    float v[36] = { x0, y0, r, g, b, a,  x0 + scale, y0, r, g, b, a,  x0 + scale, y0 + scale, r, g, b, a,
                                    x0, y0, r, g, b, a,  x0 + scale, y0 + scale, r, g, b, a,  x0, y0 + scale, r, g, b, a };
                    buf_.insert(buf_.end(), v, v + 36);
                }
            }
        }
        cx += 4.f * scale;
    }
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
