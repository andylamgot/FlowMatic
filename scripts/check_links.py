#!/usr/bin/env python3
"""Fail if README or docs contain a broken internal link or a forbidden upstream name."""

from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LINK = re.compile(r"\[[^\]]*\]\(([^)]+)\)")
IMAGE = re.compile(r"!\[[^\]]*\]\(([^)]+)\)")
FORBIDDEN = re.compile(r"pocket[\s_-]*flow|zachary\s*huang|the-pocket", re.I)
SCAN_GLOBS = [
    "README.md",
    "AGENTS.md",
    "CONTRIBUTING.md",
    "docs/**/*.md",
    "cookbook/**/*.md",
    "examples/README.md",
    "worker/README.md",
    "smartc/README.md",
]


def iter_files() -> list[Path]:
    files: list[Path] = []
    for pattern in SCAN_GLOBS:
        files.extend(ROOT.glob(pattern))
    return sorted({path for path in files if path.is_file()})


def is_external(target: str) -> bool:
    return target.startswith(("http://", "https://", "mailto:"))


def resolve(source: Path, target: str) -> Path | None:
    clean = target.split("#", 1)[0].split("?", 1)[0].strip()
    if not clean or clean.startswith("#"):
        return None
    if is_external(clean):
        return None
    if clean.startswith("/"):
        return (ROOT / clean.lstrip("/")).resolve()
    return (source.parent / clean).resolve()


def main() -> int:
    errors: list[str] = []
    for path in iter_files():
        text = path.read_text(encoding="utf-8")
        rel = path.relative_to(ROOT)
        if path.name != "LICENSE" and FORBIDDEN.search(text):
            errors.append(f"{rel}: forbidden upstream name or URL")
        for match in list(LINK.finditer(text)) + list(IMAGE.finditer(text)):
            target = match.group(1).strip()
            resolved = resolve(path, target)
            if resolved is None:
                continue
            try:
                resolved.relative_to(ROOT)
            except ValueError:
                errors.append(f"{rel}: link escapes repo: {target}")
                continue
            if not resolved.exists():
                errors.append(f"{rel}: missing {target}")
    if errors:
        print("\n".join(errors))
        return 1
    print(f"checked {len(iter_files())} markdown files; internal links ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
