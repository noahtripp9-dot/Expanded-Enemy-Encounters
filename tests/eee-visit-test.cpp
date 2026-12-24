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
static_assert(EEE::FieldEnemyTarget(5) == 10 && EEE::FieldEnemyTarget(20) == 20);
static_assert(EEE::FieldBossCount(4) == 1 && EEE::FieldBossCount(5) == 3);
static_assert(EEE::FieldBossCount(8) == 3 && EEE::FieldBossCount(9) == 5 && EEE::FieldBossCount(10) == 5);
static_assert(sizeof(EEE::Catalog) / sizeof(EEE::RosterEntry) == 59);
static_assert(EEE::CustomIndex(0, 0, 0) == -1);

void TestField() {
    int categories[10]{};
    for (auto entry : EEE::Catalog) {
        ++categories[static_cast<int>(entry.role)];
    }
    const int expected[] = {5, 4, 3, 6, 4, 11, 7, 10, 7, 2};
    for (int index = 0; index < 10; ++index) {
        assert(expected[index] == categories[index]);
    }
    const int quotas[][4] = {{2,0,0,0}, {3,0,0,0}, {4,0,1,0}, {5,0,1,1}, {7,1,1,1},
                              {8,1,1,2}, {9,2,1,2}, {9,2,2,3}, {9,3,2,4}, {9,3,2,6}};
    for (int level = 1; level <= 10; ++level) {
        int population[4]{};
        for (int i = 0; i < EEE::FieldEnemyTarget(level); ++i) {
            const int id = EEE::Residents[i].variant;
            assert(id >= 0 && id < 59 && id != 2);
            int role = static_cast<int>(EEE::Catalog[id].role);
            ++population[role < 3 ? role : 3];
        }
        for (int i = 0; i < 4; ++i) {
            assert(population[i] == quotas[level - 1][i]);
        }
        for (int size = 1; size <= 59; ++size) {
            int counts[59]{};
            const int target = EEE::FieldEnemyTarget(level);
            for (int i = 0; i < target; ++i) {
                ++counts[EEE::CustomIndex(size - 1, i, size)];
            }
            for (int i = 0; i < size; ++i) {
                assert(counts[i] >= target / size && counts[i] <= (target + size - 1) / size);
            }
        }
    }
    const auto site = [](int i) {
        return i < 20 ? EEE::Residents[i] : EEE::Commanders[i - 20];
    };
    for (int i = 0; i < 25; ++i) {
        assert(site(i).variant >= 0 && site(i).variant < 59 && site(i).variant != 2);
        for (int j = 0; j < i; ++j) {
            const int dx = site(i).x - site(j).x, dz = site(i).z - site(j).z;
            assert(dx * dx + dz * dz > 290 * 290);
        }
    }
}

int main() {
    TestField();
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
