// ProceduralTextures.cpp - 墙纸 / 地毯 / 吊顶 / 灯管发光面，全部由噪声与周期函数生成
#include "ProceduralTextures.h"
#include <cmath>
#include <algorithm>
#include <cstring>

namespace TexGen {

static float smooth(float t) { return t * t * (3.f - 2.f * t); }
static float lerp(float a, float b, float t) { return a + (b - a) * t; }
static float smoothstep(float e0, float e1, float x) { float t = std::min(1.f, std::max(0.f, (x - e0) / (e1 - e0))); return t * t * (3.f - 2.f * t); }

float hashII(int x, int y, uint32_t seed) {
    unsigned int h = seed ^ (unsigned)x * 374761393u ^ (unsigned)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return (h & 0x00ffffffu) / 16777215.f;
}

float valueNoise(float fx, float fy, int period, uint32_t seed) {
    int x0 = (int)floorf(fx), y0 = (int)floorf(fy);
    float tx = smooth(fx - x0), ty = smooth(fy - y0);
    int xa = ((x0 % period) + period) % period, xb = (xa + 1) % period;
    int ya = ((y0 % period) + period) % period, yb = (ya + 1) % period;
    float a = hashII(xa, ya, seed), b = hashII(xb, ya, seed);
    float c = hashII(xa, yb, seed), d = hashII(xb, yb, seed);
    return lerp(lerp(a, b, tx), lerp(c, d, tx), ty);
}

float fbm(float fx, float fy, int period, int octaves, uint32_t seed) {
    float sum = 0.f, amp = 0.5f, norm = 0.f;
    int p = period;
    for (int o = 0; o < octaves; ++o) {
        sum += amp * valueNoise(fx * (1 << o), fy * (1 << o), p * (1 << o), seed + o * 101u);
        norm += amp; amp *= 0.5f;
    }
    return sum / norm;
}

// 简单的确定性伪随机序列（用于水渍/滴痕的位置）
struct Seq { uint32_t s; float next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (s & 0x00ffffffu) / 16777215.f; } };

// ---------------------------------------------------------------- 墙纸
Image wallpaper(uint32_t seed) {
    const int W = 512, H = 512;
    Image img(W, H);
    Seq sq{ seed * 7919u + 13u };
    // 竖向滴痕（水从上方流下的暗痕）。图像第 0 行对应墙脚（v=0），行号增大朝天花板。
    const int nDrips = 10;
    float dripX[nDrips], dripStart[nDrips], dripLen[nDrips], dripStr[nDrips];
    for (int i = 0; i < nDrips; ++i) { dripX[i] = sq.next() * W; dripStart[i] = 200.f + sq.next() * 300.f; dripLen[i] = 80.f + sq.next() * 260.f; dripStr[i] = 0.08f + sq.next() * 0.14f; }
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        float u = x / (float)W, v = y / (float)H;
        // 基础色：泛黄的米黄
        float r = 0.80f, g = 0.71f, b = 0.44f;
        // 双色竖条纹（周期 64px = 32.5cm）
        int stripe = (x / 64) % 2;
        float edge = std::min(x % 64, 63 - (x % 64)) / 4.f;  // 条纹边缘柔化
        edge = std::min(1.f, edge);
        float s = stripe == 0 ? 1.0f : 0.93f;
        s = lerp(0.90f, s, edge);
        r *= s; g *= s; b *= s;
        // 细条纹纹理（细密的竖向纤维）
        float fiber = hashII(x, y / 3, seed + 5u) * 0.06f - 0.03f;
        r += fiber; g += fiber; b += fiber * 0.6f;
        // 粒状噪点
        float grain = (hashII(x, y, seed + 9u) - 0.5f) * 0.05f;
        r += grain; g += grain; b += grain;
        // 大尺度水渍 / 霉斑（沿竖向拉长，像从上方渗下的痕迹）
        float st = fbm(u * 5.f, v * 3.f, 5, 4, seed + 21u);
        float stain = smoothstep(0.50f, 0.80f, st);
        r *= 1.f - 0.42f * stain; g *= 1.f - 0.46f * stain; b *= 1.f - 0.52f * stain;
        // 靠近地面（v 接近 0）更脏
        float low = (1.f - smoothstep(0.0f, 0.30f, v)) * 0.18f;
        r *= 1.f - low; g *= 1.f - low * 1.05f; b *= 1.f - low * 1.1f;
        // 滴痕：从起点向下（行号减小）延伸并逐渐变淡
        for (int i = 0; i < nDrips; ++i) {
            float dx = std::fabs(x - dripX[i]);
            float yEnd = dripStart[i] - dripLen[i];
            if (dx < 2.5f && y < dripStart[i] && y > yEnd) {
                float fall = (y - yEnd) / dripLen[i];
                float k = dripStr[i] * fall * (1.f - dx / 2.5f);
                r *= 1.f - k; g *= 1.f - k; b *= 1.f - k * 0.8f;
            }
        }
        img.set(x, y, r, g, b);
    }
    return img;
}

