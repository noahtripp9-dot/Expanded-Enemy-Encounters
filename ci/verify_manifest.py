import argparse, hashlib, json, os
from pathlib import Path
def digest(root):
    return hashlib.sha256(b"".join(p.relative_to(root).as_posix().encode()+b"\0"+
           hashlib.sha256(p.read_bytes()).digest() for p in sorted(root.rglob("*"), key=lambda p:p.relative_to(root).as_posix()) if p.is_file())).hexdigest()
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("--source",type=Path,required=True);p.add_argument("--manifest",type=Path,required=True)
    a=p.parse_args();m=json.loads(a.manifest.read_text())
    if m["source_sha"]!=os.environ["EEE_SOURCE_SHA"] or m["track"]!=os.environ["EEE_TRACK"]:
        raise ValueError("Wrong manifest identity")
    if digest(a.source/"eee-overlay")!=m["overlay_sha256"]:
        raise ValueError("Downloaded overlay does not match source manifest")
