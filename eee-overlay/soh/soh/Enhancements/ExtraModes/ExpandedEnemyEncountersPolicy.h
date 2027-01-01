#pragma once

namespace EEE {
enum class SpawnSlot { Primary, Secondary };
enum class RetryPolicy { Bounded, UntilTarget };
constexpr int MaxDensity = 4;
constexpr int MaxDifficulty = 10;
constexpr int ResidentsPerEngagement = 16;
constexpr int MaxFieldBosses = 5;

constexpr int DifficultyLevel(int level) {
    return level < 1 ? 1 : (level > MaxDifficulty ? MaxDifficulty : level);
}

constexpr int EngagementCount = 6;
constexpr int MaxFieldResidents = EngagementCount * ResidentsPerEngagement;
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
// The original ten posts keep their slot IDs. This order interleaves the six new monster posts.
constexpr int ResidentUnlockOrder[] = {0, 1, 3, 5, 2, 7, 10, 4, 11, 12, 6, 13, 14, 8, 9, 15};
constexpr int ResidentsAtDifficulty(int level, bool compact = false) {
    constexpr int counts[] = {2, 4, 5, 7, 8, 10, 11, 13, 14, 16};
    return compact ? DifficultyLevel(level) : counts[DifficultyLevel(level) - 1];
}
constexpr int ResidentSlot(int rank, bool compact) {
    return compact ? rank : ResidentUnlockOrder[rank];
}
constexpr int FieldEnemyTarget(int level) {
    return EngagementCount * ResidentsAtDifficulty(level);
}

constexpr bool RetryLiveRemoval(bool sceneLeaving, bool unloading, bool initialized, bool defeated,
                                int health, int priorRemovals) {
    return !sceneLeaving && !unloading && initialized && !defeated && health > 0 && priorRemovals < 4;
}

struct PursuitProgress {
    float bestDistance = -1.0f;
    int stalledFrames = 0;

    constexpr bool Observe(float distance) {
        if (bestDistance < 0.0f || distance < bestDistance - 38.0f) {
            bestDistance = distance;
            stalledFrames = 0;
        } else if (stalledFrames < 52) {
            ++stalledFrames;
        }
        return stalledFrames >= 52;
    }
};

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
    int room = -1;
    int footprint = 90;
};

