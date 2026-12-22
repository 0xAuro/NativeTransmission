"""Unit tests for release helper scripts."""

from __future__ import annotations

import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import sync_issue_templates as issue_tpl


class IssueTemplateSyncTests(unittest.TestCase):
    SAMPLE = (
        "body:\n"
        "  - type: input\n"
        "    id: version\n"
        "    attributes:\n"
        "      label: NativeTransmission version\n"
        "      placeholder: e.g. v0.1.0\n"
        "  - type: input\n"
        "    id: port_and_vise\n"
        "    attributes:\n"
        "      label: Port / host and VISE version\n"
        "      placeholder: e.g. Vodka (latest), VISE v0.9.1\n"
    )

    def test_updates_mod_and_vise_placeholders_from_compat_file(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            tpl = Path(tmp) / "bug_report.yml"
            compat = Path(tmp) / "vise-compat.json"
            tpl.write_text(self.SAMPLE, encoding="utf-8")
            compat.write_text(
                '{"min_vise_version": "0.9.5", "recommended_vise_version": "0.9.7"}\n',
                encoding="utf-8",
            )
            old_argv = sys.argv
            try:
                sys.argv = ["sync_issue_templates.py", str(tpl), str(compat), "0.3.1"]
                self.assertEqual(issue_tpl.main(), 0)
            finally:
                sys.argv = old_argv
            result = tpl.read_text(encoding="utf-8")
            self.assertIn("placeholder: e.g. v0.3.1", result)
            self.assertIn("placeholder: e.g. Vodka (latest), VISE v0.9.7", result)

    def test_falls_back_to_min_vise_version_when_recommended_missing(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            compat = Path(tmp) / "vise-compat.json"
            compat.write_text('{"min_vise_version": "0.9.6"}\n', encoding="utf-8")
            self.assertEqual(issue_tpl._read_vise_version(compat), "0.9.6")

    def test_rejects_invalid_version(self) -> None:
        with self.assertRaises(ValueError):
            issue_tpl.sync_template_text(self.SAMPLE, "not-a-ver", "0.9.7")


if __name__ == "__main__":
    unittest.main()
