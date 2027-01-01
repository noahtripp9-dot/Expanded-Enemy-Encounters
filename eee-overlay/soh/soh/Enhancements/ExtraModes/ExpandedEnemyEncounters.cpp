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
extern "C" s32 EEE_Navigate_Test(Actor*, s32);
extern "C" s32 EEE_Navigate_Zf(Actor*, s32);
extern "C" s32 EEE_Navigate_GeldB(Actor*, s32);
extern "C" s32 EEE_Navigate_Wf(Actor*, s32);
extern "C" void EEE_FinishNavigate_Wf(Actor*, PlayState*);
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
constexpr char ActiveLimitSetting[] = CVAR_ENHANCEMENT("ExpandedEnemyEncounters.ActiveEnemyLimit");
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
constexpr EnemyVariant Guay{"Guay", ACTOR_EN_CROW, 0, 0};
constexpr EnemyVariant Keese{"Keese", ACTOR_EN_FIREFLY, 2, 2};
struct DungeonPost;
struct FieldMember {
    const EEE::FieldSite* site = nullptr;
    EnemyVariant variant{};
    s16 height = 0;
    Actor* actor = nullptr;
    Vec3f assigned{};
    int attempts = 0;
    int cooldown = 0;
    int pursuitMemory = 0;
    int scene = SCENE_HYRULE_FIELD;
    int room = 0;
    const DungeonPost* dungeonPost = nullptr;
    int savedHealth = -1;
    s16 savedYaw = 0;
    bool alerted = false;
    bool returning = false;
    int variantIndex = -1;
    bool capacityDeferred = false;
    int engagement = -1;
    int admissionOrder = 0;
    bool unloading = false;
    bool returnSpawn = false;
    bool resumeChase = false;
    int unexpectedRemovals = 0;
    int strandedFrames = 0;
    int offPostFrames = 0;
    unsigned int nextRecovery = 0;
    int navigationSide = 1;
    int navigationTime = 0;
    EEE::PursuitProgress progress{};
    Vec3f progressGoal{};
    int submergedFrames = 0;
    int vaultFrame = 0;
    int vaultDuration = 18;
    float vaultHeight = 125.0f;
    int vaultCooldown = 0;
    Vec3f vaultStart{};
    Vec3f vaultEnd{};
    Vec3f initialHome{};
    bool hasHome = false;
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
    unsigned long long configuration = 0;
    bool configurationPending = false;
    unsigned int bridgeProbeFrame = 0;
    bool bridgeTraversable = false;
    unsigned int nextAdaptiveProbe = 0;
    unsigned int nextTerrainRecovery = 0;
    FieldMember members[EEE::MaxFieldResidents + EEE::MaxFieldBosses]{};
};

FieldVisit fieldVisit;
FieldMember* pendingResident = nullptr;
std::map<Actor*, FieldMember*> childOwners;
std::vector<FieldMember*> spawnOwners;
FieldMember* updatingOwner = nullptr;

FieldMember* FindResident(Actor* actor) {
    if (actor == nullptr || actor->id == ACTOR_PLAYER || actor->id == ACTOR_EN_HORSE) return nullptr;
    if (fieldVisit.prepared) {
        for (auto& member : fieldVisit.members) {
            if (member.actor == actor) {
                return &member;
            }
        }
    }
    auto child = childOwners.find(actor);
    return child == childOwners.end() ? nullptr : child->second;
}

constexpr int GuayCap = 2;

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

struct DungeonPost {
    EEE::FieldSite site{nullptr, 0, 0, 0, 0, -1};
    Vec3s alternate{};
    int minDensity = 1;
    bool flyersOnly = false;
};

constexpr int DungeonRoomSlots = 2;
struct DungeonRoom {
    int room;
    s16 nativeEnemies[3];
    DungeonPost posts[DungeonRoomSlots];
    bool checkedPosts = true;
};

// Standard Adult layouts. Only rooms with independent encounters have resident posts.
// These are floor coordinates, including for flyers. The compatibility resolver supplies flight height.
constexpr DungeonRoom FireRooms[] = {
    {1, {ACTOR_EN_FIREFLY, ACTOR_EN_BB, -1},
     {{{"Fire lava-lake stone crossing", 2070, 151, -5, 0, 16, 1, 55}, {1410, 150, -5}, 1, true}}},
    {5, {ACTOR_EN_BW, -1, -1},
     {{{"Fire boulder maze alcoves", 1580, 2800, 255, 0, 54, 5, 55}, {1550, 2800, 405}}}},
    {13, {ACTOR_EN_FIREFLY, -1, -1},
     {{{"Fire upper maze floor", -1300, 4400, 130, 0, 16, 13, 55}, {-1300, 4400, -80}, 1, true},
      {{"Fire upper maze outer ledge", -1855, 4400, 445, 0, 16, 13, 55}, {-1645, 4400, 430}, 7, true}}},
    {16, {ACTOR_EN_BB, -1, -1},
     {{{"Fire Bubble room stone shelf", 775, 2840, -345, 0, 16, 16, 55}, {1375, 2840, -855}, 1, true}}},
    {21, {ACTOR_EN_FIREFLY, -1, -1},
     {{{"Fire lava lift upper landing", 3095, 640, -340, 0, 16, 21, 55}, {3095, 640, 335}, 1, true}}},
};
constexpr DungeonRoom ForestRooms[] = {
    {0, {ACTOR_EN_WF, -1, -1},
     {{{"Forest entry grove", -150, 309, 742, 0, 39, 0, 60}, {-160, 309, 335}},
      {{"Forest entry grove", 225, 309, 705, 0, 34, 0, 60}, {380, 309, 545}, 2}}},
    {7, {ACTOR_EN_DEKUBABA, ACTOR_EN_SW, ACTOR_EN_OKUTA},
     {{{"Forest east courtyard dry bank", 595, 210, -2975, 0, 34, 7, 55}, {595, 207, -2765}, 1, true}}},
    {8, {ACTOR_EN_DEKUBABA, ACTOR_EN_SW, ACTOR_EN_OKUTA},
     {{{"Forest west courtyard dry bank", -1200, 203, -2870, 0, 39, 8, 55}, {-1425, 203, -2795}}}},
};
constexpr DungeonRoom IceRooms[] = {
    {1, {ACTOR_EN_FZ, -1, -1},
     {{{"Ice Cavern Freezard room", 230, -10, 1045, 0, 57, 1, 60}},
      {{"Ice Cavern Freezard room", -265, -10, 1225, 0, 26, 1, 60}, {}, 2}}, false},
};
constexpr DungeonRoom TombRooms[] = {
    {1, {ACTOR_EN_RD, -1, -1},
     {{{"Royal Tomb crypt", -5, 0, 665, 0, 51, 1, 60}, {-260, 0, -40}}}},
};
template <size_t Size>
constexpr bool ValidDungeonRooms(const DungeonRoom (&rooms)[Size], int dedicatedRoom = -1) {
    if (Size * DungeonRoomSlots > EEE::MaxFieldResidents) return false;
    for (size_t index = 0; index < Size; ++index) {
        const auto& room = rooms[index];
        if (room.room == dedicatedRoom || (index > 0 && room.room <= rooms[index - 1].room) ||
            room.posts[0].site.variant < 0) return false;
        for (const auto& post : room.posts) {
            if (post.site.variant < 0) continue;
            if (post.site.room != room.room || post.site.variant >= static_cast<int>(std::size(EEE::Catalog)) ||
                post.minDensity < 1 || post.minDensity > EEE::MaxDifficulty ||
                (room.checkedPosts && post.alternate.x == post.site.x &&
                 post.alternate.y == post.site.y && post.alternate.z == post.site.z)) return false;
        }
    }
    return true;
}
static_assert(ValidDungeonRooms(FireRooms, FireTempleTorchSlugRoom) && FireRooms[0].room > 0);
static_assert(ValidDungeonRooms(ForestRooms, ForestChestRoom) && ForestRooms[0].room == 0);
static_assert(ValidDungeonRooms(IceRooms) && IceRooms[0].posts[1].minDensity == 2);
static_assert(ValidDungeonRooms(TombRooms) && TombRooms[0].posts[1].site.variant < 0);

struct ResidentRegion {
    int scene;
    int room;
    const char* name;
    const char* key;
    const EEE::FieldSite* sites;
    int groups;
    bool hasBosses;
    float chaseLimit;
    bool compact = false;
    const EEE::FieldSite* bosses = nullptr;
    int bossSites = 0;
    const DungeonRoom* rooms = nullptr;
    int roomCount = 0;

    bool dungeon() const { return rooms != nullptr; }
};
constexpr ResidentRegion ResidentRegions[] = {
    {SCENE_HYRULE_FIELD, 0, "Hyrule Field", "HyruleField", EEE::Residents, EEE::EngagementCount, true, 4600.0f, false, EEE::Commanders, EEE::MaxFieldBosses},
    {SCENE_ZORAS_RIVER, 0, "Zora's River", "ZorasRiver", EEE::RiverResidents, 2, false, 10000.0f, false, EEE::RiverBoss, 1},
    {SCENE_GERUDO_VALLEY, 0, "Gerudo Valley", "GerudoValley", EEE::ValleyResidents, 2, false, 8500.0f, false, EEE::ValleyBoss, 1},
    {SCENE_LAKE_HYLIA, 0, "Lake Hylia", "LakeHylia", EEE::LakeResidents, 2, false, 4600.0f, false, EEE::LakeBoss, 1},
    {SCENE_DEATH_MOUNTAIN_TRAIL, 0, "Death Mountain Trail", "DeathMountainTrail", EEE::TrailResidents, 2, false, 4600.0f, true, EEE::TrailBoss, 1},
    {SCENE_SACRED_FOREST_MEADOW, 0, "Sacred Forest Meadow", "SacredForestMeadow", EEE::MeadowResidents, 1, false, 3400.0f, true, EEE::MeadowBoss, 1},
    {SCENE_DESERT_COLOSSUS, 0, "Desert Colossus", "DesertColossus", EEE::ColossusResidents, 2, false, 4600.0f, false, EEE::ColossusBoss, 1},
    {SCENE_KOKIRI_FOREST, -1, "Kokiri Forest", "KokiriForest", EEE::KokiriResidents, 1, false, 3200.0f, true, EEE::KokiriBoss, 1},
    {SCENE_LOST_WOODS, -1, "Lost Woods", "LostWoods", EEE::WoodsResidents, 2, false, 2600.0f, true, EEE::WoodsBoss, 1},
    {SCENE_ZORAS_FOUNTAIN, 0, "Zora's Fountain", "ZorasFountain", EEE::FountainResidents, 1, false, 3300.0f, true, EEE::FountainBoss, 1},
    {SCENE_DEATH_MOUNTAIN_CRATER, -1, "Death Mountain Crater", "DeathMountainCrater", EEE::CraterResidents, 1, false, 2800.0f, true, EEE::CraterBoss, 1},
    {SCENE_HAUNTED_WASTELAND, -1, "Haunted Wasteland", "HauntedWasteland", EEE::WastelandResidents, 1, false, 4000.0f, false, EEE::WastelandBoss, 1},
    {SCENE_MARKET_RUINS, 0, "Ruined Castle Town", "MarketRuins", EEE::RuinsResidents, 1, false, 2300.0f, true, EEE::RuinsBoss, 1},
    {SCENE_GRAVEYARD, -1, "Graveyard", "Graveyard", EEE::GraveResidents, 1, false, 2400.0f, true, EEE::GraveBoss, 1},
    {SCENE_OUTSIDE_GANONS_CASTLE, 0, "Ganon's Castle Exterior", "GanonsCastleExterior", EEE::CastleBoss, 0,
     false, 3000.0f, false, EEE::CastleBoss, 2},
    {SCENE_FIRE_TEMPLE, -1, "Fire Temple", "FireTemple", nullptr, 0,
     false, 1100.0f, true, nullptr, 0, FireRooms, std::size(FireRooms)},
    {SCENE_FOREST_TEMPLE, -1, "Forest Temple", "ForestTemple", nullptr, 0,
     false, 1100.0f, true, nullptr, 0, ForestRooms, std::size(ForestRooms)},
    {SCENE_ICE_CAVERN, -1, "Ice Cavern", "IceCavern", nullptr, 0,
     false, 1000.0f, true, nullptr, 0, IceRooms, std::size(IceRooms)},
    {SCENE_ROYAL_FAMILYS_TOMB, -1, "Royal Family's Tomb", "RoyalTomb", nullptr, 0,
     false, 900.0f, true, nullptr, 0, TombRooms, std::size(TombRooms)},
};