constexpr FieldSite Residents[] = {
    {"Forest approach", 4180, -158, 7640, 9728, 51},
    {"Forest approach", 3820, -154, 7500, 9728, 39},
    {"Forest approach", 3520, -178, 7650, 9728, 51},
    {"Forest approach", 3910, -160, 7700, 9728, 25},
    {"Forest approach", 3720, -151, 7320, 9728, 49},
    {"Forest approach", 4480, -153, 7510, 9728, 47},
    {"Forest approach", 4290, -104, 7130, 9728, 51},
    {"Forest approach", 3530, -198, 7890, 9728, 39},
    {"Forest approach", 3530, -148, 7130, 9728, 49},
    {"Forest approach", 4100, -86, 6940, 9728, 51},
    {"Forest approach", 4440, -160, 7910, 9728, 34},
    {"Forest approach", 3765, -104, 6910, 9728, 38},
    {"Forest approach", 4015, -143, 7260, 9728, 39},
    {"Forest approach", 4490, -56, 6910, 9728, 25},
    {"Forest approach", 4240, -148, 7385, 9728, 35},
    {"Forest approach", 3490, -160, 7410, 9728, 39},

    {"Castle road", -250, 0, 1700, 32767, 51},
    {"Castle road", 95, 1, 1780, 32767, 42},
    {"Castle road", -525, 0, 1900, 32767, 51},
    {"Castle road", -700, 0, 1600, 32767, 25},
    {"Castle road", -70, 0, 2080, 32767, 49},
    {"Castle road", 100, 1, 2050, 32767, 34},
    {"Castle road", -260, 0, 2280, 32767, 9},
    {"Castle road", 290, 0, 1860, 32767, 42},
    {"Castle road", -280, 0, 2430, 32767, 51},
    {"Castle road", -850, 0, 1860, 32767, 49},
    {"Castle road", -880, 0, 2445, 32767, 25},
    {"Castle road", 320, 0, 2445, 32767, 39},
    {"Castle road", -605, 0, 2245, 32767, 42},
    {"Castle road", 20, 1, 2395, 32767, 34},
    {"Castle road", 320, 0, 1570, 32767, 25},
    {"Castle road", -880, 0, 2145, 32767, 39},

    {"Ranch perimeter", 120, 225, 5950, 4096, 51},
    {"Ranch perimeter", 130, 181, 6300, 4096, 25},
    {"Ranch perimeter", 470, 269, 5960, 4096, 49},
    {"Ranch perimeter", 490, 228, 6300, 4096, 39},
    {"Ranch perimeter", 260, 279, 5680, 4096, 51},
    {"Ranch perimeter", -120, 187, 6060, 4096, 25},
    {"Ranch perimeter", 830, 303, 6060, 4096, 56},
    {"Ranch perimeter", 640, 328, 5680, 4096, 42},
    {"Ranch perimeter", -120, 138, 6440, 4096, 49},
    {"Ranch perimeter", -120, 236, 5680, 4096, 51},
    {"Ranch perimeter", 850, 339, 5800, 4096, 25},
    {"Ranch perimeter", 450, 294, 5750, 4096, 39},
    {"Ranch perimeter", 75, 246, 5750, 4096, 34},
    {"Ranch perimeter", -75, 166, 6250, 4096, 42},
    {"Ranch perimeter", 650, 304, 5875, 4096, 25},
    {"Ranch perimeter", -75, 214, 5875, 4096, 39},

    {"Valley approach", -4570, -135, 8330, -13056, 22},
    {"Valley approach", -4450, -115, 8700, -13056, 42},
    {"Valley approach", -4810, -158, 8640, -13056, 22},
    {"Valley approach", -4830, -165, 8270, -13056, 39},
    {"Valley approach", -4640, -134, 8840, -13056, 49},
    {"Valley approach", -4260, -101, 8270, -13056, 25},
    {"Valley approach", -4640, -147, 8080, -13056, 12},
    {"Valley approach", -5020, -187, 8460, -13056, 42},
    {"Valley approach", -5020, -184, 8840, -13056, 22},
    {"Valley approach", -4450, -109, 9030, -13056, 49},
    {"Valley approach", -4825, -156, 9050, -13056, 34},
    {"Valley approach", -4375, -118, 8050, -13056, 25},
    {"Valley approach", -4925, -179, 8050, -13056, 39},
    {"Valley approach", -5050, -182, 9050, -13056, 42},
    {"Valley approach", -4600, -134, 8550, -13056, 34},
    {"Valley approach", -5050, -189, 8650, -13056, 25},

    {"Lake road", -2300, -356, 10300, 0, 37},
    {"Lake road", -2650, -344, 10400, 0, 10},
    {"Lake road", -2070, -406, 10600, 0, 14},
    {"Lake road", -2440, -365, 10460, 0, 25},
    {"Lake road", -2630, -374, 10650, 0, 37},
    {"Lake road", -2440, -410, 10840, 0, 42},
    {"Lake road", -2060, -368, 10270, 0, 14},
    {"Lake road", -2440, -320, 10080, 0, 10},
    {"Lake road", -2820, -317, 10270, 0, 37},
    {"Lake road", -2060, -435, 10840, 0, 14},
    {"Lake road", -2850, -383, 10850, 0, 25},
    {"Lake road", -2700, -298, 10050, 0, 39},
    {"Lake road", -2175, -335, 10050, 0, 42},
    {"Lake road", -2850, -348, 10550, 0, 34},
    {"Lake road", -2300, -397, 10650, 0, 25},
    {"Lake road", -2650, -396, 10850, 0, 10},

    {"Kakariko approach", 2250, 72, 2770, 8960, 49},
    {"Kakariko approach", 1980, 22, 2530, 8960, 42},
    {"Kakariko approach", 2460, 33, 2460, 8960, 51},
    {"Kakariko approach", 2210, 37, 2560, 8960, 25},
    {"Kakariko approach", 2020, 58, 2750, 8960, 49},
    {"Kakariko approach", 2590, 84, 2750, 8960, 34},
    {"Kakariko approach", 2400, 105, 2940, 8960, 9},
    {"Kakariko approach", 2210, -22, 2180, 8960, 42},
    {"Kakariko approach", 1830, -11, 2370, 8960, 51},
    {"Kakariko approach", 2780, 64, 2560, 8960, 49},
    {"Kakariko approach", 2750, 0, 2150, 8960, 39},
    {"Kakariko approach", 1800, 94, 2950, 8960, 42},
    {"Kakariko approach", 2800, 124, 2950, 8960, 25},
    {"Kakariko approach", 2475, -14, 2150, 8960, 16},
    {"Kakariko approach", 1950, -19, 2150, 8960, 34},
    {"Kakariko approach", 1800, 35, 2675, 8960, 42},
};

