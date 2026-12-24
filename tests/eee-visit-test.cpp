#include "ExpandedEnemyEncountersPolicy.h"
#include <cassert>
#include <iostream>

static_assert(EEE::CountAtDensity(false, 4, 4) == 0);
static_assert(EEE::CountAtDensity(true, 1, 0) == 0);
static_assert(EEE::CountAtDensity(true, -1, 4) == 1);
static_assert(EEE::CountAtDensity(true, 3, 4) == 3);
static_assert(EEE::CountAtDensity(true, 9, 4) == 4);
static_assert(EEE::CountAtDensity(true, 4, 2) == 2);
static_assert(EEE::CountAtDensity(true, 4, 1) == 1);
static_assert(EEE::FieldEnemyTarget(0) == 2);
static_assert(EEE::FieldEnemyTarget(1) == 2);
static_assert(EEE::FieldEnemyTarget(5) == 5);
static_assert(EEE::FieldEnemyTarget(20) == EEE::MaxDifficulty);
static_assert(EEE::FieldBossCount(4) == 1 && EEE::FieldBossCount(5) == 2);
static_assert(EEE::FieldBossCount(8) == 2 && EEE::FieldBossCount(9) == 3 && EEE::FieldBossCount(10) == 3);
static_assert(EEE::FieldGroupForMember(0) == 0 && EEE::FieldGroupForMember(1) == 0);
static_assert(EEE::FieldGroupForMember(2) == 1 && EEE::FieldGroupForMember(3) == 1);
static_assert(EEE::FieldGroupForMember(4) == 2 && EEE::FieldGroupForMember(6) == 2);
static_assert(EEE::FieldGroupForMember(7) == 3 && EEE::FieldGroupForMember(9) == EEE::MaxFieldGroups - 1);

int main() {
    EEE::VisitBudget budget;
    int stalfos = 0;
    int wolfos = 0;
    auto success = [&](EEE::SpawnSlot enemy, int attempt) {
        assert(attempt == budget.Attempts() - 1);
        ++(enemy == EEE::SpawnSlot::Primary ? stalfos : wolfos);
        return true;
    };
    auto tick = [&](int requestedStalfos, int requestedWolfos, bool eligible, int frames) {
        for (int frame = 0; frame < frames; ++frame) {
            budget.Tick(requestedStalfos, requestedWolfos, eligible, success);
        }
    };
    tick(0, 0, true, 1000);
    tick(-1, -1, true, 1000);
    tick(2, 2, false, 1000);
    tick(2, 2, true, EEE::VisitBudget::Delay);
    assert(budget.Attempts() == 0);
    tick(2, 2, true, 1);
    assert(stalfos == 1 && wolfos == 0);
    tick(2, 2, true, EEE::VisitBudget::RetryDelay);
    assert(budget.Spawned() == 1);
    tick(2, 2, true, 1);
    assert(stalfos == 1 && wolfos == 1);
    tick(2, 2, true, 1000);
    assert(stalfos == 2 && wolfos == 2);
    tick(0, 0, true, 1000);
    tick(2, 2, true, 1000);
    assert(budget.Spawned() == 4);
    tick(100, 100, true, 1000);
    assert(stalfos == 4 && wolfos == 4);

    budget.Reset();
    assert(budget.Attempts() == 0 && budget.Spawned() == 0);
    int failedWolfos = 0;
    for (int frame = 0; frame < 2000; ++frame) {
        budget.Tick(1, 1, true, [&](EEE::SpawnSlot enemy, int) {
            if (enemy == EEE::SpawnSlot::Secondary) {
                ++failedWolfos;
                return false;
            }
            return true;
        });
    }
    assert(budget.Attempts() == EEE::VisitBudget::MaxAttempts);
    assert(budget.Spawned() == 1 && failedWolfos == EEE::VisitBudget::MaxAttempts - 1);

    budget.Reset();
    for (int frame = 0; frame < 1000; ++frame) {
        budget.Tick(0, 1, true, [](EEE::SpawnSlot enemy, int) {
            assert(enemy == EEE::SpawnSlot::Secondary);
            return true;
        });
    }
    assert(budget.Spawned() == 1 && budget.Attempts() == 1);
    EEE::DungeonStalfos dungeonEnemy;
    int dungeonSpawns = 0;
    auto runRoom = [&] {
        for (int frame = 0; frame < 1000; ++frame) {
            dungeonEnemy.Tick([&](EEE::SpawnSlot enemy, int) {
                assert(enemy == EEE::SpawnSlot::Primary);
                ++dungeonSpawns;
                return true;
            });
        }
    };
    runRoom();
    runRoom();
    assert(dungeonSpawns == 1);
    dungeonEnemy.Unload();
    runRoom();
    assert(dungeonSpawns == 2);
    dungeonEnemy.Defeat();
    dungeonEnemy.Unload();
    runRoom();
    assert(dungeonSpawns == 2);
    dungeonEnemy = {};
    runRoom();
    assert(dungeonSpawns == 3);

    budget.Reset();
    for (int frame = 0; frame < 5000; ++frame) {
        budget.Tick(4, 4, true, [](EEE::SpawnSlot, int attempt) {
            return attempt >= EEE::VisitBudget::MaxAttempts;
        }, EEE::RetryPolicy::UntilTarget);
    }
    assert(budget.Spawned(EEE::SpawnSlot::Primary) == 4);
    assert(budget.Spawned(EEE::SpawnSlot::Secondary) == 4);
    assert(budget.Attempts() == EEE::VisitBudget::MaxAttempts + 8);
    std::cout << "PASS: disabled, mixed and single species, caps, delay, toggle, visit reset and retries\n";
}
