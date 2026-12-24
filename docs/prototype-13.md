# Prototype 13 — Populations and pursuit

This Field systems build prepares the forest/river, mountain/desert and remaining-overworld rollout. All additional actors and their child ownership are distinct from native actors. Native combat turn selection remains enabled.

## Controls and starts

The isolated test copy opens World Presets at difficulty 6 with Field Bosses on. Your controls and adult saves are copied locally. Slot 1 starts at the forest entrance, slot 2 on the Castle bridge and slot 3 at the Gerudo Valley entrance. Epona is near each start. Autosave stays off. Change difficulty or roster before loading, or begin a fresh visit.

| Difficulty | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Ordinary planned members | 2 | 5 | 8 | 12 | 16 | 20 | 28 | 36 | 48 | 60 |
| Commander sites | 1 | 1 | 1 | 3 | 3 | 5 | 5 | 5 | 5 | 5 |

Level 6 contains the previous maximum population. Level 10 plans ten members in each of the six territories. This is a scene-wide population. Nearby enemy, effect-user and total actor limits defer spawns when resources are busy. Unalerted distant ordinary enemies can unload with their health and position retained.

## Pursuit

Once alerted, supported mobile enemies keep engagement across the scene. Flyers hunt around Link. Close combat and damage reactions retain their native states. Four agile fighters can attempt checked short vaults. Heavier mobile fighters steer around obstacles. The vault checks are an initial system for short obstacles, with a 90-unit landing height limit. Winding or complex terrain may still require further navigation work.

The **Overworld Pursuit Persistence** checkbox is available below difficulty. Levels 1–7 use your preference. Levels 8–10 force it on and retain your lower-level preference. It transfers living, alerted ordinary mobile EEE enemies through these normal paths in either direction.
- Hyrule Field ↔ Zora's River
- Hyrule Field ↔ Lake Hylia
- Hyrule Field ↔ Gerudo Valley
- Hyrule Field ↔ Kokiri Forest
- Hyrule Field ↔ Kakariko Village

There are no full regional populations added in this build. Followers arrive near the entrance after a travel delay once Link has moved clear. Scene compatibility and valid ground still apply. Unique commanders, stationary hazards, warps, interiors, dungeons, death/continue and save reload do not transfer a pursuit. A continuing chase retains encounter identities and defeat state to prevent duplicates. With no followers, leaving begins a fresh visit.

## Enemy corrections

Stalchildren remain available in daylight. Skull Kid recovers from nonlethal disappearance. Redead and Gibdo death cannot write their scene switch. Their freeze uses a height check. Peahat pursuit can remain active at night. Land Stinger starts above the surface. Anubis retains its controller. Wallmaster releases Link instead of respawning him. A temporary one-instance limit applies to Dark Link and Arwing. Ceiling Skulltulas require real overhead geometry and can be rejected in the open Field. A Custom roster containing only a unique or placement-restricted enemy can produce fewer actors than the ordinary plan.

EEE child actors are tracked with their owner. Tailpasaran reserves eight actors, Floormaster three and Anubis two. Existing spawn safety and actor limits remain relevant.

## Suggested manual pass

1. Compare level 6 with the old level 10, then try 8 and 10 for denser routes.
2. Attract a formation and retreat across the Field. Check flyers, melee pursuit and fences.
3. At level 6 enable persistence, attract mobile enemies and use the Field–River or Field–Valley path. Move away from the entrance, observe arrivals, then return. Try disabled and forced-on levels.
4. Recheck the enemies that failed in Prototype 12 using Custom. Use a low level for a specific variant.
5. Defeat part of a group, travel away and return. Check defeat, health and duplicate behavior. Try death/continue.
6. Note actor combinations and level when population seems sparse or collision stops registering.

Local logs include [EEE field], [EEE pursuit] and [EEE traversal]. This build has automated policy/patch checks and GitHub compilation. Movement and cross-area behavior require manual verification.
