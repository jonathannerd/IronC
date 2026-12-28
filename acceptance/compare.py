#!/usr/bin/env python3
"""Small differential smoke test for Linux x86-64. Use with trusted local tools."""
import argparse
from pathlib import Path
import random
import shlex
import shutil
import subprocess
import sys
import tempfile
import os


def generate(seed):
    rng = random.Random(seed)

    def expr(depth):
        if depth <= 0 or rng.randrange(5) == 0:
            return rng.choice(["x", "y", "i", str(rng.randint(-31, 31))])
        a = expr(depth - 1)
        op = rng.choice(["+", "-", "*"])
        b = expr(depth - 1)
        return f"((({a}) {op} ({b})) % 32)"

    def test():
        return f"({expr(1)} {rng.choice(['<', '>', '==', '!=', '<=', '>='])} {expr(1)})"

    # Each expression remains in [-31,31]. Even its unreduced product fits int.
    # Distinct (x,y) pairs map to distinct 4-digit outputs between 0000 and 3968.
    code = f"""int putchar(int);
int compute(int x, int y) {{
    for (int i = 0; i < {rng.randint(2,10)}; i = i + 1) {{
        if ({test()} {rng.choice(['&&', '||'])} {test()}) {{
            x = {expr(3)};
        }} else {{
            y = {expr(3)};
        }}
        {rng.choice(['x', 'y'])} = {expr(2)};
    }}
    return (x + 31) * 63 + y + 31;
}}
void emit(int n) {{
    putchar(48 + n / 1000);
    putchar(48 + n / 100 % 10);
    putchar(48 + n / 10 % 10);
    putchar(48 + n % 10);
    putchar(10);
}}
int main(void) {{
"""
    for x, y in [(-31, 31), (0, 0), (31, -31)] + [(rng.randint(-31, 31), rng.randint(-31, 31)) for _ in range(3)]:
        code += f"    emit(compute({x}, {y}));\n"
    return code + "    return 0;\n}\n"


def tool(s):
    path = shutil.which(s)
    if not path:
        sys.exit("BLOCKED missing executable " + s)
    return os.path.abspath(path)


def try_program(compiler, binary):
    for cmd in [compiler + ["case.c", "-o", binary], ["./" + binary]]:
        trace.append(shlex.join(cmd))
        p = subprocess.run(cmd, cwd=wd, stdin=subprocess.DEVNULL, capture_output=True, timeout=args.timeout)
        trace.append(f"status {p.returncode} stdout {p.stdout[:1000]!r} stderr {p.stderr[:2000]!r}")
        if p.returncode:
            raise ValueError(f"status {p.returncode} for {shlex.join(cmd)}")
    if p.stderr or len(p.stdout.splitlines()) != 6 or any(
        len(s) != 4 or not s.isdigit() for s in p.stdout.splitlines()
    ):
        raise ValueError("unexpected program output for " + binary)
    return p.stdout


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("compiler")
    parser.add_argument("--cc", default="cc")
    parser.add_argument("--flag", action="append", default=[], help="repeatable, e.g. --flag=-O1")
    parser.add_argument("--seed", type=int, default=2027)
    parser.add_argument("--count", type=int, default=16)
    parser.add_argument("--timeout", type=float, default=15)
    parser.add_argument("--failures", type=Path, default=Path("build/differential-failures"))
    args = parser.parse_args()
    if args.timeout <= 0 or args.count <= 0:
        parser.error("timeout and count must be positive")
    ref = [tool(args.cc), "-std=c17", "-O0"]
    candidate = [tool(args.compiler), *args.flag]
    print(f"Reference {shlex.join(ref)} | candidate {shlex.join(candidate)}", flush=True)
    for index in range(args.count):
        seed = args.seed + index
        source = generate(seed)
        trace = [f"seed {seed}"]
        stage = "workspace"
        try:
            with tempfile.TemporaryDirectory(prefix="iron-diff-") as path:
                wd = Path(path)
                (wd / "case.c").write_text(source, encoding="ascii")
                stage = "reference"
                expected = try_program(ref, "reference")
                stage = "candidate"
                actual = try_program(candidate, "candidate")
                if actual != expected:
                    raise ValueError("output mismatch")
        except (ValueError, subprocess.TimeoutExpired, OSError) as exc:
            args.failures.mkdir(parents=True, exist_ok=True)
            out = Path(tempfile.mkdtemp(prefix=f"seed-{seed}-", dir=str(args.failures)))
            (out / "case.c").write_text(source, encoding="ascii")
            (out / "trace.txt").write_text("\n".join(trace + [str(exc)]) + "\n", encoding="utf-8")
            sys.exit(f"{index} passed. {stage} failed at seed {seed}: {exc}. Saved {out}")
        if (index + 1) % 100 == 0:
            print(f"{index + 1} passed so far", flush=True)
    print(f"Matched {args.count} programs, seeds {args.seed} through {seed}, 6 inputs per program.")
