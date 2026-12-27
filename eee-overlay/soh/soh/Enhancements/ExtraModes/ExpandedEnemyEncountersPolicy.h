#pragma once

namespace EEE {
enum class SpawnSlot { Primary, Secondary };
enum class RetryPolicy { Bounded, UntilTarget };
constexpr int MaxDensity = 4;
constexpr int MaxDifficulty = 10;
constexpr int MaxFieldResidents = 60;
constexpr int MaxFieldBosses = 5;

constexpr int DifficultyLevel(int level) {
    return level < 1 ? 1 : (level > MaxDifficulty ? MaxDifficulty : level);
}

constexpr int EngagementCount = 6;
constexpr int FighterLimit = 6;
constexpr int DefaultActiveLimit = 25;
constexpr int MaxActiveLimit = 60;
constexpr int ActiveLimit(int value) {
    return value < 1 ? 1 : (value > MaxActiveLimit ? MaxActiveLimit : value);
}
constexpr bool CanAdmit(int reserved, int cost, int limit) {
    return reserved + cost <= ActiveLimit(limit);
}
constexpr bool FighterSlot(int slot) {
    return slot == 0 || slot == 2 || slot == 4 || slot == 6 || slot == 8 || slot == 9;
}
constexpr int FieldEnemyTarget(int level) {
    return EngagementCount * DifficultyLevel(level);
}

constexpr int FieldBossCount(int level) {
    return level < 4 ? 1 : (level < 6 ? 3 : 5);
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

constexpr bool IsFighter(int variant) {
    return Catalog[variant].role == Role::Armed || Catalog[variant].role == Role::Elite ||
           variant == 7 || variant == 23 || variant == 31 || variant == 33 ||
           variant == 41 || variant == 46 || variant == 48;
}

struct FieldSite {
    const char* territory;
    int x, y, z, yaw;
    int variant;
};

constexpr FieldSite Residents[] = {
    {"Forest approach", 4180, -158, 7640, 9728, 51},
    {"Forest approach", 3820, -154, 7500, 9728, 38},
    {"Forest approach", 3520, -178, 7650, 9728, 51},
    {"Forest approach", 3910, -160, 7700, 9728, 16},
    {"Forest approach", 3720, -151, 7320, 9728, 49},
    {"Forest approach", 4480, -153, 7510, 9728, 39},
    {"Forest approach", 4290, -104, 7130, 9728, 51},
    {"Forest approach", 3530, -198, 7890, 9728, 25},
    {"Forest approach", 3530, -148, 7130, 9728, 49},
    {"Forest approach", 4100, -86, 6940, 9728, 51},
    {"Castle road", -250, 0, 1700, 32767, 51},
    {"Castle road", 95, 1, 1780, 32767, 3},
    {"Castle road", -525, 0, 1900, 32767, 51},
    {"Castle road", -700, 0, 1600, 32767, 16},
    {"Castle road", -70, 0, 2080, 32767, 49},
    {"Castle road", 100, 1, 2050, 32767, 42},
    {"Castle road", -260, 0, 2280, 32767, 9},
    {"Castle road", 290, 0, 1860, 32767, 25},
    {"Castle road", -280, 0, 2430, 32767, 51},
    {"Castle road", -850, 0, 1860, 32767, 49},
    {"Ranch perimeter", 120, 225, 5950, 4096, 51},
    {"Ranch perimeter", 130, 181, 6300, 4096, 39},
    {"Ranch perimeter", 470, 269, 5960, 4096, 49},
    {"Ranch perimeter", 490, 228, 6300, 4096, 25},
    {"Ranch perimeter", 260, 279, 5680, 4096, 51},
    {"Ranch perimeter", -120, 187, 6060, 4096, 42},
    {"Ranch perimeter", 830, 303, 6060, 4096, 56},
    {"Ranch perimeter", 640, 328, 5680, 4096, 57},
    {"Ranch perimeter", -120, 138, 6440, 4096, 49},
    {"Ranch perimeter", -120, 236, 5680, 4096, 51},
    {"Valley approach", -4570, -135, 8330, -13056, 22},
    {"Valley approach", -4450, -115, 8700, -13056, 39},
    {"Valley approach", -4810, -158, 8640, -13056, 22},
    {"Valley approach", -4830, -165, 8270, -13056, 25},
    {"Valley approach", -4640, -134, 8840, -13056, 49},
    {"Valley approach", -4260, -101, 8270, -13056, 42},
    {"Valley approach", -4640, -147, 8080, -13056, 12},
    {"Valley approach", -5020, -187, 8460, -13056, 16},
    {"Valley approach", -5020, -184, 8840, -13056, 22},
    {"Valley approach", -4450, -109, 9030, -13056, 49},
    {"Lake road", -2300, -356, 10300, 0, 37},
    {"Lake road", -2650, -344, 10400, 0, 42},
    {"Lake road", -2070, -406, 10600, 0, 14},
    {"Lake road", -2440, -365, 10460, 0, 16},
    {"Lake road", -2630, -374, 10650, 0, 37},
    {"Lake road", -2440, -410, 10840, 0, 15},
    {"Lake road", -2060, -368, 10270, 0, 14},
    {"Lake road", -2440, -320, 10080, 0, 25},
    {"Lake road", -2820, -317, 10270, 0, 37},
    {"Lake road", -2060, -435, 10840, 0, 14},
    {"Kakariko approach", 2250, 72, 2770, 8960, 49},
    {"Kakariko approach", 1980, 22, 2530, 8960, 38},
    {"Kakariko approach", 2460, 33, 2460, 8960, 51},
    {"Kakariko approach", 2210, 37, 2560, 8960, 25},
    {"Kakariko approach", 2020, 58, 2750, 8960, 49},
    {"Kakariko approach", 2590, 84, 2750, 8960, 16},
    {"Kakariko approach", 2400, 105, 2940, 8960, 9},
    {"Kakariko approach", 2210, -22, 2180, 8960, 42},
    {"Kakariko approach", 1830, -11, 2370, 8960, 51},
    {"Kakariko approach", 2780, 64, 2560, 8960, 49},
};

// Pilot slots sampled against the staged collision. Runtime floor and occupancy checks still apply.
constexpr FieldSite RiverResidents[] = {
    {"River lower bank", -1475, 100, 245, 0, 37},
    {"River lower bank", -1145, 100, -250, 0, 25},
    {"River lower bank", -1695, 100, -250, 0, 37},
    {"River lower bank", -1475, 100, 740, 0, 42},
    {"River lower bank", -1420, 101, -85, 0, 51},
    {"River lower bank", -1695, 100, 25, 0, 16},
    {"River lower bank", -1585, 100, 520, 0, 14},
    {"River lower bank", -1695, 100, 300, 0, 25},
    {"River lower bank", -1530, 100, 80, 0, 37},
    {"River lower bank", -1475, 100, -250, 0, 51},
    {"River upper terrace", 660, 570, -570, 16384, 37},
    {"River upper terrace", 825, 570, -1120, 16384, 25},
    {"River upper terrace", 330, 570, -240, 16384, 37},
    {"River upper terrace", 990, 570, -460, 16384, 42},
    {"River upper terrace", 550, 570, -350, 16384, 51},
    {"River upper terrace", 770, 570, -350, 16384, 16},
    {"River upper terrace", 880, 570, -625, 16384, 14},
    {"River upper terrace", 385, 570, -350, 16384, 25},
    {"River upper terrace", 495, 570, -460, 16384, 37},
    {"River upper terrace", 495, 570, -240, 16384, 51},
};
static_assert(sizeof(RiverResidents) / sizeof(FieldSite) == 2 * MaxDifficulty);

constexpr FieldSite ValleyResidents[] = {
    {"Valley east shoulder", 890, 38, -410, 16384, 22},
    {"Valley east shoulder", 505, 32, -795, 16384, 25},
    {"Valley east shoulder", 1220, 33, -135, 16384, 22},
    {"Valley east shoulder", 725, 34, -25, 16384, 39},
    {"Valley east shoulder", 890, 94, -795, 16384, 51},
    {"Valley east shoulder", 615, 43, -520, 16384, 25},
    {"Valley east shoulder", 945, 32, -135, 16384, 22},
    {"Valley east shoulder", 1110, 38, -355, 16384, 16},
    {"Valley east shoulder", 725, 34, -245, 16384, 22},
    {"Valley east shoulder", 725, 65, -685, 16384, 51},
    {"Valley west approach", -2280, 120, -435, -16384, 22},
    {"Valley west approach", -3050, 204, -270, -16384, 25},
    {"Valley west approach", -1565, 27, -765, -16384, 22},
    {"Valley west approach", -1730, 86, -160, -16384, 39},
    {"Valley west approach", -2610, 147, -215, -16384, 51},
    {"Valley west approach", -1950, 83, -655, -16384, 25},
    {"Valley west approach", -2060, 121, -160, -16384, 22},
    {"Valley west approach", -1565, 46, -435, -16384, 16},
    {"Valley west approach", -2830, 178, -435, -16384, 22},
    {"Valley west approach", -1895, 94, -380, -16384, 51},
};
static_assert(sizeof(ValleyResidents) / sizeof(FieldSite) == 2 * MaxDifficulty);

constexpr FieldSite Commanders[] = {
    {"East of Lon Lon Ranch", -850, 180, 5700, 0, 9}, // Iron Knuckle (Black)
    {"Northern plain", 1000, 1, 2200, 0, 56}, // Iron Knuckle (White)
    {"Western lowlands", -4300, -300, 1850, 0, 22}, // Gerudo Fighter
    {"Eastern hills", 2100, 390, 4700, 0, 12}, // Club Moblin
    {"Southern grasslands", -2100, -500, 11700, 0, 14}, // Dinolfos
};

static_assert(sizeof(Residents) / sizeof(FieldSite) == MaxFieldResidents);
static_assert(sizeof(Commanders) / sizeof(FieldSite) == MaxFieldBosses);


constexpr int ActorCost(int variant) {
    return variant == 53 ? 8 : (variant == 18 || variant == 28 ? 3 : (variant == 0 ? 2 : 1));
}
constexpr bool UniqueVariant(int variant) { return variant == 2; }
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
