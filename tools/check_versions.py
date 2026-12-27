#!/usr/bin/env python3
"""Version consistency checker for DomoticsCore.

Checks that:
- Each DomoticsCore-*/library.json version matches all metadata.version assignments
  in that component's C++ sources (include/ and src/).
- Optionally, the root library.json version matches the Git tag vX.Y.Z
  when running in CI on a tag or when --check-tag is requested.
- A component whose code uses one of the names Core 1.15.0 introduced
  (dc_eventBus, dc_core, dc_registry and their setters) asks for at least
  that Core in its library.json. The minimum is read from the constraint,
  never compared to Core's present version.
- library.properties carries the root library.json version. Run on the
  Arduino copy (tools/make_arduino_library.py's output: no library.json,
  src/DomoticsCore.h), library.properties is the manifest: its version must
  be vX.Y.Z, and match the tag when one is checked.

Intended to be called from GitHub Actions and locally.
"""

import argparse
import json
import os
import re
import sys
from pathlib import Path
from typing import Iterable, Set, Tuple, Optional


REPO_ROOT = Path(__file__).resolve().parents[1]

# Constitution XV propagation rules, named in every error they raise.
RULE_COMPONENT = "Constitution XV [component-metadata]"
RULE_TAG = "Constitution XV [root-tag]"
RULE_ROOT = "Constitution XV [root-vs-components]"
RULE_PROPS = "Constitution XV [properties-vs-root]"
RULE_MANIFEST = "Constitution XV [library-json]"
RULE_CORE_MIN = "Constitution XV [core-minimum]"

# The names Core has only from 1.15.0: a component whose code uses one must
# ask for that Core at least.
CORE_NAME = "DomoticsCore-Core"
RENAMED_SINCE = (1, 15, 0)
RENAMED_NAMES = re.compile(
    r"\bdc_(?:eventBus|core|registry|setEventBus|setCore|setRegistry)\b"
)


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Check DomoticsCore versions")
    parser.add_argument(
        "--repo-root",
        type=str,
        default=str(REPO_ROOT),
        help="Repository root (default: script parent)",
    )
    parser.add_argument(
        "--check-tag",
        action="store_true",
        help="Also verify that root library.json version matches the Git tag vX.Y.Z",
    )
    parser.add_argument(
        "--tag",
        type=str,
        default=None,
        help="Explicit tag name to use for --check-tag (e.g. v1.2.3). Overrides GITHUB_REF.",
    )
    parser.add_argument(
        "--verbose",
        action="store_true",
        help="Print per-component success messages",
    )
    return parser.parse_args()


def parse_semver(version: str) -> Tuple[int, int, int]:
    match = re.match(r"^(\d+)\.(\d+)\.(\d+)$", version.strip())
    if not match:
        raise ValueError(f"Invalid semantic version: {version!r}")
    return int(match.group(1)), int(match.group(2)), int(match.group(3))


def load_json(path: Path, root: Path, errors: list) -> Optional[dict]:
    """The JSON object of a library.json, or None when it cannot be read.

    A file that cannot be read, is not UTF-8, is not valid JSON or does not
    hold an object is reported once in 'errors', naming the file; every
    check that reads it then skips it.
    """
    try:
        shown = path.relative_to(root)
    except ValueError:
        shown = path
    problem = None
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except UnicodeDecodeError as e:
        problem = f"is not UTF-8 text ({e.reason} at byte {e.start})"
    except json.JSONDecodeError as e:
        problem = f"is not valid JSON: {e}"
    except OSError as e:
        problem = f"cannot be read: {e.strerror or e}"
    else:
        if isinstance(data, dict):
            return data
        problem = f"does not hold a JSON object (found {type(data).__name__})"
    msg = f"{RULE_MANIFEST}: {shown} {problem}"
    if msg not in errors:
        errors.append(msg)
    return None


def iter_source_files(component_dir: Path) -> Iterable[Path]:
    """Yield relevant C++ source/header files under include/ and src/.

    Skips examples, tests, and .pio directories defensively.
    """

    exts = {".h", ".hpp", ".hh", ".hxx", ".cpp", ".cxx", ".cc", ".ino"}

    for sub in ("include", "src"):
        base = component_dir / sub
        if not base.is_dir():
            continue
        for path in base.rglob("*"):
            if not path.is_file():
                continue
            if path.suffix.lower() not in exts:
                continue
            lower_parts = {p.lower() for p in path.parts}
            if {".pio", "tests", "test", "examples"} & lower_parts:
                continue
            yield path


