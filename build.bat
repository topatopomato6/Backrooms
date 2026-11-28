@echo off
rem 一键构建脚本：需要 VS2022（含 C++ 桌面开发）与 CMake
cd /d "%~dp0"
where cmake >nul 2>nul || (echo [ERROR] 未找到 cmake，请先安装 CMake 3.16+ & pause & exit /b 1)
if not exist build\CMakeCache.txt (
    cmake -S . -B build -G "Visual Studio 17 2022" -A x64 || (echo [ERROR] CMake 配置失败 & pause & exit /b 1)
)
cmake --build build --config Release || (echo [ERROR] 编译失败 & pause & exit /b 1)
echo.
echo 构建完成: build\bin\Backrooms.exe
set /p run="现在运行吗? [Y/N] "
if /i "%run%"=="Y" start "" "build\bin\Backrooms.exe"
