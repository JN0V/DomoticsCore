import os
import json
import gzip
import re
from pathlib import Path

Import("env")

# ============================================================================
# Minification functions (no external dependencies)
# ============================================================================

def _regex_outside_strings(text: str, pattern: str, replacement: str) -> str:
    """Apply regex substitution only outside JS string literals ('...', "...", `...`).
    
    Prevents regex passes from corrupting string contents, e.g. the keyword-restore
    regex turning 'function' into 'function ' by matching the keyword inside a string.
    """
    result = []
    i = 0
    in_string = None
    segment_start = 0
    
    while i < len(text):
        c = text[i]
        if in_string:
            if c == '\\' and i + 1 < len(text):
                i += 2
                continue
            if c == in_string:
                in_string = None
                result.append(text[segment_start:i + 1])
                segment_start = i + 1
            i += 1
        else:
            if c in '"\'`':
                segment = text[segment_start:i]
                result.append(re.sub(pattern, replacement, segment))
                segment_start = i
                in_string = c
                i += 1
            else:
                i += 1
    
    remaining = text[segment_start:]
    if in_string:
        result.append(remaining)
    else:
        result.append(re.sub(pattern, replacement, remaining))
    
    return ''.join(result)


def minify_js(content: str) -> str:
    """
    Simple JS minification without external dependencies.
    Removes comments, unnecessary whitespace while preserving strings.
    """
    result = []
    i = 0
    in_string = None
    in_single_comment = False
    in_multi_comment = False
    
    while i < len(content):
        c = content[i]
        next_c = content[i + 1] if i + 1 < len(content) else ''
        
        # Handle string literals
        if in_string:
            result.append(c)
            if c == '\\':
                i += 1
                if i < len(content):
                    result.append(content[i])
            elif c == in_string:
                in_string = None
            i += 1
            continue
        
        # Handle comments
        if in_single_comment:
            if c == '\n':
                in_single_comment = False
                result.append('\n')
            i += 1
            continue
        
        if in_multi_comment:
            if c == '*' and next_c == '/':
                in_multi_comment = False
                i += 2
            else:
                i += 1
            continue
        
        # Detect comment start
        if c == '/' and next_c == '/':
            in_single_comment = True
            i += 2
            continue
        
        if c == '/' and next_c == '*':
            in_multi_comment = True
            i += 2
            continue
        
        # Detect string start
        if c in '"\'`':
            in_string = c
            result.append(c)
            i += 1
            continue
        
        # Collapse whitespace
        if c in ' \t':
            if result and result[-1] not in ' \t\n':
                result.append(' ')
            i += 1
            continue
        
        if c == '\n':
            if result and result[-1] not in '\n ':
                result.append('\n')
            i += 1
            continue
        
        result.append(c)
        i += 1
    
    text = ''.join(result)
    
    # Additional cleanup passes - MUST be string-aware to avoid corrupting
    # string literals (e.g. 'function' was broken to 'function ' by keyword restore)
    text = _regex_outside_strings(text, r'\s*([{}\[\];:,<>=+\-*/%&|^!?()])\s*', r'\1')
    # Restore space after keywords
    text = _regex_outside_strings(text, r'\b(return|typeof|new|delete|throw|in|of|const|let|var|if|else|for|while|do|switch|case|break|continue|function|class|extends|async|await|yield|import|export|from|default)\b([^\s\w])', r'\1 \2')
    text = re.sub(r'\n+', '\n', text)
    return text.strip()

def minify_css(content: str) -> str:
    """
    Simple CSS minification.
    """
    # Remove comments
    content = re.sub(r'/\*.*?\*/', '', content, flags=re.DOTALL)
    # Remove whitespace around symbols. Not around '+': in calc() its spaces
    # are required ("calc(a+b)" is invalid and dropped by the browser), and
    # a selector's "a + b" stays valid with them.
    content = re.sub(r'\s*([{};:,>~])\s*', r'\1', content)
    # Collapse whitespace
    content = re.sub(r'\s+', ' ', content)
    # Remove space before {
    content = re.sub(r'\s*{\s*', '{', content)
    # Remove trailing semicolons before }
    content = re.sub(r';}', '}', content)
    # Remove newlines
    content = content.replace('\n', '')
    return content.strip()