def find_metadata_versions(component_dir: Path) -> Set[str]:
    """Return all distinct metadata.version strings found in this component.

    Only scans include/ and src/ to avoid picking up example-specific versions.
    """

    versions: Set[str] = set()
    pattern = re.compile(r'metadata\.version\s*=\s*"([^"]+)"')

    for src in iter_source_files(component_dir):
        try:
            text = src.read_text(encoding="utf-8", errors="ignore")
        except OSError:
            continue
        for match in pattern.finditer(text):
            versions.add(match.group(1))
    return versions


def check_component_versions(root: Path, verbose: bool = False) -> Tuple[bool, list]:
    """Check all DomoticsCore-*/library.json files against metadata.version.

    Returns (ok, errors).
    """

    errors: list = []
    ok = True

    for lib_json in sorted(root.glob("DomoticsCore-*/library.json")):
        data = load_json(lib_json, root, errors)
        if data is None:
            ok = False
            continue
        name = data.get("name") or lib_json.parent.name
        json_version = data.get("version")

        if not json_version:
            errors.append(f"{RULE_COMPONENT}: {name}: library.json has no 'version' field")
            ok = False
            continue

        try:
            parse_semver(json_version)
        except ValueError as e:
            errors.append(f"{RULE_COMPONENT}: {name}: {e}")
            ok = False
            continue

        component_dir = lib_json.parent
        versions_in_code = find_metadata_versions(component_dir)

        if not versions_in_code:
            # Some packages (e.g., System or Core) are orchestration-only and
            # may not have a dedicated IComponent with metadata.version.
            # Treat this as a warning, not a hard failure.
            if verbose:
                print(f"[warn] {name}: no metadata.version found under include/src, skipping")
            continue

        # Enforce that all metadata.version values inside the component agree
        if len(versions_in_code) > 1:
            values = ", ".join(sorted(versions_in_code))
            errors.append(
                f"{RULE_COMPONENT}: {name}: multiple metadata.version values in code ({values}) "
                f"but library.json is {json_version}"
            )
            ok = False
            continue

        (code_version,) = tuple(versions_in_code)
        if code_version != json_version:
            errors.append(
                f"{RULE_COMPONENT}: {name}: version mismatch - library.json={json_version} "
                f"!= metadata.version={code_version}"
            )
            ok = False
        elif verbose:
            print(f"[ok] {name}: {json_version}")

    return ok, errors


def constraint_minimum(constraint: str) -> Tuple[int, int, int]:
    """The lowest version a PlatformIO/semver constraint accepts.

    Each lower bound (">=X", ">X", "^X", "~X", "=X", "==X" or a bare X,
    a missing minor or patch read as 0) raises it; a constraint with none
    ("*", "<2.0.0", empty) accepts any version, 0.0.0.
    """
    lowest = (0, 0, 0)
    for part in re.split(r"[\s,]+", constraint.strip()):
        m = re.match(r"^(>=|>|\^|~|==|=)?v?(\d+)(?:\.(\d+))?(?:\.(\d+))?", part)
        if not m:
            continue
        bound = (int(m.group(2)), int(m.group(3) or 0), int(m.group(4) or 0))
        lowest = max(lowest, bound)
    return lowest


def core_constraint(data: dict) -> Optional[str]:
    """The version constraint a library.json gives DomoticsCore-Core, or None."""
    deps = data.get("dependencies")
    if isinstance(deps, dict):
        value = deps.get(CORE_NAME)
        return value if isinstance(value, str) else None
    if isinstance(deps, list):
        for dep in deps:
            if isinstance(dep, dict) and dep.get("name") == CORE_NAME:
                value = dep.get("version")
                return value if isinstance(value, str) else "*"
    return None


def uses_renamed_names(component_dir: Path) -> bool:
    for src in iter_source_files(component_dir):
        try:
            text = src.read_text(encoding="utf-8", errors="ignore")
        except OSError:
            continue
        if RENAMED_NAMES.search(text):
            return True
    return False


