# Enemy spawn catalog

This is the inventory of all 59 enabled spawn variants in the [pinned Shipwright Enemy Randomizer](https://github.com/SenianBlast/Shipwright/blob/93723ea26d89a7ad2562c3e1111f04f388815d7d/soh/soh/Enhancements/ExtraModes/EnemyRandomizer.cpp), spanning 40 actor IDs. Parameters in the table are upstream randomizer values. EEE uses explicit per-encounter values where needed. The table tracks candidates. Only variants explicitly enabled by an encounter definition are active in EEE.

| Variant | Actor ID | Upstream parameters | EEE status |
| --- | --- | --- | --- |
| Anubis | `ACTOR_EN_ANUBICE_TAG` | `1` | Review · fire vulnerability and arena support |
| Armos | `ACTOR_EN_AM` | `-1` | Review needed |
| Arwing | `ACTOR_EN_CLEAR_TAG` | `1` | Review · flight and projectile space |
| Baby Dodongo | `ACTOR_EN_DODOJR` | `0` | Review needed |
| Bari | `ACTOR_EN_VALI` | `-1` | Review needed |
| Beamos | `ACTOR_EN_VM` | `1280` | Review needed |
| Big Skulltula | `ACTOR_EN_ST` | `1` | Review needed |
| Stalchild (Big) | `ACTOR_EN_SKB` | `20` | Review needed |
| Biri | `ACTOR_EN_BILI` | `0` | Review needed |
| Iron Knuckle (Black) | `ACTOR_EN_IK` | `2` | Review · 0.7 uses a different, no-switch variant |
| Blue Tektite | `ACTOR_EN_TITE` | `-2` | Review needed |
| Bubble | `ACTOR_EN_BB` | `-1` | Review needed |
| Club Moblin | `ACTOR_EN_MB` | `0` | Review needed |
| Dark Link | `ACTOR_EN_TORCH2` | `0` | Review · scripted actor and arena assumptions |
| Dinolfos | `ACTOR_EN_ZF` | `-2` | Review needed |
| Dodongo | `ACTOR_EN_DODONGO` | `-1` | Review needed |
| Fire Keese | `ACTOR_EN_FIREFLY` | `1` | Review needed |
| Floor Tile | `ACTOR_EN_YUKABYUN` | `0` | Review needed |
| Floormaster | `ACTOR_EN_FLOORMAS` | `0` | Review needed |
| Flying Peahat | `ACTOR_EN_PEEHAT` | `-1` | Review needed |
| Flying Pot | `ACTOR_EN_TUBO_TRAP` | `0` | Review needed |
| Freezard | `ACTOR_EN_FZ` | `0` | Review needed |
| Gerudo Fighter | `ACTOR_EN_GELDB` | `0` | Review needed |
| Gibdo | `ACTOR_EN_RD` | `32766` | Review needed |
| Gohma Larva | `ACTOR_EN_GOMA` | `7` | Review needed |
| Guay | `ACTOR_EN_CROW` | `0` | 0.8 candidate · air clearance; extra instance expires after death |
| Ice Keese | `ACTOR_EN_FIREFLY` | `4` | Review needed |
| Invisible Fire Keese | `ACTOR_EN_FIREFLY` | `0x8001` | Review · Lens of Truth and accessibility |
| Invisible Floormaster | `ACTOR_EN_FLOORMAS` | `0x8000` | Review · Lens of Truth and accessibility |
| Invisible Ice Keese | `ACTOR_EN_FIREFLY` | `0x8004` | Review · Lens of Truth and accessibility |
| Invisible Keese | `ACTOR_EN_FIREFLY` | `0x8002` | Review · Lens of Truth and accessibility |
| Invisible Redead | `ACTOR_EN_RD` | `3` | Review · Lens of Truth and accessibility |
| Invisible Skulltula | `ACTOR_EN_ST` | `2` | Review · Lens of Truth and accessibility |
| Invisible Stalfos | `ACTOR_EN_TEST` | `0` | Review · Lens of Truth and accessibility |
| Keese | `ACTOR_EN_FIREFLY` | `2` | Review needed |
| Large Deku Baba | `ACTOR_EN_DEKUBABA` | `1` | Review needed |
| Like-Like | `ACTOR_EN_RR` | `0` | Review needed |
| Lizalfos | `ACTOR_EN_ZF` | `-1` | Review needed |
| Mad Scrub | `ACTOR_EN_DEKUNUTS` | `768` | Review · upstream notes projectile limitations |
| Wolfos (Normal) | `ACTOR_EN_WF` | `0` | Existing encounter · no-switch parameters differ |
| Peahat Larva | `ACTOR_EN_PEEHAT` | `1` | Review needed |
| Redead | `ACTOR_EN_RD` | `1` | Review needed |
| Red Tektite | `ACTOR_EN_TITE` | `-1` | 0.8 candidate · dry ground; jumping clearance |
| Shabom | `ACTOR_EN_BUBBLE` | `0` | Review needed |
| Shell Blade | `ACTOR_EN_SB` | `0` | Review · underwater compatibility |
| Skulltula | `ACTOR_EN_ST` | `0` | Review needed |
| Skull Kid | `ACTOR_EN_SKJ` | `4159` | Review needed |
| Small Deku Baba | `ACTOR_EN_DEKUBABA` | `0` | Review needed |
| Stalchild (Small) | `ACTOR_EN_SKB` | `1` | Review needed |
| Spear Moblin | `ACTOR_EN_MB` | `-1` | Review needed |
| Spike | `ACTOR_EN_NY` | `0` | Review needed |
| Stalfos | `ACTOR_EN_TEST` | `2` | Playtested · existing encounters |
| Stinger | `ACTOR_EN_EIYER` | `10` | Review · upstream notes emergence limitations |
| Tailpasaran | `ACTOR_EN_TP` | `-1` | Review needed |
| Torch Slug | `ACTOR_EN_BW` | `0` | 0.8 candidate · dry ground; room for fire attacks |
| Wallmaster | `ACTOR_EN_WALLMAS` | `1` | Review · ceiling and player-return behavior |
| Iron Knuckle (White) | `ACTOR_EN_IK` | `3` | Review · 0.7 uses a different, no-switch variant |
| Wolfos (White) | `ACTOR_EN_WF` | `1` | Review needed |
| Withered Deku Baba | `ACTOR_EN_KAREBABA` | `0` | Review needed |

The upstream table leaves Flare Dancer, Leever, Octorok, and Poe variants disabled. Their dependencies include terrain, spawners, water boxes, and other objects. Full bosses use a separate set of actor and progression checks. Future variants need a compatible scene, placement, and reset rule before being enabled.

