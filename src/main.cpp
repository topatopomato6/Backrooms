// main.cpp - 低恐后室（Backrooms）第一视角场景
// C++17 + OpenGL 3.3 Core + GLAD + GLFW + GLM
//
// 功能：
//   * 每次启动随机生成布局（坡道/平地/多条走廊/转角/分支），空间连通可走通
//   * 第一人称 WASD + 鼠标，带碰撞（不能穿墙、不会掉出地面/穿出天花板）
//   * 线性/指数雾，多个与荧光灯位置对应的按距离衰减点光源
//   * 标题栏与左上角 HUD 周期显示 FPS 与相机坐标，右上角俯视小地图
//   * 低恐氛围：灯管衰老闪烁、区域压暗、远处灯管熄灭、雾的呼吸、潮湿地面、水渍墙纸
//   * F12 截图；--tour 自动巡游截图
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <iostream>
#include <string>
#include <vector>
#include <cmath>
#include <algorithm>
#include <filesystem>
#include <chrono>
#include <cstdio>

#include "Shader.h"
#include "Camera.h"
#include "Level.h"
#include "ProceduralTextures.h"
#include "Minimap.h"
#include "HudText.h"
#include "Atmosphere.h"
#include "Screenshot.h"

namespace fs = std::filesystem;

static const float EYE_HEIGHT = 1.62f;
static const float PLAYER_RADIUS = 0.35f;
static const int NUM_LIGHTS = 8;

struct Config {
    uint32_t seed = 0;
    bool fixedSeed = false;
    bool tour = false;
    int width = 1280, height = 720;
    bool invertX = false;
    std::string shotDir = "screenshots";
    bool debugNoFog = false, debugNoCull = false, debugAmbient = false, debugWire = false, debugNoHud = false;
    std::string dumpTexDir;
};

// ------------------------------------------------------------------ 工具
static std::string resolvePath(const std::string& rel, const char* argv0) {
    std::vector<fs::path> cands;
    cands.push_back(fs::path(rel));
    std::error_code ec;
    fs::path exe = fs::absolute(fs::path(argv0), ec).parent_path();
    cands.push_back(exe / rel);
    cands.push_back(exe.parent_path() / rel);
    cands.push_back(exe.parent_path().parent_path() / rel);
    for (auto& p : cands) if (fs::exists(p)) return p.string();
    return rel;
}

static Config parseArgs(int argc, char** argv) {
    Config c;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() -> std::string { return (i + 1 < argc) ? argv[++i] : ""; };
        if (a == "--seed") { c.seed = (uint32_t)std::stoul(next()); c.fixedSeed = true; }
        else if (a == "--tour") c.tour = true;
        else if (a == "--shots") c.shotDir = next();
        else if (a == "--w") c.width = std::stoi(next());
        else if (a == "--h") c.height = std::stoi(next());
        else if (a == "--nofog") c.debugNoFog = true;
        else if (a == "--nocull") c.debugNoCull = true;
        else if (a == "--ambient") c.debugAmbient = true;
        else if (a == "--dumptex") c.dumpTexDir = next();
        else if (a == "--wire") c.debugWire = true;
        else if (a == "--nohud") c.debugNoHud = true;
        else if (a == "--invertx") c.invertX = true;
    }
    return c;
}

static std::string fmt(float v, int prec = 1) { char b[64]; snprintf(b, sizeof(b), "%.*f", prec, v); return b; }

// ------------------------------------------------------------------ 渲染器
struct Renderer {
    const Level* level = nullptr;
    Shader* scene = nullptr;
    Shader* flat = nullptr;
    GLuint vao = 0, vbo = 0, ebo = 0;
    GLuint texWall = 0, texCarpet = 0, texCeil = 0, texLamp = 0;
    Minimap minimap;
    HudText hud;
    Atmosphere atmos;
    int fogMode = 0;                 // 0 指数雾, 1 线性雾
    float fogDensityBase = 0.060f;
    bool debugNoFog = false, debugNoCull = false, debugAmbient = false, debugWire = false, debugNoHud = false;
    bool showHelp = false;
    float lightPos[8][3], lightColor[8][3];
    int lightCount = 0;

