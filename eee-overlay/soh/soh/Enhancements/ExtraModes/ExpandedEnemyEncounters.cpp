#include <cmath>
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
#include "ExpandedEnemyEncountersPolicy.h"

extern "C" PlayState* gPlayState;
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
EEE::VisitBudget budget;

void ResetVisit() {
    if (budget.Attempts() != 0) {
        osSyncPrintf("[EEE] Visit ended: %d extra enemies spawned in %d attempts\n", budget.Spawned(),
                     budget.Attempts());
    }
    budget.Reset();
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

bool FindPosition(PlayState* play, const Vec3f& origin, int attempt, Vec3f& pos) {
    // Deterministic fan of candidate positions, independent of the game's RNG.
    constexpr float offsets[][2] = {{320, 0}, {226, 226}, {0, 320}, {-226, 226},
                                    {-320, 0}, {-226, -226}, {0, -320}, {226, -226}};
    const auto& offset = offsets[attempt % 8];
    pos = {origin.x + offset[0], origin.y, origin.z + offset[1]};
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

void Update() {
    if (!GameInteractor::CanSpawnActor()) {
        return;
    }
    PlayState* play = gPlayState;
    const bool atLake = play->sceneNum == SCENE_LAKE_HYLIA;
    const bool atFireTemple = play->sceneNum == SCENE_FIRE_TEMPLE;
    if (!atLake && !atFireTemple && play->sceneNum != SCENE_HYRULE_FIELD) {
        return;
    }
    if (atFireTemple && (play->roomCtx.curRoom.num != FireTempleEntranceRoom ||
                         ResourceMgr_IsSceneMasterQuest(play->sceneNum))) {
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
    budget.Tick(stalfos, wolfos, true, [&](EEE::Enemy enemy, int attempt) {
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
        if (extra != nullptr) {
            osSyncPrintf("[EEE] Spawned %s on attempt %d\n", isWolfos ? "Wolfos" : "Stalfos", attempt + 1);
        }
        if (atLake && extra == nullptr) {
            osSyncPrintf("[EEE] Lake Hylia actor spawn rejected on attempt %d\n", attempt + 1);
        }
        return extra != nullptr;
    });
}

void RegisterHooks() {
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
                              "At most one extra per dungeon visit."));
}
static RegisterShipInitFunc init(RegisterHooks);
static RegisterMenuInitFunc menu(RegisterWidgets);
}
