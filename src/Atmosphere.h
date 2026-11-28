// Atmosphere.h - 低恐氛围：荧光灯衰老闪烁、区域压暗、远处灯管熄灭、雾的"呼吸"
#pragma once
#include "Level.h"
#include <glm/glm.hpp>
#include <vector>
#include <cstdint>

class Atmosphere {
public:
    void init(const Level& level, uint32_t seed);

    // t：场景时间（秒）；camPos/camFront：玩家位置与朝向；forceBrownout：巡游截图用，强制进入压暗
    void update(float t, const glm::vec3& camPos, const glm::vec3& camFront, bool forceBrownout);

    float brownoutLevel() const { return brownoutLevel_; }   // 1 = 正常，约 0.35 = 压暗
    int   darkLamp() const { return darkLamp_; }             // 当前"远处熄灭"的灯管索引，-1 表示无
    float fogDensity(float base, float t) const;             // 呼吸效应后的密度
    const std::vector<float>& brightness() const { return bright_; }

    // 巡游：第一场压暗事件的起始时间
    float firstBrownoutTime() const { return brownouts_.empty() ? 20.f : brownouts_[0].start; }

private:
    struct Ev { float start, end; };
    std::vector<Ev> brownouts_;
    std::vector<float> bright_;
    float brownoutLevel_ = 1.f;
    int darkLamp_ = -1;
    float darkStart_ = 0.f, darkEnd_ = 0.f;
    float fogPhase_ = 0.f;
    float nextFarDark_ = 8.f;
    uint32_t seed_ = 0;
    const Level* levelRef_ = nullptr;
};