    void init(const Level& lvl, Shader& sceneSh, Shader& flatSh, uint32_t seed) {
        level = &lvl; scene = &sceneSh; flat = &flatSh;
        glGenVertexArrays(1, &vao);
        glGenBuffers(1, &vbo);
        glGenBuffers(1, &ebo);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, lvl.vertices.size() * sizeof(Level::Vertex), lvl.vertices.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, lvl.indices.size() * sizeof(uint32_t), lvl.indices.data(), GL_STATIC_DRAW);
        GLsizei stride = sizeof(Level::Vertex);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (void*)0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (void*)(3 * sizeof(float)));
        glEnableVertexAttribArray(2); glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, (void*)(6 * sizeof(float)));
        glEnableVertexAttribArray(3); glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, stride, (void*)(8 * sizeof(float)));
        glEnableVertexAttribArray(4); glVertexAttribPointer(4, 2, GL_FLOAT, GL_FALSE, stride, (void*)(11 * sizeof(float)));
        glBindVertexArray(0);

        texWall = TexGen::upload(TexGen::wallpaper(seed));
        texCarpet = TexGen::upload(TexGen::carpet(seed + 1));
        texCeil = TexGen::upload(TexGen::ceilingTiles(seed + 2));
        texLamp = TexGen::upload(TexGen::lampPanel(seed + 3), false);
        if (!dumpTexDir.empty()) {
            auto dump = [](const std::string& path, const TexGen::Image& img) {
                FILE* f = nullptr; fopen_s(&f, path.c_str(), "wb"); if (!f) return;
                fprintf(f, "P6\n%d %d\n255\n", img.w, img.h); fwrite(img.px.data(), 1, img.px.size(), f); fclose(f);
            };
            dump(dumpTexDir + "/wallpaper.ppm", TexGen::wallpaper(seed));
            dump(dumpTexDir + "/carpet.ppm", TexGen::carpet(seed + 1));
            dump(dumpTexDir + "/ceiling.ppm", TexGen::ceilingTiles(seed + 2));
            dump(dumpTexDir + "/lamp.ppm", TexGen::lampPanel(seed + 3));
            std::cout << "textures dumped to " << dumpTexDir << std::endl;
        }

        minimap.init(lvl);
        hud.init();
        atmos.init(lvl, seed);
    }

    void drawRange(const Level::Range& r, GLuint tex, float isWall, float emissive, float su, float sv) {
        if (r.count == 0) return;
        glBindTexture(GL_TEXTURE_2D, tex);
        scene->setFloat("uIsWall", isWall);
        scene->setFloat("uEmissive", emissive);
        scene->setVec2("uUVScale", su, sv);
        glDrawElements(GL_TRIANGLES, (GLsizei)r.count, GL_UNSIGNED_INT, (void*)(r.offset * sizeof(uint32_t)));
    }

    void render(Camera& cam, float sceneTime, int winW, int winH, bool forceBrownout) {
        glm::mat4 projection = glm::perspective(glm::radians(cam.Zoom), (float)winW / (float)winH, 0.05f, 120.f);
        glm::mat4 view = cam.GetViewMatrix();

        atmos.update(sceneTime, cam.Position, cam.Front, forceBrownout);
        const auto& bright = atmos.brightness();

        // 选取离相机最近的 8 盏灯作为着色器光源
        std::vector<std::pair<float, int>> near;
        for (size_t k = 0; k < level->lamps.size(); ++k) {
            const Lamp& L = level->lamps[k];
            glm::vec3 lp(L.c.x, L.floorY + Level::HEIGHT - 0.3f, L.c.y);
            float d = glm::length(lp - cam.Position);
            if (bright[k] < 0.02f) continue;
            near.push_back({ d, (int)k });
        }
        std::partial_sort(near.begin(), near.begin() + std::min<size_t>(NUM_LIGHTS, near.size()), near.end());
        lightCount = (int)std::min<size_t>(NUM_LIGHTS, near.size());
        glm::vec3 baseColor(1.0f, 0.92f, 0.68f);
        float intensity = 2.0f;
        for (int i = 0; i < lightCount; ++i) {
            const Lamp& L = level->lamps[near[i].second];
            glm::vec3 lp(L.c.x, L.floorY + Level::HEIGHT - 0.3f, L.c.y);
            lightPos[i][0] = lp.x; lightPos[i][1] = lp.y; lightPos[i][2] = lp.z;
            glm::vec3 c = baseColor * intensity * bright[near[i].second];
            lightColor[i][0] = c.x; lightColor[i][1] = c.y; lightColor[i][2] = c.z;
        }

        glClearColor(0.02f, 0.02f, 0.02f, 1.f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        if (debugNoCull) glDisable(GL_CULL_FACE); else { glEnable(GL_CULL_FACE); glCullFace(GL_BACK); }
        glFrontFace(GL_CCW);
        glDisable(GL_BLEND);

        scene->use();
        scene->setMat4("uProjection", projection);
        scene->setMat4("uView", view);
        scene->setVec3("uCamPos", cam.Position);
        scene->setInt("uLightCount", lightCount);
        for (int i = 0; i < NUM_LIGHTS; ++i) {
            std::string p = "uLightPos[" + std::to_string(i) + "]";
            std::string c = "uLightColor[" + std::to_string(i) + "]";
            scene->setVec3(p, lightPos[i][0], lightPos[i][1], lightPos[i][2]);
            scene->setVec3(c, lightColor[i][0], lightColor[i][1], lightColor[i][2]);
        }
        scene->setVec3("uAmbient", debugAmbient ? 1.f : 0.045f, debugAmbient ? 1.f : 0.045f, debugAmbient ? 1.f : 0.040f);
        scene->setVec3("uFogColor", 0.085f, 0.080f, 0.060f);
        scene->setFloat("uFogDensity", debugNoFog ? 0.f : atmos.fogDensity(fogDensityBase, sceneTime));
        scene->setFloat("uFogStart", 6.f);
        scene->setFloat("uFogEnd", debugNoFog ? 1000.f : 36.f);
        scene->setInt("uFogMode", fogMode);
        scene->setInt("uTex", 0);

        glDepthFunc(debugWire ? GL_ALWAYS : GL_LESS);
        if (debugWire) glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
        glBindVertexArray(vao);
        glActiveTexture(GL_TEXTURE0);
        drawRange(level->wallRange, texWall, 1.f, 0.f, 1.f / 2.6f, 1.f / 3.0f);
        drawRange(level->floorRange, texCarpet, 0.f, 0.f, 0.5f, 0.5f);
        drawRange(level->ceilRange, texCeil, 0.f, 0.f, 0.5f, 0.5f);
        drawRange(level->housingRange, texCeil, 0.f, 0.f, 1.f, 1.f);
        for (size_t k = 0; k < level->lamps.size(); ++k) {
            if (level->panelRanges[k].count == 0) continue;
            float e = (level->lamps[k].type == 2) ? 0.05f : 3.5f * bright[k];
            drawRange(level->panelRanges[k], texLamp, 0.f, e, 1.f, 1.f);
        }
        glBindVertexArray(0);
        if (debugWire) glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        glDepthFunc(GL_LESS);

        // ---- 叠加层：小地图与 HUD ----
        if (debugNoHud) return;
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        minimap.draw(*flat, cam.Position, cam.Yaw, winW, winH, bright);
        const float s = 3.5f, x0 = 18.f, lh = 5.f * 3.5f + 8.f;
        hud.draw(*flat, "FPS " + fmt(fpsValue, 0), x0, 14.f, s, 0.85f, 0.95f, 0.75f, 1.f, winW, winH);
        hud.draw(*flat, "CAM X " + fmt(cam.Position.x) + " Y " + fmt(cam.Position.y) + " Z " + fmt(cam.Position.z), x0, 14.f + lh, s, 0.85f, 0.95f, 0.75f, 1.f, winW, winH);
        hud.draw(*flat, "SEED " + std::to_string(level->seed) + "  EDGES " + std::to_string(level->edges.size()) + "  LAMPS " + std::to_string(level->lamps.size()), x0, 14.f + 2 * lh, 2.6f, 0.65f, 0.70f, 0.55f, 0.9f, winW, winH);
        if (showHelp) {
            float y = 14.f + 3 * lh + 8.f;
            const char* lines[] = { "WASD MOVE   SHIFT RUN   MOUSE LOOK", "F FOG MODE   M MAP   I INVERT X   H HELP   ESC QUIT", "F12 SCREENSHOT" };
            for (auto l : lines) { hud.draw(*flat, l, x0, y, s * 0.8f, 0.9f, 0.85f, 0.6f, 0.95f, winW, winH); y += 5.f * s * 0.8f + 6.f; }
        }
        hud.draw(*flat, "H HELP", (float)winW - 18.f - HudText::textWidth("H HELP", 2.f), (float)winH - 18.f - 10.f, 2.f, 0.6f, 0.6f, 0.5f, 0.7f, winW, winH);
        glDisable(GL_BLEND);
    }
    float fpsValue = 0.f;
    std::string dumpTexDir;
};

