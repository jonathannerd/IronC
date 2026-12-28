"""Optional integration tests. Re-extract pinned archives in fresh directories.

No downloads unless --fetch is given. No build scripts from the projects are run.
"""
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
from pathlib import Path
import argparse
import os
import subprocess
import platform
import shutil
import sys
import tarfile
import tempfile
import urllib.request
import zipfile

root = Path(__file__).resolve().parents[1]
tests = root / "tests/upstream"
projects = {
    "lua": ("lua-5.4.8/src", 34, "https://www.lua.org/ftp/lua-5.4.8.tar.gz",
            "4f18ddae154e793e46eeab727c59ef1c0c0c2b744e7b94219710d76f530629ae"),
    "zlib": ("zlib-1.3.1", 15, "https://zlib.net/fossils/zlib-1.3.1.tar.gz",
             "9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23"),
    "lz4": ("lz4-1.10.0/lib", 5, "https://codeload.github.com/lz4/lz4/tar.gz/refs/tags/v1.10.0",
            "537512904744b35e232912055ccf8ec66d768639ff3abe5788d90d792ec5f48b"),
    "sqlite": ("sqlite-amalgamation-3460100", 1, "https://www.sqlite.org/2024/sqlite-amalgamation-3460100.zip",
               "77823cb110929c2bcb0f5d48e4833b5c59a8a6e40cdea3936b99e199dbbe5784"),
}
parser = argparse.ArgumentParser()
parser.add_argument("compiler", type=Path, nargs="?", default=root/"build/ironc")
parser.add_argument("--vendor", type=Path, default=root/"build/vendor")
parser.add_argument("--out", type=Path, default=root/"build/upstream")
parser.add_argument("--fetch", action="store_true")
parser.add_argument("--project", choices=projects, action="append")
parser.add_argument("--linux", action="store_true", help="build freestanding LZ4 + zlib and SQLite")
parser.add_argument("--tools", type=Path, help="build tree containing iron-ld and runtime tools")
args = parser.parse_args()
args.out = args.out.resolve()
args.out.mkdir(exist_ok=True, parents=True)
ref = root/"scripts/clang-x86" if sys.platform == "darwin" else "cc"

def extract(name, work):
    folder, count, url, digest = projects[name]
    src = work/folder
    archive = args.vendor/(name + (".zip" if url.endswith(".zip") else ".tar.gz"))
    if not archive.exists():
        if not args.fetch:
            sys.exit(f"Missing {archive}. Supply the archive or use --fetch.")
        args.vendor.mkdir(exist_ok=True, parents=True)
        with urllib.request.urlopen(url, timeout=40) as response:
            data = response.read(16000000)
        if sha256(data).hexdigest() != digest:
            sys.exit(f"Unexpected digest for {url}")
        with archive.open("xb") as f:
            f.write(data)
    if sha256(archive.read_bytes()).hexdigest() != digest:
        sys.exit(f"Unexpected digest for {archive}")
    def source(path):
        return (not path.is_absolute() and ".." not in path.parts and
                (path.parent == Path(folder) or path == Path(folder)/"test/example.c") and
                path.suffix in (".c", ".h"))
    src.mkdir(parents=True)
    if archive.suffix == ".zip":
        with zipfile.ZipFile(archive) as z:
            for entry in z.namelist():
                if source(Path(entry)):
                    (work/entry).write_bytes(z.read(entry))
    else:
        with tarfile.open(archive) as tar:
            for member in tar:
                if member.isfile() and source(Path(member.name)):
                    (work/member.name).parent.mkdir(parents=True, exist_ok=True)
                    (work/member.name).write_bytes(tar.extractfile(member).read())
    return src

def build(name, base, mode):
    folder, count, _, _ = projects[name]
    src = base/folder
    work = base/mode
    work.mkdir()
    def run(*cmd):
        p = subprocess.run(cmd, cwd=work, capture_output=True, timeout=180)
        if p.returncode or (p.stderr and cmd[0] != ref):
            raise RuntimeError((cmd, p.returncode, p.stdout[:500], p.stderr[:2000]))
        if p.stderr:
            print(p.stderr.decode().splitlines()[0], file=sys.stderr)
        return p.stdout

    files = sorted(src.glob("*.c"))
    flags = ["-I", src]
    driver = None
    if name == "lua":
        driver = src/"lua.c"
    elif name == "zlib":
        driver = src/"test/example.c"
        flags.append("-DZ_HAVE_UNISTD_H")
    elif name == "lz4":
        driver = tests/"lz4.c"
        flags.append("-DLZ4_DISABLE_DEPRECATE_WARNINGS")
    elif name == "sqlite":
        files = [src/"sqlite3.c"]
        flags += ["-DSQLITE_THREADSAFE=0", "-DSQLITE_OMIT_LOAD_EXTENSION", "-DSQLITE_OS_OTHER=1",
                  "-DSQLITE_OMIT_WAL", "-DSQLITE_WITHOUT_ZONEMALLOC"]
        flags.append("-DLONGDOUBLE_TYPE=double" if mode == "ref" else "-mlong-double-64")
        driver = tests/"sql.c"
    assert len(files) == count
    if mode == "ref":
        compiler, options = ref, ["-std=gnu17", "-O0"]
    else:
        compiler, options = args.compiler.resolve(), [mode, "--verify-each", "-fintegrated-as"]
    def compile_unit(file):
        obj = work/(file.name+".o")
        # The LZ4 test driver and library both have the same basename.
        if file == driver:
            obj = work/"driver.o"
        run(compiler, *options, *flags, "-c", file, "-o", obj)
        return obj
    with ThreadPoolExecutor(max_workers=3) as pool:
        objects = dict(zip(files, pool.map(compile_unit, files)))
    main = objects.pop(driver) if driver in objects else compile_unit(driver)
    if name == "lua":
        luac = objects.pop(src/"luac.c")
        run(compiler, luac, *objects.values(), "-lm", "-o", work/"luac")
    path = work/name
    run(compiler, main, *objects.values(), "-lm", "-o", path)
    if name == "lua":
        script = tests/"queens.lua"
        output = run(path, "-E", script)
        run(work/"luac", "-o", "test.luac", script)
        assert output == run(path, "-E", "test.luac")
        assert output == b"1 0 0 2 10 4 40 92 352 724\n10000\t001234\t3141\n"
    else:
        output = run(path)
        if name == "sqlite":
            assert output.startswith(b"1000|500500|500.5|") and output.endswith(b"IronC|3.46.1\nok\n")
        elif name == "lz4":
            assert b"XXH32=29816daf" in output
        elif name == "zlib":
            assert b"large_inflate(): OK" in output and b"inflate with dictionary: hello, hello!" in output
    return output

