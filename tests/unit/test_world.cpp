#include <cstdio>
#include <vector>

#include "core/world.h"

using namespace rts::core;

#define CHECK(cond)                                  \
    do {                                             \
        if (!(cond)) {                               \
            std::fprintf(stderr, "FAIL %d: %s\n",    \
                         __LINE__, #cond);           \
            return 1;                                \
        }                                            \
    } while (0)

int main() {
    // 1. 初始状态
    {
        World w;
        worldInit(w, 1, 2);
        CHECK(w.frame == 0);
        CHECK(!w.finished);
        CHECK(w.players[0].hp == kMaxHp);
        CHECK(w.players[0].id == 1);
    }

    // 2. 移动
    {
        World w;
        worldInit(w, 1, 2);
        CHECK(applyInput(w, 1, Input{Op::kMove, 0}));   // 上
        CHECK(w.players[0].x == 4);
        CHECK(w.players[0].y == 3);
    }

    // 3. 边界被拒绝
    {
        World w;
        worldInit(w, 1, 2);
        w.players[0].x = 0;
        w.players[0].y = 0;
        CHECK(!applyInput(w, 1, Input{Op::kMove, 0}));
        CHECK(w.players[0].x == 0 && w.players[0].y == 0);
    }

    // 4. 攻击命中
    {
        World w;
        worldInit(w, 1, 2);
        w.players[0].x = 5; w.players[0].y = 5;
        w.players[1].x = 6; w.players[1].y = 5;
        CHECK(applyInput(w, 1, Input{Op::kAttack, 2}));  // 右
        CHECK(w.players[1].hp == kMaxHp - kAttackDmg);
    }

    // 5. 攻击落空不算非法
    {
        World w;
        worldInit(w, 1, 2);
        w.players[0].x = 5; w.players[0].y = 5;
        w.players[1].x = 20; w.players[1].y = 20;
        CHECK(!applyInput(w, 1, Input{Op::kAttack, 2}));
        CHECK(w.players[1].hp == kMaxHp);
    }

    // 6. 技能冷却
    {
        World w;
        worldInit(w, 1, 2);
        w.players[0].x = 5; w.players[0].y = 5;
        w.players[1].x = 6; w.players[1].y = 5;
        CHECK(applyInput(w, 1, Input{Op::kSkill, 2}));
        CHECK(w.players[0].cd == kSkillCdTicks);
        CHECK(!applyInput(w, 1, Input{Op::kSkill, 2}));   // 冷却中
        for (int i = 0; i < kSkillCdTicks; ++i) advanceTick(w);
        CHECK(w.players[0].cd == 0);
        CHECK(applyInput(w, 1, Input{Op::kSkill, 2}));
    }

    // 7. 击杀结算
    {
        World w;
        worldInit(w, 1, 2);
        w.players[0].x = 5; w.players[0].y = 5;
        w.players[1].x = 6; w.players[1].y = 5;
        w.players[1].hp = kAttackDmg;
        CHECK(applyInput(w, 1, Input{Op::kAttack, 2}));
        CHECK(w.players[1].hp == 0);
        CHECK(w.finished);
        CHECK(w.winner == 1);
        CHECK(!applyInput(w, 1, Input{Op::kMove, 4}));    // 结束后拒绝输入
    }

    // 8. 确定性：同一串输入跑两遍，哈希必须相同
    {
        const auto run = [] {
            World w;
            worldInit(w, 1, 2);
            w.players[0].x = 5; w.players[0].y = 5;
            w.players[1].x = 6; w.players[1].y = 5;
            const std::vector<Input> seq = {
                {Op::kMove, 0}, {Op::kAttack, 2},
                {Op::kSkill, 2}, {Op::kMove, 4},
            };
            for (const auto& in : seq) {
                applyInput(w, 1, in);
                advanceTick(w);
            }
            return hashWorld(w);
        };
        CHECK(run() == run());
    }

    // 9. 状态变了哈希必须变
    {
        World w;
        worldInit(w, 1, 2);
        const uint64_t h1 = hashWorld(w);
        advanceTick(w);
        CHECK(hashWorld(w) != h1);
    }

    std::puts("world OK");
    return 0;
}