// ------------------------------------------------------------------ 输入与移动
static bool g_keys[512] = { false };
static bool g_invertX = false;   // 鼠标左右反向（陀螺仪映射等特殊输入设备用）
static double g_lastX = 0, g_lastY = 0;
static bool g_firstMouse = true;
static bool g_f12Pressed = false, g_fPressed = false, g_mPressed = false, g_hPressed = false;
static Camera* g_cam = nullptr;
static Renderer* g_renderer = nullptr;
static int g_winW = 1280, g_winH = 720;
static std::string g_shotDir = "screenshots";
static std::vector<std::string> g_messages;

static void keyCallback(GLFWwindow* w, int key, int scancode, int action, int mods) {
    if (key >= 0 && key < 512) {
        if (action == GLFW_PRESS) g_keys[key] = true;
        if (action == GLFW_RELEASE) g_keys[key] = false;
    }
    if (action != GLFW_PRESS) return;
    if (key == GLFW_KEY_ESCAPE) glfwSetWindowShouldClose(w, true);
    if (key == GLFW_KEY_F && g_renderer) { g_renderer->fogMode = 1 - g_renderer->fogMode; }
    if (key == GLFW_KEY_M && g_renderer) { g_renderer->minimap.visible = !g_renderer->minimap.visible; }
    if (key == GLFW_KEY_H && g_renderer) { g_renderer->showHelp = !g_renderer->showHelp; }
    if (key == GLFW_KEY_I && g_cam) { g_invertX = !g_invertX; std::cout << "mouse X " << (g_invertX ? "inverted" : "normal") << std::endl; }
    if (key == GLFW_KEY_F12 && g_cam && g_renderer) {
        glfwGetFramebufferSize(w, &g_winW, &g_winH);
        Screenshot::ensureDirectory(g_shotDir);
        std::string path = g_shotDir + "/shot_" + Screenshot::timestamp() + ".bmp";
        if (Screenshot::capture(path, g_winW, g_winH)) std::cout << "screenshot saved: " << path << std::endl;
    }
}