const ResidentRegion* RegionForScene(int scene) {
    for (const auto& region : ResidentRegions) {
        if (region.scene == scene) return &region;
    }
    return nullptr;
}

const DungeonRoom* DungeonRoomFor(const ResidentRegion& region, int room) {
    for (int i = 0; i < region.roomCount; ++i) {
        if (region.rooms[i].room == room) return &region.rooms[i];
    }
    return nullptr;
}

bool InRegionPreset(const ResidentRegion& region, int variant) {
    if (region.dungeon()) {
        for (int i = 0; i < region.roomCount; ++i) {
            for (const auto& post : region.rooms[i].posts) {
                if (post.site.variant == variant) return true;
            }
        }
        return false;
    }
    const auto* end = region.sites + region.groups * EEE::ResidentsPerEngagement;
    return std::any_of(region.sites, end, [&](const EEE::FieldSite& site) { return site.variant == variant; });
}

int SiteRoom(const ResidentRegion& region, const EEE::FieldSite& site) {
    return site.room < 0 ? region.room : site.room;
}

bool RegionAllowsRoom(const ResidentRegion& region, int room) {
    if (region.dungeon()) return DungeonRoomFor(region, room) != nullptr;
    const auto* end = region.sites + region.groups * EEE::ResidentsPerEngagement;
    if (std::any_of(region.sites, end, [&](const EEE::FieldSite& site) {
        return site.variant >= 0 && SiteRoom(region, site) == room;
    })) return true;
    for (int site = 0; site < region.bossSites; ++site) {
        if (SiteRoom(region, region.bosses[site]) == room) return true;
    }
    return false;
}

int RegionSlots(const ResidentRegion& region, int difficulty) {
    return EEE::ResidentsAtDifficulty(difficulty, region.compact);
}