// Pilot slots sampled against the staged collision. Runtime floor and occupancy checks still apply.
constexpr FieldSite RiverResidents[] = {
    {"River lower bank", -1475, 100, 245, 0, 37},
    {"River lower bank", -1145, 100, -250, 0, 10},
    {"River lower bank", -1695, 100, -250, 0, 37},
    {"River lower bank", -1475, 100, 740, 0, 25},
    {"River lower bank", -1420, 101, -85, 0, 51},
    {"River lower bank", -1695, 100, 25, 0, 10},
    {"River lower bank", -1585, 100, 520, 0, 14},
    {"River lower bank", -1695, 100, 300, 0, 42},
    {"River lower bank", -1530, 100, 80, 0, 37},
    {"River lower bank", -1475, 100, -250, 0, 51},
    {"River lower bank", -1720, 100, 490, 0, 25},
    {"River lower bank", -1245, 101, -100, 0, 10},
    {"River lower bank", -1595, 100, -125, 0, 34},
    {"River lower bank", -1620, 100, 675, 0, 39},
    {"River lower bank", -1470, 100, 400, 0, 25},
    {"River lower bank", -1320, 100, -250, 0, 10},

    {"River upper terrace", 660, 570, -570, 16384, 37},
    {"River upper terrace", 825, 570, -1120, 16384, 39},
    {"River upper terrace", 330, 570, -240, 16384, 37},
    {"River upper terrace", 990, 570, -460, 16384, 10},
    {"River upper terrace", 550, 570, -350, 16384, 51},
    {"River upper terrace", 770, 570, -350, 16384, 25},
    {"River upper terrace", 880, 570, -625, 16384, 14},
    {"River upper terrace", 385, 570, -350, 16384, 38},
    {"River upper terrace", 495, 570, -460, 16384, 37},
    {"River upper terrace", 495, 570, -240, 16384, 51},
    {"River upper terrace", 805, 570, -495, 16384, 10},
    {"River upper terrace", 605, 570, -170, 16384, 39},
    {"River upper terrace", 680, 570, -445, 16384, 25},
    {"River upper terrace", 755, 570, -1020, 16384, 34},
    {"River upper terrace", 405, 570, -145, 16384, 25},
    {"River upper terrace", 880, 570, -395, 16384, 10},
};
static_assert(sizeof(RiverResidents) / sizeof(FieldSite) == 2 * ResidentsPerEngagement);

constexpr FieldSite ValleyResidents[] = {
    {"Valley east shoulder", 890, 38, -410, 16384, 22},
    {"Valley east shoulder", 505, 32, -795, 16384, 25},
    {"Valley east shoulder", 1220, 33, -135, 16384, 22},
    {"Valley east shoulder", 725, 34, -25, 16384, 42},
    {"Valley east shoulder", 890, 94, -795, 16384, 51},
    {"Valley east shoulder", 615, 43, -520, 16384, 39},
    {"Valley east shoulder", 945, 32, -135, 16384, 22},
    {"Valley east shoulder", 1110, 38, -355, 16384, 25},
    {"Valley east shoulder", 725, 34, -245, 16384, 22},
    {"Valley east shoulder", 725, 65, -685, 16384, 51},
    {"Valley east shoulder", 950, 62, -600, 16384, 42},
    {"Valley east shoulder", 475, 27, -625, 16384, 34},
    {"Valley east shoulder", 1075, 30, -25, 16384, 39},
    {"Valley east shoulder", 775, 50, -525, 16384, 42},
    {"Valley east shoulder", 675, 61, -825, 16384, 34},
    {"Valley east shoulder", 475, 32, -475, 16384, 25},

    {"Valley west approach", -2280, 120, -435, -16384, 22},
    {"Valley west approach", -3050, 204, -270, -16384, 25},
    {"Valley west approach", -1565, 27, -765, -16384, 22},
    {"Valley west approach", -1730, 86, -160, -16384, 42},
    {"Valley west approach", -2610, 147, -215, -16384, 51},
    {"Valley west approach", -1950, 83, -655, -16384, 34},
    {"Valley west approach", -2060, 121, -160, -16384, 22},
    {"Valley west approach", -1565, 46, -435, -16384, 25},
    {"Valley west approach", -2830, 178, -435, -16384, 22},
    {"Valley west approach", -1895, 94, -380, -16384, 51},
    {"Valley west approach", -2330, 112, -170, -16384, 16},
    {"Valley west approach", -2530, 136, -445, -16384, 39},
    {"Valley west approach", -1730, 61, -595, -16384, 42},
    {"Valley west approach", -3080, 210, -495, -16384, 25},
    {"Valley west approach", -2830, 174, -170, -16384, 16},
    {"Valley west approach", -2080, 104, -495, -16384, 25},
};
static_assert(sizeof(ValleyResidents) / sizeof(FieldSite) == 2 * ResidentsPerEngagement);

