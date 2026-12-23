#include <cmath>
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
extern "C" void DoorShutter_WaitClear(DoorShutter* door, PlayState* play);
namespace SohGui {
extern std::shared_ptr<SohMenu> mSohMenu;
}

namespace {
constexpr char StalfosSetting[] = CVAR_ENHANCEMENT("ExpandedEnemyEncounters.PrototypeCount");
constexpr char WolfosSetting[] = CVAR_ENHANCEMENT("ExpandedEnemyEncounters.WolfosCount");
constexpr char LakeSetting[] = CVAR_ENHANCEMENT("ExpandedEnemyEncounters.LakeStalfosCount");
constexpr int LakeMaxStalfos = 2;
constexpr char FireTempleSetting[] = CVAR_ENHANCEMENT("ExpandedEnemyEncounters.FireTempleEntranceStalfos");
constexpr int FireTempleEntranceRoom = 0;
constexpr char ForestChestSetting[] = CVAR_ENHANCEMENT("ExpandedEnemyEncounters.ForestTempleChestTest");
constexpr int ForestChestRoom = 6;
constexpr int ForestChestFlag = 0;
constexpr int FireTempleTorchSlugRoom = 15;
constexpr char FireTempleGateSetting[] = CVAR_ENHANCEMENT("ExpandedEnemyEncounters.FireTempleGateTest");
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
    lobbyStalfos = {};
    gateTrial = {};
    chestTrial = {};
}