def minify_html(content: str) -> str:
    """
    Simple HTML minification.
    """
    # Remove HTML comments (but not conditional comments)
    content = re.sub(r'<!--(?!\[).*?-->', '', content, flags=re.DOTALL)
    # Collapse whitespace between tags
    content = re.sub(r'>\s+<', '><', content)
    # Collapse multiple spaces
    content = re.sub(r'\s+', ' ', content)
    return content.strip()

# Note: Do NOT force C++ standard here - ESP8266 framework requires C++17 (uses is_same_v)
# ESP32 uses C++14 by default, ESP8266 uses C++17. Let frameworks decide.

def find_webui_sources(env):
    """
    Find WebUI sources in both local development and PlatformIO installation.
    
    Detection logic:
    1. Local development: search for 'DomoticsCore' folder by walking up the tree
    2. PlatformIO installation: use libdeps directory from environment
    3. Fallback: search for webui_src/ relative to various known locations
    """
    # Try to get libdeps directory from environment (PlatformIO installation)
    libdeps_dir = Path(env.get("PROJECT_LIBDEPS_DIR", ""))
    pioenv = env.get("PIOENV", "")

    if libdeps_dir and pioenv:
        # Case 1: PlatformIO installation - look in libdeps
        candidates = [
            libdeps_dir / pioenv / "DomoticsCore" / "DomoticsCore-WebUI" / "webui_src",
            libdeps_dir / pioenv / "DomoticsCore-WebUI" / "webui_src",
        ]
        for candidate in candidates:
            if candidate.exists():
                print(f"[WebUI] Found PlatformIO sources: {candidate}")
                return candidate
        # Case 1b: a symlink:// dependency is a .pio-link file naming the real
        # directory (the meta package or the component); nothing is copied.
        for link in sorted((libdeps_dir / pioenv).glob("DomoticsCore*.pio-link")):
            try:
                spec = json.loads(link.read_text())
                target = (Path(spec["cwd"]) / spec["spec"]["uri"][len("symlink://"):]).resolve()
            except Exception:
                continue
            for candidate in (target / "DomoticsCore-WebUI" / "webui_src", target / "webui_src"):
                if candidate.exists():
                    print(f"[WebUI] Found symlinked sources: {candidate}")
                    return candidate

    # Case 2: Try using __file__ if available (local development)
    try:
        script_path = Path(__file__).resolve()
        
        # Search for 'DomoticsCore' folder by walking up
        current = script_path.parent
        while current.parent != current:
            if current.name == "DomoticsCore" and (current / "DomoticsCore-WebUI").exists():
                webui_src = current / "DomoticsCore-WebUI" / "webui_src"
                if webui_src.exists():
                    print(f"[WebUI] Found local dev sources: {webui_src}")
                    return webui_src
                break
            current = current.parent
        
        # Maybe script is directly in DomoticsCore-WebUI/
        webui_src = script_path.parent / "webui_src"
        if webui_src.exists():
            print(f"[WebUI] Found sources relative to script: {webui_src}")
            return webui_src
            
    except NameError:
        # __file__ not available in SCons environment
        pass
    
    # Case 3: Try project dir (local development without __file__)
    project_dir = Path(env.get("PROJECT_DIR", ""))
    if project_dir:
        # Walk up from project to find DomoticsCore
        current = project_dir
        while current.parent != current:
            candidate = current / "DomoticsCore-WebUI" / "webui_src"
            if candidate.exists():
                print(f"[WebUI] Found sources via project search: {candidate}")
                return candidate
            current = current.parent
    
    # If nothing worked, detailed error
    raise RuntimeError(
        f"Could not locate WebUI sources.\n"
        f"Searched in:\n"
        f"  - PlatformIO libdeps: {libdeps_dir / pioenv if libdeps_dir and pioenv else 'N/A'}\n"
        f"  - Project directory: {project_dir if project_dir else 'N/A'}\n"
        f"Please ensure 'webui_src/' directory exists in DomoticsCore-WebUI package."
    )

# Project dir for the example
example_dir = Path(env["PROJECT_DIR"])

