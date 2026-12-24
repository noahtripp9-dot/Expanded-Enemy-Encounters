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

Actor* smokeActors[EEE::MaxFieldResidents]{};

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
struct FieldMember {
    const EEE::FieldSite* site = nullptr;
    EnemyVariant variant{};
    s16 height = 0;
    Actor* actor = nullptr;
    Vec3f assigned{};
    int attempts = 0;
    int cooldown = 0;
    int pursuitMemory = 0;
    bool commander = false;
    bool spawned = false;
    bool defeated = false;
    bool retired = false;
    bool drawn = false;
};

struct FieldVisit {
    int difficulty = 5;
    int count = 0;
    int attempts = 0;
    int bossCount = 0;
    bool prepared = false;
    unsigned int frames = 0;
    FieldMember members[EEE::MaxFieldResidents + EEE::MaxFieldBosses]{};
};

FieldVisit fieldVisit;
FieldMember* pendingResident = nullptr;

FieldMember* FindResident(Actor* actor) {
    if (actor != nullptr && fieldVisit.prepared) {
        for (auto& member : fieldVisit.members) {
            if (member.actor == actor) {
                return &member;
            }
        }
    }
    return nullptr;
}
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
TrackedGuay regionalGuays[EEE::MaxFieldResidents];
Actor* pursuitExtras[EEE::MaxFieldResidents]{};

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
    for (const auto& site : EEE::Residents) {
        if (std::strcmp(variant.name, EEE::Catalog[site.variant].name) == 0) {
            return true;
        }
    }
    return false;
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

constexpr char DragonSetting[] = CVAR_ENHANCEMENT("ExpandedEnemyEncounters.X1Volvagia");
bool dragonVisit = false;
bool dragonSpawned = false;
int dragonAttempts = 0;

void ResetVisit() {
    dragonVisit = false;
    dragonSpawned = false;
    dragonAttempts = 0;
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
    pendingResident = nullptr;
    fieldVisit = FieldVisit{};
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
    fieldVisit.difficulty = EEE::DifficultyLevel(CVarGetInteger(DensitySetting, 5));
    if (EEE_RandomizerVariantCount() != ARRAY_COUNT(EEE::Catalog)) {
        SPDLOG_ERROR("[EEE field] Unexpected catalog size");
        return;
    }
    std::vector<int> pool;
    for (int i = 0; i < EEE_RandomizerVariantCount(); ++i) {
        const auto variant = CatalogVariant(i);
        if (std::strcmp(variant.name, EEE::Catalog[i].name) != 0) {
            SPDLOG_ERROR("[EEE field] Catalog mismatch at {}", i);
            return;
        }
        if (mode == Mode::CustomPresets && InCustomRoster(i, variant)) {
            s16 height;
            if (EEE_ResolveRandomizerVariant(variant.actor, variant.catalogParams, play->sceneNum, room, &height)) {
                pool.push_back(i);
            } else {
                SPDLOG_WARN("[EEE field] {} incompatible with this area", variant.name);
            }
        }
    }
    const auto plan = [&](int slot, const EEE::FieldSite& site, int variantIndex, bool commander) {
        auto& member = fieldVisit.members[slot];
        member.variant = CatalogVariant(variantIndex);
        if (!EEE_ResolveRandomizerVariant(member.variant.actor, member.variant.catalogParams, play->sceneNum,
                                          room, &member.height)) {
            SPDLOG_WARN("[EEE field] Skipping incompatible {}", member.variant.name);
            return;
        }
        member.site = &site;
        member.commander = commander;
        member.assigned = {static_cast<float>(site.x), static_cast<float>(site.y), static_cast<float>(site.z)};
    };
    const bool custom = mode == Mode::CustomPresets;
    const int poolSize = static_cast<int>(pool.size());
    if (custom) {
        std::mt19937 random(static_cast<unsigned int>(gSaveContext.ship.stats.fileCreatedAt));
        std::shuffle(pool.begin(), pool.end(), random);
    }
    if (!custom || poolSize > 0) {
        fieldVisit.count = EEE::FieldEnemyTarget(fieldVisit.difficulty);
        for (int i = 0; i < fieldVisit.count; ++i) {
            const auto& site = EEE::Residents[i];
            const int variant = custom ? pool[EEE::CustomIndex(customRosterCursor % poolSize, i, poolSize)]
                                       : site.variant;
            plan(i, site, variant, false);
        }
        if (custom) {
            customRosterCursor += fieldVisit.count;
        }
    }
    fieldVisit.bossCount = FieldBossesEnabled() ? EEE::FieldBossCount(fieldVisit.difficulty) : 0;
    for (int i = 0; i < fieldVisit.bossCount; ++i) {
        const auto& site = EEE::Commanders[i];
        plan(EEE::MaxFieldResidents + i, site, site.variant, true);
    }
    SPDLOG_INFO("[EEE field] Prototype 12 level {}: {} residents, {} commanders, custom={}",
                fieldVisit.difficulty, fieldVisit.count, fieldVisit.bossCount, custom);
}

