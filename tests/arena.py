"""Test nested arena marks on both hosted and emulated Linux targets."""
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root/'scripts'))
build = Path(sys.argv[1]).resolve()
cc = Path(sys.argv[2]).resolve() if len(sys.argv)>2 else build/'ironc'
with tempfile.TemporaryDirectory(dir=build) as tmp:
    work = Path(tmp)
    def run(*cmd):
        r = subprocess.run(cmd,cwd=work,capture_output=True,timeout=40)
        assert (r.returncode,r.stdout,r.stderr)==(0,b'',b''),(cmd,r)

    for opt in ('-O0','-O1'):
        run(cc,opt,'--verify-each','-fintegrated-as','-I',root/'src',
            root/'tests/arena.c',root/'src/lex.c','-o',work/'demo')
        run(work/'demo')
        print(opt,'nested mark and rewind passed on host')
    try:
        from elf_runner import emulate
    except ModuleNotFoundError as error:
        if error.name == "unicorn":
            sys.exit(77)
        raise
    from virtual_files import VirtualFiles
    for opt in ('-O0','-O1'):
        exe = work/'memory'
        run(cc,opt,'--linux-static','--ld='+str(build/'iron-ld'),'--verify-each',
            '-fintegrated-as','-I',root/'src',root/'tests/arena.c',root/'src/lex.c',
            build/'libiron.a','-o',exe)
        fs = VirtualFiles({})
        stats = {}
        rc = emulate(exe,['arena'],fs=fs,stats=stats)
        assert (rc,fs.stdout,fs.stderr)==(0,b'',b''),(opt,rc,fs.stderr)
        assert stats['remaining']==0 and stats['maps']<60 and stats['peak_bytes']<13*1024*1024,stats
        print(opt,'ELF nested mark and rewind passed',stats)