int RegionResidentTarget(const ResidentRegion& region, int level) {
    int count = 0;
    if (region.dungeon()) {
        for (int i = 0; i < region.roomCount; ++i) {
            for (const auto& post : region.rooms[i].posts) {
                count += post.site.variant >= 0 && EEE::DifficultyLevel(level) >= post.minDensity;
            }
        }
        return count;
    }
    for (int group = 0; group < region.groups; ++group) {
        for (int rank = 0; rank < RegionSlots(region, level); ++rank) {
            const int slot = group * EEE::ResidentsPerEngagement + EEE::ResidentSlot(rank, region.compact);
            count += region.sites[slot].variant >= 0;
        }
    }
    return count;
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

void MigrateCustomRoster() {
    constexpr char version[]=CVAR_ENHANCEMENT("ExpandedEnemyEncounters.RosterVersion");
    if(CVarGetInteger(version,0)>=14) return;
    const int primary=CVarGetInteger(LegacySlotSettings[0],0);
    const int secondary=CVarGetInteger(LegacySlotSettings[1],0);
    for(int i=0;i<EEE_RandomizerVariantCount();++i) {
        const auto variant=CatalogVariant(i);
        const bool legacy=(primary==i+2 || secondary==i+2 ||
            (primary==0 && variant.actor==Stalfos.actor) ||
            (secondary==0 && variant.actor==Wolfos.actor));
        const bool fallback=primary==0 && secondary==0 ? InFieldPreset(variant) : legacy;
        CVarSetInteger(FieldRosterSetting(i).c_str(),CVarGetInteger(FieldRosterSetting(i).c_str(),fallback));
    }
    CVarSetInteger(version,14);
    CVarSave();
}
std::string BossSetting(const ResidentRegion& region, int site) {
    if (region.hasBosses) return CVAR_ENHANCEMENT("ExpandedEnemyEncounters.FieldBossSite") + std::to_string(site);
    return CVAR_ENHANCEMENT("ExpandedEnemyEncounters.Bosses.") + std::string(region.key) + ".Site" + std::to_string(site);
}

int RegionBossCount(const ResidentRegion& region, int level) {
    return region.hasBosses ? EEE::FieldBossCount(level) : region.bossSites;
}

std::string RegionRosterSetting(const ResidentRegion& region, int index) {
    if (region.hasBosses) return FieldRosterSetting(index);
    return CVAR_ENHANCEMENT("ExpandedEnemyEncounters.Custom.") + std::string(region.key) + ".Enemy" + std::to_string(index);
}

bool RegionRosterSelected(const ResidentRegion& region, int index) {
    const bool initial = !region.hasBosses && InRegionPreset(region, index);
    return CVarGetInteger(RegionRosterSetting(region, index).c_str(), initial) != 0;
}

bool BossChoice(int variant) {
    return variant >= 0 && variant < static_cast<int>(std::size(EEE::Catalog)) &&
           (EEE::Catalog[variant].role == EEE::Role::Armed ||
            EEE::Catalog[variant].role == EEE::Role::Elite ||
            EEE::Catalog[variant].role == EEE::Role::Heavy);
}

unsigned long long Configuration(const ResidentRegion& region) {
    unsigned long long hash=1469598103934665603ULL;
    const auto mix=[&](int value){hash^=static_cast<unsigned int>(value);hash*=1099511628211ULL;};
    mix(static_cast<int>(ConfiguredMode())); mix(CVarGetInteger(DensitySetting,5));
    for (int i = 0; i < EEE_RandomizerVariantCount(); ++i) mix(RegionRosterSelected(region, i));
    if (region.bossSites > 0) {
        mix(CVarGetInteger(FieldBossesSetting, CVarGetInteger(LegacyIronKnuckleSetting, 0)));
        for (int i = 0; i < region.bossSites; ++i) {
            mix(CVarGetInteger(BossSetting(region, i).c_str(), region.bosses[i].variant));
        }
    }
    return hash;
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


int visitScene = -1;
bool sceneLeaving = false;

bool Flying(int id) {
    return id == ACTOR_EN_CROW || id == ACTOR_EN_FIREFLY || id == ACTOR_EN_PEEHAT ||
           id == ACTOR_EN_BB || id == ACTOR_EN_BILI;
}

bool Walking(int id, int params) {
    return id == ACTOR_EN_TEST || id == ACTOR_EN_ZF || id == ACTOR_EN_GELDB || id == ACTOR_EN_WF ||
           id == ACTOR_EN_TITE || id == ACTOR_EN_SKB || id == ACTOR_EN_RD || id == ACTOR_EN_SKJ ||
           (id == ACTOR_EN_MB && params == -1) || id == ACTOR_EN_IK || id == ACTOR_EN_DODONGO;
}

bool Mobile(const FieldMember& member) {
    return Walking(member.variant.actor, member.variant.params) || Flying(member.variant.actor) ||
           member.variant.actor == ACTOR_EN_TORCH2;
}

void StoreLiveState() {
    for (auto& member : fieldVisit.members) {
        if (member.actor == nullptr || !member.spawned || member.unloading || member.actor->init != nullptr) continue;
        member.assigned = member.actor->world.pos;
        member.savedHealth = member.actor->colChkInfo.health;
        member.savedYaw = member.actor->world.rot.y;
        // Scripted deaths can precede their OnEnemyDefeat event.
        if (member.savedHealth == 0 && member.actor->category == ACTORCAT_ENEMY &&
            member.variant.actor != ACTOR_EN_ANUBICE_TAG) {
            member.defeated = true;
        }
    }
}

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
    pendingResident = nullptr;
    spawnOwners.clear();
    childOwners.clear();
    updatingOwner = nullptr;
    visitScene = -1;
    sceneLeaving = false;
    fieldVisit = FieldVisit{};
    for (auto& guay : regionalGuays) {
        guay = {};
    }
    lobbyStalfos = {};
    gateTrial = {};
    chestTrial = {};
}

bool GroundAt(PlayState* play, float x, float z, float referenceY, float& result, bool dungeonPost = false) {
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
    if (dungeonPost) {
        const auto floorType = func_80041D4C(&play->colCtx, &poly, bgId);
        // The player actor treats these floor types as damage or void-out surfaces.
        if (floorType == 2 || floorType == 3 || floorType == 4 || floorType == 7 || floorType == 12 ||
            SurfaceType_GetSceneExitIndex(&play->colCtx, &poly, bgId) != 0 ||
            SurfaceType_IsWallDamage(&play->colCtx, &poly, bgId)) return false;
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

const char* SiteRejection(PlayState* play, Vec3f& pos, int width, bool dungeonPost) {
    if (!GroundAt(play, pos.x, pos.z, pos.y, pos.y, dungeonPost)) {
        return "no safe floor";
    }
    const float clearance = static_cast<float>(width);
    const float footprint[][2] = {{clearance, 0}, {-clearance, 0}, {0, clearance}, {0, -clearance}};
    for (const auto& offset : footprint) {
        float y;
        if (!GroundAt(play, pos.x + offset[0], pos.z + offset[1], pos.y, y, dungeonPost) ||
            std::fabs(y - pos.y) > 25.0f) {
            return "unsafe footprint or floor edge";
        }
    }
    Vec3f torso{pos.x, pos.y + 90.0f, pos.z};
    Vec3f upper{pos.x, pos.y + 155.0f, pos.z};
    const float body = std::min(60.0f, clearance * 0.78f);
    if (BgCheck_SphVsFirstPoly(&play->colCtx, &torso, body) ||
        BgCheck_SphVsFirstPoly(&play->colCtx, &upper, body)) {
        return "insufficient body clearance";
    }
    for (Actor* enemy = play->actorCtx.actorLists[ACTORCAT_ENEMY].head; enemy; enemy = enemy->next) {
        if (dungeonPost && (enemy->room != play->roomCtx.curRoom.num || enemy->update == nullptr ||
                            std::fabs(pos.y - enemy->world.pos.y) > 170.0f)) continue;
        if (DistanceXZSquared(pos, enemy->world.pos) < 170.0f * 170.0f) {
            return "enemy spacing";
        }
    }
    if (dungeonPost) {
        const auto& transitions = play->transiActorCtx;
        const int room = play->roomCtx.curRoom.num;
        for (int i = 0; i < transitions.numActors; ++i) {
            const auto& door = transitions.list[i];
            if (door.sides[0].room != room && door.sides[1].room != room) continue;
            const Vec3f approach{static_cast<float>(door.pos.x), static_cast<float>(door.pos.y),
                                 static_cast<float>(door.pos.z)};
            if (std::fabs(pos.y - approach.y) < 145.0f &&
                DistanceXZSquared(pos, approach) < 165.0f * 165.0f) return "door approach";
        }
        for (int category = 0; category < ACTORCAT_MAX; ++category) {
            for (Actor* actor = play->actorCtx.actorLists[category].head; actor; actor = actor->next) {
                if (actor->room != room || actor->update == nullptr ||
                    (actor->id != ACTOR_EN_GOROIWA && actor->id != ACTOR_BG_HIDAN_FIREWALL &&
                     actor->id != ACTOR_BG_HIDAN_FWBIG) ||
                    std::fabs(pos.y - actor->world.pos.y) > 145.0f) continue;
                if (DistanceXZSquared(pos, actor->world.pos) < 125.0f * 125.0f) return "moving hazard or firewall";
            }
        }
    }
    return nullptr;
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

bool FitsResidentPost(const ResidentRegion& region, const EEE::FieldSite& site, const EnemyVariant& variant,
                      s16& height, const DungeonPost* dungeonPost = nullptr) {
    const bool broad = variant.actor == ACTOR_EN_PEEHAT || variant.actor == ACTOR_EN_IK ||
        (variant.actor == ACTOR_EN_MB && variant.params == 0) || variant.actor == ACTOR_EN_DODONGO ||
        variant.actor == ACTOR_EN_FLOORMAS || variant.actor == ACTOR_EN_TP || variant.actor == ACTOR_EN_ST;
    if (site.footprint < 65 && broad) return false;
    if (dungeonPost != nullptr) {
        if (dungeonPost->flyersOnly && variant.actor != ACTOR_EN_FIREFLY) return false;
        if (variant.actor != ACTOR_EN_TEST && variant.actor != ACTOR_EN_ZF && variant.actor != ACTOR_EN_WF &&
            variant.actor != ACTOR_EN_FIREFLY && variant.actor != ACTOR_EN_RD &&
            !(region.scene == SCENE_FIRE_TEMPLE && variant.actor == ACTOR_EN_BW)) return false;
    }
    return EEE_ResolveRandomizerVariant(variant.actor, variant.catalogParams, region.scene, SiteRoom(region, site), &height);
}

void PrepareFieldVisit(PlayState* play, const ResidentRegion& region, Mode mode) {
    fieldVisit.prepared = true;
    fieldVisit.configuration = Configuration(region);
    visitScene = play->sceneNum;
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
        if (mode == Mode::CustomPresets && RegionRosterSelected(region, i)) pool.push_back(i);
    }
    const auto plan = [&](int slot, const EEE::FieldSite& site, int variantIndex, bool commander,
                          const DungeonPost* dungeonPost = nullptr) {
        auto& member = fieldVisit.members[slot];
        member.variant = CatalogVariant(variantIndex);
        member.variantIndex = variantIndex;
        if (EEE::UniqueVariant(variantIndex)) {
            for (const auto& existing : fieldVisit.members) {
                if (existing.site != nullptr && existing.variant.actor == member.variant.actor) {
                    SPDLOG_WARN("[EEE field] {} limited to one instance", member.variant.name);
                    return;
                }
            }
        }
        member.scene = region.scene;
        member.room = SiteRoom(region, site);
        member.dungeonPost = dungeonPost;
        if (!FitsResidentPost(region, site, member.variant, member.height, dungeonPost)) {
            SPDLOG_WARN("[EEE field] Skipping incompatible {}", member.variant.name);
            return;
        }
        member.site = &site;
        member.commander = commander;
        member.assigned = {static_cast<float>(site.x), static_cast<float>(site.y), static_cast<float>(site.z)};
    };
    const bool custom = mode == Mode::CustomPresets;
    const bool dungeon = region.dungeon();
    const int groups = dungeon ? region.roomCount : region.groups;
    for (int group = 0; group < groups; ++group) {
        int distribution[std::size(EEE::Catalog)]{};
        int fighters = 0;
        int fighterAllowance = 0;
        const int slots = dungeon ? DungeonRoomSlots : RegionSlots(region, fieldVisit.difficulty);
        for (int index = 0; index < slots; ++index) {
            const int post = EEE::ResidentSlot(index, region.compact);
            fighterAllowance += EEE::FighterSlot(post);
            const int slot = group * (dungeon ? DungeonRoomSlots : EEE::ResidentsPerEngagement) + post;
            const DungeonPost* dungeonPost = dungeon ? &region.rooms[group].posts[index] : nullptr;
            const auto& site = dungeon ? dungeonPost->site : region.sites[slot];
            if (site.variant < 0 || (dungeon && fieldVisit.difficulty < dungeonPost->minDensity)) continue;
            int selected = custom ? -1 : site.variant;
            for (size_t i = 0; custom && i < pool.size(); ++i) {
                const int variant = pool[(group + i) % pool.size()];
                const EnemyVariant candidate = CatalogVariant(variant);
                s16 height;
                if (!FitsResidentPost(region, site, candidate, height, dungeonPost) ||
                    (!dungeon && fighters >= fighterAllowance && EEE::IsFighter(variant)) ||
                    (EEE::UniqueVariant(variant) && std::any_of(std::begin(fieldVisit.members),
                        std::end(fieldVisit.members), [&](const FieldMember& member) {
                            return member.site && member.variantIndex == variant;
                        }))) continue;
                if (selected < 0 || distribution[variant] < distribution[selected]) selected = variant;
            }
            if (selected < 0) continue;
            plan(slot, site, selected, false, dungeonPost);
            if (!fieldVisit.members[slot].site) continue;
            fieldVisit.members[slot].engagement = dungeon ? 0 : group;
            ++distribution[selected];
            fighters += EEE::IsFighter(selected);
            ++fieldVisit.count;
        }
    }
    const int bosses = FieldBossesEnabled() ? RegionBossCount(region, fieldVisit.difficulty) : 0;
    for (int i = 0; i < bosses; ++i) {
        const auto& site = region.bosses[i];
        const int configured = CVarGetInteger(BossSetting(region, i).c_str(), site.variant);
        const int slot = EEE::MaxFieldResidents + i;
        s16 height;
        const bool allowed = BossChoice(configured) && FitsResidentPost(region, site, CatalogVariant(configured), height);
        plan(slot, site, allowed ? configured : site.variant, true);
        fieldVisit.bossCount += fieldVisit.members[slot].site != nullptr;
    }
    SPDLOG_INFO("[EEE field] Prototype 20 {} level {}: {} of {} residents planned, {} bosses, custom={}",
                region.name, fieldVisit.difficulty, fieldVisit.count, RegionResidentTarget(region, fieldVisit.difficulty),
                fieldVisit.bossCount, custom);
}

// Account for distant residents separately from nearby fighters. Leave headroom for native
// enemies, Link's effects, arrows and spawned children. Never evict a live actor to make room.
int ReservedResidentCost() {
    int reserved = 0;
    for (const auto& active : fieldVisit.members) {
        if (active.actor != nullptr) reserved += EEE::ActorCost(active.variantIndex);
    }
    return reserved;
}

int ConfiguredActiveLimit() {
    return EEE::ActiveLimit(CVarGetInteger(ActiveLimitSetting, EEE::DefaultActiveLimit));
}

bool FieldCapacity(PlayState* play, const FieldMember& member, const Vec3f& origin) {
    if (!EEE::CanAdmit(ReservedResidentCost(), EEE::ActorCost(member.variantIndex), ConfiguredActiveLimit())) {
        return false;
    }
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
    return total + EEE::ActorCost(member.variantIndex) < 180 &&
           play->actorCtx.actorLists[ACTORCAT_ENEMY].length < 42 && nearby < 28 &&
           (!sword(member.variant.actor) || swords < 20) &&
           play->colChkCtx.colATCount < 45 && play->colChkCtx.colACCount < 55 &&
           play->colChkCtx.colOCCount < 45;
}

const char* ResidentSiteRejection(PlayState* play, const FieldMember& member, Vec3f& pos, int width = 0,
                                  bool dungeonPost = false) {
    if (const auto* reason = SiteRejection(play, pos, width > 0 ? width : member.site->footprint, dungeonPost)) {
        return reason;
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
                return "heavy actor footprint";
            }
            Vec3f start{pos.x, pos.y + 65, pos.z};
            edge.y += 65;
            Vec3f hit{};
            CollisionPoly* poly = nullptr;
            if (BgCheck_AnyLineTest2(&play->colCtx, &start, &edge, &hit, &poly, true, true, true, false)) {
                return "heavy actor wall clearance";
            }
        }
    }
    if (variant.actor == ACTOR_EN_ST) {
        Vec3f from{pos.x, pos.y + 30.0f, pos.z};
        Vec3f top{pos.x, pos.y + 850.0f, pos.z}, hit{};
        CollisionPoly* poly = nullptr;
        if (!BgCheck_AnyLineTest2(&play->colCtx, &from, &top, &hit, &poly, false, true, false, false)) {
            return "missing ceiling";
        }
    }
    if (member.height > 0) {
        Vec3f start{pos.x, pos.y + 15.0f, pos.z};
        Vec3f hit{};
        CollisionPoly* poly = nullptr;
        pos.y += member.height;
        if (BgCheck_AnyLineTest2(&play->colCtx, &start, &pos, &hit, &poly, true, true, true, false) ||
            BgCheck_SphVsFirstPoly(&play->colCtx, &pos, 40.0f)) {
            return "blocked flight clearance";
        }
    }
    return nullptr;
}

bool ResidentSiteClear(PlayState* play, const FieldMember& member, Vec3f& pos, int width = 0) {
    return ResidentSiteRejection(play, member, pos, width) == nullptr;
}

int ResidentSlotId(const FieldMember& member) {
    return static_cast<int>(&member - fieldVisit.members);
}

Vec3f ResidentPost(const FieldMember& member) {
    return {static_cast<float>(member.site->x), static_cast<float>(member.site->y), static_cast<float>(member.site->z)};
}

bool ClearSegment(PlayState* play, Vec3f from, Vec3f to);

bool FindSpawnPoint(PlayState* play, FieldMember& member, Vec3f& pos, const DungeonRoom* room,
                    const char*& reason) {
    if (room && room->checkedPosts) {
        const Vec3f& player = GET_PLAYER(play)->actor.world.pos;
        const auto check = [&](Vec3f& point) -> const char* {
            if (DistanceXZSquared(player, point) < 145.0f * 145.0f) return "too close to Link";
            return ResidentSiteRejection(play, member, point, 0, true);
        };
        // A return rechecks the authored ground rather than stacking flight height on a previously used spawn.
        pos = ResidentPost(member);
        reason = check(pos);
        if (reason == nullptr) return true;
        const auto& fallback = member.dungeonPost->alternate;
        Vec3f alternate{static_cast<float>(fallback.x), static_cast<float>(fallback.y), static_cast<float>(fallback.z)};
        if (const auto* fallbackReason = check(alternate)) {
            if (member.attempts == 8) {
                SPDLOG_WARN("[EEE dungeon] {} at {} room={} primary rejected: {}; fallback rejected: {}",
                            member.variant.name, member.site->territory, member.room, reason, fallbackReason);
            }
            return false;
        }
        pos = alternate;
        SPDLOG_INFO("[EEE dungeon] {} at {} room={} using fallback after {}", member.variant.name,
                    member.site->territory, member.room, reason);
        return true;
    }
    reason = ResidentSiteRejection(play, member, pos);
    if (reason == nullptr) return true;
    if (!member.returnSpawn || member.attempts < 2) return false;
    const Vec3f reference = member.assigned;
    constexpr float offsets[][2] = {{205,0}, {0,205}, {-205,0}, {0,-205}, {145,145}, {-145,145}, {-145,-145}, {145,-145}};
    const s16 actor = member.variant.actor;
    const bool riverFootprint = member.scene == SCENE_ZORAS_RIVER &&
        (actor == ACTOR_EN_TEST || actor == ACTOR_EN_ZF || actor == ACTOR_EN_WF || actor == ACTOR_EN_TITE ||
         actor == ACTOR_EN_CROW || actor == ACTOR_EN_FIREFLY);
    const int width = riverFootprint ? 60 : member.site->footprint;
    const Vec3f& player = GET_PLAYER(play)->actor.world.pos;
    for (const auto& offset : offsets) {
        Vec3f alternate{reference.x + offset[0], reference.y, reference.z + offset[1]};
        if (DistanceXZSquared(player, alternate) < 320.0f * 320.0f ||
            !ResidentSiteClear(play, member, alternate, width)) continue;
        const Vec3f a{reference.x, reference.y + 45.0f, reference.z};
        const Vec3f b{alternate.x, alternate.y - member.height + 45.0f, alternate.z};
        if (!ClearSegment(play, a, b)) continue;
        pos = alternate;
        return true;
    }
    return false;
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
        if (member.savedHealth >= 0) {
            actor->colChkInfo.health = member.savedHealth;
        } else if (member.commander && actor->id != ACTOR_EN_IK) {
            actor->colChkInfo.health += 6;
        }
        if (actor->id == ACTOR_EN_FIREFLY && actor->targetMode == 2) {
            actor->targetMode = 3;
        }
        if (actor->uncullZoneForward < 1800.0f) {
            actor->uncullZoneForward = 1800.0f;
        }
        member.spawned = true;
        member.retired = false;
        member.unloading = false;
        member.initialHome = actor->home.pos;
        member.hasHome = true;
        if (member.savedHealth >= 0) actor->world.rot.y = actor->shape.rot.y = member.savedYaw;
        if (member.returnSpawn) {
            SPDLOG_INFO("[EEE recovery] scene={} room={} slot={} resumed at {} hp={}", member.scene, member.room,
                        ResidentSlotId(member), member.site->territory, member.savedHealth);
            member.alerted = member.resumeChase;
            member.resumeChase = false;
            member.returnSpawn = false;
        }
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

bool DungeonNativesPresent(PlayState* play, const DungeonRoom& room) {
    for (Actor* actor = play->actorCtx.actorLists[ACTORCAT_ENEMY].head; actor; actor = actor->next) {
        if (actor->room == room.room && actor->init == nullptr && actor->update &&
            actor->colChkInfo.health > 0 && !FindResident(actor) &&
            std::find(std::begin(room.nativeEnemies), std::end(room.nativeEnemies), actor->id) !=
                std::end(room.nativeEnemies)) return true;
    }
    return false;
}

void UpdateField(PlayState* play, const ResidentRegion& region, Mode mode) {
    Player* player = GET_PLAYER(play);
    if (player == nullptr || play->csCtx.state != CS_STATE_IDLE ||
        (player->stateFlags1 & PLAYER_STATE1_DEAD) != 0 || Flags_GetClear(play, play->roomCtx.curRoom.num)) {
        return;
    }
    const auto* dungeonRoom = DungeonRoomFor(region, play->roomCtx.curRoom.num);
    if (dungeonRoom && (Flags_GetTempClear(play, dungeonRoom->room) ||
                        play->transitionTrigger != TRANS_TRIGGER_OFF || play->transitionMode != TRANS_MODE_OFF)) return;
    if (!fieldVisit.prepared) {
        PrepareFieldVisit(play, region, mode);
    }
    const Vec3f origin = player->actor.world.pos;
    const bool canStartDungeonEnemies = !dungeonRoom || DungeonNativesPresent(play, *dungeonRoom);
    const bool mounted = (player->stateFlags1 & PLAYER_STATE1_ON_HORSE) != 0;
    FieldMember* candidates[EEE::MaxFieldResidents + EEE::MaxFieldBosses]{};
    int count = 0;
    for (auto& member : fieldVisit.members) {
        if (member.site == nullptr || member.scene != play->sceneNum || member.room != play->roomCtx.curRoom.num ||
            member.retired || member.defeated) {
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
        if (member.spawned || member.retired || (!canStartDungeonEnemies && !member.returnSpawn)) {
            continue;
        }
        if (member.cooldown > 0) {
            --member.cooldown;
            continue;
        }
        if (member.resumeChase && DistanceXZSquared(origin, member.assigned) > 1700.0f * 1700.0f) {
            member.assigned = ResidentPost(member);
            member.resumeChase = false;
        }
        const float radius = mounted ? 3600.0f : 3000.0f;
        const float dist = DistanceXZSquared(origin, member.assigned);
        const bool checkedPost = dungeonRoom && dungeonRoom->checkedPosts;
        const float minimum = dungeonRoom ? 145.0f : 320.0f;
        if (dist > radius * radius || (!checkedPost && dist < minimum * minimum)) continue;
        if (checkedPost && (!(player->actor.bgCheckFlags & 1) ||
                            std::fabs(origin.y - member.site->y) > 125.0f)) continue;
        if ((member.site->footprint < 65 || member.resumeChase) && std::fabs(origin.y - member.assigned.y) > 290.0f) continue;
        if (!region.dungeon() && !member.returnSpawn && fieldVisit.frames > 8 && dist < 900.0f * 900.0f) {
            Vec3f target = member.assigned;
            target.y += 40.0f;
            if (ClearSegment(play, player->actor.focus.pos, target)) continue;
        }
        candidates[count++] = &member;
    }
    ++fieldVisit.frames;
    if (count == 0) return;
    std::sort(candidates, candidates + count, [&](const FieldMember* a, const FieldMember* b) {
        return DistanceXZSquared(a->assigned, origin) < DistanceXZSquared(b->assigned, origin);
    });
    // When adjacent engagements compete, give the less populated group the first attempt.
    int admittedByGroup[EEE::EngagementCount]{};
    for (const auto& member : fieldVisit.members) {
        if (member.actor && member.engagement >= 0) ++admittedByGroup[member.engagement];
    }
    for (int i = 0; i < count; ++i) {
        auto& member = *candidates[i];
        member.admissionOrder = member.engagement < 0 ? 0 : admittedByGroup[member.engagement]++;
    }
    std::stable_sort(candidates, candidates + count, [](const FieldMember* a, const FieldMember* b) {
        return a->admissionOrder < b->admissionOrder;
    });
    int created = 0;
    for (int i = 0; i < count && created < 4; ++i) {
        auto& member = *candidates[i];
        if (!FieldCapacity(play, member, origin)) {
            if (!member.capacityDeferred) {
                SPDLOG_INFO("[EEE capacity] Deferred {} at {} ({} reserved / {} configured or engine headroom)", member.variant.name,
                            member.site->territory, ReservedResidentCost(), ConfiguredActiveLimit());
                member.capacityDeferred = true;
            }
            continue;
        }
        member.capacityDeferred = false;
        ++fieldVisit.attempts;
        ++member.attempts;
        member.cooldown = member.attempts > 8 ? 75 : 15;
        const auto& variant = member.variant;
        Vec3f pos = member.assigned;
        const char* reason = nullptr;
        if (!FindSpawnPoint(play, member, pos, dungeonRoom, reason)) {
            if (member.attempts == 8 && (!dungeonRoom || !dungeonRoom->checkedPosts)) {
                SPDLOG_WARN("[EEE field] Unsafe site for {} at {} slot={} room={}: {}",
                            variant.name, member.site->territory, ResidentSlotId(member), member.room, reason);
            }
            continue;
        }
        const Vec3f assigned = member.assigned;
        member.assigned = pos;
        pendingResident = &member;
        Actor* extra = Actor_Spawn(&play->actorCtx, play, variant.actor, pos.x, pos.y, pos.z, 0,
                                   static_cast<s16>(member.site->yaw), 0, variant.params);
        pendingResident = nullptr;
        if (extra == nullptr) {
            member.assigned = assigned;
            SPDLOG_WARN("[EEE field] Allocation failed for {} at {}", variant.name, member.site->territory);
            continue;
        }
        ++created;
        CheckResident(member, play);
    }
}


void EnterScene(int scene) {
    ResetVisit();
    visitScene = scene;
}

void KillResidentChildren(FieldMember& member) {
    for (const auto& child : childOwners) {
        if (child.second == &member && child.first->update) Actor_Kill(child.first);
    }
}

void ReleaseResidentToPost(FieldMember& member, Vec3f destination, int cooldown, bool resumeChase = false) {
    KillResidentChildren(member);
    member.unloading = true;
    member.returnSpawn = true;
    member.resumeChase = resumeChase;
    member.alerted = false;
    member.returning = false;
    member.pursuitMemory = 0;
    member.vaultFrame = 0;
    member.progress = {};
    member.submergedFrames = 0;
    member.strandedFrames = 0;
    member.offPostFrames = 0;
    member.attempts = 0;
    member.cooldown = cooldown;
    member.assigned = destination;
    member.savedYaw = static_cast<s16>(member.site->yaw);
    Actor_Kill(member.actor);
}

bool ResidentSubmerged(PlayState* play, const FieldMember& member, float& surface) {
    if (!Walking(member.actor->id, member.variant.params) ||
        member.actor->id == ACTOR_EN_TITE) return false;
    const Vec3f& pos = member.actor->world.pos;
    WaterBox* water = nullptr;
    return WaterBox_GetSurface1(play, &play->colCtx, pos.x, pos.z, &surface, &water) && pos.y < surface - 15.0f;
}

bool TryTerrainRecovery(PlayState* play, const ResidentRegion& region, FieldMember& member, Player& player,
                        bool submerged);

void PursuitFrame(PlayState* play, const ResidentRegion& region) {
    Player* player = GET_PLAYER(play);
    if (player == nullptr || (player->stateFlags1 & PLAYER_STATE1_DEAD)) return;
    if (play->transitionTrigger != TRANS_TRIGGER_OFF || play->transitionMode != TRANS_MODE_OFF) {
        sceneLeaving = true;
        return;
    }
    StoreLiveState();
    for (auto& member : fieldVisit.members) {
        Actor* actor = member.actor;
        if (!actor || !member.spawned || member.unloading || member.defeated || member.savedHealth <= 0 || !actor->update) continue;
        const Vec3f post = ResidentPost(member);
        if (member.room != play->roomCtx.curRoom.num) {
            ReleaseResidentToPost(member, post, 24);
            continue;
        }
        float waterSurface;
        const bool submerged = ResidentSubmerged(play, member, waterSurface);
        if (submerged) {
            if (member.submergedFrames < 120) ++member.submergedFrames;
        } else {
            member.submergedFrames = 0;
        }
        const float leash = member.commander ? 3800.0f : region.chaseLimit;
        const float playerFromPost = DistanceXZSquared(post, player->actor.world.pos);
        const bool tracksElevation = !region.dungeon() && !member.commander &&
            playerFromPost <= leash * leash && Walking(actor->id, member.variant.params);
        const bool groundedPlayer = (player->actor.bgCheckFlags & 1) && player->actor.floorHeight > BGCHECK_Y_MIN;
        if (!tracksElevation) {
            member.offPostFrames = 0;
        } else if (groundedPlayer) {
            if (EEE::LargeHeightMismatch(post.y, actor->world.pos.y, player->actor.floorHeight)) {
                if (member.offPostFrames < 180) ++member.offPostFrames;
            } else {
                member.offPostFrames = 0;
            }
        }
        if (!region.dungeon() && play->csCtx.state == CS_STATE_IDLE && playerFromPost <= leash * leash &&
            TryTerrainRecovery(play, region, member, *player, submerged)) continue;
        if (member.alerted && (playerFromPost > leash * leash ||
            (member.strandedFrames == 0 && member.offPostFrames == 0 && DistanceXZSquared(post, actor->world.pos) > leash * leash))) {
            member.returning = true;
            member.alerted = false;
            member.pursuitMemory = 0;
            if (member.vaultFrame && actor->id == ACTOR_EN_WF) EEE_FinishNavigate_Wf(actor, play);
            member.vaultFrame = 0;
            actor->home.pos = member.initialHome;
        }
        if (member.returning && playerFromPost < 1400.0f * 1400.0f) member.returning = false;
        const bool away = playerFromPost > 4500.0f * 4500.0f && actor->xzDistToPlayer > 1600.0f;
        if (member.alerted || actor->isDrawn || player->focusActor == actor || !away) continue;
        // Release the whole assembly after it is out of view. The slot retains its variant and health.
        SPDLOG_INFO("[EEE home] {} released to post at {} slot={} room={} hp={}", member.variant.name,
                    member.site->territory, ResidentSlotId(member), member.room, member.savedHealth);
        ReleaseResidentToPost(member, post, member.cooldown);
    }
}

// Collision probes use the current scene's static and dynamic geometry.
bool TraversalFloor(PlayState* play, const Vec3f& p, float reference, float& y, float maximumStep) {
    CollisionPoly poly{};
    s32 bgId;
    Vec3f ray{p.x, reference + maximumStep + 20.0f, p.z};
    y = BgCheck_AnyRaycastFloor2(&play->colCtx, &poly, &bgId, &ray);
    if (!std::isfinite(y) || y <= BGCHECK_Y_MIN || std::fabs(y - reference) > maximumStep ||
        poly.normal.y < 22937) return false;
    WaterBox* water = nullptr;
    float surface;
    return !WaterBox_GetSurface1(play, &play->colCtx, p.x, p.z, &surface, &water) || surface < y;
}

bool ClearSegment(PlayState* play, Vec3f from, Vec3f to) {
    Vec3f hit{};
    CollisionPoly* poly = nullptr;
    return !BgCheck_AnyLineTest2(&play->colCtx, &from, &to, &hit, &poly, true, true, true, true);
}

void PreparePursuer(Actor* actor, PlayState* play) {
    auto* member = FindResident(actor);
    if (member == nullptr || member->actor != actor || member->defeated || actor->init != nullptr ||
        actor->colChkInfo.health == 0) return;
    if (member->dungeonPost != nullptr || member->returning || member->room != play->roomCtx.curRoom.num) return;
    if (!member->alerted && Mobile(*member)) {
        Vec3f eye = actor->world.pos;
        Vec3f target = GET_PLAYER(play)->actor.world.pos;
        eye.y += 45; target.y += 45;
        if (actor->xzDistToPlayer < (member->commander ? 550.0f : (EEE::IsFighter(member->variantIndex) ? 850.0f : 1250.0f)) &&
            std::fabs(actor->yDistToPlayer) < 230.0f && ClearSegment(play, eye, target)) {
            member->alerted = true;
            SPDLOG_INFO("[EEE pursuit] {} alerted at {}", member->variant.name, member->site->territory);
        }
    }
    if (member->vaultCooldown > 0) --member->vaultCooldown;
    if (!member->alerted) return;
    const auto id = actor->id;
    if (Flying(id)) {
        // Moving hunting center. Keep ground-based Peahat's planted home intact.
        {
            actor->home.pos = GET_PLAYER(play)->actor.world.pos;
            actor->home.pos.y += id == ACTOR_EN_PEEHAT && member->variant.catalogParams != 1 ? 0.0f :
                                     (member->height > 0 ? member->height : 80.0f);
        }
    } else if (Walking(id, member->variant.params) && id != ACTOR_EN_SKJ && id != ACTOR_EN_WF) {
        // Wolfos emergence anchors world Y to home Y before becoming visible.
        actor->home.pos = actor->world.pos;
    } else if (id == ACTOR_EN_SKJ) {
        actor->home.pos = actor->world.pos; // retreat recovers here rather than despawning
    }
}

bool NavigationAnimation(Actor* actor, bool vault) {
    switch (actor->id) {
        case ACTOR_EN_TEST: return EEE_Navigate_Test(actor, vault);
        case ACTOR_EN_ZF: return EEE_Navigate_Zf(actor, vault);
        case ACTOR_EN_GELDB: return EEE_Navigate_GeldB(actor, vault);
        case ACTOR_EN_WF: return EEE_Navigate_Wf(actor, vault);
        default: return false;
    }
}
struct PilotLink {
    Vec3f from;
    Vec3f to;
    float arcHeight;
    int frames;
    const char* name;
};

constexpr PilotLink RiverLinks[] = {
    {{-1450.0f, 100.0f, 175.0f}, {-1125.0f, 100.0f, 175.0f}, 120.0f, 25, "River bank crossing"},
    {{85.0f, 160.0f, 150.0f}, {270.0f, 570.0f, 150.0f}, 260.0f, 34, "River terrace ledge"},
};

struct PilotRoute {
    Vec3f goal;
    const PilotLink* jump = nullptr;
    bool backwards = false;
    bool holdsAtGoal = false;
    bool onBridge = false;
};

bool ValleyBridgeTraversable(PlayState* play) {
    if (fieldVisit.frames < fieldVisit.bridgeProbeFrame) return fieldVisit.bridgeTraversable;
    fieldVisit.bridgeProbeFrame = fieldVisit.frames + 30;
    fieldVisit.bridgeTraversable = false;
    float floor = 34.0f;
    // The repaired bridge is a dynamic collision actor. Sample the deck and slope all the way across.
    for (int x = -675; x <= 675; x += 25) {
        Vec3f point{static_cast<float>(x), floor, -120.0f};
        float nextFloor;
        if (!TraversalFloor(play, point, floor, nextFloor, 29.0f)) return false;
        float edgeFloor;
        point.z -= 24.0f;
        if (!TraversalFloor(play, point, nextFloor, edgeFloor, 18.0f)) return false;
        point.z += 48.0f;
        if (!TraversalFloor(play, point, nextFloor, edgeFloor, 18.0f)) return false;
        floor = nextFloor;
    }
    fieldVisit.bridgeTraversable = true;
    return true;
}

PilotRoute PursuitRoute(PlayState* play, const FieldMember& member, Vec3f pos, Vec3f target) {
    if (member.returning) return {target};
    if (member.scene == SCENE_ZORAS_RIVER) {
        const bool actorOnTerrace = pos.y > 495.0f && pos.x > 120.0f && pos.x < 1120.0f &&
            pos.z > -1250.0f && pos.z < 260.0f;
        const bool targetOnTerrace = target.y > 495.0f && target.x > 120.0f && target.x < 1120.0f &&
            target.z > -1250.0f && target.z < 260.0f;
        const bool terraceCrossing = actorOnTerrace != targetOnTerrace &&
            (actorOnTerrace ? target.y < 390.0f : pos.y < 390.0f);
        const bool actorWest = pos.x < -1280.0f;
        const bool targetWest = target.x < -1280.0f;
        if (!actorOnTerrace && actorWest != targetWest &&
            pos.y < 220.0f && (target.y < 250.0f || targetOnTerrace)) {
            const auto& link = RiverLinks[0];
            return {actorWest ? link.from : link.to, &link, !actorWest};
        }
        if (terraceCrossing) {
            const auto& link = RiverLinks[1];
            return {actorOnTerrace ? link.to : link.from, &link, actorOnTerrace};
        }
    } else if (member.scene == SCENE_GERUDO_VALLEY && pos.y > -190.0f && target.y > -190.0f) {
        const bool onBridge = std::fabs(pos.x) < 685.0f && std::fabs(pos.z + 120.0f) < 74.0f;
        const bool wantsCrossing = (pos.x <= 0.0f && target.x > -300.0f) ||
            (pos.x > 0.0f && target.x < 400.0f);
        if (onBridge || wantsCrossing) {
            const bool safe = ValleyBridgeTraversable(play);
            const float side = pos.x <= 0.0f ? -1.0f : 1.0f;
            if (!safe || !onBridge) {
                return {{side * 675.0f, 34.0f, -120.0f}, nullptr, false, !safe, false};
            }
            if (std::fabs(target.x) < 640.0f && std::fabs(target.z + 120.0f) < 75.0f) {
                return {{target.x, target.y, -120.0f}, nullptr, false, false, true};
            }
            return {{target.x > 0.0f ? 695.0f : -695.0f, 34.0f, -120.0f}, nullptr, false, false, true};
        }
    }
    return {target};
}

Vec3f TraversalArc(Vec3f from, Vec3f to, float height, float t) {
    return {from.x + (to.x - from.x) * t,
            from.y + (to.y - from.y) * t + std::sin(t * static_cast<float>(M_PI)) * height,
            from.z + (to.z - from.z) * t};
}

bool ArcSegmentClear(PlayState* play, Vec3f from, Vec3f to) {
    for (float height : {24.0f, 55.0f, 88.0f}) {
        Vec3f a{from.x, from.y + height, from.z}, b{to.x, to.y + height, to.z};
        if (!ClearSegment(play, a, b) || BgCheck_SphVsFirstPoly(&play->colCtx, &b, 19.0f)) return false;
    }
    return true;
}

bool StartTraversal(PlayState* play, Actor* actor, FieldMember& member, Vec3f landing,
                    float arcHeight, int frames, const char* route) {
    const Vec3f start = actor->world.pos;
    const float floor = landing.y;
    constexpr float footprint[][2] = {{-26,0}, {26,0}, {0,-26}, {0,26}};
    for (const auto& offset : footprint) {
        Vec3f edge{landing.x + offset[0], landing.y, landing.z + offset[1]};
        if (!TraversalFloor(play, edge, floor, edge.y, 18.0f)) return false;
    }

    const Player* player = GET_PLAYER(play);
    if (DistanceXZSquared(player->actor.world.pos, landing) < 100.0f * 100.0f &&
        std::fabs(player->actor.world.pos.y - floor) < 85.0f) return false;
    for (Actor* other = play->actorCtx.actorLists[ACTORCAT_ENEMY].head; other; other = other->next) {
        if (other != actor && other->update && std::fabs(other->world.pos.y - floor) < 90.0f &&
            DistanceXZSquared(other->world.pos, landing) < 65.0f * 65.0f) return false;
    }
    for (const auto& other : fieldVisit.members) {
        if (&other != &member && other.actor && other.vaultFrame &&
            DistanceXZSquared(other.vaultEnd, landing) < 65.0f * 65.0f &&
            std::fabs(other.vaultEnd.y - floor) < 90.0f) return false;
    }

    Vec3f prev = start;
    for (int step = 1; step <= frames; ++step) {
        const Vec3f next = TraversalArc(start, landing, arcHeight, static_cast<float>(step) / frames);
        if (!ArcSegmentClear(play, prev, next)) return false;
        prev = next;
    }
    if (!NavigationAnimation(actor, true)) return false;
    member.vaultStart = start;
    member.vaultEnd = landing;
    member.vaultDuration = frames;
    member.vaultHeight = arcHeight;
    member.vaultFrame = 1;
    member.progress = {};
    actor->world.rot.y = actor->shape.rot.y = Math_Vec3f_Yaw(&actor->world.pos, &landing);
    SPDLOG_INFO("[EEE traversal] {} using {}", member.variant.name, route);
    return true;
}

bool TryPilotJump(PlayState* play, Actor* actor, FieldMember& member, const PilotRoute& route) {
    const PilotLink& link = *route.jump;
    Vec3f landing = route.backwards ? link.from : link.to;
    if (!TraversalFloor(play, landing, landing.y, landing.y, 35.0f)) return false;
    return StartTraversal(play, actor, member, landing, link.arcHeight, link.frames, link.name);
}

bool PlayerCombatFloor(PlayState* play, Vec3f& floor) {
    const Actor& player = GET_PLAYER(play)->actor;
    floor = player.world.pos;
    if (player.floorHeight <= BGCHECK_Y_MIN || player.floorHeight > floor.y + 28.0f ||
        floor.y - player.floorHeight > 550.0f) return false;
    floor.y = player.floorHeight;
    return TraversalFloor(play, floor, floor.y, floor.y, 28.0f);
}

bool RecoveryFloor(PlayState* play, Vec3f& point) {
    CollisionPoly poly{};
    s32 bgId;
    Vec3f ray{point.x, point.y + 53.0f, point.z};
    const float floor = BgCheck_AnyRaycastFloor2(&play->colCtx, &poly, &bgId, &ray);
    if (!TraversalFloor(play, point, point.y, point.y, 32.0f) || std::fabs(floor - point.y) > 2.0f ||
        bgId != BGCHECK_SCENE || SurfaceType_GetSceneExitIndex(&play->colCtx, &poly, bgId) != 0) return false;
    return true;
}

bool TryTerrainRecovery(PlayState* play, const ResidentRegion& region, FieldMember& member, Player& player,
                        bool submerged) {
    Actor* actor = member.actor;
    const Vec3f post = ResidentPost(member);
    const float heightLost = post.y - actor->world.pos.y;
    const bool belowFight = player.actor.floorHeight - actor->world.pos.y > 215.0f;
    const bool prolongedMismatch = member.offPostFrames >= 75;
    const bool stuck = submerged || (belowFight && (heightLost > 145.0f || member.progress.stalledFrames >= 52)) ||
        prolongedMismatch;
    if ((!member.alerted && !prolongedMismatch) || member.commander || !Walking(actor->id, member.variant.params) || !stuck) {
        member.strandedFrames = 0;
        return false;
    }
    if (member.strandedFrames < 60) ++member.strandedFrames;
    const unsigned int frame = play->gameplayFrames;
    if ((!prolongedMismatch && (member.strandedFrames < 60 || member.returning)) ||
        member.vaultFrame || actor->colorFilterTimer || frame < member.nextRecovery || frame < fieldVisit.nextTerrainRecovery ||
        (player.stateFlags1 & PLAYER_STATE1_ON_HORSE) || !(player.actor.bgCheckFlags & 1)) return false;
    member.nextRecovery = frame + 32;
    fieldVisit.nextTerrainRecovery = frame + 8;

    Vec3f playerFloor;
    if (!PlayerCombatFloor(play, playerFloor) || !RecoveryFloor(play, playerFloor)) {
        if (member.offPostFrames >= 165 && player.focusActor != actor) {
            SPDLOG_INFO("[EEE recovery] scene={} room={} slot={} prolonged elevation mismatch; queued at post",
                        member.scene, member.room, ResidentSlotId(member));
            ReleaseResidentToPost(member, post, 55);
            return true;
        }
        return false;
    }
    constexpr s16 directions[] = {0x4000, -0x4000, -0x6000, 0x6000, -0x8000, 0x2800, -0x2800};
    constexpr float distances[] = {485.0f, 665.0f};
    for (float distance : distances) {
        for (s16 offset : directions) {
            const s16 yaw = player.actor.shape.rot.y + offset;
            Vec3f land{playerFloor.x + distance * Math_SinS(yaw), playerFloor.y,
                       playerFloor.z + distance * Math_CosS(yaw)};
            if (DistanceXZSquared(post, land) > region.chaseLimit * region.chaseLimit ||
                !RecoveryFloor(play, land)) continue;
            if (member.scene == SCENE_GERUDO_VALLEY && land.x > -400.0f && land.x < 485.0f) continue;

            // Keep the landing on Link's connected floor and off exit polygons.
            Vec3f previous = playerFloor;
            bool connected = true;
            for (int step = 1; step <= 8; ++step) {
                const float t = step / 8.0f;
                Vec3f sample{playerFloor.x + (land.x - playerFloor.x) * t, previous.y,
                             playerFloor.z + (land.z - playerFloor.z) * t};
                if (!RecoveryFloor(play, sample) ||
                    !ClearSegment(play, {previous.x, previous.y + 42.0f, previous.z},
                                       {sample.x, sample.y + 42.0f, sample.z})) {
                    connected = false;
                    break;
                }
                previous = sample;
            }
            if (!connected || player.focusActor == actor) continue;

            Vec3f safe = land;
            if (!ResidentSiteClear(play, member, safe)) continue;
            if (NavigationAnimation(actor, false)) {
                actor->world.pos = safe;
                actor->prevPos = safe;
                actor->velocity = {};
                actor->colChkInfo.displacement = {};
                actor->floorHeight = safe.y;
                actor->home.pos = safe;
                member.assigned = safe;
                member.submergedFrames = 0;
                member.strandedFrames = 0;
                member.offPostFrames = 0;
                member.returning = false;
                member.alerted = true;
                member.progress = {};
                member.vaultCooldown = 55;
                if (actor->id == ACTOR_EN_WF) EEE_FinishNavigate_Wf(actor, play);
            } else {
                ReleaseResidentToPost(member, land, 16, true);
            }
            SPDLOG_INFO("[EEE recovery] scene={} room={} slot={} relocated {} on the combat floor hp={}",
                        member.scene, member.room, ResidentSlotId(member), member.variant.name, member.savedHealth);
            return true;
        }
    }
    if (player.focusActor != actor && (member.offPostFrames >= 165 ||
        (!actor->isDrawn && (submerged || heightLost > 420.0f) && actor->xzDistToPlayer > 900.0f))) {
        SPDLOG_INFO("[EEE recovery] scene={} room={} slot={} no safe combat floor; queued at post",
                    member.scene, member.room, ResidentSlotId(member));
        ReleaseResidentToPost(member, post, 55);
        return true;
    }
    return false;
}

bool TryAdaptiveJump(PlayState* play, Actor* actor, FieldMember& member, Vec3f target, bool waterEscape) {
    const Vec3f start = actor->world.pos;
    const unsigned int frame = play->gameplayFrames;
    if (member.vaultCooldown > 0 || frame < fieldVisit.nextAdaptiveProbe) return false;
    fieldVisit.nextAdaptiveProbe = frame + 3;
    member.vaultCooldown = 24;

    Vec3f floorTarget;
    if (PlayerCombatFloor(play, floorTarget)) target = floorTarget;
    else if (!waterEscape) return false;

    // Never use adaptive movement to bypass Valley's story-dependent bridge.
    if (member.scene == SCENE_GERUDO_VALLEY && (start.y < -320.0f ||
        ((start.x < 0.0f) != (target.x < 0.0f) && std::fabs(start.x) < 900.0f))) return false;

    const float gap = std::sqrt(DistanceXZSquared(start, target));
    if (!waterEscape && gap > 1050.0f) return false;
    const s16 yaw = Math_Vec3f_Yaw(&actor->world.pos, &target);
    constexpr int angles[] = {0, 0x1400, -0x1400, 0x2800, -0x2800};
    const float firstRange = gap < 260.0f ? 105.0f : 195.0f;
    const float ranges[] = {firstRange, 305.0f, 425.0f};
    for (float range : ranges) {
        for (int offset : angles) {
            Vec3f landing{start.x + range * Math_SinS(yaw + offset), target.y,
                          start.z + range * Math_CosS(yaw + offset)};
            if (!TraversalFloor(play, landing, target.y, landing.y, waterEscape ? 115.0f : 74.0f)) continue;
            const float rise = landing.y - start.y;
            if (rise > 430.0f || rise < -555.0f) continue;
            const float progress = gap - std::sqrt(DistanceXZSquared(landing, target));
            if (!waterEscape && progress < 45.0f &&
                std::fabs(target.y - start.y) - std::fabs(target.y - landing.y) < 100.0f) continue;

            const float height = std::max(105.0f, std::fabs(rise) * 0.65f);
            const int duration = 22 + static_cast<int>(std::min(16.0f, std::fabs(rise) / 30.0f + range / 75.0f));
            if (StartTraversal(play, actor, member, landing, height, duration,
                               waterEscape ? "dry-bank escape" : "checked terrain link")) return true;
        }
    }
    return false;
}

s32 MovePursuer(Actor* actor) {
    PlayState* play = gPlayState;
    auto* member = FindResident(actor);
    if (!play || !member || member->actor != actor || member->dungeonPost != nullptr || member->room != play->roomCtx.curRoom.num) return false;
    const Player* player = GET_PLAYER(play);
    if ((!member->alerted && !member->returning) || member->defeated || actor->colChkInfo.health == 0 ||
        actor->colorFilterTimer != 0 || actor->init != nullptr || play->transitionTrigger != TRANS_TRIGGER_OFF ||
        play->transitionMode != TRANS_MODE_OFF || play->csCtx.state != CS_STATE_IDLE || !player ||
        (player->stateFlags1 & PLAYER_STATE1_DEAD)) {
        if (member->vaultFrame > 0) {
            if (actor->id == ACTOR_EN_WF) EEE_FinishNavigate_Wf(actor, play);
            member->vaultFrame = 0;
            member->vaultCooldown = 50;
        }
        return false;
    }
    if (member->vaultFrame > 0) {
        if ((member->vaultDuration == 18 || actor->id == ACTOR_EN_WF) && !NavigationAnimation(actor, false)) {
            member->vaultFrame = 0;
            return false;
        }
        const float t = static_cast<float>(member->vaultFrame) / member->vaultDuration;
        const Vec3f next = TraversalArc(member->vaultStart, member->vaultEnd, member->vaultHeight, t);
        Vec3f a = actor->world.pos, b = next;
        a.y += 45; b.y += 45;
        if (!ClearSegment(play, a, b) ||
            (member->vaultDuration != 18 && !ArcSegmentClear(play, actor->world.pos, next))) {
            member->vaultFrame = 0;
            member->vaultCooldown = 50;
            if (actor->id == ACTOR_EN_WF) EEE_FinishNavigate_Wf(actor, play);
            return false;
        }
        actor->world.pos = next;
        actor->velocity.y = 0;
        if (++member->vaultFrame > member->vaultDuration) {
            member->vaultFrame = 0;
            member->vaultCooldown = member->vaultDuration == 18 ? 35 : 55;
            actor->world.pos = member->vaultEnd;
            if (actor->id == ACTOR_EN_WF) EEE_FinishNavigate_Wf(actor, play);
        }
        return true;
    }
    if (!NavigationAnimation(actor, false)) return false;
    float riverSurface;
    const bool wet = ResidentSubmerged(play, *member, riverSurface);
    const Vec3f playerPosition = player->actor.world.pos;
    if (wet && riverSurface - actor->world.pos.y < 100.0f && member->submergedFrames >= 12 &&
        !member->returning && TryAdaptiveJump(play, actor, *member, playerPosition, true)) return true;

    // Native close combat, jumps, damage and negative-speed recovery remain authoritative.
    if (!Walking(actor->id, member->variant.params) || actor->id == ACTOR_EN_TITE || actor->id == ACTOR_EN_SKJ ||
        !(actor->bgCheckFlags & 1) || actor->velocity.y > 0.5f || actor->speedXZ < 0.0f ||
        actor->speedXZ > 12.0f) return false;
    const Vec3f target = member->returning ? actor->home.pos : playerPosition;
    if (actor->xzDistToPlayer < 280.0f) {
        if (member->returning || member->scene == SCENE_HYRULE_FIELD) return false;
        Vec3f eye = actor->world.pos;
        eye.y += 48.0f;
        if (std::fabs(actor->yDistToPlayer) < 95.0f && ClearSegment(play, eye, player->actor.focus.pos)) {
            member->progress = {};
            return false;
        }
    }
    const PilotRoute route = PursuitRoute(play, *member, actor->world.pos, target);
    const float routeDistance = DistanceXZSquared(actor->world.pos, route.goal);
    if (DistanceXZSquared(route.goal, member->progressGoal) > 240.0f * 240.0f ||
        std::fabs(route.goal.y - member->progressGoal.y) > 100.0f) {
        member->progress = {};
        member->progressGoal = route.goal;
    }
    const bool stalled = member->progress.Observe(std::sqrt(routeDistance));
    if (route.jump && routeDistance < 32.0f * 32.0f && std::fabs(actor->world.pos.y - route.goal.y) < 45.0f) {
        if (member->vaultCooldown == 0 && !TryPilotJump(play, actor, *member, route)) {
            if (stalled && member->scene != SCENE_HYRULE_FIELD &&
                TryAdaptiveJump(play, actor, *member, target, false)) return true;
            member->vaultCooldown = 12;
        }
        return true;
    }
    if (route.holdsAtGoal && routeDistance < 65.0f * 65.0f) return true;
    if (stalled && member->scene != SCENE_HYRULE_FIELD && !member->returning && !route.onBridge &&
        !route.holdsAtGoal && TryAdaptiveJump(play, actor, *member, target, false)) return true;

    if (member->navigationTime > 0) --member->navigationTime;
    const float speed = actor->speedXZ;
    if (speed <= 0.05f) return false;
    Vec3f goal = route.goal;
    const s16 yaw = Math_Vec3f_Yaw(&actor->world.pos, &goal);
    const int offsets[] = {0, 0x1800, -0x1800, 0x3000, -0x3000, 0x4800, -0x4800};
    for (const int offset : offsets) {
        const s16 direction = yaw + offset * member->navigationSide;
        Vec3f next = actor->world.pos;
        const float probe = route.onBridge ? 28.0f : (route.jump ? std::min(65.0f, std::sqrt(routeDistance)) : 65.0f);
        next.x += Math_SinS(direction) * probe;
        next.z += Math_CosS(direction) * probe;
        float floor;
        if (route.onBridge && std::fabs(next.z + 120.0f) > 49.0f) continue;
        if (!TraversalFloor(play, next, actor->world.pos.y, floor, route.onBridge ? 29.0f : 22.0f)) continue;
        Vec3f from = actor->world.pos, to = next;
        from.y += 45; to.y = floor + 45;
        if (!ClearSegment(play, from, to)) continue;
        if (offset == 0 || member->navigationTime == 0) {
            actor->world.rot.y = actor->shape.rot.y = direction;
        } else {
            actor->world.rot.y = direction;
        }
        actor->world.pos.x += Math_SinS(direction) * speed;
        actor->world.pos.z += Math_CosS(direction) * speed;
        actor->velocity.y += actor->gravity;
        if (actor->velocity.y < actor->minVelocityY) actor->velocity.y = actor->minVelocityY;
        actor->world.pos.y += actor->velocity.y;
        if (offset != 0) member->navigationTime = 24;
        return true;
    }
    // A short fence or platform vault needs a walkable landing and a clear high arc.
    const bool canVault = !member->returning && !route.onBridge && !route.holdsAtGoal &&
        (actor->id == ACTOR_EN_TEST || actor->id == ACTOR_EN_ZF || actor->id == ACTOR_EN_GELDB || actor->id == ACTOR_EN_WF);
    if (canVault && member->vaultCooldown == 0) {
        Vec3f landing = actor->world.pos;
        landing.x += Math_SinS(yaw) * 230.0f;
        landing.z += Math_CosS(yaw) * 230.0f;
        float floor;
        if (TraversalFloor(play, landing, actor->world.pos.y, floor, 90.0f)) {
            landing.y = floor;
            bool clear = true;
            Vec3f prev = actor->world.pos; prev.y += 45;
            for (int i = 1; i <= 12; ++i) {
                float t = i / 12.0f;
                Vec3f p{
                    actor->world.pos.x + (landing.x - actor->world.pos.x) * t,
                    actor->world.pos.y + (landing.y - actor->world.pos.y) * t + std::sin(t*M_PI)*125.0f + 45.0f,
                    actor->world.pos.z + (landing.z - actor->world.pos.z) * t};
                if (!ClearSegment(play, prev, p) || BgCheck_SphVsFirstPoly(&play->colCtx, &p, 30.0f)) {
                    clear = false; break;
                }
                prev = p;
            }
            if (clear) {
                member->vaultStart = actor->world.pos;
                member->vaultEnd = landing;
                member->vaultDuration = 18;
                member->vaultHeight = 125.0f;
                member->vaultFrame = 1;
                NavigationAnimation(actor, true);
                actor->world.rot.y = actor->shape.rot.y = yaw;
                SPDLOG_INFO("[EEE traversal] {} vault ({}, {}, {})", member->variant.name, landing.x, landing.y, landing.z);
                return true;
            }
        }
    }
    member->navigationSide *= -1;
    member->navigationTime = 30;
    // Prevent native forward motion from undoing the dry-footprint check at these obstacles.
    return route.onBridge || route.holdsAtGoal || (route.jump && !wet);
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
    MigrateCustomRoster();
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

    const auto* region = RegionForScene(play->sceneNum);
    if (region && fieldVisit.prepared) PursuitFrame(play, *region);
    if (region && fieldVisit.prepared && fieldVisit.configuration != Configuration(*region)) {
        fieldVisit.configurationPending=true;
        bool fighting=false;
        for(const auto& m:fieldVisit.members) if(m.actor && m.alerted && !m.defeated &&
            m.actor->xzDistToPlayer<1400.0f) fighting=true;
        if(fighting || play->transitionTrigger!=TRANS_TRIGGER_OFF || play->transitionMode!=TRANS_MODE_OFF) return;
        bool defeated[EEE::MaxFieldResidents+EEE::MaxFieldBosses]{};
        int health[EEE::MaxFieldResidents+EEE::MaxFieldBosses];
        int variants[EEE::MaxFieldResidents+EEE::MaxFieldBosses];
        for(int i=0;i<EEE::MaxFieldResidents+EEE::MaxFieldBosses;++i) {
            auto& m=fieldVisit.members[i]; defeated[i]=m.defeated;
            health[i]=m.actor && m.spawned ? m.actor->colChkInfo.health : m.savedHealth;
            variants[i]=m.variantIndex;
            if(m.actor) {Actor_Kill(m.actor);m.actor=nullptr;}
        }
        for(const auto& child:childOwners) if(child.first && child.first->update) Actor_Kill(child.first);
        childOwners.clear(); spawnOwners.clear(); updatingOwner=nullptr; pendingResident=nullptr;
        fieldVisit=FieldVisit{};
        if(ConfiguredMode()!=Mode::Disabled) {
            PrepareFieldVisit(play, *region, ConfiguredMode());
            for(int i=0;i<EEE::MaxFieldResidents+EEE::MaxFieldBosses;++i) {
                fieldVisit.members[i].defeated=defeated[i];
                if(variants[i]==fieldVisit.members[i].variantIndex) fieldVisit.members[i].savedHealth=health[i];
            }
        } else {
            fieldVisit.prepared = true;
            fieldVisit.configuration = Configuration(*region);
            for (int i = 0; i < EEE::MaxFieldResidents + EEE::MaxFieldBosses; ++i) {
                fieldVisit.members[i].defeated = defeated[i];
                fieldVisit.members[i].variantIndex = variants[i];
                fieldVisit.members[i].savedHealth = health[i];
            }
        }
        SPDLOG_INFO("[EEE config] Applied configuration revision {}", Configuration(*region));
    }
    const int room = play->roomCtx.curRoom.num;
    const Mode mode = ConfiguredMode();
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

    if (region && RegionAllowsRoom(*region, room)) {
        if (mode != Mode::Disabled && StandardEncounterAllowed(play) &&
            (!region->dungeon() || !ResourceMgr_IsSceneMasterQuest(play->sceneNum))) UpdateField(play, *region, mode);
        return;
    }
    if (region && !region->dungeon()) return;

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
    const bool residentScene = RegionForScene(test.scene) != nullptr;
    int activeResidents = 0;
    for (const auto& member : fieldVisit.members) activeResidents += member.spawned && member.actor != nullptr;
    const int primary = residentScene ? (activeResidents >= test.primary) : budget.Spawned(EEE::SpawnSlot::Primary);
    const int secondary = residentScene ? (test.secondary != 0 && activeResidents >= test.primary + test.secondary)
                                        : budget.Spawned(EEE::SpawnSlot::Secondary);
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
        if (ready == primary + secondary || (residentScene && ready > primary + secondary)) {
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
                     test.secondary, residentScene ? fieldVisit.attempts : budget.Attempts());
    }
}

void RegisterHooks() {

    COND_VB_SHOULD(VB_TRIGGER_VOIDOUT, true, {
        Actor* actor = va_arg(args, Actor*);
        if (actor != nullptr && actor->id == ACTOR_EN_TORCH2 && FindResident(actor) != nullptr) {
            *should = false;
            Actor_Kill(actor);
        }
    });
    COND_VB_SHOULD(VB_RECIEVE_FALL_DAMAGE, true, {
        Actor* actor = va_arg(args, Actor*);
        if (actor != nullptr && actor->id == ACTOR_EN_TORCH2 && FindResident(actor) != nullptr) *should = false;
    });
    COND_VB_SHOULD(VB_SET_STATIC_PREV_FLOOR_TYPE, true, {
        Player* p = va_arg(args, Player*);
        if (FindResident(&p->actor) != nullptr) *should = false;
    });
    COND_VB_SHOULD(VB_SET_STATIC_FLOOR_TYPE, true, {
        Player* p = va_arg(args, Player*);
        if (FindResident(&p->actor) != nullptr) *should = false;
    });

    COND_HOOK(OnEnemyDefeat, true, [](void* defeated) {
        for (auto& guay : regionalGuays) {
            if (guay.actor == defeated) {
                guay.defeated = true;
            }
        }
        for (auto& member : fieldVisit.members) {
            if (member.actor != nullptr && member.actor == defeated && !member.unloading) {
                member.defeated = true;
                SPDLOG_INFO("[EEE field] {} defeated at {} slot={} room={}", member.variant.name,
                            member.site->territory, ResidentSlotId(member), member.room);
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
        if (gPlayState != nullptr && (gPlayState->transitionTrigger != TRANS_TRIGGER_OFF ||
            gPlayState->transitionMode != TRANS_MODE_OFF)) sceneLeaving = true;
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
                const int health = member.actor->colChkInfo.health;
                const bool liveRemoval = EEE::RetryLiveRemoval(sceneLeaving, member.unloading, member.spawned,
                    member.defeated || member.retired, health, member.unexpectedRemovals);
                member.actor = nullptr;
                if (liveRemoval) {
                    KillResidentChildren(member);
                    ++member.unexpectedRemovals;
                    member.savedHealth = health;
                    member.assigned = ResidentPost(member);
                    member.savedYaw = static_cast<s16>(member.site->yaw);
                    member.cooldown = 36;
                    member.attempts = 0;
                    member.returnSpawn = true;
                    member.resumeChase = false;
                    member.alerted = false;
                    member.returning = false;
                    member.vaultFrame = 0;
                    member.progress = {};
                    member.submergedFrames = 0;
                    member.strandedFrames = 0;
                    member.offPostFrames = 0;
                    SPDLOG_INFO("[EEE recovery] scene={} room={} slot={} live removal queued hp={}",
                                member.scene, member.room, ResidentSlotId(member), health);
                }
                member.retired = member.defeated || (!sceneLeaving && !member.unloading && !liveRemoval);
                member.spawned = false;
                member.unloading = false;
            }
        }
        childOwners.erase(static_cast<Actor*>(destroyed));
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
    COND_HOOK(OnSceneInit, true, [](int16_t scene) { EnterScene(scene); });
    COND_HOOK(OnPlayDestroy, true, []() { ResetVisit(); });
    COND_HOOK(OnGameFrameUpdate, true, Update);
    COND_HOOK(OnGameFrameUpdate, ActiveSmokeCase() != nullptr, UpdateLocalSmoke);
}

void DrawBossPicker(const ResidentRegion& region) {
    ImGui::BeginDisabled(!FieldBossesEnabled());
    for (int site = 0; site < region.bossSites; ++site) {
        const auto& definition = region.bosses[site];
        const auto key = BossSetting(region, site);
        int selected = CVarGetInteger(key.c_str(), definition.variant);
        s16 spawnHeight;
        if (!BossChoice(selected) || !FitsResidentPost(region, definition, CatalogVariant(selected), spawnHeight)) {
            selected = definition.variant;
        }
        ImGui::PushID(site);
        if (ImGui::BeginCombo(definition.territory, EEE::Catalog[selected].name)) {
            for (int variant = 0; variant < EEE_RandomizerVariantCount(); ++variant) {
                s16 height;
                if (!BossChoice(variant)) continue;
                const auto candidate = CatalogVariant(variant);
                if (!FitsResidentPost(region, definition, candidate, height)) continue;
                if (ImGui::Selectable(candidate.name, selected == variant)) {
                    CVarSetInteger(key.c_str(), variant);
                    CVarSave();
                }
            }
            ImGui::EndCombo();
        }
        ImGui::PopID();
    }
    ImGui::EndDisabled();
}

void DrawFieldRoster(WidgetInfo&) {
    const bool custom = ConfiguredMode() == Mode::CustomPresets;
    ImGui::PushID("EEE overworld roster");
    static int selectedRegion = 0;
    static int lastScene = -1;
    const int currentScene = gPlayState ? gPlayState->sceneNum : -1;
    if (currentScene != lastScene) {
        lastScene = currentScene;
        if (const auto* current = RegionForScene(currentScene)) {
            selectedRegion = static_cast<int>(current - ResidentRegions);
        }
    }
    if (ImGui::BeginCombo("Region", ResidentRegions[selectedRegion].name)) {
        for (int i = 0; i < ARRAY_COUNT(ResidentRegions); ++i) {
            if (ImGui::Selectable(ResidentRegions[i].name, i == selectedRegion)) selectedRegion = i;
        }
        ImGui::EndCombo();
    }
    const auto& region = ResidentRegions[selectedRegion];
    const bool hasResidents = region.groups > 0 || region.dungeon();
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::BeginCombo("##Enemies", "Regional Enemy Roster", ImGuiComboFlags_HeightLarge)) {
        DrawBossPicker(region);
        if (region.bossSites > 0 && hasResidents) ImGui::Separator();
        for (int index = 0; hasResidents && index < EEE_RandomizerVariantCount(); ++index) {
            const auto variant = CatalogVariant(index);
            bool selected = custom ? RegionRosterSelected(region, index) : InRegionPreset(region, index);
            ImGui::PushID(index);
            ImGui::BeginDisabled(!custom);
            if (ImGui::Checkbox(variant.name, &selected)) {
                CVarSetInteger(RegionRosterSetting(region, index).c_str(), selected);
                CVarSave();
            }
            ImGui::EndDisabled();
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    if (hasResidents && !custom && ImGui::Button("Copy to Custom")) {
        for (int index = 0; index < EEE_RandomizerVariantCount(); ++index) {
            CVarSetInteger(RegionRosterSetting(region, index).c_str(), InRegionPreset(region, index));
        }
        CVarSetInteger(ModeSetting, static_cast<int>(Mode::CustomPresets));
        CVarSave();
    }
    const int level = EEE::DifficultyLevel(CVarGetInteger(DensitySetting, 5));
    ImGui::TextDisabled("%s | up to %d residents + %d bosses", custom ? "Custom" : "World Presets",
                        RegionResidentTarget(region, level), FieldBossesEnabled() ? RegionBossCount(region, level) : 0);
    ImGui::TextDisabled("EEE active budget: %d / %d reserved", ReservedResidentCost(), ConfiguredActiveLimit());
    if (fieldVisit.configurationPending) ImGui::TextDisabled("Changes pending until nearby combat ends");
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
                              "Changes apply after nearby combat."));
    SohGui::mSohMenu->AddWidget(path, "EEE Difficulty", WIDGET_CVAR_SLIDER_INT)
        .CVar(DensitySetting)
        .PreFunc(hideWhenDisabled)
        .Options(UIWidgets::IntSliderOptions().Min(1).Max(EEE::MaxDifficulty).DefaultValue(5)
                     .Format("%d / 10")
                     .Tooltip("Higher difficulty adds slots in eligible areas. Dungeon groups have their own room caps. "
                              "Custom uses the same positions with your selected roster."));
    SohGui::mSohMenu->AddWidget(path, "EEE Active Enemy Limit", WIDGET_CVAR_SLIDER_INT)
        .CVar(ActiveLimitSetting)
        .PreFunc(hideWhenDisabled)
        .Options(UIWidgets::IntSliderOptions().Min(1).Max(EEE::MaxActiveLimit).DefaultValue(EEE::DefaultActiveLimit)
                     .Format("%d")
                     .Tooltip("Caps new expanded enemies in the Field, River and Valley. Engine headroom still applies. Existing enemies leave normally."));
    SohGui::mSohMenu->AddWidget(path, "EEE Field Bosses", WIDGET_CVAR_CHECKBOX)
        .CVar(FieldBossesSetting)
        .PreFunc(hideWhenDisabled)
        .Options(UIWidgets::CheckboxOptions().DefaultValue(FieldBossesEnabled())
                     .Tooltip("Enables optional world bosses. Choose each region's types in Regional Enemy Roster."));
    SohGui::mSohMenu->AddWidget(path, "Regional Enemy Roster", WIDGET_CUSTOM)
        .Options(UIWidgets::WidgetOptions())
        .PreFunc(hideWhenDisabled)
        .CustomFunction(DrawFieldRoster);
}
static RegisterShipInitFunc init(RegisterHooks);
static RegisterMenuInitFunc menu(RegisterWidgets);
}

extern "C" void EEE_FieldBeforeUpdate(Actor* actor, PlayState* play) {
    updatingOwner = FindResident(actor);
    if (updatingOwner != nullptr) PreparePursuer(actor, play);
}
extern "C" void EEE_FieldAfterUpdate() { updatingOwner = nullptr; }
extern "C" s32 EEE_FieldMove(Actor* actor) { return MovePursuer(actor); }

// Actor_Spawn calls this once immediately before Actor_Init. Consume the request before
// an initializer can create children. The slot also survives a deferred object load.
extern "C" void EEE_BindFieldActor(Actor* actor) {
    FieldMember* owner = pendingResident != nullptr ? pendingResident :
                         (!spawnOwners.empty() ? spawnOwners.back() : updatingOwner);
    spawnOwners.push_back(owner);
    const bool assembly=owner!=nullptr && (
        (owner->variant.actor==ACTOR_EN_ANUBICE_TAG && actor->id==ACTOR_EN_ANUBICE) ||
        (owner->variant.actor==ACTOR_EN_FLOORMAS && actor->id==ACTOR_EN_FLOORMAS) ||
        (owner->variant.actor==ACTOR_EN_TP && actor->id==ACTOR_EN_TP) ||
        (owner->variant.actor==ACTOR_EN_PEEHAT && actor->id==ACTOR_EN_PEEHAT));
    if(assembly && pendingResident==nullptr) childOwners[actor]=owner;
    if (pendingResident != nullptr && pendingResident->variant.actor == actor->id &&
        pendingResident->variant.params == actor->params) {
        pendingResident->actor = actor;
        pendingResident = nullptr;
    }
}

extern "C" s32 EEE_FieldEngaged(Actor* actor) {
    const auto* m = FindResident(actor);
    return m != nullptr && m->alerted;
}

extern "C" s32 EEE_IsFieldResident(Actor* actor) {
    return FindResident(actor) != nullptr;
}

extern "C" s32 EEE_WolfosCanEmerge(Actor* actor, PlayState* play) {
    const auto* member = FindResident(actor);
    const Player* player = GET_PLAYER(play);
    if (!member || member->actor != actor || member->room != play->roomCtx.curRoom.num ||
        member->defeated || member->returning || !player ||
        (player->stateFlags1 & PLAYER_STATE1_DEAD) || play->csCtx.state != CS_STATE_IDLE ||
        play->transitionTrigger != TRANS_TRIGGER_OFF || play->transitionMode != TRANS_MODE_OFF ||
        actor->xzDistToPlayer > 950.0f) return false;
    float ground;
    if (!TraversalFloor(play, actor->home.pos, actor->home.pos.y, ground, 28.0f)) return false;
    Vec3f eye{actor->home.pos.x, ground + 52.0f, actor->home.pos.z};
    return actor->xzDistToPlayer < 240.0f ||
        (std::fabs(player->actor.world.pos.y - ground) < 230.0f && ClearSegment(play, eye, player->actor.focus.pos));
}

extern "C" void EEE_WolfosReady(Actor* actor) {
    if (const auto* member = FindResident(actor); member && member->actor == actor) {
        SPDLOG_INFO("[EEE Wolfos] emerged and ready at {}", member->site->territory);
    }
}

extern "C" void EEE_LogLakeHorseGuard(PlayState* play, Actor* horse, s32 badFloor) {
    static unsigned int lastFrame = 0;
    if (play->gameplayFrames >= lastFrame && play->gameplayFrames - lastFrame < 45 && lastFrame != 0) return;
    lastFrame = play->gameplayFrames;
    SPDLOG_INFO("[EEE Lake horse] corrected mounted {} at entrance {} ({}, {}, {})",
                badFloor ? "unsupported step" : "wall crossing", gSaveContext.entranceIndex,
                horse->world.pos.x, horse->world.pos.y, horse->world.pos.z);
}

extern "C" void EEE_EndFieldSpawn() { if (!spawnOwners.empty()) spawnOwners.pop_back(); }

// Called only from idle states. Native attack selection, hit reactions and recovery
// remain in control of combat. Briefly keep pursuing after sight is lost.
extern "C" s32 EEE_FieldWaiting(Actor* actor, PlayState* play) {
    auto* member = FindResident(actor);
    if (member == nullptr) {
        return false;
    }
    if (member->returning) return true;
    if (member->alerted && Mobile(*member)) return false;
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
    member->alerted = true;
    member->pursuitMemory = 100;
    return false;
}

extern "C" s32 EEE_FieldBossShouldWake(Actor* actor, PlayState* play) {
    if (actor->xzDistToPlayer > 200.0f ||
        std::fabs(actor->yDistToPlayer) > 70.0f || play->transitionTrigger != TRANS_TRIGGER_OFF ||
        play->transitionMode != TRANS_MODE_OFF || play->csCtx.state != CS_STATE_IDLE) {
        return false;
    }
    const auto* resident = FindResident(actor);
    const bool isFieldBoss = resident != nullptr && (resident->commander || play->sceneNum == SCENE_HYRULE_FIELD);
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
    const auto* resident = FindResident(actor);
    if (resident != nullptr && resident->alerted && !resident->defeated &&
        play->transitionTrigger == TRANS_TRIGGER_OFF && play->transitionMode == TRANS_MODE_OFF &&
        play->csCtx.state == CS_STATE_IDLE && GET_PLAYER(play) != nullptr &&
        !(GET_PLAYER(play)->stateFlags1 & PLAYER_STATE1_DEAD)) {
        return true;
    }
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
