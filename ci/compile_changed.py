"""Build the overlay and patched translation units before the full Windows target."""
import argparse, subprocess
from pathlib import Path
def select_targets(engine, build):
    changed=set(subprocess.check_output(["git","-C",str(engine),"diff","--name-only","HEAD"],text=True).splitlines())
    changed.add("soh/soh/Enhancements/ExtraModes/ExpandedEnemyEncounters.cpp")
    units=sorted(name for name in changed if name.endswith((".c",".cpp")))
    graph=subprocess.check_output(["ninja","-C",str(build),"-t","targets","all"],text=True)
    targets=[line.split(": ",1)[0].replace("\\","/") for line in graph.splitlines() if ": " in line]
    selected=[]
    for unit in units:
        relative=unit.removeprefix("soh/")
        suffix="/"+relative+".obj"
        matches=[t for t in targets if t.endswith(suffix)]
        if len(matches)!=1:
            raise ValueError(f"Expected one object target for {unit}, got {matches}")
        selected+=matches
    if not selected: raise ValueError("No modified translation units identified")
    return selected
if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--engine",type=Path,default=Path("."));p.add_argument("--build",type=Path,required=True)
    a=p.parse_args()
    targets=select_targets(a.engine,a.build)
    print("Compile changed units first",*targets,sep="\n")
    subprocess.run(["cmake","--build",str(a.build),"--target",*targets,"--parallel","2"],check=True)