constexpr FieldSite LakeResidents[] = {
    {"Lake north shore", -1598, -1021, 2437, 0, 37},
    {"Lake north shore", -2150, -874, 2000, 0, 10},
    {"Lake north shore", -1414, -933, 2000, 0, 14},
    {"Lake north shore", -2150, -1010, 2759, 0, 25},
    {"Lake north shore", -1782, -916, 2046, 0, 37},
    {"Lake north shore", -1069, -1116, 2713, 0, 10},
    {"Lake north shore", -1345, -1058, 2506, 0, 14},
    {"Lake north shore", -1161, -1038, 2322, 0, 25},
    {"Lake north shore", -1575, -940, 2161, 0, 37},
    {"Lake north shore", -2150, -894, 2230, 0, 14},
    {"Lake north shore", -1989, -946, 2368, 0, 39},
    {"Lake north shore", -1782, -1043, 2759, 0, 34},
    {"Lake north shore", -1414, -1092, 2759, 0, 10},
    {"Lake north shore", -1966, -999, 2598, 0, 25},
    {"Lake north shore", -1759, -947, 2276, 0, 10},
    {"Lake north shore", -1598, -1053, 2644, 0, 25},

    {"Lake lab approach", -2694, -1033, 3168, 8192, 37},
    {"Lake lab approach", -2188, -1013, 2800, 8192, 25},
    {"Lake lab approach", -3200, -1033, 2892, 8192, 14},
    {"Lake lab approach", -3200, -1033, 3513, 8192, 10},
    {"Lake lab approach", -2326, -1046, 3145, 8192, 37},
    {"Lake lab approach", -2188, -1046, 3490, 8192, 25},
    {"Lake lab approach", -2878, -1025, 2892, 8192, 14},
    {"Lake lab approach", -2579, -998, 2800, 8192, 10},
    {"Lake lab approach", -3200, -1033, 3306, 8192, 37},
    {"Lake lab approach", -2855, -1033, 3283, 8192, 14},
    {"Lake lab approach", -2556, -1033, 3513, 8192, 34},
    {"Lake lab approach", -3039, -1033, 3191, 8192, 39},
    {"Lake lab approach", -2878, -1033, 3490, 8192, 25},
    {"Lake lab approach", -2510, -1026, 3007, 8192, 10},
    {"Lake lab approach", -2487, -1033, 3306, 8192, 25},
    {"Lake lab approach", -2372, -1004, 2869, 8192, 10},
};

constexpr FieldSite TrailResidents[] = {
    {"Trail lower ascent", -1972, 265, 1835, 0, 37, 0, 48},
    {"Trail lower ascent", -1972, 285, 1666, 0, 42, 0, 48},
    {"Trail lower ascent", -1972, 308, 1484, 0, 14, 0, 48},
    {"Trail lower ascent", -1972, 330, 1302, 0, 16, 0, 48},
    {"Trail lower ascent", -1972, 353, 1120, 0, 37, 0, 48},
    {"Trail lower ascent", -1972, 376, 938, 0, 3, 0, 48},
    {"Trail lower ascent", -1972, 398, 756, 0, 14, 0, 48},
    {"Trail lower ascent", 0, 0, 0, 0, -1, 0, 48},
    {"Trail lower ascent", 0, 0, 0, 0, -1, 0, 48},
    {"Trail lower ascent", 0, 0, 0, 0, -1, 0, 48},
    {"Trail lower ascent", 0, 0, 0, 0, -1, 0, 48},
    {"Trail lower ascent", 0, 0, 0, 0, -1, 0, 48},
    {"Trail lower ascent", 0, 0, 0, 0, -1, 0, 48},
    {"Trail lower ascent", 0, 0, 0, 0, -1, 0, 48},
    {"Trail lower ascent", 0, 0, 0, 0, -1, 0, 48},
    {"Trail lower ascent", 0, 0, 0, 0, -1, 0, 48},

    {"Trail Goron approach", -417, 1403, -878, 0, 37, 0, 48},
    {"Trail Goron approach", -417, 1366, -1060, 0, 42, 0, 48},
    {"Trail Goron approach", -417, 1386, -1242, 0, 14, 0, 48},
    {"Trail Goron approach", -417, 1296, -1424, 0, 16, 0, 48},
    {"Trail Goron approach", 0, 0, 0, 0, -1, 0, 48},
    {"Trail Goron approach", 0, 0, 0, 0, -1, 0, 48},
    {"Trail Goron approach", 0, 0, 0, 0, -1, 0, 48},
    {"Trail Goron approach", 0, 0, 0, 0, -1, 0, 48},
    {"Trail Goron approach", 0, 0, 0, 0, -1, 0, 48},
    {"Trail Goron approach", 0, 0, 0, 0, -1, 0, 48},
    {"Trail Goron approach", 0, 0, 0, 0, -1, 0, 48},
    {"Trail Goron approach", 0, 0, 0, 0, -1, 0, 48},
    {"Trail Goron approach", 0, 0, 0, 0, -1, 0, 48},
    {"Trail Goron approach", 0, 0, 0, 0, -1, 0, 48},
    {"Trail Goron approach", 0, 0, 0, 0, -1, 0, 48},
    {"Trail Goron approach", 0, 0, 0, 0, -1, 0, 48},
};

