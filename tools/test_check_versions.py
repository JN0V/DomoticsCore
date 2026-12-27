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


RENAMED = ("dc_eventBus()", "dc_core()", "dc_registry()",
           "dc_setEventBus(nullptr)", "dc_setCore(nullptr)", "dc_setRegistry(nullptr)")


def add_module(root, folder, core=None, use="int unused = 0;", deps=None):
    """A component at 1.1.0 whose header holds 'use', asking for Core 'core'."""
    c = root / folder
    (c / "include").mkdir(parents=True)
    data = {"name": folder, "version": "1.1.0"}
    if deps is not None:
        data["dependencies"] = deps
    elif core is not None:
        data["dependencies"] = [{"name": "DomoticsCore-Core", "version": core}]
    (c / "library.json").write_text(json.dumps(data))
    (c / "include" / "m.h").write_text(
        f'struct M {{ M() {{ metadata.version = "1.1.0"; }} void f() {{ {use}; }} }};\n')


class CoreMinimum(unittest.TestCase):
    """A module using Core 1.15.0's names asks for Core >=1.15.0 (#551)."""

    def run_with(self, *modules, core_v="1.14.2"):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            make_tree(root, root_v="1.14.2", props_v="1.14.2")
            core = root / "DomoticsCore-Core"
            core.mkdir()
            (core / "library.json").write_text(json.dumps({"name": "DomoticsCore-Core", "version": core_v}))
            (core / "include").mkdir()
            (core / "include" / "Core.h").write_text("IEventBus* dc_eventBus();\n")
            for m in modules:
                add_module(root, **m)
            return run(d)

    def errors(self, r):
        return [l for l in r.stdout.splitlines() if "Constitution XV [core-minimum]" in l]

    def test_each_name_below_minimum_is_named(self):
        for i, use in enumerate(RENAMED):
            with self.subTest(use=use):
                r = self.run_with({"folder": "DomoticsCore-M", "core": ">=1.14.5", "use": use})
                self.assertEqual(r.returncode, 1, r.stdout)
                errs = self.errors(r)
                self.assertEqual(len(errs), 1, r.stdout)
                self.assertIn("DomoticsCore-M", errs[0])
                self.assertIn(">=1.14.5", errs[0])

    def test_at_minimum_passes_with_older_core(self):
        # Core still at 1.14.2 on main: only the constraint is compared.
        for core in (">=1.15.0", "^1.15.0", "~1.15.2", "1.16.0", ">=1.15.0,<2.0.0", ">=2"):
            with self.subTest(core=core):
                r = self.run_with({"folder": "DomoticsCore-M", "core": core, "use": "dc_core()"})
                self.assertEqual(r.returncode, 0, r.stdout)
                self.assertIn("All version checks passed.", r.stdout)

    def test_open_constraints_are_caught(self):
        for core in ("*", "<2.0.0", "^1.14.2", ">=1.0.0", "1.14"):
            with self.subTest(core=core):
                r = self.run_with({"folder": "DomoticsCore-M", "core": core, "use": "dc_registry()"})
                self.assertEqual(r.returncode, 1, r.stdout)
                self.assertEqual(len(self.errors(r)), 1, r.stdout)

    def test_no_core_dependency_is_caught(self):
        r = self.run_with({"folder": "DomoticsCore-M", "deps": [], "use": "dc_eventBus()"})
        self.assertEqual(r.returncode, 1, r.stdout)
        self.assertIn("no DomoticsCore-Core dependency", r.stdout)

    def test_dict_dependencies_are_read(self):
        r = self.run_with({"folder": "DomoticsCore-M", "deps": {"DomoticsCore-Core": ">=1.4.0"},
                           "use": "dc_eventBus()"})
        self.assertEqual(r.returncode, 1, r.stdout)
        self.assertIn(">=1.4.0", r.stdout)

    def test_module_without_the_names_keeps_its_minimum(self):
        r = self.run_with({"folder": "DomoticsCore-Plain", "core": ">=1.0.0"},
                          {"folder": "DomoticsCore-Lookalike", "core": ">=1.0.0",
                           "use": "my_dc_core(); dc_coreVersion()"},
                          {"folder": "DomoticsCore-NoCore"})
        self.assertEqual(r.returncode, 0, r.stdout)
        self.assertEqual(self.errors(r), [])

    def test_only_the_forgotten_module_is_named(self):
        r = self.run_with({"folder": "DomoticsCore-Bus", "core": ">=1.4.0", "use": "dc_eventBus()"},
                          {"folder": "DomoticsCore-Plain", "core": ">=1.4.0"})
        errs = self.errors(r)
        self.assertEqual(len(errs), 1, r.stdout)
        self.assertIn("DomoticsCore-Bus", errs[0])

    def test_names_in_examples_and_tests_are_ignored(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            make_tree(root)
            add_module(root, "DomoticsCore-M", core=">=1.0.0")
            ex = root / "DomoticsCore-M" / "include" / "examples"
            ex.mkdir()
            (ex / "e.h").write_text("void g() { dc_core(); }\n")
            r = run(d)
        self.assertEqual(r.returncode, 0, r.stdout)


class RepositoryCoreMinimum(unittest.TestCase):
    """The repository itself passes the check, Core at its present version."""

    def test_repository_passes(self):
        r = subprocess.run([sys.executable, str(SCRIPT)], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)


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
