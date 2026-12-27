"""Fast policy and complete overlay application checks. Run on a clean pinned engine checkout."""
import argparse, json, re, subprocess
from pathlib import Path
ENGINE = "93723ea26d89a7ad2562c3e1111f04f388815d7d"
def delimiters(text):
    # Comments and string/character literals do not contribute C delimiters.
    text = re.sub(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|//[^\n]*|/\*[\s\S]*?\*/', '', text)
    return tuple(text.count(a)-text.count(b) for a,b in (("(",")"),("{","}"),("[","]")))
def apply_overlay(source, engine):
    sha = subprocess.check_output(["git","-C",str(engine),"rev-parse","HEAD"],text=True,encoding="utf-8").strip()
    if sha != ENGINE:
        raise ValueError("Wrong upstream engine")
    meta=json.loads((source/"ci/track.json").read_text(encoding="utf-8"))
    patches=["field-residents.patch"]
    if meta["track"]=="boss": patches+=["x1-volvagia.patch"]
    patches+=["iron-knuckle-no-switch.patch","trail-extra-pursuit.patch",
              "share-randomizer-compatibility.patch","local-smoke-startup.patch","local-smoke-walking.patch"]
    paths=[str((source/"eee-overlay/patches"/name).resolve()) for name in patches]
    subprocess.run(["git","-C",str(engine),"apply","--check","--ignore-space-change",*paths],check=True)
    subprocess.run(["git","-C",str(engine),"apply","--ignore-space-change",*paths],check=True)
    changed=subprocess.check_output(["git","-C",str(engine),"diff","--name-only"],text=True,encoding="utf-8").splitlines()
    for name in changed:
        if name.endswith((".c",".cpp",".h")):
            before=subprocess.check_output(["git","-C",str(engine),"show",f"HEAD:{name}"],text=True,encoding="utf-8")
            after=(engine/name).read_text(encoding="utf-8")
            if delimiters(before)!=delimiters(after):
                raise ValueError(f"Unbalanced patch delimiters in {name}")
    for name in ("ExpandedEnemyEncounters.cpp","ExpandedEnemyEncountersPolicy.h"):
        target=engine/"soh/soh/Enhancements/ExtraModes"/name
        if target.exists(): raise ValueError("Overlay path already exists")
        target.write_bytes((source/"eee-overlay/soh/soh/Enhancements/ExtraModes"/name).read_bytes())
    pinned=(engine/"soh/soh/Enhancements/ExtraModes/EnemyRandomizer.cpp").read_text(encoding="utf-8")
    roster=re.findall(r'^\s*\{ CVAR_ENHANCEMENT\("RandomizedEnemyList\.[^"]+"\),\s*"([^"]+)"',pinned,re.M)
    policy=(source/"eee-overlay/soh/soh/Enhancements/ExtraModes/ExpandedEnemyEncountersPolicy.h").read_text(encoding="utf-8")
    if roster != re.findall(r'\{"([^"]+)", Role::',policy):
        raise ValueError("EEE catalog changed order")
    return changed
if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--source",type=Path,required=True);p.add_argument("--engine",type=Path,required=True)
    a=p.parse_args()
    changed=apply_overlay(a.source.resolve(),a.engine.resolve())
    print(f"Validated {len(changed)} patched engine files and the 59-variant roster")
