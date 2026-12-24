#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <map>
#include <random>
#include <string>
#include <vector>
#include <imgui.h>
#include <spdlog/spdlog.h>
#include <libultraship/bridge.h>
#include "functions.h"
#include "macros.h"
#include "variables.h"
#include "soh/cvar_prefixes.h"
#include "soh/Enhancements/game-interactor/GameInteractor_Hooks.h"
#include "soh/ResourceManagerHelpers.h"
#include "soh/ShipInit.hpp"
#include "soh/SohGui/MenuTypes.h"
#include "soh/SohGui/SohMenu.h"
#include "src/overlays/actors/ovl_Door_Shutter/z_door_shutter.h"
#include "src/overlays/actors/ovl_En_Box/z_en_box.h"
#include "ExpandedEnemyEncountersPolicy.h"

extern "C" PlayState* gPlayState;
extern "C" int EEE_RandomizerVariantCount();
extern "C" const char* EEE_GetRandomizerVariant(int index, s16* actorId, s16* params);
extern "C" bool EEE_ResolveRandomizerVariant(s16 actorId, s16 params, s16 scene, s8 room, s16* height);

extern "C" void DoorShutter_WaitClear(DoorShutter* door, PlayState* play);
namespace SohGui {
extern std::shared_ptr<SohMenu> mSohMenu;
}

