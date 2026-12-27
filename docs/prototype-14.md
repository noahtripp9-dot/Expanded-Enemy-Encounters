# Prototype 14 — Field encounters and navigation

P14 keeps the P13 targeting and compatibility work, removes follower transfers through loading screens, and restores multiple Dark Links with their native shared imitation. The old pursuit preference is inert. Pursuit within the current scene remains active. No attack-turn coordination or Moblin attack-rate changes are included.

World and Custom use the same stable encounter slots and headings. Forest flanks, Castle bridge guards, Ranch groups, Valley patrols, Lake road groups and Kakariko guards use reusable paired formations. The approved major-encounter curve is 2, 3, 4, 5, 6, 8, 10, 12, 14, 16 members. Castle/Kakariko cap at 10; Valley/Lake cap at 12. Level 10 plans 76 ordinary members plus optional commanders. Custom commanders also use checked variants. Placement restrictions and safe active capacity can leave slots pending; logs distinguish capacity and unsafe placement.

Old roster settings are migrated once to explicit selections. A fixed selection produces deterministic assignments. An empty roster adds no Custom actors. Configuration changes stop new spawns from the previous plan and wait until nearby combat ends before replacing extras. Defeated slot identities remain defeated; surviving health carries over when a slot retains its variant. Native actors are untouched.

Native movement states remain authoritative. Stalfos, Lizalfos/Dinolfos, Gerudo Fighters, both Wolfos, both Iron Knuckles, Spear Moblins and both Stalchildren have explicit locomotion-state gates. Checked local steering uses native movement speed rather than translating idle actors at a fixed speed. Authored scene-route perimeters provide bounded A* detours around points of interest, with ground, water, slope and body clearance checked at runtime. Agile fighters retain checked short vaults. Iron Knuckles use walking routes. Red Tektites retain native hops, Skull Kids retain native combat/retreat, Fire Keese retain native flight and obstacle responses, and Dark Links retain native imitation. Unsupported states do not receive forced movement.

This is a manual-test build. Routes and formations are authored candidates, not gameplay-certified navigation meshes. Native collision/effect capacities remain finite. The logs identify pending capacity and placement reasons; a plan count is not proof of simultaneous visible population.

The isolated installation carries Noah's complete current P13 settings, cheats, camera, controls, saves and checkpoints, with autosave off. The verified new executable and engine archive come from the exact package. Private settings, saves, logs and game archives never enter Git or CI artifacts.

## Noah's focused checks

1. Ride Epona Field–Lake–Field repeatedly, with and without alerted enemies. Check ordinary walls, ground, entrance placement and voids. There should be no cross-scene followers.
2. Recheck Z targeting and successful P13 enemy behavior.
3. Compare World/Custom at levels 1, 6 and 10. Toggle bosses. Use only Stalchildren, Dark Links and Skull Kids; no unchecked EEE type should appear. Native enemies remain separate.
4. Change settings while playing, finish nearby combat and move clear to let the new plan apply. Try an empty Custom selection and a single selected type.
5. Compare guard symmetry/facing with patrol spacing. Approach on foot and horseback; note incomplete encounters and their capacity/placement logs.
6. Lead Stalfos and Iron Knuckles across fences and around openings; inspect feet and walk animations. Exercise bridge approaches, slopes, ledges, gaps and unreachable targets. Check attacks and hit reactions still interrupt navigation.
7. Spawn multiple Dark Links and check the shared imitation. Test a dense mixed encounter, defeat part of it, leave and return within the scene, then begin a fresh scene visit.

Compilation and automated policy checks do not establish gameplay success. Report the exact build SHA, roster, difficulty, route and mount state for failures.
