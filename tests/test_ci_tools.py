import importlib.util, json, os, subprocess, tempfile, unittest
from pathlib import Path
from unittest.mock import patch
ROOT=Path(__file__).resolve().parents[1]
def module(name):
    spec=importlib.util.spec_from_file_location(name, ROOT/"ci"/(name+".py"))
    m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m);return m
contract=module("contract")
overlay=module("validate_overlay")
compile_changed=module("compile_changed")
manifest=module("verify_manifest")

class PipelineTests(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory()
        self.root=Path(self.tmp.name)
        (self.root/"ci").mkdir();(self.root/"tests").mkdir();(self.root/"eee-overlay").mkdir()
        (self.root/"ci/track.json").write_text(json.dumps(dict(track="field",branch="eee/prototype-0.3")))
        (self.root/"tests/eee-visit-test.cpp").write_text("")
        self.sha="a"*40
        self.env=patch.dict(os.environ,dict(GITHUB_RUN_ID="123",GITHUB_RUN_ATTEMPT="2",GITHUB_SHA="b"*40))
        self.env.start()
    def tearDown(self):
        self.env.stop();self.tmp.cleanup()
    def test_full_sha_required(self):
        with self.assertRaises(ValueError): contract.check("field","main","13",self.root)
    def test_track_mismatch(self):
        with self.assertRaises(ValueError): contract.check("boss",self.sha,"X2",self.root)
    def test_label_cannot_inject_shell_or_path(self):
        for label in ("../13","13;echo X","a b",""):
            with self.assertRaises(ValueError): contract.check("field",self.sha,label,self.root)
    def test_wrong_checkout_rejected(self):
        with patch.object(subprocess,"check_output",return_value="c"*40):
            with self.assertRaises(ValueError): contract.check("field",self.sha,"13",self.root)
    def test_exact_identity_and_ancestry(self):
        (self.root/"eee-overlay/a.patch").write_text("patch bytes")
        with patch.object(subprocess,"check_output",return_value=self.sha), patch.object(subprocess,"run") as run:
            data=contract.check("field",self.sha,"13",self.root)
            self.assertEqual(data["artifact"],f"eee-field-13-{self.sha}-123-2")
            self.assertEqual(data["workflow_sha"],"b"*40)
            self.assertEqual(data["overlay_sha256"],manifest.digest(self.root/"eee-overlay"))
            self.assertIn("merge-base",run.call_args_list[-1].args[0])
    def test_overlay_hash_detects_change(self):
        p=self.root/"eee-overlay/a.c";p.write_text("one")
        before=manifest.digest(self.root/"eee-overlay");p.write_text("two")
        self.assertNotEqual(before,manifest.digest(self.root/"eee-overlay"))
    def test_unbalanced_generated_patch_detected(self):
        self.assertNotEqual(overlay.delimiters("void f() { if (x) { } }"),overlay.delimiters("void f() { if (x) { { } }"))
    def test_delimiters_ignore_literals_comments(self):
        self.assertEqual(overlay.delimiters('void f() { puts("}"); /* ( */ }'),(0,0,0))
    def test_overlay_source_is_utf8_on_legacy_windows_locale(self):
        engine=self.root/"engine"
        target=engine/"soh/soh/Enhancements/ExtraModes"
        target.mkdir(parents=True)
        source=self.root/"eee-overlay/soh/soh/Enhancements/ExtraModes"
        source.mkdir(parents=True)
        native=engine/"soh/native.c"
        native.write_text('// 日本語\nvoid f() {}\n',encoding="utf-8")
        (target/"EnemyRandomizer.cpp").write_text('{ CVAR_ENHANCEMENT("RandomizedEnemyList.Stalfos"), "Stalfos"',encoding="utf-8")
        (source/"ExpandedEnemyEncounters.cpp").write_text('// 日本語\n',encoding="utf-8")
        (source/"ExpandedEnemyEncountersPolicy.h").write_text('{"Stalfos", Role::Armed}',encoding="utf-8")
        original=Path.read_text
        def legacy_read(path,*args,**kwargs):
            kwargs.setdefault("encoding","cp1252")
            return original(path,*args,**kwargs)
        with patch.object(Path,"read_text",legacy_read), patch.object(subprocess,"run"), \
             patch.object(subprocess,"check_output",side_effect=[overlay.ENGINE,"soh/native.c\n",'// 日本語\nvoid f() {}\n']) as output:
            self.assertEqual(overlay.apply_overlay(self.root,engine),["soh/native.c"])
            self.assertTrue(all(call.kwargs.get("encoding")=="utf-8" for call in output.call_args_list))
    def test_changed_targets_come_from_graph(self):
        outputs=["soh/src/code/z_actor.c\n",
                 "soh/CMakeFiles/soh.dir/src/code/z_actor.c.obj: C_COMPILER\nsoh/CMakeFiles/soh.dir/soh/Enhancements/ExtraModes/ExpandedEnemyEncounters.cpp.obj: CXX_COMPILER\n"]
        with patch.object(subprocess,"check_output",side_effect=outputs):
            self.assertEqual(len(compile_changed.select_targets(self.root,self.root/"build")),2)
    def test_missing_target_stops_before_full_build(self):
        with patch.object(subprocess,"check_output",side_effect=["soh/src/code/z_actor.c\n",""]):
            with self.assertRaises(ValueError): compile_changed.select_targets(self.root,self.root/"build")

if __name__=="__main__": unittest.main()
