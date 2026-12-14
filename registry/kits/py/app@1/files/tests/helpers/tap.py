# Runs one unittest file and prints a TAP report (the same shape the other harnesses print).
import importlib.util
import os
import sys
import traceback
import unittest
import unittest.util

# Show whole values in assertion messages (the default shortens them to "[81 chars]", which hides what the code gave).
unittest.util._MAX_LENGTH = 600


class TapResult(unittest.TestResult):
    def __init__(self, path):
        super().__init__()
        self.path, self.n, self.passed, self.failed = path, 0, 0, 0

    def _name(self, test):
        return ".".join(test.id().split(".")[-2:])

    def addSuccess(self, test):
        super().addSuccess(test)
        self.n += 1
        self.passed += 1
        print("ok %d - %s" % (self.n, self._name(test)))

    def _bad(self, test, err):
        self.n += 1
        self.failed += 1
        exc = err[1]
        text = (str(exc).splitlines() or [type(exc).__name__])[0]
        print("not ok %d - %s\n  ---\n  error: %s: %s" % (self.n, self._name(test), type(exc).__name__, text))
        if isinstance(exc, AssertionError) and " != " in text:
            actual, expected = text.split(" != ", 1)
            print("  expected: %s\n  actual: %s" % (expected.split(" within ")[0], actual))
        frames = [f for f in traceback.extract_tb(err[2]) if os.path.basename(f.filename) == os.path.basename(self.path)]
        if frames:
            print("  location: '%s:%d'" % (self.path, frames[-1].lineno))
        print("  ...")

    def addFailure(self, test, err):
        super().addFailure(test, err)
        self._bad(test, err)

    def addError(self, test, err):
        super().addError(test, err)
        self._bad(test, err)


def main(path):
    root = os.getcwd()
    sys.path[:0] = [root, os.path.join(root, "tests")]
    spec = importlib.util.spec_from_file_location(os.path.basename(path)[:-3], path)
    module = importlib.util.module_from_spec(spec)
    try:
        spec.loader.exec_module(module)
    except BaseException:
        traceback.print_exc()
        return 1
    suite = unittest.defaultTestLoader.loadTestsFromModule(module)
    print("TAP version 13")
    result = TapResult(path)
    suite.run(result)
    print("1..%d\n# tests %d\n# pass %d\n# fail %d" % (result.n, result.n, result.passed, result.failed))
    return 0 if result.failed == 0 and result.n > 0 else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1]))
