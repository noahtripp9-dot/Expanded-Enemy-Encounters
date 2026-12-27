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
static_assert(EEE::FieldEnemyTarget(0) == 12);
static_assert(EEE::FieldEnemyTarget(1) == 12);
static_assert(EEE::FieldEnemyTarget(6) == 48 && EEE::FieldEnemyTarget(10) == 76);
static_assert(EEE::FieldBossCount(3) == 1 && EEE::FieldBossCount(4) == 3);
static_assert(EEE::FieldBossCount(5) == 3 && EEE::FieldBossCount(6) == 5);
static_assert(EEE::MajorEncounterMembers(1)==2 && EEE::MajorEncounterMembers(10)==16);
static_assert(EEE::EncounterMembers(1,10)==10 && EEE::EncounterMembers(0,10)==16);
static_assert(EEE::CanTraverse(51,EEE::Traversal::Jump));
static_assert(!EEE::CanTraverse(9,EEE::Traversal::Jump));
static_assert(!EEE::CanTraverse(56,EEE::Traversal::Drop));
static_assert(EEE::ActorCost(53) == 8 && EEE::ActorCost(18) == 3);
static_assert(!EEE::UniqueVariant(13) && EEE::UniqueVariant(2) && !EEE::UniqueVariant(51));

void TestField() {
    int previous=0;
    for(int level=1;level<=10;++level) {
        int active=0;
        for(int region=0;region<6;++region) {
            const int count=EEE::EncounterMembers(region,level);
            assert(count>=2 && count<=16);
            for(int slot=0;slot<count;++slot) {
                const auto a=EEE::FormationSite(region,slot,count);
                assert(a.variant>=0 && a.variant<59 && a.variant!=2);
                // Paired guards face the approach and mirror about the anchor.
                if(slot%2==1) {
                    const auto b=EEE::FormationSite(region,slot-1);
                    assert(a.yaw==b.yaw);
                    assert((a.x-b.x)*(a.x-b.x)+(a.z-b.z)*(a.z-b.z)>200*200);
                }
                ++active;
            }
        }
        assert(active==EEE::FieldEnemyTarget(level) && active>=previous);previous=active;
        for(int variants=1;variants<=59;++variants) {
            int counts[59]{};
            for(int i=0;i<active;++i) ++counts[EEE::CustomIndex(0,i,variants)];
            for(int i=1;i<variants;++i) assert(counts[i]-counts[0]>=-1 && counts[i]-counts[0]<=1);
        }
    }
    for(const auto& site:EEE::Residents) {
        assert(site.encounter>=0 && site.encounter<6 && site.slot>=0 && site.slot<16);
        const auto& e=EEE::FieldEncounters[site.encounter];
        assert((site.x-e.x)*(site.x-e.x)+(site.z-e.z)*(site.z-e.z)<1200*1200);
    }
    // A blocked direct edge must select the available detour, never the forbidden edge.
    const float edges[5][5]={{-1,1,4,-1,-1},{1,-1,-1,1,-1},{4,-1,-1,4,-1},
                             {-1,1,4,-1,-1},{-1,-1,-1,-1,-1}};
    const auto cost=[&](int a,int b){return edges[a][b];};
    const auto heuristic=[](int,int){return 0.0f;};
    assert(EEE::RouteNext<5>(0,3,cost,heuristic)==1);
    assert(EEE::RouteNext<5>(0,4,cost,heuristic)==-1);
    assert(EEE::RouteNext<5>(2,2,cost,heuristic)==2);
    // Capability/obstacle filtering can disconnect the cheap path and select a legal alternative.
    assert(EEE::RouteNext<5>(0,3,[&](int a,int b){return a==1 || b==1 ? -1.0f:edges[a][b];},heuristic)==2);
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
