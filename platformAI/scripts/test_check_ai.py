"""Exercise validator success and failure paths in temporary directories."""
from pathlib import Path
import shutil
import tempfile
import unittest
import check_ai


class ValidationTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        source = Path(__file__).resolve().parents[2]
        shutil.copytree(source / "platformAI", self.root / "platformAI")
        for name in ("AGENTS.md", "CLAUDE.md"):
            shutil.copy2(source / name, self.root / name)

    def test_current_tree(self):
        self.assertEqual([], check_ai.validate(self.root))

    def test_missing_entry(self):
        (self.root / "AGENTS.md").unlink()
        self.assertTrue(any("Missing required file: AGENTS.md" in error
                            for error in check_ai.validate(self.root)))

    def test_broken_link(self):
        with (self.root / "AGENTS.md").open("a", encoding="utf-8") as output:
            output.write("\n[missing](does-not-exist.md)\n")
        self.assertTrue(any("broken local link" in error for error in check_ai.validate(self.root)))

    def test_escape(self):
        with (self.root / "AGENTS.md").open("a", encoding="utf-8") as output:
            output.write("\n[outside](../outside.md)\n")
        self.assertTrue(any("escapes repository" in error for error in check_ai.validate(self.root)))

    def test_metadata(self):
        skill = self.root / "platformAI/skills/clean-code-cpp/SKILL.md"
        skill.write_text("---\nname: wrong\ndescription: \n---\n", encoding="utf-8")
        errors = check_ai.validate(self.root)
        self.assertTrue(any("name must match" in error for error in errors))
        self.assertTrue(any("missing description" in error for error in errors))

    def test_adapter_drift(self):
        (self.root / "CLAUDE.md").write_text("Duplicated rules", encoding="utf-8")
        self.assertTrue(any("thin" in error for error in check_ai.validate(self.root)))

    def test_external_links_are_not_fetched(self):
        with (self.root / "AGENTS.md").open("a", encoding="utf-8") as output:
            output.write("\n[external](https://example.invalid/not-present)\n")
        self.assertEqual([], check_ai.validate(self.root))


if __name__ == "__main__":
    unittest.main()
