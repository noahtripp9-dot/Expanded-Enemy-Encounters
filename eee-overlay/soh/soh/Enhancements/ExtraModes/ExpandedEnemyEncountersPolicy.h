#pragma once

namespace EEE {
enum class SpawnSlot { Primary, Secondary };
enum class RetryPolicy { Bounded, UntilTarget };
constexpr int MaxDensity = 4;
constexpr int MaxDifficulty = 10;
constexpr int MaxFieldResidents = 20;
constexpr int MaxFieldBosses = 5;

constexpr int DifficultyLevel(int level) {
    return level < 1 ? 1 : (level > MaxDifficulty ? MaxDifficulty : level);
}

// A prefix keeps every earlier warrior and adds new members to authored formations.
constexpr int FieldEnemyTarget(int level) {
    constexpr int targets[] = {2, 3, 5, 7, 10, 12, 14, 16, 18, 20};
    return targets[DifficultyLevel(level) - 1];
}

constexpr int FieldBossCount(int level) {
    return level < 5 ? 1 : (level < 9 ? 3 : 5);
}

enum class Role { Armed, Elite, Secondary, Heavy, Ranged, Swarm, Aquatic, Trap, Invisible, Special };

struct RosterEntry {
    const char* name;
    Role role;
};

// IDs follow the pinned roster and the existing Custom Presets save keys.
// Check the names before adopting any future upstream reorder.
constexpr RosterEntry Catalog[] = {
    {"Anubis", Role::Ranged},
    {"Armos", Role::Heavy},
    {"Arwing", Role::Special},
    {"Baby Dodongo", Role::Swarm},
    {"Bari", Role::Aquatic},
    {"Beamos", Role::Ranged},
    {"Big Skulltula", Role::Trap},
    {"Stalchild (Big)", Role::Heavy},
    {"Biri", Role::Aquatic},
    {"Iron Knuckle (Black)", Role::Elite},
    {"Blue Tektite", Role::Swarm},
    {"Bubble", Role::Special},
    {"Club Moblin", Role::Elite},
    {"Dark Link", Role::Elite},
    {"Dinolfos", Role::Armed},
    {"Dodongo", Role::Heavy},
    {"Fire Keese", Role::Swarm},
    {"Floor Tile", Role::Trap},
    {"Floormaster", Role::Trap},
    {"Flying Peahat", Role::Heavy},
    {"Flying Pot", Role::Trap},
    {"Freezard", Role::Ranged},
    {"Gerudo Fighter", Role::Armed},
    {"Gibdo", Role::Heavy},
    {"Gohma Larva", Role::Swarm},
    {"Guay", Role::Swarm},
    {"Ice Keese", Role::Swarm},
    {"Invisible Fire Keese", Role::Invisible},
    {"Invisible Floormaster", Role::Invisible},
    {"Invisible Ice Keese", Role::Invisible},
    {"Invisible Keese", Role::Invisible},
    {"Invisible Redead", Role::Invisible},
    {"Invisible Skulltula", Role::Invisible},
    {"Invisible Stalfos", Role::Invisible},
    {"Keese", Role::Swarm},
    {"Large Deku Baba", Role::Trap},
    {"Like-Like", Role::Trap},
    {"Lizalfos", Role::Armed},
    {"Mad Scrub", Role::Ranged},
    {"Wolfos (Normal)", Role::Secondary},
    {"Peahat Larva", Role::Swarm},
    {"Redead", Role::Heavy},
    {"Red Tektite", Role::Swarm},
    {"Shabom", Role::Aquatic},
    {"Shell Blade", Role::Aquatic},
    {"Skulltula", Role::Trap},
    {"Skull Kid", Role::Secondary},
    {"Small Deku Baba", Role::Trap},
    {"Stalchild (Small)", Role::Swarm},
    {"Spear Moblin", Role::Armed},
    {"Spike", Role::Aquatic},
    {"Stalfos", Role::Armed},
    {"Stinger", Role::Aquatic},
    {"Tailpasaran", Role::Aquatic},
    {"Torch Slug", Role::Swarm},
    {"Wallmaster", Role::Trap},
    {"Iron Knuckle (White)", Role::Elite},
    {"Wolfos (White)", Role::Secondary},
    {"Withered Deku Baba", Role::Trap},
};

struct FieldSite {
    const char* territory;
    int x, y, z, yaw;
    int variant;
};

constexpr FieldSite Residents[] = {
    {"Forest approach", 4180, -158, 7640, 9728, 49}, // Spear Moblin
    {"Forest approach", 3820, -154, 7500, 9728, 51}, // Stalfos
    {"Castle road", -250, 0, 1700, 32767, 51}, // Stalfos
    {"Castle road", 95, 1, 1780, 32767, 51}, // Stalfos
    {"Ranch perimeter", 120, 225, 5950, 4096, 39}, // Wolfos (Normal)
    {"Valley approach", -4570, -135, 8330, -13056, 22}, // Gerudo Fighter
    {"Valley approach", -4450, -115, 8700, -13056, 25}, // Guay
    {"Lake road", -2300, -356, 10300, 0, 37}, // Lizalfos
    {"Lake road", -2650, -344, 10400, 0, 14}, // Dinolfos
    {"Castle road", -525, 0, 1900, 32767, 9}, // Iron Knuckle (Black)
    {"Kakariko approach", 2250, 72, 2770, 8960, 49}, // Spear Moblin
    {"Lake road", -2070, -406, 10600, 0, 42}, // Red Tektite
    {"Kakariko approach", 1980, 22, 2530, 8960, 51}, // Stalfos
    {"Valley approach", -4810, -158, 8640, -13056, 12}, // Club Moblin
    {"Forest approach", 3520, -178, 7650, 9728, 38}, // Mad Scrub
    {"Ranch perimeter", 130, 181, 6300, 4096, 57}, // Wolfos (White)
    {"Castle road", -700, 0, 1600, 32767, 56}, // Iron Knuckle (White)
    {"Ranch perimeter", 470, 269, 5960, 4096, 25}, // Guay
    {"Ranch perimeter", 490, 228, 6300, 4096, 42}, // Red Tektite
    {"Kakariko approach", 2460, 33, 2460, 8960, 25}, // Guay
};

constexpr FieldSite Commanders[] = {
    {"East of Lon Lon Ranch", -850, 180, 5700, 0, 9}, // Iron Knuckle (Black)
    {"Northern plain", 1000, 1, 2200, 0, 56}, // Iron Knuckle (White)
    {"Western lowlands", -4300, -300, 1850, 0, 22}, // Gerudo Fighter
    {"Eastern hills", 2100, 390, 4700, 0, 12}, // Club Moblin
    {"Southern grasslands", -2100, -500, 11700, 0, 14}, // Dinolfos
};

static_assert(sizeof(Residents) / sizeof(FieldSite) == MaxFieldResidents);
static_assert(sizeof(Commanders) / sizeof(FieldSite) == MaxFieldBosses);

constexpr int CustomIndex(int cursor, int member, int variants) {
    return variants > 0 ? (cursor + member) % variants : -1;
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
