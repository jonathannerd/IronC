"""Verify startup, isolated process environment and signal registration."""
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root/"scripts"))
try:
    from elf_runner import emulate
except ModuleNotFoundError as error:
    if error.name == "unicorn":
        sys.exit(77)
    raise
from virtual_files import VirtualFiles

build = Path(sys.argv[1]).resolve()
compiler = Path(sys.argv[2]).resolve() if len(sys.argv)>2 else build/"ironc"
with tempfile.TemporaryDirectory(dir=build) as tmp:
    for level in ("-O0","-O1"):
        exe = Path(tmp)/level
        def compile_one(filename):
            cmd = [compiler,level,"--linux-static","--ld="+str(build/"iron-ld"),
                   "-fintegrated-as","--verify-each",root/"tests"/filename,build/"libiron.a","-o",exe]
            r = subprocess.run(cmd,capture_output=True,timeout=30)
            assert (r.returncode,r.stdout,r.stderr)==(0,b"",b""),(cmd,r)
        compile_one("process.c")
        env = {"TEST2":"prefix","TEST":"left=right","EMPTY":""}
        fs = VirtualFiles({})
        rc = emulate(exe,["process","space test","42"],fs=fs,env=env)
        assert (rc,fs.stdout,fs.stderr)==(0,b"",b""),(level,rc,fs.stderr)
        assert not fs.files and not fs.fd and not fs.dirs
        print(level,"argv, environment, signal registration and temporary names passed")
        compile_one("alignment.c")
        fs = VirtualFiles({})
        rc = emulate(exe,["alignment"],fs=fs)
        assert (rc,fs.stdout,fs.stderr)==(0,b"",b""),(level,rc,fs.stderr)
        print(level,"51 aligned allocations with growth and preserved bytes passed")
