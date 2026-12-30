"""Compare C17 floating categories and quiet comparisons across three precisions."""
from pathlib import Path
import subprocess
import sys
import tempfile

cc = Path(sys.argv[1]).resolve()
ref = sys.argv[2]
source = Path(__file__).with_name("classification.c").resolve()
with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    def run(*cmd):
        r = subprocess.run(cmd,cwd=work,capture_output=True,timeout=40)
        assert r.returncode==0 and not r.stderr,(cmd,r.returncode,r.stderr[:700])
        return r.stdout
    reference = work/'reference'
    # DBL_TRUE_MIN == LDBL_TRUE_MIN only in the binary64 long double mode.
    for extra in ([],['-mlong-double-64']):
        run(ref,'-std=c17',*extra,source,'-lm','-o',reference)
        expected = run(reference)
        assert len(expected)==2601
        for mode in ('-O0','-O1'):
            exe = work/'demo'
            run(cc,mode,*extra,'--verify-each','-fintegrated-as',source,'-o',exe)
            actual = run(exe)
            if actual!=expected:
                i=next((j for j,(x,y) in enumerate(zip(actual,expected)) if x!=y),0)
                raise RuntimeError((mode,extra,i,actual[i:i+50],expected[i:i+50]))
            print(mode,extra,'27 signed class checks and 2430 relational predicates matched')