# Detect whether this example actually uses WebUI
def example_uses_webui() -> bool:
    src = example_dir / "src"
    if not src.exists():
        return False
    for p in src.rglob("*.*"):
        if p.suffix.lower() not in {".cpp", ".c", ".hpp", ".h", ".ino"}:
            continue
        try:
            text = p.read_text(errors="ignore")
        except Exception:
            continue
        # Support both include paths and class name usage
        if (
            "DomoticsCore/WebUI.h" in text
            or "WebUIComponent" in text
            or "DomoticsCore/System.h" in text  # System.h includes WebUI
        ):
            return True
    return False

# Skip early so the hard-failing source lookup below never runs
# for projects that do not use WebUI (e.g. when the library sits in the
# global lib dir and is scanned for unrelated projects).
if not example_uses_webui():
    print("Skipping WebUI asset embedding: example does not include WebUI")
    Return()

# Locate WebUI sources
src_dir = find_webui_sources(env)

# Determine output directories for generated assets
# Local dev: write to DomoticsCore-WebUI/include/DomoticsCore/Generated
# PlatformIO: write to ALL relevant libdeps instances to avoid header not found
libdeps_dir = Path(env.get("PROJECT_LIBDEPS_DIR", ""))
pioenv = env.get("PIOENV", "")
out_header_paths = []

if libdeps_dir and pioenv:
    # PlatformIO installation: the package is a real directory under libdeps
    # (direct, or nested under the meta DomoticsCore package). Write only where
    # that directory already exists — a symlink:// dependency is a .pio-link
    # file, and creating the directory beside it would add a manifest-less
    # library of the same name.
    pio_candidates = [
        libdeps_dir / pioenv / "DomoticsCore-WebUI",
        libdeps_dir / pioenv / "DomoticsCore" / "DomoticsCore-WebUI",
    ]
    for package_dir in pio_candidates:
        if not package_dir.is_dir():
            continue
        out_dir = package_dir / "include" / "DomoticsCore" / "Generated"
        try:
            out_dir.mkdir(parents=True, exist_ok=True)
            out_header_paths.append(out_dir / "WebUIAssets.h")
            print(f"[WebUI] Output directory: {out_dir}")
        except Exception:
            pass

if not out_header_paths:
    # Local development: write next to sources
    package_root = src_dir.parent  # DomoticsCore-WebUI/
    out_dir_src = package_root / "include" / "DomoticsCore" / "Generated"
    out_dir_src.mkdir(parents=True, exist_ok=True)
    out_header_paths.append(out_dir_src / "WebUIAssets.h")
    print(f"[WebUI] Output directory (local dev): {out_dir_src}")
else:
    # Also add the local workspace include output to ensure workspace headers can include it
    try:
        package_root = src_dir.parent  # DomoticsCore-WebUI/
        out_dir_src = package_root / "include" / "DomoticsCore" / "Generated"
        out_dir_src.mkdir(parents=True, exist_ok=True)
        local_header = out_dir_src / "WebUIAssets.h"
        if local_header not in out_header_paths:
            out_header_paths.append(local_header)
            print(f"[WebUI] Output directory (workspace): {out_dir_src}")
    except Exception:
        pass

assets = [
    ("index.html", "WEBUI_HTML_GZ"),
    ("style.css", "WEBUI_CSS_GZ"),
    ("app.js", "WEBUI_JS_GZ"),
]

def to_c_array(data: bytes) -> str:
    # Format as comma-separated hex bytes, wrapped to reasonable line length
    hex_bytes = [f"0x{b:02x}" for b in data]
    lines = []
    line = []
    for i, hb in enumerate(hex_bytes):
        line.append(hb)
        if (i + 1) % 16 == 0:
            lines.append(", ".join(line))
            line = []
    if line:
        lines.append(", ".join(line))
    body = ",\n        ".join(lines)
    return body

def process_asset(filename: str, src_dir: Path) -> tuple:
    """
    Read, minify, and gzip an asset file.
    Returns (original_size, minified_size, gzipped_bytes)
    """
    path = src_dir / filename
    if not path.exists():
        raise RuntimeError(f"Missing asset: {path}")
    
    raw_content = path.read_text(encoding='utf-8')
    original_size = len(raw_content.encode('utf-8'))
    
    # Apply minification based on file type
    if filename.endswith('.js'):
        minified = minify_js(raw_content)
    elif filename.endswith('.css'):
        minified = minify_css(raw_content)
    elif filename.endswith('.html'):
        minified = minify_html(raw_content)
    else:
        minified = raw_content
    
    minified_bytes = minified.encode('utf-8')
    minified_size = len(minified_bytes)
    gzipped = gzip.compress(minified_bytes, compresslevel=9)
    
    return original_size, minified_size, gzipped, minified_bytes