static void cursorPosCallback(GLFWwindow* w, double x, double y) {
    if (g_firstMouse) { g_lastX = x; g_lastY = y; g_firstMouse = false; }
    float dx = (float)(x - g_lastX), dy = (float)(y - g_lastY);
    g_lastX = x; g_lastY = y;
    // 垂直方向取负：鼠标上推 = 抬头（LearnOpenGL 标准约定）；水平可用 I 键翻转
    if (g_cam && glfwGetInputMode(w, GLFW_CURSOR) == GLFW_CURSOR_DISABLED)
        g_cam->ProcessMouseMovement(g_invertX ? -dx : dx, -dy);
}

static void scrollCallback(GLFWwindow* w, double x, double y) { (void)w; (void)x; (void)y; }

static void moveWithCollision(const Level& level, Camera& cam, float dt, bool shift) {
    float speed = shift ? 4.3f : 2.6f;
    glm::vec3 wish(0.f);
    if (g_keys[GLFW_KEY_W]) wish += cam.Front;
    if (g_keys[GLFW_KEY_S]) wish -= cam.Front;
    if (g_keys[GLFW_KEY_D]) wish += cam.Right;
    if (g_keys[GLFW_KEY_A]) wish -= cam.Right;
    wish.y = 0.f;
    bool moving = glm::length(wish) > 1e-5f;
    if (moving) {
        wish = glm::normalize(wish) * speed * dt;
        glm::vec2 p(cam.Position.x, cam.Position.z), q = p + glm::vec2(wish.x, wish.z);
        if (level.circleWalkable(q.x, q.y, PLAYER_RADIUS)) p = q;
        else {
            glm::vec2 qx = p + glm::vec2(wish.x, 0.f);
            if (level.circleWalkable(qx.x, qx.y, PLAYER_RADIUS)) p = qx;
            glm::vec2 qz = p + glm::vec2(0.f, wish.z);
            if (level.circleWalkable(qz.x, qz.y, PLAYER_RADIUS)) p = qz;
        }
        cam.Position.x = p.x; cam.Position.z = p.y;
    }
    // 贴地行走：眼睛始终在地面以上 EYE_HEIGHT（上下坡平滑跟随）
    float targetY = level.floorAt(cam.Position.x, cam.Position.z) + EYE_HEIGHT;
    cam.Position.y += (targetY - cam.Position.y) * std::min(1.f, dt * 10.f);
}

