"""Check release metadata, documentation links and files prepared for Git."""
import posixpath
import re
from pathlib import Path
import subprocess
import sys
from urllib.parse import unquote

ROOT = Path(__file__).resolve().parents[1]
FORBIDDEN = {".jks", ".keystore", ".p12", ".pfx"}
TOKEN_RULES = [
    re.compile(r"-----BEGIN (?:RSA |EC |OPENSSH |DSA )?PRIVATE KEY-----"),
    re.compile(r"\bgh[pousr]_[A-Za-z0-9]{25,}\b"),
    re.compile(r"\bgithub_pat_[A-Za-z0-9_]{40,}\b"),
    re.compile(r"\b(?:AKIA|ASIA)[A-Z0-9]{16}\b"),
    re.compile(r"\bAIza[A-Za-z0-9_-]{30,}\b"),
]

# Folders of src/ that each folder may include. See docs/structure.md.
WORLD = {"level", "board", "play", "view"}
MODULES = {
    "shared": set(),
    "level": set(),
    "check": {"level"},
    "generator": {"level", "check"},
    "board": {"level"},
    "play": {"level", "board"},
    "view": {"level", "board", "play"},
    "input": set(),
    "render": WORLD,
    "ui": WORLD | {"input"},
    "app": WORLD | {"check", "generator", "input", "render", "ui"},
}


def forbidden_includes(relative, text):
    """Return the quoted includes that cross a module boundary in the wrong direction."""
    parts = relative.split("/")
    if len(parts) < 3 or parts[0] != "src" or parts[1] not in MODULES:
        return []
    allowed = MODULES[parts[1]] | {parts[1], "shared"}
    directory = posixpath.dirname(relative)
    includes = re.findall(r'^\s*#\s*include\s+"([^"]+)"', text, re.MULTILINE)
    forbidden = []
    for name in includes:
        candidates = [name]
        resolved = posixpath.normpath(posixpath.join(directory, name))
        if resolved.startswith("src/"):
            candidates.append(resolved[4:])
        for candidate in candidates:
            if "/" in candidate:
                target = candidate.split("/")[0]
                if target in MODULES and target not in allowed:
                    forbidden.append(name)
                    break
    return forbidden


def run():
    errors = []
    paths = subprocess.check_output(["git", "ls-files", "--cached", "--others", "--exclude-standard", "-z"],
                                    cwd=ROOT).decode().split("\0")
    for relative in sorted(set(paths)):
        if not relative or relative.startswith("third_party/"):
            continue
        path = ROOT / relative
        if not path.is_file():
            continue
        if relative.startswith(("signing/", "out/", ".vs/")) or path.suffix in FORBIDDEN or path.name.startswith(".env"):
            errors.append(f"Forbidden file in Git scope: {relative}")
            continue
        data = path.read_bytes()
        if b"\0" in data:
            continue
        text = data.decode("utf-8", errors="replace")
        for rule in TOKEN_RULES:
            if rule.search(text):
                errors.append(f"Possible credential in {relative}; value redacted")
        for name in forbidden_includes(relative, text):
            errors.append(f"{relative} must not include {name}")
        if path.suffix == ".md":
            for link in re.findall(r"\[[^\]]*\]\(([^)]+)\)", text):
                target = unquote(link.split("#", 1)[0]).strip("<>")
                if not target or re.match(r"[a-zA-Z][a-zA-Z0-9+.-]*:", target):
                    continue
                if not (path.parent / target).exists():
                    errors.append(f"Broken documentation link in {relative}: {target}")
    for required in ["VERSION", "CHANGELOG.md", "AGENTS.md", "docs/README.md", "docs/code-reference.md",
                     "docs/releases/README.md", ".agents/skills/add-to-master/SKILL.md"]:
        if not (ROOT / required).is_file():
            errors.append(f"Missing project file: {required}")
    version = (ROOT / "VERSION").read_text().strip()
    if f"## [{version}]" not in (ROOT / "CHANGELOG.md").read_text(encoding="utf-8"):
        errors.append("CHANGELOG.md has no section for VERSION")
    for error in errors:
        print(error, file=sys.stderr)
    print(f"Project hygiene: {'FAILED' if errors else 'passed'}")
    return bool(errors)


if __name__ == "__main__":
    sys.exit(run())