bool GroundAt(PlayState* play, float x, float z, float referenceY, float& result) {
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

void UpdateGateTrial(PlayState* play) {
    const int room = play->roomCtx.curRoom.num;
    if (room != FireTempleTorchSlugRoom || play->roomCtx.status != 0) {
        return;
    }

    const bool armed = CVarGetInteger(FireTempleGateSetting, 0) != 0;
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
    int totalActors = 0;
    for (int category = 0; category < ACTORCAT_MAX; ++category) {
        totalActors += play->actorCtx.actorLists[category].length;
    }
    if (totalActors >= 180 || play->actorCtx.actorLists[ACTORCAT_ENEMY].length >= 16) {
        return;
    }
    gateTrial.stalfos.visit.Tick([&](EEE::Enemy, int attempt) {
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

void UpdateForestChestTrial(PlayState* play) {
    if (play->roomCtx.status != 0) {
        return;
    }
    if (play->roomCtx.curRoom.num != ForestChestRoom) {
        if (!Flags_GetClear(play, ForestChestRoom)) {
            chestTrial = {};
        }
        return;
    }
    const bool enabled = CVarGetInteger(ForestChestSetting, 0) != 0;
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
        chestTrial.attempts >= EEE::VisitBudget::MaxAttempts) {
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

bool StandardDungeonTrialAllowed(PlayState* play) {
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
    if (play->sceneNum == SCENE_FOREST_TEMPLE) {
        if (StandardDungeonTrialAllowed(play) && !ResourceMgr_IsSceneMasterQuest(play->sceneNum)) {
            UpdateForestChestTrial(play);
        }
        return;
    }
    const bool atLake = play->sceneNum == SCENE_LAKE_HYLIA;
    const bool atFireTemple = play->sceneNum == SCENE_FIRE_TEMPLE;
    if (!atLake && !atFireTemple && play->sceneNum != SCENE_HYRULE_FIELD) {
        return;
    }
    if (atFireTemple && ResourceMgr_IsSceneMasterQuest(play->sceneNum)) {
        return;
    }
    // The shutter encounter resets with its vanilla group when an unfinished room is left.
    // The lobby tracks its own defeated Stalfos for the full dungeon visit.
    if (atFireTemple && gateTrial.shutterIndex >= 0 && play->roomCtx.status == 0 &&
        play->roomCtx.curRoom.num != FireTempleTorchSlugRoom &&
        !Flags_GetClear(play, FireTempleTorchSlugRoom)) {
        gateTrial = {};
        SPDLOG_INFO("[EEE gate] Unfinished Fire Temple encounter reset on room exit");
    }
    if (atFireTemple && play->roomCtx.curRoom.num != FireTempleEntranceRoom) {
        if (StandardDungeonTrialAllowed(play)) {
            UpdateGateTrial(play);
        }
        return;
    }
    const char* setting = atFireTemple ? FireTempleSetting : (atLake ? LakeSetting : StalfosSetting);
    const int requested = CVarGetInteger(setting, 0);
    const int cap = atFireTemple ? 1 : (atLake ? LakeMaxStalfos : EEE::VisitBudget::MaxPerType);
    const int stalfos = requested > cap ? cap : requested;
    const int wolfos = (atLake || atFireTemple) ? 0 : CVarGetInteger(WolfosSetting, 0);
    if (stalfos <= 0 && wolfos <= 0) {
        return;
    }
    Player* player = GET_PLAYER(play);
    // Only room-0 encounters in allowlisted scenes, during normal adult gameplay.
    if (play->roomCtx.curRoom.num != 0 || play->roomCtx.status != 0 ||
        !LINK_IS_ADULT || IS_RANDO || gSaveContext.sceneSetupIndex >= 4 ||
        play->transitionTrigger != TRANS_TRIGGER_OFF || play->transitionMode != TRANS_MODE_OFF ||
        play->csCtx.state != CS_STATE_IDLE || (player->actor.bgCheckFlags & 1) == 0 ||
        (player->stateFlags1 & (PLAYER_STATE1_DEAD | PLAYER_STATE1_ON_HORSE)) != 0 ||
        CVarGetInteger(CVAR_ENHANCEMENT("RandomizedEnemies"), 0) ||
        CVarGetInteger(CVAR_ENHANCEMENT("RandomizedEnemySizes"), 0) ||
        Flags_GetClear(play, play->roomCtx.curRoom.num)) {
        return;
    }
    if (atLake || atFireTemple) {
        const Vec3f& origin = player->actor.world.pos;
        float groundY;
        if (!GroundAt(play, origin.x, origin.z, origin.y, groundY)) {
            return;
        }
    }
    // The pinned actor total is only an 8-bit field; sum the category lengths instead.
    int total = 0;
    for (int i = 0; i < ACTORCAT_MAX; ++i) {
        total += play->actorCtx.actorLists[i].length;
    }
    if (total >= 180 || play->actorCtx.actorLists[ACTORCAT_ENEMY].length >= 16) {
        return;
    }
    const auto trySpawn = [&](EEE::Enemy enemy, int attempt) {
        const Vec3f& origin = player->actor.world.pos;
        Vec3f pos{};
        if (!FindPosition(play, origin, attempt, pos)) {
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
        // Stalfos variant 2 skips miniboss music. Normal Wolfos uses the 0xFF no-switch sentinel.
        const bool isWolfos = enemy == EEE::Enemy::Wolfos;
        const s16 actorId = isWolfos ? ACTOR_EN_WF : ACTOR_EN_TEST;
        const s16 params = isWolfos ? -256 : 2;
        Actor* extra = Actor_Spawn(&play->actorCtx, play, actorId, pos.x, pos.y, pos.z, 0, 0, 0, params);
        if (atFireTemple) {
            lobbyStalfos.actor = extra;
        }
        if (extra != nullptr) {
            osSyncPrintf("[EEE] Spawned %s on attempt %d\n", isWolfos ? "Wolfos" : "Stalfos", attempt + 1);
        }
        if (atLake && extra == nullptr) {
            osSyncPrintf("[EEE] Lake Hylia actor spawn rejected on attempt %d\n", attempt + 1);
        }
        return extra != nullptr;
    };
    if (atFireTemple) {
        lobbyStalfos.visit.Tick(trySpawn);
    } else {
        budget.Tick(stalfos, wolfos, true, trySpawn);
    }
}

void RegisterHooks() {
    COND_HOOK(OnEnemyDefeat, true, [](void* defeated) {
        for (auto* stalfos : dungeonStalfos) {
            if (stalfos->actor == defeated) {
                stalfos->visit.Defeat();
                SPDLOG_INFO("[EEE dungeon] Extra Stalfos defeated in room {}",
                            static_cast<int>(stalfos->actor->room));
            }
        }
    });
    COND_HOOK(OnActorDestroy, true, [](void* destroyed) {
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
}

void RegisterWidgets() {
    WidgetPath path = {"Enhancements", "Extra Modes", SECTION_COLUMN_2};
    SohGui::mSohMenu->AddWidget(path, "EEE Extra Stalfos", WIDGET_CVAR_SLIDER_INT)
        .CVar(StalfosSetting)
        .Options(UIWidgets::IntSliderOptions().Min(0).Max(EEE::VisitBudget::MaxPerType).DefaultValue(0)
                     .Format("%d extra Stalfos")
                     .Tooltip("Adult Hyrule Field only. Disable enemy randomization. Set to 0 to stop new "
                              "Stalfos spawns; existing extras leave with the scene."));
    SohGui::mSohMenu->AddWidget(path, "EEE Extra Wolfos", WIDGET_CVAR_SLIDER_INT)
        .CVar(WolfosSetting)
        .Options(UIWidgets::IntSliderOptions().Min(0).Max(EEE::VisitBudget::MaxPerType).DefaultValue(0)
                     .Format("%d extra Wolfos")
                     .Tooltip("Adult Hyrule Field only. Use both sliders for mixed encounters. Use a separate "
                              "test save."));
    SohGui::mSohMenu->AddWidget(path, "EEE Lake Hylia Stalfos", WIDGET_CVAR_SLIDER_INT)
        .CVar(LakeSetting)
        .Options(UIWidgets::IntSliderOptions().Min(0).Max(LakeMaxStalfos).DefaultValue(0)
                     .Format("%d extra Stalfos")
                     .Tooltip("Adult Lake Hylia only. Stay on dry, open ground while the encounter spawns."));
    SohGui::mSohMenu->AddWidget(path, "EEE Fire Temple Entrance Stalfos", WIDGET_CVAR_SLIDER_INT)
        .CVar(FireTempleSetting)
        .Options(UIWidgets::IntSliderOptions().Min(0).Max(1).DefaultValue(0)
                     .Format("%d extra Stalfos")
                     .Tooltip("Standard Fire Temple entrance lobby only. Stand on a broad, flat landing. "
                              "A surviving extra returns on backtracking. A defeated extra stays dead for the visit."));
    SohGui::mSohMenu->AddWidget(path, "EEE Fire Temple Door Test", WIDGET_CVAR_SLIDER_INT)
        .CVar(FireTempleGateSetting)
        .Options(UIWidgets::IntSliderOptions().Min(0).Max(1).DefaultValue(0)
                     .Format("%d")
                     .Tooltip("Use a disposable save. Enable before entering the uncleared Torch Slug and Fire Keese room "
                              "with a barred clear shutter. Logs the trial and adds one Stalfos."));
    SohGui::mSohMenu->AddWidget(path, "EEE Forest Temple Chest Test", WIDGET_CVAR_SLIDER_INT)
        .CVar(ForestChestSetting)
        .Options(UIWidgets::IntSliderOptions().Min(0).Max(1).DefaultValue(0)
                     .Format("%d")
                     .Tooltip("Standard Forest Temple, first Stalfos chest. Enable before entering room 6."));
}
static RegisterShipInitFunc init(RegisterHooks);
static RegisterMenuInitFunc menu(RegisterWidgets);
}
