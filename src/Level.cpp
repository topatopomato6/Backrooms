// Level.cpp - 随机后室布局生成、几何构建、碰撞与地面采样
#include "Level.h"
#include <random>
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <cstdio>

using namespace glm;

static const int DIRS[4][2] = { {1,0},{0,1},{-1,0},{0,-1} };

struct Rng {
    std::mt19937 m;
    explicit Rng(uint32_t s) : m(s) {}
    int Int(int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(m); }
    float Float(float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(m); }
    bool Chance(float p) { return std::uniform_real_distribution<float>(0.f, 1.f)(m) < p; }
};

static int gridKey(int gx, int gz) { return (gx + 512) * 4096 + (gz + 512); }

unsigned int Level::hash2(int x, int y) const {
    unsigned int h = seed ^ (unsigned)x * 374761393u ^ (unsigned)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

int Level::addNode(int gx, int gz, float y) {
    Node n; n.gx = gx; n.gz = gz; n.y = y;
    nodes.push_back(n);
    return (int)nodes.size() - 1;
}

int Level::addEdge(int a, int b) {
    Edge e; e.a = a; e.b = b;
    e.axis = (nodes[a].gx != nodes[b].gx) ? 0 : 1;
    edges.push_back(e);
    int idx = (int)edges.size() - 1;
    nodes[a].edges.push_back(idx);
    nodes[b].edges.push_back(idx);
    return idx;
}

void Level::addNodeSquare(int n) {
    Rect r;
    vec2 c = nodes[n].center();
    r.x0 = c.x - WIDTH / 2; r.x1 = c.x + WIDTH / 2;
    r.z0 = c.y - WIDTH / 2; r.z1 = c.y + WIDTH / 2;
    r.kind = 0; r.h = nodes[n].y; r.a = r.b = 0; r.ha = r.hb = 0;
    r.node = n; r.edge = -1; r.room = -1;
    rects.push_back(r);
}

void Level::addEdgeRect(int e) {
    const Node& A = nodes[edges[e].a];
    const Node& B = nodes[edges[e].b];
    vec2 ca = A.center(), cb = B.center();
    Rect r;
    r.edge = e; r.node = -1; r.room = -1;
    if (edges[e].axis == 0) {
        // 沿 X
        bool aFirst = ca.x < cb.x;
        r.x0 = std::min(ca.x, cb.x) - WIDTH / 2; r.x1 = std::max(ca.x, cb.x) + WIDTH / 2;
        r.z0 = ca.y - WIDTH / 2; r.z1 = ca.y + WIDTH / 2;
        r.kind = 1;
        r.a = aFirst ? ca.x : cb.x; r.b = aFirst ? cb.x : ca.x;
        r.ha = aFirst ? A.y : B.y; r.hb = aFirst ? B.y : A.y;
    } else {
        bool aFirst = ca.y < cb.y;
        r.z0 = std::min(ca.y, cb.y) - WIDTH / 2; r.z1 = std::max(ca.y, cb.y) + WIDTH / 2;
        r.x0 = ca.x - WIDTH / 2; r.x1 = ca.x + WIDTH / 2;
        r.kind = 2;
        r.a = aFirst ? ca.y : cb.y; r.b = aFirst ? cb.y : ca.y;
        r.ha = aFirst ? A.y : B.y; r.hb = aFirst ? B.y : A.y;
    }
    r.h = 0;
    rects.push_back(r);
}

// 选择下一步的高度变化
static float pickDy(Rng& rng, float y, float lastDy) {
    float lo = -3.0f, hi = 3.0f;
    bool canUp = y + Level::STEP <= hi && lastDy <= 0.f;
    bool canDown = y - Level::STEP >= lo && lastDy >= 0.f;
    float r = rng.Float(0.f, 1.f);
    if (canUp && canDown) {
        if (r < 0.36f) return Level::STEP;
        if (r < 0.72f) return -Level::STEP;
        return 0.f;
    }
    if (canUp) { return r < 0.55f ? Level::STEP : 0.f; }
    if (canDown) { return r < 0.55f ? -Level::STEP : 0.f; }
    return 0.f;
}

bool Level::tryGenerate(Rng& rng, std::unordered_map<int,int>& nodeAt) {
    // ---------- 主路径 ----------
    int gx = 0, gz = 0; float y = 0.f;
    int cur = addNode(0, 0, 0.f);
    nodeAt[gridKey(0, 0)] = cur;
    int dir = rng.Int(0, 3);
    float lastDy = 0.f;
    int mainLen = rng.Int(9, 12);
    // 预先选定 1~2 个“房间位置”：进入/离开该节点的高度变化强制为 0（平地），以便扩展为房间
    int roomSpotA = rng.Int(2, mainLen - 3);
    int roomSpotB = roomSpotA + rng.Int(3, std::max(4, mainLen - 1 - roomSpotA));
    bool twoRooms = roomSpotB < mainLen - 1;
    auto isRoomStep = [&](int step) {
        if (step == roomSpotA || step == roomSpotA - 1) return true;
        if (twoRooms && (step == roomSpotB || step == roomSpotB - 1)) return true;
        return false;
    };
    std::vector<int> mainNodes; mainNodes.push_back(cur);
    for (int step = 0; step < mainLen; ++step) {
        int nd = dir;
        if (rng.Chance(0.5f)) nd = (dir + (rng.Chance(0.5f) ? 1 : 3)) % 4;
        int order[4] = { nd, dir, (dir + 1) % 4, (dir + 3) % 4 };
        int chosen = -1;
        for (int d : order) {
            int nx = gx + DIRS[d][0], nz = gz + DIRS[d][1];
            if (nodeAt.find(gridKey(nx, nz)) == nodeAt.end()) { chosen = d; break; }
        }
        if (chosen < 0) break;
        float dy = (step == 0 || isRoomStep(step)) ? 0.f : pickDy(rng, y, lastDy);
        lastDy = dy; y += dy;
        gx += DIRS[chosen][0]; gz += DIRS[chosen][1];
        int n = addNode(gx, gz, y);
        nodeAt[gridKey(gx, gz)] = n;
        addEdge(cur, n);
        cur = n; dir = chosen;
        mainNodes.push_back(cur);
    }
    if (mainNodes.size() < 5) return false;
    // ---------- 分支 ----------
    int nBranch = rng.Int(1, 2);
    std::vector<int> used;
    for (int b = 0; b < nBranch; ++b) {
        bool placed = false;
        for (int tries = 0; tries < 30 && !placed; ++tries) {
            int idx = rng.Int(1, (int)mainNodes.size() - 2);
            if (idx >= (int)mainNodes.size() - 1) continue;
            if (idx == roomSpotA || (twoRooms && idx == roomSpotB)) continue;   // 房间位置留给房间
            int n = mainNodes[idx];
            if (std::find(used.begin(), used.end(), n) != used.end()) continue;
            int pathDirs[2] = { -1, -1 }; int pc = 0;
            for (int ei : nodes[n].edges) {
                const Edge& E = edges[ei]; int other = (E.a == n) ? E.b : E.a;
                int dx = nodes[other].gx - nodes[n].gx, dz = nodes[other].gz - nodes[n].gz;
                for (int d = 0; d < 4; ++d) if (DIRS[d][0] == dx && DIRS[d][1] == dz) pathDirs[pc++] = d;
            }
            int cand[4]; int nc = 0;
            for (int d = 0; d < 4; ++d) {
                if (d == pathDirs[0] || d == pathDirs[1]) continue;
                int nx = nodes[n].gx + DIRS[d][0], nz = nodes[n].gz + DIRS[d][1];
                if (nodeAt.find(gridKey(nx, nz)) == nodeAt.end()) cand[nc++] = d;
            }
            if (nc == 0) continue;
            int bdir = cand[rng.Int(0, nc - 1)];
            int len = rng.Int(2, 4);
            int cgx = nodes[n].gx, cgz = nodes[n].gz; float cy = nodes[n].y; float bLast = 0.f;
            int c = n, firstEdge = -1;
            for (int s = 0; s < len; ++s) {
                int nx = cgx + DIRS[bdir][0], nz = cgz + DIRS[bdir][1];
                if (nodeAt.find(gridKey(nx, nz)) != nodeAt.end()) break;
                float dy = pickDy(rng, cy, bLast); bLast = dy; cy += dy;
                cgx = nx; cgz = nz;
                int nn = addNode(cgx, cgz, cy);
                nodeAt[gridKey(cgx, cgz)] = nn;
                int eidx = addEdge(c, nn);
                if (s == 0) firstEdge = eidx;
                c = nn;
            }
            if (c != n) {
                used.push_back(n);
                branches.push_back({ n, firstEdge });
                placed = true;
            }
        }
    }
    // ---------- 房间 ----------
    std::vector<int> roomCands;
    auto flatDegree2 = [&](int n) {
        if (nodes[n].edges.size() != 2) return false;
        for (int ei : nodes[n].edges) { const Edge& E = edges[ei]; int o = (E.a == n) ? E.b : E.a; if (fabsf(nodes[o].y - nodes[n].y) > 1e-5f) return false; }
        return true;
    };
    for (int idx : { roomSpotA, roomSpotB }) {
        if (idx < (int)mainNodes.size() && flatDegree2(mainNodes[idx])) roomCands.push_back(mainNodes[idx]);
    }
    for (size_t i = 1; i + 1 < mainNodes.size(); ++i) {
        int n = mainNodes[i];
        if (std::find(roomCands.begin(), roomCands.end(), n) != roomCands.end()) continue;
        bool isBranch = false; for (auto& br : branches) if (br.node == n) isBranch = true;
        if (isBranch) continue;
        if (flatDegree2(n)) roomCands.push_back(n);
    }
    int wantRooms = roomCands.empty() ? 0 : (twoRooms ? 2 : rng.Int(1, 2));
    for (int n : roomCands) {
        if ((int)rooms.size() >= wantRooms) break;
        bool nearOther = false;
        for (int r : rooms) if (abs(nodes[r].gx - nodes[n].gx) <= 1 && abs(nodes[r].gz - nodes[n].gz) <= 1) nearOther = true;
        if (nearOther) continue;
        nodes[n].room = (int)rooms.size();
        rooms.push_back(n);
    }

    // ---------- 校验 ----------
    if ((int)edges.size() < 6) return false;
    if (countSlopes(1) < 2 || countSlopes(-1) < 2) return false;
    int flats = 0; for (auto& E : edges) if (fabsf(nodes[E.a].y - nodes[E.b].y) < 1e-5f) flats++;
    if (flats < 2) return false;
    if (branches.empty()) return false;
    if (countTurns() < 3) return false;
    return true;
}

void Level::generate(uint32_t s) {
    seed = s;
    for (int attempt = 0; attempt < 500; ++attempt) {
        nodes.clear(); edges.clear(); rects.clear(); lamps.clear(); rooms.clear(); branches.clear();
        Rng rng(seed + (uint32_t)attempt * 7919u);
        std::unordered_map<int, int> nodeAt;
        if (tryGenerate(rng, nodeAt)) {
            if (attempt > 0) seed = seed + (uint32_t)attempt * 7919u;
            break;
        }
    }
    // 死胡同标记
    for (auto& n : nodes) n.deadEnd = (n.edges.size() == 1);
    nodes[spawnNode].deadEnd = false;
    // 矩形
    for (size_t n = 0; n < nodes.size(); ++n) {
        if (nodes[n].room >= 0) {
            Rect r; vec2 c = nodes[n].center();
            r.x0 = c.x - ROOM_HALF; r.x1 = c.x + ROOM_HALF; r.z0 = c.y - ROOM_HALF; r.z1 = c.y + ROOM_HALF;
            r.kind = 0; r.h = nodes[n].y; r.a = r.b = r.ha = r.hb = 0;
            r.node = (int)n; r.edge = -1; r.room = nodes[n].room;
            rects.push_back(r);
        } else addNodeSquare((int)n);
    }
    for (size_t e = 0; e < edges.size(); ++e) addEdgeRect((int)e);
    buildGrid();

    // ---------- 灯管 ----------
    Rng rng(seed * 31u + 7u);
    vec3 sp = nodePosition(spawnNode);
    auto farFromSpawn = [&](const vec2& c) { return length(c - vec2(sp.x, sp.z)) > 9.f; };
    auto addLamp = [&](float x, float z, float yawDeg, int node, int edge) -> int {
        Lamp L; L.c = vec2(x, z); L.floorY = floorAt(x, z); L.yawDeg = yawDeg;
        L.type = 0; L.phase = rng.Float(0.f, 100.f); L.sputterPeriod = rng.Float(5.f, 14.f);
        L.node = node; L.edge = edge; L.brightness = 1.f;
        lamps.push_back(L); return (int)lamps.size() - 1;
    };
    for (size_t n = 0; n < nodes.size(); ++n) {
        vec2 c = nodes[n].center();
        if (nodes[n].room >= 0) {
            for (int i = -1; i <= 1; i += 2) for (int j = -1; j <= 1; j += 2) addLamp(c.x + 2.f * i, c.y + 2.f * j, 0.f, (int)n, -1);
        } else {
            float yaw = 0.f;
            if (!nodes[n].edges.empty()) yaw = (edges[nodes[n].edges[0]].axis == 0) ? 0.f : 90.f;
            addLamp(c.x, c.y, yaw, (int)n, -1);
        }
    }
    for (size_t e = 0; e < edges.size(); ++e) {
        const Edge& E = edges[e]; vec2 ca = nodes[E.a].center(), cb = nodes[E.b].center();
        for (float s : { 2.f, 6.f }) {
            vec2 p = mix(ca, cb, s / GRID);
            addLamp(p.x, p.y, (E.axis == 0) ? 0.f : 90.f, -1, (int)e);
        }
    }
    // 灯管状态：远离出生点的灯有 16% 概率衰老；死胡同的灯 55% 概率损坏（熄灭）
    for (auto& L : lamps) {
        if (!farFromSpawn(L.c)) continue;
        if (L.node >= 0 && nodes[L.node].deadEnd) { if (rng.Chance(0.55f)) L.type = 2; else if (rng.Chance(0.5f)) L.type = 1; }
        else if (rng.Chance(0.16f)) L.type = 1;
    }
    buildMesh();
}

void Level::buildGrid() {
    xs.clear(); zs.clear();
    for (auto& r : rects) { xs.push_back(r.x0); xs.push_back(r.x1); zs.push_back(r.z0); zs.push_back(r.z1); }
    auto dedupe = [](std::vector<float>& v) {
        std::sort(v.begin(), v.end());
        std::vector<float> o;
        for (float x : v) { if (o.empty() || x - o.back() > 1e-4f) o.push_back(x); }
        v.swap(o);
    };
    dedupe(xs); dedupe(zs);
    nx = (int)xs.size() - 1; nz = (int)zs.size() - 1;
    cellRect.assign((size_t)nx * nz, -1);
    for (int i = 0; i < nx; ++i) for (int j = 0; j < nz; ++j) {
        float cx = (xs[i] + xs[i + 1]) * 0.5f, cz = (zs[j] + zs[j + 1]) * 0.5f;
        for (size_t k = 0; k < rects.size(); ++k) if (rects[k].contains(cx, cz)) { cellRect[(size_t)i * nz + j] = (int)k; break; }
    }
    boundsMin = vec2(xs.front(), zs.front()); boundsMax = vec2(xs.back(), zs.back());
}

int Level::cellIndexAt(float x, float z, int& i, int& j) const {
    if (xs.size() < 2 || zs.size() < 2) return -1;
    if (x < xs.front() || x > xs.back() || z < zs.front() || z > zs.back()) return -1;
    auto itx = std::upper_bound(xs.begin(), xs.end(), x); i = (int)(itx - xs.begin()) - 1;
    auto itz = std::upper_bound(zs.begin(), zs.end(), z); j = (int)(itz - zs.begin()) - 1;
    if (i < 0 || i >= nx || j < 0 || j >= nz) return -1;
    return cellRect[(size_t)i * nz + j];
}

float Level::floorAt(float x, float z) const {
    int i, j; int r = cellIndexAt(x, z, i, j);
    if (r < 0) return 0.f;
    return rects[r].floorAt(x, z);
}

bool Level::circleWalkable(float x, float z, float r) const {
    if (!walkable(x, z)) return false;
    for (int k = 0; k < 8; ++k) {
        float a = k * 6.2831853f / 8.f;
        if (!walkable(x + cosf(a) * r, z + sinf(a) * r)) return false;
    }
    return true;
}

glm::vec3 Level::spawnPosition() const {
    vec2 c = nodes[spawnNode].center();
    return vec3(c.x, nodes[spawnNode].y, c.y);
}

float Level::spawnYaw() const {
    if (nodes[spawnNode].edges.empty()) return -90.f;
    const Edge& E = edges[nodes[spawnNode].edges[0]];
    int o = (E.a == spawnNode) ? E.b : E.a;
    vec2 d = nodes[o].center() - nodes[spawnNode].center();
    return atan2(d.y, d.x) * 57.29578f;
}

int Level::countSlopes(int sign) const {
    int c = 0;
    for (auto& E : edges) { float dy = nodes[E.b].y - nodes[E.a].y; if ((sign > 0 && dy > 1e-5f) || (sign < 0 && dy < -1e-5f)) ++c; }
    return c;
}

int Level::countTurns() const {
    int turns = 0;
    // 沿主路径统计方向变化：遍历所有度>=2 的节点，统计两条边方向不同的节点
    for (size_t n = 0; n < nodes.size(); ++n) {
        if (nodes[n].edges.size() < 2) continue;
        const Edge& E0 = edges[nodes[n].edges[0]];
        const Edge& E1 = edges[nodes[n].edges[1]];
        int o0 = (E0.a == (int)n) ? E0.b : E0.a, o1 = (E1.a == (int)n) ? E1.b : E1.a;
        int dx0 = nodes[o0].gx - nodes[n].gx, dz0 = nodes[o0].gz - nodes[n].gz;
        int dx1 = nodes[o1].gx - nodes[n].gx, dz1 = nodes[o1].gz - nodes[n].gz;
        if (dx0 * dx1 + dz0 * dz1 == 0) ++turns;
    }
    return turns;
}

// ---------------------------------------------------------------- 网格构建
void Level::addQuad(const vec3& p0, const vec3& p1, const vec3& p2, const vec3& p3, const vec3& n,
                    const vec2& uv0, const vec2& uv1, const vec2& uv2, const vec2& uv3,
                    const vec3& tint, float wet, int lampIdx, std::vector<uint32_t>& idxOut) {
    vec3 gn = cross(p1 - p0, p2 - p0);
    vec3 P[4] = { p0, p1, p2, p3 };
    vec2 U[4] = { uv0, uv1, uv2, uv3 };
    if (dot(gn, n) < 0.f) { std::swap(P[1], P[3]); std::swap(U[1], U[3]); }
    uint32_t base = (uint32_t)vertices.size();
    for (int k = 0; k < 4; ++k) {
        Vertex v;
        v.pos[0] = P[k].x; v.pos[1] = P[k].y; v.pos[2] = P[k].z;
        v.nrm[0] = n.x; v.nrm[1] = n.y; v.nrm[2] = n.z;
        v.uv[0] = U[k].x; v.uv[1] = U[k].y;
        v.tint[0] = tint.x; v.tint[1] = tint.y; v.tint[2] = tint.z;
        v.aux[0] = wet; v.aux[1] = (lampIdx >= 0) ? (float)(lampIdx + 1) : 0.f;
        vertices.push_back(v);
    }
    idxOut.push_back(base); idxOut.push_back(base + 1); idxOut.push_back(base + 2);
    idxOut.push_back(base); idxOut.push_back(base + 2); idxOut.push_back(base + 3);
}

void Level::addLampGeometry(const Lamp& L, int lampIdx, std::vector<uint32_t>& idxHousing, std::vector<uint32_t>& idxPanel) {
    float hx = (fabsf(L.yawDeg) > 45.f) ? 0.15f : 0.60f;
    float hz = (fabsf(L.yawDeg) > 45.f) ? 0.60f : 0.15f;
    float top = L.floorY + HEIGHT, bot = top - 0.08f;
    float x0 = L.c.x - hx, x1 = L.c.x + hx, z0 = L.c.y - hz, z1 = L.c.y + hz;
    vec3 frame(0.32f, 0.31f, 0.28f);
    // 底面（发光板）
    addQuad(vec3(x0, bot, z0), vec3(x1, bot, z0), vec3(x1, bot, z1), vec3(x0, bot, z1), vec3(0, -1, 0),
            vec2(0, 0), vec2(1, 0), vec2(1, 1), vec2(0, 1), vec3(1, 1, 1), 0.f, lampIdx, idxPanel);
    // 四个侧面（外壳）
    addQuad(vec3(x0, bot, z0), vec3(x1, bot, z0), vec3(x1, top, z0), vec3(x0, top, z0), vec3(0, 0, -1),
            vec2(0, 0), vec2(1, 0), vec2(1, 0.08f), vec2(0, 0.08f), frame, 0.f, -1, idxHousing);
    addQuad(vec3(x0, bot, z1), vec3(x1, bot, z1), vec3(x1, top, z1), vec3(x0, top, z1), vec3(0, 0, 1),
            vec2(0, 0), vec2(1, 0), vec2(1, 0.08f), vec2(0, 0.08f), frame, 0.f, -1, idxHousing);
    addQuad(vec3(x0, bot, z0), vec3(x0, bot, z1), vec3(x0, top, z1), vec3(x0, top, z0), vec3(-1, 0, 0),
            vec2(0, 0), vec2(1, 0), vec2(1, 0.08f), vec2(0, 0.08f), frame, 0.f, -1, idxHousing);
    addQuad(vec3(x1, bot, z0), vec3(x1, bot, z1), vec3(x1, top, z1), vec3(x1, top, z0), vec3(1, 0, 0),
            vec2(0, 0), vec2(1, 0), vec2(1, 0.08f), vec2(0, 0.08f), frame, 0.f, -1, idxHousing);
}

void Level::buildMesh() {
    vertices.clear(); indices.clear();
    floorRange = ceilRange = wallRange = housingRange = Range();
    panelRanges.assign(lamps.size(), Range());
    // 按材质分别收集索引，最后拼成连续的绘制范围（顶点顺序保持交替，不影响）
    std::vector<uint32_t> idxFloor, idxCeil, idxWall, idxHousing;
    std::vector<std::vector<uint32_t>> idxPanel(lamps.size());
    const float H = HEIGHT;
    for (int i = 0; i < nx; ++i) for (int j = 0; j < nz; ++j) {
        int ri = cellRect[(size_t)i * nz + j];
        if (ri < 0) continue;
        const Rect& R = rects[ri];
        float x0 = xs[i], x1 = xs[i + 1], z0 = zs[j], z1 = zs[j + 1];
        float f00 = R.floorAt(x0, z0), f10 = R.floorAt(x1, z0), f11 = R.floorAt(x1, z1), f01 = R.floorAt(x0, z1);
        unsigned int hh = hash2(i * 7 + 3, j * 13 + 5);
        float wet = ((hh & 0xffu) < 26u) ? (0.55f + 0.45f * ((hh >> 8) & 0xffu) / 255.f) : 0.f;
        float grime = 0.80f + 0.20f * ((hh >> 16) & 0xffu) / 255.f;
        vec3 tint(grime, grime * (0.97f + 0.03f * ((hh >> 24) & 1u)), grime * 0.95f);
        bool isRoom = R.room >= 0;
        if (isRoom) tint *= 0.92f;
        // 地面（法线由四角高度求出，坡道面自然倾斜）
        vec3 up = normalize(cross(vec3(0.f, f01 - f00, z1 - z0), vec3(x1 - x0, f10 - f00, 0.f)));
        addQuad(vec3(x0, f00, z0), vec3(x1, f10, z0), vec3(x1, f11, z1), vec3(x0, f01, z1), up,
                vec2(x0, z0), vec2(x1, z0), vec2(x1, z1), vec2(x0, z1), tint, wet, -1, idxFloor);
        // 天花板
        addQuad(vec3(x0, f00 + H, z0), vec3(x1, f10 + H, z0), vec3(x1, f11 + H, z1), vec3(x0, f01 + H, z1), -up,
                vec2(x0, z0), vec2(x1, z0), vec2(x1, z1), vec2(x0, z1), tint * 0.98f, 0.f, -1, idxCeil);
        // 墙：四个方向，外侧为外部时生成；uv.v = 离地高度，用于踢脚线
        auto outside = [&](int ii, int jj) { return ii < 0 || jj < 0 || ii >= nx || jj >= nz || cellRect[(size_t)ii * nz + jj] < 0; };
        vec3 wallTint = tint;
        if (outside(i - 1, j))  // -X 侧，法线 +X
            addQuad(vec3(x0, f00, z0), vec3(x0, f01, z1), vec3(x0, f01 + H, z1), vec3(x0, f00 + H, z0), vec3(1, 0, 0),
                    vec2(z0, 0), vec2(z1, 0), vec2(z1, H), vec2(z0, H), wallTint, wet, -1, idxWall);
        if (outside(i + 1, j))  // +X 侧，法线 -X
            addQuad(vec3(x1, f10, z0), vec3(x1, f11, z1), vec3(x1, f11 + H, z1), vec3(x1, f10 + H, z0), vec3(-1, 0, 0),
                    vec2(z0, 0), vec2(z1, 0), vec2(z1, H), vec2(z0, H), wallTint, wet, -1, idxWall);
        if (outside(i, j - 1))  // -Z 侧，法线 +Z
            addQuad(vec3(x0, f00, z0), vec3(x1, f10, z0), vec3(x1, f10 + H, z0), vec3(x0, f00 + H, z0), vec3(0, 0, 1),
                    vec2(x0, 0), vec2(x1, 0), vec2(x1, H), vec2(x0, H), wallTint, wet, -1, idxWall);
        if (outside(i, j + 1))  // +Z 侧，法线 -Z
            addQuad(vec3(x0, f01, z1), vec3(x1, f11, z1), vec3(x1, f11 + H, z1), vec3(x0, f01 + H, z1), vec3(0, 0, -1),
                    vec2(x0, 0), vec2(x1, 0), vec2(x1, H), vec2(x0, H), wallTint, wet, -1, idxWall);
    }
    for (size_t k = 0; k < lamps.size(); ++k) addLampGeometry(lamps[k], (int)k, idxHousing, idxPanel[k]);
    auto append = [&](const std::vector<uint32_t>& v, Range& r) {
        r.offset = indices.size(); r.count = v.size();
        indices.insert(indices.end(), v.begin(), v.end());
    };
    append(idxFloor, floorRange);
    append(idxCeil, ceilRange);
    append(idxWall, wallRange);
    append(idxHousing, housingRange);
    for (size_t k = 0; k < lamps.size(); ++k) append(idxPanel[k], panelRanges[k]);
}

// ---------------------------------------------------------------- 巡游观察点
std::vector<Level::ViewPoint> Level::tourViewPoints() const {
    std::vector<ViewPoint> vp;
    auto yawTo = [](const vec2& d) { return atan2(d.y, d.x) * 57.29578f; };
    auto dirOf = [&](int e, int from) { int o = (edges[e].a == from) ? edges[e].b : edges[e].a; return nodes[o].center() - nodes[from].center(); };
    auto eye = [&](const vec2& c, float yOff = 0.f) { return vec3(c.x, floorAt(c.x, c.y) + 1.62f + yOff, c.y); };

    // 1. 出生点：沿第一条走廊向前看
    {
        vec2 c = nodes[spawnNode].center();
        vp.push_back({ "01_spawn_corridor", eye(c), spawnYaw(), -2.f, 0.f });
    }
    // 2. 上坡：站在坡脚向上看
    int upEdge = -1, downEdge = -1;
    for (size_t e = 0; e < edges.size(); ++e) {
        float dy = nodes[edges[e].b].y - nodes[edges[e].a].y;
        if (dy > 1e-5f && upEdge < 0) upEdge = (int)e;
        if (dy < -1e-5f && downEdge < 0) downEdge = (int)e;
    }
    if (upEdge >= 0) {
        int from = nodes[edges[upEdge].a].y < nodes[edges[upEdge].b].y ? edges[upEdge].a : edges[upEdge].b;
        vec2 d = normalize(dirOf(upEdge, from));
        vec2 c = nodes[from].center() - d * 0.5f;
        vp.push_back({ "02_slope_up", eye(c), yawTo(d), 6.f, 0.f });
    }
    // 3. 转角：站在转角前看拐角
    int corner = -1;
    for (size_t n = 0; n < nodes.size() && corner < 0; ++n) {
        if (nodes[n].edges.size() != 2 || nodes[n].room >= 0) continue;
        vec2 d0 = dirOf(nodes[n].edges[0], (int)n), d1 = dirOf(nodes[n].edges[1], (int)n);
        if (fabsf(dot(normalize(d0), normalize(d1))) < 0.1f) corner = (int)n;
    }
    if (corner >= 0) {
        vec2 c = nodes[corner].center();
        vec2 in = normalize(dirOf(nodes[corner].edges[0], corner));
        vec2 out = normalize(dirOf(nodes[corner].edges[1], corner));
        vec2 pos = c + in * 1.2f;
        float yaw = yawTo(-in * 0.35f + out * 0.65f);
        vp.push_back({ "03_corner", eye(pos), yaw, -1.f, 0.f });
    }
    // 4. 分支死胡同：从分支起点向尽头看（尽头灯损坏时为暗区）
    if (!branches.empty()) {
        int n = branches[0].node, be = branches[0].edge;
        vec2 d = normalize(dirOf(be, n));
        vec2 pos = nodes[n].center() - d * 0.8f;
        vp.push_back({ "04_dead_end_branch", eye(pos), yawTo(d), 0.f, 0.f });
    }
    // 5. 房间：站在房间一侧向内看
    if (!rooms.empty()) {
        int n = rooms[0]; vec2 c = nodes[n].center();
        vec2 d = normalize(dirOf(nodes[n].edges[0], n));
        vec2 pos = c - d * 2.8f;
        vp.push_back({ "05_room", eye(pos), yawTo(d), 2.f, 0.f });
    }
    // 6. 下坡：从坡顶向下看
    if (downEdge >= 0) {
        int from = nodes[edges[downEdge].a].y > nodes[edges[downEdge].b].y ? edges[downEdge].a : edges[downEdge].b;
        vec2 d = normalize(dirOf(downEdge, from));
        vec2 c = nodes[from].center() + d * 0.5f;
        vp.push_back({ "06_slope_down", eye(c), yawTo(d), -8.f, 0.f });
    }
    // 7. 衰老闪烁的灯管：站在灯下偏一侧仰视
    int dying = -1;
    for (size_t k = 0; k < lamps.size(); ++k) if (lamps[k].type == 1) { dying = (int)k; break; }
    if (dying >= 0) {
        const Lamp& L = lamps[dying];
        vec2 off = (fabsf(L.yawDeg) > 45.f) ? vec2(1.6f, 0.f) : vec2(0.f, 1.6f);
        vec2 pos = L.c + off;
        vec3 p = eye(pos);
        vec3 target(L.c.x, L.floorY + HEIGHT - 0.1f, L.c.y);
        vec3 dd = normalize(target - p);
        float yaw = yawTo(vec2(dd.x, dd.z));
        vp.push_back({ "07_flickering_lamp", p, yaw, asinf(dd.y) * 57.29578f, L.phase });
    }
    // 8. 区域压暗（光源衰减条件）：站在转角或出生点，时间设为压暗事件期间（flags=1）
    {
        int n = corner >= 0 ? corner : spawnNode;
        vec2 c = nodes[n].center();
        float yaw = (n == spawnNode) ? spawnYaw() : yawTo(normalize(dirOf(nodes[n].edges[1], n)));
        vp.push_back({ "08_brownout", eye(c), yaw, -1.f, 0.f, 1 });
    }
    return vp;
}
