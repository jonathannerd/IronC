"""Optional integration tests. Re-extract pinned archives in fresh directories.

No downloads unless --fetch is given. No build scripts from the projects are run.
"""
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
from pathlib import Path
import argparse
import gzip
import os
import subprocess
import platform
import shutil
import sys
import tarfile
import tempfile
import time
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
parser.add_argument("--std",choices=("c99","c11","c17"),help="select an IronC language mode for all candidate units")
parser.add_argument("--vendor", type=Path, default=root/"build/vendor")
parser.add_argument("--out", type=Path, default=root/"build/upstream")
parser.add_argument("--fetch", action="store_true")
sqlite_modes = parser.add_mutually_exclusive_group()
sqlite_modes.add_argument("--sqlite-changes", action="store_true",
                          help="exercise SQLite session changesets, conflicts and inversion")
sqlite_modes.add_argument("--sqlite-indexes", action="store_true",
                          help="exercise SQLite FTS5, R*Tree and cross-process database images")
parser.add_argument("--project", choices=projects, action="append")
parser.add_argument("--linux", action="store_true", help="build freestanding compression, embedded Lua and SQLite")
parser.add_argument("--tools", type=Path, help="build tree containing iron-ld and runtime tools")
parser.add_argument("--guest-stage", type=Path, help="ELF bootstrap stage for compression and Lua builds. Add --project sqlite for the large guest build")
parser.add_argument("--guest-opt", choices=("-O0", "-O1"),
                    help="run one guest optimization level, e.g. --guest-opt=-O0. The default runs both")
parser.add_argument("--check-partial", action="store_true",
                    help="compare a guest partial link with the regular guest archive link")
args = parser.parse_args()
standard = ["-std="+args.std] if args.std else []
if standard:
    print("IronC",standard[0],flush=True)
if args.guest_opt and not args.guest_stage:
    parser.error("--guest-opt requires --guest-stage")
if args.check_partial and not args.guest_stage:
    parser.error("--check-partial requires --guest-stage")
if args.sqlite_indexes or args.sqlite_changes:
    if args.project and args.project != ["sqlite"]:
        parser.error("SQLite workloads select only SQLite")
    args.project = ["sqlite"]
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
        flags += sqlite_flags
        driver = tests/sqlite_driver
    assert len(files) == count
    if mode == "ref":
        compiler, options = ref, ["-std=gnu17", "-O0"]
    else:
        compiler, options = args.compiler.resolve(), [*standard,mode, "--verify-each", "-fintegrated-as"]
    def compile_unit(file):
        obj = work/(file.name+".o")
        # The LZ4 test driver and library both have the same basename.
        if file == driver:
            obj = work/"driver.o"
        # Select Lua's upstream mkstemp implementation in the hosted OS
        # module. The ISO fallback uses tmpnam and GNU ld warns at link time.
        extra = ["-DLUA_USE_POSIX"] if name == "lua" and file.name == "loslib.c" else []
        run(compiler, *options, *flags, *extra, "-c", file, "-o", obj)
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
        embedded = compile_unit(tests/"embedded.c")
        run(compiler, embedded, *(objects[src/(part+".c")] for part in lua_parts),
            "-lm", "-o", work/"embedded")
        verify_lua(path,work/"luac",work,[])
        assert run(path, "-E", "-e",
                   "local p=os.tmpname(); assert(os.remove(p))") == b""
        assert run(work/"embedded") == lua_output
        assert run(work/"embedded", "print(6*7)") == b"42\n"
        script = tests/"queens.lua"
        output = run(path, "-E", script)
        run(work/"luac", "-o", "test.luac", script)
        assert output == run(path, "-E", "test.luac")
        assert output == b"1 0 0 2 10 4 40 92 352 724\n10000\t001234\t3141\n"
    elif args.sqlite_indexes:
        output = verify_indexes(path,work,[])
    else:
        output = run(path)
        if args.sqlite_changes:
            assert output==changes_output,output
        elif name == "sqlite":
            assert output.startswith(b"1000|500500|500.5|") and output.endswith(b"IronC|3.46.1\nok\n")
        elif name == "lz4":
            assert b"XXH32=29816daf" in output
        elif name == "zlib":
            assert b"large_inflate(): OK" in output and b"inflate with dictionary: hello, hello!" in output
    return output

