"""Every QProcess that runs dnf5 must read stdin from the null device.

dnf5 asks interactive questions (repository key import, confirmations). A background
query whose stdin stays open waits for an answer forever while holding the system lock:
dnf upgrade, repository toggles and package state all hang (integration-0004 test).
"""
import re
import unittest
from pathlib import Path

SRC = Path(__file__).resolve().parents[2] / "src"
SET_PROGRAM = re.compile(r"(\w+)(->|\.)setProgram\((.*)")


def dnf5_launches(text):
    """Yield (line number, variable, ok) for each process whose program or pkexec target is dnf5."""
    lines = text.splitlines()
    for index, line in enumerate(lines):
        match = SET_PROGRAM.search(line)
        if not match:
            continue
        var, arrow, argument = match.groups()
        window = lines[index:index + 160]
        start = next((i for i, l in enumerate(window) if f"{var}{arrow}start(" in l), None)
        body = "\n".join(window[: start + 1 if start is not None else len(window)])
        runs_dnf5 = "dnf5" in argument.lower() or (
            "pkexec" in argument and re.search(r'setArguments\(\{\s*QStringLiteral\("/usr/bin/dnf5"\)', body))
        if not runs_dnf5:
            continue
        yield index + 1, var, f"{var}{arrow}setStandardInputFile(QProcess::nullDevice())" in body


class DnfStdinTests(unittest.TestCase):
    def test_every_dnf5_process_has_null_stdin(self):
        missing, seen = [], 0
        for source in sorted(SRC.rglob("*.cpp")):
            for line, var, ok in dnf5_launches(source.read_text(encoding="utf-8")):
                seen += 1
                if not ok:
                    missing.append(f"{source.relative_to(SRC.parent)}:{line} ({var})")
        self.assertGreater(seen, 5, "dnf5 process launches were not found; the check is broken")
        self.assertEqual(missing, [], "dnf5 processes without a null stdin")

    def test_detector_rejects_open_stdin(self):
        bad = 'auto *p = new QProcess(this);\np->setProgram(QStringLiteral("dnf5"));\np->start();\n'
        good = bad.replace("p->start();", "p->setStandardInputFile(QProcess::nullDevice());\np->start();")
        self.assertEqual([ok for *_, ok in dnf5_launches(bad)], [False])
        self.assertEqual([ok for *_, ok in dnf5_launches(good)], [True])


if __name__ == "__main__":
    unittest.main()