constexpr FieldSite KokiriResidents[] = {
    {"Kokiri grove approach", 3086, -69, -672, 0, 51, 1, 65},
    {"Kokiri grove approach", 3489, -143, -347, 32767, 39, 1, 65},
    {"Kokiri grove approach", 2683, -1, -464, 32767, 49, 1, 65},
    {"Kokiri grove approach", 2813, -73, -1010, 0, 38, 1, 65},
    {"Kokiri grove approach", 3489, -144, -750, 0, 51, 1, 65},
    {"Kokiri grove approach", 3177, -143, -1010, 0, 47, 1, 65},
    {"Kokiri grove approach", 3203, -47, -412, 32767, 46, 1, 65},
    {"Kokiri grove approach", 2813, -5, -724, 0, 34, 1, 65},
    {"Kokiri grove approach", 0, 0, 0, 0, -1, 1, 65},
    {"Kokiri grove approach", 0, 0, 0, 0, -1, 1, 65},
    {"Kokiri grove approach", 0, 0, 0, 0, -1, 1, 65},
    {"Kokiri grove approach", 0, 0, 0, 0, -1, 1, 65},
    {"Kokiri grove approach", 0, 0, 0, 0, -1, 1, 65},
    {"Kokiri grove approach", 0, 0, 0, 0, -1, 1, 65},
    {"Kokiri grove approach", 0, 0, 0, 0, -1, 1, 65},
    {"Kokiri grove approach", 0, 0, 0, 0, -1, 1, 65},
};

constexpr FieldSite WoodsResidents[] = {
    {"Woods water bend", 2030, -17, -682, 0, 46, 3, 42},
    {"Woods water bend", 1900, -2, -955, 0, 39, 3, 42},
    {"Woods water bend", 1900, -15, -786, 0, 51, 3, 42},
    {"Woods water bend", 0, 0, 0, 0, -1, 3, 42},
    {"Woods water bend", 0, 0, 0, 0, -1, 3, 42},
    {"Woods water bend", 0, 0, 0, 0, -1, 3, 42},
    {"Woods water bend", 0, 0, 0, 0, -1, 3, 42},
    {"Woods water bend", 0, 0, 0, 0, -1, 3, 42},
    {"Woods water bend", 0, 0, 0, 0, -1, 3, 42},
    {"Woods water bend", 0, 0, 0, 0, -1, 3, 42},
    {"Woods water bend", 0, 0, 0, 0, -1, 3, 42},
    {"Woods water bend", 0, 0, 0, 0, -1, 3, 42},
    {"Woods water bend", 0, 0, 0, 0, -1, 3, 42},
    {"Woods water bend", 0, 0, 0, 0, -1, 3, 42},
    {"Woods water bend", 0, 0, 0, 0, -1, 3, 42},
    {"Woods water bend", 0, 0, 0, 0, -1, 3, 42},

    {"Woods western glade", -1206, 0, -140, 0, 46, 9, 46},
    {"Woods western glade", -920, 0, -348, 0, 39, 9, 46},
    {"Woods western glade", -933, 20, 68, 32767, 51, 9, 46},
    {"Woods western glade", -1349, 0, 120, 32767, 38, 9, 46},
    {"Woods western glade", -1349, 0, -348, 0, 49, 9, 46},
    {"Woods western glade", 0, 0, 0, 0, -1, 9, 46},
    {"Woods western glade", 0, 0, 0, 0, -1, 9, 46},
    {"Woods western glade", 0, 0, 0, 0, -1, 9, 46},
    {"Woods western glade", 0, 0, 0, 0, -1, 9, 46},
    {"Woods western glade", 0, 0, 0, 0, -1, 9, 46},
    {"Woods western glade", 0, 0, 0, 0, -1, 9, 46},
    {"Woods western glade", 0, 0, 0, 0, -1, 9, 46},
    {"Woods western glade", 0, 0, 0, 0, -1, 9, 46},
    {"Woods western glade", 0, 0, 0, 0, -1, 9, 46},
    {"Woods western glade", 0, 0, 0, 0, -1, 9, 46},
    {"Woods western glade", 0, 0, 0, 0, -1, 9, 46},
};

