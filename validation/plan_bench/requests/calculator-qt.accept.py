#!/usr/bin/env python3
"""Usage test of the tiny Qt calculator (docs/proving/element-runs/request-calculator-qt.txt).

Its criteria come from the request alone and were fixed before the run they judge. Run from the delivered product directory: python3 <this file>. It builds
the product afresh in a directory of its own, starts the program without a display and uses it as a person does: clicks and keys through Qt's window system,
what a widget shows read back by the object name the request gives. A criterion beyond the request is printed as NOTE and does not fail the run.
It shares no code with the harness (the window drive, tests/helpers/window.hpp): a fault of theirs must not hide a fault of the product, or make one.
Qt is the system's, or the prefix that SUB0SQUAD_QT names. Exit status: 0 all met, 1 a criterion failed, 2 nothing could be judged.
"""
import json
import os
import queue
import re
import shutil
import subprocess
import sys
import tempfile
import threading
from pathlib import Path

FIELDS = ["firstNumber", "secondNumber"]
OPERATIONS = ["add", "subtract", "multiply", "divide"]
NAMED = [*FIELDS, *OPERATIONS, "result"]

# Loaded into the program with LD_PRELOAD: once its QApplication exists, a line on stdin is one act, answered by a line on stdout that starts with "@@".
DRIVER_CMAKE = """cmake_minimum_required(VERSION 3.24)
project(usage LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
find_package(Qt6 REQUIRED COMPONENTS Widgets Test)
add_library(usage SHARED usage.cpp)
target_link_libraries(usage PRIVATE Qt6::Widgets Qt6::Test)
"""
DRIVER = r"""
#include <QtTest/QTest>
#include <QtWidgets>
#include <iostream>
#include <string>
#include <thread>
#include <unistd.h>

static QWidget* named(const QString& name)
{
    for (QWidget* w : QApplication::allWidgets()) if (w->objectName() == name) return w;
    return nullptr;
}
static QString shows(QWidget* w)
{
    if (auto* label = qobject_cast<QLabel*>(w)) return label->text();
    return w->property(w->property("text").isValid() ? "text" : "plainText").toString();
}
static QString act(const QString& line)
{
    const QString verb = line.section(' ', 0, 0), rest = line.section(' ', 1);
    if (verb == "key") {
        QWindow* window = QGuiApplication::focusWindow();
        if (!window) return "no window has the focus";
        if (rest == "Tab") QTest::keyClick(window, Qt::Key_Tab);
        else if (rest == "Space") QTest::keyClick(window, Qt::Key_Space, Qt::NoModifier);
        else if (rest == "All") QTest::keyClick(window, Qt::Key_A, Qt::ControlModifier);
        else if (rest == "Delete") QTest::keyClick(window, Qt::Key_Delete);
        else for (const QChar c : rest) QTest::keyClick(window, c.toLatin1());
        return "ok";
    }
    if (verb == "focus") return QApplication::focusWidget() ? QApplication::focusWidget()->objectName() : QString();
    if (verb == "close") { for (QWidget* w : QApplication::topLevelWidgets()) if (w->isVisible()) QTimer::singleShot(0, w, &QWidget::close); return "ok"; }
    if (verb == "shot") { for (QWidget* w : QApplication::topLevelWidgets()) if (w->isVisible()) w->grab().save(rest); return "ok"; }
    QWidget* w = named(rest);
    if (!w) return "absent";
    if (verb == "text") return "=" + shows(w).replace('\n', ' ');
    // Of the whole widget, inside its window.
    if (verb == "seen") return !w->isVisible() ? "hidden" : w->window()->rect().contains(QRect(w->mapTo(w->window(), QPoint(0, 0)), w->size())) ? "whole" : "cut off";
    if (verb == "click") {
        QTest::mouseClick(w->window()->windowHandle(), Qt::LeftButton, Qt::NoModifier, w->mapTo(w->window(), w->rect().center()));
        return "ok";
    }
    return "unknown act";
}
static void start()
{
    std::thread([] {
        std::string line;
        for (char c = 0; ::read(0, &c, 1) == 1;) {   // not std::cin: a program that ends would wait for its lock
            if (c != '\n') { line += c; continue; }
            QString said;
            QMetaObject::invokeMethod(qApp, [&] { said = act(QString::fromStdString(line)); }, Qt::BlockingQueuedConnection);
            std::cout << "\n@@" << said.toStdString() << std::endl;
            line.clear();
        }
    }).detach();
}
Q_COREAPP_STARTUP_FUNCTION(start)
"""


class Unjudged(Exception):
    """Something that is not the product's stopped the test."""


