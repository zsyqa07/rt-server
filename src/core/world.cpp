#include "core/world.h"

#include <algorithm>

namespace rts::core {

namespace {

// 8 方向偏移，从正上方开始顺时针
constexpr int8_t kDx[8] = {0, 1, 1, 1, 0, -1, -1, -1};
constexpr int8_t kDy[8] = {-1, -1, 0, 1, 1, 1, 0, -1};

Player* findById(World& w, uint32_t id) {
    for (auto& p : w.players) {
        if (p.id == id) return &p;
    }
    return nullptr;
}

Player* opponentOf(World& w, uint32_t id) {
    for (auto& p : w.players) {
        if (p.id != id) return &p;
    }
    return nullptr;
}

bool facingTarget(const Player& a, const Player& b, int8_t dir) {
    return (a.x + kDx[dir] == b.x) && (a.y + kDy[dir] == b.y);
}

void settleHit(World& w, const Player& attacker, Player& target, int dmg) {
    target.hp = static_cast<int16_t>(
        std::max(0, static_cast<int>(target.hp) - dmg));
    if (target.hp == 0) {
        w.finished = true;
        w.winner   = attacker.id;
    }
}

}  // namespace

void worldInit(World& w, uint32_t idA, uint32_t idB) {
    w = World{};
    w.players[0].id = idA;
    w.players[0].x  = 4;
    w.players[0].y  = 4;
    w.players[1].id = idB;
    w.players[1].x  = 20;
    w.players[1].y  = 20;
}

void advanceTick(World& w) {
    for (auto& p : w.players) {
        if (p.cd > 0) --p.cd;
    }
    ++w.frame;
}

bool applyInput(World& w, uint32_t playerId, const Input& in) {
    if (w.finished) return false;
    if (in.dir < 0 || in.dir > 7) return false;

    Player* p = findById(w, playerId);
    if (p == nullptr || !p->alive()) return false;

    Player* q = opponentOf(w, playerId);
    if (q == nullptr || !q->alive()) return false;

    switch (in.op) {
        case Op::kMove: {
            const int nx = p->x + kDx[in.dir];
            const int ny = p->y + kDy[in.dir];
            if (nx < 0 || nx >= kMapSize || ny < 0 || ny >= kMapSize) return false;
            if (q->x == nx && q->y == ny) return false;   // 不许重叠
            p->x = static_cast<int16_t>(nx);
            p->y = static_cast<int16_t>(ny);
            return true;
        }
        case Op::kAttack: {
            if (!facingTarget(*p, *q, in.dir)) return false;
            settleHit(w, *p, *q, kAttackDmg);
            return true;
        }
        case Op::kSkill: {
            if (p->cd > 0) return false;
            if (!facingTarget(*p, *q, in.dir)) return false;
            settleHit(w, *p, *q, kSkillDmg);
            p->cd = kSkillCdTicks;
            return true;
        }
    }
    return false;
}

uint64_t hashWorld(const World& w) {
    // FNV-1a
    uint64_t h = 1469598103934665603ULL;
    const auto mix = [&h](uint64_t v) {
        for (int i = 0; i < 8; ++i) {
            h ^= (v >> (i * 8)) & 0xFFu;
            h *= 1099511628211ULL;
        }
    };
    mix(w.frame);
    for (const auto& p : w.players) {
        mix(p.id);
        mix(static_cast<uint64_t>(p.x));
        mix(static_cast<uint64_t>(p.y));
        mix(static_cast<uint64_t>(p.hp));
        mix(p.cd);
    }
    mix(w.finished ? 1u : 0u);
    mix(w.winner);
    return h;
}

} // namespace rts::core