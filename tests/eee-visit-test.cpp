#include "ExpandedEnemyEncountersPolicy.h"
#include <cassert>
#include <iostream>
int main() {
    EEE::VisitBudget budget;
    int calls = 0;
    auto success = [&](int attempt) { assert(attempt == budget.Attempts() - 1); ++calls; return true; };
    auto tick = [&](int count, bool allowed, int frames) { for(int i=0;i<frames;++i) budget.Tick(count,allowed,success); };
    tick(0,true,1000); assert(calls==0);
    tick(-10,true,1000); assert(calls==0);
    tick(2,false,1000); assert(calls==0);
    tick(2,true,90); assert(calls==0);
    tick(1,true,1); assert(calls==1 && budget.Spawned()==1);
    tick(1,true,1000); assert(calls==1);
    tick(0,true,1000); assert(calls==1);
    tick(2,true,26); assert(calls==2);
    tick(100,true,1000); assert(calls==2);
    budget.Reset(); assert(budget.Attempts()==0 && budget.Spawned()==0);
    int failures=0;
    for(int i=0;i<2000;++i) budget.Tick(2,true,[&](int){++failures; return false;});
    assert(failures==EEE::VisitBudget::MaxAttempts && budget.Spawned()==0);
    budget.Reset();
    for(int i=0;i<1000;++i) budget.Tick(2,true,[&](int a){return a%2==1;});
    assert(budget.Spawned()==2 && budget.Attempts()==4);
    std::cout << "PASS: default-off, negative values, blocked gameplay, initial delay, "
                 "clamping, cooldown, toggle, visit reset, bounded retries, successful-spawn accounting\n";
}
