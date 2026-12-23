# Expanded-Enemy-Encounters
SoH Expanded Enemies Mod

## Encounter playtests

Use a separate Windows test installation and stage a copied save before the encounter.
Use the pinned Shipwright Save Editor's scene flags as the reference for checkpoint
recipes. Verify the scene, room, and reward flag before adding a recipe. Keep fixtures
outside Git and leave the source save intact.

For the standard Forest Temple room 6 Stalfos chest, generate an uncleared local
checkpoint from a normal adult save and restore it into a disposable test install:

```powershell
pwsh -File tools/New-EEEEncounterCheckpoint.ps1 -SourceSlot <file1.sav> -Checkpoint <checkpoint-folder>
pwsh -File tools/Use-EEECheckpoint.ps1 -Action Restore -TestInstall <test-install> -Checkpoint <checkpoint-folder>
```

Restore the same checkpoint between attempts. Use an empty file slot in the test
installation for fresh-game checks. Game startup and normal saves do not use the
checkpoint scripts.