constexpr FieldSite FountainResidents[] = {
    {"Fountain dry bank", 346, 37, 2124, 0, 37, 0, 48},
    {"Fountain dry bank", 112, 49, 2358, 32767, 10, 0, 48},
    {"Fountain dry bank", 73, 22, 2085, 0, 14, 0, 48},
    {"Fountain dry bank", 424, 47, 2358, 32767, 25, 0, 48},
    {"Fountain dry bank", 268, 46, 2280, 32767, 51, 0, 48},
    {"Fountain dry bank", 138, 43, 2215, 32767, 26, 0, 48},
    {"Fountain dry bank", 0, 0, 0, 0, -1, 0, 48},
    {"Fountain dry bank", 0, 0, 0, 0, -1, 0, 48},
    {"Fountain dry bank", 0, 0, 0, 0, -1, 0, 48},
    {"Fountain dry bank", 0, 0, 0, 0, -1, 0, 48},
    {"Fountain dry bank", 0, 0, 0, 0, -1, 0, 48},
    {"Fountain dry bank", 0, 0, 0, 0, -1, 0, 48},
    {"Fountain dry bank", 0, 0, 0, 0, -1, 0, 48},
    {"Fountain dry bank", 0, 0, 0, 0, -1, 0, 48},
    {"Fountain dry bank", 0, 0, 0, 0, -1, 0, 48},
    {"Fountain dry bank", 0, 0, 0, 0, -1, 0, 48},
};

constexpr FieldSite CraterResidents[] = {
    {"Crater basalt shelf", 634, 234, -534, 0, 14, 1, 54},
    {"Crater basalt shelf", 140, 238, -690, 0, 16, 1, 54},
    {"Crater basalt shelf", 1115, 217, -690, 0, 37, 1, 54},
    {"Crater basalt shelf", 959, 241, -404, 32767, 54, 1, 54},
    {"Crater basalt shelf", 335, 217, -443, 32767, 14, 1, 54},
    {"Crater basalt shelf", 426, 241, -690, 0, 42, 1, 54},
    {"Crater basalt shelf", 959, 246, -586, 0, 9, 1, 54},
    {"Crater basalt shelf", 0, 0, 0, 0, -1, 1, 54},
    {"Crater basalt shelf", 0, 0, 0, 0, -1, 1, 54},
    {"Crater basalt shelf", 0, 0, 0, 0, -1, 1, 54},
    {"Crater basalt shelf", 0, 0, 0, 0, -1, 1, 54},
    {"Crater basalt shelf", 0, 0, 0, 0, -1, 1, 54},
    {"Crater basalt shelf", 0, 0, 0, 0, -1, 1, 54},
    {"Crater basalt shelf", 0, 0, 0, 0, -1, 1, 54},
    {"Crater basalt shelf", 0, 0, 0, 0, -1, 1, 54},
    {"Crater basalt shelf", 0, 0, 0, 0, -1, 1, 54},
};

constexpr FieldSite WastelandResidents[] = {
    {"Wasteland western dunes", -2045, 79, -1144, 0, 51, 1, 90},
    {"Wasteland western dunes", -2760, -3, -1560, 0, 25, 1, 90},
    {"Wasteland western dunes", -1434, 51, -1508, 0, 14, 1, 90},
    {"Wasteland western dunes", -2760, 1, -741, 32767, 42, 1, 90},
    {"Wasteland western dunes", -2279, 39, -741, 32767, 51, 1, 90},
    {"Wasteland western dunes", -1343, 80, -741, 32767, 16, 1, 90},
    {"Wasteland western dunes", -1850, 69, -1560, 0, 9, 1, 90},
    {"Wasteland western dunes", -2279, 41, -1560, 0, 39, 1, 90},
    {"Wasteland western dunes", -1343, 41, -1248, 0, 14, 1, 90},
    {"Wasteland western dunes", -2526, 13, -1417, 0, 51, 1, 90},
    {"Wasteland western dunes", -2513, 16, -1144, 0, 25, 1, 90},
    {"Wasteland western dunes", -1811, 97, -741, 32767, 16, 1, 90},
    {"Wasteland western dunes", -1577, 84, -1105, 32767, 42, 1, 90},
    {"Wasteland western dunes", -2760, 5, -1274, 0, 39, 1, 90},
    {"Wasteland western dunes", -1798, 102, -1274, 0, 3, 1, 90},
    {"Wasteland western dunes", -2279, 37, -1287, 0, 25, 1, 90},
};

constexpr FieldSite RuinsResidents[] = {
    {"Ruined market flanks", -3, 0, -158, 0, 41, 0, 64},
    {"Ruined market flanks", -380, 0, 375, 32767, 34, 0, 64},
    {"Ruined market flanks", 374, 0, 349, 32767, 51, 0, 64},
    {"Ruined market flanks", -380, 0, -405, 0, 25, 0, 64},
    {"Ruined market flanks", 374, 0, -405, 0, 41, 0, 64},
    {"Ruined market flanks", -3, 0, 245, 32767, 39, 0, 64},
    {"Ruined market flanks", -367, 0, -15, 32767, 23, 0, 64},
    {"Ruined market flanks", 361, 0, -28, 32767, 18, 0, 64},
    {"Ruined market flanks", 0, 0, 0, 0, -1, 0, 64},
    {"Ruined market flanks", 0, 0, 0, 0, -1, 0, 64},
    {"Ruined market flanks", 0, 0, 0, 0, -1, 0, 64},
    {"Ruined market flanks", 0, 0, 0, 0, -1, 0, 64},
    {"Ruined market flanks", 0, 0, 0, 0, -1, 0, 64},
    {"Ruined market flanks", 0, 0, 0, 0, -1, 0, 64},
    {"Ruined market flanks", 0, 0, 0, 0, -1, 0, 64},
    {"Ruined market flanks", 0, 0, 0, 0, -1, 0, 64},
};

