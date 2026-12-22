#pragma once

namespace EEE {
// Visit budget counts successes, not surviving actors. Toggling the option or killing an
// enemy cannot refill it. Failed placement/spawns consume a separate bounded attempt budget.
class VisitBudget {
  public:
    static constexpr int MaxExtras = 2;
    static constexpr int MaxAttempts = 24;
    static constexpr int Delay = 90;
    static constexpr int RetryDelay = 25;

    void Reset() { *this = VisitBudget{}; }
    int Spawned() const { return spawned; }
    int Attempts() const { return attempts; }

    template <typename TrySpawn>
    void Tick(int requested, bool eligible, TrySpawn trySpawn) {
        const int target = requested < 0 ? 0 : requested > MaxExtras ? MaxExtras : requested;
        if (!eligible || spawned >= target || attempts >= MaxAttempts) {
            return;
        }
        if (wait > 0) {
            --wait;
            return;
        }
        const int attempt = attempts++;
        if (trySpawn(attempt)) {
            ++spawned;
        }
        wait = RetryDelay;
    }

  private:
    int spawned = 0;
    int attempts = 0;
    int wait = Delay;
};
}