namespace {
struct SmokeCase {
    const char* name;
    s16 entrance;
    s16 scene;
    int room;
    int primary;
    int secondary;
    s16 alternateEntrances[2] = {-1, -1};
    bool fieldReentry = false;
};

constexpr SmokeCase SmokeCases[] = {
    {"disabled", ENTR_HYRULE_FIELD_WOODED_EXIT, SCENE_HYRULE_FIELD, 0, 0, 0},
    {"field", ENTR_HYRULE_FIELD_WOODED_EXIT, SCENE_HYRULE_FIELD, 0, 1, 1},
    {"field-max", ENTR_HYRULE_FIELD_WOODED_EXIT, SCENE_HYRULE_FIELD, 0, 1, 1},
    {"field-return", ENTR_HYRULE_FIELD_WOODED_EXIT, SCENE_HYRULE_FIELD, 0, 1, 1, {-1, -1}, true},
    {"lake", ENTR_LAKE_HYLIA_NORTH_EXIT, SCENE_LAKE_HYLIA, 0, 1, 0},
    {"trail", ENTR_DEATH_MOUNTAIN_TRAIL_BOTTOM_EXIT, SCENE_DEATH_MOUNTAIN_TRAIL, 0, 1, 1,
     {ENTR_DEATH_MOUNTAIN_TRAIL_OUTSIDE_DODONGOS_CAVERN, ENTR_DEATH_MOUNTAIN_TRAIL_GC_EXIT}},
    {"valley", ENTR_GERUDO_VALLEY_EAST_EXIT, SCENE_GERUDO_VALLEY, 0, 1, 0},
    {"river", ENTR_ZORAS_RIVER_WEST_EXIT, SCENE_ZORAS_RIVER, 0, 1, 1,
     {ENTR_ZORAS_RIVER_3, -1}},
    {"meadow", ENTR_SACRED_FOREST_MEADOW_SOUTH_EXIT, SCENE_SACRED_FOREST_MEADOW, 0, 1, 1,
     {ENTR_SACRED_FOREST_MEADOW_WARP_PAD, ENTR_SACRED_FOREST_MEADOW_OUTSIDE_TEMPLE}},
    {"colossus", ENTR_DESERT_COLOSSUS_EAST_EXIT, SCENE_DESERT_COLOSSUS, 0, 1, 1,
     {ENTR_DESERT_COLOSSUS_WARP_PAD, ENTR_DESERT_COLOSSUS_OUTSIDE_TEMPLE}},
    {"fire-lobby", ENTR_FIRE_TEMPLE_ENTRANCE, SCENE_FIRE_TEMPLE, 0, 1, 0},
    {"fresh", ENTR_LINKS_HOUSE_CHILD_SPAWN, SCENE_LINKS_HOUSE, 0, 0, 0},
};

struct SmokeWaypoint {
    s16 scene;
    s16 entrance;
    Vec3f destination;
};

constexpr SmokeWaypoint SmokeWaypoints[] = {
    {SCENE_ZORAS_RIVER, ENTR_ZORAS_RIVER_WEST_EXIT, {-1478.0f, -20.0f, 1576.0f}},
    {SCENE_SACRED_FOREST_MEADOW, ENTR_SACRED_FOREST_MEADOW_WARP_PAD, {10.0f, 500.0f, -2460.0f}},
};

const SmokeCase* ActiveSmokeCase() {
    static const SmokeCase* const selected = []() -> const SmokeCase* {
        const char* value = std::getenv("EEE_LOCAL_SMOKE");
        if (value != nullptr) {
            for (const auto& test : SmokeCases) {
                if (std::strcmp(value, test.name) == 0) {
                    SPDLOG_INFO("[EEE smoke] Launch mode {}", value);
                    return &test;
                }
            }
        }
        return nullptr;
    }();
    return selected;
}

Actor* smokeActors[EEE::MaxDifficulty]{};

constexpr char EnabledSetting[] = CVAR_ENHANCEMENT("ExpandedEnemyEncounters.Enabled");
constexpr char ModeSetting[] = CVAR_ENHANCEMENT("ExpandedEnemyEncounters.Mode");
constexpr char FieldBossesSetting[] = CVAR_ENHANCEMENT("ExpandedEnemyEncounters.FieldBosses");
constexpr char LegacyIronKnuckleSetting[] = CVAR_ENHANCEMENT("ExpandedEnemyEncounters.FieldIronKnuckle");
constexpr char DensitySetting[] = CVAR_ENHANCEMENT("ExpandedEnemyEncounters.Density");
constexpr const char* LegacySlotSettings[] = {
    CVAR_ENHANCEMENT("ExpandedEnemyEncounters.FieldSlot1"),
    CVAR_ENHANCEMENT("ExpandedEnemyEncounters.FieldSlot2"),
};
enum class Mode { Disabled, WorldPresets, CustomPresets };
constexpr int FireTempleTorchSlugRoom = 15;
constexpr int ForestChestRoom = 6;
constexpr int ForestChestFlag = 0;

enum class EncounterKind { Overworld, DungeonLobby, ClearShutter, ClearChest };

struct EnemyVariant {
    const char* name;
    s16 actor;
    s16 params;
    s16 catalogParams;
};
constexpr EnemyVariant Stalfos{"Stalfos", ACTOR_EN_TEST, 2, 2};
constexpr EnemyVariant Wolfos{"Wolfos", ACTOR_EN_WF, -256, 0};
constexpr EnemyVariant RedTektite{"Red Tektite", ACTOR_EN_TITE, -1, -1};
constexpr EnemyVariant TorchSlug{"Torch Slug", ACTOR_EN_BW, 0, 0};
constexpr EnemyVariant Guay{"Guay", ACTOR_EN_CROW, 0, 0};
constexpr EnemyVariant Keese{"Keese", ACTOR_EN_FIREFLY, 2, 2};
constexpr EnemyVariant DekuBaba{"Deku Baba", ACTOR_EN_DEKUBABA, 0, 0};
constexpr EnemyVariant FieldPreset[] = {Stalfos, Wolfos, RedTektite, Guay, Keese};
// The first group can meet Link at any entrance. Later World Preset groups use these areas.
constexpr Vec3f FieldGroupZones[] = {{}, {-250.0f, 0.0f, 1700.0f}, {2150.0f, 381.0f, 4800.0f},
                                     {-4800.0f, -141.0f, 9300.0f}};
static_assert(ARRAY_COUNT(FieldGroupZones) == EEE::MaxFieldGroups);

struct FieldBossSite {
    const char* name;
    Vec3f position;
    s16 params;
};

// Non-story Iron Knuckles with the engine's 0xFF no-switch sentinel.
constexpr FieldBossSite FieldBossSites[] = {
    {"east of Lon Lon Ranch", {-850.0f, 180.0f, 5700.0f}, -255},
    {"northern plain", {1000.0f, 1.0f, 2200.0f}, -254},
    {"western lowlands", {-4300.0f, -300.0f, 1850.0f}, -253},
};

struct FieldMember {
    EnemyVariant variant{};
    s16 height = 0;
    bool spawned = false;
};

struct FieldGroup {
    Vec3f center{};
    int attempts = 0;
    bool started = false;
};

struct FieldBossState {
    Actor* actor = nullptr;
    bool spawned = false;
};

struct FieldVisit {
    Mode mode = Mode::Disabled;
    int difficulty = 1;
    int count = 0;
    int wait = EEE::VisitBudget::Delay;
    int attempts = 0;
    int bossCount = 0;
    int nextGroup = 0;
    bool prepared = false;
    FieldMember members[EEE::MaxDifficulty]{};
    FieldGroup groups[EEE::MaxFieldGroups]{};
    FieldBossState bosses[ARRAY_COUNT(FieldBossSites)]{};
};

FieldVisit fieldVisit;
unsigned int customRosterCursor = 0;
constexpr int GuayCap = 2;
constexpr int TrailCapPerSpecies = 2;

struct EncounterSlot {
    const EnemyVariant* variant;
    int cap;
};
struct Encounter {
    s16 scene;
    int room;
    EncounterKind kind;
    EncounterSlot primary;
    EncounterSlot secondary;
};

constexpr Encounter Encounters[] = {
    {SCENE_LAKE_HYLIA, 0, EncounterKind::Overworld, {&Stalfos, 2}, {}},
    {SCENE_DEATH_MOUNTAIN_TRAIL, 0, EncounterKind::Overworld, {&RedTektite, TrailCapPerSpecies}, {&TorchSlug, TrailCapPerSpecies}},
    {SCENE_GERUDO_VALLEY, 0, EncounterKind::Overworld, {&Guay, GuayCap}, {}},
    {SCENE_ZORAS_RIVER, 0, EncounterKind::Overworld, {&RedTektite, 2}, {&Guay, GuayCap}},
    {SCENE_SACRED_FOREST_MEADOW, 0, EncounterKind::Overworld, {&DekuBaba, 2}, {&Wolfos, 2}},
    {SCENE_DESERT_COLOSSUS, 0, EncounterKind::Overworld, {&Keese, 2}, {&RedTektite, 2}},
    {SCENE_FIRE_TEMPLE, 0, EncounterKind::DungeonLobby, {&Stalfos, 1}, {}},
    {SCENE_FIRE_TEMPLE, FireTempleTorchSlugRoom, EncounterKind::ClearShutter, {&Stalfos, 1}, {}},
    {SCENE_FOREST_TEMPLE, ForestChestRoom, EncounterKind::ClearChest, {&Stalfos, 1}, {}},
};

struct TrackedGuay {
    Actor* actor = nullptr;
    bool defeated = false;
};
TrackedGuay regionalGuays[EEE::MaxDifficulty];
Actor* pursuitExtras[EEE::MaxDifficulty]{};

EnemyVariant CatalogVariant(int index) {
    EnemyVariant variant{};
    variant.name = EEE_GetRandomizerVariant(index, &variant.actor, &variant.catalogParams);
    variant.params = variant.catalogParams;
    if (variant.actor == ACTOR_EN_WF || variant.actor == ACTOR_EN_IK) {
        // Standalone encounters must not depend on a scene switch.
        variant.params -= 256;
    }
    return variant;
}

Mode ConfiguredMode() {
    const int mode = CVarGetInteger(ModeSetting, -1);
    if (mode >= 0 && mode <= static_cast<int>(Mode::CustomPresets)) {
        return static_cast<Mode>(mode);
    }
    if (!CVarGetInteger(EnabledSetting, 0)) {
        return Mode::Disabled;
    }
    const bool legacyCustom = CVarGetInteger(LegacySlotSettings[0], 0) != 0 ||
                              CVarGetInteger(LegacySlotSettings[1], 0) != 0;
    return legacyCustom ? Mode::CustomPresets : Mode::WorldPresets;
}

std::string FieldRosterSetting(int index) {
    return CVAR_ENHANCEMENT("ExpandedEnemyEncounters.Custom.HyruleField.Enemy") + std::to_string(index);
}

bool InFieldPreset(const EnemyVariant& variant) {
    return std::any_of(std::begin(FieldPreset), std::end(FieldPreset), [&](const EnemyVariant& entry) {
        return variant.actor == entry.actor && variant.catalogParams == entry.catalogParams;
    });
}

bool InCustomRoster(int index, const EnemyVariant& variant) {
    const int primary = CVarGetInteger(LegacySlotSettings[0], 0);
    const int secondary = CVarGetInteger(LegacySlotSettings[1], 0);
    const bool legacySelection = (primary == index + 2 || secondary == index + 2 ||
                                  (primary == 0 && variant.actor == Stalfos.actor &&
                                   variant.catalogParams == Stalfos.catalogParams) ||
                                  (secondary == 0 && variant.actor == Wolfos.actor &&
                                   variant.catalogParams == Wolfos.catalogParams));
    const bool defaultChecked = primary == 0 && secondary == 0 ? InFieldPreset(variant) : legacySelection;
    return CVarGetInteger(FieldRosterSetting(index).c_str(), defaultChecked) != 0;
}

EEE::VisitBudget budget;

struct TrackedStalfos {
    EEE::DungeonStalfos visit;
    Actor* actor = nullptr;
};
TrackedStalfos lobbyStalfos;

struct GateTrial {
    TrackedStalfos stalfos;
    int shutterIndex = -1;
    int previousState = -1;
};
GateTrial gateTrial;

struct ChestTrial {
    Actor* extra = nullptr;
    int attempts = 0;
    int cooldown = 0;
    int previousState = -1;
    bool spawned = false;
};
ChestTrial chestTrial;
TrackedStalfos* const dungeonStalfos[] = {&lobbyStalfos, &gateTrial.stalfos};

void ResetVisit() {
    if (budget.Attempts() != 0) {
        osSyncPrintf("[EEE] Visit ended: %d extra enemies spawned in %d attempts\n", budget.Spawned(),
                     budget.Attempts());
    }
    budget.Reset();
    for (auto& actor : smokeActors) {
        actor = nullptr;
    }
    for (auto& extra : pursuitExtras) {
        extra = nullptr;
    }
    fieldVisit = {};
    for (auto& guay : regionalGuays) {
        guay = {};
    }
    lobbyStalfos = {};
    gateTrial = {};
    chestTrial = {};
}

bool GroundAt(PlayState* play, float x, float z, float referenceY, float& result) {
    if (!std::isfinite(x) || !std::isfinite(z) || !std::isfinite(referenceY)) {
        return false;
    }
    CollisionPoly poly{};
    Vec3f probe{x, referenceY + 90.0f, z};
    s32 bgId = -1;
    result = BgCheck_AnyRaycastFloor2(&play->colCtx, &poly, &bgId, &probe);
    if (!std::isfinite(result) || result <= BGCHECK_Y_MIN || bgId != BGCHECK_SCENE ||
        std::fabs(result - referenceY) > 42.0f) {
        return false;
    }
    WaterBox* water = nullptr;
    float surface = 0.0f;
    return !WaterBox_GetSurface1(play, &play->colCtx, x, z, &surface, &water) || surface < result;
}

bool FindPosition(PlayState* play, const Vec3f& origin, int attempt, Vec3f& pos, float radiusScale = 1.0f) {
    // Deterministic fan of candidate positions, independent of the game's RNG.
    constexpr float offsets[][2] = {{320, 0}, {226, 226}, {0, 320}, {-226, 226},
                                    {-320, 0}, {-226, -226}, {0, -320}, {226, -226}};
    const auto& offset = offsets[attempt % 8];
    pos = {origin.x + offset[0] * radiusScale, origin.y, origin.z + offset[1] * radiusScale};
    if (!GroundAt(play, pos.x, pos.z, origin.y, pos.y)) {
        return false;
    }
    // Check the footprint, not just the center: reject cliffs, steep terrain and water.
    constexpr float samples[][2] = {{50, 0}, {-50, 0}, {0, 50}, {0, -50}};
    for (const auto& sample : samples) {
        float floorY;
        if (!GroundAt(play, pos.x + sample[0], pos.z + sample[1], pos.y, floorY) ||
            std::fabs(floorY - pos.y) > 18.0f) {
            return false;
        }
    }
    Vec3f from{origin.x, origin.y + 65.0f, origin.z};
    Vec3f to{pos.x, pos.y + 65.0f, pos.z};
    Vec3f hit{};
    CollisionPoly* hitPoly = nullptr;
    if (BgCheck_AnyLineTest2(&play->colCtx, &from, &to, &hit, &hitPoly, true, true, true, false)) {
        return false;
    }
    Vec3f upper{pos.x, pos.y + 105.0f, pos.z};
    if (BgCheck_SphVsFirstPoly(&play->colCtx, &to, 45.0f) ||
        BgCheck_SphVsFirstPoly(&play->colCtx, &upper, 45.0f)) {
        return false;
    }
    for (Actor* enemy = play->actorCtx.actorLists[ACTORCAT_ENEMY].head; enemy; enemy = enemy->next) {
        const float dx = enemy->world.pos.x - pos.x;
        const float dz = enemy->world.pos.z - pos.z;
        if (dx * dx + dz * dz < 140.0f * 140.0f) {
            return false;
        }
    }
    return true;
}

bool FindFieldPosition(PlayState* play, const Vec3f& origin, const EnemyVariant& variant, float height, int attempt,
                       Vec3f& pos) {
    // Keep Wolfos within their 240-unit emergence distance. Try every direction for each species.
    const bool wolfos = variant.actor == ACTOR_EN_WF;
    const float outer = wolfos ? 0.66f : 1.0f;
    const float inner = wolfos ? 0.54f : 0.78f;
    for (float scale : {outer, inner}) {
        for (int offset = 0; offset < 8; ++offset) {
            if (!FindPosition(play, origin, attempt % 8 + offset, pos, scale)) {
                continue;
            }
            if (height > 0.0f) {
                Vec3f from{pos.x, pos.y + 15.0f, pos.z};
                pos.y += height;
                Vec3f hit{};
                CollisionPoly* poly = nullptr;
                if (BgCheck_AnyLineTest2(&play->colCtx, &from, &pos, &hit, &poly, true, true, true, false) ||
                    BgCheck_SphVsFirstPoly(&play->colCtx, &pos, 40.0f)) {
                    continue;
                }
            }
            return true;
        }
    }
    return false;
}

bool FindRegionalPosition(PlayState* play, const Vec3f& origin, const EnemyVariant& variant, float height, int attempt,
                          Vec3f& pos) {
    constexpr float clearanceDirections[][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    constexpr float riverScales[] = {0.80f, 0.66f, 0.54f};
    const bool atRiver = play->sceneNum == SCENE_ZORAS_RIVER;
    // The river profile uses a Guay and a Red Tektite. Both fit dry banks that are
    // narrower than the sites reserved for walking enemies on the mountain trail.
    const float footprint = atRiver ? 65.0f : 105.0f;
    const int searchCount = atRiver ? 8 * ARRAY_COUNT(riverScales) : 8;
    for (int offset = 0; offset < searchCount; ++offset) {
        const float scale = atRiver ? riverScales[offset / 8] : variant.actor == ACTOR_EN_WF ? 0.66f : 0.80f;
        if (!FindPosition(play, origin, attempt % 8 + offset % 8, pos, scale)) {
            continue;
        }
        const Vec3f ground = pos;
        bool usable = true;
        for (const auto& sample : clearanceDirections) {
            float y;
            if (!GroundAt(play, ground.x + sample[0] * footprint, ground.z + sample[1] * footprint, ground.y, y) ||
                std::fabs(y - ground.y) > 28.0f) {
                usable = false;
                break;
            }
        }
        // Avoid placing extras across a drop or narrow bridge even when the end point has a floor.
        for (int step = 1; usable && step < 4; ++step) {
            const float fraction = step / 4.0f;
            const float x = origin.x + fraction * (ground.x - origin.x);
            const float z = origin.z + fraction * (ground.z - origin.z);
            const float referenceY = origin.y + fraction * (ground.y - origin.y);
            float y;
            usable = GroundAt(play, x, z, referenceY, y) && std::fabs(y - referenceY) <= 24.0f;
        }
        if (!usable) {
            continue;
        }
        pos.y += height;
        if (height > 0.0f) {
            Vec3f air = pos;
            if (BgCheck_SphVsFirstPoly(&play->colCtx, &air, 40.0f)) {
                continue;
            }
        }
        return true;
    }
    return false;
}

bool CanAddEnemy(PlayState* play) {
    // The pinned actor total is only an 8-bit field; sum the category lengths instead.
    int total = 0;
    for (int category = 0; category < ACTORCAT_MAX; ++category) {
        total += play->actorCtx.actorLists[category].length;
    }
    return total < 180 && play->actorCtx.actorLists[ACTORCAT_ENEMY].length < 16;
}

float DistanceXZSquared(const Vec3f& first, const Vec3f& second) {
    const float dx = first.x - second.x;
    const float dz = first.z - second.z;
    return dx * dx + dz * dz;
}

bool BossSiteClear(PlayState* play, Vec3f& pos) {
    if (!GroundAt(play, pos.x, pos.z, pos.y, pos.y)) {
        return false;
    }
    constexpr float footprint[][2] = {{90, 0}, {-90, 0}, {0, 90}, {0, -90}};
    for (const auto& offset : footprint) {
        float y;
        if (!GroundAt(play, pos.x + offset[0], pos.z + offset[1], pos.y, y) ||
            std::fabs(y - pos.y) > 25.0f) {
            return false;
        }
    }
    Vec3f torso{pos.x, pos.y + 90.0f, pos.z};
    Vec3f upper{pos.x, pos.y + 155.0f, pos.z};
    if (BgCheck_SphVsFirstPoly(&play->colCtx, &torso, 60.0f) ||
        BgCheck_SphVsFirstPoly(&play->colCtx, &upper, 60.0f)) {
        return false;
    }
    for (Actor* enemy = play->actorCtx.actorLists[ACTORCAT_ENEMY].head; enemy; enemy = enemy->next) {
        if (DistanceXZSquared(pos, enemy->world.pos) < 170.0f * 170.0f) {
            return false;
        }
    }
    return true;
}

bool FieldBossesEnabled() {
    return CVarGetInteger(FieldBossesSetting, CVarGetInteger(LegacyIronKnuckleSetting, 0)) != 0;
}

bool UpdateFieldBosses(PlayState* play, const Vec3f& origin) {
    if (play->gameplayFrames % 20 != 0 || !FieldBossesEnabled()) {
        return false;
    }
    for (int index = 0; index < fieldVisit.bossCount; ++index) {
        const auto& site = FieldBossSites[index];
        auto& state = fieldVisit.bosses[index];
        const float distance = DistanceXZSquared(origin, site.position);
        if (state.spawned || distance < 230.0f * 230.0f || distance > 1500.0f * 1500.0f) {
            continue;
        }
        Vec3f pos = site.position;
        if (!BossSiteClear(play, pos)) {
            continue;
        }
        state.actor = Actor_Spawn(&play->actorCtx, play, ACTOR_EN_IK, pos.x, pos.y, pos.z, 0, 0, 0, site.params);
        if (state.actor != nullptr) {
            state.spawned = true;
            SPDLOG_INFO("[EEE miniboss] Iron Knuckle spawned {} at site {}", site.name, index + 1);
            // Let initialization move it into the enemy list before attempting another spawn.
            return true;
        }
    }
    return false;
}

void TrackExtra(PlayState* play, Actor* extra, const EnemyVariant& variant) {
    if (extra == nullptr) {
        return;
    }
    if (ActiveSmokeCase() != nullptr) {
        for (auto& actor : smokeActors) {
            if (actor == nullptr) {
                actor = extra;
                break;
            }
        }
    }
    const bool fieldTektite = play->sceneNum == SCENE_HYRULE_FIELD &&
                              variant.actor == RedTektite.actor && variant.params == RedTektite.params;
    if (play->sceneNum == SCENE_DEATH_MOUNTAIN_TRAIL || fieldTektite) {
        for (auto& tracked : pursuitExtras) {
            if (tracked == nullptr) {
                tracked = extra;
                break;
            }
        }
    }
    if (variant.actor == ACTOR_EN_CROW) {
        for (auto& guay : regionalGuays) {
            if (guay.actor == nullptr) {
                guay = {extra, false};
                break;
            }
        }
    }
}

void PrepareFieldVisit(PlayState* play, int room, Mode mode) {
    fieldVisit.prepared = true;
    fieldVisit.mode = mode;
    fieldVisit.difficulty = EEE::DifficultyLevel(CVarGetInteger(DensitySetting, 1));
    fieldVisit.bossCount = FieldBossesEnabled() ? EEE::FieldBossCount(fieldVisit.difficulty) : 0;
    std::vector<FieldMember> roster;
    const auto addEligible = [&](const EnemyVariant& variant) {
        s16 height;
        if (EEE_ResolveRandomizerVariant(variant.actor, variant.catalogParams, play->sceneNum, room, &height)) {
            roster.push_back({variant, height});
        } else {
            SPDLOG_INFO("[EEE field] {} is incompatible with this scene", variant.name);
        }
    };
    if (mode == Mode::WorldPresets) {
        for (const auto& variant : FieldPreset) {
            addEligible(variant);
        }
    } else {
        for (int index = 0; index < EEE_RandomizerVariantCount(); ++index) {
            const auto variant = CatalogVariant(index);
            if (InCustomRoster(index, variant)) {
                addEligible(variant);
            }
        }
        // A stable shuffle lets fresh visits rotate through the whole pool, including any remainder.
        std::mt19937 random(static_cast<unsigned int>(gSaveContext.ship.stats.fileCreatedAt));
        std::shuffle(roster.begin(), roster.end(), random);
    }

    if (!roster.empty()) {
        fieldVisit.count = EEE::FieldEnemyTarget(fieldVisit.difficulty);
        const auto start = mode == Mode::CustomPresets ? customRosterCursor % roster.size() : 0;
        for (int member = 0; member < fieldVisit.count; ++member) {
            fieldVisit.members[member] = roster[(start + member) % roster.size()];
        }
        if (mode == Mode::CustomPresets) {
            customRosterCursor += fieldVisit.count;
        }
    }
    SPDLOG_INFO("[EEE field] Visit planned: level {}, {} extras from {} variants, {} boss sites",
                fieldVisit.difficulty, fieldVisit.count, roster.size(), fieldVisit.bossCount);
}

bool FieldGroupInRange(int index, const Vec3f& origin) {
    const auto& group = fieldVisit.groups[index];
    if (group.started) {
        return DistanceXZSquared(origin, group.center) <= 700.0f * 700.0f;
    }
    if (index != 0 && fieldVisit.mode == Mode::WorldPresets &&
        DistanceXZSquared(origin, FieldGroupZones[index]) > 1550.0f * 1550.0f) {
        return false;
    }
    for (const auto& previous : fieldVisit.groups) {
        if (previous.started && DistanceXZSquared(origin, previous.center) < 850.0f * 850.0f) {
            return false;
        }
    }
    return true;
}

void UpdateField(PlayState* play, int room, Mode mode) {
    Player* player = GET_PLAYER(play);
    if (player == nullptr || play->csCtx.state != CS_STATE_IDLE ||
        (player->stateFlags1 & PLAYER_STATE1_DEAD) != 0 || Flags_GetClear(play, room) || !CanAddEnemy(play)) {
        return;
    }
    const bool mounted = (player->stateFlags1 & PLAYER_STATE1_ON_HORSE) != 0;
    const Actor* anchor = mounted ? player->rideActor : &player->actor;
    if (anchor == nullptr || (anchor->bgCheckFlags & 1) == 0) {
        return;
    }
    Vec3f origin = anchor->world.pos;
    if (!GroundAt(play, origin.x, origin.z, origin.y, origin.y)) {
        return;
    }
    if (!fieldVisit.prepared) {
        PrepareFieldVisit(play, room, mode);
    }
    if (UpdateFieldBosses(play, origin)) {
        return;
    }
    if (fieldVisit.wait > 0) {
        --fieldVisit.wait;
        return;
    }

    for (int offset = 0; offset < EEE::MaxFieldGroups; ++offset) {
        const int groupIndex = (fieldVisit.nextGroup + offset) % EEE::MaxFieldGroups;
        int pending[3];
        int count = 0;
        for (int member = 0; member < fieldVisit.count; ++member) {
            if (EEE::FieldGroupForMember(member) == groupIndex && !fieldVisit.members[member].spawned) {
                pending[count++] = member;
            }
        }
        if (count == 0 || !FieldGroupInRange(groupIndex, origin)) {
            continue;
        }

        auto& group = fieldVisit.groups[groupIndex];
        const int attempt = group.attempts++;
        ++fieldVisit.attempts;
        fieldVisit.nextGroup = (groupIndex + 1) % EEE::MaxFieldGroups;
        fieldVisit.wait = EEE::VisitBudget::RetryDelay;
        auto& member = fieldVisit.members[pending[attempt % count]];
        Vec3f pos{};
        if (!FindFieldPosition(play, origin, member.variant, member.height, attempt, pos)) {
            return;
        }
        const auto& variant = member.variant;
        Actor* extra = Actor_Spawn(&play->actorCtx, play, variant.actor, pos.x, pos.y, pos.z, 0, 0, 0, variant.params);
        if (extra != nullptr) {
            TrackExtra(play, extra, variant);
            member.spawned = true;
            if (!group.started) {
                group.started = true;
                group.center = origin;
            }
            SPDLOG_INFO("[EEE field] {} spawned in group {}; mounted={}", variant.name, groupIndex + 1, mounted);
        } else if (attempt == 0) {
            SPDLOG_INFO("[EEE field] {} actor spawn returned null for group {}", variant.name, groupIndex + 1);
        }
        return;
    }
}

DoorShutter* FindClearShutter(PlayState* play, int shutterIndex) {
    for (Actor* actor = play->actorCtx.actorLists[ACTORCAT_DOOR].head; actor; actor = actor->next) {
        if (actor->id != ACTOR_DOOR_SHUTTER || actor->room != play->roomCtx.curRoom.num ||
            actor->init != nullptr || actor->update == nullptr) {
            continue;
        }
        auto* door = reinterpret_cast<DoorShutter*>(actor);
        const int index = static_cast<u16>(actor->params) >> 10;
        if (shutterIndex < 0 ? door->actionFunc == DoorShutter_WaitClear : index == shutterIndex) {
            return door;
        }
    }
    return nullptr;
}

void UpdateGateTrial(PlayState* play, bool armed) {
    const int room = play->roomCtx.curRoom.num;
    if (room != FireTempleTorchSlugRoom || play->roomCtx.status != 0) {
        return;
    }

    const bool clear = Flags_GetClear(play, room);
    const bool tempClear = Flags_GetTempClear(play, room);
    int nativeCount = 0;
    bool expectedEnemies = true;
    bool extraAlive = false;
    for (Actor* actor = play->actorCtx.actorLists[ACTORCAT_ENEMY].head; actor; actor = actor->next) {
        if (actor->room != room || actor->update == nullptr) {
            continue;
        }
        if (actor == gateTrial.stalfos.actor && actor->id == ACTOR_EN_TEST) {
            extraAlive = true;
            continue;
        }
        ++nativeCount;
        expectedEnemies = expectedEnemies && (actor->id == ACTOR_EN_BW || actor->id == ACTOR_EN_FIREFLY);
    }

    if (gateTrial.shutterIndex < 0) {
        if (!armed || clear || tempClear || nativeCount == 0 || !expectedEnemies) {
            return;
        }
        const auto* waiting = FindClearShutter(play, -1);
        if (waiting == nullptr) {
            return;
        }
        gateTrial.shutterIndex = static_cast<u16>(waiting->dyna.actor.params) >> 10;
        SPDLOG_INFO("[EEE gate] Trial started in Fire Temple room {}", room);
    }

    const auto* door = FindClearShutter(play, gateTrial.shutterIndex);
    const int shutter = door == nullptr ? -1 : (door->barsClosedAmount > 0.0f ? 1 : 0);
    const int state = nativeCount * 32 + (extraAlive ? 16 : 0) + (tempClear ? 8 : 0) + (clear ? 4 : 0) + shutter + 1;
    if (state != gateTrial.previousState) {
        gateTrial.previousState = state;
        SPDLOG_INFO("[EEE gate] room={} native={} extra={} temp_clear={} permanent_clear={} shutter={}",
                    room, nativeCount, extraAlive, tempClear, clear,
                    shutter < 0 ? "unobserved" : (shutter ? "barred" : "unbarred"));
    }

    Player* player = GET_PLAYER(play);
    if (!armed || clear || tempClear || nativeCount == 0 ||
        play->csCtx.state != CS_STATE_IDLE || (player->actor.bgCheckFlags & 1) == 0 ||
        (player->stateFlags1 & PLAYER_STATE1_DEAD) != 0) {
        return;
    }
    if (!CanAddEnemy(play)) {
        return;
    }
    gateTrial.stalfos.visit.Tick([&](EEE::SpawnSlot, int attempt) {
        Vec3f pos{};
        if (!FindPosition(play, player->actor.world.pos, attempt, pos, 0.66f)) {
            if (gateTrial.stalfos.visit.Attempts() == EEE::VisitBudget::MaxAttempts) {
                SPDLOG_WARN("[EEE gate] Placement attempts exhausted in room {}", room);
            }
            return false;
        }
        gateTrial.stalfos.actor = Actor_Spawn(&play->actorCtx, play, ACTOR_EN_TEST, pos.x, pos.y, pos.z, 0, 0, 0, 2);
        if (gateTrial.stalfos.actor != nullptr) {
            SPDLOG_INFO("[EEE gate] Extra Stalfos spawned in room {}", room);
        } else {
            SPDLOG_WARN("[EEE gate] Actor spawn declined in room {} (attempt {})", room, attempt + 1);
        }
        return gateTrial.stalfos.actor != nullptr;
    });
}

void UpdateForestChestTrial(PlayState* play, bool enabled) {
    if (!enabled && !chestTrial.spawned) {
        return;
    }

    const EnBox* chest = nullptr;
    for (Actor* actor = play->actorCtx.actorLists[ACTORCAT_CHEST].head; actor; actor = actor->next) {
        if (actor->id == ACTOR_EN_BOX && actor->room == ForestChestRoom && actor->init == nullptr &&
            (static_cast<u16>(actor->params) >> 12) == ENBOX_TYPE_ROOM_CLEAR_SMALL &&
            (actor->params & 0x1F) == ForestChestFlag) {
            chest = reinterpret_cast<EnBox*>(actor);
            break;
        }
    }
    if (chest == nullptr) {
        return;
    }

    int natives = 0;
    bool expectedEnemies = true;
    bool extraAlive = false;
    for (Actor* actor = play->actorCtx.actorLists[ACTORCAT_ENEMY].head; actor; actor = actor->next) {
        if (actor->room != ForestChestRoom || actor->update == nullptr) {
            continue;
        }
        if (actor == chestTrial.extra) {
            extraAlive = true;
        } else {
            ++natives;
            expectedEnemies = expectedEnemies && actor->id == ACTOR_EN_TEST;
        }
    }

    const bool tempClear = Flags_GetTempClear(play, ForestChestRoom);
    const bool clear = Flags_GetClear(play, ForestChestRoom);
    const bool visible = chest->alpha > 0;
    const bool collected = Flags_GetTreasure(play, ForestChestFlag);
    const int state = natives * 32 + extraAlive * 16 + tempClear * 8 + clear * 4 + visible * 2 + collected;
    if (state != chestTrial.previousState) {
        chestTrial.previousState = state;
        SPDLOG_INFO("[EEE chest] room={} native={} extra={} temp_clear={} permanent_clear={} visible={} collected={}",
                    ForestChestRoom, natives, extraAlive, tempClear, clear, visible, collected);
    }

    Player* player = GET_PLAYER(play);
    if (!enabled || chestTrial.spawned || clear || tempClear || collected || !expectedEnemies || natives == 0 ||
        play->csCtx.state != CS_STATE_IDLE || (player->actor.bgCheckFlags & 1) == 0 ||
        (player->stateFlags1 & PLAYER_STATE1_DEAD) != 0 ||
        chestTrial.attempts >= EEE::VisitBudget::MaxAttempts || !CanAddEnemy(play)) {
        return;
    }
    if (chestTrial.cooldown > 0) {
        --chestTrial.cooldown;
        return;
    }
    const int attempt = chestTrial.attempts++;
    Vec3f pos{};
    // Search a different distance on each pass through the eight directions.
    constexpr float scales[] = {0.66f, 1.0f, 0.5f};
    if (FindPosition(play, player->actor.world.pos, attempt, pos, scales[attempt / 8])) {
        // Match the native pair's Stalfos variant, including its miniboss music handling.
        chestTrial.extra = Actor_Spawn(&play->actorCtx, play, ACTOR_EN_TEST, pos.x, pos.y, pos.z, 0, 0, 0, -1);
        chestTrial.spawned = chestTrial.extra != nullptr;
        if (chestTrial.spawned) {
            SPDLOG_INFO("[EEE chest] Extra Stalfos spawned while {} native Stalfos remained", natives);
            return;
        }
    }
    chestTrial.cooldown = 8;
    if (chestTrial.attempts == EEE::VisitBudget::MaxAttempts) {
        SPDLOG_WARN("[EEE chest] No valid spawn after {} attempts", chestTrial.attempts);
    }
}

bool StandardEncounterAllowed(PlayState* play) {
    return LINK_IS_ADULT && !IS_RANDO && gSaveContext.sceneSetupIndex < 4 &&
           play->transitionTrigger == TRANS_TRIGGER_OFF && play->transitionMode == TRANS_MODE_OFF &&
           !CVarGetInteger(CVAR_ENHANCEMENT("RandomizedEnemies"), 0) &&
           !CVarGetInteger(CVAR_ENHANCEMENT("RandomizedEnemySizes"), 0);
}

void Update() {
    if (!GameInteractor::CanSpawnActor()) {
        return;
    }
    PlayState* play = gPlayState;
    for (auto& guay : regionalGuays) {
        if (guay.actor != nullptr && guay.defeated && guay.actor->draw == nullptr && guay.actor->update != nullptr) {
            // The native Guay has finished its death animation and dropped its item.
            // Remove only this extra before its native timed respawn.
            Actor_Kill(guay.actor);
        }
    }
    if (play->roomCtx.status != 0) {
        return;
    }

    const int room = play->roomCtx.curRoom.num;
    const Mode mode = ConfiguredMode();
    if (play->sceneNum == SCENE_HYRULE_FIELD) {
        if (room == 0 && mode != Mode::Disabled && StandardEncounterAllowed(play)) {
            UpdateField(play, room, mode);
        }
        return;
    }
    // Unfinished clear-gated encounters reset with their vanilla group on room exit.
    if (play->sceneNum == SCENE_FIRE_TEMPLE && gateTrial.shutterIndex >= 0 && room != FireTempleTorchSlugRoom &&
        !Flags_GetClear(play, FireTempleTorchSlugRoom)) {
        gateTrial = {};
        SPDLOG_INFO("[EEE gate] Unfinished Fire Temple encounter reset on room exit");
    }
    if (play->sceneNum == SCENE_FOREST_TEMPLE && room != ForestChestRoom &&
        !Flags_GetClear(play, ForestChestRoom)) {
        chestTrial = {};
    }

    const Encounter* encounter = nullptr;
    for (const auto& candidate : Encounters) {
        if (candidate.scene == play->sceneNum && candidate.room == room) {
            encounter = &candidate;
            break;
        }
    }
    if (encounter == nullptr || !StandardEncounterAllowed(play) ||
        (encounter->kind != EncounterKind::Overworld && ResourceMgr_IsSceneMasterQuest(play->sceneNum))) {
        return;
    }

    const bool enabled = mode != Mode::Disabled;
    const int density = CVarGetInteger(DensitySetting, 1);
    const int primary = EEE::CountAtDensity(enabled, density, encounter->primary.cap);
    const int secondary = EEE::CountAtDensity(enabled, density, encounter->secondary.cap);
    if (encounter->kind == EncounterKind::ClearShutter) {
        UpdateGateTrial(play, primary > 0);
        return;
    }
    if (encounter->kind == EncounterKind::ClearChest) {
        UpdateForestChestTrial(play, primary > 0);
        return;
    }
    if (primary == 0 && secondary == 0) {
        return;
    }

    Player* player = GET_PLAYER(play);
    if (player == nullptr || play->csCtx.state != CS_STATE_IDLE ||
        (player->stateFlags1 & PLAYER_STATE1_DEAD) != 0 || Flags_GetClear(play, room) || !CanAddEnemy(play)) {
        return;
    }
    const bool regional = encounter->kind == EncounterKind::Overworld && play->sceneNum != SCENE_LAKE_HYLIA;
    const bool atFireTemple = encounter->kind == EncounterKind::DungeonLobby;
    const Actor& anchor = player->actor;
    if ((player->stateFlags1 & PLAYER_STATE1_ON_HORSE) != 0 || (anchor.bgCheckFlags & 1) == 0) {
        return;
    }
    float groundY;
    const Vec3f& origin = anchor.world.pos;
    if (!GroundAt(play, origin.x, origin.z, origin.y, groundY)) {
        return;
    }

    const auto trySpawn = [&](EEE::SpawnSlot slot, int attempt) {
        const auto& definition = slot == EEE::SpawnSlot::Primary ? encounter->primary : encounter->secondary;
        const EnemyVariant& variant = *definition.variant;
        const bool trace = ActiveSmokeCase() != nullptr && attempt < 2;
        s16 spawnHeight;
        if (!EEE_ResolveRandomizerVariant(variant.actor, variant.catalogParams, play->sceneNum, room, &spawnHeight)) {
            if (trace) {
                SPDLOG_INFO("[EEE smoke] {} rejected by compatibility in scene {} room {}", variant.name,
                            play->sceneNum, room);
            }
            return false;
        }
        Vec3f pos{};
        const bool placed = regional ? FindRegionalPosition(play, origin, variant, spawnHeight, attempt, pos)
                                     : FindPosition(play, origin, attempt, pos);
        if (!placed) {
            if (trace) {
                SPDLOG_INFO("[EEE smoke] {} had no safe placement near ({}, {}, {})", variant.name, origin.x,
                            origin.y, origin.z);
            }
            return false;
        }
        // In the lobby, require a continuous floor within one step of the player's elevation.
        if (atFireTemple) {
            for (int sample = 1; sample <= 4; ++sample) {
                const float fraction = sample / 4.0f;
                const float x = origin.x + fraction * (pos.x - origin.x);
                const float z = origin.z + fraction * (pos.z - origin.z);
                float floorY;
                if (!GroundAt(play, x, z, origin.y, floorY) || std::fabs(floorY - origin.y) > 18.0f) {
                    return false;
                }
            }
        }
        Actor* extra = Actor_Spawn(&play->actorCtx, play, variant.actor, pos.x, pos.y, pos.z, 0, 0, 0, variant.params);
        if (extra == nullptr && trace) {
            SPDLOG_INFO("[EEE smoke] {} native actor spawn returned null", variant.name);
        }
        TrackExtra(play, extra, variant);
        if (atFireTemple) {
            lobbyStalfos.actor = extra;
        }
        if (extra != nullptr && regional) {
            const int target = slot == EEE::SpawnSlot::Primary ? primary : secondary;
            SPDLOG_INFO("[EEE region] scene={} {} {}/{} spawned", play->sceneNum, variant.name,
                        budget.Spawned(slot) + 1, target);
        }
        if (play->sceneNum == SCENE_LAKE_HYLIA && extra == nullptr) {
            osSyncPrintf("[EEE] Lake Hylia actor spawn rejected on attempt %d\n", attempt + 1);
        }
        return extra != nullptr;
    };
    if (atFireTemple) {
        lobbyStalfos.visit.Tick(trySpawn);
    } else {
        budget.Tick(primary, secondary, true, trySpawn,
                    regional ? EEE::RetryPolicy::UntilTarget : EEE::RetryPolicy::Bounded);
    }
}

void UpdateLocalSmoke() {
    const SmokeCase& test = *ActiveSmokeCase();
    PlayState* play = gPlayState;
    static bool finished = false;
    static bool requestedEntrance = false;
    static bool leftField = false;
    static bool reachedLake = false;
    static int stableFrames = 0;
    static size_t alternate = 0;
    if (std::strcmp(test.name, "fresh") == 0) {
        if (!finished && GameInteractor::IsSaveLoaded() && play->sceneNum == test.scene && play->roomCtx.status == 0) {
            finished = true;
            if (!LINK_IS_ADULT && gSaveContext.fileNum == 0 && gSaveContext.ship.quest.id == QUEST_NORMAL &&
                budget.Spawned() == 0) {
                SPDLOG_INFO("[EEE smoke] PASS fresh: standard child save reached Link's House");
            } else {
                SPDLOG_ERROR("[EEE smoke] FAIL fresh: unexpected save, age, quest or extra enemies");
            }
        }
        return;
    }
    if (!GameInteractor::CanSpawnActor()) {
        return;
    }
    if (finished || play == nullptr || play->roomCtx.status != 0 || play->csCtx.state != CS_STATE_IDLE ||
        play->transitionTrigger != TRANS_TRIGGER_OFF || play->transitionMode != TRANS_MODE_OFF) {
        return;
    }
    const auto travelTo = [&](s16 entrance) {
        play->nextEntranceIndex = entrance;
        play->transitionType = TRANS_TYPE_FADE_BLACK;
        play->transitionTrigger = TRANS_TRIGGER_START;
    };
    if (leftField && !reachedLake) {
        if (play->sceneNum == SCENE_LAKE_HYLIA) {
            reachedLake = true;
            travelTo(test.entrance);
        }
        return;
    }
    if (play->sceneNum != test.scene || play->roomCtx.curRoom.num != test.room) {
        if (!requestedEntrance) {
            requestedEntrance = true;
            travelTo(test.entrance);
        }
        return;
    }
    ++stableFrames;
    const int catalogSize = EEE_RandomizerVariantCount();
    if (catalogSize != 59) {
        finished = true;
        SPDLOG_ERROR("[EEE smoke] FAIL catalog size {}", catalogSize);
        return;
    }
    if (test.scene == SCENE_FIRE_TEMPLE) {
        const Actor* extra = lobbyStalfos.actor;
        if (extra != nullptr && extra->id == ACTOR_EN_TEST && extra->init == nullptr && extra->update != nullptr) {
            finished = true;
            SPDLOG_INFO("[EEE smoke] PASS fire-lobby: extra Stalfos initialized");
        } else if (stableFrames >= 720) {
            finished = true;
            SPDLOG_ERROR("[EEE smoke] FAIL fire-lobby: no live extra Stalfos after {} attempts",
                         lobbyStalfos.visit.Attempts());
        }
        return;
    }
    const bool field = test.scene == SCENE_HYRULE_FIELD;
    const int primary = field ? fieldVisit.members[0].spawned : budget.Spawned(EEE::SpawnSlot::Primary);
    const int secondary = field ? fieldVisit.members[1].spawned : budget.Spawned(EEE::SpawnSlot::Secondary);
    if (field && std::strcmp(test.name, "field-max") == 0 && fieldVisit.prepared &&
        fieldVisit.count != EEE::MaxDifficulty) {
        finished = true;
        SPDLOG_ERROR("[EEE smoke] FAIL field-max: expected {} planned extras, got {}", EEE::MaxDifficulty,
                     fieldVisit.count);
        return;
    }
    if (test.primary == 0 && stableFrames >= 240) {
        finished = true;
        if (fieldVisit.count == 0 && !fieldVisit.bosses[0].spawned) {
            SPDLOG_INFO("[EEE smoke] PASS disabled field: no extras");
        } else {
            SPDLOG_ERROR("[EEE smoke] FAIL disabled field spawned extras");
        }
    } else if (test.primary > 0 && primary == test.primary && secondary == test.secondary) {
        int ready = 0;
        for (const auto* actor : smokeActors) {
            if (actor != nullptr && actor->init == nullptr && actor->update != nullptr) {
                ++ready;
            }
        }
        if (ready == primary + secondary || (field && ready > primary + secondary)) {
            if (test.fieldReentry && !leftField) {
                leftField = true;
                stableFrames = 0;
                SPDLOG_INFO("[EEE smoke] field-return: first visit initialized both extras, leaving for Lake Hylia");
                travelTo(ENTR_LAKE_HYLIA_NORTH_EXIT);
                return;
            }
            finished = true;
            SPDLOG_INFO("[EEE smoke] PASS {}: catalog=59, initialized extras {}/{}", test.name, primary, secondary);
        }
    }
    if (!finished && stableFrames >= 300 && alternate < ARRAY_COUNT(test.alternateEntrances) &&
        test.alternateEntrances[alternate] >= 0) {
        const auto& pos = GET_PLAYER(play)->actor.world.pos;
        const s16 next = test.alternateEntrances[alternate++];
        SPDLOG_INFO("[EEE smoke] {} entrance {} at ({}, {}, {}) gave {}/{} extras in {} attempts; trying entrance {}",
                    test.name, gSaveContext.entranceIndex, pos.x, pos.y, pos.z, primary, secondary, budget.Attempts(),
                    next);
        stableFrames = 0;
        travelTo(next);
    } else if (!finished && stableFrames >= 720) {
        finished = true;
        const auto& pos = GET_PLAYER(play)->actor.world.pos;
        SPDLOG_ERROR("[EEE smoke] FAIL {} entrance {} at ({}, {}, {}): primary {}/{}, secondary {}/{}, attempts {}",
                     test.name, gSaveContext.entranceIndex, pos.x, pos.y, pos.z, primary, test.primary, secondary,
                     test.secondary, field ? fieldVisit.attempts : budget.Attempts());
    }
}

void RegisterHooks() {
    COND_HOOK(OnEnemyDefeat, true, [](void* defeated) {
        for (auto& guay : regionalGuays) {
            if (guay.actor == defeated) {
                guay.defeated = true;
            }
        }
        for (int index = 0; index < ARRAY_COUNT(fieldVisit.bosses); ++index) {
            if (fieldVisit.bosses[index].actor == defeated) {
                SPDLOG_INFO("[EEE miniboss] Iron Knuckle defeated {}", FieldBossSites[index].name);
            }
        }
        for (auto* stalfos : dungeonStalfos) {
            if (stalfos->actor == defeated) {
                stalfos->visit.Defeat();
                SPDLOG_INFO("[EEE dungeon] Extra Stalfos defeated in room {}",
                            static_cast<int>(stalfos->actor->room));
            }
        }
    });
    COND_HOOK(OnActorDestroy, true, [](void* destroyed) {
        for (auto& actor : smokeActors) {
            if (actor == destroyed) {
                actor = nullptr;
            }
        }
        for (auto& extra : pursuitExtras) {
            if (extra == destroyed) {
                extra = nullptr;
            }
        }
        for (auto& guay : regionalGuays) {
            if (guay.actor == destroyed) {
                guay = {};
            }
        }
        for (auto& boss : fieldVisit.bosses) {
            if (boss.actor == destroyed) {
                boss.actor = nullptr;
            }
        }
        if (chestTrial.extra == destroyed) {
            chestTrial.extra = nullptr;
        }
        for (auto* stalfos : dungeonStalfos) {
            if (stalfos->actor == destroyed) {
                stalfos->actor = nullptr;
                stalfos->visit.Unload();
            }
        }
    });
    COND_HOOK(OnSceneInit, true, [](int16_t) { ResetVisit(); });
    COND_HOOK(OnPlayDestroy, true, []() { ResetVisit(); });
    COND_HOOK(OnGameFrameUpdate, true, Update);
    COND_HOOK(OnGameFrameUpdate, ActiveSmokeCase() != nullptr, UpdateLocalSmoke);
}

void DrawFieldRoster(WidgetInfo&) {
    const bool custom = ConfiguredMode() == Mode::CustomPresets;
    ImGui::PushID("EEE Hyrule Field roster");
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::BeginCombo("##Enemies", "Hyrule Field Enemies", ImGuiComboFlags_HeightLarge)) {
        for (int index = 0; index < EEE_RandomizerVariantCount(); ++index) {
            const auto variant = CatalogVariant(index);
            bool selected = custom ? InCustomRoster(index, variant) : InFieldPreset(variant);
            ImGui::PushID(index);
            ImGui::BeginDisabled(!custom);
            if (ImGui::Checkbox(variant.name, &selected)) {
                CVarSetInteger(FieldRosterSetting(index).c_str(), selected);
                CVarSave();
            }
            ImGui::EndDisabled();
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    if (!custom && ImGui::Button("Copy to Custom")) {
        for (int index = 0; index < EEE_RandomizerVariantCount(); ++index) {
            CVarSetInteger(FieldRosterSetting(index).c_str(), InFieldPreset(CatalogVariant(index)));
        }
        CVarSetInteger(ModeSetting, static_cast<int>(Mode::CustomPresets));
        CVarSave();
    }
    ImGui::PopID();
}

void RegisterWidgets() {
    WidgetPath path = {"Enhancements", "Extra Modes", SECTION_COLUMN_3};
    static const std::map<int32_t, const char*> modes = {
        {static_cast<int>(Mode::Disabled), "Disabled"},
        {static_cast<int>(Mode::WorldPresets), "World Presets"},
        {static_cast<int>(Mode::CustomPresets), "Custom Presets"},
    };
    const auto hideWhenDisabled = [](WidgetInfo& info) { info.isHidden = ConfiguredMode() == Mode::Disabled; };
    SohGui::mSohMenu->AddWidget(path, "Expanded Enemy Encounters", WIDGET_CVAR_COMBOBOX)
        .CVar(ModeSetting)
        .Options(UIWidgets::ComboboxOptions().DefaultIndex(static_cast<int>(ConfiguredMode())).ComboMap(modes)
                     .Tooltip("Adds enemies alongside the area's original encounters. "
                              "Field difficulty and roster changes apply on the next visit."));
    SohGui::mSohMenu->AddWidget(path, "EEE Difficulty", WIDGET_CVAR_SLIDER_INT)
        .CVar(DensitySetting)
        .PreFunc(hideWhenDisabled)
        .Options(UIWidgets::IntSliderOptions().Min(1).Max(EEE::MaxDifficulty).DefaultValue(1)
                     .Format("%d")
                     .Tooltip("Controls the number of enemy groups and unlocked boss sites. "
                              "Hyrule Field starts with a pair at level 1 and plans up to ten extras at level 10."));
    SohGui::mSohMenu->AddWidget(path, "EEE Field Bosses", WIDGET_CVAR_CHECKBOX)
        .CVar(FieldBossesSetting)
        .PreFunc(hideWhenDisabled)
        .Options(UIWidgets::CheckboxOptions().DefaultValue(FieldBossesEnabled())
                     .Tooltip("Unlocks one site at levels 1–4, two at 5–8, and three at 9–10. "
                              "Site eligibility is set when the Field visit starts."));
    SohGui::mSohMenu->AddWidget(path, "Hyrule Field Enemies", WIDGET_CUSTOM)
        .Options(UIWidgets::WidgetOptions())
        .PreFunc(hideWhenDisabled)
        .CustomFunction(DrawFieldRoster);
}
static RegisterShipInitFunc init(RegisterHooks);
static RegisterMenuInitFunc menu(RegisterWidgets);
}

extern "C" s32 EEE_FieldBossShouldWake(Actor* actor, PlayState* play) {
    if (play->sceneNum != SCENE_HYRULE_FIELD || actor->xzDistToPlayer > 200.0f ||
        std::fabs(actor->yDistToPlayer) > 70.0f || play->transitionTrigger != TRANS_TRIGGER_OFF ||
        play->transitionMode != TRANS_MODE_OFF || play->csCtx.state != CS_STATE_IDLE) {
        return false;
    }
    const bool isFieldBoss = std::any_of(std::begin(fieldVisit.bosses), std::end(fieldVisit.bosses),
                                        [&](const FieldBossState& boss) { return boss.actor == actor; });
    Player* player = GET_PLAYER(play);
    if (!isFieldBoss || player == nullptr || (player->stateFlags1 & PLAYER_STATE1_DEAD) != 0) {
        return false;
    }
    Vec3f from = actor->world.pos;
    Vec3f to = player->actor.world.pos;
    from.y += 60.0f;
    to.y += 45.0f;
    Vec3f hit{};
    CollisionPoly* poly = nullptr;
    return !BgCheck_AnyLineTest2(&play->colCtx, &from, &to, &hit, &poly, true, true, true, false);
}

extern "C" s32 EEE_LocalSmokeMode() {
    const SmokeCase* test = ActiveSmokeCase();
    if (test == nullptr) {
        return 0;
    }
    return std::strcmp(test->name, "fresh") == 0 ? 2 : 1;
}

extern "C" void EEE_AdjustLocalSmokeStick(PlayState* play, f32* magnitude, s16* angle) {
    const SmokeCase* test = ActiveSmokeCase();
    if (test == nullptr || play->sceneNum != test->scene || !GameInteractor::CanSpawnActor() ||
        play->roomCtx.status != 0 || play->transitionTrigger != TRANS_TRIGGER_OFF ||
        play->transitionMode != TRANS_MODE_OFF) {
        return;
    }
    for (const auto& waypoint : SmokeWaypoints) {
        if (waypoint.scene != test->scene || waypoint.entrance != gSaveContext.entranceIndex) {
            continue;
        }
        static int movementFrames = 0;
        static bool arrived = false;
        if (arrived || movementFrames >= 100) {
            return;
        }
        const Vec3f& pos = GET_PLAYER(play)->actor.world.pos;
        const float dx = waypoint.destination.x - pos.x;
        const float dz = waypoint.destination.z - pos.z;
        if (dx * dx + dz * dz < 18.0f * 18.0f) {
            arrived = true;
            SPDLOG_INFO("[EEE smoke] {} reached its walking waypoint at ({}, {}, {})", test->name, pos.x, pos.y, pos.z);
            return;
        }
        ++movementFrames;
        *magnitude = 35.0f;
        *angle = Math_Atan2S(dz, dx) - Camera_GetInputDirYaw(GET_ACTIVE_CAM(play));
        return;
    }
}

extern "C" s32 EEE_TrailShouldPursue(Actor* actor, PlayState* play) {
    if ((play->sceneNum != SCENE_DEATH_MOUNTAIN_TRAIL && play->sceneNum != SCENE_HYRULE_FIELD) ||
        actor->xzDistToPlayer > 500.0f ||
        std::fabs(actor->yDistToPlayer) > 75.0f || (actor->bgCheckFlags & 1) == 0 ||
        play->roomCtx.status != 0 || play->transitionTrigger != TRANS_TRIGGER_OFF ||
        play->transitionMode != TRANS_MODE_OFF || play->csCtx.state != CS_STATE_IDLE) {
        return false;
    }
    bool tracked = false;
    for (const auto* extra : pursuitExtras) {
        tracked = tracked || extra == actor;
    }
    Player* player = GET_PLAYER(play);
    if (!tracked || player == nullptr ||
        (player->stateFlags1 & (PLAYER_STATE1_DEAD | PLAYER_STATE1_HANGING_OFF_LEDGE |
                                PLAYER_STATE1_CLIMBING_LEDGE)) != 0) {
        return false;
    }

    const Vec3f& start = actor->world.pos;
    const Vec3f& target = player->actor.world.pos;
    Vec3f from{start.x, start.y + 45.0f, start.z};
    Vec3f to{target.x, target.y + 45.0f, target.z};
    Vec3f hit{};
    CollisionPoly* poly = nullptr;
    if (BgCheck_AnyLineTest2(&play->colCtx, &from, &to, &hit, &poly, true, true, true, false)) {
        return false;
    }
    for (int sample = 1; sample <= 4; ++sample) {
        const float fraction = sample / 4.0f;
        const float x = start.x + (target.x - start.x) * fraction;
        const float z = start.z + (target.z - start.z) * fraction;
        const float referenceY = start.y + (target.y - start.y) * fraction;
        float y;
        if (!GroundAt(play, x, z, referenceY, y) || std::fabs(y - referenceY) > 24.0f) {
            return false;
        }
    }
    return true;
}