def check_core_minimum(root: Path, errors: list, verbose: bool = False) -> bool:
    """A component using Core 1.15.0's names asks for Core >=1.15.0 (#551)."""
    ok = True
    since = ".".join(str(x) for x in RENAMED_SINCE)
    for lib_json in sorted(root.glob("DomoticsCore-*/library.json")):
        if lib_json.parent.name == CORE_NAME:
            continue
        data = load_json(lib_json, root, errors)
        if data is None:
            # Reported once, as the component check read it first.
            continue
        if not uses_renamed_names(lib_json.parent):
            continue
        name = data.get("name") or lib_json.parent.name
        constraint = core_constraint(data)
        if constraint is None:
            errors.append(
                f"{RULE_CORE_MIN}: {name}: its code uses names Core has only from {since}, "
                f"but library.json has no {CORE_NAME} dependency"
            )
            ok = False
        elif constraint_minimum(constraint) < RENAMED_SINCE:
            errors.append(
                f"{RULE_CORE_MIN}: {name}: its code uses names Core has only from {since}, "
                f"but library.json accepts {CORE_NAME} {constraint}"
            )
            ok = False
        elif verbose:
            print(f"[ok] {name}: {CORE_NAME} {constraint}")
    return ok


def extract_tag_from_env_or_arg(args: argparse.Namespace) -> Optional[str]:
    """Return tag name from --tag or GITHUB_REF if it points to a tag."""

    if args.tag:
        return args.tag

    ref = os.getenv("GITHUB_REF", "")
    if ref.startswith("refs/tags/"):
        return ref.split("/", 2)[-1]
    return None


def check_root_against_tag(root: Path, args: argparse.Namespace, errors: list) -> bool:
    """Check that root library.json version matches vX.Y.Z tag.

    Appends any error messages to 'errors' and returns bool ok.
    """

    tag_name = extract_tag_from_env_or_arg(args)
    should_check = args.check_tag or tag_name is not None

    if not should_check:
        return True

    if not tag_name:
        errors.append(f"{RULE_TAG}: Tag check requested but no tag provided and GITHUB_REF is not a tag")
        return False

    m = re.match(r"^v?(\d+\.\d+\.\d+)$", tag_name)
    if not m:
        errors.append(f"{RULE_TAG}: Tag '{tag_name}' does not look like vX.Y.Z")
        return False

    tag_version = m.group(1)

    root_lib = root / "library.json"
    if not root_lib.exists():
        errors.append(f"{RULE_TAG}: Root library.json not found for tag check")
        return False

    data = load_json(root_lib, root, errors)
    if data is None:
        return False
    root_version = data.get("version")
    if not root_version:
        errors.append(f"{RULE_TAG}: Root library.json is missing 'version' field")
        return False

    if root_version != tag_version:
        errors.append(
            f"{RULE_TAG}: Root version mismatch for tag {tag_name}: library.json={root_version} "
            f"!= tag={tag_version}"
        )
        return False

    return True


def check_root_vs_components(root: Path, errors: list) -> bool:
    """Ensure root library.json version is >= max DomoticsCore-* component version."""

    root_lib = root / "library.json"
    if not root_lib.exists():
        errors.append(f"{RULE_ROOT}: Root library.json not found for root vs components check")
        return False

    data = load_json(root_lib, root, errors)
    if data is None:
        return False
    root_version = data.get("version")
    if not root_version:
        errors.append(f"{RULE_ROOT}: Root library.json is missing 'version' field")
        return False

    try:
        root_tuple = parse_semver(root_version)
    except ValueError as e:
        errors.append(f"{RULE_ROOT}: Root library.json has invalid version: {e}")
        return False

    max_comp_version = None
    max_comp_name = None

    for lib_json in sorted(root.glob("DomoticsCore-*/library.json")):
        comp_data = load_json(lib_json, root, errors)
        if comp_data is None:
            # Reported once, as the component check read it first.
            continue
        comp_name = comp_data.get("name") or lib_json.parent.name
        comp_version = comp_data.get("version")
        if not comp_version:
            continue
        try:
            comp_tuple = parse_semver(comp_version)
        except ValueError:
            # Component version problems are already reported elsewhere.
            continue

        if max_comp_version is None or comp_tuple > max_comp_version:
            max_comp_version = comp_tuple
            max_comp_name = comp_name

    if max_comp_version is None:
        # No components found; nothing to compare against.
        return True

    if root_tuple < max_comp_version:
        max_version_str = ".".join(str(x) for x in max_comp_version)
        errors.append(
            f"{RULE_ROOT}: Root version {root_version} is lower than component {max_comp_name} version {max_version_str}"
        )
        return False

    return True


