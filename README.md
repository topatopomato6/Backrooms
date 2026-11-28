# 低恐后室（Backrooms）——计算机图形图像处理上机作业

第一视角的低恐后室场景：每次启动随机生成连通的走廊布局（坡道 / 平地 / 转角 / 分支），
全部几何与纹理在运行时由代码生成，无任何外部图片 / 模型 / 音频资源。

## 技术栈

- C++17 + OpenGL 3.3 Core（GLAD 加载）+ GLFW 3.4（窗口与输入）+ GLM 0.9.8.5（矩阵数学）
- 未使用任何游戏引擎、渲染框架或模型/场景加载库（不使用 assimp）
- 着色器为独立的 `shaders/*.vert` / `shaders/*.frag` 文件，程序运行时从磁盘读取并编译

## 目录结构

```
Backrooms/
├─ CMakeLists.txt          # CMake 工程（含 GLFW 子目录构建）
├─ build.bat               # 一键构建脚本（VS2022 命令行）
├─ src/
│  ├─ main.cpp             # 主循环、输入、碰撞移动、光照选择、HUD 与标题栏
│  ├─ Level.h/.cpp         # 随机关卡生成、几何网格构建、碰撞与地面采样、巡游观察点
│  ├─ ProceduralTextures.h/.cpp  # 墙纸/地毯/吊顶/灯管发光面（值噪声 + fbm 程序化生成）
│  ├─ Atmosphere.h/.cpp    # 低恐氛围：灯管衰老闪烁、区域压暗、远处灯熄灭、雾的呼吸
│  ├─ Minimap.h/.cpp       # 右上角俯视小地图
│  ├─ HudText.h/.cpp       # 内置 3x5 像素字体的 HUD 文字（无外部字体文件）
│  ├─ Screenshot.h/.cpp    # F12 截图（BMP，直接读帧缓冲）
│  ├─ Shader.h             # 课程提供的着色器加载头文件
│  └─ Camera.h             # 课程提供的相机头文件（仅修复末行 #endif 笔误）
├─ shaders/
│  ├─ scene.vert/frag      # 场景：多点光源按距离衰减 + 线性/指数雾 + 踢脚线 + 潮湿高光
│  └─ flat2d.vert/frag     # 小地图 / HUD 的 2D 着色器
├─ third_party/            # glfw-3.4、glm-0.9.8.5、glad（GL 3.3 Core）
└─ docs/
   ├─ 项目说明文档.docx     # 设计说明 + 场景截图 + 约束对照
   └─ screenshots/          # 场景截图（不同区域与光照条件）
```

## 构建与运行

### 方式一：CMake 命令行（推荐）

需要 VS2022（含"使用 C++ 的桌面开发"）与 CMake ≥ 3.16。

```bat
build.bat
:: 或手动：
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

运行：`build\bin\Backrooms.exe`（也可在 VS 中直接打开 build\Backrooms.sln）。

### 方式二：VS2022 手动配置（与课程《环境搭建》一致）

1. 用 CMake GUI 配置 glfw-3.4（源码目录 + build 目录，生成 VS2022 工程），构建后取 `glfw3.lib`；
2. 任一路径建 `OpenGL/libs` 与 `OpenGL/include`，放入 `glfw3.lib`、GLFW 头文件、glad 的 `glad/` 与 `KHR/`；
3. 新建空项目，在 VC++ 目录中加入 include / libs，链接器附加依赖 `glfw3.lib; Opengl32.lib`；
4. 把 `third_party/glad/src/glad.c` 加入源文件，加入 `src/` 下的全部 .cpp/.h，
   并把 `third_party/glm` 加入包含目录；
5. 把 `shaders/` 目录复制到可执行文件同级目录（或工程工作目录），运行即可。

## 操作

| 按键 | 功能 |
|---|---|
| W / A / S / D | 移动（第一人称） |
| 鼠标 | 视角（鼠标上推 = 抬头） |
| I | 翻转鼠标左右方向（陀螺仪映射等特殊输入设备若左右反了按此键） |
| Shift | 加速跑 |
| F | 切换 指数雾 / 线性雾 |
| M | 显示 / 隐藏小地图 |
| H | 显示 / 隐藏操作帮助 |
| F12 | 保存截图到 `screenshots/` |
| Esc | 退出 |

## 命令行参数

- `--seed N`：用固定种子生成布局（可复现）
- `--tour`：自动巡游截图模式（遍历各观察点保存 BMP，用于文档配图）
- `--shots DIR`：巡游截图输出目录
- `--w N --h N`：窗口大小
- `--invertx`：启动时即翻转鼠标左右方向（游戏中按 I 可随时切换）

## 硬性约束对照

| 上机说明要求 | 实现情况 |
|---|---|
| C++ 版 OpenGL，禁用引擎/框架/加载库 | 仅 GLFW+GLAD+GLM，几何全部代码生成 |
| 独立 .vert/.frag，运行时从磁盘读取 | `shaders/` 目录，`Shader.h` 加载文件 |
| 几何全部由代码生成的顶点数据构成 | 节点图 → 矩形并集 → 网格（`Level.cpp`） |
| 纹理运行时算法生成（禁外部图片） | 值噪声/fbm 生成墙纸、地毯、吊顶、灯管（`ProceduralTextures.cpp`） |
| 随机布局：坡道、平地、≥6 走廊、转角、≥1 分支、连通 | 主路径 9–12 条边 + 1–2 分支，含上下坡与平地，节点图天然连通，生成后校验 |
| 第一人称 WASD | `Camera.h` + `main.cpp` 移动与碰撞 |
| 碰撞/边界约束（不穿墙、不掉落、不穿模） | 玩家圆（半径 0.35m）对可走区域采样 + 轴分离滑动，贴地行走 |
| 雾（线性或指数） | 片元着色器实现两种，F 键切换 |
| ≥2 个与荧光灯对应、按距离衰减的光源 | 每根灯管一个点光源（衰减 1/(1+c1d+c2d²)），实时选最近 8 盏 |
| 标题栏显示 FPS 与相机坐标、周期刷新 | 每 0.25s 刷新标题栏；左上角 HUD 同步显示 |
| 右上角俯视小地图 | `Minimap`（可行走区域 + 灯管亮度 + 玩家朝向） |
| 禁止强闪/血腥/违禁内容 | 所有氛围事件只做"变暗/熄灭"，无全屏强闪、无血腥元素 |
