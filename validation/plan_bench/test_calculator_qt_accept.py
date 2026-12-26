#!/usr/bin/env python3
"""The usage test of the Qt calculator (requests/calculator-qt.accept.py) judged itself: a reference product meets every criterion, and a product with one
planted fault fails the criterion that fault breaks and no other. Without Qt 6 there is nothing to build, and the test says so.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
CHECK = HERE / "requests" / "calculator-qt.accept.py"
REFERENCE = REPO / "tests" / "data" / "calculator-qt"
PARTS = [REPO / "registry" / "parts" / name / "files" for name in ("cpp-cmake", "qt-widgets")]   # the build a delivered product brings

# One fault each: what it is, the file, the text that is there, the text it becomes, and the criteria it breaks.
FAULTS = [
    ("two operations are swapped", "src/arithmetic.cpp", "return a - b;", "return b - a;", {"C3"}),
    ("a division by zero shows a number", "src/arithmetic.cpp", "if (b == 0) return std::nullopt;", "", {"C4", "C11"}),
    ("a button is out of the keyboard's reach", "src/calculator_window.cpp", "row->addWidget(button);", "row->addWidget(button); button->setFocusPolicy(Qt::NoFocus);", {"C7"}),
    ("the result line is named otherwise", "src/calculator_window.cpp", 'setObjectName("result")', 'setObjectName("answer")', {"C2", "C3", "C4", "C5", "C6", "C7", "C8"}),
    ("it ends with an error", "src/main.cpp", "return application.exec();", "application.exec(); return 3;", {"C9"}),
]


def judged(product: Path) -> tuple[int, str]:
    done = subprocess.run([sys.executable, "-I", str(CHECK)], cwd=product, env=dict(os.environ, TMPDIR=str(product.parent)), text=True, capture_output=True,
                          timeout=600)
    return done.returncode, done.stdout + done.stderr


class CalculatorQtAccept(unittest.TestCase):
    def setUp(self) -> None:
        self.product = Path(tempfile.mkdtemp(prefix="calculator-qt-", dir=os.environ.get("SUB0SQUAD_TEST_TMP")))
        self.addCleanup(shutil.rmtree, self.product, ignore_errors=True)
        for tree in (*PARTS, REFERENCE):
            shutil.copytree(tree, self.product, dirs_exist_ok=True)

    def test_the_reference_meets_every_criterion(self) -> None:
        code, said = judged(self.product)
        self.assertEqual(code, 0, said)
        self.assertNotIn("FAIL", said)
        self.assertTrue((self.product / "usage-window.png").stat().st_size > 100)

    def test_each_fault_fails_what_it_breaks(self) -> None:
        for what, path, there, instead, broken in FAULTS:
            with self.subTest(what):
                file = self.product / path
                text = file.read_text()
                self.assertIn(there, text)
                file.write_text(text.replace(there, instead))
                code, said = judged(self.product)
                file.write_text(text)
                self.assertEqual(code, 1, said)
                self.assertEqual(set(re.findall(r"^(C\d+)\b.* FAIL ", said, re.M)), broken, said)


def has_qt() -> bool:
    with tempfile.TemporaryDirectory() as empty:
        env = dict(os.environ)
        if prefix := env.get("SUB0SQUAD_QT"):
            env["CMAKE_PREFIX_PATH"] = prefix
        (Path(empty) / "CMakeLists.txt").write_text("cmake_minimum_required(VERSION 3.24)\nproject(p CXX)\nfind_package(Qt6 REQUIRED COMPONENTS Widgets Test)\n")
        return subprocess.run(["cmake", "-S", empty, "-B", empty + "/b", "-G", "Ninja"], env=env, capture_output=True).returncode == 0


if __name__ == "__main__":
    if not has_qt():
        print("not tested: no Qt 6 here (install its development packages, or name its prefix in SUB0SQUAD_QT)")
        sys.exit(0)
    unittest.main()