def freestanding():
    if args.project:
        parser.error("--linux builds both test executables together")
    cc = args.compiler.resolve()
    tools = args.tools.resolve() if args.tools else cc.parent
    subprocess.run([sys.executable, root/"scripts/runtime.py", tools], timeout=120, check=True)
    native = platform.system()=="Linux" and platform.machine()=="x86_64"
    runner = shutil.which("qemu-x86_64")
    if native:
        prefix = []
    elif runner:
        prefix = [runner]
    elif (root/"build/emulator/unicorn").exists():
        prefix = [sys.executable, root/"scripts/elf_runner.py", "--large"]
    else:
        prefix = None
    with tempfile.TemporaryDirectory(dir=args.out) as tmp:
        base = Path(tmp)
        z = extract("zlib",base)
        l = extract("lz4",base)
        db = extract("sqlite",base)
        parts = "adler32 compress crc32 deflate inffast inflate inftrees trees uncompr zutil".split()
        comp_sources = [z/(part+".c") for part in parts] + [l/"lz4.c", tests/"compress.c"]
        comp_flags = ["-I",z,"-I",l,"-DLZ4_DISABLE_DEPRECATE_WARNINGS","-DZ_HAVE_UNISTD_H"]
        sql_flags = ["-I",db,"-DSQLITE_THREADSAFE=0","-DSQLITE_OMIT_LOAD_EXTENSION",
                     "-DSQLITE_OS_OTHER=1","-DSQLITE_OMIT_WAL","-DSQLITE_OMIT_LOCALTIME",
                     "-mlong-double-64"]
        workloads = [
            ("compress",comp_flags,comp_sources,
             b"LZ4 8192 bytes ok\nzlib 8192 bytes ok, bad checksum rejected\n"),
            ("sqlite",sql_flags,[db/"sqlite3.c",tests/"sql.c"],
             b"1000|500500|500.5|row-0001|row-1000\n0|199|99699\n1|200|99900\n"
             b"2|200|100100\n3|200|100300\n4|200|100500\nIronC|3.46.1\nok\n")]
        def run(*cmd, output=b""):
            p = subprocess.run(cmd,cwd=base,capture_output=True,timeout=90)
            if (p.returncode,p.stdout,p.stderr)!=(0,output,b""):
                raise RuntimeError((cmd,p.returncode,p.stdout[:500],p.stderr[:1000]))
        for name, flags, files, expected in workloads:
            for mode in ("-O0","-O1"):
                exe = base/(name+mode)
                opts = [mode,"--verify-each","-fintegrated-as","--target=x86_64-linux-gnu"]
                objects = []
                for i, file in enumerate(files):
                    obj = base/f"{name}{mode}.{i}.o"
                    run(cc,*opts,*flags,"-c",file,"-o",obj)
                    objects.append(obj)
                run(cc,"--linux-static","--ld="+str(tools/"iron-ld"),"-fintegrated-as",
                    *objects,tools/"libiron.a","-o",exe)
                if prefix is None:
                    print(name,mode,"linked, execution blocked")
                else:
                    run(*prefix,exe,output=expected)
                    print(name,mode,"matched full output via",prefix or "native Linux",flush=True)
            os.replace(exe,args.out/(name+"-linux"))

if args.linux:
    freestanding()
    sys.exit(0)
for name in args.project or projects:
    with tempfile.TemporaryDirectory(dir=args.out) as tmp:
        base = Path(tmp)
        extract(name, base)
        expected = build(name, base, "ref")
        for mode in ("-O0", "-O1"):
            actual = build(name, base, mode)
            assert actual == expected, (name, mode, actual, expected)
            print(f"{projects[name][0]} {mode}: {projects[name][1]} objects, output matched reference", flush=True)
        for tool in ([name, "luac"] if name == "lua" else [name]):
            os.replace(base/"-O1"/tool, args.out/tool)
        print(expected.decode().strip(), flush=True)
