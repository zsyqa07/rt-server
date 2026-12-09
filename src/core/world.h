#pragma once

#include <cstdint>

namespace rts::core {

constexpr int kMapSize       = 32;
constexpr int kTickHz        = 20;
constexpr int kMaxHp         = 100;
constexpr int kAttackDmg     = 15;
constexpr int kSkillDmg      = 25;
constexpr int kSkillCdTicks  = 60;   // 3 秒 @ 20Hz

enum class Op : uint8_t { kMove = 1, kAttack = 2, kSkill = 3 };

struct Input {
    Op     op  = Op::kMove;
    int8_t dir = 0;        // 0..7，从正上方开始顺时针
};

struct Player {
    uint32_t id = 0;
    int16_t  x  = 0;
    int16_t  y  = 0;
    int16_t  hp = kMaxHp;
    uint16_t cd = 0;       // 技能剩余冷却 tick

    bool alive() const { return hp > 0; }
};

struct World {
    Player   players[2];
    uint32_t frame    = 0;
    bool     finished = false;
    uint32_t winner   = 0;
};

void worldInit(World& w, uint32_t idA, uint32_t idB);

// 每帧推进一次：冷却递减、帧号 +1
void advanceTick(World& w);

// 纯函数：同样的 (world, 输入) 必然得到同样的结果。
// 返回 false 表示这条输入被拒绝（越界/冷却/没打中）。
bool applyInput(World& w, uint32_t playerId, const Input& in);

// 状态哈希：确定性测试的判据
uint64_t hashWorld(const World& w);

} // namespace rts::core