compression_parts = "adler32 compress crc32 deflate inffast inflate inftrees trees uncompr zutil".split()
compression_output = b"LZ4 8192 bytes ok\nzlib 8192 bytes ok, bad checksum rejected\n"

lua_parts = ("lapi lcode lctype ldebug ldo ldump lfunc lgc llex lmem lobject lopcodes "
             "lparser lstate lstring ltable ltm lundump lvm lzio lauxlib lbaselib "
             "lcorolib ltablib lutf8lib lstrlib lmathlib").split()
lua_output = b"Lua 5.4\t1 0 0 2 10 4 40 92\npi=3.141592653590\t1.4142135623731\nitem-042\t22\t42\tok\n"

def elf_workloads(base, in_guest):
    selected = set(args.project or (["zlib","lz4","lua"] if in_guest else projects))
    def directory(name):
        return extract(name,base).relative_to(base)
    if selected & {"zlib","lz4"}:
        z, l = directory("zlib"), directory("lz4")
        files = [z/(part+".c") for part in compression_parts] + [l/"lz4.c"]
        flags = ["-I",str(z),"-I",str(l),"-DLZ4_DISABLE_DEPRECATE_WARNINGS","-DZ_HAVE_UNISTD_H"]
        yield "compress", flags, files, "compress.c", compression_output
        if "zlib" in selected:
            files = sorted(p.relative_to(base) for p in (base/z).glob("*.c"))
            assert len(files) == projects["zlib"][1]
            output = (b"zlib version 1.3.1 = 0x1310, compile flags = 0xa9\n"
                      b"uncompress(): hello, hello!\ngzread(): hello, hello!\n"
                      b"gzgets() after gzseek:  hello!\ninflate(): hello, hello!\n"
                      b"large_inflate(): OK\nafter inflateSync(): hello, hello!\n"
                      b"inflate with dictionary: hello, hello!\n")
            yield "zlib", ["-I",str(z),"-DZ_HAVE_UNISTD_H"], files, base/z/"test/example.c", output
        if "lz4" in selected:
            files = [l/(part+".c") for part in ("lz4","lz4hc","lz4frame","lz4file","xxhash")]
            flags = ["-I",str(l),"-DLZ4_DISABLE_DEPRECATE_WARNINGS"]
            output = b"LZ4 1.10.0: 36 blocks + frame, 131072 bytes, XXH32=29816daf\n"
            yield "lz4", flags, files, "lz4.c", output
    if "lua" in selected:
        src = directory("lua")
        # Share the library objects across the embedded host and both upstream programs.
        files = sorted(p.relative_to(base) for p in (base/src).glob("*.c")
                       if p.stem not in ("lua","luac"))
        assert len(files) + 2 == projects["lua"][1]
        yield "lua", ["-I",str(src)], files, "embedded.c", lua_output
    if "sqlite" in selected:
        db = directory("sqlite")
        flags = ["-I",str(db),"-DSQLITE_THREADSAFE=0","-DSQLITE_OMIT_LOAD_EXTENSION",
                 "-DSQLITE_OS_OTHER=1","-DSQLITE_OMIT_WAL","-DHAVE_LOCALTIME_R=1","-DIRON_UTC"]
        output = (b"1000|500500|500.5|row-0001|row-1000\n0|199|99699\n1|200|99900\n"
                  b"2|200|100100\n3|200|100300\n4|200|100500\n"
                  b"2000-02-29 00:00:00|2038-01-19 03:14:08\nIronC|3.46.1\nok\n")
        if args.sqlite_indexes:
            output = index_output
        elif args.sqlite_changes:
            output = changes_output
        yield "sqlite", flags + sqlite_flags, [db/"sqlite3.c"], sqlite_driver, output

sqlite_flags, sqlite_driver, sqlite_stem = [], "sql.c", "sqlite"
if args.sqlite_indexes:
    sqlite_flags = ["-DSQLITE_ENABLE_FTS5", "-DSQLITE_ENABLE_RTREE"]
    sqlite_driver, sqlite_stem = "indexes.c", "indexes"
elif args.sqlite_changes:
    sqlite_flags = ["-DSQLITE_ENABLE_SESSION", "-DSQLITE_ENABLE_PREUPDATE_HOOK"]
    sqlite_driver, sqlite_stem = "changes.c", "changes"

