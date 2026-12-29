# Prototype 19 playtest guide

Start the game and use the three prepared Adult Link file slots. These are copies of the P18 game files with the current settings and equipment.

| File | Start | New encounter |
| --- | --- | --- |
| 1 | Forest Temple entrance | The outdoor entry grove is the pilot room. Check the native Wolfos and the additional group on the grove floor. |
| 2 | Ice Cavern entrance | Follow the entry passage to the first Freezard room. The additional group shares that floor with the native Freezards. |
| 3 | Royal Family’s Tomb entrance | Continue through the entry room to the ReDead crypt. The additional resident is in the crypt. |

The pilot layouts use the normal dungeon entrances and save rules. The encounter-room clear bit is reset in the staged copy where needed. To restore all three starts, close the game and use the existing checkpoint script from the install directory.

```powershell
.\Use-EEECheckpoint.ps1 -Action Restore -TestInstall . -Checkpoint .\.eee-checkpoints\P19-Playtest-Start
```

The original P18 slots are also in `.eee-checkpoints/P18-Saves`. Restoring a checkpoint replaces the active save folder and backs it up. Autosave is off.

- **Dungeon checks.** Defeat the groups, check doors and rewards, then leave and revisit. The original Fire Temple shutter and Forest Temple chest trial are useful comparison points.
- **Gerudo Valley.** Cross the broken bridge after drawing out a group. Remain safely above fallen enemies long enough for recovery. Check that survivors keep their damage and that defeated enemies stay down for the visit.
- **Regional bosses.** Enable EEE Field Bosses, choose a region in the regional roster, and select that region’s boss above the regular roster. Ganon’s Castle exterior has two optional posts on the eastern slopes.