// ------------------------------------------------------------------ 巡游截图
static int runTour(Level& level, Renderer& R, const Config& cfg) {
    auto vps = level.tourViewPoints();
    Screenshot::ensureDirectory(cfg.shotDir);
    float t = 0.f;
    for (auto& vp : vps) {
        Camera cam(vp.pos, glm::vec3(0, 1, 0), vp.yaw, vp.pitch);
        bool forceBrown = (vp.flags & 1) != 0;
        // 让闪烁灯处于闪烁窗口内
        if (vp.name.rfind("07", 0) == 0) {
            for (auto& L : level.lamps) if (L.type == 1) {
                float target = 0.55f - L.phase;
                float k = std::ceil((t - target) / L.sputterPeriod);
                t = target + k * L.sputterPeriod;
                break;
            }
        }
        // 模拟 1.6s 使氛围状态（压暗、闪烁、雾呼吸）稳定下来，并统计真实呈现帧率（含垂直同步）
        GLFWwindow* win = glfwGetCurrentContext();
        double t0 = glfwGetTime();
        for (int f = 0; f < 31; ++f) {
            t += 0.05f;
            R.render(cam, t, g_winW, g_winH, forceBrown);
            glfwSwapBuffers(win);
            glfwPollEvents();
        }
        R.fpsValue = (float)(31.0 / std::max(1e-3, glfwGetTime() - t0));
        t += 0.05f;
        R.render(cam, t, g_winW, g_winH, forceBrown);
        std::string path = cfg.shotDir + "/" + vp.name + ".bmp";
        if (Screenshot::capture(path, g_winW, g_winH)) std::cout << "tour shot: " << path << std::endl;
        else std::cout << "tour shot FAILED: " << path << std::endl;
    }
    return 0;
}