// ---------------------------------------------------------------- 地毯
Image carpet(uint32_t seed) {
    const int W = 512, H = 512;
    Image img(W, H);
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        float u = x / (float)W, v = y / (float)H;
        float r = 0.40f, g = 0.33f, b = 0.17f;
        // 纤维：高频哈希噪声 + 两级细尺度簇
        float f1 = hashII(x, y, seed + 31u);
        float f2 = valueNoise(x / 3.f, y / 3.f, 512 / 3, seed + 32u);
        float fib = (f1 - 0.5f) * 0.16f + (f2 - 0.5f) * 0.14f;
        r += fib; g += fib; b += fib * 0.7f;
        // 潮湿斑块：大尺度 fbm 压暗、偏棕
        float damp = fbm(u * 4.f, v * 4.f, 4, 5, seed + 41u);
        float k = smoothstep(0.50f, 0.78f, damp);
        r *= 1.f - 0.48f * k; g *= 1.f - 0.50f * k; b *= 1.f - 0.55f * k;
        // 轻微的方向性条纹（地毯绒毛方向）
        float dir = std::sin(x * 0.9f) * 0.012f;
        r += dir; g += dir; b += dir;
        img.set(x, y, r, g, b);
    }
    return img;
}

// ---------------------------------------------------------------- 吊顶板
Image ceilingTiles(uint32_t seed) {
    const int W = 512, H = 512;   // 2m x 2m，每块板 1m（256px）
    Image img(W, H);
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        float u = x / (float)W, v = y / (float)H;
        float r = 0.85f, g = 0.84f, b = 0.78f;
        // 矿棉板针孔
        float pin = hashII(x, y, seed + 51u);
        if (pin > 0.90f) { float k = (pin - 0.90f) * 6.f; r -= k; g -= k; b -= k; }
        // 泛黄与水渍
        float yel = fbm(u * 2.f, v * 2.f, 2, 4, seed + 61u);
        float k = smoothstep(0.52f, 0.85f, yel);
        r *= 1.f - 0.08f * k; g *= 1.f - 0.22f * k; b *= 1.f - 0.40f * k;
        // 龙骨网格（T 型龙骨，每 256px 一道）
        int gx = x % 256, gy = y % 256;
        float lineX = (gx < 3) ? 1.f : (gx == 3 ? 0.5f : 0.f);
        float lineY = (gy < 3) ? 1.f : (gy == 3 ? 0.5f : 0.f);
        float line = std::max(lineX, lineY);
        if (line > 0.f) { r = lerp(r, 0.42f, line); g = lerp(g, 0.42f, line); b = lerp(b, 0.40f, line); }
        // 板边的浅阴影
        if (gx >= 3 && gx < 10) { r *= 0.93f; g *= 0.93f; b *= 0.93f; }
        if (gy >= 3 && gy < 10) { r *= 0.93f; g *= 0.93f; b *= 0.93f; }
        // 细颗粒
        float gr = (hashII(x, y, seed + 71u) - 0.5f) * 0.04f;
        img.set(x, y, r + gr, g + gr, b + gr);
    }
    return img;
}

// ---------------------------------------------------------------- 灯管发光面
Image lampPanel(uint32_t seed) {
    const int W = 256, H = 128;
    Image img(W, H);
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        float u = x / (float)(W - 1), v = y / (float)(H - 1);
        // 两根灯管（沿 u 方向），位于 v=0.3 与 v=0.7
        float t1 = std::exp(-std::pow((v - 0.30f) / 0.10f, 2.f));
        float t2 = std::exp(-std::pow((v - 0.70f) / 0.10f, 2.f));
        float tubes = std::max(t1, t2);
        float base = 0.72f + 0.28f * tubes;
        // 两端略有暗角（灯管端头）
        float endFade = smoothstep(0.0f, 0.08f, u) * smoothstep(1.0f, 0.92f, u);
        base *= 0.80f + 0.20f * endFade;
        // 边框压暗
        float bx = std::min(u, 1.f - u), by = std::min(v, 1.f - v);
        float frame = smoothstep(0.0f, 0.05f, std::min(bx, by));
        base *= 0.55f + 0.45f * frame;
        float flick = (hashII(x, y, seed + 81u) - 0.5f) * 0.03f;
        img.set(x, y, base + flick, (base + flick) * 0.985f, (base + flick) * 0.92f);
    }
    return img;
}

// ---------------------------------------------------------------- 上传
GLuint upload(const Image& img, bool mipmaps, float maxAniso) {
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, img.w, img.h, 0, GL_RGB, GL_UNSIGNED_BYTE, img.px.data());
    if (mipmaps) glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mipmaps ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    // 各向异性过滤（如果驱动支持；Core 配置文件下需用 glGetStringi 查询扩展）
    bool hasAniso = false;
    GLint nExt = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &nExt);
    for (GLint i = 0; i < nExt; ++i) {
        const char* e = (const char*)glGetStringi(GL_EXTENSIONS, (GLuint)i);
        if (e && std::strcmp(e, "GL_EXT_texture_filter_anisotropic") == 0) { hasAniso = true; break; }
    }
    if (hasAniso) {
        GLfloat maxA = 0.f;
        glGetFloatv(0x84FF /*GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT*/, &maxA);
        GLfloat want = std::min(maxAniso, maxA);
        if (want >= 1.f) glTexParameterf(GL_TEXTURE_2D, 0x84FE /*GL_TEXTURE_MAX_ANISOTROPY_EXT*/, want);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    return tex;
}

} // namespace TexGen
