#!/usr/bin/env python3
#
# Regression tests for py/makeqstrdefs.py preprocess.  Run with
# `python3 tests/tools/test_makeqstrdefs.py`.

import os
import shlex
import shutil
import subprocess
import sys
import tempfile
import unittest


ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
MAKEQSTRDEFS = os.path.join(ROOT, "py", "makeqstrdefs.py")


def find_compiler():
    for name in ("cc", "gcc", "clang"):
        path = shutil.which(name)
        if path:
            return path
    return None


class PreprocessEquivalenceTests(unittest.TestCase):
    def setUp(self):
        self.compiler = find_compiler()
        self.shell = shutil.which("sh")
        if not self.compiler or not self.shell or not shutil.which("sed"):
            self.skipTest("requires a C compiler, sh, and sed")
        self.tmpdir = tempfile.mkdtemp()

    def tearDown(self):
        shutil.rmtree(self.tmpdir, ignore_errors=True)

    def _old_pipeline(self, sources):
        inputs = " ".join(shlex.quote(path) for path in sources)
        command = (
            "cat "
            + inputs
            + " | sed 's/^Q(.*)/\"&\"/' | "
            + shlex.quote(self.compiler)
            + " -E - | sed 's/^\"\\(Q(.*)\\)\"/\\1/'"
        )
        return subprocess.run([self.shell, "-c", command], stdout=subprocess.PIPE, check=False)

    def _new_preprocess(self, sources):
        output = os.path.join(self.tmpdir, "out", "preprocessed.h")
        result = subprocess.run(
            [
                sys.executable,
                MAKEQSTRDEFS,
                "preprocess",
                self.compiler,
                "output",
                output,
                "cflags",
                "sources",
                *sources,
            ],
            stdout=subprocess.PIPE,
            check=False,
        )
        data = None
        if os.path.exists(output):
            with open(output, "rb") as f:
                data = f.read()
        return result, data

    def test_matches_old_sed_pipeline(self):
        cases = {
            "lf": b"Q(alpha)\nQ(beta)\n/* comment */\n",
            "crlf": b"Q(alpha)\r\nQ(beta)\r\n",
            "mixed_endings": b"Q(alpha)\r\nQ(beta)\n",
            "no_trailing_newline": b"Q(alpha)\nQ(beta)",
            "empty": b"",
            "trailing_spaces": b"Q(alpha)   \n",
            "non_q_lines": b"  Q(indented)\nQsuffix\n",
        }
        for name, data in cases.items():
            with self.subTest(case=name):
                source = os.path.join(self.tmpdir, name)
                with open(source, "wb") as f:
                    f.write(data)
                old = self._old_pipeline([source])
                new, new_data = self._new_preprocess([source])
                self.assertEqual(old.returncode, 0)
                self.assertEqual(new.returncode, 0, new.stdout)
                self.assertEqual(new_data, old.stdout)

    def test_matches_old_pipeline_multiple_files_without_separator(self):
        first = os.path.join(self.tmpdir, "first.h")
        second = os.path.join(self.tmpdir, "second.h")
        with open(first, "wb") as f:
            f.write(b"Q(alpha)")
        with open(second, "wb") as f:
            f.write(b"Q(beta)\n")
        old = self._old_pipeline([first, second])
        new, new_data = self._new_preprocess([first, second])
        self.assertEqual(old.returncode, 0)
        self.assertEqual(new.returncode, 0, new.stdout)
        self.assertEqual(new_data, old.stdout)

    def test_error_exit_codes(self):
        missing = os.path.join(self.tmpdir, "missing.h")
        result, _ = self._new_preprocess([missing])
        self.assertEqual(result.returncode, 1)
        result = subprocess.run(
            [
                sys.executable,
                MAKEQSTRDEFS,
                "preprocess",
                os.path.join(self.tmpdir, "no-such-compiler"),
                "output",
                os.path.join(self.tmpdir, "out.h"),
                "cflags",
                "sources",
                missing,
            ],
            stdout=subprocess.PIPE,
            check=False,
        )
        self.assertEqual(result.returncode, 1)


if __name__ == "__main__":
    unittest.main()