constexpr FieldSite GraveResidents[] = {
    {"Graveyard north bank", -93, 97, -51, 0, 51, 1, 48},
    {"Graveyard north bank", 453, 180, -207, 0, 34, 1, 48},
    {"Graveyard north bank", -535, 61, 92, 32767, 41, 1, 48},
    {"Graveyard north bank", 245, 121, 92, 32767, 25, 1, 48},
    {"Graveyard north bank", -444, 121, -207, 0, 23, 1, 48},
    {"Graveyard north bank", 0, 0, 0, 0, -1, 1, 48},
    {"Graveyard north bank", 0, 0, 0, 0, -1, 1, 48},
    {"Graveyard north bank", 0, 0, 0, 0, -1, 1, 48},
    {"Graveyard north bank", 0, 0, 0, 0, -1, 1, 48},
    {"Graveyard north bank", 0, 0, 0, 0, -1, 1, 48},
    {"Graveyard north bank", 0, 0, 0, 0, -1, 1, 48},
    {"Graveyard north bank", 0, 0, 0, 0, -1, 1, 48},
    {"Graveyard north bank", 0, 0, 0, 0, -1, 1, 48},
    {"Graveyard north bank", 0, 0, 0, 0, -1, 1, 48},
    {"Graveyard north bank", 0, 0, 0, 0, -1, 1, 48},
    {"Graveyard north bank", 0, 0, 0, 0, -1, 1, 48},
};


constexpr FieldSite MeadowResidents[] = {
    {"Meadow upper flank", -3, 480, -2797, 0, 49},
    {"Meadow upper flank", -302, 480, -2337, 0, 39},
    {"Meadow upper flank", 296, 480, -3050, 0, 49},
    {"Meadow upper flank", 296, 480, -2337, 0, 47},
    {"Meadow upper flank", -3, 480, -2406, 0, 49},
    {"Meadow upper flank", -302, 480, -3050, 0, 38},
    {"Meadow upper flank", -302, 480, -2659, 0, 12},
    {"Meadow upper flank", 296, 480, -2659, 0, 34},
    {"Meadow upper flank", -210, 480, -2866, 0, 49},
    {"Meadow upper flank", 204, 480, -2866, 0, 51},
    {"Meadow upper flank", 0, 0, 0, 0, -1},
    {"Meadow upper flank", 0, 0, 0, 0, -1},
    {"Meadow upper flank", 0, 0, 0, 0, -1},
    {"Meadow upper flank", 0, 0, 0, 0, -1},
    {"Meadow upper flank", 0, 0, 0, 0, -1},
    {"Meadow upper flank", 0, 0, 0, 0, -1},
};

constexpr FieldSite ColossusResidents[] = {
    {"Colossus east dunes", 1955, 124, -263, 16384, 22},
    {"Colossus east dunes", 1380, 194, -930, 16384, 25},
    {"Colossus east dunes", 2530, 59, 335, 16384, 51},
    {"Colossus east dunes", 1380, 155, 404, 16384, 42},
    {"Colossus east dunes", 1955, 92, 358, 16384, 22},
    {"Colossus east dunes", 2530, 91, -930, 16384, 16},
    {"Colossus east dunes", 2277, 92, -10, 16384, 56},
    {"Colossus east dunes", 1955, 137, -861, 16384, 25},
    {"Colossus east dunes", 2507, 92, -631, 16384, 51},
    {"Colossus east dunes", 1656, 139, -263, 16384, 22},
    {"Colossus east dunes", 2530, 82, -332, 16384, 3},
    {"Colossus east dunes", 1380, 161, -171, 16384, 42},
    {"Colossus east dunes", 1656, 157, -562, 16384, 39},
    {"Colossus east dunes", 1702, 121, 59, 16384, 25},
    {"Colossus east dunes", 2208, 114, -562, 16384, 16},
    {"Colossus east dunes", 1656, 162, -861, 16384, 1},

    {"Colossus ruins approach", -656, -26, -931, -16384, 22},
    {"Colossus ruins approach", -1070, 19, -1460, -16384, 25},
    {"Colossus ruins approach", -1070, -22, -494, -16384, 51},
    {"Colossus ruins approach", -242, -23, -1460, -16384, 16},
    {"Colossus ruins approach", -242, -32, -1023, -16384, 22},
    {"Colossus ruins approach", -242, -32, -425, -16384, 42},
    {"Colossus ruins approach", -909, -23, -770, -16384, 56},
    {"Colossus ruins approach", -1070, -8, -1023, -16384, 25},
    {"Colossus ruins approach", -679, -31, -701, -16384, 51},
    {"Colossus ruins approach", -863, -18, -977, -16384, 22},
    {"Colossus ruins approach", -656, -13, -1368, -16384, 39},
    {"Colossus ruins approach", -656, -32, -471, -16384, 16},
    {"Colossus ruins approach", -380, -32, -724, -16384, 42},
    {"Colossus ruins approach", -886, -11, -1230, -16384, 3},
    {"Colossus ruins approach", -472, -24, -1161, -16384, 25},
    {"Colossus ruins approach", -863, -30, -563, -16384, 1},
};

