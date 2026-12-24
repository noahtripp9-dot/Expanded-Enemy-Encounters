# Prototype X2 — Volvagia in the Field

This boss experiment uses the separate eee/prototype-x branch and package. Ordinary EEE populations are suspended while **Prototype X2 - Volvagia** is checked under Enhancements → Extra Modes. Original Field actors remain.

## Start

Load slot 1 on the Castle bridge. Move toward the Field and bear slightly right onto Castle road. The encounter is fixed near X −250, Z 1700. Your test save includes bombs and the Megaton Hammer. Bomb ammunition is replenished only in the staged copy. Your controls are copied and autosave is off.

## Fight

A short camera introduction presents the encounter. Volvagia makes territory-limited aerial passes and can breathe fire, then presents its grounded head and forelimbs. The grounded form retains claw attacks, tracking and fire breath.

The end of an attack no longer causes a downed state. Use a bomb explosion or the Megaton Hammer on the armored head to create a vulnerability window. Hit the exposed head with a sword. The encounter uses 24 shared health points and can return to flight after grounded attacks. Flying passes use local terrain clearance, and fire particles check for obstacles.

Defeat plays the recoil and withdrawal animation with a short local camera outro. It creates no reward warp, heart container, room-clear event or Fire Temple completion. Camera cleanup runs during interruption, transition or actor destruction.

## Watch for

- Visibility and alignment of both dragon forms, body and mane.
- Fire breath damage on foot and on horseback.
- Flight over hills, fences and boundaries.
- Safe ground/flight handoffs and consistent health.
- Bomb and Hammer opening, sword-only damage on exposed head.
- Camera restoration after introduction, death, leaving, dying or quitting.
- No repeat fight during the same visit, then a fresh encounter after re-entry.

The air movement, camera framing, collision and form handoffs are experimental and need your manual assessment. Native rock drops and the original full dungeon cinematics are deferred. This build adapts local presentation instead of the original arena script. No other boss is enabled. Logs use [EEE X2] and identify flight, ground, takeoff, damage and defeat.

## Next boss adaptations

Use the same encounter-owner approach for progression isolation, local coordinates, child actors, shared health and cleanup. Ground-only Gohma and unmounted Phantom Ganon are leading candidates. King Dodongo needs safe rolling lanes. Flare Dancer needs its core and flames checked on slopes. Morpha requires valid water geometry, Bongo Bongo a replacement for the drum floor, and Twinrova needs pillar and shared-state adaptation. Validate Volvagia before expanding this track.
