#!/usr/bin/env python3
"""Check tracked Markdown for merge residue and broken relative links."""

from __future__ import annotations

import re
import sys
from pathlib import Path
from urllib.parse import unquote

ROOT = Path(__file__).resolve().parent.parent
SKIP_DIRS = {".git", "build", "__pycache__", "lib", "node_modules"}
LINK = re.compile(r"!?\[[^\]]*\]\(([^)]+)\)")


def markdown_files() -> list[Path]:
    return sorted(
        path
        for path in ROOT.rglob("*.md")
        if not any(part in SKIP_DIRS for part in path.parts)
    )


def relative_target(raw: str) -> str | None:
    target = raw.strip().split()[0].strip("<>")
    if not target or target.startswith(("#", "http://", "https://", "mailto:")):
        return None
    target = unquote(target.split("#", 1)[0].split("?", 1)[0])
    return target or None


def main() -> int:
    failures: list[str] = []

    for path in markdown_files():
        text = path.read_text(encoding="utf-8")
        for number, line in enumerate(text.splitlines(), 1):
            if line.startswith("<<<<<<< ") or line.startswith(">>>>>>> "):
                failures.append(f"{path.relative_to(ROOT)}:{number}: merge marker")

        for raw in LINK.findall(text):
            target = relative_target(raw)
            if target is None:
                continue
            resolved = (path.parent / target).resolve()
            if not resolved.exists():
                failures.append(
                    f"{path.relative_to(ROOT)}: missing link target {target}"
                )

    if failures:
        print("\n".join(failures))
        return 1

    print(f"{len(markdown_files())} Markdown files checked")
    return 0


if __name__ == "__main__":
    sys.exit(main())
