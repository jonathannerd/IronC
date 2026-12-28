#!/usr/bin/env python3
"""Run black-box checks with a native, target-compatible toolchain. Python 3.8+."""
import argparse
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parent
GROUPS = {int(p.name[:2]): p for p in ROOT.glob("[0-9][0-9]_*") if p.is_dir()}
TESTS = []


class Failed(Exception):
    pass


class Blocked(Exception):
    pass


def case(level, name, check):
    TESTS.append((level, name, check))


def executable(name):
    path = shutil.which(name)
    if not path:
        raise Blocked("executable unavailable: " + name)
    return os.path.abspath(path)


def run(cmd, expected=0):
    result = subprocess.run([str(x) for x in cmd], cwd=work, stdin=subprocess.DEVNULL,
                            capture_output=True, timeout=opts.timeout)
    if expected is not None and result.returncode != expected:
        msg = (result.stderr or result.stdout)[:1100].decode(errors="replace")
        raise Failed(f"{shlex.join([str(x) for x in cmd])} returned {result.returncode}, "
                     f"expected {expected}. {msg}")
    return result


def product(tool, inputs, name, *extra):
    output = work / name
    run([*tool, *extra, *inputs, "-o", output])
    if not output.is_file() or not output.stat().st_size:
        raise Failed(f"missing or empty {name}")
    return output


def execute(binary, status, stdout=b""):
    result = run([binary], status)
    if result.stdout != stdout or result.stderr:
        raise Failed(f"expected stdout {stdout!r} and empty stderr, got "
                     f"{result.stdout[:180]!r}, {result.stderr[:180]!r}")


def positive(level, name, code, stdout=b"", flags=()):
    def check():
        exe = product([*compiler, *flags], [src / (name + ".c")], "demo")
        execute(exe, code, stdout)
    case(level, name + "".join(flags), check)


def negative(level, name):
    def check():
        inp = src / (name + ".c")
        output = work / "bad"
        result = run([*compiler, inp, "-o", output], expected=None)
        if not 1 <= result.returncode <= 125 or output.exists():
            raise Failed(f"expected a clean rejection without output, got "
                         f"status {result.returncode}, output exists={output.exists()}")
        msg = result.stderr.decode(errors="replace")
        msg = re.sub(r"\x1b\[[0-9;]*m", "", msg)
        if not re.search(re.escape(inp.name) + r":\d+:\d+", msg):
            raise Failed("expected file:line:column diagnostic on stderr, got " + msg[:250])
    case(level, name, check)


def abi(candidate_caller):
    other = [executable(opts.cc)]
    a, b = (compiler, other) if candidate_caller else (other, compiler)
    caller = product(a, [src / "caller.c"], "caller.o", "-c")
    callee = product(b, [src / "callee.c"], "callee.o", "-c")
    exe = product(other, [caller, callee], "mixed")
    execute(exe, 0)


def separate():
    objects = [product(compiler, [src / (stem + ".c")], stem + ".o", "-c")
               for stem in ("board", "main")]
    execute(product(compiler, objects, "linked"), 0)


positive(1, "answer", 42)
positive(1, "another", 117)
case(1, "assembly", lambda: product(compiler, [src / "answer.c"], "answer.s", "-S"))
negative(1, "missing_semi")
positive(2, "arithmetic", 0)
positive(2, "calls", 144)
positive(2, "loops", 120)
positive(2, "scopes", 100)
positive(2, "short_circuit", 7)
negative(2, "unknown_name")
negative(2, "bad_break")
positive(3, "pointers", 0)
positive(3, "queens", 92)
positive(3, "string", 0, b"IronC\n")
case(3, "candidate-caller", lambda: abi(True))
case(3, "candidate-callee", lambda: abi(False))
case(4, "separate", separate)
case(4, "multi-source", lambda: execute(product(compiler, [src / "main.c", src / "board.c"], "both"), 0))
positive(4, "macros", 42)
positive(5, "dispatch", 42)
positive(5, "conversions", 0)
positive(5, "varargs", 36)
positive(5, "mixed", 0)
negative(5, "const_write")
for mode in ("-O0", "-O1"):
    positive(6, "effects", 0, flags=(mode,))
    positive(6, "fold", 217, flags=(mode,))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("compiler", help="path to the candidate compiler executable")
    parser.add_argument("--through", type=int, choices=range(1, 7), default=6,
                        help="run cumulative levels 1 through N (default 6)")
    parser.add_argument("--case", action="append", choices=[t[1] for t in TESTS],
                        help="select specific checks, repeatable")
    parser.add_argument("--cc", default="cc", help="compatible reference compiler for mixed objects")
    parser.add_argument("--flag", action="append", default=[], help="candidate flag, e.g. --flag=-O1")
    parser.add_argument("--timeout", type=float, default=15, help="seconds per child command")
    opts = parser.parse_args()
    if opts.timeout <= 0:
        parser.error("timeout must be positive")
    try:
        compiler = [executable(opts.compiler), *opts.flag]
    except Blocked as exc:
        sys.exit(f"BLOCKED {exc}")
    selected = [t for t in TESTS if t[0] <= opts.through and (not opts.case or t[1] in opts.case)]
    if opts.case and set(opts.case) != {t[1] for t in selected}:
        parser.error("selected case outside --through level")
    print(f"Candidate {shlex.join(compiler)} | mixed-object partner {opts.cc}")
    passed = failed = blocked = 0
    for level, name, check in selected:
        src = GROUPS[level]
        try:
            with tempfile.TemporaryDirectory(prefix="iron-test-") as tmp:
                work = Path(tmp)
                check()
        except Blocked as exc:
            blocked += 1
            print(f"BLOCKED {level}/{name}: {exc}")
        except (Failed, subprocess.TimeoutExpired, OSError) as exc:
            failed += 1
            print(f"FAIL {level}/{name}: {exc}")
        else:
            passed += 1
            print(f"PASS {level}/{name}")
    print(f"{passed} passed, {failed} failed, {blocked} blocked, {len(TESTS)-len(selected)} unselected")
    sys.exit(1 if failed else 2 if blocked else 0)
