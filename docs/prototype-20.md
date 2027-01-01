# Prototype 20 playtest guide

Prototype 20 adds room-based encounters for Adult Link in the standard Fire and Forest Temples. Use World Presets for the first pass. Start at difficulty 10 to see the full groups, then compare with difficulty 1. Custom Presets use the same posts and admit selected enemies that fit each room.

| File | Starting point | Route |
| --- | --- | --- |
| 1 | Fire Temple entrance, completed save | Start in the lobby. Take the right-hand side of the lobby to the lava-lake crossing, then visit the boulder maze, upper maze, Bubble room and lava lift as you progress. |
| 2 | Forest Temple entrance | Check both native Wolfos and the extras in the entry grove. Follow the main hall into the two outdoor courtyards and check the lower dry banks. |
| 3 | Royal Family’s Tomb entrance | Proceed past the Keese into the ReDead crypt. Look for one extra Stalfos alongside the three native ReDeads. |

## Clear-gated rooms

Close the game before restoring a checkpoint. The helper backs up the active Save folder during each restore.

- **P20-Fire-Shutter** puts the incomplete Fire save in File 1. From the lobby, descend to the lower door on the right to reach the Torch Slugs and Keese. Kill the extra last on one attempt and first on another. In both orders, the shutter should stay closed until the last required enemy falls.
- **P20-Forest-Chest** puts the first Stalfos chest in its pre-clear state in File 2. Go through the entry grove and hallway to the main hall. Take the straight-ahead northern route past the Blue Bubble to the first Stalfos room. Test both kill orders, chest appearance, and collecting the key.
- **P20-Playtest-Start** restores the three main slots. **P19-Live-Saves** contains the copied original P19 saves.

```powershell
.\Use-EEECheckpoint.ps1 -Action Restore -TestInstall . -Checkpoint .\.eee-checkpoints\P20-Playtest-Start
```

For ordinary rooms, defeat an EEE resident, leave the room, and return. The defeated resident should stay down, surviving residents should keep their damage, and native enemies should follow their usual respawn rules. Exit the temple and re-enter to check that a new visit restores EEE residents. For a Custom check, toggle a compatible flyer off and on and revisit one of its posts. A flyer-only post should stay empty if the roster has no eligible flyer. The log reports the placement rejection if both authored posts fail.

## Room audit

| Fire room | Placement decision | Forest room | Placement decision |
| --- | --- | --- | --- |
| 0 | Keep lobby Stalfos trial | 0 | Entry grove, revised Wolfos post and Keese |
| 1 | One flyer above a stone crossing | 1 | Narrow Skulltula corridor |
| 2 | Darunia, rescue and boss approach | 2 | Poe introduction and elevator hub |
| 3 | Flare Dancer and Megaton Hammer sequence | 3 | Narrow Skulltula corridor and shutter approach |
| 4 | Switch, vertical platforms and Goron rescue | 4 | Blue Bubble approach to first Stalfos |
| 5 | One extra in lower boulder maze alcoves | 5 | Narrow locked Skulltula corridor |
| 6 | Shaft and switch entrances | 6 | Keep first Stalfos chest trial |
| 7 | Narrow Skulltula approach | 7 | One flyer on the east courtyard dry bank |
| 8 | Scarecrow route, switch and chest | 8 | One extra on the west courtyard dry bank |
| 9 | Quiet torch connector | 9 | Well and drain |
| 10 | Firewall maze, boulders and false doors | 10 | Blue Bubble room-clear chest |
| 11 | Switch, rising block and Goron rescue | 11 | Push-block and twisted hallway setup |
| 12 | Flame curtain and switch puzzle | 12 | Joelle fight and chest sequence |
| 13 | One flyer on maze floor, second from difficulty 7 | 13 | Beth fight and chest sequence |
| 14 | Hammer switch, collapsing steps and narrow footing | 14 | Frozen eye switch and moving platforms |
| 15 | Keep Torch Slug shutter trial | 15 | Falling ceiling and Skulltulas |
| 16 | One flyer on a solid shelf above lava | 16 | Amy and Meg fight sequence |
| 17 | Goron cell and side-chamber access | 17 | Basement rotating wall and boss approach |
| 18 | Like Like and flying-tile trap | 18 | Floormaster room-clear key chest |
| 19 | Flying-tile trap and Like Like | 19 | Twisted hallway and Wallmaster |
| 20 | Goron cell and key chest | 20 | Twisted hallway, platforms and Wallmaster |
| 21 | One flyer on the lava lift upper landing | 21 | Blue Bubble clear-linked hallway |
| 22 | Goron cell and key chest | 22 | Boss approach |
| 23 | Goron cell and key chest | | |
| 24 | Flare Dancer rematch | | |
| 25 | Quiet side chest | | |
| 26 | Boss approach | | |

Room decisions use the standard layout’s actor lists, transition actors and scene collision. Master Quest and Randomizer layouts remain outside this rollout. Ice Cavern shares the room planner and keeps its P19 placement rules and difficulty curve.
