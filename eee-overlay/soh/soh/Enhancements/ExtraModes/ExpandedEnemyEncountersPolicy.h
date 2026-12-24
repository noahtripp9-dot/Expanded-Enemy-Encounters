#pragma once

namespace EEE {
enum class SpawnSlot { Primary, Secondary };
enum class RetryPolicy { Bounded, UntilTarget };
constexpr int MaxDensity = 4;
constexpr int MaxDifficulty = 10;
constexpr int MaxFieldGroups = 4;

constexpr int DifficultyLevel(int level) {
    return level < 1 ? 1 : (level > MaxDifficulty ? MaxDifficulty : level);
}

constexpr int FieldEnemyTarget(int level) {
    return DifficultyLevel(level) < 2 ? 2 : DifficultyLevel(level);
}

constexpr int FieldBossCount(int level) {
    return level < 5 ? 1 : (level < 9 ? 2 : 3);
}

// The first two groups are pairs. The later ones hold up to three enemies.
constexpr int FieldGroupForMember(int index) {
    return index < 4 ? index / 2 : 2 + (index - 4) / 3;
}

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
    int Spawned() const { return primary + secondary; }
    int Spawned(SpawnSlot slot) const { return slot == SpawnSlot::Primary ? primary : secondary; }
    int Attempts() const { return attempts; }

    template <typename TrySpawn>
    void Tick(int requestedPrimary, int requestedSecondary, bool eligible, TrySpawn trySpawn,
              RetryPolicy retry = RetryPolicy::Bounded) {
        const bool wantsPrimary = primary < requestedPrimary && primary < MaxPerType;
        const bool wantsSecondary = secondary < requestedSecondary && secondary < MaxPerType;
        if (!eligible || (!wantsPrimary && !wantsSecondary) ||
            (retry == RetryPolicy::Bounded && attempts >= MaxAttempts)) {
            return;
        }
        if (wait > 0) {
            --wait;
            return;
        }
        const int attempt = attempts++;
        const bool chooseSecondary = wantsSecondary && (!wantsPrimary || attempt % 2 != 0);
        if (trySpawn(chooseSecondary ? SpawnSlot::Secondary : SpawnSlot::Primary, attempt)) {
            ++(chooseSecondary ? secondary : primary);
        }
        wait = RetryDelay;
    }

  private:
    int primary = 0;
    int secondary = 0;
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
