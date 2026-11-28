// Level.h - 随机后室布局生成、几何构建、碰撞与地面采样
//
// 布局模型：
//   * 节点(Node)位于 8m x 8m 的整数网格上，每个节点有一个地面高度 y。
//   * 走廊(Edge)连接相邻节点，宽 3m，地面沿走廊方向在两个节点高度之间线性过渡（坡道），
//     节点附近 w/2 范围内保持水平，保证走廊与节点方形区域的无缝拼接。
//   * 节点处是一个 w x w 的方形区域（转角/T 字分支/十字），地面水平。
//   * 少量节点被扩展为 8m x 8m 的"房间"(Room)。
// 所有区域都是轴对齐矩形，并用坐标压缩得到一张网格，用于：
//   * walkable(x,z) 判断某点是否可站立（碰撞）
//   * floorAt(x,z) 采样地面高度（上下坡）
//   * 生成地面/天花板/墙体的三角形网格（墙 = 内外网格的交界）
#pragma once
#include <glm/glm.hpp>
#include <vector>
#include <string>
#include <cstdint>
#include <unordered_map>

struct Rng;

struct Rect {
    float x0, x1, z0, z1;   // 世界坐标范围
    int kind;               // 0 = 水平, 1 = 沿 X 坡道, 2 = 沿 Z 坡道
    float h;                // kind==0 时的地面高度
    float a, b, ha, hb;     // 坡道：沿轴从 a(高度 ha) 到 b(高度 hb)，a<b
    int node, edge, room;   // 所属节点/走廊/房间索引（-1 表示无）

    float floorAt(float x, float z) const {
        if (kind == 0) return h;
        float s = (kind == 1) ? x : z;
        if (s <= a) return ha;
        if (s >= b) return hb;
        return ha + (hb - ha) * (s - a) / (b - a);
    }
    bool contains(float x, float z) const { return x >= x0 && x <= x1 && z >= z0 && z <= z1; }
};

struct Node {
    int gx, gz;             // 网格坐标
    float y;                // 地面高度
    std::vector<int> edges;
    int room = -1;
    bool deadEnd = false;
    glm::vec2 center() const { return glm::vec2(gx * 8.0f, gz * 8.0f); }
};

struct Edge {
    int a, b;               // 节点索引
    int axis;               // 0 = 沿 X, 1 = 沿 Z
};

struct Lamp {
    glm::vec2 c;            // 中心 (x,z)
    float floorY;           // 该处地面高度
    float yawDeg;           // 灯管朝向（0 沿 X，90 沿 Z）
    int type;               // 0 正常, 1 衰老闪烁, 2 损坏（熄灭）
    float phase;            // 随机相位
    float sputterPeriod;    // 闪烁周期（秒）
    int node, edge;         // 位置来源
    float brightness = 1.0f;// 当前亮度（由 Atmosphere 更新）
};

class Level {
public:
    static constexpr float GRID = 8.0f;     // 节点间距
    static constexpr float WIDTH = 3.0f;    // 走廊宽度
    static constexpr float HEIGHT = 3.0f;   // 层高
    static constexpr float STEP = 1.0f;     // 每条坡道的高度变化（约 11°）
    static constexpr float ROOM_HALF = 4.0f;// 房间半宽

    // 顶点：pos(3) normal(3) uv(2) tint(3) aux(2: wet, lampIndex+1)
    struct Vertex {
        float pos[3], nrm[3], uv[2], tint[3], aux[2];
    };
    struct Range { size_t offset = 0, count = 0; };

    std::vector<Rect> rects;
    std::vector<Node> nodes;
    std::vector<Edge> edges;
    std::vector<Lamp> lamps;
    std::vector<int> rooms;                 // 房间所在节点索引
    struct Branch { int node; int edge; };  // 分支起点节点与分支第一条边
    std::vector<Branch> branches;

    std::vector<float> xs, zs;              // 坐标压缩后的网格线
    std::vector<int> cellRect;              // 每个网格单元对应的矩形索引（-1 = 外部）
    int nx = 0, nz = 0;
    glm::vec2 boundsMin, boundsMax;

    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    Range floorRange, ceilRange, wallRange, housingRange;
    std::vector<Range> panelRanges;          // 每根灯管的发光面索引范围（逐灯控制亮度）

    uint32_t seed = 0;
    int spawnNode = 0;

    void generate(uint32_t seed);
    void buildMesh();

    // 查询
    int cellIndexAt(float x, float z, int& i, int& j) const;   // 返回矩形索引或 -1
    bool walkable(float x, float z) const { int i, j; return cellIndexAt(x, z, i, j) >= 0; }
    float floorAt(float x, float z) const;
    bool circleWalkable(float x, float z, float r) const;
    glm::vec3 spawnPosition() const;
    float spawnYaw() const;
    glm::vec3 nodePosition(int n) const { glm::vec2 c = nodes[n].center(); return glm::vec3(c.x, nodes[n].y, c.y); }

    // 巡游截图用的观察点
    struct ViewPoint { std::string name; glm::vec3 pos; float yaw, pitch; float timeOffset; int flags = 0; };
    std::vector<ViewPoint> tourViewPoints() const;

    // 统计（用于说明文档 / 日志）
    int countSlopes(int sign) const;
    int countTurns() const;
    bool hasBranch() const { return !branches.empty(); }

private:
    int addNode(int gx, int gz, float y);
    int addEdge(int a, int b);
    bool tryGenerate(Rng& rng, std::unordered_map<int, int>& nodeAt);
    void addNodeSquare(int n);
    void addEdgeRect(int e);
    void buildGrid();
    void addQuad(const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& p2, const glm::vec3& p3,
                 const glm::vec3& n, const glm::vec2& uv0, const glm::vec2& uv1, const glm::vec2& uv2, const glm::vec2& uv3,
                 const glm::vec3& tint, float wet, int lampIdx, std::vector<uint32_t>& idxOut);
    void addLampGeometry(const Lamp& L, int lampIdx, std::vector<uint32_t>& idxHousing, std::vector<uint32_t>& idxPanel);
    unsigned int hash2(int x, int y) const;
};