// Account for distant residents separately from nearby fighters. Leave headroom for native
// enemies, Link's effects, arrows and spawned children. Never evict a live actor to make room.
bool FieldCapacity(PlayState* play, const FieldMember& member, const Vec3f& origin) {
    const auto sword = [](int id) {
        return id == ACTOR_EN_TEST || id == ACTOR_EN_GELDB || id == ACTOR_EN_IK || id == ACTOR_EN_ZF;
    };
    int total = 0;
    int swords = 0;
    int nearby = 0;
    for (int i = 0; i < ACTORCAT_MAX; ++i) {
        const auto& list = play->actorCtx.actorLists[i];
        total += list.length;
        for (Actor* a = list.head; a != nullptr; a = a->next) {
            swords += sword(a->id);
            if (i == ACTORCAT_ENEMY && DistanceXZSquared(a->world.pos, origin) < 1400.0f * 1400.0f) {
                ++nearby;
            }
        }
    }
    return total < 180 && play->actorCtx.actorLists[ACTORCAT_ENEMY].length < 30 && nearby < 16 &&
           (!sword(member.variant.actor) || swords < 20);
}

bool ResidentSiteClear(PlayState* play, FieldMember& member, Vec3f& pos) {
    if (!BossSiteClear(play, pos)) {
        return false;
    }
    const auto& variant = member.variant;
    const bool heavy = (variant.actor == ACTOR_EN_MB && variant.params == 0) ||
                       (variant.actor == ACTOR_EN_PEEHAT && variant.params == -1);
    if (heavy) {
        constexpr int ring[][2] = {{180,0}, {-180,0}, {0,180}, {0,-180}, {127,127},
                                   {127,-127}, {-127,127}, {-127,-127}};
        for (const auto& delta : ring) {
            Vec3f edge{pos.x + delta[0], pos.y, pos.z + delta[1]};
            if (!GroundAt(play, edge.x, edge.z, pos.y, edge.y)) {
                return false;
            }
            Vec3f start{pos.x, pos.y + 65, pos.z};
            edge.y += 65;
            Vec3f hit{};
            CollisionPoly* poly = nullptr;
            if (BgCheck_AnyLineTest2(&play->colCtx, &start, &edge, &hit, &poly, true, true, true, false)) {
                return false;
            }
        }
    }
    if (member.height > 0) {
        Vec3f start{pos.x, pos.y + 15.0f, pos.z};
        Vec3f hit{};
        CollisionPoly* poly = nullptr;
        pos.y += member.height;
        if (BgCheck_AnyLineTest2(&play->colCtx, &start, &pos, &hit, &poly, true, true, true, false) ||
            BgCheck_SphVsFirstPoly(&play->colCtx, &pos, 40.0f)) {
            return false;
        }
    }
    return true;
}