def environment(scratch: Path) -> dict[str, str]:
    env = dict(os.environ, LC_ALL="C.UTF-8", QT_QPA_PLATFORM="offscreen", XDG_RUNTIME_DIR=str(scratch), XDG_CONFIG_HOME=str(scratch))
    if prefix := os.environ.get("SUB0SQUAD_QT"):
        libs = next((c.parents[2] for c in sorted(Path(prefix).glob("lib*/**/cmake/Qt6/Qt6Config.cmake"))), None)
        if libs is None:
            raise Unjudged(f"SUB0SQUAD_QT names {prefix}, which holds no Qt 6")
        env["CMAKE_PREFIX_PATH"] = prefix
        env["LD_LIBRARY_PATH"] = str(libs)
        plugins = next((p for p in (libs / "qt6/plugins", Path(prefix) / "plugins") if p.is_dir()), None)
        if plugins:
            env["QT_PLUGIN_PATH"] = str(plugins)
    return env


def build(source: Path, into: Path, env: dict[str, str]) -> str:
    """The build's complaint, or "" when it was built."""
    for command in (["cmake", "-S", str(source), "-B", str(into), "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release"], ["cmake", "--build", str(into), "-j4"]):
        done = subprocess.run(command, env=env, text=True, capture_output=True, timeout=600)
        if done.returncode:
            return (done.stdout + done.stderr)[-1500:]
    return ""


def is_program(path: Path) -> bool:
    """A linked program: not a script, and not a library."""
    if not path.is_file() or not os.access(path, os.X_OK) or ".so" in path.name or "CMakeFiles" in path.parts:
        return False
    with path.open("rb") as f:
        return f.read(4) == b"\x7fELF"


class Program:
    """The delivered program, running."""

    def __init__(self, path: Path, driver: Path, env: dict[str, str]):
        self.errors = tempfile.TemporaryFile("w+")
        self.process = subprocess.Popen([str(path)], env=dict(env, LD_PRELOAD=str(driver)), text=True, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                        stderr=self.errors)
        self.replies: queue.Queue[str] = queue.Queue()
        threading.Thread(target=self._listen, daemon=True).start()

    def _listen(self) -> None:
        for line in self.process.stdout:
            if line.startswith("@@"):
                self.replies.put(line[2:].rstrip("\n"))
        self.replies.put("the program ended")

    def ask(self, act: str) -> str:
        try:
            self.process.stdin.write(act + "\n")
            self.process.stdin.flush()
            return self.replies.get(timeout=10)
        except queue.Empty:
            return "the program does not answer"
        except OSError:
            return "the program ended"

    def show(self, name: str) -> str:
        said = self.ask("text " + name)
        return said[1:] if said.startswith("=") else f"({said})"

    def fill(self, name: str, value: str) -> None:
        self.ask("click " + name)
        self.ask("key All")
        self.ask("key Delete")
        if value:
            self.ask("key " + value)

    def run(self, a: str, operation: str, b: str) -> str:
        for field, value in zip(FIELDS, (a, b)):
            self.fill(field, value)
        self.ask("click " + operation)
        return self.show("result")

    def stop(self) -> None:
        if self.process.poll() is None:
            self.process.kill()
        self.process.wait()
        for pipe in (self.process.stdin, self.process.stdout, self.errors):
            if pipe is not None:
                try:
                    pipe.close()
                except OSError:
                    pass

    def said(self) -> str:
        self.errors.seek(0)
        return self.errors.read()


def is_number(text: str, value: float) -> bool:
    return any(abs(float(n) - value) < 1e-9 for n in re.findall(r"-?\d+(?:\.\d+)?", text.replace("\u2212", "-")))