def read_properties_version(root: Path) -> Optional[str]:
    """The version= line of library.properties, or None without one."""
    props = root / "library.properties"
    if not props.is_file():
        return None
    m = re.search(r"^version=(.*)$", props.read_text(encoding="utf-8"), flags=re.M)
    return m.group(1).strip() if m else None


def is_arduino_copy(root: Path) -> bool:
    """The copy tools/make_arduino_library.py builds: one src/ with the
    umbrella header, library.properties as its only manifest, no library.json."""
    return (
        not (root / "library.json").exists()
        and (root / "library.properties").is_file()
        and (root / "src" / "DomoticsCore.h").is_file()
    )


def check_properties_vs_root(root: Path, errors: list) -> bool:
    """Ensure library.properties (the Arduino registry) carries the root version.

    In the Arduino copy, library.properties is the manifest itself: its
    version must only be a valid vX.Y.Z (the tag check compares it).
    """
    props = root / "library.properties"
    if not props.is_file():
        return True
    found = read_properties_version(root)
    if is_arduino_copy(root):
        try:
            parse_semver(found or "")
        except ValueError as e:
            errors.append(f"{RULE_PROPS}: library.properties of the Arduino copy: {e}")
            return False
        return True
    root_lib = root / "library.json"
    root_version = None
    if root_lib.exists():
        data = load_json(root_lib, root, errors)
        if data is None:
            # Reported once already; the comparison needs a readable file.
            return False
        root_version = data.get("version")
    if found != root_version:
        errors.append(f"{RULE_PROPS}: library.properties version {found or 'none'} does not match root library.json {root_version}")
        return False
    return True


def check_copy_against_tag(root: Path, args: argparse.Namespace, errors: list) -> bool:
    """In the Arduino copy, the tag check compares library.properties' version."""
    tag_name = extract_tag_from_env_or_arg(args)
    if not (args.check_tag or tag_name is not None):
        return True
    if not tag_name:
        errors.append(f"{RULE_TAG}: Tag check requested but no tag provided and GITHUB_REF is not a tag")
        return False
    m = re.match(r"^v?(\d+\.\d+\.\d+)$", tag_name)
    if not m:
        errors.append(f"{RULE_TAG}: Tag '{tag_name}' does not look like vX.Y.Z")
        return False
    version = read_properties_version(root)
    if version != m.group(1):
        errors.append(
            f"{RULE_TAG}: Arduino copy version mismatch for tag {tag_name}: library.properties={version} "
            f"!= tag={m.group(1)}"
        )
        return False
    return True


def main() -> None:
    args = parse_args()
    root = Path(args.repo_root).resolve()

    if not root.is_dir():
        print(f"Repository root does not exist: {root}", file=sys.stderr)
        sys.exit(1)

    if is_arduino_copy(root):
        # The copy has no library.json and no components: its manifest is
        # library.properties, checked on its own and against the tag.
        errors: list = []
        ok_components = ok_root_vs_components = True
        ok_tag = check_copy_against_tag(root, args, errors)
    else:
        ok_components, errors = check_component_versions(root, verbose=args.verbose)
        ok_components = check_core_minimum(root, errors, verbose=args.verbose) and ok_components
        ok_tag = check_root_against_tag(root, args, errors)
        ok_root_vs_components = check_root_vs_components(root, errors)
    ok_properties = check_properties_vs_root(root, errors)

    if errors:
        print("Version inconsistencies detected:")
        for msg in errors:
            print(f" - {msg}")
        sys.exit(1)

    if ok_components and ok_tag and ok_root_vs_components and ok_properties:
        print("All version checks passed.")
    else:
        # Defensive fallback; in practice if there were problems, 'errors' would be non-empty.
        sys.exit(1)


if __name__ == "__main__":
    main()