# Process all assets
processed_assets = {}
for filename, sym in assets:
    original_size, minified_size, gzipped, minified_bytes = process_asset(filename, src_dir)
    processed_assets[filename] = (sym, original_size, minified_size, gzipped, minified_bytes)
    reduction = 100 * (1 - minified_size / original_size) if original_size > 0 else 0
    print(f"[WebUI] {filename}: {original_size} -> {minified_size} bytes ({reduction:.1f}% minified) -> {len(gzipped)} bytes gzipped")

# Generate combined asset (HTML with inline CSS + JS) for memory-constrained devices.
# A single HTTP request avoids concurrent connections that exhaust heap on ESP8266.
html_minified = processed_assets["index.html"][4].decode('utf-8')
css_minified = processed_assets["style.css"][4].decode('utf-8')
js_minified = processed_assets["app.js"][4].decode('utf-8')

combined_html = html_minified.replace(
    '<link rel="stylesheet" href="./style.css">',
    f'<style>{css_minified}</style>'
)
combined_html = combined_html.replace(
    '<script src="./app.js"></script>',
    f'<script>{js_minified}</script>'
)

combined_bytes = combined_html.encode('utf-8')
combined_gzipped = gzip.compress(combined_bytes, compresslevel=9)
print(f"[WebUI] combined: {len(combined_bytes)} bytes -> {len(combined_gzipped)} bytes gzipped (single-request mode)")

header_lines = [
    "#pragma once",
    "#include <DomoticsCore/Platform_HAL.h>",
    "",
    "// Auto-generated by embed_webui.py. DO NOT EDIT MANUALLY.",
]

# Generate header declarations
for filename, sym in assets:
    sym, original_size, minified_size, gzipped, _ = processed_assets[filename]
    header_lines.append("")
    header_lines.append(f"// {filename}: original {original_size} -> minified {minified_size} -> gzip {len(gzipped)} bytes")
    header_lines.append(f"extern const uint8_t {sym}[] PROGMEM;")
    header_lines.append(f"extern const size_t {sym}_LEN;")

header_lines.append("")
header_lines.append(f"// Combined HTML+CSS+JS for single-request serving: {len(combined_bytes)} -> {len(combined_gzipped)} bytes gzipped")
header_lines.append(f"extern const uint8_t WEBUI_COMBINED_GZ[] PROGMEM;")
header_lines.append(f"extern const size_t WEBUI_COMBINED_GZ_LEN;")

# Append definitions
header_lines.append("")
header_lines.append("// Definitions")

for filename, sym in assets:
    sym, original_size, minified_size, gzipped, _ = processed_assets[filename]
    header_lines.append("")
    header_lines.append(f"const uint8_t {sym}[] PROGMEM = {{")
    header_lines.append(f"        {to_c_array(gzipped)}")
    header_lines.append("};")
    header_lines.append(f"const size_t {sym}_LEN = sizeof({sym});")

header_lines.append("")
header_lines.append(f"const uint8_t WEBUI_COMBINED_GZ[] PROGMEM = {{")
header_lines.append(f"        {to_c_array(combined_gzipped)}")
header_lines.append("};")
header_lines.append(f"const size_t WEBUI_COMBINED_GZ_LEN = sizeof(WEBUI_COMBINED_GZ);")

out_text = "\n".join(header_lines) + "\n"
for header_path in out_header_paths:
    header_path.write_text(out_text)
    print(f"[WebUI] Successfully embedded assets -> {header_path}")

# Ensure compiler can find the generated header regardless of compilation unit by adding include roots
include_roots = set()
for header_path in out_header_paths:
    # header_path .../include/DomoticsCore/Generated/WebUIAssets.h -> include root is two parents up
    try:
        root = header_path.parent.parent  # .../include
        include_roots.add(str(root))
    except Exception:
        continue

for root in sorted(include_roots):
    try:
        env.Append(CPPPATH=[root])
        print(f"[WebUI] Added include path: {root}")
    except Exception:
        pass