void CheckResident(FieldMember& member, PlayState* play) {
    Actor* actor = member.actor;
    if (actor == nullptr || actor->init != nullptr || member.retired) {
        return;
    }
    if (!member.spawned) {
        // Specialized actors may have native vertical offsets, but must stay at their assigned XZ.
        if (actor->update == nullptr || DistanceXZSquared(member.assigned, actor->world.pos) > 100.0f * 100.0f) {
            SPDLOG_WARN("[EEE field] {} failed initialization or moved outside {}",
                        member.variant.name, member.site->territory);
            member.retired = true;
            if (actor->update != nullptr) {
                Actor_Kill(actor);
            }
            return;
        }
        if (member.commander && actor->id != ACTOR_EN_IK) {
            actor->colChkInfo.health += 6;
        }
        if (actor->id == ACTOR_EN_FIREFLY && actor->targetMode == 2) {
            actor->targetMode = 3;
        }
        if (actor->uncullZoneForward < 1800.0f) {
            actor->uncullZoneForward = 1800.0f;
        }
        member.spawned = true;
        TrackExtra(play, actor, member.variant);
        SPDLOG_INFO("[EEE field] {} {} initialized at {} ({}, {}, {})",
                    member.commander ? "Commander" : "Resident", member.variant.name,
                    member.site->territory, actor->world.pos.x, actor->world.pos.y, actor->world.pos.z);
    }
    if (!member.drawn && actor->isDrawn) {
        member.drawn = true;
        SPDLOG_INFO("[EEE field] First draw pass for {} at {}", member.variant.name, member.site->territory);
    }
}

