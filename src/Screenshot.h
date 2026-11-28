// Screenshot.h - 运行时截图：读取帧缓冲并写出 24 位 BMP（不依赖任何图像库）
#pragma once
#include <string>

namespace Screenshot {
    // 读取当前默认帧缓冲（需在交换缓冲前调用）并保存为 BMP，返回是否成功
    bool capture(const std::string& path, int width, int height);
    std::string timestamp();               // YYYYMMDD_HHMMSS
    bool ensureDirectory(const std::string& dir);
}
