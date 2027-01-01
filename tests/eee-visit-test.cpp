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
static_assert(EEE::FieldEnemyTarget(1) == 12);
static_assert(EEE::FieldEnemyTarget(6) == 60);
static_assert(EEE::FieldEnemyTarget(10) == 96);
static_assert(EEE::LargeHeightMismatch(0.0f, -2100.0f, 30.0f));
static_assert(!EEE::LargeHeightMismatch(0.0f, -2100.0f, -2080.0f));
static_assert(!EEE::LargeHeightMismatch(0.0f, -240.0f, 30.0f));
static_assert(!EEE::LargeHeightMismatch(0.0f, 25.0f, -2100.0f));
static_assert(EEE::CastleBoss[0].variant != EEE::CastleBoss[1].variant);
static_assert(EEE::ForestPilot[1].variant >= 0 && EEE::ForestPilot[2].variant < 0);
static_assert(EEE::IcePilot[1].room == 1 && EEE::IcePilot[2].variant < 0);
static_assert(EEE::TombPilot[0].room == 1 && EEE::TombPilot[1].variant < 0);
static_assert(EEE::DefaultActiveLimit == 25);
static_assert(EEE::ActiveLimit(0) == 1);
static_assert(EEE::ActiveLimit(61) == 60);
static_assert(EEE::CanAdmit(24, 1, EEE::DefaultActiveLimit));
static_assert(!EEE::CanAdmit(25, 1, EEE::DefaultActiveLimit));
static_assert(!EEE::CanAdmit(25, 1, 1));
static_assert(EEE::CanAdmit(59, 1, 60));
static_assert(!EEE::CanAdmit(59, 2, 60));
static_assert(!EEE::UniqueVariant(13) && EEE::UniqueVariant(2));
static_assert(EEE::FieldBossCount(1) == 1 && EEE::FieldBossCount(4) == 3 && EEE::FieldBossCount(10) == 5);

template <size_t N>
void TestResidents(const EEE::FieldSite (&sites)[N], bool compact = false) {
    const int fighters[] = {1, 1, 2, 2, 3, 3, 4, 4, 5, 6};
    const int totals[] = {2, 4, 5, 7, 8, 10, 11, 13, 14, 16};
    static_assert(N % EEE::ResidentsPerEngagement == 0);
    for (size_t group = 0; group < N; group += EEE::ResidentsPerEngagement) {
        bool seen[EEE::ResidentsPerEngagement]{};
        int count = 0;
        int available = 0;
        for (int index = 0; index < EEE::ResidentsPerEngagement; ++index) available += sites[group + index].variant >= 0;
        int spawned = 0;
        for (int level = 1; level <= EEE::MaxDifficulty; ++level) {
            assert(EEE::ResidentsAtDifficulty(level, compact) == (compact ? level : totals[level - 1]));
            while (spawned < EEE::ResidentsAtDifficulty(level, compact)) {
                const int slot = EEE::ResidentSlot(spawned++, compact);
                assert(slot >= 0 && slot < EEE::ResidentsPerEngagement && !seen[slot]);
                seen[slot] = true;
                const auto& site = sites[group + slot];
                if (site.variant < 0) {
                    assert(compact && spawned > available);
                    continue;
                }
                assert(site.variant < static_cast<int>(sizeof(EEE::Catalog) / sizeof(EEE::Catalog[0])));
                assert(site.room >= -1 && site.footprint >= 40 && site.footprint <= 90);
                assert(EEE::IsFighter(site.variant) == EEE::FighterSlot(slot));
                count += EEE::IsFighter(site.variant);
            }
            const int effective = level < available ? level : available;
            assert(count == fighters[effective - 1]);
        }
    }
}

int main() {
    TestResidents(EEE::Residents);
    TestResidents(EEE::RiverResidents);
    TestResidents(EEE::ValleyResidents);
    TestResidents(EEE::LakeResidents);
    TestResidents(EEE::TrailResidents, true);
    TestResidents(EEE::KokiriResidents, true);
    TestResidents(EEE::WoodsResidents, true);
    TestResidents(EEE::FountainResidents, true);
    TestResidents(EEE::CraterResidents, true);
    TestResidents(EEE::WastelandResidents);
    TestResidents(EEE::RuinsResidents, true);
    TestResidents(EEE::GraveResidents, true);
    TestResidents(EEE::MeadowResidents, true);
    TestResidents(EEE::ColossusResidents);

    assert(EEE::RetryLiveRemoval(false, false, true, false, 3, 0));
    assert(!EEE::RetryLiveRemoval(false, false, true, true, 3, 0));
    assert(!EEE::RetryLiveRemoval(false, false, true, false, 0, 0));
    assert(!EEE::RetryLiveRemoval(false, true, true, false, 3, 0));
    assert(!EEE::RetryLiveRemoval(true, false, true, false, 3, 0));
    assert(!EEE::RetryLiveRemoval(false, false, false, false, 3, 0));
    assert(!EEE::RetryLiveRemoval(false, false, true, false, 3, 4));

    EEE::PursuitProgress progress;
    assert(!progress.Observe(500.0f));
    for (int frame = 0; frame < 51; ++frame) assert(!progress.Observe(490.0f));
    assert(progress.Observe(490.0f));
    assert(!progress.Observe(450.0f));
    for (int frame = 0; frame < 100; ++frame) assert(!progress.Observe(420.0f - frame * 3.0f));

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
