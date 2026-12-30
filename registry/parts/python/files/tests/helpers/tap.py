# The runner: it runs one unittest file and prints a TAP report (the same shape the other harnesses print); a test does not import it. `--timeout SECONDS` before the file limits each test.
import importlib.util
import os
import signal
import sys
import threading
import traceback
import unittest
import unittest.util

# Show whole values in assertion messages (the default shortens them to "[81 chars]", which hides what the code gave).
unittest.util._MAX_LENGTH = 600


class TestTimeout(BaseException):  # not an Exception: a test's own `except Exception` cannot swallow it
    pass


class TapResult(unittest.TestResult):
    def __init__(self, path, timeout=0):
        super().__init__()
        self.path, self.n, self.passed, self.failed = path, 0, 0, 0
        self.timeout, self.watch = timeout, None
        if timeout and hasattr(signal, "SIGALRM"):
            signal.signal(signal.SIGALRM, self._alarm)

    def _late(self):
        return "test timed out after %d ms" % (self.timeout * 1000)

    def _alarm(self, *_):
        raise TestTimeout(self._late())

    # Without SIGALRM a stuck test cannot be interrupted: report it, and end the run there.
    def _stuck(self, test):
        self.n += 1
        self.failed += 1
        print("not ok %d - %s\n  ---\n  error: TestTimeout: %s\n  ..." % (self.n, self._name(test), self._late()))
        print("1..%d\n# tests %d\n# pass %d\n# fail %d" % (self.n, self.n, self.passed, self.failed), flush=True)
        os._exit(1)

    def startTest(self, test):
        super().startTest(test)
        if not self.timeout:
            return
        if hasattr(signal, "SIGALRM"):
            signal.setitimer(signal.ITIMER_REAL, self.timeout)
        else:
            self.watch = threading.Timer(self.timeout, self._stuck, (test,))
            self.watch.daemon = True
            self.watch.start()

    def stopTest(self, test):
        if self.timeout and hasattr(signal, "SIGALRM"):
            signal.setitimer(signal.ITIMER_REAL, 0)
        elif self.watch:
            self.watch.cancel()
        super().stopTest(test)

    def _name(self, test):
        return ".".join(test.id().split(".")[-2:])

    def addSuccess(self, test):
        super().addSuccess(test)
        self.n += 1
        self.passed += 1
        print("ok %d - %s" % (self.n, self._name(test)), flush=True)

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
        print("  ...", flush=True)

    def addFailure(self, test, err):
        super().addFailure(test, err)
        self._bad(test, err)

    def addError(self, test, err):
        super().addError(test, err)
        self._bad(test, err)


def main(path, timeout=0):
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
    print("TAP version 13", flush=True)
    result = TapResult(path, timeout)
    suite.run(result)
    print("1..%d\n# tests %d\n# pass %d\n# fail %d" % (result.n, result.n, result.passed, result.failed))
    return 0 if result.failed == 0 and result.n > 0 else 1


if __name__ == "__main__":
    args = sys.argv[1:]
    limit = 0.0
    if args[0] == "--timeout":
        limit, args = float(args[1]), args[2:]
    sys.exit(main(args[0], limit))
