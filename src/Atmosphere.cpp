// Atmosphere.cpp
#include "Atmosphere.h"
#include <cmath>
#include <algorithm>
#include <random>

static float hash1(int x, uint32_t seed) {
    unsigned int h = seed ^ (unsigned)x * 2654435761u;
    h = (h ^ (h >> 15)) * 2246822519u;
    h ^= h >> 13;
    return (h & 0x00ffffffu) / 16777215.f;
}
static float smoothstep(float a, float b, float x) { float t = std::min(1.f, std::max(0.f, (x - a) / (b - a))); return t * t * (3.f - 2.f * t); }

void Atmosphere::init(const Level& level, uint32_t seed) {
    levelRef_ = &level;
    seed_ = seed * 2654435761u + 12345u;
    std::mt19937 rng(seed_);
    bright_.assign(level.lamps.size(), 1.f);
    brownouts_.clear();
    // 压暗事件：第一次约 14s 后，之后每 26~48s 一次，持续 2.5~4s
    float t = 14.f + (rng() % 600) / 100.f;
    for (int k = 0; k < 40; ++k) {
        float dur = 2.5f + (rng() % 150) / 100.f;
        brownouts_.push_back({ t, t + dur });
        t += dur + 26.f + (rng() % 2200) / 100.f;
    }
    fogPhase_ = (rng() % 628) / 100.f;
    nextFarDark_ = 8.f + (rng() % 500) / 100.f;
    darkLamp_ = -1; darkStart_ = darkEnd_ = 0.f;
}

float Atmosphere::fogDensity(float base, float t) const {
    return base * (1.f + 0.12f * sinf(t * 0.27f + fogPhase_));
}

void Atmosphere::update(float t, const glm::vec3& camPos, const glm::vec3& camFront, bool forceBrownout) {
    const Level& lvl = *levelRef_;
    // ---------- 全局压暗 ----------
    float target = 1.f;
    for (auto& e : brownouts_) {
        if (t >= e.start && t <= e.end) {
            float fin = smoothstep(e.start, e.start + 0.8f, t);
            float fout = 1.f - smoothstep(e.end - 1.0f, e.end, t);
            target = std::min(target, 1.f - 0.78f * std::min(fin, fout));
        }
    }
    if (forceBrownout) target = std::min(target, 0.22f);
    brownoutLevel_ += (target - brownoutLevel_) * std::min(1.f, 0.08f);

    // ---------- 远处灯管熄灭事件 ----------
    if (darkLamp_ < 0 && t >= nextFarDark_) {
        // 在玩家前方 7~22m 内挑一盏正常/衰老的灯
        int best = -1; float bestScore = -1e9f;
        for (size_t k = 0; k < lvl.lamps.size(); ++k) {
            const Lamp& L = lvl.lamps[k];
            if (L.type == 2) continue;
            glm::vec3 lp(L.c.x, L.floorY + 2.6f, L.c.y);
            glm::vec3 d = lp - camPos; float dist = glm::length(d);
            if (dist < 7.f || dist > 22.f) continue;
            float facing = glm::dot(glm::normalize(d), camFront);
            if (facing < 0.35f) continue;
            float score = facing * 2.f - std::fabs(dist - 12.f) * 0.05f + hash1((int)k, seed_) * 0.3f;
            if (score > bestScore) { bestScore = score; best = (int)k; }
        }
        if (best >= 0) {
            darkLamp_ = best; darkStart_ = t; darkEnd_ = t + 5.f + hash1(best, seed_ + 7u) * 6.f;
        }
        nextFarDark_ = t + 14.f + hash1((int)(t * 10.f), seed_ + 3u) * 16.f;
    }
    if (darkLamp_ >= 0) {
        const Lamp& L = lvl.lamps[darkLamp_];
        glm::vec3 lp(L.c.x, L.floorY + 2.6f, L.c.y);
        float dist = glm::length(lp - camPos);
        if (t >= darkEnd_ || dist < 4.f) {
            // 玩家靠近：立即"啪"地闪两下重新亮起，避免玩家走进完全黑暗
            if (dist < 4.f && t < darkEnd_) darkEnd_ = std::min(darkEnd_, t + 0.5f);
            if (t >= darkEnd_) darkLamp_ = -1;
        }
    }

    // ---------- 逐灯亮度 ----------
    for (size_t k = 0; k < lvl.lamps.size(); ++k) {
        const Lamp& L = lvl.lamps[k];
        float b = 1.f;
        if (L.type == 2) b = 0.f;
        else if (L.type == 1) {
            float tc = fmodf(t + L.phase, L.sputterPeriod);
            if (tc < 1.3f) {
                float h = hash1((int)floorf(t * 28.f) * 31 + (int)k, seed_);
                b = (h < 0.45f) ? 0.10f : 0.62f;
                // 闪烁窗口首尾各 0.2s 渐变，避免硬切
                b = 1.f - (1.f - b) * std::min(smoothstep(0.f, 0.2f, tc), 1.f - smoothstep(1.1f, 1.3f, tc));
            } else b = 1.f;
        }
        if ((int)k == darkLamp_) {
            float off = 0.f;
            float since = t - darkStart_, until = darkEnd_ - t;
            if (since < 0.5f) { off = (fmodf(since, 0.17f) < 0.085f) ? 0.f : 1.f; }  // 熄灭前闪三下
            else if (until < 0.6f) { off = (hash1((int)floorf(t * 30.f), seed_ + (int)k) < 0.5f) ? 0.f : 1.f; } // 复亮时抖动
            else off = 0.f;
            b = off * (L.type == 1 ? 0.6f : 1.f);
        }
        // 近处灯不闪烁（避免整屏忽明忽暗），远处才允许
        glm::vec3 lp(L.c.x, L.floorY + 2.6f, L.c.y);
        float dist = glm::length(lp - camPos);
        float flickerAllowed = std::min(1.f, std::max(0.f, (dist - 2.5f) / 5.f));
        if (L.type != 2) b = 1.f - (1.f - b) * flickerAllowed;
        b *= brownoutLevel_;
        bright_[k] = b;
    }
}