void UpdateField(PlayState* play, int room, Mode mode) {
    Player* player = GET_PLAYER(play);
    if (player == nullptr || play->csCtx.state != CS_STATE_IDLE ||
        (player->stateFlags1 & PLAYER_STATE1_DEAD) != 0 || Flags_GetClear(play, room)) {
        return;
    }
    if (!fieldVisit.prepared) {
        PrepareFieldVisit(play, room, mode);
    }
    const Vec3f origin = player->actor.world.pos;
    const bool mounted = (player->stateFlags1 & PLAYER_STATE1_ON_HORSE) != 0;
    FieldMember* candidates[EEE::MaxFieldResidents + EEE::MaxFieldBosses]{};
    int count = 0;
    for (auto& member : fieldVisit.members) {
        if (member.site == nullptr || member.retired || member.defeated) {
            continue;
        }
        if (member.actor != nullptr) {
            CheckResident(member, play);
            if (member.spawned && (play->state.input[0].press.button & BTN_Z) &&
                member.actor->xzDistToPlayer < 700.0f) {
                Actor* actor = member.actor;
                Vec3f hit{};
                CollisionPoly* poly = nullptr;
                const bool blocked = BgCheck_AnyLineTest2(&play->colCtx, &player->actor.focus.pos,
                    &actor->focus.pos, &hit, &poly, true, true, true, false);
                SPDLOG_INFO("[EEE target] {} range={} dy={} focus={} mode={} attention={} blocked={} locked={}",
                            member.variant.name, actor->xzDistToPlayer, actor->yDistToPlayer,
                            actor->focus.pos.y - actor->world.pos.y, static_cast<int>(actor->targetMode),
                            (actor->flags & ACTOR_FLAG_ATTENTION_ENABLED) != 0, blocked, player->focusActor == actor);
            }
            continue;
        }
        if (member.spawned || member.attempts >= 8) {
            continue;
        }
        if (member.cooldown > 0) {
            --member.cooldown;
            continue;
        }
        const bool pack = member.variant.actor == ACTOR_EN_WF;
        const float radius = pack ? 950.0f : (mounted ? 4800.0f : 3600.0f);
        const float dist = DistanceXZSquared(origin, member.assigned);
        // Preload outside the draw range. Skip a missed window instead of popping in nearby.
        if (dist > radius * radius || (!pack && (dist < 260.0f * 260.0f ||
            (fieldVisit.frames > 8 && dist < 1900.0f * 1900.0f)))) {
            continue;
        }
        candidates[count++] = &member;
    }
    ++fieldVisit.frames;
    std::sort(candidates, candidates + count, [&](const FieldMember* a, const FieldMember* b) {
        return DistanceXZSquared(a->assigned, origin) < DistanceXZSquared(b->assigned, origin);
    });
    int created = 0;
    for (int i = 0; i < count && created < 4; ++i) {
        auto& member = *candidates[i];
        if (!FieldCapacity(play, member, origin)) {
            continue;
        }
        ++fieldVisit.attempts;
        ++member.attempts;
        member.cooldown = 5;
        const auto& variant = member.variant;
        Vec3f pos = member.assigned;
        // Only the two Wolfos variants may emerge around Link inside a hunting territory.
        const bool pack = variant.actor == ACTOR_EN_WF;
        if (pack ? !FindFieldPosition(play, origin, variant, 0.0f, member.attempts + i, pos)
                 : !ResidentSiteClear(play, member, pos)) {
            if (member.attempts == 8) {
                SPDLOG_WARN("[EEE field] Unsafe site for {} at {}", variant.name, member.site->territory);
            }
            continue;
        }
        member.assigned = pos;
        pendingResident = &member;
        Actor* extra = Actor_Spawn(&play->actorCtx, play, variant.actor, pos.x, pos.y, pos.z, 0,
                                   static_cast<s16>(member.site->yaw), 0, variant.params);
        pendingResident = nullptr;
        if (extra == nullptr) {
            member.assigned.y -= member.height;
            SPDLOG_WARN("[EEE field] Allocation failed for {} at {}", variant.name, member.site->territory);
            continue;
        }
        ++created;
        CheckResident(member, play);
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

// X1 replaces the entire EEE population for this visit. Keep the original Field actors.
void UpdateDragon(PlayState* play) {
    Player* player = GET_PLAYER(play);
    Vec3f site{-250.0f, 0.0f, 1700.0f};
    if (dragonSpawned || dragonAttempts >= 12 || player == nullptr ||
        play->csCtx.state != CS_STATE_IDLE || !CanAddEnemy(play) ||
        (player->stateFlags1 & PLAYER_STATE1_DEAD) != 0 ||
        DistanceXZSquared(site, player->actor.world.pos) > 3200.0f * 3200.0f ||
        DistanceXZSquared(site, player->actor.world.pos) < 350.0f * 350.0f ||
        (dragonAttempts > 0 && play->gameplayFrames % 20 != 0)) {
        return;
    }
    ++dragonAttempts;
    if (!BossSiteClear(play, site)) {
        SPDLOG_WARN("[EEE X1] Castle road placement blocked, attempt {}", dragonAttempts);
        return;
    }
    Actor* boss = Actor_Spawn(&play->actorCtx, play, ACTOR_BOSS_FD2, site.x, site.y, site.z, 0,
                              static_cast<s16>(0x7FFF), 0, 0x5841);
    dragonSpawned = boss != nullptr && boss->update != nullptr;
    SPDLOG_INFO("[EEE X1] Castle road allocation={} attempt={}", dragonSpawned, dragonAttempts);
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
    if (dragonVisit || CVarGetInteger(DragonSetting, 0)) {
        if (!fieldVisit.prepared && play->sceneNum == SCENE_HYRULE_FIELD && room == 0 &&
            StandardEncounterAllowed(play)) {
            dragonVisit = true;
            UpdateDragon(play);
        }
        return;
    }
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
        fieldVisit.count != EEE::MaxFieldResidents) {
        finished = true;
        SPDLOG_ERROR("[EEE smoke] FAIL field-max: expected {} planned extras, got {}", EEE::MaxFieldResidents,
                     fieldVisit.count);
        return;
    }
    if (test.primary == 0 && stableFrames >= 240) {
        finished = true;
        if (fieldVisit.count == 0 && fieldVisit.bossCount == 0) {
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
        for (auto& member : fieldVisit.members) {
            if (member.actor != nullptr && member.actor == defeated) {
                member.defeated = true;
                SPDLOG_INFO("[EEE field] {} defeated at {}", member.variant.name, member.site->territory);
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
        for (auto& member : fieldVisit.members) {
            if (member.actor != nullptr && member.actor == destroyed) {
                SPDLOG_INFO("[EEE field] {} removed at {} initialized={} drew={} defeated={}",
                            member.variant.name, member.site->territory, member.spawned, member.drawn, member.defeated);
                member.actor = nullptr;
                member.retired = true;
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
    const int level = EEE::DifficultyLevel(CVarGetInteger(DensitySetting, 5));
    ImGui::TextDisabled("%s | up to %d residents + %d bosses", custom ? "Custom" : "Regional formations",
                        EEE::FieldEnemyTarget(level), FieldBossesEnabled() ? EEE::FieldBossCount(level) : 0);
    ImGui::PopID();
}

void RegisterWidgets() {
    WidgetPath path = {"Enhancements", "Extra Modes", SECTION_COLUMN_3};
    SohGui::mSohMenu->AddWidget(path, "Prototype X1 - Volvagia", WIDGET_CVAR_CHECKBOX)
        .CVar(DragonSetting)
        .Options(UIWidgets::CheckboxOptions().DefaultValue(false)
                     .Tooltip("Solo ground-form encounter on Castle road. Overrides regular EEE. Change before loading."));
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
        .Options(UIWidgets::IntSliderOptions().Min(1).Max(EEE::MaxDifficulty).DefaultValue(5)
                     .Format("%d / 10")
                     .Tooltip("Level 5 is the standard Field experience. Levels 1–10 plan 2–20 residents "
                              "in fixed territories. Custom uses the same positions with your selected roster."));
    SohGui::mSohMenu->AddWidget(path, "EEE Field Bosses", WIDGET_CVAR_CHECKBOX)
        .CVar(FieldBossesSetting)
        .PreFunc(hideWhenDisabled)
        .Options(UIWidgets::CheckboxOptions().DefaultValue(FieldBossesEnabled())
                     .Tooltip("Unlocks one site at levels 1–4, three at 5–8, and five at 9–10. "
                              "Site eligibility is set when the Field visit starts."));
    SohGui::mSohMenu->AddWidget(path, "Hyrule Field Enemies", WIDGET_CUSTOM)
        .Options(UIWidgets::WidgetOptions())
        .PreFunc(hideWhenDisabled)
        .CustomFunction(DrawFieldRoster);
}
static RegisterShipInitFunc init(RegisterHooks);
static RegisterMenuInitFunc menu(RegisterWidgets);
}

// Actor_Spawn calls this once immediately before Actor_Init. Consume the request before
// an initializer can create children. The slot also survives a deferred object load.
extern "C" void EEE_BindFieldActor(Actor* actor) {
    if (pendingResident != nullptr && pendingResident->variant.actor == actor->id &&
        pendingResident->variant.params == actor->params) {
        pendingResident->actor = actor;
        pendingResident = nullptr;
    }
}

extern "C" s32 EEE_IsFieldResident(Actor* actor) {
    return FindResident(actor) != nullptr;
}

// Called only from idle states. Native attack selection, hit reactions and recovery
// remain in control of combat. Briefly keep pursuing after sight is lost.
extern "C" s32 EEE_FieldWaiting(Actor* actor, PlayState* play) {
    auto* member = FindResident(actor);
    if (member == nullptr) {
        return false;
    }
    if (member->pursuitMemory > 0) {
        --member->pursuitMemory;
        if (actor->xzDistToPlayer < 1500.0f) {
            return false;
        }
    }
    const float alert = member->commander ? 550.0f : 850.0f;
    if (actor->xzDistToPlayer > alert || std::fabs(actor->yDistToPlayer) > 230.0f ||
        play->csCtx.state != CS_STATE_IDLE || play->transitionTrigger != TRANS_TRIGGER_OFF) {
        return true;
    }
    Player* player = GET_PLAYER(play);
    if (player == nullptr) {
        return true;
    }
    Vec3f from = actor->world.pos;
    Vec3f to = player->actor.world.pos;
    from.y += 50.0f;
    to.y += 45.0f;
    Vec3f hit{};
    CollisionPoly* poly = nullptr;
    if (BgCheck_AnyLineTest2(&play->colCtx, &from, &to, &hit, &poly, true, true, true, false)) {
        return true;
    }
    member->pursuitMemory = 100;
    return false;
}

extern "C" void EEE_DragonEvent(Actor* actor, const char* event, int hp) {
    SPDLOG_INFO("[EEE X1] Volvagia {} hp={} at ({}, {}, {})", event, hp, actor->world.pos.x,
                actor->world.pos.y, actor->world.pos.z);
}

extern "C" s32 EEE_FieldBossShouldWake(Actor* actor, PlayState* play) {
    if (play->sceneNum != SCENE_HYRULE_FIELD || actor->xzDistToPlayer > 200.0f ||
        std::fabs(actor->yDistToPlayer) > 70.0f || play->transitionTrigger != TRANS_TRIGGER_OFF ||
        play->transitionMode != TRANS_MODE_OFF || play->csCtx.state != CS_STATE_IDLE) {
        return false;
    }
    const auto* resident = FindResident(actor);
    const bool isFieldBoss = resident != nullptr;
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