changes_output = (b"source|1:42:00,3:30:,4:19:00FF\nchanges|1|1|1\n"
                  b"aborted|1:777:00,2:20:4142,3:30:\n"
                  b"replica|1:42:00,3:30:,4:19:00FF\n"
                  b"undone|1:10:00,2:20:4142,3:30:\nok\n")
index_output = (b"docs|100|400|6400FF00\nphrase|33|1633\nprefix|2|[Station] 002\n"
                b"region|16|632\njoin|[23,25,26,34,35,43,44,46,53,55,56]\n"
                b"window|1|1\nwindow|42|162\nwindow|100|394\nok\nok\n")

def verify_indexes(binary, base, prefix):
    """Persist only the image between processes. The VFS itself has no disk support."""
    image = None
    for mode in ("save","read"):
        if prefix is None:
            from elf_runner import LARGE_FILE_BUDGET, emulate
            from virtual_files import VirtualFiles
            fs = VirtualFiles({"index.db":image} if image is not None else {})
            status = emulate(binary,[binary.name,mode],budget=LARGE_FILE_BUDGET,fs=fs)
            assert not fs.fd and not fs.dirs,(mode,fs.fd.keys(),fs.dirs)
            stdout,stderr = fs.stdout,fs.stderr
        else:
            with tempfile.TemporaryDirectory(dir=base) as tmp:
                path = Path(tmp)/"index.db"
                if image is not None:
                    path.write_bytes(image)
                p = subprocess.run([*prefix,binary,mode],cwd=tmp,capture_output=True,timeout=90)
                status,stdout,stderr = p.returncode,p.stdout,p.stderr
                if status == 0:
                    assert list(Path(tmp).iterdir()) == [path]
                    data = path.read_bytes()
        assert (status,stdout,stderr)==(0,index_output,b""),(binary,mode,status,stdout,stderr)
        if prefix is None:
            assert set(fs.files)=={"/work/index.db"}
            data = bytes(fs.files["/work/index.db"])
        if image is None:
            image = data
            # Captured with the Clang build of the pinned 3.46.1 amalgamation.
            digest = sha256(image).hexdigest()
            assert digest=="d6924cda27f1a8542729c85158c66ee2cb38350fadbf8f2950003698aa648fa8",digest
        else:
            assert image==data, "read-only snapshot changed"
    print(binary.name,"FTS5, R*Tree and two processes passed,",len(image),"image bytes",flush=True)
    return index_output

def verify_lua(lua,luac,base,prefix):
    """Run the original interpreter on source and on its companion compiler's bytecode."""
    source = (tests/"standalone.lua").read_bytes()
    expected = b"Lua 5.4\tio\t2000-02-29\tdebug\tpackage\t42\n"
    commands = [(lua,["-E","demo.lua"],expected),
                (luac,["-o","demo.luac","demo.lua"],b""),
                (lua,["-E","demo.luac"],expected)]
    if prefix is None:
        from elf_runner import emulate
        from virtual_files import VirtualFiles
        fs = VirtualFiles({"demo.lua":source})
        for exe,argv,want in commands:
            fs.stdout.clear()
            rc = emulate(exe,[exe.name,*argv],budget=1_500_000_000,fs=fs)
            assert (rc,fs.stdout,fs.stderr)==(0,want,b""),(exe,rc,fs.stdout,fs.stderr)
            assert not fs.fd and not fs.dirs
        assert set(fs.files)=={"/work/demo.lua","/work/demo.luac"}
        data = fs.files["/work/demo.luac"]
    else:
        with tempfile.TemporaryDirectory(dir=base) as tmp:
            work = Path(tmp)
            (work/"demo.lua").write_bytes(source)
            for exe,argv,want in commands:
                p = subprocess.run([*prefix,exe,*argv],cwd=work,capture_output=True,timeout=90)
                assert (p.returncode,p.stdout,p.stderr)==(0,want,b""),(exe,p)
            data = (work/"demo.luac").read_bytes()
    assert data.startswith(b"\x1bLua\x54") and len(data)>100
    print(lua.name, "source and luac bytecode passed", len(data), "bytes", flush=True)

