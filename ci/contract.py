"""Check a packaging request before expensive jobs. No builds are dispatched here."""
import argparse, hashlib, json, os, re, subprocess
from pathlib import Path

BRANCHES = {"field": "eee/prototype-0.3", "boss": "eee/prototype-x"}
def check(track, sha, prototype, source):
    if track not in BRANCHES or not re.fullmatch(r"[0-9a-f]{40}", sha):
        raise ValueError("Track and full lowercase source SHA are required")
    if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._-]{0,31}", prototype):
        raise ValueError("Prototype label must be a short filename-safe label")
    metadata = json.loads((source / "ci/track.json").read_text())
    if metadata != {"track": track, "branch": BRANCHES[track]}:
        raise ValueError("Source track marker disagrees with requested track")
    def git(*args):
        return subprocess.check_output(["git", "-C", str(source), *args], text=True).strip()
    if git("rev-parse", "HEAD") != sha:
        raise ValueError("Source checkout is not the requested SHA")
    branch = BRANCHES[track]
    subprocess.run(["git", "-C", str(source), "merge-base", "--is-ancestor", sha,
                    f"refs/remotes/origin/{branch}"], check=True)
    required = [source/"eee-overlay", source/"tests/eee-visit-test.cpp"]
    if not all(p.exists() for p in required):
        raise ValueError("Missing source overlay or policy tests")
    identity = f"eee-{track}-{prototype}-{sha}-{os.environ['GITHUB_RUN_ID']}-{os.environ['GITHUB_RUN_ATTEMPT']}"
    return dict(track=track, branch=branch, prototype=prototype, source_sha=sha,
                workflow_sha=os.environ["GITHUB_SHA"], run_id=os.environ["GITHUB_RUN_ID"],
                run_attempt=os.environ["GITHUB_RUN_ATTEMPT"], artifact=identity,
                engine_sha="93723ea26d89a7ad2562c3e1111f04f388815d7d",
                overlay_sha256=hashlib.sha256(b"".join(
                    p.relative_to(source/"eee-overlay").as_posix().encode()+bytes([0])+
                    hashlib.sha256(p.read_bytes()).digest()
                    for p in sorted((source/"eee-overlay").rglob("*"), key=lambda p: p.relative_to(source/"eee-overlay").as_posix()) if p.is_file())).hexdigest())
if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("--source", type=Path, required=True)
    args = p.parse_args()
    manifest = check(os.environ["EEE_TRACK"], os.environ["EEE_SOURCE_SHA"],
                     os.environ["EEE_PROTOTYPE"], args.source)
    Path("build-manifest.json").write_text(json.dumps(manifest, indent=2)+"\n")
    with open(os.environ["GITHUB_OUTPUT"], "a") as out:
        out.write("identity="+manifest["artifact"]+"\n")
