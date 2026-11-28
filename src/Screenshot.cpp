// Screenshot.cpp
#include "Screenshot.h"
#include <glad/glad.h>
#include <vector>
#include <fstream>
#include <cstdio>
#include <ctime>
#include <cstring>
#include <filesystem>

namespace Screenshot {

std::string timestamp() {
    std::time_t t = std::time(nullptr);
    std::tm tmv; localtime_s(&tmv, &t);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%04d%02d%02d_%02d%02d%02d", tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday, tmv.tm_hour, tmv.tm_min, tmv.tm_sec);
    return buf;
}

bool ensureDirectory(const std::string& dir) {
    if (dir.empty()) return true;
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return !ec;
}

bool capture(const std::string& path, int width, int height) {
    std::vector<unsigned char> px((size_t)width * height * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    // glReadPixels 返回的行序（自下而上）恰好与 BMP 的存储顺序一致
    int rowSize = ((width * 3 + 3) / 4) * 4;
    int dataSize = rowSize * height;
    unsigned char header[54] = { 0 };
    auto put32 = [&](int off, unsigned int v) { header[off] = v & 0xff; header[off + 1] = (v >> 8) & 0xff; header[off + 2] = (v >> 16) & 0xff; header[off + 3] = (v >> 24) & 0xff; };
    auto put16 = [&](int off, unsigned int v) { header[off] = v & 0xff; header[off + 1] = (v >> 8) & 0xff; };
    header[0] = 'B'; header[1] = 'M';
    put32(2, 54 + dataSize);
    put32(10, 54);
    put32(14, 40);
    put32(18, width); put32(22, height);
    put16(26, 1); put16(28, 24);
    put32(34, dataSize);
    put32(38, 2835); put32(42, 2835);
    std::vector<unsigned char> rows((size_t)rowSize * height, 0);
    for (int y = 0; y < height; ++y) {
        const unsigned char* src = px.data() + (size_t)y * width * 3;
        unsigned char* dst = rows.data() + (size_t)y * rowSize;
        for (int x = 0; x < width; ++x) {           // BMP 为 BGR 顺序
            dst[x * 3 + 0] = src[x * 3 + 2];
            dst[x * 3 + 1] = src[x * 3 + 1];
            dst[x * 3 + 2] = src[x * 3 + 0];
        }
    }
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f.write((const char*)header, 54);
    f.write((const char*)rows.data(), rows.size());
    return (bool)f;
}

} // namespace Screenshot
