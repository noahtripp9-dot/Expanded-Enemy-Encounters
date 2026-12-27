# Track-isolated Actions

Pushes and pull requests on the two development branches run eee-validate.yml only. Packaging is manual. The old prototype-0.3.yml has no executable job and no push trigger. Both dispatch wrappers are also installed on the default branch so they can be selected in Actions.

| Track | Source branch | Manual workflow | Packaging concurrency |
| --- | --- | --- | --- |
| Ordinary EEE | eee/prototype-0.3 | eee-field-package.yml | eee-package-field |
| Boss experiments | eee/prototype-x | eee-boss-package.yml | eee-package-boss |

After a complete source batch and green validation, choose the matching manual workflow. Supply source_sha as the full reviewed 40-character lowercase commit ID and prototype as a filename-safe label such as 14 or X3. Select a ref containing the migrated workflow, normally main. The request cannot use an old source commit without ci/track.json. New track branch commits include that marker.

Packaging checks the candidate's HEAD, branch ancestry and track marker before expensive jobs. Overlay checkouts use source_sha explicitly. Pipeline tools use the dispatch workflow SHA. The manifest records both, the track, label, run and attempt, engine pin and overlay digest. The Windows job rechecks the overlay digest and builds patched translation units before the full game target. The final manifest adds executable and engine archive hashes.

Artifacts use eee-TRACK-LABEL-FULLSHA-RUN-ATTEMPT, with source, manifest, engine and cache-stat suffixes for intermediates. Download by exact run/artifact ID. Dispatch run head_sha identifies the workflow ref and may differ from source_sha. Use the manifest's source_sha to establish the tested game code; never assume those SHAs are interchangeable.

Each track keeps one packaging concurrency group with cancellation off. Do not submit duplicate requests. Lightweight validation uses separate cancellable groups. No group can guarantee runner capacity or simultaneous starts.

The source-independent engine cache keeps the existing pinned key. Vcpkg keys additionally include the actual MSVC product version and target architecture. Sccache stays content-addressed. Sibling branch cache restrictions remain. No cache warming job or other build is automatically started by this migration.

The migration commits carry [skip ci] so installation starts no workflows. This means the migration's own validation checks will be skipped; local unit tests and actionlint were run instead. Future ordinary source pushes validate normally. No manual dispatch was issued. The first authorized package will exercise the new workflow end to end.

Local checks
- Python unittest discovery for tests/test_ci_tools.py, with no game compilation.
- actionlint on all five migrated YAML files, with external ShellCheck/Pyflakes disabled.
- Package workflow reviewed to keep private game archives, saves and settings out of uploaded files.

The existing build source pins and game behavior are unchanged. This CI migration was explicitly authorized for both tracks and main's CI entry points. Future game changes still require independent track ownership.
