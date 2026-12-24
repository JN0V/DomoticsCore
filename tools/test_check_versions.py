#!/usr/bin/env python3
"""Fixture-tree tests for check_versions.py (Constitution XV)."""
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parent / "check_versions.py"


def make_tree(root, root_v="1.2.0", comp_v="1.1.0", code_v="1.1.0", props_v="1.2.0"):
    (root / "library.json").write_text(json.dumps({"name": "R", "version": root_v}))
    (root / "library.properties").write_text(f"name=R\nversion={props_v}\n")
    c = root / "DomoticsCore-X"
    (c / "src").mkdir(parents=True)
    (c / "library.json").write_text(json.dumps({"name": "X", "version": comp_v}))
    (c / "src" / "x.cpp").write_text(f'void f(){{ metadata.version = "{code_v}"; }}\n')


def run(root, *extra):
    return subprocess.run([sys.executable, str(SCRIPT), "--repo-root", str(root), *extra],
                          capture_output=True, text=True)


class CheckVersions(unittest.TestCase):
    def check(self, rule, extra=(), **kw):
        with tempfile.TemporaryDirectory() as d:
            make_tree(Path(d), **kw)
            r = run(d, *extra)
        if rule is None:
            self.assertEqual(r.returncode, 0, r.stdout)
            self.assertIn("All version checks passed.", r.stdout)
        else:
            self.assertEqual(r.returncode, 1, r.stdout)
            self.assertIn(f"Constitution XV [{rule}]", r.stdout)

    def test_conforming(self):
        self.check(None)

    def test_component_vs_code(self):
        self.check("component-metadata", code_v="1.0.0")

    def test_root_vs_tag(self):
        self.check("root-tag", extra=("--tag", "v9.9.9"))

    def test_root_vs_components(self):
        self.check("root-vs-components", root_v="1.0.0", props_v="1.0.0")

    def test_properties_vs_root(self):
        self.check("properties-vs-root", props_v="1.0.0")


class BrokenLibraryJson(unittest.TestCase):
    """A library.json that cannot be read is a named Constitution XV error (#255)."""

    def run_broken(self, rel, write, **kw):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            make_tree(root, **kw)
            target = root / rel
            if target.exists():
                target.unlink()
            write(target)
            return root, run(d)

    def assert_named(self, r, rel):
        out = r.stdout + r.stderr
        self.assertEqual(r.returncode, 1, out)
        self.assertNotIn("Traceback", out)
        lines = [l for l in r.stdout.splitlines() if "Constitution XV" in l and rel in l]
        self.assertEqual(len(lines), 1, out)

    def test_component_invalid_json(self):
        rel = "DomoticsCore-X/library.json"
        _, r = self.run_broken(rel, lambda p: p.write_text('{ "name": \n'))
        self.assert_named(r, rel)
        self.assertIn("not valid JSON", r.stdout)

    def test_root_not_an_object(self):
        _, r = self.run_broken("library.json", lambda p: p.write_text("[]"))
        self.assert_named(r, "library.json")
        self.assertIn("does not hold a JSON object", r.stdout)

    def test_root_not_an_object_with_tag(self):
        with tempfile.TemporaryDirectory() as d:
            make_tree(Path(d))
            (Path(d) / "library.json").write_text("[]")
            r = run(d, "--check-tag", "--tag", "v1.2.0")
        self.assert_named(r, "library.json")

    def test_component_not_an_object(self):
        rel = "DomoticsCore-X/library.json"
        _, r = self.run_broken(rel, lambda p: p.write_text('"1.1.0"'))
        self.assert_named(r, rel)

    def test_component_is_a_folder(self):
        rel = "DomoticsCore-X/library.json"
        _, r = self.run_broken(rel, lambda p: p.mkdir())
        self.assert_named(r, rel)
        self.assertIn("cannot be read", r.stdout)

    def test_root_is_a_folder(self):
        _, r = self.run_broken("library.json", lambda p: p.mkdir())
        self.assert_named(r, "library.json")

    def test_component_not_utf8(self):
        rel = "DomoticsCore-X/library.json"
        _, r = self.run_broken(rel, lambda p: p.write_bytes(b'{"name": "X\xff\xfe", "version": "1.1.0"}'))
        self.assert_named(r, rel)
        self.assertIn("not UTF-8", r.stdout)

    def test_root_not_utf8(self):
        _, r = self.run_broken("library.json", lambda p: p.write_bytes(b'\xff\xfe{}'))
        self.assert_named(r, "library.json")

    def test_others_still_checked(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            make_tree(root)
            broken = root / "DomoticsCore-A"
            broken.mkdir()
            (broken / "library.json").write_text('{ "name": ')
            wrong = root / "DomoticsCore-Z"
            (wrong / "src").mkdir(parents=True)
            (wrong / "library.json").write_text(json.dumps({"name": "Z", "version": "1.1.0"}))
            (wrong / "src" / "z.cpp").write_text('void g(){ metadata.version = "1.0.0"; }\n')
            r = run(d)
        self.assert_named(r, "DomoticsCore-A/library.json")
        self.assertIn("Constitution XV [component-metadata]: Z: version mismatch", r.stdout)

    def test_valid_files_pass(self):
        with tempfile.TemporaryDirectory() as d:
            make_tree(Path(d))
            r = run(d)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("All version checks passed.", r.stdout)


def make_copy(root, props_v="1.2.0"):
    """The Arduino copy's layout: library.properties, src/DomoticsCore.h, no library.json."""
    (root / "library.properties").write_text(f"name=DomoticsCore\nversion={props_v}\n")
    (root / "src").mkdir()
    (root / "src" / "DomoticsCore.h").write_text("#pragma once\n")


class CheckArduinoCopy(unittest.TestCase):
    def run_copy(self, extra=(), **kw):
        with tempfile.TemporaryDirectory() as d:
            make_copy(Path(d), **kw)
            return run(d, *extra)

    def test_copy_conforming(self):
        r = self.run_copy()
        self.assertEqual(r.returncode, 0, r.stdout)
        self.assertIn("All version checks passed.", r.stdout)

    def test_copy_matches_tag(self):
        r = self.run_copy(extra=("--check-tag", "--tag", "v1.2.0"))
        self.assertEqual(r.returncode, 0, r.stdout)

    def test_copy_vs_tag(self):
        r = self.run_copy(extra=("--check-tag", "--tag", "v9.9.9"))
        self.assertEqual(r.returncode, 1, r.stdout)
        self.assertIn("Constitution XV [root-tag]", r.stdout)

    def test_copy_invalid_version(self):
        r = self.run_copy(props_v="2.x")
        self.assertEqual(r.returncode, 1, r.stdout)
        self.assertIn("Constitution XV [properties-vs-root]", r.stdout)


if __name__ == "__main__":
    unittest.main()
