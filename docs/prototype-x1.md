# Prototype X1 — Castle road Volvagia

This independent boss track starts from Prototype 12. Keep ordinary EEE development on eee/prototype-0.3. The X build has its own push trigger, concurrency group and Windows package on eee/prototype-x. The source and dependency pins are unchanged.

## Manual encounter

Use the separate X1 installation. Choose **slot 1** for adult Link on the Castle bridge. Face out toward the Field and bear slightly right on Castle road. The fixed site is about 1,035 units from the bridge at X −250, Z 1700. Approach on foot. The test copy sets **Enhancements → Extra Modes → Prototype X1 - Volvagia** on. This overrides the regular EEE population and difficulty. Native Field actors remain active. Enemy Randomizer, randomized sizes and autosave are off.

- Look for the head and forelimbs above the grass. Approach within 550 units for a fire attack. Inside 200 units at attack selection expect a claw swipe.
- Dodge, wait for the head to drop, then strike the exposed face with a sword. The Hammer can open the armor early on equipped saves. The sword-only path is intentional. Check Z-targeting, reach, fire damage and recovery.
- At zero health expect a recoil and withdrawal. There should be no text, camera takeover, warp, Heart Container, clear flag or Fire Temple completion. Ride away and return, then leave the Field and enter again. Expect one fight per visit.
- For any problem record distance, angle, on foot or mounted, attack phase and whether it repeats. Keep the local Ship of Harkinian log with its [EEE X1] entries.

## Scope and implementation

A single tagged Boss_Fd2 handles the original ground model, idle and turn, tracking, fire breath, swipe, knockout, exposed face and damage animations. One private BossFd data block supplies the shared health and effect buffer. No actual flying boss actor or lava platform is spawned. Native boss spawns have no X1 tag. The dedicated combat loop bypasses the ordinary dungeon introduction, hole table, aerial handoff, defeat event, environment changes and rewards. Fire and mane height use local ground. The first test is a fixed ground encounter. Its fit on grass, reach, effects, hit registration, progression isolation and behavior across visits need manual verification.

## Future X milestones

1. Validate X1 before extending it. Check normal progression, repeated visits, death/continue, cleanup and the real dungeon independently. Add state for each encounter before allowing more than one dragon. Account for children, collision and effect limits.
2. Experiment with terrain-relative aerial approaches. The original chase exits when Link drops below absolute Y 70. Replace that condition with local floor clearance. Keep telegraphed passes inside a tested territory, then return to the grounded vulnerability phase. Avoid arena positions, roof-dependent rock drops, lighting and camera changes.
3. Establish a reusable encounter owner for health, child actors, effects, defeat and cleanup. Evaluate Flare Dancer on flat ground with its detachable core and fire actors. Inspect Big Octo's platform, Dead Hand's hands, Poe objects and Octorok water requirements before considering them.
4. Evaluate ground-only Gohma, then Phantom Ganon's unmounted phase and King Dodongo with local rolling lanes. Barinade, Morpha, Bongo Bongo, Twinrova, Ganondorf and Ganon need separate dependency audits. Derived smaller variants come after stable isolated bosses.

Shipwright pin 93723ea26d89a7ad2562c3e1111f04f388815d7d. Review [ground behavior](https://github.com/SenianBlast/Shipwright/blob/93723ea26d89a7ad2562c3e1111f04f388815d7d/soh/src/overlays/actors/ovl_Boss_Fd2/z_boss_fd2.c), [flight and effects](https://github.com/SenianBlast/Shipwright/blob/93723ea26d89a7ad2562c3e1111f04f388815d7d/soh/src/overlays/actors/ovl_Boss_Fd/z_boss_fd.c) and [historical actor dependency issues](https://github.com/HarbourMasters/Shipwright/issues/2099).