def freestanding():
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
        def run(*cmd, output=b""):
            timeout = 210 if output else 180
            try:
                p = subprocess.run(cmd,cwd=base,capture_output=True,timeout=timeout)
                if (p.returncode,p.stdout,p.stderr)!=(0,output,b""):
                    raise RuntimeError((cmd,p.returncode,p.stdout[:500],p.stderr[:1000]))
            except (subprocess.TimeoutExpired, RuntimeError) as error:
                # Preserve the exact program on execution failures. The
                # archive digest and compile flags identify its inputs.
                if output:
                    saved = Path(tempfile.mkdtemp(prefix="failed-elf-",dir=args.out))
                    shutil.copy2(cmd[-1],saved/Path(cmd[-1]).name)
                    (saved/"expected.txt").write_bytes(output)
                    (saved/"failure.txt").write_text(repr(error))
                    print("Saved failing ELF in",saved,file=sys.stderr)
                raise
        for name, flags, files, driver, expected in elf_workloads(base,False):
            files = [*files, tests/driver]
            for mode in ("-O0","-O1"):
                exe = base/(name+mode)
                opts = [*standard,mode,"--verify-each","-fintegrated-as","--target=x86_64-linux-gnu"]
                objects = []
                for i, file in enumerate(files):
                    obj = base/f"{name}{mode}.{i}.o"
                    run(cc,*opts,*flags,"-c",file,"-o",obj)
                    objects.append(obj)
                run(cc,"--linux-static","--ld="+str(tools/"iron-ld"),"-fintegrated-as",
                    *objects,tools/"libiron.a","-o",exe)
                if name == "lua":
                    programs = []
                    for command in ("lua","luac"):
                        unit = files[0].parent/(command+".c")
                        path = base/(command+"-cli"+mode)
                        run(cc,*opts,*flags,"-c",unit,"-o",command+".o")
                        run(cc,"--linux-static","--ld="+str(tools/"iron-ld"),"-fintegrated-as",
                            command+".o",*objects[:-1],tools/"libiron.a","-o",path)
                        programs.append(path)
                    if prefix is not None:
                        verify_lua(*programs,base,None if "--large" in prefix else prefix)
                    if mode == "-O1":
                        os.replace(programs[0],args.out/"lua-cli-linux")
                        os.replace(programs[1],args.out/"luac-linux")
                if prefix is None:
                    print(name,mode,"linked, execution blocked")
                elif args.sqlite_indexes:
                    verify_indexes(exe,base,None if "--large" in prefix else prefix)
                else:
                    extra = ["--files"] if name in ("lz4","zlib") and "--large" in prefix else []
                    run(*prefix,*extra,exe,output=expected)
                    print(name,mode,"matched full output via",[*prefix,*extra] or "native Linux",flush=True)
            stem = sqlite_stem if name=="sqlite" else name
            os.replace(exe,args.out/(stem+"-linux"))

def guest_workloads(stage):
    """Compare ELF and hosted builds of each unit, then archive and link inside the guest."""
    stage = stage.resolve()
    if args.linux or args.tools:
        parser.error("--guest-stage supplies its own ELF tools")
    with tempfile.TemporaryDirectory(dir=args.out) as tmp:
        base = Path(tmp)
        for name, flags, sources, driver, expected in elf_workloads(base,True):
            (base/"runner.c").write_bytes((tests/driver).read_bytes())
            if name == "sqlite":
                shutil.copyfile(tests/"sql_vfs.h",base/"sql_vfs.h")
            if name == "lua":
                sources += [sources[0].parent/unit for unit in ("lua.c","luac.c")]
            guest_project(base,stage,name,flags,[*sources,Path("runner.c")],expected)

