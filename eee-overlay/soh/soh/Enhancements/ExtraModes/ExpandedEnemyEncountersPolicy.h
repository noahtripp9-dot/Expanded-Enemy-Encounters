#pragma once

namespace EEE {
enum class Enemy { Stalfos, Wolfos };
enum class RetryPolicy { Bounded, UntilTarget };
constexpr int MaxDensity = 4;

constexpr int CountAtDensity(bool enabled, int density, int locationCap) {
    if (!enabled || locationCap <= 0) {
        return 0;
    }
    const int level = density < 1 ? 1 : (density > MaxDensity ? MaxDensity : density);
    return level < locationCap ? level : locationCap;
}

// Visit budget counts successes, not surviving actors. Toggling the option or killing an
// enemy cannot refill it. Failed placement/spawns consume a separate bounded attempt budget.
class VisitBudget {
  public:
    static constexpr int MaxPerType = MaxDensity;
    static constexpr int MaxAttempts = 24;
    static constexpr int Delay = 90;
    static constexpr int RetryDelay = 25;

    void Reset() { *this = VisitBudget{}; }
    int Spawned() const { return stalfos + wolfos; }
    int Spawned(Enemy enemy) const { return enemy == Enemy::Stalfos ? stalfos : wolfos; }
    int Attempts() const { return attempts; }

    template <typename TrySpawn>
    void Tick(int requestedStalfos, int requestedWolfos, bool eligible, TrySpawn trySpawn,
              RetryPolicy retry = RetryPolicy::Bounded) {
        const bool wantsStalfos = stalfos < requestedStalfos && stalfos < MaxPerType;
        const bool wantsWolfos = wolfos < requestedWolfos && wolfos < MaxPerType;
        if (!eligible || (!wantsStalfos && !wantsWolfos) ||
            (retry == RetryPolicy::Bounded && attempts >= MaxAttempts)) {
            return;
        }
        if (wait > 0) {
            --wait;
            return;
        }
        const int attempt = attempts++;
        const bool chooseWolfos = wantsWolfos && (!wantsStalfos || attempt % 2 != 0);
        if (trySpawn(chooseWolfos ? Enemy::Wolfos : Enemy::Stalfos, attempt)) {
            ++(chooseWolfos ? wolfos : stalfos);
        }
        wait = RetryDelay;
    }

  private:
    int stalfos = 0;
    int wolfos = 0;
    int attempts = 0;
    int wait = Delay;
};

class DungeonStalfos {
  public:
    void Defeat() { defeated = true; }
    void Unload() {
        if (!defeated) {
            budget.Reset();
        }
    }
    int Attempts() const { return budget.Attempts(); }

    template <typename TrySpawn>
    void Tick(TrySpawn trySpawn) {
        budget.Tick(1, 0, !defeated, trySpawn);
    }

  private:
    VisitBudget budget;
    bool defeated = false;
};
}