// ------------------------------------------------------------------ main
int main(int argc, char** argv) {
    Config cfg = parseArgs(argc, argv);
    g_shotDir = cfg.shotDir;

    if (!glfwInit()) { std::cerr << "glfwInit failed" << std::endl; return -1; }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_SAMPLES, 4);
    GLFWwindow* window = glfwCreateWindow(cfg.width, cfg.height, "Backrooms", NULL, NULL);
    if (!window) { std::cerr << "Failed to create GLFW window" << std::endl; glfwTerminate(); return -1; }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) { std::cerr << "Failed to initialize GLAD" << std::endl; return -1; }
    glfwGetFramebufferSize(window, &g_winW, &g_winH);
    std::cout << "OpenGL " << glGetString(GL_VERSION) << " | " << glGetString(GL_RENDERER) << std::endl;

    // ---------------- 关卡 ----------------
    uint32_t seed = cfg.fixedSeed ? cfg.seed : (uint32_t)std::chrono::system_clock::now().time_since_epoch().count();
    Level level;
    level.generate(seed);
    std::cout << "seed=" << level.seed << " nodes=" << level.nodes.size() << " edges=" << level.edges.size()
        << " slopes(up/down)=" << level.countSlopes(1) << "/" << level.countSlopes(-1)
        << " turns=" << level.countTurns() << " branches=" << level.branches.size()
        << " rooms=" << level.rooms.size() << " lamps=" << level.lamps.size()
        << " verts=" << level.vertices.size() << " tris=" << level.indices.size() / 3 << std::endl;
    std::cout << "ranges: floor=" << level.floorRange.count << " ceil=" << level.ceilRange.count << " wall=" << level.wallRange.count
        << " housing=" << level.housingRange.count << " panel=" << level.panelRanges[0].count << " first-floor-offset=" << level.floorRange.offset << std::endl;
    { float f00 = level.floorAt(0, 0); std::cout << "floorAt(0,0)=" << f00 << " walkable(0,0)=" << level.walkable(0, 0) << " bounds=[" << level.boundsMin.x << "," << level.boundsMin.y << "]-[" << level.boundsMax.x << "," << level.boundsMax.y << "]" << std::endl; }

    // ---------------- 着色器（独立的 .vert/.frag 文件，运行时从磁盘读取） ----------------
    std::string sv = resolvePath("shaders/scene.vert", argv[0]), sf = resolvePath("shaders/scene.frag", argv[0]);
    std::string mv = resolvePath("shaders/flat2d.vert", argv[0]), mf = resolvePath("shaders/flat2d.frag", argv[0]);
    Shader sceneShader(sv.c_str(), sf.c_str());
    Shader flatShader(mv.c_str(), mf.c_str());

    Renderer R;
    R.debugNoFog = cfg.debugNoFog; R.debugNoCull = cfg.debugNoCull; R.debugAmbient = cfg.debugAmbient; R.dumpTexDir = cfg.dumpTexDir; R.debugWire = cfg.debugWire; R.debugNoHud = cfg.debugNoHud;
    R.init(level, sceneShader, flatShader, level.seed);

    Camera camera(level.spawnPosition() + glm::vec3(0, EYE_HEIGHT, 0), glm::vec3(0, 1, 0), level.spawnYaw(), 0.f);
    camera.MovementSpeed = 2.6f;
    g_cam = &camera; g_renderer = &R;

    if (cfg.tour) {
        // 巡游截图模式：不捕获鼠标，依次在各观察点渲染并截图
        runTour(level, R, cfg);
        glfwDestroyWindow(window);
        glfwTerminate();
        return 0;
    }

    glfwSetKeyCallback(window, keyCallback);
    glfwSetCursorPosCallback(window, cursorPosCallback);
    glfwSetScrollCallback(window, scrollCallback);
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    g_invertX = cfg.invertX;
    R.showHelp = true;

    double last = glfwGetTime();
    double fpsTimer = last, titleTimer = last;
    int frames = 0;
    float sceneTime = 0.f;
    while (!glfwWindowShouldClose(window)) {
        double now = glfwGetTime();
        float dt = (float)std::min(0.1, now - last);
        last = now;
        sceneTime += dt;
        glfwGetFramebufferSize(window, &g_winW, &g_winH);
        glViewport(0, 0, g_winW, g_winH);

        moveWithCollision(level, camera, dt, g_keys[GLFW_KEY_LEFT_SHIFT] || g_keys[GLFW_KEY_RIGHT_SHIFT]);
        R.render(camera, sceneTime, g_winW, g_winH, false);

        // FPS 统计
        ++frames;
        if (now - fpsTimer >= 0.5) { R.fpsValue = (float)(frames / (now - fpsTimer)); frames = 0; fpsTimer = now; }
        // 标题栏周期刷新：FPS 与相机坐标
        if (now - titleTimer >= 0.25) {
            char title[256];
            snprintf(title, sizeof(title), "Backrooms | FPS: %.1f | Camera: (%.2f, %.2f, %.2f) | Seed: %u%s",
                R.fpsValue, camera.Position.x, camera.Position.y, camera.Position.z, level.seed,
                R.fogMode ? " | Linear fog" : " | Exp fog");
            glfwSetWindowTitle(window, title);
            titleTimer = now;
        }
        glfwSwapBuffers(window);
        glfwPollEvents();
    }
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
