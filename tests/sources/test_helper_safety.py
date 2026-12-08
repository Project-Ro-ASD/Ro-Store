#!/usr/bin/env python3
"""Ensure privileged repository changes stay allow-listed and verified."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[2]
HELPER = (ROOT / "src/helpers/RepoHelper.cpp").read_text()


def method(name, next_name):
    start = HELPER.index(name)
    return HELPER[start:HELPER.index(next_name, start)]


class RepositoryHelperSafety(unittest.TestCase):
    def test_dnf_ids_are_validated_and_fedora_base_is_protected(self):
        body = method("bool setSystemRepositoryEnabled", "bool setSystemFlatpakRemoteEnabled")
        self.assertIn("safeId.match(repoId)", body)
        self.assertIn('repoId == QStringLiteral("fedora")', body)
        self.assertIn('repoId == QStringLiteral("updates")', body)
        self.assertLess(body.index("query(&found, &current, error)"),
                        body.index('QStringLiteral("config-manager")'))
        self.assertIn("current != enabled", body)
        self.assertNotIn("/bin/sh", body)

    def test_flatpak_remote_is_reloaded_before_and_after_change(self):
        body = method("bool setSystemFlatpakRemoteEnabled", "void printUsage")
        self.assertIn("safeName.match(remote)", body)
        self.assertIn('remote == QStringLiteral("fedora")', body)
        self.assertLess(body.index("query(&found, &current, error)"),
                        body.index('QStringLiteral("remote-modify")'))
        self.assertIn("current != enabled", body)
        self.assertNotIn("/bin/sh", body)


if __name__ == "__main__":
    unittest.main()
