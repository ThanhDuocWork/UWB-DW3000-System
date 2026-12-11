"""Validate repository AI links and metadata without third-party packages."""
import argparse
from pathlib import Path
import re
import sys
from urllib.parse import unquote, urlsplit

REQUIRED = (
    "AGENTS.md", "CLAUDE.md", "platformAI/README.md",
    "platformAI/constitution.md", "platformAI/agent-workflow.md",
    *(f"platformAI/rules/{name}.md" for name in
      ("clean-code", "diagnostic-logging", "verification", "build", "git", "security")),
    *(f"platformAI/agents/{name}.md" for name in ("researcher", "developer", "tester")),
    *(f"platformAI/modules/{name}/README.md" for name in ("board-hal", "dw3000", "ranging", "ota")),
    *(f"platformAI/skills/{name}/SKILL.md" for name in
      ("clean-code-cpp", "diagnose-embedded", "verify-change")),
    "platformAI/scripts/check_ai.py", "platformAI/scripts/test_check_ai.py",
)


def validate(root):
    root = Path(root).resolve()
    errors = []
    for relative in REQUIRED:
        if not (root / relative).is_file():
            errors.append(f"Missing required file: {relative}")
    adapter = root / "CLAUDE.md"
    if adapter.is_file() and adapter.read_text(encoding="utf-8").strip() != "@AGENTS.md":
        errors.append("CLAUDE.md must be the thin @AGENTS.md adapter")
    docs = sorted((root / "platformAI").rglob("*.md"))
    docs += [root / "AGENTS.md", adapter]
    for doc in docs:
        if not doc.is_file():
            continue
        content = doc.read_text(encoding="utf-8")
        relative = doc.relative_to(root).as_posix()
        if "/skills/" in relative and doc.name == "SKILL.md" or "/agents/" in relative:
            match = re.match(r"^---\r?\n(.*?)\r?\n---(?:\r?\n|$)", content, re.S)
            if not match:
                errors.append(f"{relative}: missing frontmatter")
            else:
                fields = {}
                for line in match[1].splitlines():
                    key, separator, value = line.partition(":")
                    if separator:
                        fields[key.strip()] = value.strip()
                expected = doc.parent.name if doc.name == "SKILL.md" else doc.stem
                if fields.get("name") != expected:
                    errors.append(f"{relative}: name must match {expected}")
                if not fields.get("description", "").strip("'\" "):
                    errors.append(f"{relative}: missing description")
        for target in re.findall(r"\]\(([^)]+)\)", content):
            target = target.strip().strip("<>")
            parsed = urlsplit(target)
            if parsed.scheme or parsed.netloc or not parsed.path:
                continue
            path = unquote(parsed.path)
            resolved = (root / path.lstrip("/") if path.startswith("/")
                        else doc.parent / path).resolve()
            if not resolved.is_relative_to(root):
                errors.append(f"{relative}: link escapes repository: {target}")
            elif not resolved.exists():
                errors.append(f"{relative}: broken local link: {target}")
    return errors


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[2])
    args = parser.parse_args()
    errors = validate(args.root)
    for error in errors:
        print(f"FAIL: {error}", file=sys.stderr)
    if errors:
        return 1
    print("PASS: AI entry points, local Markdown links and metadata")
    return 0


if __name__ == "__main__":
    sys.exit(main())