def guest_project(base,stage,name,options,sources,expected):
    from elf_runner import LARGE_FILE_BUDGET, emulate
    from virtual_files import VirtualFiles, guest
    inputs = {p.relative_to(root).as_posix():p.read_bytes()
               for p in (root/"include").rglob("*.h")}
    # Upstream includes can name implementation files too. In particular
    # lz4hc.c includes lz4.c with only its common definitions enabled.
    inputs.update({p.relative_to(base).as_posix():p.read_bytes()
                    for p in base.rglob("*") if p.suffix in (".c",".h") and p.is_file()})
    flags = [*standard,"--target=x86_64-linux-gnu","-fintegrated-as","--verify-each",*options]
    levels = (args.guest_opt,) if args.guest_opt else ("-O1","-O0")
    for mode in levels:
        objects = {}
        for source in sources:
            key = source.stem + ".o"
            assert key not in objects
            cmd = [*flags,mode,"-c",str(source),"-o",key]
            assert str(source) in inputs
            # The SQLite amalgamation alone exceeds the normal 64 MiB heap.
            large = name=="sqlite" and source.stem=="sqlite3"
            start = time.monotonic()
            if large:
                print(mode,"building",source,"with 640 MiB guest heap and 600s cap",flush=True)
            stats = {}
            obj = guest(stage/"ironc",cmd,inputs,key,large_build=large,stats=stats)
            if large:
                print(mode,source,"guest mapping counts",stats,flush=True)
            elapsed = time.monotonic()-start
            result = subprocess.run([args.compiler.resolve(),*cmd],cwd=base,
                                    capture_output=True,timeout=60)
            if result.returncode or result.stdout or result.stderr:
                raise RuntimeError((cmd,result.returncode,result.stderr[:1000]))
            peer = base/key
            assert obj == peer.read_bytes(),(source,mode,"guest and hosted objects differ")
            peer.unlink()
            objects[key] = obj
            print(mode,source,"ELF object matched",len(obj),"bytes",f"{elapsed:.2f}s",flush=True)
        # Exercise the guest archive index, member selection and archive order.
        main = objects.pop("runner.o")
        programs = {}
        if name == "lua":
            programs = {"lua-cli":objects.pop("lua.o"), "luac":objects.pop("luac.o")}
        lib = guest(stage/"iron-ld",["--archive",*objects,"-o","libwork.a"],
                    objects,"libwork.a")
        parts = {"start.o":(stage/"start.o").read_bytes(),"runner.o":main,
                 "libwork.a":lib,"libiron.a":(stage/"libiron.a").read_bytes()}
        if programs:
            paths = []
            for command,driver in programs.items():
                link_inputs = {**parts,"runner.o":driver}
                binary = guest(stage/"iron-ld",[*link_inputs,"-o",command],link_inputs,command)
                path = base/command
                path.write_bytes(binary)
                path.chmod(0o755)
                paths.append(path)
            verify_lua(*paths,base,None)
            for path in paths:
                os.replace(path,args.out/(path.name+"-guest"+mode))
        output = guest(stage/"iron-ld",[*parts,"-o",name],parts,name)
        if args.check_partial:
            # Combining an entire multi-object archive would include unused
            # members. Keep its original selection order in both images.
            joined = {"start.o":parts["start.o"],"runner.o":main}
            remaining = {"libiron.a":parts["libiron.a"]}
            if len(objects)==1:
                joined.update(objects)
            else:
                remaining = {"libwork.a":lib,**remaining}
            combined = guest(stage/"iron-ld",["-r",*joined,"-o","app.o"],joined,"app.o")
            relink_inputs = {"app.o":combined,**remaining}
            relinked = guest(stage/"iron-ld",[*relink_inputs,"-o",name],relink_inputs,name)
            assert relinked==output,(name,mode,"partial and archive links differ")
            print(name,mode,"partial link matched archive image",len(output),"bytes",flush=True)
        exe = base/name
        exe.write_bytes(output)
        if args.sqlite_indexes:
            verify_indexes(exe,base,None)
            exe.chmod(0o755)
            os.replace(exe,args.out/("indexes-guest"+mode))
            print(mode,"guest archive, link and execution passed",flush=True)
            print(expected.decode(),end="",flush=True)
            continue
        fs = VirtualFiles({})
        budget = LARGE_FILE_BUDGET if name in ("lz4","zlib") else 1_500_000_000
        rc = emulate(exe,[name],budget=budget,fs=fs)
        assert (rc,fs.stdout,fs.stderr)==(0,expected,b""),(mode,rc,fs.stdout,fs.stderr)
        if name == "zlib":
            assert gzip.decompress(fs.files.pop("/work/foo.gz")) == b"hello, hello!\0"
        assert not fs.files and not fs.fd and not fs.dirs,(mode,name,"leaked temporary files")
        exe.chmod(0o755)
        stem = sqlite_stem if name=="sqlite" else name
        os.replace(exe,args.out/(stem+"-guest"+mode))
        print(mode,"guest archive, link and execution passed",flush=True)
        print(fs.stdout.decode(),end="",flush=True)

if args.guest_stage:
    guest_workloads(args.guest_stage)
    sys.exit(0)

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
        for tool in ([name, "luac", "embedded"] if name == "lua" else [name]):
            os.replace(base/"-O1"/tool, args.out/(sqlite_stem if tool=="sqlite" else tool))
        print(expected.decode().strip(), flush=True)
