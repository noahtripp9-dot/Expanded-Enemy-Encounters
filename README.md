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

## Automated Windows smoke tests

Build the Windows package with GitHub Actions and stage it in a separate test
installation using `tools/Stage-EEEPlaytest.ps1`. It copies the local game's
resource archive, controls, saves, and any `.eee-checkpoints` folder from the
previous test installation. The smoke runner needs a normal adult save in
slot 1 and a staged checkpoint folder. Run it with PowerShell 7.4 or newer
while the test install is closed.

```powershell
& ./tools/Invoke-EEESmoke.ps1 -TestInstall '<test-install>' -Cases disabled,field
```

The runner launches the staged executable, loads slot 1, and uses ordinary
scene transitions. It restores the staged configuration and records each case
in a local `.eee-smoke-*` folder with a JSON report and the game logs.
`disabled` checks that no EEE enemies spawn. `field`, `field-max`, `lake`,
`trail`, `valley`, `river`, `meadow`, and `colossus` check that the expected
extra actors initialize. Omitting `-Cases` runs the complete overworld list.
`field-return` verifies that both extras spawn again on a fresh visit through
Lake Hylia. Regional smoke cases can retry from a second native entrance
if the first location has insufficient room for safe placement.
Combat, frame-rate measurements, rewards, and dungeon progression require
additional tests. Keep the copied saves, archives, and local logs off GitHub.