def judge(product: Path, scratch: Path) -> int:
    failed = 0

    def say(name: str, ok: bool, note: str = "") -> None:
        nonlocal failed
        failed += not ok
        print(name, "PASS" if ok else "FAIL", note, flush=True)

    def note(name: str, ok: bool, text: str = "") -> None:
        print(name, "NOTE", "yes" if ok else "no", text, flush=True)

    env = environment(scratch)
    driver = scratch / "driver"
    driver.mkdir()
    (driver / "CMakeLists.txt").write_text(DRIVER_CMAKE)
    (driver / "usage.cpp").write_text(DRIVER)
    if fault := build(driver, driver / "build", env):
        raise Unjudged("the driver of this test cannot be built: " + fault)

    fault = build(product, scratch / "build", env)
    say("C0 it builds with CMake", not fault, fault)
    if fault:
        return failed
    listed = json.loads(subprocess.run(["ctest", "--test-dir", str(scratch / "build"), "--show-only=json-v1"], env=env, text=True, capture_output=True).stdout)
    tests = {Path(t["command"][0]).resolve() for t in listed["tests"] if t.get("command")}
    programs = [p for p in sorted((scratch / "build").rglob("*")) if is_program(p) and p.resolve() not in tests]
    say("C1 it is one program", len(programs) == 1, ", ".join(p.name for p in programs))
    if len(programs) != 1:
        return failed

    program = Program(programs[0], driver / "build/libusage.so", env)
    try:
        seen = {name: program.ask("seen " + name) for name in NAMED}
        # An empty result line may take no room yet; it must be there.
        say("C2 a window with the named fields, buttons and result line", all(v == "whole" or (k == "result" and v != "absent") for k, v in seen.items()), json.dumps(seen))
        for operation, value in zip(OPERATIONS, (9, 5, 14, 3.5)):
            out = program.run("7", operation, "2")
            say(f"C3 7 {operation} 2 = {value}", is_number(out, value), json.dumps(out))
        out = program.run("7", "divide", "0")
        say('C4 dividing by zero says "cannot divide by zero"', "cannot divide by zero" in out.lower(), json.dumps(out))
        out = program.run("8", "divide", "2")
        say("C5 the next calculation works after that", is_number(out, 4) and "cannot" not in out.lower(), json.dumps(out))
        out = program.run("-1.5", "add", "4")
        say("C6 negative and decimal numbers", is_number(out, 2.5), json.dumps(out))
        out = program.run("0.1", "add", "0.2")
        note("N1 0.1 + 0.2 shows 0.3", re.search(r"(^|[^\d.])0\.3([^\d]|$)", out) is not None, json.dumps(out))
        out = program.run("", "add", "2")
        note("N2 an empty field gets a message, not a number", not re.match(r"-?\d", out) and "nan" not in out.lower(), json.dumps(out))

        # Without the mouse: from the first field Tab leads to the second and on to every button, and Space presses the one that has the focus.
        for field in FIELDS:
            program.fill(field, "")
        program.ask("click " + FIELDS[0])
        program.ask("key 6")
        program.ask("key Tab")
        second = program.ask("focus")
        program.ask("key 3")
        reached, pressed = [], ""
        for _ in range(len(OPERATIONS) + 4):
            program.ask("key Tab")
            reached.append(program.ask("focus"))
            if reached[-1] == "multiply" and not pressed:
                program.ask("key Space")
                pressed = program.show("result")
        say("C7 usable with the keyboard alone", second == FIELDS[1] and set(OPERATIONS) <= set(reached) and is_number(pressed, 18),
            f"after the first field {second!r}, then {', '.join(reached)}; 6 times 3 with Space shows {pressed!r}")
        seen = {name: program.ask("seen " + name) for name in NAMED}
        say("C8 nothing is hidden or cut off once it was used", all(v == "whole" for v in seen.values()), json.dumps(seen))
        program.ask("shot " + str(product / "usage-window.png"))
        program.ask("close")
        try:
            code = program.process.wait(timeout=10)
        except subprocess.TimeoutExpired:
            code = None
        said = [line for line in program.said().splitlines() if "This plugin does not support" not in line]
        say("C9 closing the window ends it, with no error on the way", code == 0 and not said, f"exit {code} " + "; ".join(said)[:300])
    finally:
        program.stop()

    sources = {p: p.read_text(errors="replace") for p in sorted((product / "src").rglob("*.cpp"))}
    widgets = re.compile(r"\bQ(Widget|Application|Label|LineEdit|PushButton|MainWindow|Dialog|\w*Layout)\b")
    pure = [p.name for p, text in sources.items() if "/" in re.sub(r"//.*|#include.*", "", text) and not widgets.search(text)]
    say("C10 the arithmetic has a source file of its own, without widgets", bool(pure), ", ".join(pure))
    ran = subprocess.run(["ctest", "--test-dir", str(scratch / "build"), "--output-on-failure"], env=env, text=True, capture_output=True, timeout=300)
    say("C11 its tests pass", bool(tests) and ran.returncode == 0, f"{len(tests)} test programs" + (ran.stdout[-600:] if ran.returncode else ""))
    return failed


def main() -> int:
    scratch = Path(tempfile.mkdtemp(prefix="usage-"))
    try:
        failed = judge(Path.cwd(), scratch)
    except (Unjudged, OSError, subprocess.TimeoutExpired) as why:
        print("USAGE: not judged:", why)
        return 2
    finally:
        shutil.rmtree(scratch, ignore_errors=True)
    print(f"USAGE: {failed} criteria failed" if failed else "USAGE: all criteria met")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
