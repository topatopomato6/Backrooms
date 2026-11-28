// ProceduralTextures.h - 运行时由算法生成的纹理（无任何外部图片文件）
#pragma once
#include <glad/glad.h>
#include <vector>
#include <cstdint>

namespace TexGen {

struct Image {
    int w = 0, h = 0;
    std::vector<unsigned char> px;   // RGB8
    Image(int W, int H) : w(W), h(H), px((size_t)W * H * 3) {}
    void set(int x, int y, float r, float g, float b) {
        size_t i = ((size_t)y * w + x) * 3;
        px[i] = (unsigned char)(255.f * clamp01(r));
        px[i + 1] = (unsigned char)(255.f * clamp01(g));
        px[i + 2] = (unsigned char)(255.f * clamp01(b));
    }
    static float clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }
};

// 周期性（可无缝平铺）值噪声
float hashII(int x, int y, uint32_t seed);
float valueNoise(float fx, float fy, int period, uint32_t seed);
float fbm(float fx, float fy, int period, int octaves, uint32_t seed);

Image wallpaper(uint32_t seed);      // 512x512 对应 2.6m x 3.0m
Image carpet(uint32_t seed);         // 512x512 对应 2m x 2m
Image ceilingTiles(uint32_t seed);   // 512x512 对应 2m x 2m（2x2 块 1m 吊顶板）
Image lampPanel(uint32_t seed);      // 256x128 荧光灯发光面

GLuint upload(const Image& img, bool mipmaps = true, float maxAniso = 8.f);

} // namespace TexGen