constexpr FieldSite Commanders[] = {
    {"East of Lon Lon Ranch", -850, 180, 5700, 0, 9}, // Iron Knuckle (Black)
    {"Northern plain", 1000, 1, 2200, 0, 56}, // Iron Knuckle (White)
    {"Western lowlands", -4300, -300, 1850, 0, 22}, // Gerudo Fighter
    {"Eastern hills", 2100, 390, 4700, 0, 12}, // Club Moblin
    {"Southern grasslands", -2100, -500, 11700, 0, 14}, // Dinolfos
};

static_assert(sizeof(Residents) / sizeof(FieldSite) == MaxFieldResidents);
constexpr FieldSite RiverBoss[] = {{"River bank captain", -1024, 96, 182, -16384, 14, 0, 90}};
constexpr FieldSite ValleyBoss[] = {{"Valley captain", 841, 31, 113, 0, 22, 0, 90}};
constexpr FieldSite LakeBoss[] = {{"Lake shoreline captain", -2776, -935, 2212, 0, 14, 0, 90}};
constexpr FieldSite TrailBoss[] = {{"Mountain patrol leader", -1892, 434, 616, -16384, 37, 0, 54}};
constexpr FieldSite MeadowBoss[] = {{"Meadow commander", 42, 480, -3036, 0, 49, 0, 90}};
constexpr FieldSite ColossusBoss[] = {{"Colossus ruins captain", 2660, 62, 8, -16384, 22, 0, 90}};
constexpr FieldSite KokiriBoss[] = {{"Grove commander", 2939, -2, -468, -16384, 49, 1, 90}};
constexpr FieldSite WoodsBoss[] = {{"Woods glade captain", -1115, 0, 260, 0, 51, 9, 90}};
constexpr FieldSite FountainBoss[] = {{"Fountain guardian", 263, 55, 2495, -16384, 14, 0, 90}};
constexpr FieldSite CraterBoss[] = {{"Crater commander", 1251, 231, -346, -16384, 14, 1, 90}};
constexpr FieldSite WastelandBoss[] = {{"Dune commander", -1209, 33, -996, -16384, 14, 1, 90}};
constexpr FieldSite RuinsBoss[] = {{"Ruined market captain", 8, 0, -545, 0, 51, 0, 90}};
constexpr FieldSite GraveBoss[] = {{"Graveyard overseer", 582, 181, 225, -16384, 51, 1, 90}};
constexpr FieldSite CastleBoss[] = {
    {"Castle outer slope", 355, 1382, 1375, -16384, 9},
    {"Castle eastern flank", 930, 1297, 1720, -16384, 56},
};

constexpr FieldSite ForestPilot[ResidentsPerEngagement] = {
    {"Forest entry grove", -90, 309, 660, 0, 39, 0, 60},
    {"Forest entry grove", 225, 309, 705, 0, 34, 0, 60},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
};
constexpr FieldSite IcePilot[ResidentsPerEngagement] = {
    {"Ice Cavern Freezard room", 230, -10, 1045, 0, 57, 1, 60},
    {"Ice Cavern Freezard room", -265, -10, 1225, 0, 26, 1, 60},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
};
constexpr FieldSite TombPilot[ResidentsPerEngagement] = {
    {"Royal Tomb crypt", -55, 0, 335, 0, 51, 1, 60},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
    {nullptr, 0, 0, 0, 0, -1},
};
constexpr int DungeonPilotSlots = 2;
constexpr bool LargeHeightMismatch(float postY, float actorY, float playerFloor) {
    const float postGap = postY - actorY;
    const float playerGap = playerFloor - actorY;
    return (postGap > 575.0f || postGap < -575.0f) && (playerGap > 425.0f || playerGap < -425.0f);
}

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
